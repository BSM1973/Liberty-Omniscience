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
 bool active=false,released=false,finishOverlap=false;LoopMode loop=LoopMode::noLoop;
 bool start(SampleView s,const SfzRegion& region,int note,double outputRate){
  *this={};
  if(!validRegionPlayback(s,region)||region.root<0||region.root>127||note<0||note>127||!std::isfinite(outputRate)||outputRate<8000||outputRate>384000)return false;
  sample=s;position=double(region.offset);limit=double(region.end==unspecifiedFrame?s.frames():region.end+1);
  loop=region.loop;if(loop!=LoopMode::noLoop){loopBegin=double(region.loopStart);loopLimit=double(region.loopEnd+1);overlap=region.crossfadeSeconds*s.rate;}
  step=double(s.rate)/outputRate*std::exp2(double(note-region.root)/12.0);active=true;return true;
 }
 bool start(SampleView s,int root,int note,double outputRate){SfzRegion r;r.root=root;return start(s,r,note,outputRate);}
 bool looping()const{return loop==LoopMode::continuous||(loop==LoopMode::sustain&&(!released||finishOverlap));}
 void release(){
  if(released)return;
  // Finish an overlap already being heard before exiting on the next pass.
  finishOverlap=active&&loop==LoopMode::sustain&&overlap>0&&position>=loopLimit-overlap&&position<loopLimit;
  released=true;
 }
 void stop(){active=false;}
 void next(float& left,float& right,double pitchRatio=1){
  left=right=0;if(!active)return;
  if(position>=limit){active=false;return;}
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
    float x=0,y=0,z=0,w=0;if(!source.frame(a,x,y))return false;
    if(t==0||a==b){l=x;r=y;return true;}
    if(!source.frame(b,z,w))return false;l=std::lerp(x,z,t);r=std::lerp(y,w,t);return true;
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
  if(gain!=1){constexpr double lim=std::numeric_limits<float>::max();left=float(std::clamp(double(left)*gain,-lim,lim));right=float(std::clamp(double(right)*gain,-lim,lim));}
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
