#pragma once




#ifdef USE_CUDA
    #define HOST_DEVICE __host__ __device__
    #include <cuda_runtime.h>

#else
    #define HOST_DEVICE
    #include <cmath>
#endif


#ifdef USE_FLOAT
    using DefaultType = float;
#ifdef USE_CUDA
    constexpr DefaultType Max_flt = 1e38F;
#endif
#else
    using DefaultType = double;
#ifdef USE_CUDA
    constexpr DefaultType Max_flt = 1e300;
#endif
#endif


template<class T> HOST_DEVICE inline T my_abs(T x) { return std::fabs(x); }
template<class T> HOST_DEVICE inline T my_floor(T x) { return std::floor(x); }
template<class T> HOST_DEVICE inline T my_sin(T x) { return std::sin(x); }
template<class T> HOST_DEVICE inline T my_cos(T x) { return std::cos(x); }
template<class T> HOST_DEVICE inline T my_cosh(T x) { return std::cosh(x); }
template<class T> HOST_DEVICE inline T my_sinh(T x) { return std::sinh(x); }
template<class T> HOST_DEVICE inline T my_sqrt(T x) { return std::sqrt(x); }
template<class T> HOST_DEVICE inline T my_log(T x) { return std::log(x); }
template<class T> HOST_DEVICE inline T my_exp(T x) { return std::exp(x); }
template<class T> HOST_DEVICE inline T my_round(T x) { return std::round(x); }
template<class T> HOST_DEVICE inline T my_tgamma(T x) { return std::tgamma(x); }
template<class T> HOST_DEVICE inline T my_pow(T x,T y) { return std::pow(x,y); }
template<class T> HOST_DEVICE inline T my_atan2(T x,T y) { return std::atan2(x,y); }
template<class T> HOST_DEVICE inline T my_fmod(T x,T y) { return std::fmod(x,y); }
template<class T> HOST_DEVICE inline void my_swap(T& a,T& b){T t=a;a=b;b=t;}
template<class T> HOST_DEVICE inline T my_max(T a,T b){return a>b?a:b;}
