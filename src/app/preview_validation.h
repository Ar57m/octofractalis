#pragma once
#include "core/app_core.h"

class PreviewValidation {
    struct Key {
        int dimension=0,bits=0,algorithm=-1;
        std::array<std::string,4> expressions{};
        std::string final;
        std::array<double,4> weights{},colors{};
        bool operator==(const Key&)const=default;
    };
    Key key;
    std::string message;

    template<int D,class H> static void parse(const std::string& expr){
        const char* names[]={"z","c","phi","pi","e","it","y","x"};
        VariableEntry<D,H> vars[8];for(int i=0;i<8;++i)vars[i]={names[i],nullptr};
        double data[1]{};ArrayEntry arrays[]={{"array",data,1}};
        auto p=std::make_unique<Parser<D,H>>(expr.c_str(),expr.size(),vars,8,arrays,1);
        p->parse();
        if(!p->getBytecodeSize())throw std::invalid_argument("invalid expression");
    }
    template<int D> static void validate(const Key& k,const std::string& expr){
        if(k.bits==32)parse<D,Hypercomplex<D,float>>(expr);
        else if(k.bits==64)parse<D,Hypercomplex<D,double>>(expr);
        else if(k.bits==128){using S=BigFixed<6,4>;S::error=false;FixedProgram<D,S> p(expr);}
        else if(k.bits==256){using S=BigFixed<10,8>;S::error=false;FixedProgram<D,S> p(expr);}
        else if(k.bits==512){using S=BigFixed<18,16>;S::error=false;FixedProgram<D,S> p(expr);}
        else throw std::invalid_argument("unsupported precision");
    }
    static std::string clean(const std::string& text){
        std::string s;for(unsigned char c:text)if(!std::isspace(c))s+=char(c);return s;
    }
public:
    const std::string& update(const AppState& s){
        Key next;
        next.dimension=s.mode;next.bits=s.exact.fractionBits?s.exact.fractionBits:s.nativeBits;next.algorithm=int(s.render_type);
        bool multi=s.render_type==RenderType::IFS||s.render_type==RenderType::Flame;
        for(int i=0;i<(multi?4:1);++i)next.expressions[i]=clean(s.expressionStorage[i]);
        if(s.render_type==RenderType::IFS){next.final=clean(s.orbit.ifsFinal);next.weights=s.orbit.ifsWeights;next.colors=s.orbit.ifsColors;}
        if(next==key)return message;
        key=std::move(next);message.clear();
        if(key.algorithm==int(RenderType::IFS)&&key.bits>64){message="IFS needs FP32 or FP64";return message;}
        auto check=[&](const std::string& expr,const std::string& label){
            if(expr.size()>=MAX_EXPR_SIZE){message=label+": expression too long";return false;}
            try{
                if(key.dimension==2)validate<2>(key,expr);
                else if(key.dimension==4)validate<4>(key,expr);
                else if(key.dimension==8)validate<8>(key,expr);
                else throw std::invalid_argument("unsupported dimension");
                return true;
            }catch(const std::exception& e){message=label+": "+e.what();return false;}
        };
        int count=0;double weight=0;
        for(int i=0;i<(multi?4:1);++i){
            if(key.expressions[i].empty())continue;
            ++count;
            if(!check(key.expressions[i],"Expression "+std::to_string(i+1)))return message;
            if(s.render_type==RenderType::IFS){
                if(!std::isfinite(key.weights[i])||key.weights[i]<0||
                   !std::isfinite(key.colors[i])||(key.colors[i]!=-1&&(key.colors[i]<0||key.colors[i]>1))){
                    message="Invalid IFS transform weight or color";return message;
                }
                weight+=key.weights[i];
            }
        }
        if(!count)message="At least one expression is required";
        else if(s.render_type==RenderType::IFS){
            if(!(weight>0)||!std::isfinite(weight))message="IFS needs a positive total transform weight";
            else if(!key.final.empty())check(key.final,"Final transform");
        }
        return message;
    }
};
