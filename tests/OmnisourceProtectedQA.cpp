#include "OmnisourceImport.h"
#include "OmnisourceLibrary.h"
#include <chrono>
#include <iostream>
using namespace cosmos::omnisource;
namespace pb=cosmos::omnisource::protected_bank;
namespace fs=std::filesystem;
int main(int argc,char** argv){
 auto root=fs::temp_directory_path()/("omni-protected-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 fs::create_directories(root);
 struct Cleanup{fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{root};
 auto sfz=root/"fixture.sfz";
 if(argc==2)sfz=fs::absolute(fs::u8path(argv[1]));
 else{
  constexpr unsigned frames=150000;
  std::ofstream(sfz)<<"<region> sample=fixture.wav key=60 end="<<frames;
  std::ofstream wav(root/"fixture.wav",std::ios::binary);
  auto put=[&](uint32_t x,int n){for(int i=0;i<n;++i)wav.put(char(x>>(8*i)));};
  wav.write("RIFF",4);put(36+frames*2,4);wav.write("WAVEfmt ",8);put(16,4);put(1,2);put(1,2);put(48000,4);put(96000,4);put(2,2);put(16,2);wav.write("data",4);put(frames*2,4);
  for(unsigned i=0;i<frames;++i)put(uint16_t(i%32<16?8192:-8192),2);
 }
 auto plain=root/"legacy.omnisource",enc=root/"protected.omnisource";
 std::string err;{std::ofstream out(plain,std::ios::binary);if(!importSfz(sfz,out,Metadata{"Acoustic QA","Acoustic","",""},{},err)){std::cerr<<err;return 1;}}
 pb::Key key,wrong;if(RAND_bytes(key.bytes.data(),32)!=1||RAND_bytes(wrong.bytes.data(),32)!=1)return 2;
 {std::ifstream in(plain,std::ios::binary);std::ofstream out(enc,std::ios::binary);if(!pb::seal(in,out,key))return 3;}
 {pb::Reader bad(enc,wrong);if(bad)return 4;}
 uint32_t identity=0;std::vector<Entry> index;uint64_t len=0;
 auto reader=std::make_unique<pb::Reader>(enc,key);
 if(!*reader||!inspectSealed(*reader,index,identity,len))return 5;
 {std::ifstream orig(plain,std::ios::binary);std::array<char,4096> a{},b{};
  for(auto at:{uint64_t(0),uint64_t(65520),len/2,len-4096}){
   orig.seekg(at);reader->seekg(at);
   if(!orig.read(a.data(),a.size())||!reader->read(b.data(),b.size())||a!=b)return 6;
  }}
 reader->clear();LoadedInstrument bank;constexpr size_t budget=128u*1024u*1024u;
 if(!loadStreamedInstrument(std::move(reader),index,identity,bank,budget,&err,pb::readerBudget)){
  std::cerr<<err;return 7;}
 if(instrumentMemory(bank)>budget||bank.samples.size()!=size_t(argc==2?540:1)||bank.regions.size()!=size_t(argc==2?1080:1))return 8;
 // Request a non-pinned page; the background disk worker must decrypt and verify it.
 auto sample=bank.samples[0].streamed;auto page=sample->wave.pages()-1;
 sample->source->request(sample->id,page,true);
 for(int i=0;i<2000&&sample->source->pagesRead()==0&&!sample->source->failed();++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 if(sample->source->failed()||sample->source->pagesRead()==0)return 9;
 float left=0,right=0;auto frame=page*streamPageFrames;
 if(!sample->frame(frame,left,right)||!std::isfinite(left)||!std::isfinite(right))return 20;
 if(argc==1&&(left!=.25f||right!=.25f))return 21;
 std::cout<<"Encrypted streaming PASS: "<<bank.regions.size()<<" zones / "<<bank.samples.size()<<" samples / "<<instrumentMemory(bank)<<" bytes\n";
 sample.reset();bank={};
 if(argc==2)return 0; // synthetic fixture below exercises adversarial mutations
 auto readAll=[](const fs::path& p){std::ifstream in(p,std::ios::binary);return std::vector<char>((std::istreambuf_iterator<char>(in)),{});};
 auto bytes=readAll(enc);if(bytes.size()<pb::headerBytes+2*(pb::chunkBytes+pb::tagBytes))return 10;
 auto reject=[&](std::vector<char> candidate){
  auto p=root/"tamper.omnisource";{std::ofstream out(p,std::ios::binary);out.write(candidate.data(),candidate.size());}
  pb::Reader stream(p,key);std::vector<Entry> entries;return !stream||!openVerified(stream,entries);
 };
 for(auto at:{size_t(16),size_t(pb::headerBytes+100),size_t(pb::headerBytes+pb::chunkBytes),size_t(pb::headerBytes+pb::chunkBytes+pb::tagBytes+100),bytes.size()-1}){
  auto changed=bytes;changed[at]^=1;if(!reject(std::move(changed)))return 11;
 }
 auto changed=bytes;changed.pop_back();if(!reject(changed))return 12;
 changed=bytes;std::swap_ranges(changed.begin()+pb::headerBytes,changed.begin()+pb::headerBytes+pb::chunkBytes+pb::tagBytes,changed.begin()+pb::headerBytes+pb::chunkBytes+pb::tagBytes);
 if(!reject(changed))return 13;
 auto second=root/"second.omnisource";{std::ifstream in(plain,std::ios::binary);std::ofstream out(second,std::ios::binary);if(!pb::seal(in,out,key))return 14;}
 if(readAll(second)==bytes)return 15;
 // Locked catalogue entry without a key, then inspect using a synthetic local key file.
 auto keyPath=root/"key";{std::ofstream out(keyPath,std::ios::binary);out.write(reinterpret_cast<const char*>(key.bytes.data()),32);}
 auto setKey=[](const std::string& value){
 #ifdef _WIN32
  return _putenv_s("OMNISOURCE_KEY_FILE",value.c_str())==0;
 #else
  return setenv("OMNISOURCE_KEY_FILE",value.c_str(),1)==0;
 #endif
 };
 if(!setKey((root/"absent-key").string()))return 16;
 auto locked=library::inspect(root,enc.filename());if(!locked||locked->checksum!=-1)return 17;
 if(!setKey(keyPath.string()))return 18;
 auto unlocked=library::inspect(root,enc.filename());if(!unlocked||unlocked->checksum!=identity)return 19;
 std::cout<<"Wrong key, header, ciphertext, tag, page reorder, truncation, randomization and locked catalogue: PASS\n";
 return 0;
}
