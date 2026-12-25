#include "core/hypercomplex.h"
#include <cassert>
#include <iostream>
template<int D> void test(){
    using H=Hypercomplex<D>;
    for(float k:{1e-35f,1e-20f,1.0f,1e20f,1e35f}){
        H a,b;double norm=0;
        for(int i=0;i<D;++i){a.v[i]=k*(i+1)/D;b.v[i]=k*(D-i)/D;norm=std::hypot(norm,double(a.v[i]));}
        assert(std::abs(H::mag(a)/norm-1)<2e-6);
        auto q=a/b;assert(q.finite());auto r=q*b;
        for(int i=0;i<D;++i)assert(std::abs((r.v[i]-a.v[i])/k)<3e-6);
    }
}
int main(){test<2>();test<4>();test<8>();std::cout<<"PASS float extreme scaling and division\n";}
