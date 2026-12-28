#pragma once
#include <chrono>
#include <cstdlib>
#include <cstring>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace octo_memory {
inline bool systemPolicyRequested() noexcept {
    const char* mode=std::getenv("OCTO_MEMORY_POLICY");
    return mode&&std::strcmp(mode,"system")==0;
}
inline bool hasTunable(const char* name) noexcept {
    const char* tunables=std::getenv("GLIBC_TUNABLES");
    return tunables&&std::strstr(tunables,name);
}
inline void configureViewer() noexcept {
#if defined(__GLIBC__)
    if(systemPolicyRequested()||std::getenv("LD_PRELOAD"))return;
    if(!std::getenv("MALLOC_ARENA_MAX")&&!hasTunable("glibc.malloc.arena_max="))
        mallopt(M_ARENA_MAX,2);
    if(!std::getenv("MALLOC_MMAP_THRESHOLD_")&&!hasTunable("glibc.malloc.mmap_threshold=")
        &&!std::getenv("MALLOC_MMAP_MAX_")&&!hasTunable("glibc.malloc.mmap_max=")
        &&!std::getenv("MALLOC_TRIM_THRESHOLD_")&&!hasTunable("glibc.malloc.trim_threshold=")
        &&!std::getenv("MALLOC_TOP_PAD_")&&!hasTunable("glibc.malloc.top_pad="))
        mallopt(M_MMAP_THRESHOLD,256*1024);
#endif
}
inline bool releaseIdlePages() noexcept {
#if defined(__GLIBC__)
    if(!systemPolicyRequested()&&!std::getenv("LD_PRELOAD"))return malloc_trim(0)!=0;
#endif
    return false;
}

class IdleRelease {
    using Clock=std::chrono::steady_clock;
    Clock::time_point lastWork{};
    bool pending=false;
public:
    void noteWork(Clock::time_point now=Clock::now()) noexcept {lastWork=now;pending=true;}
    bool due(bool busy,Clock::time_point now=Clock::now()) noexcept {
        if(busy){noteWork(now);return false;}
        if(!pending||now-lastWork<std::chrono::milliseconds(750))return false;
        pending=false;
        return true;
    }
    void poll(bool busy) noexcept {if(due(busy))releaseIdlePages();}
};
}
