#include "core/hypercomplex.h"
#include <iostream>
#include <iomanip>
template<class T>void probe(){using H=Hypercomplex<2,T>;std::string op;double x,y;
while(std::cin>>op>>x>>y){H a{T(x),T(y)},r;if(op=="gamma")H::gamma(r,a);else if(op=="zeta")H::zeta(r,a);else H::airy(r,a);std::cout<<std::setprecision(17)<<r.v[0]<<' '<<r.v[1]<<'\n';}}
int main(int argc,char**argv){if(argc>1)probe<float>();else probe<double>();}
