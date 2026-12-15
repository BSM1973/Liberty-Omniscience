#include "CosmosEngine.h"
#include "CosmosRealtimeClock.h"
#include "CosmosArp.h"
#include "CosmosMotion.h"
#include "CosmosTrajectory.h"
#include "CosmosMutation.h"
#include "CosmosParallelBench.h"
#include <iostream>
#include <fstream>
#include <chrono>
#include <vector>
#include <cstdlib>
#include <utility>
void check(bool ok,const char* what){if(!ok){std::cerr<<what<<"\n";std::exit(1);}}
static_assert(sizeof(cosmos::Engine)<4096,"Engine voice storage must not live on the stack");
namespace cosmos {
// Frozen v0.8.5.29 granular renderer for numerical regression checks.
template<class Sample>
float referenceRenderGrainsQA(GrainVoice& v,const GrainParams& p,const Sample* s,double noteRatio,double sr,double bpm,float* right=nullptr) noexcept {
    if(right)*right=0;if(!s||s->mono.size()<2)return 0;
    const GrainPlan* plan=p.experimentalPrepared?&prepareGrainPlan(v,p,*s,noteRatio,sr,bpm):nullptr;
    double end=double(s->mono.size()),lo=plan?plan->lo:std::clamp(double(p.loopStart),0.,.999)*end;
    double hi=plan?plan->hi:std::clamp(double(p.loopEnd),0.,1.)*end;
    lo=std::min(lo,end-1.);hi=std::clamp(hi,lo+1.,end);
    if(v.priorPosition!=p.position){v.scan=lo+(hi-lo)*p.position;v.priorPosition=p.position;}
    double speed=std::max(.125,double(p.stretch));
    if(!p.freeze)v.scan=grainWrap(v.scan+(plan?plan->scanStep:(p.reverse?-1.:1.)*s->rate/sr/speed),lo,hi);
    double rate=plan?plan->rate:std::clamp(double(p.density),1.,80.);
    if(!plan&&p.sync)rate*=std::clamp(bpm,20.,300.)/60.;
    if(--v.countdown<=0){
        Grain* target=nullptr;for(auto& g:v.grains)if(g.age>=g.length){target=&g;break;}
        if(target){
            double jitter=(p.spread+p.blur*.3)*v.random()*(hi-lo);
            target->pos=grainWrap(v.scan+jitter,lo,hi);
            target->step=(plan?plan->pitchScale:noteRatio*s->rate/sr)*std::exp2(v.random()*p.pitchJitter/1200.)*(p.reverse?-1.:1.);
            target->length=plan?plan->length:std::max(2,int(sr*std::clamp(double(p.size),5.,500.)*.001));
            target->age=0;
        }
        v.countdown=std::max(1.,(plan?plan->interval:sr/rate)*(1.+p.blur*.45*v.random()));
    }
    bool stereo=false;if constexpr(requires{ s->stereo();s->right; })stereo=right&&s->stereo();
    const auto last=s->mono.size()-1;
    float out=0,outR=0;
    for(auto& g:v.grains)if(g.age<g.length){
        g.pos=grainWrap(g.pos,lo,hi);size_t i=std::min(size_t(g.pos),last);
        double next=grainWrap(double(i)+1,lo,hi);size_t j=std::min(size_t(next),last);
        const float fraction=float(g.pos-double(i));float x=std::lerp(s->mono[i],s->mono[j],fraction);
        float progress=float(g.age)/float(g.length-1);
        float window=p.experimentalWindow?fastGrainWindow(p.window,progress):grainWindow(p.window,progress);out+=x*window;if(right){float y=x;if constexpr(requires{ s->stereo();s->right; }){if(stereo)y=std::lerp(s->right[i],s->right[j],fraction);}outR+=y*window;}++g.age;g.pos+=g.step;
    }
    double overlap=rate*double(p.size)*.001;
    float normal=float(plan?plan->normal:std::max(1.,overlap*.55));const float left=out/normal;if(right)*right=stereo?outR/normal:left;return left;
}
}
namespace cosmos {
// Frozen v0.8.5.30 hybrid path. Shared primitive helpers are unchanged.
template<class Analog>
inline float referenceHybridCore31QA(HybridCore& v,const OscParams& o,const SampleData* sample,double noteDelta,double sr,Analog analog,double bpm=120.,float* right=nullptr) noexcept {
    if(right)*right=0;
    if(o.level<=0)return 0;
    int un=std::clamp(o.unison,1,maxUnison);
    const double base=cachedBase(v,o,noteDelta);
    const bool usesSource=o.mode==OscMode::sample||o.mode==OscMode::granular;if(usesSource)v.beginSource(sample,o.mode,sr);else{v.sourceInitialized=false;v.fadeRemaining=0;v.dualSource=false;v.previousSource=nullptr;}
    if(canGroupTable(o)){float x=renderGroupedTable(v,o,base,noteDelta);if(right)*right=x;return x;}
    if(o.mode==OscMode::granular){
        float y=0,oldL=0,oldR=0;float x=renderGrains(v.grain,o.grain,sample,base*sr/261.625565,sr,bpm,&y);if(v.dualSource)oldL=renderGrains(v.previousGrain,o.grain,v.previousSource,base*sr/261.625565,sr,bpm,&oldR);
        if(o.ring){float m=float(std::sin(2*hpi*v.mod[0]));x*=m;y*=m;oldL*=m;oldR*=m;v.mod[0]=wrap(v.mod[0]+std::min(.45,base*double(o.ratio)));}
        if(o.drive>0){float d=1+12*o.drive;const float norm=v.driveNormalization(o.drive);const bool same=x==y;x=std::tanh(d*x)/norm;y=same?x:std::tanh(d*y)/norm;if(v.dualSource){const bool sameOld=oldL==oldR;oldL=std::tanh(d*oldL)/norm;oldR=sameOld?oldL:std::tanh(d*oldR)/norm;}}
        float outR=0;float outL=v.finishSource(x*o.level,y*o.level,&outR,oldL*o.level,oldR*o.level);if(right)*right=outR;return outL;
    }
    v.syncPhase+=noteDelta;
    bool reset=v.syncPhase>=1.;if(reset)v.syncPhase-=1.;
    float sum=0,sumR=0,oldSum=0,oldSumR=0;
    const float drive=1.f+o.drive*12.f;const float driveNorm=v.driveNormalization(o.drive);
    const bool needsModulator=o.ring||((o.mode==OscMode::fm||o.mode==OscMode::am)&&o.depth!=0.f);
    for(int u=0;u<un;++u){
        double spread=un==1?0.:2.*u/(un-1)-1.;
        double drift=0;
        if(o.drift>0){
            drift=std::sin(2*hpi*v.driftPhase[u])*o.drift;
            v.driftPhase[u]=wrap(v.driftPhase[u]+(.25+.037*u)/sr);
        }
        const double cents=spread*o.detune+drift;
        const double dt=std::clamp(cents==0.?base:base*std::exp2(cents/1200.),0.,.45);
        if(o.sync&&reset)v.phase[u]=0;
        float m=needsModulator?float(std::sin(2*hpi*v.mod[u])):0.f,x=0,y=0;
        switch(o.mode){
            case OscMode::wavetable:x=readTable(o,v.phase[u],dt);break;
            case OscMode::fm:x=float(std::sin(2*hpi*v.phase[u]+double(o.depth)*6.*m));break;
            case OscMode::am:x=analog(o.wave,v.phase[u],dt)*(1.f-o.depth*.5f+o.depth*.5f*m);break;
            case OscMode::sample:
                sampleReadStereo(sample,v.samplePos[u],x,y);
                if(sample)v.samplePos[u]+=dt*sr/261.625565*sample->rate/sr;
                break;
            default:x=analog(o.wave,v.phase[u],dt);break;
        }
        float oldL=0,oldR=0;if(o.mode==OscMode::sample&&v.dualSource){sampleReadStereo(v.previousSource,v.previousPos[u],oldL,oldR);v.previousPos[u]+=dt*v.previousSource->rate/261.625565;}
        if(o.mode!=OscMode::sample)y=x;
        if(o.ring){x*=m;y*=m;oldL*=m;oldR*=m;}
        if(o.drive>0){const bool same=x==y;x=std::tanh(drive*x)/driveNorm;y=same?x:std::tanh(drive*y)/driveNorm;if(v.dualSource){const bool oldSame=oldL==oldR;oldL=std::tanh(drive*oldL)/driveNorm;oldR=oldSame?oldL:std::tanh(drive*oldR)/driveNorm;}}
        v.phase[u]=wrap(v.phase[u]+dt);
        v.mod[u]=wrap(v.mod[u]+std::min(.45,dt*double(o.ratio)));
        sum+=x;sumR+=y;if(v.dualSource){oldSum+=oldL;oldSumR+=oldR;}
    }
    float l=sum*o.level/float(un),r=sumR*o.level/float(un);if(usesSource){float outR=0;l=v.finishSource(l,r,&outR,oldSum*o.level/float(un),oldSumR*o.level/float(un));r=outR;}if(right)*right=r;return l;
}
template<class Analog>
inline float referenceHybrid31QA(HybridVoice& v,const OscParams& o,const SampleData* sample,double noteDelta,double sr,Analog analog,double bpm=120.,float* right=nullptr) noexcept {
    if(o.level<=0){if(right)*right=0;return 0;}
    v.beginMode(o,sample,sr);
    float r=0,oldL=0,oldR=0;
    float l=referenceHybridCore31QA(v,o,sample,noteDelta,sr,analog,bpm,&r);
    if(v.modeDual){if(v.modeRemaining>1)oldL=referenceHybridCore31QA(v.outgoing,v.outgoingParams,v.outgoingSample,noteDelta,sr,analog,bpm,&oldR);}
    return v.finishMode(l,r,oldL,oldR,right);
}
}
namespace cosmos {
// Frozen v0.8.5.32 renderer: same window helpers, original linear slot scan.
template<class Sample>
float referenceActiveGrains33QA(GrainVoice& v,const GrainParams& p,const Sample* s,double noteRatio,double sr,double bpm,float* right=nullptr) noexcept {
    if(right)*right=0;if(!s||s->mono.size()<2)return 0;
    const GrainPlan* plan=p.experimentalPrepared?&prepareGrainPlan(v,p,*s,noteRatio,sr,bpm):nullptr;
    double end=double(s->mono.size()),lo=plan?plan->lo:std::clamp(double(p.loopStart),0.,.999)*end;
    double hi=plan?plan->hi:std::clamp(double(p.loopEnd),0.,1.)*end;
    lo=std::min(lo,end-1.);hi=std::clamp(hi,lo+1.,end);
    if(v.priorPosition!=p.position){v.scan=lo+(hi-lo)*p.position;v.priorPosition=p.position;}
    double speed=std::max(.125,double(p.stretch));
    if(!p.freeze)v.scan=grainWrap(v.scan+(plan?plan->scanStep:(p.reverse?-1.:1.)*s->rate/sr/speed),lo,hi);
    double rate=plan?plan->rate:std::clamp(double(p.density),1.,80.);
    if(!plan&&p.sync)rate*=std::clamp(bpm,20.,300.)/60.;
    if(--v.countdown<=0){
        Grain* target=nullptr;for(auto& g:v.grains)if(g.age>=g.length){target=&g;break;}
        if(target){
            double jitter=(p.spread+p.blur*.3)*v.random()*(hi-lo);
            target->pos=grainWrap(v.scan+jitter,lo,hi);
            // Preserve RNG progression even when pitch jitter is zero.
            const float pitchRandom=v.random();
            const double pitchFactor=p.pitchJitter==0.f?1.:std::exp2(pitchRandom*p.pitchJitter/1200.);
            target->step=(plan?plan->pitchScale:noteRatio*s->rate/sr)*pitchFactor*(p.reverse?-1.:1.);
            target->length=plan?plan->length:std::max(2,int(sr*std::clamp(double(p.size),5.,500.)*.001));
            target->age=0;
        }
        v.countdown=std::max(1.,(plan?plan->interval:sr/rate)*(1.+p.blur*.45*v.random()));
    }
    bool stereo=false;if constexpr(requires{ s->stereo();s->right; })stereo=right&&s->stereo();
    const auto last=s->mono.size()-1;
    float out=0,outR=0;
    for(auto& g:v.grains)if(g.age<g.length){
        g.pos=grainWrap(g.pos,lo,hi);size_t i=std::min(size_t(g.pos),last);
        double next=grainWrap(double(i)+1,lo,hi);size_t j=std::min(size_t(next),last);
        const float fraction=float(g.pos-double(i));float x=std::lerp(s->mono[i],s->mono[j],fraction);
        const float window=p.experimentalWindow?fastGrainWindow(p.window,float(g.age)/float(g.length-1)):exactGrainWindow(p.window,g.age,g.length);out+=x*window;if constexpr(requires{ s->stereo();s->right; }){if(stereo)outR+=std::lerp(s->right[i],s->right[j],fraction)*window;}++g.age;g.pos+=g.step;
    }
    double overlap=rate*double(p.size)*.001;
    float normal=float(plan?plan->normal:std::max(1.,overlap*.55));const float left=out/normal;if(right)*right=stereo?outR/normal:left;return left;
}
}
namespace cosmos {
// Frozen v0.8.5.33 interpolation path, with original grainWrap wrapper.
template<class Sample>
float referenceInterpolation34QA(GrainVoice& v,const GrainParams& p,const Sample* s,double noteRatio,double sr,double bpm,float* right=nullptr) noexcept {
    if(right)*right=0;if(!s||s->mono.size()<2)return 0;
    const GrainPlan* plan=p.experimentalPrepared?&prepareGrainPlan(v,p,*s,noteRatio,sr,bpm):nullptr;
    double end=double(s->mono.size()),lo=plan?plan->lo:std::clamp(double(p.loopStart),0.,.999)*end;
    double hi=plan?plan->hi:std::clamp(double(p.loopEnd),0.,1.)*end;
    lo=std::min(lo,end-1.);hi=std::clamp(hi,lo+1.,end);
    if(v.priorPosition!=p.position){v.scan=lo+(hi-lo)*p.position;v.priorPosition=p.position;}
    double speed=std::max(.125,double(p.stretch));
    if(!p.freeze)v.scan=grainWrap(v.scan+(plan?plan->scanStep:(p.reverse?-1.:1.)*s->rate/sr/speed),lo,hi);
    double rate=plan?plan->rate:std::clamp(double(p.density),1.,80.);
    if(!plan&&p.sync)rate*=std::clamp(bpm,20.,300.)/60.;
    if(--v.countdown<=0){
        const std::uint32_t freeMask=GrainVoice::allGrains&~v.activeMask;
        if(freeMask){
            const unsigned slot=std::countr_zero(freeMask);
            auto* target=&v.grains[slot];
            double jitter=(p.spread+p.blur*.3)*v.random()*(hi-lo);
            target->pos=grainWrap(v.scan+jitter,lo,hi);
            // Preserve RNG progression even when pitch jitter is zero.
            const float pitchRandom=v.random();
            const double pitchFactor=p.pitchJitter==0.f?1.:std::exp2(pitchRandom*p.pitchJitter/1200.);
            target->step=(plan?plan->pitchScale:noteRatio*s->rate/sr)*pitchFactor*(p.reverse?-1.:1.);
            target->length=plan?plan->length:std::max(2,int(sr*std::clamp(double(p.size),5.,500.)*.001));
            target->age=0;v.activeMask|=std::uint32_t(1)<<slot;
        }
        v.countdown=std::max(1.,(plan?plan->interval:sr/rate)*(1.+p.blur*.45*v.random()));
    }
    bool stereo=false;if constexpr(requires{ s->stereo();s->right; })stereo=right&&s->stereo();
    const auto last=s->mono.size()-1;
    float out=0,outR=0;
    // Visit only active slots, in the same ascending order as the reference sum.
    for(std::uint32_t pending=v.activeMask;pending;pending&=pending-1){
        const unsigned slot=std::countr_zero(pending);auto& g=v.grains[slot];
        g.pos=grainWrap(g.pos,lo,hi);size_t i=std::min(size_t(g.pos),last);
        double next=grainWrap(double(i)+1,lo,hi);size_t j=std::min(size_t(next),last);
        const float fraction=float(g.pos-double(i));float x=std::lerp(s->mono[i],s->mono[j],fraction);
        const float window=p.experimentalWindow?fastGrainWindow(p.window,float(g.age)/float(g.length-1)):exactGrainWindow(p.window,g.age,g.length);out+=x*window;if constexpr(requires{ s->stereo();s->right; }){if(stereo)outR+=std::lerp(s->right[i],s->right[j],fraction)*window;}++g.age;g.pos+=g.step;if(g.age>=g.length)v.activeMask&=~(std::uint32_t(1)<<slot);
    }
    double overlap=rate*double(p.size)*.001;
    float normal=float(plan?plan->normal:std::max(1.,overlap*.55));const float left=out/normal;if(right)*right=stereo?outR/normal:left;return left;
}
}
namespace cosmos {
// Frozen v0.8.5.35 scalar path, using unchanged audio primitives.
template<class Analog>
inline float referencePitchCore36QA(HybridCore& v,const OscParams& o,const SampleData* sample,double noteDelta,double sr,Analog analog,double bpm=120.,float* right=nullptr) noexcept {
    if(right)*right=0;
    if(o.level<=0)return 0;
    int un=std::clamp(o.unison,1,maxUnison);
    const double base=cachedBase(v,o,noteDelta);
    const bool usesSource=o.mode==OscMode::sample||o.mode==OscMode::granular;if(usesSource)v.beginSource(sample,o.mode,sr);else{v.sourceInitialized=false;v.fadeRemaining=0;v.dualSource=false;v.previousSource=nullptr;}
    if(canGroupTable(o)){float x=renderGroupedTable(v,o,base,noteDelta);if(right)*right=x;return x;}
    if(o.mode==OscMode::granular){
        float y=0,oldL=0,oldR=0;float x=renderGrains(v.grain,o.grain,sample,base*sr/261.625565,sr,bpm,&y);if(v.dualSource)oldL=renderGrains(v.previousGrain,o.grain,v.previousSource,base*sr/261.625565,sr,bpm,&oldR);
        if(o.ring){float m=float(std::sin(2*hpi*v.mod[0]));x*=m;y*=m;oldL*=m;oldR*=m;v.mod[0]=wrap(v.mod[0]+std::min(.45,base*double(o.ratio)));}
        if(o.drive>0){float d=1+12*o.drive;const float norm=v.driveNormalization(o.drive);const bool same=x==y;x=std::tanh(d*x)/norm;y=same?x:std::tanh(d*y)/norm;if(v.dualSource){const bool sameOld=oldL==oldR;oldL=std::tanh(d*oldL)/norm;oldR=sameOld?oldL:std::tanh(d*oldR)/norm;}}
        float outR=0;float outL=v.finishSource(x*o.level,y*o.level,&outR,oldL*o.level,oldR*o.level);if(right)*right=outR;return outL;
    }
    v.syncPhase+=noteDelta;
    bool reset=v.syncPhase>=1.;if(reset)v.syncPhase-=1.;
    float sum=0,sumR=0,oldSum=0,oldSumR=0;
    // Only the sample branch has independent stereo lanes here; granular has its own path.
    const bool independentStereo=o.mode==OscMode::sample;
    const float drive=1.f+o.drive*12.f;const float driveNorm=v.driveNormalization(o.drive);
    const bool needsModulator=o.ring||((o.mode==OscMode::fm||o.mode==OscMode::am)&&o.depth!=0.f);
    for(int u=0;u<un;++u){
        double spread=un==1?0.:2.*u/(un-1)-1.;
        double drift=0;
        if(o.drift>0){
            drift=std::sin(2*hpi*v.driftPhase[u])*o.drift;
            v.driftPhase[u]=wrap(v.driftPhase[u]+(.25+.037*u)/sr);
        }
        const double cents=spread*o.detune+drift;
        const double dt=std::clamp(cents==0.?base:base*std::exp2(cents/1200.),0.,.45);
        if(o.sync&&reset)v.phase[u]=0;
        float m=needsModulator?float(std::sin(2*hpi*v.mod[u])):0.f,x=0,y=0;
        switch(o.mode){
            case OscMode::wavetable:x=readTable(o,v.phase[u],dt);break;
            case OscMode::fm:x=float(std::sin(2*hpi*v.phase[u]+double(o.depth)*6.*m));break;
            case OscMode::am:x=analog(o.wave,v.phase[u],dt)*(1.f-o.depth*.5f+o.depth*.5f*m);break;
            case OscMode::sample:
                sampleReadStereo(sample,v.samplePos[u],x,y);
                if(sample)v.samplePos[u]+=dt*sr/261.625565*sample->rate/sr;
                break;
            default:x=analog(o.wave,v.phase[u],dt);break;
        }
        float oldL=0,oldR=0;if(o.mode==OscMode::sample&&v.dualSource){sampleReadStereo(v.previousSource,v.previousPos[u],oldL,oldR);v.previousPos[u]+=dt*v.previousSource->rate/261.625565;}
        if(o.ring){x*=m;if(independentStereo)y*=m;if(v.dualSource){oldL*=m;oldR*=m;}}
        if(o.drive>0){const bool same=independentStereo&&x==y;x=std::tanh(drive*x)/driveNorm;if(independentStereo)y=same?x:std::tanh(drive*y)/driveNorm;if(v.dualSource){const bool oldSame=oldL==oldR;oldL=std::tanh(drive*oldL)/driveNorm;oldR=oldSame?oldL:std::tanh(drive*oldR)/driveNorm;}}
        v.phase[u]=wrap(v.phase[u]+dt);
        v.mod[u]=wrap(v.mod[u]+std::min(.45,dt*double(o.ratio)));
        sum+=x;if(independentStereo)sumR+=y;if(v.dualSource){oldSum+=oldL;oldSumR+=oldR;}
    }
    float l=sum*o.level/float(un),r=independentStereo?sumR*o.level/float(un):l;if(usesSource){float outR=0;l=v.finishSource(l,r,&outR,oldSum*o.level/float(un),oldSumR*o.level/float(un));r=outR;}if(right)*right=r;return l;
}
template<class Analog>
inline float referencePitch36QA(HybridVoice& v,const OscParams& o,const SampleData* sample,double noteDelta,double sr,Analog analog,double bpm=120.,float* right=nullptr) noexcept {
    if(o.level<=0){if(right)*right=0;return 0;}
    // No outgoing mode or blend work on a stable mode; still publish its last state.
    if(v.modeStable(o.mode)){
        float r=0;const float l=referencePitchCore36QA(v,o,sample,noteDelta,sr,analog,bpm,&r);
        v.observeMode(o,sample,l,r);if(right)*right=r;return l;
    }
    v.beginMode(o,sample,sr);
    float r=0,oldL=0,oldR=0;
    float l=referencePitchCore36QA(v,o,sample,noteDelta,sr,analog,bpm,&r);
    if(v.modeDual){if(v.modeRemaining>1)oldL=referencePitchCore36QA(v.outgoing,v.outgoingParams,v.outgoingSample,noteDelta,sr,analog,bpm,&oldR);}
    return v.finishMode(l,r,oldL,oldR,right);
}
}
namespace cosmos {
// Frozen v0.8.5.40 scalar and granular render paths for the consolidated changes.
struct ReferenceLoop41QA {
    double lo,span;
    std::size_t last,first=0,end=0;
    bool integral=false;
    ReferenceLoop41QA(double low,double high,std::size_t lastIndex)noexcept
      :lo(low),span(std::max(1.,high-low)),last(lastIndex){
        // For integer boundaries in the exact double integer range, the original
        // offset/re-add arithmetic is exact. Fractional loops retain that arithmetic.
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
float referenceConsolidatedGrains41QA(GrainVoice& v,const GrainParams& p,const Sample* s,double noteRatio,double sr,double bpm,float* right=nullptr) noexcept {
    if(right)*right=0;if(!s||s->mono.size()<2)return 0;
    const GrainPlan* plan=p.experimentalPrepared?&prepareGrainPlan(v,p,*s,noteRatio,sr,bpm):nullptr;
    double end=double(s->mono.size()),lo=plan?plan->lo:std::clamp(double(p.loopStart),0.,.999)*end;
    double hi=plan?plan->hi:std::clamp(double(p.loopEnd),0.,1.)*end;
    lo=std::min(lo,end-1.);hi=std::clamp(hi,lo+1.,end);
    const ReferenceLoop41QA loop(lo,hi,s->mono.size()-1);
    if(v.priorPosition!=p.position){v.scan=lo+(hi-lo)*p.position;v.priorPosition=p.position;}
    double speed=std::max(.125,double(p.stretch));
    if(!p.freeze)v.scan=loop.wrap(v.scan+(plan?plan->scanStep:(p.reverse?-1.:1.)*s->rate/sr/speed));
    double rate=plan?plan->rate:std::clamp(double(p.density),1.,80.);
    if(!plan&&p.sync)rate*=std::clamp(bpm,20.,300.)/60.;
    if(--v.countdown<=0){
        const std::uint32_t freeMask=GrainVoice::allGrains&~v.activeMask;
        if(freeMask){
            const unsigned slot=std::countr_zero(freeMask);
            auto* target=&v.grains[slot];
            double jitter=(p.spread+p.blur*.3)*v.random()*(hi-lo);
            target->pos=loop.wrap(v.scan+jitter);
            // Preserve RNG progression even when pitch jitter is zero.
            const float pitchRandom=v.random();
            const double pitchFactor=p.pitchJitter==0.f?1.:std::exp2(pitchRandom*p.pitchJitter/1200.);
            target->step=(plan?plan->pitchScale:noteRatio*s->rate/sr)*pitchFactor*(p.reverse?-1.:1.);
            target->length=plan?plan->length:std::max(2,int(sr*std::clamp(double(p.size),5.,500.)*.001));
            target->age=0;v.activeMask|=std::uint32_t(1)<<slot;
        }
        v.countdown=std::max(1.,(plan?plan->interval:sr/rate)*(1.+p.blur*.45*v.random()));
    }
    bool stereo=false;if constexpr(requires{ s->stereo();s->right; })stereo=right&&s->stereo();
    const auto last=loop.last;
    float out=0,outR=0;
    // Visit only active slots, in the same ascending order as the reference sum.
    for(std::uint32_t pending=v.activeMask;pending;pending&=pending-1){
        const unsigned slot=std::countr_zero(pending);auto& g=v.grains[slot];
        g.pos=loop.wrap(g.pos);size_t i=std::min(size_t(g.pos),last);
        const size_t j=loop.next(i);
        const float fraction=float(g.pos-double(i));float x=std::lerp(s->mono[i],s->mono[j],fraction);
        const float window=p.experimentalWindow?fastGrainWindow(p.window,float(g.age)/float(g.length-1)):exactGrainWindow(p.window,g.age,g.length);out+=x*window;if constexpr(requires{ s->stereo();s->right; }){if(stereo)outR+=std::lerp(s->right[i],s->right[j],fraction)*window;}++g.age;g.pos+=g.step;if(g.age>=g.length)v.activeMask&=~(std::uint32_t(1)<<slot);
    }
    double overlap=rate*double(p.size)*.001;
    float normal=float(plan?plan->normal:std::max(1.,overlap*.55));const float left=out/normal;if(right)*right=stereo?outR/normal:left;return left;
}
template<class Analog>
inline float referenceConsolidatedCore41QA(HybridCore& v,const OscParams& o,const SampleData* sample,double noteDelta,double sr,Analog analog,double bpm=120.,float* right=nullptr) noexcept {
    if(right)*right=0;
    if(o.level<=0)return 0;
    int un=std::clamp(o.unison,1,maxUnison);
    const double base=cachedBase(v,o,noteDelta);
    const bool usesSource=o.mode==OscMode::sample||o.mode==OscMode::granular;if(usesSource)v.beginSource(sample,o.mode,sr);else{v.sourceInitialized=false;v.fadeRemaining=0;v.dualSource=false;v.previousSource=nullptr;}
    if(canGroupTable(o)){float x=renderGroupedTable(v,o,base,noteDelta);if(right)*right=x;return x;}
    if(o.mode==OscMode::granular){
        float y=0,oldL=0,oldR=0;float x=renderGrains(v.grain,o.grain,sample,base*sr/261.625565,sr,bpm,&y);if(v.dualSource)oldL=renderGrains(v.previousGrain,o.grain,v.previousSource,base*sr/261.625565,sr,bpm,&oldR);
        if(o.ring){float m=float(std::sin(2*hpi*v.mod[0]));x*=m;y*=m;oldL*=m;oldR*=m;v.mod[0]=wrap(v.mod[0]+std::min(.45,base*double(o.ratio)));}
        if(o.drive>0){float d=1+12*o.drive;const float norm=v.driveNormalization(o.drive);const bool same=x==y;x=std::tanh(d*x)/norm;y=same?x:std::tanh(d*y)/norm;if(v.dualSource){const bool sameOld=oldL==oldR;oldL=std::tanh(d*oldL)/norm;oldR=sameOld?oldL:std::tanh(d*oldR)/norm;}}
        float outR=0;float outL=v.finishSource(x*o.level,y*o.level,&outR,oldL*o.level,oldR*o.level);if(right)*right=outR;return outL;
    }
    v.syncPhase+=noteDelta;
    bool reset=v.syncPhase>=1.;if(reset)v.syncPhase-=1.;
    float sum=0,sumR=0,oldSum=0,oldSumR=0;
    // Only the sample branch has independent stereo lanes here; granular has its own path.
    const bool independentStereo=o.mode==OscMode::sample;
    const float drive=1.f+o.drive*12.f;const float driveNorm=v.driveNormalization(o.drive);
    const bool needsModulator=o.ring||((o.mode==OscMode::fm||o.mode==OscMode::am)&&o.depth!=0.f);
    const bool staticPitch=(o.mode==OscMode::fm||o.mode==OscMode::am)&&o.drift==0.f&&un>1&&o.detune!=0.f;
    if(staticPitch)prepareStaticPitch(v,o,base,un);
    for(int u=0;u<un;++u){
        double spread=un==1?0.:2.*u/(un-1)-1.;
        double drift=0;
        if(o.drift>0){
            drift=std::sin(2*hpi*v.driftPhase[u])*o.drift;
            v.driftPhase[u]=wrap(v.driftPhase[u]+(.25+.037*u)/sr);
        }
        const double cents=spread*o.detune+drift;
        const double dt=staticPitch?v.cachedDelta[u]:std::clamp(cents==0.?base:base*std::exp2(cents/1200.),0.,.45);
        if(o.sync&&reset)v.phase[u]=0;
        float m=needsModulator?float(std::sin(2*hpi*v.mod[u])):0.f,x=0,y=0;
        switch(o.mode){
            case OscMode::wavetable:x=readTable(o,v.phase[u],dt);break;
            case OscMode::fm:x=float(std::sin(2*hpi*v.phase[u]+double(o.depth)*6.*m));break;
            case OscMode::am:x=analog(o.wave,v.phase[u],dt)*(1.f-o.depth*.5f+o.depth*.5f*m);break;
            case OscMode::sample:
                sampleReadStereo(sample,v.samplePos[u],x,y);
                if(sample)v.samplePos[u]+=dt*sr/261.625565*sample->rate/sr;
                break;
            default:x=analog(o.wave,v.phase[u],dt);break;
        }
        float oldL=0,oldR=0;if(o.mode==OscMode::sample&&v.dualSource){sampleReadStereo(v.previousSource,v.previousPos[u],oldL,oldR);v.previousPos[u]+=dt*v.previousSource->rate/261.625565;}
        if(o.ring){x*=m;if(independentStereo)y*=m;if(v.dualSource){oldL*=m;oldR*=m;}}
        if(o.drive>0){const bool same=independentStereo&&x==y;x=std::tanh(drive*x)/driveNorm;if(independentStereo)y=same?x:std::tanh(drive*y)/driveNorm;if(v.dualSource){const bool oldSame=oldL==oldR;oldL=std::tanh(drive*oldL)/driveNorm;oldR=oldSame?oldL:std::tanh(drive*oldR)/driveNorm;}}
        v.phase[u]=wrap(v.phase[u]+dt);
        v.mod[u]=wrap(v.mod[u]+std::min(.45,dt*double(o.ratio)));
        sum+=x;if(independentStereo)sumR+=y;if(v.dualSource){oldSum+=oldL;oldSumR+=oldR;}
    }
    float l=sum*o.level/float(un),r=independentStereo?sumR*o.level/float(un):l;if(usesSource){float outR=0;l=v.finishSource(l,r,&outR,oldSum*o.level/float(un),oldSumR*o.level/float(un));r=outR;}if(right)*right=r;return l;
}
template<class Analog>
inline float referenceConsolidated41QA(HybridVoice& v,const OscParams& o,const SampleData* sample,double noteDelta,double sr,Analog analog,double bpm=120.,float* right=nullptr) noexcept {
    if(o.level<=0){if(right)*right=0;return 0;}
    // No outgoing mode or blend work on a stable mode; still publish its last state.
    if(v.modeStable(o.mode)){
        float r=0;const float l=referenceConsolidatedCore41QA(v,o,sample,noteDelta,sr,analog,bpm,&r);
        v.observeMode(o,sample,l,r);if(right)*right=r;return l;
    }
    v.beginMode(o,sample,sr);
    float r=0,oldL=0,oldR=0;
    float l=referenceConsolidatedCore41QA(v,o,sample,noteDelta,sr,analog,bpm,&r);
    if(v.modeDual){if(v.modeRemaining>1)oldL=referenceConsolidatedCore41QA(v.outgoing,v.outgoingParams,v.outgoingSample,noteDelta,sr,analog,bpm,&oldR);}
    return v.finishMode(l,r,oldL,oldR,right);
}
}
namespace cosmos {
inline void referenceStereo42QA(const SampleData* s,double pos,float& l,float& r)noexcept{
    l=r=0.f;
    if(!s||s->mono.empty()||pos<0||pos>=double(s->mono.size()))return;
    const auto i=std::size_t(pos),j=std::min(i+1,s->mono.size()-1);
    const float frac=float(pos-double(i));
    l=std::lerp(s->mono[i],s->mono[j],frac);
    r=s->stereo()?std::lerp(s->right[i],s->right[j],frac):l;
}
template<class Analog>
inline float referenceBlockDCoreQA(HybridCore& v,const OscParams& o,const SampleData* sample,double noteDelta,double sr,Analog analog,double bpm=120.,float* right=nullptr) noexcept {
    if(right)*right=0;
    if(o.level<=0)return 0;
    int un=std::clamp(o.unison,1,maxUnison);
    const double base=cachedBase(v,o,noteDelta);
    const bool usesSource=o.mode==OscMode::sample||o.mode==OscMode::granular;if(usesSource)v.beginSource(sample,o.mode,sr);else{v.sourceInitialized=false;v.fadeRemaining=0;v.dualSource=false;v.previousSource=nullptr;}
    if(canGroupTable(o)){float x=renderGroupedTable(v,o,base,noteDelta);if(right)*right=x;return x;}
    if(o.mode==OscMode::granular){
        const double grainRatio=base*sr/261.625565;
        float y=0,oldL=0,oldR=0;float x=renderGrains(v.grain,o.grain,sample,grainRatio,sr,bpm,&y);if(v.dualSource)oldL=renderGrains(v.previousGrain,o.grain,v.previousSource,grainRatio,sr,bpm,&oldR);
        if(o.ring){float m=float(std::sin(2*hpi*v.mod[0]));x*=m;y*=m;oldL*=m;oldR*=m;v.mod[0]=wrap(v.mod[0]+std::min(.45,base*double(o.ratio)));}
        if(o.drive>0){float d=1+12*o.drive;const float norm=v.driveNormalization(o.drive);const bool same=x==y;x=std::tanh(d*x)/norm;y=same?x:std::tanh(d*y)/norm;if(v.dualSource){const bool sameOld=oldL==oldR;oldL=std::tanh(d*oldL)/norm;oldR=sameOld?oldL:std::tanh(d*oldR)/norm;}}
        float outR=0;float outL=v.finishSource(x*o.level,y*o.level,&outR,oldL*o.level,oldR*o.level);if(right)*right=outR;return outL;
    }
    v.syncPhase+=noteDelta;
    bool reset=v.syncPhase>=1.;if(reset)v.syncPhase-=1.;
    float sum=0,sumR=0,oldSum=0,oldSumR=0;
    // Only the sample branch has independent stereo lanes here; granular has its own path.
    const bool independentStereo=o.mode==OscMode::sample;
    const float drive=1.f+o.drive*12.f;const float driveNorm=v.driveNormalization(o.drive);
    const bool needsModulator=o.ring||((o.mode==OscMode::fm||o.mode==OscMode::am)&&o.depth!=0.f);
    const bool staticPitch=(o.mode==OscMode::fm||o.mode==OscMode::am)&&o.drift==0.f&&un>1&&o.detune!=0.f;
    if(staticPitch){prepareStaticPitch(v,o,base,un);prepareStaticModulation(v,o,un);}
    const double fmDepth=double(o.depth)*6.;
    const float amHalfDepth=o.depth*.5f;
    const float amBase=1.f-amHalfDepth;
    for(int u=0;u<un;++u){
        double spread=un==1?0.:2.*u/(un-1)-1.;
        double drift=0;
        if(o.drift>0){
            drift=std::sin(2*hpi*v.driftPhase[u])*o.drift;
            v.driftPhase[u]=wrap(v.driftPhase[u]+(.25+.037*u)/sr);
        }
        const double cents=spread*o.detune+drift;
        const double dt=staticPitch?v.cachedDelta[u]:std::clamp(cents==0.?base:base*std::exp2(cents/1200.),0.,.45);
        if(o.sync&&reset)v.phase[u]=0;
        float m=needsModulator?float(std::sin(2*hpi*v.mod[u])):0.f,x=0,y=0;
        switch(o.mode){
            case OscMode::wavetable:x=readTable(o,v.phase[u],dt);break;
            case OscMode::fm:x=float(std::sin(2*hpi*v.phase[u]+fmDepth*m));break;
            case OscMode::am:x=analog(o.wave,v.phase[u],dt)*(amBase+amHalfDepth*m);break;
            case OscMode::sample:
                referenceStereo42QA(sample,v.samplePos[u],x,y);
                if(sample)v.samplePos[u]+=dt*sr/261.625565*sample->rate/sr;
                break;
            default:x=analog(o.wave,v.phase[u],dt);break;
        }
        float oldL=0,oldR=0;if(o.mode==OscMode::sample&&v.dualSource){referenceStereo42QA(v.previousSource,v.previousPos[u],oldL,oldR);v.previousPos[u]+=dt*v.previousSource->rate/261.625565;}
        if(o.ring){x*=m;if(independentStereo)y*=m;if(v.dualSource){oldL*=m;oldR*=m;}}
        if(o.drive>0){const bool same=independentStereo&&x==y;x=std::tanh(drive*x)/driveNorm;if(independentStereo)y=same?x:std::tanh(drive*y)/driveNorm;if(v.dualSource){const bool oldSame=oldL==oldR;oldL=std::tanh(drive*oldL)/driveNorm;oldR=oldSame?oldL:std::tanh(drive*oldR)/driveNorm;}}
        v.phase[u]=wrap(v.phase[u]+dt);
        v.mod[u]=wrap(v.mod[u]+(staticPitch?v.cachedModDelta[u]:std::min(.45,dt*double(o.ratio))));
        sum+=x;if(independentStereo)sumR+=y;if(v.dualSource){oldSum+=oldL;oldSumR+=oldR;}
    }
    float l=sum*o.level/float(un),r=independentStereo?sumR*o.level/float(un):l;if(usesSource){float outR=0;l=v.finishSource(l,r,&outR,oldSum*o.level/float(un),oldSumR*o.level/float(un));r=outR;}if(right)*right=r;return l;
}
template<class Analog>
inline float referenceBlockDQA(HybridVoice& v,const OscParams& o,const SampleData* sample,double noteDelta,double sr,Analog analog,double bpm=120.,float* right=nullptr) noexcept {
    if(o.level<=0){if(right)*right=0;return 0;}
    // No outgoing mode or blend work on a stable mode; still publish its last state.
    if(v.modeStable(o.mode)){
        float r=0;const float l=referenceBlockDCoreQA(v,o,sample,noteDelta,sr,analog,bpm,&r);
        v.observeMode(o,sample,l,r);if(right)*right=r;return l;
    }
    v.beginMode(o,sample,sr);
    float r=0,oldL=0,oldR=0;
    float l=referenceBlockDCoreQA(v,o,sample,noteDelta,sr,analog,bpm,&r);
    if(v.modeDual){if(v.modeRemaining>1)oldL=referenceBlockDCoreQA(v.outgoing,v.outgoingParams,v.outgoingSample,noteDelta,sr,analog,bpm,&oldR);}
    return v.finishMode(l,r,oldL,oldR,right);
}
}
namespace cosmos {
template<class Sample>
float referenceBlockEQA(GrainVoice& v,const GrainParams& p,const Sample* s,double noteRatio,double sr,double bpm,float* right=nullptr) noexcept {
    if(right)*right=0;if(!s||s->mono.size()<2)return 0;
    const GrainPlan* plan=p.experimentalPrepared?&prepareGrainPlan(v,p,*s,noteRatio,sr,bpm):nullptr;
    double end=double(s->mono.size()),lo=plan?plan->lo:std::clamp(double(p.loopStart),0.,.999)*end;
    double hi=plan?plan->hi:std::clamp(double(p.loopEnd),0.,1.)*end;
    lo=std::min(lo,end-1.);hi=std::clamp(hi,lo+1.,end);
    const GrainLoopRead loop(lo,hi,s->mono.size()-1);
    if(v.priorPosition!=p.position){v.scan=lo+(hi-lo)*p.position;v.priorPosition=p.position;}
    double speed=std::max(.125,double(p.stretch));
    if(!p.freeze)v.scan=loop.wrap(v.scan+(plan?plan->scanStep:(p.reverse?-1.:1.)*s->rate/sr/speed));
    double rate=plan?plan->rate:std::clamp(double(p.density),1.,80.);
    if(!plan&&p.sync)rate*=std::clamp(bpm,20.,300.)/60.;
    if(--v.countdown<=0){
        const std::uint32_t freeMask=GrainVoice::allGrains&~v.activeMask;
        if(freeMask){
            const unsigned slot=std::countr_zero(freeMask);
            auto* target=&v.grains[slot];
            double jitter=(p.spread+p.blur*.3)*v.random()*(hi-lo);
            target->pos=loop.wrap(v.scan+jitter);
            // Preserve RNG progression even when pitch jitter is zero.
            const float pitchRandom=v.random();
            const double pitchFactor=p.pitchJitter==0.f?1.:std::exp2(pitchRandom*p.pitchJitter/1200.);
            target->step=(plan?plan->pitchScale:noteRatio*s->rate/sr)*pitchFactor*(p.reverse?-1.:1.);
            target->length=plan?plan->length:std::max(2,int(sr*std::clamp(double(p.size),5.,500.)*.001));
            target->age=0;v.activeMask|=std::uint32_t(1)<<slot;
        }
        v.countdown=std::max(1.,(plan?plan->interval:sr/rate)*(1.+p.blur*.45*v.random()));
    }
    bool stereo=false;if constexpr(requires{ s->stereo();s->right; })stereo=right&&s->stereo();
    const auto last=loop.last;
    const auto* mono=s->mono.data();
    const float* stereoData=nullptr;
    if constexpr(requires{ s->stereo();s->right; }){if(stereo)stereoData=s->right.data();}
    float out=0,outR=0;
    // Visit only active slots, in the same ascending order as the reference sum.
    for(std::uint32_t pending=v.activeMask;pending;pending&=pending-1){
        const unsigned slot=std::countr_zero(pending);auto& g=v.grains[slot];
        g.pos=loop.wrap(g.pos);size_t i=std::min(size_t(g.pos),last);
        const size_t j=loop.next(i);
        const float fraction=float(g.pos-double(i));float x=std::lerp(mono[i],mono[j],fraction);
        const float window=p.experimentalWindow?fastGrainWindow(p.window,float(g.age)/float(g.length-1)):exactGrainWindow(p.window,g.age,g.length);out+=x*window;if(stereoData)outR+=std::lerp(stereoData[i],stereoData[j],fraction)*window;++g.age;g.pos+=g.step;if(g.age>=g.length)v.activeMask&=~(std::uint32_t(1)<<slot);
    }
    double overlap=rate*double(p.size)*.001;
    float normal=float(plan?plan->normal:std::max(1.,overlap*.55));const float left=out/normal;if(right)*right=stereo?outR/normal:left;return left;
}
}
static void checkRealtimeClock(){
  using Pacer=cosmos::qa::RealtimeClock;
  using Clock=Pacer::Clock;
  for(int rate:{44100,48000,88200,96000,176400,192000})for(int frames:{32,64,128,256,512,1024}){
    const Pacer timer{rate,frames,Clock::time_point{}};
    const int expected=rate*100/frames;
    for(int slot=0;slot<expected;++slot){
      auto offset=std::chrono::duration<double>(double(slot)*frames/rate);
      check(timer.at(slot)==timer.start+std::chrono::duration_cast<Clock::duration>(offset),
            "AH12 absolute deadline drift");
      auto wake=timer.at(slot+1)+std::chrono::microseconds((slot%511)*71);
      auto elapsed=std::chrono::duration<double>(wake-timer.start).count();
      const int next=std::min(expected,std::max(slot+1,int(elapsed*rate/frames)));
      check(timer.nextSlot(slot,expected,wake)==next,"AH12 lost skipped slot");
    }
    check(timer.nextSlot(0,expected,timer.at(expected+1))==expected,"AH12 end cap");
  }
}
static void checkAnalogBlocks(){
  using namespace cosmos;
  Engine reference(false),fast(false);
  SampleData sample;
  for(int i=0;i<8192;++i){
    sample.mono.push_back(float(std::sin(i*.07)));
    sample.right.push_back(float(std::cos(i*.11)));
  }
  for(int rate:{44100,48000,176400,192000})for(bool prepared:{false,true}){
    reference.prepareDry(rate);fast.prepareDry(rate);
    Patch p;
    p.experimentalEnv=p.experimentalAnalog=prepared;
    p.experimentalGrouped=p.experimentalTiled=true;
    for(int k=0;k<layers;++k){
      auto& l=p.layer[k];l.wave=k;l.tune=k*3.1f;l.pan=-.6f+.4f*k;
      l.gain=.15f+.05f*k;l.cutoff=1600.f+900.f*k;l.filterTrim=.8f+.1f*k;
      l.attack=.0005f;l.release=.0004f*(k+1);l.sample=&sample;
      l.osc[0].level=k==0?1.f:.4f;l.osc[0].tune=k==2?.31f:0.f;
      l.osc[0].ratio=1.3f+k;l.osc[0].detune=13.f;
    }
    auto compare=[&](int n){
      std::array<float,1025> l{},r{},fl{},fr{};
      l[0]=fl[0]=.125f;r[0]=fr[0]=-.25f;
      p.experimentalMatrixFast=false;reference.renderSynth(l.data(),r.data(),n,p);
      p.experimentalMatrixFast=true;fast.renderSynth(fl.data(),fr.data(),n,p);
      check(l==fl&&r==fr,"analog block stereo mismatch");
      check(reference.lfoPhases()==fast.lfoPhases()&&reference.matrixValues()==fast.matrixValues(),
            "analog block stale modulation");
      check(reference.referencesSample(&sample)==fast.referencesSample(&sample),"analog sample history");
      for(int j=0;j<voices;++j)check(reference.voiceActive(j)==fast.voiceActive(j),"analog release length");
    };
    for(auto* e:{&reference,&fast}){e->noteOn(0,59,.73f);e->noteOn(2,81,.56f);}
    for(int n:{1,31,32,63,64,127,256,1025})compare(n);
    auto& a=p.layer[0].osc[0];
    a.level=.4f;p.layer[1].enabled=false;
    reference.pitch(0,9876);fast.pitch(0,9876);compare(127);
    a.sync=true;a.ring=true;compare(1025);
    a.sync=a.ring=false;p.layer[1].enabled=true;compare(33);
    for(auto mode:{OscMode::fm,OscMode::sample,OscMode::wavetable,OscMode::analog}){
      a.mode=mode;a.depth=.7f;compare(19);compare(1025);
    }
    compare(255); // independent filter histories after the stereo source
    p.layer[1].osc[2].level=.2f;compare(65);p.layer[1].osc[2].level=0;
    p.layer[2].filterDepth=2.f;compare(129);p.layer[2].filterDepth=0;
    p.lfo[0].destination=5;p.lfo[0].depth=.3f;compare(17);p.lfo[0].depth=0;
    p.modEnv[0].destination=4;p.modEnv[0].depth=.4f;compare(64);p.modEnv[0].depth=0;
    p.matrix[0]={true,21,13,0,0,.7f};compare(32);p.matrix[0].enabled=false;compare(37);
    p.lfo[0].depth=.2f;compare(48);p.lfo[0].depth=0;
    p.nexus.enabled=true;p.nexus.smooth=0;compare(32);p.nexus.enabled=false;compare(1);
    for(auto* e:{&reference,&fast})e->noteOff(0,59);
    compare(13);compare(511);
    for(auto* e:{&reference,&fast})e->noteOff(2,81);
    compare(1025);check(!fast.voiceActive(0)&&!fast.voiceActive(1),"analog voices still active");

    // Same note ages, but only one engine used the secondary oscillators before all-sound-off.
    for(auto* e:{&reference,&fast}){e->reset();e->noteOn(0,60,.8f);}
    auto& aux=p.layer[1].osc[2];aux.mode=OscMode::sample;aux.level=.6f;
    std::array<float,128> l{},r{};
    fast.renderSynth(l.data(),r.data(),128,p);
    check(fast.referencesSample(&sample),"sample prior to retrigger");
    aux.mode=OscMode::granular;fast.renderSynth(l.data(),r.data(),128,p);
    for(auto* e:{&reference,&fast}){e->allOff(0,true);e->noteOn(0,67,.7f);}
    check(!fast.referencesSample(&sample),"retired sample survived retrigger");
    aux.level=0;compare(257);aux.level=.6f;compare(1025);
    aux.mode=OscMode::wavetable;compare(1025);compare(37);
  }
}
int main(){
 checkRealtimeClock();
 checkAnalogBlocks();
 {
   using Clock=std::chrono::steady_clock;
   auto analog=[](int,double phase,double){return float(std::sin(2*cosmos::hpi*phase));};
   std::ofstream out("cosmos-fmam-single-ab.csv");check(bool(out),"direct single FM AM AB open");out<<"sample_rate,mode,unison,detune,trial,direct_single,ms\n";
   int cases=0;
   for(double sr:{48000.,192000.})for(auto mode:{cosmos::OscMode::fm,cosmos::OscMode::am})for(int un:{1})for(float detune:{0.f,13.f}){
     cosmos::OscParams o;o.mode=mode;o.level=.73f;o.unison=un;o.detune=detune;o.depth=.6f;o.ratio=2.f;
     for(int trial=0;trial<8;++trial){double sum[2]{};cosmos::HybridCore v[2];
       for(int turn=0;turn<2;++turn){int which=(trial+turn)%2;
         auto run=[&](auto specialized){for(int i=0;i<65536;++i){float rr=0;float l=cosmos::renderHybridCore<decltype(analog),false,1,false,decltype(specialized)::value>(v[which],o,nullptr,261.625565/sr,sr,analog,120.,&rr);sum[which]+=double(l)*l+double(rr)*rr;}};
         const auto begin=Clock::now();if(which)run(std::true_type{});else run(std::false_type{});const double ms=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();check(std::isfinite(ms)&&ms>0,"direct single FM AM finite timing");out<<sr<<","<<int(mode)<<","<<un<<","<<detune<<","<<trial<<","<<which<<","<<ms<<"\n";
       }
       check(sum[0]==sum[1]&&sum[0]>0&&v[0].phase==v[1].phase&&v[0].mod==v[1].mod&&v[0].syncPhase==v[1].syncPhase,"direct single FM AM checksum and state");
     }++cases;
   }check(cases==8,"direct single FM AM configurations");out.flush();check(bool(out),"direct single FM AM report written");
 }
 {
   using Clock=std::chrono::steady_clock;
   auto analog=[](int,double phase,double){return float(std::sin(2*cosmos::hpi*phase));};
   std::ofstream out("cosmos-fmam-lanes-ab.csv");check(bool(out),"split lanes FM AM AB open");out<<"sample_rate,mode,unison,detune,trial,split_lanes,ms\n";
   int cases=0;
   for(double sr:{48000.,192000.})for(auto mode:{cosmos::OscMode::fm,cosmos::OscMode::am})for(int un:{1,4,16})for(float detune:{0.f,13.f}){
     cosmos::OscParams o;o.mode=mode;o.level=.73f;o.unison=un;o.detune=detune;o.depth=.6f;o.ratio=2.f;
     for(int trial=0;trial<8;++trial){double sum[2]{};cosmos::HybridCore v[2];
       for(int turn=0;turn<2;++turn){int which=(trial+turn)%2;
         auto run=[&](auto specialized){for(int i=0;i<65536;++i){float rr=0;float l=cosmos::renderHybridCore<decltype(analog),true,1,decltype(specialized)::value>(v[which],o,nullptr,261.625565/sr,sr,analog,120.,&rr);sum[which]+=double(l)*l+double(rr)*rr;}};
         const auto begin=Clock::now();if(which)run(std::true_type{});else run(std::false_type{});const double ms=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();check(std::isfinite(ms)&&ms>0,"split lanes FM AM finite timing");out<<sr<<","<<int(mode)<<","<<un<<","<<detune<<","<<trial<<","<<which<<","<<ms<<"\n";
       }
       check(sum[0]==sum[1]&&sum[0]>0&&v[0].phase==v[1].phase&&v[0].mod==v[1].mod&&v[0].syncPhase==v[1].syncPhase,"split lanes FM AM checksum and state");
     }++cases;
   }check(cases==24,"split lanes FM AM configurations");out.flush();check(bool(out),"split lanes FM AM report written");
 }
 {
   using Clock=std::chrono::steady_clock;
   std::ofstream out("cosmos-phase-wrap-ab.csv");check(bool(out),"phase wrap AB open");out<<"workload,trial,renderer,ms\n";
   std::array<double,8192> input{};
   for(int workload=0;workload<3;++workload){
     for(int i=0;i<int(input.size());++i){double x=double((i*7919)%8192)/8192.;input[i]=workload==0?x:(workload==1?x+.45:x*16.-8.);}
     for(int trial=0;trial<8;++trial){double sum[2]{};for(int turn=0;turn<2;++turn){const int which=(trial+turn)%2;
       const auto run=[&](auto optimized){for(int pass=0;pass<128;++pass)for(double x:input){if constexpr(decltype(optimized)::value)sum[which]+=cosmos::wrap(x);else sum[which]+=x-std::floor(x);}};
       const auto begin=Clock::now();if(which)run(std::true_type{});else run(std::false_type{});const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();check(std::isfinite(ms)&&ms>0,"phase wrap finite AB time");out<<workload<<","<<trial<<","<<which<<","<<ms<<"\n";
     }check(sum[0]==sum[1]&&sum[0]>0,"phase wrap AB checksum");}
   }out.flush();check(bool(out),"phase wrap AB report written");
 }
 {
   using Clock=std::chrono::steady_clock;
   auto analog=[](int,double phase,double){return float(std::sin(2*cosmos::hpi*phase));};
   std::ofstream out("cosmos-fmam-incremental-ab.csv");check(bool(out),"incremental FM AM AB open");out<<"sample_rate,mode,unison,detune,trial,specialized,ms\n";
   int cases=0;
   for(double sr:{48000.,192000.})for(auto mode:{cosmos::OscMode::fm,cosmos::OscMode::am})for(int un:{1,4,16})for(float detune:{0.f,13.f}){
     cosmos::OscParams o;o.mode=mode;o.level=.73f;o.unison=un;o.detune=detune;o.depth=.6f;o.ratio=2.f;
     for(int trial=0;trial<8;++trial){double sum[2]{};cosmos::HybridCore v[2];
       for(int turn=0;turn<2;++turn){int which=(trial+turn)%2;
         auto run=[&](auto specialized){for(int i=0;i<65536;++i){float rr=0;float l=cosmos::renderHybridCore<decltype(analog),decltype(specialized)::value>(v[which],o,nullptr,261.625565/sr,sr,analog,120.,&rr);sum[which]+=double(l)*l+double(rr)*rr;}};
         const auto begin=Clock::now();if(which)run(std::true_type{});else run(std::false_type{});const double ms=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();check(std::isfinite(ms)&&ms>0,"incremental FM AM finite timing");out<<sr<<","<<int(mode)<<","<<un<<","<<detune<<","<<trial<<","<<which<<","<<ms<<"\n";
       }
       check(sum[0]==sum[1]&&sum[0]>0&&v[0].phase==v[1].phase&&v[0].mod==v[1].mod&&v[0].syncPhase==v[1].syncPhase,"incremental FM AM checksum and state");
     }++cases;
   }check(cases==24,"incremental FM AM configurations");out.flush();check(bool(out),"incremental FM AM report written");
 }
 {
   int checks=0;
   for(int i=-524288;i<=524288;++i){const double x=double(i)/65536.;check(cosmos::wrap(x)==x-std::floor(x),"phase wrap exact reference");++checks;}
   for(double x:{-0.,0.,std::nextafter(1.,0.),1.,std::nextafter(1.,2.),std::nextafter(2.,1.),2.,1.e20,-1.e20})check(cosmos::wrap(x)==x-std::floor(x)&&std::signbit(cosmos::wrap(x))==std::signbit(x-std::floor(x)),"phase wrap boundary sign");
   check(checks==1048577,"phase wrap coverage");
 }
 {
   using Clock=std::chrono::steady_clock;
   auto analog=[](int,double phase,double){return float(std::sin(2*cosmos::hpi*phase));};
   std::ofstream out("cosmos-fmam-static-ab.csv");check(bool(out),"FM AM AB open");out<<"sample_rate,mode,unison,detune,trial,renderer,ms\n";
   int cases=0;
   for(double sr:{48000.,192000.})for(auto mode:{cosmos::OscMode::fm,cosmos::OscMode::am})for(int un:{1,4,16})for(float detune:{0.f,13.f}){
     double sum[2]{};cosmos::OscParams o;o.mode=mode;o.level=.73f;o.unison=un;o.detune=detune;o.depth=.6f;o.ratio=2.f;
     for(int trial=0;trial<4;++trial)for(int turn=0;turn<2;++turn){int which=(trial+turn)%2;cosmos::HybridVoice v;const auto begin=Clock::now();for(int i=0;i<16384;++i){float r=0;float l=which?cosmos::renderHybrid(v,o,nullptr,261.625565/sr,sr,analog,120.,&r):cosmos::referenceHybrid31QA(v,o,nullptr,261.625565/sr,sr,analog,120.,&r);sum[which]+=double(l)*l+double(r)*r;}const double ms=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();check(std::isfinite(ms)&&ms>0,"FM AM AB finite timing");out<<sr<<","<<int(mode)<<","<<un<<","<<detune<<","<<trial<<","<<which<<","<<ms<<"\n";}
     check(sum[0]==sum[1]&&sum[0]>0,"FM AM AB exact checksum");++cases;
   }check(cases==24,"FM AM AB configurations");out.flush();check(bool(out),"FM AM AB report written");
 }
 {
   int cases=0;
   auto analog=[](int,double phase,double){return float(std::sin(2*cosmos::hpi*phase));};
   for(double sr:{44100.,48000.,88200.,96000.,176400.,192000.})for(auto mode:{cosmos::OscMode::fm,cosmos::OscMode::am})for(int un:{1,4,16})for(bool ring:{false,true}){
     cosmos::HybridVoice a,b;cosmos::OscParams o;o.mode=mode;o.level=.73f;o.unison=un;o.ring=ring;
     for(int i=0;i<8192;++i){o.depth=(i/97)%2?.6f:0.f;o.detune=(i/113)%2?13.f:0.f;o.ratio=(i/151)%2?2.f:.5f;o.sync=(i/521)%2!=0;o.drive=(i/193)%2?.3f:0.f;o.drift=(i/257)%2?0.f:3.f;
       float ar=0,br=0;const float al=cosmos::renderHybrid(a,o,nullptr,261.625565/sr,sr,analog,120.,&ar);const float bl=cosmos::referenceHybrid31QA(b,o,nullptr,261.625565/sr,sr,analog,120.,&br);check(al==bl&&ar==br&&a.phase==b.phase&&a.mod==b.mod&&a.driftPhase==b.driftPhase&&a.syncPhase==b.syncPhase,"FM AM specialization exact");
     }++cases;
   }check(cases==72,"FM AM specialization coverage");
 }
 {
   int cases=0;
   for(double sr:{44100.,48000.,88200.,96000.,176400.,192000.})for(bool freeze:{false,true})for(bool prepared:{false,true}){
     cosmos::SampleData s;s.rate=48000;s.mono.resize(127,.5f);s.right.resize(127,-.25f);
     cosmos::GrainVoice a,b;a.seed(123456);b.seed(123456);cosmos::GrainParams p;p.density=1;p.size=5;p.freeze=freeze;p.experimentalPrepared=prepared;
     int silent=0;for(int i=0;i<65536;++i){float ar=1,br=1;const float al=cosmos::renderGrains(a,p,&s,1.3,sr,120.,&ar);const float bl=cosmos::referenceBlockEQA(b,p,&s,1.3,sr,120.,&br);check(al==bl&&ar==br&&a.rng==b.rng&&a.scan==b.scan&&a.countdown==b.countdown&&a.activeMask==b.activeMask,"sparse grain exact reference");if(a.activeMask==0&&al==0.f&&ar==0.f)++silent;}check(silent>0,"sparse grain silence coverage");++cases;
   }check(cases==24,"sparse grain scenarios");
 }
 {
   int cases=0;
   for(int size:{2,3,7,127,8192})for(double sr:{44100.,48000.,96000.,192000.})for(bool reverse:{false,true}){
     cosmos::SampleData s;s.rate=48000;s.mono.resize(size);s.right.resize(size);
     for(int i=0;i<size;++i){s.mono[i]=float(std::sin(i*.1));s.right[i]=float(std::cos(i*.1));}
     cosmos::GrainVoice a,b;a.seed(123456);b.seed(123456);cosmos::GrainParams p;p.reverse=reverse;p.size=20;p.density=80;p.sync=true;
     for(int i=0;i<8192;++i){if(i==2048){p.loopStart=.17f;p.loopEnd=.87f;}if(i==4096){p.loopStart=0.f;p.loopEnd=1.f;}if(i==6144)p.reverse=!p.reverse;
       float ar=0,br=0;const float al=cosmos::renderGrains(a,p,&s,1.3,sr,300.,&ar);const float bl=cosmos::referenceBlockEQA(b,p,&s,1.3,sr,300.,&br);
       check(al==bl&&ar==br&&a.scan==b.scan&&a.rng==b.rng&&a.activeMask==b.activeMask,"full-loop exact stereo reference");
     }++cases;
   }check(cases==40,"full-loop scenario coverage");
 }
 {
   int checks=0;
   for(double n:{1.,2.,127.,8192.,16384.})for(int i=-65536;i<=65536;++i){
     const double x=double(i)*.25;
     const double y=x;double expected;
     if(y>=0&&y<n)expected=0.+y;else if(y>=n&&y<2*n)expected=0.+(y-n);else if(y<0&&y>=-n)expected=0.+(y+n);else{double z=std::fmod(y,n);expected=0.+(z<0?z+n:z);}
     check(cosmos::grainWrapSpan(x,0.,n)==expected,"zero-origin loop exact wrap");++checks;
   }
   check(checks==655365,"zero-origin wrap coverage");
 }
 {
   std::ofstream report("cosmos-granular-cache-ab.csv");check(bool(report),"granular cache report open");
   report<<"configuration,frames,reference_ms,optimized_ms\n";
   std::ofstream trials("cosmos-granular-cache-trials.csv");check(bool(trials),"granular trial report open");trials<<"configuration,trial,order,renderer,ms\n";
   cosmos::SampleData s;s.rate=48000;s.mono.resize(8192);s.right.resize(8192);
   for(int i=0;i<8192;++i){s.mono[i]=float(std::sin(i*.027));s.right[i]=float(std::cos(i*.039));}
   auto mono=s;mono.right.clear();
   int cases=0;
   for(double sr:{44100.,48000.,88200.,96000.,176400.,192000.})for(bool prepared:{false,true})for(bool stereo:{false,true})for(int shape=0;shape<3;++shape){
     cosmos::GrainVoice a,b;a.seed(123456);b.seed(123456);
     cosmos::GrainParams p;p.experimentalPrepared=prepared;p.density=80;p.sync=true;p.size=100;
     if(shape==1){p.loopStart=.125f;p.loopEnd=.875f;}if(shape==2){p.loopStart=.113f;p.loopEnd=.873f;}
     for(int i=0;i<16384;++i){
       if(i==2048)p.window=1;if(i==4096)p.window=2;if(i==6144){p.window=0;p.size=20;}
       if(i==8192){p.reverse=true;p.experimentalWindow=true;}if(i==10240){p.experimentalWindow=false;p.size=23;}
       if(i==12288){p.loopStart=.23f;p.loopEnd=.71f;p.freeze=true;}if(i==14336){p.freeze=false;p.position=.7f;p.experimentalPrepared=!p.experimentalPrepared;}
       p.stretch=(i/181)%3==0?.125f:((i/181)%3==1?1.f:3.f);s.rate=mono.rate=(i/701)%2?44100.:48000.;p.density=(i/257)%2?31.f:80.f;p.sync=(i/389)%2==0;const double bpm=(i/577)%2?127.:300.;
       const auto* source=stereo?&s:&mono;float ar=0,br=0;
       const float al=cosmos::renderGrains(a,p,source,1.3,sr,bpm,&ar);
       const float bl=cosmos::referenceBlockEQA(b,p,source,1.3,sr,bpm,&br);
       check(al==bl&&ar==br&&a.activeMask==b.activeMask&&a.rng==b.rng&&a.scan==b.scan&&a.countdown==b.countdown,"block E exact granular cache");
       for(std::size_t k=0;k<a.grains.size();++k)check(a.grains[k].age==b.grains[k].age&&a.grains[k].pos==b.grains[k].pos&&a.grains[k].step==b.grains[k].step&&a.grains[k].length==b.grains[k].length,"block E grain state");
       if(i==8191){auto copy=a;a=copy;}
     }
     ++cases;
   }
   check(cases==72,"block E case count");
   using Clock=std::chrono::steady_clock;
   for(int config=0;config<6;++config){
     double ms[2]{},sum[2]{};
     for(int trial=0;trial<8;++trial)for(int turn=0;turn<2;++turn){
       const int which=(trial+turn)%2;cosmos::GrainVoice v;v.seed(123456);
       cosmos::GrainParams p;p.density=80;p.sync=true;p.size=config>=3?23.f:100.f;
       if(config%3==1){p.loopStart=.125f;p.loopEnd=.875f;}if(config%3==2){p.loopStart=.113f;p.loopEnd=.873f;}
       const auto begin=Clock::now();
       for(int i=0;i<65536;++i){float r=0;const float l=which?cosmos::renderGrains(v,p,&s,1.3,48000.,300.,&r):cosmos::referenceBlockEQA(v,p,&s,1.3,48000.,300.,&r);sum[which]+=double(l)*l+double(r)*r;}
       const double elapsed=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
       check(std::isfinite(elapsed)&&elapsed>0,"positive per-trial elapsed");ms[which]+=elapsed;
       trials<<config<<","<<trial<<","<<turn<<","<<which<<","<<elapsed<<"\n";
     }
     check(sum[0]==sum[1]&&sum[0]>0&&std::isfinite(ms[0])&&std::isfinite(ms[1])&&ms[0]>0&&ms[1]>0,"block F AB checksum and finite timings");
     report<<config<<",524288,"<<ms[0]<<","<<ms[1]<<"\n";
   }
   report.flush();trials.flush();check(bool(report)&&bool(trials),"block H reports written");
 }

 {
   cosmos::SampleData s;s.rate=48000;s.mono.resize(8192);s.right.resize(8192);
   for(int i=0;i<8192;++i){s.mono[i]=float(std::sin(i*.027));s.right[i]=float(std::cos(i*.039));}
   auto mono=s;mono.right.clear();
   auto analog=[](int,double phase,double){return float(std::sin(2*cosmos::hpi*phase));};
   for(const auto* source:{&s,&mono})for(int i=-2;i<32772;++i){
     const double pos=i*.25;float a=0,b=0,c=0,d=0;
     cosmos::sampleReadStereo(source,pos,a,b);cosmos::referenceStereo42QA(source,pos,c,d);
     check(a==c&&b==d,"block D stereo interpolation exact");
   }
   for(double sr:{44100.,48000.,96000.,192000.})for(int un:{1,4,16})for(bool ring:{false,true}){
     cosmos::HybridVoice a,b;cosmos::OscParams o;o.level=.73f;o.unison=un;o.ring=ring;
     for(int i=0;i<16384;++i){
       const int stage=i/1024;o.mode=static_cast<cosmos::OscMode>(stage%6);
       o.detune=float(stage%4)*19.f;o.ratio=1.f+float((i/113)%5)*.25f;o.depth=float((i/97)%8)/7.f;o.drift=stage%5==2?7.f:0.f;
       o.experimentalGrouped=false;o.morph=float(stage%7)/6.f;
       auto* source=(stage%2)?&s:&mono;
       const double note=(261.625565+float(stage%3)*17.f)/sr;
       float ar=0,br=0;const float al=cosmos::renderHybrid(a,o,source,note,sr,analog,120.,&ar);
       const float bl=cosmos::referenceBlockDQA(b,o,source,note,sr,analog,120.,&br);
       check(al==bl&&ar==br&&a.phase==b.phase&&a.mod==b.mod&&a.samplePos==b.samplePos&&a.outgoing.phase==b.outgoing.phase&&a.outgoing.mod==b.outgoing.mod,"block D six mode exact");
     }
   }
 }

 {
   std::ofstream report("cosmos-consolidated-dsp-ab.csv");check(bool(report),"consolidated DSP report open");
   report<<"engine,configuration,samples,reference_ms,optimized_ms\n";
   using Clock=std::chrono::steady_clock;
   auto analog=[](int,double phase,double){return float(std::sin(2*cosmos::hpi*phase));};
   cosmos::SampleData sample;sample.rate=48000;sample.mono.resize(8192);sample.right.resize(8192);
   for(int i=0;i<8192;++i){sample.mono[i]=float(std::sin(i*.027));sample.right[i]=float(std::cos(i*.039));}
   int cases=0;
   for(double sr:{44100.,48000.,96000.,192000.})for(int un:{1,4,16})for(bool ring:{false,true}){
     cosmos::HybridVoice a,b;cosmos::OscParams o;o.level=.73f;o.unison=un;o.ring=ring;
     for(int i=0;i<16384;++i){
       const int stage=i/1024;
       o.mode=stage%3==0?cosmos::OscMode::fm:stage%3==1?cosmos::OscMode::am:cosmos::OscMode::wavetable;
       o.detune=float(stage%4)*19.f;o.ratio=1.f+float((i/113)%5)*.25f;o.depth=float((i/97)%8)/7.f;o.drift=stage%5==2?7.f:0.f;
       o.experimentalGrouped=false;o.morph=float(stage%7)/6.f;
       const double note=(261.625565+float(stage%3)*17.f)/sr;
       float ar=0,br=0;const float al=cosmos::renderHybrid(a,o,nullptr,note,sr,analog,120.,&ar);
       const float bl=cosmos::referenceConsolidated41QA(b,o,nullptr,note,sr,analog,120.,&br);
       check(al==bl&&ar==br&&a.phase==b.phase&&a.mod==b.mod&&a.outgoing.phase==b.outgoing.phase&&a.outgoing.mod==b.outgoing.mod,"consolidated FM AM exact");
     }
     ++cases;
   }
   for(double sr:{44100.,48000.,96000.,192000.})for(int shape=0;shape<3;++shape)for(bool prepared:{false,true}){
     cosmos::GrainVoice a,b;a.seed(123456);b.seed(123456);
     cosmos::GrainParams p;p.density=80.f;p.sync=true;p.size=100.f;p.experimentalPrepared=prepared;
     if(shape==1){p.loopStart=.125f;p.loopEnd=.875f;}if(shape==2){p.loopStart=.113f;p.loopEnd=.873f;}
     for(int i=0;i<32768;++i){
       if(i==8192)p.reverse=true;if(i==16384)p.freeze=true;if(i==24576){p.position=.7f;p.size=20.f;}
       float ar=0,br=0;const float al=cosmos::renderGrains(a,p,&sample,1.3,sr,300.,&ar);
       const float bl=cosmos::referenceConsolidatedGrains41QA(b,p,&sample,1.3,sr,300.,&br);
       check(al==bl&&ar==br&&a.activeMask==b.activeMask&&a.rng==b.rng&&a.scan==b.scan&&a.countdown==b.countdown,"consolidated granular exact");
       for(std::size_t k=0;k<a.grains.size();++k)check(a.grains[k].age==b.grains[k].age&&a.grains[k].pos==b.grains[k].pos&&a.grains[k].step==b.grains[k].step&&a.grains[k].length==b.grains[k].length,"consolidated granular state");
     }
     ++cases;
   }
   check(cases==48,"consolidated DSP scenario count");
   for(int config=0;config<5;++config){
     double ms[2]{},checksum[2]{};
     for(int trial=0;trial<4;++trial)for(int turn=0;turn<2;++turn){
       const int which=(trial+turn)%2;cosmos::HybridVoice v;cosmos::GrainVoice grain;grain.seed(123456);
       cosmos::OscParams o;o.level=.73f;o.unison=16;o.detune=19.f;o.depth=.6f;o.ratio=2.f;o.mode=config==0?cosmos::OscMode::fm:cosmos::OscMode::am;
       cosmos::GrainParams p;p.density=80.f;p.sync=true;
       if(config==3){p.loopStart=.125f;p.loopEnd=.875f;}if(config==4){p.loopStart=.113f;p.loopEnd=.873f;}
       const auto begin=Clock::now();
       for(int i=0;i<65536;++i){
         float r=0,l=0;
         if(config<2)l=which?cosmos::renderHybrid(v,o,nullptr,261.625565/48000.,48000.,analog,120.,&r):cosmos::referenceConsolidated41QA(v,o,nullptr,261.625565/48000.,48000.,analog,120.,&r);
         else l=which?cosmos::renderGrains(grain,p,&sample,1.3,48000.,300.,&r):cosmos::referenceConsolidatedGrains41QA(grain,p,&sample,1.3,48000.,300.,&r);
         checksum[which]+=double(l)*l+double(r)*r;
       }
       ms[which]+=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
     }
     check(checksum[0]==checksum[1]&&checksum[0]>0,"consolidated DSP A/B checksum");
     report<<(config<2?"FM_AM":"GRANULAR")<<","<<config<<",262144,"<<ms[0]<<","<<ms[1]<<"\n";
   }
   report.flush();check(bool(report),"consolidated DSP report written");
 }

 {
   cosmos::SampleData a,b;a.rate=b.rate=48000;
   a.mono.assign(8192,.3f);a.right.assign(8192,-.2f);
   b.mono.assign(8192,-.4f);b.right.assign(8192,.1f);
   auto analog=[](int,double phase,double){return float(std::sin(2*cosmos::hpi*phase));};
   int scenarios=0;
   for(double sr:{44100.,48000.,96000.,192000.}){
     for(auto sourceMode:{cosmos::OscMode::sample,cosmos::OscMode::granular}){
       for(bool interrupt:{false,true}){
         cosmos::HybridVoice v;cosmos::OscParams o;o.level=1;o.mode=sourceMode;
         float r=0;const int fade=std::max(2,int(sr*.005));
         auto tick=[&](const cosmos::SampleData* sample){
           const float l=cosmos::renderHybrid(v,o,sample,261.625565/sr,sr,analog,120.,&r);
           check(std::isfinite(l)&&std::isfinite(r),"sample reference transition finite");
         };
         for(int i=0;i<512;++i)tick(&a);
         check((v.sampleReferenceMask(&a)&5u)==5u,"current sample retained");
         tick(&b);
         check((v.sampleReferenceMask(&a)&2u)!=0&&v.dualSource,"source fade protects previous sample");
         for(int i=1;i<fade;++i)tick(&b);
         check(v.sampleReferenceMask(&a)==0&&v.sampleReferenceMask(&b)!=0,"completed source fade clears previous sample");
         // Start a source fade and move to FM while it is still active.
         tick(&a);
         o.mode=cosmos::OscMode::fm;tick(&b);
         check(v.modeDual&&(v.sampleReferenceMask(&a)&24u)!=0&&(v.sampleReferenceMask(&b)&32u)!=0,"outgoing mode protects both sources");
         if(interrupt){
           o.mode=cosmos::OscMode::am;tick(&b);
           check(!v.modeDual&&v.sampleReferenceMask(&a)==0&&v.sampleReferenceMask(&b)==0,"interrupted mode discards retired history");
         }
         for(int i=1;i<fade;++i)tick(&b);
         check(v.modeRemaining==0&&v.sampleReferenceMask(&a)==0&&v.sampleReferenceMask(&b)==0,"finished mode fade releases all source history");
         v=cosmos::HybridVoice{};
         check(v.sampleReferenceMask(&a)==0&&v.sampleReferenceMask(&b)==0&&v.sampleReferenceMask(nullptr)==0,"reset clears sample references");
         ++scenarios;
       }
     }
   }
   check(scenarios==16,"sample reference transition scenarios");
 }

 {
   auto analog=[](int,double phase,double){return float(std::sin(2*cosmos::hpi*phase));};
   int cases=0;
   for(double sr:{44100.,48000.,96000.,192000.}){
     for(int unison:{1,4,16}){
       for(bool ring:{false,true}){
         cosmos::HybridVoice a,b;cosmos::OscParams o;o.level=.73f;o.unison=unison;o.ring=ring;
         ++cases;
         for(int i=0;i<16384;++i){
           const int stage=i/1024;
           o.mode=stage%3==0?cosmos::OscMode::fm:stage%3==1?cosmos::OscMode::am:cosmos::OscMode::wavetable;
           o.detune=(stage%4)*19.f;o.tune=float(stage%5-2);o.ratio=1.f+float(stage%4)*.5f;
           o.depth=(i/97)%2?.6f:0.f;o.drive=(i/193)%2?.3f:0.f;
           o.drift=stage%5==2?7.f:0.f;o.morph=float(stage%7)/6.f;
           // Grouped mode is separately verified against freshly computed table plans below.
           o.experimentalGrouped=false;
           float ar=0,br=0;
           const double note=(261.625565+float(stage%3)*17.f)/sr;
           const float al=cosmos::renderHybrid(a,o,nullptr,note,sr,analog,120.,&ar);
           const float bl=cosmos::referencePitch36QA(b,o,nullptr,note,sr,analog,120.,&br);
           check(al==bl&&ar==br&&a.phase==b.phase&&a.mod==b.mod&&a.driftPhase==b.driftPhase&&a.modeRemaining==b.modeRemaining,"static pitch exact hybrid reference");
           if(i%1024==0){
             auto copy=a;cosmos::OscParams table=o;table.mode=cosmos::OscMode::wavetable;table.drift=0;
             const double base=cosmos::cachedBase(copy,table,note);
             cosmos::prepareStaticPitch(copy,table,base,unison);
             // Change pitch using scalar cache, then switch to a grouped table without a further pitch change.
             table.detune+=13.f;cosmos::prepareStaticPitch(copy,table,base,unison);
             cosmos::prepareTable(copy,table,base);
             for(int u=0;u<unison;++u){
               const double spread=unison==1?0.:2.*u/(unison-1)-1.;
               const double delta=std::clamp(base*std::exp2(spread*table.detune/1200.),0.,.45);
               const auto plan=cosmos::planTable(table,delta);
               check(copy.cachedDelta[u]==delta&&copy.cachedModDelta[u]==std::min(.45,delta*double(table.ratio))&&copy.cachedRead[u].read(.371)==plan.read(.371),"static pitch grouped plan invalidation");
             }
             check(!copy.tablePlanDirty&&!copy.modPlanDirty,"table cache clean");
           }
         }
       }
     }
   }
   check(cases==24,"static pitch scenario count");
   std::ofstream report("cosmos-static-pitch-ab.csv");check(bool(report),"static pitch report open");
   report<<"mode,unison,samples,reference_ms,optimized_ms,core_bytes\n";
   using Clock=std::chrono::steady_clock;
   for(auto mode:{cosmos::OscMode::fm,cosmos::OscMode::am}){
     for(int unison:{1,4,16}){
       double ms[2]{},checksum[2]{};
       for(int trial=0;trial<4;++trial){
         for(int turn=0;turn<2;++turn){
           const int which=(trial+turn)%2;cosmos::HybridVoice v;cosmos::OscParams o;
           o.mode=mode;o.level=.73f;o.unison=unison;o.detune=19.f;o.depth=.6f;o.ratio=2.f;
           const auto begin=Clock::now();
           for(int i=0;i<65536;++i){
             float r=0;const float l=which?cosmos::renderHybrid(v,o,nullptr,261.625565/48000.,48000.,analog,120.,&r):cosmos::referencePitch36QA(v,o,nullptr,261.625565/48000.,48000.,analog,120.,&r);
             checksum[which]+=double(l)*l+double(r)*r;
           }
           ms[which]+=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
         }
       }
       check(checksum[0]==checksum[1]&&checksum[0]>0,"static pitch A/B checksum");
       report<<int(mode)<<","<<unison<<",262144,"<<ms[0]<<","<<ms[1]<<","<<sizeof(cosmos::HybridCore)<<"\n";
     }
   }
   report.flush();check(bool(report),"static pitch report written");
 }

 {
   std::ofstream report("cosmos-grain-interpolation-ab.csv");
   check(bool(report),"interpolation A/B report open");
   report<<"sample_rate,loop_case,blocks,reference_ms,optimized_ms,checksum\n";
   cosmos::SampleData s;s.rate=48000;s.mono.resize(8192);s.right.resize(8192);
   for(int i=0;i<8192;++i){s.mono[i]=float(std::sin(i*.027));s.right[i]=float(std::cos(i*.039));}
   // Compare the index helper directly, including fractional and one-sample loops.
   for(auto bounds:std::array<std::array<double,2>,5>{{{{0.,8192.}},{{11.,257.}},{{11.25,257.75}},{{8191.,8192.}},{{11.25,12.25}}}}){
     cosmos::GrainLoopRead loop(bounds[0],bounds[1],8191);
     for(std::size_t i=0;i<8192;++i)check(loop.next(i)==std::min(std::size_t(cosmos::grainWrap(double(i)+1,bounds[0],bounds[1])),std::size_t(8191)),"grain loop index exact");
   }
   int cases=0;
   for(double sr:{44100.,48000.,96000.,192000.}){
     for(int shape=0;shape<4;++shape){
       for(bool prepared:{false,true}){
         for(bool reverse:{false,true}){
           cosmos::GrainVoice a,b;a.seed(123456);b.seed(123456);
           cosmos::GrainParams p;p.size=500.f;p.density=80.f;p.sync=true;p.pitchJitter=17.f;p.reverse=reverse;p.experimentalPrepared=prepared;
           if(shape==1){p.loopStart=.125f;p.loopEnd=.875f;}
           if(shape==2){p.loopStart=.113f;p.loopEnd=.873f;}
           if(shape==3){p.loopStart=.999f;p.loopEnd=1.f;}
           ++cases;
           for(int i=0;i<32768;++i){
             if(i==16384){p.reverse=!p.reverse;p.position=.71f;p.freeze=true;}
             float ar=0,br=0;
             const float al=cosmos::renderGrains(a,p,&s,1.3,sr,300.,&ar);
             const float bl=cosmos::referenceInterpolation34QA(b,p,&s,1.3,sr,300.,&br);
             check(al==bl&&ar==br&&a.activeMask==b.activeMask&&a.rng==b.rng&&a.scan==b.scan&&a.countdown==b.countdown,"granular interpolation audio/state exact");
             for(std::size_t k=0;k<a.grains.size();++k)check(a.grains[k].age==b.grains[k].age&&a.grains[k].length==b.grains[k].length&&a.grains[k].pos==b.grains[k].pos&&a.grains[k].step==b.grains[k].step,"granular interpolation slot exact");
           }
         }
       }
     }
   }
   check(cases==64,"granular interpolation scenario count");
   using Clock=std::chrono::steady_clock;
   for(int shape=0;shape<3;++shape){
     double ms[2]{},checksum[2]{};
     for(int trial=0;trial<4;++trial){
       for(int turn=0;turn<2;++turn){
         const int mode=(trial+turn)%2;cosmos::GrainVoice v;v.seed(123456);
         cosmos::GrainParams p;p.size=100.f;p.density=80.f;p.sync=true;
         if(shape==1){p.loopStart=.125f;p.loopEnd=.875f;}
         if(shape==2){p.loopStart=.113f;p.loopEnd=.873f;}
         const auto begin=Clock::now();
         for(int i=0;i<65536;++i){
           float r=0;const float l=mode?cosmos::renderGrains(v,p,&s,1.3,48000.,300.,&r):cosmos::referenceInterpolation34QA(v,p,&s,1.3,48000.,300.,&r);
           checksum[mode]+=double(l)*l+double(r)*r;
         }
         ms[mode]+=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
       }
     }
     check(checksum[0]==checksum[1]&&checksum[0]>0,"interpolation A/B exact checksum");
     report<<48000<<","<<shape<<",262144,"<<ms[0]<<","<<ms[1]<<","<<checksum[0]<<"\n";
     std::cout<<"GRAIN INTERPOLATION AB,"<<shape<<",262144,"<<ms[0]<<","<<ms[1]<<"\n";
   }
   report.flush();check(bool(report),"interpolation A/B report written");
 }

 {
   cosmos::SampleData s;s.rate=48000;s.mono.resize(8192);s.right.resize(8192);
   for(int i=0;i<8192;++i){s.mono[i]=float(std::sin(i*.027));s.right[i]=float(std::cos(i*.039));}
   int cases=0,fullCases=0;
   for(double sr:{44100.,48000.,96000.,192000.}){
     for(bool prepared:{false,true}){
       for(bool stereo:{false,true}){
         cosmos::GrainVoice a,b;a.seed(123456);b.seed(123456);
         cosmos::GrainParams p;p.size=500.f;p.density=80.f;p.sync=true;p.pitchJitter=17.f;p.loopStart=.11f;p.loopEnd=.87f;p.experimentalPrepared=prepared;
         bool full=false;++cases;
         for(int i=0;i<65536;++i){
           if(i==32768){p.size=20.f;p.density=1.f;p.reverse=true;}
           if(i==49152){a=cosmos::GrainVoice{};b=cosmos::GrainVoice{};p.size=100.f;p.density=80.f;p.freeze=true;}
           if(i==16384){auto copy=a;a=copy;}
           float ar=0,br=0;
           const float al=cosmos::renderGrains(a,p,&s,1.3,sr,300.,stereo?&ar:nullptr);
           const float bl=cosmos::referenceActiveGrains33QA(b,p,&s,1.3,sr,300.,stereo?&br:nullptr);
           check(al==bl&&ar==br&&a.rng==b.rng&&a.countdown==b.countdown,"active grain exact audio and RNG");
           std::uint32_t mask=0;
           for(std::size_t k=0;k<a.grains.size();++k){
             check(a.grains[k].age==b.grains[k].age&&a.grains[k].length==b.grains[k].length&&a.grains[k].pos==b.grains[k].pos&&a.grains[k].step==b.grains[k].step,"active grain slot equivalence");
             if(a.grains[k].age<a.grains[k].length)mask|=std::uint32_t(1)<<k;
           }
           check(mask==a.activeMask,"active grain mask invariant");full|=mask==cosmos::GrainVoice::allGrains;
         }
         fullCases+=full;
       }
     }
   }
   check(cases==16&&fullCases==16,"active grain full saturation coverage");
   // Same process, alternating reference/optimized order; timings are informational.
   cosmos::prepareExactGrainWindows();
   using Clock=std::chrono::steady_clock;
   std::ofstream activeReport("cosmos-active-grain-ab.csv");check(bool(activeReport),"active grain A/B report open");activeReport<<"density,samples,reference_ms,optimized_ms,voice_bytes\n"; // Isolated v0.8.5.32 linear vs v0.8.5.33 masked traversal.
   for(float density:{1.f,20.f,80.f}){
     double ms[2]{},checksum[2]{};
     for(int trial=0;trial<4;++trial){
       for(int turn=0;turn<2;++turn){
         const int mode=(trial+turn)%2;cosmos::GrainVoice v;v.seed(123456);
         cosmos::GrainParams p;p.size=100.f;p.density=density;p.sync=true;
         const auto begin=Clock::now();
         for(int i=0;i<65536;++i){
           float r=0;const float l=mode?cosmos::referenceInterpolation34QA(v,p,&s,1.3,48000.,300.,&r):cosmos::referenceActiveGrains33QA(v,p,&s,1.3,48000.,300.,&r);
           checksum[mode]+=double(l)*l+double(r)*r;
         }
         ms[mode]+=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
       }
     }
     check(checksum[0]==checksum[1]&&checksum[0]>0,"active grain A/B workload");
     std::cout<<"ACTIVE GRAIN AB,"<<density<<",262144,"<<ms[0]<<","<<ms[1]<<","<<sizeof(cosmos::GrainVoice)<<"\n";
     activeReport<<density<<",262144,"<<ms[0]<<","<<ms[1]<<","<<sizeof(cosmos::GrainVoice)<<"\n";
   }
   activeReport.flush();check(bool(activeReport),"active grain A/B report written");
 }

 {
   cosmos::prepareExactGrainWindows();
   int checked=0;
   for(int length:{882,960,1764,1920,3528,3840,4410,4800,8820,9600,17640,19200,2205,2400,2,137,1234}){
     for(int type:{0,1,2}){
       for(int age=0;age<length;++age){
         check(cosmos::exactGrainWindow(type,age,length)==cosmos::grainWindow(type,float(age)/float(length-1)),"exact discrete grain window");
         ++checked;
       }
     }
   }
   check(checked==250026,"discrete grain window coefficient count");
 }
 {
   cosmos::SampleData s;s.rate=48000;s.mono.resize(8192);s.right.resize(8192);
   for(int i=0;i<8192;++i){s.mono[i]=float(std::sin(i*.027));s.right[i]=float(std::cos(i*.039));}
   int cases=0;
   for(double sr:{44100.,48000.,96000.,192000.}){
     for(float duration:{20.f,100.f,37.f}){
       for(int window:{0,1,2}){
         for(bool prepared:{false,true}){
           cosmos::GrainVoice a,b;a.seed(123456);b.seed(123456);
           cosmos::GrainParams p;p.size=duration;p.density=80.f;p.pitchJitter=17.f;p.blur=.3f;p.window=window;p.experimentalPrepared=prepared;p.loopStart=.11f;p.loopEnd=.87f;
           ++cases;
           for(int i=0;i<24576;++i){
             if(i==8192)p.reverse=true;
             if(i==16384){p.size=duration==20.f?100.f:20.f;p.freeze=true;}
             float ar=0,br=0;
             const float al=cosmos::renderGrains(a,p,&s,1.3,sr,120.,&ar);
             const float bl=cosmos::referenceRenderGrainsQA(b,p,&s,1.3,sr,120.,&br);
             check(al==bl&&ar==br&&a.rng==b.rng&&a.countdown==b.countdown,"exact grain window stereo reference");
             for(std::size_t k=0;k<a.grains.size();++k)check(a.grains[k].age==b.grains[k].age&&a.grains[k].length==b.grains[k].length&&a.grains[k].pos==b.grains[k].pos&&a.grains[k].step==b.grains[k].step,"exact grain window state reference");
           }
         }
       }
     }
   }
   check(cases==72,"grain window scenario coverage");
 }

 {
   cosmos::SampleData a,b;a.rate=44100;b.rate=48000;
   a.mono.resize(4096);a.right.resize(4096);b.mono.resize(4096);
   for(int i=0;i<4096;++i){a.mono[i]=float(std::sin(i*.027));a.right[i]=float(std::cos(i*.039));b.mono[i]=float(std::cos(i*.017));}
   auto analog=[](int,double phase,double){return float(std::sin(2*cosmos::hpi*phase));};
   const std::array<cosmos::OscMode,6> modes={cosmos::OscMode::analog,cosmos::OscMode::wavetable,cosmos::OscMode::fm,cosmos::OscMode::am,cosmos::OscMode::sample,cosmos::OscMode::granular};
   int scenarios=0;
   for(double sr:{44100.,48000.,96000.,192000.}){
     for(int cadence:{8,32,64,1024,4096}){
       for(int unison:{1,4,16}){
         for(bool ring:{false,true}){
           cosmos::HybridVoice actual,expected;cosmos::OscParams o;o.level=.73f;o.unison=unison;o.detune=13.f;o.ring=ring;o.grain.density=70.f;o.grain.size=20.f;
           ++scenarios;
           for(int i=0;i<12288;++i){
             o.mode=modes[(i/cadence)%6];o.depth=(i/97)%2?.6f:0.f;o.drive=(i/193)%2?.3f:0.f;
             const auto* source=(i/(cadence+7))%2?&a:&b;
             float ar=0,br=0;const float al=cosmos::renderHybrid(actual,o,source,261.625565/sr,sr,analog,120.,&ar);
             const float bl=cosmos::referenceHybrid31QA(expected,o,source,261.625565/sr,sr,analog,120.,&br);
             check(std::isfinite(al)&&std::isfinite(ar)&&al==bl&&ar==br,"hybrid crossfade exact reference");
             check(actual.modeRemaining==expected.modeRemaining&&actual.modeDual==expected.modeDual&&actual.activeMode==expected.activeMode&&actual.fadeRemaining==expected.fadeRemaining&&actual.dualSource==expected.dualSource&&actual.phase==expected.phase&&actual.mod==expected.mod&&actual.samplePos==expected.samplePos&&actual.grain.rng==expected.grain.rng&&actual.outgoingSample==expected.outgoingSample&&actual.previousSource==expected.previousSource,"hybrid crossfade state equivalence");
           }
         }
       }
     }
   }
   check(scenarios==120,"hybrid crossfade workload count");
 }

 {
   cosmos::SampleData a,b;a.rate=44100;b.rate=48000;
   a.mono.resize(4096);a.right.resize(4096);b.mono.resize(4096);
   for(int i=0;i<4096;++i){a.mono[i]=float(std::sin(i*.027));a.right[i]=float(std::cos(i*.039));b.mono[i]=float(std::cos(i*.017));}
   auto analog=[](int,double phase,double){return float(std::sin(2*cosmos::hpi*phase));};
   const std::array<cosmos::OscMode,6> modes={cosmos::OscMode::analog,cosmos::OscMode::wavetable,cosmos::OscMode::fm,cosmos::OscMode::am,cosmos::OscMode::sample,cosmos::OscMode::granular};
   int scenarios=0;
   for(double sr:{44100.,48000.,96000.,192000.}){
     for(int cadence:{32,64,1024}){
       for(int unison:{1,4}){
         for(bool ring:{false,true}){
           cosmos::HybridVoice actual,expected;cosmos::OscParams o;o.level=.73f;o.unison=unison;o.detune=13.f;o.ring=ring;o.grain.density=70.f;o.grain.size=20.f;
           ++scenarios;
           for(int i=0;i<12288;++i){
             o.mode=modes[(i/cadence)%6];o.depth=(i/97)%2?.6f:0.f;o.drive=(i/193)%2?.3f:0.f;o.detune=(i/113)%2?13.f:0.f;o.drift=(i/257)%2?0.f:3.f;
             const auto* source=(i/(cadence+7))%2?&a:&b;
             float ar=0,br=0;const float al=cosmos::renderHybrid(actual,o,source,261.625565/sr,sr,analog,120.,&ar);
             const float bl=cosmos::referenceHybrid31QA(expected,o,source,261.625565/sr,sr,analog,120.,&br);
             check(std::isfinite(al)&&std::isfinite(ar)&&al==bl&&ar==br,"hybrid crossfade exact reference");
             check(actual.modeRemaining==expected.modeRemaining&&actual.modeDual==expected.modeDual&&actual.activeMode==expected.activeMode&&actual.fadeRemaining==expected.fadeRemaining&&actual.dualSource==expected.dualSource&&actual.phase==expected.phase&&actual.mod==expected.mod&&actual.samplePos==expected.samplePos&&actual.grain.rng==expected.grain.rng&&actual.outgoingSample==expected.outgoingSample&&actual.previousSource==expected.previousSource,"hybrid crossfade state equivalence");
           }
         }
       }
     }
   }
   check(scenarios==48,"hybrid crossfade workload count");
 }

 {cosmos::SampleData s;s.rate=44100;s.mono.resize(4096);s.right.resize(4096);for(int i=0;i<4096;++i){s.mono[i]=float(std::sin(i*.027));s.right[i]=float(std::cos(i*.039));}for(bool stereo:{true,false}){if(!stereo)s.right.clear();for(bool prepared:{false,true})for(bool reverse:{false,true})for(bool stereoOutput:{false,true})for(float jitter:{0.f,37.f}){cosmos::GrainVoice a,b;a.seed(123456);b.seed(123456);cosmos::GrainParams p;p.size=23;p.density=70;p.pitchJitter=jitter;p.blur=.3f;p.reverse=reverse;p.experimentalPrepared=prepared;p.loopStart=.11f;p.loopEnd=.87f;for(int i=0;i<4096;++i){if(i==2048)p.pitchJitter=jitter==0.f?37.f:0.f;float ar=0,br=0;float al=cosmos::renderGrains(a,p,&s,1.3,48000,120,stereoOutput?&ar:nullptr),bl=cosmos::referenceRenderGrainsQA(b,p,&s,1.3,48000,120,stereoOutput?&br:nullptr);check(al==bl&&ar==br&&a.rng==b.rng&&a.countdown==b.countdown,"granular exact reference and RNG progression");for(size_t k=0;k<a.grains.size();++k)check(a.grains[k].pos==b.grains[k].pos&&a.grains[k].step==b.grains[k].step&&a.grains[k].age==b.grains[k].age&&a.grains[k].length==b.grains[k].length,"granular state equivalence");}}}
 } // End granular reference qualification

 {cosmos::SampleData s;s.mono={.1f,-.2f,.3f,-.4f};s.right={-.3f,.4f,-.5f,.6f};for(int kind=0;kind<4;++kind){if(kind==1)s.right.resize(2);if(kind==2)s.right.clear();if(kind==3)s.mono.clear();for(int i=-4;i<=20;++i){const double pos=i*.25;float l=9,r=9;cosmos::sampleReadStereo(&s,pos,l,r);check(l==cosmos::sampleRead(&s,pos)&&r==cosmos::sampleRead(&s,pos,true),"shared stereo interpolation exact");}}float l=1,r=1;cosmos::sampleReadStereo(nullptr,0,l,r);check(l==0&&r==0,"missing stereo source silence");}

 {cosmos::HybridCore v;for(float drive:{0.f,.2f,.2f,.8f,0.f,.8f,.1f}){const float expected=drive>0.f?std::tanh(1.f+12.f*drive):1.f;check(v.driveNormalization(drive)==expected,"drive normalization cache exact across retargets");}auto copied=v;check(copied.driveNormalization(.1f)==v.driveNormalization(.1f),"outgoing drive cache copy");check(copied.driveNormalization(.7f)==std::tanh(1.f+12.f*.7f),"outgoing drive cache independent");}
 {auto analog=[](int,double phase,double){return float(std::sin(2*cosmos::hpi*phase));};for(double rate:{44100.,48000.,96000.,192000.})for(bool ring:{false,true}){cosmos::HybridCore v;cosmos::OscParams o;o.mode=cosmos::OscMode::fm;o.level=1;o.ratio=2;const double dt=261.625565/rate;double phase=0,mod=0;for(int i=0;i<2048;++i){o.depth=(i/128)%2?.65f:0.f;o.drive=(i/64)%3*.25f;o.ring=ring;float m=float(std::sin(2*cosmos::hpi*mod));float expected=float(std::sin(2*cosmos::hpi*phase+double(o.depth)*6.*m));if(ring)expected*=m;if(o.drive>0){const float d=1.f+o.drive*12.f;expected=std::tanh(d*expected)/std::tanh(d);}float right=0;const float actual=cosmos::renderHybridCore(v,o,nullptr,dt,rate,analog,120.,&right);check(std::abs(actual-expected)<1.e-6f&&std::abs(right-expected)<1.e-6f,"FM cache and zero-depth phase continuity");phase=cosmos::wrap(phase+dt);mod=cosmos::wrap(mod+std::min(.45,dt*double(o.ratio)));}}}

 {using Clock=std::chrono::steady_clock;constexpr int count=96000;constexpr double rate=48000.;auto analog=[](int,double phase,double){return float(std::sin(phase*6.283185307179586));};
 cosmos::SampleData sample;sample.rate=rate;sample.mono.assign(count,.3f);sample.right.assign(count,-.2f);
 double elapsed[2]{},peak[2]{},checksum[2]{};int transitions=0;
 for(int mode=0;mode<2;++mode){cosmos::HybridVoice v;cosmos::OscParams o;o.level=1;o.mode=cosmos::OscMode::analog;o.unison=4;float r=0;
 for(int offset=0;offset<count;offset+=240){if(mode&&offset){o.mode=o.mode==cosmos::OscMode::analog?cosmos::OscMode::fm:cosmos::OscMode::analog;++transitions;}auto start=Clock::now();
 for(int i=0;i<240;++i){float l=cosmos::renderHybrid(v,o,&sample,261.625565/rate,rate,analog,120.,&r);check(std::isfinite(l)&&std::isfinite(r),"dual performance finite");checksum[mode]+=double(l)*l+double(r)*r;}
 double us=std::chrono::duration<double,std::micro>(Clock::now()-start).count();elapsed[mode]+=us;peak[mode]=std::max(peak[mode],us);}}
 check(checksum[0]>0&&checksum[1]>0&&transitions==399,"dual performance workload");
 std::cerr<<"DUAL_ENGINE_BENCH,core_bytes,voice_bytes,samples,transitions,steady_mean_us,dual_mean_us,steady_peak_us,dual_peak_us\n";
 std::cerr<<"DUAL_ENGINE_BENCH,"<<sizeof(cosmos::HybridCore)<<","<<sizeof(cosmos::HybridVoice)<<","<<count<<","<<transitions<<","<<elapsed[0]/400<<","<<elapsed[1]/400<<","<<peak[0]<<","<<peak[1]<<"\n";
 }

 {cosmos::SampleData sample;sample.rate=48000;sample.mono.assign(8192,.3f);sample.right.assign(8192,-.2f);auto analog=[](int,double phase,double){return float(std::sin(phase*6.283185307179586));};const std::array<cosmos::OscMode,6> modes={cosmos::OscMode::analog,cosmos::OscMode::wavetable,cosmos::OscMode::fm,cosmos::OscMode::am,cosmos::OscMode::sample,cosmos::OscMode::granular};
 for(double rate:{44100.,48000.,96000.,192000.})for(auto from:modes)for(auto to:modes)if(from!=to){cosmos::HybridVoice v;cosmos::OscParams o;o.level=1;o.mode=from;float l=0,r=0;for(int i=0;i<512;++i)l=cosmos::renderHybrid(v,o,&sample,261.625565/rate,rate,analog,120.,&r);o.mode=to;l=cosmos::renderHybrid(v,o,&sample,261.625565/rate,rate,analog,120.,&r);check(v.modeDual,"dual engine activated");int length=std::max(2,int(rate*.005));for(int i=1;i<length;++i){l=cosmos::renderHybrid(v,o,&sample,261.625565/rate,rate,analog,120.,&r);check(std::isfinite(l)&&std::isfinite(r),"dual engine finite");}check(!v.modeDual&&v.modeRemaining==0&&v.outgoingSample==nullptr,"dual engine completes");o.mode=from;cosmos::renderHybrid(v,o,&sample,261.625565/rate,rate,analog,120.,&r);o.mode=to;cosmos::renderHybrid(v,o,&sample,261.625565/rate,rate,analog,120.,&r);check(!v.modeDual&&v.modeRemaining>0,"rapid changes bounded to one engine");}}

 {cosmos::SampleData sample;sample.rate=48000;sample.mono.assign(8192,.3f);sample.right.assign(8192,-.2f);auto analog=[](int,double phase,double){return float(std::sin(phase*6.283185307179586));};const std::array<cosmos::OscMode,6> modes={cosmos::OscMode::analog,cosmos::OscMode::wavetable,cosmos::OscMode::fm,cosmos::OscMode::am,cosmos::OscMode::sample,cosmos::OscMode::granular};
 for(auto from:modes)for(auto to:modes)if(from!=to){cosmos::HybridVoice v;cosmos::OscParams o;o.level=1;o.mode=from;float l=0,r=0;for(int i=0;i<512;++i)l=cosmos::renderHybrid(v,o,&sample,261.625565/48000.,48000.,analog,120.,&r);float priorL=l,priorR=r;o.mode=to;l=cosmos::renderHybrid(v,o,&sample,261.625565/48000.,48000.,analog,120.,&r);check(std::abs(l-priorL)<1.e-6f&&std::abs(r-priorR)<1.e-6f,"mode transition initial continuity");for(int i=1;i<240;++i){l=cosmos::renderHybrid(v,o,&sample,261.625565/48000.,48000.,analog,120.,&r);check(std::isfinite(l)&&std::isfinite(r),"mode transition finite stereo");}check(v.modeRemaining==0&&v.activeMode==to,"mode transition completes");}}

 {cosmos::MultiParameterRamp r;r.set(1,240);check(r.tick()==1,"initial ramp snaps");r.set(0,240);for(int i=0;i<120;++i){r.set(0,240);r.tick();}check(std::abs(r.current-.5f)<1.e-5f,"repeated target does not restart ramp");r.set(1,240);check(std::abs(r.advance(120)-.75f)<1.e-5f,"retarget from current value");check(r.advance(120)==1&&r.remaining==0,"ramp exact endpoint");r.reset();r.set(.2f,240);check(r.tick()==.2f,"ramp reset");}

  {cosmos::SampleData a,b;a.rate=b.rate=48000;a.mono.assign(4096,.5f);a.right.assign(4096,-.25f);b.mono.assign(4096,-.5f);b.right.assign(4096,.25f);cosmos::HybridVoice v;cosmos::OscParams o;o.mode=cosmos::OscMode::sample;o.level=1;auto analog=[](int,double,double){return 0.f;};float r=0;float l=cosmos::renderHybrid(v,o,&a,261.625565/48000.,48000.,analog,120.,&r);if(std::abs(l-.5f)>1.e-6f||std::abs(r+.25f)>1.e-6f)return 1;l=cosmos::renderHybrid(v,o,&b,261.625565/48000.,48000.,analog,120.,&r);if(std::abs(l-.5f)>1.e-6f||std::abs(r+.25f)>1.e-6f)return 1;float previous=l;for(int i=1;i<240;++i){l=cosmos::renderHybrid(v,o,&b,261.625565/48000.,48000.,analog,120.,&r);if(std::abs(l-previous)>.005f)return 1;previous=l;}if(std::abs(l+.5f)>1.e-6f||std::abs(r-.25f)>1.e-6f)return 1;}

 {cosmos::SampleData a,b;a.rate=b.rate=48000;a.mono.resize(4096);a.right.resize(4096);b.mono.assign(4096,0.f);b.right.assign(4096,0.f);for(int i=0;i<4096;++i){a.mono[i]=float(i)*.0001f;a.right[i]=-float(i)*.0002f;}cosmos::HybridVoice v;cosmos::OscParams o;o.mode=cosmos::OscMode::sample;o.level=1;auto analog=[](int,double,double){return 0.f;};float r=0;for(int i=0;i<100;++i)cosmos::renderHybrid(v,o,&a,261.625565/48000.,48000.,analog,120.,&r);for(int i=0;i<240;++i){float l=cosmos::renderHybrid(v,o,&b,261.625565/48000.,48000.,analog,120.,&r);float expected=float(100+i)*.0001f*(1.f-float(i)/239.f);check(std::abs(l-expected)<1.e-5f&&std::abs(r+2*expected)<2.e-5f,"stereo moving-source crossfade");}check(!v.dualSource&&v.previousSource==nullptr,"crossfade releases previous source reference");}
 std::cerr<<"CosmosFoundation: starting DSP qualification"<<std::endl;
 {
  cosmos::Engine e;e.prepare(48000);cosmos::Patch p;
  for(auto& l:p.layer)for(auto& o:l.osc){o.mode=cosmos::OscMode::granular;o.level=.15f;o.grain.source=1;o.grain.size=30;o.grain.density=20;}
  std::vector<float> l(128),r(128);
  for(int i=0;i<64;++i)e.noteOn(0,36+i,.7f);
  for(int b=0;b<16;++b){std::fill(l.begin(),l.end(),0);std::fill(r.begin(),r.end(),0);e.render(l.data(),r.data(),128,p);
    check(std::all_of(l.begin(),l.end(),[](float x){return std::isfinite(x);}),"full voice pool finite");}
  e.reset();std::fill(l.begin(),l.end(),0);std::fill(r.begin(),r.end(),0);e.render(l.data(),r.data(),128,p);
  check(std::all_of(l.begin(),l.end(),[](float x){return x==0;}),"voice pool reset silence");
 }

 for(double sr:{44100.,48000.,96000.}){
  cosmos::Engine e;e.prepare(sr);cosmos::Patch p;
  for(int k=0;k<4;++k){p.layer[k].wave=k;p.layer[k].release=.04f;}
  std::vector<float> l(4096),r(4096);
  e.noteOn(0,69,1);e.render(l.data(),r.data(),4096,p);
  double energy=0;for(auto x:l){check(std::isfinite(x),"finite output");energy+=x*x;}check(energy>.01,"audible output");
  e.noteOff(0,69);for(int i=0;i<4;++i){std::fill(l.begin(),l.end(),0);std::fill(r.begin(),r.end(),0);e.render(l.data(),r.data(),4096,p);}
  check(std::all_of(l.begin(),l.end(),[](float x){return x==0;}),"release silence");
  e.reset();for(auto& a:p.layer)a.enabled=false;e.noteOn(0,60,1);e.render(l.data(),r.data(),4096,p);
  check(std::all_of(l.begin(),l.end(),[](float x){return x==0;}),"disabled layers silence");
  e.reset();p.layer[0].enabled=true;p.layer[0].pan=-1;e.noteOn(0,60,1);e.render(l.data(),r.data(),4096,p);
  check(std::all_of(r.begin(),r.end(),[](float x){return std::abs(x)<1e-7f;}),"hard left");
  e.reset();std::fill(l.begin(),l.end(),0);std::fill(r.begin(),r.end(),0);p.layer[0].pan=0;
  e.noteOn(0,60,1);e.sustain(0,true);e.noteOff(0,60);e.render(l.data(),r.data(),4096,p);
  check(std::any_of(l.begin(),l.end(),[](float x){return std::abs(x)>1e-5f;}),"sustain pedal");
  e.sustain(0,false);for(int i=0;i<4;++i){std::fill(l.begin(),l.end(),0);std::fill(r.begin(),r.end(),0);e.render(l.data(),r.data(),4096,p);}
  check(std::all_of(l.begin(),l.end(),[](float x){return x==0;}),"pedal release");
 }
 {
  const auto& bank=cosmos::waveBank();
  check(std::abs(bank.read(0,0,.001)-bank.read(1,0,.001))<1e-6f,"wavetable wrap");
  check(std::abs(bank.read(.21,0,.001)-bank.read(.21,.65f,.001))>.001f,"wavetable morph");
  cosmos::Engine e;e.prepare(48000);cosmos::Patch p;
  for(auto& l:p.layer)l.enabled=false;p.layer[0].enabled=true;p.layer[0].attack=.001f;
  std::vector<float> l(4096),r(4096);
  for(int mode=0;mode<4;++mode){
    e.reset();std::fill(l.begin(),l.end(),0);std::fill(r.begin(),r.end(),0);
    auto& o=p.layer[0].osc[0];o.mode=cosmos::OscMode(mode);o.unison=16;o.detune=18;o.drift=3;o.morph=.5f;o.depth=.6f;o.drive=.2f;o.sync=true;o.ring=true;
    e.noteOn(0,60,1);e.render(l.data(),r.data(),4096,p);
    double energy=0;for(float x:l){check(std::isfinite(x),"hybrid finite");energy+=x*x;}check(energy>.0001,"hybrid audible");
  }
  cosmos::SampleData sample;sample.rate=48000;sample.mono.assign(48000,.5f);p.layer[0].sample=&sample;
  auto& o=p.layer[0].osc[0];o={};o.level=1;o.mode=cosmos::OscMode::sample;
  e.reset();std::fill(l.begin(),l.end(),0);std::fill(r.begin(),r.end(),0);e.noteOn(0,60,1);e.render(l.data(),r.data(),4096,p);
  check(std::any_of(l.begin(),l.end(),[](float x){return x>.001f;}),"sample playback");
  p.layer[0].sample=nullptr;e.reset();std::fill(l.begin(),l.end(),0);std::fill(r.begin(),r.end(),0);e.noteOn(0,60,1);e.render(l.data(),r.data(),4096,p);
  check(std::all_of(l.begin(),l.end(),[](float x){return x==0;}),"missing sample silence");
  o.level=0;auto& extra=p.layer[0].osc[4];extra.level=1;extra.mode=cosmos::OscMode::wavetable;
  e.reset();e.noteOn(0,60,1);e.render(l.data(),r.data(),4096,p);
  check(std::any_of(l.begin(),l.end(),[](float x){return std::abs(x)>.001f;}),"fifth oscillator audible");
 }
 {
  cosmos::Engine e;e.prepare(48000);cosmos::Patch p;
  for(auto& l:p.layer)l.enabled=false;p.layer[0].enabled=true;p.layer[0].attack=.001f;
  auto& o=p.layer[0].osc[0];o.mode=cosmos::OscMode::granular;o.grain.source=1;o.grain.size=60;o.grain.density=35;
  std::vector<float> l(4096),r(4096);
  for(int w=0;w<3;++w){
    e.reset();std::fill(l.begin(),l.end(),0);std::fill(r.begin(),r.end(),0);
    o.grain.window=w;o.grain.reverse=w==1;o.grain.freeze=w==2;o.grain.loopStart=.2f;o.grain.loopEnd=.8f;
    e.noteOn(0,60,1);e.render(l.data(),r.data(),4096,p);
    double sum=0;for(float x:l){check(std::isfinite(x),"granular finite");sum+=x*x;}check(sum>.0001,"granular audible");
    auto positions=e.grainPositions(0,0,&cosmos::factoryGrains()[0]);check(std::any_of(positions.begin(),positions.end(),[](float x){return x>=0;}),"grain telemetry");
  }
  e.reset();std::fill(l.begin(),l.end(),0);std::fill(r.begin(),r.end(),0);o.grain.source=0;
  e.noteOn(0,60,1);e.render(l.data(),r.data(),4096,p);check(std::all_of(l.begin(),l.end(),[](float x){return x==0;}),"granular missing sample silence");
 }
 {
  const auto& hd=cosmos::hdBank();
  check(hd.allocatedBytes()==0,"factory HD duplicate storage eliminated");
  for(float m:{0.f,.2f,.4f,.6f,.8f,1.f})for(int i=0;i<128;++i){
    double phase=i/128.;float a=hd.read(phase,m,.001),b=cosmos::waveBank().read(phase,m,.001);
    check(std::isfinite(a)&&std::abs(a-b)<.025f,"HD legacy interpolation");
  }
  std::vector<float> cycle(cosmos::tableSize);
  for(int i=0;i<cosmos::tableSize;++i)cycle[size_t(i)]=float(.7*std::sin(2*cosmos::hpi*i/cosmos::tableSize)+.2*std::sin(2*cosmos::hpi*64*i/cosmos::tableSize));
  cosmos::HDTable user(cycle);
  double err=0;for(int i=0;i<cosmos::tableSize;++i){double phase=double(i)/cosmos::tableSize;double d=user.read(phase,.5f,.1)-.7*std::sin(2*cosmos::hpi*phase);err+=d*d;}
  check(std::sqrt(err/cosmos::tableSize)<.01,"band limiting high harmonics");
 }
 {
  cosmos::Engine scalar,grouped;scalar.prepare(48000);grouped.prepare(48000);
  cosmos::Patch a;for(auto& layer:a.layer)for(auto& o:layer.osc){o.mode=cosmos::OscMode::wavetable;o.tableSource=1;o.level=.2f;o.unison=16;o.detune=23;o.morph=.43f;}
  auto b=a;b.experimentalGrouped=true;
  for(int i=0;i<8;++i){scalar.noteOn(0,48+i,.7f);grouped.noteOn(0,48+i,.7f);}
  std::vector<float> l(128),r(128),ll(128),rr(128);double err=0,ref=0;float peak=0;
  for(int block=0;block<64;++block){
    for(auto* v:{&l,&r,&ll,&rr})std::fill(v->begin(),v->end(),0.f);
    if(block==32){scalar.pitch(0,10000);grouped.pitch(0,10000);}
    scalar.render(l.data(),r.data(),128,a);grouped.render(ll.data(),rr.data(),128,b);
    for(int i=0;i<128;++i){
      for(auto pair:{std::pair<float,float>{l[i],ll[i]},std::pair<float,float>{r[i],rr[i]}}){
        double d=pair.first-pair.second;err+=d*d;ref+=double(pair.first)*pair.first;peak=std::max(peak,std::abs(pair.first-pair.second));
      }
    }
  }
  check(ref>0&&std::sqrt(err/ref)<1e-5&&peak<1e-4f,"grouped engine equivalence");
 }
 {
  cosmos::Engine scalar,tiled;scalar.prepare(48000);tiled.prepare(48000);
  cosmos::Patch a;
  for(auto& layer:a.layer){layer.release=.015f;for(auto& o:layer.osc){o.mode=cosmos::OscMode::wavetable;o.tableSource=1;o.level=.2f;o.unison=16;o.detune=23;o.morph=.43f;}}
  auto b=a;b.experimentalGrouped=true;b.experimentalTiled=true;
  for(int i=0;i<8;++i){scalar.noteOn(0,48+i,.7f);tiled.noteOn(0,48+i,.7f);}
  std::vector<float> l(137),r(137),ll(137),rr(137);double err=0,ref=0;float peak=0;
  for(int block=0;block<64;++block){
    int n=block%2?137:19;
    for(auto* v:{&l,&r,&ll,&rr})std::fill(v->begin(),v->end(),0.f);
    if(block==16){scalar.pitch(0,10000);tiled.pitch(0,10000);}
    if(block==24){a.layer[0].osc[0].morph=.77f;b.layer[0].osc[0].morph=.77f;}
    if(block==32)for(int i=0;i<8;++i){scalar.noteOff(0,48+i);tiled.noteOff(0,48+i);}
    scalar.render(l.data(),r.data(),n,a);tiled.render(ll.data(),rr.data(),n,b);
    for(int i=0;i<n;++i)for(auto pair:{std::pair<float,float>{l[i],ll[i]},std::pair<float,float>{r[i],rr[i]}}){
      double d=pair.first-pair.second;err+=d*d;ref+=double(pair.first)*pair.first;peak=std::max(peak,std::abs(pair.first-pair.second));
    }
  }
  check(ref>0&&std::sqrt(err/ref)<1e-5&&peak<1e-4f,"tiled engine equivalence");
  for(double lo:{0.,.125,123.45})for(double length:{1.,3.5,47892.1})for(double x:{-100000.,-1.,0.,1.,123.45,48000.,100000.}){
    double y=std::fmod(x-lo,length);double reference=lo+(y<0?y+length:y);
    check(std::abs(cosmos::grainWrap(x,lo,lo+length)-reference)<1e-8,"fast granular wrap");
  }
 }
 {
  // Compare both interpolation backends against the reference processor path.
  for(int backend:{1,2}){
    cosmos::Engine scalar,fast;scalar.prepare(48000);fast.prepare(48000);
    cosmos::Patch a;
    for(auto& layer:a.layer){layer.release=.03f;for(auto& o:layer.osc){o.mode=cosmos::OscMode::wavetable;o.tableSource=1;o.level=.2f;o.unison=16;o.detune=23;o.morph=.43f;}}
    auto b=a;b.experimentalGrouped=true;b.experimentalTiled=true;b.experimentalInterpolation=backend;
    for(int i=0;i<8;++i){scalar.noteOn(0,48+i,.7f);fast.noteOn(0,48+i,.7f);}
    std::vector<float> l(137),r(137),ll(137),rr(137);double err=0,ref=0;float peak=0;
    for(int block=0;block<64;++block){
      int n=block%2?137:19;
      for(auto* v:{&l,&r,&ll,&rr})std::fill(v->begin(),v->end(),0.f);
      if(block==16){scalar.pitch(0,10000);fast.pitch(0,10000);}
      if(block==24){a.layer[0].osc[0].morph=.77f;b.layer[0].osc[0].morph=.77f;}
      if(block==32)for(int i=0;i<8;++i){scalar.noteOff(0,48+i);fast.noteOff(0,48+i);}
      scalar.render(l.data(),r.data(),n,a);fast.render(ll.data(),rr.data(),n,b);
      for(int i=0;i<n;++i)for(auto pair:{std::pair<float,float>{l[i],ll[i]},std::pair<float,float>{r[i],rr[i]}}){
        double d=pair.first-pair.second;err+=d*d;ref+=double(pair.first)*pair.first;peak=std::max(peak,std::abs(pair.first-pair.second));
      }
    }
    check(ref>0&&std::sqrt(err/ref)<1e-5&&peak<1e-4f,"SIMD interpolation equivalence");
  }
  for(int i=0;i<=65536;++i){
    float x=float(i)/65536.f;
    check(std::abs(cosmos::fastGrainWindow(0,x)-cosmos::grainWindow(0,x))<1e-6f,"Hann LUT error bound");
  }
  cosmos::Engine scalar,fast;scalar.prepare(48000);fast.prepare(48000);
  cosmos::Patch a;
  for(auto& layer:a.layer)for(auto& o:layer.osc){o.mode=cosmos::OscMode::granular;o.grain.source=1;o.grain.size=80;o.grain.density=30;o.level=.2f;}
  auto b=a;b.experimentalGrainWindow=true;b.experimentalGrainPrepared=true;
  for(int i=0;i<8;++i){scalar.noteOn(0,48+i,.7f);fast.noteOn(0,48+i,.7f);}
  std::vector<float> l(128),r(128),ll(128),rr(128);double err=0,ref=0;
  for(int block=0;block<128;++block){
    for(auto* v:{&l,&r,&ll,&rr})std::fill(v->begin(),v->end(),0.f);
    scalar.render(l.data(),r.data(),128,a);fast.render(ll.data(),rr.data(),128,b);
    for(int i=0;i<128;++i){double d=l[i]-ll[i];err+=d*d;ref+=double(l[i])*l[i];}
  }
  check(ref>0&&std::sqrt(err/ref)<1e-5,"granular LUT engine equivalence");
 }
 {
  cosmos::Engine serial,parallel;serial.prepare(48000);parallel.prepare(48000);
  cosmos::ParallelBench workers(parallel,4,137);
  cosmos::Patch p;p.experimentalGrouped=true;p.experimentalTiled=true;p.experimentalInterpolation=2;
  for(auto& layer:p.layer)for(auto& o:layer.osc){o.mode=cosmos::OscMode::wavetable;o.level=.2f;o.unison=16;o.detune=17;o.tableSource=1;}
  for(int i=0;i<32;++i){serial.noteOn(0,48+i,.7f);parallel.noteOn(0,48+i,.7f);}
  std::vector<float> l(137),r(137),ll(137),rr(137);
  for(int b=0;b<48;++b){
    int n=b%2?137:19;
    for(auto* x:{&l,&r,&ll,&rr})std::fill(x->begin(),x->end(),0.f);
    if(b==16){serial.pitch(0,9000);parallel.pitch(0,9000);}
    if(b==24)for(int i=0;i<32;++i){serial.noteOff(0,48+i);parallel.noteOff(0,48+i);}
    serial.render(l.data(),r.data(),n,p);workers.render(ll.data(),rr.data(),n,p);
    for(int i=0;i<n;++i)check(std::abs(l[i]-ll[i])<1e-6f&&std::abs(r[i]-rr[i])<1e-6f,"parallel ordered mix equivalence");
  }
 }
 {
  for(int wave=0;wave<4;++wave)for(int i=0;i<65536;++i){
    double phase=double(i)/65536.;
    check(std::abs(cosmos::fastOscillator(wave,phase,.017)-cosmos::oscillator(wave,phase,.017))<1e-6f,"analog LUT equivalence");
  }
  for(double sr:{44100.,48000.,96000.}){
    cosmos::Layer p;p.attack=.003f;p.decay=.015f;p.release=.02f;
    cosmos::Env a,b;a.start();b.start();
    for(int i=0;i<12000;++i){
      if(i==1500)p.sustain=.37f;if(i==4000){a.stop();b.stop();}
      if(i==4500)p.release=.01f;
      check(a.tick(p,sr)==b.tickPrepared(cosmos::EnvPlan(p,sr))&&a.stage==b.stage,"ADSR prepared equivalence");
    }
  }
  // Coherent spectral probe: high harmonics in a user table must not fold
  // into the measured band when the mip level excludes them.
  std::vector<float> cycle(cosmos::tableSize);
  for(int i=0;i<cosmos::tableSize;++i)cycle[i]=float(.5*std::sin(2*cosmos::pi*i/cosmos::tableSize)+.4*std::sin(2*cosmos::pi*63*i/cosmos::tableSize));
  cosmos::HDTable table(cycle);
  for(double delta:{1./16.,3./32.,5./32.}){
    double err=0,signal=0;
    for(int i=0;i<4096;++i){
      double phase=cosmos::wrap(i*delta),ref=.5*std::sin(2*cosmos::pi*phase);
      double d=table.read(phase,.5f,delta)-ref;err+=d*d;signal+=ref*ref;
    }
    check(std::sqrt(err/signal)<.0001,"coherent wavetable alias residual");
  }
 }
 {
  cosmos::Engine serial,parallel;serial.prepare(48000);parallel.prepare(48000);
  cosmos::ParallelBench pool(parallel,4,128,true);
  cosmos::Patch p;p.experimentalGrouped=true;p.experimentalTiled=true;p.experimentalInterpolation=2;
  for(auto& layer:p.layer){layer.release=.005f;for(auto& o:layer.osc){o.mode=cosmos::OscMode::wavetable;o.level=.2f;o.tableSource=1;o.unison=4;}}
  std::vector<float> l(128),r(128),ll(128),rr(128);
  for(int b=0;b<80;++b){
    if(b==1||b==30){serial.noteOn(0,60,.7f);parallel.noteOn(0,60,.7f);}
    if(b==4)for(int i=0;i<8;++i){serial.noteOn(0,48+i,.7f);parallel.noteOn(0,48+i,.7f);}
    if(b==15){serial.allOff(0,false);parallel.allOff(0,false);}
    if(b==50){serial.allOff(0,true);parallel.allOff(0,true);}
    for(auto* x:{&l,&r,&ll,&rr})std::fill(x->begin(),x->end(),0.f);
    serial.render(l.data(),r.data(),128,p);pool.render(ll.data(),rr.data(),128,p);
    for(int i=0;i<128;++i)check(std::abs(l[i]-ll[i])<1e-6f&&std::abs(r[i]-rr[i])<1e-6f,"compact active voice pool equivalence");
  }
 }
 {
  cosmos::Engine serial,parallel;serial.prepare(48000);parallel.prepare(48000);
  cosmos::ParallelBench pool(parallel,4,128,true);
  cosmos::Patch p;
  std::vector<float> l(128),r(128),ll(128),rr(128);
  for(int block=0;block<80;++block){
    if(block%8==0){serial.allOff(0,true);parallel.allOff(0,true);
      for(int i=0;i<(block/8)%5;++i){serial.noteOn(0,48+i,.7f);parallel.noteOn(0,48+i,.7f);}}
    for(auto* x:{&l,&r,&ll,&rr})std::fill(x->begin(),x->end(),0.f);
    serial.render(l.data(),r.data(),128,p);pool.render(ll.data(),rr.data(),128,p);
    for(int i=0;i<128;++i)check(std::abs(l[i]-ll[i])<1e-6f&&std::abs(r[i]-rr[i])<1e-6f,"adaptive worker count equivalence");
  }
 }
 {
  for(double sr:{44100.,48000.,96000.})for(int model=0;model<cosmos::filterModelCount;++model){
    cosmos::FilterState f;cosmos::FilterPlan p({model,1200,.75f,.3f},sr);double energy=0;
    for(int j=0;j<8192;++j){float y=f.tick(j==0?1.f:0.f,p);check(std::isfinite(y)&&std::abs(y)<100,"filter impulse bounded");energy+=double(y)*y;}
    check(energy>0,"filter impulse audible");
  }
  for(int model:{4,5,8,9,14,15}){cosmos::FilterState low,high;cosmos::FilterPlan p({model,1000,0,0},48000);double a=0,b=0;
    for(int j=0;j<8192;++j){float x=low.tick(float(std::sin(2*cosmos::pi*100*j/48000)),p),y=high.tick(float(std::sin(2*cosmos::pi*8000*j/48000)),p);if(j>4096){a+=x*x;b+=y*y;}}
    check(model%2==0?a>b:b>a,"filter frequency discrimination");
  }
 }
 {
  for(double sr:{44100.,48000.,96000.})for(int model=18;model<cosmos::filterModelCount;++model){
    cosmos::FilterState st;double energy=0;
    for(int i=0;i<16000;++i){
      cosmos::FilterPlan p({model,i<8000?900.f:18000.f,1.f,.8f,true},sr);
      float y=st.tick(i<4000?float(.8*std::sin(2*cosmos::pi*330*i/sr)):0.f,p);
      check(std::isfinite(y)&&std::abs(y)<30.f,"analog filter bounded under resonance and cutoff jump");energy+=double(y)*y;
    }
    check(energy>1e-6,"analog filter signal");
  }
 }
 {
  for(int model:{26,27,28,29}){
    cosmos::FilterState st;cosmos::FilterPlan p({model,1000,.5f,0},48000);
    float echo=0;for(int j=0;j<=48;++j){float y=st.tick(j==0?1.f:0.f,p);if(j==48)echo=y;}
    check(model%2?echo<-.1f:echo>.1f,"comb polarity and delay");
  }
  for(int model:{35,36})for(double hz:{100.,1000.,8000.}){
    cosmos::FilterState st;cosmos::FilterPlan p({model,1200,.4f,0},48000);double in=0,out=0;
    for(int j=0;j<12000;++j){float x=float(std::sin(2*cosmos::pi*hz*j/48000));float y=st.tick(x,p);if(j>=6000){in+=x*x;out+=y*y;}}
    check(std::abs(out/in-1)<.01,"allpass unity magnitude");
  }
 }
 {
  for(int model=42;model<cosmos::filterModelCount;++model)for(float morph:{0.f,.5f,1.f}){
    cosmos::FilterState st;cosmos::FilterPlan p({model,1200,.8f,.1f,false,morph},48000);
    double energy=0;for(int j=0;j<8192;++j){float y=st.tick(j==0?1.f:0.f,p);check(std::isfinite(y)&&std::abs(y)<100,"creative filter bounded");energy+=double(y)*y;}
    check(energy>1e-10,"creative response nonzero");
  }
  cosmos::Env fe;fe.start();cosmos::EnvPlan plan(.01f,.02f,.5f,.03f,48000);for(int j=0;j<1600;++j)fe.tickPrepared(plan);
  check(std::abs(fe.level-.5f)<1e-4f,"filter envelope sustain");fe.stop();for(int j=0;j<1500;++j)fe.tickPrepared(plan);check(fe.stage==cosmos::Env::off,"filter envelope release");
 }
 {
  for(double sr:{44100.,48000.,96000.})for(int model=54;model<72;++model){
    cosmos::FilterState st;cosmos::FilterPlan p({model,1200,.8f,.2f,false,.5f},sr);
    double energy=0;for(int j=0;j<8192;++j){float x=j<4096?.5f*float(std::sin(2*cosmos::pi*330*j/sr)):0.f;float y=st.tick(x,p);check(std::isfinite(y)&&std::abs(y)<100,"ultimate filter bounded");energy+=double(y)*y;}
    check(energy>1e-10,"ultimate filter nonzero");
  }
  for(double sr:{44100.,48000.,96000.}){
    cosmos::FilterState st;cosmos::FilterPlan p({71,440,1,0},sr);
    int crossings=0;float previous=0;double energy=0;
    for(int j=0;j<int(sr);++j){float y=st.tick(j==0?.5f:0.f,p);if(j>=int(sr/2)){if(previous<=0&&y>0)++crossings;energy+=double(y)*y;}previous=y;}
    check(std::abs(2*crossings-440)<=4&&energy>1e-4,"self resonator frequency and sustained energy");
  }
  // Compare ADAA shaper to midpoint-free direct saturation at a coherent high tone.
  // Third harmonic folds from 30 kHz to 18 kHz at 48 kHz.
  double ar=0,ai=0,dr=0,di=0;float previous=0;
  for(int j=0;j<4800;++j){float x=2*float(std::sin(2*cosmos::pi*10000*j/48000)),delta=x-previous;
    float a=std::abs(delta)>.001f?(cosmos::FilterState::asymmetricPrimitive(x)-cosmos::FilterState::asymmetricPrimitive(previous))/delta:cosmos::FilterState::asymmetricShape(.5f*(x+previous));
    float d=cosmos::FilterState::asymmetricShape(x);previous=x;
    double c=std::cos(2*cosmos::pi*18000*j/48000),s=std::sin(2*cosmos::pi*18000*j/48000);ar+=a*c;ai+=a*s;dr+=d*c;di+=d*s;}
  check(std::hypot(ar,ai)<std::hypot(dr,di),"ADAA reduces selected folded third harmonic");
 }
 {
  double minRms=1e9,maxRms=0;
  for(double sr:{44100.,48000.,96000.}){
    cosmos::FilterState st;cosmos::FilterPlan p({71,440,1,0},sr);double sum=0;
    for(int j=0;j<int(sr*2);++j){float y=st.tick(j==0?.5f:0.f,p);if(j>=int(sr))sum+=double(y)*y;}
    double rms=std::sqrt(sum/int(sr));minRms=std::min(minRms,rms);maxRms=std::max(maxRms,rms);
  }
  check(minRms>.1&&maxRms/minRms<1.03,"self resonator steady amplitude across sample rates");
  for(int model:{26,27,28,29,49,50}){
    cosmos::FilterState used,fresh;cosmos::FilterPlan p({model,330,.9f,0},48000);
    for(int j=0;j<10000;++j)used.tick(.2f,p);
    used.reset();
    for(int j=0;j<10000;++j){float x=j==0?.4f:0.f;check(used.tick(x,p)==fresh.tick(x,p),"comb reset no stale history");}
  }
 }
 {
  cosmos::LfoParams p;p.depth=1;p.rate=2;cosmos::LfoState s;int rises=0;float prev=0;
  for(int i=0;i<48000;++i){float y=s.tick(p,cosmos::lfoHz(p,120)/48000);if(y>0&&prev<=0)++rises;prev=y;check(std::isfinite(y)&&std::abs(y)<=1,"LFO bounded");}
  check(rises==2,"LFO frequency");p.division=3;check(cosmos::lfoHz(p,90)==1.5,"LFO tempo sync");
  for(int shape=0;shape<6;++shape)for(int j=0;j<1000;++j){float y=cosmos::lfoWave(shape,j/1000.);check(std::isfinite(y)&&std::abs(y)<=1,"LFO shape range");}
  cosmos::Engine dry,wet,split;dry.prepare(48000);wet.prepare(48000);split.prepare(48000);
  cosmos::Patch a,b; b=a;b.lfo[0].destination=3;b.lfo[0].depth=.8f;b.lfo[0].rate=5;
  for(auto* e:{&dry,&wet,&split})e->noteOn(0,60,.8f);
  double diff=0;
  for(int block=0;block<50;++block){std::array<float,128> l{},r{},ll{},rr{},sl{},sr{};dry.render(l.data(),r.data(),128,a);wet.render(ll.data(),rr.data(),128,b);split.render(sl.data(),sr.data(),19,b);split.render(sl.data()+19,sr.data()+19,109,b);for(int j=0;j<128;++j){diff+=std::abs(ll[j]-l[j]);check(std::abs(ll[j]-sl[j])<1e-6f&&std::abs(rr[j]-sr[j])<1e-6f,"amplitude LFO independent of render partition");}}
  check(diff>.01,"LFO actual modulation");
 }
 {
  cosmos::LfoParams p;p.depth=1;
  for(int shape=0;shape<12;++shape)for(int j=0;j<2048;++j){p.shape=shape;p.polarity=0;auto a=cosmos::lfoAt(p,j/512.-2);p.polarity=1;auto b=cosmos::lfoAt(p,j/512.-2);check(std::isfinite(a)&&std::abs(a)<=1.00001f&&b>=0&&b<=1.00001f&&std::abs(b-(.5f+.5f*a))<1e-6f,"advanced waveform and polarity");}
  p.shape=9;p.polarity=0;check(std::abs(cosmos::lfoAt(p,.999999)-cosmos::lfoAt(p,1.000001))<1e-5f,"progressive random continuity");
  for(int target:{3,5,6,7,8}){
    auto a=std::make_unique<cosmos::Engine>(),b=std::make_unique<cosmos::Engine>();a->prepare(48000);b->prepare(48000);
    cosmos::Patch dry;for(int k=1;k<4;++k)dry.layer[k].enabled=false;auto& o=dry.layer[0].osc[0];if(target==6){o.mode=cosmos::OscMode::wavetable;o.morph=.5f;}if(target>=7){o.mode=cosmos::OscMode::granular;o.grain.source=1;o.grain.density=20;o.grain.position=.5f;}
    auto wet=dry;wet.lfo[0].destination=target;wet.lfo[0].depth=.8f;wet.lfo[0].rate=4;wet.lfo[0].mode=1;
    std::array<float,128> z{},zz{};b->render(z.data(),zz.data(),128,wet);
    a->noteOn(0,60,.8f);b->noteOn(0,60,.8f);double delta=0;
    for(int block=0;block<120;++block){std::array<float,128> l{},r{},ll{},rr{};a->render(l.data(),r.data(),128,dry);b->render(ll.data(),rr.data(),128,wet);for(int j=0;j<128;++j){check(std::isfinite(ll[j])&&std::isfinite(rr[j]),"advanced LFO output finite");delta+=std::abs(ll[j]-l[j]);}}
    check(delta>.001,"advanced LFO actual destination");
  }
 }
 {
  for(int mode=0;mode<3;++mode)for(int curve=0;curve<3;++curve)for(int play=0;play<3;++play){
    cosmos::ModEnvParams p;p.mode=mode;p.curve=curve;p.play=play;p.depth=1;p.attack=.01f;p.hold=.01f;p.decay=.01f;p.segmentTime=.01f;p.release=.01f;p.velocity=1;
    cosmos::ModEnvPlan plan(p,48000,120);cosmos::ModEnvState s;s.start();double energy=0;
    for(int j=0;j<4800;++j){float y=s.tick(plan,.5f);check(std::isfinite(y)&&y>=0&&y<=.500001f,"mod envelope bounded and velocity");energy+=y*y;}
    check(energy>0,"mod envelope signal");if(play==2)check(s.stage==cosmos::ModEnvState::off,"one shot complete");if(play==1)check(s.stage!=cosmos::ModEnvState::off,"loop remains active");
    s.stop();for(int j=0;j<1000;++j)s.tick(plan,.5f);check(s.stage==cosmos::ModEnvState::off,"envelope release complete");
  }
  cosmos::ModEnvParams p;p.sync=1;p.attack=1;p.depth=1;cosmos::ModEnvPlan plan(p,48000,120);cosmos::ModEnvState s;s.start();for(int j=0;j<12000;++j)s.tick(plan,1);check(std::abs(s.level-.5f)<1e-5f,"beat envelope timing");
  auto a=std::make_unique<cosmos::Engine>(),b=std::make_unique<cosmos::Engine>();a->prepare(48000);b->prepare(48000);cosmos::Patch dry,wet;wet.modEnv[11].destination=3;wet.modEnv[11].depth=-.8f;wet.modEnv[11].layer=1;a->noteOn(0,60,.8f);b->noteOn(0,60,.8f);double diff=0;
  for(int block=0;block<100;++block){std::array<float,128> l{},r{},ll{},rr{};a->render(l.data(),r.data(),128,dry);b->render(ll.data(),rr.data(),128,wet);for(int j=0;j<128;++j){check(std::isfinite(ll[j]),"mod env audio finite");diff+=std::abs(ll[j]-l[j]);}}
  check(diff>.01,"twelfth mod envelope actual audio route");
 }
 {
  auto a=std::make_unique<cosmos::Engine>(),b=std::make_unique<cosmos::Engine>();a->prepare(48000);b->prepare(48000);
  cosmos::Patch dry,wet;for(int k=1;k<4;++k){dry.layer[k].enabled=false;wet.layer[k].enabled=false;}
  for(auto& m:wet.matrix)m={true,23,3,1,0,-.01f};
  a->noteOn(0,60,.8f);b->noteOn(0,60,.8f);b->controller(0,1,127);
  double energyA=0,energyB=0;
  for(int block=0;block<100;++block){std::array<float,128> l{},r{},ll{},rr{};a->render(l.data(),r.data(),128,dry);b->render(ll.data(),rr.data(),128,wet);for(int j=0;j<128;++j){check(std::isfinite(ll[j]),"64 route output finite");energyA+=double(l[j])*l[j];energyB+=double(ll[j])*ll[j];}}
  check(energyA>0&&std::abs(std::sqrt(energyB/energyA)-.36)<.001,"64 routes additive CC1 modulation");
  for(int source:{1,8,9,20,21,22,24,25,26,154}){
    a->prepare(48000);b->prepare(48000);wet=dry;wet.matrix[63]={true,source,3,1,0,-.8f};
    a->noteOn(0,60,.8f);b->noteOn(0,60,.8f);b->pressure(0,100);b->polyAftertouch(0,60,100);b->controller(0,127,100);
    double diff=0;for(int block=0;block<100;++block){std::array<float,128> l{},r{},ll{},rr{};a->render(l.data(),r.data(),128,dry);b->render(ll.data(),rr.data(),128,wet);for(int j=0;j<128;++j)diff+=std::abs(l[j]-ll[j]);}check(diff>.001,"matrix source active without direct route");
  }
 }
 {
  cosmos::MatrixRoute r{true,155,3,1,1,1};r.curve=1;
  check(std::abs(cosmos::matrixValue(.25f,r)+.25f)<1e-6f,"signed curve");r.curve=2;check(std::abs(cosmos::matrixValue(.625f,r)-.5f)<1e-6f,"root curve");
  auto a=std::make_unique<cosmos::Engine>(),b=std::make_unique<cosmos::Engine>();a->prepare(48000);b->prepare(48000);cosmos::Patch dry,wet;
  for(int k=1;k<4;++k){dry.layer[k].enabled=false;wet.layer[k].enabled=false;}
  dry.layer[0].osc[1].level=.6f;wet=dry;wet.macros[7]=1;wet.matrix[63]={true,162,5,1,0,1,2,0,0};
  a->noteOn(0,60,.8f);b->noteOn(0,60,.8f);double diff=0;
  for(int block=0;block<50;++block){std::array<float,128> l{},r{},ll{},rr{};a->render(l.data(),r.data(),128,dry);b->render(ll.data(),rr.data(),128,wet);for(int j=0;j<128;++j){check(std::isfinite(ll[j]),"macro target finite");diff+=std::abs(ll[j]-l[j]);}}
  check(diff>.01&&std::abs(b->matrixValues()[63]-1)<1e-6f,"macro 8 target oscillator 2 and telemetry");
  b->prepare(48000);wet=dry;wet.matrix[0]={true,23,3,1,0,1,0,0,50};b->noteOn(0,60,.8f);std::array<float,128> l{},rr{};b->render(l.data(),rr.data(),128,wet);b->controller(0,1,127);b->render(l.data(),rr.data(),128,wet);auto sm=b->matrixValues()[0];check(sm>0&&sm<.1f,"MIDI smoothing actual");for(int j=0;j<200;++j)b->render(l.data(),rr.data(),128,wet);check(b->matrixValues()[0]>.99f,"MIDI smoothing converges");
 }
 {
  cosmos::MatrixRoute r{true,155,3,1,0,1};r.curve=4;r.points={0,.1f,.8f,.4f,1};
  check(std::abs(cosmos::matrixValue(.375f,r)-.45f)<1e-6f,"custom curve interpolation");
  r.polarity=1;check(std::abs(cosmos::matrixValue(.3125f,r)+.45f)<1e-6f,"custom curve signed interpolation");
  auto e=std::make_unique<cosmos::Engine>();e->prepare(48000);cosmos::Patch p;p.lfo[0].destination=3;p.lfo[0].depth=.5f;p.lfo[0].rate=2;e->noteOn(0,60,.8f);std::array<float,128> l{},rr{};e->render(l.data(),rr.data(),128,p);check(std::abs(e->lfoPhases()[0]-127.f*2/48000)<1e-5f,"LFO phase telemetry");
 }
 {
  cosmos::ModEnvParams p;p.free.enabled=true;p.free.count=4;p.free.x={0,.25f,.75f,1};p.free.y={0,1,.2f,.5f};p.free.curve[0]=1;p.segmentTime=1;p.depth=1;p.release=.01f;
  cosmos::ModEnvPlan plan(p,48000,120);check(std::abs(cosmos::freeEnvelopeValue(plan,.125f)-.25f)<1e-6f,"free envelope segment curve");
  cosmos::ModEnvState s;s.start();for(int i=0;i<48001;++i)s.tick(plan,1);check(s.stage==cosmos::ModEnvState::sustain&&std::abs(s.level-.5f)<1e-5f,"free envelope sustain");s.stop();for(int i=0;i<500;++i)s.tick(plan,1);check(s.stage==cosmos::ModEnvState::off,"free envelope release");
  auto a=std::make_unique<cosmos::Engine>(),b=std::make_unique<cosmos::Engine>();a->prepare(48000);b->prepare(48000);cosmos::Patch ref;ref.experimentalMatrixFast=false;ref.modEnv[0]=p;
  for(int j=0;j<64;++j)ref.matrix[j]={true,1+j%20,3,j%5,0,.01f};auto fast=ref;fast.experimentalMatrixFast=true;
  for(int j=0;j<32;++j){a->noteOn(0,40+j,.7f);b->noteOn(0,40+j,.7f);}
  for(int block=0;block<120;++block){std::array<float,128> l{},r{},ll{},rr{};a->render(l.data(),r.data(),128,ref);b->render(ll.data(),rr.data(),128,fast);for(int j=0;j<128;++j)check(l[j]==ll[j]&&r[j]==rr[j]&&std::isfinite(l[j]),"64 route layer range exact AB");}
 }
 {
  // Individual sources and every route slot, verified via actual voice telemetry.
  auto e=std::make_unique<cosmos::Engine>();e->prepare(48000);cosmos::Patch p;
  for(int j=0;j<8;++j){p.lfo[j].shape=0;p.lfo[j].rate=float(j+1);p.lfo[j].phase=.25f;}
  for(int j=0;j<12;++j){auto& ep=p.modEnv[j];ep.free.enabled=true;ep.free.count=16;ep.segmentTime=.001f;for(int k=0;k<16;++k){ep.free.x[k]=k/15.f;ep.free.y[k]=k/15.f;ep.free.curve[k]=k%3;}}
  for(int j=0;j<8;++j)p.macros[j]=(j+1)/8.f;
  for(int j=0;j<64;++j){int source=j<20?j+1:j<28?155+j-20:21;p.matrix[j]={true,source,3,1,0,.01f};}
  e->noteOn(0,60,.8f);std::array<float,128> l{},r{};e->render(l.data(),r.data(),128,p);
  auto values=e->matrixValues();auto phases=e->lfoPhases();
  for(int j=0;j<8;++j){check(std::abs(phases[j]-127.f*(j+1)/48000)<1e-5f,"individual LFO phase");check(values[j]>.009f,"individual LFO route");check(std::abs(values[20+j]-.01f*p.macros[j])<1e-6f,"individual macro route");}
  for(int j=0;j<12;++j){check(std::abs(values[8+j]-.01f)<1e-6f,"individual free envelope route");auto ep=p.modEnv[j];cosmos::ModEnvPlan plan(ep,48000,120);for(int k=0;k<16;++k)check(std::abs(cosmos::freeEnvelopeValue(plan,k/15.f)-k/15.f)<1e-5f,"all 192 free envelope points");}
  for(int j=28;j<64;++j)check(std::abs(values[j]-.008f)<1e-6f,"individual route slot");
  // MIDI per-channel pressure, poly pressure, pitch and CC; no channel leakage.
  e->prepare(48000);p=cosmos::Patch{};for(int j=0;j<4;++j)p.matrix[j]={true,24+j,3,1,0,.1f};
  e->noteOn(0,60,.8f);e->pressure(1,127);e->polyAftertouch(1,60,127);e->controller(1,0,127);e->render(l.data(),r.data(),128,p);values=e->matrixValues();check(values[0]==0&&values[1]==0&&values[3]==0,"MIDI channel isolation");
  e->pressure(0,127);e->polyAftertouch(0,60,64);e->pitch(0,12288);e->controller(0,0,100);e->render(l.data(),r.data(),128,p);values=e->matrixValues();check(std::abs(values[0]-.1f)<1e-6f&&std::abs(values[1]-.1f*64/127)<1e-6f&&std::abs(values[2]-.075f)<1e-6f&&std::abs(values[3]-.1f*100/127)<1e-6f,"MIDI source values");
  // Host PPQ supplied to engine: seek, tempo change, loop wrap and fallback.
  e->prepare(48000);p=cosmos::Patch{};p.lfo[0].mode=2;p.lfo[0].division=3;p.matrix[0]={true,1,3,1,0,.1f};p.transportValid=true;e->noteOn(0,60,.8f);
  for(double bpm:{60.,120.,180.})for(double ppq:{7.25,.125,-.5}){p.bpm=bpm;p.ppq=ppq;e->render(l.data(),r.data(),128,p);double end=ppq+127*bpm/(60*48000);check(std::abs(e->lfoPhases()[0]-(end-std::floor(end)))<1e-5,"transport phase seek and tempo");}
  p.transportValid=false;e->render(l.data(),r.data(),128,p);check(e->lfoPhases()[0]>=0&&e->lfoPhases()[0]<1,"transport fallback");
 }
 {
  for(int power:{0,1})for(int x=0;x<=10;++x)for(int y=0;y<=10;++y){auto w=cosmos::nexusWeights(x/10.f,y/10.f,power);float sum=0;for(auto a:w)sum+=power?a*a:a;check(std::abs(sum-1)<1e-6f,"NEXUS gain law");}
  for(int corner=0;corner<4;++corner){auto w=cosmos::nexusWeights(float(corner%2),corner<2?1.f:0.f,false);for(int j=0;j<4;++j)check(w[j]==float(j==corner),"NEXUS corner isolation");}
  auto a=std::make_unique<cosmos::Engine>(),b=std::make_unique<cosmos::Engine>();a->prepare(48000);b->prepare(48000);cosmos::Patch dry,wet;for(int j=1;j<4;++j)dry.layer[j].enabled=false;wet=dry;wet.nexus.enabled=true;wet.nexus.x=0;wet.nexus.y=1;wet.nexus.smooth=0;
  a->noteOn(0,60,.8f);b->noteOn(0,60,.8f);for(int block=0;block<16;++block){std::array<float,128> l{},r{},ll{},rr{};a->render(l.data(),r.data(),128,dry);b->render(ll.data(),rr.data(),128,wet);for(int j=0;j<128;++j)check(l[j]==ll[j]&&r[j]==rr[j],"NEXUS A matches isolated layer");}
  wet.nexus.macroX=8;wet.macros[7]=.75f;wet.nexus.ccY=74;b->controller(0,74,127);wet.matrix[0]={true,163,3,1,0,.1f};wet.matrix[1]={true,164,3,1,0,.1f};std::array<float,128> l{},r{};b->render(l.data(),r.data(),128,wet);auto v=b->matrixValues();check(std::abs(v[0]-.075f)<1e-6f&&std::abs(v[1]-.1f)<1e-6f,"NEXUS macro MIDI matrix sources");
  wet.nexus.smooth=100;wet.nexus.macroX=0;wet.nexus.x=0;b->render(l.data(),r.data(),128,wet);check(b->nexusPosition()[0]>.7f&&b->nexusPosition()[0]<.75f,"NEXUS smooth transition");
 }
 {
 cosmos::Patch p;p.layer[0].cutoff=100;p.layer[1].cutoff=10000;p.layer[0].tune=-12;p.layer[1].tune=12;p.morph.enabled=true;
 auto z=p;cosmos::applyMorph(z,.5f,1);check(std::abs(z.layer[0].cutoff-1000)<.01f,"morph logarithmic cutoff");check(z.layer[0].tune==-12,"morph protected tuning");check(p.layer[0].cutoff==100,"morph original intact");
 z=p;z.morph.family[3]=false;cosmos::applyMorph(z,1,1);check(z.layer[0].cutoff==100,"morph filter family lock");z=p;z.morph.amount=0;cosmos::applyMorph(z,1,1);check(z.layer[0].cutoff==100,"morph zero amount");z=p;z.morph.protectTune=false;cosmos::applyMorph(z,1,1);check(z.layer[0].tune==12,"morph corner tuning");
 auto a=std::make_unique<cosmos::Engine>();a->prepare(48000);p.nexus.enabled=true;p.nexus.x=.5f;p.nexus.y=1;a->noteOn(0,60,.8f);std::array<float,128> l{},r{};a->render(l.data(),r.data(),128,p);for(auto v:l)check(std::isfinite(v),"morph render finite");
 }
 {
 cosmos::MotionRecorder rec;rec.start(4,true);for(int j=0;j<=1024;++j)rec.capture(float(j)/1024,.25f,4./1024);check(rec.clip.count==1024,"motion capacity");auto a=rec.clip.at(.5,0);check(std::abs(a[0]-.5f)<.01f&&std::abs(a[1]-.25f)<1e-6f,"motion interpolation");auto b=rec.clip.at(1.25,1),c=rec.clip.at(.25,2),d=rec.clip.at(1.25,3);check(std::abs(b[0]-.25f)<.01f&&std::abs(c[0]-.75f)<.01f&&std::abs(d[0]-.75f)<.01f,"motion playback modes");auto f=cosmos::motionTransform({1,.5f},1,90,false,false);check(std::abs(f[0]-.5f)<1e-5f&&std::abs(f[1]-1)<1e-5f,"motion rotation");rec.start(8,false);rec.capture(.2f,.8f,.1);rec.finish();check(rec.clip.count>0&&rec.clip.duration>0,"motion early stop");
 }
 {
 for(int i=0;i<50;++i){auto tr=cosmos::factoryTrajectory(i);check(tr.count==96,"trajectory factory size");auto c=tr.clip(4,true);for(int j=0;j<c.count;++j)check(std::isfinite(c.x[j])&&c.x[j]>=0&&c.x[j]<=1&&c.y[j]>=0&&c.y[j]<=1,"trajectory bounded");if(tr.closed)check(std::abs(c.x[0]-c.x[c.count-1])<1e-6f&&std::abs(c.y[0]-c.y[c.count-1])<1e-6f,"closed trajectory");tr.curve=true;auto q=tr.at(.42f);check(std::isfinite(q[0])&&std::isfinite(q[1]),"Bezier trajectory");}
 auto q=cosmos::shapeTrajectory({1,0},.5f,.5f,.5f,.5f,0,0);check(std::abs(q[0]-.75f)<1e-6f&&std::abs(q[1]-.25f)<1e-6f,"trajectory scale");
 }
 {
 for(int mode=0;mode<7;++mode){cosmos::MutationRng a(4711),b(4711);for(int f=0;f<8;++f)for(int i=0;i<128;++i){float v=i/127.f;auto x=cosmos::mutationValue(v,1,mode,f,a),y=cosmos::mutationValue(v,1,mode,f,b);check(x==y&&x>=0&&x<=1,"deterministic bounded mutation");check(cosmos::mutationValue(v,0,mode,f,a)==v,"zero mutation");(void)cosmos::mutationValue(v,0,mode,f,b);}}
 }
 {
  for(int n:{64,128,512,1024,1536}){auto a=std::make_unique<cosmos::Engine>(),b=std::make_unique<cosmos::Engine>();a->prepare(48000);b->prepare(48000);cosmos::Patch p;p.nexus.enabled=true;p.nexus.power=true;p.nexus.smooth=30;p.morph.enabled=true;p.morph.amount=.6f;p.layer[1].cutoff=2000;p.layer[2].osc[0].morph=.7f;
  for(int j=0;j<8;++j){p.lfo[j].mode=j%3;p.lfo[j].division=3;p.lfo[j].rate=.2f+j;p.lfo[j].depth=.15f;p.lfo[j].destination=3;}
  for(int j=0;j<64;++j){p.matrix[j]={true,j%2?163+j%2:155+j%8,3+j%2,j%5,0,.02f};if(j<20)p.matrix[j].source=j+1;else if(j<28)p.matrix[j].source=21+j%8;}
  p.macros.fill(.7f);p.transportValid=true;p.bpm=123;p.ppq=2.5;
  for(int j=0;j<8;++j){a->noteOn(0,48+j,.7f);b->noteOn(0,48+j,.7f);}a->controller(0,1,65);b->controller(0,1,65);
  for(int block=0;block<8;++block){p.nexus.x=block/7.f;p.nexus.y=1-p.nexus.x;auto ref=p;ref.experimentalNexusShared=false;std::vector<float> l(n),r(n),ll(n),rr(n);a->render(l.data(),r.data(),n,p);b->render(ll.data(),rr.data(),n,ref);for(int i=0;i<n;++i)check(std::abs(l[i]-ll[i])<1e-6f&&std::abs(r[i]-rr[i])<1e-6f,"shared NEXUS/MORPH/LFO/matrix A/B");p.ppq+=n*123./(48000.*60);}
  }
 }
 {
 cosmos::FxRack rack;auto stateStorage=std::make_unique<cosmos::FxRackState>();auto& state=*stateStorage;std::array<float,8> macros{};float l=.25f,r=-.5f;state.tick(l,r,rack,48000,macros);check(l==.25f&&r==-.5f,"FX empty rack identity");
 for(int type=1;type<49;++type){for(auto& slot:state.slots)slot.reset();rack={};rack.slots[0].type=type;rack.slots[0].enabled=true;for(int j=0;j<2048;++j){l=.35f*std::sin(j*.03f);r=-l;state.tick(l,r,rack,48000,macros);check(std::isfinite(l)&&std::isfinite(r),"FX finite");}rack.slots[0].enabled=false;for(int j=0;j<512;++j){l=.25f;r=-.5f;state.tick(l,r,rack,48000,macros);}check(l==.25f&&r==-.5f,"FX bypass ramp reaches dry");}
 auto a=std::make_unique<cosmos::Engine>(),b=std::make_unique<cosmos::Engine>();a->prepare(48000);b->prepare(48000);cosmos::Patch p,q;p.fx[4].slots[0]={1,true,1,1,1,1,.5f,0,0};a->noteOn(0,60,.8f);b->noteOn(0,60,.8f);std::array<float,1024> x{},y{},xx{},yy{};a->render(x.data(),y.data(),1024,p);b->render(xx.data(),yy.data(),1024,q);check(std::abs(x[800]-4*xx[800])<1e-5f,"master gain effect actual engine");
 }
 {
 for(double sr:{44100.,48000.,96000.,192000.})for(int type=9;type<49;++type){auto slotStorage=std::make_unique<cosmos::FxSlotState>();auto& s=*slotStorage;cosmos::FxParams p;p.enabled=true;p.type=type;p.a=.3f;p.b=.8f;p.autoGain=true;p.quality=2;std::array<float,8> macros{};for(int j=0;j<4096;++j){float l=.8f*std::sin(j*.3f),r=.7f*std::sin(j*.21f);s.tick(l,r,p,sr,macros);check(std::isfinite(l)&&std::isfinite(r)&&std::isfinite(s.reduction),"FX analog dynamics finite");}p.enabled=false;for(int j=0;j<2048;++j){float l=.2f,r=.3f;s.tick(l,r,p,sr,macros);if(j==2047)check(l==.2f&&r==.3f,"FX new bypass");}}
 auto slotStorage=std::make_unique<cosmos::FxSlotState>();auto& s=*slotStorage;cosmos::FxParams p;p.enabled=true;p.type=14;p.a=.5f;std::array<float,8> macros{};float l=0,r=0;for(int j=0;j<1024;++j){l=.8f;r=-.6f;s.tick(l,r,p,48000,macros);}check(std::abs(l-.0316228f)<1e-5f&&s.reduction>20,"linked limiter ceiling");check(std::abs(r/l+.75f)<1e-4f,"limiter stereo link");
 }
 {
 for(double sr:{44100.,48000.,96000.,192000.})for(int type=29;type<49;++type){auto slotStorage=std::make_unique<cosmos::FxSlotState>();auto& s=*slotStorage;s.prepare();cosmos::FxParams p;p.enabled=true;p.type=type;p.a=.4f;p.b=.8f;p.sync=true;p.stereo=.75f;std::array<float,8> macros{};double diff=0;for(int j=0;j<20000;++j){float dry=.4f*std::sin(j*.07f),l=dry,r=.3f*std::sin(j*.13f);s.tick(l,r,p,sr,macros);check(std::isfinite(l)&&std::isfinite(r),"modulation finite");diff+=std::abs(l-dry);}check(diff>.01,"modulation changes signal");p.enabled=false;for(int j=0;j<2048;++j){float l=.2f,r=.3f;s.tick(l,r,p,sr,macros);if(j==2047)check(l==.2f&&r==.3f,"modulation bypass");}}
 check(std::abs(cosmos::modulationHz(.5f,true,120)-2.f)<1e-6f,"tempo modulation division");

 check(std::abs(cosmos::delaySeconds(10.f/15,true,120)-.5f)<1e-6f,"quarter note echo");
 check(std::abs(cosmos::delaySeconds(11.f/15,true,120)-2.f/3)<1e-6f,"triplet echo");
 check(std::abs(cosmos::delaySeconds(12.f/15,true,120)-.75f)<1e-6f,"dotted echo");
 for(double sr:{44100.,48000.,96000.,192000.}){
  for(int type=49;type<64;++type){
   auto slotStorage=std::make_unique<cosmos::FxSlotState>();auto& s=*slotStorage;s.prepare(sr);cosmos::FxParams p;p.enabled=true;p.type=type;p.a=.35f;p.b=1;p.delayFeedbackR=.72f;std::array<float,8> m{};
   double tail=0;const int n=int(sr*.4);
   for(int j=0;j<n;++j){float l=j<int(sr*.05)?(.7f*std::sin(j*.07f)):0,r=0;s.tick(l,r,p,sr,m);check(std::isfinite(l)&&std::isfinite(r)&&std::abs(l)<=4.01f&&std::abs(r)<=4.01f,"echo bounded");if(j>int(sr*.06))tail+=std::abs(l)+std::abs(r);}
   check(tail>.001,"echo audible tail");p.delayFreeze=true;
   for(int j=0;j<int(sr*.15);++j){float l=0,r=0;s.tick(l,r,p,sr,m);check(std::isfinite(l)&&std::isfinite(r),"freeze finite");}
   p.enabled=false;for(int j=0;j<2048;++j){float l=.2f,r=.3f;s.tick(l,r,p,sr,m);if(j==2047)check(l==.2f&&r==.3f,"echo bypass");}
  }
 }
 {cosmos::EchoState e;e.prepare(48000);cosmos::FxParams p;p.b=0;p.delayFeedbackR=0;p.delayTone=1;float early=0,arrival=0;for(int j=0;j<=240;++j){float x[2]={j==0?1.f:0.f,0};e.tick(x,49,0,0,p,48000);if(j<240)early+=std::abs(x[0]);else arrival=x[0];}check(early<1e-5f&&arrival>.99f,"digital echo impulse timing");}

 }

 {
 static_assert(cosmos::fxTypes==101);
 std::array<double,15> signatures{};
 for(double sr:{44100.,48000.,96000.,192000.}){
  for(int type=64;type<79;++type){
   auto slotStorage=std::make_unique<cosmos::FxSlotState>();auto& s=*slotStorage;s.prepare(sr);cosmos::FxParams p;p.type=type;p.enabled=true;p.a=.6f;p.b=.75f;p.stereo=.6f;p.delayFeedbackR=.65f;p.delayTone=.7f;
   std::array<float,8> m{};double tail=0,weighted=0;
   for(int j=0;j<int(sr*.65);++j){
    float l=j<int(sr*.025)? .45f*std::sin(j*.09f):0,r=j<int(sr*.025)? .3f*std::cos(j*.071f):0;
    s.tick(l,r,p,sr,m);check(std::isfinite(l)&&std::isfinite(r)&&std::abs(l)<=4.01f&&std::abs(r)<=4.01f,"reverb bounded");
    if(j>int(sr*.04)){tail+=double(l)*l+double(r)*r;weighted+=(std::abs(l)+std::abs(r))*(1.+double(j)/sr);}
   }
   check(tail>1e-7,"reverb produces tail");if(sr==48000)signatures[type-64]=weighted;
   p.delayFreeze=true;for(int j=0;j<int(sr*.2);++j){float l=0,r=0;s.tick(l,r,p,sr,m);check(std::isfinite(l)&&std::isfinite(r),"reverb freeze finite");}
   p.enabled=false;for(int j=0;j<2048;++j){float l=.2f,r=.3f;s.tick(l,r,p,sr,m);if(j==2047)check(l==.2f&&r==.3f,"reverb bypass");}
  }
 }
 for(int i=0;i<15;++i)for(int j=i+1;j<15;++j)check(std::abs(signatures[i]-signatures[j])>1e-7,"reverb modes have distinct signatures");
 {std::array<float,8> x={1,2,3,4,5,6,7,8};double before=0,after=0;for(float v:x)before+=v*v;cosmos::ReverbState::hadamard(x);for(float v:x)after+=v*v;check(std::abs(before-after)<1e-4,"orthogonal reverb matrix energy");}
 }

 {
 std::cerr<<"CosmosFoundation: spectral DSP"<<std::endl;
 // FFT round-trip, streaming latency and amplitude reconstruction.
 cosmos::CreativeFFT fft;fft.prepare();std::array<cosmos::CreativeFFT::C,512> x{};
 for(int j=0;j<512;++j)x[j]={std::sin(j*.13f),std::cos(j*.07f)};
 auto ref=x;fft.fft(x,false);fft.fft(x,true);
 for(int j=0;j<512;++j)check(std::abs(x[j]-ref[j])<2e-5f,"creative FFT roundtrip");
 double error=0,energy=0;
 for(int j=0;j<4096;++j){float in=.3f*std::sin(j*.123f);float v[2]={in,in};fft.tick(v,80,.5f,0,false,48000);if(j>=1536){float expected=.3f*std::sin((j-512)*.123f);error+=std::abs(v[0]-expected);energy+=std::abs(expected);}}
 check(error/std::max(energy,1e-9)<1e-4,"WOLA reconstruction with 512 sample latency");
 fft.reset();double shiftedSin=0,shiftedCos=0,originalSin=0,originalCos=0;
 for(int j=0;j<8192;++j){float v[2]={.3f*std::sin(cosmos::CreativeFFT::tau*16*j/512),0};fft.tick(v,82,.5f+1.f/64.f,1,false,48000);if(j>=4096){double p=cosmos::CreativeFFT::tau*j/512;shiftedSin+=v[0]*std::sin(17*p);shiftedCos+=v[0]*std::cos(17*p);originalSin+=v[0]*std::sin(16*p);originalCos+=v[0]*std::cos(16*p);}}
 check(std::hypot(shiftedSin,shiftedCos)>400&&std::hypot(originalSin,originalCos)<10,"spectral shift one FFT bin");
 for(double sr:{44100.,48000.,96000.,192000.})for(int type=79;type<cosmos::fxTypes;++type){
  auto slotStorage=std::make_unique<cosmos::FxSlotState>();auto& s=*slotStorage;s.prepare(sr);cosmos::FxParams p;p.enabled=true;p.type=type;p.a=.72f;p.b=.76f;p.sync=true;
  std::array<float,8> m{};double total=0,diff=0;
  for(int j=0;j<int(sr*.3);++j){float dry=.32f*std::sin(j*.064f)+.15f*std::sin(j*.171f),l=dry,r=.22f*std::cos(j*.091f);s.tick(l,r,p,sr,m);check(std::isfinite(l)&&std::isfinite(r)&&std::abs(l)<=4.01f&&std::abs(r)<=4.01f,"creative finite bounded");if(j>int(sr*.15)){total+=std::abs(l)+std::abs(r);diff+=std::abs(l-dry);}}
  check(total>1e-4&&diff>1e-4,"creative processes audio");
  p.enabled=false;for(int j=0;j<2048;++j){float l=.2f,r=.3f;s.tick(l,r,p,sr,m);if(j==2047)check(l==.2f&&r==.3f,"creative bypass");}
 }
 }

 {
 std::cerr<<"CosmosFoundation: SIMD and latency"<<std::endl;
 {std::array<float,257> a{},b{},c{},w{};for(int j=0;j<257;++j){a[j]=b[j]=.1f*std::sin(j*.2f);c[j]=std::cos(j*.07f);w[j]=.5f+.5f*std::sin(j*.03f);}cosmos::fxWindowAdd(a.data(),c.data(),w.data(),257,0);cosmos::fxWindowAdd(b.data(),c.data(),w.data(),257,2);for(int j=0;j<257;++j)check(std::abs(a[j]-b[j])<2e-7f,"FFT overlap SIMD A/B");}
 {cosmos::CreativeFFT f;f.prepare();for(int size:{512,1024,2048,4096}){f.select(size);auto aStorage=std::make_unique<std::array<cosmos::CreativeFFT::C,4096>>(),bStorage=std::make_unique<std::array<cosmos::CreativeFFT::C,4096>>();auto& a=*aStorage;auto& b=*bStorage;for(int j=0;j<size;++j)a[j]=b[j]={std::sin(j*.123f),std::cos(j*.043f)};f.fft(a,false,0);f.fft(b,false,2);for(int j=0;j<size;++j)check(std::abs(a[j]-b[j])<.002f,"FFT butterfly SIMD A/B");}}
 for(int size:{512,1024,2048,4096}){
  cosmos::CreativeFFT f;f.prepare();f.select(size);
  double err=0,energy=0;for(int j=0;j<size*5;++j){float x=.25f*std::sin(j*.071f),v[2]={x,x};f.tick(v,80,.5f,0,false,48000);if(j>=size*3){float expected=.25f*std::sin((j-size)*.071f);err+=std::abs(v[0]-expected);energy+=std::abs(expected);}}
  check(err/std::max(energy,1e-9)<2e-4,"HD FFT overlap add");
  auto slotStorage=std::make_unique<cosmos::FxSlotState>();auto& s=*slotStorage;s.prepare();cosmos::FxParams p;p.type=80;p.enabled=true;p.mix=0;p.fftQuality=int(std::log2(size/512));std::array<float,8> m{};for(int j=0;j<=size;++j){float l=j==0?1:0,r=l;s.tick(l,r,p,48000,m);check(std::abs(l-(j==size?1.f:0.f))<1e-6f,"aligned spectral dry");}
 }
 cosmos::Patch p;p.fx[0].slots[0].enabled=true;p.fx[0].slots[0].type=80;p.fx[0].slots[0].fftQuality=2;p.fx[0].slots[1]=p.fx[0].slots[0];p.fx[4].slots[0]=p.fx[0].slots[0];check(cosmos::Engine::latency(p)==6144,"layer plus master latency");p.fx[0].parallel=true;check(cosmos::Engine::latency(p)==4096,"parallel rack latency");
 cosmos::FxRack r;r.parallel=true;r.slots[0].type=80;r.slots[0].enabled=true;r.slots[0].mix=0;r.slots[1].type=1;r.slots[1].enabled=true;r.slots[1].mix=0;auto stateStorage=std::make_unique<cosmos::FxRackState>();auto& state=*stateStorage;for(auto& s:state.slots)s.prepare();std::array<float,8> m{};for(int j=0;j<1024;++j){float l=j==0?1:0,rr=l;state.tick(l,rr,r,48000,m);check(std::abs(l-(j==512?1.f:0.f))<1e-6f,"parallel aligned impulse");}
 }

 {
 std::cerr<<"CosmosFoundation: FIR and pitch"<<std::endl;
 std::array<float,cosmos::CreativeFFT::maxBins> m{},result{};
 for(int j=0;j<1025;++j)m[j]=.2f+std::abs(std::sin(j*.135f));
 for(int radius:{1,12,49}){cosmos::CreativeFFT::triangularBlur(m.data(),result.data(),1025,radius);for(int k=0;k<1025;++k){double sum=0,w=0;for(int j=std::max(0,k-radius);j<=std::min(1024,k+radius);++j){double z=radius+1-std::abs(j-k);sum+=m[j]*z;w+=z;}check(std::abs(result[k]-sum/w)<2e-6,"linear spectral blur equivalent");}}
 for(int q=1;q<=4;++q){cosmos::FxFIR f;float peak=0;int at=-1;double sum=0;for(int j=0;j<120;++j){float x=f.tick(0,j==0?1.f:0.f,q,[](float v){return v;});sum+=x;if(std::abs(x)>peak){peak=std::abs(x);at=j;}}check(at==24&&std::abs(sum-1)<.001,"FIR unity DC and 24-sample latency");}
 {cosmos::CreativeFFT f;f.prepare();f.select(1024);double high=0,low=0,hs=0,hc=0,ls=0,lc=0;
  for(int j=0;j<8192;++j){float v[2]={.3f*std::sin(cosmos::CreativeFFT::tau*16*j/1024),0};f.tick(v,87,.8f,1,false,48000);if(j>=4096){float ph=cosmos::CreativeFFT::tau*j/1024;hs+=v[0]*std::sin(32*ph);hc+=v[0]*std::cos(32*ph);ls+=v[0]*std::sin(16*ph);lc+=v[0]*std::cos(16*ph);}}high=std::hypot(hs,hc);low=std::hypot(ls,lc);check(high>30&&high>low*2,"phase vocoder octave frequency");}
 }

 {
  for(int offset:{1,37,103,511}){cosmos::CreativeFFT f;f.prepare();f.select(2048);f.schedule=offset;double err=0,energy=0;
   for(int j=0;j<12288;++j){float in=.2f*std::sin(j*.031f),v[2]={in,-in};f.tick(v,80,.5f,0,false,48000);if(j>=8192){float expected=.2f*std::sin((j-2048)*.031f);err+=std::abs(v[0]-expected)+std::abs(v[1]+expected);energy+=2*std::abs(expected);}}
   check(err/std::max(energy,1e-9)<2e-4,"staggered FFT latency and stereo reconstruction");
  }
  cosmos::FxAlignment a;a.prepare(4096);for(int j=0;j<12000;++j){float l=.3f,r=-.3f;a.tick(l,r,j<5000?512:2048);if(j>=4096)check(std::abs(l-.3f)<1e-6f&&std::abs(r+.3f)<1e-6f,"alignment history retained during switch");}
  int trimmed=0;for(int type=1;type<cosmos::fxTypes;++type)for(int profile=1;profile<=3;++profile){float g=cosmos::fxProfileTrim(type,profile);check(g>0&&g<=1,"profile trim safe");trimmed+=g<1;}check(trimmed==47,"47 calibrated profiles");
 }
 {auto e=std::make_unique<cosmos::Engine>();e->prepare(48000);e->noteOn(0,60,.8f);e->startBrowserPreview(60);check(e->browserPreviewVoices()==1,"Browser preview voice allocated");e->noteOff(0,60);check(e->browserPreviewVoices()==1,"Host note off leaves browser preview held");e->stopBrowserPreview();check(e->browserPreviewVoices()==0,"Browser preview released");}
 {
  cosmos::ArpEngine arp;cosmos::ArpConfig c;c.enabled=true;c.length=4;c.gate=1;std::vector<int> notes,starts;int sample=0;auto emit=[&](bool on,int,int note,float){if(on){notes.push_back(note);starts.push_back(sample);}};arp.configure(c,emit);arp.noteOn(0,64,.8f);arp.noteOn(0,60,.8f);arp.noteOn(0,67,.8f);for(int n=0;n<24000;n+=128)arp.advance(std::min(128,24000-n),48000,120,emit,[&](int,int count){sample+=count;});check(notes==std::vector<int>({60,64,67,60}),"ARP up ordering");check(starts==std::vector<int>({0,6000,12000,18000}),"ARP tempo sample timing");arp.noteOff(0,60,emit);arp.noteOff(0,64,emit);arp.noteOff(0,67,emit);check(arp.count==0&&arp.activeNote<0,"ARP no hanging note");for(int j=0;j<100;++j){auto q=cosmos::arpFactory(j);check(q.length>=1&&q.length<=32&&q.steps[0].on,"ARP factory pattern");}
 }
 {
  for(int mode:{0,1,2,3,4}){cosmos::ArpEngine a;cosmos::ArpConfig c;c.enabled=true;c.mode=mode;c.latch=true;c.gate=.5f;c.steps[0].pitch=12;c.steps[1].on=false;c.swing=.25f;std::vector<int> notes,starts,ends;int sample=0;auto emit=[&](bool on,int,int note,float vel){if(on){notes.push_back(note);starts.push_back(sample);check(vel>0&&vel<=1,"ARP velocity");}else ends.push_back(sample);};a.configure(c,emit);a.noteOn(0,64,1);a.noteOn(0,60,1);a.noteOn(0,67,1);a.advance(1,48000,120,emit,[&](int,int n){sample+=n;});a.noteOff(0,64,emit);a.noteOff(0,60,emit);a.noteOff(0,67,emit);check(a.count==3&&a.physical==0,"ARP latch holds chord");a.advance(24000-1,48000,120,emit,[&](int,int n){sample+=n;});check(starts==std::vector<int>({0,12000,19500}),"ARP swing and disabled step");check(!ends.empty()&&std::abs(ends[0]-3188)<=1,"ARP step gate");if(mode==0)check(notes[0]==72&&notes[1]==67,"ARP up transposition");if(mode==1)check(notes[0]==79&&notes[1]==60,"ARP down");if(mode==2)check(notes[0]==72&&notes[1]==67&&notes[2]==64,"ARP pendulum");if(mode==4)check(notes[0]==76&&notes[1]==67,"ARP as played");c.latch=false;a.configure(c,emit);check(a.activeNote<0&&a.count==0,"ARP unlatch releases");}
 }

 {
  cosmos::ArpEngine a;cosmos::ArpConfig c;c.enabled=true;int ons=0,offs=0;auto emit=[&](bool on,int,int,float){if(on)++ons;else ++offs;};auto render=[](int,int){};a.configure(c,emit);
  a.sustain(0,true,emit);a.noteOn(0,60,1);a.noteOn(1,64,1);a.noteOff(0,60,emit);a.noteOff(1,64,emit);check(a.count==1&&a.physical==0,"ARP sustain channel isolation");a.advance(1,48000,120,emit,render);check(ons==1&&a.activeNote==60,"ARP sustained chord triggers gated notes");a.sustain(1,false,emit);check(a.count==1,"ARP other pedal independent");a.sustain(0,false,emit);check(a.count==0&&a.activeNote<0&&offs==1,"ARP pedal release no hanging note");
  a.sustain(0,true,emit);a.noteOff(0,60,emit);check(a.sustained(0),"ARP empty chord preserves pedal");a.noteOn(0,60,1);a.noteOff(0,60,emit);a.noteOn(0,60,1);check(a.count==1&&a.physical==1,"ARP sustained re-strike no duplicate");a.sustain(0,false,emit);check(a.count==1&&a.physical==1,"ARP pedal release preserves physical key");a.noteOff(0,60,emit);check(a.count==0,"ARP physical release");
  c.latch=true;a.configure(c,emit);a.noteOn(0,60,1);a.noteOn(0,64,1);a.noteOff(0,60,emit);check(a.count==2&&a.physical==1,"ARP mixed latch chord");c.latch=false;a.configure(c,emit);check(a.count==1&&a.keys[0].note==64,"ARP unlatch prunes released keys");a.noteOff(0,64,emit);check(a.count==0,"ARP unlatch no hanging chord");
  c.latch=true;a.configure(c,emit);a.sustain(2,true,emit);a.noteOn(2,67,1);a.noteOff(2,67,emit);c.latch=false;a.configure(c,emit);check(a.count==1,"ARP unlatch preserves pedal");a.sustain(2,false,emit);check(a.count==0,"ARP unlatch pedal release");a.sustain(2,true,emit);a.clear(emit);check(!a.sustained(2),"ARP panic resets pedal");
 }
 {
  cosmos::ArpEngine a;cosmos::ArpConfig c;c.enabled=true;c.hostSync=true;c.steps[2].voices=3;c.steps[2].extra={4,7,0};c.gate=1;std::vector<int> ons;int sample=0,onCount=0,offCount=0;auto emit=[&](bool on,int,int note,float){if(on){++onCount;ons.push_back(note);check(sample==3000||sample==9000,"ARP absolute PPQ boundary");}else ++offCount;};a.configure(c,emit);a.noteOn(0,60,1);a.advanceHost(10000,48000,120,.375,true,emit,[&](int,int n){sample+=n;});check(ons==std::vector<int>({60,64,67,60}),"ARP polyphonic step and PPQ");a.clear(emit);check(onCount==offCount,"ARP PPQ all notes off");
  cosmos::ArpCapture cap;cap.start();cap.event(true,0,60,.7f);cap.advance(6000,48000,120);cap.event(false,0,60,0);cap.event(true,1,64,.8f);cap.advance(3000,48000,120);cap.stop();check(cap.size==2&&cap.notes[0].duration==240&&cap.notes[1].duration==120,"ARP capture ticks and stop closure");
 }
 for(int pattern=0;pattern<100;++pattern){cosmos::ArpEngine a;auto c=cosmos::arpFactory(pattern);c.enabled=true;std::array<int,128> held{};int ons=0,offs=0;auto emit=[&](bool on,int,int note,float v){if(on){check(v>0&&v<=1,"ARP factory velocity");++held[note];++ons;}else{check(held[note]>0,"ARP factory paired notes");--held[note];++offs;}};a.configure(c,emit);a.noteOn(0,48,1);a.noteOn(0,55,.8f);a.noteOn(0,60,.9f);for(int block=0;block<500;++block)a.advance(128,48000,120,emit,[](int,int){});a.clear(emit);check(ons>0&&ons==offs,"ARP factory no hanging notes");}
 {
  cosmos::ArpEngine a;cosmos::ArpConfig c;c.enabled=true;c.length=2;c.steps[0].ratchet=4;c.steps[0].voices=2;c.steps[0].extra={7,0,0};c.steps[0].independent=true;c.steps[0].extraGate={.2f,1,1};c.steps[0].extraVelocity={.4f,1,1};c.steps[1].probability=0;int on=0,off=0;std::array<int,128> held{};auto emit=[&](bool n,int,int pitch,float v){if(n){++on;++held[pitch];if(pitch==67)check(std::abs(v-.4f)<.001f,"ARP independent velocity");}else{++off;check(held[pitch]>0,"ARP repeat paired");--held[pitch];}};a.configure(c,emit);a.noteOn(0,60,1);a.advance(12000,48000,120,emit,[](int,int){});a.clear(emit);check(on==8&&off==8,"ARP ratchet and zero probability");
  c.hostSync=true;c.groove=2;c.grooveAmount=.8f;a.configure(c,emit);a.noteOn(0,60,1);a.advanceHost(4000,48000,120,0,true,emit,[](int,int){});a.advanceHost(4000,48000,120,8,true,emit,[](int,int){});a.advanceHost(4000,48000,120,0,true,emit,[](int,int){});a.clear(emit);check(on==off,"ARP seek and loop no hanging notes");for(int v:held)check(v==0,"ARP all poly notes released");
 }
 std::cout<<"Cosmos foundation, hybrid, granular, HD, grouped, tiled, SIMD interpolation and Hann A/B tests passed\n";
}
