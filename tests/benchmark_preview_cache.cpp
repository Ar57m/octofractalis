#define STB_IMAGE_IMPLEMENTATION
#include "app/preview_cache.h"
#include "app/memory_policy.h"
#include <iostream>
#include <fstream>
#include <iomanip>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

using namespace octo_preview;
static Frame renderThreaded(Cache* cache,AppState s,int w,int h,const std::vector<uint32_t>& p,const std::vector<uint32_t>& q){
    Frame result;std::exception_ptr error;std::atomic<bool> stop=false;
    std::thread([&]{
        try{render(s,w,h,p,q,stop,cache,[&](Frame frame){result=std::move(frame);});}
        catch(...){error=std::current_exception();}
    }).join();
    if(error)std::rethrow_exception(error);
    if(!result.complete||!result.pixels)throw std::runtime_error("missing complete frame");
    return result;
}
static size_t rssKiB(){
#if defined(__linux__)
    std::ifstream f("/proc/self/status");std::string line;
    while(std::getline(f,line))if(line.starts_with("VmRSS:")){
        return std::strtoull(line.c_str()+6,nullptr,10);
    }
#endif
    return 0;
}
static size_t liveKiB(){
#if defined(__GLIBC__)
#if __GLIBC_PREREQ(2,33)
    auto m=mallinfo2();return (m.uordblks+m.hblkhd)/1024;
#endif
#endif
    return 0;
}
int main(int argc,char** argv){
    octo_memory::configureViewer();
    int rounds=argc>1?std::clamp(atoi(argv[1]),1,1000):12;
    int threads=argc>2?std::clamp(atoi(argv[2]),1,64):6;
    AppState s;s.cpuThreads=threads;s.iterations=96;s.orbit.samples=2;s.orbit.burnIn=2;s.orbit.ifsChains=32768;
    s.expressionStorage[0]="z*z+c";s.orbit.filter=1;
    std::vector<uint32_t> outside{0x102030,0xabcdee,0xffbb66,0x224477},lake{0,0xffffff};
    Cache c;
    std::cout<<std::fixed<<std::setprecision(3);
    const char* names[]={"Normal","Light Flame","Buddhabrot","IFS"};
    auto median=[](std::array<double,5> a){std::sort(a.begin(),a.end());return a[2];};
    for(auto type:{RenderType::Normal,RenderType::Flame,RenderType::Buddhabrot,RenderType::IFS}){
        s.render_type=type;
        std::array<double,5> uncached{},cold{},recolorTime{},hit{};
        for(int i=0;i<5;++i){
            c.clear();
            auto u=renderThreaded(nullptr,s,384,384,outside,lake);
            auto a=renderThreaded(&c,s,384,384,outside,lake);
            auto modified=s;auto colors=outside;
            if(type==RenderType::Normal)colors[1]^=0xffff;
            else modified.orbit.exposure=1.4;
            auto b=renderThreaded(&c,modified,384,384,colors,lake);
            auto d=renderThreaded(&c,modified,384,384,colors,lake);
            if(a.reuse!=Reuse::Rendered||b.reuse!=Reuse::Recolored||d.reuse!=Reuse::Image)throw std::runtime_error("wrong reuse mode");
            uncached[i]=u.milliseconds;cold[i]=a.milliseconds;recolorTime[i]=b.milliseconds;hit[i]=d.milliseconds;
        }
        std::cout<<names[int(type)]<<" uncached "<<median(uncached)<<" ms, cold "<<median(cold)<<" ms, recolor "<<median(recolorTime)<<" ms, exact hit "<<median(hit)<<" ms\n";
    }
    c.clear();s.iterations=12;s.orbit.samples=1;s.orbit.burnIn=0;s.orbit.ifsChains=8192;s.orbit.filter=2;
    size_t maxRss=0,maxCache=0;Frame displayed;
    for(int i=0;i<rounds;++i){
        int w=i%2?384:512;
        for(auto type:{RenderType::Normal,RenderType::Flame,RenderType::Buddhabrot,RenderType::IFS}){
            s.render_type=type;s.offsetX=double(i)*.001;
            displayed=renderThreaded(&c,s,w,w,outside,lake);
            auto modified=s;auto colors=outside;
            if(type==RenderType::Normal)colors[1]^=0xffff;
            else modified.orbit.exposure=1.8;
            displayed=renderThreaded(&c,modified,w,w,colors,lake);
            displayed=renderThreaded(&c,modified,w,w,colors,lake);
            auto stats=c.stats();size_t used=stats.rawBytes+stats.imageBytes;
            if(used>Cache::rawBudget+Cache::imageBudget||stats.images>Cache::maxImages)throw std::runtime_error("cache accounting exceeded budget");
            if(displayed.reuse!=Reuse::Image)throw std::runtime_error("expected exact preview hit");
            maxCache=std::max(maxCache,used);
        }
        octo_memory::releaseIdlePages();
        maxRss=std::max(maxRss,rssKiB());
        std::cout<<"round "<<i+1<<": RSS "<<rssKiB()<<" KiB, live "<<liveKiB()<<" KiB, cached "<<(c.stats().rawBytes+c.stats().imageBytes)/1024<<" KiB\n";
    }
    c.clear();displayed={};octo_memory::releaseIdlePages();
    std::cout<<"maximum sampled RSS "<<maxRss<<" KiB, maximum cache "<<maxCache/1024<<" KiB; after clear: RSS "<<rssKiB()<<" KiB, live "<<liveKiB()<<" KiB, cache "<<c.stats().rawBytes+c.stats().imageBytes<<" bytes\n";
    std::cout<<"PASS cache switching stress and release\n";
}
