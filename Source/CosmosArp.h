#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace cosmos {
struct ArpStep {bool on=true;float velocity=.8f,gate=.85f;int pitch=0;int voices=1;std::array<int,3> extra{};};
struct ArpConfig {
 bool enabled=false,latch=false;int mode=0,division=2,length=16,octaves=1;float swing=0,human=0,gate=.85f;
 std::array<ArpStep,32> steps{};bool hostSync=false;
};
inline double arpBeats(int division){constexpr double beats[]={1.,.5,.25,.125,1./3,1./6,1./12};return beats[std::clamp(division,0,6)];}
inline ArpConfig arpFactory(int index){
 index=std::clamp(index,0,99);int family=index/10,variant=index%10;ArpConfig p;p.length=family==7?32:family==4?8:16;p.mode=family%5;p.division=family==6?5:family==8?3:2;p.octaves=1+variant%3;p.swing=family==2?.22f:family==5?.12f:0.f;p.human=family==9?.12f:0.f;p.gate=family==3?.45f:.85f;
 for(int j=0;j<32;++j){auto& s=p.steps[j];s.on=family==0||family==1||family==3||((j+variant)% (family==4?4:5)!=0);s.velocity=std::clamp(.65f+.20f*(j%4==0)+.035f*((j+variant)%5),.05f,1.f);s.gate=family==3?.45f:family==7?.45f+.15f*(j%4):.9f;s.pitch=family==1||family==7?((j+variant)%4==3?12:0):family==8?((j%4==2)?7:0):0;}
 p.steps[0].on=true;return p;
}
struct ArpEngine{
 struct Key{int channel=0,note=0;float velocity=0;bool down=false;};
 std::array<Key,128> keys{};std::array<bool,16> pedal{};int count=0,physical=0,index=0,order=0,playingStep=-1,activeChannel=-1,activeNote=-1;double until=0,off=0,timingOffset=0;std::array<int,4> activeNotes{};int activeCount=0;bool synced=false;double expectedPPQ=0,syncBpm=0,syncBeat=0;int syncLength=0;float syncSwing=0,syncHuman=0;long long nextGrid=0;uint32_t rng=0x1234abcd;ArpConfig config{};
 float random(){rng=rng*1664525u+1013904223u;return float(rng>>8)/16777216.f;}
 template<class Emit> void release(Emit emit){for(int j=0;j<activeCount;++j)emit(false,activeChannel,activeNotes[j],0.f);activeCount=0;activeNote=activeChannel=-1;off=0;}
 template<class Emit> void clearNotes(Emit emit){release(emit);count=physical=index=order=0;playingStep=-1;until=timingOffset=0;synced=false;}
 template<class Emit> void clear(Emit emit){clearNotes(emit);pedal.fill(false);}
 bool sustained(int ch)const{return ch>=0&&ch<int(pedal.size())&&pedal[ch];}
 template<class Emit> void prune(Emit emit){int keep=0;for(int i=0;i<count;++i)if(keys[i].down||sustained(keys[i].channel))keys[keep++]=keys[i];count=keep;if(count==0)clearNotes(emit);}
 template<class Emit> void configure(const ArpConfig& c,Emit emit){if(c.enabled!=config.enabled)clear(emit);else if(config.latch&&!c.latch)prune(emit);config=c;}
 template<class Emit> void sustain(int ch,bool down,Emit emit){if(ch<0||ch>=int(pedal.size()))return;pedal[ch]=down;if(!down&&!config.latch)prune(emit);}
 void noteOn(int ch,int note,float vel){
  if(count>0&&physical==0&&config.latch){count=0;index=order=0;until=timingOffset=0;}
  for(int i=0;i<count;++i)if(keys[i].channel==ch&&keys[i].note==note){if(!keys[i].down)++physical;keys[i].down=true;keys[i].velocity=vel;return;}
  if(count>=int(keys.size()))return;if(count==0){index=order=0;until=timingOffset=0;synced=false;}
  keys[count++]={ch,note,vel,true};++physical;
 }
 template<class Emit> void noteOff(int ch,int note,Emit emit){
  for(int i=0;i<count;++i)if(keys[i].channel==ch&&keys[i].note==note&&keys[i].down){keys[i].down=false;--physical;if(!config.latch&&!sustained(ch)){for(int j=i;j<count-1;++j)keys[j]=keys[j+1];--count;}break;}
  if(count==0)clearNotes(emit);
 }
 template<class Emit> void step(double sr,double bpm,Emit emit,double forcedInterval=0){
  release(emit);if(count==0){playingStep=-1;return;}
  const int length=std::clamp(config.length,1,32),octaves=std::clamp(config.octaves,1,4);int n=index%length;playingStep=n;const auto& st=config.steps[n];
  double base=sr*60/std::clamp(bpm,20.,400.)*arpBeats(config.division);double interval=base*(1+(order%2==0?1:-1)*std::clamp(config.swing,0.f,.48f));double nextOffset=base*.10*std::clamp(double(config.human)/.4,0.,1.)*random();interval=forcedInterval>0?forcedInterval:std::max(1.,interval+nextOffset-timingOffset);timingOffset=nextOffset;until+=interval;
  if(st.on){std::array<int,128> sorted{};for(int j=0;j<count;++j)sorted[j]=j;if(config.mode!=4)std::sort(sorted.begin(),sorted.begin()+count,[&](int a,int b){return keys[a].note==keys[b].note?a<b:keys[a].note<keys[b].note;});
   int total=count*octaves,k=order%total;if(config.mode==1)k=total-1-k;else if(config.mode==2&&total>1){int cycle=2*total-2;k=order%cycle;if(k>=total)k=cycle-k;}else if(config.mode==3)k=std::min(total-1,int(random()*total));
   auto key=keys[sorted[k%count]];activeNote=std::clamp(key.note+12*(k/count)+st.pitch,0,127);activeChannel=key.channel;float v=std::clamp(key.velocity*st.velocity*(1+(random()*2-1)*config.human),.01f,1.f);
   activeCount=0;for(int j=0;j<std::clamp(st.voices,1,4);++j){int note=std::clamp(key.note+12*(k/count)+(j==0?st.pitch:st.extra[j-1]),0,127);bool duplicate=false;for(int z=0;z<activeCount;++z)duplicate|=activeNotes[z]==note;if(!duplicate){activeNotes[activeCount++]=note;emit(true,activeChannel,note,v);}}off=std::max(1.,interval*std::clamp(double(st.gate*config.gate),.01,.99));
  }
  index=(index+1)%length;order=(order+1)%1000000000;
 }
 static double gridTime(long long k,double beat,float swing,float human){
  uint32_t seed=uint32_t(k)*747796405u+2891336453u;seed=(seed^(seed>>16))*2246822519u;seed^=seed>>13;
  return beat*(double(k)+((k%2)!=0?std::clamp(swing,0.f,.48f):0.f)+.10*std::clamp(double(human)/.4,0.,1.)*double(seed>>8)/16777216.);
 }
 template<class Emit,class Render> void advanceHost(int frames,double sr,double bpm,double ppq,bool valid,Emit emit,Render render){
  if(!config.hostSync||!valid||!std::isfinite(ppq)||std::abs(ppq)>1e8){if(synced){release(emit);synced=false;until=0;playingStep=-1;}advance(frames,sr,bpm,emit,render);return;}
  if(frames<=0)return;
  bpm=std::clamp(bpm,20.,400.);double rate=bpm/(60*sr),beat=arpBeats(config.division);int length=std::clamp(config.length,1,32);
  if(count==0){release(emit);synced=false;playingStep=-1;render(0,frames);return;}
  auto boundary=[&](long long k){return gridTime(k,beat,config.swing,config.human);};
  if(!synced||std::abs(ppq-expectedPPQ)>rate*2.5||std::abs(bpm-syncBpm)>.0001||beat!=syncBeat||length!=syncLength||config.swing!=syncSwing||config.human!=syncHuman){
   release(emit);playingStep=-1;nextGrid=static_cast<long long>(std::floor(ppq/beat))-1;while(boundary(nextGrid)<ppq-rate*.00001)++nextGrid;
   synced=true;syncBpm=bpm;syncBeat=beat;syncLength=length;syncSwing=config.swing;syncHuman=config.human;
  }
  int pos=0;while(pos<frames){
   double now=ppq+pos*rate;
   if(activeCount&&off<=0)release(emit);
   if(boundary(nextGrid)<=now+rate*.00001){
    index=int((nextGrid%length+length)%length);order=int((nextGrid%1000000000LL+1000000000LL)%1000000000LL);until=0;double duration=(boundary(nextGrid+1)-boundary(nextGrid))/rate;step(sr,bpm,emit,duration);++nextGrid;
   }
   int n=std::min(frames-pos,std::max(1,int(std::ceil((boundary(nextGrid)-now)/rate-1e-5))));if(activeCount)n=std::min(n,std::max(1,int(std::ceil(off))));
   render(pos,n);pos+=n;if(activeCount)off-=n;
  }
  expectedPPQ=ppq+frames*rate;
 }
 template<class Emit,class Render> void advance(int frames,double sr,double bpm,Emit emit,Render render){
  int pos=0;while(pos<frames){if(!config.enabled||count==0){render(pos,frames-pos);break;}
   if(activeNote>=0&&off<=0)release(emit);if(until<=0)step(sr,bpm,emit);
   int n=std::min(frames-pos,std::max(1,int(std::ceil(until))));if(activeNote>=0)n=std::min(n,std::max(1,int(std::ceil(off))));
   render(pos,n);pos+=n;until-=n;if(activeNote>=0)off-=n;
  }
 }
};
struct ArpCapture{
 struct Note{int channel=0,pitch=0,velocity=0,tick=0,duration=1;};
 std::array<Note,4096> notes{};std::array<Note,4> pending{};int size=0,held=0;double ticks=0;bool recording=false,full=false;
 void start(){size=held=0;ticks=0;recording=true;full=false;}
 void close(int i){auto n=pending[i];n.duration=std::max(1,int(std::round(ticks))-n.tick);if(size<int(notes.size()))notes[size++]=n;else full=true;pending[i]=pending[--held];}
 void event(bool on,int ch,int note,float v){if(!recording)return;if(on){if(size+held>=int(notes.size())){full=true;return;}if(held<int(pending.size()))pending[held++]={ch,note,std::clamp(int(std::round(v*127)),1,127),int(std::round(ticks)),1};}else for(int i=0;i<held;++i)if(pending[i].channel==ch&&pending[i].pitch==note){close(i);break;}}
 void advance(int frames,double sr,double bpm){if(recording)ticks=std::min(1e9,ticks+frames*960.*std::clamp(bpm,20.,400.)/(60*sr));}
 void stop(){while(held)close(held-1);recording=false;}
};
}
