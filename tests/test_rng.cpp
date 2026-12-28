#define STB_IMAGE_IMPLEMENTATION
#include "core/app_core.h"
#include <cassert>
#include <iostream>

template<int D,class T> void nativeRandom(){
    using H=Hypercomplex<D,T>;
    H a,b,x,y;
    for(int i=0;i<D;++i){a.v[i]=T(-i-1);b.v[i]=T(i+2);}
    ExpressionRNG u{123},v{123};
    H::random(x,a,b,H(),&u);H::random(y,a,b,H(),&v);
    assert(std::equal(x.v,x.v+D,y.v)&&u.state==v.state);
    auto prev=u.state;
    H::random(x,a,b,H(42),&u);H::random(y,b,a,H(-42),&v);
    assert(u.state==prev&&std::equal(x.v,x.v+D,y.v));
    for(int i=0;i<D;++i)assert(x.v[i]>=a.v[i]&&x.v[i]<=b.v[i]);
    H::random(x,a,b,H(),&u);assert(u.state!=prev);
    auto next=u.state;
    H::random(x,a,a,H(),&u);assert(u.state==next&&std::equal(x.v,x.v+D,a.v));
    H lo(-std::numeric_limits<T>::max()),hi(std::numeric_limits<T>::max());
    H::random(x,lo,hi,H(42),&u);assert(x.finite()&&x.v[0]>=lo.v[0]&&x.v[0]<=hi.v[0]);
    H result;VariableEntry<D,H> vars[]={{"z",&result}};
    auto eval=[&](const char* expr){Parser<D,H> p(expr,strlen(expr),vars,1,nullptr,0);p.parse();assert(p.getBytecodeSize());evaluateBytecode(result,p.getBytecode(),p.getBytecodeSize(),vars,nullptr,&u);return result.v[0];};
    next=u.state;assert(eval("0?rand(0,1,0):7")==T(7)&&u.state==next);
    assert(eval("rand(0,1,42)")==eval("rand(0,1,42)")&&u.state==next);
    auto first=eval("rand(0,1,0)"),second=eval("rand(0,1,0)");assert(first!=second&&u.state!=next);
    assert(eval("rand(0,1,42)")==ExpressionRNG{42}.template unit<T>());
}
template<int D,int F> void fixedRandom(){
    using S=BigFixed<F+2,F>;using H=FixedHyper<D,S>;
    S::error=false;H a(S("-9223372036854775808")),b(S("9223372036854775807"));
    ExpressionRNG u{123},v{123};
    auto x=H::random(a,b,H(),&u),y=H::random(b,a,H(),&v);
    assert(!S::error&&x==y&&x.v[0]>=a.v[0]&&x.v[0]<=b.v[0]);
    auto prev=u.state;
    x=H::random(H(),H(1),H(42),&u);y=H::random(H(1),H(),H(-42),&v);
    assert(!S::error&&u.state==prev&&x==y&&x.v[0]>=S(0)&&x.v[0]<S(1));
    assert(x.v[0].limbs.back()!=0);
    H vars[8];FixedProgram<D,S> p("rand(0,1,0)"),q("0?rand(0,1,0):7");
    assert(q.eval(vars,&u).v[0]==S(7)&&u.state==prev);
    x=p.eval(vars,&u);y=p.eval(vars,&u);assert(!S::error&&x!=y);
}
int main(){
    assert(splitmix64(0)==0xe220a8397b1dcdafULL);
    ExpressionRNG rng{0};assert(rng.next()==splitmix64(0));assert(rng.next()==splitmix64(0x9E3779B97F4A7C15ULL));
    static_assert(sizeof(ExpressionRNG)==8);
    nativeRandom<2,float>();nativeRandom<4,float>();nativeRandom<8,float>();
    nativeRandom<2,double>();nativeRandom<4,double>();nativeRandom<8,double>();
    fixedRandom<2,4>();fixedRandom<4,8>();fixedRandom<8,16>();
    AppState s;std::vector<uint32_t> p{0x001020,0x80a0ff,0xff0000,0xffffff},lake{0,0};
    constexpr int w=28,h=24;std::vector<uint8_t> a(w*h*4),b(a.size());
    std::atomic<bool> stop=false;
    s.iterations=12;s.orbit.samples=3;s.orbit.burnIn=0;s.orbit.ifsChains=1024;s.orbit.ifsSampling=1;s.orbit.viewportSample=true;s.fastMode=false;s.zoom=.6;
    auto render=[&](auto& dst){RenderImage(dst.data(),p,lake,w,h,s,stop);};
    for(auto type:{RenderType::Normal,RenderType::Flame,RenderType::Buddhabrot,RenderType::IFS}){
        s.render_type=type;s.escapeRadius=2;
        s.expressionStorage[0]=type==RenderType::Normal?"rand(-3-3i,3+3i,0)":
            type==RenderType::Buddhabrot?"it=0?rand(-1-i,1+i,0):3":
            "0.5*z+rand(-0.8-0.8i,0.8+0.8i,0)";
        s.expressionStorage[1].clear();s.expressionStorage[2].clear();s.expressionStorage[3].clear();
        for(int bits:{32,64,128,256,512}){
            if(type==RenderType::IFS&&bits>64)continue;
            s.exact.fractionBits=bits>64?bits:0;s.nativeBits=bits==32?32:64;
            s.orbit.seed=42;s.cpuThreads=1;render(a);render(b);assert(a==b);
            if(type==RenderType::Normal){s.cpuThreads=2;render(b);assert(a==b);}
            s.cpuThreads=1;s.orbit.seed=0x12345678;render(b);if(a==b)std::cerr<<"Seed sensitivity failed: "<<int(type)<<" "<<bits<<"\n";assert(a!=b);
        }
    }
    // No-op random calls cannot change the IFS transform choices.
    s=AppState{};s.render_type=RenderType::IFS;s.cpuThreads=1;s.iterations=12;
    s.orbit.ifsChains=2048;s.orbit.ifsSampling=1;s.orbit.ifsColor=0;s.orbit.burnIn=0;
    s.expressionStorage[0]="0.5*z-0.5";s.expressionStorage[1]="0.5*z+0.5i";
    s.expressionStorage[2].clear();s.expressionStorage[3].clear();
    render(a);
    s.expressionStorage[0]+="+0*rand(0,1,0)";s.expressionStorage[1]+="+0*rand(0,1,0)";
    render(b);assert(a==b);
    // A random plot-only transform must not perturb later stochastic dynamics.
    s.expressionStorage[0]="0.5*z+rand(-0.5-0.5i,0.5+0.5i,0)";
    render(a);s.orbit.ifsFinal="z+0*rand(0,1,0)";render(b);assert(a==b);
    std::vector<FlameRGB> full,progressive;
    RenderImage(a.data(),p,lake,w,h,s,stop,nullptr,&full);
    s.orbit.ifsChains=1024;
    for(int k=0;k<2;++k){s.orbit.chainOffset=k*1024;RenderImage(b.data(),p,lake,w,h,s,stop,nullptr,&progressive);}
    double error=0,mass=0;
    for(size_t i=0;i<full.size();++i){error+=std::abs(full[i].density-progressive[i].density);mass+=full[i].density;}
    assert(mass>0&&error/mass<1e-6);
    std::cout<<"PASS SplitMix64 vectors, native/fixed bounds, explicit seeds, short circuit, render reproducibility and seed sensitivity\n";
}
