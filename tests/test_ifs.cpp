#include "core/app_core.h"
#include <cassert>
#include <iostream>

int main(){
    constexpr int w=40,h=40;
    uint32_t palette[]={0xff0000,0x0000ff};
    std::vector<uint8_t> image(w*h*4);
    std::vector<FlameRGB> hist;
    OrbitSettings s;s.ifsChains=0;s.ifsColor=0;s.samples=5;s.burnIn=4;s.seed=72;s.filter=0;
    IFSSettings ref;ref.weights={1,3};ref.colors={0,1};
    Expression expressions[]={Expression("-0.5"),Expression("0.5")};
    double c[8]{},z[8]{};std::atomic<bool> stop=false;
    auto run=[&](int n,int iterations){return runIFS<2>(image.data(),palette,1,expressions,n,w,h,iterations,-2,-2,.1,.1,c,z,s,ref,stop,&hist);};
    auto stats=run(2,20);
    const auto expected=uint64_t(w)*h*s.samples*(20-s.burnIn);
    assert(stats.evaluations==uint64_t(w)*h*s.samples*20&&stats.plotted==expected&&stats.invalid==0);
    double left=0,right=0,redLeft=0,redRight=0;
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        auto p=hist[y*w+x];
        if(x<w/2){left+=p.density;redLeft+=p.r;}else{right+=p.density;redRight+=p.r;}
    }
    assert(left+right==double(expected));assert(right/(left+right)>.74&&right/(left+right)<.76);
    // Current transform dominates structural color; red branch is redder than blue branch.
    assert(redLeft/left>redRight/right+100);
    ref.weights={0,1};stats=run(2,20);left=0;
    for(int y=0;y<h;++y)for(int x=0;x<w/2;++x)left+=hist[y*w+x].density;
    assert(left==0&&stats.plotted==expected);
    // Final transform must alter plot coordinates without feeding back into the chain.
    ref.weights.clear();ref.colors={0};ref.finalExpression="z+0.5";s.burnIn=0;s.samples=1;
    expressions[0]=Expression("it=0?0:z+0.25");
    stats=run(1,3);
    assert(stats.plotted==uint64_t(w)*h*3);
    double mass=0;for(int y=0;y<h;++y)for(int x=0;x<w;++x){auto p=hist[y*w+x];mass+=p.density;if(p.density>0)assert(x>=24&&x<=31);}
    assert(std::abs(mass-double(stats.plotted))<.001);
    // Independent density reconstruction: conservation including edges.
    std::vector<FlameRGB> small(9);small[0]={8,16,24,32};small[4]={2,4,6,8};
    for(int mode:{1,2}){
        auto filtered=small;flameFilter(filtered,3,3,mode,2,stop);
        FlameRGB total{};for(auto p:filtered)flameAdd(total,p);
        assert(std::abs(total.density-10)<1e-12&&std::abs(total.r-20)<1e-12&&std::abs(total.g-30)<1e-12&&std::abs(total.b-40)<1e-12);
    }
    // Exposure should not be suppressed by an isolated hotspot.
    std::vector<FlameRGB> tone(1000,{1,32,16,8});tone.back()={1e12,32e12,16e12,8e12};
    std::vector<uint8_t> mapped(tone.size()*4);s.filter=0;
    flameToneMap(tone,mapped.data(),100,10,s,stop);assert(mapped[0]>100&&mapped[3]==255);
    s.ifsPeakTone=true;flameToneMap(tone,mapped.data(),100,10,s,stop);assert(mapped[0]<20);s.ifsPeakTone=false;
    // Constant density image: progressive accumulation equals a single uniform pass.
    s.ifsChains=4096;s.chainOffset=0;s.ifsSampling=1;s.burnIn=1;
    ref.finalExpression.clear();ref.colors.clear();expressions[0]=Expression("0.5*z");
    auto totals=run(1,12);auto single=hist;
    s.ifsChains=2048;hist.clear();
    auto first=runIFS<2>(image.data(),palette,1,expressions,1,w,h,12,-2,-2,.1,.1,c,z,s,ref,stop,&hist,nullptr,true);
    s.chainOffset=2048;
    auto second=runIFS<2>(image.data(),palette,1,expressions,1,w,h,12,-2,-2,.1,.1,c,z,s,ref,stop,&hist,nullptr,true);
    assert(first.plotted+second.plotted==totals.plotted);
    for(size_t i=0;i<hist.size();++i)assert(std::abs(hist[i].density-single[i].density)<1e-8);
    // Importance proposal has full support and exactly compensates selection probabilities.
    DensityProposal proposal;proposal.hits[0]=1000;proposal.trials[0]=1;proposal.update();
    double probability=0,expectation=0;for(int i=0;i<DensityProposal::cells;++i){
        probability+=proposal.probability[i];expectation+=proposal.probability[i]*proposal.weight(i);
        assert(proposal.probability[i]>=.2/DensityProposal::cells);
    }
    assert(std::abs(probability-1)<1e-12&&std::abs(expectation-1)<1e-12);
    // FP32 and FP64 both support the new algorithm; prefix is stable under viewport-independent sampling.
    s.ifsChains=16384;s.chainOffset=0;s.ifsSampling=2;
    auto adaptive=runIFS<2,float>(image.data(),palette,1,expressions,1,w,h,12,-2,-2,.1,.1,c,z,s,ref,stop,&hist);
    assert(adaptive.plotted==uint64_t(s.ifsChains)*11&&adaptive.invalid==0);
    double adaptiveMass=0;for(auto p:hist)adaptiveMass+=p.density;
    assert(std::abs(adaptiveMass/adaptive.plotted-1)<.04);
    // Seed-domain semantics: identity map from remote viewport must differ from fixed world.
    s.ifsSampling=0;s.ifsChains=2048;s.burnIn=0;s.chainOffset=0;
    expressions[0]=Expression("z");
    auto viewport=runIFS<2>(image.data(),palette,1,expressions,1,w,h,2,10,10,.1,.1,c,z,s,ref,stop,&hist);
    assert(viewport.plotted==4096);
    bool colored=false;for(size_t i=0;i<image.size();i+=4)colored|=image[i]!=image[i+1]||image[i]!=image[i+2];
    assert(colored);
    s.ifsSampling=1;
    auto world=runIFS<2>(image.data(),palette,1,expressions,1,w,h,2,10,10,.1,.1,c,z,s,ref,stop,&hist);
    assert(world.plotted==0);
    // Dynamics selection: fixed C is a single plotted point; sampled C covers the seed domain.
    s.ifsChains=2048;s.ifsSampling=1;s.ifsColor=2;
    expressions[0]=Expression("c");
    auto normal=run(1,2);assert(normal.plotted==4096);
    for(int y=0;y<h;++y)for(int x=0;x<w;++x)if(hist[y*w+x].density>0)assert(x==20&&y==20);
    s.ifsFlameDynamics=true;
    auto flame=run(1,2);assert(flame.plotted>3000&&flame.plotted<4096);
    size_t occupied=0;bool coloredFlame=false;
    for(auto p:hist){occupied+=p.density>0;coloredFlame|=p.r!=p.g||p.r!=p.b;}
    assert(occupied>500&&coloredFlame);
    // Turning dynamics off recovers fixed-C sampling.
    s.ifsFlameDynamics=false;expressions[0]=Expression("z");
    auto strict=run(1,2);assert(strict.plotted==4096);
    s.ifsFlameDynamics=true;s.ifsSampling=0;expressions[0]=Expression("c");
    auto viewportFlame=runIFS<2>(image.data(),palette,1,expressions,1,w,h,2,10,10,.1,.1,c,z,s,ref,stop,&hist);
    assert(viewportFlame.plotted==4096);
    // Invalid arithmetic still terminates each trajectory.
    expressions[0]=Expression("1/0");auto invalid=run(1,2);assert(invalid.invalid==2048&&invalid.plotted==0);
    std::cout<<"PASS IFS / Flame weighted chaos game, histogram mass, structural RGB, non-feedback final transform and both dynamics\n";
}
