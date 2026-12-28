#include "app/preview_validation.h"
#include <cassert>
#include <iostream>
int main(){
    PreviewValidation v;AppState s;s.mode=2;s.expressionStorage[0]="z*z+c";
    assert(v.update(s).empty());
    s.expressionStorage[0]="z*";assert(!v.update(s).empty());
    s.zoom=3;assert(!v.update(s).empty());
    s.expressionStorage[0]="z*z+c";assert(v.update(s).empty());
    s.expressionStorage[0]="j";assert(!v.update(s).empty());s.mode=4;assert(v.update(s).empty());
    s.render_type=RenderType::IFS;s.exact.fractionBits=128;assert(!v.update(s).empty());
    s.exact.fractionBits=0;s.orbit.ifsWeights={0,0,0,0};assert(!v.update(s).empty());
    s.orbit.ifsWeights={1,0,0,0};s.orbit.ifsFinal="sin(";assert(!v.update(s).empty());
    s.orbit.ifsFinal="";assert(v.update(s).empty());
    s.render_type=RenderType::Normal;s.exact.fractionBits=512;s.expressionStorage[0]="rand(0,1,0)";assert(v.update(s).empty());
    std::cout<<"PASS live expression validation, incompatible precision, IFS weights and correction\n";
}
