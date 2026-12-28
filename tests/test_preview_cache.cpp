#define STB_IMAGE_IMPLEMENTATION
#include "app/preview_cache.h"
#include <iostream>
#include <latch>
#include <thread>

using namespace octo_preview;

static void require(bool ok,const char* why){
    if(!ok)throw std::runtime_error(why);
}
static std::vector<uint32_t> outside{0x101020,0x89abcd,0xffaa44,0x2244ee},lake{0x014040,0xabcdef,0xffffff};
static AppState settings(){
    AppState s;s.cpuThreads=1;s.iterations=16;s.orbit.burnIn=1;s.orbit.samples=3;
    s.orbit.ifsChains=18000;s.orbit.ifsSampling=1;s.orbit.filter=0;
    s.expressionStorage[0]="0.5*z+c";
    return s;
}
struct Result {Reuse reuse;Frame frame;int frames=0;};
static Result run(const AppState& s,Cache* c,const std::vector<uint32_t>& po=outside,
        const std::vector<uint32_t>& pl=lake,int w=40,int h=32){
    std::atomic<bool> stop=false;
    Result r{};
    r.reuse=render(s,w,h,po,pl,stop,c,[&](Frame f){r.frame=std::move(f);++r.frames;});
    require(r.frame.complete&&r.frame.pixels&&r.frame.pixels->size()==size_t(w)*h*4,"incomplete preview");
    require(r.frame.state.renderWidth==w&&r.frame.state.renderHeight==h&&r.frame.state.previewPercent==100,"wrong image metadata");
    return r;
}
static void equal(const Result& a,const Result& b,const char* why){
    require(*a.frame.pixels==*b.frame.pixels,why);
}
static void verifyBounds(const Cache& c){
    auto stats=c.stats();
    require(stats.rawBytes<=Cache::rawBudget&&stats.imageBytes<=Cache::imageBudget&&stats.images<=Cache::maxImages,"cache exceeds budget");
}
static void compareAppearance(AppState s){
    Cache c;
    auto first=run(s,&c);
    require(first.reuse==Reuse::Rendered,"first render not a miss");
    equal(first,run(s,nullptr),"captured image differs from uncached");
    auto same=run(s,&c);
    require(same.reuse==Reuse::Image&&same.frame.pixels==first.frame.pixels,"image cache did not reuse immutable pixels");
    auto po=outside,pl=lake;
    if(s.render_type==RenderType::Normal){
        s.ignore_it=true;s.showLake=false;po[0]^=0xffffff;pl[0]^=0xabcdef;
    }else{
        s.orbit.gamma=1.3;s.orbit.exposure=1.4;s.orbit.filter=2;
        s.orbit.whitePercentile=.9;s.orbit.vibrancy=.3;s.orbit.ifsPeakTone=true;
        if(s.render_type!=RenderType::IFS)po[0]^=0xffffff;
    }
    auto recolored=run(s,&c,po,pl);
    require(recolored.reuse==Reuse::Recolored,"appearance change did not reuse numerical data");
    equal(recolored,run(s,nullptr,po,pl),"recolored result differs from fresh render");
    require(*recolored.frame.pixels==*run(s,&c,po,pl).frame.pixels,"recolored image hit differs");
    if(s.render_type==RenderType::IFS){
        po[0]^=0xabcdef;auto changed=run(s,&c,po,pl);
        require(changed.reuse==Reuse::Rendered,"IFS palette incorrectly reused RGB histogram");
        equal(changed,run(s,nullptr,po,pl),"IFS palette invalidation differs");
    }
    auto before=s;s.orbit.seed++;
    auto changed=run(s,&c,po,pl);
    require(changed.reuse==Reuse::Rendered,"seed change hit old cache");
    equal(changed,run(s,nullptr,po,pl),"seed invalidation differs");
    verifyBounds(c);
    // Going back to the previous request may reuse its completed RGBA, not the wrong raw histogram.
    auto back=run(before,&c,po,pl);
    equal(back,run(before,nullptr,po,pl),"back-navigation returns stale data");
}
static void keyTests(){
    AppState s=settings();s.render_type=RenderType::IFS;
    auto base=*makeKeys(s,40,32,outside,lake);
    int mutations=0;
    auto change=[&](auto fn){
        auto t=s;auto p=outside,q=lake;int w=40,h=32;
        fn(t,p,q,w,h);
        auto key=makeKeys(t,w,h,p,q);
        require(key&&key->raw!=base.raw&&key->image!=base.image,"raw key omitted a dependency");++mutations;
    };
#define CHANGE(expr) change([](auto& t,auto& p,auto& q,int& w,int& h){expr;})
    CHANGE(++w);CHANGE(++h);CHANGE(t.aspectWidth=4;t.aspectHeight=3);
    CHANGE(t.render_type=RenderType::Buddhabrot);CHANGE(t.mode=4);CHANGE(t.nativeBits=32);
    CHANGE(t.cpuThreads=2);CHANGE(t.zoom=1.01);CHANGE(t.offsetX=-0.0);CHANGE(t.offsetY=.001);
    CHANGE(t.escapeRadius=4);CHANGE(++t.iterations);CHANGE(t.fastMode=!t.fastMode);CHANGE(t.isJulia=true);
    CHANGE(t.juliaC[7]=.1);CHANGE(t.zInit[6]=.1);CHANGE(t.expressionStorage[0]="z*z+c");
    CHANGE(t.expressionStorage[1]="rand(0,1,0)");CHANGE(t.orbit.ifsFinal="z+1");
    CHANGE(++t.orbit.samples);CHANGE(++t.orbit.burnIn);CHANGE(t.orbit.viewportSample=true);
    CHANGE(t.orbit.progressive=true);CHANGE(++t.orbit.sampleOffset);CHANGE(++t.orbit.seed);
    CHANGE(++t.orbit.ifsChains);CHANGE(++t.orbit.chainOffset);CHANGE(t.orbit.ifsColor=0);
    CHANGE(t.orbit.ifsSampling=2);CHANGE(t.orbit.ifsFlameDynamics=true);
    CHANGE(t.orbit.ifsWeights[3]=2);CHANGE(t.orbit.ifsColors[0]=.25);CHANGE(t.orbit.lightWorldSample=true);
    CHANGE(t.orbit.adaptiveBuddha=true);CHANGE(p[0]^=0xffffff);
#undef CHANGE
    auto appearance=[&](auto fn){auto t=s;fn(t);auto k=*makeKeys(t,40,32,outside,lake);
        require(k.raw==base.raw&&k.image!=base.image,"appearance key mismatch");};
    appearance([](auto& t){t.orbit.gamma=2;});appearance([](auto& t){t.orbit.exposure=2;});
    appearance([](auto& t){t.orbit.filter=2;});appearance([](auto& t){t.orbit.ifsPeakTone=true;});
    appearance([](auto& t){t.orbit.whitePercentile=.9;});appearance([](auto& t){t.orbit.vibrancy=.5;});
    s.render_type=RenderType::Normal;s.exact.fractionBits=256;s.exact=exactValues(s);
    auto exact0=*makeKeys(s,40,32,outside,lake);s.exact.x="0.00000000000000000000000000000000000000001";
    require(makeKeys(s,40,32,outside,lake)->raw!=exact0.raw,"exact sub-double camera lost");
    auto p=outside;p[0]^=0xffffff;
    auto a=*makeKeys(s,40,32,outside,lake),b=*makeKeys(s,40,32,p,lake);
    require(a.raw==b.raw&&a.image!=b.image,"escape palette key incorrect");
    auto q=lake;q[0]^=0xffffff;
    require(makeKeys(s,40,32,outside,q)->image!=a.image,"lake palette omitted");
    s.winWidth=999;s.showGUI=false;s.needsRender=false;s.previewPercent=17;
    require(makeKeys(s,40,32,outside,lake)->image==a.image,"UI-only fields invalidate identical render");
    s.expressionStorage[0].assign(200000,'x');
    require(!makeKeys(s,40,32,outside,lake),"unbounded key");
    std::cout<<"PASS "<<mutations<<" raw dependency changes, appearance, exact decimals and key bounds\n";
}
static void cacheLifetime(){
    Cache c;auto t=c.ticket();
    const size_t n=2*1024*1024;
    std::weak_ptr<const std::vector<uint8_t>> first;
    for(int i=0;i<3;++i){
        auto pixels=std::make_shared<const std::vector<uint8_t>>(n,uint8_t(i));
        if(i==0)first=pixels;
        c.rememberImage(t,std::to_string(i),pixels,n);
    }
    require(c.findImage(t,"0")!=nullptr,"first image missing");
    c.rememberImage(t,"3",std::make_shared<const std::vector<uint8_t>>(n,3),n);
    require(!c.findImage(t,"1")&&c.findImage(t,"0"),"not LRU");
    verifyBounds(c);
    auto held=c.findImage(t,"0");
    c.clear();require(!first.expired()&&held&&(*held)[0]==0,"clearing invalidated a displayed/save snapshot");
    held.reset();require(first.expired(),"clear retains cached pixels");
    c.rememberImage(t,"stale",std::make_shared<const std::vector<uint8_t>>(16),16);
    require(c.stats().images==0,"expired generation committed image");
    require(!allocateRaw("too large",RenderType::IFS,Cache::rawBudget/sizeof(FlameRGB)+1),"oversized raw allocation");
    auto newTicket=c.ticket();
    c.rememberImage(newTicket,"huge",std::make_shared<const std::vector<uint8_t>>(Cache::imageBudget+1),Cache::imageBudget+1);
    require(c.stats().images==0,"oversized frame admitted");
    auto data=allocateRaw("raw",RenderType::Normal,32);require(bool(data),"raw allocation failed");
    std::weak_ptr<RawData> weak=data;
    c.rememberRaw(newTicket,std::move(data),RenderType::Normal,32);
    require(c.stats().rawBytes>0,"raw entry missing");
    c.setEnabled(false);require(weak.expired()&&!c.stats().rawBytes&&!c.stats().images,"disable retained data");
    require(run(settings(),&c).reuse==Reuse::Rendered&&!c.stats().rawBytes,"disabled cache used");
    c.setEnabled(true);
    verifyBounds(c);
    std::cout<<"PASS LRU, capacity rejection, shared lifetimes, clear and disable generations\n";
}
static void cancellation(){
    Cache c;auto s=settings();s.render_type=RenderType::IFS;s.orbit.progressive=true;
    std::atomic<bool> stop=true;int frames=0;
    auto r=render(s,40,32,outside,lake,stop,&c,[&](Frame){++frames;});
    require(r==Reuse::Cancelled&&frames==0&&!c.stats().images,"pre-cancelled render cached");
    stop=false;r=render(s,40,32,outside,lake,stop,&c,[&](Frame f){
        require(!f.complete&&f.state.orbit.ifsChains==8192,"wrong progressive prefix");
        ++frames;stop=true;
    });
    require(r==Reuse::Cancelled&&frames==1&&!c.stats().images&&!c.stats().rawBytes,"partial render cached");
    require(run(s,&c).reuse==Reuse::Rendered,"cancelled render reused");
    auto invalid=s;invalid.expressionStorage[0]="sin(";
    bool rejected=false;try{run(invalid,&c);}catch(const std::exception&){rejected=true;}
    require(rejected,"invalid equation reused");
    invalid=s;invalid.orbit.gamma=0;rejected=false;
    try{run(invalid,&c);}catch(const std::exception&){rejected=true;}
    require(rejected,"invalid appearance bypassed validation");
    require(run(s,&c).reuse==Reuse::Image,"valid image lost after error");
    // A worker paused at publication cannot refill a cleared cache.
    c.clear();s=settings();stop=false;
    std::latch published(1),resume(1);
    std::exception_ptr error;
    std::thread worker([&]{
        try{render(s,40,32,outside,lake,stop,&c,[&](Frame){published.count_down();resume.wait();});}
        catch(...){error=std::current_exception();if(!published.try_wait())published.count_down();}
    });
    published.wait();c.clear();c.setEnabled(false);c.setEnabled(true);resume.count_down();worker.join();
    if(error)std::rethrow_exception(error);
    require(!c.stats().images&&!c.stats().rawBytes,"late worker repopulated cleared cache");
    require(run(s,&c).reuse==Reuse::Rendered,"cleared result was reused");
    std::cout<<"PASS cancellation, invalid requests, progressive completion and concurrent clear\n";
}

static void parallelSwitching(){
    Cache c;
    for(int i=0;i<8;++i){
        auto s=settings();s.cpuThreads=4;s.render_type=RenderType(i%4);
        s.offsetX=.01*i;s.orbit.progressive=true;s.orbit.ifsSampling=2;
        int w=40+i*3,h=32+i;
        auto first=run(s,&c,outside,lake,w,h);
        auto same=run(s,&c,outside,lake,w,h);
        require(first.reuse==Reuse::Rendered&&same.reuse==Reuse::Image,"parallel exact hit not reused");
        require(first.frame.pixels==same.frame.pixels,"parallel image ownership differs");
        s.orbit.exposure=1.2;
        auto p=outside;if(s.render_type==RenderType::Normal)p[0]^=0xffffff;
        auto second=run(s,&c,p,lake,w,h);
        require(second.reuse==Reuse::Recolored,"parallel appearance did not use raw buffer");
        verifyBounds(c);
    }
    c.clear();require(c.stats().images==0&&c.stats().rawBytes==0,"parallel cache clear failed");
    std::cout<<"PASS multithread rendering and repeated engine/resolution switches\n";
}

static void largePreview(){
    Cache c;auto s=settings();s.render_type=RenderType::IFS;
    s.cpuThreads=4;s.orbit.ifsChains=512;s.iterations=4;s.orbit.burnIn=0;
    s.expressionStorage[0]="0.5*z";
    constexpr int side=900;
    auto first=run(s,&c,outside,lake,side,side);
    require(first.reuse==Reuse::Rendered&&!c.stats().rawBytes,"oversize IFS histogram retained");
    require(run(s,&c,outside,lake,side,side).reuse==Reuse::Image,"eligible large image not reused");
    s.orbit.gamma=1.1;
    require(run(s,&c,outside,lake,side,side).reuse==Reuse::Rendered,"oversize raw data was reused");
    verifyBounds(c);c.clear();
    std::cout<<"PASS actual over-budget raw render and independent image-cache fallback\n";
}

int main(){
    keyTests();cacheLifetime();cancellation();parallelSwitching();largePreview();
    for(int bits:{32,64,128,256,512}){
        auto s=settings();s.expressionStorage[0]="z*z+c+rand(0,0.01,0)";
        if(bits<=64)s.nativeBits=bits;else{s.exact.fractionBits=bits;s.exact=exactValues(s);}
        for(int d:{2,4,8}){s.mode=d;compareAppearance(s);}
    }
    auto invalid=settings();invalid.expressionStorage[0]="1/0";compareAppearance(invalid);
    invalid.exact.fractionBits=128;invalid.exact=exactValues(invalid);compareAppearance(invalid);
    for(auto type:{RenderType::Flame,RenderType::Buddhabrot,RenderType::IFS}){
        for(bool progressive:{false,true}){
            auto s=settings();s.render_type=type;s.orbit.progressive=progressive;
            s.orbit.adaptiveBuddha=true;s.orbit.ifsSampling=2;s.orbit.ifsFlameDynamics=true;
            s.expressionStorage[0]="z*z+c";
            if(type==RenderType::IFS){s.expressionStorage[1]="0.5*z";s.orbit.ifsWeights={2,1,1,1};s.orbit.ifsFinal="0.9*z";}
            compareAppearance(s);
            if(type!=RenderType::IFS){s.exact.fractionBits=128;s.exact=exactValues(s);compareAppearance(s);}
        }
    }
    auto perPixel=settings();perPixel.render_type=RenderType::IFS;perPixel.orbit.ifsChains=0;perPixel.orbit.progressive=true;
    compareAppearance(perPixel);
    std::cout<<"PASS exact RGBA comparisons: native/fixed escape, Light Flame, Buddhabrot, IFS, adaptive and progressive\n";
}
