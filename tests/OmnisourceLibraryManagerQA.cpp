#include "OmnisourceLibrary.h"
#include "OmnisourceImport.h"
#include "OmnisourceLoader.h"
#include <chrono>
#include <iostream>
using namespace cosmos::omnisource;
namespace lib=library;
namespace pb=protected_bank;
namespace fs=std::filesystem;
int main(){
 auto root=fs::temp_directory_path()/("omni-manager-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 fs::create_directories(root/"library");fs::create_directories(root/"source");
 struct Cleanup{fs::path p;~Cleanup(){pb::setLocalKeyLocation({});std::error_code e;fs::remove_all(p,e);}} cleanup{root};
 auto src=root/"source",dst=root/"library",sfz=src/"fixture.sfz",plain=src/"fixture.omnisource",enc=src/"protected.omnisource";
 std::ofstream(sfz)<<"<region> sample=fixture.wav key=60 end=4096";
 {std::ofstream wav(src/"fixture.wav",std::ios::binary);
  auto put=[&](uint32_t x,int n){for(int i=0;i<n;++i)wav.put(char(x>>(8*i)));};
  wav.write("RIFF",4);put(36+8192,4);wav.write("WAVEfmt ",8);put(16,4);put(1,2);put(1,2);put(48000,4);put(96000,4);put(2,2);put(16,2);wav.write("data",4);put(8192,4);
  for(unsigned i=0;i<4096;++i)put(uint16_t(i%32<16?8192:-8192),2);}
 std::string err;{std::ofstream out(plain,std::ios::binary);if(!importSfz(sfz,out,Metadata{"Manager QA","Acoustic","",""},{},err))return 1;}
 // Real PCM preview (not an oscillator waveform); signed stereo/mono
 // magnitude normalization is display-only, and missing pages are not requested.
 LoadedInstrument previewBank;{std::ifstream in(plain,std::ios::binary);if(!loadInstrument(in,previewBank))return 28;}
 std::array<float,2048> points{};if(!attackPreview(previewBank,points)||*std::max_element(points.begin(),points.end())!=1.f||*std::min_element(points.begin(),points.end())!=-1.f)return 29;
 LoadedInstrument diskPreview;if(!loadStreamedInstrument(plain,diskPreview,134217728)||!diskPreview.samples[0].streamed||!diskPreview.samples[0].pcm.empty())return 32;
 std::array<float,2048> diskPoints{};if(!attackPreview(diskPreview,diskPoints)||points!=diskPoints)return 33;
 // Full representative PCM overview must include frames beyond pinned pages.
 auto longSfz=src/"long.sfz",longBank=src/"long.omnisource";
 std::ofstream(longSfz)<<"<region> sample=long.wav key=60";
 constexpr uint32_t frames=65536;
 {std::ofstream wav(src/"long.wav",std::ios::binary);
  auto put=[&](uint32_t x,int n){for(int i=0;i<n;++i)wav.put(char(x>>(8*i)));};
  wav.write("RIFF",4);put(36+frames*2,4);wav.write("WAVEfmt ",8);put(16,4);put(1,2);put(1,2);put(48000,4);put(96000,4);put(2,2);put(16,2);wav.write("data",4);put(frames*2,4);
  for(unsigned i=0;i<frames;++i)put(uint16_t(i<frames/2?4096:-16384),2);}
 {std::ofstream out(longBank,std::ios::binary);if(!importSfz(longSfz,out,Metadata{"Long QA","Acoustic","",""},{},err))return 34;}
 LoadedInstrument fullResident,fullStream;{std::ifstream in(longBank,std::ios::binary);if(!loadInstrument(in,fullResident))return 35;}
 if(!loadStreamedInstrument(longBank,fullStream,134217728)||!fullPreview(fullResident,points)||!fullPreview(fullStream,diskPoints)||points!=diskPoints||points.front()!=.25f||points.back()!=-1.f)return 36;
 auto generated=dst/"fixture.omnisource",existing=dst/"original.omnisource";
 fs::copy_file(plain,generated);fs::copy_file(plain,existing);
 if(lib::exactDuplicate(dst,generated)!=fs::canonical(existing))return 30;
 fs::remove(existing);if(lib::exactDuplicate(dst,generated))return 31;fs::remove(generated);
 pb::Key key,wrong;if(RAND_bytes(key.bytes.data(),32)!=1||RAND_bytes(wrong.bytes.data(),32)!=1)return 2;
 auto keyFile=src/"key",wrongFile=src/"wrong";
 for(auto pair:{std::pair{keyFile,&key},std::pair{wrongFile,&wrong}}){std::ofstream out(pair.first,std::ios::binary);out.write(reinterpret_cast<const char*>(pair.second->bytes.data()),32);}
 {std::ifstream in(plain,std::ios::binary);std::ofstream out(enc,std::ios::binary);if(!pb::sealLossless(in,out,key))return 3;}
 #ifdef _WIN32
 if(_putenv_s("OMNISOURCE_KEY_FILE","")!=0)return 4;
 #else
 if(unsetenv("OMNISOURCE_KEY_FILE")!=0)return 4;
 #endif
 using R=lib::InstallResult;
 auto relative=fs::u8path("Acoustic/Violoncelle é.omnisource");
 if(lib::install(dst,enc,relative)!=R::integrity||fs::exists(dst/relative))return 5;
 pb::setLocalKeyLocation(wrongFile);
 if(lib::install(dst,enc,relative)!=R::integrity||fs::exists(dst/relative))return 6;
 pb::setLocalKeyLocation(keyFile);
 if(lib::install(dst,enc,relative)!=R::success||lib::install(dst,plain,relative)!=R::exists)return 7;
 auto read=[](const fs::path& p){std::ifstream in(p,std::ios::binary);return std::vector<char>((std::istreambuf_iterator<char>(in)),{});};
 if(read(dst/relative)!=read(enc))return 8;
 uint32_t crc=0;if(!lib::verifyBank(dst/relative,&crc))return 9;
 auto renamed=fs::path("User")/"renamed.omnisource";fs::create_directories(dst/"User");fs::rename(dst/relative,dst/renamed);
 if(lib::locate(dst,relative,crc)!=lib::resolve(dst,renamed))return 10;
 if(lib::install(dst,plain,relative)!=R::success)return 11;
 if(lib::locate(dst,"missing.omnisource",crc))return 12; // ambiguous
 if(lib::locate(dst,relative,crc)!=lib::resolve(dst,relative))return 13;
 auto corrupt=src/"corrupt.omnisource";fs::copy_file(enc,corrupt);
 {std::fstream out(corrupt,std::ios::in|std::ios::out|std::ios::binary);out.seekg(-1,std::ios::end);char c=0;out.get(c);out.seekp(-1,std::ios::end);out.put(c^1);}
 if(lib::install(dst,corrupt,"User/bad.omnisource")!=R::integrity||fs::exists(dst/"User/bad.omnisource"))return 14;
 if(lib::install(dst,plain,"../escape.omnisource")!=R::invalid)return 15;
 for(auto& x:fs::recursive_directory_iterator(dst))if(x.path().filename().string().starts_with(".install-"))return 16;
 // Configured environment remains authoritative even if a local key exists.
 #ifdef _WIN32
 if(_putenv_s("OMNISOURCE_KEY_FILE",wrongFile.string().c_str())!=0)return 18;
 #else
 if(setenv("OMNISOURCE_KEY_FILE",wrongFile.string().c_str(),1)!=0)return 18;
 #endif
 if(lib::verifyBank(dst/renamed))return 19;
 #ifdef _WIN32
 if(_putenv_s("OMNISOURCE_KEY_FILE","")!=0)return 20;
 #else
 if(unsetenv("OMNISOURCE_KEY_FILE")!=0)return 20;
 #endif
 if(!lib::verifyBank(dst/renamed))return 21;
 // User-created folders and nested categories must remain discoverable.
 auto nested=fs::u8path("Mes instruments/Cello 1/banque.omnisource");
 fs::create_directories((dst/nested).parent_path());fs::rename(dst/renamed,dst/nested);
 if(lib::relativeTo(dst,dst/nested)!=nested||lib::resolve(dst,nested)!=fs::canonical(dst/nested))return 22;
 fs::remove(dst/relative);
 if(lib::locate(dst,renamed,crc)!=lib::resolve(dst,nested)||lib::locate(dst,{},crc)!=lib::resolve(dst,nested))return 23;
 if(lib::scan(dst).size()!=1)return 24;
 fs::copy_file(dst/nested,dst/"duplicate.omnisource");
 if(lib::locate(dst,{},crc))return 25;
 fs::remove(dst/"duplicate.omnisource");
 if(lib::resolve(dst,"Mes instruments/../duplicate.omnisource"))return 26;
 std::error_code linkError;
 fs::create_directory_symlink(src,dst/"external-link",linkError);
 if(!linkError&&(lib::resolve(dst,"external-link/protected.omnisource")||lib::scan(dst).size()!=1))return 27;
 pb::setLocalKeyLocation({});if(lib::verifyBank(dst/nested))return 17;
 std::cout<<"Acoustic playback: resident/streaming PCM preview parity and exact duplicate reuse PASS\n";
 std::cout<<"Library manager: verified install, exact protected bytes, no overwrite, missing/wrong key, CRC relocation, ambiguous refusal, corruption and cleanup PASS\n";
 return 0;
}
