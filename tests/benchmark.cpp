#include "core/fixed_math.h"
#include "core/hypercomplex.h"
#include <chrono>
#include <iostream>
#include <random>
#include <iomanip>
template<class F> void measure(const char* name,int n,F fn){
    auto start=std::chrono::steady_clock::now();double checksum=fn(n);
    auto elapsed=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count();
    std::cout<<name<<": "<<std::fixed<<std::setprecision(1)<<elapsed/n<<" ns/op; checksum "<<std::setprecision(9)<<checksum<<"\n";
}
template<int F> void bench(){
    using S=BigFixed<F+2,F>;
    std::mt19937 rng(731);
    std::array<S,256>a,b;
    for(int i=0;i<256;++i){
        a[i]=S(1);b[i]=S(2);
        for(int j=2;j<F+2;++j){a[i].limbs[j]=rng();b[i].limbs[j]=rng();}
    }
    auto name=std::to_string(F*32);
    measure((name+" multiply by two").c_str(),100000,[&](int n){double sum=0;S two(2);for(int i=0;i<n;++i)sum+=(a[i&255]*two).toDouble();return sum;});
    measure((name+" divide by two").c_str(),100000,[&](int n){double sum=0;S two(2);for(int i=0;i<n;++i)sum+=(a[i&255]/two).toDouble();return sum;});
    for(int op=0;op<4;++op){
        auto label=name+" "+(op==0?"multiply":op==1?"divide":op==2?"modulo":"sin");
        measure(label.c_str(),op==3?512:100000,[&](int n){
            double sum=0;for(int i=0;i<n;++i){auto& x=a[i&255];auto& y=b[(i*31)&255];S r;
                if(op==0)r=x*y;else if(op==1)r=x/y;else if(op==2)r=x%y;else r=FixedMath<S>::sin(x);
                sum+=r.toDouble();}return sum;
        });
    }
}
int main(){bench<4>();bench<8>();bench<16>();
    using H=Hypercomplex<2>;
    measure("native complex multiply",2000000,[](int n){H x(.2,.3),y(.999999,.000001);for(int i=0;i<n;++i)x=x*y;return x.v[0]+x.v[1];});
    measure("native complex division",2000000,[](int n){H x(.2,.3),y(1.000001,.000001);for(int i=0;i<n;++i)x=x/y;return x.v[0]+x.v[1];});
}
