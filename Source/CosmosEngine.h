#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <cstdint>
#include <vector>
#include "HybridOscillator.h"
#include "CosmosFilter.h"
#include "CosmosLFO.h"
#include "CosmosModEnvelope.h"
#include "CosmosMatrix.h"
#include "CosmosNexus.h"
#include "CosmosFX.h"
#include "OmnisourceLoader.h"

namespace cosmos {
constexpr int layers = 4, voices = 32;
constexpr double pi = std::numbers::pi_v<double>;
// Non-destructive amplitude response, independent of SFZ region selection/CC1.
inline float acousticResponse(float trimDb,float dynamics,float velocity) noexcept {
 return std::pow(10.f,std::clamp(trimDb,-18.f,18.f)/20.f)*std::pow(.25f+.75f*std::clamp(velocity,0.f,1.f),std::clamp(dynamics,-1.f,1.f));
}
struct Layer {
    bool enabled = true;
    int wave = 0;
    float gain=.45f, pan=0, tune=0, cutoff=12000, attack=.025f, decay=.35f, sustain=.8f, release=.5f;
    std::array<OscParams,oscillatorCount> osc{};
    const SampleData* sample=nullptr;
    // Opt-in immutable bank pointers; caller pins banks until engine reset.
    std::array<const omnisource::LoadedInstrument*,oscillatorCount> acoustic{};
    std::array<int,oscillatorCount> manualSwitch{}; // MIDI key + 1, zero follows MIDI
    FilterParams filter1{},filter2{1,8000,0,0};
    bool filterParallel=false;float filterMix=.5f,filterTrim=1.f;
    float filterKey=0,filterVelocity=0,filterDepth=0,filterAttack=.02f,filterDecay=.3f,filterSustain=.5f,filterRelease=.4f;
    Layer(){osc[0].level=1;}
};
struct MorphParams {bool enabled=false;float amount=1;int curve=0;std::array<bool,5> family{true,true,true,true,true};bool protectTune=true,protectGain=true;};
struct Patch { std::array<FxRack,fxRacks> fx{};std::array<Layer,layers> layer{}; std::array<LfoParams,lfoCount> lfo{}; std::array<ModEnvParams,modEnvCount> modEnv{};std::array<MatrixRoute,matrixCount> matrix{};std::array<float,8> macros{};NexusParams nexus{};MorphParams morph{}; float master=.7f; double bpm=120.,ppq=0;bool transportValid=false; bool experimentalGrouped=false; bool experimentalTiled=false; int experimentalInterpolation=0; bool experimentalGrainWindow=false; bool experimentalGrainPrepared=false; bool experimentalAnalog=false; bool experimentalEnv=false;bool experimentalMatrixFast=true;bool experimentalNexusShared=true; };
// Interpolate continuous layer parameters without mutating the stored patch or switching engines.
inline void applyMorph(Patch& p,float x,float y)noexcept{
 const auto m=p.morph;if(!m.enabled||m.amount<=0)return;
 auto w=nexusWeights(x,y,false);float total=0;for(auto& v:w){if(m.curve==1)v*=v;else if(m.curve==2)v=std::sqrt(v);total+=v;}for(auto& v:w)v/=std::max(total,1e-9f);
 const auto original=p.layer;
 auto blend=[&](auto getter,bool logarithmic=false){float sum=0;for(int j=0;j<4;++j)if(w[j]>0){float v=getter(original[j]);sum+=w[j]*(logarithmic?std::log(std::max(v,1e-5f)):v);}return logarithmic?std::exp(sum):sum;};
 std::array<float,128> targets{};
 for(int k=0;k<4;++k){int targetIndex=0;auto& l=p.layer[k];auto set=[&](float& v,auto getter,bool log=false){float target;if(p.experimentalNexusShared){if(k==0)targets[targetIndex]=blend(getter,log);target=targets[targetIndex++];}else target=blend(getter,log);v=std::lerp(v,target,m.amount);};
 if(m.family[0]){if(!m.protectGain)set(l.gain,[](const Layer& z){return z.gain;});if(!m.protectTune)set(l.tune,[](const Layer& z){return z.tune;});set(l.pan,[](const Layer& z){return z.pan;});}
 if(m.family[1])for(int o=0;o<oscillatorCount;++o){auto& a=l.osc[o];auto osc=[&](float& v,auto getter,bool log=false){set(v,[&](const Layer& z){return getter(z.osc[o]);},log);};if(!m.protectGain)osc(a.level,[](const OscParams& z){return z.level;});if(!m.protectTune)osc(a.tune,[](const OscParams& z){return z.tune;});osc(a.detune,[](const OscParams& z){return z.detune;});osc(a.drift,[](const OscParams& z){return z.drift;});osc(a.drive,[](const OscParams& z){return z.drive;});osc(a.morph,[](const OscParams& z){return z.morph;});osc(a.ratio,[](const OscParams& z){return z.ratio;},true);osc(a.depth,[](const OscParams& z){return z.depth;});}
 if(m.family[2])for(int o=0;o<oscillatorCount;++o){auto& a=l.osc[o].grain;auto grain=[&](float& v,auto getter,bool log=false){set(v,[&](const Layer& z){return getter(z.osc[o].grain);},log);};grain(a.size,[](const GrainParams& z){return z.size;},true);grain(a.density,[](const GrainParams& z){return z.density;},true);grain(a.position,[](const GrainParams& z){return z.position;});grain(a.spread,[](const GrainParams& z){return z.spread;});grain(a.stretch,[](const GrainParams& z){return z.stretch;},true);grain(a.blur,[](const GrainParams& z){return z.blur;});}
 if(m.family[3]){set(l.cutoff,[](const Layer& z){return z.cutoff;},true);set(l.filter1.resonance,[](const Layer& z){return z.filter1.resonance;});set(l.filter1.drive,[](const Layer& z){return z.filter1.drive;});set(l.filter1.morph,[](const Layer& z){return z.filter1.morph;});set(l.filter2.cutoff,[](const Layer& z){return z.filter2.cutoff;},true);set(l.filter2.resonance,[](const Layer& z){return z.filter2.resonance;});set(l.filter2.drive,[](const Layer& z){return z.filter2.drive;});set(l.filter2.morph,[](const Layer& z){return z.filter2.morph;});}
 if(m.family[4]){set(l.attack,[](const Layer& z){return z.attack;},true);set(l.decay,[](const Layer& z){return z.decay;},true);set(l.sustain,[](const Layer& z){return z.sustain;});set(l.release,[](const Layer& z){return z.release;},true);set(l.filterAttack,[](const Layer& z){return z.filterAttack;},true);set(l.filterDecay,[](const Layer& z){return z.filterDecay;},true);set(l.filterSustain,[](const Layer& z){return z.filterSustain;});set(l.filterRelease,[](const Layer& z){return z.filterRelease;},true);}
 }
}
inline float blep(double p, double dt) noexcept {
    if(dt<=0) return 0;
    if(p<dt){ p/=dt; return float(p+p-p*p-1); }
    if(p>1-dt){ p=(p-1)/dt; return float(p*p+p+p+1); }
    return 0;
}
inline float oscillator(int wave, double p, double dt) noexcept {
    switch(wave){
      case 1: return float(2*p-1)-blep(p,dt);
      case 2: return (p<.5?1.f:-1.f)+blep(p,dt)-blep(std::fmod(p+.5,1.),dt);
      case 3: return float(1-4*std::abs(p-.5));
      default: return float(std::sin(2*pi*p));
    }
}
inline const std::array<float,16385>& sineLut(){
    static const auto a=[]{
      std::array<float,16385> v{};
      for(int i=0;i<=16384;++i)v[i]=float(std::sin(2*pi*double(i)/16384.));
      return v;
    }();return a;
}
inline float fastOscillator(int wave,double p,double dt) noexcept{
    if(wave==2){double q=p+.5;if(q>=1.)q-=1.;return (p<.5?1.f:-1.f)+blep(p,dt)-blep(q,dt);}
    if(wave!=0)return oscillator(wave,p,dt);
    double q=p*16384.;int i=std::clamp(int(q),0,16383);const auto& a=sineLut();
    return std::lerp(a[i],a[i+1],float(q-i));
}
struct EnvPlan {
    float attack=0,decay=0,sustain=0,releaseSamples=1;
    EnvPlan()=default;
    EnvPlan(const Layer& p,double sr):EnvPlan(p.attack,p.decay,p.sustain,p.release,sr){}
    EnvPlan(float at,float de,float su,float re,double sr){
      auto samples=[sr](float t){return float(std::max(1.,sr*double(t)));};
      attack=1/samples(at);decay=(1-su)/samples(de);sustain=su;releaseSamples=samples(re);
    }
};
struct Env {
    enum Stage { attack, decay, sustain, release, off };
    Stage stage=off; float level=0, releaseStart=0;
    void start() noexcept { level=0; stage=attack; }
    void stop() noexcept { if(stage!=off && stage!=release){releaseStart=level;stage=release;} }
    float tickPrepared(const EnvPlan& p)noexcept{
      switch(stage){
        case attack: level+=p.attack;if(level>=1){level=1;stage=decay;}break;
        case decay: level-=p.decay;if(level<=p.sustain){level=p.sustain;stage=sustain;}break;
        case sustain: level=p.sustain;break;
        case release: level-=releaseStart/p.releaseSamples;if(level<=.000001f){level=0;stage=off;}break;
        case off:level=0;break;
      }
      return level;
    }
    float tick(const Layer& p,double sr) noexcept {
      auto samples=[sr](float t){return float(std::max(1.,sr*double(t)));};
      switch(stage){
        case attack: level+=1/samples(p.attack); if(level>=1){level=1;stage=decay;} break;
        case decay: level-= (1-p.sustain)/samples(p.decay); if(level<=p.sustain){level=p.sustain;stage=sustain;} break;
        case sustain: level=p.sustain; break;
        case release: level-=releaseStart/samples(p.release); if(level<=.000001f){level=0;stage=off;} break;
        case off: level=0; break;
      }
      return level;
    }
};
// Fixed-storage linear ramp; repeated targets do not restart an active ramp.
struct MultiParameterRamp {
    float current=0,target=0,step=0;int remaining=0;bool initialized=false;
    void reset()noexcept{initialized=false;remaining=0;}
    void set(float value,int samples)noexcept{
        if(!initialized){current=target=value;remaining=0;initialized=true;return;}
        if(value==target)return;target=value;remaining=std::max(1,samples);step=(target-current)/float(remaining);
    }
    float tick()noexcept{if(remaining>0){current+=step;if(--remaining==0)current=target;}return current;}
    float advance(int samples)noexcept{int n=std::min(samples,remaining);if(n>0){current+=step*float(n);remaining-=n;if(!remaining)current=target;}return current;}
};
// Per-voice, per-oscillator performance state; no callback allocations.
struct AcousticExpressionState {
 double phase=0;
 float vibrato=0, glideOffset=0, glideStep=0;
 bool initialized=false;
 double pitch(double ratio,const OscParams& p,float wheel,int interval,double sr,float smooth) noexcept {
   if(!initialized){initialized=true;const float ms=std::clamp(p.acousticGlide,0.f,150.f);
     if(ms>0&&interval!=0){glideOffset=float(interval);glideStep=glideOffset/float(std::max(1.,sr*ms*.001));}}
   const float target=std::clamp(p.acousticVibrato,0.f,60.f)*std::clamp(wheel,0.f,1.f);
   if(target==0&&std::abs(vibrato)<1e-5f)vibrato=0;else vibrato+=(target-vibrato)*smooth;
   if(vibrato==0&&glideOffset==0)return ratio;
   const double cents=100.*glideOffset+vibrato*std::sin(2*pi*phase);
   phase+=5.5/sr;if(phase>=1.)phase-=1.;
   if(glideOffset!=0){const float next=glideOffset-glideStep;glideOffset=(next*glideOffset<=0||std::abs(next)<1e-5f)?0.f:next;}
   return ratio*std::exp2(cents/1200.);
 }
};
struct Voice {
    bool active=false, held=false, resetReady=false;
    int note=0, channel=0; float velocity=0;bool browserPreview=false;
    std::uint64_t age=0;
    std::array<double,layers> phase{};
    std::array<float,layers> low{},lowR{};
    std::array<std::array<FilterState,2>,layers> filters{},filtersR{};
    std::array<Env,layers> env{},filterEnv{};
    std::array<LfoState,lfoCount> lfo{};std::array<ModEnvState,modEnvCount> modEnv{};
    std::array<float,matrixCount> routeSmooth{},routeView{};std::array<bool,matrixCount> routeInit{};std::array<float,lfoCount> lfoFeedback{},lfoPhaseView{};
    std::array<std::array<HybridVoice,oscillatorCount>,layers> hybrid{};
    std::array<std::array<omnisource::AcousticPlayback,oscillatorCount>,layers> acousticVoice{};
    std::array<std::array<float,oscillatorCount>,layers> acousticGainState{};
    std::array<std::array<AcousticExpressionState,oscillatorCount>,layers> acousticExpressionState{};
    int acousticInterval=0;
    bool acousticHistory=false,acousticReleased=false;
    void reset() noexcept {
        if(acousticHistory)for(auto& row:acousticVoice)for(auto& a:row)a.reset();acousticHistory=false;acousticReleased=false;acousticExpressionState={};acousticInterval=0;for(auto& row:acousticGainState)row.fill(-1.f);
        active=held=false;browserPreview=false;note=channel=0;velocity=0;age=0;
        phase={};low={};lowR={};env={};filterEnv={};lfo={};modEnv={};
        routeSmooth={};routeView={};routeInit={};lfoFeedback={};lfoPhaseView={};
        // Every rendered oscillator records its mode, including tiled reads and fades.
        // Untouched oscillators only have seed data, overwritten by the next noteOn.
        for(auto& row:hybrid)for(auto& osc:row)if(osc.modeSeen)osc=HybridVoice{};
        for(auto& pair:filters)for(auto& f:pair)f.reset();
        for(auto& pair:filtersR)for(auto& f:pair)f.reset();
        resetReady=true;
    }
    void stop() noexcept {held=false;if(!acousticReleased){acousticReleased=true;if(acousticHistory)for(auto& row:acousticVoice)for(auto& voice:row)if(voice.bank)voice.release();}for(auto& e:env)e.stop();for(auto& e:filterEnv)e.stop();for(auto& e:modEnv)e.stop();}
};
class Engine {
    double sr=48000;
    std::uint64_t counter=0;
    std::array<double,lfoCount> freeCycles{};
    // Allocate the 40 FX states once with the engine, not on the audio thread or engine stack.
    std::vector<FxRackState> fxState;std::array<FxAlignment,layers> fxLayerAlign;
    NexusMotion nexusMotion;std::array<float,128> nexusCC{};
    // Allocate the fixed voice pool once, outside the audio callback.
    std::vector<Voice> v = std::vector<Voice>(voices);
    std::array<bool,16> pedal{};
    struct PerformanceChannel {int selectedSwitch=-1,previousNote=-1;std::array<uint32_t,128> sequence{};};
    using PerformanceChannels=std::array<PerformanceChannel,16>;
    // Fixed-size heap storage, allocated before audio processing.
    std::vector<PerformanceChannels> performanceSlots=std::vector<PerformanceChannels>(layers*oscillatorCount);
    std::array<const omnisource::LoadedInstrument*,layers*oscillatorCount> performanceBanks{};
    std::array<int,layers*oscillatorCount> manualSwitches{};
    std::array<std::array<bool,128>,16> physicalKeys{};std::array<int,16> physicalKeyCount{};
    bool hasPerformance=false;

    std::array<float,16> bend{},channelPressure{};
    using MidiTable=std::array<std::array<float,128>,16>;
    std::array<bool,16> cc1Received{},cc11Received{};
    std::array<std::array<std::atomic<float>,oscillatorCount>,layers> acousticPeaks{};
    std::vector<MidiTable> midiTables=std::vector<MidiTable>(2);
public:
    explicit Engine(bool withFX=true):fxState(withFX?fxRacks:0){}
    void clearAcousticPeaks() noexcept {for(auto& row:acousticPeaks)for(auto& p:row)p.store(0,std::memory_order_relaxed);}
    float acousticPeak(int k,int o) const noexcept {return acousticPeaks[k][o].load(std::memory_order_relaxed);}

    // Audio-owner query: inspect both active and outgoing cores without dereferencing sample pointers.
    bool referencesSample(const SampleData* p)const noexcept{if(!p)return false;for(const auto& voice:v)if(voice.active)for(const auto& layer:voice.hybrid)for(const auto& h:layer){if(h.sampleReferenceMask(p)!=0)return true;}return false;}
    void prepareDry(double rate)noexcept{sr=std::max(8000.,rate);(void)waveBank();(void)hdBank();(void)factoryGrains();(void)hannLut();prepareExactGrainWindows();(void)sineLut();reset();}
    void prepare(double rate) noexcept {sr=std::max(8000.,rate);(void)waveBank();(void)hdBank();(void)factoryGrains();(void)hannLut();prepareExactGrainWindows();(void)sineLut();int fxIndex=0;for(auto& rack:fxState)for(auto& slot:rack.slots){slot.prepare(sr);slot.creative.spectral.schedule=(fxIndex++*103)%1024;}for(auto& a:fxLayerAlign)a.prepare(fxSlots*4096);reset();}
    void bindPerformancePatch(const Patch& patch) noexcept {
      hasPerformance=false;
      for(int k=0;k<layers;++k)for(int o=0;o<oscillatorCount;++o){
        const int i=k*oscillatorCount+o;
        const auto* bank=patch.layer[k].acoustic[o];
        if(!bank||!bank->advanced||!patch.layer[k].enabled||patch.layer[k].osc[o].level<=0)bank=nullptr;
        const int requested=patch.layer[k].manualSwitch[o];
        const int manual=bank&&requested>0&&bank->isSwitch(requested-1)?requested:0;
        if(performanceBanks[i]!=bank||manualSwitches[i]!=manual){
          manualSwitches[i]=manual;
          performanceBanks[i]=bank;for(auto& ch:performanceSlots[i]){ch={};if(bank)ch.selectedSwitch=manual?manual-1:bank->switchDefault;}
        }
        hasPerformance|=bank!=nullptr;
      }
    }
    // Reserve switches for this part. Called before the arpeggiator so
    // switches never become generated musical notes or steal synth voices.
    bool isKeyswitch(int note)const noexcept {if(!hasPerformance)return false;for(auto* bank:performanceBanks)if(bank&&bank->isSwitch(note))return true;return false;}
    bool consumeKeyswitch(int ch,int note) noexcept {
      if(!hasPerformance||ch<0||ch>=16||note<0||note>127)return false;
      bool consumed=false;
      for(size_t i=0;i<performanceBanks.size();++i)if(auto* bank=performanceBanks[i];bank&&bank->isSwitch(note)){
        auto& state=performanceSlots[i][ch];
        if(!manualSwitches[i]&&state.selectedSwitch!=note){state.selectedSwitch=note;state.sequence={};}
        consumed=true;
      }
      return consumed;
    }
    void reset() noexcept {clearAcousticPeaks();for(auto& voice:v)voice.reset();for(auto& slot:performanceSlots)slot={};performanceBanks={};hasPerformance=false;physicalKeys={};physicalKeyCount={};pedal={};bend={};midiTables[0]={};cc1Received={};cc11Received={};channelPressure={};midiTables[1]={};counter=0;freeCycles={};nexusMotion={};nexusCC.fill(-1);for(auto& rack:fxState)for(auto& slot:rack.slots)slot.reset();for(auto& a:fxLayerAlign)a.reset();}
    void noteOn(int ch,int note,float velocity,bool preview=false,bool allowSwitch=true) noexcept {
      if(ch<0||ch>=16||note<0||note>127)return;
      if(velocity<=0){if(preview)stopBrowserPreview();else noteOff(ch,note);return;}
      if(isKeyswitch(note)){if(!preview&&allowSwitch)consumeKeyswitch(ch,note);return;}
      // Use the most recently played, still physically held note on this channel.
      // Sustain-only notes, keyswitches and browser previews are excluded.
      int previous=-1;uint64_t newest=0;
      if(!preview&&physicalKeyCount[ch]>0)for(const auto& a:v)
        if(a.active&&a.held&&!a.browserPreview&&a.channel==ch&&a.note!=note&&physicalKeys[ch][a.note]&&a.age>newest){previous=a.note;newest=a.age;}
      bool legato=false;
      if(!preview){legato=physicalKeyCount[ch]>(physicalKeys[ch][note]?1:0);if(!physicalKeys[ch][note]){physicalKeys[ch][note]=true;++physicalKeyCount[ch];}}
      Voice* w=nullptr;
      for(auto& a:v)if(!a.active){w=&a;break;}
      if(!w&&preview)return;
      if(!w)w=&*std::min_element(v.begin(),v.end(),[](const Voice& a,const Voice& b){if(a.held!=b.held)return !a.held;return a.age<b.age;});
      if(!preview&&note>=0&&note<128)midiTables[1][ch][note]=0;
      // A prepared or immediately silenced voice already has a fully reset state.
      // Naturally released and stolen voices still require the complete reset.
      if(!w->resetReady)w->reset();w->resetReady=false;w->browserPreview=preview; w->active=w->held=true;w->note=note;w->channel=ch;w->velocity=std::clamp(velocity,0.f,1.f);w->age=++counter;w->acousticInterval=previous<0?0:previous-note;
      for(auto& e:w->env)e.start();for(auto& e:w->filterEnv)e.start();for(auto& e:w->modEnv)e.start();
      for(int k=0;k<layers;++k)for(int o=0;o<oscillatorCount;++o)w->hybrid[k][o].seed(o,k,note,w->age);
      if(hasPerformance)for(int k=0;k<layers;++k)for(int o=0;o<oscillatorCount;++o){
        const int i=k*oscillatorCount+o;const auto* bank=performanceBanks[i];if(!bank)continue;
        auto& state=performanceSlots[i][ch];const uint32_t seq=preview?0:state.sequence[note]++;
        const omnisource::PerformanceContext context{state.selectedSwitch,seq,legato,w->age*0x9e3779b97f4a7c15ull+uint64_t(i)*17+uint64_t(ch),preview?-1:state.previousNote};
        if(!preview)state.previousNote=note;
        w->acousticVoice[k][o].select(*bank,note,std::clamp(int(std::lround(w->velocity*127)),1,127),sr,false,&context,w->velocity);
        w->acousticHistory=true;
      }
    }
    void noteOff(int ch,int note) noexcept {
      if(ch<0||ch>=16||note<0||note>127)return;if(physicalKeys[ch][note]){physicalKeys[ch][note]=false;--physicalKeyCount[ch];}
      for(auto& a:v)if(a.active&&a.held&&!a.browserPreview&&a.channel==ch&&a.note==note){a.held=false;if(!pedal[ch])a.stop();}
    }
    void noteOffBrowserPreview(int ch,int note) noexcept{for(auto& a:v)if(a.active&&a.held&&a.browserPreview&&a.channel==ch&&a.note==note){a.held=false;a.stop();}}
    void stopBrowserPreview() noexcept{for(auto& a:v)if(a.active&&a.browserPreview){a.held=false;a.stop();}}
    void startBrowserPreview(int note) noexcept{for(auto& a:v)if(a.active&&a.browserPreview)a.reset();noteOn(0,std::clamp(note,0,127),.6f,true);}
    int browserPreviewVoices()const noexcept{int count=0;for(const auto& a:v)if(a.active&&a.browserPreview&&a.held)++count;return count;}
    void sustain(int ch,bool down) noexcept {
      if(ch<0||ch>=16)return;
      pedal[ch]=down;if(!down)for(auto& a:v)if(a.active&&a.channel==ch&&!a.held)a.stop();
    }
    void controller(int ch,int number,int value)noexcept{if(ch>=0&&ch<16&&number>=0&&number<128){if(number==1)cc1Received[ch]=true;if(number==11)cc11Received[ch]=true;midiTables[0][ch][number]=std::clamp(value,0,127)/127.f;nexusCC[number]=midiTables[0][ch][number];}}
    void pressure(int ch,int value)noexcept{if(ch>=0&&ch<16)channelPressure[ch]=std::clamp(value,0,127)/127.f;}
    void polyAftertouch(int ch,int note,int value)noexcept{if(ch>=0&&ch<16&&note>=0&&note<128)midiTables[1][ch][note]=std::clamp(value,0,127)/127.f;}
    void pitch(int ch,int value) noexcept {if(ch>=0&&ch<16)bend[ch]=2.f*float(value-8192)/8192.f;}
    void allOff(int ch,bool immediate) noexcept {if(ch<0||ch>=16)return;physicalKeys[ch]={};physicalKeyCount[ch]=0;if(hasPerformance)for(auto& slot:performanceSlots)slot[ch].previousNote=-1;if(immediate&&hasPerformance)for(size_t i=0;i<performanceBanks.size();++i)if(auto* bank=performanceBanks[i]){performanceSlots[i][ch]={};performanceSlots[i][ch].selectedSwitch=bank->switchDefault;}for(auto& a:v)if(a.active&&a.channel==ch){if(immediate)a.reset();else a.stop();}}
    std::array<float,16> grainPositions(int layer,int osc,const SampleData* source)const noexcept{
      std::array<float,16> out;out.fill(-1.f);
      if(!source||source->mono.empty())return out;
      for(const auto& a:v)if(a.active){
        const auto& gs=a.hybrid[layer][osc].grain.grains;
        bool found=false;for(size_t i=0;i<gs.size();++i)if(gs[i].age<gs[i].length){out[i]=float(gs[i].pos/double(source->mono.size()));found=true;}
        if(found)break;
      }
      return out;
    }
    std::array<float,matrixCount> matrixValues()const noexcept{for(const auto& a:v)if(a.active)return a.routeView;return {};}
    std::array<float,lfoCount> lfoPhases()const noexcept{for(const auto& a:v)if(a.active)return a.lfoPhaseView;std::array<float,lfoCount> result;result.fill(-1);return result;}
    static int latency(const Patch& p)noexcept{int n=0;for(int k=0;k<layers;++k)n=std::max(n,rackLatency(p.fx[k]));return n+rackLatency(p.fx[4]);}
    size_t fxAllocatedBytes()const noexcept{size_t bytes=sizeof(CreativeFFT::Plan);for(const auto& rack:fxState)for(const auto& slot:rack.slots)bytes+=slot.allocatedBytes();for(const auto& a:fxLayerAlign)for(const auto& v:a.ring)bytes+=v.capacity()*sizeof(float);return bytes;}
    const std::array<float,24>& fxSpectrum(int rack,int slot)const noexcept{return fxState[rack].slots[slot].creative.spectral.meter;}
    float fxOutputPeak(int rack,int slot)const noexcept{return fxState[rack].slots[slot].outputPeak;}
    float fxCorrelation(int rack,int slot)const noexcept{const auto& s=fxState[rack].slots[slot];return std::clamp(s.stereoCross/std::sqrt(std::max(1e-12f,s.stereoEnergyL*s.stereoEnergyR)),-1.f,1.f);}
    float fxPhase(int rack,int slot)const noexcept{return fxState[rack].slots[slot].space.phase;}
    float fxReduction(int rack,int slot)const noexcept{return fxState[rack].slots[slot].reduction;}
    bool voiceActive(int index)const noexcept{return index>=0&&index<voices&&v[size_t(index)].active;}
    std::array<float,2> nexusPosition()const noexcept{return {nexusMotion.x,nexusMotion.y};}
    std::array<float,4> nexusGains(bool power)const noexcept{return nexusMotion.weights(power);}
    void renderSynth(float* left,float* right,int n,const Patch& patch,float* const* buses=nullptr) noexcept {if(n<=0)return;if(patch.morph.enabled&&patch.morph.amount>0){auto transformed=patch;auto target=nexusTarget(patch.nexus,patch.macros,nexusCC);auto motion=nexusMotion;float step=patch.nexus.smooth<=0?1.f:float(1-std::exp(-1000./(sr*patch.nexus.smooth)));motion.tick(target[0],target[1],patch.nexus.enabled?1.f:0.f,step);applyMorph(transformed,motion.x,motion.y);renderRange(left,right,n,transformed,0,voices,buses);}else renderRange(left,right,n,patch,0,voices,buses);auto target=nexusTarget(patch.nexus,patch.macros,nexusCC);float step=patch.nexus.smooth<=0?1.f:float(1-std::exp(-1000./(sr*patch.nexus.smooth)));const float targetMix=patch.nexus.enabled?1.f:0.f;
      // Preserve initialization and the exact sample recurrence during transitions.
      // Once all three state components equal their targets, further finite ticks
      // cannot change the numerical state. Avoid repeating them for the whole block.
      nexusMotion.tick(target[0],target[1],targetMix,step);
      if(!std::isfinite(step)||nexusMotion.x!=target[0]||nexusMotion.y!=target[1]||nexusMotion.mix!=targetMix)
        for(int j=1;j<n;++j)nexusMotion.tick(target[0],target[1],targetMix,step);for(int i=0;i<lfoCount;++i)if(patch.lfo[i].mode!=0){freeCycles[i]+=n*lfoHz(patch.lfo[i],patch.bpm)/sr;if(freeCycles[i]>=4294967296.)freeCycles[i]-=4294967296.;}}
    void render(float* left,float* right,int n,const Patch& patch)noexcept{
      if(n<=0)return;bool layerFX=false;for(int k=0;k<layers;++k)layerFX|=fxState[k].active(patch.fx[k]);
      if(!layerFX){for(auto& a:fxLayerAlign)a.reset();if(!fxState[4].active(patch.fx[4])){renderSynth(left,right,n,patch);return;}}
      std::array<int,layers> rackDelays{};int layerLatency=0;for(int k=0;k<layers;++k){rackDelays[k]=rackLatency(patch.fx[k]);layerLatency=std::max(layerLatency,rackDelays[k]);}
      constexpr int capacity=1024;std::array<std::array<float,capacity>,8> buffer;
      std::array<float,capacity> mixL,mixR;std::array<float*,8> ptr;for(int j=0;j<8;++j)ptr[j]=buffer[j].data();
      for(int offset=0;offset<n;offset+=capacity){int count=std::min(capacity,n-offset);std::fill_n(mixL.data(),count,0.f);std::fill_n(mixR.data(),count,0.f);auto p=patch;if(p.transportValid)p.ppq+=offset*p.bpm/(60*sr);
        if(layerFX){for(auto& x:buffer)std::fill_n(x.data(),count,0.f);renderSynth(mixL.data(),mixR.data(),count,p,ptr.data());for(int i=0;i<count;++i){float l=0,r=0;for(int k=0;k<layers;++k){float a=buffer[k*2][i],b=buffer[k*2+1][i];fxState[k].tick(a,b,p.fx[k],sr,p.macros);fxLayerAlign[k].tick(a,b,layerLatency-rackDelays[k]);l+=a;r+=b;}mixL[i]=l;mixR[i]=r;}}
        else renderSynth(mixL.data(),mixR.data(),count,p);
        for(int i=0;i<count;++i){fxState[4].tick(mixL[i],mixR[i],p.fx[4],sr,p.macros);left[offset+i]+=mixL[i];right[offset+i]+=mixR[i];}
      }
    }
    // Disjoint ranges may be processed concurrently with immutable patch and MIDI state.
    // Caller must join all tasks before modifying MIDI state or reading telemetry.
    void renderRange(float* left,float* right,int n,const Patch& patch,int first,int last,float* const* buses=nullptr) noexcept {
      if(n<=0)return;
      bool any=false;for(int i=std::max(0,first);i<std::min(voices,last);++i)any|=v[size_t(i)].active;
      if(!any)return;
      std::array<float,layers> alpha{},gl{},gr{};
      std::array<EnvPlan,layers> envelopes{},filterEnvelopes{};
      std::array<bool,layers> modulated{},lfoCutoff{},lfoOsc{};std::array<int,lfoCount> activeLfo{};std::array<double,lfoCount> lfoStep{};int activeCount=0;
      std::array<int,matrixCount> routes{};std::array<bool,matrixSourceCount> needed{};int routeCount=0;std::array<float,matrixCount> smoothStep{};std::array<int,matrixCount> layerFirst{},layerEnd{};std::array<bool,layers> individualOsc{};
      for(int i=0;i<matrixCount;++i){const auto& m=patch.matrix[i];if(!validRoute(m))continue;routes[routeCount++]=i;layerFirst[i]=m.layer?m.layer-1:0;layerEnd[i]=m.layer?m.layer:layers;needed[m.source]=true;if(m.destination>=13)needed[m.destination-12]=true;if(m.smoothing>0&&m.source>=23&&m.source<=154)smoothStep[i]=float(1-std::exp(-1./(sr*m.smoothing*.001)));for(int k=0;k<layers;++k)if(m.layer==0||m.layer==k+1){if(m.destination<=2||(m.destination>=11&&m.destination<=12))lfoCutoff[k]=true;if(m.destination>=5&&m.destination<=10){lfoOsc[k]=true;if(m.oscillator>0)individualOsc[k]=true;}}}
      for(int i=0;i<lfoCount;++i){const auto& l=patch.lfo[i];if((l.destination<=0||l.destination>8||l.depth==0)&&!needed[i+1])continue;activeLfo[activeCount++]=i;lfoStep[i]=lfoHz(l,patch.bpm)/sr;if(l.depth!=0&&(l.destination==1||l.destination==2))for(int k=0;k<layers;++k)if(l.layer==0||l.layer==k+1)lfoCutoff[k]=true;if(l.depth!=0&&l.destination>=5)for(int k=0;k<layers;++k)if(l.layer==0||l.layer==k+1)lfoOsc[k]=true;}
      std::array<ModEnvPlan,modEnvCount> envPlans{};std::array<int,modEnvCount> activeEnv{};int envCount=0;
      for(int i=0;i<modEnvCount;++i){const auto& m=patch.modEnv[i];if((m.destination<=0||m.destination>8||m.depth==0)&&!needed[9+i])continue;auto raw=m;raw.depth=1;envPlans[i]=ModEnvPlan(raw,sr,patch.bpm);activeEnv[envCount++]=i;for(int k=0;k<layers;++k)if(m.layer==0||m.layer==k+1){if(m.depth!=0&&m.destination>0&&m.destination<=2)lfoCutoff[k]=true;if(m.depth!=0&&m.destination>=5)lfoOsc[k]=true;}}
      std::array<std::array<FilterPlan,2>,layers> filters{};
      auto analog=patch.experimentalAnalog?fastOscillator:oscillator;
      std::array<std::array<OscParams,oscillatorCount>,layers> prepared{};
      std::array<std::array<const SampleData*,oscillatorCount>,layers> sources{};
      std::array<std::array<float,oscillatorCount>,layers> acousticDriveNorm{},peak{},response{};
      const float responseStep=float(1.-std::exp(-1./(.005*sr)));
      const float vibratoStep=float(1.-std::exp(-1./(.12*sr)));
      auto expressivePitch=[&](Voice& a,int k,int o,double ratio) noexcept{
        const auto& base=prepared[k][o];
        return a.acousticExpressionState[k][o].pitch(ratio,base,a.browserPreview?0.f:midiTables[0][a.channel][1],a.acousticInterval,sr,vibratoStep);
      };
      auto applyAcoustic=[&](Voice& a,int k,int o,float& l,float& r){
        auto& current=a.acousticGainState[k][o];float target=response[k][o];
        const float amount=std::clamp(prepared[k][o].acousticExpression,0.f,1.f);
        if(amount>0&&!a.browserPreview&&cc11Received[a.channel])target*=std::lerp(1.f,midiTables[0][a.channel][11],amount);
        if(current<0)current=target;else current+=(target-current)*responseStep;
        l*=current;r*=current;
        peak[k][o]=std::max({peak[k][o],std::abs(l),std::abs(r)});
      };
      for(int k=0;k<layers;++k){
        const auto& p=patch.layer[k];envelopes[k]=EnvPlan(p,sr);filterEnvelopes[k]=EnvPlan(p.filterAttack,p.filterDecay,p.filterSustain,p.filterRelease,sr);modulated[k]=p.filterKey!=0||p.filterVelocity!=0||p.filterDepth!=0;auto f=p.filter1;f.cutoff=p.cutoff;filters[k][0]=FilterPlan(f,sr);filters[k][1]=FilterPlan(p.filter2,sr);
        for(int o=0;o<oscillatorCount;++o){
          prepared[k][o]=p.osc[o];auto& x=prepared[k][o];x.experimentalGrouped=patch.experimentalGrouped;x.experimentalInterpolation=patch.experimentalInterpolation;x.grain.experimentalWindow=patch.experimentalGrainWindow;x.grain.experimentalPrepared=patch.experimentalGrainPrepared;
          if(o==0)x.wave=p.wave;
          sources[k][o]=x.mode==OscMode::granular&&x.grain.source>0&&x.grain.source<=4?&factoryGrains()[size_t(x.grain.source-1)]:p.sample;
          if(p.acoustic[o]&&x.drive>0)acousticDriveNorm[k][o]=std::tanh(1.f+12.f*x.drive);
        }
        // FilterPlan already computes the identical legacy coefficient at this cutoff and rate.
        alpha[k]=filters[k][0].legacyAlpha;
        double angle=(std::clamp(p.pan,-1.f,1.f)+1)*pi*.25;
        float g=p.enabled?p.gain:0.f;gl[k]=g*float(std::cos(angle));gr[k]=g*float(std::sin(angle));
      }
      const auto nxTarget=nexusTarget(patch.nexus,patch.macros,nexusCC);const float nxStep=patch.nexus.smooth<=0?1.f:float(1-std::exp(-1000./(sr*patch.nexus.smooth)));const bool nxActive=patch.nexus.enabled||nexusMotion.mix>1e-7f||needed[163]||needed[164];
      // With no routing, one stable analog oscillator and the one-pole filter,
      // the matrix and hybrid dispatch are constant for this whole render range.
      bool hasAcoustic=false;for(const auto& l:patch.layer)for(auto* b:l.acoustic)hasAcoustic|=b!=nullptr;
      bool simpleAnalog=patch.experimentalMatrixFast&&!buses&&!nxActive&&
                        routeCount==0&&activeCount==0&&envCount==0;
      for(int k=0;k<layers&&simpleAnalog;++k){
        const auto& p=patch.layer[k];const auto& o=p.osc[0];
        simpleAnalog=std::none_of(p.acoustic.begin(),p.acoustic.end(),[](auto* b){return b!=nullptr;})&&!modulated[k]&&p.filter1.model==0&&p.filter2.model==1&&
                     o.mode==OscMode::analog&&o.unison==1&&o.level>0&&
                     o.drift==0&&o.drive==0&&!o.sync&&!o.ring&&
                     std::none_of(p.osc.begin()+1,p.osc.end(),[](const auto& other){return other.level>0;});
      }
      // Static OMNISOURCE patches need no per-sample matrix, hybrid or
      // oscillator-modulation dispatch. Retain the same envelope/filter clocks,
      // oscillator order, bank transitions and summing operations.
      bool simpleAcoustic=hasAcoustic&&patch.experimentalMatrixFast&&!buses&&!nxActive&&
                          routeCount==0&&activeCount==0&&envCount==0;
      std::array<std::array<int,oscillatorCount>,layers> acousticLanes{};
      std::array<int,layers> acousticCount{};
      for(int k=0;k<layers&&simpleAcoustic;++k){
        const auto& p=patch.layer[k];
        if(modulated[k]||lfoCutoff[k]||lfoOsc[k]){simpleAcoustic=false;break;}
        for(int o=0;o<oscillatorCount;++o){
          const auto& x=prepared[k][o];
          if(!std::isfinite(x.level)){simpleAcoustic=false;break;}
          if(x.level>0){if(!p.acoustic[o]){simpleAcoustic=false;break;}acousticLanes[k][acousticCount[k]++]=o;}
        }
      }
      auto renderSimpleAcoustic=[&](Voice& a,const std::array<std::array<double,oscillatorCount>,layers>& pitch) noexcept {
        a.lfoFeedback={};
        const float gain=a.velocity*.12f*patch.master;
        for(int i=0;i<n;++i){
          float l=0,r=0;bool alive=false;
          for(int k=0;k<layers;++k){
            const auto& p=patch.layer[k];auto& e=a.env[k];
            a.filterEnv[k].tickPrepared(filterEnvelopes[k]);
            const float env=patch.experimentalEnv?e.tickPrepared(envelopes[k]):e.tick(p,sr);
            if(e.stage==Env::off)continue;
            alive=true;
            float x=0,xR=0;
            if(p.acoustic[0])a.acousticHistory=true;
            for(int j=0;j<acousticCount[k];++j){
              const int o=acousticLanes[k][j];const auto& base=prepared[k][o];auto& voice=a.acousticVoice[k][o];
              a.acousticHistory=true;
              if(voice.bank!=p.acoustic[o])voice.select(*p.acoustic[o],a.note,std::clamp(int(std::lround(a.velocity*127)),1,127),sr,a.acousticReleased,nullptr,a.velocity);
              float sl=0,srOut=0;voice.next(sl,srOut,expressivePitch(a,k,o,pitch[k][o]),bend[a.channel],cc1Received[a.channel]?midiTables[0][a.channel][1]*127.f:-1.f);
              if(base.drive>0){const float d=1.f+12.f*base.drive,norm=acousticDriveNorm[k][o];sl=std::tanh(d*sl)/norm;srOut=std::tanh(d*srOut)/norm;}
              sl*=base.level;srOut*=base.level;applyAcoustic(a,k,o,sl,srOut);
              if(o==0){x=sl;xR=srOut;}else{x+=sl;xR+=srOut;}
            }
            a.phase[k]=a.hybrid[k][0].phase[0];
            auto filterChannel=[&](float input,float& low,auto& states){
              low+=alpha[k]*(input-low);
              float f=p.filter1.model==0?low:states[0].tick(input,filters[k][0]);
              if(p.filter2.model!=1){float second=states[1].tick(p.filterParallel?input:f,filters[k][1]);f=p.filterParallel?std::lerp(f,second,p.filterMix):second;}
              return f;
            };
            const float filtered=filterChannel(x,a.low[k],a.filters[k]),filteredR=filterChannel(xR,a.lowR[k],a.filtersR[k]);
            const float sl=filtered*p.filterTrim*env*gl[k],srOut=filteredR*p.filterTrim*env*gr[k];
            l+=sl;r+=srOut;
          }
          if(!alive){a.active=false;break;}
          left[i]+=l*gain;right[i]+=r*gain;
        }
      };
      auto renderSimpleAnalog=[&](Voice& a,const std::array<double,layers>& dt) noexcept {
        struct Lane {
          double phase,base,sync,mod,modStep;
          float last=0;
          bool direct=false,rendered=false;
        };
        std::array<Lane,layers> lane{};
        a.lfoFeedback={};
        const float gain=a.velocity*.12f*patch.master;
        for(int i=0;i<n;++i){
          float l=0,r=0;bool alive=false;
          for(int k=0;k<layers;++k){
            const auto& p=patch.layer[k];auto& e=a.env[k];auto& z=lane[k];
            a.filterEnv[k].tickPrepared(filterEnvelopes[k]);
            const float env=patch.experimentalEnv?e.tickPrepared(envelopes[k]):e.tick(p,sr);
            if(e.stage==Env::off)continue;
            alive=true;
            if(!z.rendered){
              const auto& o=prepared[k][0];auto& h=a.hybrid[k][0];
              z.direct=legacy(o);
              z.phase=z.direct?a.phase[k]:h.phase[0];
              z.base=z.direct?dt[k]:cachedBase(h,o,dt[k]);
              z.sync=h.syncPhase;z.mod=h.mod[0];z.modStep=std::min(.45,z.base*double(o.ratio));
              z.rendered=true;
            }
            float x=analog(p.wave,z.phase,z.base);
            // Legacy unity gain deliberately leaves the sync and modulator clocks alone.
            if(z.direct){
              z.phase+=dt[k];if(z.phase>=1.)z.phase-=1.;
            }else{
              z.sync+=dt[k];if(z.sync>=1.)z.sync-=1.;
              z.phase=wrap(z.phase+z.base);z.mod=wrap(z.mod+z.modStep);
              x=(0.f+x)*p.osc[0].level;
            }
            z.last=x;
            a.low[k]+=alpha[k]*(x-a.low[k]);a.lowR[k]+=alpha[k]*(x-a.lowR[k]);
            const float sl=a.low[k]*p.filterTrim*env*gl[k],srOut=a.lowR[k]*p.filterTrim*env*gr[k];
            l+=sl;r+=srOut;
          }
          if(!alive){a.active=false;break;}
          left[i]+=l*gain;right[i]+=r*gain;
        }
        // A subsequent mode change needs the final audible sample and the exact clocks.
        // An envelope may have ended before this range produced a single sample.
        for(int k=0;k<layers;++k)if(lane[k].rendered){
          auto& h=a.hybrid[k][0];const auto& z=lane[k];
          a.phase[k]=h.phase[0]=z.phase;h.syncPhase=z.sync;h.mod[0]=z.mod;
          h.observeMode(prepared[k][0],sources[k][0],z.last,z.last);
        }
      };
      // Shared values have no voice-dependent state. Keep the original path for A/B and oversized host blocks.
      constexpr int sharedCapacity=1024;const bool shared=patch.experimentalNexusShared&&n<=sharedCapacity;
      std::array<std::array<float,4>,sharedCapacity> sharedGains;std::array<std::array<float,2>,sharedCapacity> sharedXY;
      std::array<std::array<float,sharedCapacity>,lfoCount> sharedLfo;
      if(shared&&nxActive){auto motion=nexusMotion;for(int i=0;i<n;++i){motion.tick(nxTarget[0],nxTarget[1],patch.nexus.enabled?1.f:0.f,nxStep);sharedXY[i]={motion.x,motion.y};sharedGains[i]=motion.mix>0?motion.weights(patch.nexus.power):std::array<float,4>{1,1,1,1};}}
      if(shared)for(int j=0;j<activeCount;++j){int idx=activeLfo[j];const auto& source=patch.lfo[idx];if(source.mode==0)continue;auto raw=source;raw.depth=1;raw.polarity=0;const double base=source.mode==2&&patch.transportValid&&source.division>0?patch.ppq*lfoHz(source,patch.bpm)*60/std::clamp(patch.bpm,20.,400.):freeCycles[idx];for(int i=0;i<n;++i)sharedLfo[idx][i]=lfoAt(raw,base+i*lfoStep[idx]);}
      for(int voiceIndex=std::max(0,first);voiceIndex<std::min(voices,last);++voiceIndex){
        auto& a=v[size_t(voiceIndex)];if(!a.active)continue;
        auto nx=nexusMotion;
        std::array<float,matrixCount> staticValues;std::array<bool,matrixCount> staticRoute{};if(shared)for(int j=0;j<routeCount;++j){int ri=routes[j];const auto& m=patch.matrix[ri];if(m.source<21||m.source>162||smoothStep[ri]>0)continue;float raw=0;if(m.source==21)raw=a.velocity;else if(m.source==22)raw=std::clamp(a.note/127.f,0.f,1.f);else if(m.source==23)raw=midiTables[0][a.channel][1];else if(m.source==24)raw=channelPressure[a.channel];else if(m.source==25)raw=midiTables[1][a.channel][std::clamp(a.note,0,127)];else if(m.source==26)raw=std::clamp(.5f+bend[a.channel]*.25f,0.f,1.f);else if(m.source<=154)raw=midiTables[0][a.channel][m.source-27];else raw=patch.macros[m.source-155];staticRoute[ri]=true;staticValues[ri]=matrixValue(raw,m);a.routeInit[ri]=false;}
        a.lfoPhaseView.fill(-1);if(routeCount==0){a.routeView.fill(0.f);a.routeInit.fill(false);}else for(int ri=0;ri<matrixCount;++ri)if(!validRoute(patch.matrix[ri])){a.routeView[ri]=0;a.routeInit[ri]=false;}
        std::array<double,layers> dt{};
        for(int k=0;k<layers;++k)dt[k]=std::clamp(440.*std::exp2((a.note-69+patch.layer[k].tune+bend[a.channel])/12.)/sr,0.,.45);
        if(a.acousticHistory){for(int k=0;k<layers;++k)for(int o=0;o<oscillatorCount;++o)if(!patch.layer[k].acoustic[o]&&a.acousticVoice[k][o].bank){a.acousticVoice[k][o].reset();}a.acousticHistory=hasAcoustic;}
        std::array<std::array<double,oscillatorCount>,layers> acousticPitch{};
        if(hasAcoustic)for(int k=0;k<layers;++k)for(int o=0;o<oscillatorCount;++o)if(patch.layer[k].acoustic[o])acousticPitch[k][o]=std::exp2(std::clamp(double(patch.layer[k].tune+prepared[k][o].tune+bend[a.channel])/12.,-8.,8.));
        if(hasAcoustic)for(int k=0;k<layers;++k)for(int o=0;o<oscillatorCount;++o)if(patch.layer[k].acoustic[o])response[k][o]=acousticResponse(prepared[k][o].acousticTrim,prepared[k][o].acousticDynamics,a.velocity);
        if(simpleAcoustic){renderSimpleAcoustic(a,acousticPitch);continue;}
        if(simpleAnalog&&std::all_of(a.hybrid.begin(),a.hybrid.end(),[](const auto& row){return row[0].modeStable(OscMode::analog);})){
          renderSimpleAnalog(a,dt);
          continue;
        }
        auto voiceFilters=filters;auto voiceAlpha=alpha;std::array<float,layers> lastRatio{},lastRatioB{},lastResA{},lastResB{};lastResA.fill(-1);lastResB.fill(-1);
        constexpr int tileSize=32;
        std::array<std::array<std::array<float,tileSize>,oscillatorCount>,layers> tile{};
        for(int offset=0;offset<n&&a.active;offset+=tileSize){
          int count=std::min(tileSize,n-offset);
          std::array<std::array<bool,oscillatorCount>,layers> tiled{};
          if(patch.experimentalTiled&&patch.experimentalGrouped){
            for(int k=0;k<layers;++k){
              // Release can end mid-tile. Keep that path sample accurate.
              auto stage=a.env[k].stage;
              if(stage==Env::release||stage==Env::off||lfoOsc[k])continue;
              for(int o=0;o<oscillatorCount;++o)if(!patch.layer[k].acoustic[o]&&canGroupTable(prepared[k][o])&&prepared[k][o].level>0&&a.hybrid[k][o].modeStable(prepared[k][o].mode)){
                tiled[k][o]=true;renderTableTile(a.hybrid[k][o],prepared[k][o],dt[k],tile[k][o].data(),count);
              }
            }
          }
          for(int j=0;j<count;++j){
          int i=offset+j;
          float l=0,r=0;bool alive=false;std::array<float,4> nxGain{1,1,1,1};if(nxActive){if(shared){nx.x=sharedXY[i][0];nx.y=sharedXY[i][1];nxGain=sharedGains[i];}else{nx.tick(nxTarget[0],nxTarget[1],patch.nexus.enabled?1.f:0.f,nxStep);if(nx.mix>0)nxGain=nx.weights(patch.nexus.power);}}
          std::array<std::array<float,matrixDestCount>,layers> modulation{};std::array<float,21> rawValues{};std::array<std::array<std::array<float,6>,oscillatorCount>,layers> oscMod;for(int k=0;k<layers;++k)if(individualOsc[k])oscMod[k]={};std::array<float,lfoCount> nextFeedback{};
          for(int jLfo=0;jLfo<activeCount;++jLfo){int idx=activeLfo[jLfo];const auto& source=patch.lfo[idx];auto raw=source;raw.depth=1;raw.polarity=0;float value;if(source.mode==0){if(i==n-1)a.lfoPhaseView[idx]=float(a.lfo[idx].phase);value=a.lfo[idx].tick(raw,lfoStep[idx]);}else{if(shared&&i!=n-1)value=sharedLfo[idx][i];else{double cycles=freeCycles[idx]+i*lfoStep[idx];if(source.mode==2&&patch.transportValid&&source.division>0)cycles=patch.ppq*lfoHz(source,patch.bpm)*60/std::clamp(patch.bpm,20.,400.)+i*lfoStep[idx];if(i==n-1)a.lfoPhaseView[idx]=float(cycles-std::floor(cycles));value=shared?sharedLfo[idx][i]:lfoAt(raw,cycles);}}value=std::clamp(value*std::clamp(1.f+a.lfoFeedback[idx],0.f,2.f),-1.f,1.f);rawValues[idx+1]=.5f+.5f*value;value=(source.polarity?rawValues[idx+1]:value)*source.depth;if(source.destination>0&&source.destination<=8){const int first=source.layer==0?0:(source.layer>0&&source.layer<=layers?source.layer-1:layers);const int end=source.layer==0?layers:(source.layer>0&&source.layer<=layers?source.layer:layers);for(int k=first;k<end;++k)modulation[k][source.destination-1]+=value;}}
          for(int jEnv=0;jEnv<envCount;++jEnv){int idx=activeEnv[jEnv];const auto& source=patch.modEnv[idx];float value=a.modEnv[idx].tick(envPlans[idx],a.velocity);rawValues[9+idx]=value;if(source.destination>0&&source.destination<=8){const int first=source.layer==0?0:(source.layer>0&&source.layer<=layers?source.layer-1:layers);const int end=source.layer==0?layers:(source.layer>0&&source.layer<=layers?source.layer:layers);for(int k=first;k<end;++k)modulation[k][source.destination-1]+=value*source.depth;}}
          for(int route=0;route<routeCount;++route){int ri=routes[route];const auto& m=patch.matrix[ri];float value;if(staticRoute[ri])value=staticValues[ri];else{float raw=0;
            if(m.source<=20)raw=rawValues[m.source];else if(m.source==21)raw=a.velocity;else if(m.source==22)raw=std::clamp(a.note/127.f,0.f,1.f);else if(m.source==23)raw=midiTables[0][a.channel][1];else if(m.source==24)raw=channelPressure[a.channel];else if(m.source==25)raw=midiTables[1][a.channel][std::clamp(a.note,0,127)];else if(m.source==26)raw=std::clamp(.5f+bend[a.channel]*.25f,0.f,1.f);else if(m.source<=154)raw=midiTables[0][a.channel][m.source-27];else if(m.source<=162)raw=patch.macros[m.source-155];else raw=m.source==163?nx.x:nx.y;
            if(smoothStep[ri]>0){if(!a.routeInit[ri]){a.routeSmooth[ri]=raw;a.routeInit[ri]=true;}else a.routeSmooth[ri]+=smoothStep[ri]*(raw-a.routeSmooth[ri]);raw=a.routeSmooth[ri];}else a.routeInit[ri]=false;
            value=matrixValue(raw,m);}a.routeView[ri]=value;if(m.destination>=13){nextFeedback[m.destination-13]+=value;continue;}const int firstLayer=layerFirst[ri],endLayer=layerEnd[ri];for(int k=firstLayer;k<endLayer;++k){if(m.oscillator>0&&m.destination>=5&&m.destination<=10)oscMod[k][m.oscillator-1][m.destination-5]+=value;else modulation[k][m.destination-1]+=value;}
          }
          a.lfoFeedback=nextFeedback;
          for(int k=0;k<layers;++k){
            const auto& p=patch.layer[k];auto& e=a.env[k];
            float fe=a.filterEnv[k].tickPrepared(filterEnvelopes[k]);
            if((modulated[k]||lfoCutoff[k])&&(i%16==0)){float oct=p.filterKey*(a.note-60)/12.f+p.filterVelocity*(a.velocity-.5f)*4.f+p.filterDepth*fe;auto fa=p.filter1,fb=p.filter2;float ratio=std::exp2(std::clamp(oct+2*modulation[k][0],-10.f,10.f)),ratioB=std::exp2(std::clamp(oct+2*modulation[k][1],-10.f,10.f));fa.resonance=std::clamp(fa.resonance+modulation[k][10],0.f,1.f);fb.resonance=std::clamp(fb.resonance+modulation[k][11],0.f,1.f);if(ratio!=lastRatio[k]||fa.resonance!=lastResA[k]){lastRatio[k]=ratio;lastResA[k]=fa.resonance;fa.cutoff=p.cutoff*ratio;voiceFilters[k][0]=FilterPlan(fa,sr);voiceAlpha[k]=voiceFilters[k][0].legacyAlpha;}if(ratioB!=lastRatioB[k]||fb.resonance!=lastResB[k]){lastRatioB[k]=ratioB;lastResB[k]=fb.resonance;fb.cutoff*=ratioB;voiceFilters[k][1]=FilterPlan(fb,sr);}}
            float env=patch.experimentalEnv?e.tickPrepared(envelopes[k]):e.tick(p,sr);alive|=e.stage!=Env::off;
            if(e.stage==Env::off)continue;
            float x=0,xR=0;
            double pitchDt=dt[k];if(modulation[k][4]!=0)pitchDt=std::clamp(pitchDt*std::exp2(std::clamp(double(modulation[k][4]),-4.,4.)),0.,.45);
            auto pitchFor=[&](int o){float v=individualOsc[k]?oscMod[k][o][0]:0.f;return v==0?pitchDt:std::clamp(dt[k]*std::exp2(std::clamp(double(modulation[k][4]+v),-4.,4.)),0.,.45);};
            auto renderOsc=[&](int o,float& right){const auto& base=prepared[k][o];if(auto* bank=p.acoustic[o]){a.acousticHistory=true;if(base.level<=0){right=0;return 0.f;}auto& voice=a.acousticVoice[k][o];if(voice.bank!=bank)voice.select(*bank,a.note,std::clamp(int(std::lround(a.velocity*127)),1,127),sr,a.acousticReleased,nullptr,a.velocity);float left=0;double ratio=acousticPitch[k][o];if(lfoOsc[k])ratio*=std::exp2(std::clamp(double(modulation[k][4]+(individualOsc[k]?oscMod[k][o][0]:0.f)),-4.,4.));voice.next(left,right,expressivePitch(a,k,o,ratio),bend[a.channel],cc1Received[a.channel]?midiTables[0][a.channel][1]*127.f:-1.f);if(base.drive>0){const float d=1.f+12.f*base.drive,norm=acousticDriveNorm[k][o];left=std::tanh(d*left)/norm;right=std::tanh(d*right)/norm;}right*=base.level;left*=base.level;applyAcoustic(a,k,o,left,right);return left;}if(tiled[k][o]){right=tile[k][o][j];a.hybrid[k][o].observeMode(base,sources[k][o],right,right);return right;}
              // No active oscillator modulation: preserve the exact prepared pitch and oscillator state.
              if(!lfoOsc[k])return renderHybrid(a.hybrid[k][o],base,sources[k][o],dt[k],sr,analog,patch.bpm,&right);
              auto mod=[&](int d){return modulation[k][d]+(individualOsc[k]?oscMod[k][o][d-4]:0.f);};
              double localPitch=pitchFor(o);
              if(((base.mode==OscMode::fm||base.mode==OscMode::am)&&(mod(8)!=0||mod(9)!=0))||(base.mode==OscMode::wavetable&&mod(5)!=0)||(base.mode==OscMode::granular&&(mod(6)!=0||mod(7)!=0))){
                auto m=base;if(m.mode==OscMode::fm||m.mode==OscMode::am){m.depth=std::clamp(m.depth+mod(8),0.f,1.f);m.ratio=std::clamp(m.ratio*std::exp2(std::clamp(mod(9),-3.f,3.f)),.125f,16.f);}else if(m.mode==OscMode::wavetable)m.morph=std::clamp(m.morph+mod(5)*.5f,0.f,1.f);
                else {m.grain.position=std::clamp(m.grain.position+mod(6)*.5f,0.f,1.f);m.grain.density=std::clamp(m.grain.density*std::exp2(std::clamp(mod(7),-3.f,3.f)),1.f,80.f);}
                return renderHybrid(a.hybrid[k][o],m,sources[k][o],localPitch,sr,analog,patch.bpm,&right);
              }
              return renderHybrid(a.hybrid[k][o],base,sources[k][o],localPitch,sr,analog,patch.bpm,&right);
            };
            if(!p.acoustic[0]&&legacy(p.osc[0])&&a.hybrid[k][0].modeStable(OscMode::analog)){
              double localPitch=pitchFor(0);x=analog(p.wave,a.phase[k],localPitch);xR=x;
              a.phase[k]+=localPitch;if(a.phase[k]>=1)a.phase[k]-=1;
              a.hybrid[k][0].phase[0]=a.phase[k];a.hybrid[k][0].observeMode(prepared[k][0],sources[k][0],x,x);
            }else{
              x=renderOsc(0,xR);
              a.phase[k]=a.hybrid[k][0].phase[0];
            }
            for(int o=1;o<oscillatorCount;++o)if(p.osc[o].level>0)
              {float right=0;x+=renderOsc(o,right);xR+=right;}
            auto filterChannel=[&](float input,float& low,auto& states){low+=voiceAlpha[k]*(input-low);float f=p.filter1.model==0?low:states[0].tick(input,voiceFilters[k][0]);if(p.filter2.model!=1){float second=states[1].tick(p.filterParallel?input:f,voiceFilters[k][1]);f=p.filterParallel?std::lerp(f,second,p.filterMix):second;}return f;};
            float filtered=filterChannel(x,a.low[k],a.filters[k]),filteredR=filterChannel(xR,a.lowR[k],a.filtersR[k]);
            float s=filtered*p.filterTrim*env,sR=filteredR*p.filterTrim*env;if(nxActive){s*=nxGain[k];sR*=nxGain[k];}if(modulation[k][2]!=0){float gain=std::clamp(1.f+modulation[k][2],0.f,2.f);s*=gain;sR*=gain;}if(modulation[k][3]!=0){double angle=(std::clamp(p.pan+modulation[k][3],-1.f,1.f)+1)*pi*.25;float gain=p.enabled?p.gain:0.f;float sl=s*gain*float(std::cos(angle)),srOut=sR*gain*float(std::sin(angle));if(buses){float g=a.velocity*.12f*patch.master;buses[2*k][i]+=sl*g;buses[2*k+1][i]+=srOut*g;}else{l+=sl;r+=srOut;}}else{float sl=s*gl[k],srOut=sR*gr[k];if(buses){float g=a.velocity*.12f*patch.master;buses[2*k][i]+=sl*g;buses[2*k+1][i]+=srOut*g;}else{l+=sl;r+=srOut;}}
          }
          if(!alive){a.active=false;break;}
          const float g=a.velocity*.12f*patch.master;left[i]+=l*g;right[i]+=r*g;
          }
        }
      }
      if(hasAcoustic)for(int k=0;k<layers;++k)for(int o=0;o<oscillatorCount;++o){auto& p=acousticPeaks[k][o];float old=p.load(std::memory_order_relaxed);while(old<peak[k][o]&&!p.compare_exchange_weak(old,peak[k][o],std::memory_order_relaxed)){}}
    }
};
}
