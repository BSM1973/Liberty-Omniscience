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
};
// Control thread only. Canonical mapping references are decimal resource IDs + .wav.
// Keep the instrument immutable and alive while voices reference its PCM.
inline bool loadInstrument(std::istream& in,LoadedInstrument& out,size_t maxSamples=33554432){
 out={};LoadedInstrument bank;std::vector<Entry> entries;
 if(!openVerified(in,entries))return false;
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
 out=std::move(bank);return true;
}
inline bool startInstrumentVoice(const LoadedInstrument& bank,int note,int velocity,double rate,MultisampleVoice& voice){
 voice.stop();int region=selectRegion(bank.regions,note,velocity);
 if(region<0||size_t(region)>=bank.regionSamples.size())return false;
 auto sample=bank.regionSamples[size_t(region)];if(sample>=bank.samples.size())return false;
 return voice.start(bank.samples[sample].view(),bank.regions[size_t(region)].root,note,rate);
}
}
