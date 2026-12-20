#pragma once
#include <cstdint>
#include <span>
#include <array>
#include <vector>
#include <algorithm>
#include <istream>
#include <ostream>
#include <limits>
namespace cosmos::omnisource {
enum class Kind : uint32_t { manifest=1,mapping=2,audio=3,image=4,preview=5 };
struct Entry { Kind kind; uint32_t id; uint64_t offset,size; bool operator==(const Entry&)const=default; };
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

 // All operations are control-thread only. The caller owns the seekable stream.
 inline bool openContainer(std::istream& in,std::vector<Entry>& out){
   out.clear();in.seekg(0,std::ios::end);auto end=in.tellg();if(end<std::streampos(16))return false;
   in.seekg(0);std::vector<uint8_t> header(16);
   if(!in.read(reinterpret_cast<char*>(header.data()),16))return false;
   uint32_t count=0;for(unsigned i=0;i<4;++i)count|=uint32_t(header[12+i])<<(8*i);
   if(count<3||count>65536)return false;
   auto bytes=size_t(count)*24;if(uint64_t(end)<16+bytes)return false;
   header.resize(16+bytes);
   if(!in.read(reinterpret_cast<char*>(header.data()+16),std::streamsize(bytes)))return false;
   return readIndex(header,uint64_t(end),out);
 }
 struct Payload { Kind kind; uint32_t id; std::span<const uint8_t> bytes; };
 inline bool writeContainer(std::ostream& out,std::span<const Payload> payloads){
   if(payloads.size()<3||payloads.size()>65536||out.tellp()!=std::streampos(0))return false;
   std::vector<uint8_t> header(16+payloads.size()*24);
   constexpr std::array<uint8_t,8> magic={'O','M','N','I','S','R','C',0};
   std::copy(magic.begin(),magic.end(),header.begin());
   auto put=[&](size_t p,uint64_t v,unsigned n){for(unsigned i=0;i<n;++i)header[p+i]=uint8_t(v>>(8*i));};
   put(8,1,4);put(12,payloads.size(),4);uint64_t offset=header.size();
   for(size_t i=0;i<payloads.size();++i){const auto& x=payloads[i];auto n=x.bytes.size();
     if(!n||n>uint64_t(std::numeric_limits<std::streamsize>::max())||n>UINT64_MAX-offset)return false;
     size_t p=16+i*24;put(p,uint32_t(x.kind),4);put(p+4,x.id,4);put(p+8,offset,8);put(p+16,n,8);offset+=n;
   }
   std::vector<Entry> checked;if(!readIndex(header,offset,checked))return false;
   if(!out.write(reinterpret_cast<const char*>(header.data()),std::streamsize(header.size())))return false;
   for(const auto& x:payloads)if(!out.write(reinterpret_cast<const char*>(x.bytes.data()),std::streamsize(x.bytes.size())))return false;
   return bool(out.flush());
 }
 // Read a bounded slice without loading an entire sample into memory.
 inline bool readSlice(std::istream& in,const Entry& entry,uint64_t relative,std::span<uint8_t> dest){
   if(relative>entry.size||dest.size()>entry.size-relative||relative>UINT64_MAX-entry.offset)return false;
   auto at=entry.offset+relative;
   if(at>uint64_t(std::numeric_limits<std::streamoff>::max())||dest.size()>uint64_t(std::numeric_limits<std::streamsize>::max()))return false;
   in.seekg(std::streamoff(at),std::ios::beg);if(!in)return false;
   if(dest.empty())return true;
   return bool(in.read(reinterpret_cast<char*>(dest.data()),std::streamsize(dest.size())));
 }
}
