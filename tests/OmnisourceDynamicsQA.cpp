#include "OmnisourceImport.h"
#include <chrono>
#include <iostream>
using namespace cosmos::omnisource;
int main(){
 std::vector<SfzRegion> regions;std::string error;
 const auto near=[](double a,double b,double e=1e-6){return std::abs(a-b)<e;};
 for(auto bad:{"xfin_lovel=-1","xfin_hivel=128","xfin_lovel=90 xfin_hivel=32","xfout_lovel=64 xfout_hivel=63","xf_velcurve=linear","xfin_lovel=foo"})
  if(sfzMapping(std::string("<region> sample=a.wav ")+bad,regions,error))return 1;
 const std::string sfz="<global> amp_veltrack=0 xf_velcurve=gain\n"
 "<group> xfout_lovel=32 xfout_hivel=96\n"
 "<region> sample=soft.wav key=60\n"
 "<group> xfin_lovel=32 xfin_hivel=96\n"
 "<region> sample=loud.wav key=60\n";
 if(!sfzMapping(sfz,regions,error)||regions.size()!=2)return 2;
 const auto& a=regions[0];const auto& b=regions[1];
 if(!a.extended||!b.extended||a.velPower||b.velPower||a.velocityFadeAmplitude(32)!=1||b.velocityFadeAmplitude(32)!=0||a.velocityFadeAmplitude(96)!=0||b.velocityFadeAmplitude(96)!=1)return 3;
 for(int v=1;v<=127;++v)if(!near(a.velocityFadeAmplitude(v)+b.velocityFadeAmplitude(v),1))return 4;
 auto powerA=a,powerB=b;powerA.velPower=powerB.velPower=true;
 for(int v=1;v<=127;++v)if(!near(std::pow(powerA.velocityFadeAmplitude(v),2)+std::pow(powerB.velocityFadeAmplitude(v),2),1))return 5;
 SfzRegion legacy;for(int v=1;v<=127;++v)if(legacy.velocityFadeAmplitude(v)!=1)return 6;
 namespace fs=std::filesystem;
 const auto base=fs::temp_directory_path()/("omni-dynamics-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 fs::create_directories(base);struct Clean{fs::path p;~Clean(){std::error_code e;fs::remove_all(p,e);}} clean{base};
 auto put=[](std::ostream& out,uint32_t n,int size){for(int i=0;i<size;++i)out.put(char(n>>(8*i)));};
 for(auto pair:{std::pair{"soft.wav",1024},std::pair{"loud.wav",8192},std::pair{"silent.wav",0}}){
  std::ofstream out(base/pair.first,std::ios::binary);constexpr uint32_t bytes=192000;
  out.write("RIFF",4);put(out,36+bytes,4);out.write("WAVEfmt ",8);put(out,16,4);put(out,1,2);put(out,1,2);put(out,48000,4);put(out,96000,4);put(out,2,2);put(out,16,2);out.write("data",4);put(out,bytes,4);for(uint32_t i=0;i<bytes/2;++i)put(out,pair.second,2);
 }
 {std::ofstream out(base/"test.sfz");out<<sfz;}
 Metadata m;m.name="Dynamics QA";m.category="Acoustic";
 {std::ofstream out(base/"test.omnisource",std::ios::binary);if(!importSfz(base/"test.sfz",out,m,{},error)){std::cerr<<error;return 7;}}
 LoadedInstrument resident,streamed;{std::ifstream in(base/"test.omnisource",std::ios::binary);if(!loadInstrument(in,resident)||!prepareMidiLookup(resident))return 8;}
 if(!loadStreamedInstrument(base/"test.omnisource",streamed,128ull*1024*1024))return 9;
 for(auto* bank:{&resident,&streamed}){
  if(!bank->layered||bank->regions[0].velFade!=a.velFade||bank->regions[1].velFade!=b.velFade)return 10;
  for(int v:{1,32,64,96,127}){
   AcousticPlayback playback;playback.select(*bank,60,v,48000);
   float l=0,r=0;playback.next(l,r);
   if(!near(l,.03125*a.velocityFadeAmplitude(v)+.25*b.velocityFadeAmplitude(v))||l!=r)return 11;
  }
  const auto measure=measureAcousticGain(*bank);
  if(!measure.available||measure.frames!=4096||!near(measure.rmsDb,20*std::log10(.03125),1e-5)||!near(measure.trimDb,6.1,1e-5))return 12;
 }
 resident.regions[0].volume=24;
 const auto hot=measureAcousticGain(resident);
 if(!hot.available||!near(hot.trimDb,-17.9,1e-5))return 13;
 resident.regions[0].volume=-144;
 if(measureAcousticGain(resident).available)return 14;
 std::cout<<"Acoustic dynamics: gain/power velocity crossfade, legacy unity, inherited mapping, resident/streamed render and bounded PCM trim PASS\n";
}
