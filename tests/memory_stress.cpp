#define STB_IMAGE_IMPLEMENTATION
#include "core/app_core.h"
#include "app/memory_policy.h"
#include <fstream>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <thread>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

static void memoryStats(int completed){
    std::cout<<completed<<" renders: ";
#if defined(__linux__)
    std::ifstream file("/proc/self/status");
    std::string line;
    while(std::getline(file,line))
        if(line.starts_with("VmRSS:")||line.starts_with("Threads:"))std::cout<<line<<" ";
#endif
#if defined(__GLIBC__)
#if __GLIBC_PREREQ(2,33)
    auto m=mallinfo2();
    std::cout<<"live heap="<<(m.uordblks+m.hblkhd)/1024<<" KiB; arenas="<<m.arena/1024<<" KiB";
#endif
#endif
    std::cout<<"\n";
}

int main(int argc,char** argv){
    octo_memory::configureViewer();
    int rounds=argc>1?std::max(1,atoi(argv[1])):12;
    int threads=argc>2?std::max(1,atoi(argv[2])):6;
    AppState s;
    s.cpuThreads=threads;s.iterations=12;s.orbit.samples=1;
    s.orbit.burnIn=0;s.orbit.ifsChains=8192;s.orbit.filter=2;s.orbit.ifsSampling=1;
    std::vector<uint32_t> palette{0,0x8080ff,0xffffff},lake{0,0xffffff};
    std::atomic<bool> stop=false;
    auto start=std::chrono::steady_clock::now();
    for(int i=0;i<rounds;++i){
        for(auto type:{RenderType::Normal,RenderType::Flame,RenderType::Buddhabrot,RenderType::IFS}){
            std::exception_ptr error;
            std::thread([&]{
                try{
                    AppState t=s;t.render_type=type;
                    int w=i%2==0?512:384,h=w;
                    std::vector<uint8_t> rgba(size_t(w)*h*4);
                    std::vector<LightPixel> density;
                    std::vector<FlameRGB> ifs;DensityProposal proposal;
                    RenderImage(rgba.data(),palette,lake,w,h,t,stop,&density,&ifs,&proposal);
                    if(rgba[3]!=255)throw std::runtime_error("render did not produce image");
                }catch(...){error=std::current_exception();}
            }).join();
            if(error)std::rethrow_exception(error);
        }
        octo_memory::releaseIdlePages();
        memoryStats((i+1)*4);
    }
    std::cout<<"Elapsed: "<<std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()<<" s\n";
    std::cout<<"PASS repeated engine switching (RSS is diagnostic, not a leak assertion)\n";
}
