#pragma once
#include "fixed_math.h"
#include "parser.h"

template<int D,class S>
void fixedEvaluate(FixedHyper<D,S>& out,const Instruction<D,FixedHyper<D,S>>* code,size_t count,const FixedHyper<D,S>* vars,const ArrayEntry* arrays=nullptr,ExpressionRNG* rng=nullptr){
    using H=FixedHyper<D,S>; H r[MAX_REGISTERS]{};
    for(size_t i=0;i<count&&!S::error;++i){
        auto& k=code[i];const auto& a=r[k.in1];const auto& b=r[k.in2];const auto& c=r[k.in3];H v;
        switch(k.op){
            case OP_CONSTANT:v=k.data.constant;break;
            case OP_LOAD_VAR:v=vars[k.data.varIndex];break;
            case OP_ADD:v=a+b;break;case OP_SUB:v=a-b;break;case OP_MUL:v=a*b;break;case OP_DIV:v=a/b;break;
            case OP_MUL_ADD:v=a*b+c;break;case OP_NEG:v=-a;break;
            case OP_MOD:for(int j=0;j<D;++j)v.v[j]=b.v[j].zero()?S():a.v[j]%b.v[j];break;
            case OP_ROUND:for(int j=0;j<D;++j)v.v[j]=a.v[j].round();break;
            case OP_COS_SIM:v=H(a.cosineSimilarity(b));break;case OP_POW:v=a.pow(b);break;
            case OP_CONJ:v=a.conj();break;case OP_ABS:for(int j=0;j<D;++j)v.v[j]=a.v[j].abs();break;
            case OP_MAG:v=H(a.norm());break;case OP_REAL:v=H(a.v[0]);break;case OP_IMAG:v=a;v.v[0]=S();break;
            case OP_I:case OP_J:case OP_K:case OP_L:case OP_M:case OP_N:case OP_O:{int j=int(k.op)-int(OP_I)+1;if(j<D)v=H(a.v[j]);break;}
            case OP_JUMP:i=k.data.varIndex-1;continue;
            case OP_JUMP_FALSE:if(a.v[0].zero())i=k.data.varIndex-1;continue;
            case OP_JUMP_TRUE:if(!a.v[0].zero())i=k.data.varIndex-1;continue;
            case OP_BOOL:v=H(int(!a.v[0].zero()));break;case OP_NOT:v=H(int(a.v[0].zero()));break;
            case OP_NE:v=H(int(!(a==b)));break;case OP_LE:v=H(int(a.compareNorm(b)<=0));break;case OP_GE:v=H(int(a.compareNorm(b)>=0));break;
            case OP_TRIANGLE:{
                const auto& q=r[k.in4];
                auto x=fixedGeometry<D,S>(Geometry::Segment,a,b,q),y=fixedGeometry<D,S>(Geometry::Segment,b,c,q),z=fixedGeometry<D,S>(Geometry::Segment,c,a,q);
                v=H(std::min({x,y,z}));break;
            }
            case OP_LINE:case OP_SEGMENT:case OP_CIRCLE:case OP_RECT:case OP_ELLIPSOID:case OP_DISTANCE:
                v=H(fixedGeometry<D,S>(geometryOperation(k.op),a,b,c));break;
            case OP_EQ:v=H(int(a==b));break;case OP_GT:v=H(int(a.compareNorm(b)>0));break;case OP_LT:v=H(int(a.compareNorm(b)<0));break;
            case OP_IF:v=a.v[0].zero()?c:b;break;
            case OP_MIN:v=a.compareNorm(b)<=0?a:b;break;case OP_MAX:v=a.compareNorm(b)>=0?a:b;break;
            case OP_DOT:for(int j=0;j<D;++j)v.v[j]=a.v[j]*b.v[j];break;
            case OP_SQRT:v=a.sqrt();break;case OP_LOG:v=a.log();break;case OP_EXP:v=a.exp();break;
            case OP_SIN:v=a.sin();break;case OP_COS:v=a.cos();break;case OP_TAN:v=a.tan();break;
            case OP_SINH:v=a.sinh();break;case OP_COSH:v=a.cosh();break;case OP_TANH:v=a.tanh();break;
            case OP_ARG:v=H(a.angle());break;
            case OP_SPIN:v=a.spin(b,c);break;case OP_ROTATION:v=a.rotate(b,c);break;case OP_RAND:v=H::random(a,b,c,rng);break;
            case OP_ARRAY_ACCESS:{
                if(arrays){
                    const auto& ar=arrays[k.data.arrayIndex];
                    auto index=a.v[0].magnitude();
                    // Compare exactly before converting the small in-range index.
                    if(!index.negative()&&index<S(int(ar.size)))v=H(S::fromDouble(ar.array[index.limbs[S::limbCount-S::fractionLimbs-1]]));
                }
                break;
            }
            case OP_GAMMA:v=a.gamma();break;case OP_ZETA:v=a.zeta();break;case OP_AIRY:v=a.airy();break;
            case OP_LOGN:v=a.log()/b.log();break;case OP_ROOT:v=a.pow(H(1)/b);break;
            case OP_SIGN:for(int j=0;j<D;++j)v.v[j]=S((a.v[j]>S(0))-(a.v[j]<S(0)));break;
            case OP_LERP:{S d;for(int j=0;j<D;++j)d+=a.v[j]*b.v[j];v=a+((d.negative()?-b:b)-a).scale(c.norm());break;}
            case OP_MIX:v=a+(b-a).scale(c.v[0]);break;
            case OP_COMPONENT_MIX:for(int j=0;j<D;++j)v.v[j]=a.v[j]+(b.v[j]-a.v[j])*c.v[j];break;
            default:S::fail();break;
        }
        r[k.out]=v;
    }
    out=r[0];
}
inline bool fixedSupported(OpCode op){
    switch(op){
        case OP_CONSTANT:case OP_LOAD_VAR:case OP_ADD:case OP_SUB:case OP_MUL:case OP_DIV:case OP_MUL_ADD:case OP_NEG:case OP_MOD:case OP_ROUND:case OP_COS_SIM:case OP_POW:
        case OP_CONJ:case OP_ABS:case OP_MAG:case OP_REAL:case OP_IMAG:case OP_I:case OP_J:case OP_K:case OP_L:case OP_M:case OP_N:case OP_O:
        case OP_NE:case OP_LE:case OP_GE:case OP_NOT:case OP_BOOL:case OP_JUMP:case OP_JUMP_FALSE:case OP_JUMP_TRUE:case OP_TRIANGLE:case OP_LINE:case OP_SEGMENT:case OP_CIRCLE:case OP_RECT:case OP_ELLIPSOID:case OP_DISTANCE:
        case OP_EQ:case OP_GT:case OP_LT:case OP_IF:case OP_MIN:case OP_MAX:case OP_DOT:case OP_SQRT:case OP_LOG:case OP_EXP:
        case OP_ARRAY_ACCESS:case OP_SPIN:case OP_ROTATION:case OP_RAND:case OP_GAMMA:case OP_ZETA:case OP_AIRY:case OP_SIN:case OP_COS:case OP_TAN:case OP_SINH:case OP_COSH:case OP_TANH:case OP_ARG:case OP_LOGN:case OP_ROOT:case OP_SIGN:case OP_LERP:case OP_MIX:case OP_COMPONENT_MIX:return true;
        default:return false;
    }
}

