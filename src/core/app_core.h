#pragma once
#include <cstring>
#include "state_io.h"
#include "palette.h"
#include "runtime.h"
#include "fractal_interface.h"
#include "fixed_render.h"
#include "ifs.h"

inline void ValidateRenderRequest(int w,int h,const AppState& s,const std::vector<uint32_t>& pO,const std::vector<uint32_t>& pL){
    if(w<=0||h<=0||w>16384||h>16384||uint64_t(w)*h>67108864||s.iterations<1||s.iterations>65535||pO.size()<2||pL.size()<2)throw std::invalid_argument("invalid render dimensions, iterations or palette");
    if(s.mode!=2&&s.mode!=4&&s.mode!=8)throw std::invalid_argument("invalid dimensionality");
    if(s.nativeBits!=32&&s.nativeBits!=64)throw std::invalid_argument("invalid native precision");
    if(s.aspectWidth<0||s.aspectHeight<0||s.aspectWidth>16384||s.aspectHeight>16384||((s.aspectWidth==0)!=(s.aspectHeight==0)))throw std::invalid_argument("invalid camera aspect");
    if(s.render_type!=RenderType::Normal&&(s.orbit.filter<0||s.orbit.filter>2||s.orbit.samples<1||s.orbit.samples>1024||s.orbit.burnIn<0||s.orbit.burnIn>=s.iterations||!std::isfinite(s.orbit.gamma)||s.orbit.gamma<=0||!std::isfinite(s.orbit.exposure)||s.orbit.exposure<=0))throw std::invalid_argument("invalid orbit settings");
    if(s.render_type==RenderType::IFS && (s.exact.fractionBits||s.orbit.ifsChains<0||s.orbit.ifsChains>100000000||s.orbit.ifsColor<0||s.orbit.ifsColor>2||s.orbit.ifsSampling<0||s.orbit.ifsSampling>2||!(s.orbit.whitePercentile>=.5&&s.orbit.whitePercentile<=1)||!(s.orbit.vibrancy>=0&&s.orbit.vibrancy<=1)))throw std::invalid_argument("invalid IFS settings / native precision required");
    if(int(s.render_type)>int(RenderType::IFS))throw std::invalid_argument("invalid render type");
    if(s.exact.fractionBits!=0&&s.exact.fractionBits!=128&&s.exact.fractionBits!=256&&s.exact.fractionBits!=512)throw std::invalid_argument("unsupported precision");
}
struct RenderThreadLimit {
#ifdef _OPENMP
    int previous=omp_get_max_threads();
    explicit RenderThreadLimit(int threads){if(threads>0)omp_set_num_threads(std::min(threads,omp_get_num_procs()));}
    ~RenderThreadLimit(){omp_set_num_threads(previous);}
#else
    explicit RenderThreadLimit(int){}
#endif
};

#if defined(OCTO_SEPARATE_ENGINE) && !defined(OCTO_ENGINE_IMPLEMENTATION)
void RenderImage(uint8_t* output,const std::vector<uint32_t>& pO,const std::vector<uint32_t>& pL,int w,int h,const AppState& s,std::atomic<bool>& stop,std::vector<LightPixel>* density=nullptr,std::vector<FlameRGB>* ifsDensity=nullptr,DensityProposal* proposal=nullptr,EscapePixel* escapePixels=nullptr);
#else
#ifndef OCTO_ENGINE_IMPLEMENTATION
inline
#endif
void RenderImage(uint8_t* output,const std::vector<uint32_t>& pO,const std::vector<uint32_t>& pL,int w,int h,const AppState& s,std::atomic<bool>& stop,std::vector<LightPixel>* density
#ifndef OCTO_ENGINE_IMPLEMENTATION
    =nullptr
#endif
    ,std::vector<FlameRGB>* ifsDensity
#ifndef OCTO_ENGINE_IMPLEMENTATION
    =nullptr
#endif
    ,DensityProposal* proposal
#ifndef OCTO_ENGINE_IMPLEMENTATION
    =nullptr
#endif
    ,EscapePixel* escapePixels
#ifndef OCTO_ENGINE_IMPLEMENTATION
    =nullptr
#endif
    ){
    RenderThreadLimit threadScope(s.cpuThreads);
    ValidateRenderRequest(w,h,s,pO,pL);
    std::string expr[4];for(int i=0;i<4;++i){for(unsigned char c:s.expressionStorage[i])if(!std::isspace(c))expr[i]+=char(c);if(expr[i].size()>=MAX_EXPR_SIZE)throw std::invalid_argument("expression too long");}
    if(s.exact.fractionBits){
        auto e=exactValues(s);
        auto run=[&]<int D,int F>(){
            if(s.render_type==RenderType::Normal)renderFixed<D,F>(output,pO,pL,expr[0],e,w,h,s.iterations,s.isJulia,s.fastMode,s.showLake,s.ignore_it,stop,s.aspectWidth,s.aspectHeight,s.orbit.seed,escapePixels);
            else renderFixedDensity<D,F>(output,pO,expr,e,w,h,s.iterations,s.isJulia,s.fastMode,stop,s.orbit,s.render_type==RenderType::Flame,s.aspectWidth,s.aspectHeight,density);
        };
        auto precision=[&]<int D>(){switch(e.fractionBits){
            case 128:run.template operator()<D,4>();break;
            case 256:run.template operator()<D,8>();break;
            case 512:run.template operator()<D,16>();break;
            default:throw std::invalid_argument("unsupported precision");}};
        if(s.mode==2)precision.template operator()<2>();else if(s.mode==4)precision.template operator()<4>();else precision.template operator()<8>();return;
    }
    if(!std::isfinite(s.zoom)||s.zoom<=0||!std::isfinite(s.offsetX)||!std::isfinite(s.offsetY)||!std::isfinite(s.escapeRadius)||s.escapeRadius<=0)throw std::invalid_argument("invalid camera");
    double denominator=h*s.zoom;
    double sy=std::isfinite(denominator)?4.0/denominator:(4.0/h)/s.zoom;
    double sx=s.aspectWidth?sy*(double(h)*s.aspectWidth)/(double(w)*s.aspectHeight):sy;
    double xm=s.offsetX-w*sx/2,ym=s.offsetY-h*sy/2;
    if(!std::isfinite(sx)||sx<=0||!std::isfinite(sy)||sy<=0||!std::isfinite(xm)||!std::isfinite(ym))throw std::invalid_argument("camera outside native range");
    double cv[8]{},zv[8]{},data[1]{};for(int i=0;i<s.mode;++i){cv[i]=s.juliaC[i];zv[i]=s.zInit[i];}
    Expression expressions[4];int n=0;for(auto& v:expr)if(!v.empty())expressions[n++]=Expression(v.c_str());
    auto run=[&]<int D,class T>(){
        if(s.render_type==RenderType::Normal)runFractalCPU<D,T>(output,pO.data(),pL.data(),expr[0].c_str(),expr[0].size(),w,h,s.iterations,xm,ym,sx,sy,cv,s.escapeRadius,s.fastMode,s.isJulia,s.showLake,s.ignore_it,stop,int(pO.size())-1,int(pL.size())-1,zv,data,1,s.orbit.seed,escapePixels);
        else if(s.render_type==RenderType::Flame)runFractalFlameCPU<D,T>(output,pO.data(),expressions,n,w,h,s.iterations,xm,ym,sx,sy,cv,s.escapeRadius*s.escapeRadius,s.fastMode,s.isJulia,stop,int(pO.size())-1,zv,data,1,s.orbit,density);
        else if(s.render_type==RenderType::IFS){IFSSettings options;
            for(int i=0;i<4;++i)if(!expr[i].empty()){options.weights.push_back(s.orbit.ifsWeights[i]);options.colors.push_back(s.orbit.ifsColors[i]);}
            for(unsigned char ch:s.orbit.ifsFinal)if(!std::isspace(ch))options.finalExpression+=char(ch);
            if(options.finalExpression.size()>=MAX_EXPR_SIZE)throw std::invalid_argument("IFS final expression too long");
            runIFS<D,T>(output,pO.data(),int(pO.size())-1,expressions,n,w,h,s.iterations,xm,ym,sx,sy,cv,zv,s.orbit,options,stop,ifsDensity,proposal,ifsDensity!=nullptr);}
        else if(s.render_type==RenderType::Buddhabrot)runBuddhabrot<D,T>(output,pO.data(),int(pO.size())-1,expr[0],w,h,s.iterations,xm,ym,sx,cv,zv,s.escapeRadius,s.isJulia,stop,s.orbit,sy,density,proposal);
        else throw std::invalid_argument("invalid render type");
    };
    auto dim=[&]<class T>(){if(s.mode==2)run.template operator()<2,T>();else if(s.mode==4)run.template operator()<4,T>();else run.template operator()<8,T>();};
    if(s.nativeBits==32)dim.template operator()<float>();else dim.template operator()<double>();

}

#endif

inline void SavePNGThread(std::vector<uint32_t> pO,std::vector<uint32_t> pL,int w,int h,const AppState& s,RuntimeState& g_runtime_,const std::string& path_){
    auto start=std::chrono::steady_clock::now();
    try{
        if(w<=0||h<=0||w>16384||h>16384||uint64_t(w)*h>67108864)throw std::invalid_argument("invalid render size");
        std::vector<uint8_t> rgba(size_t(w)*h*4);
        RenderImage(rgba.data(),pO,pL,w,h,s,g_runtime_.saveStopFlag,nullptr,nullptr,nullptr,nullptr);
        if(!g_runtime_.saveStopFlag.load(std::memory_order_relaxed)){
            g_runtime_.lastGenTime=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            std::string filePath=MakeTimestampFilename(path_);
            AppState saved=s;
            if(!saved.aspectWidth){saved.aspectWidth=s.renderWidth;saved.aspectHeight=s.renderHeight;}
            saved.renderWidth=w;saved.renderHeight=h;saved.renderResMultiplier=1;
            std::string myJson=SaveState(saved,filePath);
            if(!save_png_with_json(filePath,rgba,w,h,myJson))throw std::runtime_error("PNG save failed");
            g_runtime_.saveTask.filename=std::move(filePath);
        }
    }catch(const std::exception& e){
        fprintf(stderr,"Render/save error: %s\n",e.what());
        g_runtime_.setError(e.what());
        g_runtime_.saveStopFlag.store(true);
    }
    g_runtime_.saveTask.active=false;
}
