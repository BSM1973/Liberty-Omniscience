#include "OmnisourceImport.h"
#include "CosmosEngine.h"
#include <chrono>
#include <iostream>
using namespace cosmos;
using namespace cosmos::omnisource;
int main(){
 std::vector<SfzRegion> regions;std::string error;
 for(auto bad:{"sw_previous=128","sw_previous=-1","sw_previous=bad","rt_decay=-1","rt_decay=201","rt_decay=nan"})
  if(sfzMapping(std::string("<region> sample=a.wav ")+bad,regions,error))return 1;
 const std::string sfz="<global> sw_lokey=24 sw_hikey=25 sw_default=24\n"
 "<region> sample=zero.wav key=60\n"
 "<region> sample=plain.wav key=64 trigger=first\n"
 "<group> trigger=legato sw_previous=C4 sw_last=24\n"
 "<region> sample=transition.wav key=64\n"
 "<group> trigger=legato sw_previous=60 sw_last=25\n"
 "<region> sample=plain.wav key=64\n"
 "<group> trigger=release rt_decay=6\n"
 "<region> sample=tail.wav key=64\n";
 if(!sfzMapping(sfz,regions,error)||regions.size()!=5||regions[2].previousNote!=60||regions[4].rtDecay!=6||regions[0].previousNote!=-1||regions[0].rtDecay!=0)return 2;
 namespace fs=std::filesystem;
 const auto base=fs::temp_directory_path()/("omni-articulation-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 fs::create_directories(base);struct Clean{fs::path p;~Clean(){std::error_code e;fs::remove_all(p,e);}} clean{base};
 auto put=[](std::ostream& out,uint32_t n,int size){for(int i=0;i<size;++i)out.put(char(n>>(8*i)));};
 for(auto pair:{std::pair{"zero.wav",0},std::pair{"plain.wav",4096},std::pair{"transition.wav",12288},std::pair{"tail.wav",8192}}){
  std::ofstream out(base/pair.first,std::ios::binary);constexpr uint32_t bytes=192000;
  out.write("RIFF",4);put(out,36+bytes,4);out.write("WAVEfmt ",8);put(out,16,4);put(out,1,2);put(out,1,2);put(out,48000,4);put(out,96000,4);put(out,2,2);put(out,16,2);out.write("data",4);put(out,bytes,4);for(uint32_t i=0;i<bytes/2;++i)put(out,pair.second,2);
 }
 {std::ofstream out(base/"test.sfz");out<<sfz;}
 Metadata m;m.name="Articulation QA";m.category="Acoustic";
 {std::ofstream out(base/"test.omnisource",std::ios::binary);if(!importSfz(base/"test.sfz",out,m,{},error)){std::cerr<<error;return 3;}}
 LoadedInstrument resident,streamed;{std::ifstream in(base/"test.omnisource",std::ios::binary);if(!loadInstrument(in,resident)||!prepareMidiLookup(resident))return 4;}
 if(!loadStreamedInstrument(base/"test.omnisource",streamed,128ull*1024*1024))return 5;
 auto near=[](double a,double b,double e=1e-6){return std::abs(a-b)<e;};
 for(auto* bank:{&resident,&streamed}){
  if(bank->regions[2].previousNote!=60||bank->regions[4].rtDecay!=6||!bank->advanced)return 6;
  PerformanceContext ctx{24,0,true,0,60};if(performanceRegion(*bank,64,127,Trigger::attack,ctx)!=2)return 7;
  ctx.switchKey=25;if(performanceRegion(*bank,64,127,Trigger::attack,ctx)!=3)return 8;
  ctx.previousNote=61;if(performanceRegion(*bank,64,127,Trigger::attack,ctx)!=-1)return 9;
  ctx.legato=false;if(performanceRegion(*bank,64,127,Trigger::attack,ctx)!=1)return 10;
  // Actual samples, both resident and streamed. Release attenuation is tied
  // to rendered note duration and captured only once at release.
  ctx={24,0,true,0,60};AcousticPlayback a;a.select(*bank,64,127,48000,false,&ctx);
  float l=0,r=0;a.next(l,r);if(!near(l,.375)||l!=r)return 11;
  for(int n=1;n<48000;++n)a.next(l,r);
  a.release();if(!a.releaseSample.active||!near(a.releaseSample.gain,std::pow(10.,-6./20.)))return 12;
  a.release();if(!near(a.releaseSample.gain,std::pow(10.,-6./20.)))return 13;
  a.reset();a.select(*bank,64,127,48000,false,&ctx);a.release();if(a.releaseSample.gain!=1)return 14;
 }
 // Exercise layered matching as well as the single-region priority path.
 resident.regions[2].extended=true;
 if(!prepareMidiLookup(resident)||!resident.layered)return 15;
 PerformanceContext ctx{24,0,true,0,60};AcousticPlayback a;a.select(resident,64,127,48000,false,&ctx);
 float left=0,right=0;a.next(left,right);if(!near(left,.375)||a.attacks!=0)return 16;
 ctx.previousNote=61;a.reset();a.select(resident,64,127,48000,false,&ctx);a.next(left,right);if(left!=0)return 17;
 Patch p;p.master=1;for(auto& x:p.layer){x.enabled=false;x.gain=0;for(auto& o:x.osc)o.level=0;}
 auto& layer=p.layer[0];layer.enabled=true;layer.gain=1;layer.attack=.001f;layer.decay=.01f;layer.sustain=1;layer.filter1.model=layer.filter2.model=1;
 layer.osc[0].mode=OscMode::sample;layer.osc[0].level=1;layer.acoustic[0]=&resident;
 auto e=std::make_unique<Engine>(false);
 for(bool fast:{false,true}){
  p.experimentalMatrixFast=fast;
  auto init=[&](){e->prepareDry(48000);e->bindPerformancePatch(p);};
  auto render=[&](){std::array<float,512> l{},r{};e->renderSynth(l.data(),r.data(),512,p);return l.back();};
  init();e->noteOn(0,64,1);const float plain=render();if(!(plain>0))return 18;
  init();e->noteOn(0,60,1);render();e->noteOn(0,64,1);if(!near(render(),3*plain,1e-4))return 19;
  init();e->noteOn(0,60,1);render();e->noteOn(1,64,1);if(!near(render(),plain,1e-4))return 20;
  init();e->noteOn(0,60,1);render();e->noteOn(0,25,1);e->noteOn(0,64,1);if(!near(render(),plain,1e-4))return 21;
  // Manual key 25 without MIDI, then key 24 despite a conflicting MIDI event.
  layer.manualSwitch[0]=26;
  init();e->noteOn(0,60,1);render();e->noteOn(0,64,1);if(!near(render(),plain,1e-4))return 31;
  layer.manualSwitch[0]=25;
  init();e->noteOn(0,60,1);render();e->noteOn(0,25,1);e->noteOn(0,64,1);if(!near(render(),3*plain,1e-4))return 32;
  layer.manualSwitch[0]=0;
  init();e->noteOn(0,60,1);render();e->startBrowserPreview(61);e->stopBrowserPreview();e->noteOn(0,64,1);if(!near(render(),3*plain,1e-4))return 22;
  init();e->noteOn(0,60,1);render();e->allOff(0,true);e->noteOn(0,64,1);if(!near(render(),plain,1e-4))return 23;
 }
 std::cout<<"Acoustic articulation: sampled transition matching, MIDI channel and switch isolation, release decay, layered/resident/streamed import and fast/reference PASS\n";
}
