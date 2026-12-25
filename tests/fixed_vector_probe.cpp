#include "core/fixed_math.h"
#include <iostream>

template<int D,int F> void run(){
    using S=BigFixed<F+2,F>;using H=FixedHyper<D,S>;
    std::string op,text;
    while(std::cin>>op){
        S::error=false;
        H a,b;
        for(auto* value:{&a,&b})for(int j=0;j<D;++j){std::cin>>text;value->v[j]=S(text);}
        auto result=op=="mul"?a*b:a/b;
        if(S::error){std::cout<<"ERR\n";continue;}
        for(int j=0;j<D;++j){if(j)std::cout<<' ';std::cout<<result.v[j].str();}
        std::cout<<'\n';
    }
}
template<int D> void precision(int f){
    if(f==4)run<D,4>();else if(f==8)run<D,8>();else if(f==16)run<D,16>();
}
int main(int argc,char** argv){
    if(argc!=3)return 1;
    int dim=std::atoi(argv[1]),f=std::atoi(argv[2]);
    if(dim==4)precision<4>(f);else if(dim==8)precision<8>(f);else return 1;
}
