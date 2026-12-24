#pragma once
#include "OmnisourceIntegrity.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/hmac.h>
#include <openssl/crypto.h>
#include <zlib.h>
#include <cstddef>
#include <limits>
#include <filesystem>
#include <fstream>
#include <memory>
#include <cstdlib>
#include <cstring>
#include <mutex>
namespace cosmos::omnisource::protected_bank {
inline constexpr uint64_t chunkBytes=65536, maxPlain=64ull*1024*1024*1024;
inline constexpr size_t tagBytes=16, headerBytes=56;
// Version 2 uses an on-disk, per-page authenticated index. Never allocate it in RAM.
inline constexpr size_t indexBytes=32;
inline constexpr uint64_t maxFile=maxPlain+((maxPlain+chunkBytes-1)/chunkBytes)*(tagBytes+indexBytes)+headerBytes;
inline constexpr std::array<uint8_t,8> magic={'O','M','N','I','E','N','C',1};
inline constexpr std::array<uint8_t,8> losslessMagic={'O','M','N','I','E','N','C',2};
using Header=std::array<uint8_t,headerBytes>;
using PageIndex=std::array<uint8_t,indexBytes>;
struct Key {
 std::array<uint8_t,32> bytes{};
 Key()=default; Key(const Key&)=delete; Key& operator=(const Key&)=delete;
 ~Key(){OPENSSL_cleanse(bytes.data(),bytes.size());}
};
inline bool readKey(const std::filesystem::path& path,Key& key){
 std::ifstream in(path,std::ios::binary);
 return bool(in.read(reinterpret_cast<char*>(key.bytes.data()),key.bytes.size()))&&in.peek()==std::char_traits<char>::eof();
}
// Settings contain only the path, never key bytes. Access is non-audio-thread only.
inline std::mutex keyLocationMutex;
inline std::filesystem::path localKeyLocation;
inline void setLocalKeyLocation(const std::filesystem::path& path){
 std::lock_guard<std::mutex> lock(keyLocationMutex);localKeyLocation=path;
}
inline bool configuredKey(Key& key){
 const auto* path=std::getenv("OMNISOURCE_KEY_FILE");
 if(path&&*path)return readKey(std::filesystem::u8path(path),key);
 std::lock_guard<std::mutex> lock(keyLocationMutex);
 return !localKeyLocation.empty()&&readKey(localKeyLocation,key);
}
inline void put64(uint8_t* p,uint64_t v){for(int i=0;i<8;++i)p[i]=uint8_t(v>>(8*i));}
inline uint64_t get64(const uint8_t* p){uint64_t v=0;for(int i=0;i<8;++i)v|=uint64_t(p[i])<<(8*i);return v;}
inline bool derive(const Key& master,const Header& h,Key& file){
 // Domain-specific random per-file salt; independently derived 256-bit AES key.
 unsigned n=0;return HMAC(EVP_sha256(),master.bytes.data(),int(master.bytes.size()),h.data(),h.size(),file.bytes.data(),&n)&&n==32;
}
inline bool crypt(bool encrypt,const Key& key,const Header& h,uint64_t index,
                  std::span<const uint8_t> in,std::span<uint8_t> out,std::array<uint8_t,tagBytes>& tag,std::span<const uint8_t> extraAAD={}){
 if(in.size()!=out.size()||in.size()>chunkBytes||extraAAD.size()>indexBytes)return false;
 std::array<uint8_t,12> nonce{};std::copy_n(h.data()+48,4,nonce.data());put64(nonce.data()+4,index);
 std::array<uint8_t,headerBytes+8> aad{};std::copy(h.begin(),h.end(),aad.begin());put64(aad.data()+headerBytes,index);
 std::unique_ptr<EVP_CIPHER_CTX,decltype(&EVP_CIPHER_CTX_free)> ctx(EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free);
 if(!ctx)return false;int n=0,tail=0;auto* c=ctx.get();
 bool ok=EVP_CipherInit_ex(c,EVP_aes_256_gcm(),nullptr,nullptr,nullptr,encrypt?1:0)==1&&
 EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_IVLEN,int(nonce.size()),nullptr)==1&&
 EVP_CipherInit_ex(c,nullptr,nullptr,key.bytes.data(),nonce.data(),-1)==1&&
 EVP_CipherUpdate(c,nullptr,&n,aad.data(),int(aad.size()))==1&&
 (extraAAD.empty()||EVP_CipherUpdate(c,nullptr,&n,extraAAD.data(),int(extraAAD.size()))==1)&&
 EVP_CipherUpdate(c,out.data(),&n,in.data(),int(in.size()))==1&&n==int(in.size());
 if(ok&&!encrypt)ok=EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_TAG,int(tag.size()),tag.data())==1;
 uint8_t final[16]{};if(ok)ok=EVP_CipherFinal_ex(c,final,&tail)==1&&tail==0;
 if(ok&&encrypt)ok=EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_GET_TAG,int(tag.size()),tag.data())==1;
 if(!ok&&!encrypt)OPENSSL_cleanse(out.data(),out.size());return ok;
}
inline bool isProtected(std::istream& in){
 std::array<uint8_t,8> m{};in.clear();in.seekg(0);bool yes=bool(in.read(reinterpret_cast<char*>(m.data()),m.size()))&&(m==magic||m==losslessMagic);
 in.clear();in.seekg(0);return yes;
}
// Encrypt a sealed legacy bank; output format is fixed-size authenticated pages.
// No WAV extraction or plaintext temporary files.
inline bool seal(std::istream& in,std::ostream& out,const Key& master){
 std::vector<Entry> index;uint32_t crc=0;if(!openVerified(in,index,&crc))return false;
 in.clear();in.seekg(0,std::ios::end);auto end=in.tellg();if(end<=0||uint64_t(end)>maxPlain)return false;
 const auto size=uint64_t(end);Header h{};std::copy(magic.begin(),magic.end(),h.begin());put64(h.data()+8,size);
 if(RAND_bytes(h.data()+16,40)!=1)return false;
 Key key;if(!derive(master,h,key))return false;
 in.seekg(0);if(!out.write(reinterpret_cast<const char*>(h.data()),h.size()))return false;
 std::array<uint8_t,chunkBytes> plain{},cipher{};struct Wipe{decltype(plain)& b;~Wipe(){OPENSSL_cleanse(b.data(),b.size());}} wipe{plain};
 for(uint64_t at=0;at<size;at+=chunkBytes){auto n=size_t(std::min(chunkBytes,size-at));std::array<uint8_t,tagBytes> tag{};
  if(!in.read(reinterpret_cast<char*>(plain.data()),n)||!crypt(true,key,h,at/chunkBytes,std::span<const uint8_t>(plain).first(n),std::span<uint8_t>(cipher).first(n),tag)||
     !out.write(reinterpret_cast<const char*>(cipher.data()),n)||!out.write(reinterpret_cast<const char*>(tag.data()),tag.size()))return false;
 }
 return bool(out.flush());
}
// Authenticate each fixed-size index record (physical offset, stored length,
// exact decoded length, codec) with the page number and header as GCM AAD.
// The index is accessed directly by logical page; never trust it for allocation.
inline uint64_t pageCount(uint64_t size){return (size+chunkBytes-1)/chunkBytes;}
inline uint64_t dataStart(uint64_t size){return headerBytes+pageCount(size)*indexBytes;}
inline bool validIndex(const PageIndex& entry,uint64_t size,uint64_t page,uint64_t fileSize){
 if(page>=pageCount(size))return false;
 const auto off=get64(entry.data()),stored=get64(entry.data()+8),raw=get64(entry.data()+16),codec=get64(entry.data()+24);
 const auto expected=std::min(chunkBytes,size-page*chunkBytes);
 if(raw!=expected||stored==0||stored>raw||codec>1||(codec==0&&stored!=raw)||(codec==1&&stored>=raw))return false;
 const auto start=dataStart(size);
 if(off<start||off>fileSize||stored+tagBytes>fileSize-off)return false;
 if(page==0&&off!=start)return false;
 if(page+1==pageCount(size)&&off+stored+tagBytes!=fileSize)return false;
 return true;
}
// Fixed allocator for zlib inflate state/window, included in losslessReaderBudget.
// A malformed stream cannot request arbitrary memory or expand past one page.
struct InflateWorkspace {
 alignas(std::max_align_t) std::array<uint8_t,128u*1024u> arena{};
 size_t used=0;
 static voidpf allocate(voidpf opaque,uInt items,uInt itemSize){
  auto& w=*static_cast<InflateWorkspace*>(opaque);
  if(!itemSize||size_t(items)>w.arena.size()/itemSize)return nullptr;
  const auto n=size_t(items)*itemSize, align=alignof(std::max_align_t);
  const auto start=(w.used+align-1)/align*align;
  if(start>w.arena.size()||n>w.arena.size()-start)return nullptr;
  w.used=start+n;auto* ptr=w.arena.data()+start;std::memset(ptr,0,n);return ptr;
 }
 static void release(voidpf,voidpf){}
 ~InflateWorkspace(){OPENSSL_cleanse(arena.data(),arena.size());}
 bool decode(std::span<const uint8_t> packed,std::span<uint8_t> decoded){
  used=0;z_stream stream{};stream.zalloc=allocate;stream.zfree=release;stream.opaque=this;
  if(packed.empty()||packed.size()>=decoded.size()||decoded.size()>chunkBytes)return false;
  stream.next_in=const_cast<Bytef*>(packed.data());stream.avail_in=uInt(packed.size());
  stream.next_out=decoded.data();stream.avail_out=uInt(decoded.size());
  if(inflateInit(&stream)!=Z_OK)return false;
  const auto status=inflate(&stream,Z_FINISH);
  const bool ok=status==Z_STREAM_END&&stream.total_in==packed.size()&&stream.total_out==decoded.size();
  inflateEnd(&stream);return ok;
 }
};
struct LosslessWorkspace {
 std::array<uint8_t,chunkBytes> packed{};
 InflateWorkspace inflate;
 ~LosslessWorkspace(){OPENSSL_cleanse(packed.data(),packed.size());}
};
// The input is the original sealed .omnisource byte stream, not decoded PCM.
// DEFLATE is independently reset for every page, with raw fallback.
inline bool sealLossless(std::istream& in,std::ostream& out,const Key& master){
 std::vector<Entry> index;if(out.tellp()!=std::streampos(0)||!openVerified(in,index))return false;
 in.clear();in.seekg(0,std::ios::end);auto end=in.tellg();if(end<=0||uint64_t(end)>maxPlain)return false;
 const auto size=uint64_t(end);Header h{};std::copy(losslessMagic.begin(),losslessMagic.end(),h.begin());put64(h.data()+8,size);
 if(RAND_bytes(h.data()+16,40)!=1)return false;
 Key key;if(!derive(master,h,key))return false;
 in.seekg(0);out.seekp(0);if(!out.write(reinterpret_cast<const char*>(h.data()),h.size()))return false;
 // Seek past the index. The entries are filled in as their pages are written.
 uint64_t cursor=dataStart(size);
 std::array<uint8_t,chunkBytes> plain{},packed{},cipher{};
 struct Wipe{decltype(plain)& a;decltype(packed)& b;~Wipe(){OPENSSL_cleanse(a.data(),a.size());OPENSSL_cleanse(b.data(),b.size());}} wipe{plain,packed};
 for(uint64_t page=0;page<pageCount(size);++page){
  const auto raw=size_t(std::min(chunkBytes,size-page*chunkBytes));
  if(!in.read(reinterpret_cast<char*>(plain.data()),raw))return false;
  uLongf packedSize=uLongf(raw);
  const auto result=compress2(packed.data(),&packedSize,plain.data(),uLong(raw),Z_BEST_SPEED);
  // A full output buffer is expected for incompressible input, not a fatal error.
  if(result!=Z_OK&&result!=Z_BUF_ERROR)return false;
  const bool compressed=result==Z_OK&&packedSize<raw;
  const auto stored=compressed?size_t(packedSize):raw;
  PageIndex entry{};put64(entry.data(),cursor);put64(entry.data()+8,stored);put64(entry.data()+16,raw);put64(entry.data()+24,compressed?1:0);
  std::array<uint8_t,tagBytes> tag{};
  const auto payload=std::span<const uint8_t>(compressed?packed.data():plain.data(),stored);
  if(!crypt(true,key,h,page,payload,std::span<uint8_t>(cipher).first(stored),tag,entry))return false;
  out.seekp(std::streamoff(headerBytes+page*indexBytes));
  if(!out.write(reinterpret_cast<const char*>(entry.data()),entry.size()))return false;
  out.seekp(std::streamoff(cursor));
  if(!out.write(reinterpret_cast<const char*>(cipher.data()),stored)||!out.write(reinterpret_cast<const char*>(tag.data()),tag.size()))return false;
  cursor+=stored+tagBytes;
 }
 return bool(out.flush());
}
class ReaderBuffer final:public std::streambuf{
 std::ifstream input;Header h{};Key key;uint64_t size=0,pos=0,cached=UINT64_MAX,fileSize=0;bool valid=false,failed=false,lossless=false;
 std::unique_ptr<LosslessWorkspace> workspace;
 std::array<uint8_t,chunkBytes> plain{},cipher{};
 bool fetch(uint64_t page){
  if(failed||!valid||page>=((size+chunkBytes-1)/chunkBytes))return false;
  if(cached==page)return true;
  auto n=size_t(std::min(chunkBytes,size-page*chunkBytes));std::array<uint8_t,tagBytes> tag{};
  auto reject=[&](){failed=true;cached=UINT64_MAX;OPENSSL_cleanse(plain.data(),plain.size());return false;};
  uint64_t offset=headerBytes+page*(chunkBytes+tagBytes);size_t stored=n;PageIndex entry{};bool compressed=false;
  input.clear();
  if(lossless){
   input.seekg(std::streamoff(headerBytes+page*indexBytes));
   if(!input.read(reinterpret_cast<char*>(entry.data()),entry.size())||!validIndex(entry,size,page,fileSize))return reject();
   offset=get64(entry.data());stored=size_t(get64(entry.data()+8));compressed=get64(entry.data()+24)==1;
   // Check adjacency without allocating an index table. The authenticated
   // page record below is still required before any call into zlib.
   if(page+1<pageCount(size)){
    PageIndex next{};if(!input.read(reinterpret_cast<char*>(next.data()),next.size())||
       get64(next.data())!=offset+stored+tagBytes)return reject();
   }
  }
  input.seekg(std::streamoff(offset));
  auto dest=compressed?std::span<uint8_t>(workspace->packed).first(stored):std::span<uint8_t>(plain).first(stored);
  if(!input.read(reinterpret_cast<char*>(cipher.data()),stored)||!input.read(reinterpret_cast<char*>(tag.data()),tag.size())||
     !crypt(false,key,h,page,std::span<const uint8_t>(cipher).first(stored),dest,tag,
            lossless?std::span<const uint8_t>(entry):std::span<const uint8_t>{}))return reject();
  if(compressed&&!workspace->inflate.decode(dest,std::span<uint8_t>(plain).first(n)))return reject();
  cached=page;return true;
 }
protected:
 int_type underflow()override{if(pos>=size||!fetch(pos/chunkBytes))return traits_type::eof();return traits_type::to_int_type(char(plain[pos%chunkBytes]));}
 int_type uflow()override{auto c=underflow();if(!traits_type::eq_int_type(c,traits_type::eof()))++pos;return c;}
 std::streamsize xsgetn(char* dst,std::streamsize n)override{
  std::streamsize done=0;while(done<n&&pos<size&&fetch(pos/chunkBytes)){auto count=std::min<uint64_t>({uint64_t(n-done),chunkBytes-pos%chunkBytes,size-pos});std::memcpy(dst+done,plain.data()+pos%chunkBytes,size_t(count));pos+=count;done+=std::streamsize(count);}return done;
 }
 pos_type seekoff(off_type off,std::ios_base::seekdir dir,std::ios_base::openmode mode)override{
  if(!valid||failed||!(mode&std::ios::in))return pos_type(off_type(-1));
  int64_t base=dir==std::ios::beg?0:dir==std::ios::cur?int64_t(pos):int64_t(size);
  if(off< -base||off>int64_t(size)-base)return pos_type(off_type(-1));pos=uint64_t(base+off);return pos_type(pos);
 }
 pos_type seekpos(pos_type p,std::ios_base::openmode m)override{return seekoff(off_type(p),std::ios::beg,m);}
public:
 ReaderBuffer(const std::filesystem::path& path,const Key& master):input(path,std::ios::binary){
  if(!input.read(reinterpret_cast<char*>(h.data()),h.size()))return;
  lossless=std::equal(losslessMagic.begin(),losslessMagic.end(),h.begin());
  if(!lossless&&!std::equal(magic.begin(),magic.end(),h.begin()))return;
  size=get64(h.data()+8);if(size<28||size>maxPlain)return;
  input.seekg(0,std::ios::end);const auto end=input.tellg();if(end<0)return;fileSize=uint64_t(end);
  if(lossless){
   if(fileSize<dataStart(size)+pageCount(size)*(tagBytes+1)||fileSize>dataStart(size)+size+pageCount(size)*tagBytes)return;
   workspace=std::make_unique<LosslessWorkspace>();
  }else if(fileSize!=headerBytes+size+pageCount(size)*tagBytes)return;
  if(!derive(master,h,key))return;
  valid=true;if(!fetch(0))valid=false;
 }
 ~ReaderBuffer()override{OPENSSL_cleanse(plain.data(),plain.size());}
 bool ready()const{return valid&&!failed;}
 bool isLossless()const{return lossless;}
};
class Reader final:public std::istream{
 ReaderBuffer buf;
public:
 Reader(const std::filesystem::path& path,const Key& key):std::istream(nullptr),buf(path,key){rdbuf(&buf);if(!buf.ready())setstate(std::ios::badbit);}
 bool isLossless()const{return buf.isLossless();}
};
// Retain the legacy accounting; the extra workspace belongs only to version 2.
// For version 2 include both additional fixed buffers and stream/crypto headroom.
inline constexpr size_t readerBudget=sizeof(Reader)+4096;
inline constexpr size_t losslessReaderBudget=sizeof(Reader)+sizeof(LosslessWorkspace)+64u*1024u;
inline std::unique_ptr<std::istream> open(const std::filesystem::path& path,bool& encrypted,size_t* inputBytes=nullptr){
 if(inputBytes)*inputBytes=0;
 auto plain=std::make_unique<std::ifstream>(path,std::ios::binary);if(!*plain)return {};
 encrypted=isProtected(*plain);if(!encrypted)return plain;
 Key key;if(!configuredKey(key))return {};
 auto stream=std::make_unique<Reader>(path,key);if(!*stream)return {};
 if(inputBytes)*inputBytes=stream->isLossless()?losslessReaderBudget:readerBudget;return stream;
}
}
