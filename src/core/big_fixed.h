#pragma once
#include <array>
#include <bit>
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <string>
#include <string_view>
#include <stdexcept>

// Signed binary fixed point, big-endian limbs, two's complement (from BigOcto).
// Products and division remainders have extra limbs. Range errors are sticky per thread.
template<int N, int F>
struct BigFixed {
    static_assert(F > 0 && N > F);
    std::array<uint32_t,N> limbs{};
    static inline thread_local bool error = false;
    static constexpr int fractionBits = F*32;
    static constexpr int limbCount=N, fractionLimbs=F;
    BigFixed() = default;
    BigFixed(int v) { limbs[N-F-1]=uint32_t(v); if(v<0) for(int i=0;i<N-F-1;++i) limbs[i]=UINT32_MAX; }
    explicit BigFixed(std::string_view s) { parse(s); }
    bool negative() const { return limbs[0]>>31; }
    bool zero() const { for(auto v:limbs) if(v) return false; return true; }
    void negateRaw() { uint64_t c=1; for(int i=N-1;i>=0;--i){ c+=uint32_t(~limbs[i]); limbs[i]=uint32_t(c); c>>=32; } }
    BigFixed magnitude() const { auto r=*this; if(negative()) r.negateRaw(); return r; }
    static BigFixed fail(){ error=true; return {}; }
    static BigFixed signedMagnitude(BigFixed r,bool neg){
        if(r.negative()){
            if(!neg || r.limbs[0]!=0x80000000u) return fail();
            for(int i=1;i<N;++i) if(r.limbs[i]) return fail();
        }
        if(neg) r.negateRaw();
        return r;
    }
    static BigFixed fromDouble(double x){
        if(!std::isfinite(x))return fail();
        if(x==0)return {};
        int exponent;double fraction=std::frexp(std::abs(x),&exponent);
        uint64_t mantissa=uint64_t(std::ldexp(fraction,53));
        int shift=exponent-53+fractionBits;
        if(shift<=-53)return {};
        if(shift<0){mantissa>>=-shift;shift=0;}
        int word=shift/32,bits=shift%32;
        BigFixed result;
        for(;mantissa;mantissa>>=32,++word){
            uint64_t chunk=uint64_t(uint32_t(mantissa))<<bits;
            auto put=[&](int i,uint32_t value){if(!value)return true;if(i>=N)return false;result.limbs[N-1-i]|=value;return true;};
            if(!put(word,uint32_t(chunk))||!put(word+1,uint32_t(chunk>>32)))return fail();
        }
        return signedMagnitude(result,std::signbit(x));
    }
    BigFixed operator-() const { auto r=*this; r.negateRaw(); if(negative() && r.negative()) return fail(); return r; }
    BigFixed abs() const { return negative() ? -(*this) : *this; }
    bool operator==(const BigFixed&) const = default;
    bool operator<(const BigFixed& b) const { if(negative()!=b.negative()) return negative(); return limbs<b.limbs; }
    bool operator>(const BigFixed& b) const { return b<*this; }
    bool operator<=(const BigFixed& b) const { return !(b<*this); }
    bool operator>=(const BigFixed& b) const { return !(*this<b); }
    BigFixed operator+(const BigFixed& b) const {
        BigFixed r; uint64_t c=0;
        for(int i=N-1;i>=0;--i){ c+=uint64_t(limbs[i])+b.limbs[i]; r.limbs[i]=uint32_t(c); c>>=32; }
        if(negative()==b.negative() && r.negative()!=negative()) return fail();
        return r;
    }
    BigFixed operator-(const BigFixed& b) const {
        BigFixed r; uint64_t carry=1;
        for(int i=N-1;i>=0;--i){ carry+=uint64_t(limbs[i])+uint32_t(~b.limbs[i]); r.limbs[i]=uint32_t(carry); carry>>=32; }
        if(negative()!=b.negative() && r.negative()!=negative()) return fail();
        return r;
    }
    static uint32_t smallInteger(const BigFixed& a){
        for(int i=N-1;i>=0;--i)if(i!=N-F-1&&a.limbs[i])return 0;
        return a.limbs[N-F-1];
    }
    static BigFixed multiplyWord(const BigFixed& a,uint32_t b,bool neg){
        BigFixed r;uint64_t c=0;
        for(int i=N-1;i>=0;--i){c+=uint64_t(a.limbs[i])*b;r.limbs[i]=uint32_t(c);c>>=32;}
        if(c)return fail();return signedMagnitude(r,neg);
    }
    BigFixed operator*(const BigFixed& b) const {
        if((!limbs.back()&&zero())||(!b.limbs.back()&&b.zero()))return {};
        auto a1=magnitude(), b1=b.magnitude();
        const bool neg=negative()!=b.negative();
        if(!a1.limbs.back())if(auto w=smallInteger(a1))return multiplyWord(b1,w,neg);
        if(!b1.limbs.back())if(auto w=smallInteger(b1))return multiplyWord(a1,w,neg);
        std::array<uint32_t,2*N> t{};
        int first=0;if constexpr(N>6)while(first<N && !b1.limbs[first])++first;
        for(int i=N-1;i>=0;--i){
            if(!a1.limbs[i])continue;
            uint64_t c=0;
            for(int j=N-1;j>=first;--j){
                c+=uint64_t(a1.limbs[i])*b1.limbs[j]+t[i+j+1];
                t[i+j+1]=uint32_t(c);c>>=32;
            }
            t[i+first]=uint32_t(c);
        }
        for(int i=0;i<N-F;++i) if(t[i]) return fail();
        BigFixed r; for(int i=0;i<N;++i) r.limbs[i]=t[i+N-F];
        return signedMagnitude(r,negative()!=b.negative());
    }
    // Unsigned base-2^32 division, normalized quotient-digit estimation.
    template<int Extra>
    static bool divideMagnitude(const BigFixed& a,const BigFixed& b,BigFixed& result,BigFixed& remainder){
        constexpr int L=N+Extra;
        constexpr uint64_t base=uint64_t(1)<<32;
        std::array<uint32_t,L+1> u{};
        std::array<uint32_t,N> v{};
        for(int i=0;i<N;++i){u[i+Extra]=a.limbs[N-1-i];v[i]=b.limbs[N-1-i];}
        int n=N,m=L;while(n>0&&!v[n-1])--n;while(m>0&&!u[m-1])--m;
        if(!n)return false;
        if(m<n){for(int i=0;i<m;++i)remainder.limbs[N-1-i]=u[i];return true;}
        if(n==1){
            uint64_t r=0;
            for(int i=m-1;i>=0;--i){
                auto x=(r<<32)|u[i];auto q=uint32_t(x/v[0]);r=x%v[0];
                if(i>=N){if(q)return false;}else result.limbs[N-1-i]=q;
            }
            remainder.limbs[N-1]=uint32_t(r);return true;
        }
        int shift=std::countl_zero(v[n-1]);
        if(shift){
            uint32_t c=0;
            for(int i=0;i<n;++i){auto x=v[i];v[i]=(x<<shift)|c;c=x>>(32-shift);}
            c=0;for(int i=0;i<m;++i){auto x=u[i];u[i]=(x<<shift)|c;c=x>>(32-shift);}u[m]=c;
        }
        for(int j=m-n;j>=0;--j){
            uint64_t top=(uint64_t(u[j+n])<<32)|u[j+n-1];
            uint64_t q=top/v[n-1],r=top%v[n-1];
            if(q>=base){q=base-1;r=top-q*v[n-1];}
            while(r<base && q*v[n-2]>(r<<32)+u[j+n-2]){--q;r+=v[n-1];}
            uint64_t carry=0;uint32_t borrow=0;
            for(int i=0;i<n;++i){
                uint64_t prod=q*v[i]+carry;carry=prod>>32;
                uint64_t sub=uint64_t(u[j+i])-uint32_t(prod)-borrow;
                u[j+i]=uint32_t(sub);borrow=uint32_t(sub>>63);
            }
            uint64_t sub=uint64_t(u[j+n])-carry-borrow;u[j+n]=uint32_t(sub);
            if(sub>>63){
                --q;uint64_t c=0;
                for(int i=0;i<n;++i){c+=uint64_t(u[j+i])+v[i];u[j+i]=uint32_t(c);c>>=32;}
                u[j+n]+=uint32_t(c);
            }
            if(j>=N){if(q)return false;}else result.limbs[N-1-j]=uint32_t(q);
        }
        for(int i=0;i<n;++i)remainder.limbs[N-1-i]=shift?(u[i]>>shift)|(i+1<n?u[i+1]<<(32-shift):0):u[i];
        return true;
    }
    BigFixed operator/(const BigFixed& b) const {
        if(b.zero())return fail();
        if(zero())return {};
        if(*this==b)return BigFixed(1);
        auto a1=magnitude(),b1=b.magnitude();
        bool small=true;for(int j=0;j<N;++j)if(j!=N-F-1&&b1.limbs[j])small=false;
        if(small){
            BigFixed q;uint32_t d=b1.limbs[N-F-1];
            if(std::has_single_bit(d)){
                int shift=std::countr_zero(d);
                if(!shift)q=a1;
                else for(int j=0;j<N;++j)q.limbs[j]=(a1.limbs[j]>>shift)|(j?a1.limbs[j-1]<<(32-shift):0);
            }else{
                uint64_t rem=0;for(int j=0;j<N;++j){uint64_t t=(rem<<32)|a1.limbs[j];q.limbs[j]=uint32_t(t/d);rem=t%d;}
            }
            return signedMagnitude(q,negative()!=b.negative());
        }
        BigFixed q,r;if(!divideMagnitude<F>(a1,b1,q,r))return fail();
        return signedMagnitude(q,negative()!=b.negative());
    }
    BigFixed operator%(const BigFixed& b) const {
        if(b.zero())return fail();
        BigFixed q,r;if(!divideMagnitude<0>(magnitude(),b.magnitude(),q,r))return fail();
        if(r.zero())return r;
        r=signedMagnitude(r,negative());
        if(negative()!=b.negative())r=r+b;return r;
    }
    template<class T> T convert() const {
        auto a=magnitude();T r;
        for(int i=0;i<N;++i){
            int j=i+T::limbCount-T::fractionLimbs-(N-F);
            if(j<0){if(a.limbs[i])return T::fail();}
            else if(j<T::limbCount)r.limbs[j]=a.limbs[i];
        }
        return T::signedMagnitude(r,negative());
    }
    BigFixed round() const {
        auto r=magnitude();bool up=(r.limbs[N-F]>>31)!=0;
        for(int i=N-F;i<N;++i)r.limbs[i]=0;
        if(up){uint64_t carry=1;for(int i=N-F-1;i>=0;--i){carry+=r.limbs[i];r.limbs[i]=uint32_t(carry);carry>>=32;}if(carry)return fail();}
        return signedMagnitude(r,negative());
    }
    BigFixed& operator+=(const BigFixed& b){return *this=*this+b;}
    BigFixed& operator-=(const BigFixed& b){return *this=*this-b;}
    // Exact decimal-to-binary truncation, including exponent. No double or large decimal intermediate.
    void parse(std::string_view s){
        limbs={}; bool neg=false; size_t i=0;
        if(i<s.size() && (s[i]=='-'||s[i]=='+')) neg=s[i++]=='-';
        std::string digits; int point=-1;
        for(;i<s.size() && s[i]!='e' && s[i]!='E';++i){
            char c=s[i]; if(c=='.'&&point<0) point=int(digits.size()); else if(c>='0'&&c<='9') digits+=c; else throw std::invalid_argument("invalid decimal");
        }
        if(digits.empty() || digits.size()>4096) throw std::invalid_argument("invalid decimal length");
        if(point<0) point=int(digits.size());
        if(i<s.size()){
            ++i; bool en=false; if(i<s.size()&&(s[i]=='+'||s[i]=='-')) en=s[i++]=='-';
            if(i==s.size()) throw std::invalid_argument("missing exponent");
            int e=0; for(;i<s.size();++i){if(s[i]<'0'||s[i]>'9'||e>4096) throw std::invalid_argument("invalid exponent");e=e*10+s[i]-'0';}
            point+=en?-e:e;
        }
        if(point>4096||point<-4096) throw std::invalid_argument("decimal exponent out of range");
        if(point<0){ digits.insert(0,size_t(-point),'0');point=0; }
        if(size_t(point)>digits.size()) digits.resize(point,'0');
        for(int k=0;k<point;++k){
            uint64_t c=digits[k]-'0';
            for(int j=N-F-1;j>=0;--j){ c+=uint64_t(limbs[j])*10; limbs[j]=uint32_t(c);c>>=32;}
            if(c) throw std::overflow_error("fixed integer range");
        }
        for(int bit=0;bit<F*32;++bit){
            int c=0; for(int j=int(digits.size())-1;j>=point;--j){int d=(digits[j]-'0')*2+c;digits[j]=char('0'+d%10);c=d/10;}
            limbs[N-F+bit/32]|=uint32_t(c)<<(31-bit%32);
        }
        bool old=error;error=false;*this=signedMagnitude(*this,neg);bool bad=error;error=old;
        if(bad) throw std::overflow_error("fixed signed range");
    }
    double toDouble() const {
        auto m=magnitude(); double r=0;
        for(int i=0;i<N;++i) r+=std::ldexp(double(m.limbs[i]),32*(N-F-1-i));
        return negative()?-r:r;
    }
    std::string str() const {
        auto m=magnitude(); std::string a;
        do { uint64_t rem=0; bool any=false; for(int i=0;i<N-F;++i){uint64_t t=(rem<<32)|m.limbs[i];m.limbs[i]=uint32_t(t/10);rem=t%10;any|=m.limbs[i]!=0;} a+=char('0'+rem);if(!any)break; }while(true);
        if(negative()) a+='-';std::reverse(a.begin(),a.end());
        std::string f;
        for(int k=0;k<F*32;++k){uint64_t c=0;bool any=false;for(int i=N-1;i>=N-F;--i){c+=uint64_t(m.limbs[i])*10;m.limbs[i]=uint32_t(c);c>>=32;any|=m.limbs[i]!=0;} f+=char('0'+c);if(!any)break;}
        while(!f.empty()&&f.back()=='0')f.pop_back();if(!f.empty())a+="."+f;return a;
    }
    BigFixed sqrt() const {
        if(negative()) return fail(); if(zero()) return {};
        // Seed with a power of two, converge in fixed point; cap and stop at adjacent values.
        BigFixed x(1); int top=0; for(int j=0;j<N;++j) if(limbs[j]){uint32_t u=limbs[j];int k=0;while(u>>=1)++k;top=(N-1-j)*32+k-F*32;break;}
        int bit=F*32+(top>=0?top/2+1:(top+1)/2);
        x.limbs={};x.limbs[N-1-bit/32]=uint32_t(1)<<(bit%32);
        for(int j=0;j<32;++j){auto n=(x+*this/x)/BigFixed(2);if(n>=x)return x;x=n;} return x;
    }
};
