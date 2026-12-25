#define STB_IMAGE_IMPLEMENTATION
#include "core/app_core.h"
#include <complex>
#include <cassert>
#include <iostream>
using H=Hypercomplex<2>;using C=std::complex<double>;
void close(H x,C y,double tol=1e-12){
    assert(x.finite());assert(std::abs(C(x.v[0],x.v[1])-y)<=tol*std::max(std::abs(y),1e-300));
}
template<int D> void scaling(){
    using Q=Hypercomplex<D>;
    for(double k:{1e-300,1e-200,1e-20,1.,1e150,1e300}){
        Q a,b;for(int j=0;j<D;++j){a.v[j]=k*(j+1)/D;b.v[j]=k*(D-j)/D;}
        double norm=0;for(auto x:a.v)norm=std::hypot(norm,x);
        assert(std::abs(Q::mag(a)/norm-1)<1e-14);
        auto q=a/b;assert(q.finite());auto rec=q*b;
        for(int j=0;j<D;++j)assert(std::abs((rec.v[j]-a.v[j])/k)<1e-13);
        Q inv;Q::inv(inv,a);auto one=a*inv;assert(std::abs(one.v[0]-1)<1e-13);
        for(int j=1;j<D;++j)assert(std::abs(one.v[j])<1e-13);
    }
}
void elementary(){
    H a,r;
    for(auto z:{C(1e-300,1e-300),C(-1e-300,1e-310),C(1e300,1e300),C(-1e300,1e290),C(-4,-0.),C(1,1e-30)}){
        a=H(z.real(),z.imag());H::sqrt(r,a);close(r,std::sqrt(z));H::log(r,a);close(r,std::log(z));
    }
    H::sqrt(r,H(-4,-0.));assert(std::signbit(r.v[1]));
    H::log(r,H(-4,-0.));assert(std::signbit(r.v[1]));
    H::exp(r,H(0,1e-30));assert(std::abs(r.v[1]/1e-30-1)<1e-14);
    H::sin(r,H(0,1e-30));assert(std::abs(r.v[1]/1e-30-1)<1e-14);
    H::tan(r,H(1,1000));close(r,std::tan(C(1,1000)));
    H::tanh(r,H(-1000,1));close(r,std::tanh(C(-1000,1)));
    H::gamma(r,H(-0.5));close(r,C(std::tgamma(-0.5)));
    H::airy(r,H(0.0));close(r,C(0.35502805388781723926));
    H::airy(r,H(1));close(r,C(0.13529241631288141552),1e-10);
    H::zeta(r,H(2));close(r,C(1.6449340668482264),1e-8);
    H::inv(r,H());assert(!r.finite());H::log(r,H());assert(!r.finite());
    H::pow(r,H(),H(-1));assert(!r.finite());H::pow(r,H(),H(0.5));assert(r.isZero());
    assert(!(H(1)==H(1+1e-6)));assert(!H(1e-30).isZero());
    assert(std::abs((H(1.25)%H(1e-4)).v[0]-std::fmod(1.25,1e-4))<1e-16);
    assert(!H(std::numeric_limits<double>::infinity()).finite());
}
template<int F> void fixed(){
    using S=BigFixed<F+2,F>;using Q=FixedHyper<2,S>;
    S::error=false;S tiny;tiny.limbs.back()=1;
    Q a,b;a.v[0]=tiny;a.v[1]=tiny;b.v[0]=tiny;b.v[1]=-tiny;
    auto q=a/b;assert(!S::error&&q.v[0].zero()&&q.v[1]==S(1));
    assert(a.cosineSimilarity(a)==S(1));
    auto root=a.sqrt();assert(!S::error&&!root.v[0].zero()&&!root.v[1].zero());
    auto e=a.exp();assert(!S::error&&e.v[1]==tiny);
    auto l=a.log();assert(!S::error&&l.v[0]<S(0));
    Q t;t.v[0]=S(1000);auto th=t.tanh();assert(!S::error&&th.v[0]==S(1));
    t=Q();t.v[1]=S(1000);auto ta=t.tan();assert(!S::error&&ta.v[1]==S(1));
    S::error=false;auto invalid=a/Q();(void)invalid;assert(S::error);
}
void rendering(){
    const int w=31,h=23,n=60;std::vector<uint8_t> image(w*h*4);
    std::vector<uint32_t> pal{0x101010,0x334455,0x887766,0xffffff},lake{0,0};
    std::atomic<bool> stop=false;double zero[8]{},data[1]{};
    auto render=[&](const char* expr,double rad,double x=-2.1,double y=-1.1,double step=.095,bool julia=false){
        fractal(image.data(),pal.data(),lake.data(),expr,w,h,n,x,y,step,step,zero,rad,false,julia,false,false,stop,pal.size(),lake.size(),zero,data,1,2);
    };
    auto color=[&](int i){return (uint32_t(image[4*i])<<16)|(uint32_t(image[4*i+1])<<8)|image[4*i+2];};
    render("z*z+c",2);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        C z{},c(-2.1+x*.095,-1.1+y*.095);int it=0;bool escaped=false;
        while(it<n&&!escaped){z=z*z+c;++it;escaped=std::norm(z)>=4;}
        assert(color(y*w+x)==(escaped?pal[it%3]:0));
    }
    for(auto expr:{"1/0","log(0)","if(0,1/0,c)","exp(1000)"}){
        render(expr,2);for(int i=0;i<w*h;++i)assert(color(i)==0xff00ff);
    }
    render("c",1e-200,0,0,1e-200);assert(color(0)==0&&color(1)!=0);
    render("c",1e200,0,0,1e200);assert(color(0)==0&&color(1)!=0);
    AppState s;s.iterations=8;s.orbit.samples=1;s.orbit.burnIn=0;s.orbit.filter=0;
    for(auto type:{RenderType::Flame,RenderType::Buddhabrot}){
        s.render_type=type;s.expressionStorage[0]="1/0";RenderImage(image.data(),pal,lake,w,h,s,stop);
        for(int i=0;i<w*h;++i)assert(color(i)==0&&image[4*i+3]==255);
    }
    s.render_type=RenderType::Normal;s.exact=exactValues(s);s.exact.fractionBits=128;
    s.expressionStorage[0]="if(0,1/0,c)";RenderImage(image.data(),pal,lake,w,h,s,stop);
    for(int i=0;i<w*h;++i)assert(color(i)==0xff00ff);
    s.exact.fractionBits=0;
    // Buddhabrot must discard an entire trajectory if a later iteration fails.
    s.render_type=RenderType::Buddhabrot;s.expressionStorage[0]="0.1/(1-it)";RenderImage(image.data(),pal,lake,w,h,s,stop);
    for(int i=0;i<w*h;++i)assert(color(i)==0);
}
int main(){scaling<2>();scaling<4>();scaling<8>();elementary();fixed<4>();fixed<8>();fixed<16>();rendering();std::cout<<"PASS extreme norms/division, branch cuts, fixed tiny values, independent pixels and invalid orbits\n";}
