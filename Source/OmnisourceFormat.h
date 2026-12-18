#pragma once
#include <cstdint>
#include <span>
#include <array>
#include <vector>
#include <algorithm>
namespace cosmos::omnisource {
enum class Kind : uint32_t { manifest=1,mapping=2,audio=3,image=4,preview=5 };
struct Entry { Kind kind; uint32_t id; uint64_t offset,size; };
inline bool readIndex(std::span<const uint8_t> header,uint64_t fileSize,std::vector<Entry>& out){
 out.clear();
 constexpr std::array<uint8_t,8> magic={'O','M','N','I','S','R','C',0};
 if(header.size()<16||!std::equal(magic.begin(),magic.end(),header.begin()))return false;
 auto u32=[&](size_t p){uint32_t v=0;for(unsigned i=0;i<4;++i)v|=uint32_t(header[p+i])<<(8*i);return v;};
 auto u64=[&](size_t p){uint64_t v=0;for(unsigned i=0;i<8;++i)v|=uint64_t(header[p+i])<<(8*i);return v;};
 if(u32(8)!=1)return false;
 auto count=u32(12);if(count<3||count>65536)return false;
 uint64_t end=16+uint64_t(count)*24;if(end>header.size()||end>fileSize)return false;
 std::vector<Entry> entries;entries.reserve(count);unsigned manifest=0,mapping=0,audio=0;
 for(uint32_t i=0;i<count;++i){size_t p=16+size_t(i)*24;auto k=u32(p),id=u32(p+4);auto offset=u64(p+8),size=u64(p+16);
 if(k<1||k>5||!size||offset<end||offset>fileSize||size>fileSize-offset)return false;
 manifest+=k==1;mapping+=k==2;audio+=k==3;entries.push_back({Kind(k),id,offset,size});}
 if(manifest!=1||mapping!=1||!audio)return false;
 std::sort(entries.begin(),entries.end(),[](auto a,auto b){return a.id<b.id;});
 for(size_t i=1;i<entries.size();++i)if(entries[i-1].id==entries[i].id)return false;
 std::sort(entries.begin(),entries.end(),[](auto a,auto b){return a.offset<b.offset;});
 for(size_t i=1;i<entries.size();++i)if(entries[i-1].size>entries[i].offset-entries[i-1].offset)return false;
 out.swap(entries);return true;
}
}
