#pragma once




#include <cstdio>
#include <limits>
#include <algorithm>
#include "core/math_wrapper.h"
#include "hypercomplex_product.h"

#ifndef USE_CUDA
    #include <random>
    namespace ZetaTables {
        static const double Weights[33] = {
            9.999999998835846782e-01, -9.999999960418790579e-01, 9.999999345745891333e-01,
            -9.999992994125932455e-01, 9.999945356976240873e-01, -9.999669061508029699e-01,
            9.998379682656377554e-01, -9.993406364228576422e-01, 9.977243079338222742e-01,
            -9.932345065753906965e-01, 9.824589833151549101e-01, -9.599283437710255384e-01,
            9.186221712734550238e-01, -8.518968157004565001e-01, 7.565748791676014662e-01,
            -6.358337595593184233e-01, 5.000000000000000000e-01, -3.641662404406815767e-01,
            2.434251208323985338e-01, -1.481031842995434999e-01, 8.137782872654497623e-02,
            -4.007165622897446156e-02, 1.754101668484508991e-02, -6.765493424609303474e-03,
            2.275692066177725792e-03, -6.593635771423578262e-04, 1.620317343622446060e-04,
            -3.309384919703006744e-05, 5.464302375912666321e-06, -7.005874067544937134e-07,
            6.542541086673736572e-08, -3.958120942115783691e-09, 1.164153218269348145e-10
        };

        static const double LogK[33] = {
            0.0, 0.693147180559945286, 1.098612288668109782, 1.386294361119890572, 
            1.609437912434100282, 1.791759469228054957, 1.945910149055313232, 2.079441541679835748, 
            2.197224577336219564, 2.302585092994045901, 2.397895272798370669, 2.484906649788000355, 
            2.564949357461536739, 2.639057329615258407, 2.708050201102210064, 2.772588722239781145, 
            2.833213344056216165, 2.890371757896164517, 2.944438979166440262, 2.995732273553990854, 
            3.044522437723423014, 3.091042453358316067, 3.135494215929149675, 3.178053830347945752, 
            3.218875824868200564, 3.258096538021482136, 3.295836866004329124, 3.332204510175203804, 
            3.367295829986474143, 3.401197381662155461, 3.433987204485146272, 3.465735902799726542, 
            3.496507561466480229
        };

        static const double LN2 = 0.6931471805599452862;
        static const double LNPI = 1.1447298858494001741;
    }
#endif


template<int Dim,class DefaultType=::DefaultType>
class Hypercomplex {
    static constexpr DefaultType SeriesTolerance=sizeof(DefaultType)==sizeof(float)?1e-6f:1e-12;
private:
    HOST_DEVICE static inline DefaultType signDefaultType(const DefaultType value) {
        return (value > 0) - (value < 0);
    }
    HOST_DEVICE static inline DefaultType my_fmod(const DefaultType a, const DefaultType b) {
        if (!std::isfinite(a) || !std::isfinite(b)) return invalidValue();
        if (b == 0) return 0; // Component-wise modulo convention.
        auto r = std::fmod(a,b);
        return r != 0 && ((r < 0) != (b < 0)) ? r+b : r;
    }

    HOST_DEVICE static inline DefaultType combineDistances(const DefaultType baseDist, const Hypercomplex& q) {
        DefaultType totalMag = 0.0;
        mag(totalMag, q);
        DefaultType base2dMag = my_sqrt(q.v[0] * q.v[0] + q.v[1] * q.v[1]);
        DefaultType extraSq = (totalMag * totalMag) - (base2dMag * base2dMag);
        DefaultType extraDist = (extraSq > 0) ? my_sqrt(extraSq) : 0;

        return my_sqrt(baseDist * baseDist + extraDist * extraDist);
    }

public:
    using Scalar=DefaultType;
    DefaultType v[Dim];
    static DefaultType invalidValue(){return std::numeric_limits<DefaultType>::quiet_NaN();}
    bool finite() const {for(auto x:v)if(!std::isfinite(x))return false;return true;}
    static void invalid(Hypercomplex& out){out=Hypercomplex(invalidValue());}
    static DefaultType maxComponent(const Hypercomplex& a,int start=0){
        DefaultType m=0;for(int i=start;i<Dim;++i)m=std::max(m,my_abs(a.v[i]));return m;
    }
    static DefaultType stableNorm(const Hypercomplex& a,int start=0){
        DefaultType sum=0;for(int i=start;i<Dim;++i)sum+=a.v[i]*a.v[i];
        if(std::isfinite(sum)&&sum>=std::numeric_limits<DefaultType>::min())return my_sqrt(sum);
        for(int i=start;i<Dim;++i)if(!std::isfinite(a.v[i]))return my_sqrt(sum);
        auto m=maxComponent(a,start);if(m==0)return 0;
        sum=0;for(int i=start;i<Dim;++i){auto x=a.v[i]/m;sum+=x*x;}
        return m*my_sqrt(sum);
    }

    bool escapedRadius(double radius,DefaultType magSq)const{
        auto r2=radius*radius;
        if(std::isfinite(magSq)&&magSq>=std::numeric_limits<DefaultType>::min()&&
            std::isfinite(r2)&&r2>=std::numeric_limits<DefaultType>::min())return magSq>=r2;
        double sum=0;
        for(auto x:v){if(std::abs(double(x))>=radius)return true;auto t=double(x)/radius;sum+=t*t;}
        return sum>=1.0;
    }
    HOST_DEVICE inline Hypercomplex() {
        for(int i = 0; i < Dim; ++i) v[i] = 0.0;
    }

    HOST_DEVICE inline Hypercomplex(const DefaultType* values) {
        for(int i = 0; i < Dim; ++i) v[i] = (values[i]);
    }
    HOST_DEVICE Hypercomplex(const Hypercomplex&) = default;
    HOST_DEVICE Hypercomplex(DefaultType r, DefaultType i=0.0, DefaultType j=0.0, DefaultType k=0.0, DefaultType l=0.0, DefaultType m=0.0, DefaultType n=0.0, DefaultType o=0.0) {
        v[0] = (r);
        if constexpr (Dim >= 2) v[1] = (i);
        if constexpr (Dim >= 4) v[2] = (j), v[3] = (k);
        if constexpr (Dim >= 8) v[4] = (l), v[5] = (m), v[6] = (n), v[7] = (o);
    }

    HOST_DEVICE inline void set_raw(const DefaultType* values) {
        for(int i = 0; i < Dim; ++i) v[i] = values[i];
    }
    HOST_DEVICE inline void set_raw_r(const DefaultType value) {
        for(int i = 1; i < Dim; ++i) v[i] = 0.0;
        v[0]=value;
    }

    HOST_DEVICE inline Hypercomplex& operator=(const Hypercomplex& other) {
        for(int i = 0; i < Dim; ++i) v[i] = other.v[i];
        return *this;
    }

    HOST_DEVICE inline Hypercomplex& operator=(const DefaultType* values) {
        for(int i = 0; i < Dim; ++i) v[i] = (values[i]);
        return *this;
    }

    HOST_DEVICE inline Hypercomplex& operator=(const DefaultType& value) {
        v[0] = (value);
        for(int i = 1; i < Dim; ++i) v[i] = 0.0;
        return *this;
    }
        // Instance methods for convenience
    HOST_DEVICE inline Hypercomplex operator+(const Hypercomplex& other) const {
        Hypercomplex res;
        for(int i = 0; i < Dim; ++i) res.v[i] = (v[i] + other.v[i]);
        return res;
    }

    HOST_DEVICE inline Hypercomplex operator-(const Hypercomplex& other) const {
        Hypercomplex res;
        for(int i = 0; i < Dim; ++i) res.v[i] = (v[i] - other.v[i]);
        return res;
    }

    HOST_DEVICE inline Hypercomplex operator-(DefaultType value) const {
        Hypercomplex res = *this;
        res.v[0] = (res.v[0] - value);
        return res;
    }

    HOST_DEVICE inline Hypercomplex operator-() const {
        Hypercomplex res;
        for(int i = 0; i < Dim; ++i) res.v[i] = -v[i];
        return res;
    }

    HOST_DEVICE inline void operator*=(const Hypercomplex& other) {
        mul(*this, *this, other);
    }

    HOST_DEVICE inline Hypercomplex operator*(const Hypercomplex& other) const {
        Hypercomplex res;
        mul(res, *this, other);
        return res;
    }
    
    HOST_DEVICE inline Hypercomplex operator/(const Hypercomplex& other) const {
        Hypercomplex res;
        div(res, *this, other);
        return res;
    }
    
    Hypercomplex operator/(DefaultType scalar) const {
        Hypercomplex result = *this;
        for (int i = 0; i < Dim; ++i) {
            result.v[i] = (result.v[i] / scalar);
        }
        return result;
    }
    
    HOST_DEVICE inline bool operator==(const Hypercomplex& other) const {
        for(int i=0;i<Dim;++i)if(v[i]!=other.v[i])return false;
        return true; 
    }

    HOST_DEVICE Hypercomplex operator%(const Hypercomplex& other) const {
        Hypercomplex res;
        for(int i = 0; i < Dim; ++i) res.v[i] = my_fmod(v[i], other.v[i]);
        return res; 
    }

    static int compareNorm(const Hypercomplex& a,const Hypercomplex& b){
        DefaultType aa,bb;mag_squared(aa,a);mag_squared(bb,b);
        if(std::isfinite(aa)&&std::isfinite(bb)&&aa>=std::numeric_limits<DefaultType>::min()&&bb>=std::numeric_limits<DefaultType>::min())
            return (aa>bb)-(aa<bb);
        if(!a.finite()||!b.finite())return 0;
        auto m=std::max(maxComponent(a),maxComponent(b));if(m==0)return 0;
        aa=bb=0;for(int i=0;i<Dim;++i){auto x=a.v[i]/m,y=b.v[i]/m;aa+=x*x;bb+=y*y;}
        return (aa>bb)-(aa<bb);
    }
    HOST_DEVICE inline bool operator<(const Hypercomplex& other)const{return compareNorm(*this,other)<0;}
    HOST_DEVICE inline bool operator>(const Hypercomplex& other)const{return compareNorm(*this,other)>0;}

    HOST_DEVICE static inline void sum(Hypercomplex& out, const Hypercomplex& a, const Hypercomplex& b) {
        for(int i = 0; i < Dim; ++i) out.v[i] = (a.v[i] + b.v[i]);
    }
    HOST_DEVICE static inline void sub(Hypercomplex& out, const Hypercomplex& a, const Hypercomplex& b) {
        for(int i = 0; i < Dim; ++i) out.v[i] = (a.v[i] - b.v[i]);
    }

    HOST_DEVICE static inline void inv(Hypercomplex& out, const Hypercomplex& a) {
        div(out,Hypercomplex(1),a);
    }
    HOST_DEVICE static inline void div(Hypercomplex& out, const Hypercomplex& a, const Hypercomplex& b) {
        DefaultType d;mag_squared(d,b);
        // Normal-sized operands cannot overflow the product or underflow its scale.
        constexpr auto bound=DefaultType(1ULL<<32); // float and double safe common range
        auto ma=maxComponent(a);
        if(d>=DefaultType(1)/bound && d<=bound && ma>=DefaultType(1)/bound && ma<=bound){
            Hypercomplex r;mul(r,a,b.conj());auto inv=DefaultType(1)/d;
            for(int i=0;i<Dim;++i)out.v[i]=r.v[i]*inv;
            return;
        }
        if(!a.finite()||!b.finite()||b.isZero()){invalid(out);return;}
        auto mb=maxComponent(b);
        if(ma==0){out=Hypercomplex();return;}
        int ea,eb;std::frexp(ma,&ea);std::frexp(mb,&eb);
        Hypercomplex aa,bb,r;
        for(int i=0;i<Dim;++i){aa.v[i]=std::scalbn(a.v[i],-ea);bb.v[i]=std::scalbn(b.v[i],-eb);}
        mag_squared(d,bb);mul(r,aa,bb.conj());
        for(int i=0;i<Dim;++i)out.v[i]=std::scalbn(r.v[i]/d,ea-eb);
    }

    HOST_DEVICE static inline void mul(Hypercomplex& out,const Hypercomplex& a,const Hypercomplex& b){
        DefaultType res[Dim];hypercomplexProduct(res,a.v,b.v);
        for(int i=0;i<Dim;++i)out.v[i]=(res[i]);
    }

    HOST_DEVICE static inline void mul_sum(Hypercomplex& out, const Hypercomplex& a, const Hypercomplex& b, const Hypercomplex& c) {
        Hypercomplex tmp;
        mul(tmp, a, b);
        for(int i = 0; i < Dim; ++i)
            out.v[i] = (tmp.v[i] + c.v[i]);
    }









    HOST_DEVICE static inline void rotate_in_circle(Hypercomplex& out, const Hypercomplex& a, const Hypercomplex& angle, const Hypercomplex& axis) {
        DefaultType angle_in_radians = angle.v[0];
        const DefaultType cos_angle = my_cos(angle_in_radians);
        const DefaultType sin_angle = my_sin(angle_in_radians);

        // Copy input to output first (preserves components not being rotated)
        out = a;

        int idx_i = -1;
        int idx_j = -1;

        DefaultType axis_m;
        mag(axis_m, axis);
        int selector = axis_m>=0&&axis_m<28 ? static_cast<int>(axis_m) : -1;

        switch (selector) {
            case 0:  idx_i = 0; idx_j = 1; break; // (real, imag)
            case 1:  idx_i = 0; idx_j = 2; break; // (real, j)
            case 2:  idx_i = 0; idx_j = 3; break; // (real, k)
            case 3:  idx_i = 0; idx_j = 4; break; // (real, l)
            case 4:  idx_i = 0; idx_j = 5; break; // (real, m)
            case 5:  idx_i = 0; idx_j = 6; break; // (real, n)
            case 6:  idx_i = 0; idx_j = 7; break; // (real, o)
            case 7:  idx_i = 1; idx_j = 2; break; // (imag, j)
            case 8:  idx_i = 1; idx_j = 3; break; // (imag, k)
            case 9:  idx_i = 1; idx_j = 4; break; // (imag, l)
            case 10: idx_i = 1; idx_j = 5; break; // (imag, m)
            case 11: idx_i = 1; idx_j = 6; break; // (imag, n)
            case 12: idx_i = 1; idx_j = 7; break; // (imag, o)
            case 13: idx_i = 2; idx_j = 3; break; // (j, k)
            case 14: idx_i = 2; idx_j = 4; break; // (j, l)
            case 15: idx_i = 2; idx_j = 5; break; // (j, m)
            case 16: idx_i = 2; idx_j = 6; break; // (j, n)
            case 17: idx_i = 2; idx_j = 7; break; // (j, o)
            case 18: idx_i = 3; idx_j = 4; break; // (k, l)
            case 19: idx_i = 3; idx_j = 5; break; // (k, m)
            case 20: idx_i = 3; idx_j = 6; break; // (k, n)
            case 21: idx_i = 3; idx_j = 7; break; // (k, o)
            case 22: idx_i = 4; idx_j = 5; break; // (l, m)
            case 23: idx_i = 4; idx_j = 6; break; // (l, n)
            case 24: idx_i = 4; idx_j = 7; break; // (l, o)
            case 25: idx_i = 5; idx_j = 6; break; // (m, n)
            case 26: idx_i = 5; idx_j = 7; break; // (m, o)
            case 27: idx_i = 6; idx_j = 7; break; // (n, o)
            default: break;
        }

        // Apply rotation logic using the input 'a' and writing to 'out'
        if (idx_i >= 0 && idx_j < Dim) {
            const auto u=a.v[idx_i],v=a.v[idx_j];
            out.v[idx_i] = (u * cos_angle - v * sin_angle);
            out.v[idx_j] = (u * sin_angle + v * cos_angle);
        }
    }

    HOST_DEVICE static inline void rotation(Hypercomplex& out, const Hypercomplex& input, const Hypercomplex& angle, const Hypercomplex& axis) {
        DefaultType angle_d = angle.v[0];
        
        // Handle Dim=2 (Complex) separately as the sandwich product is identity in commutative fields
        if constexpr (Dim == 2) {
            // Standard 2D rotation: out = input * exp(i * angle)
            DefaultType c = my_cos(angle_d);
            DefaultType s = my_sin(angle_d);
            Hypercomplex rotor;
            rotor.v[0] = c;
            rotor.v[1] = s;
            mul(out, input, rotor);
            return;
        }

        // For Dim 4 and 8: Use the Sandwich Product (R * input * conj(R))
        DefaultType half_angle_sin = my_sin(angle_d / DefaultType(2));
        DefaultType half_angle_cos = my_cos(angle_d / DefaultType(2));

        // 1. Calculate magnitude of the vector (imaginary) part of the axis
        DefaultType vec_mag = 0.0;
        Hypercomplex axis_ = axis;
        imag_mag(vec_mag, axis_);
        // 2. Construct the Rotor (Quaternion/Octonion style)
        Hypercomplex rotor;
        rotor.v[0] = half_angle_cos;
        
        if (vec_mag > 0) {
            for (int i = 1; i < Dim; ++i) {
                rotor.v[i] = (axis_.v[i]/vec_mag)*half_angle_sin;
            }
        } else {
            // If axis is null, return input unchanged
            out = input;
            return;
        }

        // 3. Apply the sandwich: out = (rotor * input) * conj(rotor)
        Hypercomplex intermediate;
        mul(intermediate, rotor, input);
        mul(out, intermediate, rotor.conj());
    }





    


    HOST_DEVICE static inline void sign(Hypercomplex& out, const Hypercomplex& other) {
        for (int i = 0; i < Dim; ++i) {
            out.v[i] = signDefaultType(other.v[i]);
        }
    }
    
    HOST_DEVICE static inline void abs(Hypercomplex& out, const Hypercomplex& other) {
        for (int i = 0; i < Dim; ++i) {
            out.v[i] = my_abs(other.v[i]);
        }
    }

    HOST_DEVICE static inline void round(Hypercomplex& out, const Hypercomplex& other) {
        for (int i = 0; i < Dim; ++i) {
            out.v[i] = my_round(other.v[i]);
        }
    }
    
    HOST_DEVICE static inline void dot(DefaultType& out, const Hypercomplex& a, const Hypercomplex& b) {
        DefaultType sum_ = 0.0;
    
        for (int i = 0; i < Dim; ++i) {
            sum_ += a.v[i] * b.v[i];
        }
    
        out = (sum_);
    }
    
    HOST_DEVICE static inline void hc_dot(Hypercomplex& out, const Hypercomplex& a, const Hypercomplex& b) {
        for (int i = 0; i < Dim; ++i) {
            out.v[i] = (a.v[i] * b.v[i]);
        }
    }

    HOST_DEVICE static inline void imag_mag(DefaultType& out, const Hypercomplex& other) {
        out=stableNorm(other,1);
    }
    
    HOST_DEVICE static inline void mag_squared(DefaultType& out, const Hypercomplex& other) {
        DefaultType sum = 0.0;
        for(int i = 0; i < Dim; ++i) sum += other.v[i] * other.v[i];
        out = (sum);
    }

    HOST_DEVICE static inline void mag(DefaultType& out, const Hypercomplex& other) {
        out=stableNorm(other);
    }
    HOST_DEVICE static inline DefaultType mag(const Hypercomplex& other){return stableNorm(other);}

    HOST_DEVICE static inline void hc_mag(Hypercomplex& out, const Hypercomplex& other) {
        DefaultType m; mag(m,other); out=Hypercomplex(m);
    }

    HOST_DEVICE static inline void get_imag(Hypercomplex& out, const Hypercomplex& other) {
        for(int i = 1; i < Dim; ++i) out.v[i] = other.v[i];
        out.v[0] = 0.0;
    }

    HOST_DEVICE inline Hypercomplex conj() const {
        Hypercomplex res;
        res.v[0] = v[0];
        for(int i = 1; i < Dim; ++i) res.v[i] = -v[i];
        return res;
    }

    HOST_DEVICE static inline void arg(DefaultType& out, const Hypercomplex& a) {
        DefaultType img_mag = 0.0;
        imag_mag(img_mag, a);

        if constexpr(Dim==2)out=my_atan2(a.v[1],a.v[0]);
        else if(!std::isfinite(img_mag)&&a.finite()){
            auto scale=maxComponent(a);Hypercomplex q;for(int i=0;i<Dim;++i)q.v[i]=a.v[i]/scale;
            out=my_atan2(stableNorm(q,1),q.v[0]);
        }else out=my_atan2(img_mag,a.v[0]);
    }

    HOST_DEVICE static inline void hc_arg(Hypercomplex& out, const Hypercomplex& a) {
        DefaultType ar = 0.0;
        arg(ar,a);
        out = Hypercomplex(ar);
    }

    HOST_DEVICE inline bool isZero() const {
        for (int i = 0; i < Dim; ++i) {
            if (v[i] != 0)
                return false;
        }
        return true;
    }
    HOST_DEVICE inline bool isReal() const {
        for (int i = 1; i < Dim; ++i) {
            if (v[i] != 0)
                return false;
        }
        return true;
    }

    HOST_DEVICE static inline void maximum(Hypercomplex& out, const Hypercomplex& a, const Hypercomplex& b) {
        out=compareNorm(a,b)<0?b:a;
    }
    HOST_DEVICE static inline void minimum(Hypercomplex& out,const Hypercomplex& a,const Hypercomplex& b){
        out=compareNorm(a,b)>0?b:a;
    }

    HOST_DEVICE static inline void cosSim(Hypercomplex& out, const Hypercomplex& a, const Hypercomplex& b) {
        if(!a.finite()||!b.finite()){invalid(out);return;}
        auto ma=maxComponent(a),mb=maxComponent(b);
        if(ma==0||mb==0){out=0.0;return;}
        DefaultType d=0,aa=0,bb=0;
        for(int i=0;i<Dim;++i){auto x=a.v[i]/ma,y=b.v[i]/mb;d+=x*y;aa+=x*x;bb+=y*y;}
        out.set_raw_r(d/my_sqrt(aa*bb));
    }

    HOST_DEVICE static inline void legacy_lerp(Hypercomplex& out,const Hypercomplex& a,const Hypercomplex& b,const Hypercomplex& param){
        DefaultType t,d;mag(t,param);dot(d,a,b);DefaultType sign=d<0?-1:1;
        for(int i=0;i<Dim;++i)out.v[i]=(a.v[i]+t*(b.v[i]*sign-a.v[i]));
    }
    HOST_DEVICE static inline void lerp(
        Hypercomplex& out,
        const Hypercomplex& a,
        const Hypercomplex& b,
        DefaultType t
    ) {
        for (int i = 0; i < Dim; ++i) {
            out.v[i] = (a.v[i] + t * (b.v[i] - a.v[i]) );
        }
    }

HOST_DEVICE static inline void lerp(
    Hypercomplex& out,
    const Hypercomplex& a,
    const Hypercomplex& b,
    const Hypercomplex& t)
{
    for (int i = 0; i < Dim; ++i)
        out.v[i] = (a.v[i] + (b.v[i] - a.v[i]) * t.v[i]);
    
}








    

    HOST_DEVICE static inline void sqrt(Hypercomplex& out, const Hypercomplex& input) {
        const Hypercomplex a=input;
        if(!a.finite()){invalid(out);return;}
        auto scale=maxComponent(a);
        if(scale==0){out=a;return;}
        Hypercomplex q;for(int i=0;i<Dim;++i)q.v[i]=a.v[i]/scale;
        auto m=mag(q), mi=stableNorm(q,1), rootScale=my_sqrt(scale);
        if(q.v[0]>=0){
            auto r=my_sqrt((m+q.v[0])*DefaultType(0.5))*rootScale;
            out.v[0]=r;for(int i=1;i<Dim;++i)out.v[i]=(a.v[i]/r)*DefaultType(0.5);
        }else{
            auto t=my_sqrt((m-q.v[0])*DefaultType(0.5))*rootScale;
            auto origMi=stableNorm(a,1);
            out.v[0]=(origMi/t)*DefaultType(0.5);
            if(!std::isfinite(origMi)){
                out.v[0]=(mi/my_sqrt((m-q.v[0])*DefaultType(0.5)))*rootScale*DefaultType(0.5);
                for(int i=1;i<Dim;++i)out.v[i]=(q.v[i]/mi)*t;
            }else for(int i=1;i<Dim;++i)out.v[i]=origMi==0?0:(a.v[i]/origMi)*t;
            if(origMi==0)out.v[1]=Dim==2?std::copysign(t,a.v[1]):t;
        }
    }

    HOST_DEVICE static inline void exp(Hypercomplex& out, const Hypercomplex& a) {
        DefaultType mi;
        imag_mag(mi, a);
        DefaultType e_real = my_exp(a.v[0]);

        if (mi == 0) {
            out.v[0] = (e_real);
            for (int i = 1; i < Dim; ++i) out.v[i] = 0.0;
        } else {
            out.v[0] = (e_real * my_cos(mi));
            DefaultType factor = e_real * (my_sin(mi) / mi);
            for (int i = 1; i < Dim; ++i) 
                out.v[i] = (a.v[i] * factor);
        }
    }

    HOST_DEVICE static inline void log(Hypercomplex& out, const Hypercomplex& input) {
        const Hypercomplex a=input;
        DefaultType mi;
        imag_mag(mi, a);

        if(a.isZero()||!a.finite()){invalid(out);return;}
        auto scale=maxComponent(a);DefaultType sum=0;
        for(auto x:a.v){auto t=x/scale;sum+=t*t;}
        out.v[0]=my_log(scale)+DefaultType(0.5)*my_log(sum);

        if (mi == 0) {
            for (int i = 1; i < Dim; ++i) out.v[i] = 0.0;
            // Branch cut: log of negative real has an imaginary part of pi*i
            if (a.v[0] < 0.0) out.v[1] = Dim==2?std::copysign(DefaultType(3.14159265358979323846),a.v[1]):DefaultType(3.14159265358979323846); 
        } else {
            DefaultType factor;
            if(!std::isfinite(mi)){
                Hypercomplex q;for(int i=0;i<Dim;++i)q.v[i]=a.v[i]/scale;
                auto qm=stableNorm(q,1);factor=my_atan2(qm,q.v[0]);
                for(int i=1;i<Dim;++i)out.v[i]=(q.v[i]/qm)*factor;
            }else{
                factor=my_atan2(mi,a.v[0]);
                for(int i=1;i<Dim;++i)out.v[i]=(a.v[i]/mi)*factor;
            }
        }
    }

    HOST_DEVICE static inline void logn(Hypercomplex& out, const Hypercomplex& a, const Hypercomplex& b) {
        Hypercomplex temp, temp1;
        log(temp, a);
        log(temp1, b);
        div(out, temp, temp1);
    }

    HOST_DEVICE static inline void pow(Hypercomplex& out, const Hypercomplex& a, const Hypercomplex& b) {
        const auto expReal=b.v[0];
        bool integer=true;for(int i=1;i<Dim;++i)if(b.v[i]!=0)integer=false;
        if(integer && expReal>=-65536 && expReal<=65536 && expReal==int(expReal)){
            int n=int(expReal);Hypercomplex base=a,result(1.0);
            if(n<0){inv(base,a);n=-n;}
            while(n){if(n&1)mul(result,result,base);n>>=1;if(n)mul(base,base,base);}
            out=result;return;
        }
        if(a.isZero()){
            if(b.isReal()&&b.v[0]>0)out=Hypercomplex();
            else if(b.isZero())out=Hypercomplex(1);
            else invalid(out);
            return;
        }

        Hypercomplex temp_log, temp_mul;
        log(temp_log, a);
        mul(temp_mul, temp_log, b);
        exp(out, temp_mul);
    }

    HOST_DEVICE static inline void root(Hypercomplex& out, const Hypercomplex& a, const Hypercomplex& b) {
        if(b.isZero()){invalid(out);return;}
        Hypercomplex inv_b;
        inv(inv_b, b); 
        pow(out, a, inv_b);
    }

    HOST_DEVICE static inline void sin(Hypercomplex& out, const Hypercomplex& input) {
        const Hypercomplex a=input;
        DefaultType mi;
        imag_mag(mi, a);
        out.v[0] = (my_sin(a.v[0]) * my_cosh(mi));

        if (mi == 0) {
            for (int i = 1; i < Dim; ++i) out.v[i] = 0.0;
        } else {
            DefaultType scale = my_cos(a.v[0]) * (my_sinh(mi) / mi);
            for (int i = 1; i < Dim; ++i) out.v[i] = (a.v[i] * scale);
        }
    }

    HOST_DEVICE static inline void cos(Hypercomplex& out, const Hypercomplex& input) {
        const Hypercomplex a=input;
        DefaultType mi;
        imag_mag(mi, a);
        out.v[0] = (my_cos(a.v[0]) * my_cosh(mi));

        if (mi == 0) {
            for (int i = 1; i < Dim; ++i) out.v[i] = 0.0;
        } else {
            DefaultType scale = -my_sin(a.v[0]) * (my_sinh(mi) / mi);
            for (int i = 1; i < Dim; ++i) out.v[i] = (a.v[i] * scale);
        }
    }

    HOST_DEVICE static inline void tan(Hypercomplex& out, const Hypercomplex& a) {
        auto m=stableNorm(a,1);
        if(m>20 && a.finite()){
            const auto q=a;auto t=my_exp(-2*m),si=my_sin(q.v[0]),co=my_cos(q.v[0]);
            auto d=1+2*t*(co*co-si*si)+t*t;
            out.v[0]=4*t*si*co/d;
            for(int i=1;i<Dim;++i)out.v[i]=(q.v[i]/m)*(1-t*t)/d;
            return;
        }
        Hypercomplex s, c;
        sin(s, a); 
        cos(c, a);
        div(out, s, c);
    }

    HOST_DEVICE static inline void sinh(Hypercomplex& out, const Hypercomplex& input) {
        const Hypercomplex a=input;
        DefaultType mi;
        imag_mag(mi, a);
        out.v[0] = (my_sinh(a.v[0]) * my_cos(mi));

        if (mi == 0) {
            for (int i = 1; i < Dim; ++i) out.v[i] = 0.0;
        } else {
            DefaultType scale = my_cosh(a.v[0]) * (my_sin(mi) / mi);
            for (int i = 1; i < Dim; ++i) out.v[i] = (a.v[i] * scale);
        }
    }

    HOST_DEVICE static inline void cosh(Hypercomplex& out, const Hypercomplex& input) {
        const Hypercomplex a=input;
        DefaultType mi;
        imag_mag(mi, a);
        out.v[0] = (my_cosh(a.v[0]) * my_cos(mi));

        if (mi == 0) {
            for (int i = 1; i < Dim; ++i) out.v[i] = 0.0;
        } else {
            DefaultType scale = my_sinh(a.v[0]) * (my_sin(mi) / mi);
            for (int i = 1; i < Dim; ++i) out.v[i] = (a.v[i] * scale);
        }
    }

    HOST_DEVICE static inline void tanh(Hypercomplex& out, const Hypercomplex& a) {
        if(my_abs(a.v[0])>20 && a.finite()){
            const auto q=a;auto m=stableNorm(q,1),t=my_exp(-2*my_abs(q.v[0])),si=my_sin(m),co=my_cos(m);
            auto d=1+2*t*(co*co-si*si)+t*t;
            out.v[0]=std::copysign((1-t*t)/d,q.v[0]);
            for(int i=1;i<Dim;++i)out.v[i]=m==0?0:(q.v[i]/m)*4*t*si*co/d;
            return;
        }
        Hypercomplex s, c;
        sinh(s, a); 
        cosh(c, a);
        div(out, s, c);
    }












    HOST_DEVICE static inline void gamma(Hypercomplex& out, const Hypercomplex& a) {
        if constexpr(sizeof(DefaultType)==sizeof(float)){
            using Wide=Hypercomplex<Dim,double>;
            Wide input,result;for(int j=0;j<Dim;++j)input.v[j]=a.v[j];
            Wide::gamma(result,input);for(int j=0;j<Dim;++j)out.v[j]=DefaultType(result.v[j]);return;
        }
        if(a.isReal()){
            if(a.v[0]<=0&&a.v[0]==my_floor(a.v[0])){invalid(out);return;}
            out=Hypercomplex(my_tgamma(a.v[0]));return;
        }
        if(a.v[0]<0.5){
            const Hypercomplex q=a;Hypercomplex t,g,d;
            gamma(g,Hypercomplex(1)-q);
            sin(t,Hypercomplex(DefaultType(3.14159265358979323846))*q);
            mul(d,t,g);div(out,Hypercomplex(DefaultType(3.14159265358979323846)),d);return;
        }
        static constexpr DefaultType lanczos_coeffs[9] = {
            0.99999999999980993,
            676.5203681218851,
            -1259.1392167224028,
            771.32342877765313,
            -176.61502916214059,
            12.507343278686905,
            -0.13857109526572012,
            9.9843695780195716e-6,
            1.5056327351493116e-7
        };
    
        Hypercomplex z, x, c, tmp;
    
        // z = a - 1
        sub(z, a, Hypercomplex(1.0));
    
        // x = coeff[0]
        x = Hypercomplex(lanczos_coeffs[0]);
    
        for (int i = 1; i < 9; ++i) {
    
            // c = z + i
            sum(c, z, Hypercomplex(static_cast<DefaultType>(i)));
    
            // tmp = coeff[i] / c
            div(tmp, Hypercomplex(lanczos_coeffs[i]), c);
    
            // x += tmp
            sum(x, x, tmp);
        }
    
        // c = z + 7.5
        sum(c, z, Hypercomplex(7.5));
    
        // z = c^(z + 0.5)
        sum(tmp, z, Hypercomplex(0.5));
        pow(z, c, tmp);
    
        // z *= sqrt(2*pi)
        mul(z, Hypercomplex(2.50662827463100050241), z);
    
        // tmp = e^(-c)
        exp(tmp, -c);
    
        // z *= e^(-c)
        mul(z, z, tmp);
    
        // out = z * x
        mul(out, z, x);
    }




    #ifndef USE_CUDA
    // High-precision precomputed constants for Riemann Zeta (N=32)
    HOST_DEVICE static inline void zeta_series_cpu(Hypercomplex& out, const Hypercomplex& s) {
        Hypercomplex eta_sum(0.0);
        Hypercomplex term, denom, tmp;
    
        // k=0 is always Weights[0] because (1)^-s = 1
        eta_sum = Hypercomplex(ZetaTables::Weights[0]);
    
        for (int k = 1; k <= 32; ++k) {
    
            // term = exp(-s * ln(k+1))
            mul(tmp, s, Hypercomplex(ZetaTables::LogK[k]));
            exp(term, -tmp);
    
            // eta_sum += term * weight[k]
            mul(tmp, term, Hypercomplex(ZetaTables::Weights[k]));
            sum(eta_sum, eta_sum, tmp);
        }
    
        // denom = 1 - 2^(1-s)
        sub(tmp, Hypercomplex(1.0), s);
        mul(tmp, tmp, Hypercomplex(ZetaTables::LN2));
    
        exp(denom, tmp);
        sub(denom, Hypercomplex(1.0), denom);
    
        if (denom.isZero()) {
            invalid(out);
        } else {
            div(out, eta_sum, denom);
        }
    }
    #else
    HOST_DEVICE static inline void zeta_series(Hypercomplex& out, const Hypercomplex& s) {
        const int N = 32;
    
        Hypercomplex eta_sum(0.0);
        Hypercomplex term, tmp;
    
        for (int k = 0; k <= N; ++k) {
    
            // scalar coefficient
            DefaultType wk = 0.0;
            DefaultType binom = 1.0;
    
            DefaultType cur_weight =
                1.0 / (double)(1ULL << (k + 1));
    
            for (int j = k; j <= N; ++j) {
                wk += cur_weight * binom;
    
                binom =
                    binom *
                    (DefaultType)(j + 1) /
                    (DefaultType)(j + 1 - k);
    
                cur_weight *= 0.5;
            }
    
            DefaultType sign =
                (k & 1) ? -1.0 : 1.0;
    
            DefaultType coeff = sign * wk;
    
            // term = exp(-s * ln(k+1))
            mul(tmp, s, Hypercomplex(my_log((DefaultType)(k + 1))));
            exp(term, -tmp);
    
            // accumulate
            mul(tmp, term, Hypercomplex(coeff));
            sum(eta_sum, eta_sum, tmp);
        }
    
        // denom = 1 - 2^(1-s)
        Hypercomplex denom;
    
        sub(tmp, Hypercomplex(1.0), s);
        mul(tmp, tmp, Hypercomplex(0.6931471805599452862));
    
        exp(denom, tmp);
    
        sub(denom, Hypercomplex(1.0), denom);
    
        if (denom.isZero()) {
            invalid(out);
        } else {
            div(out, eta_sum, denom);
        }
    }
    #endif
    
    
    // Main zeta function – no recursion, minimal stack.
    HOST_DEVICE static inline void zeta(Hypercomplex& out, const Hypercomplex& s) {
        if constexpr(sizeof(DefaultType)==sizeof(float)){
            using Wide=Hypercomplex<Dim,double>;
            Wide input,result;for(int j=0;j<Dim;++j)input.v[j]=s.v[j];
            Wide::zeta(result,input);for(int j=0;j<Dim;++j)out.v[j]=DefaultType(result.v[j]);return;
        }
    
        const Hypercomplex ONE(1.0);
        const Hypercomplex TWO(2.0);
        const Hypercomplex PI(3.14159265358979323846);
    
        // ----- 1. exact special cases -----
    
        if (s.isReal()) {
    
            DefaultType r = s.v[0];
    
            if (r == 1.0) {
                invalid(out);
                return;
            }
    
            if (r == 0) {
                out.set_raw_r(-0.5);
                return;
            }
    
            // trivial zeros at negative even integers
            if (r < 0.0) {
    
                DefaultType half = r * 0.5;
    
                if (half == my_round(half)) {
                    out.set_raw_r(0.0);
                    return;
                }
            }
        }
    
        // ----- 2. reflection formula for Re(s) < 0.5 -----
    
    #ifndef USE_CUDA
    
        if (s.v[0] < 0.5) {
    
            Hypercomplex one_minus_s;
            sub(one_minus_s, ONE, s);
    
            Hypercomplex zeta_1ms;
            zeta_series_cpu(zeta_1ms, one_minus_s);
    
            Hypercomplex gamma_1ms;
            gamma(gamma_1ms, one_minus_s);
    
            // sin(pi*s/2)
            Hypercomplex sin_term, tmp;
    
            mul(tmp, s, Hypercomplex(0.5));
            mul(tmp, tmp, PI);
    
            sin(sin_term, tmp);
    
            // 2^s
            Hypercomplex two_pow_s;
            mul(tmp, s, Hypercomplex(ZetaTables::LN2));
            exp(two_pow_s, tmp);
    
            // pi^(s-1)
            Hypercomplex pi_pow_sm1;
            sub(tmp, s, ONE);
            mul(tmp, tmp, Hypercomplex(ZetaTables::LNPI));
    
            exp(pi_pow_sm1, tmp);
    
            // out = 2^s * pi^(s-1) * sin(...) * gamma(...) * zeta(...)
            mul(out, two_pow_s, pi_pow_sm1);
            mul(out, out, sin_term);
            mul(out, out, gamma_1ms);
            mul(out, out, zeta_1ms);
    
            return;
        }
    
        // ----- 3. direct Euler series -----
    
        zeta_series_cpu(out, s);
    
    #else
    
        if (s.v[0] < 0.5) {
    
            Hypercomplex one_minus_s;
            sub(one_minus_s, ONE, s);
    
            Hypercomplex zeta_1ms;
            zeta_series(zeta_1ms, one_minus_s);
    
            Hypercomplex gamma_1ms;
            gamma(gamma_1ms, one_minus_s);
    
            // sin(pi*s/2)
            Hypercomplex sin_term, tmp;
    
            mul(tmp, s, Hypercomplex(0.5));
            mul(tmp, tmp, PI);
    
            sin(sin_term, tmp);
    
            // 2^s
            Hypercomplex two_pow_s;
    
            mul(tmp, s,
                Hypercomplex(0.6931471805599452862));
    
            exp(two_pow_s, tmp);
    
            // pi^(s-1)
            Hypercomplex pi_pow_sm1;
    
            sub(tmp, s, ONE);
    
            mul(tmp, tmp,
                Hypercomplex(1.1447298858494001741));
    
            exp(pi_pow_sm1, tmp);
    
            // final multiplication chain
            mul(out, two_pow_s, pi_pow_sm1);
            mul(out, out, sin_term);
            mul(out, out, gamma_1ms);
            mul(out, out, zeta_1ms);
    
            return;
        }
        // ----- 3. direct Euler series -----
        zeta_series(out, s);
    
    #endif
    }
    
    static Hypercomplex airyAsymptotic(const Hypercomplex& z){
        Hypercomplex root,fourth,exponent,decay;
        sqrt(root,z);sqrt(fourth,root);
        exponent=(z*root)*Hypercomplex(DefaultType(2.0/3));
        const Hypercomplex inverse=Hypercomplex(1)/exponent;
        Hypercomplex term(1),sum(1);
        DefaultType previous=1;
        for(int k=1;k<=200;++k){
            term=(term*inverse)*Hypercomplex(DefaultType(-double((6*k-5)*(6*k-1))/(72*k)));
            auto size=mag(term);if(size>previous)break;sum=sum+term;previous=size;
            if(size<=std::numeric_limits<DefaultType>::epsilon()*mag(sum))break;
        }
        exp(decay,-exponent);
        return (decay*sum)/(fourth*Hypercomplex(DefaultType(3.5449077018110320546)));
    }

    HOST_DEVICE static inline void airy(Hypercomplex& out, const Hypercomplex& input) {
        if constexpr(sizeof(DefaultType)==sizeof(float)){
            using Wide=Hypercomplex<Dim,double>;
            Wide z,r;for(int j=0;j<Dim;++j)z.v[j]=input.v[j];
            Wide::airy(r,z);for(int j=0;j<Dim;++j)out.v[j]=DefaultType(r.v[j]);return;
        }
        if(input.isReal()&&input.v[0]>120&&std::isfinite(input.v[0])){out=Hypercomplex();return;}
        const auto size=mag(input);
        if(!std::isfinite(size)){invalid(out);return;}
        if(size>=8){
            if(input.isReal()&&input.v[0]<0){
                const auto x=-input.v[0],xi=DefaultType(2.0/3)*x*my_sqrt(x);
                if(!std::isfinite(xi)){invalid(out);return;}
                DefaultType term=1,even=1,odd=0;
                for(int k=1;k<=200;++k){
                    auto next=term*DefaultType(double((6*k-5)*(6*k-1))/(72*k))/xi;
                    if(next>term)break;term=next;
                    auto signedTerm=(k/2)%2?-term:term;
                    if(k%2)odd+=signedTerm;else even+=signedTerm;
                    if(term<std::numeric_limits<DefaultType>::epsilon())break;
                }
                auto angle=xi+DefaultType(0.78539816339744830962);
                out=Hypercomplex((my_sin(angle)*even-my_cos(angle)*odd)/(DefaultType(1.7724538509055160273)*my_sqrt(my_sqrt(x))));return;
            }
            if(input.v[0]>=0){out=airyAsymptotic(input);return;}
            DefaultType imag;imag_mag(imag,input);
            Hypercomplex omega(DefaultType(-.5));
            for(int j=1;j<Dim;++j)omega.v[j]=(input.v[j]/imag)*DefaultType(0.86602540378443864676);
            auto omega2=omega.conj();
            out=-(omega*airyAsymptotic(omega*input)+omega2*airyAsymptotic(omega2*input));return;
        }
        // Ai solves y''=z*y; only powers 0 and 1 modulo 3 are nonzero.
        const Hypercomplex z=input, z3=(z*z)*z;
        Hypercomplex a(DefaultType(0.35502805388781723926));
        Hypercomplex b=z*Hypercomplex(DefaultType(-0.25881940379280679840));
        Hypercomplex sum=a+b;
        for(int k=0;k<200;++k){
            int n=3*k;
            a=(a*z3)/DefaultType((n+3)*(n+2));
            b=(b*z3)/DefaultType((n+4)*(n+3));
            sum=sum+a+b;
            if(!sum.finite()|| (mag(a)<=SeriesTolerance*std::max(DefaultType(1),mag(sum))&&mag(b)<=SeriesTolerance*std::max(DefaultType(1),mag(sum))))break;
        }
        out=sum;
    }
    

    #ifndef USE_CUDA

    HOST_DEVICE static inline void random(
        Hypercomplex& out,
        const Hypercomplex& minVal,
        const Hypercomplex& maxVal,
        const Hypercomplex& seed)
    {
        double seedValue=std::abs(double(seed.v[0]));
        unsigned int finalSeed=std::isfinite(seedValue)?static_cast<unsigned int>(std::fmod(seedValue,4294967296.0)):0;

        static thread_local std::mt19937 generator;
        if (finalSeed < 1) {
            static thread_local std::random_device device;
            generator.seed(device());
        } else {
            generator.seed(finalSeed);
        }
        std::uniform_real_distribution<DefaultType> dist;
        for (int i = 0; i < Dim; ++i) {
            DefaultType a = minVal.v[i];
            DefaultType b = maxVal.v[i];

            // Ensure valid range per component
            if (a > b) {
                DefaultType tmp = a;
                a = b;
                b = tmp;
            }

            // Handle degenerate range
            if (a == b) {
                out.v[i] = a;
                continue;
            }
            if(!std::isfinite(a)||!std::isfinite(b)){invalid(out);return;}
            if(std::isfinite(b-a)){dist.param(typename std::uniform_real_distribution<DefaultType>::param_type(a,b));out.v[i]=dist(generator);}
            else out.v[i]=std::lerp(a,b,std::uniform_real_distribution<DefaultType>()(generator));
        }
    }
    #endif
    





    HOST_DEVICE void print() const {
        printf("(");
        // real
        printf("%.6g", v[0]);
        // imaginary parts
        for (int i = 1; i < Dim; ++i) {
            if (v[i] >= 0.0)
                printf(" +%.6g%c", v[i], 'i' + (i - 1));
            else
                printf(" -%.6g%c", -v[i], 'i' + (i - 1));
        }
        printf(")\n");
    }



};



