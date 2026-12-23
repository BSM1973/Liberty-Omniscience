#include "OmnisourceLibrary.h"
#include "OmnisourceImport.h"
#include <chrono>
#include <iostream>
using namespace cosmos::omnisource;
namespace lib=cosmos::omnisource::library;
namespace fs=std::filesystem;
int main(int argc,char** argv){
 const auto temp=fs::temp_directory_path()/("omnisource-library-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{temp};
 fs::create_directories(temp/"system"/"Acoustic");fs::create_directories(temp/"source");
 auto initial=temp/"system";auto relative=fs::u8path("Acoustic/Violoncelle é.omnisource");
 auto sfz=temp/"source"/"fixture.sfz";
 if(argc==2)sfz=fs::absolute(fs::u8path(argv[1]));
 else {
  std::ofstream(sfz)<<"<region> sample=note.wav key=60 end=4096";
  std::vector<uint8_t> wav;
  auto tag=[&](const char* s){wav.insert(wav.end(),s,s+4);};
  auto put=[&](uint32_t x,int n){for(int i=0;i<n;++i)wav.push_back(uint8_t(x>>(8*i)));};
  tag("RIFF");put(36+8192,4);tag("WAVE");tag("fmt ");put(16,4);put(1,2);put(1,2);put(48000,4);put(96000,4);put(2,2);put(16,2);tag("data");put(8192,4);
  for(int i=0;i<4096;++i)put(uint16_t(i%32<16?8192:-8192),2);
  std::ofstream out(temp/"source"/"note.wav",std::ios::binary);out.write(reinterpret_cast<const char*>(wav.data()),wav.size());
 }
 std::string error;Metadata meta{"Fixture acoustique","Acoustic","Liberty Music Software",""};
 {std::ofstream out(initial/relative,std::ios::binary);if(!importSfz(sfz,out,meta,{},error)){std::cerr<<error<<'\n';return 1;}}
 std::ofstream(initial/"broken.omnisource")<<"not a bank";
 auto catalogue=lib::scan(initial);
 if(catalogue.size()!=1||catalogue[0].relative!=relative||lib::relativeTo(initial,initial/relative)!=relative)return 2;
 if(lib::resolve(initial,"../violon.omnisource")||lib::resolve(initial,"Acoustic/../broken.omnisource")||lib::resolve(initial,initial/relative))return 3;
 // A project stores relative location and CRC. Move to a different root.
 auto external=temp/"external";fs::rename(initial,external);
 if(lib::resolve(initial,relative))return 4;
 auto loadedPath=lib::resolve(external,relative);if(!loadedPath)return 5;
 auto moved=lib::inspect(external,relative);if(!moved||moved->checksum!=catalogue[0].checksum)return 6;
 // Full validation and streaming load use the existing bounded engine.
 LoadedInstrument loaded;uint32_t crc=0;
 if(!loadStreamedInstrument(*loadedPath,loaded,128u*1024u*1024u,&crc)||crc!=catalogue[0].checksum||instrumentMemory(loaded)>128u*1024u*1024u)return 7;
 if(argc==2&&(loaded.regions.size()!=1080||loaded.samples.size()!=540))return 8;
 if(argc==1&&(loaded.regions.size()!=1||loaded.samples.size()!=1))return 9;
 std::cout<<"Native library catalogue, moved root, CRC, bounded stream: PASS; zones="<<loaded.regions.size()<<" samples="<<loaded.samples.size()<<" bytes="<<instrumentMemory(loaded)<<'\n';
 loaded={};
 // The metadata catalogue is not an authenticity verifier. A modified payload
 // with unchanged footer must be rejected when the instrument is opened.
 {std::fstream out(*loadedPath,std::ios::in|std::ios::out|std::ios::binary);out.seekg(-13,std::ios::end);char c=0;out.get(c);out.seekp(-13,std::ios::end);out.put(c^1);}
 if(loadStreamedInstrument(*loadedPath,loaded,128u*1024u*1024u))return 10;
 return 0;
}
