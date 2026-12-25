#define STB_IMAGE_IMPLEMENTATION
#include "core/app_core.h"
#include <chrono>
#include <iostream>
#include <iomanip>
int main(){
    std::vector<uint32_t> outside{0x102030,0xabcdee,0xffbb66,0x224477},lake{0,0xffffff};
    std::atomic<bool> stop=false;
    for(int test=0;test<6;++test){
        AppState s;s.offsetX=-.5;s.zoom=1.2;s.expressionStorage[0]="z*z+c";s.iterations=100;s.showLake=false;
        int w=320,h=240;
        if(test>=1&&test<=3){w=64;h=48;s.exact=exactValues(s);s.exact.fractionBits=128<<(test-1);}
        if(test>=4){w=96;h=72;s.iterations=24;s.orbit.samples=2;s.orbit.burnIn=2;s.orbit.seed=42;s.orbit.filter=0;
            s.render_type=test==4?RenderType::Flame:RenderType::Buddhabrot;if(test==4)s.expressionStorage[1]="sin(z)+c";
        }
        std::vector<uint8_t> image(w*h*4);std::array<double,3> ms{};
        for(auto& t:ms){
            auto a=std::chrono::steady_clock::now();RenderImage(image.data(),outside,lake,w,h,s,stop);
            t=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-a).count();
        }
        std::sort(ms.begin(),ms.end());uint64_t hash=14695981039346656037ull;
        for(uint8_t v:image){hash^=v;hash*=1099511628211ull;}
        std::cout<<(test==0?"native":test<4?"fixed "+std::to_string(s.exact.fractionBits):test==4?"Flame":"Buddhabrot")<<": "<<std::fixed<<std::setprecision(2)<<ms[1]<<" ms; FNV-1a "<<std::hex<<hash<<std::dec<<"\n";
    }
}
