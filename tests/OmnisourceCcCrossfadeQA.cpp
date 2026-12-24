#include "OmnisourceImport.h"
#include "CosmosEngine.h"
#include <chrono>
#include <iostream>
using namespace cosmos;
using namespace cosmos::omnisource;
int main(int argc,char** argv){
 std::vector<SfzRegion> regions;std::string error;SfzControl control;
 if(argc==2){std::ifstream in(argv[1]);std::ostringstream s;s<<in.rdbuf();if(!in||!sfzMapping(s.str(),regions,error,&control)){std::cerr<<error;return 90;}std::cout<<regions.size()<<" regions; CC1 default "<<control.cc1Default<<"\n";return 0;}
 const std::string sfz="<control> set_cc1=72 label_cc1=Nuance\n<global> amp_veltrack=0 xf_cccurve=gain\n<group> xfout_locc1=0 xfout_hicc1=127\n<region> sample=a.wav key=60\n<group> xfin_locc1=0 xfin_hicc1=127\n<region> sample=b.wav key=60\n<region> sample=b.wav key=61 xf_cccurve=power ampeg_attack=.03 ampeg_vel2attack=-.022\n";
 auto near=[](double a,double b,double e=1e-6){return std::abs(a-b)<e;};
 if(!sfzMapping(sfz,regions,error,&control)||regions.size()!=3||control.cc1Default!=72||control.cc1Label!="Nuance"||regions[0].ccPower||!regions[2].ccPower||!near(regions[2].velAttack,-.022))return 1;
 for(auto bad:{"<control> set_cc1=128 <region> sample=a.wav","<control> set_cc2=1 <region> sample=a.wav","<region> sample=a.wav xfin_locc1=99 xfin_hicc1=22","<region> sample=a.wav xf_cccurve=no","<region> sample=a.wav ampeg_vel2attack=nan","<region> sample=a.wav xfin_locc1=-1"})if(sfzMapping(bad,regions,error,&control))return 2;
 if(!sfzMapping("<region> sample=a.wav",regions,error,&control)||regions[0].hasCcFade()||control.cc1Default!=-1)return 3;
 namespace fs=std::filesystem;
 const auto base=fs::temp_directory_path()/("omni-cc1-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 fs::create_directories(base);struct Clean{fs::path p;~Clean(){std::error_code e;fs::remove_all(p,e);}} clean{base};
 auto put=[](std::ostream& out,uint32_t n,int size){for(int i=0;i<size;++i)out.put(char(n>>(8*i)));};
 for(auto pair:{std::pair{"a.wav",4096},std::pair{"b.wav",12288}}){std::ofstream out(base/pair.first,std::ios::binary);constexpr uint32_t bytes=65536;
 out.write("RIFF",4);put(out,36+bytes,4);out.write("WAVEfmt ",8);put(out,16,4);put(out,1,2);put(out,1,2);put(out,48000,4);put(out,96000,4);put(out,2,2);put(out,16,2);out.write("data",4);put(out,bytes,4);for(uint32_t i=0;i<bytes/2;++i)put(out,pair.second,2);}
 {std::ofstream out(base/"test.sfz");out<<sfz;}
 Metadata m;m.name="CC QA";m.category="Acoustic";
 {std::ofstream out(base/"test.omnisource",std::ios::binary);if(!importSfz(base/"test.sfz",out,m,{},error)){std::cerr<<error;return 4;}}
 LoadedInstrument bank;if(!loadStreamedInstrument(base/"test.omnisource",bank,128ull*1024*1024)||!bank.ccDynamic||!bank.layered||bank.controls.cc1Default!=72||bank.controls.cc1Label!="Nuance")return 5;
 {std::ifstream in(base/"test.omnisource",std::ios::binary);LoadedInstrument resident;if(!loadInstrument(in,resident)||resident.controls.cc1Default!=72||resident.regions[1].ccFade!=bank.regions[1].ccFade)return 6;}
 AcousticPlayback playback;playback.select(bank,60,127,48000);float l=0,r=0;
 playback.next(l,r);const float target=.125f+.25f*72/127;if(!near(l,target)||!near(r,l)||playback.attacks!=1)return 7;
 const auto pos=playback.current.position;playback.next(l,r,1,0,0);if(!near(l,target,.002)||!(l<target))return 8;
 for(unsigned i=0;i<300;++i)playback.next(l,r,1,0,0);if(!near(l,.125)||playback.current.position<=pos||playback.extraAttack[0].position!=playback.current.position)return 9;
 for(unsigned i=0;i<300;++i)playback.next(l,r,1,0,127);if(!near(l,.375)||playback.extraAttack[0].position!=playback.current.position)return 10;
 playback.reset();playback.select(bank,60,127,48000);playback.next(l,r,1,0,0);if(!near(l,.125))return 11;
 MultisampleVoice attack;PerformanceContext ctx;if(!startRegionVoice(bank,2,61,127,48000,attack,ctx)||!near(attack.attack,.008)||!near(ccFadeAmplitude(bank.regions[2].ccFade,true,63.5f),std::sqrt(.5)))return 12;
 if(!startRegionVoice(bank,2,61,1,48000,attack,ctx)||!near(attack.attack,.03-.022/127))return 13;
 Patch patch;patch.master=1;for(auto& x:patch.layer){x.enabled=false;x.gain=0;for(auto& o:x.osc)o.level=0;}
 auto& layer=patch.layer[0];layer.enabled=true;layer.gain=1;layer.attack=.001f;layer.decay=.01f;layer.sustain=1;layer.filter1.model=layer.filter2.model=1;
 layer.osc[0].mode=OscMode::sample;layer.osc[0].level=1;layer.acoustic[0]=&bank;
 auto engine=std::make_unique<Engine>(false);
 for(bool fast:{false,true}){
  patch.experimentalMatrixFast=fast;
  auto render=[&](){std::array<float,512>a{},b{};engine->renderSynth(a.data(),b.data(),int(a.size()),patch);return a.back();};
  engine->prepareDry(48000);engine->controller(0,1,0);engine->noteOn(0,60,1.f);const auto low=render();
  engine->controller(1,1,127);const auto isolated=render();engine->controller(0,1,127);const auto high=render();
  engine->prepareDry(48000);engine->noteOn(0,60,1.f);const auto initial=render();
  if(low<=0||!near(low,isolated,1e-4)||!near(high,low*3,1e-4)||!near(initial,low*(1+2*72./127),1e-4)){std::cerr<<fast<<" "<<low<<" "<<isolated<<" "<<high<<" "<<initial<<"\n";return 14;}
 }
 std::cout<<"SFZ CC1 default, inheritance, gain/power, held-note smoothing, velocity attack, import/reload, channel isolation, fast/reference PASS\n";
}
