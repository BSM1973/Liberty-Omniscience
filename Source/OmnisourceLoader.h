#pragma once
#include "OmnisourceIntegrity.h"
#include "OmnisourceMetadata.h"
#include "OmnisourceWave.h"
namespace cosmos::omnisource {
struct LoadedInstrument {
 Metadata metadata;SfzControl controls;
 std::vector<uint8_t> artwork;
 std::vector<SfzRegion> regions;
 std::vector<DecodedWave> samples;
 std::shared_ptr<DiskStreamer> streamService;
 std::vector<size_t> regionSamples;
 // Optional immutable MIDI lookup, prepared off the audio thread.
 std::vector<int> midiLookup,releaseLookup;
 // Advanced mappings use bounded per-key candidate lists, never a per-sample scan.
 std::array<uint32_t,129> candidateOffsets{};
 std::vector<uint16_t> candidates;
 std::array<float,overviewBins> overview{};bool overviewAvailable=false;
 bool advanced=false,layered=false,ccDynamic=false;int switchLow=-1,switchHigh=-1,switchDefault=-1;
 bool isSwitch(int key)const{return switchLow>=0&&key>=switchLow&&key<=switchHigh;}

};
inline size_t representativeRegion(const LoadedInstrument& bank){
 size_t chosen=bank.regions.size();int best=10000;
 for(size_t i=0;i<bank.regions.size()&&i<bank.regionSamples.size();++i){
  const auto& r=bank.regions[i];if(r.trigger!=Trigger::attack||bank.regionSamples[i]>=bank.samples.size())continue;
  const int score=128*std::abs(std::clamp(60,r.low,r.high)-60)+std::abs(std::clamp(100,r.lowVel,r.highVel)-100);
  if(score<best){best=score;chosen=i;}
 }
 return chosen;
}
inline bool fullPreview(const LoadedInstrument& bank,std::span<float> points){
 std::fill(points.begin(),points.end(),0.f);if(!bank.overviewAvailable||points.empty())return false;
 for(size_t i=0;i<points.size();++i)points[i]=bank.overview[std::min(overviewBins-1,i*overviewBins/points.size())];return true;
}
// UI-only representative attack waveform, from immutable decoded/pinned PCM.
inline bool attackPreview(const LoadedInstrument& bank,std::span<float> points){
 std::fill(points.begin(),points.end(),0.f);if(points.empty())return false;
 const auto chosen=representativeRegion(bank);if(chosen==bank.regions.size())return false;
 const auto& r=bank.regions[chosen];const auto v=bank.samples[bank.regionSamples[chosen]].view();
 if(!validSample(v)||r.offset>=v.frames())return false;
 const uint64_t end=std::min(v.frames(),r.end==unspecifiedFrame?v.frames():r.end+1);
 if(end<=r.offset)return false;
 uint64_t count=std::min<uint64_t>(end-r.offset,16384);
 if(v.stream){
  uint64_t available=0;
  while(available<count){
   const auto at=r.offset+available,page=at/streamPageFrames;
   auto it=v.stream->residentPage(page);
   if(it==v.stream->resident.end()||it->first!=page)break;
   const uint64_t frames=it->second.size()/v.channels,offset=at%streamPageFrames;
   if(offset>=frames)break;
   available+=std::min(count-available,frames-offset);
  }
  count=available;
 }
 if(!count)return false;
 float peak=0.f;
 for(size_t i=0;i<points.size();++i){
  const uint64_t begin=i*count/points.size(),last=std::max(begin+1,(i+1)*count/points.size());
  float value=0.f;
  for(uint64_t f=begin;f<last;++f){
   const uint64_t at=r.offset+f;const float* pcm=nullptr;
   if(v.stream){auto it=v.stream->residentPage(at/streamPageFrames);pcm=it->second.data()+(at%streamPageFrames)*v.channels;}
   else pcm=v.pcm.data()+at*v.channels;
   for(unsigned ch=0;ch<v.channels;++ch)if(std::abs(pcm[ch])>std::abs(value))value=pcm[ch];
  }
  points[i]=value;peak=std::max(peak,std::abs(value));
 }
 if(peak>0.f)for(auto& x:points)x/=peak; // visual only; never alters sample gain
 return true;
}
// Control/UI thread only. Measure only the mandatory attack page (up to 4096 frames) of the representative
// attack, including authored region volume, before instrument trim/DSP.
// Never request disk pages or normalize the underlying PCM.
struct AcousticGainMeasurement {bool available=false;float rmsDb=0,peakDb=0,trimDb=0;uint64_t frames=0;};
inline AcousticGainMeasurement measureAcousticRegion(const LoadedInstrument& bank,size_t chosen){
 AcousticGainMeasurement m;
 if(chosen>=bank.regions.size()||chosen>=bank.regionSamples.size()||bank.regionSamples[chosen]>=bank.samples.size())return m;
 const auto& r=bank.regions[chosen];const auto v=bank.samples[bank.regionSamples[chosen]].view();
 if(!validSample(v)||r.offset>=v.frames())return m;
 const auto end=std::min(v.frames(),r.end==unspecifiedFrame?v.frames():r.end+1);
 if(end<=r.offset)return m;
 auto frames=std::min<uint64_t>(end-r.offset,streamPageFrames-r.offset%streamPageFrames);
 const float* pcm=nullptr;
 // The measurement cannot cross this page; resolve the pinned page once,
 // rather than searching its resident index for every frame.
 if(v.stream){
  const auto page=r.offset/streamPageFrames,offset=r.offset%streamPageFrames;
  const auto it=v.stream->residentPage(page);
  if(it==v.stream->resident.end()||it->first!=page||offset>=it->second.size()/v.channels)return m;
  frames=std::min<uint64_t>(frames,it->second.size()/v.channels-offset);
  pcm=it->second.data()+offset*v.channels;
 }else pcm=v.pcm.data()+r.offset*v.channels;
 double sum=0,peak=0;
 for(uint64_t f=0;f<frames;++f){
  for(unsigned ch=0;ch<v.channels;++ch){const double x=pcm[f*v.channels+ch];if(!std::isfinite(x))return m;sum+=x*x;peak=std::max(peak,std::abs(x));}
 }
 if(frames<256||sum<=0||peak<=0)return m;
 const double rmsDb=10*std::log10(sum/double(frames*v.channels))+r.volume;
 const double peakDb=20*std::log10(peak)+r.volume;
 if(!std::isfinite(rmsDb)||!std::isfinite(peakDb)||rmsDb< -80)return m;
 const double trim=std::min(-24-rmsDb,-6-peakDb);
 m={true,float(rmsDb),float(peakDb),float(std::clamp(std::floor(trim*10)/10,-18.,18.)),frames};
 return m;
}
inline AcousticGainMeasurement measureAcousticGain(const LoadedInstrument& bank){
 return measureAcousticRegion(bank,representativeRegion(bank));
}
// Optional control-side shared trim: sample at most 32 evenly spaced attack zones,
// never read disk, allocate memory, alter PCM or change articulation/velocity ratios.
// This is an attack estimate, not LUFS, an all-zone peak bound or final mix level.
struct AcousticLoudnessProfile {
 bool available=false;size_t eligible=0,attempted=0,measured=0;
 float medianDb=0,minDb=0,maxDb=0,peakDb=0,trimDb=0;
};
inline AcousticLoudnessProfile measureAcousticLoudness(const LoadedInstrument& bank,int selectedSwitch=-1){
 AcousticLoudnessProfile p;
 if(bank.regions.size()>4096)return p;
 auto eligible=[&](size_t i){
  const auto& r=bank.regions[i];
  return r.trigger==Trigger::attack && (selectedSwitch<0||r.switchLast<0||r.switchLast==selectedSwitch)
   && i<bank.regionSamples.size()&&bank.regionSamples[i]<bank.samples.size();
 };
 for(size_t i=0;i<bank.regions.size();++i)if(eligible(i))++p.eligible;
 if(!p.eligible)return p;
 constexpr size_t limit=32;
 const size_t count=std::min(limit,p.eligible);
 std::array<float,limit> rms{};
 size_t ordinal=0;
 p.peakDb=-std::numeric_limits<float>::infinity();
 for(size_t i=0;i<bank.regions.size()&&p.attempted<count;++i){
  if(!eligible(i))continue;
  const size_t target=count==1?0:p.attempted*(p.eligible-1)/(count-1);
  if(ordinal++!=target)continue;
  ++p.attempted;
  const auto m=measureAcousticRegion(bank,i);
  if(!m.available)continue;
  rms[p.measured++]=m.rmsDb;p.peakDb=std::max(p.peakDb,m.peakDb);
 }
 // No confident recommendation when the majority of sampled attacks are unavailable.
 if(!p.measured||p.measured*2<p.attempted)return p;
 std::sort(rms.begin(),rms.begin()+p.measured);
 p.minDb=rms[0];p.maxDb=rms[p.measured-1];
 p.medianDb=(rms[(p.measured-1)/2]+rms[p.measured/2])*.5f;
 const double trim=std::min(-24.-p.medianDb,-6.-p.peakDb);
 p.trimDb=float(std::clamp(std::floor(trim*10)/10,-18.,18.));
 p.available=true;return p;
}
inline bool prepareMidiLookup(LoadedInstrument& bank);
// Control thread only. Canonical mapping references are decimal resource IDs + .wav.
// Keep the instrument immutable and alive while voices reference its PCM.
inline bool loadInstrument(std::istream& in,LoadedInstrument& out,size_t maxSamples=33554432,uint32_t* checksum=nullptr){
 out={};LoadedInstrument bank;std::vector<Entry> entries;
 uint32_t verified=0;if(!openVerified(in,entries,&verified))return false;
 auto find=[&](Kind kind)->const Entry*{for(auto& e:entries)if(e.kind==kind)return &e;return nullptr;};
 auto read=[&](const Entry& e,size_t cap,std::vector<uint8_t>& bytes){if(e.size>cap)return false;bytes.resize(size_t(e.size));return readSlice(in,e,0,bytes);};
 std::vector<uint8_t> bytes;auto m=find(Kind::manifest),mapping=find(Kind::mapping);
 if(!m||!mapping||!read(*m,8192,bytes)||!decodeMetadata(bytes,bank.metadata)||!metadataReferences(bank.metadata,entries))return false;
 if(bank.metadata.imageId){for(auto& e:entries)if(e.id==bank.metadata.imageId&&e.kind==Kind::image){uint32_t w,h;if(!read(e,16*1024*1024,bank.artwork)||!pngDimensions(bank.artwork,w,h))bank.artwork.clear();break;}}
 if(!read(*mapping,16*1024*1024,bytes))return false;
 std::string error;if(!sfzMapping(std::string_view(reinterpret_cast<const char*>(bytes.data()),bytes.size()),bank.regions,error,&bank.controls)||bank.regions.size()>4096)return false;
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
 if(!prepareMidiLookup(bank))return false;
 const auto chosen=representativeRegion(bank);
 if(chosen<bank.regions.size()){const auto& w=bank.samples[bank.regionSamples[chosen]];accumulateOverview(bank.overview,w.pcm,w.channels,0,w.view().frames());normalizeOverview(bank.overview);bank.overviewAvailable=true;}
 if(checksum)*checksum=verified;out=std::move(bank);return true;
}
// Disk-backed banks preserve the v1 envelope. Index/footer inspection is
// only a plan: the exact open handle is verified in scanVerified before publication.
inline constexpr uint64_t streamContainerLimit=64ull*1024*1024*1024;
inline constexpr uint64_t streamThreshold=16ull*1024*1024;
inline size_t streamedMemory(const LoadedInstrument& bank){
 if(!bank.streamService)return 0;
 size_t n=DiskStreamer::cacheBytes()+bank.streamService->indexBytes();
 for(auto& w:bank.samples)if(w.streamed)n+=w.streamed->residentBytes();return n;
}
// Account for immutable mapping, lookup and PCM descriptors before optional
// read-ahead. The same accounting is used by the processor-wide bank cache.
inline size_t instrumentMetadataMemory(const LoadedInstrument& bank){
 size_t n=sizeof(bank.overview)+sizeof(bank.overviewAvailable)+sizeof(SfzControl)+bank.controls.cc1Label.capacity()+1+bank.artwork.capacity()+(bank.midiLookup.capacity()+bank.releaseLookup.capacity())*sizeof(int)+bank.regions.capacity()*sizeof(SfzRegion)+bank.candidates.capacity()*sizeof(uint16_t)+sizeof(bank.candidateOffsets)+bank.regionSamples.capacity()*sizeof(size_t)+bank.samples.capacity()*sizeof(DecodedWave);
 for(const auto& r:bank.regions)n+=r.sample.capacity()+r.globalLabel.capacity()+r.groupLabel.capacity()+3;
 return n;
}
inline size_t instrumentMemory(const LoadedInstrument& bank){
 size_t n=instrumentMetadataMemory(bank)+streamedMemory(bank);
 for(auto& w:bank.samples)n+=w.pcm.capacity()*sizeof(float);return n;
}
inline bool loadStreamedInstrument(std::unique_ptr<std::istream> file,const std::vector<Entry>& entries,uint32_t verified,LoadedInstrument& out,size_t maxBytes,std::string* diagnostic=nullptr,size_t extraInputBytes=0){
 if(diagnostic)*diagnostic="Structure, index ou limites OMNISOURCE invalides.";
 out={};if(!file||!*file||maxBytes<DiskStreamer::cacheBytes()||entries.empty()||entries.back().offset>streamContainerLimit||entries.back().size>streamContainerLimit-entries.back().offset)return false;
 LoadedInstrument bank;bank.streamService=std::make_shared<DiskStreamer>(std::move(file),extraInputBytes);auto& service=*bank.streamService;auto& in=service.file();
 auto find=[&](Kind kind)->const Entry*{for(auto& e:entries)if(e.kind==kind)return &e;return nullptr;};
 auto read=[&](const Entry& e,size_t cap,std::vector<uint8_t>& bytes){if(e.size>cap)return false;bytes.resize(size_t(e.size));return readSlice(in,e,0,bytes);};
 std::vector<uint8_t> bytes,manifest;auto m=find(Kind::manifest),mapping=find(Kind::mapping);
 if(!m||!mapping||!read(*m,8192,manifest)||!decodeMetadata(manifest,bank.metadata)||!metadataReferences(bank.metadata,entries)||!read(*mapping,16*1024*1024,bytes))return false;
 if(bank.metadata.imageId){for(auto& e:entries)if(e.id==bank.metadata.imageId&&e.kind==Kind::image){uint32_t w,h;if(!read(e,16*1024*1024,bank.artwork)||!pngDimensions(bank.artwork,w,h))bank.artwork.clear();break;}}
 std::string error;if(!sfzMapping(std::string_view(reinterpret_cast<const char*>(bytes.data()),bytes.size()),bank.regions,error,&bank.controls)||bank.regions.size()>4096)return false;
 std::map<uint32_t,const Entry*> audio;for(auto& e:entries)if(e.kind==Kind::audio)audio.emplace(e.id,&e);
 std::map<uint32_t,size_t> loaded;std::vector<std::shared_ptr<StreamedSample>> samples;
 std::vector<std::vector<uint64_t>> preload;
 for(auto& region:bank.regions){
  auto& name=region.sample;if(name.size()<5||name.substr(name.size()-4)!=".wav")return false;
  uint32_t id=0;auto end=name.data()+name.size()-4;auto parsed=std::from_chars(name.data(),end,id);
  if(parsed.ec!=std::errc{}||parsed.ptr!=end||name!=std::to_string(id)+".wav")return false;
  size_t index=0;auto existing=loaded.find(id);
  if(existing!=loaded.end())index=existing->second;
  else {
   auto entry=audio.find(id);WaveLayout layout;if(entry==audio.end()||!indexWave(in,*entry->second,layout))return false;
   auto sample=std::make_shared<StreamedSample>();sample->source=bank.streamService;sample->id=service.addResource(layout);sample->wave=layout;
   index=samples.size();samples.push_back(sample);preload.emplace_back();loaded.emplace(id,index);
   DecodedWave w;w.channels=layout.channels;w.rate=layout.rate;w.streamed=sample;bank.samples.push_back(std::move(w));
  }
  bank.regionSamples.push_back(index);
  const auto& w=samples[index]->wave;if(!validRegionPlayback(bank.samples[index].view(),region))return false;
  auto& pages=preload[index];auto pin=[&](uint64_t frame){pages.push_back(frame/streamPageFrames);};
  pin(region.offset);
  if(region.loop!=LoopMode::noLoop){
   pin(region.loopStart);pin(region.loopEnd);
   if(region.crossfadeSeconds>0)pin(uint64_t(double(region.loopEnd+1)-region.crossfadeSeconds*w.rate));
  }
 }
 if(!prepareMidiLookup(bank)){if(diagnostic)*diagnostic="Mapping OMNISOURCE incompatible (zones MIDI, articulations ou plus de 24 couches simultanées).";return false;}
 // Mandatory attack and loop pages are pinned; add one lookahead page when
 // the global decoded-memory budget permits. All other pages are evictable.
 size_t budget=maxBytes;
 if(diagnostic)*diagnostic="Mémoire OMNISOURCE insuffisante pour les pages obligatoires (attaque, relâchement, boucle).";
 auto reserve=[&](size_t n){if(n>budget)return false;budget-=n;return true;};
 if(!reserve(DiskStreamer::cacheBytes())||!reserve(service.indexBytes(true))||!reserve(instrumentMetadataMemory(bank)))return false;
 for(size_t i=0;i<samples.size();++i){
  auto& p=preload[i];const auto& w=samples[i]->wave;std::sort(p.begin(),p.end());p.erase(std::unique(p.begin(),p.end()),p.end());
  if(!reserve(sizeof(StreamedSample)))return false;
  for(auto page:p)if(!reserve(w.pageSamples(page)*sizeof(float)+sizeof(std::pair<uint64_t,std::vector<float>>)))return false;
 }
 for(size_t i=0;i<samples.size();++i){
  auto& p=preload[i];const auto& w=samples[i]->wave;
  auto orig=p;for(auto page:orig)if(page+1<w.pages()&&!std::binary_search(orig.begin(),orig.end(),page+1)&&reserve(w.pageSamples(page+1)*sizeof(float)+sizeof(std::pair<uint64_t,std::vector<float>>)))p.push_back(page+1);
  std::sort(p.begin(),p.end());p.erase(std::unique(p.begin(),p.end()),p.end());
 }
 std::vector<DiskStreamer::ResidentPages*> resident;for(auto& sample:samples)resident.push_back(&sample->resident);
 if(diagnostic)*diagnostic="Vérification du contenu OMNISOURCE échouée (lecture, intégrité ou PCM).";
 const auto chosen=representativeRegion(bank);const size_t preview=chosen<bank.regions.size()?bank.regionSamples[chosen]:size_t(-1);
 if(!service.scanVerified(entries,verified,manifest,bytes,preload,resident,preview,bank.overview))return false;
 if(preview<samples.size()){normalizeOverview(bank.overview);bank.overviewAvailable=true;}
 if(instrumentMemory(bank)>maxBytes){if(diagnostic)*diagnostic="Mémoire OMNISOURCE insuffisante après vérification.";return false;}
 service.start();out=std::move(bank);if(diagnostic)diagnostic->clear();return true;
}
inline bool loadStreamedInstrument(std::ifstream&& file,const std::vector<Entry>& entries,uint32_t verified,LoadedInstrument& out,size_t maxBytes,std::string* diagnostic=nullptr){
 return loadStreamedInstrument(std::make_unique<std::ifstream>(std::move(file)),entries,verified,out,maxBytes,diagnostic);
}
inline bool loadStreamedInstrument(const std::filesystem::path& path,LoadedInstrument& out,size_t maxBytes,uint32_t* checksum=nullptr){
 out={};std::error_code ec;const auto size=std::filesystem::file_size(path,ec);if(ec||size>streamContainerLimit||maxBytes<DiskStreamer::cacheBytes())return false;
 std::ifstream file(path,std::ios::binary);std::vector<Entry> entries;uint32_t identity=0;uint64_t length=0;
 if(!file||!inspectSealed(file,entries,identity,length)||!loadStreamedInstrument(std::move(file),entries,identity,out,maxBytes))return false;
 if(checksum)*checksum=identity;return true;
}
inline bool validatePerformanceMapping(const LoadedInstrument& bank,int& lo,int& hi,int& def,bool& advanced){
 lo=hi=def=-1;advanced=false;
 for(const auto& r:bank.regions){
  if(r.seqLength<1||r.seqLength>32||r.seqPosition<1||r.seqPosition>r.seqLength||
     !std::isfinite(r.pitchRandom)||r.pitchRandom<0||r.pitchRandom>1200||!std::isfinite(r.ampRandom)||r.ampRandom<0||r.ampRandom>12||
     r.previousNote< -1||r.previousNote>127||!std::isfinite(r.rtDecay)||r.rtDecay<0||r.rtDecay>200||
     r.switchLow< -1||r.switchHigh>127||r.switchLast< -1||r.switchDefault< -1||(r.switchLow<0)!=(r.switchHigh<0)||r.switchLow>r.switchHigh||
     (r.switchLast>=0&&(r.switchLast<r.switchLow||r.switchLast>r.switchHigh))||
     (r.switchDefault>=0&&(r.switchDefault<r.switchLow||r.switchDefault>r.switchHigh)))return false;
  advanced|=r.advanced();
  if(r.switchLow>=0){if(lo>=0&&(lo!=r.switchLow||hi!=r.switchHigh))return false;lo=r.switchLow;hi=r.switchHigh;}
  if(r.switchDefault>=0){if(def>=0&&def!=r.switchDefault)return false;def=r.switchDefault;}
 }
 return true;
}
inline bool prepareMidiLookup(LoadedInstrument& bank){
 if(bank.regions.empty()||bank.regions.size()>4096||bank.regionSamples.size()!=bank.regions.size())return false;
 int lo,hi,def;bool advanced;if(!validatePerformanceMapping(bank,lo,hi,def,advanced))return false;
 std::vector<int> lookup(128*128,-1),release(128*128,-1);
 for(size_t i=0;i<bank.regions.size();++i){
  const auto& r=bank.regions[i];
  if(r.low<0||r.high>127||r.low>r.high||r.lowVel<0||r.highVel>127||r.lowVel>r.highVel||bank.regionSamples[i]>=bank.samples.size()||!validRegionPlayback(bank.samples[bank.regionSamples[i]].view(),r))return false;
  if(r.trigger==Trigger::first||r.trigger==Trigger::legato)continue;
  for(int n=r.low;n<=r.high;++n)for(int v=std::max(1,r.lowVel);v<=r.highVel;++v){
   auto& table=r.trigger==Trigger::attack?lookup:release;auto& slot=table[size_t(n)*128+size_t(v)];if(slot<0)slot=int(i);
  }
 }
 std::array<uint32_t,129> offsets{};std::vector<uint16_t> candidates;
 bank.ccDynamic=std::any_of(bank.regions.begin(),bank.regions.end(),[](const auto& r){return r.hasCcFade();});
 bank.layered=std::any_of(bank.regions.begin(),bank.regions.end(),[](const auto& r){return r.extended;});
 if(advanced||bank.layered){
  for(int n=0;n<128;++n){offsets[n]=uint32_t(candidates.size());for(size_t i=0;i<bank.regions.size();++i)if(n>=bank.regions[i].low&&n<=bank.regions[i].high)candidates.push_back(uint16_t(i));}
  offsets[128]=uint32_t(candidates.size());
  // Explicit upper bound for simultaneous regions; reject rather than silently drop.
  if(bank.layered)for(int n=0;n<128;++n)for(int v=1;v<128;++v){int attacks=0,releases=0;for(auto i=offsets[n];i<offsets[n+1];++i){const auto& r=bank.regions[candidates[i]];if(v<r.lowVel||v>r.highVel)continue;if(r.trigger==Trigger::release)++releases;else ++attacks;}if(attacks>24||releases>24)return false;}
 }
 bank.midiLookup.swap(lookup);bank.releaseLookup.swap(release);bank.candidateOffsets=offsets;bank.candidates.swap(candidates);
 bank.advanced=advanced;bank.switchLow=lo;bank.switchHigh=hi;bank.switchDefault=def;return true;
}
struct PerformanceContext {int switchKey=-1;uint32_t sequence=0;bool legato=false;uint64_t seed=0;int previousNote=-1;};
inline int performanceRegion(const LoadedInstrument& bank,int note,int velocity,Trigger trigger,const PerformanceContext& ctx){
 if(note<0||note>127||velocity<1||velocity>127||bank.isSwitch(note))return -1;
 if(!bank.advanced){
  const auto& lookup=trigger==Trigger::attack?bank.midiLookup:bank.releaseLookup;
  return lookup.size()==128*128?lookup[size_t(note)*128+size_t(velocity)]:selectRegion(bank.regions,note,velocity,trigger);
 }
 int best=-1,priority=-1;
 for(uint32_t p=bank.candidateOffsets[note];p<bank.candidateOffsets[note+1];++p){
  const auto i=bank.candidates[p];const auto& r=bank.regions[i];
  const bool contextual=r.trigger==Trigger::first||r.trigger==Trigger::legato;
  if(r.trigger!=trigger&&!(trigger==Trigger::attack&&contextual&&(ctx.legato==(r.trigger==Trigger::legato))))continue;
  if(velocity<r.lowVel||velocity>r.highVel||(r.switchLast>=0&&r.switchLast!=ctx.switchKey)||(r.previousNote>=0&&r.previousNote!=ctx.previousNote)||int(ctx.sequence%uint32_t(r.seqLength))+1!=r.seqPosition)continue;
  // Specific switch and contextual mappings take precedence over generic fallback.
  const int score=(r.previousNote>=0?8:0)+(r.switchLast>=0?4:0)+(contextual?2:0)+(r.seqLength>1?1:0);
  if(score>priority){best=i;priority=score;}
 }
 return best;
}
inline double performanceRandom(uint64_t seed){
 seed+=0x9e3779b97f4a7c15ull;seed=(seed^(seed>>30))*0xbf58476d1ce4e5b9ull;seed=(seed^(seed>>27))*0x94d049bb133111ebull;seed^=seed>>31;
 return double(seed>>11)*(2./9007199254740992.)-1.;
}
inline bool startRegionVoice(const LoadedInstrument& bank,int region,int note,int velocity,double rate,MultisampleVoice& voice,const PerformanceContext& ctx,double outerVelocity=1.,double elapsedSeconds=0.){
 voice.stop();
 if(region<0||size_t(region)>=bank.regionSamples.size())return false;
 auto sample=bank.regionSamples[size_t(region)];if(sample>=bank.samples.size())return false;
 const auto& r=bank.regions[size_t(region)];
 if(!voice.start(bank.samples[sample].view(),r,note,rate,velocity,outerVelocity))return false;
 const auto seed=ctx.seed+uint64_t(region)*0x9e3779b97f4a7c15ull;
 if(r.pitchRandom>0)voice.step*=std::exp2(performanceRandom(seed)*r.pitchRandom/1200.);
 if(r.ampRandom>0)voice.gain*=std::pow(10.,performanceRandom(seed^0x83a12345ull)*r.ampRandom/20.);
 if(r.trigger==Trigger::release&&r.rtDecay>0)voice.gain*=std::pow(10.,-double(r.rtDecay)*std::max(0.,elapsedSeconds)/20.);
 return true;
}
inline bool startInstrumentVoice(const LoadedInstrument& bank,int note,int velocity,double rate,MultisampleVoice& voice,Trigger trigger=Trigger::attack,const PerformanceContext* context=nullptr,double outerVelocity=1.,double elapsedSeconds=0.){
 PerformanceContext fallback{bank.switchDefault,0,false,0};const auto& ctx=context?*context:fallback;
 return startRegionVoice(bank,performanceRegion(bank,note,velocity,trigger,ctx),note,velocity,rate,voice,ctx,outerVelocity,elapsedSeconds);
}
// PCM views are pinned by the processor cache until quiescent reset.
// A rapid replacement during a fade uses the last rendered sample as its
// starting point. Each slot has one attack, one release and one outgoing voice.
struct AcousticPlayback {
 const LoadedInstrument* bank=nullptr;
 MultisampleVoice current{},outgoing{},releaseSample{};
 std::array<MultisampleVoice,23> extraAttack{},extraRelease{};
 unsigned attacks=0,releases=0;
 void startLayers(Trigger trigger,MultisampleVoice& first,std::array<MultisampleVoice,23>& extra,unsigned& count){
  count=0;first.stop();
  if(!bank||bank->isSwitch(key))return;
  if(!bank->layered){startInstrumentVoice(*bank,key,vel,outputRate,first,trigger,&performance,outerVelocity,double(elapsedFrames)/outputRate);return;}
  if(key<0||key>127)return;
  for(auto p=bank->candidateOffsets[key];p<bank->candidateOffsets[key+1];++p){
   int i=bank->candidates[p];const auto& r=bank->regions[i];
   bool contextual=r.trigger==Trigger::first||r.trigger==Trigger::legato;
   if(r.trigger!=trigger&&!(trigger==Trigger::attack&&contextual&&(performance.legato==(r.trigger==Trigger::legato))))continue;
   if(vel<r.lowVel||vel>r.highVel||(r.switchLast>=0&&r.switchLast!=performance.switchKey)||(r.previousNote>=0&&r.previousNote!=performance.previousNote)||int(performance.sequence%uint32_t(r.seqLength))+1!=r.seqPosition)continue;
   if(count>=24)break;
   auto& voice=count?extra[count-1]:first;if(startRegionVoice(*bank,i,key,vel,outputRate,voice,performance,outerVelocity,double(elapsedFrames)/outputRate))++count;
  }
  if(count)--count;
 }
 uint64_t elapsedFrames=0;
 int key=0,vel=0;double outputRate=48000,outerVelocity=1.;bool released=false;PerformanceContext performance{};
 float lastL=0,lastR=0,fromL=0,fromR=0;
 int remaining=0,length=0;
 bool liveOutgoing=false;float ccSmooth=-1,ccStep=1,oldCc=0;
 void reset(){elapsedFrames=0;bank=nullptr;current={};outgoing={};releaseSample={};attacks=releases=0;key=vel=remaining=length=0;released=liveOutgoing=false;lastL=lastR=fromL=fromR=0;ccSmooth=-1;oldCc=0;}
 void select(const LoadedInstrument& next,int note,int velocity,double rate,bool alreadyReleased=false,const PerformanceContext* context=nullptr,double velocityGain=1.){
  if(bank==&next)return;
  const bool first=bank==nullptr;
  if(bank){
   oldCc=std::max(0.f,ccSmooth);fromL=lastL;fromR=lastR;liveOutgoing=remaining==0&&!releaseSample.active&&attacks==0&&releases==0;
   outgoing=liveOutgoing?current:MultisampleVoice{};
   length=std::max(2,int(rate*.005));remaining=length;
  }
  if(first)elapsedFrames=0;ccSmooth=-1;ccStep=float(127./std::max(1.,rate*.005));bank=&next;key=note;vel=velocity;outputRate=rate;outerVelocity=velocityGain;releaseSample={};releases=0;performance=context?*context:PerformanceContext{next.switchDefault,0,false,0};
  startLayers(Trigger::attack,current,extraAttack,attacks);
  if(alreadyReleased||released){released=false;if(first)release();else{released=true;current.release();for(unsigned i=0;i<attacks;++i)extraAttack[i].release();}}
 }
 void release(){
  if(released)return;
  released=true;current.release();outgoing.release();for(unsigned i=0;i<attacks;++i)extraAttack[i].release();
  if(bank)startLayers(Trigger::release,releaseSample,extraRelease,releases);
 }
 void next(float& l,float& r,double ratio=1,double bend=0,float cc1=-1){
  if(bank&&!released&&elapsedFrames<UINT64_MAX)++elapsedFrames;
  if(bank&&bank->ccDynamic){const float target=cc1>=0?std::clamp(cc1,0.f,127.f):float(std::max(0,bank->controls.cc1Default));if(ccSmooth<0)ccSmooth=target;else ccSmooth+=std::clamp(target-ccSmooth,-ccStep,ccStep);}
  const float cc=std::max(0.f,ccSmooth);
  current.next(l,r,ratio,bend,cc);
  for(unsigned i=0;i<attacks;++i){float a=0,b=0;extraAttack[i].next(a,b,ratio,bend,cc);l+=a;r+=b;}
  for(unsigned i=0;i<releases;++i){float a=0,b=0;extraRelease[i].next(a,b,ratio,bend,cc);l+=a;r+=b;}
  if(releaseSample.active){
   float tailL=0,tailR=0;releaseSample.next(tailL,tailR,ratio,bend,cc);
   constexpr double max=std::numeric_limits<float>::max();
   l=float(std::clamp(double(l)+tailL,-max,max));r=float(std::clamp(double(r)+tailR,-max,max));
  }
  if(remaining>0){
   float oldL=0,oldR=0;if(liveOutgoing)outgoing.next(oldL,oldR,ratio,bend,oldCc);
   const float t=1.f-float(remaining-1)/float(length-1);
   const bool live=liveOutgoing&&remaining!=length;
   l=std::lerp(live?oldL:fromL,l,t);r=std::lerp(live?oldR:fromR,r,t);
   if(--remaining==0){outgoing={};liveOutgoing=false;}
  }
  lastL=l;lastR=r;
 }
};

}

