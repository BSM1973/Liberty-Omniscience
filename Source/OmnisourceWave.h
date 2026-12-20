#pragma once
#include "OmnisourceVoice.h"
#include <bit>
#include <cstring>
namespace cosmos::omnisource {
struct DecodedWave {
 std::vector<float> pcm; unsigned channels=0,rate=0;std::shared_ptr<const StreamedSample> streamed;
 SampleView view()const{return {pcm,channels,rate,streamed.get()};}
};
// Control thread only. Strict RIFF PCM and IEEE float subset, bounded decoded memory.
inline bool decodeWave(std::span<const uint8_t> b,DecodedWave& out,size_t maxSamples=16777216){
 out={};if(b.size()<12)return false;
 auto tag=[&](size_t p,const char* s){return p<=b.size()&&b.size()-p>=4&&std::memcmp(b.data()+p,s,4)==0;};
 auto u16=[&](size_t p){return unsigned(b[p])|(unsigned(b[p+1])<<8);};
 auto u32=[&](size_t p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(b[p+i])<<(8*i);return v;};
 if(!tag(0,"RIFF")||!tag(8,"WAVE")||uint64_t(u32(4))+8!=b.size())return false;
 size_t fmt=0,data=0,n=0;
 for(size_t p=12;p<b.size();){
  if(b.size()-p<8)return false;size_t len=u32(p+4),start=p+8;
  if(len>b.size()-start||len%2>b.size()-start-len)return false;
  if(tag(p,"fmt ")){if(fmt||len<16)return false;fmt=start;}
  if(tag(p,"data")){if(data||!len)return false;data=start;n=len;}
  p=start+len+len%2;
 }
 if(!fmt||!data)return false;
 unsigned type=u16(fmt),ch=u16(fmt+2),rate=u32(fmt+4),align=u16(fmt+12),bits=u16(fmt+14);
 if((ch!=1&&ch!=2)||rate<8000||rate>384000)return false;
 if(!((type==1&&(bits==8||bits==16||bits==24||bits==32))||(type==3&&bits==32)))return false;
 unsigned width=bits/8;if(align!=ch*width||u32(fmt+8)!=rate*align||n%align||n/width>maxSamples)return false;
 DecodedWave decoded;decoded.channels=ch;decoded.rate=rate;decoded.pcm.resize(n/width);
 for(size_t i=0;i<decoded.pcm.size();++i){
  size_t p=data+i*width;uint32_t v=0;for(unsigned j=0;j<width;++j)v|=uint32_t(b[p+j])<<(8*j);
  float x=0;
  if(type==3){x=std::bit_cast<float>(v);if(!std::isfinite(x))return false;}
  else if(bits==8)x=float(int(v)-128)/128.f;
  else {int64_t signedValue=v;if(v&(uint32_t(1)<<(bits-1)))signedValue-=int64_t(1)<<bits;x=float(double(signedValue)/double(uint64_t(1)<<(bits-1)));}
  decoded.pcm[i]=x;
 }
 out=std::move(decoded);return true;
}
}
