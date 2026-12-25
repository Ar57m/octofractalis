#define STB_IMAGE_IMPLEMENTATION
#include "core/app_core.h"
#include <cassert>
#include <iostream>
static bool lit(const std::vector<uint8_t>& a){for(size_t i=0;i<a.size();i+=4)if(a[i]||a[i+1]||a[i+2])return true;return false;}
template<int D> void functions(){
    using S=BigFixed<6,4>;using H=FixedHyper<D,S>;
    H vars[8];auto eval=[&](const std::string& expr){S::error=false;FixedProgram<D,S> p(expr);return p.eval(vars);};
    auto x=eval("gamma(0.5)");assert(!S::error&&std::abs(x.v[0].toDouble()-std::sqrt(std::acos(-1.)))<1e-13);
    x=eval("zeta(2)");assert(!S::error&&std::abs(x.v[0].toDouble()-std::acos(-1.)*std::acos(-1.)/6)<1e-13);
    x=eval("airy(0)");assert(!S::error&&std::abs(x.v[0].toDouble()-.35502805388781724)<1e-14);
    x=eval("gamma(-1)");assert(S::error);
    x=eval("zeta(1)");assert(S::error);
    vars[3]=H(FixedMath<S>::pi());
    x=eval("spin(1,pi/2,0)");assert(!S::error&&std::abs(x.v[0].toDouble())<1e-14&&std::abs(x.v[1].toDouble()-1)<1e-14);
    if constexpr(D==2){x=eval("rotation(1,pi/2,i)");assert(!S::error&&std::abs(x.v[1].toDouble()-1)<1e-14);}
    else{x=eval("rotation(i,pi/2,j)");assert(!S::error&&std::abs(x.v[3].toDouble()+1)<1e-14);}
    x=eval("rand(-1,1,42)");auto y=eval("rand(-1,1,42)");assert(!S::error&&x==y&&x.v[0]>=S(-1)&&x.v[0]<S(1));
    x=eval("array[0]");assert(!S::error&&x==H());
}
void testNativeLiterals(){
    using H=Hypercomplex<2,double>;H result;VariableEntry<2,H> vars[]={{"z",&result}};
    for(const auto& [expr,expected]:std::array<std::pair<const char*,double>,4>{{{"1e-320",1e-320},{"1e-308",1e-308},{"1.2345678901234567",1.2345678901234567},{"1e-999",0}}}){
        Parser<2,H> p(expr,std::strlen(expr),vars,1,nullptr,0);p.parse();assert(p.getBytecodeSize());evaluateBytecode(result,p.getBytecode(),p.getBytecodeSize(),vars,nullptr);assert(result.v[0]==expected);
    }
}
int main(){
    functions<2>();functions<4>();functions<8>();testNativeLiterals();
    AppState s;std::vector<uint32_t> p{0xffffff,0xffffff},lake{0,0};std::atomic<bool> stop=false;
    int w=24,h=16;std::vector<uint8_t> a(w*h*4),b(a.size());
    auto render=[&](auto& img){RenderImage(img.data(),p,lake,w,h,s,stop);};
    s.iterations=3;s.showLake=false;s.fastMode=false;s.escapeRadius=.5;s.expressionStorage[0]="(1+1e-8)=1";
    for(int d:{2,4,8}){s.mode=d;s.nativeBits=32;render(a);s.nativeBits=64;render(b);assert(lit(a)&&!lit(b));}
    s.nativeBits=32;s.aspectWidth=2;s.aspectHeight=1;s.previewPercent=75;s.orbit.progressive=true;
    AppState r;assert(LoadState(r,SaveState(s),false));assert(r.nativeBits==32&&r.aspectWidth==2&&r.aspectHeight==1&&r.previewPercent==75&&r.orbit.progressive);
    assert(!LoadState(r,R"({"aspectWidth":2,"aspectHeight":0})",false));
    assert(!LoadState(r,R"({"zoom":0})",false));assert(!LoadState(r,R"({"nativeBits":"32oops"})",false));
    assert(!LoadState(r,R"({"orbitSeed":4294967296})",false));assert(!LoadState(r,R"({"orbitGamma":0})",false));
    assert(!LoadState(r,"not json",false));assert(r.nativeBits==32);
    s=AppState{};s.mode=2;s.iterations=2;s.showLake=false;s.fastMode=false;s.escapeRadius=1;s.expressionStorage[0]="c";s.aspectWidth=2;s.aspectHeight=1;s.offsetX=0;s.offsetY=0;s.zoom=1;
    render(a);s.exact.fractionBits=128;render(b);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){double px=-4+8.*x/w,py=-2+4.*y/h;double normSq=px*px+py*py;if(std::abs(normSq-1)<1e-12)continue;bool outside=normSq>=1;size_t i=(y*w+x)*4;assert(bool(a[i])==outside&&bool(b[i])==outside);}
    s=AppState{};s.mode=2;s.iterations=3;s.orbit.burnIn=0;s.orbit.samples=3;s.escapeRadius=2;s.orbit.viewportSample=true;s.render_type=RenderType::Buddhabrot;
    s.expressionStorage[0]="if(it=0,c,3)";for(int j=1;j<4;++j)s.expressionStorage[j].clear();s.exact.fractionBits=256;s.exact.x="0.1234567890123456789012345";s.exact.y="0";s.exact.zoom="1e30";render(a);assert(lit(a));
    s.render_type=RenderType::Flame;s.isJulia=true;s.expressionStorage[0]="z";render(a);assert(lit(a));
    for(int bits:{0,128})for(auto type:{RenderType::Flame,RenderType::Buddhabrot}){
        s=AppState{};s.mode=2;s.render_type=type;s.iterations=4;s.orbit.burnIn=0;s.orbit.samples=3;s.orbit.filter=1;s.orbit.viewportSample=true;s.expressionStorage[0]="if(it=0,c,3)";for(int j=1;j<4;++j)s.expressionStorage[j].clear();s.exact.fractionBits=bits;
        std::vector<LightPixel> full,progressive;
        RenderImage(a.data(),p,lake,w,h,s,stop,&full);
        for(int k=0;k<3;++k){s.orbit.samples=1;s.orbit.sampleOffset=k;RenderImage(b.data(),p,lake,w,h,s,stop,&progressive);}
        double err=0,total=0;for(size_t i=0;i<full.size();++i){err+=std::abs(full[i].energy-progressive[i].energy);total+=full[i].energy;}assert(total>0&&err/total<1e-5);
    }
    for(int bits:{0,128})for(auto type:{RenderType::Normal,RenderType::Flame,RenderType::Buddhabrot}){
        s=AppState{};s.mode=2;s.render_type=type;s.iterations=4;s.orbit.burnIn=0;s.orbit.samples=1;s.expressionStorage[0]="1/0";for(int j=1;j<4;++j)s.expressionStorage[j].clear();s.exact.fractionBits=bits;render(a);if(type==RenderType::Normal){for(size_t i=0;i<a.size();i+=4)assert(a[i]==255&&a[i+1]==0&&a[i+2]==255);}else assert(!lit(a));for(size_t i=3;i<a.size();i+=4)assert(a[i]==255);
    }
    s=AppState{};s.render_type=RenderType::IFS;s.mode=2;s.iterations=12;
    s.orbit.ifsChains=8192;s.orbit.ifsColor=1;s.orbit.ifsSampling=1;
    s.orbit.whitePercentile=.98;s.orbit.vibrancy=.68;s.orbit.filter=2;
    s.expressionStorage[0]="0.5*z-0.5";s.expressionStorage[1]="0.5*z+0.5i";s.expressionStorage[2].clear();s.expressionStorage[3].clear();
    assert(LoadState(r,SaveState(s),false)&&r.render_type==s.render_type&&r.orbit.ifsChains==8192&&r.orbit.ifsSampling==1&&r.orbit.ifsColor==1&&r.orbit.ifsUsesFixedC()&&std::abs(r.orbit.vibrancy-.68)<1e-8);
    assert(!LoadState(r,R"({"renderType":3,"fractionBits":128})",false));
    assert(!LoadState(r,R"({"ifsChains":-1})",false));
    s.orbit.ifsWeights={0,2,1,1};s.orbit.ifsColors={-1,.35,-1,-1};s.orbit.ifsFinal="z+0.25";s.orbit.ifsFlameDynamics=true;
    assert(LoadState(r,SaveState(s),false)&&r.orbit.ifsWeights==s.orbit.ifsWeights&&r.orbit.ifsColors==s.orbit.ifsColors&&r.orbit.ifsFinal==s.orbit.ifsFinal&&r.orbit.ifsFlameDynamics);
    assert(!LoadState(r,R"({"renderType":3,"ifsWeights":[0,0,0,0]})",false));
    assert(!LoadState(r,R"({"ifsColors":[-2,0,0,0]})",false));
    assert(LoadState(r,R"({"renderType":3,"referenceIFS":true,"referenceSampling":0,"referenceColor":2,"referenceChains":1024})",false));
    assert(!r.orbit.ifsFlameDynamics&&r.orbit.ifsUsesFixedC()&&r.orbit.ifsSampling==1&&r.orbit.ifsColor==0&&r.orbit.ifsChains==1024);
    assert(LoadState(r,R"({"renderType":3,"referenceIFS":false,"isJulia":false})",false)&&!r.orbit.ifsUsesFixedC()&&r.orbit.ifsFlameDynamics);
    assert(LoadState(r,R"({"renderType":3})",false)&&r.orbit.ifsUsesFixedC()&&!r.orbit.ifsFlameDynamics&&r.orbit.ifsSampling==1);
    assert(LoadState(r,R"({"renderType":3,"referenceIFS":false,"referenceSampling":1,"isJulia":true})",false)&&!r.orbit.ifsFlameDynamics&&r.orbit.ifsUsesFixedC()&&r.orbit.ifsSampling==1);
    assert(LoadState(r,R"({"renderType":3,"ifsFixedC":false,"ifsFlame":false})",false)&&r.orbit.ifsFlameDynamics&&!r.orbit.ifsUsesFixedC());
    assert(LoadState(r,R"({"renderType":3,"ifsFixedC":true,"ifsFlame":true})",false)&&!r.orbit.ifsFlameDynamics&&r.orbit.ifsUsesFixedC());
    assert(LoadState(r,R"({"renderType":3,"ifsFlameDynamics":true,"ifsFixedC":true})",false)&&!r.orbit.ifsFlameDynamics&&r.orbit.ifsUsesFixedC());
    assert(SaveState(r).find("\"ifsFlame\"")==std::string::npos&&SaveState(r).find("\"ifsFixedC\"")==std::string::npos);
    assert(LoadState(r,R"({"renderType":3,"ifsFlameDynamics":true,"ifsFixedC":false,"ifsLegacyTone":true})",false)&&r.orbit.ifsFlameDynamics&&r.orbit.ifsPeakTone);
    s.orbit.ifsWeights={1,1,1,1};s.orbit.ifsFinal.clear();
    for(int dim:{2,4,8})for(int bits:{32,64}){
        s.mode=dim;s.nativeBits=bits;render(a);assert(lit(a));
    }
    s.expressionStorage[0]="1/0";s.expressionStorage[1].clear();render(a);assert(!lit(a));
    // For a known escaping orbit family, weighted world sampling must preserve total expected mass.
    s=AppState{};s.render_type=RenderType::Buddhabrot;s.mode=2;s.iterations=3;s.orbit.burnIn=0;
    s.orbit.samples=64;s.escapeRadius=4;s.zoom=.5;s.expressionStorage[0]="it=0?c:10";for(int j=1;j<4;++j)s.expressionStorage[j].clear();
    std::vector<LightPixel> uniform,weighted;
    RenderImage(a.data(),p,lake,w,h,s,stop,&uniform);
    s.orbit.adaptiveBuddha=true;DensityProposal proposal;
    assert(LoadState(r,SaveState(s),false)&&r.orbit.adaptiveBuddha);
    RenderImage(b.data(),p,lake,w,h,s,stop,&weighted,nullptr,&proposal);
    double u=0,v=0;for(size_t i=0;i<uniform.size();++i){u+=uniform[i].energy;v+=weighted[i].energy;}
    assert(std::abs(u-w*h*s.orbit.samples)<.02&&std::abs(v/u-1)<.04);
    for(int bits:{0,128}) {
        s=AppState{};s.render_type=RenderType::Flame;s.expressionStorage[0]="z";s.isJulia=true;
        s.iterations=6;s.orbit.burnIn=0;s.orbit.samples=2;s.orbit.lightWorldSample=true;s.exact.fractionBits=bits;
        assert(LoadState(r,SaveState(s),false)&&r.orbit.lightWorldSample);
        std::vector<LightPixel> full,split;
        RenderImage(a.data(),p,lake,w,h,s,stop,&full);
        s.orbit.samples=1;RenderImage(b.data(),p,lake,w,h,s,stop,&split);
        s.orbit.sampleOffset=1;RenderImage(b.data(),p,lake,w,h,s,stop,&split);
        double sum=0,error=0;for(size_t i=0;i<full.size();++i){sum+=full[i].energy;error+=std::abs(full[i].energy-split[i].energy);}
        assert(sum>0&&error/sum<1e-5);
    }
    std::cout<<"PASS runtime precision, serialized controls, analytic aspect, deep density, progressive accumulation and invalid orbit tests\n";
}
