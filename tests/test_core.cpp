#define STB_IMAGE_IMPLEMENTATION
#include "core/app_core.h"
#include <complex>
#include <random>
#include <cassert>
#include <iostream>
#include <cstdio>

template<int D> using V=std::array<double,D>;
template<size_t D> auto conjugate(std::array<double,D> a){for(size_t i=1;i<D;++i)a[i]=-a[i];return a;}
template<size_t D> std::array<double,D> cd(const std::array<double,D>& a,const std::array<double,D>& b){
    if constexpr(D==1)return {a[0]*b[0]};
    else{
        std::array<double,D/2> A,B,C,E;std::copy_n(a.begin(),D/2,A.begin());std::copy_n(a.begin()+D/2,D/2,B.begin());std::copy_n(b.begin(),D/2,C.begin());std::copy_n(b.begin()+D/2,D/2,E.begin());
        auto p=cd(A,C),q=cd(conjugate(E),B),r=cd(E,A),s=cd(B,conjugate(C));std::array<double,D> out{};
        for(size_t i=0;i<D/2;++i){out[i]=p[i]-q[i];out[i+D/2]=r[i]+s[i];}return out;
    }
}
template<int D> void algebra(){
    using H=Hypercomplex<D>;using S=BigFixed<6,4>;using B=FixedHyper<D,S>;
    std::mt19937 rng(42+D);std::uniform_int_distribution<int> distribution(-8,8);
    for(int j=0;j<100;++j){
        H a,b,c;B aa,bb;V<D> av,bv;
        for(int k=0;k<D;++k){int x=distribution(rng),y=distribution(rng);av[k]=x/4.;bv[k]=y/4.;a.v[k]=av[k];b.v[k]=bv[k];aa.v[k]=S(x)/S(4);bb.v[k]=S(y)/S(4);}
        auto ref=cd(av,bv);H::mul(c,a,b);auto cc=aa*bb;assert(!S::error);
        for(int k=0;k<D;++k){assert(std::abs(c.v[k]-ref[k])<1e-9);assert(cc.v[k].toDouble()==ref[k]);}
        H alias=a;H::mul(alias,alias,b);for(int k=0;k<D;++k)assert(alias.v[k]==c.v[k]);
        double am=H::mag(a),bm=H::mag(b),cm=H::mag(c);assert(std::abs(cm-am*bm)<1e-10);
        if(bm>0){auto fq=aa/bb;assert(!S::error);auto expected=cd(av,conjugate(bv));for(int k=0;k<D;++k)assert(std::abs(fq.v[k].toDouble()-expected[k]/(bm*bm))<1e-12);H inv;H::inv(inv,b);auto one=b*inv;assert(std::abs(one.v[0]-1)<1e-10);for(int k=1;k<D;++k)assert(std::abs(one.v[k])<1e-10);}
    }
}
void functions(){
    using H=Hypercomplex<2>;using C=std::complex<double>;
    using B=FixedHyper<2,BigFixed<6,4>>;using S=BigFixed<6,4>;
    const C ref(0.7,-0.3);H a(ref.real(),ref.imag());B b;b.v[0]=S("0.7");b.v[1]=S("-0.3");
    auto check=[&](auto fn,auto expected,auto fixed){H c=a;fn(c,c);assert(std::abs(C(c.v[0],c.v[1])-expected)<1e-9);assert(std::abs(C(fixed.v[0].toDouble(),fixed.v[1].toDouble())-expected)<1e-9);assert(!S::error);};
    check(H::sin,std::sin(ref),b.sin());check(H::cos,std::cos(ref),b.cos());check(H::sinh,std::sinh(ref),b.sinh());check(H::cosh,std::cosh(ref),b.cosh());check(H::exp,std::exp(ref),b.exp());check(H::log,std::log(ref),b.log());check(H::sqrt,std::sqrt(ref),b.sqrt());
    H n(-4);H::sqrt(n,n);assert(std::abs(n.v[1]-2)<1e-12);n=H(-1);H::log(n,n);assert(std::abs(n.v[1]-3.141592653589793)<1e-12);
    H::hc_mag(a,a);assert(std::abs(a.v[0]-std::abs(ref))<1e-12);
}
template<int D> void parserTests(){
    using H=Hypercomplex<D>;H z(2,1),c(1,2),out;VariableEntry<D> vars[]={{"z",&z},{"c",&c}};
    for(const std::string expr:{"z*z+c","c+z*z","(z+c)*z","z^2+c","mix(z,c,0.5)","mag(z)","sin(z)","1e-3+i"}){
        Parser<D> p(expr.c_str(),expr.size(),vars,2,nullptr,0);p.parse();assert(p.getBytecodeSize());evaluateBytecode(out,p.getBytecode(),p.getBytecodeSize(),vars,nullptr);
        if(expr=="z*z+c"||expr=="c+z*z"||expr=="z^2+c"){H r=z*z+c;for(int i=0;i<D;++i)assert(std::abs(r.v[i]-out.v[i])<1e-9);}
    }
    for(const std::string expr:{"","z+","z+blah","sin(z","z**c","1..2","1e+","z)c","unknown(z)","z/"}){Parser<D> p(expr.c_str(),expr.size(),vars,2,nullptr,0);p.parse();assert(!p.getBytecodeSize());}
}
void renderTests(){
    std::vector<LightPixel> density(25);density[12]={1.0f,0.25f};std::atomic<bool> noStop=false;
    filterDensity(density,5,5,1,noStop);float sum=0,color=0;for(auto p:density){sum+=p.energy;color+=p.spectrum;}
    assert(sum==1.0f&&color==0.25f&&density[12].energy==0.25f);

    AppState s;
    assert(LoadState(s,R"({"expression":"z*z+c","mode":2,"offsetX":-0.5,"zoom":1.2,"renderWidth":64,"renderHeight":48})",false));
    assert(s.expressionStorage[0]=="z*z+c"&&s.expressionStorage[1].empty());
    s.showLake=false;s.iterations=100;std::vector<uint32_t> po{0x101010,0x11aa22,0xffffff,0x0011aa},pl{0,0xffffff};
    std::atomic<bool> stop=false;
    std::vector<uint8_t> a(64*48*4),b(a.size());
    RenderImage(a.data(),po,pl,64,48,s,stop);
    s.exact=exactValues(s);s.exact.fractionBits=128;RenderImage(b.data(),po,pl,64,48,s,stop);
    int diff=0;for(size_t i=0;i<a.size();i+=4)if(!std::equal(a.begin()+i,a.begin()+i+4,b.begin()+i))++diff;
    assert(diff<20);std::cout<<"Normal/fixed image mismatch pixels: "<<diff<<"/3072\n";
    // At zoom 1e30 all neighboring coordinates collapse in double. The fixed expression
    // subtracts a full-precision numeric literal and resolves a sub-double escape circle.
    assert(LoadState(s,R"({"fractionBits":256,"offsetX":"0.123456789012345678901234567890123456789","offsetY":"0","zoom":"1e30","escapeRadius":"2e-30","expression":"c-0.123456789012345678901234567890123456789","iterations":2,"showLake":false,"fastMode":false})",false));
    auto exact=exactValues(s);std::string saved=SaveState(s);AppState copy;assert(LoadState(copy,saved,false));
    assert(copy.exact.x==s.exact.x&&copy.exact.zoom==s.exact.zoom&&copy.exact.radius==s.exact.radius&&copy.expressionStorage[0]==s.expressionStorage[0]);
    assert(double(decimalApprox(s.exact.x)+1e-30)==decimalApprox(s.exact.x));
    RenderImage(a.data(),po,pl,64,48,s,stop);
    int black=0,bright=0;for(size_t i=0;i<a.size();i+=4){assert(a[i+3]==255);if(a[i]||a[i+1]||a[i+2])++bright;else ++black;}
    assert(black>0&&bright>0);std::cout<<"Sub-double-coordinate render: "<<black<<" inside, "<<bright<<" outside\n";
    assert(save_png_with_json("test-roundtrip.png",a,64,48,saved));AppState fromPng;assert(loadInputState(fromPng,"test-roundtrip.png"));assert(fromPng.exact.x==s.exact.x);std::remove("test-roundtrip.png");
    // A sparse expression list must use both nonempty slots and match a compact list.
    s=AppState{};s.expressionStorage[0]="z*z+c";s.expressionStorage[1]="";s.expressionStorage[2]="sin(z)+c";s.expressionStorage[3]="";s.render_type=RenderType::Flame;s.iterations=24;s.orbit.samples=2;
    RenderImage(a.data(),po,pl,64,48,s,stop);
    s.expressionStorage[1]=s.expressionStorage[2];s.expressionStorage[2].clear();RenderImage(b.data(),po,pl,64,48,s,stop);
    double delta=0;for(size_t i=0;i<a.size();++i)delta+=std::abs(int(a[i])-int(b[i]));assert(delta/a.size()<1.0);
    s.render_type=RenderType::Buddhabrot;s.orbit.filter=1;RenderImage(b.data(),po,pl,64,48,s,stop);assert(a!=b);assert(std::any_of(b.begin(),b.end(),[](auto x){return x>0&&x<255;}));
    s.exact.fractionBits=128;RenderImage(b.data(),po,pl,64,48,s,stop);assert(std::any_of(b.begin(),b.end(),[](auto x){return x>0&&x<255;}));
    assert(!LoadState(s,R"({"mode":3})",false));assert(!LoadState(s,R"({"renderWidth":-1})",false));
}
int main(){algebra<2>();algebra<4>();algebra<8>();functions();parserTests<2>();parserTests<4>();parserTests<8>();renderTests();std::cout<<"PASS core algebra, functions, parser, exact state/PNG and rendering\n";}
