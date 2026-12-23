#include <chrono>
#include "OmnisourceImport.h"
#include <iostream>
#include <set>
using namespace cosmos::omnisource;
int main(int argc,char** argv){
 namespace fs=std::filesystem;
 const bool stereoBudget=argc==2&&std::string_view(argv[1])=="--stereo-budget";
 // A topology fixture derived from Cello Solo 1: 24 overlapping attack/release
 // groups, 540 distinct resources, 1080 regions. No commercial PCM is included.
 std::ostringstream text;
 text<<"<global> global_label=Cello QA bend_up=200 bend_down=-200 loop_mode=no_loop\n";
 for(int group=0;group<24;++group)for(int tail=0;tail<2;++tail){
  text<<"<group> group_label="<<group<<(tail?" REL":"")<<" volume=-0.43 amp_velcurve_1=0 amp_velcurve_64=0.128 amp_velcurve_127=1 ampeg_attack=0.01 ampeg_decay=0.02 ampeg_sustain=70 ampeg_release=0.03 ampeg_attack_shape=3.1640625 ";
  if(tail)text<<" trigger=release";
  text<<"\n";
  int count=group%8==7?40:20,base=(group/8)*180+(group%8)*20;
  for(int n=0;n<count;++n)text<<"<region> sample="<<base+n<<".wav lokey="<<(36+(n%40))<<" hikey="<<(36+(n%40))<<" pitch_keycenter="<<(36+(n%40))<<" offset="<<(stereoBudget?(tail?228375:6090):(tail?100:10))<<" end="<<(stereoBudget?270000:300)<<" tune=-8\n";
 }
 std::string source=text.str(),err;
 if(argc==2&&!stereoBudget){std::ifstream f(argv[1]);source.assign(std::istreambuf_iterator<char>(f),{});}
 std::vector<SfzRegion> regions;if(!sfzMapping(source,regions,err)||regions.size()!=1080){std::cerr<<err;return 1;}
 std::set<std::string> files;for(auto&r:regions)files.insert(r.sample);
 if(files.size()!=540||!regions[0].hasCurve||!regions[0].hasEnvelope)return 2;
 if(argc==2&&!stereoBudget)std::cout<<"Original mapping: 1080 regions / 540 WAV references passed\n";
 auto folder=fs::temp_directory_path()/("omni-sfz-recovery-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 fs::create_directories(folder);struct Cleanup{fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{folder};
 // Sparse PCM fixtures exceed the historical 256 MiB import limit. WAV headers
 // are real, and the large data bodies are zero-filled, not cello recordings.
 auto put=[](std::ostream& out,uint32_t n,int size){for(int i=0;i<size;++i)out.put(char(n>>(8*i)));};
 std::map<std::string,uint64_t> lengths;for(auto&r:regions)lengths[r.sample]=std::max<uint64_t>(lengths[r.sample],r.end==unspecifiedFrame?270000:r.end+1);
 for(auto& file:files){
  auto path=folder/file;fs::create_directories(path.parent_path());uint32_t samples=uint32_t(std::max<uint64_t>(270000,lengths[file])),bytes=samples*(stereoBudget?6:2);
  std::ofstream out(path,std::ios::binary);out.write("RIFF",4);put(out,36+bytes,4);out.write("WAVEfmt ",8);put(out,16,4);put(out,1,2);put(out,stereoBudget?2:1,2);put(out,stereoBudget?44100:48000,4);put(out,stereoBudget?264600:96000,4);put(out,stereoBudget?6:2,2);put(out,stereoBudget?24:16,2);out.write("data",4);put(out,bytes,4);
  if(!stereoBudget)for(int i=0;i<512;++i)put(out,4096,2);out.seekp(44+bytes-1);out.put(0);
 }
 {std::ofstream f(folder/"Cello.sfz");f<<source;}
 const auto bankPath=folder/"Cello.omnisource";Metadata metadata;metadata.name="Cello QA";metadata.category="Acoustic";
 {std::ofstream out(bankPath,std::ios::binary);if(!importSfz(folder/"Cello.sfz",out,metadata,{},err)){std::cerr<<err;return 3;}}
 const size_t budget=(stereoBudget?55ull:128ull)*1024*1024;
 LoadedInstrument bank;if(fs::file_size(bankPath)<=256ull*1024*1024||!loadStreamedInstrument(bankPath,bank,budget)||bank.regions.size()!=1080||bank.samples.size()!=540||!bank.layered)return 4;
 if(stereoBudget){if(instrumentMemory(bank)>budget||bank.samples[0].channels!=2)return 10;std::cout<<"Stereo 24-bit / 540 WAV / 1080 regions: full bank resident memory "<<instrumentMemory(bank)<<" <= "<<budget<<" bytes\n";return 0;}
 if(argc==2&&!stereoBudget){std::cout<<"Original SFZ mapping sealed and loaded with synthetic WAV fixtures (not original audio)\n";return 0;}
 if(bank.regions[0].groupLabel!="0"||std::abs(bank.regions[0].velocityCurve[64]-.128f)>1e-6||bank.regions[0].tune!=-8)return 5;
 AcousticPlayback v;v.select(bank,36,64,48000);if(v.attacks!=23)return 6;
 float l=0,r=0;for(int j=0;j<90;++j)v.next(l,r);if(!(l>0&&std::isfinite(l)&&l==r))return 7;
 v.release();if(v.releases!=23)return 8;
 if(sfzMapping("<region> sample=a.wav unknown_test=1",regions,err)||err.find("unknown_test")==std::string::npos)return 9;
 std::cout<<"Cello topology: 1080 regions, 540 unique WAVs, >256 MiB streamed sealed import, 24 attack/release layers, envelope and velocity passed\n";
}
