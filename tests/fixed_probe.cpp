#include "core/fixed_math.h"
#include <iostream>
#include <sstream>
#include <iomanip>
template<int N,int F>
void run(){
    using S=BigFixed<N,F>;std::string op,a,b;
    while(std::cin>>op>>a){
        S::error=false;
        try{
            S x,r;
            if(op!="double")x=S(a);
            if(op=="double")r=S::fromDouble(std::strtod(a.c_str(),nullptr));
            else if(op=="parse")r=x;
            else if(op=="round")r=x.round();
            else if(op=="sqrt")r=x.sqrt();
            else if(op=="sin")r=FixedMath<S>::sin(x);
            else if(op=="cos")r=FixedMath<S>::cos(x);
            else if(op=="log")r=FixedMath<S>::log(x);
            else if(op=="exp")r=FixedMath<S>::exp(x);
            else if(op=="atan")r=FixedMath<S>::atan(x);
            else {std::cin>>b; S y(b);if(op=="add")r=x+y;else if(op=="sub")r=x-y;else if(op=="mul")r=x*y;else if(op=="div")r=x/y;else if(op=="mod")r=x%y;}
            if(S::error){std::cout<<"ERR\n";continue;}
            for(auto l:r.limbs)std::cout<<std::hex<<std::setw(8)<<std::setfill('0')<<l;std::cout<<std::dec<<" "<<r.str()<<"\n";
        }catch(...){std::cout<<"ERR\n";}
    }
}
int main(int argc,char**argv){int f=argc>1?std::atoi(argv[1]):4;int ints=argc>2?std::atoi(argv[2]):2;if(f==4&&ints==1)run<5,4>();else if(f==4)run<6,4>();else if(f==8)run<10,8>();else if(f==16)run<18,16>();}
