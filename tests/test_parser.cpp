#include "core/app_core.h"
#include <complex>
#include <iostream>
#include <random>
#include <cassert>
#include <limits>

template<int D,class T> void nativeCases(){
    using H=Hypercomplex<D,T>;
    H z(2,1),c(1,2),it(3),custom(7),out;
    VariableEntry<D,H> vars[]={{"z",&z},{"c",&c},{"it",&it},{"custom",&custom}};
    double data[]={10,20,30};ArrayEntry arrays[]={{"array",data,3}};
    double cv[8],zv[8];for(int j=0;j<8;++j){cv[j]=j+.125;zv[j]=-j-.25;}
    for(bool julia:{false,true}){
        H cp,zp;setHypercomplexValues<D,T>(julia,cp,zp,cv,1.25,-2.5,zv);
        for(int j=0;j<D;++j){T coordinate=j==0?T(1.25):T(-2.5);assert(cp.v[j]==T(!julia&&j<2?coordinate:cv[j]));assert(zp.v[j]==T(julia&&j<2?coordinate:zv[j]));}
    }
    auto eval=[&](std::string s,bool opt=true){
        Parser<D,H> p(s.c_str(),s.size(),vars,4,arrays,1);p.parse(opt);assert(p.getBytecodeSize());
        evaluateBytecode(out,p.getBytecode(),p.getBytecodeSize(),vars,arrays);return out;
    };
    auto value=[&](const char* s,T expected){auto r=eval(s);assert(r.finite());assert(std::abs(r.v[0]-expected)<T(2e-5));for(int j=1;j<D;++j)assert(r.v[j]==0);};
    value("-it",-3);value(" 2 + 3 ",5);value("custom+1",8);value("2+1>2",2);value("(1+2)>2",1);value("-2^2",4);value("2^3^2",512);
    value("3==3",1);value("3!=3",0);value("3<=3",1);value("3>=4",0);
    value("!0",1);value("!1",0);value("0&&1/0",0);value("1||1/0",1);value("1&&0||1",1);
    value("0?1/0:7",7);value("1?6:1/0",6);value("0?1:1?4:5",4);
    value("1?(0?8:9):3",9);value("2+(1?3:4)*5",17);value("1?array[1]:0",20);
    value("array[-2]",30);value("array[99]",0);
    assert(!eval("if(0,1/0,2)").finite());assert(!eval("1?1/0:2").finite());assert(!eval("0||1/0").finite());
    for(std::string s:{"","1e-","1..2","unknown(z)","1?2","1?:3","1?2:","z&&","z||","z!!","if(1,2)","line(1,2)","z[0]","sin(z,c)","1:2","3&&&2"}){
        Parser<D,H> p(s.c_str(),s.size(),vars,4,arrays,1);p.parse();assert(!p.getBytecodeSize());
    }
    std::string longExpr(384,'1');Parser<D,H> tooLong(longExpr.c_str(),longExpr.size(),vars,4,arrays,1);tooLong.parse();assert(!tooLong.getBytecodeSize());
    std::string deep="1";for(int i=0;i<20;++i)deep="1+("+deep+")";Parser<D,H> tooDeep(deep.c_str(),deep.size(),vars,4,arrays,1);tooDeep.parse();assert(!tooDeep.getBytecodeSize());
    Parser<D,H> repeated("z*z+c",5,vars,4,arrays,1);repeated.parse();auto n=repeated.getBytecodeSize();repeated.parse();assert(n==repeated.getBytecodeSize());
    std::mt19937 rng(19+D);
    const std::string terms[]={"z","c","it","0.5","-0.75","2i"};
    auto expr=[&](auto&& self,int depth)->std::string{
        if(!depth||rng()%4==0)return terms[rng()%6];
        auto a=self(self,depth-1),b=self(self,depth-1);char op="+-*"[rng()%3];
        return "("+a+op+b+")";
    };
    int optimized=0;
    for(int i=0;i<1000;++i){
        for(int j=0;j<D;++j){z.v[j]=T(int(rng()%9)-4)/4;c.v[j]=T(int(rng()%9)-4)/4;}
        auto s=expr(expr,4);if(i%3==0)s+="*z+c";if(i%5==0)s="c+"+s+"*z";
        auto a=eval(s,true),b=eval(s,false);assert(a==b);++optimized;
    }
    const char alphabet[]="zcit0123+-*/%=<>!&|?:(),[]";
    for(int i=0;i<500;++i){
        std::string s;int n=1+rng()%60;for(int j=0;j<n;++j)s+=alphabet[rng()%(sizeof(alphabet)-1)];
        Parser<D,H> p(s.c_str(),s.size(),vars,4,arrays,1);p.parse();
        if(!p.getBytecodeSize())continue;
        for(size_t j=0;j<p.getBytecodeSize();++j){const auto& op=p.getBytecode()[j];assert(op.out<MAX_REGISTERS);
            if(op.op==OP_JUMP||op.op==OP_JUMP_TRUE||op.op==OP_JUMP_FALSE)assert(op.data.varIndex>j&&op.data.varIndex<=p.getBytecodeSize());}
        evaluateBytecode(out,p.getBytecode(),p.getBytecodeSize(),vars,arrays);
    }
    // Geometry: independent analytic distances, including higher coordinates.
    value("line(0,2,1+3i)",3);value("line(0,2,5+3i)",3);
    value("segment(0,2,5+4i)",5);value("line(2,2,5+4i)",5);
    value("triangle(0,4,4i,1+i)",1);value("triangle(0,4,4i,4+4i)",T(std::sqrt(8.0)));value("circle(1,2,1+5i)",3);value("rect(0,4+4i,2+3i)",D==2?1:0);
    value("rect(0,4+4i,7+8i)",5);value("distance(0,3+4i)",5);
    if constexpr(D==2){value("ellipsoid(0,2+4i,2)",0);value("ellipsoid(0,2+4i,4i)",0);value("ellipsoid(0,2+4i,6i)",1);value("ellipsoid(0,2+2i,6)",4);}
    else value("line(0,2,3j)",3);
    assert(!eval("circle(0,-1,z)").finite());
    assert(!eval("ellipsoid(0,2,z)").finite());
    std::cout<<D<<"D FP"<<sizeof(T)*8<<": "<<optimized<<" optimized/unoptimized trees and cases\n";
}
template<int F,int D> void fixedCases(){
    using S=BigFixed<F+2,F>;using H=FixedHyper<D,S>;
    H vars[]={H(2),H(1),H(3)};
    VariableEntry<D,H> entries[]={{"z",nullptr},{"c",nullptr},{"it",nullptr}};
    auto eval=[&](const std::string& s,bool opt=true){S::error=false;Parser<D,H> p(s.c_str(),s.size(),entries,3,nullptr,0);p.parse(opt);assert(p.getBytecodeSize());H r;fixedEvaluate(r,p.getBytecode(),p.getBytecodeSize(),vars);return r;};
    auto val=[&](const char* s,double expected){auto r=eval(s);assert(!S::error&&std::abs(r.v[0].toDouble()-expected)<1e-12);};
    val("-it",-3);auto minimum=eval("-9223372036854775808");assert(!S::error&&minimum.v[0].negative());val("0?1/0:7",7);val("0&&1/0",0);val("1||1/0",1);val("3!=4",1);
    val("line(0,2,1+3i)",3);val("segment(0,2,5+4i)",5);val("circle(1,2,1+5i)",3);
    val("rect(0,4+4i,7+8i)",5);val("triangle(0,4,4i,1+i)",1);
    if constexpr(D==2){val("ellipsoid(0,2+4i,6i)",1);val("distance(0,3e-20+4e-20i)",5e-20);}
    else val("line(0,2,3j)",3);
    for(const auto* s:{"z*z+c","z+c*z","(z*z)*(c*c)+z","z*(c*z+c)+it","(z^2+c)*z+it"}){
        auto a=eval(s);assert(!S::error);auto b=eval(s,false);assert(!S::error&&a==b);
    }
    eval("if(0,1/0,2)");assert(S::error);
    eval("circle(0,-1,z)");assert(S::error);
}
void complexOracle(){
    using H=Hypercomplex<2>;using C=std::complex<double>;H z,c,out;
    VariableEntry<2> vars[]={{"z",&z},{"c",&c}};
    std::mt19937 rng(41);
    for(int k=0;k<300;++k){
        C a(double(int(rng()%21)-10)/10.,double(int(rng()%21)-10)/10.),b(1.5,double(int(rng()%21)-10)/10.);
        z=H(a.real(),a.imag());c=H(b.real(),b.imag());
        std::pair<const char*,C> cases[]={{"(z*z+c)/(c+1)",(a*a+b)/(b+1.)},{"sin(z)+cos(c)",std::sin(a)+std::cos(b)},{"exp(z)*conj(c)",std::exp(a)*std::conj(b)},{"sqrt(c)+log(c)",std::sqrt(b)+std::log(b)}};
        for(auto [s,ref]:cases){Parser<2> p(s,std::strlen(s),vars,2,nullptr,0);p.parse();assert(p.getBytecodeSize());evaluateBytecode(out,p.getBytecode(),p.getBytecodeSize(),vars,nullptr);assert(std::abs(C(out.v[0],out.v[1])-ref)<1e-9);}
    }
}
int main(){
    nativeCases<2,float>();nativeCases<4,float>();nativeCases<8,float>();
    nativeCases<2,double>();nativeCases<4,double>();nativeCases<8,double>();
    fixedCases<4,2>();fixedCases<4,4>();fixedCases<4,8>();fixedCases<8,2>();fixedCases<8,4>();fixedCases<8,8>();fixedCases<16,2>();fixedCases<16,4>();fixedCases<16,8>();complexOracle();
    std::cout<<"PASS parser, bytecode, short circuit, geometry and complex oracle\n";
}
