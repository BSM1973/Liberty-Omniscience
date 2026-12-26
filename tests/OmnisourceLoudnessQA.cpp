#include "OmnisourceImport.h"
#include <iostream>
#include <chrono>
using namespace cosmos::omnisource;
int main(){
 LoadedInstrument b;
 auto add=[&](float amplitude,float volume=0){
  DecodedWave w;w.channels=1;w.rate=48000;w.pcm.assign(4096,amplitude);
  SfzRegion r;r.volume=volume;
  b.regionSamples.push_back(b.samples.size());b.samples.push_back(std::move(w));b.regions.push_back(r);
 };
 // A single quiet articulation must not drive the gain of the entire bank.
 add(.001f);add(.03125f);add(.03125f);add(.25f);add(.03125f);
 const auto near=[](float a,float c){return std::abs(a-c)<.0001f;};
 const auto p=measureAcousticLoudness(b);
 if(!p.available||p.eligible!=5||p.attempted!=5||p.measured!=5||
    !near(p.medianDb,20*std::log10(.03125f))||!near(p.peakDb,20*std::log10(.25f))||!near(p.trimDb,6.f))return 1;
 if(!near(p.minDb,-60)||!near(p.maxDb,20*std::log10(.25f))||b.samples[0].pcm[0]!=.001f)return 2;
 b.regions[3].volume=12;
 const auto hot=measureAcousticLoudness(b);
 if(!hot.available||!near(hot.trimDb,-6.f))return 3;
 // Optional explicitly selected articulations; unconditioned regions remain eligible.
 for(size_t i=0;i<b.regions.size();++i)b.regions[i].switchLast=i==3?12:13;
 if(measureAcousticLoudness(b,12).measured!=1||measureAcousticLoudness(b,13).measured!=4||measureAcousticLoudness(b,14).available)return 4;
 for(auto& s:b.samples)std::fill(s.pcm.begin(),s.pcm.end(),0.f);
 if(measureAcousticLoudness(b).available)return 5;
 b={};for(int i=0;i<100;++i)add(.015625f);
 auto large=measureAcousticLoudness(b);
 if(!large.available||large.attempted!=32||large.measured!=32||large.eligible!=100||!near(large.trimDb,12.1f))return 6;
 b.regions[99].volume=24;
 if(measureAcousticLoudness(b).peakDb< -12.2f)return 7; // last zone included
 b={};add(.0002f);if(!near(measureAcousticLoudness(b).trimDb,18.f))return 8;
 b.regions[0].trigger=Trigger::release;if(measureAcousticLoudness(b).available)return 9;
 // The same mapped PCM in a resident and a disk-streamed bank must
 // produce the exact same profile, without requesting unpinned pages.
 namespace fs=std::filesystem;
 const auto dir=fs::temp_directory_path()/("omni-loudness-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 fs::create_directories(dir);struct Clean{fs::path p;~Clean(){std::error_code e;fs::remove_all(p,e);}} clean{dir};
 auto put=[](std::ostream& out,uint32_t n,int size){for(int i=0;i<size;++i)out.put(char(n>>(8*i)));};
 for(auto pair:{std::pair{"soft.wav",1024},std::pair{"loud.wav",8192}}){
  std::ofstream out(dir/pair.first,std::ios::binary);constexpr uint32_t bytes=192000;
  out.write("RIFF",4);put(out,36+bytes,4);out.write("WAVEfmt ",8);put(out,16,4);put(out,1,2);put(out,1,2);put(out,48000,4);put(out,96000,4);put(out,2,2);put(out,16,2);out.write("data",4);put(out,bytes,4);for(uint32_t i=0;i<bytes/2;++i)put(out,pair.second,2);
 }
 {std::ofstream sfz(dir/"test.sfz");sfz<<"<region> sample=soft.wav key=60 offset=33\n<region> sample=loud.wav key=61 volume=-3\n";}
 Metadata meta;meta.name="Loudness QA";meta.category="Acoustic";std::string error;
 const auto path=dir/"bank.omnisource";
 {std::ofstream out(path,std::ios::binary);if(!importSfz(dir/"test.sfz",out,meta,{},error))return 10;}
 LoadedInstrument resident,streamed;{std::ifstream in(path,std::ios::binary);if(!loadInstrument(in,resident))return 11;}
 if(!loadStreamedInstrument(path,streamed,128ull*1024*1024))return 12;
 const auto r=measureAcousticLoudness(resident),t=measureAcousticLoudness(streamed);
 if(!r.available||!t.available||r.measured!=2||t.measured!=2||r.medianDb!=t.medianDb||r.peakDb!=t.peakDb||r.trimDb!=t.trimDb)return 13;
 std::cout<<"Omnisource intelligent loudness: shared median, measured peak, authored gain, articulation selection, bounded 32 zones, silence and cap PASS\n";
}
