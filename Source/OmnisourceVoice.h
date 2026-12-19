#pragma once
#include "OmnisourceSfz.h"
#include <span>
#include <cmath>
#include <cstdint>
namespace cosmos::omnisource {
// Immutable decoded PCM view; owner must pin storage for the entire voice lifetime.
struct SampleView { std::span<const float> pcm; unsigned channels=0,rate=0; };
inline bool validSample(SampleView s){return (s.channels==1||s.channels==2)&&s.rate>=8000&&s.rate<=384000&&s.pcm.size()>=s.channels&&s.pcm.size()%s.channels==0;}
inline int selectRegion(std::span<const SfzRegion> regions,int note,int velocity){
 if(note<0||note>127||velocity<1||velocity>127)return -1;
 for(size_t i=0;i<regions.size();++i){auto& r=regions[i];if(note>=r.low&&note<=r.high&&velocity>=r.lowVel&&velocity<=r.highVel)return int(i);}
 return -1;
}
struct MultisampleVoice {
 SampleView sample{};double position=0,step=0;bool active=false;
 bool start(SampleView s,int root,int note,double outputRate){
  active=false;position=0;sample={};step=0;
  if(!validSample(s)||root<0||root>127||note<0||note>127||!std::isfinite(outputRate)||outputRate<8000||outputRate>384000)return false;
  sample=s;step=double(s.rate)/outputRate*std::exp2(double(note-root)/12.0);active=true;return true;
 }
 void stop(){active=false;}
 void next(float& left,float& right,double pitchRatio=1){
  left=right=0;if(!active)return;
  auto frames=sample.pcm.size()/sample.channels;
  if(position>=double(frames)){active=false;return;}
  auto a=size_t(position),b=std::min(a+1,frames-1);float t=float(position-double(a));
  auto read=[&](unsigned ch){auto x=sample.pcm[a*sample.channels+ch],y=sample.pcm[b*sample.channels+ch];return std::isfinite(x)&&std::isfinite(y)?float(double(x)+(double(y)-x)*t):0.f;};
  left=read(0);right=sample.channels==2?read(1):left;position+=step*(std::isfinite(pitchRatio)?std::clamp(pitchRatio,1./256.,256.):1.);if(position>=double(frames))active=false;
 }
};
}
