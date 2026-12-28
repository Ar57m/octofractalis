#pragma once
#include "core/app_core.h"
#include <bit>
#include <list>
#include <memory>
#include <optional>
#include <string_view>
#include <type_traits>

namespace octo_preview {
using Pixels=std::shared_ptr<const std::vector<uint8_t>>;
enum class Reuse { Rendered, Recolored, Image, Cancelled };
struct Frame {
    Pixels pixels;
    AppState state;
    double milliseconds=0;
    Reuse reuse=Reuse::Rendered;
    bool complete=false;
};

struct Keys {std::string raw,image;};
class KeyWriter {
    static constexpr size_t limit=128*1024;
public:
    std::string bytes;
    void append(const char* p,size_t n){
        if(n>limit-bytes.size())throw std::length_error("preview cache key too large");
        if(n)bytes.append(p,n);
    }
    template<class T> requires std::is_integral_v<T>
    void add(T value){
        if constexpr(std::is_same_v<T,bool>)add(uint8_t(value));
        else append(reinterpret_cast<const char*>(&value),sizeof(value));
    }
    void add(double value){add(std::bit_cast<uint64_t>(value));}
    void add(std::string_view value){add(uint64_t(value.size()));append(value.data(),value.size());}
    void add(const std::vector<uint32_t>& values){add(uint64_t(values.size()));for(auto v:values)add(v);}
};

inline std::optional<Keys> makeKeys(const AppState& s,int w,int h,
        const std::vector<uint32_t>& outside,const std::vector<uint32_t>& lake){
    try{
        KeyWriter k;
        const auto& o=s.orbit;
        k.add(w);k.add(h);k.add(s.aspectWidth);k.add(s.aspectHeight);
        k.add(int(s.render_type));k.add(s.mode);k.add(s.nativeBits);k.add(s.exact.fractionBits);k.add(s.cpuThreads);
        k.add(s.offsetX);k.add(s.offsetY);k.add(s.zoom);k.add(s.escapeRadius);
        k.add(s.iterations);k.add(s.fastMode);k.add(s.isJulia);
        for(auto v:s.juliaC)k.add(v);
        for(auto v:s.zInit)k.add(v);
        for(const auto& expr:s.expressionStorage)k.add(expr);
        if(s.exact.fractionBits){
            auto e=exactValues(s);
            k.add(e.x);k.add(e.y);k.add(e.zoom);k.add(e.radius);
            for(const auto& v:e.c)k.add(v);
            for(const auto& v:e.z)k.add(v);
        }
        k.add(o.samples);k.add(o.burnIn);k.add(o.viewportSample);k.add(o.progressive);
        k.add(o.sampleOffset);k.add(o.seed);k.add(o.ifsChains);k.add(o.chainOffset);
        k.add(o.ifsColor);k.add(o.ifsSampling);k.add(o.ifsFlameDynamics);
        k.add(o.lightWorldSample);k.add(o.adaptiveBuddha);
        for(auto v:o.ifsWeights)k.add(v);
        for(auto v:o.ifsColors)k.add(v);
        k.add(o.ifsFinal);
        // IFS stores weighted RGB, while the other modes store palette-independent data.
        if(s.render_type==RenderType::IFS)k.add(outside);
        Keys result;result.raw=k.bytes;
        k.add(s.showLake);k.add(s.ignore_it);
        k.add(o.filter);k.add(o.gamma);k.add(o.exposure);k.add(o.ifsPeakTone);
        k.add(o.whitePercentile);k.add(o.vibrancy);k.add(outside);k.add(lake);
        result.image=std::move(k.bytes);
        return result;
    }catch(const std::bad_alloc&){return std::nullopt;}
     catch(const std::length_error&){return std::nullopt;}
}

struct RawData {
    std::string key;
    std::vector<EscapePixel> escape;
    std::vector<LightPixel> light;
    std::vector<FlameRGB> ifs;
    size_t bytes()const noexcept{
        return sizeof(*this)+128+key.capacity()+1+escape.capacity()*sizeof(EscapePixel)
            +light.capacity()*sizeof(LightPixel)+ifs.capacity()*sizeof(FlameRGB);
    }
    bool valid(RenderType type,size_t n)const noexcept{
        if(type==RenderType::Normal)return escape.size()==n&&light.empty()&&ifs.empty();
        if(type==RenderType::IFS)return ifs.size()==n&&light.empty()&&escape.empty();
        return light.size()==n&&ifs.empty()&&escape.empty();
    }
};

class Cache {
public:
    static constexpr size_t rawBudget=24*1024*1024,imageBudget=8*1024*1024,maxImages=4;
    struct Ticket {uint64_t generation=0;bool enabled=false;};
    struct Stats {size_t rawBytes=0,imageBytes=0,images=0;bool enabled=true;};
private:
    struct ImageEntry {
        std::string key;
        Pixels pixels;
        size_t bytes()const noexcept{
            return sizeof(*this)+128+key.capacity()+1+(pixels?pixels->capacity():0);
        }
    };
    mutable std::mutex mutex;
    bool enabled=true;
    uint64_t generation=1;
    std::list<ImageEntry> images;
    size_t imageBytes=0;
    std::shared_ptr<const RawData> raw;
    bool current(Ticket t)const noexcept{return t.enabled&&enabled&&t.generation==generation;}
    void clearLocked(){++generation;images.clear();imageBytes=0;raw.reset();}
    void removeLast(){imageBytes-=images.back().bytes();images.pop_back();}
public:
    Ticket ticket()const{std::lock_guard lock(mutex);return {generation,enabled};}
    Stats stats()const{std::lock_guard lock(mutex);return {raw?raw->bytes():0,imageBytes,images.size(),enabled};}
    void clear(){std::lock_guard lock(mutex);clearLocked();}
    void setEnabled(bool value){std::lock_guard lock(mutex);if(value!=enabled){enabled=value;clearLocked();}}
    Pixels findImage(Ticket t,const std::string& key){
        std::lock_guard lock(mutex);
        if(!current(t))return {};
        for(auto it=images.begin();it!=images.end();++it)if(it->key==key){
            auto p=it->pixels;images.splice(images.begin(),images,it);return p;
        }
        return {};
    }
    std::shared_ptr<const RawData> findRaw(Ticket t,const std::string& key,RenderType type,size_t n){
        std::lock_guard lock(mutex);
        if(!current(t))return {};
        if(raw&&(raw->key!=key||!raw->valid(type,n)))raw.reset();
        return raw;
    }
    void rememberRaw(Ticket t,std::shared_ptr<const RawData> data,RenderType type,size_t n){
        if(!data||!data->valid(type,n)||data->bytes()>rawBudget)return;
        std::lock_guard lock(mutex);
        if(current(t))raw=std::move(data);
    }
    void rememberImage(Ticket t,const std::string& key,Pixels pixels,size_t expectedBytes){
        if(!pixels||pixels->size()!=expectedBytes||pixels->capacity()>imageBudget||key.size()>imageBudget)return;
        try{
            ImageEntry entry{key,std::move(pixels)};
            const auto bytes=entry.bytes();
            if(bytes>imageBudget)return;
            std::lock_guard lock(mutex);
            if(!current(t))return;
            for(auto it=images.begin();it!=images.end();++it)if(it->key==key){
                imageBytes-=it->bytes();images.erase(it);break;
            }
            while(!images.empty()&&(images.size()>=maxImages||bytes>imageBudget-imageBytes))removeLast();
            images.push_front(std::move(entry));
            imageBytes+=images.front().bytes();
        }catch(const std::bad_alloc&){}
    }
};

inline std::shared_ptr<RawData> allocateRaw(const std::string& key,RenderType type,size_t n){
    size_t element=type==RenderType::Normal?sizeof(EscapePixel):type==RenderType::IFS?sizeof(FlameRGB):sizeof(LightPixel);
    if(key.size()>Cache::rawBudget||n>Cache::rawBudget/element)return {};
    try{
        auto data=std::make_shared<RawData>();
        data->key=key;
        if(data->bytes()>Cache::rawBudget||n>(Cache::rawBudget-data->bytes())/element)return {};
        // Density vectors are populated by the engine. Only escape needs an allocated output array.
        if(type==RenderType::Normal)data->escape.resize(n);
        if(data->bytes()>Cache::rawBudget)return {};
        return data;
    }catch(const std::bad_alloc&){return {};}
}

inline void recolor(const RawData& raw,uint8_t* dst,const AppState& s,int w,int h,
        const std::vector<uint32_t>& outside,const std::vector<uint32_t>& lake,std::atomic<bool>& stop){
    RenderThreadLimit limit(s.cpuThreads);
    if(s.render_type==RenderType::Normal){
        #pragma omp parallel for schedule(static)
        for(int y=0;y<h;++y){
            if(stop.load(std::memory_order_relaxed))continue;
            for(int x=0;x<w;++x){
                auto& p=raw.escape[size_t(y)*w+x];
                update_output(dst,outside.data(),lake.data(),p.norm,w,p.iteration,x,y,
                    s.ignore_it||p.notEscaped,int(outside.size())-1,int(lake.size())-1,s.showLake,false);
            }
        }
    }else if(s.render_type==RenderType::IFS)flameToneMap(raw.ifs,dst,w,h,s.orbit,stop);
    else if(s.orbit.filter){
        auto filtered=raw.light;
        filterDensity(filtered,w,h,s.orbit.filter,stop);
        update_output_light(dst,filtered.data(),w,h,outside.data(),int(outside.size())-1,s.orbit);
    }else update_output_light(dst,raw.light.data(),w,h,outside.data(),int(outside.size())-1,s.orbit);
}

inline AppState displayedState(AppState s,int w,int h){
    s.renderWidth=w;s.renderHeight=h;s.renderResMultiplier=1;s.previewPercent=100;
    return s;
}

// Only complete requests enter the cache. Progressive batches retain their own proposal and raw histogram.
template<class Publish>
Reuse render(const AppState& s,int w,int h,const std::vector<uint32_t>& outside,const std::vector<uint32_t>& lake,
        std::atomic<bool>& stop,Cache* cache,Publish&& publish){
    using Clock=std::chrono::steady_clock;
    auto start=Clock::now();
    ValidateRenderRequest(w,h,s,outside,lake);
    if(stop.load())return Reuse::Cancelled;
    const size_t n=size_t(w)*h,bytes=n*4;
    auto ticket=cache?cache->ticket():Cache::Ticket{};
    auto keys=ticket.enabled?makeKeys(s,w,h,outside,lake):std::nullopt;
    auto elapsed=[&]{return std::chrono::duration<double,std::milli>(Clock::now()-start).count();};
    if(keys){
        if(auto pixels=cache->findImage(ticket,keys->image)){
            if(stop.load())return Reuse::Cancelled;
            if(pixels->size()==bytes){
                publish(Frame{std::move(pixels),displayedState(s,w,h),elapsed(),Reuse::Image,true});
                return stop.load()?Reuse::Cancelled:Reuse::Image;
            }
        }
        if(auto raw=cache->findRaw(ticket,keys->raw,s.render_type,n)){
            auto pixels=std::make_shared<std::vector<uint8_t>>(bytes);
            recolor(*raw,pixels->data(),s,w,h,outside,lake,stop);
            if(stop.load())return Reuse::Cancelled;
            publish(Frame{pixels,displayedState(s,w,h),elapsed(),Reuse::Recolored,true});
            if(stop.load())return Reuse::Cancelled;
            cache->rememberImage(ticket,keys->image,pixels,bytes);
            return Reuse::Recolored;
        }
    }
    auto raw=keys?allocateRaw(keys->raw,s.render_type,n):nullptr;
    std::vector<LightPixel> workingLight;
    std::vector<FlameRGB> workingIFS;
    DensityProposal proposal;
    const bool explicitChains=s.render_type==RenderType::IFS&&s.orbit.ifsChains>0;
    const bool progressive=s.orbit.progressive&&s.render_type!=RenderType::Normal;
    const int total=progressive?(explicitChains?s.orbit.ifsChains:s.orbit.samples):1;
    int completed=0,batch=explicitChains?8192:1;
    while(completed<total&&!stop.load()){
        auto pass=s;
        if(progressive){
            if(explicitChains){pass.orbit.ifsChains=std::min(batch,total-completed);pass.orbit.chainOffset=completed;}
            else {pass.orbit.samples=std::min(batch,total-completed);pass.orbit.sampleOffset=completed;}
        }
        auto pixels=std::make_shared<std::vector<uint8_t>>(bytes);
        auto* light=(s.render_type==RenderType::Flame||s.render_type==RenderType::Buddhabrot)
            ?(raw?&raw->light:progressive?&workingLight:nullptr):nullptr;
        auto* ifs=s.render_type==RenderType::IFS?(raw?&raw->ifs:progressive?&workingIFS:nullptr):nullptr;
        RenderImage(pixels->data(),outside,lake,w,h,pass,stop,light,ifs,&proposal,
            raw&&!raw->escape.empty()?raw->escape.data():nullptr);
        if(stop.load())return Reuse::Cancelled;
        completed+=progressive?(explicitChains?pass.orbit.ifsChains:pass.orbit.samples):1;
        batch=std::min(batch*2,100000000);
        auto shown=displayedState(s,w,h);
        if(progressive){if(explicitChains)shown.orbit.ifsChains=completed;else shown.orbit.samples=completed;}
        const bool complete=completed==total;
        publish(Frame{pixels,std::move(shown),elapsed(),Reuse::Rendered,complete});
        if(stop.load())return Reuse::Cancelled;
        if(complete&&keys){
            if(raw)cache->rememberRaw(ticket,std::move(raw),s.render_type,n);
            cache->rememberImage(ticket,keys->image,pixels,bytes);
        }
    }
    return completed==total?Reuse::Rendered:Reuse::Cancelled;
}
}
