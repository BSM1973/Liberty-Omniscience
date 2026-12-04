#pragma once
#include <array>
#include <bit>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace cosmos {
struct GrainParams {
    float size=100,density=20,position=.5f,spread=.12f,stretch=1, pitchJitter=0,blur=0,loopStart=0,loopEnd=1;
    int window=0,source=0;
    bool freeze=false,reverse=false,sync=false;
    bool experimentalWindow=false;
    bool experimentalPrepared=false;
};
struct Grain {double pos=0,step=0;int age=0,length=0;};
// Only immutable window coefficients and numeric loop metadata are cached; never sample pointers.
struct GrainLoopCache {double lo=-1,hi=-1;std::size_t last=0,first=0,end=0;bool integral=false;float rawStart=-1.f,rawEnd=-1.f;double span=1.;};
struct GrainPlan {
    double lo=0,hi=0,scanStep=0,rate=0,interval=0,normal=1,pitchScale=0;
    int length=2;
};
struct GrainVoice {
    std::array<Grain,16> grains{};
    // Only the renderer mutates grain lifetimes; copying/resetting the voice copies/resets this mask.
    std::uint32_t activeMask=0;
    static constexpr std::uint32_t allGrains=0xffffu;
    double countdown=0,scan=0;float priorPosition=-1;
    std::uint32_t rng=1;
    GrainPlan plan{};
    GrainLoopCache loopCache{};
    // Numeric controls only: no retained sample references or allocation.
    float controlDensity=-1.f,controlSize=-1.f;bool controlSync=false;
    double controlBpm=-1.,controlRate=1.,controlNormal=1.;
    double scanSampleRate=-1.,scanHostRate=-1.,cachedScanStep=0.;float scanStretch=-1.f;bool scanReverse=false;
    std::array<int,16> windowLengths{};
    std::array<const float*,16> windowTables{};
    double lastRate=-1,lastSR=-1,lastBpm=-1,lastRatio=-1,lastSize=-1;
    GrainParams prior{};
    float random() noexcept {rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return float(rng&0xffffff)/8388608.f-1.f;}
    void seed(std::uint32_t n) noexcept {rng=n?n:1;}
};
inline float grainWindow(int type,float x) noexcept {
    if(type==1)return 1.f-std::abs(2.f*x-1.f);
    if(type==2)return std::min(1.f,std::min(x,1.f-x)*8.f);
    return .5f-.5f*float(std::cos(6.283185307179586*x));
}
// Exact discrete Hann coefficients, not an interpolated approximation.
// Immutable tables are explicitly warmed at engine preparation, never rebuilt on edits.
// Common 20 ms, 50 ms and 100 ms grains at 44.1/48/88.2/96/176.4/192 kHz; other lengths use the reference.
template<std::size_t N>
inline const std::array<float,N>& exactHann(){
    static const auto values=[]{
        std::array<float,N> a{};
        for(std::size_t i=0;i<N;++i)a[i]=grainWindow(0,float(i)/float(N-1));
        return a;
    }();
    return values;
}
inline const float* exactHannForLength(int length)noexcept{
    switch(length){
        case 882:return exactHann<882>().data();
        case 2205:return exactHann<2205>().data();
        case 2400:return exactHann<2400>().data();
        case 1764:return exactHann<1764>().data();
        case 3528:return exactHann<3528>().data();
        case 8820:return exactHann<8820>().data();
        case 17640:return exactHann<17640>().data();
        case 960:return exactHann<960>().data();
        case 1920:return exactHann<1920>().data();
        case 3840:return exactHann<3840>().data();
        case 4410:return exactHann<4410>().data();
        case 4800:return exactHann<4800>().data();
        case 9600:return exactHann<9600>().data();
        case 19200:return exactHann<19200>().data();
        default:return nullptr;
    }
}
inline void prepareExactGrainWindows()noexcept{
    for(int n:{882,960,1764,1920,3528,3840,4410,4800,8820,9600,17640,19200,2205,2400})(void)exactHannForLength(n);
}
inline float exactGrainWindow(int type,int age,int length)noexcept{
    if(type==0){if(const auto* values=exactHannForLength(length))return values[age];}
    return grainWindow(type,float(age)/float(length-1));
}
inline const std::array<float,4097>& hannLut(){
    static const auto values=[]{
        std::array<float,4097> a{};
        for(int i=0;i<=4096;++i)a[i]=grainWindow(0,float(i)/4096.f);
        return a;
    }();return values;
}
inline float fastGrainWindow(int type,float x)noexcept{
    if(type!=0)return grainWindow(type,x);
    const auto& table=hannLut();float p=std::clamp(x,0.f,1.f)*4096.f;
    int i=std::min(int(p),4095);return std::lerp(table[i],table[i+1],p-i);
}
inline double grainWrapSpan(double x,double lo,double n) noexcept {
    // In a zero-origin loop, the common in-range path needs no subtraction or addition.
    if(lo==0.&&x>0.&&x<n)return x;
    double y=x-lo;
    // Keep the identical offset arithmetic, avoid fmod inside one cycle.
    if(y>=0&&y<n)return lo+y;
    if(y>=n&&y<2*n)return lo+(y-n);
    if(y<0&&y>=-n)return lo+(y+n);
    y=std::fmod(y,n);return lo+(y<0?y+n:y);
}
inline double grainWrap(double x,double lo,double hi) noexcept {
    return grainWrapSpan(x,lo,std::max(1.,hi-lo));
}
struct GrainLoopRead {
    double lo,span;
    std::size_t last,first=0,end=0;
    bool integral=false;
    GrainLoopRead(double low,double high,std::size_t lastIndex)noexcept
      :lo(low),span(std::max(1.,high-low)),last(lastIndex){
        // For integer boundaries in the exact double integer range, the original
        // offset/re-add arithmetic is exact. Fractional loops retain that arithmetic.
        if(low==0.&&high==double(lastIndex)+1.&&high<=9007199254740991.){first=0;end=lastIndex+1;integral=true;return;}
        if(low>=0.&&high<=9007199254740991.&&std::floor(low)==low&&std::floor(high)==high&&high>low){
            first=std::size_t(low);end=std::size_t(high);integral=true;
        }
    }
    double wrap(double x)const noexcept{return grainWrapSpan(x,lo,span);}
    std::size_t next(std::size_t i)const noexcept{
        if(integral&&i>=first&&i<end)return std::min(i+1==end?first:i+1,last);
        return std::min(std::size_t(wrap(double(i)+1)),last);
    }
};
template<class Sample>
const GrainPlan& prepareGrainPlan(GrainVoice& v,const GrainParams& p,const Sample& s,double noteRatio,double sr,double bpm)noexcept{
    const auto& q=v.prior;
    if(v.lastRate==s.rate&&v.lastSR==sr&&v.lastBpm==bpm&&v.lastRatio==noteRatio&&v.lastSize==double(s.mono.size())&&
       q.loopStart==p.loopStart&&q.loopEnd==p.loopEnd&&q.stretch==p.stretch&&q.reverse==p.reverse&&q.density==p.density&&q.sync==p.sync&&q.size==p.size)return v.plan;
    v.lastRate=s.rate;v.lastSR=sr;v.lastBpm=bpm;v.lastRatio=noteRatio;v.lastSize=double(s.mono.size());v.prior=p;
    auto& a=v.plan;double end=double(s.mono.size());
    a.lo=std::min(std::clamp(double(p.loopStart),0.,.999)*end,end-1.);
    a.hi=std::clamp(std::clamp(double(p.loopEnd),0.,1.)*end,a.lo+1.,end);
    a.scanStep=(p.reverse?-1.:1.)*s.rate/sr/std::max(.125,double(p.stretch));
    a.rate=std::clamp(double(p.density),1.,80.);
    if(p.sync)a.rate*=std::clamp(bpm,20.,300.)/60.;
    a.interval=sr/a.rate;a.normal=std::max(1.,a.rate*double(p.size)*.001*.55);
    a.pitchScale=noteRatio*s.rate/sr;a.length=std::max(2,int(sr*std::clamp(double(p.size),5.,500.)*.001));
    return a;
}
template<class Sample>
float renderGrains(GrainVoice& v,const GrainParams& p,const Sample* s,double noteRatio,double sr,double bpm,float* right=nullptr) noexcept {
    if(right)*right=0;if(!s||s->mono.size()<2)return 0;
    const GrainPlan* plan=p.experimentalPrepared?&prepareGrainPlan(v,p,*s,noteRatio,sr,bpm):nullptr;
    const auto lastIndex=s->mono.size()-1;
    auto& cached=v.loopCache;
    if(cached.lo<0.||cached.last!=lastIndex||cached.rawStart!=p.loopStart||cached.rawEnd!=p.loopEnd){
        const double end=double(s->mono.size());
        double lo=plan?plan->lo:std::clamp(double(p.loopStart),0.,.999)*end;
        double hi=plan?plan->hi:std::clamp(double(p.loopEnd),0.,1.)*end;
        lo=std::min(lo,end-1.);hi=std::clamp(hi,lo+1.,end);
        const GrainLoopRead fresh(lo,hi,lastIndex);
        cached={lo,hi,lastIndex,fresh.first,fresh.end,fresh.integral,p.loopStart,p.loopEnd,fresh.span};
    }
    const double lo=cached.lo,hi=cached.hi,span=cached.span;
    const auto wrapPosition=[&](double x)noexcept{return grainWrapSpan(x,lo,span);};
    if(v.priorPosition!=p.position){v.scan=lo+(hi-lo)*p.position;v.priorPosition=p.position;}
    if(!p.freeze){
        if(!plan&&(v.scanSampleRate!=s->rate||v.scanHostRate!=sr||v.scanStretch!=p.stretch||v.scanReverse!=p.reverse)){
            v.scanSampleRate=s->rate;v.scanHostRate=sr;v.scanStretch=p.stretch;v.scanReverse=p.reverse;
            v.cachedScanStep=(p.reverse?-1.:1.)*s->rate/sr/std::max(.125,double(p.stretch));
        }
        v.scan=wrapPosition(v.scan+(plan?plan->scanStep:v.cachedScanStep));
    }
    if(!plan&&(v.controlDensity!=p.density||v.controlSize!=p.size||v.controlSync!=p.sync||(p.sync&&v.controlBpm!=bpm))){
        v.controlDensity=p.density;v.controlSize=p.size;v.controlSync=p.sync;v.controlBpm=bpm;
        v.controlRate=std::clamp(double(p.density),1.,80.);
        if(p.sync)v.controlRate*=std::clamp(bpm,20.,300.)/60.;
        const double overlap=v.controlRate*double(p.size)*.001;
        v.controlNormal=std::max(1.,overlap*.55);
    }
    const double rate=plan?plan->rate:v.controlRate;
    if(--v.countdown<=0){
        const std::uint32_t freeMask=GrainVoice::allGrains&~v.activeMask;
        if(freeMask){
            const unsigned slot=std::countr_zero(freeMask);
            auto* target=&v.grains[slot];
            double jitter=(p.spread+p.blur*.3)*v.random()*(hi-lo);
            target->pos=wrapPosition(v.scan+jitter);
            // Preserve RNG progression even when pitch jitter is zero.
            const float pitchRandom=v.random();
            const double pitchFactor=p.pitchJitter==0.f?1.:std::exp2(pitchRandom*p.pitchJitter/1200.);
            target->step=(plan?plan->pitchScale:noteRatio*s->rate/sr)*pitchFactor*(p.reverse?-1.:1.);
            target->length=plan?plan->length:std::max(2,int(sr*std::clamp(double(p.size),5.,500.)*.001));
            target->age=0;
            // Resolve immutable Hann table once on grain birth, also when a different window is selected.
            if(v.windowLengths[slot]!=target->length){v.windowLengths[slot]=target->length;v.windowTables[slot]=exactHannForLength(target->length);}
            v.activeMask|=std::uint32_t(1)<<slot;
        }
        v.countdown=std::max(1.,(plan?plan->interval:sr/rate)*(1.+p.blur*.45*v.random()));
    }
    // No active grain means silence; countdown, RNG and scan have already advanced.
    if(v.activeMask==0)return 0.f;
    bool stereo=false;if constexpr(requires{ s->stereo();s->right; })stereo=right&&s->stereo();
    const auto last=lastIndex;
    const bool fullLoop=cached.integral&&cached.first==0&&cached.end==last+1;
    const auto* mono=s->mono.data();
    const float* stereoData=nullptr;
    if constexpr(requires{ s->stereo();s->right; }){if(stereo)stereoData=s->right.data();}
    float out=0,outR=0;
    // Visit only active slots, in the same ascending order as the reference sum.
    for(std::uint32_t pending=v.activeMask;pending;pending&=pending-1){
        const unsigned slot=std::countr_zero(pending);auto& g=v.grains[slot];
        g.pos=wrapPosition(g.pos);size_t i=std::min(size_t(g.pos),last);
        const size_t j=fullLoop?(i==last?0:i+1):
            (cached.integral&&i>=cached.first&&i<cached.end
            ?std::min(i+1==cached.end?cached.first:i+1,last)
            :std::min(std::size_t(wrapPosition(double(i)+1)),last));
        const float fraction=float(g.pos-double(i));float x=std::lerp(mono[i],mono[j],fraction);
        float window;
        if(!p.experimentalWindow&&p.window==0){
            // Keep a fallback for copied or manually initialized test voices.
            if(v.windowLengths[slot]!=g.length){v.windowLengths[slot]=g.length;v.windowTables[slot]=exactHannForLength(g.length);}
            const auto* table=v.windowTables[slot];
            window=table?table[g.age]:grainWindow(0,float(g.age)/float(g.length-1));
        }else window=p.experimentalWindow?fastGrainWindow(p.window,float(g.age)/float(g.length-1)):grainWindow(p.window,float(g.age)/float(g.length-1));
        out+=x*window;if(stereoData)outR+=std::lerp(stereoData[i],stereoData[j],fraction)*window;++g.age;g.pos+=g.step;if(g.age>=g.length)v.activeMask&=~(std::uint32_t(1)<<slot);
    }
    float normal=float(plan?plan->normal:v.controlNormal);const float left=out/normal;if(right)*right=stereo?outR/normal:left;return left;
}
}
