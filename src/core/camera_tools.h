#pragma once
#include "app_state.h"
#include "big_fixed.h"
#include <algorithm>
#include <array>
#include <cmath>

using FixedCamera=BigFixed<34,16>;

inline int cameraAspectWidth(const AppState& s){return s.aspectWidth?s.aspectWidth:s.renderWidth;}
inline int cameraAspectHeight(const AppState& s){return s.aspectHeight?s.aspectHeight:s.renderHeight;}
inline double cameraAspect(const AppState& s){return double(cameraAspectWidth(s))/cameraAspectHeight(s);}

inline FixedCamera cameraStep(const std::string& zoom,int height){
    FixedCamera::error=false;
    FixedCamera z(zoom);
    if(z<=FixedCamera(0)||height<1)throw std::invalid_argument("zoom must be positive");
    auto step=FixedCamera(4)/z/FixedCamera(height);
    if(FixedCamera::error||step.zero())throw std::invalid_argument("zoom exceeds camera precision");
    return step;
}

struct ExactCameraView {
    FixedCamera x,y,w,h;
    explicit ExactCameraView(const AppState& s){
        auto e=exactValues(s);
        if(!s.exact.fractionBits){e.x=decimalDouble(s.offsetX);e.y=decimalDouble(s.offsetY);e.zoom=decimalDouble(s.zoom);}
        h=cameraStep(e.zoom,1);
        x=FixedCamera(e.x);y=FixedCamera(e.y);
        w=h*FixedCamera(cameraAspectWidth(s))/FixedCamera(cameraAspectHeight(s));
        if(FixedCamera::error||w.zero())throw std::invalid_argument("camera outside fixed range");
    }
};

template<int F> inline void validateFixedState(const AppState& s){
    using S=BigFixed<F+2,F>;
    S::error=false;
    auto e=exactValues(s);
    S x(e.x),y(e.y),r(e.radius);
    if(r<=S(0))throw std::invalid_argument("escape radius outside fixed precision");
    for(int i=0;i<8;++i){S c(e.c[i]),z(e.z[i]);(void)c;(void)z;}
    auto view=ExactCameraView(s);
    auto dx=(view.w/FixedCamera(s.renderWidth)).template convert<S>();
    auto dy=(view.h/FixedCamera(s.renderHeight)).template convert<S>();
    if(dx.zero()||dy.zero())throw std::invalid_argument("pixel step outside selected fixed precision");
    auto hw=dx*S(s.renderWidth)/S(2),hh=dy*S(s.renderHeight)/S(2);
    auto left=x-hw,right=x+hw,top=y-hh,bottom=y+hh;
    (void)left;(void)right;(void)top;(void)bottom;
    if(S::error||FixedCamera::error)throw std::invalid_argument("camera or constants outside fixed range");
}
inline void validateExactState(const AppState& s){
    switch(s.exact.fractionBits){
    case 0: return;
    case 128:validateFixedState<4>(s);break;
    case 256:validateFixedState<8>(s);break;
    case 512:validateFixedState<16>(s);break;
    default:throw std::invalid_argument("unsupported fixed precision");
    }
}

inline void moveExactCamera(AppState& s,double dx,double dy,double mx,double my,double zoomFactor){
    if(!std::isfinite(dx)||!std::isfinite(dy)||!std::isfinite(mx)||!std::isfinite(my)||!std::isfinite(zoomFactor)||zoomFactor<=0)
        throw std::invalid_argument("invalid camera movement");
    auto e=exactValues(s);ExactCameraView v(s);
    auto x=v.x-v.w*FixedCamera::fromDouble(dx),y=v.y-v.h*FixedCamera::fromDouble(dy);
    FixedCamera z(e.zoom);
    if(zoomFactor!=1){
        auto nz=z*FixedCamera::fromDouble(zoomFactor),nh=FixedCamera(4)/nz;
        auto nw=nh*FixedCamera(cameraAspectWidth(s))/FixedCamera(cameraAspectHeight(s));
        x+=(v.w-nw)*FixedCamera::fromDouble(mx-.5);
        y+=(v.h-nh)*FixedCamera::fromDouble(my-.5);z=nz;
    }
    if(FixedCamera::error||z<=FixedCamera(0))throw std::invalid_argument("camera out of range");
    AppState next=s;
    next.exact.x=x.str();next.exact.y=y.str();
    if(zoomFactor!=1)next.exact.zoom=z.str();
    syncExactApprox(next);validateExactState(next);s=std::move(next);
}

// Return the old image rectangle in the current image's normalized screen coordinates.
inline std::array<double,4> relativeImageRect(const AppState& current,const AppState& old){
    double cx,cy,sx,sy;
    if(current.exact.fractionBits||old.exact.fractionBits){
        ExactCameraView a(current),b(old);
        auto dx=b.x-a.x,dy=b.y-a.y;
        if(FixedCamera::error)throw std::invalid_argument("preview camera difference out of range");
        cx=dx.toDouble()/a.w.toDouble();cy=dy.toDouble()/a.h.toDouble();
        sx=b.w.toDouble()/a.w.toDouble();sy=b.h.toDouble()/a.h.toDouble();
    }else{
        double h=4/current.zoom,w=h*cameraAspect(current),oh=4/old.zoom;
        cx=(old.offsetX-current.offsetX)/w;cy=(old.offsetY-current.offsetY)/h;
        sx=(oh*cameraAspect(old))/w;sy=oh/h;
    }
    return {.5+cx-.5*sx,.5+cy-.5*sy,.5+cx+.5*sx,.5+cy+.5*sy};
}

inline std::string compactCoordinate(const std::string& v,int fractionalDigits){
    auto dot=v.find('.');
    if(dot==std::string::npos)return v.size()<=28?v:v.substr(0,18)+"..."+v.substr(v.size()-6);
    const size_t end=std::min(v.size(),dot+1+size_t(std::max(0,fractionalDigits)));
    if(end<=28)return v.substr(0,end);
    return v.substr(0,18)+"..."+v.substr(end-8,8);
}

inline bool validImageSize(int w,int h){return w>0&&h>0&&w<=16384&&h<=16384&&uint64_t(w)*h<=67108864;}
inline std::array<int,2> resolutionPreset(int a,int b,int shortSide){
    if(a<1||b<1||shortSide<1)return {0,0};
    if(a>=b)return {int(std::lround(double(shortSide)*a/b)),shortSide};
    return {shortSide,int(std::lround(double(shortSide)*b/a))};
}
