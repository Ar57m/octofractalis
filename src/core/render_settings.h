#pragma once
#include <array>
#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

struct ExactSettings {
    int fractionBits=0; // 0: ordinary backend
    std::string x, y, zoom, radius;
    std::array<std::string,8> c{}, z{};
};

inline std::string decimalDouble(double x) {
    char buf[64];auto r=std::to_chars(buf,buf+sizeof(buf),x,std::chars_format::general,std::numeric_limits<double>::max_digits10);
    if(r.ec!=std::errc())throw std::runtime_error("decimal conversion failed");return {buf,r.ptr};
}

struct OrbitSettings {
    int samples=6, burnIn=2, filter=0;
    bool viewportSample=false,progressive=false;
    uint64_t sampleOffset=0;
    uint32_t seed=1;
    double gamma=0.72, exposure=1.0;
    int ifsChains=131072; // zero: samples per pixel
    uint64_t chainOffset=0;
    int ifsColor=2, ifsSampling=1; // structural/orbit/hybrid; viewport/world/adaptive
    bool ifsFlameDynamics=false, lightWorldSample=false, ifsPeakTone=false, adaptiveBuddha=false;
    double whitePercentile=.995, vibrancy=.85;
    std::array<double,4> ifsWeights{1,1,1,1}, ifsColors{-1,-1,-1,-1};
    std::string ifsFinal;
    bool ifsUsesFixedC() const {return !ifsFlameDynamics;}
};
