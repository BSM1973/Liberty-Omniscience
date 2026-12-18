#include "OmnisourceFormat.h"
#include <iostream>
#include <sstream>
using namespace cosmos::omnisource;
int main(){
 std::vector<uint8_t> b(88);const char magic[]="OMNISRC";for(int i=0;i<7;++i)b[i]=magic[i];
 auto put=[&](size_t p,uint64_t v,int n){for(int i=0;i<n;++i)b[p+i]=uint8_t(v>>(8*i));};
 put(8,1,4);put(12,3,4);
 for(int i=0;i<3;++i){size_t p=16+i*24;put(p,i+1,4);put(p+4,i+1,4);put(p+8,88+i*16,8);put(p+16,16,8);}
 std::vector<Entry> out;
 if(!readIndex(b,136,out)||out.size()!=3)return 1;
 auto good=b;auto reject=[&](){return !readIndex(b,136,out)&&out.empty();};
 put(8,2,4);if(!reject())return 2;b=good;
 put(12,65537,4);if(!reject())return 3;b=good;
 put(48,88,8);if(!reject())return 4;b=good;
 put(80,UINT64_MAX,8);if(!reject())return 5;b=good;
 put(44,1,4);if(!reject())return 6;b=good;
 if(readIndex(std::span<const uint8_t>(b).first(87),136,out))return 7;
 if(readIndex(b,135,out))return 8;
 put(64,5,4);if(!reject())return 9;
 std::array<uint8_t,4> manifest{1,2,3,4},mapping{5,6,7,8},audio{9,10,11,12};
 std::array<Payload,3> payloads{{{Kind::manifest,1,manifest},{Kind::mapping,2,mapping},{Kind::audio,3,audio}}};
 std::stringstream stream(std::ios::in|std::ios::out|std::ios::binary);
 if(!writeContainer(stream,payloads)||!openContainer(stream,out)||out.size()!=3)return 10;
 std::array<uint8_t,4> got{};
 if(!readSlice(stream,out[2],0,got)||got!=audio)return 11;
 std::array<uint8_t,2> slice{};
 if(!readSlice(stream,out[2],1,slice)||slice[0]!=10||slice[1]!=11)return 12;
 if(readSlice(stream,out[2],3,slice)||readSlice(stream,out[2],UINT64_MAX,slice))return 13;
 auto bytes=stream.str();bytes.pop_back();std::istringstream truncated(bytes,std::ios::binary);
 if(openContainer(truncated,out)||!out.empty())return 14;
 payloads[2].id=1;std::ostringstream invalid(std::ios::binary);
 if(writeContainer(invalid,payloads)||!invalid.str().empty())return 15;
 std::cout<<"Omnisource index and container round-trip passed\n";
}
