#pragma once
// Compiled only by the optional JUCE physical-device QA executable.
#include <juce_audio_utils/juce_audio_utils.h>
#include "OmnisourceDeviceQualification.h"
#include <atomic>

namespace cosmos::qa {
struct PhysicalDeviceCase {
    DeviceQualification timing{};
    int actualRate=0,actualBlock=0,xrunsBefore=-1,xrunsAfter=-1;
    bool correctFormat=false,finiteEnergy=false,deviceStable=false;
    std::string deviceType,deviceName,status="not_run";
};
inline void listPhysicalDevices(juce::AudioDeviceManager& manager){
    for(auto* type:manager.getAvailableDeviceTypes()){
        type->scanForDevices();
        for(auto& name:type->getDeviceNames(false))
            std::cout<<type->getTypeName().toStdString()<<'\t'<<name.toStdString()<<'\n';
    }
}
class OmnisourceDeviceCallback final: public juce::AudioIODeviceCallback {
    using Clock=std::chrono::steady_clock;
    std::array<std::unique_ptr<Engine>,8> engines;
    std::array<Patch,8> patches;
    std::array<float,1024> l{},r{};
    std::array<double,8> energy{};
    bool finite=true;
    std::atomic<bool> complete{false},failed{false},started{false},primed{false},armed{false};
public:
    DeviceQualification timing;
    OmnisourceDeviceCallback(const omnisource::LoadedInstrument& bank,int rate,int block,int seconds,bool reference)
        :timing{rate,block,rate*seconds/block}{
        for(int j=0;j<8;++j){
            engines[j]=std::make_unique<Engine>(false);engines[j]->prepareDry(rate);
            auto& p=patches[j];p.master=1;p.experimentalMatrixFast=!reference;
            for(auto& x:p.layer){x.enabled=false;x.gain=0;x.osc[0].level=0;}
            auto& layer=p.layer[0];layer.enabled=true;layer.gain=1;layer.attack=.001f;layer.decay=.01f;layer.sustain=1;layer.release=.01f;
            layer.filter1.model=layer.filter2.model=1;layer.osc[0].mode=OscMode::sample;layer.osc[0].level=1;layer.acoustic[0]=&bank;
            for(int n=0;n<4;++n)engines[j]->noteOn(n,60+j,1);
        }
    }
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override{
        if(started.exchange(true)||!device||std::abs(device->getCurrentSampleRate()-timing.requestedRate)>.01||
           device->getCurrentBufferSizeSamples()!=timing.requestedBlock)failed.store(true);
    }
    void audioDeviceStopped() override{if(!complete.load())failed.store(true);}
    void audioDeviceError(const juce::String&) override{failed.store(true);}
    void audioDeviceIOCallbackWithContext(const float* const*,int,float* const* outputs,int channels,int frames,
            const juce::AudioIODeviceCallbackContext& context) override{
        auto begin=Clock::now();
        for(int c=0;c<channels;++c)if(outputs[c])std::fill_n(outputs[c],frames,0.f);
        if(complete.load(std::memory_order_relaxed)||failed.load(std::memory_order_relaxed))return;
        if(frames!=timing.requestedBlock||frames<=0||frames>int(l.size())||channels<2||!outputs[0]||!outputs[1]){
            ++timing.invalidBlocks;failed.store(true);return;
        }
        primed.store(true,std::memory_order_release);
        if(!armed.load(std::memory_order_acquire))return;
        timing.observeArrival(uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(begin.time_since_epoch()).count()));
        if(context.hostTimeNs)timing.observeTimestamp(*context.hostTimeNs);
        for(int j=0;j<8;++j){
            std::fill_n(l.data(),frames,0.f);std::fill_n(r.data(),frames,0.f);
            engines[j]->renderSynth(l.data(),r.data(),frames,patches[j]);
            for(int n=0;n<frames;++n){
                const bool ok=std::isfinite(l[n])&&std::isfinite(r[n]);finite&=ok;
                if(ok){energy[j]+=double(l[n])*l[n]+double(r[n])*r[n];
                    // Quiet monitor level; testing actual output, not microphone input.
                    outputs[0][n]+=l[n]*.02f;outputs[1][n]+=r[n]*.02f;}
            }
        }
        timing.observeBlock(frames,std::chrono::duration<double,std::micro>(Clock::now()-begin).count());
        if(timing.callbacks>=timing.expectedCallbacks)complete.store(true,std::memory_order_release);
    }
    bool ready()const noexcept{return primed.load(std::memory_order_acquire);}
    void arm()noexcept{armed.store(true,std::memory_order_release);}
    bool done()const noexcept{return complete.load(std::memory_order_acquire)||failed.load();}
    bool stable()const noexcept{return complete.load()&&!failed.load();}
    bool validEnergy()const noexcept{for(auto e:energy)if(!(e>0))return false;return finite;}
};
inline PhysicalDeviceCase runPhysicalDeviceCase(const omnisource::LoadedInstrument& bank,int rate,int block,int seconds,
          const std::string& typeName,const std::string& deviceName,bool reference){
    PhysicalDeviceCase out;out.timing={rate,block,rate*seconds/block};
    juce::AudioDeviceManager manager; // enumeration only, not the timed callback
    std::unique_ptr<juce::AudioIODevice> device;
    // Open the chosen native device directly, not the manager's mixing
    // callback. No microphone, no persistent device settings or fallback
    // to a different requested format.
    for(auto* type:manager.getAvailableDeviceTypes()){
        if(!typeName.empty()&&type->getTypeName().toStdString()!=typeName)continue;
        type->scanForDevices();auto names=type->getDeviceNames(false);int index=-1;
        if(!deviceName.empty()){
            index=names.indexOf(juce::String::fromUTF8(deviceName.c_str()));
        }else{
            index=type->getDefaultDeviceIndex(false);
        }
        if(index<0||index>=names.size())continue;
        out.deviceType=type->getTypeName().toStdString();out.deviceName=names[index].toStdString();
        device.reset(type->createDevice(names[index],juce::String{}));
        break;
    }
    if(!device){out.status="device_unavailable";return out;}
    juce::BigInteger inputs,outputs;outputs.setRange(0,2,true);
    auto error=device->open(inputs,outputs,rate,block);
    if(error.isNotEmpty()){out.status="requested_format_unavailable";device->close();return out;}
    struct DeviceCloser{juce::AudioIODevice& d;~DeviceCloser(){d.close();}} closer{*device};
    out.actualRate=int(std::lround(device->getCurrentSampleRate()));out.actualBlock=device->getCurrentBufferSizeSamples();
    out.correctFormat=std::abs(device->getCurrentSampleRate()-rate)<.01&&out.actualBlock==block&&device->getActiveOutputChannels().countNumberOfSetBits()>=2;
    if(!out.correctFormat){out.status="format_mismatch";return out;}
    OmnisourceDeviceCallback callback(bank,rate,block,seconds,reference);
    device->start(&callback);
    auto warmDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!callback.ready()&&!callback.done()&&std::chrono::steady_clock::now()<warmDeadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));
    if(!callback.ready()||callback.done()||!device->isPlaying()){device->stop();out.timing=callback.timing;out.status="device_start_failed";return out;}
    // Snapshot while the device is playing; -1 is unsupported, not zero.
    out.xrunsBefore=device->getXRunCount();callback.arm();
    auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(seconds+10);
    while(!callback.done()&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));
    out.xrunsAfter=device->getXRunCount();
    const bool playing=device->isPlaying();
    const bool sameFormat=std::abs(device->getCurrentSampleRate()-rate)<.01&&device->getCurrentBufferSizeSamples()==block;
    device->stop(); // stop is synchronous: callback ownership has ended
    out.timing=callback.timing;out.finiteEnergy=callback.validEnergy();out.deviceStable=callback.stable()&&playing&&sameFormat;
    out.status=out.deviceStable?"completed":"device_stopped_or_timeout";
    return out;
}
inline std::string csvQuote(std::string s){
    std::string q="\"";for(char c:s){if(c=='"')q+='"';q+=c;}return q+'"';
}
}
