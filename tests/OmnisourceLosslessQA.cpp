#include "OmnisourceImport.h"
#include "OmnisourceLibrary.h"
#include <chrono>
#include <iostream>
#include <random>
#include <bit>
using namespace cosmos::omnisource;
namespace pb=cosmos::omnisource::protected_bank;
namespace fs=std::filesystem;
static std::vector<uint8_t> readAll(const fs::path& p){
 std::ifstream in(p,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};
}
static bool writeAll(const fs::path& p,std::span<const uint8_t> bytes){
 std::ofstream out(p,std::ios::binary);return bool(out.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size())));
}
static bool protect(const fs::path& p,const fs::path& q,const pb::Key& key,bool lossless){
 std::ifstream in(p,std::ios::binary);std::ofstream out(q,std::ios::binary);
 return lossless?pb::sealLossless(in,out,key):pb::seal(in,out,key);
}
static bool equalReader(std::istream& r,const std::vector<uint8_t>& bytes){
 r.clear();r.seekg(0);
 std::vector<uint8_t> decoded(bytes.size());
 if(!r.read(reinterpret_cast<char*>(decoded.data()),std::streamsize(decoded.size()))||decoded!=bytes)return false;
 std::mt19937 gen(19037);
 for(int i=0;i<64;++i){
  auto at=size_t(gen())%bytes.size();auto count=std::min(bytes.size()-at,size_t(9000));
  r.clear();r.seekg(std::streamoff(at));if(!r.read(reinterpret_cast<char*>(decoded.data()),std::streamsize(count))||
       !std::equal(decoded.begin(),decoded.begin()+count,bytes.begin()+at))return false;
 }
 for(auto at:{size_t(0),size_t(pb::chunkBytes-7),size_t(pb::chunkBytes),bytes.size()-1}){
  if(at>=bytes.size())continue;
  auto n=std::min(size_t(64),bytes.size()-at);r.clear();r.seekg(std::streamoff(at));
  if(!r.read(reinterpret_cast<char*>(decoded.data()),std::streamsize(n))||!std::equal(decoded.begin(),decoded.begin()+n,bytes.begin()+at))return false;
 }
 r.clear();r.seekg(0,std::ios::end);if(r.tellg()!=std::streampos(bytes.size()))return false;
 r.seekg(1,std::ios::end);if(r)return false;r.clear();r.seekg(-1,std::ios::beg);if(r)return false;
 return true;
}
static bool equalStream(std::istream& r,const fs::path& path){
 std::ifstream original(path,std::ios::binary);r.clear();r.seekg(0);
 std::array<char,65536> a{},b{};
 while(original){
  original.read(a.data(),a.size());const auto n=original.gcount();
  if(n&&(!r.read(b.data(),n)||!std::equal(a.begin(),a.begin()+n,b.begin())))return false;
 }
 return original.eof()&&r.peek()==std::char_traits<char>::eof();
}
static bool configureKey(const fs::path& path){
 const auto value=path.string();
#ifdef _WIN32
 return _putenv_s("OMNISOURCE_KEY_FILE",value.c_str())==0;
#else
 return setenv("OMNISOURCE_KEY_FILE",value.c_str(),1)==0;
#endif
}
static bool makeWave(const fs::path& p,unsigned type,unsigned bits,unsigned channels){
 constexpr unsigned frames=150037;const unsigned width=bits/8,align=channels*width,length=frames*align;
 std::ofstream out(p,std::ios::binary);
 auto put=[&](uint32_t x,unsigned n){for(unsigned j=0;j<n;++j)out.put(char(x>>(8*j)));};
 out.write("RIFF",4);put(36+length+length%2,4);out.write("WAVEfmt ",8);put(16,4);put(type,2);put(channels,2);put(48000,4);put(48000*align,4);put(align,2);put(bits,2);out.write("data",4);put(length,4);
 for(unsigned i=0;i<frames;++i)for(unsigned j=0;j<channels;++j){
  const auto x=j?-0.5f:0.25f;
  uint32_t v=type==3?std::bit_cast<uint32_t>(x):bits==8?uint32_t(128+x*128):uint32_t(int64_t(double(x)*double(uint64_t(1)<<(bits-1))));
  put(v,width);
 }
 if(length%2)out.put(0);
 return bool(out);
}
int main(int argc,char** argv){
 auto root=fs::temp_directory_path()/("omni-lossless-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 fs::create_directories(root);
 struct Cleanup{fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{root};
 auto fail=[](const char* msg){std::cerr<<"FAIL: "<<msg<<"\n";return 1;};
 pb::Key key,wrong;if(RAND_bytes(key.bytes.data(),32)!=1||RAND_bytes(wrong.bytes.data(),32)!=1)return fail("random key");
 const auto legacy=root/"plain.omnisource",old=root/"v1.omnisource",enc=root/"lossless.omnisource",tamper=root/"tamper.omnisource";
 std::mt19937 rng(4567);size_t rawPages=0,compressedPages=0;
 uint64_t rawTotal=0,storedTotal=0;
 // Byte exactness including a single page, exact page lengths, partial pages,
 // compressible and incompressible data from a reproducible PRNG.
 for(size_t size:{size_t(1),size_t(65434),size_t(65435),size_t(65536),size_t(65537),size_t(4*65536+117)}){
  std::vector<uint8_t> audio(size);for(size_t i=0;i<size;++i)audio[i]=(i/pb::chunkBytes)%2?uint8_t(rng()):uint8_t(i&3);
  std::array<uint8_t,1> a{1},b{2};
  std::array<Payload,3> payload{{{Kind::manifest,1,a},{Kind::mapping,2,b},{Kind::audio,3,audio}}};
  {std::ofstream out(legacy,std::ios::binary);if(!writeVerified(out,payload))return fail("sealed fixture");}
  if(!protect(legacy,enc,key,true)||!protect(legacy,old,key,false))return fail("seal");
  const auto bytes=readAll(legacy),packed=readAll(enc);
  {pb::Reader reader(enc,key),previous(old,key);if(!reader||!previous||!equalReader(reader,bytes)||!equalReader(previous,bytes))return fail("byte/seek equivalence");}
  {pb::Reader invalid(enc,wrong);if(invalid)return fail("wrong key");}
  for(uint64_t page=0;page<pb::pageCount(bytes.size());++page){
   const auto* entry=packed.data()+pb::headerBytes+page*pb::indexBytes;
   const auto codec=pb::get64(entry+24);if(codec==0)++rawPages;else if(codec==1)++compressedPages;else return fail("codec");
  }
  rawTotal+=bytes.size();storedTotal+=packed.size();
 }
 if(!rawPages||!compressedPages||storedTotal>=rawTotal)return fail("compression and fallback");
 std::cout<<"LOSSLESS_BYTE_MATRIX,plain_bytes,"<<rawTotal<<",container_bytes,"<<storedTotal<<",raw_pages,"<<rawPages<<",compressed_pages,"<<compressedPages<<"\n";
 // The last fixture has several pages including a compressed first page.
 const auto packed=readAll(enc);
 auto rejects=[&](std::vector<uint8_t> bytes){
  if(!writeAll(tamper,bytes))return false;pb::Reader r(tamper,key);std::vector<Entry> idx;return !r||!openVerified(r,idx);
 };
 for(auto at:{size_t(16),size_t(pb::headerBytes),size_t(pb::headerBytes+8),size_t(pb::headerBytes+16),size_t(pb::headerBytes+24),
              size_t(pb::headerBytes+pb::indexBytes+8),size_t(pb::dataStart(pb::get64(packed.data()+8))),packed.size()-1}){
  auto changed=packed;changed[at]^=1;if(!rejects(std::move(changed)))return fail("tamper");
 }
 auto changed=packed;changed.pop_back();if(!rejects(changed))return fail("truncation");
 changed=packed;changed.push_back(1);if(!rejects(changed))return fail("trailing bytes");
 changed=packed;std::swap_ranges(changed.begin()+pb::headerBytes,changed.begin()+pb::headerBytes+pb::indexBytes,changed.begin()+pb::headerBytes+pb::indexBytes);
 if(!rejects(changed))return fail("index reorder");
 for(auto offset:{size_t(0),size_t(8),size_t(16),size_t(24)}){
  changed=packed;pb::put64(changed.data()+pb::headerBytes+offset,UINT64_MAX);if(!rejects(changed))return fail("malformed length/offset/codec");
 }
 // Authenticated but malformed DEFLATE data must be rejected too; construct a
 // valid GCM tag using the test-only key so codec validation is exercised.
 {
  pb::Header h{};std::copy_n(packed.data(),h.size(),h.data());pb::Key derived;if(!pb::derive(key,h,derived))return fail("derive");
  pb::PageIndex entry{};std::copy_n(packed.data()+pb::headerBytes,entry.size(),entry.data());
  const uint64_t off=pb::get64(entry.data());const size_t n=size_t(pb::get64(entry.data()+8));
  if(pb::get64(entry.data()+24)!=1)return fail("fixture compressed");
  std::vector<uint8_t> invalid(n,0xff),cipher(n);std::array<uint8_t,pb::tagBytes> tag{};
  if(!pb::crypt(true,derived,h,0,invalid,cipher,tag,entry))return fail("fixture tag");
  changed=packed;std::copy(cipher.begin(),cipher.end(),changed.begin()+off);std::copy(tag.begin(),tag.end(),changed.begin()+off+n);
  if(!rejects(changed))return fail("authenticated invalid DEFLATE");
 }
 // A valid DEFLATE stream which expands beyond the authenticated raw length,
 // or has trailing data, cannot be accepted by the bounded decoder.
 {
  pb::InflateWorkspace w;std::array<uint8_t,8192> zeros{},decoded{},data{};
  uLongf n=data.size();if(compress2(data.data(),&n,zeros.data(),zeros.size(),Z_BEST_SPEED)!=Z_OK)return fail("deflate fixture");
  if(w.decode(std::span<const uint8_t>(data).first(n),std::span<uint8_t>(decoded).first(4096)))return fail("expansion bound");
  if(w.decode(std::span<const uint8_t>(data).first(n+1),decoded))return fail("trailing deflate bytes");
  if(!w.decode(std::span<const uint8_t>(data).first(n),decoded)||decoded!=zeros)return fail("exact inflate");
 }
 auto keyPath=root/"test-key";
 if(!writeAll(keyPath,key.bytes)||!configureKey(keyPath))return fail("external key");
 {
  bool encrypted=false;size_t reserved=0;
  auto v1=pb::open(old,encrypted,&reserved);
  if(!v1||!encrypted||reserved!=pb::readerBudget)return fail("v1 accounting");
  auto v2=pb::open(enc,encrypted,&reserved);
  if(!v2||!encrypted||reserved!=pb::losslessReaderBudget)return fail("v2 accounting");
  auto unprotected=pb::open(legacy,encrypted,&reserved);
  if(!unprotected||encrypted||reserved!=0)return fail("unprotected accounting");
 }
 auto sfz=root/"fixture.sfz";std::string err;
 const bool real=argc==2;
 const unsigned formats[][3]={{1,8,1},{1,16,2},{1,24,2},{1,32,1},{3,32,2}};
 for(unsigned f=0;f<(real?1:5);++f){
  if(real)sfz=fs::absolute(fs::u8path(argv[1]));else{
   if(!makeWave(root/"fixture.wav",formats[f][0],formats[f][1],formats[f][2]))return fail("wave fixture");
   std::ofstream(sfz)<<"<region> sample=fixture.wav key=60 end=150037";
  }
  {std::ofstream out(legacy,std::ios::binary);if(!importSfz(sfz,out,Metadata{"Acoustic QA","Acoustic","",""},{},err)){std::cerr<<err;return fail("SFZ import");}}
  if(!protect(legacy,enc,key,true))return fail("lossless PCM protect");
  std::vector<Entry> idx;uint32_t identity=0;uint64_t len=0;
  bool encrypted=false;size_t reserved=0;auto r=pb::open(enc,encrypted,&reserved);
  if(!r||!encrypted||reserved!=pb::losslessReaderBudget||!inspectSealed(*r,idx,identity,len))return fail("inspect");
  auto catalogue=library::inspect(root,enc.filename());
  if(!catalogue||catalogue->checksum!=identity)return fail("lossless catalogue");
  if(!configureKey(root/"missing-key"))return fail("missing key fixture");
  auto locked=library::inspect(root,enc.filename());
  if(!locked||locked->checksum!=-1||!configureKey(keyPath))return fail("lossless locked catalogue");
  if(real?!equalStream(*r,legacy):!equalReader(*r,readAll(legacy)))return fail("PCM bytes");
  r->clear();LoadedInstrument bank;constexpr size_t budget=128u*1024u*1024u;
  if(!loadStreamedInstrument(std::move(r),idx,identity,bank,budget,&err,reserved)){std::cerr<<err;return fail("worker load");}
  if(instrumentMemory(bank)>budget||bank.samples.size()!=size_t(real?540:1)||bank.regions.size()!=size_t(real?1080:1))return fail("memory or mapping");
  auto sample=bank.samples[0].streamed;const auto page=sample->wave.pages()-1;auto frame=page*streamPageFrames;
  sample->source->request(sample->id,page,true);
  for(int i=0;i<2000&&sample->source->pagesRead()==0&&!sample->source->failed();++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));
  float left=0,right=0;if(sample->source->failed()||sample->source->pagesRead()==0||!sample->frame(frame,left,right)||!std::isfinite(left)||!std::isfinite(right))return fail("worker page decode");
  if(!real&&(left!=.25f||right!=(formats[f][2]==2?-.5f:.25f)))return fail("PCM worker sample");
  std::cout<<"LOSSLESS_WORKER,"<<(real?0:formats[f][1])<<",wave_type,"<<(real?0:formats[f][0])<<",channels,"<<(real?0:formats[f][2])<<",plain_bytes,"<<fs::file_size(legacy)<<",container_bytes,"<<fs::file_size(enc)<<",memory_bytes,"<<instrumentMemory(bank)<<",zones,"<<bank.regions.size()<<",samples,"<<bank.samples.size()<<"\n";
  sample.reset();bank={};
  auto small=std::make_unique<pb::Reader>(enc,key);
  if(!*small||!inspectSealed(*small,idx,identity,len))return fail("small budget reader");
  LoadedInstrument rejected;
  if(loadStreamedInstrument(std::move(small),idx,identity,rejected,DiskStreamer::cacheBytes()+pb::losslessReaderBudget-1,&err,pb::losslessReaderBudget))return fail("memory budget must reject");
 }
 std::cout<<"Lossless protected container, authenticated index and worker streaming: PASS\n";
 return 0;
}
