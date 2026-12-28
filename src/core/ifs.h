#pragma once
#include "density_sampling.h"
#include <memory>

struct IFSSettings {
    std::vector<double> weights,colors;
    std::string finalExpression;
};
struct IFSStats {uint64_t evaluations=0,plotted=0,invalid=0;};
struct FlameRGB {double density=0,r=0,g=0,b=0;};
inline void flameAdd(FlameRGB& a,const FlameRGB& b,double k=1){
    a.density+=b.density*k;a.r+=b.r*k;a.g+=b.g*k;a.b+=b.b*k;
}
inline std::array<float,3> flamePalette(const uint32_t* palette,int last,double color){
    double p=std::clamp(color,0.,1.)*last;int a=int(p),b=std::min(last,a+1);double t=p-a;
    std::array<float,3> rgb{};
    for(int j=0;j<3;++j){int shift=16-j*8;rgb[j]=float(((palette[a]>>shift)&255)*(1-t)+((palette[b]>>shift)&255)*t);}
    return rgb;
}
struct FlameAccumulator {
    struct Entry {size_t index=SIZE_MAX;FlameRGB value;};
    std::vector<FlameRGB>& hist;
    std::vector<FlameRGB> local;
    std::vector<Entry> cache;
    explicit FlameAccumulator(std::vector<FlameRGB>& h,bool dense):hist(h){
        if(dense)local.resize(h.size());else cache.resize(4096);
    }
    void commit(size_t i,const FlameRGB& p){
        auto& a=hist[i];
        #pragma omp atomic
        a.density+=p.density;
        #pragma omp atomic
        a.r+=p.r;
        #pragma omp atomic
        a.g+=p.g;
        #pragma omp atomic
        a.b+=p.b;
    }
    void add(size_t i,const FlameRGB& p,double mass){
        if(mass==0)return;
        if(!local.empty()){flameAdd(local[i],p,mass);return;}
        auto& e=cache[(i*2654435761ULL^(i>>12))&(cache.size()-1)];
        if(e.index!=i){if(e.index!=SIZE_MAX)commit(e.index,e.value);e={i,{}};}
        flameAdd(e.value,p,mass);
    }
    void flush(){
        if(!local.empty()){for(size_t i=0;i<local.size();++i)if(local[i].density)commit(i,local[i]);}
        else for(auto& e:cache)if(e.index!=SIZE_MAX)commit(e.index,e.value);
    }
    void splat(int w,int h,double x,double y,const std::array<float,3>& rgb,double weight){
        int ix=int(x),iy=int(y),jx=std::min(ix+1,w-1),jy=std::min(iy+1,h-1);
        double u=x-ix,v=y-iy;FlameRGB p{weight,weight*rgb[0],weight*rgb[1],weight*rgb[2]};
        add(size_t(iy)*w+ix,p,(1-u)*(1-v));add(size_t(iy)*w+jx,p,u*(1-v));
        add(size_t(jy)*w+ix,p,(1-u)*v);add(size_t(jy)*w+jx,p,u*v);
    }
};

inline std::pair<double,double> flameDensityLevels(const std::vector<FlameRGB>& hist,double percentile){
    // Fixed log2 buckets: O(pixels), small bounded scratch, insensitive to isolated peaks.
    std::array<uint64_t,4096> bins{};uint64_t n=0;double peak=0;
    for(const auto& p:hist)if(p.density>0&&std::isfinite(p.density)){
        int b=std::clamp(int(std::floor(std::log2(p.density)*16))+2048,0,4095);
        ++bins[b];++n;peak=std::max(peak,p.density);
    }
    if(!n)return {1,1};
    auto quantile=[&](double q){uint64_t target=std::max<uint64_t>(1,uint64_t(std::ceil(n*q))),sum=0;
        for(int i=0;i<4096;++i)if((sum+=bins[i])>=target)return std::min(peak,std::exp2((i-2048+.5)/16.));
        return peak;};
    return {quantile(.5),quantile(percentile)};
}
inline void flameFilter(std::vector<FlameRGB>& hist,int w,int h,int filter,double median,std::atomic<bool>& stop){
    if(!filter)return;
    std::vector<FlameRGB> tmp(hist.size());
    for(int axis=0;axis<2&&!stop;++axis){
        auto strength=[&](double d){return filter==1?1.:std::clamp(median/(median+d),0.,1.);};
        #pragma omp parallel for schedule(static)
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            size_t i=size_t(y)*w+x;
            size_t a=size_t(axis?std::max(0,y-1):y)*w+(axis?x:std::max(0,x-1));
            size_t b=size_t(axis?std::min(h-1,y+1):y)*w+(axis?x:std::min(w-1,x+1));
            FlameRGB out{};flameAdd(out,hist[i],1-.5*strength(hist[i].density));
            flameAdd(out,hist[a],.25*strength(hist[a].density));flameAdd(out,hist[b],.25*strength(hist[b].density));tmp[i]=out;
        }
        hist.swap(tmp);
    }
}
inline void flameToneMapPixels(const std::vector<FlameRGB>& hist,uint8_t* output,
        const OrbitSettings& settings,std::pair<double,double> levels){
    double normal=std::log1p(levels.second/levels.first);
    if(settings.ifsPeakTone){double peak=0;for(auto& p:hist)peak=std::max(peak,p.density);normal=std::log1p(peak);}
    normal=std::max(normal,1e-30);
    #pragma omp parallel for schedule(static)
    for(int64_t i=0;i<int64_t(hist.size());++i){
        const auto& p=hist[i];auto* dst=output+4*i;dst[3]=255;
        if(p.density<=0){dst[0]=dst[1]=dst[2]=0;continue;}
        double value=std::log1p(p.density/(settings.ifsPeakTone?1:levels.first))/normal;
        double light=std::pow(std::clamp(settings.exposure*value,0.,1.),settings.gamma);
        double rgb[]={p.r/p.density,p.g/p.density,p.b/p.density};
        double peak=std::max({rgb[0],rgb[1],rgb[2]});
        double gain=!settings.ifsPeakTone&&peak>0?1+settings.vibrancy*(255/peak-1):1;
        double highlight=settings.ifsPeakTone?0:.18*light*light*light;
        for(int j=0;j<3;++j)dst[j]=uint8_t(std::clamp(light*(rgb[j]*gain*(1-highlight)+peak*gain*highlight),0.,255.));
    }
}
inline void flameToneMapOwned(std::vector<FlameRGB>& hist,uint8_t* output,int w,int h,
        const OrbitSettings& settings,std::atomic<bool>& stop){
    auto levels=flameDensityLevels(hist,settings.whitePercentile);
    if(settings.filter){flameFilter(hist,w,h,settings.filter,levels.first,stop);levels=flameDensityLevels(hist,settings.whitePercentile);}
    flameToneMapPixels(hist,output,settings,levels);
}
inline void flameToneMap(const std::vector<FlameRGB>& raw,uint8_t* output,int w,int h,
        const OrbitSettings& settings,std::atomic<bool>& stop){
    if(settings.filter){auto filtered=raw;flameToneMapOwned(filtered,output,w,h,settings,stop);}
    else flameToneMapPixels(raw,output,settings,flameDensityLevels(raw,settings.whitePercentile));
}
template<int D,class T=DefaultType>
IFSStats runIFS(uint8_t* output,const uint32_t* palette,int last,
        const Expression* expressions,int count,int w,int h,int iterations,double xmin,double ymin,double dx,double dy,
        const double* cv,const double* zv,const OrbitSettings& settings,const IFSSettings& options,std::atomic<bool>& stop,
        std::vector<FlameRGB>* raw=nullptr,DensityProposal* proposal=nullptr,bool append=false){
    using H=Hypercomplex<D,T>;
    if(count<1||count>4)throw std::invalid_argument("one to four IFS expressions required");
    H pi(3.14159265358979323846),phi(1.6180339887498948482),e(2.71828182845904523536);
    VariableEntry<D,H> base[]={{"z",nullptr},{"c",nullptr},{"phi",&phi},{"pi",&pi},{"e",&e},{"it",nullptr},{"y",nullptr},{"x",nullptr}};
    double data[1]{};ArrayEntry arr[]={{"array",data,1}};
    std::vector<std::unique_ptr<Parser<D,H>>> programs;
    auto compile=[&](const char* text,size_t size){auto p=std::make_unique<Parser<D,H>>(text,size,base,8,arr,1);p->parse();if(!p->getBytecodeSize())throw std::invalid_argument("invalid IFS expression");return p;};
    for(int i=0;i<count;++i)programs.push_back(compile(expressions[i].expr,expressions[i].size));
    std::unique_ptr<Parser<D,H>> final;
    if(!options.finalExpression.empty())final=compile(options.finalExpression.c_str(),options.finalExpression.size());
    std::vector<double> cdf(count),col(count);double sum=0;
    if((!options.weights.empty()&&int(options.weights.size())!=count)||(!options.colors.empty()&&int(options.colors.size())!=count))throw std::invalid_argument("one weight/color per transform required");
    for(int i=0;i<count;++i){
        double p=options.weights.empty()?1:options.weights[i];col[i]=options.colors.empty()||options.colors[i]==-1?double(i+.5)/count:options.colors[i];
        if(!std::isfinite(p)||p<0||!std::isfinite(col[i])||col[i]<0||col[i]>1)throw std::invalid_argument("invalid transform weight/color");
        sum+=p;cdf[i]=sum;
    }
    if(!(sum>0)||!std::isfinite(sum))throw std::invalid_argument("invalid total weight");
    for(auto& p:cdf)p/=sum;
    std::vector<FlameRGB> local;auto& hist=raw?*raw:local;
    if(!append||hist.size()!=size_t(w)*h)hist.assign(size_t(w)*h,{});
    DensityProposal defaultProposal;auto& map=proposal?*proposal:defaultProposal;
    bool adaptive=settings.ifsSampling==2;
    const bool fixedC=settings.ifsUsesFixedC();
    int64_t chains=settings.ifsChains?settings.ifsChains:int64_t(w)*h*settings.samples;
    int64_t batch=adaptive?DensityProposal::batch:chains;
    uint64_t evaluations=0,plotted=0,invalid=0;
    int threads=1;
    #ifdef _OPENMP
    threads=omp_get_max_threads();
    #endif
    // Dense worker histograms are only worthwhile when their scan cost is amortized.
    const uint64_t orbitBudget=uint64_t(chains)*uint64_t(std::max(0,iterations-settings.burnIn));
    bool dense=!adaptive&&hist.size()<=size_t(64*1024*1024)/sizeof(FlameRGB)/size_t(threads)
        &&orbitBudget>=uint64_t(hist.size())*uint64_t(threads);
    for(int64_t start=0;start<chains&&!stop;start+=batch){
        #pragma omp parallel reduction(+:evaluations,plotted,invalid)
        {
            FlameAccumulator acc(hist,dense);
            std::array<double,DensityProposal::cells> hits{},trials{};
            H z,c,next,point,it,x,y;
            VariableEntry<D,H> vars[]={{"z",&z},{"c",&c},{"phi",&phi},{"pi",&pi},{"e",&e},{"it",&it},{"y",&y},{"x",&x}};
            #pragma omp for schedule(dynamic,64)
            for(int64_t s=start;s<std::min(chains,start+batch);++s){
                if(stop.load(std::memory_order_relaxed))continue;
                uint64_t index=uint64_t(s)+settings.chainOffset+uint64_t(w)*h*settings.sampleOffset;
                uint64_t rng=splitmix64(index^settings.seed);
                auto exprRng=orbitExpressionRNG(rng);
                auto finalRng=orbitExpressionRNG(rng^0xA0761D6478BD642FULL);
                auto random=[&](){rng=splitmix64(rng);return double(rng>>11)*0x1p-53;};
                double u=random(),v=random(),weight=1;int cell=0;
                if(adaptive){cell=map.choose(random());u=(cell%DensityProposal::side+u)/DensityProposal::side;v=(cell/DensityProposal::side+v)/DensityProposal::side;weight=map.weight(cell);}
                if(settings.ifsSampling==0)setHypercomplexValues<D,T>(fixedC,c,z,cv,xmin+u*w*dx,ymin+v*h*dy,zv);
                else if(!settings.ifsFlameDynamics)setHypercomplexValues<D,T>(true,c,z,cv,2*u-1,2*v-1,zv);
                else setHypercomplexValues<D,T>(fixedC,c,z,cv,-2.5+4*u,-2+4*v,zv);
                double color=random(),orbitColor=.5;uint64_t visible=0;
                for(int k=0;k<iterations;++k){
                    if((k&31)==0&&stop.load(std::memory_order_relaxed))break;
                    int mode=count==1?0:std::min(count-1,int(std::upper_bound(cdf.begin(),cdf.end(),random())-cdf.begin()));
                    it=H(k);x=H(z.v[0]);y=H(z.v[1]);
                    evaluateBytecode(next,programs[mode]->getBytecode(),programs[mode]->getBytecodeSize(),vars,arr,&exprRng);++evaluations;
                    if(!next.finite()){++invalid;break;}
                    z=next;color=(color+col[mode])*.5;
                    if(settings.ifsColor!=0){
                        double a=std::abs(double(z.v[0])),b=std::abs(double(z.v[1])),m=std::max(a,b);
                        double phase=.5;
                        if(m>0){double q=(b/m)/(a/m+b/m);phase=z.v[0]>=0?.5*q:1-.5*q;}
                        double magnitude=m/(1+m);if(m>1e100)magnitude=1;
                        double signal=.7*phase+.3*magnitude;
                        orbitColor+=.15*(signal-orbitColor);
                    }
                    if(k<settings.burnIn)continue;
                    point=z;
                    if(final){
                        x=H(z.v[0]);y=H(z.v[1]);
                        evaluateBytecode(point,final->getBytecode(),final->getBytecodeSize(),vars,arr,&finalRng);++evaluations;
                        if(!point.finite()){++invalid;continue;}
                    }
                    double fx=(double(point.v[0])-xmin)/dx,fy=(double(point.v[1])-ymin)/dy;
                    if(fx>=0&&fy>=0&&fx<w&&fy<h){
                        double hue=settings.ifsColor==0?color:settings.ifsColor==1?orbitColor:(count==1?.85:.45)*orbitColor+(count==1?.15:.55)*color;
                        acc.splat(w,h,fx,fy,flamePalette(palette,last,hue),weight);++plotted;++visible;
                    }
                }
                if(adaptive){hits[cell]+=visible;trials[cell]+=1;}
            }
            acc.flush();
            if(adaptive){
                #pragma omp critical
                {for(int i=0;i<DensityProposal::cells;++i){map.hits[i]+=hits[i];map.trials[i]+=trials[i];}}
            }
        }
        if(adaptive)map.update();
    }
    if(raw)flameToneMap(hist,output,w,h,settings,stop);
    else flameToneMapOwned(hist,output,w,h,settings,stop);
    return {evaluations,plotted,invalid};
}
