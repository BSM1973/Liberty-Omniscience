#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

namespace cosmos::qa {
// Standard MIDI file format 1, 480 PPQ, 120 BPM, 8 channels.
// Four distinct held notes per part; periodic releases/retriggers.
inline std::vector<uint8_t> dawMidiFixture(){
    std::vector<uint8_t> file;
    auto tag=[&](const char* s){for(int i=0;i<4;++i)file.push_back(uint8_t(s[i]));};
    auto be=[&](uint32_t v,int n){for(int i=n-1;i>=0;--i)file.push_back(uint8_t(v>>(i*8)));};
    tag("MThd");be(6,4);be(1,2);be(9,2);be(480,2);
    auto track=[&](const std::vector<uint8_t>& data){tag("MTrk");be(uint32_t(data.size()),4);file.insert(file.end(),data.begin(),data.end());};
    track({0,0xff,0x51,3,7,0xa1,0x20,0,0xff,0x2f,0});
    for(int channel=0;channel<8;++channel){
        std::vector<uint8_t> data;
        auto delta=[&](uint32_t v){
            uint8_t bytes[4];int n=0;bytes[n++]=uint8_t(v&127);
            while((v>>=7)!=0)bytes[n++]=uint8_t((v&127)|128);
            while(n)data.push_back(bytes[--n]);
        };
        for(int segment=0;segment<4;++segment){
            for(int note=0;note<4;++note){
                delta(note==0&&segment>0?480:0);
                data.push_back(uint8_t(0x90|channel));data.push_back(uint8_t(48+channel*4+note));data.push_back(90);
            }
            for(int note=0;note<4;++note){
                delta(note==0?13920:0); // 14.5 seconds, then 0.5 second gap
                data.push_back(uint8_t(0x80|channel));data.push_back(uint8_t(48+channel*4+note));data.push_back(0);
            }
        }
        delta(480);data.insert(data.end(),{0xff,0x2f,0});track(data);
    }
    return file;
}
inline bool saveDawMidiFixture(const std::filesystem::path& path){
    const auto bytes=dawMidiFixture();
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    return bool(out.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size())).flush());
}
}
