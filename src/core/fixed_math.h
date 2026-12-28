#pragma once
#include "big_fixed.h"
#include "hypercomplex_product.h"
#include "fixed_special_constants.h"
#include "expression_rng.h"

template<class S> struct FixedMathKernel {
    static S pi(){static const S p("3.14159265358979323846264338327950288419716939937510582097494459230781640628620899862803482534211706798214808651328230664709384460955058223172535940812848111745028410270193852110555964462294895493038196442881097566593344612847564823378678317");return p;}
    static S ln2(){static const S p("0.693147180559945309417232121458176568075500134360255254120680009493393621969694715605863326996418687542001481020570685733685520235758130557032670751635075961930727570828371435190307038623891673471123350115364497955239120475172681574932065156");return p;}
    static S exp(S x){
        bool neg=x.negative(); if(neg)x=-x;
        if(x>S(S::fractionBits+64))return neg?S():S::fail();
        static const S half("0.5");int n=0; while(x>half && n<16){x=x/S(2);++n;}
        if(n==16)return neg?S():S::fail();
        S t(1),sum(1);for(int k=1;k< S::fractionBits+32;++k){t=t*x/S(k);if(t.zero())break;sum+=t;}
        if(neg)sum=S(1)/sum;
        while(n-- && !S::error)sum=sum*sum;return sum;
    }
    static S log(S x){
        if(x<=S(0))return S::fail();
        static const S high("1.5"),low("0.75");int n=0;while(x>high){x=x/S(2);++n;}
        while(x<low){x=x*S(2);--n;}
        S t=(x-S(1))/(x+S(1)),q=t*t,sum=t;
        for(int k=3;k<S::fractionBits*4;k+=2){t=t*q;S a=t/S(k);if(a.zero())break;sum+=a;}
        return S(2)*sum+S(n)*ln2();
    }
    static S sin(S x){
        S p=pi(),period=p*S(2);
        // Reduce through integer remainder of the quotient, not repeated subtraction.
        if(x>p||x<-p){S q=x/period;for(int i=int(q.limbs.size())-S::fractionBits/32;i<int(q.limbs.size());++i)q.limbs[i]=0;
            x-=q*period;if(x>p)x-=period;if(x<-p)x+=period;}
        S half=p/S(2);if(x>half)x=p-x;else if(x<-half)x=-p-x;
        S t=x,sum=x,q=-(x*x);for(int k=2;k<S::fractionBits+32;k+=2){t=t*q/S(k)/S(k+1);if(t.zero())break;sum+=t;}return sum;
    }
    static S cos(S x){return sin(x+pi()/S(2));}
    static S atanSmall(S x){
        S t=x,q=-(x*x),sum=x;
        for(int k=3;k<S::fractionBits*4;k+=2){t=t*q;S a=t/S(k);if(a.zero())break;sum+=a;}return sum;
    }
    static S atan(S x){bool neg=x.negative();if(neg)x=-x;S r;if(x>S(1))r=pi()/S(2)-atan(S(1)/x);else if(x>S("0.4"))r=pi()/S(4)+atanSmall((x-S(1))/(x+S(1)));else r=atanSmall(x);return neg?-r:r;}
    static S atan2(S y,S x){
        if(x.zero())return y.zero()?S(): (y.negative()?-pi()/S(2):pi()/S(2));
        S ax=x.abs(),ay=y.abs(),r;
        if(ay>ax)r=pi()/S(2)-atan(ax/ay);else r=atan(ay/ax);
        if(x.negative())r=pi()-r;return y.negative()?-r:r;
    }
};

template<class S> using GuardFixed=BigFixed<S::limbCount+6,S::fractionLimbs+3>;
template<class S> struct FixedMath {
    using W=GuardFixed<S>;using K=FixedMathKernel<W>;
    static S narrow(const W& w){if(W::error)return S::fail();return w.template convert<S>();}
    static S pi(){static const S p=[](){W::error=false;return narrow(K::pi());}();return p;}
    static S ln2(){static const S p=[](){W::error=false;return narrow(K::ln2());}();return p;}
    static S exp(S x){W::error=false;return narrow(K::exp(x.template convert<W>()));}
    static S log(S x){W::error=false;return narrow(K::log(x.template convert<W>()));}
    static S sin(S x){W::error=false;return narrow(K::sin(x.template convert<W>()));}
    static S cos(S x){W::error=false;return narrow(K::cos(x.template convert<W>()));}
    static S atan(S x){W::error=false;return narrow(K::atan(x.template convert<W>()));}
    static S atan2(S y,S x){W::error=false;return narrow(K::atan2(y.template convert<W>(),x.template convert<W>()));}
};

template<int Dim,class S,bool Guard=true> struct FixedHyper {
    S v[Dim]{};
    FixedHyper()=default;
    FixedHyper(int n){v[0]=S(n);}
    explicit FixedHyper(S n){v[0]=n;}
    static S literal(const char* s){return S(s);}
    bool operator==(const FixedHyper& b)const{for(int i=0;i<Dim;++i)if(v[i]!=b.v[i])return false;return true;}
    FixedHyper operator-()const{FixedHyper r;for(int i=0;i<Dim;++i)r.v[i]=-v[i];return r;}
    FixedHyper conj()const{auto r=*this;for(int i=1;i<Dim;++i)r.v[i]=-v[i];return r;}
    FixedHyper operator+(const FixedHyper& b)const{FixedHyper r;for(int i=0;i<Dim;++i)r.v[i]=v[i]+b.v[i];return r;}
    FixedHyper operator-(const FixedHyper& b)const{FixedHyper r;for(int i=0;i<Dim;++i)r.v[i]=v[i]-b.v[i];return r;}
    FixedHyper scale(S b)const{FixedHyper r;for(int i=0;i<Dim;++i)r.v[i]=v[i]*b;return r;}
    using W=GuardFixed<S>;
    using WH=FixedHyper<Dim,W,false>;
    WH widen()const{WH r;for(int i=0;i<Dim;++i)r.v[i]=v[i].template convert<W>();return r;}
    static FixedHyper narrow(const WH& x){FixedHyper r;if(W::error){S::fail();return r;}for(int i=0;i<Dim;++i)r.v[i]=x.v[i].template convert<S>();return r;}
    S norm(int start=0)const{
        if constexpr(Guard){W::error=false;auto r=widen().norm(start);if(W::error)return S::fail();return r.template convert<S>();}
        S m;for(int i=start;i<Dim;++i)m=std::max(m,v[i].abs());if(m.zero())return {};
        S sum;for(int i=start;i<Dim;++i){S a=v[i]/m;sum+=a*a;}return m*sum.sqrt();
    }
    S normSq()const{S s;for(auto a:v)s+=a*a;return s;}
    static void mul(FixedHyper& out,const FixedHyper& a,const FixedHyper& b){
        const bool wasError=S::error;
        S res[Dim];hypercomplexProduct(res,a.v,b.v);
        if constexpr(Guard){if(!wasError&&S::error){S::error=false;W::error=false;out=narrow(a.widen()*b.widen());return;}}
        for(int i=0;i<Dim;++i)out.v[i]=res[i];
    }
    FixedHyper operator*(const FixedHyper& b)const{FixedHyper r;mul(r,*this,b);return r;}
    FixedHyper operator/(const FixedHyper& b)const{
        if(b.isReal()){
            FixedHyper r;for(int i=0;i<Dim;++i)r.v[i]=v[i]/b.v[0];return r;
        }
        if constexpr(Guard){W::error=false;return narrow(widen()/b.widen());}
        S m;for(auto a:b.v)m=std::max(m,a.abs());if(m.zero()){S::fail();return {};}
        FixedHyper bb,aa;for(int i=0;i<Dim;++i){bb.v[i]=b.v[i]/m;aa.v[i]=v[i]/m;}
        auto r=aa*bb.conj();S q=bb.normSq();for(auto& a:r.v)a=a/q;return r;
    }
    bool isReal()const{for(int i=1;i<Dim;++i)if(!v[i].zero())return false;return true;}
    FixedHyper slice(S real,S imag)const{
        FixedHyper r(real);
        S scale;for(int i=1;i<Dim;++i)scale=std::max(scale,v[i].abs());
        if(scale.zero()){r.v[1]=imag;return r;}
        S sum;for(int i=1;i<Dim;++i){r.v[i]=v[i]/scale;sum+=r.v[i]*r.v[i];}
        auto n=sum.sqrt();for(int i=1;i<Dim;++i)r.v[i]=(r.v[i]/n)*imag;
        return r;
    }
    using M=std::conditional_t<Guard,FixedMath<S>,FixedMathKernel<S>>;
    FixedHyper exp()const{if constexpr(Guard){W::error=false;return narrow(widen().exp());}S m=norm(1),e=M::exp(v[0]);return slice(e*M::cos(m),e*M::sin(m));}
    FixedHyper log()const{
        if constexpr(Guard){W::error=false;return narrow(widen().log());}
        S scale;for(auto x:v)scale=std::max(scale,x.abs());
        if(scale.zero()){S::fail();return {};}
        FixedHyper q;for(int i=0;i<Dim;++i)q.v[i]=v[i]/scale;
        S m=q.norm(1);
        return slice(M::log(scale)+M::log(q.normSq())/S(2),M::atan2(m,q.v[0]));
    }
    FixedHyper sqrt()const{
        if constexpr(Guard){W::error=false;return narrow(widen().sqrt());}
        S scale;for(auto x:v)scale=std::max(scale,x.abs());
        if(scale.zero())return {};
        FixedHyper q;for(int i=0;i<Dim;++i)q.v[i]=v[i]/scale;
        S m=q.norm(),mi=q.norm(1),two(2),factor=scale.sqrt();
        if(q.v[0]>=S(0)){
            S r=((m+q.v[0])/two).sqrt();return slice(r*factor,(mi/(two*r))*factor);
        }
        S t=((m-q.v[0])/two).sqrt();return slice((mi/(two*t))*factor,t*factor);
    }
    FixedHyper sin()const{if constexpr(Guard){W::error=false;return narrow(widen().sin());}S m=norm(1),a=M::exp(m),b=M::exp(-m);return slice(M::sin(v[0])*(a+b)/S(2),M::cos(v[0])*(a-b)/S(2));}
    FixedHyper cos()const{if constexpr(Guard){W::error=false;return narrow(widen().cos());}S m=norm(1),a=M::exp(m),b=M::exp(-m);return slice(M::cos(v[0])*(a+b)/S(2),-M::sin(v[0])*(a-b)/S(2));}
    FixedHyper sinh()const{if constexpr(Guard){W::error=false;return narrow(widen().sinh());}return (exp()-(-*this).exp()).scale(S("0.5"));}
    FixedHyper cosh()const{if constexpr(Guard){W::error=false;return narrow(widen().cosh());}return (exp()+(-*this).exp()).scale(S("0.5"));}
    FixedHyper tan()const{
        if constexpr(Guard){W::error=false;return narrow(widen().tan());}
        S m=norm(1);
        if(m>S(20)){
            S t=M::exp(-S(2)*m),si=M::sin(v[0]),co=M::cos(v[0]),d=S(1)+S(2)*t*(co*co-si*si)+t*t;
            return slice(S(4)*t*si*co/d,(S(1)-t*t)/d);
        }
        return sin()/cos();
    }
    FixedHyper tanh()const{
        if constexpr(Guard){W::error=false;return narrow(widen().tanh());}
        if(v[0].abs()>S(20)){
            S t=M::exp(-S(2)*v[0].abs()),m=norm(1),si=M::sin(m),co=M::cos(m),d=S(1)+S(2)*t*(co*co-si*si)+t*t;
            S r=(S(1)-t*t)/d;
            return slice(v[0].negative()?-r:r,S(4)*t*si*co/d);
        }
        return sinh()/cosh();
    }
    int compareNorm(const FixedHyper& b)const{
        if constexpr(Guard){W::error=false;auto a1=widen().norm(),b1=b.widen().norm();if(W::error){S::fail();return 0;}return (a1>b1)-(a1<b1);}
        auto a1=norm(),b1=b.norm();return (a1>b1)-(a1<b1);
    }
    S cosineSimilarity(const FixedHyper& b)const{
        if constexpr(Guard){W::error=false;auto r=widen().cosineSimilarity(b.widen());if(W::error)return S::fail();return r.template convert<S>();}
        S am,bm,dot,an,bn;
        for(int i=0;i<Dim;++i){am=std::max(am,v[i].abs());bm=std::max(bm,b.v[i].abs());}
        if(am.zero()||bm.zero())return {};
        for(int i=0;i<Dim;++i){auto x=v[i]/am,y=b.v[i]/bm;dot+=x*y;an+=x*x;bn+=y*y;}
        return dot/(an*bn).sqrt();
    }
    S angle()const{
        if constexpr(Guard){W::error=false;auto r=widen().angle();if(W::error)return S::fail();return r.template convert<S>();}
        if constexpr(Dim==2)return M::atan2(v[1],v[0]);
        S scale;for(auto x:v)scale=std::max(scale,x.abs());if(scale.zero())return {};
        FixedHyper q;for(int i=0;i<Dim;++i)q.v[i]=v[i]/scale;
        return M::atan2(q.norm(1),q.v[0]);
    }
    FixedHyper spin(const FixedHyper& angle,const FixedHyper& axis)const{
        if constexpr(Guard){W::error=false;return narrow(widen().spin(angle.widen(),axis.widen()));}
        auto n=axis.norm();if(n>=S(28))return *this;
        int selector=int(n.toDouble()),index=0;
        auto r=*this;for(int i=0;i<8;++i)for(int j=i+1;j<8;++j,++index)
            if(index==selector&&j<Dim){auto co=M::cos(angle.v[0]),si=M::sin(angle.v[0]);r.v[i]=v[i]*co-v[j]*si;r.v[j]=v[i]*si+v[j]*co;}
        return r;
    }
    FixedHyper rotate(const FixedHyper& angle,const FixedHyper& axis)const{
        if constexpr(Guard){W::error=false;return narrow(widen().rotate(angle.widen(),axis.widen()));}
        if constexpr(Dim==2){FixedHyper r(M::cos(angle.v[0]));r.v[1]=M::sin(angle.v[0]);return *this*r;}
        if(axis.isReal())return *this;
        auto half=angle.v[0]/S(2);auto rotor=axis.slice(M::cos(half),M::sin(half));
        return (rotor* *this)*rotor.conj();
    }
    static FixedHyper random(const FixedHyper& a,const FixedHyper& b,const FixedHyper& seed,ExpressionRNG* stream=nullptr){
        auto key=seed.v[0].magnitude().limbs[S::limbCount-S::fractionLimbs-1];
        ExpressionRNG local{key};
        ExpressionRNG& rng=key?local:(stream?*stream:standaloneExpressionRNG());
        FixedHyper r;
        for(int i=0;i<Dim;++i){
            auto lo=std::min(a.v[i],b.v[i]),hi=std::max(a.v[i],b.v[i]);
            if(lo==hi){r.v[i]=lo;continue;}
            S unit;
            for(int j=S::limbCount-S::fractionLimbs;j<S::limbCount;){
                uint64_t bits=rng.next();unit.limbs[j++]=uint32_t(bits>>32);
                if(j<S::limbCount)unit.limbs[j++]=uint32_t(bits);
            }
            if constexpr(Guard){
                W::error=false;
                auto l=lo.template convert<W>(),h=hi.template convert<W>();
                auto value=l+(h-l)*unit.template convert<W>();
                if(W::error){S::fail();return {};}
                r.v[i]=value.template convert<S>();
            }else r.v[i]=lo+(hi-lo)*unit;
        }
        return r;
    }
    FixedHyper logGamma()const{
        if(v[0]<S("0.5")){
            if(isReal()&&v[0]<=S(0)&&v[0]==v[0].round()){S::fail();return {};}
            auto reflected=(FixedHyper(1)-*this).logGamma();
            return FixedHyper(M::log(M::pi()))-scale(M::pi()).sin().log()-reflected;
        }
        constexpr int R=S::fractionBits<=224?32:S::fractionBits<=352?64:128;
        FixedHyper z=*this,shift;
        while(z.v[0]<S(R)&&!S::error){shift=shift+z.log();z=z+FixedHyper(1);}
        auto inv=FixedHyper(R)/z,inv2=inv*inv,term=inv;
        auto result=(z-FixedHyper(S("0.5")))*z.log()-z+FixedHyper(M::log(S(2)*M::pi())/S(2))-shift;
        static const auto coefficients=[](){
            constexpr auto& strings=[]()->const auto&{
                if constexpr(R==32)return fixed_special::stirling32;
                else if constexpr(R==64)return fixed_special::stirling64;
                else return fixed_special::stirling128;
            }();
            std::array<S,strings.size()> r{};for(size_t i=0;i<r.size();++i)r[i]=S(strings[i]);return r;
        }();
        for(auto c:coefficients){if(c.zero()||term==FixedHyper())break;result=result+term.scale(c);term=term*inv2;}
        return result;
    }
    FixedHyper gamma()const{
        if constexpr(Guard){W::error=false;return narrow(widen().gamma());}
        if(isReal()&&v[0]>S(0)&&v[0]<=S(50)&&v[0]==v[0].round()){
            S r(1);for(int i=2;i<int(v[0].toDouble())&&!S::error;++i)r=r*S(i);
            return FixedHyper(r);
        }
        auto r=logGamma().exp();if(isReal())for(int j=1;j<Dim;++j)r.v[j]=S();return r;
    }
    FixedHyper zeta()const{
        if constexpr(Guard){W::error=false;return narrow(widen().zeta());}
        if(isReal()){
            if(v[0]==S(1)){S::fail();return {};}
            if(v[0].zero())return FixedHyper(S("-0.5"));
            if(v[0]<S(0)&&v[0]==(v[0]/S(2)).round()*S(2))return {};
        }
        constexpr int N=S::fractionBits<=224?32:S::fractionBits<=352?64:128;
        constexpr int K=N*3/4;
        static const auto logs=[](){
            std::array<S,N+1> r{};for(int k=2;k<=N;++k)r[k]=M::log(S(k));return r;
        }();
        static const auto coefficients=[](){
            std::array<S,K> r{};for(int k=0;k<K;++k)r[k]=S(fixed_special::eulerMaclaurin[k]);return r;
        }();
        FixedHyper sum;
        for(int k=1;k<N&&!S::error;++k)sum=sum+scale(-logs[k]).exp();
        auto tail=scale(-logs[N]).exp();
        sum=sum+tail.scale(S(N))/(*this-FixedHyper(1))+tail.scale(S("0.5"));
        auto term=tail*scale(S(1)/S(N));
        const auto invN2=S(1)/S(N*N);
        for(int k=0;k<K&&!S::error;++k){
            if(coefficients[k].zero()||term==FixedHyper())break;
            sum=sum+term.scale(coefficients[k]);
            term=(term*(*this+FixedHyper(2*k+1)))*(*this+FixedHyper(2*k+2));term=term.scale(invN2);
        }
        return sum;
    }
    FixedHyper airy()const{
        if constexpr(Guard){W::error=false;return narrow(widen().airy());}
        auto z3=(*this * *this)* *this;
        FixedHyper a(S("0.355028053887817239260063186004183176397979174199177240583326510300810042450126712957174246054040271688420448730349495839758292670446161937105040240022585386384009902601035712819051568203290249169644766182327968")),b=scale(S("-0.258819403792806798405183560189203963479091138354934582210001813856102772676790280654196405827275384313371193211789133381275035952167626014785050989848419446632029644888805601878383305126950525128293342497999884")),sum=a+b;
        for(int k=0;k<S::fractionBits&&!S::error;++k){
            int n=3*k;a=(a*z3).scale(S(1)/S((n+3)*(n+2)));b=(b*z3).scale(S(1)/S((n+4)*(n+3)));
            sum=sum+a+b;if(a==FixedHyper()&&b==FixedHyper())break;
        }
        return sum;
    }
    FixedHyper pow(const FixedHyper& b)const{
        double n=b.v[0].toDouble();
        if(b.isReal()&&n>=-65536&&n<=65536&&b.v[0]==S(int(n))){
            int k=int(n);FixedHyper r(1),a=*this;if(k<0){a=FixedHyper(1)/a;k=-k;}
            while(k&&!S::error){if(k&1)r=r*a;k>>=1;if(k)a=a*a;}return r;
        }
        bool zero=true;for(auto a:v)zero&=a.zero();
        if(zero){if(b.isReal()&&b.v[0]>S(0))return {};S::fail();return {};}
        if constexpr(Guard){W::error=false;return narrow(widen().pow(b.widen()));}
        return (log()*b).exp();
    }
};
