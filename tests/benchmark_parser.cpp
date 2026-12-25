#include "core/app_core.h"
#include <chrono>
#include <iostream>
#include <iomanip>
#if defined(_MSC_VER)
#define OCTO_NOINLINE __declspec(noinline)
#else
#define OCTO_NOINLINE __attribute__((noinline))
#endif

template<int D,class T,bool alternate>
OCTO_NOINLINE void initialize(bool julia,Hypercomplex<D,T>& c,Hypercomplex<D,T>& z,const double* cv,double x,double y,const double* zv){
    if constexpr(!alternate)setHypercomplexValues<D,T>(julia,c,z,cv,x,y,zv);
    else{
        auto copy=[](auto& dst,const double* src){for(int i=0;i<D;++i)dst.v[i]=static_cast<T>(src[i]);};
        if(julia){copy(c,cv);z.v[0]=x;z.v[1]=y;for(int i=2;i<D;++i)z.v[i]=static_cast<T>(zv[i]);}
        else{c.v[0]=x;c.v[1]=y;for(int i=2;i<D;++i)c.v[i]=static_cast<T>(cv[i]);copy(z,zv);}
    }
}
template<int D,class T> void benchmark(){
    using H=Hypercomplex<D,T>;
    H c,z,out;double cv[8],zv[8];for(int j=0;j<8;++j){cv[j]=j+.123;zv[j]=-j-.321;}
    constexpr int count=2000000;
    auto start=std::chrono::steady_clock::now();
    auto init=[&]<bool alt>(){
        double checksum=0;start=std::chrono::steady_clock::now();for(int n=0;n<count;++n){initialize<D,T,alt>(n&1,c,z,cv,n*.002,-n*.003,zv);checksum+=c.v[n%D]+z.v[(n+1)%D];}
        auto ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/count;
        std::cout<<ns<<" ns ("<<checksum<<") ";
    };
    std::cout<<D<<"D FP"<<sizeof(T)*8<<" initialization original/candidate/candidate/original: ";
    init.template operator()<false>();init.template operator()<true>();init.template operator()<true>();init.template operator()<false>();std::cout<<'\n';
    z=H(.2,.1);c=H(.1,-.3);VariableEntry<D,H> vars[]={{"z",&z},{"c",&c}};
    for(bool opt:{false,true}){
        std::string s="z*z+c";Parser<D,H> p(s.c_str(),s.size(),vars,2,nullptr,0);p.parse(opt);
        double checksum=0;start=std::chrono::steady_clock::now();
        for(int n=0;n<count;++n){z.v[0]=T(n%1000)*T(.001);evaluateBytecode(out,p.getBytecode(),p.getBytecodeSize(),vars,nullptr);checksum+=out.v[0];}
        auto ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/count;
        std::cout<<"  "<<(opt?"optimized":"unoptimized")<<" ("<<p.getBytecodeSize()<<" instructions): "<<ns<<" ns ("<<checksum<<")\n";
    }
}
int main(){std::cout<<std::fixed<<std::setprecision(3);benchmark<2,float>();benchmark<4,float>();benchmark<8,float>();benchmark<2,double>();benchmark<4,double>();benchmark<8,double>();}
