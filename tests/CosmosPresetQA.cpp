#include <juce_audio_utils/juce_audio_utils.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#include <cmath>
#include <memory>
#include <cstdint>
#include <algorithm>
#include <chrono>
#include <array>
#include "../Source/FactoryPresetGain.h"
#include "../Source/FactoryPresetDesignGain.h"

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
void cosmosSetLegacyPresetQA(juce::AudioProcessor&,bool);
void cosmosSetReferenceDSP(juce::AudioProcessor&,bool);
bool cosmosTestMidiLearn(juce::AudioProcessor&);
bool cosmosTestOmnisourceRecall(juce::AudioProcessor&,juce::AudioProcessor&);
bool cosmosTestNativeOmnisource(juce::AudioProcessor&,juce::AudioProcessor&);
constexpr int block=128, blocks=375, frames=block*blocks;
constexpr double sr=48000.;
struct Render {std::vector<float> data;double rms=0;float peak=0;bool finite=true;};
Render render(juce::AudioProcessor& p,int notes=1,float velocity=.75f){
    p.releaseResources();p.prepareToPlay(sr,block);
    Render out;out.data.reserve(frames*2);double sum=0;
    juce::AudioBuffer<float> audio(2,block);
    for(int i=0;i<blocks;++i){
        juce::MidiBuffer midi;
        if(i==0)for(int j=0;j<notes;++j)midi.addEvent(juce::MidiMessage::noteOn(1,60+3*j,velocity),0);
        if(i==300)for(int j=0;j<notes;++j)midi.addEvent(juce::MidiMessage::noteOff(1,60+3*j),0);
        audio.clear();p.processBlock(audio,midi);
        for(int j=0;j<block;++j)for(int ch=0;ch<2;++ch){
            float x=audio.getSample(ch,j);out.finite&=std::isfinite(x);out.peak=std::max(out.peak,std::abs(x));sum+=double(x)*x;out.data.push_back(x);
        }
    }
    out.rms=std::sqrt(sum/out.data.size());return out;
}
void u16(std::ostream& f,unsigned v){f.put(char(v&255));f.put(char((v>>8)&255));}
void u32(std::ostream& f,unsigned v){u16(f,v&65535);u16(f,v>>16);}
bool wav(const std::filesystem::path& path,const Render& r){
    std::ofstream f(path,std::ios::binary);
    unsigned size=unsigned(r.data.size()*2);
    f.write("RIFF",4);u32(f,36+size);f.write("WAVEfmt ",8);u32(f,16);u16(f,1);u16(f,2);u32(f,48000);u32(f,192000);u16(f,4);u16(f,16);f.write("data",4);u32(f,size);
    for(float x:r.data){auto n=std::int16_t(std::lround(std::clamp(std::isfinite(x)?x:0.f,-1.f,1.f)*32767));u16(f,std::uint16_t(n));}
    return bool(f);
}
// Measures the actual JUCE processor callback, not just the standalone DSP engine.
bool qualifyProcessor(juce::AudioProcessor& a,juce::AudioProcessor& b,juce::AudioProcessorParameter& ma,juce::AudioProcessorParameter& mb){
    std::ofstream report("cosmos-processor-qualification.csv");
    report<<"preset,sample_rate,block,voices,mean_budget_pct,p95_budget_pct,p99_budget_pct,max_budget_pct,misses,blocks,reference_rms_error,reference_peak_error,finite,dsp_pass,deadline_pass\n";
    bool all=true;
    for(int preset:{0,15,50,100,115,150,199})for(double rate:{44100.,48000.,96000.})for(int n:{64,128,512})for(int notes:{1,8,32}){
        a.setCurrentProgram(preset);juce::MemoryBlock state;a.getStateInformation(state);b.setStateInformation(state.getData(),int(state.getSize()));
        a.releaseResources();b.releaseResources();a.prepareToPlay(rate,n);b.prepareToPlay(rate,n);
        juce::AudioBuffer<float> x(2,n),y(2,n);juce::MidiBuffer mx,my;
        mx.ensureSize(4096);my.ensureSize(4096);
        const int count=std::max(32,int(rate*.25/n));
        std::vector<double> times;times.reserve(count);
        double sum=0,err=0,signal=0;float peak=0;int misses=0;bool finite=true;
        for(int i=0;i<count;++i){
            mx.clear();my.clear();
            if(i==0)for(int j=0;j<notes;++j)mx.addEvent(juce::MidiMessage::noteOn(1,40+j,.65f),j%std::min(n,13));
            if(i==count/4)mx.addEvent(juce::MidiMessage::pitchWheel(1,9300),n/3);
            if(i==count/2){ma.setValueNotifyingHost(.53f);mb.setValueNotifyingHost(.53f);mx.addEvent(juce::MidiMessage::controllerEvent(1,64,127),n/4);}
            if(i==count*3/4)for(int j=0;j<notes;++j)mx.addEvent(juce::MidiMessage::noteOff(1,40+j),j%std::min(n,13));
            if(i==count-2)mx.addEvent(juce::MidiMessage::controllerEvent(1,64,0),n/3);
            my.addEvents(mx,0,n,0);
            const auto start=std::chrono::steady_clock::now();a.processBlock(x,mx);
            const double budget=100.*std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count()*rate/n;
            times.push_back(budget);sum+=budget;misses+=budget>100.;
            b.processBlock(y,my);
            for(int ch=0;ch<2;++ch)for(int j=0;j<n;++j){
                float u=x.getSample(ch,j),v=y.getSample(ch,j);finite&=std::isfinite(u)&&std::isfinite(v);
                double delta=double(u)-v;err+=delta*delta;signal+=double(v)*v;peak=std::max(peak,std::abs(u-v));
            }
        }
        std::sort(times.begin(),times.end());
        auto p=[&](double f){return times[size_t(f*(times.size()-1))];};
        double relative=std::sqrt(err/std::max(signal,1e-20));
        bool pass=finite&&signal>1e-12&&peak<1e-4f&&relative<1e-4;
        report<<preset+1<<','<<rate<<','<<n<<','<<notes<<','<<sum/count<<','<<p(.95)<<','<<p(.99)<<','<<times.back()<<','<<misses<<','<<count<<','<<relative<<','<<peak<<','<<finite<<','<<pass<<','<<(misses==0)<<'\n';
        all&=pass;
        if(!pass)std::cerr<<"Processor qualification DSP mismatch: "<<preset+1<<" / "<<rate<<" / "<<n<<" / "<<notes<<'\n';
    }
    std::cout<<"Processor qualification matrix: 189 scenarios; DSP "<<(all?"passed":"FAILED")<<"; deadline outcomes in CSV (informational on shared runners)\n";
    return all&&bool(report);
}
bool cosmosTestImport(juce::AudioProcessor&,const juce::File&,bool);
bool cosmosTestMultiImports(juce::AudioProcessor&,const juce::File&,const juce::File&);
bool cosmosTestMemorySaturation(juce::AudioProcessor&,const juce::File&);
bool cosmosTestAssets(juce::AudioProcessor&,bool);
bool cosmosTestCache(juce::AudioProcessor&);
bool cosmosTestLayout(juce::AudioProcessor&,const juce::File&);
void be16(std::ostream& f,unsigned v){f.put(char((v>>8)&255));f.put(char(v&255));}
void be32(std::ostream& f,unsigned v){be16(f,v>>16);be16(f,v&65535);}
bool aiff(const std::filesystem::path& path,const Render& r){
    std::ofstream f(path,std::ios::binary);unsigned bytes=unsigned(r.data.size()*2);
    f.write("FORM",4);be32(f,46+bytes);f.write("AIFFCOMM",8);be32(f,18);be16(f,2);be32(f,unsigned(r.data.size()/2));be16(f,16);
    const unsigned char rate[]={0x40,0x0e,0xbb,0x80,0,0,0,0,0,0};f.write(reinterpret_cast<const char*>(rate),10);
    f.write("SSND",4);be32(f,bytes+8);be32(f,0);be32(f,0);
    for(float x:r.data)be16(f,std::uint16_t(std::int16_t(std::lround(std::clamp(x,-1.f,1.f)*32767))));
    return bool(f);
}
bool qualifyImports(){
    auto dir=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("cosmos-assets","",false);
    if(!dir.createDirectory())return false;
    auto file=dir.getChildFile("cycle.wav");Render cycle;cycle.data.resize(4096);
    for(int i=0;i<2048;++i)cycle.data[2*i]=cycle.data[2*i+1]=.5f*float(std::sin(6.283185307179586*i/2048.));
    bool ok=wav(std::filesystem::path(file.getFullPathName().toStdString()),cycle);
    auto p=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());cosmosSetLegacyPresetQA(*p,true);
    ok=ok&&cosmosTestImport(*p,file,false)&&cosmosTestImport(*p,file,true)&&cosmosTestAssets(*p,true);
    {
      auto contaminated=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());
      auto clean=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());
      bool resetOK=cosmosTestImport(*contaminated,file,false)&&cosmosTestImport(*contaminated,file,true)&&cosmosTestAssets(*contaminated,true);
      contaminated->setCurrentProgram(365);clean->setCurrentProgram(365);
      resetOK&=cosmosTestAssets(*contaminated,false);
      auto x=render(*contaminated),y=render(*clean);
      resetOK&=x.finite&&y.finite&&x.rms>=.031622&&std::abs(x.rms-y.rms)<1e-6&&std::abs(x.peak-y.peak)<1e-6;
      std::cout<<"Factory preset after personal WAV/table reset: "<<(resetOK?"passed":"FAILED")<<'\n';ok&=resetOK;
    }
    juce::MemoryBlock state;p->getStateInformation(state);
    auto restored=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());
    for(int i=0;i<12;++i){restored->setStateInformation(state.getData(),int(state.getSize()));ok=ok&&cosmosTestAssets(*restored,true)&&cosmosTestCache(*restored);}
    ok=ok&&!cosmosTestImport(*restored,dir.getChildFile("missing.wav"),true);
    ok=file.deleteFile()&&ok;
    restored->setStateInformation(state.getData(),int(state.getSize()));ok=ok&&cosmosTestAssets(*restored,false);
    auto af=dir.getChildFile("cycle.aiff");
    auto ai=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());
    ok=aiff(std::filesystem::path(af.getFullPathName().toStdString()),cycle)&&ok;
    ok=cosmosTestImport(*ai,af,false)&&ok;
    juce::MemoryBlock aiState;ai->getStateInformation(aiState);
    auto aiRestored=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());
    aiRestored->setStateInformation(aiState.getData(),int(aiState.getSize()));
    ok=cosmosTestImport(*aiRestored,af,false)&&ok;
    for(int i=0;i<2048;++i)cycle.data[2*i+1]=.3f*float(std::cos(6.283185307179586*3*i/2048.));bool fixture=wav(std::filesystem::path(file.getFullPathName().toStdString()),cycle)&&aiff(std::filesystem::path(af.getFullPathName().toStdString()),cycle);auto multi=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());bool multiOk=fixture&&cosmosTestMultiImports(*multi,file,af);ok=ok&&multiOk;std::cout<<"MULTI WAV/AIFF independent sources and audio: "<<(multiOk?"passed":"FAILED")<<'\n';
    // Real 16-bit stereo WAVs: 1,048,576 frames each, 8 MiB decoded float payload.
    bool saturationFixtures=true;
    {Render large;large.data.assign(2u*1048576u,.125f);auto first=dir.getChildFile("memory-0.wav");saturationFixtures=wav(std::filesystem::path(first.getFullPathName().toStdString()),large);for(int j=1;j<9;++j)saturationFixtures=first.copyFileTo(dir.getChildFile("memory-"+juce::String(j)+".wav"))&&saturationFixtures;}
    {auto stress=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());bool saturationOk=saturationFixtures&&cosmosTestMemorySaturation(*stress,dir);ok=ok&&saturationOk;std::cout<<"MULTI 64 MiB exact saturation, rejection, dedup and reclamation: "<<(saturationOk?"passed":"FAILED")<<'\n';}
    dir.deleteRecursively();
    std::cout<<"Personal WAV/AIFF/table import and repeated restore: "<<(ok?"passed":"FAILED")<<'\n';
    return ok;
}
bool cosmosTestMultiContinuity(juce::AudioProcessor&);
bool cosmosTestRealtimeEnduranceAH12(juce::AudioProcessor&);
#if JUCE_MAC
bool cosmosTestRealtimeMac(juce::AudioProcessor&);
#endif
int main(int argc,char** argv){
    juce::ScopedJuceInitialiser_GUI gui;
    if(argc==2&&std::string(argv[1])=="--ah12-realtime"){
        auto p=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());cosmosSetLegacyPresetQA(*p,true);
#if JUCE_MAC
        return cosmosTestRealtimeMac(*p)?0:1;
#else
        return cosmosTestRealtimeEnduranceAH12(*p)?0:1;
#endif
    }
    {
        auto p=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());cosmosSetLegacyPresetQA(*p,true);
        const bool ok=cosmosTestMultiContinuity(*p);
        std::cout<<"MULTI held notes, note-off and concurrent preset changes: "<<(ok?"passed":"FAILED")<<std::endl;
        if(!ok)return 1;
    }
    auto a=std::unique_ptr<juce::AudioProcessor>(createPluginFilter()),b=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());
    cosmosSetLegacyPresetQA(*a,true);cosmosSetLegacyPresetQA(*b,true);
    auto master=[](juce::AudioProcessor& p)->juce::AudioProcessorParameter*{
        for(auto* x:p.getParameters())if(auto* id=dynamic_cast<juce::AudioProcessorParameterWithID*>(x))if(id->paramID=="master")return x;
        return nullptr;
    };
    const bool sourceRecall=cosmosTestOmnisourceRecall(*a,*b);
    std::cout<<"OMNISOURCE 20 slot reference recall (not audio): "<<(sourceRecall?"passed":"FAILED")<<std::endl;
    if(!sourceRecall)return 1;
    const bool nativeSource=cosmosTestNativeOmnisource(*a,*b);
    std::cout<<"OMNISOURCE native and eight-part processBlock/project recall: "<<(nativeSource?"passed":"FAILED")<<std::endl;
    if(!nativeSource)return 1;
    cosmosSetReferenceDSP(*b,true);
    auto* ma=master(*a);auto* mb=master(*b);if(!ma||!mb||a->getNumPrograms()!=370||b->getNumPrograms()!=370)return 1;
    std::filesystem::create_directories("cosmos-preset-audio");
    std::filesystem::create_directories("cosmos-preset-dry-audio");
    std::ofstream report("cosmos-presets.csv");
    report<<"preset,name,rms,peak,finite,reference_state_max_error,automation_restored,passed\n";
    auto fxActive=[](juce::AudioProcessor& p){int count=0;for(int slot=1;slot<=8;++slot){bool enabled=false,kind=false,wet=false;auto prefix="fx5_"+juce::String(slot)+"_";for(auto* x:p.getParameters())if(auto* q=dynamic_cast<juce::AudioProcessorParameterWithID*>(x)){if(q->paramID==prefix+"enabled")enabled=q->getValue()>.5f;if(q->paramID==prefix+"type")kind=q->getValue()>0.f;if(q->paramID==prefix+"mix")wet=q->getValue()>0.f;}count+=enabled&&kind&&wet;}return count;};
    // Historical v0.5.5 audio has empty FX racks. Reset rack parameters only
    // on the QA processor; the production preset and wet artifact stay intact.
    auto resetRackParameters=[](juce::AudioProcessor& p){
        for(auto* param:p.getParameters())if(auto* q=dynamic_cast<juce::AudioProcessorParameterWithID*>(param)){
            for(int rack=1;rack<=5;++rack){
                if(q->paramID.startsWith("fx"+juce::String(rack)+"_")||q->paramID=="fxroute"+juce::String(rack)){
                    q->setValueNotifyingHost(q->getDefaultValue());break;
                }
            }
        }
    };
    auto gainParam=[](juce::AudioProcessor& p)->juce::RangedAudioParameter*{
        for(auto* x:p.getParameters())if(auto* q=dynamic_cast<juce::RangedAudioParameter*>(x))if(q->paramID=="presetGain")return q;
        return nullptr;
    };
    auto* ga=gainParam(*a);auto* gb=gainParam(*b);
    auto outputParam=[](juce::AudioProcessor& p,const char* key="factoryOutputGain")->juce::RangedAudioParameter*{
      for(auto* x:p.getParameters())if(auto* q=dynamic_cast<juce::RangedAudioParameter*>(x))if(q->paramID==key)return q;return nullptr;
    };
    auto* oa=outputParam(*a);auto* ob=outputParam(*b);auto* ba=outputParam(*a,"factoryBalance");auto* bb=outputParam(*b,"factoryBalance");if(!ga||!gb||!oa||!ob||!ba||!bb)return 1;
    std::ofstream outputReport("cosmos-preset-output-recovery.csv");
    outputReport<<"preset,baseline_rms,output_rms,output_peak,chord_peak,makeup_db,recall_error,passed\n";
    std::ofstream gainReport("cosmos-preset-gain-staging.csv");
    gainReport<<"preset,trim_db,old_rms,new_rms,new_peak,chord_peak,passed\n";
    std::ofstream designReport("cosmos-preset-sound-design.csv");
    designReport<<"preset,trim_db,raw_rms,raw_peak,new_rms,new_peak,chord_peak,legacy_rms,shape_difference,recall_error,passed\n";
    std::filesystem::create_directories("cosmos-preset-design-audio");
    const std::array<int,12> quiet={{232,233,240,243,244,245,250,251,252,258,259,260}};
    int failed=0;
    for(int i=0;i<a->getNumPrograms();++i){
        a->setCurrentProgram(i);
        const float db=ga->convertFrom0to1(ga->getValue());
        auto staged=render(*a);
        float chordPeak=0;bool chordOK=true;
        if(i%10==0||i==269){auto chord=render(*a,4,.95f);chordPeak=chord.peak;chordOK=chord.finite&&chord.peak<=1.f;}
        ga->setValueNotifyingHost(ga->getDefaultValue());auto original=render(*a);
        ga->setValueNotifyingHost(ga->convertTo0to1(db));
        const double ratio=staged.rms/std::max(original.rms,1e-20);
        const bool gainOK=std::abs(db-cosmos::factoryPresetGainDb[size_t(i)])<.051f&&staged.finite&&original.finite&&original.rms>1e-8
            &&ratio>=1.0&&ratio>=std::pow(10.,db/20.)*.90&&staged.peak<.5f&&chordOK;
        gainReport<<i+1<<','<<db<<','<<original.rms<<','<<staged.rms<<','<<staged.peak<<','<<chordPeak<<','<<gainOK<<'\n';
        if(!gainOK)std::cerr<<"Factory gain staging failed: "<<i+1<<" trim "<<db<<" ratio "<<ratio<<" peak "<<staged.peak<<'\n';
        ma->beginChangeGesture();ma->setValueNotifyingHost(.61f);ma->endChangeGesture();
        juce::MemoryBlock state;a->getStateInformation(state);
        b->setCurrentProgram((i+1)%370);b->setStateInformation(state.getData(),int(state.getSize()));
        auto r=render(*a),s=render(*b);float maxError=0;
        const bool sameSize=r.data.size()==s.data.size();if(sameSize)for(size_t j=0;j<r.data.size();++j)maxError=std::max(maxError,std::abs(r.data[j]-s.data[j]));
        bool restored=std::abs(mb->getValue()-.61f)<1e-5f&&b->getCurrentProgram()==i&&std::abs(gb->getValue()-ga->getValue())<1e-6f;
        bool ok=gainOK&&sameSize&&r.finite&&s.finite&&r.rms>1e-7&&r.peak<=1.00001f&&maxError<1e-4f&&restored&&fxActive(*a)>=2&&fxActive(*a)==fxActive(*b);
        auto name=std::to_string(i+1);name.insert(0,3-name.size(),'0');
        ok=wav(std::filesystem::path("cosmos-preset-audio")/(name+".wav"),r)&&ok;
        if(i<270){
            resetRackParameters(*a);ga->setValueNotifyingHost(ga->getDefaultValue());
            auto dry=render(*a);
            const bool dryOk=fxActive(*a)==0&&dry.finite&&dry.rms>1e-7&&dry.peak<=1.00001f
                &&wav(std::filesystem::path("cosmos-preset-dry-audio")/(name+".wav"),dry);
            if(!dryOk)std::cerr<<"Historical dry render failed: "<<i+1<<'\n';
            ok=ok&&dryOk;
        }
        report<<i+1<<",\""<<a->getProgramName(i).toStdString()<<"\","<<r.rms<<','<<r.peak<<','<<r.finite<<','<<maxError<<','<<restored<<','<<ok<<'\n';
        if(!ok){++failed;std::cerr<<"Preset "<<i+1<<" failed\n";}
        // The historical checks above must remain byte-compatible. Now exercise
        // the production recipe, including a real render and project recall.
        cosmosSetLegacyPresetQA(*a,false);cosmosSetLegacyPresetQA(*b,false);
        a->setCurrentProgram(i);const float designDb=ga->convertFrom0to1(ga->getValue());
        const float outputDb=oa->convertFrom0to1(oa->getValue());
        auto amplified=render(*a);auto amplifiedChord=render(*a,4,.95f);
        juce::MemoryBlock outputState;a->getStateInformation(outputState);b->setStateInformation(outputState.getData(),int(outputState.getSize()));auto amplifiedRecall=render(*b);
        float outputRecallError=0;for(size_t j=0;j<amplified.data.size();++j)outputRecallError=std::max(outputRecallError,std::abs(amplified.data[j]-amplifiedRecall.data[j]));
        // Retest the unchanged v1.2.4 calibration independently of the new output gain.
        const float balanceDb=ba->convertFrom0to1(ba->getValue());
        const bool balanceOK=balanceDb>=5.99f&&balanceDb<=14.01f&&std::abs(ba->getValue()-bb->getValue())<1.e-6f;
        ba->setValueNotifyingHost(ba->getDefaultValue());
        oa->setValueNotifyingHost(oa->getDefaultValue());
        auto designed=render(*a);
        const bool outputOK=std::abs(outputDb-10.f)<.051f&&amplified.finite&&amplifiedChord.finite&&amplifiedRecall.finite&&balanceOK&&amplified.rms>=.08f&&amplified.rms>=designed.rms*5.5&&designed.peak*std::pow(10.f,outputDb/20.f)<.51f&&amplified.peak<=.881f&&amplifiedChord.peak<=.881f&&outputRecallError<1e-4f&&std::abs(ob->getValue()-1.f*oa->convertTo0to1(outputDb))<1e-6f;
        outputReport<<i+1<<','<<designed.rms<<','<<amplified.rms<<','<<amplified.peak<<','<<amplifiedChord.peak<<','<<(outputDb+balanceDb)<<','<<outputRecallError<<','<<outputOK<<'\n';
        if(!outputOK){++failed;std::cerr<<"Factory output recovery failed: "<<i+1<<" RMS "<<amplified.rms<<" peak "<<amplified.peak<<" chord "<<amplifiedChord.peak<<" recall "<<outputRecallError<<'\n';}float designChord=0;bool chordFinite=true;
        if(i%10==0||i==269){auto chord=render(*a,4,.95f);designChord=chord.peak;chordFinite=chord.finite;}
        ga->setValueNotifyingHost(ga->getDefaultValue());auto raw=render(*a);
        ga->setValueNotifyingHost(ga->convertTo0to1(designDb));
        juce::MemoryBlock designedState;a->getStateInformation(designedState);
        b->setCurrentProgram((i+1)%370);b->setStateInformation(designedState.getData(),int(designedState.getSize()));auto recalled=render(*b);
        double xx=0,yy=0,xy=0;float recallError=0;
        for(size_t j=0;j<designed.data.size();++j){const double x=designed.data[j],y=r.data[j];xx+=x*x;yy+=y*y;xy+=x*y;recallError=std::max(recallError,std::abs(designed.data[j]-recalled.data[j]));}
        const double difference=1.-std::abs(xy)/std::sqrt(std::max(xx*yy,1e-30));
        const bool changed=i<200||i>=270||(i>=228&&i<260);
        const bool wasQuiet=std::find(quiet.begin(),quiet.end(),i+1)!=quiet.end();
        const bool designOk=designed.finite&&raw.finite&&recalled.finite&&chordFinite&&raw.rms>1e-8
            &&designed.rms>1e-7&&designed.peak<.5f&&designed.peak<=.159f&&designChord<=1.f
            &&std::abs(designDb-cosmos::factoryPresetDesignGainDb[size_t(i)])<.051f
            &&recallError<1e-4f&&fxActive(*a)>=2&&fxActive(*a)==fxActive(*b)
            &&std::abs(ga->getValue()-gb->getValue())<1e-6f
            &&(!changed||difference>1e-4)
            &&(!wasQuiet||(designed.rms>=.01&&designed.rms>r.rms))
            &&(!(i>=173&&i<=179)||designed.rms>=.01);
        designReport<<i+1<<','<<designDb<<','<<raw.rms<<','<<raw.peak<<','<<designed.rms<<','<<designed.peak<<','<<designChord<<','<<r.rms<<','<<difference<<','<<recallError<<','<<designOk<<'\n';
        if(!designOk||!wav(std::filesystem::path("cosmos-preset-design-audio")/(name+".wav"),designed)){++failed;std::cerr<<"Factory sound design failed: "<<i+1<<" rms "<<designed.rms<<" peak "<<designed.peak<<" difference "<<difference<<" recall "<<recallError<<'\n';}
        cosmosSetLegacyPresetQA(*a,true);cosmosSetLegacyPresetQA(*b,true);

    }
    // A nonempty rack is not enough: verify the actual processor output changes.
    for(int preset:{0,10,20,50,80}){
      a->setCurrentProgram(preset);auto wet=render(*a);
      for(auto* param:a->getParameters())if(auto* q=dynamic_cast<juce::AudioProcessorParameterWithID*>(param))if(q->paramID.startsWith("fx5_")&&q->paramID.endsWith("_enabled"))q->setValueNotifyingHost(0.f);
      auto dry=render(*a);double residual=0,energy=0;
      for(size_t j=0;j<wet.data.size();++j){double d=wet.data[j]-dry.data[j];residual+=d*d;energy+=double(dry.data[j])*dry.data[j];}
      if(!wet.finite||!dry.finite||energy<=1e-12||residual/energy<1e-5){++failed;std::cerr<<"Factory FX inaudible: "<<preset<<"\n";}
    }
    cosmosSetLegacyPresetQA(*a,false);
    for(int preset:{0,10,20,30,40,50,60,70,80,90,100,170,244,300}){
      a->setCurrentProgram(preset);auto wet=render(*a);
      resetRackParameters(*a);auto dry=render(*a);
      double residual=0,energy=0;
      for(size_t j=0;j<wet.data.size();++j){const double d=wet.data[j]-dry.data[j];residual+=d*d;energy+=double(dry.data[j])*dry.data[j];}
      if(!wet.finite||!dry.finite||energy<=1e-12||residual/energy<1e-5){++failed;std::cerr<<"Redesigned factory FX inaudible: "<<preset<<"\n";}
    }
    cosmosSetLegacyPresetQA(*a,true);
    // Schema 36 projects must not inherit the currently selected factory trim.
    a->setCurrentProgram(0);juce::MemoryBlock legacy;a->getStateInformation(legacy);
    auto legacyXml=juce::AudioProcessor::getXmlFromBinary(legacy.getData(),int(legacy.getSize()));
    if(!legacyXml)++failed;
    else {
        auto tree=juce::ValueTree::fromXml(*legacyXml);tree.setProperty("schema",36,nullptr);
        for(int j=tree.getNumChildren()-1;j>=0;--j)if(tree.getChild(j).getProperty("id").toString()=="presetGain")tree.removeChild(j,nullptr);
        if(auto xml=tree.createXml()){juce::AudioProcessor::copyXmlToBinary(*xml,legacy);cosmosSetLegacyPresetQA(*b,false);b->setCurrentProgram(141);b->setStateInformation(legacy.getData(),int(legacy.getSize()));if(gb->getValue()!=gb->getDefaultValue()||ob->getValue()!=ob->getDefaultValue())++failed;cosmosSetLegacyPresetQA(*b,true);}else ++failed;
    }
    std::cout<<370-failed<<"/370 presets passed automated DSP/state and FX checks\n";
    auto findParameter=[](juce::AudioProcessor& p,const juce::String& key)->juce::AudioProcessorParameter*{for(auto* x:p.getParameters())if(auto* id=dynamic_cast<juce::AudioProcessorParameterWithID*>(x))if(id->paramID==key)return x;return nullptr;};
    bool matrixRestored=true;a->setCurrentProgram(0);b->setCurrentProgram(0);
    const std::array<std::pair<const char*,float>,20> controls{{{"macro8",.71f},{"matrix64_enabled",1.f},{"matrix64_oscillator",.4f},{"matrix64_curve",1.f},{"matrix64_smoothing",.35f},{"modenv12_freeEnabled",1.f},{"modenv12_freeCount",.5f},{"modenv12_freeY2",.73f},{"modenv12_freeCurve1",1.f},{"matrix64_point2",.83f},{"lfo8_phase",.4f},{"modenv12_freeX2",.6f},{"nexusEnabled",1.f},{"nexusX",.3f},{"nexusY",.8f},{"nexusMacroX",.5f},{"nexusCCY",.5f},{"morphEnabled",1.f},{"morphAmount",.4f},{"morphCurve",.5f}}};
    for(const auto& c:controls){auto* par=findParameter(*a,c.first);if(!par){matrixRestored=false;continue;}par->beginChangeGesture();par->setValueNotifyingHost(c.second);par->endChangeGesture();}
    juce::MemoryBlock matrixState;a->getStateInformation(matrixState);b->setStateInformation(matrixState.getData(),int(matrixState.getSize()));
    for(const auto& c:controls){auto* x=findParameter(*a,c.first);auto* y=findParameter(*b,c.first);matrixRestored&=x&&y&&std::abs(x->getValue()-y->getValue())<1e-6f;}
    std::cout<<"Macro and extended matrix state: "<<(matrixRestored?"passed":"FAILED")<<'\n';
    bool learned=cosmosTestMidiLearn(*a);std::cout<<"MIDI Learn processor CC: "<<(learned?"passed":"FAILED")<<'\n';

    bool fxRestored=true;a->setCurrentProgram(0);b->setCurrentProgram(0);
    const std::array<std::pair<const char*,float>,8> fxControls={{{"fx1_1_type",.8f},{"fx1_1_enabled",1.f},{"fx1_1_fftQuality",1.f},{"fx1_1_output",.42f},{"fx5_8_quality",1.f},{"fx5_8_cc",.5f},{"fx5_8_a",.35f},{"fxroute5",1.f}}};
    for(const auto& c:fxControls){auto* par=findParameter(*a,c.first);if(!par){fxRestored=false;continue;}par->beginChangeGesture();par->setValueNotifyingHost(c.second);par->endChangeGesture();}
    juce::MemoryBlock fxState;a->getStateInformation(fxState);b->setStateInformation(fxState.getData(),int(fxState.getSize()));
    for(const auto& c:fxControls){auto* x=findParameter(*a,c.first);auto* y=findParameter(*b,c.first);fxRestored&=x&&y&&std::abs(x->getValue()-y->getValue())<1e-6f;}
    a->setCurrentProgram(0);b->setCurrentProgram(0);std::cout<<"FX automation and state: "<<(fxRestored?"passed":"FAILED")<<'\n';
    const bool processorQualified=qualifyProcessor(*a,*b,*ma,*mb);
    bool qualified=matrixRestored&&learned&&fxRestored&&processorQualified;
    bool imported=qualifyImports();
    auto guiDir=juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-ui-qa");
    bool layout=guiDir.createDirectory().wasOk()&&cosmosTestLayout(*a,guiDir);
    std::cout<<"Editor geometry and fifty-four screenshots: "<<(layout?"passed":"FAILED")<<'\n';
    return failed||!report||!gainReport||!designReport||!qualified||!imported||!layout?1:0;
}
