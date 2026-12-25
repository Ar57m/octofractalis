#pragma once
#include <array>
#include "render_settings.h"
#include "density_sampling.h"
static inline double fract01(double x) {
    return x - std::floor(x);
}

static inline uint64_t splitmix64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

static inline double halton(uint32_t index, uint32_t base) {
    double f = 1.0;
    double r = 0.0;
    while (index > 0) {
        f /= static_cast<double>(base);
        r += f * static_cast<double>(index % base);
        index /= base;
    }
    return r;
}






struct Expression {
    const char* expr=nullptr; size_t size=0;
    Expression()=default;
    explicit Expression(const char* p):expr(p),size(p?std::strlen(p):0){}
};
struct LightPixel {
    float energy;
    float spectrum;
};

static inline void accumulate_light(
    double fx,
    double fy,
    double energy,
    double spectrum,
    LightPixel* accum,
    int width,
    int height)
{
    if (!std::isfinite(fx) || !std::isfinite(fy) || !std::isfinite(energy) || !std::isfinite(spectrum) || fx < 0 || fy < 0 || fx >= width || fy >= height) return;
    int cx = static_cast<int>(fx);
    int cy = static_cast<int>(fy);

    double u = fx - cx;
    double v = fy - cy;

    float w00 = static_cast<float>((1.0 - u) * (1.0 - v) * energy);
    float w10 = static_cast<float>(u * (1.0 - v) * energy);
    float w01 = static_cast<float>((1.0 - u) * v * energy);
    float w11 = static_cast<float>(u * v * energy);

    float s = static_cast<float>(spectrum);

    auto add = [&](int px, int py, float w) {
        if (static_cast<unsigned>(px) >= static_cast<unsigned>(width) ||
            static_cast<unsigned>(py) >= static_cast<unsigned>(height))
            return;

        const int idx = py * width + px;

        #pragma omp atomic
        accum[idx].energy += w;

        #pragma omp atomic
        accum[idx].spectrum += s * w;
    };

    add(cx,     cy,     w00);
    add(cx + 1, cy,     w10);
    add(cx,     cy + 1, w01);
    add(cx + 1, cy + 1, w11);
}

// Optional separable binomial density filter. Blur energy and color numerator together.
inline void filterDensity(std::vector<LightPixel>& accum,int w,int h,int passes,std::atomic<bool>& stop){
    if(passes<=0)return;
    std::vector<LightPixel> temp(accum.size());
    for(int pass=0;pass<passes&&!stop.load();++pass){
        #pragma omp parallel for schedule(static)
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            size_t i=size_t(y)*w+x,l=size_t(y)*w+std::max(0,x-1),r=size_t(y)*w+std::min(w-1,x+1);
            temp[i]={(accum[l].energy+2*accum[i].energy+accum[r].energy)*0.25f,(accum[l].spectrum+2*accum[i].spectrum+accum[r].spectrum)*0.25f};
        }
        #pragma omp parallel for schedule(static)
        for(int y=0;y<h;++y)for(int x=0;x<w;++x){
            size_t i=size_t(y)*w+x,t=size_t(std::max(0,y-1))*w+x,b=size_t(std::min(h-1,y+1))*w+x;
            accum[i]={(temp[t].energy+2*temp[i].energy+temp[b].energy)*0.25f,(temp[t].spectrum+2*temp[i].spectrum+temp[b].spectrum)*0.25f};
        }
    }
}
static inline void update_output_light(
    uint8_t* output,
    const LightPixel* accum,
    int width,
    int height,
    const uint32_t* palette,
    int palette_last, const OrbitSettings& settings)
{
    const int pixel_count = width * height;

    float max_energy = 1.0f;

    for (int i = 0; i < pixel_count; ++i) {
        if (accum[i].energy > max_energy)
            max_energy = accum[i].energy;
    }

    const double log_peak =
        std::log1p(static_cast<double>(max_energy));

    const double inv_log_peak =
        1.0 / (log_peak > 0.0 ? log_peak : 1.0);

    #pragma omp parallel for schedule(static)
    for (int i = 0; i < pixel_count; ++i) {

        uint8_t* dst = output + (i << 2);

        const double energy =
            static_cast<double>(accum[i].energy);

        if (energy <= 0.0) {
            dst[0] = 0;
            dst[1] = 0;
            dst[2] = 0;
            dst[3] = 255;
            continue;
        }

        double spectrum =
            static_cast<double>(accum[i].spectrum) / energy;

        spectrum = fract01(spectrum);

        double light =
            std::log1p(energy) * inv_log_peak;

        light = std::clamp(light, 0.0, 1.0);

        light = std::pow(std::clamp(light * settings.exposure, 0.0, 1.0), settings.gamma);

        double glow =
            1.0 - std::exp(-energy * 0.045);

        light =
            light * 0.72 +
            glow * 0.28;

        light = std::clamp(light, 0.0, 1.0);

        double white =
            std::pow(light, 3.0);

        const int palette_count = palette_last + 1;

        if (palette_count <= 0) {
            dst[0] = 255;
            dst[1] = 255;
            dst[2] = 255;
            dst[3] = 255;
            continue;
        }

        double p =
            spectrum *
            static_cast<double>(palette_count);

        int idx1 =
            static_cast<int>(p);

        if (idx1 >= palette_count)
            idx1 = palette_count - 1;

        int idx2 = idx1 + 1;

        if (idx2 >= palette_count)
            idx2 = 0;

        double t =
            p - static_cast<double>(idx1);

        const uint32_t c1 = palette[idx1];
        const uint32_t c2 = palette[idx2];

        double r =
            static_cast<double>((c1 >> 16) & 0xFF) * (1.0 - t) +
            static_cast<double>((c2 >> 16) & 0xFF) * t;

        double g =
            static_cast<double>((c1 >> 8) & 0xFF) * (1.0 - t) +
            static_cast<double>((c2 >> 8) & 0xFF) * t;

        double b =
            static_cast<double>(c1 & 0xFF) * (1.0 - t) +
            static_cast<double>(c2 & 0xFF) * t;

        r = r * light + 255.0 * white * 0.22;
        g = g * light + 255.0 * white * 0.22;
        b = b * light + 255.0 * white * 0.22;

        dst[0] =
            static_cast<uint8_t>(std::clamp(r, 0.0, 255.0));

        dst[1] =
            static_cast<uint8_t>(std::clamp(g, 0.0, 255.0));

        dst[2] =
            static_cast<uint8_t>(std::clamp(b, 0.0, 255.0));

        dst[3] = 255;
    }
}

// Experimental light-transport style: cycle expressions, feedback toward each result,
// and splat light at a refracted point on the orbit segment.
template<int Dim,class T=DefaultType>
void runFractalFlameCPU(uint8_t* output,const uint32_t* palette,const Expression* expressions,int count,
    uint16_t w,uint16_t h,uint16_t iterations,double xmin,double ymin,double dx,double dy,
    const double* cv,double /*radiusSq*/,bool fast,bool julia,std::atomic<bool>& stop,
    int paletteLast,const double* zv,double* input,uint32_t arraySize,const OrbitSettings& settings,std::vector<LightPixel>* shared=nullptr){
    using H=Hypercomplex<Dim,T>;
    constexpr double piValue=3.14159265358979323846;
    H pi(piValue),phi(1.61803398874989484820),e(2.71828182845904523536);
    ArrayEntry arr[]={{"array",input,arraySize}};
    VariableEntry<Dim,H> base[]={{"z",nullptr},{"c",nullptr},{"phi",&phi},{"pi",&pi},{"e",&e},{"it",nullptr},{"y",nullptr},{"x",nullptr}};
    std::vector<std::unique_ptr<Parser<Dim,H>>> parsers;
    for(int i=0;i<count;++i){
        if(!expressions[i].size)continue;
        auto p=std::make_unique<Parser<Dim,H>>(expressions[i].expr,expressions[i].size,base,8,arr,1);
        p->parse();if(!p->getBytecodeSize())throw std::invalid_argument("invalid Flame expression");
        parsers.push_back(std::move(p));
    }
    if(parsers.empty())throw std::invalid_argument("no Flame expressions");
    std::vector<LightPixel> local;auto& accum=shared?*shared:local;
    if(accum.size()!=size_t(w)*h)accum.assign(size_t(w)*h,{});
    const double A=settings.lightWorldSample?2.5:std::max({std::abs(xmin),std::abs(xmin+w*dx),std::abs(ymin),std::abs(ymin+h*dy)});
    #pragma omp parallel
    {
        H z,c,next,mid,hit,it,xh,yh;
        VariableEntry<Dim,H> vars[]={{"z",&z},{"c",&c},{"phi",&phi},{"pi",&pi},{"e",&e},{"it",&it},{"y",&yh},{"x",&xh}};
        #pragma omp for schedule(dynamic)
        for(int y=0;y<h;++y){
            if(stop.load(std::memory_order_relaxed))continue;
            for(int x=0;x<w&&!stop.load(std::memory_order_relaxed);++x){
                for(int s=0;s<settings.samples&&!stop.load(std::memory_order_relaxed);++s){
                    uint64_t seed=uint64_t(y)*0x9E3779B97F4A7C15ULL^uint64_t(x)*0xBF58476D1CE4E5B9ULL^(uint64_t(s)+settings.sampleOffset)*0x94D049BB133111EBULL;
                    uint64_t key=splitmix64(seed^settings.seed);
                    if(settings.lightWorldSample){
                        key=splitmix64((uint64_t(y)*w+x+uint64_t(w)*h*(s+settings.sampleOffset))^settings.seed);
                        setHypercomplexValues<Dim,T>(julia,c,z,cv,-2.5+4*halton(uint32_t(key)+1u,2),-2+4*halton(uint32_t(key>>32)+1u,3),zv);
                    }else setHypercomplexValues<Dim,T>(julia,c,z,cv,xmin+(x+halton(uint32_t(key)+1u,2))*dx,ymin+(y+halton(uint32_t(key>>32)+1u,3))*dy,zv);
                    if(!z.finite()||!c.finite())continue;
                    double energy=1.0,spectrum=fract01(std::log1p(H::mag(julia?c:z))*0.371);
                    for(int k=0;k<iterations&&!stop.load(std::memory_order_relaxed);++k){
                        it=H(k);xh=H(z.v[0]);yh=H(z.v[1]);size_t mode=size_t(k)%parsers.size();
                        auto& p=*parsers[mode];evaluateBytecode(next,p.getBytecode(),p.getBytecodeSize(),vars,arr);
                        if(!next.finite())break;
                        double ds=0;for(int j=0;j<Dim;++j){double d=next.v[j]-z.v[j];ds+=d*d;}
                        double distance=2*piValue*std::sqrt(std::max(ds,1e-28));
                        if(!std::isfinite(distance))break;
                        double feedback=(piValue/3.5)*(A-distance)/(A+distance);
                        H::lerp(mid,z,next,T(feedback));
                        if(!mid.finite())break;
                        double vx=mid.v[0]-z.v[0],vy=mid.v[1]-z.v[1];
                        double segment=std::sqrt(std::max(vx*vx+vy*vy,1e-28));
                        T imag;H::imag_mag(imag,mid);
                        // Unsigned polar angle for Light Flame.
                        double angle=imag==0?0:std::atan2(double(imag),double(mid.v[0]));
                        double angle01=fract01((angle+piValue)/(2*piValue));
                        double radius=std::hypot(double(mid.v[0]),double(mid.v[1]));
                        if(!std::isfinite(radius)||!std::isfinite(segment))break;
                        double shell=1+0.35*(2*angle01-1),surface=1/(1+std::abs(radius-shell)*10);
                        double nx=radius>1e-14?mid.v[0]/radius:0,ny=radius>1e-14?mid.v[1]/radius:0;
                        double incidence=std::clamp(std::abs((vx*nx+vy*ny)/segment),0.0,1.0);
                        double refraction=std::clamp(0.20+surface*(0.30+incidence*0.40),0.0,1.0);
                        double t=std::clamp(0.50+(surface-0.5)*0.34,0.18,0.82);
                        H::lerp(hit,z,mid,T(t));
                        double scatter=refraction*(0.25+0.75*incidence);
                        hit.v[0]+=nx*scatter*segment*0.18;hit.v[1]+=ny*scatter*segment*0.18;
                        if(!hit.finite())break;
                        double beam=0.30+surface*0.45+incidence*0.25;
                        double local=fract01(spectrum*0.78+angle01*0.17+incidence*0.11+double(mode)*0.031);
                        if(k>=settings.burnIn&&energy*beam>1e-8)accumulate_light((hit.v[0]-xmin)/dx,(hit.v[1]-ymin)/dy,energy*beam,local,accum.data(),w,h);
                        spectrum=fract01(spectrum*0.91+local*0.09);energy*=0.90+surface*0.055+incidence*0.025;z=mid;
                        if(energy<0.012||(fast&&segment<1e-9))break;
                    }
                }
            }
        }
    }
    if(shared&&settings.filter){auto filtered=accum;filterDensity(filtered,w,h,settings.filter,stop);update_output_light(output,filtered.data(),w,h,palette,paletteLast,settings);}
    else{filterDensity(accum,w,h,settings.filter,stop);update_output_light(output,accum.data(),w,h,palette,paletteLast,settings);}
}

// Escaping orbits only (Buddhabrot-style). Sample the canonical plane independently of the viewport.
template<int Dim,class T=DefaultType>
void runBuddhabrot(uint8_t* output,const uint32_t* palette,int palette_last,const std::string& expr,
    int w,int h,int iterations,double xmin,double ymin,double step,const double* cv,const double* zv,
    double radius,bool julia,std::atomic<bool>& stop,const OrbitSettings& settings,double stepY=0,std::vector<LightPixel>* shared=nullptr,DensityProposal* proposal=nullptr){
    if(stepY==0)stepY=step;
    using H=Hypercomplex<Dim,T>;
    H z,c,pi(3.14159265358979323846),phi(1.61803398874989484820),e(2.71828182845904523536),it,x,y;
    VariableEntry<Dim,H> base[]={{"z",&z},{"c",&c},{"phi",&phi},{"pi",&pi},{"e",&e},{"it",&it},{"y",&y},{"x",&x}};
    double data[1]{};ArrayEntry arr[]={{"array",data,1}};
    Parser<Dim,H> parser(expr.c_str(),expr.size(),base,8,arr,1);parser.parse();
    if(!parser.getBytecodeSize())throw std::invalid_argument("invalid orbit expression");
    std::vector<LightPixel> local;auto& accum=shared?*shared:local;
    if(accum.size()!=size_t(w)*h)accum.assign(size_t(w)*h,{});
    const int64_t samples=int64_t(w)*h*settings.samples;
    DensityProposal localProposal;auto& map=proposal?*proposal:localProposal;
    bool adaptive=settings.adaptiveBuddha&&!settings.viewportSample;
    int64_t batch=adaptive?DensityProposal::batch:samples;
    for(int64_t start=0;start<samples&&!stop;start+=batch){
    #pragma omp parallel
    {
        H z,c,it,x,y,next;
        VariableEntry<Dim,H> vars[]={{"z",&z},{"c",&c},{"phi",&phi},{"pi",&pi},{"e",&e},{"it",&it},{"y",&y},{"x",&x}};
        std::vector<std::array<double,2>> points;points.reserve(iterations);
        std::array<double,DensityProposal::cells> hits{},trials{};
        #pragma omp for schedule(dynamic,64)
        for(int64_t s=start;s<std::min(samples,start+batch);++s){
            if(stop.load(std::memory_order_relaxed))continue;
            uint64_t index=uint64_t(s)+uint64_t(w)*h*settings.sampleOffset;
            if(settings.viewportSample)index=uint64_t(s/settings.samples)*0xBF58476D1CE4E5B9ULL^(uint64_t(s%settings.samples)+settings.sampleOffset)*0x94D049BB133111EBULL;
            uint64_t key=splitmix64(index^settings.seed);
            double sx=-2.5+4.0*halton(uint32_t(key),2),sy=-2.0+4.0*halton(uint32_t(key>>32),3);
            int cell=0;double weight=1;
            if(adaptive){cell=map.choose(double(splitmix64(key)>>11)*0x1p-53);weight=map.weight(cell);sx=-2.5+4*(cell%DensityProposal::side+halton(uint32_t(key),2))/DensityProposal::side;sy=-2+4*(cell/DensityProposal::side+halton(uint32_t(key>>32),3))/DensityProposal::side;}
            if(settings.viewportSample){int64_t p=s/settings.samples;sx=xmin+(p%w+halton(uint32_t(key),2))*step;sy=ymin+(p/w+halton(uint32_t(key>>32),3))*stepY;}
            setHypercomplexValues<Dim,T>(julia,c,z,cv,sx,sy,zv);points.clear();bool escaped=false;
            x=H(sx);y=H(sy);
            for(int k=0;k<iterations;++k){
                if((k&31)==0&&stop.load(std::memory_order_relaxed))break;
                it=H(k);evaluateBytecode(next,parser.getBytecode(),parser.getBytecodeSize(),vars,arr);z=next;
                T mag;H::mag_squared(mag,z);
                if(!std::isfinite(mag)&&!z.finite())break;
                if(z.escapedRadius(radius,mag)){escaped=true;break;}
                if(k>=settings.burnIn)points.push_back({double(z.v[0]),double(z.v[1])});
            }
            uint64_t visible=0;
            if(escaped&&!points.empty()){
                double spectrum=std::clamp(double(points.size())/iterations,0.0,0.999999);
                for(auto p:points){double px=(p[0]-xmin)/step,py=(p[1]-ymin)/stepY;
                    if(adaptive&&px>=0&&px<w&&py>=0&&py<h)++visible;
                    accumulate_light(px,py,weight,spectrum,accum.data(),w,h);}
            }
            if(adaptive){hits[cell]+=visible;trials[cell]+=1;}
        }
        if(adaptive){
            #pragma omp critical
            {for(int i=0;i<DensityProposal::cells;++i){map.hits[i]+=hits[i];map.trials[i]+=trials[i];}}
        }
    }
    if(adaptive)map.update();
    }
    if(shared&&settings.filter){auto filtered=accum;filterDensity(filtered,w,h,settings.filter,stop);update_output_light(output,filtered.data(),w,h,palette,palette_last,settings);}
    else{filterDensity(accum,w,h,settings.filter,stop);update_output_light(output,accum.data(),w,h,palette,palette_last,settings);}
}
