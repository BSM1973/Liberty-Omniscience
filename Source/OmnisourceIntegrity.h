#pragma once
#include "OmnisourceFormat.h"
namespace cosmos::omnisource {
// CRC-32/ISO-HDLC detects accidental corruption, not authenticity.
inline uint32_t crc32Update(uint32_t state,std::span<const uint8_t> bytes){
 // Slicing-by-eight preserves the same ISO-HDLC CRC on either endianness.
 static constexpr auto table=[](){
  std::array<std::array<uint32_t,256>,8> t{};
  for(uint32_t i=0;i<256;++i){auto c=i;for(int j=0;j<8;++j)c=(c>>1)^((c&1)?0xedb88320u:0u);t[0][i]=c;}
  for(size_t n=1;n<t.size();++n)for(size_t i=0;i<256;++i){auto c=t[n-1][i];t[n][i]=(c>>8)^t[0][c&255];}
  return t;
 }();
 auto le=[](const uint8_t* p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);};
 size_t i=0;for(;bytes.size()-i>=8;i+=8){
  uint32_t a=state^le(bytes.data()+i),b=le(bytes.data()+i+4);
  state=table[7][a&255]^table[6][(a>>8)&255]^table[5][(a>>16)&255]^table[4][a>>24]^table[3][b&255]^table[2][(b>>8)&255]^table[1][(b>>16)&255]^table[0][b>>24];
 }
 for(;i<bytes.size();++i)state=(state>>8)^table[0][(state^bytes[i])&255];return state;
}
inline bool containerChecksum(std::istream& in,uint64_t length,uint32_t& result){
 result=0;in.seekg(0,std::ios::beg);if(!in)return false;
 std::array<uint8_t,65536> buffer{};uint32_t state=0xffffffffu;
 while(length){auto n=size_t(std::min<uint64_t>(length,buffer.size()));if(!in.read(reinterpret_cast<char*>(buffer.data()),std::streamsize(n)))return false;state=crc32Update(state,std::span<const uint8_t>(buffer.data(),n));length-=n;}
 result=state^0xffffffffu;return true;
}
// Checked envelope: original v1 bytes followed by 8-byte magic and LE CRC32.
// Existing unsealed files remain readable through openContainer, not openVerified.
inline constexpr std::array<uint8_t,8> integrityMagic={'O','M','N','I','C','R','C',1};
inline bool writeVerified(std::ostream& out,std::span<const Payload> payloads){
 if(!writeContainer(out,payloads))return false;
 // Reconstruct exactly the canonical index written by writeContainer.
 std::vector<uint8_t> header(16+payloads.size()*24);
 constexpr std::array<uint8_t,8> magic={'O','M','N','I','S','R','C',0};
 std::copy(magic.begin(),magic.end(),header.begin());
 auto put=[&](size_t p,uint64_t v,unsigned n){for(unsigned i=0;i<n;++i)header[p+i]=uint8_t(v>>(8*i));};
 put(8,1,4);put(12,payloads.size(),4);uint64_t offset=header.size();
 for(size_t i=0;i<payloads.size();++i){auto& x=payloads[i];size_t p=16+i*24;put(p,uint32_t(x.kind),4);put(p+4,x.id,4);put(p+8,offset,8);put(p+16,x.bytes.size(),8);offset+=x.bytes.size();}
 uint32_t state=crc32Update(0xffffffffu,header);for(auto& x:payloads)state=crc32Update(state,x.bytes);
 uint32_t crc=state^0xffffffffu;std::array<uint8_t,12> footer{};std::copy(integrityMagic.begin(),integrityMagic.end(),footer.begin());for(unsigned i=0;i<4;++i)footer[8+i]=uint8_t(crc>>(8*i));
 return bool(out.write(reinterpret_cast<const char*>(footer.data()),12).flush());
}
// Header/footer inspection alone is NOT integrity validation.
inline bool inspectSealed(std::istream& in,std::vector<Entry>& out,uint32_t& checksum,uint64_t& length){
 out.clear();in.seekg(0,std::ios::end);auto end=in.tellg();if(end<std::streampos(28))return false;
 length=uint64_t(end)-12;in.seekg(std::streamoff(length));std::array<uint8_t,12> footer{};
 if(!in.read(reinterpret_cast<char*>(footer.data()),12)||!std::equal(integrityMagic.begin(),integrityMagic.end(),footer.begin()))return false;
 uint32_t expected=0;for(unsigned i=0;i<4;++i)expected|=uint32_t(footer[8+i])<<(8*i);
 std::vector<Entry> entries;if(!openContainer(in,entries))return false;
 uint64_t cursor=16+uint64_t(entries.size())*24;
 for(auto& e:entries){if(e.offset!=cursor||cursor>length||e.size>length-cursor)return false;cursor+=e.size;}
 if(cursor!=length)return false;
 checksum=expected;out.swap(entries);return true;
}
inline bool openVerified(std::istream& in,std::vector<Entry>& out,uint32_t* checksum=nullptr){
 out.clear();std::vector<Entry> entries;uint32_t expected=0,actual=0;uint64_t length=0;
 if(!inspectSealed(in,entries,expected,length)||!containerChecksum(in,length,actual)||actual!=expected)return false;
 if(checksum)*checksum=actual;out.swap(entries);return true;
}
}
