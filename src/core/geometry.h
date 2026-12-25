#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <limits>
#include <type_traits>

enum class Geometry {Distance,Line,Segment,Circle,Rect,Ellipsoid};

template<class R> R geometryAbs(R x){
    if constexpr(std::is_floating_point_v<R>)return std::abs(x);
    else return x.abs();
}
template<class R> R geometrySqrt(R x){
    if constexpr(std::is_floating_point_v<R>)return std::sqrt(x);
    else return x.sqrt();
}
template<class R> R geometryInvalid(){
    if constexpr(std::is_floating_point_v<R>)return std::numeric_limits<R>::quiet_NaN();
    else return R::fail();
}
template<class R,size_t D> R geometryNorm(const std::array<R,D>& a){
    R scale{};for(auto x:a)scale=std::max(scale,geometryAbs(x));
    if(scale==R(0))return R(0);
    R sum{};for(auto x:a){auto t=x/scale;sum+=t*t;}
    return scale*geometrySqrt(sum);
}
template<class R,size_t D> R geometryDistance(Geometry type,const std::array<R,D>& a,const std::array<R,D>& b,const std::array<R,D>& q){
    std::array<R,D> d{},v{};
    if(type==Geometry::Distance){for(size_t i=0;i<D;++i)d[i]=a[i]-b[i];return geometryNorm(d);}
    for(size_t i=0;i<D;++i)d[i]=q[i]-a[i];
    if(type==Geometry::Circle){
        if(b[0]<R(0))return geometryInvalid<R>();
        for(size_t i=1;i<D;++i)if(b[i]!=R(0))return geometryInvalid<R>();
        return geometryAbs(geometryNorm(d)-b[0]);
    }
    if(type==Geometry::Ellipsoid){
        R m=b[0];for(auto r:b){if(r<=R(0))return geometryInvalid<R>();m=std::min(m,r);}
        // Conservative unsigned distance bound, exact for equal radii.
        for(size_t i=0;i<D;++i)v[i]=d[i]*(m/b[i]);
        return geometryAbs(geometryNorm(v)-m);
    }
    if(type==Geometry::Rect){
        bool outside=false;R interior{};bool first=true;
        for(size_t i=0;i<D;++i){
            auto lo=std::min(a[i],b[i]),hi=std::max(a[i],b[i]);
            if(q[i]<lo){v[i]=lo-q[i];outside=true;}
            else if(q[i]>hi){v[i]=q[i]-hi;outside=true;}
            else{auto edge=std::min(q[i]-lo,hi-q[i]);if(first||edge<interior)interior=edge;first=false;}
        }
        return outside?geometryNorm(v):interior;
    }
    for(size_t i=0;i<D;++i)v[i]=b[i]-a[i];
    auto len=geometryNorm(v);if(len==R(0))return geometryNorm(d);
    R t{};
    for(size_t i=0;i<D;++i){v[i]=v[i]/len;t+=d[i]*v[i];}
    if(type==Geometry::Segment)t=std::clamp(t,R(0),len);
    for(size_t i=0;i<D;++i)d[i]=d[i]-t*v[i];
    return geometryNorm(d);
}
template<int D,class H> auto nativeGeometry(Geometry type,const H& a,const H& b,const H& q){
    // Widen intermediates where the platform has wider long double.
    std::array<long double,D> x{},y{},z{};
    for(int i=0;i<D;++i){x[i]=a.v[i];y[i]=b.v[i];z[i]=q.v[i];}
    return typename H::Scalar(geometryDistance(type,x,y,z));
}
template<int D,class S,class H> S fixedGeometry(Geometry type,const H& a,const H& b,const H& q){
    using W=typename H::W;
    W::error=false;
    std::array<W,D> x{},y{},z{};
    for(int i=0;i<D;++i){x[i]=a.v[i].template convert<W>();y[i]=b.v[i].template convert<W>();z[i]=q.v[i].template convert<W>();}
    auto result=geometryDistance(type,x,y,z);
    if(W::error)return S::fail();
    return result.template convert<S>();
}
