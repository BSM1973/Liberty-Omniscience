#include "OmnisourceDeviceQualification.h"
#include <iostream>
using cosmos::qa::DeviceQualification;
int main(){
    DeviceQualification a{48000,64,3};
    for(int i=0;i<3;++i){a.observeArrival(10000000ull+1333333ull*i);a.observeTimestamp(10000000ull+1333333ull*i);a.observeBlock(64,100);}
    auto valid=[&](const DeviceQualification& q){return q.structural(true,true,true,true,10);};
    if(!valid(a)||!a.strict(valid(a),0,0,0,0))return 1;
    if(a.strict(valid(a),-1,-1,0,0)||a.strict(valid(a),1,0,0,0)||a.strict(valid(a),0,1,0,0)||a.strict(valid(a),0,0,1,0)||a.strict(valid(a),0,0,0,1))return 2;
    auto b=a;b.observeBlock(64,100);if(valid(b))return 3;
    b=a;b.observeTimestamp(20000000);if(b.strict(valid(b),0,0,0,0)||!b.timestampGaps)return 4;
    b=a;b.observeTimestamp(1);if(b.strict(valid(b),0,0,0,0)||!b.timestampInvalid)return 5;
    b={48000,64,1};b.observeBlock(128,100);if(valid(b))return 6;
    b={48000,64,2};b.observeArrival(10000000);b.observeBlock(64,1400);b.observeArrival(11333333);b.observeBlock(64,100);if(!valid(b)||b.strict(valid(b),0,0,0,0))return 7;
    if(a.structural(false,true,true,true,10)||a.structural(true,true,false,true,10)||a.structural(true,true,true,true,0))return 8;
    b={48000,64,3};for(int i=0;i<3;++i){b.observeArrival(10000000+i*100);b.observeBlock(64,100);}if(valid(b))return 9;
    b={48000,64,3};for(int i=0;i<3;++i){b.observeArrival(10000000+i*3000000);b.observeBlock(64,100);}if(!valid(b)||b.strict(valid(b),0,0,0,0))return 10;
    std::cout<<"Physical device accounting: actual block, count, timing, XRUN unsupported/reset/increase, streaming failure, timestamp gap all gated\n";
}
