#include "CosmosEngine.h"
#include <iostream>
#include <filesystem>
#include <fstream>
#include <thread>
#include <chrono>
using namespace cosmos;
using namespace cosmos::omnisource;
using namespace std::chrono_literals;
int main(){
 // The streaming decoder must agree with resident PCM for all supported widths.
 for(unsigned bits:{8u,16u,24u,32u}){
  WaveLayout w;w.type=1;w.width=bits/8;std::vector<uint8_t> data(w.width*2);
  if(bits==8){data[0]=0;data[1]=192;}else{data[w.width-1]=128;data[2*w.width-1]=64;}
  std::array<float,2> samples{};if(!decodeStreamPage(w,data,samples)||samples[0]!=-1||samples[1]!=.5f)return 23;
 }
 {WaveLayout w;w.type=3;w.width=4;std::array<uint8_t,4> nan{0,0,192,127};std::array<float,1> sample{};if(decodeStreamPage(w,nan,sample))return 24;}
 const auto path=std::filesystem::temp_directory_path()/("omnisource-stream-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".omnisource");
 struct Cleanup {std::filesystem::path path;~Cleanup(){std::error_code ec;std::filesystem::remove(path,ec);}} cleanup{path};
 constexpr uint32_t frames=2700000; // 20.6 MiB, exceeds production streaming threshold.
 auto value=[](uint64_t f){return float(int(f%1024)-512)/1024.f;};
 std::vector<uint8_t> wav;wav.reserve(44+frames*8);
 auto tag=[&](const char* q){wav.insert(wav.end(),q,q+4);};auto put=[&](uint32_t x,unsigned n){for(unsigned i=0;i<n;++i)wav.push_back(uint8_t(x>>(8*i)));};
 tag("RIFF");put(36+frames*8,4);tag("WAVE");tag("fmt ");put(16,4);put(3,2);put(2,2);put(48000,4);put(48000*8,4);put(8,2);put(32,2);tag("data");put(frames*8,4);
 for(uint32_t f=0;f<frames;++f){float x=value(f);put(std::bit_cast<uint32_t>(x),4);put(std::bit_cast<uint32_t>(-x),4);}
 std::vector<uint8_t> meta;Metadata info{"Disk QA","QA","Liberty Music Software","Synthetic streamed stereo",0,0};
 if(!encodeMetadata(info,meta))return 1;
 const std::string sfz="<region> sample=3.wav key=60 <region> sample=3.wav key=61 offset=9000 loop_mode=loop_sustain loop_start=20000 loop_end=50000 loop_crossfade=.005";
 std::vector<uint8_t> mapping(sfz.begin(),sfz.end());
 {std::ofstream f(path,std::ios::binary);std::array<Payload,3> payload{{{Kind::manifest,1,meta},{Kind::mapping,2,mapping},{Kind::audio,3,wav}}};if(!writeVerified(f,payload))return 2;}
 wav.clear();wav.shrink_to_fit();
 LoadedInstrument bank,reference;uint32_t crc=0,ramCrc=0;
 constexpr size_t budget=8u*1024*1024;
 if(!loadStreamedInstrument(path,bank,budget,&crc)||!bank.streamService||bank.samples.size()!=1||!bank.samples[0].pcm.empty()||streamedMemory(bank)>=budget||bank.regionSamples[0]!=bank.regionSamples[1])return 3;
 {std::ifstream f(path,std::ios::binary);if(!loadInstrument(f,reference,frames*2,&ramCrc)||ramCrc!=crc)return 4;}
 const auto& sample=*bank.samples[0].streamed;auto service=bank.streamService;
 if(sample.wave.frames!=frames||sample.resident.size()>=sample.wave.pages()/10||service->pagesRead()!=0)return 5;
 float l=0,r=0;
 if(!sample.frame(0,l,r)||l!=value(0)||r!=-l||!sample.frame(9000,l,r)||l!=value(9000))return 6;
 auto warm=[&](uint64_t frame){float a=0,b=0;auto deadline=std::chrono::steady_clock::now()+2s;do{if(sample.frame(frame,a,b))return a==value(frame)&&b==-a;std::this_thread::sleep_for(1ms);}while(std::chrono::steady_clock::now()<deadline&&!service->failed());return false;};
 if(!warm(100000)||service->pagesRead()==0)return 7;
 // The paired PCM path must match independent reads both within a page
 // and at its boundary, including a pinned-to-streamed transition.
 for(uint64_t a:{uint64_t(0),uint64_t(9000),uint64_t(100000),uint64_t(25*streamPageFrames-1)}){
  if(!warm(a)||!warm(a+1))return 35;
  float al=0,ar=0,bl=0,br=0;
  if(!sample.pair(a,a+1,al,ar,bl,br)||al!=value(a)||ar!=-al||bl!=value(a+1)||br!=-bl)return 36;
 }
 // Native oscillator reads exactly the same samples as resident playback.
 MultisampleVoice streamed,ram;float sl=0,sr=0,rl=0,rr=0;
 if(!startInstrumentVoice(bank,60,127,48000,streamed)||!startInstrumentVoice(reference,60,127,48000,ram))return 8;
 for(uint64_t f=0;f<120000;++f){
  if(f%streamPageFrames==0&&(!warm(f)||!warm(f+streamPageFrames)))return 9;
  streamed.next(sl,sr);ram.next(rl,rr);if(sl!=rl||sr!=rr)return 10;
 }
 // Fractional stereo pitch, non-zero offsets, crossfade and sustain release
 // across disk pages. Warm required page pairs for deterministic parity.
 if(!startInstrumentVoice(bank,61,127,96000,streamed)||!startInstrumentVoice(reference,61,127,96000,ram))return 11;
 for(int i=0;i<120000;++i){
  if(i==100000){streamed.release();ram.release();}
  if(streamed.active&&i%256==0){
   auto p=uint64_t(streamed.position);if(!warm(p)||!warm(std::min<uint64_t>(p+streamPageFrames,frames-1)))return 12;
   if(streamed.looping()&&p+512>=uint64_t(streamed.loopLimit-streamed.overlap)&&p<uint64_t(streamed.loopLimit)){
    if(!warm(uint64_t(streamed.loopBegin))||!warm(uint64_t(streamed.loopBegin)+streamPageFrames))return 13;
   }
  }
  streamed.next(sl,sr);ram.next(rl,rr);if(sl!=rl||sr!=rr)return 14;
 }
 // Multiple real-time readers share a single worker/cache. Successful reads
 // must never expose another resource/page, including after eviction.
 std::atomic<bool> good{true};std::array<std::thread,4> readers;
 for(size_t t=0;t<readers.size();++t)readers[t]=std::thread([&,t]{for(uint64_t i=0;i<100;++i){uint64_t p=(100+t*113+i*7)%sample.wave.pages(),f=p*streamPageFrames+13;if(f>=frames)f=frames-1;if(!warm(f)){good=false;break;}
  if(f+1<frames){float a=0,b=0,c=0,d=0;const auto deadline=std::chrono::steady_clock::now()+2s;bool got=false;
   do{got=sample.pair(f,f+1,a,b,c,d);if(!got)std::this_thread::sleep_for(1ms);}while(!got&&std::chrono::steady_clock::now()<deadline&&!service->failed());
   if(!got||a!=value(f)||b!=-a||c!=value(f+1)||d!=-c){good=false;break;}}
 }});
 for(auto& thread:readers)thread.join();if(!good||service->pagesRead()<100||service->failed())return 15;
 // Reset only after all readers have joined: the directory must not retain
 // stale entries, the pinned attack remains valid, and a cold page reloads.
 constexpr uint64_t coldFrame=200*streamPageFrames+13;
 if(!warm(coldFrame)||!service->clearCacheAtQuiescence())return 32;
 if(!sample.frame(0,l,r)||l!=value(0)||r!=-l)return 33;
 if(sample.frame(coldFrame,l,r)||!warm(coldFrame))return 34;

 // Native Cosmos render path, same PCM and envelopes when required pages
 // have been delivered. No UI, JUCE, or physical audio device is needed.
 Patch p;p.master=1;for(auto& x:p.layer){x.enabled=false;x.gain=0;x.osc[0].level=0;}
 auto& layer=p.layer[0];layer.enabled=true;layer.gain=1;layer.attack=.001f;layer.decay=.01f;layer.sustain=1;layer.release=.01f;layer.filter1.model=layer.filter2.model=1;layer.osc[0].mode=OscMode::sample;layer.osc[0].level=1;
 Engine diskEngine(false),ramEngine(false);diskEngine.prepareDry(48000);ramEngine.prepareDry(48000);
 diskEngine.noteOn(0,60,1);ramEngine.noteOn(0,60,1);
 std::array<float,256> a{},b{},c{},d{};
 for(uint64_t f=0;f<40000;f+=a.size()){
  if(f%streamPageFrames==0&&(!warm(f)||!warm(f+streamPageFrames)))return 16;
  a.fill(0);b.fill(0);c.fill(0);d.fill(0);
  layer.acoustic[0]=&bank;diskEngine.renderSynth(a.data(),b.data(),int(a.size()),p);
  layer.acoustic[0]=&reference;ramEngine.renderSynth(c.data(),d.data(),int(c.size()),p);
  if(a!=c||b!=d)return 17;
 }
 // Full native voice count, sharing pages without duplicating PCM.
 diskEngine.reset();ramEngine.reset();for(int n=0;n<32;++n){diskEngine.noteOn(n%16,60,1);ramEngine.noteOn(n%16,60,1);}
 for(uint64_t f=0;f<16384;f+=a.size()){
  if(f%streamPageFrames==0&&(!warm(f)||!warm(f+streamPageFrames)))return 25;
  a.fill(0);b.fill(0);c.fill(0);d.fill(0);layer.acoustic[0]=&bank;diskEngine.renderSynth(a.data(),b.data(),int(a.size()),p);layer.acoustic[0]=&reference;ramEngine.renderSynth(c.data(),d.data(),int(c.size()),p);
  if(a!=c||b!=d)return 26;
 }
 LoadedInstrument rejected;if(loadStreamedInstrument(path,rejected,1024)||!rejected.samples.empty())return 18;
 // Tamper with a never-requested page after validation. The pinned handle
 // must reject CRC mismatch and all subsequent output must fail closed.
 uint64_t corruptPage=sample.wave.pages()-2,corruptFrame=corruptPage*streamPageFrames;
 {std::fstream f(path,std::ios::in|std::ios::out|std::ios::binary);if(!f)return 19;f.seekp(std::streamoff(sample.wave.entry.offset+sample.wave.data+corruptFrame*8));char byte=0x5a;if(!f.write(&byte,1).flush())return 20;}
 sample.prefetch(corruptPage);auto deadline=std::chrono::steady_clock::now()+2s;while(!service->failed()&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(1ms);
 if(!service->failed()||sample.frame(0,l,r))return 21;
 for(int i=0;i<40;++i)streamed.next(sl,sr);if(sl!=0||sr!=0)return 22;
 // The new single-pass verifier must reject corrupted bytes even when
 // untouched by playback, and an explicit reload can recover a repaired bank.
 LoadedInstrument damaged;if(loadStreamedInstrument(path,damaged,budget)||!damaged.samples.empty())return 27;
 {std::fstream f(path,std::ios::in|std::ios::out|std::ios::binary);if(!f)return 28;f.seekp(std::streamoff(sample.wave.entry.offset+sample.wave.data+corruptFrame*8));char original=char(std::bit_cast<uint32_t>(value(corruptFrame))&255);if(!f.write(&original,1).flush())return 29;}
 LoadedInstrument repaired;uint32_t recoveredCRC=0;
 if(!loadStreamedInstrument(path,repaired,budget,&recoveredCRC)||recoveredCRC!=crc||repaired.streamService->failed())return 30;
 const auto& recoveredSample=*repaired.samples[0].streamed;auto recoverDeadline=std::chrono::steady_clock::now()+2s;
 bool recovered=false;do{recovered=recoveredSample.frame(corruptFrame,l,r);if(!recovered)std::this_thread::sleep_for(1ms);}while(!recovered&&std::chrono::steady_clock::now()<recoverDeadline);
 if(!recovered||l!=value(corruptFrame)||r!=-l)return 31;
 std::cout<<"Streaming QA: "<<frames<<" stereo frames, "<<streamedMemory(bank)<<" resident bytes, "<<service->pagesRead()<<" disk pages, "<<service->underruns()<<" cache misses (including deliberate cold reads), integrity fail-closed\n";
 diskEngine.reset();ramEngine.reset();streamed.stop();ram.stop();
 return 0;
}
