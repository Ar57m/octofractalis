#pragma once
#include <cstdint>
#include "math_wrapper.h"
#ifndef USE_CUDA
#include <random>
#endif

HOST_DEVICE inline uint64_t splitmix64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

struct ExpressionRNG {
    uint64_t state;
    HOST_DEVICE uint64_t next() {
        uint64_t value=splitmix64(state);
        state+=0x9E3779B97F4A7C15ULL;
        return value;
    }
    template<class T> HOST_DEVICE T unit() {
        if constexpr(sizeof(T)==4)return T(next()>>40)*T(0x1p-24);
        else return T(next()>>11)*T(0x1p-53);
    }
};

HOST_DEVICE inline ExpressionRNG orbitExpressionRNG(uint64_t key) {
    return {key^0xD1B54A32D192ED03ULL};
}

#ifndef USE_CUDA
inline ExpressionRNG& standaloneExpressionRNG() {
    static thread_local ExpressionRNG rng=[](){
        std::random_device rd;
        return ExpressionRNG{(uint64_t(rd())<<32)^uint64_t(rd())};
    }();
    return rng;
}
#endif
