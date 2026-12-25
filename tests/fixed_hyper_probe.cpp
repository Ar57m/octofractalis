#include "core/fixed_math.h"
#include <iostream>
template<int F> void probe(){
    using S=BigFixed<F+2,F>;using H=FixedHyper<2,S>;
    std::string op,x,y,u,v;
    while(std::cin>>op>>x>>y>>u>>v){
        S::error=false;
        try{
            H a,b,r;a.v[0]=S(x);a.v[1]=S(y);b.v[0]=S(u);b.v[1]=S(v);
            if(op=="div")r=a/b;else if(op=="mul")r=a*b;else if(op=="norm")r=H(a.norm());
            else if(op=="exp")r=a.exp();else if(op=="log")r=a.log();else if(op=="sqrt")r=a.sqrt();
            else if(op=="sin")r=a.sin();else if(op=="cos")r=a.cos();else if(op=="tan")r=a.tan();
            else if(op=="sinh")r=a.sinh();else if(op=="cosh")r=a.cosh();else if(op=="tanh")r=a.tanh();
            else if(op=="gamma")r=a.gamma();else if(op=="zeta")r=a.zeta();else if(op=="airy")r=a.airy();
            if(S::error)std::cout<<"ERR\n";else std::cout<<r.v[0].str()<<" "<<r.v[1].str()<<"\n";
        }catch(...){std::cout<<"ERR\n";}
    }
}
int main(int argc,char** argv){int f=argc>1?std::atoi(argv[1]):4;if(f==4)probe<4>();else if(f==8)probe<8>();else if(f==16)probe<16>();}
