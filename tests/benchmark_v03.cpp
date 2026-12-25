#define STB_IMAGE_IMPLEMENTATION
#include "core/app_core.h"
#include <chrono>
#include <iostream>
int main(){
    AppState s;s.mode=2;s.iterations=48;s.showLake=false;s.expressionStorage[0]="z*z+c";for(int j=1;j<4;++j)s.expressionStorage[j].clear();s.orbit.samples=2;
    std::vector<uint32_t> p{0x101010,0x3366ee,0xffffff},l{0,0xffffff};std::atomic<bool> stop=false;
    int w=64,h=48;std::vector<uint8_t> out(w*h*4);
    for(auto type:{RenderType::Normal,RenderType::Flame,RenderType::Buddhabrot,RenderType::IFS}){
        s.render_type=type;for(int bits:{32,64,128,256,512}){
            if(type==RenderType::IFS&&bits>64)continue;
            s.orbit.ifsChains=8192;s.nativeBits=bits==32?32:64;s.exact.fractionBits=bits>64?bits:0;
            auto start=std::chrono::steady_clock::now();RenderImage(out.data(),p,l,w,h,s,stop);
            uint64_t hash=14695981039346656037ull;for(auto x:out){hash^=x;hash*=1099511628211ull;}
            std::cout<<int(type)<<" / "<<bits<<" bits: "<<std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()<<" ms; "<<std::hex<<hash<<std::dec<<"\n";
        }
    }
}
