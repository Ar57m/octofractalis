#pragma once
#include <charconv>
#include <limits>
#include "fixed_math.h"
#include "parser.h"
#include <atomic>
#include <vector>
#include <array>

#include "render_settings.h"

#include "camera_tools.h"

#include "fixed_expression.h"

template<int D,int F>
void renderFixed(uint8_t* dst,const std::vector<uint32_t>& po,const std::vector<uint32_t>& pl,const std::string& expr,
                 const ExactSettings& e,int w,int h,int iterations,bool julia,bool fast,bool lake,bool ignore,std::atomic<bool>& stop,int aw=0,int ah=0,uint32_t seed=1,EscapePixel* escapePixels=nullptr){
    using S=BigFixed<F+2,F>;using H=FixedHyper<D,S>;
    S::error=false;
    auto camera=cameraStep(e.zoom,h);
    // No decimal floating conversion. Camera step is converted by its exact decimal expansion.
    S step=camera.template convert<S>(), sx=aw?(camera*FixedCamera(h)*FixedCamera(aw)/FixedCamera(ah)/FixedCamera(w)).template convert<S>():step, ox(e.x),oy(e.y),radius(e.radius);
    if(step.zero()||sx.zero()||radius<=S(0))throw std::invalid_argument("pixel step or radius outside fixed precision");
    S xmin=ox-sx*S(w)/S(2),ymin=oy-step*S(h)/S(2);
    if(S::error)throw std::invalid_argument("camera bounds outside fixed range");
    H c0,z0;for(int j=0;j<D;++j){c0.v[j]=S(e.c[j]);z0.v[j]=S(e.z[j]);}
    H constants[]={H(),H(),H(S("1.61803398874989484820458683436563811772030917980576286213544862270526046281890244970720720418939113748475408807538689175212663386222353693179318006076672635")),H(FixedMath<S>::pi()),H(FixedMath<S>::exp(S(1))),H(),H(),H()};
    const char* names[]={"z","c","phi","pi","e","it","y","x"};
    VariableEntry<D,H> entries[8];for(int j=0;j<8;++j)entries[j]={names[j],nullptr};
    double data[1]{};ArrayEntry arrays[]={{"array",data,1}};
    auto parser=std::make_unique<Parser<D,H>>(expr.c_str(),expr.size(),entries,8,arrays,1);parser->parse();
    auto code=parser->getBytecode();auto count=parser->getBytecodeSize();
    if(!count||S::error)throw std::invalid_argument("invalid fixed expression");
    for(size_t i=0;i<count;++i)if(!fixedSupported(code[i].op))throw std::invalid_argument("expression contains an operation not supported by fixed precision");
    const bool scaledRadius=radius<S("0.0001")||radius>S(100000000);
    const S radiusSq=scaledRadius?S():radius*radius;
    if(S::error)throw std::invalid_argument("escape radius is too large");
    uint64_t bad=0;
    #pragma omp parallel for schedule(dynamic) reduction(+:bad)
    for(int y=0;y<h;++y){
        if(stop.load(std::memory_order_relaxed))continue;
        for(int x=0;x<w;++x){
            if(stop.load(std::memory_order_relaxed))break;
            S::error=false;H vars[8];std::copy(std::begin(constants),std::end(constants),vars);
            vars[0]=z0;vars[1]=c0;auto& p=vars[julia?0:1];p.v[0]=xmin+sx*S(x);p.v[1]=ymin+step*S(y);
            vars[6]=H(y);vars[7]=H(x);auto rng=orbitExpressionRNG((uint64_t(y)*w+x)^seed);S mag;int it=0;bool escaped=false;
            for(;it<iterations&&!S::error;++it){
                if((it&31)==0&&stop.load(std::memory_order_relaxed))break;
                vars[5]=H(it);H next;auto previousRng=rng.state;fixedEvaluate(next,code,count,vars,nullptr,&rng);
                if(S::error)break;
                bool same=rng.state==previousRng&&next==vars[0];vars[0]=next;
                // A component beyond the radius already guarantees escape, without squaring large values.
                for(auto a:next.v)if(a>radius||a<-radius){escaped=true;break;}
                if(!escaped){
                    if(scaledRadius){using W=GuardFixed<S>;W::error=false;W ratio;auto r=radius.template convert<W>();for(auto a:next.v){auto t=a.template convert<W>()/r;ratio+=t*t;}escaped=ratio>=W(1);}
                    else{mag=next.normSq();escaped=mag>=radiusSq;}
                }
                if(escaped){++it;break;}if(fast&&same){++it;break;}
            }
            double norm=0;
            if(S::error){++bad;norm=std::numeric_limits<double>::quiet_NaN();}
            else for(auto a:vars[0].v)norm=std::hypot(norm,a.toDouble());
            if(escapePixels)escapePixels[size_t(y)*w+x]={norm,uint16_t(it),!escaped};
            update_output(dst,po.data(),pl.data(),norm,w,it,x,y,ignore||!escaped,int(po.size())-1,int(pl.size())-1,lake,false);
        }
    }
    if(bad)fprintf(stderr,"Fixed precision: %llu pixels exceeded range or hit an undefined operation (magenta).\n",(unsigned long long)bad);
}

template<int D,class S>
struct FixedProgram {
    using H=FixedHyper<D,S>;
    std::unique_ptr<Parser<D,H>> parser;
    FixedProgram(const std::string& expr){
        const char* names[]={"z","c","phi","pi","e","it","y","x"};
        VariableEntry<D,H> entries[8];for(int j=0;j<8;++j)entries[j]={names[j],nullptr};
        double data[1]{};ArrayEntry arrays[]={{"array",data,1}};
        parser=std::make_unique<Parser<D,H>>(expr.c_str(),expr.size(),entries,8,arrays,1);
        parser->parse();
        if(!parser->getBytecodeSize()||S::error)throw std::invalid_argument("invalid fixed expression");
        for(size_t i=0;i<parser->getBytecodeSize();++i)
            if(!fixedSupported(parser->getBytecode()[i].op))throw std::invalid_argument("operation unavailable at fixed precision");
    }
    H eval(const H* vars,ExpressionRNG* rng=nullptr)const{H r;fixedEvaluate(r,parser->getBytecode(),parser->getBytecodeSize(),vars,nullptr,rng);return r;}
};

template<class S> struct FixedProjection {
    S sx,sy,xmin,ymin,xmax,ymax;
    FixedProjection(const ExactSettings& e,int w,int h,int aw,int ah){
        auto step=cameraStep(e.zoom,h),stepX=aw?step*FixedCamera(h)*FixedCamera(aw)/FixedCamera(ah)/FixedCamera(w):step;
        sy=step.template convert<S>();sx=stepX.template convert<S>();
        xmin=S(e.x)-sx*S(w)/S(2);ymin=S(e.y)-sy*S(h)/S(2);
        xmax=xmin+sx*S(w);ymax=ymin+sy*S(h);
        if(S::error||FixedCamera::error||sx.zero()||sy.zero())throw std::invalid_argument("camera outside fixed range");
    }
    bool project(S x,S y,std::array<double,2>& p)const{
        if(x<xmin||x>=xmax||y<ymin||y>=ymax)return false;
        // Subtract the precise origin and divide before conversion to double.
        p={( (x-xmin)/sx ).toDouble(),((y-ymin)/sy).toDouble()};return !S::error;
    }
};

template<int D,int F>
void renderFixedDensity(uint8_t* dst,const std::vector<uint32_t>& palette,const std::string (&expr)[4],
        const ExactSettings& e,int w,int h,int iterations,bool julia,bool fast,std::atomic<bool>& stop,
        const OrbitSettings& settings,bool flame,int aw=0,int ah=0,std::vector<LightPixel>* shared=nullptr){
    using S=BigFixed<F+2,F>;using H=FixedHyper<D,S>;
    S::error=false;FixedProjection<S> camera(e,w,h,aw,ah);
    S radius(e.radius);if(radius<=S(0))throw std::invalid_argument("invalid escape radius");
    const bool scaledRadius=radius<S("0.0001")||radius>S(100000000);
    const S radiusSq=scaledRadius?S():radius*radius;
    H c0,z0;for(int j=0;j<D;++j){c0.v[j]=S(e.c[j]);z0.v[j]=S(e.z[j]);}
    H constants[]={H(),H(),H(S("1.61803398874989484820458683436563811772030917980576286213544862270526046281890244970720720418939113748475408807538689175212663386222353693179318006076672635")),H(FixedMath<S>::pi()),H(FixedMath<S>::exp(S(1))),H(),H(),H()};
    std::vector<FixedProgram<D,S>> programs;
    for(int i=0;i<(flame?4:1);++i)if(!expr[i].empty())programs.emplace_back(expr[i]);
    if(programs.empty()||S::error)throw std::invalid_argument("invalid fixed density expression");
    std::vector<LightPixel> local;auto& accum=shared?*shared:local;
    if(accum.size()!=size_t(w)*h)accum.assign(size_t(w)*h,{});
    const double A=flame&&settings.lightWorldSample?2.5:std::max({std::abs(camera.xmin.toDouble()),std::abs(camera.xmax.toDouble()),std::abs(camera.ymin.toDouble()),std::abs(camera.ymax.toDouble())});
    constexpr double pi=3.14159265358979323846;
    const int64_t samples=int64_t(w)*h*settings.samples;
    uint64_t invalid=0;
    #pragma omp parallel reduction(+:invalid)
    {
        std::vector<std::array<double,2>> points;points.reserve(iterations);
        #pragma omp for schedule(dynamic,16)
        for(int64_t k=0;k<samples;++k){
            if(stop.load(std::memory_order_relaxed))continue;
            S::error=false;
            int64_t pixel=k/settings.samples;int x=int(pixel%w),y=int(pixel/w),sample=int(k%settings.samples);
            uint64_t seed=flame?(uint64_t(y)*0x9E3779B97F4A7C15ULL^uint64_t(x)*0xBF58476D1CE4E5B9ULL^(uint64_t(sample)+settings.sampleOffset)*0x94D049BB133111EBULL):uint64_t(k)+uint64_t(w)*h*settings.sampleOffset;
            if(!flame&&settings.viewportSample)seed=uint64_t(pixel)*0xBF58476D1CE4E5B9ULL^(uint64_t(sample)+settings.sampleOffset)*0x94D049BB133111EBULL;
            if(flame&&settings.lightWorldSample)seed=uint64_t(pixel)+uint64_t(w)*h*(sample+settings.sampleOffset);
            auto key=splitmix64(seed^settings.seed);
            auto rng=orbitExpressionRNG(key);
            S rx=S::fromDouble(halton(uint32_t(key)+(flame?1u:0u),2)),ry=S::fromDouble(halton(uint32_t(key>>32)+(flame?1u:0u),3));
            S px,py;
            if(flame?!settings.lightWorldSample:settings.viewportSample){px=camera.xmin+camera.sx*(S(x)+rx);py=camera.ymin+camera.sy*(S(y)+ry);}
            else{px=S("-2.5")+S(4)*rx;py=S(-2)+S(4)*ry;}
            H vars[8];std::copy(std::begin(constants),std::end(constants),vars);vars[0]=z0;vars[1]=c0;
            auto& coordinate=vars[julia?0:1];coordinate.v[0]=px;coordinate.v[1]=py;
            vars[6]=H(py);vars[7]=H(px);
            if(S::error){++invalid;continue;}
            double energy=1,spectrum=0;
            if(flame){double norm=0;for(auto a:vars[julia?1:0].v)norm=std::hypot(norm,a.toDouble());spectrum=fract01(std::log1p(norm)*.371);}
            points.clear();bool escaped=false;int orbitLength=0;
            for(int it=0;it<iterations&&!S::error&&!stop.load(std::memory_order_relaxed);++it){
                auto z=vars[0];vars[5]=H(it);
                if(flame){vars[6]=H(z.v[1]);vars[7]=H(z.v[0]);}
                auto next=programs[size_t(it)%programs.size()].eval(vars,&rng);
                if(S::error)break;
                if(!flame){
                    vars[0]=next;
                    for(auto a:next.v)if(a>=radius||a<=-radius){escaped=true;break;}
                    if(!escaped&&!scaledRadius)escaped=next.normSq()>=radiusSq;
                    else if(!escaped){
                        using W=GuardFixed<S>;W::error=false;W q;auto r=radius.template convert<W>();
                        for(auto a:next.v){auto t=a.template convert<W>()/r;q+=t*t;}
                        if(W::error){S::fail();break;}escaped=q>=W(1);
                    }
                    if(escaped)break;
                    if(it>=settings.burnIn)++orbitLength;
                    std::array<double,2> p;if(it>=settings.burnIn&&camera.project(next.v[0],next.v[1],p))points.push_back(p);
                    continue;
                }
                H delta=next-z;
                double ds=0;for(auto v:delta.v)ds=std::hypot(ds,v.toDouble());
                double distance=2*pi*std::max(ds,1e-14);
                double feedback=(pi/3.5)*(A-distance)/(A+distance);
                if(S::error||!std::isfinite(feedback))break;
                H mid=z+delta.scale(S::fromDouble(feedback));
                H d=mid-z;double vx=d.v[0].toDouble(),vy=d.v[1].toDouble();
                double segmentActual=std::hypot(vx,vy),segment=std::max(segmentActual,1e-14),imag=0;
                for(int j=1;j<D;++j)imag=std::hypot(imag,mid.v[j].toDouble());
                double angle=imag==0?0:std::atan2(imag,mid.v[0].toDouble()),angle01=fract01((angle+pi)/(2*pi));
                double r=std::hypot(mid.v[0].toDouble(),mid.v[1].toDouble());
                double shell=1+.35*(2*angle01-1),surface=1/(1+std::abs(r-shell)*10);
                double nx=r>1e-14?mid.v[0].toDouble()/r:0,ny=r>1e-14?mid.v[1].toDouble()/r:0;
                double incidence=std::clamp(std::abs((vx*nx+vy*ny)/segment),0.,1.);
                double refraction=std::clamp(.20+surface*(.30+incidence*.40),0.,1.);
                double t=std::clamp(.50+(surface-.5)*.34,.18,.82),scatter=refraction*(.25+.75*incidence);
                H hit=z+d.scale(S::fromDouble(t));
                double scatterLength=camera.sy.toDouble()<1e-14?segmentActual:segment;
                hit.v[0]+=S::fromDouble(nx*scatter*scatterLength*.18);hit.v[1]+=S::fromDouble(ny*scatter*scatterLength*.18);
                if(S::error)break;
                double beam=.30+surface*.45+incidence*.25,local=fract01(spectrum*.78+angle01*.17+incidence*.11+double(it%programs.size())*.031);
                std::array<double,2> p;
                if(it>=settings.burnIn&&energy*beam>1e-8&&camera.project(hit.v[0],hit.v[1],p))
                    accumulate_light(p[0],p[1],energy*beam,local,accum.data(),w,h);
                spectrum=fract01(spectrum*.91+local*.09);energy*=.90+surface*.055+incidence*.025;vars[0]=mid;
                if(energy<.012||(fast&&(mid==z||(camera.sy.toDouble()>=1e-9&&segment<1e-9))))break;
            }
            if(S::error){++invalid;continue;}
            if(!flame&&escaped&&!points.empty()){
                // Color uses the orbit lifetime, not the number of on-screen points.
                double color=std::clamp(double(orbitLength)/iterations,0.,.999999);
                for(auto p:points)accumulate_light(p[0],p[1],1,color,accum.data(),w,h);
            }
        }
    }
    if(shared&&settings.filter){auto filtered=accum;filterDensity(filtered,w,h,settings.filter,stop);update_output_light(dst,filtered.data(),w,h,palette.data(),int(palette.size())-1,settings);}
    else{filterDensity(accum,w,h,settings.filter,stop);update_output_light(dst,accum.data(),w,h,palette.data(),int(palette.size())-1,settings);}
    if(invalid&&!stop)fprintf(stderr,"Fixed density: %llu / %lld trajectories hit invalid arithmetic or exceeded range.\n",(unsigned long long)invalid,(long long)samples);
}
