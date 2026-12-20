#include "CosmosEngine.h"
#include <iostream>
#include <iomanip>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <thread>
#include <memory>
#if defined(_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <winioctl.h>
#endif
using namespace cosmos;
using namespace cosmos::omnisource;
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;
static double processCpuSeconds(){
#if defined(_WIN32)
 FILETIME creation{},exit{},kernel{},user{};
 if(!GetProcessTimes(GetCurrentProcess(),&creation,&exit,&kernel,&user))return 0;
 auto ticks=[](FILETIME f){return (uint64_t(f.dwHighDateTime)<<32)|f.dwLowDateTime;};
 return double(ticks(kernel)+ticks(user))*1e-7;
#else
 return double(std::clock())/CLOCKS_PER_SEC;
#endif
}

// Advance the unfinalized CRC through a known zero run without allocating it.
static uint32_t zeroAdvance(uint32_t state,uint64_t count){
 using Matrix=std::array<uint32_t,32>;Matrix m{};const std::array<uint8_t,1> zero{0};
 for(unsigned i=0;i<32;++i)m[i]=crc32Update(uint32_t(1)<<i,zero);
 auto apply=[](const Matrix& a,uint32_t x){uint32_t r=0;for(unsigned i=0;x;++i,x>>=1)if(x&1)r^=a[i];return r;};
 while(count){if(count&1)state=apply(m,state);count>>=1;if(count){Matrix next{};for(unsigned i=0;i<32;++i)next[i]=apply(m,m[i]);m=next;}}
 return state;
}
static constexpr uint64_t edgeFrames=262144;
static bool makeBank(const std::filesystem::path& path,uint64_t target,bool dense,uint64_t& frames){
 constexpr unsigned parts=8;frames=(target/parts)/4;if(frames<2*edgeFrames||frames*4>UINT32_MAX-36)return false;
 std::vector<uint8_t> manifest;Metadata info{"Large bank QA","QA","Liberty Music Software","Synthetic PCM, not a physical instrument",0,0};
 if(!encodeMetadata(info,manifest))return false;
 std::string sfz;for(unsigned j=0;j<parts;++j){
  const auto id=std::to_string(j+3);
  sfz+="<region> sample="+id+".wav key="+std::to_string(48+j)+"\n<region> sample="+id+".wav key="+std::to_string(60+j)+" offset="+std::to_string(frames-edgeFrames)+"\n";
 }
 std::vector<uint8_t> mapping(sfz.begin(),sfz.end());
 std::vector<uint8_t> header(16+24*(parts+2));const char magic[]="OMNISRC";std::copy_n(magic,7,header.begin());
 auto put=[&](size_t p,uint64_t v,unsigned n){for(unsigned i=0;i<n;++i)header[p+i]=uint8_t(v>>(8*i));};
 put(8,1,4);put(12,parts+2,4);uint64_t cursor=header.size();
 auto entry=[&](unsigned i,Kind kind,uint32_t id,uint64_t size){size_t p=16+24*i;put(p,uint32_t(kind),4);put(p+4,id,4);put(p+8,cursor,8);put(p+16,size,8);cursor+=size;};
 entry(0,Kind::manifest,1,manifest.size());entry(1,Kind::mapping,2,mapping.size());
 for(unsigned j=0;j<parts;++j)entry(j+2,Kind::audio,j+3,44+frames*4);
#if defined(_WIN32)
 if(!dense){
  // Windows seek alone does not guarantee a sparse file. Set the attribute
  // explicitly or stop before creating a potentially multi-GB dense fixture.
  HANDLE handle=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(handle==INVALID_HANDLE_VALUE)return false;
  DWORD returned=0;bool sparse=DeviceIoControl(handle,FSCTL_SET_SPARSE,nullptr,0,nullptr,0,&returned,nullptr)!=0;CloseHandle(handle);
  if(!sparse)return false;
 }
#endif
 std::ofstream out(path,std::ios::binary|std::ios::trunc);if(!out)return false;
#if defined(_WIN32)
 if(!dense){auto attr=GetFileAttributesW(path.c_str());if(attr==INVALID_FILE_ATTRIBUTES||!(attr&FILE_ATTRIBUTE_SPARSE_FILE))return false;}
#endif
 uint32_t state=0xffffffffu;
 auto write=[&](std::span<const uint8_t> bytes){state=crc32Update(state,bytes);return bool(out.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size())));};
 std::vector<uint8_t> zeros(1024*1024),edge(edgeFrames*4);
 if(!write(header)||!write(manifest)||!write(mapping))return false;
 for(unsigned j=0;j<parts;++j){
  std::array<uint8_t,44> wav{};auto tag=[&](size_t p,const char* q){std::copy_n(q,4,wav.begin()+p);};
  auto wput=[&](size_t p,uint32_t v,unsigned n){for(unsigned i=0;i<n;++i)wav[p+i]=uint8_t(v>>(8*i));};
  tag(0,"RIFF");wput(4,uint32_t(36+frames*4),4);tag(8,"WAVE");tag(12,"fmt ");wput(16,16,4);wput(20,1,2);wput(22,2,2);
  wput(24,48000,4);wput(28,192000,4);wput(32,4,2);wput(34,16,2);tag(36,"data");wput(40,uint32_t(frames*4),4);
  const uint16_t left=uint16_t(1000*(j+1)),right=uint16_t(-int(left));
  for(size_t p=0;p<edge.size();p+=4){edge[p]=uint8_t(left);edge[p+1]=uint8_t(left>>8);edge[p+2]=uint8_t(right);edge[p+3]=uint8_t(right>>8);}
  if(!write(wav)||!write(edge))return false;
  uint64_t gap=(frames-2*edgeFrames)*4;state=zeroAdvance(state,gap);
  if(dense){while(gap){auto n=size_t(std::min<uint64_t>(gap,zeros.size()));if(!out.write(reinterpret_cast<const char*>(zeros.data()),std::streamsize(n)))return false;gap-=n;}}
  else {out.seekp(std::streamoff(gap),std::ios::cur);if(!out)return false;}
  if(!write(edge))return false;
 }
 std::array<uint8_t,12> footer{};std::copy(integrityMagic.begin(),integrityMagic.end(),footer.begin());uint32_t crc=state^0xffffffffu;
 for(unsigned i=0;i<4;++i)footer[8+i]=uint8_t(crc>>(8*i));
 return bool(out.write(reinterpret_cast<const char*>(footer.data()),12).flush());
}
int main(int argc,char** argv){
 uint64_t size=64ull*1024*1024;bool denseRequested=false,explicitSize=false,strict=false;int seconds=1;auto dir=std::filesystem::temp_directory_path();
 try{for(int i=1;i<argc;++i){std::string arg=argv[i];
  if(arg=="--gb"&&i+1<argc){auto gb=std::stoull(argv[++i]);if(gb<1||gb>20)return 1;size=gb*1000000000ull;explicitSize=true;}
  else if(arg=="--dense")denseRequested=true;else if(arg=="--strict")strict=true;
  else if(arg=="--seconds"&&i+1<argc){seconds=std::stoi(argv[++i]);if(seconds<1||seconds>4)return 1;}
  else if(arg=="--directory"&&i+1<argc)dir=std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(argv[++i])));else return 1;
 }}catch(...){return 1;}
 const bool dense=!explicitSize||denseRequested;
 std::error_code ec;if(!std::filesystem::is_directory(dir,ec)||ec)return 2;
 if(dense){auto space=std::filesystem::space(dir,ec);if(ec||space.available<size+256ull*1024*1024)return 2;}
 auto path=dir/("omnisource-large-"+std::to_string(Clock::now().time_since_epoch().count())+".omnisource");
 struct Cleanup{std::filesystem::path file;~Cleanup(){std::error_code ec;std::filesystem::remove(file,ec);}} cleanup{path};
 // Independent check of slicing CRC versus bit-by-bit and zero-run advancement.
 std::array<uint8_t,8193> data{};for(size_t i=0;i<data.size();++i)data[i]=uint8_t(i*137+5);
 uint32_t slow=0xffffffffu;for(auto b:data){slow^=b;for(int j=0;j<8;++j)slow=(slow>>1)^((slow&1)?0xedb88320u:0u);}
 if(crc32Update(0xffffffffu,data)!=slow)return 3;
 for(size_t split:{1u,7u,8u,63u,8192u})if(crc32Update(crc32Update(0xffffffffu,std::span<const uint8_t>(data).first(split)),std::span<const uint8_t>(data).subspan(split))!=slow)return 3;
 data.fill(0);if(zeroAdvance(0x12345678,8193)!=crc32Update(0x12345678,data))return 3;
 uint64_t frames=0;auto begin=Clock::now();if(!makeBank(path,size,dense,frames))return 4;
 double writeSec=std::chrono::duration<double>(Clock::now()-begin).count();auto fileBytes=std::filesystem::file_size(path);
 LoadedInstrument bank;begin=Clock::now();if(!loadStreamedInstrument(path,bank,32u*1024*1024)||bank.samples.size()!=8||!bank.streamService)return 5;
 double loadSec=std::chrono::duration<double>(Clock::now()-begin).count();
 auto service=bank.streamService;const auto memory=streamedMemory(bank);
 if(memory>32u*1024*1024)return 6;
 // Probe cold pages near the end of each resource, including offsets beyond 4 GiB.
 uint64_t maxOffset=0;for(size_t j=0;j<8;++j){
  auto& sample=*bank.samples[j].streamed;const uint64_t frame=frames-edgeFrames+9*streamPageFrames;
  auto deadline=Clock::now()+2s;float l=0,r=0;bool got=false;
  do{got=sample.frame(frame,l,r);if(!got)std::this_thread::sleep_for(1ms);}while(!got&&Clock::now()<deadline&&!service->failed());
  if(!got||l!=float(1000*(j+1))/32768.f||r!=-l)return 7;
  maxOffset=std::max(maxOffset,sample.wave.entry.offset+sample.wave.data+frame*4);
 }
 // 8 independent native synth parts / 32 active voices, same shared disk bank.
 std::array<std::unique_ptr<Engine>,8> engines;std::array<Patch,8> patches;
 for(int j=0;j<8;++j){
  engines[j]=std::make_unique<Engine>(false);engines[j]->prepareDry(48000);
  auto& p=patches[j];p.master=1;for(auto& x:p.layer){x.enabled=false;x.gain=0;x.osc[0].level=0;}
  auto& l=p.layer[0];l.enabled=true;l.gain=1;l.attack=.001f;l.decay=.01f;l.sustain=1;l.release=.01f;l.filter1.model=l.filter2.model=1;l.osc[0].mode=OscMode::sample;l.osc[0].level=1;l.acoustic[0]=&bank;
  for(int n=0;n<4;++n)engines[j]->noteOn(n,60+j,1);
 }
 constexpr int block=256;int callbacks=seconds*48000/block;std::vector<double> timings;timings.reserve(size_t(callbacks));
 auto firstMiss=service->underruns(),firstRead=service->pagesRead(),firstDrop=service->droppedUrgent(),firstTotalDrop=service->droppedRequests();
 auto start=Clock::now();auto cpuStart=processCpuSeconds();int deadlineMiss=0;bool finite=true;std::array<double,8> energy{};
 for(int i=0;i<callbacks;++i){
  auto now=Clock::now();for(int j=0;j<8;++j){
   std::array<float,block> l{},r{};engines[j]->renderSynth(l.data(),r.data(),block,patches[j]);
   for(int n=0;n<block;++n){finite&=std::isfinite(l[n])&&std::isfinite(r[n]);energy[j]+=double(l[n])*l[n]+double(r[n])*r[n];}
  }
  double us=std::chrono::duration<double,std::micro>(Clock::now()-now).count();timings.push_back(us);if(us>block*1000000./48000)++deadlineMiss;
  std::this_thread::sleep_until(start+std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(double((i+1)*block)/48000)));
 }
 double wall=std::chrono::duration<double>(Clock::now()-start).count(),cpu=100.*(processCpuSeconds()-cpuStart)/wall;
 auto misses=service->underruns()-firstMiss,reads=service->pagesRead()-firstRead,drops=service->droppedUrgent()-firstDrop,totalDrops=service->droppedRequests()-firstTotalDrop;
 std::sort(timings.begin(),timings.end());double p99=timings[size_t(.99*(timings.size()-1))];
 for(double e:energy)if(!(e>0))return 8;
 std::cout<<"file_bytes,dense,write_s,verified_load_s,stream_memory_bytes,max_probed_offset,parts,voices,render_seconds,p99_callback_us,max_callback_us,process_cpu_pct_one_core,cache_misses,urgent_drops,total_drops,worker_pages,evictions,callback_overruns\n";
 std::cout<<fileBytes<<','<<dense<<','<<std::fixed<<std::setprecision(3)<<writeSec<<','<<loadSec<<','<<memory<<','<<maxOffset<<",8,32,"<<seconds<<','<<p99<<','<<timings.back()<<','<<cpu<<','<<misses<<','<<drops<<','<<totalDrops<<','<<reads<<','<<service->evictedPages()<<','<<deadlineMiss<<std::endl;
 if(!finite||service->failed()||reads==0)return 9;
 if(strict&&(misses||drops||deadlineMiss))return 10;
 return 0;
}
