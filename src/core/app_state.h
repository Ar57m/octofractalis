#pragma once
#include "render_settings.h"
#include <cmath>
#include <cstdlib>
#include <vector>

enum class RenderType : uint8_t { 
    Normal = 0, 
    Flame, Buddhabrot, IFS
};


struct AppState {
    double offsetX = 0.0;
    double offsetY = 0.0;
    double zoom = 0.8;
    
    // Smooth interaction tracking
    double texOffsetX = 0.0;
    double texOffsetY = 0.0;
    double texZoom = 1.0,texAspect=1.0;
    int texW = 1, texH = 1;

    bool needsRender = true;
    

    int iterations = 256;
    double escapeRadius = 2.0;
    bool isJulia = false;
    bool fastMode = true;
    bool showLake = true;
    bool ignore_it = false;
    bool realtimeExpression = true;

    int mode = 2; // 2,4,8
    RenderType render_type = RenderType::Normal;
    


    double juliaC[8] = {-0.8,0.16,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f};
    double zInit[8] = {0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f,0.0f};
    
    std::string expressionStorage[4] = {
        "z*z+c",
        "", "", ""
    };
    
    int nativeBits=64;
    int cpuThreads=0; // local execution preference, not image metadata
    int previewPercent=50;
    int aspectWidth=0,aspectHeight=0;
    ExactSettings exact;
    OrbitSettings orbit;
    
    int outGradCount = 64;
    int lakeGradCount = 64;

    int paletteSeedOut= 8;
    int paletteSeedLake= 8;

    std::vector<uint32_t> seedOut = { 0x050505, 0x00FFFF, 0xFF00FF, 0xFFFFFF, 0x000033, 0x004488, 0x6600AA, 0x222222 };

    std::vector<uint32_t> seedLake = { 0x000000, 0x711c91, 0x004455, 0xCCFFFF, 0x002244, 0x000011, 0x00657B, 0x711c91 };

    AppState() {
        seedOut.reserve(32);
        seedLake.reserve(32);

    }

    int renderResMultiplier = 1;
    bool showGUI = true;
    
    int winWidth = 1280;
    int winHeight = 720;
    int renderWidth = 1024;
    int renderHeight = 1024;
    static constexpr int guiWidth = 360;

    void ResetView();
    void ResetAll();
};

inline void AppState::ResetView() {
    offsetX = 0.0;
    offsetY = 0.0;
    zoom = 0.8;
    exact.x="0"; exact.y="0"; exact.zoom="0.8";
    needsRender = true;
}

inline void AppState::ResetAll() {
    AppState fresh;
    fresh.winWidth=winWidth;fresh.winHeight=winHeight;fresh.showGUI=showGUI;
    fresh.cpuThreads=cpuThreads;fresh.realtimeExpression=realtimeExpression;
    fresh.texOffsetX=texOffsetX;fresh.texOffsetY=texOffsetY;fresh.texZoom=texZoom;
    fresh.texAspect=texAspect;fresh.texW=texW;fresh.texH=texH;
    *this=std::move(fresh);
}

inline ExactSettings exactValues(const AppState& s) {
    auto e=s.exact;
    if(e.x.empty())e.x=decimalDouble(s.offsetX);
    if(e.y.empty())e.y=decimalDouble(s.offsetY);
    if(e.zoom.empty())e.zoom=decimalDouble(s.zoom);
    if(e.radius.empty())e.radius=decimalDouble(s.escapeRadius);
    for(int i=0;i<8;++i){if(e.c[i].empty())e.c[i]=decimalDouble(s.juliaC[i]);if(e.z[i].empty())e.z[i]=decimalDouble(s.zInit[i]);}
    return e;
}
inline double decimalApprox(const std::string& value){
    char* end=nullptr;double result=std::strtod(value.c_str(),&end);
    if(end==value.c_str()||*end||!std::isfinite(result))throw std::invalid_argument("invalid decimal");
    return result;
}
inline void syncExactApprox(AppState& s){
    auto e=exactValues(s);
    s.offsetX=decimalApprox(e.x);s.offsetY=decimalApprox(e.y);s.zoom=decimalApprox(e.zoom);s.escapeRadius=decimalApprox(e.radius);
    for(int i=0;i<8;++i){s.juliaC[i]=decimalApprox(e.c[i]);s.zInit[i]=decimalApprox(e.z[i]);}
}
