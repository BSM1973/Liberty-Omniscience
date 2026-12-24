#include "OmnisourceImport.h"
#include "OmnisourcePolyphony.h"
#include "CosmosEngine.h"
#include <chrono>
#include <iostream>
using namespace cosmos;
using namespace cosmos::omnisource;
int main(){
 std::vector<SfzRegion> regions;std::string error;
 const std::string mapping="<global> amp_veltrack=0\n<group> amp_veltrack=100\n<region> sample=a.wav key=60\n<region> sample=a.wav key=61 amp_veltrack=-100\n<group>\n<region> sample=a.wav key=62\n<region> sample=a.wav key=63 amp_veltrack=50.5\n<region> sample=a.wav key=64 amp_veltrack=100 amp_velcurve_1=0.25 amp_velcurve_64=0.5 amp_velcurve_127=1\n";
 if(!sfzMapping(mapping,regions,error)||regions.size()!=5)return 1;
 const double x=64./127.;
 auto close=[](double a,double b){return std::abs(a-b)<1e-6;};
 if(!close(regions[0].velocityAmplitude(64),x*x)||!close(regions[1].velocityAmplitude(1),1)||regions[1].velocityAmplitude(127)!=0||
 regions[2].velocityAmplitude(1)!=1||regions[2].velocityAmplitude(127)!=1||
 !close(regions[3].velocityAmplitude(64),.495+.505*x*x)||!close(regions[4].velocityAmplitude(64),.5))return 2;
 for(auto invalid:{"101","-100.1","nan","inf","0oops"})if(sfzMapping(std::string("<region> sample=a.wav amp_veltrack=")+invalid,regions,error))return 3;
 if(!sfzMapping("<region> sample=a.wav",regions,error)||regions[0].hasVeltrack()||regions[0].velocityAmplitude(64)!=1)return 4;
 // Real container serialization and reload; only synthetic constant PCM test data.
 namespace fs=std::filesystem;
 const auto base=fs::temp_directory_path()/("omni-veltrack-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 fs::create_directories(base);struct Clean{fs::path p;~Clean(){std::error_code e;fs::remove_all(p,e);}} clean{base};
 auto put=[](std::ostream& out,uint32_t n,int size){for(int i=0;i<size;++i)out.put(char(n>>(8*i)));};
 {std::ofstream out(base/"a.wav",std::ios::binary);constexpr uint32_t bytes=16384;
 out.write("RIFF",4);put(out,36+bytes,4);out.write("WAVEfmt ",8);put(out,16,4);put(out,1,2);put(out,1,2);put(out,48000,4);put(out,96000,4);put(out,2,2);put(out,16,2);out.write("data",4);put(out,bytes,4);for(uint32_t i=0;i<bytes/2;++i)put(out,4096,2);}
 {std::ofstream out(base/"test.sfz");out<<mapping<<"<global>\n<region> sample=a.wav key=65\n";}
 Metadata m;m.name="Velocity QA";m.category="Acoustic";
 {std::ofstream out(base/"test.omnisource",std::ios::binary);if(!importSfz(base/"test.sfz",out,m,{},error)){std::cerr<<error;return 5;}}
 LoadedInstrument bank;if(!loadStreamedInstrument(base/"test.omnisource",bank,128ull*1024*1024)||bank.regions.size()!=6)return 6;
 if(bank.regions[2].ampVeltrack!=0||bank.regions[3].ampVeltrack!=50.5||bank.regions[5].hasVeltrack()||!close(bank.regions[4].velocityAmplitude(64),.5))return 7;
 MultisamplePolyphony<4> poly;if(!poly.bind(bank,48000))return 8;
 auto level=[&](int note,int v){poly.reset();if(!poly.noteOn(1,note,v))return -1.f;float l=0,r=0;poly.next(l,r);return l;};
 const auto q=level(62,127);
 if(q<=0||!close(level(62,1),q)||!close(level(60,64),q*x*x)||!close(level(61,127),0)||
 !close(level(64,64),q*.5)||!close(level(65,64),q*x))return 9;
 // Both synth renderer paths must avoid the second velocity gain for explicit tracking.
 Patch patch;patch.master=1;
 for(auto& l:patch.layer){l.enabled=false;l.gain=0;for(auto& o:l.osc)o.level=0;}
 auto& layer=patch.layer[0];layer.enabled=true;layer.gain=1;layer.attack=.001f;layer.decay=.01f;layer.sustain=1;layer.filter1.model=layer.filter2.model=1;
 layer.osc[0].mode=OscMode::sample;layer.osc[0].level=1;layer.acoustic[0]=&bank;
 auto engine=std::make_unique<Engine>(false);
 for(bool fast:{false,true}){
  patch.experimentalMatrixFast=fast;
  auto render=[&](int note,int v){engine->prepareDry(48000);engine->noteOn(0,note,float(v)/127);std::array<float,256>a{},b{};engine->renderSynth(a.data(),b.data(),int(a.size()),patch);return a.back();};
  const auto full=render(62,127);
  if(full<=0||!close(render(62,1),full)||!close(render(60,64),full*x*x)||!close(render(61,127),0)||!close(render(65,64),full*x))return 10;
 }
 std::cout<<"SFZ amp_veltrack: inheritance, fractional and negative tracking, explicit curve, legacy, roundtrip, polyphony and native fast/reference render PASS\n";
}
