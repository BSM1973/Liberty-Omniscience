#pragma once
#include "OmnisourceIntegrity.h"
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/hmac.h>
#include <openssl/crypto.h>
#include <filesystem>
#include <fstream>
#include <memory>
#include <cstdlib>
#include <cstring>
namespace cosmos::omnisource::protected_bank {
inline constexpr uint64_t chunkBytes=65536, maxPlain=64ull*1024*1024*1024;
inline constexpr size_t tagBytes=16, headerBytes=56;
inline constexpr uint64_t maxFile=maxPlain+(maxPlain/chunkBytes)*tagBytes+headerBytes;
inline constexpr std::array<uint8_t,8> magic={'O','M','N','I','E','N','C',1};
using Header=std::array<uint8_t,headerBytes>;
struct Key {
 std::array<uint8_t,32> bytes{};
 Key()=default; Key(const Key&)=delete; Key& operator=(const Key&)=delete;
 ~Key(){OPENSSL_cleanse(bytes.data(),bytes.size());}
};
inline bool readKey(const std::filesystem::path& path,Key& key){
 std::ifstream in(path,std::ios::binary);
 return bool(in.read(reinterpret_cast<char*>(key.bytes.data()),key.bytes.size()))&&in.peek()==std::char_traits<char>::eof();
}
inline bool configuredKey(Key& key){
 const auto* path=std::getenv("OMNISOURCE_KEY_FILE");
 return path&&*path&&readKey(std::filesystem::u8path(path),key);
}
inline void put64(uint8_t* p,uint64_t v){for(int i=0;i<8;++i)p[i]=uint8_t(v>>(8*i));}
inline uint64_t get64(const uint8_t* p){uint64_t v=0;for(int i=0;i<8;++i)v|=uint64_t(p[i])<<(8*i);return v;}
inline bool derive(const Key& master,const Header& h,Key& file){
 // Domain-specific random per-file salt; independently derived 256-bit AES key.
 unsigned n=0;return HMAC(EVP_sha256(),master.bytes.data(),int(master.bytes.size()),h.data(),h.size(),file.bytes.data(),&n)&&n==32;
}
inline bool crypt(bool encrypt,const Key& key,const Header& h,uint64_t index,
                  std::span<const uint8_t> in,std::span<uint8_t> out,std::array<uint8_t,tagBytes>& tag){
 if(in.size()!=out.size()||in.size()>chunkBytes)return false;
 std::array<uint8_t,12> nonce{};std::copy_n(h.data()+48,4,nonce.data());put64(nonce.data()+4,index);
 std::array<uint8_t,headerBytes+8> aad{};std::copy(h.begin(),h.end(),aad.begin());put64(aad.data()+headerBytes,index);
 std::unique_ptr<EVP_CIPHER_CTX,decltype(&EVP_CIPHER_CTX_free)> ctx(EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free);
 if(!ctx)return false;int n=0,tail=0;auto* c=ctx.get();
 bool ok=EVP_CipherInit_ex(c,EVP_aes_256_gcm(),nullptr,nullptr,nullptr,encrypt?1:0)==1&&
 EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_IVLEN,int(nonce.size()),nullptr)==1&&
 EVP_CipherInit_ex(c,nullptr,nullptr,key.bytes.data(),nonce.data(),-1)==1&&
 EVP_CipherUpdate(c,nullptr,&n,aad.data(),int(aad.size()))==1&&
 EVP_CipherUpdate(c,out.data(),&n,in.data(),int(in.size()))==1&&n==int(in.size());
 if(ok&&!encrypt)ok=EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_SET_TAG,int(tag.size()),tag.data())==1;
 uint8_t final[16]{};if(ok)ok=EVP_CipherFinal_ex(c,final,&tail)==1&&tail==0;
 if(ok&&encrypt)ok=EVP_CIPHER_CTX_ctrl(c,EVP_CTRL_GCM_GET_TAG,int(tag.size()),tag.data())==1;
 if(!ok&&!encrypt)OPENSSL_cleanse(out.data(),out.size());return ok;
}
inline bool isProtected(std::istream& in){
 std::array<uint8_t,8> m{};in.clear();in.seekg(0);bool yes=bool(in.read(reinterpret_cast<char*>(m.data()),m.size()))&&m==magic;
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
class ReaderBuffer final:public std::streambuf{
 std::ifstream input;Header h{};Key key;uint64_t size=0,pos=0,cached=UINT64_MAX;bool valid=false,failed=false;
 std::array<uint8_t,chunkBytes> plain{},cipher{};
 bool fetch(uint64_t page){
  if(failed||!valid||page>=((size+chunkBytes-1)/chunkBytes))return false;
  if(cached==page)return true;
  auto n=size_t(std::min(chunkBytes,size-page*chunkBytes));std::array<uint8_t,tagBytes> tag{};
  input.clear();input.seekg(std::streamoff(headerBytes+page*(chunkBytes+tagBytes)));
  if(!input.read(reinterpret_cast<char*>(cipher.data()),n)||!input.read(reinterpret_cast<char*>(tag.data()),tag.size())||
     !crypt(false,key,h,page,std::span<const uint8_t>(cipher).first(n),std::span<uint8_t>(plain).first(n),tag)){
   failed=true;cached=UINT64_MAX;OPENSSL_cleanse(plain.data(),plain.size());return false;
  }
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
  if(!input.read(reinterpret_cast<char*>(h.data()),h.size())||!std::equal(magic.begin(),magic.end(),h.begin()))return;
  size=get64(h.data()+8);if(size<28||size>maxPlain)return;
  input.seekg(0,std::ios::end);if(input.tellg()!=std::streampos(headerBytes+size+((size+chunkBytes-1)/chunkBytes)*tagBytes)||!derive(master,h,key))return;
  valid=true;if(!fetch(0))valid=false;
 }
 ~ReaderBuffer()override{OPENSSL_cleanse(plain.data(),plain.size());}
 bool ready()const{return valid&&!failed;}
};
class Reader final:public std::istream{
 ReaderBuffer buf;
public:
 Reader(const std::filesystem::path& path,const Key& key):std::istream(nullptr),buf(path,key){rdbuf(&buf);if(!buf.ready())setstate(std::ios::badbit);}
};
inline constexpr size_t readerBudget=sizeof(Reader)+4096;
inline std::unique_ptr<std::istream> open(const std::filesystem::path& path,bool& encrypted){
 auto plain=std::make_unique<std::ifstream>(path,std::ios::binary);if(!*plain)return {};
 encrypted=isProtected(*plain);if(!encrypted)return plain;
 Key key;if(!configuredKey(key))return {};
 auto stream=std::make_unique<Reader>(path,key);if(!*stream)return {};return stream;
}
}
