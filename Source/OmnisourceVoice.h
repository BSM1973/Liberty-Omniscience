#pragma once
#include "OmnisourceSfz.h"
#include "OmnisourceStream.h"
#include <span>
#include <cmath>
#include <cstdint>
namespace cosmos::omnisource {
// Immutable decoded PCM view; owner must pin storage for the entire voice lifetime.
struct SampleView {
 std::span<const float> pcm; unsigned channels=0,rate=0;const StreamedSample* stream=nullptr;
 uint64_t frames()const{return stream?stream->wave.frames:(channels?pcm.size()/channels:0);}
};
inline bool validSample(SampleView s){return (s.channels==1||s.channels==2)&&s.rate>=8000&&s.rate<=384000&&(s.stream?(s.stream->wave.channels==s.channels&&s.stream->wave.rate==s.rate&&s.frames()>0):(s.pcm.size()>=s.channels&&s.pcm.size()%s.channels==0));}
inline int selectRegion(std::span<const SfzRegion> regions,int note,int velocity,Trigger trigger=Trigger::attack){
 if(note<0||note>127||velocity<1||velocity>127)return -1;
 for(size_t i=0;i<regions.size();++i){auto& r=regions[i];if(r.trigger==trigger&&note>=r.low&&note<=r.high&&velocity>=r.lowVel&&velocity<=r.highVel)return int(i);}
 return -1;
}
inline bool validRegionPlayback(SampleView s,const SfzRegion& r){
 if(!validSample(s)||!std::isfinite(r.crossfadeSeconds)||r.crossfadeSeconds<0||r.crossfadeSeconds>10)return false;
 const auto frames=s.frames();
 const auto end=r.end==unspecifiedFrame?frames-1:r.end;
 if(r.offset>end||end>=frames)return false;
 if(r.loop==LoopMode::noLoop)return r.crossfadeSeconds==0;
 if(r.trigger==Trigger::release||r.loopStart<r.offset||r.loopStart>=r.loopEnd||r.loopEnd>end)return false;
 // Crossfade uses source-frame time; leave at least half the loop unblended.
 return r.crossfadeSeconds*s.rate<=double(r.loopEnd-r.loopStart+1)*.5;
}
struct MultisampleVoice {
 SampleView sample{};double position=0,step=0,limit=0,loopBegin=0,loopLimit=0,overlap=0,gain=1;
 uint64_t prefetched=UINT64_MAX,overlapPrefetched=UINT64_MAX;float streamGain=1,lastStreamL=0,lastStreamR=0;
 double envTime=0,envStep=0,attack=0,decay=0,sustain=1,releaseTime=0,attackShape=0,releaseFrom=1,envelope=1,panL=1,panR=1,bendUp=200,bendDown=-200;
 bool shaped=false,ccPower=true;std::array<uint8_t,4> ccFade{255,255,255,255};
 bool active=false,released=false,finishOverlap=false;LoopMode loop=LoopMode::noLoop;
 bool start(SampleView s,const SfzRegion& region,int note,double outputRate,int velocity=127,double outerVelocity=1.){
  *this={};
  if(!validRegionPlayback(s,region)||region.root<0||region.root>127||note<0||note>127||!std::isfinite(outputRate)||outputRate<8000||outputRate>384000)return false;
  sample=s;position=double(region.offset);limit=double(region.end==unspecifiedFrame?s.frames():region.end+1);
  loop=region.loop;if(loop!=LoopMode::noLoop){loopBegin=double(region.loopStart);loopLimit=double(region.loopEnd+1);overlap=region.crossfadeSeconds*s.rate;}
  step=double(s.rate)/outputRate*std::exp2((double(note-region.root)+region.tune/100.)/12.0);
  gain=std::pow(10.,region.volume/20.)*region.velocityAmplitude(velocity);
  // The host synth already multiplies every layer by note velocity. Only
  // explicit SFZ tracking replaces that legacy factor; other regions are unchanged.
  if(region.hasVelFade())gain*=region.velocityFadeAmplitude(velocity);
  if(region.hasVeltrack())gain/=std::clamp(outerVelocity,1./127.,1.);
  panL=1.-std::max(0.,region.pan/100.);panR=1.+std::min(0.,region.pan/100.);
  bendUp=region.bendUp;bendDown=region.bendDown;
  shaped=region.hasEnvelope;attack=std::clamp(region.attack+double(region.velAttack)*std::clamp(velocity,1,127)/127.,0.,100.);ccFade=region.ccFade;ccPower=region.ccPower;decay=region.decay;sustain=region.sustain/100.;releaseTime=region.release;attackShape=region.attackShape;
  envStep=1./outputRate;envelope=shaped&&attack>0?0:1;active=true;return true;
 }
 bool start(SampleView s,int root,int note,double outputRate){SfzRegion r;r.root=root;return start(s,r,note,outputRate);}
 bool looping()const{return loop==LoopMode::continuous||(loop==LoopMode::sustain&&(!released||finishOverlap));}
 void release(){
  if(released)return;
  // Finish an overlap already being heard before exiting on the next pass.
  finishOverlap=active&&loop==LoopMode::sustain&&overlap>0&&position>=loopLimit-overlap&&position<loopLimit;
  if(shaped){releaseFrom=envelope;envTime=0;}
  released=true;
 }
 void stop(){active=false;}
 void next(float& left,float& right,double pitchRatio=1,double bend=0,float cc1=0){
  left=right=0;if(!active)return;
  if(position>=limit){active=false;return;}
  if(bend!=0)pitchRatio*=std::exp2(((bend>=0?bend*bendUp/200.:-bend*bendDown/200.)-bend)/12.);
  const bool wrap=looping();
  auto read=[&](double pos,unsigned ch,bool wrapEdge){
   auto a=size_t(pos),b=std::min(a+1,size_t(limit)-1);float t=float(pos-double(a));
   if(wrapEdge&&double(a+1)>=loopLimit)b=size_t(loopBegin);
   auto x=sample.pcm[a*sample.channels+ch],y=sample.pcm[b*sample.channels+ch];
   return std::isfinite(x)&&std::isfinite(y)?float(double(x)+(double(y)-x)*t):0.f;
  };
  auto channel=[&](unsigned ch){
   float x=read(position,ch,wrap&&overlap==0);
   if(wrap&&overlap>0&&position>=loopLimit-overlap){
    double delta=position-(loopLimit-overlap);
    // End side clamps to its last frame instead of leaking into the tail.
    x=read(std::min(position,loopLimit-1),ch,false);
    return std::lerp(x,read(loopBegin+delta,ch,false),float(delta/overlap));
   }
   return x;
  };
  if(!sample.stream){left=channel(0);right=sample.channels==2?channel(1):left;}
  else {
   auto& source=*sample.stream;
   auto prefetch=[&](double pos,uint64_t& previous){const auto frame=uint64_t(pos),page=frame/streamPageFrames,checkpoint=frame/(streamPageFrames/4);if(previous!=checkpoint){previous=checkpoint;source.prefetch(page);source.prefetch(page+1);source.prefetch(page+2);
    const double speed=step*(std::isfinite(pitchRatio)?std::clamp(pitchRatio,1./256.,256.):1.);if(speed>2)source.prefetch(page+3);if(speed>8)source.prefetch(page+4);}};
   auto readStereo=[&](double pos,bool wrapEdge,float& l,float& r){
    const auto a=uint64_t(pos);auto b=std::min(a+1,uint64_t(limit)-1);const float t=float(pos-double(a));
    if(wrapEdge&&double(a+1)>=loopLimit)b=uint64_t(loopBegin);
    if(t==0||a==b)return source.frame(a,l,r);
    float x=0,y=0,z=0,w=0;if(!source.pair(a,b,x,y,z,w))return false;
    l=std::lerp(x,z,t);r=std::lerp(y,w,t);return true;
   };
   prefetch(position,prefetched);bool ok=false;
   if(wrap&&overlap>0&&position>=loopLimit-overlap){
    const double delta=position-(loopLimit-overlap),head=loopBegin+delta;
    prefetch(head,overlapPrefetched);float l=0,r=0,a=0,b=0;
    ok=readStereo(std::min(position,loopLimit-1),false,l,r)&&readStereo(head,false,a,b);
    if(ok){left=std::lerp(l,a,float(delta/overlap));right=std::lerp(r,b,float(delta/overlap));}
   }else ok=readStereo(position,wrap&&overlap==0,left,right);
   constexpr float fade=1.f/32.f;
   if(ok){lastStreamL=left;lastStreamR=right;streamGain=std::min(1.f,streamGain+fade);}
   else{left=lastStreamL;right=lastStreamR;streamGain=std::max(0.f,streamGain-fade);}
   left*=streamGain;right*=streamGain;
  }
  if(shaped){
   if(released){envelope=releaseTime>0?releaseFrom*std::max(0.,1.-envTime/releaseTime):0.;if(envelope<=0){active=false;left=right=0;return;}}
   else if(attack>0&&envTime<attack){double t=envTime/attack;envelope=std::pow(t,std::exp2(-attackShape/5.));}
   else if(decay>0&&envTime<attack+decay)envelope=1.+(sustain-1.)*(envTime-attack)/decay;
   else envelope=sustain;
   envTime+=envStep;
  }
  if(gain!=1||shaped||panL!=1||panR!=1){constexpr double lim=std::numeric_limits<float>::max();left=float(std::clamp(double(left)*gain*envelope*panL,-lim,lim));right=float(std::clamp(double(right)*gain*envelope*panR,-lim,lim));}
  if(ccFade[0]!=255||ccFade[2]!=255){const float g=ccFadeAmplitude(ccFade,ccPower,cc1);left*=g;right*=g;}
  position+=step*(std::isfinite(pitchRatio)?std::clamp(pitchRatio,1./256.,256.):1.);
  if(wrap&&position>=loopLimit){
   double excess=position-loopLimit;const double begin=loopBegin+overlap;
   if(finishOverlap){position=begin+excess;finishOverlap=false;}
   else {const double period=loopLimit-begin;position=begin+(excess<period?excess:std::fmod(excess,period));}
  }
  if(position>=limit)active=false;
 }
};
}
