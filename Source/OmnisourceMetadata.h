#pragma once
#include "OmnisourceFormat.h"
#include <string>
#include <string_view>
namespace cosmos::omnisource {
struct Metadata { std::string name,category,author,description; uint32_t imageId=0,previewId=0; };
inline bool validText(std::string_view s,size_t limit){
 if(s.size()>limit)return false;
 for(size_t i=0;i<s.size();){
  uint32_t c=static_cast<unsigned char>(s[i++]);unsigned n=0;uint32_t min=0;
  if(c<128){if(c<32||c==127)return false;continue;}
  if(c>=0xc2&&c<=0xdf){c&=31;n=1;min=128;}
  else if(c>=0xe0&&c<=0xef){c&=15;n=2;min=2048;}
  else if(c>=0xf0&&c<=0xf4){c&=7;n=3;min=65536;}else return false;
  if(n>s.size()-i)return false;
  while(n--){auto b=static_cast<unsigned char>(s[i++]);if((b&192)!=128)return false;c=(c<<6)|(b&63);}
  if(c<min||c>0x10ffff||(c>=0xd800&&c<=0xdfff)||c==0xfffd||(c>=128&&c<=159))return false;
 }
 return true;
}
inline bool validMetadata(const Metadata& m){
 return !m.name.empty()&&!m.category.empty()&&validText(m.name,256)&&validText(m.category,128)&&validText(m.author,256)&&validText(m.description,4096);
}
inline bool encodeMetadata(const Metadata& m,std::vector<uint8_t>& out){
 out.clear();if(!validMetadata(m))return false;
 auto put=[&](uint32_t n){for(unsigned i=0;i<4;++i)out.push_back(uint8_t(n>>(8*i)));};
 put(1);put(m.imageId);put(m.previewId);
 for(auto* s:{&m.name,&m.category,&m.author,&m.description}){put(uint32_t(s->size()));out.insert(out.end(),s->begin(),s->end());}
 return true;
}
inline bool decodeMetadata(std::span<const uint8_t> in,Metadata& out){
 out={};Metadata m;size_t p=0;
 auto get=[&](uint32_t& v){if(in.size()-p<4)return false;v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(in[p++])<<(8*i);return true;};
 uint32_t version=0;if(!get(version)||version!=1||!get(m.imageId)||!get(m.previewId))return false;
 for(auto* s:{&m.name,&m.category,&m.author,&m.description}){uint32_t n=0;if(!get(n)||n>4096||n>in.size()-p)return false;s->assign(reinterpret_cast<const char*>(in.data()+p),n);p+=n;}
 if(p!=in.size()||!validMetadata(m))return false;out=std::move(m);return true;
}
inline bool metadataReferences(const Metadata& m,std::span<const Entry> entries){
 auto check=[&](uint32_t id,Kind kind){return id==0||std::any_of(entries.begin(),entries.end(),[&](const Entry& e){return e.id==id&&e.kind==kind;});};
 return validMetadata(m)&&check(m.imageId,Kind::image)&&check(m.previewId,Kind::preview);
}
// PNG header preflight only; full decoding must occur off the audio thread.
inline bool pngDimensions(std::span<const uint8_t> b,uint32_t& w,uint32_t& h){
 w=h=0;constexpr std::array<uint8_t,16> sig={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82};
 if(b.size()<33||!std::equal(sig.begin(),sig.end(),b.begin()))return false;
 auto be=[&](size_t p){uint32_t v=0;for(unsigned i=0;i<4;++i)v=(v<<8)|b[p+i];return v;};
 auto x=be(16),y=be(20);if(!x||!y||x>4096||y>4096||uint64_t(x)*y>16777216)return false;
 w=x;h=y;return true;
}
}
