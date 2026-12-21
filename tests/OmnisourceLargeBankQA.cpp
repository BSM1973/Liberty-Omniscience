#include "CosmosEngine.h"
#include "CosmosRealtimeClock.h"
#include "OmnisourceDawFixture.h"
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
#if defined(OMNI_PHYSICAL_QA)
 #include "OmnisourcePhysicalDeviceQA.h"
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
static int16_t fixtureValue(unsigned resource,uint64_t relativeFrame){
 return int16_t((int(relativeFrame%1024)-512)*int(resource+1)*4);
}
static bool makeBank(const std::filesystem::path& path,uint64_t target,bool dense,uint64_t& frames,bool dawFixture=false){
 constexpr unsigned parts=8;frames=(target/parts)/4;if(frames<2*edgeFrames||frames*4>UINT32_MAX-36)return false;
 std::vector<uint8_t> manifest;Metadata info{dawFixture?"OMNISOURCE DAW QA":"Large bank QA","QA","Liberty Music Software","Synthetic PCM, not a physical instrument",0,0};
 if(!encodeMetadata(info,manifest))return false;
 std::string sfz;for(unsigned j=0;j<parts;++j){
  const auto id=std::to_string(j+3);
  if(dawFixture){
   for(int n=0;n<4;++n)sfz+="<region> sample="+id+".wav key="+std::to_string(48+j*4+n)+" offset="+std::to_string(frames-edgeFrames)+" loop_mode=loop_continuous loop_start="+std::to_string(frames-edgeFrames)+" loop_end="+std::to_string(frames-1)+"\n";
  }else
  sfz+="<region> sample="+id+".wav key="+std::to_string(48+j)+"\n<region> sample="+id+".wav key="+std::to_string(60+j)+" offset="+std::to_string(frames-edgeFrames)+" loop_mode=loop_continuous loop_start="+std::to_string(frames-edgeFrames)+" loop_end="+std::to_string(frames-1)+"\n";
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
 std::vector<uint8_t> edge(edgeFrames*4);
 if(!write(header)||!write(manifest)||!write(mapping))return false;
 for(unsigned j=0;j<parts;++j){
  std::array<uint8_t,44> wav{};auto tag=[&](size_t p,const char* q){std::copy_n(q,4,wav.begin()+p);};
  auto wput=[&](size_t p,uint32_t v,unsigned n){for(unsigned i=0;i<n;++i)wav[p+i]=uint8_t(v>>(8*i));};
  tag(0,"RIFF");wput(4,uint32_t(36+frames*4),4);tag(8,"WAVE");tag(12,"fmt ");wput(16,16,4);wput(20,1,2);wput(22,2,2);
  wput(24,48000,4);wput(28,192000,4);wput(32,4,2);wput(34,16,2);tag(36,"data");wput(40,uint32_t(frames*4),4);
  for(size_t p=0;p<edge.size();p+=4){const uint16_t left=uint16_t(fixtureValue(j,p/4)),right=uint16_t(-int(fixtureValue(j,p/4)));edge[p]=uint8_t(left);edge[p+1]=uint8_t(left>>8);edge[p+2]=uint8_t(right);edge[p+3]=uint8_t(right>>8);}
  if(!write(wav)||!write(edge))return false;
  uint64_t gap=(frames-2*edgeFrames)*4;
  if(dense){while(gap){auto n=size_t(std::min<uint64_t>(gap,edge.size()));if(!write(std::span<const uint8_t>(edge).first(n)))return false;gap-=n;}}
  else {state=zeroAdvance(state,gap);out.seekp(std::streamoff(gap),std::ios::cur);if(!out)return false;}
  if(!write(edge))return false;
 }
 std::array<uint8_t,12> footer{};std::copy(integrityMagic.begin(),integrityMagic.end(),footer.begin());uint32_t crc=state^0xffffffffu;
 for(unsigned i=0;i<4;++i)footer[8+i]=uint8_t(crc>>(8*i));
 return bool(out.write(reinterpret_cast<const char*>(footer.data()),12).flush());
}
int main(int argc,char** argv){
 uint64_t size=64ull*1024*1024;bool denseRequested=false,explicitSize=false,strict=false,matrix=false,poll=false,reference=false,schedulerOnly=false,physical=false,listDevices=false,storageSweep=false,exportDaw=false,verifyDaw=false;std::string deviceType,deviceName;int seconds=1,selectedRate=48000,selectedBlock=256;auto dir=std::filesystem::temp_directory_path();
 try{for(int i=1;i<argc;++i){std::string arg=argv[i];
  if(arg=="--gb"&&i+1<argc){auto gb=std::stoull(argv[++i]);if(gb<1||gb>20)return 1;size=gb*1000000000ull;explicitSize=true;}
  else if(arg=="--dense")denseRequested=true;else if(arg=="--strict")strict=true;else if(arg=="--matrix")matrix=true;else if(arg=="--poll")poll=true;else if(arg=="--reference")reference=true;else if(arg=="--scheduler-only")schedulerOnly=true;
  else if(arg=="--export-daw")exportDaw=true;else if(arg=="--verify-daw-kit")verifyDaw=true;else if(arg=="--storage-sweep")storageSweep=true;else if(arg=="--physical")physical=true;else if(arg=="--list-devices")listDevices=true;
  else if(arg=="--device-type"&&i+1<argc)deviceType=argv[++i];
  else if(arg=="--device-name"&&i+1<argc)deviceName=argv[++i];
  else if(arg=="--seconds"&&i+1<argc){seconds=std::stoi(argv[++i]);if(seconds<1||seconds>60)return 1;}
  else if(arg=="--rate"&&i+1<argc)selectedRate=std::stoi(argv[++i]);
  else if(arg=="--block"&&i+1<argc)selectedBlock=std::stoi(argv[++i]);
  else if(arg=="--directory"&&i+1<argc)dir=std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(argv[++i])));else return 1;
 }}catch(...){return 1;}
 constexpr std::array<int,6> rates{44100,48000,88200,96000,176400,192000},blocks{32,64,128,256,512,1024};
 if(std::find(rates.begin(),rates.end(),selectedRate)==rates.end()||std::find(blocks.begin(),blocks.end(),selectedBlock)==blocks.end())return 1;
 const bool dawFixture=exportDaw||verifyDaw;
 if(dawFixture&&(exportDaw==verifyDaw||physical||listDevices||matrix||strict||poll||schedulerOnly||reference||storageSweep))return 1;
 #if defined(OMNI_PHYSICAL_QA)
 std::unique_ptr<juce::ScopedJuceInitialiser_GUI> juceInit;
 if(physical||listDevices)juceInit=std::make_unique<juce::ScopedJuceInitialiser_GUI>();
 if(listDevices){if(strict||physical)return 1;juce::AudioDeviceManager manager;cosmos::qa::listPhysicalDevices(manager);return 0;}
 #else
 if(physical||listDevices){std::cerr<<"Use OmnisourcePhysicalDeviceQA from the platform build.\n";return 1;}
 #endif
 if(!physical&&(!deviceType.empty()||!deviceName.empty()))return 1;
 if(storageSweep&&schedulerOnly)return 1;
 if(physical&&(schedulerOnly||poll)){std::cerr<<"Physical audio uses the driver clock, not the software clock.\n";return 1;}
 if(schedulerOnly){
  if(strict)return 1; // Never report a scheduler-only probe as strict audio qualification.
  std::cout<<"rate,frames,expected_callbacks,delivered_callbacks,skipped_callbacks,max_wake_us\n";
  auto probe=[&](int rate,int block){
   auto p=cosmos::qa::RealtimeClock::probe(rate,block,poll?cosmos::qa::RealtimeClock::Mode::poll:cosmos::qa::RealtimeClock::Mode::guardedSleep,seconds);
   std::cout<<rate<<','<<block<<','<<p.expected<<','<<p.delivered<<','<<p.skipped<<','<<p.peakUs<<std::endl;
  };
  if(matrix){for(int rate:rates)for(int block:blocks)probe(rate,block);}else probe(selectedRate,selectedBlock);
  return 0;
 }
 const bool dense=!explicitSize||denseRequested;
 if((physical||storageSweep||dawFixture)&&!dense){std::cerr<<"Physical qualification/storage sweep requires a dense fixture (--dense).\n";return 1;}
 std::error_code ec;if(!std::filesystem::is_directory(dir,ec)||ec)return 2;
 if(dense){auto space=std::filesystem::space(dir,ec);if(ec||space.available<size+256ull*1024*1024)return 2;}
 const auto stem="omnisource-"+std::to_string(Clock::now().time_since_epoch().count());
 auto kitDir=dawFixture?dir/(stem+"-DAW-QA"):std::filesystem::path{};
 if(dawFixture&&!std::filesystem::create_directory(kitDir,ec))return 2;
 auto path=dawFixture?kitDir/"Omnisource-DAW-QA.omnisource":dir/(stem+".omnisource");
 struct Cleanup{std::filesystem::path file,kit;bool keep=false;~Cleanup(){if(keep)return;std::error_code ec;std::filesystem::remove(file,ec);if(!kit.empty()){std::filesystem::remove(kit/"Omnisource-8parts-32voices.mid",ec);std::filesystem::remove(kit,ec);}}} cleanup{path,kitDir};
 // Independent check of slicing CRC versus bit-by-bit and zero-run advancement.
 std::array<uint8_t,8193> data{};for(size_t i=0;i<data.size();++i)data[i]=uint8_t(i*137+5);
 uint32_t slow=0xffffffffu;for(auto b:data){slow^=b;for(int j=0;j<8;++j)slow=(slow>>1)^((slow&1)?0xedb88320u:0u);}
 if(crc32Update(0xffffffffu,data)!=slow)return 3;
 for(size_t split:{1u,7u,8u,63u,8192u})if(crc32Update(crc32Update(0xffffffffu,std::span<const uint8_t>(data).first(split)),std::span<const uint8_t>(data).subspan(split))!=slow)return 3;
 data.fill(0);if(zeroAdvance(0x12345678,8193)!=crc32Update(0x12345678,data))return 3;
 uint64_t frames=0;auto begin=Clock::now();if(!makeBank(path,size,dense,frames,dawFixture))return 4;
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
  if(!got||l!=float(fixtureValue(unsigned(j),9*streamPageFrames))/32768.f||r!=-l)return 7;
  maxOffset=std::max(maxOffset,sample.wave.entry.offset+sample.wave.data+frame*4);
 }
 if(dawFixture){
  if(bank.regions.size()!=32)return 7;
  for(int j=0;j<8;++j)for(int n=0;n<4;++n){
   const int key=48+j*4+n;const int region=performanceRegion(bank,key,90,Trigger::attack,{});
   if(region<0||bank.regionSamples[size_t(region)]!=size_t(j))return 7;
   MultisampleVoice voice;if(!startInstrumentVoice(bank,key,90,48000,voice)||!voice.active||voice.step!=1.)return 7;
  }
  if(!cosmos::qa::saveDawMidiFixture(kitDir/"Omnisource-8parts-32voices.mid"))return 7;
  cleanup.keep=exportDaw;
  std::cout<<"DAW fixture verified: "<<fileBytes<<" bytes, 32 regions, 8 MIDI channels, 60 seconds. ";auto utf8=kitDir.u8string();std::cout.write(reinterpret_cast<const char*>(utf8.data()),std::streamsize(utf8.size()));std::cout<<std::endl;
  return 0;
 }
 // Dispersed cold application-cache probes cover the middle of every
 // resource, not just the short loop region. OS caching is not bypassed.
 uint64_t spreadProbes=0;double spreadMaxUs=0;
 if(storageSweep||physical){
  if(!service->clearCacheAtQuiescence())return 7;
  for(size_t j=0;j<8;++j){
   auto& sample=*bank.samples[j].streamed;
   for(uint64_t k=1;k<=16;++k){
    const uint64_t frame=edgeFrames+(frames-2*edgeFrames)*k/17;
    auto started=Clock::now(),deadline=started+2s;float l=0,r=0;bool got=false;
    do{got=sample.frame(frame,l,r);if(!got)std::this_thread::sleep_for(1ms);}while(!got&&Clock::now()<deadline&&!service->failed());
    if(!got||l!=float(fixtureValue(unsigned(j),frame))/32768.f||r!=-l)return 7;
    ++spreadProbes;spreadMaxUs=std::max(spreadMaxUs,std::chrono::duration<double,std::micro>(Clock::now()-started).count());
   }
  }
  std::cerr<<"Dense spread probes: "<<spreadProbes<<"; max application-cache reload us: "<<spreadMaxUs<<std::endl;
 }
 #if defined(OMNI_PHYSICAL_QA)
 if(physical){
  std::cout<<"file_bytes,dense,verified_load_s,stream_memory_bytes,dense_spread_probes,max_spread_probe_us,device_type,device_name,requested_rate,requested_block,actual_rate,actual_block,parts,voices,requested_seconds,expected_callbacks,rendered_callbacks,invalid_blocks,max_callback_us,callback_overruns,host_timestamps,host_timestamp_gaps,host_timestamp_invalid,max_host_interval_us,observed_span_seconds,callback_arrival_gaps,max_callback_interval_us,reference_path,xruns_before,xruns_after,cache_misses,urgent_drops,total_drops,worker_pages,evictions,finite_audio,structural_pass,strict_pass,status\n";
  int cases=0,passed=0;bool allValid=true;
  auto run=[&](int rate,int block){
   if(!service->clearCacheAtQuiescence()){allValid=false;return;}
   auto miss=service->underruns(),drop=service->droppedUrgent(),total=service->droppedRequests(),pages=service->pagesRead(),evict=service->evictedPages();
   auto result=cosmos::qa::runPhysicalDeviceCase(bank,rate,block,seconds,deviceType,deviceName,reference);
   miss=service->underruns()-miss;drop=service->droppedUrgent()-drop;total=service->droppedRequests()-total;pages=service->pagesRead()-pages;evict=service->evictedPages()-evict;
   auto& t=result.timing;
   const bool valid=t.structural(result.correctFormat,result.finiteEnergy,result.deviceStable,!service->failed(),pages);
   const bool pass=t.strict(valid,result.xrunsBefore,result.xrunsAfter,miss,drop);
   ++cases;allValid&=valid;passed+=pass;
   std::cout<<fileBytes<<','<<dense<<','<<loadSec<<','<<memory<<','<<spreadProbes<<','<<spreadMaxUs<<','<<cosmos::qa::csvQuote(result.deviceType)<<','<<cosmos::qa::csvQuote(result.deviceName)<<','<<rate<<','<<block<<','<<result.actualRate<<','<<result.actualBlock<<",8,32,"<<seconds<<','<<t.expectedCallbacks<<','<<t.callbacks<<','<<t.invalidBlocks<<','<<t.maxCallbackUs<<','<<t.overruns<<','<<t.timestampCount<<','<<t.timestampGaps<<','<<t.timestampInvalid<<','<<t.maxArrivalUs<<','<<t.observedSeconds()<<','<<t.arrivalGaps<<','<<t.maxCallbackIntervalUs<<','<<reference<<','<<result.xrunsBefore<<','<<result.xrunsAfter<<','<<miss<<','<<drop<<','<<total<<','<<pages<<','<<evict<<','<<result.finiteEnergy<<','<<valid<<','<<pass<<','<<result.status<<std::endl;
  };
  if(matrix){for(int rate:rates)for(int block:blocks)run(rate,block);}else run(selectedRate,selectedBlock);
  std::cerr<<"OMNISOURCE physical strict cases: "<<passed<<'/'<<cases<<"; hardware format/structural gate: "<<(allValid?"PASS":"INCOMPLETE/FAIL")<<std::endl;
  if(!allValid||cases!=(matrix?36:1))return 9;
  return passed==cases?0:10; // physical mode cannot soften the strict gate
 }
 #endif
 // The synthetic region loops for endurance. No audio device is opened:
 // the independent native synth parts are called on a paced host-like clock.
 std::cout<<"file_bytes,dense,write_s,verified_load_s,stream_memory_bytes,max_probed_offset,rate,frames,parts,voices,requested_seconds,expected_callbacks,rendered_callbacks,skipped_callbacks,p99_callback_us,max_callback_us,p99_wake_us,max_wake_us,process_cpu_pct_one_core,cache_misses,urgent_drops,total_drops,worker_pages,evictions,dsp_overruns,deadline_misses,finite_audio,strict_pass,reference_path,p50_callback_us,dense_spread_probes,max_spread_probe_us\n";
 int cases=0,passed=0;bool allValid=true;
 auto runCase=[&](int rate,int block){
  if(!service->clearCacheAtQuiescence()){allValid=false;return;}
  std::array<std::unique_ptr<Engine>,8> engines;std::array<Patch,8> patches;
  for(int j=0;j<8;++j){
   engines[j]=std::make_unique<Engine>(false);engines[j]->prepareDry(rate);
   auto& p=patches[j];p.master=1;p.experimentalMatrixFast=!reference;for(auto& x:p.layer){x.enabled=false;x.gain=0;x.osc[0].level=0;}
   auto& l=p.layer[0];l.enabled=true;l.gain=1;l.attack=.001f;l.decay=.01f;l.sustain=1;l.release=.01f;l.filter1.model=l.filter2.model=1;l.osc[0].mode=OscMode::sample;l.osc[0].level=1;l.acoustic[0]=&bank;
   for(int n=0;n<4;++n)engines[j]->noteOn(n,60+j,1);
  }
  int expected=seconds*rate/block;std::vector<double> timings,wakes;timings.reserve(size_t(expected));wakes.reserve(size_t(expected));
  auto firstMiss=service->underruns(),firstRead=service->pagesRead(),firstDrop=service->droppedUrgent(),firstTotalDrop=service->droppedRequests(),firstEvict=service->evictedPages();
  // Deadline remains tied to absolute slot number, not to the previous callback.
  const cosmos::qa::RealtimeClock timer{rate,block,Clock::now()+10ms};
  const auto mode=poll?cosmos::qa::RealtimeClock::Mode::poll:cosmos::qa::RealtimeClock::Mode::guardedSleep;
  const auto cpuStart=processCpuSeconds();int skipped=0,overruns=0,deadlineMiss=0;bool finite=true;std::array<double,8> energy{};
  std::array<float,1024> l{},r{};
  for(int slot=0;slot<expected;){
   const auto target=timer.at(slot),now=cosmos::qa::RealtimeClock::wait(target,mode),deadline=timer.at(slot+1);
   const double wake=std::chrono::duration<double,std::micro>(now-target).count();
   if(now>=deadline){int next=timer.nextSlot(slot,expected,now);skipped+=next-slot;slot=next;continue;}
   for(int j=0;j<8;++j){
    std::fill_n(l.data(),block,0.f);std::fill_n(r.data(),block,0.f);engines[j]->renderSynth(l.data(),r.data(),block,patches[j]);
    for(int n=0;n<block;++n){finite&=std::isfinite(l[n])&&std::isfinite(r[n]);energy[j]+=double(l[n])*l[n]+double(r[n])*r[n];}
   }
   auto done=Clock::now();double us=std::chrono::duration<double,std::micro>(done-now).count();timings.push_back(us);wakes.push_back(wake);
   if(us>block*1000000./rate)++overruns;if(done>deadline)++deadlineMiss;++slot;
  }
  double wall=std::chrono::duration<double>(Clock::now()-timer.start).count(),cpu=100.*(processCpuSeconds()-cpuStart)/std::max(wall,.001);
  auto misses=service->underruns()-firstMiss,reads=service->pagesRead()-firstRead,drops=service->droppedUrgent()-firstDrop,totalDrops=service->droppedRequests()-firstTotalDrop,evicts=service->evictedPages()-firstEvict;
  auto percentile=[](std::vector<double>& x){if(x.empty())return std::pair{0.,0.};std::sort(x.begin(),x.end());return std::pair{x[size_t(.99*(x.size()-1))],x.back()};};
  auto [p99,peak]=percentile(timings);auto [wake99,wakePeak]=percentile(wakes);
  for(double e:energy)finite&=e>0;
  bool valid=finite&&!service->failed()&&reads>0&&int(timings.size())+skipped==expected;
  bool pass=valid&&!skipped&&!overruns&&!deadlineMiss&&!misses&&!drops;
  ++cases;passed+=pass;allValid&=valid;
  std::cout<<fileBytes<<','<<dense<<','<<std::fixed<<std::setprecision(3)<<writeSec<<','<<loadSec<<','<<memory<<','<<maxOffset<<','<<rate<<','<<block<<",8,32,"<<seconds<<','<<expected<<','<<timings.size()<<','<<skipped<<','<<p99<<','<<peak<<','<<wake99<<','<<wakePeak<<','<<cpu<<','<<misses<<','<<drops<<','<<totalDrops<<','<<reads<<','<<evicts<<','<<overruns<<','<<deadlineMiss<<','<<finite<<','<<pass<<','<<reference<<','<<(timings.empty()?0.:timings[timings.size()/2])<<','<<spreadProbes<<','<<spreadMaxUs<<std::endl;
 };
 if(matrix){for(int rate:rates)for(int block:blocks)runCase(rate,block);}else runCase(selectedRate,selectedBlock);
 std::cerr<<"OMNISOURCE strict cases: "<<passed<<'/'<<cases<<"; finite/structural gate: "<<(allValid?"PASS":"FAIL")<<std::endl;
 if(!allValid||cases!=(matrix?36:1))return 9;
 if(strict&&passed!=cases)return 10;
 return 0;
}
