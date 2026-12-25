#include <iostream>
#include <iomanip>
#include <sstream>
#include <limits>
#include <charconv>
#include <cctype>
#include "console_line.h"
#include "core/fixed_expression.h"

static bool plainConsole=false;

static int choice(const char* prompt){
    std::cout<<prompt<<std::flush;
    std::string line;
    if(!std::getline(std::cin,line))return -1;
    std::istringstream in(line);int n;char extra;
    return (in>>n)&&!(in>>extra)?n:-1;
}

template<class T> static std::string nativeFormat(T x,bool full){
    std::ostringstream out;
    if(full){
        // The terminating decimal of a finite binary float, including subnormals.
        constexpr int digits=std::numeric_limits<T>::digits-std::numeric_limits<T>::min_exponent;
        out<<std::fixed<<std::setprecision(digits)<<x;
        std::string s=out.str();
        if(s.find('.')!=std::string::npos){while(s.back()=='0')s.pop_back();if(s.back()=='.')s.pop_back();}
        return s;
    }
    out<<std::scientific<<std::setprecision(std::numeric_limits<T>::max_digits10-1)<<x;
    return out.str();
}

static std::string fixedScientific(std::string s){
    bool neg=s[0]=='-';if(neg)s.erase(0,1);
    auto point=s.find('.');if(point==std::string::npos)point=s.size();else s.erase(point,1);
    auto first=s.find_first_not_of('0');if(first==std::string::npos)return "0";
    int exponent=int(point)-int(first)-1;
    s.erase(0,first);
    constexpr size_t significant=17;
    if(s.size()>significant){
        bool round=s[significant]>='5';s.resize(significant);
        if(round){size_t i=s.size();while(i&&s[i-1]=='9')s[--i]='0';
            if(i)++s[i-1];else{s[0]='1';++exponent;}}
    }
    while(s.size()>1&&s.back()=='0')s.pop_back();
    if(s.size()>1)s.insert(1,".");
    return (neg?"-":"")+s+"e"+(exponent>=0?"+":"")+std::to_string(exponent);
}

template<int D,class H,class Eval,class Format>
void session(H (&vars)[5],Eval eval,Format format){
    bool full=false;
    const char* labels[]={"real","i","j","k","l","m","n","o"};
    auto print=[&](const char* name,const H& value){
        std::cout<<name<<": (";
        for(int i=0;i<D;++i)std::cout<<(i?", ":"")<<labels[i]<<"="<<format(value.v[i],full);
        std::cout<<")\n";
    };
    std::cout<<"Use z=expr or c=expr to assign, :full / :scientific to change display, :vars, exit.\n";
    std::string line;
    console::LineEditor editor(plainConsole);
    while(editor.read("> ",line)){
        std::string expr;for(unsigned char ch:line)if(!std::isspace(ch))expr+=char(ch);
        if(expr.empty())continue;
        if(expr=="exit"||expr==":quit")break;
        if(expr==":full"||expr==":scientific"){full=expr==":full";std::cout<<(full?"Exact decimal":"Compact scientific")<<" display\n";continue;}
        if(expr==":vars"){print("Z",vars[0]);print("C",vars[1]);print("phi",vars[2]);print("pi",vars[3]);print("e",vars[4]);continue;}
        int target=-1;
        if(expr.size()>2&&expr[1]=='='&&expr[2]!='='&&(expr[0]=='z'||expr[0]=='c')){target=expr[0]=='z'?0:1;expr.erase(0,2);}
        if(expr.empty()||expr.size()>=MAX_EXPR_SIZE){std::cout<<"Error: expression length must be 1..383\n";continue;}
        try{
            H value=eval(expr);
            if(target>=0)vars[target]=value;
            print("Result",value);
            print("Z",vars[0]);print("C",vars[1]);
        }catch(const std::exception& e){std::cout<<"Error: "<<e.what()<<'\n';}
    }
}

template<int D,class T> void nativeSession(){
    using H=Hypercomplex<D,T>;
    H vars[]={H(.5,1.5),H(1,-1),H(1.6180339887498948482),H(3.14159265358979323846),H(2.71828182845904523536)};
    if constexpr(D>=4){vars[1].v[2]=3;vars[1].v[3]=2;}
    const char* names[]={"z","c","phi","pi","e"};
    VariableEntry<D,H> entries[5];for(int i=0;i<5;++i)entries[i]={names[i],&vars[i]};
    double data[]={1,2,3,4,5};ArrayEntry arrays[]={{"array",data,5}};
    auto eval=[&](const std::string& expr){
        auto parser=std::make_unique<Parser<D,H>>(expr.c_str(),expr.size(),entries,5,arrays,1);parser->parse();
        if(!parser->getBytecodeSize())throw std::invalid_argument("invalid expression");
        H result;evaluateBytecode(result,parser->getBytecode(),parser->getBytecodeSize(),entries,arrays);
        if(!result.finite())throw std::domain_error("undefined operation or floating-point overflow");
        return result;
    };
    session<D>(vars,eval,[](T x,bool full){return nativeFormat(x,full);});
}

template<int D,int F> void fixedSession(){
    using S=BigFixed<F+2,F>;using H=FixedHyper<D,S>;
    S::error=false;
    H vars[]={H(S("0.5")),H(1),H(S("1.61803398874989484820458683436563811772030917980576286213544862270526046281890244970720720418939113748475408807538689175212663386222353693179318006076672635")),H(FixedMath<S>::pi()),H(FixedMath<S>::exp(S(1)))};
    vars[0].v[1]=S("1.5");vars[1].v[1]=S(-1);
    if constexpr(D>=4){vars[1].v[2]=S(3);vars[1].v[3]=S(2);}
    const char* names[]={"z","c","phi","pi","e"};
    VariableEntry<D,H> entries[5];for(int i=0;i<5;++i)entries[i]={names[i],&vars[i]};
    double data[]={1,2,3,4,5};ArrayEntry arrays[]={{"array",data,5}};
    auto eval=[&](const std::string& expr){
        S::error=false;
        auto parser=std::make_unique<Parser<D,H>>(expr.c_str(),expr.size(),entries,5,arrays,1);parser->parse();
        if(!parser->getBytecodeSize()||S::error)throw std::invalid_argument("invalid fixed expression");
        auto code=parser->getBytecode();auto count=parser->getBytecodeSize();
        for(size_t i=0;i<count;++i)if(!fixedSupported(code[i].op))throw std::invalid_argument("unsupported fixed operation");
        H result;fixedEvaluate(result,code,count,vars,arrays);
        if(S::error)throw std::domain_error("undefined operation or fixed-point range exceeded");
        return result;
    };
    std::cout<<"Fixed "<<F*32<<" fractional bits + 64 integer bits; compact display is rounded, :full is exact.\n";
    session<D>(vars,eval,[](const S& x,bool full){auto s=x.str();return full?s:fixedScientific(std::move(s));});
}
template<int D> void precision(int bits){
    switch(bits){case 32:nativeSession<D,float>();break;case 64:nativeSession<D,double>();break;
        case 128:fixedSession<D,4>();break;case 256:fixedSession<D,8>();break;case 512:fixedSession<D,16>();break;}
}
int main(int argc,char** argv){
    if(argc==2&&std::string(argv[1])=="--plain")plainConsole=true;
    else if(argc!=1){std::cerr<<"Usage: octofractalis-calculator [--plain]\n";return 1;}
    std::cout<<"OctoFractalis calculator v0.8.0\n";
    int dim=choice("Dimension (2 complex, 4 quaternion, 8 octonion): ");
    if(dim!=2&&dim!=4&&dim!=8){std::cerr<<"Invalid dimension\n";return 1;}
    int bits=choice("Precision (32 FP32, 64 FP64, 128/256/512 fixed): ");
    if(bits!=32&&bits!=64&&bits!=128&&bits!=256&&bits!=512){std::cerr<<"Invalid precision\n";return 1;}
    try{if(dim==2)precision<2>(bits);else if(dim==4)precision<4>(bits);else precision<8>(bits);}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
