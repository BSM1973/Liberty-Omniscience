#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace cosmos {
struct ArpStep {bool on=true;float velocity=.8f,gate=.85f;int pitch=0;};
struct ArpConfig {
 bool enabled=false,latch=false;int mode=0,division=2,length=16,octaves=1;float swing=0,human=0,gate=.85f;
 std::array<ArpStep,32> steps{};
};
inline double arpBeats(int division){constexpr double beats[]={1.,.5,.25,.125,1./3,1./6,1./12};return beats[std::clamp(division,0,6)];}
inline ArpConfig arpFactory(int index){
 index=std::clamp(index,0,99);int family=index/10,variant=index%10;ArpConfig p;p.length=family==7?32:family==4?8:16;p.mode=family%5;p.division=family==6?5:family==8?3:2;p.octaves=1+variant%3;p.swing=family==2?.22f:family==5?.12f:0.f;p.human=family==9?.12f:0.f;p.gate=family==3?.45f:.85f;
 for(int j=0;j<32;++j){auto& s=p.steps[j];s.on=family==0||family==1||family==3||((j+variant)% (family==4?4:5)!=0);s.velocity=std::clamp(.65f+.20f*(j%4==0)+.035f*((j+variant)%5),.05f,1.f);s.gate=family==3?.45f:family==7?.45f+.15f*(j%4):.9f;s.pitch=family==1||family==7?((j+variant)%4==3?12:0):family==8?((j%4==2)?7:0):0;}
 p.steps[0].on=true;return p;
}
struct ArpEngine{
 struct Key{int channel=0,note=0;float velocity=0;bool down=false;};
 std::array<Key,128> keys{};std::array<bool,16> pedal{};int count=0,physical=0,index=0,order=0,playingStep=-1,activeChannel=-1,activeNote=-1;double until=0,off=0,timingOffset=0;uint32_t rng=0x1234abcd;ArpConfig config{};
 float random(){rng=rng*1664525u+1013904223u;return float(rng>>8)/16777216.f;}
 template<class Emit> void release(Emit emit){if(activeNote>=0)emit(false,activeChannel,activeNote,0.f);activeNote=activeChannel=-1;off=0;}
 template<class Emit> void clearNotes(Emit emit){release(emit);count=physical=index=order=0;playingStep=-1;until=timingOffset=0;}
 template<class Emit> void clear(Emit emit){clearNotes(emit);pedal.fill(false);}
 bool sustained(int ch)const{return ch>=0&&ch<int(pedal.size())&&pedal[ch];}
 template<class Emit> void prune(Emit emit){int keep=0;for(int i=0;i<count;++i)if(keys[i].down||sustained(keys[i].channel))keys[keep++]=keys[i];count=keep;if(count==0)clearNotes(emit);}
 template<class Emit> void configure(const ArpConfig& c,Emit emit){if(c.enabled!=config.enabled)clear(emit);else if(config.latch&&!c.latch)prune(emit);config=c;}
 template<class Emit> void sustain(int ch,bool down,Emit emit){if(ch<0||ch>=int(pedal.size()))return;pedal[ch]=down;if(!down&&!config.latch)prune(emit);}
 void noteOn(int ch,int note,float vel){
  if(count>0&&physical==0&&config.latch){count=0;index=order=0;until=timingOffset=0;}
  for(int i=0;i<count;++i)if(keys[i].channel==ch&&keys[i].note==note){if(!keys[i].down)++physical;keys[i].down=true;keys[i].velocity=vel;return;}
  if(count>=int(keys.size()))return;if(count==0){index=order=0;until=timingOffset=0;}
  keys[count++]={ch,note,vel,true};++physical;
 }
 template<class Emit> void noteOff(int ch,int note,Emit emit){
  for(int i=0;i<count;++i)if(keys[i].channel==ch&&keys[i].note==note&&keys[i].down){keys[i].down=false;--physical;if(!config.latch&&!sustained(ch)){for(int j=i;j<count-1;++j)keys[j]=keys[j+1];--count;}break;}
  if(count==0)clearNotes(emit);
 }
 template<class Emit> void step(double sr,double bpm,Emit emit){
  release(emit);if(count==0){playingStep=-1;return;}
  const int length=std::clamp(config.length,1,32),octaves=std::clamp(config.octaves,1,4);int n=index%length;playingStep=n;const auto& st=config.steps[n];
  double base=sr*60/std::clamp(bpm,20.,400.)*arpBeats(config.division);double interval=base*(1+(order%2==0?1:-1)*std::clamp(config.swing,0.f,.48f));double nextOffset=base*.10*std::clamp(double(config.human)/.4,0.,1.)*random();interval=std::max(1.,interval+nextOffset-timingOffset);timingOffset=nextOffset;until+=interval;
  if(st.on){std::array<int,128> sorted{};for(int j=0;j<count;++j)sorted[j]=j;if(config.mode!=4)std::sort(sorted.begin(),sorted.begin()+count,[&](int a,int b){return keys[a].note==keys[b].note?a<b:keys[a].note<keys[b].note;});
   int total=count*octaves,k=order%total;if(config.mode==1)k=total-1-k;else if(config.mode==2&&total>1){int cycle=2*total-2;k=order%cycle;if(k>=total)k=cycle-k;}else if(config.mode==3)k=std::min(total-1,int(random()*total));
   auto key=keys[sorted[k%count]];activeNote=std::clamp(key.note+12*(k/count)+st.pitch,0,127);activeChannel=key.channel;float v=std::clamp(key.velocity*st.velocity*(1+(random()*2-1)*config.human),.01f,1.f);
   emit(true,activeChannel,activeNote,v);off=std::max(1.,interval*std::clamp(double(st.gate*config.gate),.01,.99));
  }
  index=(index+1)%length;order=(order+1)%1000000000;
 }
 template<class Emit,class Render> void advance(int frames,double sr,double bpm,Emit emit,Render render){
  int pos=0;while(pos<frames){if(!config.enabled||count==0){render(pos,frames-pos);break;}
   if(activeNote>=0&&off<=0)release(emit);if(until<=0)step(sr,bpm,emit);
   int n=std::min(frames-pos,std::max(1,int(std::ceil(until))));if(activeNote>=0)n=std::min(n,std::max(1,int(std::ceil(off))));
   render(pos,n);pos+=n;until-=n;if(activeNote>=0)off-=n;
  }
 }
};
}
