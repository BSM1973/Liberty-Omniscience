#pragma once
#include "OmnisourceLoader.h"
#include <filesystem>
#include <fstream>
#include <iomanip>
namespace cosmos::omnisource {
// Import supported SFZ mappings without changing their musical mapping.
// Caller writes a new bank; existing banks must never be overwritten.
inline bool importSfz(const std::filesystem::path& source,std::ostream& out,
                       Metadata metadata,std::span<const uint8_t> image,std::string& error){
 namespace fs=std::filesystem;
 try{
  constexpr uint64_t cap=streamContainerLimit;
  auto read=[&](const fs::path& path,uint64_t limit,std::vector<uint8_t>& data){
   auto n=fs::file_size(path);if(!n||n>limit)return false;
   data.resize(size_t(n));std::ifstream in(path,std::ios::binary);
   return bool(in.read(reinterpret_cast<char*>(data.data()),std::streamsize(n)))&&in.peek()==std::char_traits<char>::eof();
  };
  std::vector<uint8_t> sfz; if(!read(source,16*1024*1024,sfz)){error="SFZ absent ou trop volumineux";return false;}
  std::string_view input(reinterpret_cast<const char*>(sfz.data()),sfz.size());
  if(input.starts_with("\xef\xbb\xbf"))input.remove_prefix(3);
  SfzControl controls;std::vector<SfzRegion> regions;if(!sfzMapping(input,regions,error,&controls)||regions.size()>4096){if(error.empty())error="Maximum 4096 zones";return false;}
  auto root=fs::canonical(source.parent_path());std::map<fs::path,uint32_t> ids;
  struct FileSample{fs::path path;uint64_t size;WaveLayout layout;};
  std::vector<FileSample> samples;
  uint64_t total=0;std::ostringstream mapping; mapping.imbue(std::locale::classic());mapping<<std::setprecision(17);
  if(controls.cc1Default>=0||!controls.cc1Label.empty()){mapping<<"<control>";if(controls.cc1Default>=0)mapping<<" set_cc1="<<controls.cc1Default;if(!controls.cc1Label.empty())mapping<<" label_cc1="<<controls.cc1Label;mapping<<"\n";}
  for(auto& r:regions){
   std::error_code ec;auto path=fs::canonical(root/fs::u8path(r.sample),ec);if(ec){error="Sample absent : "+r.sample;return false;}
   auto rel=path.lexically_relative(root);
   if(rel.empty()||rel.is_absolute()||*rel.begin()==".."||!fs::is_regular_file(path)){error="Sample hors du dossier de la banque";return false;}
   auto it=ids.find(path);uint32_t id;
   if(it==ids.end()){
    auto n=fs::file_size(path);if(!n||n>cap-total){error="Banque SFZ supérieure à 64 Gio";return false;}
    std::ifstream inputWave(path,std::ios::binary);WaveLayout layout;
    if(!inputWave||!indexWave(inputWave,Entry{Kind::audio,0,0,n},layout)){error="WAV non pris en charge : "+r.sample;return false;}
    total+=n;id=uint32_t(samples.size()+3);ids.emplace(path,id);samples.push_back({path,n,layout});
   }else id=it->second;
   const auto& layout=samples[id-3].layout;
   // Some exporters use a sample count as the inclusive SFZ end. Accept
   // exactly one-past-EOF at import, not arbitrary out-of-range values.
   // Preserve strict bounds in sealed banks and all playback paths.
   if(r.end==layout.frames&&layout.frames>0)r.end=layout.frames-1;
   auto boundsError=[&](const std::string& field,uint64_t value){
    error="Limites WAV invalides : "+r.sample+" ("+field+"="+std::to_string(value)+", trames="+std::to_string(layout.frames)+", frequence="+std::to_string(layout.rate)+" Hz)";return false;
   };
   if(r.offset>=layout.frames)return boundsError("offset",r.offset);
   if(r.end!=unspecifiedFrame&&(r.end>=layout.frames||r.offset>r.end))return boundsError("end",r.end);
   if(r.loop!=LoopMode::noLoop){
    if(r.loopEnd>=layout.frames||(r.end!=unspecifiedFrame&&r.loopEnd>r.end))return boundsError("loop_end",r.loopEnd);
    if(r.crossfadeSeconds*layout.rate>double(r.loopEnd-r.loopStart+1)*.5){error="Fondu de boucle trop long : "+r.sample;return false;}
   }
   if(!r.globalLabel.empty())metadata.name=r.globalLabel;
   mapping<<"<region> sample="<<id<<".wav lokey="<<r.low<<" hikey="<<r.high<<" pitch_keycenter="<<r.root<<" lovel="<<r.lowVel<<" hivel="<<r.highVel<<" offset="<<r.offset;
   if(r.end!=unspecifiedFrame)mapping<<" end="<<r.end;
   if(r.loop!=LoopMode::noLoop)mapping<<" loop_mode="<<(r.loop==LoopMode::sustain?"loop_sustain":"loop_continuous")<<" loop_start="<<r.loopStart<<" loop_end="<<r.loopEnd<<" loop_crossfade="<<r.crossfadeSeconds;
   if(r.trigger!=Trigger::attack)mapping<<" trigger="<<(r.trigger==Trigger::release?"release":r.trigger==Trigger::first?"first":"legato");
   if(r.switchLow>=0)mapping<<" sw_lokey="<<r.switchLow<<" sw_hikey="<<r.switchHigh;
   if(r.switchLast>=0)mapping<<" sw_last="<<r.switchLast;
   if(r.switchDefault>=0)mapping<<" sw_default="<<r.switchDefault;
   if(r.previousNote>=0)mapping<<" sw_previous="<<r.previousNote;
   if(r.rtDecay>0)mapping<<" rt_decay="<<r.rtDecay;
   mapping<<" seq_length="<<r.seqLength<<" seq_position="<<r.seqPosition<<" pitch_random="<<r.pitchRandom<<" amp_random="<<r.ampRandom;
   if(!r.globalLabel.empty())mapping<<" global_label="<<r.globalLabel;
   if(!r.groupLabel.empty())mapping<<" group_label="<<r.groupLabel;
   if(r.extended)mapping<<" volume="<<r.volume<<" tune="<<r.tune<<" pan="<<r.pan<<" bend_up="<<r.bendUp<<" bend_down="<<r.bendDown;
   if(r.hasEnvelope)mapping<<" ampeg_attack="<<r.attack<<" ampeg_decay="<<r.decay<<" ampeg_sustain="<<r.sustain<<" ampeg_release="<<r.release<<" ampeg_attack_shape="<<r.attackShape;
   if(r.velAttack!=0)mapping<<" ampeg_vel2attack="<<r.velAttack;
   if(r.hasCcFade()){mapping<<" xf_cccurve="<<(r.ccPower?"power":"gain");const char* edges[]={"xfin_locc1","xfin_hicc1","xfout_locc1","xfout_hicc1"};for(unsigned i=0;i<4;++i)if(r.ccFade[i]!=255)mapping<<" "<<edges[i]<<"="<<int(r.ccFade[i]);}
   if(r.hasVelFade()){mapping<<" xf_velcurve="<<(r.velPower?"power":"gain");const char* edges[]={"xfin_lovel","xfin_hivel","xfout_lovel","xfout_hivel"};for(unsigned i=0;i<4;++i)if(r.velFade[i]!=255)mapping<<" "<<edges[i]<<"="<<int(r.velFade[i]);}
   if(r.hasVeltrack())mapping<<" amp_veltrack="<<r.ampVeltrack;
   if(r.hasCurve)for(int v=1;v<=127;++v)mapping<<" amp_velcurve_"<<v<<"="<<r.velocityCurve[v];
   mapping<<"\n";
  }
  metadata.imageId=0;metadata.previewId=0;
  if(!image.empty()){uint32_t w,h;if(image.size()>16*1024*1024||!pngDimensions(image,w,h)){error="Image PNG invalide";return false;}metadata.imageId=uint32_t(samples.size()+3);}
  std::vector<uint8_t> manifest;if(!encodeMetadata(metadata,manifest)){error="Metadonnees invalides";return false;}
  const auto text=mapping.str();std::span<const uint8_t> mapBytes(reinterpret_cast<const uint8_t*>(text.data()),text.size());
  // Canonical v1 index and CRC footer; WAV payloads copied in bounded chunks.
  std::vector<Entry> entries{{Kind::manifest,1,0,manifest.size()},{Kind::mapping,2,0,mapBytes.size()}};
  for(size_t i=0;i<samples.size();++i)entries.push_back({Kind::audio,uint32_t(i+3),0,samples[i].size});
  if(metadata.imageId)entries.push_back({Kind::image,metadata.imageId,0,image.size()});
  std::vector<uint8_t> header(16+entries.size()*24);const std::array<uint8_t,8> magic={'O','M','N','I','S','R','C',0};
  std::copy(magic.begin(),magic.end(),header.begin());
  auto put=[&](size_t p,uint64_t v,unsigned n){for(unsigned i=0;i<n;++i)header[p+i]=uint8_t(v>>(8*i));};
  put(8,1,4);put(12,entries.size(),4);uint64_t cursor=header.size();
  for(size_t i=0;i<entries.size();++i){auto& e=entries[i];if(cursor>cap-12||e.size>cap-cursor-12){error="Banque SFZ trop volumineuse";return false;}e.offset=cursor;size_t p=16+i*24;put(p,uint32_t(e.kind),4);put(p+4,e.id,4);put(p+8,e.offset,8);put(p+16,e.size,8);cursor+=e.size;}
  std::vector<Entry> checked;if(!readIndex(header,cursor,checked)||out.tellp()!=std::streampos(0)||mapBytes.size()>16*1024*1024){error="Index OMNISOURCE invalide";return false;}
  uint32_t crc=0xffffffffu;
  auto write=[&](std::span<const uint8_t> b){crc=crc32Update(crc,b);return bool(out.write(reinterpret_cast<const char*>(b.data()),std::streamsize(b.size())));};
  if(!write(header)||!write(manifest)||!write(mapBytes)){error="Ecriture OMNISOURCE impossible";return false;}
  std::array<uint8_t,65536> chunk{};
  for(const auto& sample:samples){std::ifstream in(sample.path,std::ios::binary);uint64_t left=sample.size;
   while(left){auto n=size_t(std::min<uint64_t>(left,chunk.size()));if(!in.read(reinterpret_cast<char*>(chunk.data()),std::streamsize(n))||!write(std::span<const uint8_t>(chunk.data(),n))){error="Lecture WAV ou ecriture interrompue";return false;}left-=n;}
   if(in.peek()!=std::char_traits<char>::eof()){error="WAV modifie pendant import";return false;}}
  if(metadata.imageId&&!write(image)){error="Ecriture image impossible";return false;}
  std::array<uint8_t,12> footer{};std::copy(integrityMagic.begin(),integrityMagic.end(),footer.begin());crc^=0xffffffffu;for(unsigned i=0;i<4;++i)footer[8+i]=uint8_t(crc>>(8*i));
  if(!out.write(reinterpret_cast<const char*>(footer.data()),12).flush()){error="Ecriture OMNISOURCE impossible";return false;}
  error.clear();return true;
 }catch(const std::exception&){error="Fichier SFZ ou sample absent/inaccessible";return false;}
}
}
