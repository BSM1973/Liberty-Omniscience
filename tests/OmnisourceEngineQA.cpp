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
 // Independent acoustic amplitude and dynamics: neutral exactly preserves output.
 l.osc[0].drive=0;engine.reset();engine.clearAcousticPeaks();engine.noteOn(0,60,1);auto [neutralL,neutralR]=render(512);float neutralPeak=engine.acousticPeak(0,0);
 l.osc[0].acousticTrim=6;engine.reset();engine.clearAcousticPeaks();engine.noteOn(0,60,1);auto [trimL,trimR]=render(512);
 if(neutralPeak<=0||std::abs(trimL.back()/neutralL.back()-acousticResponse(6,0,1))>.0001f||engine.acousticPeak(0,0)<=neutralPeak||engine.acousticPeak(0,1)!=0)return 61;
 l.osc[0].acousticTrim=0;l.osc[0].acousticDynamics=1;engine.reset();engine.noteOn(0,60,.5f);auto [expressiveL,expressiveR]=render(512);
 l.osc[0].acousticDynamics=0;engine.reset();engine.noteOn(0,60,.5f);auto [originalL,originalR]=render(512);
 if(std::abs(expressiveL.back()/originalL.back()-.625f)>.0001f)return 62;
 // Native release articulations must follow sustain pedal and channel identity.
 LoadedInstrument articulation;std::string errorForQA;
 if(!sfzMapping("<region> sample=3.wav key=60 loop_mode=loop_sustain loop_start=4 loop_end=15 <region> sample=4.wav key=60 trigger=release lovel=1 hivel=127",articulation.regions,errorForQA))return 15;
 articulation.regionSamples={0,1};
 DecodedWave sustain,tail;sustain.rate=tail.rate=48000;sustain.channels=tail.channels=2;
 sustain.pcm.assign(64,.125f);tail.pcm.assign(4096,-.5f);
 articulation.samples={sustain,tail};
 if(!prepareMidiLookup(articulation))return 16;
 for(int n=0;n<128;++n)for(int v=1;v<128;++v)if(articulation.releaseLookup[n*128+v]!=selectRegion(articulation.regions,n,v,Trigger::release))return 31;
 l.osc[0].drive=0;l.release=.05f;l.acoustic[0]=&articulation;
 engine.prepareDry(48000);engine.noteOn(0,60,1);auto [heldL,heldR]=render(512);
 if(heldL.back()<=0||heldR.back()<=0)return 17;
 engine.sustain(0,true);engine.noteOff(0,60);auto [pedalL,pedalR]=render(512);
 for(size_t i=0;i<pedalL.size();++i)if(pedalL[i]<=0||pedalR[i]<=0)return 18;
 engine.sustain(1,false);auto [otherL,otherR]=render(64);if(otherL.back()<=0||otherR.back()<=0)return 19;
 engine.sustain(0,false);auto [releaseL,releaseR]=render(512);
 if(releaseL.front()>=0||releaseL.back()>=0||releaseR.back()>=0)return 20;
 engine.sustain(0,false);auto [repeatL,repeatR]=render(512);
 if(repeatL.front()>=0||repeatR.front()>=0)return 21;
 for(int i=0;i<6;++i)render(512);auto [doneL,doneR]=render(512);if(doneL.back()!=0||doneR.back()!=0)return 22;
 // Same-channel note-off and all-sound-off isolation, no residual sample on reset.
 engine.reset();engine.noteOn(0,60,1);engine.noteOn(1,60,1);render(512);
 engine.noteOff(0,60);render(512);engine.allOff(0,true);auto [remainingL,remainingR]=render(512);
 if(remainingL.back()<=0||remainingR.back()<=0)return 23;
 engine.allOff(1,true);auto [zeroL,zeroR]=render(64);if(zeroL.back()!=0||zeroR.back()!=0)return 24;
 // A release-only bank is silent at attack, then becomes audible at note-off.
 LoadedInstrument releaseOnly=articulation;releaseOnly.regions.erase(releaseOnly.regions.begin());releaseOnly.regionSamples.erase(releaseOnly.regionSamples.begin());
 if(!prepareMidiLookup(releaseOnly))return 25;
 l.acoustic[0]=&releaseOnly;engine.reset();engine.noteOn(0,60,1);auto [silentL,silentR]=render(512);
 for(size_t i=0;i<silentL.size();++i)if(silentL[i]!=0||silentR[i]!=0)return 26;
 engine.noteOff(0,60);auto [tailL,tailR]=render(512);if(tailL.back()>=0||tailR.back()>=0)return 27;
 // Direct state-machine check: release is idempotent and a post-release bank swap never restarts it.
 AcousticPlayback playback;playback.select(articulation,60,127,48000);float ql=0,qr=0;
 for(int i=0;i<64;++i)playback.next(ql,qr);playback.release();playback.next(ql,qr);double pos=playback.releaseSample.position;
 playback.release();playback.next(ql,qr);if(playback.releaseSample.position!=pos+1||ql>=0)return 28;
 playback.select(releaseOnly,60,127,48000,true);if(playback.releaseSample.active)return 29;
 playback.reset();playback.select(releaseOnly,60,127,48000,true);if(!playback.releaseSample.active)return 30;
 // Native MIDI event path: each oscillator/channel owns its switch and sequence,
 // selected attack/release context is latched at note-on.
 LoadedInstrument perf;
 if(!sfzMapping("<global> sw_lokey=24 sw_hikey=25 sw_default=24 <group> sw_last=24 seq_length=2 <region> sample=1.wav lokey=60 hikey=62 seq_position=1 <region> sample=2.wav lokey=60 hikey=62 seq_position=2 <group> sw_last=24 trigger=release <region> sample=3.wav lokey=60 hikey=62 <group> sw_last=25 trigger=first <region> sample=4.wav lokey=60 hikey=62 <group> sw_last=25 trigger=legato <region> sample=5.wav lokey=60 hikey=62 <group> sw_last=25 trigger=release <region> sample=5.wav lokey=60 hikey=62",perf.regions,errorForQA))return 32;
 perf.regionSamples={0,1,2,3,4,4};
 for(float value:{.125f,.25f,-.5f,-.25f,.5f}){DecodedWave sample;sample.channels=1;sample.rate=48000;sample.pcm.assign(value==-.25f?128:32768,value);perf.samples.push_back(std::move(sample));}
 if(!prepareMidiLookup(perf))return 33;
 l.acoustic[0]=&perf;engine.reset();engine.bindPerformancePatch(patch);
 auto hit=[&](int ch,int note){engine.noteOn(ch,note,1);return render(512).first.back();};
 auto endNote=[&](int ch,int note){engine.noteOff(ch,note);for(int i=0;i<6;++i)render(512);};
 const auto first=hit(0,60);endNote(0,60);const auto second=hit(0,60);endNote(0,60);
 if(first<=0||std::abs(second-2*first)>1e-6f)return 34;
 if(std::abs(hit(1,60)-first)>1e-6f)return 35;endNote(1,60);
 if(std::abs(hit(0,60)-first)>1e-6f)return 36;
 // Keyswitch while held must not restart or steal old voices or change their release mapping.
 for(int i=0;i<64;++i)engine.noteOn(0,25,1);
 auto [unchangedL,unchangedR]=render(512);if(std::abs(unchangedL.back()-first)>1e-6f)return 37;
 engine.noteOff(0,60);auto [oldReleaseL,oldReleaseR]=render(512);if(oldReleaseL.back()>=0)return 38;
 for(int i=0;i<6;++i)render(512);
 engine.noteOn(0,60,1);auto [shortL,shortR]=render(512);if(shortL[80]>=0||shortL.back()!=0)return 39;
 if(hit(0,61)<=0)return 40; // held 60 -> legato sample, even after its PCM ends.
 engine.noteOff(0,60);engine.noteOff(0,61);for(int i=0;i<6;++i)render(512);
 // A pedal-held voice does not count as a physically held legato key.
 engine.sustain(0,true);engine.noteOn(0,60,1);render(512);engine.noteOff(0,60);
 engine.noteOn(0,61,1);auto [nonLegatoL,nonLegatoR]=render(512);if(nonLegatoL[80]>=0||nonLegatoL.back()!=0)return 41;
 engine.allOff(0,true);engine.sustain(0,false);
 // Panic returns to bank default. A generated arp note in a switch range is never latched.
 engine.noteOn(0,25,1,false,false);if(std::abs(hit(0,60)-first)>1e-6f)return 42;endNote(0,60);
 // Same bank in a different oscillator owns a separate sequence (slot enabled later).
 l.acoustic[1]=&perf;l.osc[1].level=1;l.osc[1].mode=OscMode::sample;engine.bindPerformancePatch(patch);
 const auto both=hit(0,60);if(both<=second)return 43;
 engine.allOff(0,true);l.osc[1].level=0;l.acoustic[1]=nullptr;engine.bindPerformancePatch(patch);
 if(std::abs(hit(0,60)-first)>1e-6f)return 44;
 engine.reset();engine.bindPerformancePatch(patch);if(std::abs(hit(0,60)-first)>1e-6f)return 45;
 // Static OMNISOURCE fast path must be bit-identical to generic rendering,
 // including multi-oscillator mixing, filter state, bank swaps and fallback.
 Patch fastPatch=patch;fastPatch.layer[0].acoustic[0]=&articulation;
 fastPatch.layer[0].acoustic[1]=&bank;fastPatch.layer[0].osc[1].level=.4f;
 fastPatch.layer[0].osc[1].tune=7;fastPatch.layer[0].osc[0].drive=.3f;
 fastPatch.layer[0].filter1.model=0;fastPatch.layer[0].filter2.model=2;
 fastPatch.layer[0].filterParallel=true;fastPatch.layer[0].filterMix=.37f;
 fastPatch.layer[0].pan=-.3f;fastPatch.layer[0].release=.05f;
 fastPatch.layer[2]=fastPatch.layer[0];fastPatch.layer[2].gain=.3f;fastPatch.layer[2].pan=.6f;
 Engine fast(false),reference(false);
 for(int rate:{44100,48000,88200,96000,176400,192000}){
  fast.prepareDry(rate);reference.prepareDry(rate);
  auto p=fastPatch;
  for(int ch=0;ch<4;++ch){fast.noteOn(ch,60,1);reference.noteOn(ch,60,1);}
  for(int stage=0;stage<20;++stage){
   if(stage==3){p.layer[0].acoustic[0]=&oldBank;}
   if(stage==5){p.layer[0].acoustic[0]=&articulation;}
   if(stage==6){p.layer[1].osc[0].level=.2f;p.layer[1].enabled=true;p.layer[1].gain=.2f;}
   if(stage==8){p.layer[1].osc[0].level=0;p.layer[1].enabled=false;}
   if(stage==9){fast.pitch(0,10000);reference.pitch(0,10000);}
   if(stage==10){fast.sustain(0,true);reference.sustain(0,true);fast.noteOff(0,60);reference.noteOff(0,60);}
   if(stage==11){fast.sustain(0,false);reference.sustain(0,false);}
   if(stage==12){p.layer[0].filter1.model=1;p.layer[0].filter2.model=1;}
   if(stage==13){p.layer[0].acoustic[1]=nullptr;p.layer[0].osc[1].level=0;}
   if(stage==15){for(int ch=0;ch<4;++ch){fast.noteOff(ch,60);reference.noteOff(ch,60);}}
   const int count=std::array<int,6>{32,64,128,256,512,1024}[stage%6];
   std::vector<float> al(count),ar(count),bl(count),br(count);auto ref=p;ref.experimentalMatrixFast=false;
   fast.renderSynth(al.data(),ar.data(),count,p);reference.renderSynth(bl.data(),br.data(),count,ref);
   if(al!=bl||ar!=br){std::cerr<<"Static acoustic A/B mismatch "<<rate<<" stage "<<stage<<"\n";return 46;}
  }
 }
 std::cout<<"Static acoustic fast/reference exact A/B: six rates, filter/drive, bank transition, pitch, pedal and mixed-mode fallback passed\n";
 std::cout<<"Native performance: channel/slot round robin, silent switches, latched releases, first/legato, pedal and reset passed\n";
 std::cout<<"Native loop and articulation: sustain pedal, release-only mapping, channel isolation, idempotent release and bank swaps passed\n";
 std::cout<<"Native OMNISOURCE engine: lookup, 32 voices, stereo, velocity, pitch, release, missing bank, bounded bank transitions and drive passed\n";
}
