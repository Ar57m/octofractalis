#include "core/state_io.h"
#include <cassert>
#include <iostream>

static void check(bool ok){if(!ok)throw std::runtime_error("camera regression failed");}
int main(){
    for(int bits:{128,256,512}){
        AppState s;
        s.exact.fractionBits=bits;
        s.exact=exactValues(s);
        s.exact.x="-0.74364388703715100000000000000000000001";
        s.exact.y="0.13182590420533000000000000000000000001";
        s.exact.zoom=bits==128?"1e25":bits==256?"1e60":"1e120";
        s.exact.c[0]="-1.2345678901234567890123456789012345e-5";
        s.exact.z[1]="3.141592653589793238462643383279";
        s.exact.radius="2.00000000000000000000000000001";
        s.renderWidth=1920;s.renderHeight=1080;
        syncExactApprox(s);validateExactState(s);
        AppState old=s;
        moveExactCamera(s,.125,-.25,0,0,1);
        check(s.exact.x!=old.exact.x&&s.offsetX==old.offsetX);
        auto rect=relativeImageRect(s,old);
        check(std::abs(rect[0]-.125)<1e-9&&std::abs(rect[1]+.25)<1e-9);
        check(std::abs(rect[2]-1.125)<1e-9&&std::abs(rect[3]-.75)<1e-9);
        ExactCameraView before(s);
        auto anchorX=before.x+before.w*FixedCamera::fromDouble(.2-.5);
        auto anchorY=before.y+before.h*FixedCamera::fromDouble(.8-.5);
        moveExactCamera(s,0,0,.2,.8,1.15);
        ExactCameraView after(s);
        auto ax=after.x+after.w*FixedCamera::fromDouble(.2-.5);
        auto ay=after.y+after.h*FixedCamera::fromDouble(.8-.5);
        check(std::abs((ax-anchorX).toDouble()/after.w.toDouble())<1e-8);
        check(std::abs((ay-anchorY).toDouble()/after.h.toDouble())<1e-8);
        AppState loaded;check(LoadState(loaded,SaveState(s),false));
        check(loaded.exact.x==s.exact.x&&loaded.exact.y==s.exact.y&&loaded.exact.zoom==s.exact.zoom);
        check(loaded.exact.c==s.exact.c&&loaded.exact.z==s.exact.z&&loaded.exact.radius==s.exact.radius);
        const auto saved=SaveState(s);
        check(!LoadState(s,R"({"fractionBits":128,"offsetX":"1e30"})",false));
        check(!LoadState(s,R"({"fractionBits":128,"juliaC":["1e30"]})",false));
        check(!LoadState(s,R"({"fractionBits":128,"zInit":["1e30"]})",false));
        check(!LoadState(s,R"({"fractionBits":128,"zoom":"1e90"})",false));
        check(!LoadState(s,R"({"fractionBits":128,"escapeRadius":"1e-60"})",false));
        check(!LoadState(s,R"({"fractionBits":128,"offsetX":"1e+"})",false));
        check(SaveState(s)==saved);
        bool rejected=false;try{moveExactCamera(s,0,0,.5,.5,1e160);}catch(const std::exception&){rejected=true;}check(rejected);
        check(SaveState(s)==saved);
        s.exact.fractionBits=0;check(LoadState(loaded,SaveState(s),false));
        check(loaded.exact.x==s.exact.x&&loaded.exact.c==s.exact.c);
    }
    check(resolutionPreset(16,9,1080)==std::array<int,2>{1920,1080});
    check(resolutionPreset(9,16,2160)==std::array<int,2>{2160,3840});
    check(resolutionPreset(4,3,720)==std::array<int,2>{960,720});
    check(!validImageSize(16384,16384)&&validImageSize(7680,4320));
    check(!compactCoordinate("0.123456789012345678901234567890",29).empty());
    AppState old,current;current.offsetX=.2;auto r=relativeImageRect(current,old);
    check(std::abs(r[0]+.04)<1e-12);
    AppState reset,defaults;reset.seedOut={1,2};reset.seedLake={3,4};reset.outGradCount=0;reset.lakeGradCount=1;
    reset.paletteSeedOut=2;reset.paletteSeedLake=3;reset.renderWidth=1920;reset.renderHeight=1080;reset.orbit.ifsFlameDynamics=true;
    reset.cpuThreads=2;reset.winWidth=1111;reset.realtimeExpression=false;reset.ResetAll();
    check(SaveState(reset)==SaveState(defaults));check(reset.cpuThreads==2&&reset.winWidth==1111&&!reset.realtimeExpression);
    std::cout<<"PASS exact pan/zoom, texture reprojection, range rejection, JSON, resolution presets\n";
}
