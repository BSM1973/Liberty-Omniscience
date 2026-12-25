#include "CosmosEngine.h"
#include <iostream>
using namespace cosmos;
using namespace cosmos::omnisource;
int main(){
 LoadedInstrument bank;bank.regions={{"qa.wav",0,127,60,1,127}};bank.regionSamples={0};
 DecodedWave w;w.rate=48000;w.channels=1;w.pcm.assign(131072,.125f);bank.samples.push_back(std::move(w));
 if(!prepareMidiLookup(bank))return 1;
 Patch p;p.master=1;for(auto& l:p.layer){l.enabled=false;l.gain=0;for(auto& o:l.osc)o.level=0;}
 auto& l=p.layer[0];l.enabled=true;l.gain=1;l.attack=.001f;l.decay=.01f;l.sustain=1;l.filter1.model=l.filter2.model=1;
 auto& o=l.osc[0];o.mode=OscMode::sample;o.level=1;l.acoustic[0]=&bank;
 Engine e(false),f(false);
 auto render=[](Engine& engine,const Patch& patch,int n){std::vector<float> a(n),b(n);engine.renderSynth(a.data(),b.data(),n,patch);return a;};
 auto near=[](float a,float b,float eps=1e-5f){return std::abs(a-b)<eps;};
 for(bool fast:{false,true}){
  p.experimentalMatrixFast=fast;o.acousticExpression=0;e.prepareDry(48000);e.noteOn(0,60,1);const auto normal=render(e,p,2048);
  e.reset();e.controller(0,11,0);e.controller(0,1,127);e.noteOn(0,60,1);if(render(e,p,2048)!=normal)return 2;
  o.acousticExpression=1;e.reset();e.noteOn(0,60,1);if(render(e,p,2048)!=normal)return 3; // no CC11 yet
  e.controller(1,11,0);if(!near(render(e,p,512).back(),normal.back()))return 4;
  e.controller(0,11,0);auto fade=render(e,p,4096);if(fade.front()<normal.back()*.99f||fade.back()>normal.back()*.00001f)return 5;
  e.controller(0,11,127);auto restore=render(e,p,4096);if(restore.front()>normal.back()*.01f||!near(restore.back(),normal.back()))return 6;
  e.reset();e.controller(0,11,0);e.noteOn(0,60,1);if(render(e,p,512).back()!=0)return 7;
  e.reset();e.controller(0,11,0);e.startBrowserPreview(60);if(render(e,p,512).back()<=0)return 8;
 }
 // Synthetic nonconstant PCM: fast and reference must remain equal with all
 // expressive controls enabled, and actual rendered vibrato must differ.
 for(size_t i=0;i<bank.samples[0].pcm.size();++i)bank.samples[0].pcm[i]=float(.1*std::sin(double(i)*.07));
 o.acousticExpression=.5f;o.acousticVibrato=40;o.acousticGlide=80;
 p.experimentalMatrixFast=true;auto reference=p;reference.experimentalMatrixFast=false;
 e.prepareDry(48000);f.prepareDry(48000);
 for(Engine* engine:{&e,&f}){engine->controller(0,1,127);engine->controller(0,11,90);engine->noteOn(0,60,1);}
 if(render(e,p,1024)!=render(f,reference,1024))return 9;
 e.noteOn(0,64,1);f.noteOn(0,64,1);
 if(render(e,p,1024)!=render(f,reference,1024))return 10;
 e.reset();f.reset();e.controller(0,1,127);e.noteOn(0,60,1);f.noteOn(0,60,1);
 if(render(e,p,4096)==render(f,p,4096))return 11;
 // Exact pitch endpoints at all supported sample rates, no modulation when neutral.
 for(double rate:{44100.,48000.,96000.,192000.}){
  AcousticExpressionState state;OscParams q;q.acousticGlide=100;
  const auto smooth=float(1-std::exp(-1/(.12*rate)));
  if(std::abs(state.pitch(1,q,0,-12,rate,smooth)-.5)>1e-9)return 12;
  for(int n=0;n<int(rate*.101);++n)state.pitch(1,q,0,-12,rate,smooth);
  if(state.pitch(1,q,0,-12,rate,smooth)!=1)return 13;
  AcousticExpressionState neutral;if(neutral.pitch(1.234,q,0,0,rate,smooth)!=1.234)return 14;
 }
 std::cout<<"Acoustic expression: neutral exact, CC11 initial unity and explicit zero, channel isolation, preview, recovery, CC1 vibrato, linked-note pitch, fast/reference PASS\n";
}
