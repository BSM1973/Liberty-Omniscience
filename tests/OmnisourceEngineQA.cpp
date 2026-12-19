#include "CosmosEngine.h"
#include <iostream>
using namespace cosmos;
using namespace cosmos::omnisource;
int main(){
 LoadedInstrument bank;
 bank.regions={{"3.wav",48,72,60,1,63},{"4.wav",48,72,60,64,127}};
 bank.regionSamples={0,1};
 DecodedWave mono,stereo;mono.rate=stereo.rate=48000;mono.channels=1;stereo.channels=2;
 mono.pcm.assign(32768,.25f);stereo.pcm.resize(65536);
 for(size_t i=0;i<32768;++i){stereo.pcm[2*i]=.5f;stereo.pcm[2*i+1]=-.5f;}
 bank.samples.push_back(std::move(mono));bank.samples.push_back(std::move(stereo));
 if(!prepareMidiLookup(bank))return 1;
 for(int n=0;n<128;++n)for(int v=1;v<128;++v)if(bank.midiLookup[n*128+v]!=selectRegion(bank.regions,n,v))return 2;
 Patch patch;patch.master=1;
 for(auto& l:patch.layer){l.enabled=false;l.gain=0;l.osc[0].level=0;}
 auto& l=patch.layer[0];l.enabled=true;l.gain=1;l.pan=0;l.attack=.001f;l.decay=.01f;l.sustain=1;l.release=.01f;l.filter1.model=l.filter2.model=1;
 l.osc[0].mode=OscMode::sample;l.osc[0].level=1;l.acoustic[0]=&bank;
 Engine engine(false);
 auto render=[&](int n){std::vector<float> a(n),b(n);engine.renderSynth(a.data(),b.data(),n,patch);return std::pair{a,b};};
 for(double rate:{44100.,48000.,96000.,192000.}){
  engine.prepareDry(rate);engine.noteOn(0,60,32.f/127);
  auto [a,b]=render(512);if(a.back()<=0||a!=b)return 3;
  engine.reset();engine.noteOn(0,60,100.f/127);
  auto [c,d]=render(512);if(c.back()<=a.back()||d.back()>=0)return 4;
  for(size_t j=0;j<c.size();++j)if(!std::isfinite(c[j])||!std::isfinite(d[j])||std::abs(c[j]+d[j])>1e-6f)return 5;
  engine.reset();engine.noteOn(0,73,1);auto [gapL,gapR]=render(512);
  for(size_t j=0;j<gapL.size();++j)if(gapL[j]!=0||gapR[j]!=0)return 6;
  engine.reset();for(int n=0;n<32;++n)engine.noteOn(n%16,48+n%25,1);
  auto [chordL,chordR]=render(512);if(chordL.back()<=c.back()||chordR.back()>=0)return 7;
  for(int ch=0;ch<16;++ch)engine.allOff(ch,false);
  for(int i=0;i<8;++i)render(512);
  auto [endL,endR]=render(512);if(endL.back()!=0||endR.back()!=0)return 8;
 }
 // Native root-pitch interpolation and oscillator transposition: at +12 semitones
 // the source advances twice as fast. Compare after deterministic attack.
 auto& pcm=bank.samples[1].pcm;
 for(size_t i=0;i<pcm.size()/2;++i){float x=float(i%1024)/2048.f;pcm[2*i]=x;pcm[2*i+1]=-x;}
 engine.prepareDry(48000);engine.noteOn(0,60,1);auto [normalL,normalR]=render(512);
 engine.reset();l.osc[0].tune=12;engine.noteOn(0,60,1);auto [octL,octR]=render(512);
 if(normalL[256]<=0||std::abs(octL[256]-2*normalL[256])>1e-6f)return 9;
 l.osc[0].tune=0;
 // An unavailable or unmapped bank must not fall through to an oscillator/WAV.
 LoadedInstrument missing;l.acoustic[0]=&missing;engine.reset();engine.noteOn(0,60,1);
 auto [silenceL,silenceR]=render(512);for(size_t i=0;i<silenceL.size();++i)if(silenceL[i]!=0||silenceR[i]!=0)return 10;
 // Native bank changes during sustained playback use a 5 ms bounded fade.
 LoadedInstrument oldBank=bank,newBank=bank;
 for(auto& x:oldBank.samples[1].pcm)x=.5f;
 for(auto& x:newBank.samples[1].pcm)x=-.5f;
 l.acoustic[0]=&oldBank;engine.prepareDry(48000);engine.noteOn(0,60,1);
 auto [beforeL,beforeR]=render(512);l.acoustic[0]=&newBank;
 auto [fadeL,fadeR]=render(240);
 if(fadeL.front()!=beforeL.back()||fadeR.front()!=beforeR.back()||fadeL.back()>=0)return 11;
 for(size_t i=1;i<fadeL.size();++i)if(std::abs(fadeL[i]-fadeL[i-1])>.001f||!std::isfinite(fadeR[i]))return 12;
 // Interrupted transitions remain continuous and a missing bank fades to silence.
 l.acoustic[0]=&oldBank;auto [partialL,partialR]=render(37);
 l.acoustic[0]=&missing;auto [fadeMissingL,fadeMissingR]=render(240);
 if(fadeMissingL.front()!=partialL.back()||fadeMissingR.front()!=partialR.back()||fadeMissingL.back()!=0||fadeMissingR.back()!=0)return 13;
 l.acoustic[0]=&oldBank;engine.reset();engine.noteOn(0,60,1);auto [cleanL,cleanR]=render(512);
 engine.reset();l.osc[0].drive=.5f;engine.noteOn(0,60,1);auto [driveL,driveR]=render(512);
 if(driveL.back()<=cleanL.back()||!std::isfinite(driveR.back()))return 14;
 std::cout<<"Native OMNISOURCE engine: lookup, 32 voices, stereo, velocity, pitch, release, missing bank, bounded bank transitions and drive passed\n";
}
