#pragma once
#include <cstdint>
#include <cmath>

namespace cosmos::qa {
// Pure accounting, independent of JUCE and the audio driver. All observations
// are written by one audio callback owner and read only after it has stopped.
struct DeviceQualification {
    int requestedRate=0, requestedBlock=0, expectedCallbacks=0;
    int callbacks=0, invalidBlocks=0, overruns=0, timestampGaps=0, timestampInvalid=0, timestampCount=0;
    uint64_t previousTimestamp=0,firstArrival=0,lastArrival=0;
    int arrivalCount=0,arrivalGaps=0,arrivalInvalid=0;
    bool hasPreviousTimestamp=false;
    double maxCallbackUs=0, maxArrivalUs=0,maxCallbackIntervalUs=0;
    void observeArrival(uint64_t timestamp) noexcept {
        if(arrivalCount==0)firstArrival=timestamp;
        else if(timestamp<=lastArrival)++arrivalInvalid;
        else {const double us=double(timestamp-lastArrival)*.001;if(us>maxCallbackIntervalUs)maxCallbackIntervalUs=us;
            if(us>1.5*requestedBlock*1000000./requestedRate)++arrivalGaps;}
        lastArrival=timestamp;++arrivalCount;
    }
    double observedSeconds()const noexcept{return lastArrival>=firstArrival?double(lastArrival-firstArrival)*1e-9:0.;}
    bool durationValid()const noexcept{
        if(arrivalCount!=callbacks||arrivalInvalid||callbacks<2)return false;
        // Allow one period of endpoint uncertainty, not a shortened test.
        return observedSeconds()>=double(callbacks-2)*requestedBlock/requestedRate;
    }
    void observeTimestamp(uint64_t timestamp) noexcept {
        ++timestampCount;
        if(hasPreviousTimestamp){
            if(timestamp<=previousTimestamp)++timestampInvalid;
            else{
                const double us=double(timestamp-previousTimestamp)*.001;
                if(us>maxArrivalUs)maxArrivalUs=us;
                // A missing full slot is suspicious even if the driver does
                // not increment its native XRUN counter. Do not hide it.
                if(us>1.5*requestedBlock*1000000./requestedRate)++timestampGaps;
            }
        }
        previousTimestamp=timestamp;hasPreviousTimestamp=true;
    }
    void observeBlock(int frames, double callbackUs) noexcept {
        ++callbacks;
        if(frames!=requestedBlock)++invalidBlocks;
        if(!std::isfinite(callbackUs)||callbackUs<0||callbackUs>frames*1000000./requestedRate)++overruns;
        if(callbackUs>maxCallbackUs)maxCallbackUs=callbackUs;
    }
    bool structural(bool correctFormat,bool finiteEnergy,bool deviceStable,bool streamHealthy,uint64_t pagesRead)const noexcept {
        return correctFormat&&finiteEnergy&&deviceStable&&streamHealthy&&pagesRead>0&&expectedCallbacks>0&&callbacks==expectedCallbacks&&!invalidBlocks&&durationValid();
    }
    bool strict(bool valid,int xrunsBefore,int xrunsAfter,uint64_t misses,uint64_t urgentDrops)const noexcept {
        // Unknown/negative or reset counters never count as a physical PASS.
        return valid&&xrunsBefore>=0&&xrunsAfter==xrunsBefore&&!overruns&&!timestampGaps&&!timestampInvalid&&!arrivalGaps&&!misses&&!urgentDrops;
    }
};
}
