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
  constexpr uint64_t cap=256ull*1024*1024;
  auto read=[&](const fs::path& path,uint64_t limit,std::vector<uint8_t>& data){
   auto n=fs::file_size(path);if(!n||n>limit)return false;
   data.resize(size_t(n));std::ifstream in(path,std::ios::binary);
   return bool(in.read(reinterpret_cast<char*>(data.data()),std::streamsize(n)))&&in.peek()==std::char_traits<char>::eof();
  };
  std::vector<uint8_t> sfz; if(!read(source,16*1024*1024,sfz)){error="SFZ absent ou trop volumineux";return false;}
  std::string_view input(reinterpret_cast<const char*>(sfz.data()),sfz.size());
  if(input.starts_with("\xef\xbb\xbf"))input.remove_prefix(3);
  std::vector<SfzRegion> regions;if(!sfzMapping(input,regions,error)||regions.size()>4096){if(error.empty())error="Maximum 4096 zones";return false;}
  auto root=fs::canonical(source.parent_path());std::map<fs::path,uint32_t> ids;
  std::vector<std::vector<uint8_t>> samples;
  uint64_t total=0;std::ostringstream mapping; mapping.imbue(std::locale::classic());mapping<<std::setprecision(17);
  for(auto& r:regions){
   auto path=fs::canonical(root/fs::u8path(r.sample));
   auto rel=path.lexically_relative(root);
   if(rel.empty()||rel.is_absolute()||*rel.begin()==".."||!fs::is_regular_file(path)){error="Sample hors du dossier de la banque";return false;}
   auto it=ids.find(path);uint32_t id;
   if(it==ids.end()){
    std::vector<uint8_t> wav;if(!read(path,cap-total,wav)){error="Import SFZ limite a 256 Mio";return false;}
    // Validate WAV layout before publishing, without decoding the entire bank into PCM.
    std::string raw(reinterpret_cast<const char*>(wav.data()),wav.size());std::istringstream inputWave(raw,std::ios::binary);WaveLayout layout;
    if(!indexWave(inputWave,Entry{Kind::audio,0,0,uint64_t(wav.size())},layout)){error="Sample WAV non pris en charge";return false;}
    total+=wav.size();id=uint32_t(samples.size()+3);ids.emplace(path,id);samples.push_back(std::move(wav));
   }else id=it->second;
   mapping<<"<region> sample="<<id<<".wav lokey="<<r.low<<" hikey="<<r.high<<" pitch_keycenter="<<r.root<<" lovel="<<r.lowVel<<" hivel="<<r.highVel<<" offset="<<r.offset;
   if(r.end!=unspecifiedFrame)mapping<<" end="<<r.end;
   if(r.loop!=LoopMode::noLoop)mapping<<" loop_mode="<<(r.loop==LoopMode::sustain?"loop_sustain":"loop_continuous")<<" loop_start="<<r.loopStart<<" loop_end="<<r.loopEnd<<" loop_crossfade="<<r.crossfadeSeconds;
   if(r.trigger!=Trigger::attack)mapping<<" trigger="<<(r.trigger==Trigger::release?"release":r.trigger==Trigger::first?"first":"legato");
   if(r.switchLow>=0)mapping<<" sw_lokey="<<r.switchLow<<" sw_hikey="<<r.switchHigh;
   if(r.switchLast>=0)mapping<<" sw_last="<<r.switchLast;
   if(r.switchDefault>=0)mapping<<" sw_default="<<r.switchDefault;
   mapping<<" seq_length="<<r.seqLength<<" seq_position="<<r.seqPosition<<" pitch_random="<<r.pitchRandom<<" amp_random="<<r.ampRandom<<"\n";
  }
  metadata.imageId=0;metadata.previewId=0;
  if(!image.empty()){uint32_t w,h;if(image.size()>16*1024*1024||!pngDimensions(image,w,h)){error="Image PNG invalide";return false;}metadata.imageId=uint32_t(samples.size()+3);}
  std::vector<uint8_t> manifest;if(!encodeMetadata(metadata,manifest)){error="Metadonnees invalides";return false;}
  const auto text=mapping.str();std::span<const uint8_t> mapBytes(reinterpret_cast<const uint8_t*>(text.data()),text.size());
  std::vector<Payload> payloads{{Kind::manifest,1,manifest},{Kind::mapping,2,mapBytes}};
  for(size_t i=0;i<samples.size();++i)payloads.push_back({Kind::audio,uint32_t(i+3),samples[i]});
  if(metadata.imageId)payloads.push_back({Kind::image,metadata.imageId,image});
  if(!writeVerified(out,payloads)){error="Ecriture OMNISOURCE impossible";return false;}
  error.clear();return true;
 }catch(const std::exception&){error="Fichier SFZ ou sample absent/inaccessible";return false;}
}
}
