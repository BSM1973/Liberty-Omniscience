#pragma once
#include "OmnisourceLoader.h"
namespace cosmos::omnisource {
// Bank lifetime is managed by the caller; bind only while rendering is stopped.
template<size_t Capacity=64> class MultisamplePolyphony {
 static_assert(Capacity>0);
 struct Slot { MultisampleVoice voice; int note=-1; unsigned channel=0; uint64_t age=0; float gain=0,release=1; bool releasing=false; };
 std::array<Slot,Capacity> slots{};
 const LoadedInstrument* bank=nullptr;double rate=48000;uint64_t clock=0;
public:
 void reset(){for(auto& s:slots)s={};clock=0;}
 bool bind(const LoadedInstrument& b,double sr){reset();bank=nullptr;if(!std::isfinite(sr)||sr<8000||sr>384000)return false;bank=&b;rate=sr;return true;}
 void unbind(){reset();bank=nullptr;}
 size_t activeCount()const{size_t n=0;for(auto& s:slots)n+=s.voice.active;return n;}
 bool noteOn(unsigned channel,int note,int velocity){
  if(channel<1||channel>16||note<0||note>127||velocity<0||velocity>127)return false;
  if(!velocity){noteOff(channel,note);return true;}
  if(!bank)return false;
  MultisampleVoice next;if(!startInstrumentVoice(*bank,note,velocity,rate,next,Trigger::attack,nullptr,double(velocity)/127.))return false;
  Slot* chosen=nullptr;
  for(auto& s:slots)if(!s.voice.active){chosen=&s;break;}
  if(!chosen){chosen=&slots[0];for(auto& s:slots)if((s.releasing&&!chosen->releasing)||(s.releasing==chosen->releasing&&s.age<chosen->age))chosen=&s;}
  *chosen={next,note,channel,++clock,float(velocity)/127.f,1.f,false};return true;
 }
 void noteOff(unsigned channel,int note){for(auto& s:slots)if(s.voice.active&&s.channel==channel&&s.note==note){s.releasing=true;s.voice.release();}}
 void allNotesOff(unsigned channel){for(auto& s:slots)if(s.voice.active&&s.channel==channel){s.releasing=true;s.voice.release();}}
 void next(float& left,float& right){
  double sumL=0,sumR=0;const float decay=float(1.0/(rate*.01));
  for(auto& s:slots){if(!s.voice.active)continue;float l=0,r=0;s.voice.next(l,r);sumL+=double(l)*s.gain*s.release;sumR+=double(r)*s.gain*s.release;
   if(s.releasing){s.release=std::max(0.f,s.release-decay);if(s.release==0)s.voice.stop();}
  }
  constexpr double limit=std::numeric_limits<float>::max();
  left=float(std::clamp(sumL,-limit,limit));right=float(std::clamp(sumR,-limit,limit));
 }
};
}
