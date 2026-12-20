#pragma once
#include "OmnisourceIntegrity.h"
#include "OmnisourceMetadata.h"
#include "OmnisourceWave.h"
namespace cosmos::omnisource {
struct LoadedInstrument {
 Metadata metadata;
 std::vector<SfzRegion> regions;
 std::vector<DecodedWave> samples;
 std::vector<size_t> regionSamples;
 // Optional immutable MIDI lookup, prepared off the audio thread.
 std::vector<int> midiLookup,releaseLookup;
};
// Control thread only. Canonical mapping references are decimal resource IDs + .wav.
// Keep the instrument immutable and alive while voices reference its PCM.
inline bool loadInstrument(std::istream& in,LoadedInstrument& out,size_t maxSamples=33554432,uint32_t* checksum=nullptr){
 out={};LoadedInstrument bank;std::vector<Entry> entries;
 uint32_t verified=0;if(!openVerified(in,entries,&verified))return false;
 auto find=[&](Kind kind)->const Entry*{for(auto& e:entries)if(e.kind==kind)return &e;return nullptr;};
 auto read=[&](const Entry& e,size_t cap,std::vector<uint8_t>& bytes){if(e.size>cap)return false;bytes.resize(size_t(e.size));return readSlice(in,e,0,bytes);};
 std::vector<uint8_t> bytes;auto m=find(Kind::manifest),mapping=find(Kind::mapping);
 if(!m||!mapping||!read(*m,8192,bytes)||!decodeMetadata(bytes,bank.metadata)||!metadataReferences(bank.metadata,entries))return false;
 if(!read(*mapping,16*1024*1024,bytes))return false;
 std::string error;if(!sfzMapping(std::string_view(reinterpret_cast<const char*>(bytes.data()),bytes.size()),bank.regions,error))return false;
 std::map<uint32_t,const Entry*> audio;
 for(auto& e:entries)if(e.kind==Kind::audio)audio.emplace(e.id,&e);
 std::map<uint32_t,size_t> loaded;
 for(auto& region:bank.regions){
  auto& name=region.sample;if(name.size()<5||name.substr(name.size()-4)!=".wav")return false;
  uint32_t id=0;auto end=name.data()+name.size()-4;auto parsed=std::from_chars(name.data(),end,id);
  if(parsed.ec!=std::errc{}||parsed.ptr!=end||name!=std::to_string(id)+".wav")return false;
  auto existing=loaded.find(id);
  if(existing!=loaded.end()){bank.regionSamples.push_back(existing->second);continue;}
  auto entry=audio.find(id);if(entry==audio.end()||!read(*entry->second,128*1024*1024,bytes))return false;
  DecodedWave wave;if(!decodeWave(bytes,wave,std::min<size_t>(maxSamples,16777216)))return false;
  maxSamples-=wave.pcm.size();auto index=bank.samples.size();loaded.emplace(id,index);
  bank.samples.push_back(std::move(wave));bank.regionSamples.push_back(index);
 }
 for(size_t i=0;i<bank.regions.size();++i)
  if(!validRegionPlayback(bank.samples[bank.regionSamples[i]].view(),bank.regions[i]))return false;
 if(checksum)*checksum=verified;out=std::move(bank);return true;
}
inline bool prepareMidiLookup(LoadedInstrument& bank){
 if(bank.regions.empty()||bank.regions.size()>4096||bank.regionSamples.size()!=bank.regions.size())return false;
 std::vector<int> lookup(128*128,-1),release(128*128,-1);
 for(size_t i=0;i<bank.regions.size();++i){
  const auto& r=bank.regions[i];
  if(r.low<0||r.high>127||r.low>r.high||r.lowVel<0||r.highVel>127||r.lowVel>r.highVel||bank.regionSamples[i]>=bank.samples.size()||!validRegionPlayback(bank.samples[bank.regionSamples[i]].view(),r))return false;
  for(int n=r.low;n<=r.high;++n)for(int v=std::max(1,r.lowVel);v<=r.highVel;++v){
   auto& table=r.trigger==Trigger::attack?lookup:release;auto& slot=table[size_t(n)*128+size_t(v)];if(slot<0)slot=int(i);
  }
 }
 bank.midiLookup.swap(lookup);bank.releaseLookup.swap(release);return true;
}
inline bool startInstrumentVoice(const LoadedInstrument& bank,int note,int velocity,double rate,MultisampleVoice& voice,Trigger trigger=Trigger::attack){
 voice.stop();if(note<0||note>127||velocity<1||velocity>127)return false;
 const auto& lookup=trigger==Trigger::attack?bank.midiLookup:bank.releaseLookup;
 int region=lookup.size()==128*128?lookup[size_t(note)*128+size_t(velocity)]:selectRegion(bank.regions,note,velocity,trigger);
 if(region<0||size_t(region)>=bank.regionSamples.size())return false;
 auto sample=bank.regionSamples[size_t(region)];if(sample>=bank.samples.size())return false;
 return voice.start(bank.samples[sample].view(),bank.regions[size_t(region)],note,rate);
}
// PCM views are pinned by the processor cache until quiescent reset.
// A rapid replacement during a fade uses the last rendered sample as its
// starting point. Each slot has one attack, one release and one outgoing voice.
struct AcousticPlayback {
 const LoadedInstrument* bank=nullptr;
 MultisampleVoice current{},outgoing{},releaseSample{};
 int key=0,vel=0;double outputRate=48000;bool released=false;
 float lastL=0,lastR=0,fromL=0,fromR=0;
 int remaining=0,length=0;
 bool liveOutgoing=false;
 void reset(){*this={};}
 void select(const LoadedInstrument& next,int note,int velocity,double rate,bool alreadyReleased=false){
  if(bank==&next)return;
  const bool first=bank==nullptr;
  if(bank){
   fromL=lastL;fromR=lastR;liveOutgoing=remaining==0&&!releaseSample.active;
   outgoing=liveOutgoing?current:MultisampleVoice{};
   length=std::max(2,int(rate*.005));remaining=length;
  }
  bank=&next;key=note;vel=velocity;outputRate=rate;releaseSample={};
  startInstrumentVoice(next,note,velocity,rate,current);
  if(alreadyReleased||released){released=false;if(first)release();else{released=true;current.release();}}
 }
 void release(){
  if(released)return;
  released=true;current.release();outgoing.release();
  if(bank)startInstrumentVoice(*bank,key,vel,outputRate,releaseSample,Trigger::release);
 }
 void next(float& l,float& r,double ratio=1){
  current.next(l,r,ratio);
  if(releaseSample.active){
   float tailL=0,tailR=0;releaseSample.next(tailL,tailR,ratio);
   constexpr double max=std::numeric_limits<float>::max();
   l=float(std::clamp(double(l)+tailL,-max,max));r=float(std::clamp(double(r)+tailR,-max,max));
  }
  if(remaining>0){
   float oldL=0,oldR=0;if(liveOutgoing)outgoing.next(oldL,oldR,ratio);
   const float t=1.f-float(remaining-1)/float(length-1);
   const bool live=liveOutgoing&&remaining!=length;
   l=std::lerp(live?oldL:fromL,l,t);r=std::lerp(live?oldR:fromR,r,t);
   if(--remaining==0){outgoing={};liveOutgoing=false;}
  }
  lastL=l;lastR=r;
 }
};

}
