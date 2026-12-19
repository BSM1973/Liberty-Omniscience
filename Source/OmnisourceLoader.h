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
 std::vector<int> midiLookup;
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
 if(checksum)*checksum=verified;out=std::move(bank);return true;
}
inline bool prepareMidiLookup(LoadedInstrument& bank){
 if(bank.regions.empty()||bank.regions.size()>4096||bank.regionSamples.size()!=bank.regions.size())return false;
 std::vector<int> lookup(128*128,-1);
 for(size_t i=0;i<bank.regions.size();++i){
  const auto& r=bank.regions[i];
  if(r.low<0||r.high>127||r.low>r.high||r.lowVel<0||r.highVel>127||r.lowVel>r.highVel||bank.regionSamples[i]>=bank.samples.size())return false;
  for(int n=r.low;n<=r.high;++n)for(int v=std::max(1,r.lowVel);v<=r.highVel;++v){
   auto& slot=lookup[size_t(n)*128+size_t(v)];if(slot<0)slot=int(i);
  }
 }
 bank.midiLookup.swap(lookup);return true;
}
inline bool startInstrumentVoice(const LoadedInstrument& bank,int note,int velocity,double rate,MultisampleVoice& voice){
 voice.stop();if(note<0||note>127||velocity<1||velocity>127)return false;
 int region=bank.midiLookup.size()==128*128?bank.midiLookup[size_t(note)*128+size_t(velocity)]:selectRegion(bank.regions,note,velocity);
 if(region<0||size_t(region)>=bank.regionSamples.size())return false;
 auto sample=bank.regionSamples[size_t(region)];if(sample>=bank.samples.size())return false;
 return voice.start(bank.samples[sample].view(),bank.regions[size_t(region)].root,note,rate);
}
}
