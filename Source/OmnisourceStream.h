#pragma once
#include "OmnisourceIntegrity.h"
#include <atomic>
#include <bit>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <thread>
#include <cmath>

namespace cosmos::omnisource {
inline constexpr uint64_t streamPageFrames=4096;
// RIFF resources can be indexed without allocating or reading their full PCM.
struct WaveLayout {
 Entry entry{};uint64_t data=0,frames=0;unsigned type=0,channels=0,rate=0,width=0;
 uint64_t pages()const{return (frames+streamPageFrames-1)/streamPageFrames;}
 size_t pageSamples(uint64_t page)const{return size_t(std::min(streamPageFrames,frames-page*streamPageFrames))*channels;}
};
inline bool indexWave(std::istream& in,const Entry& entry,WaveLayout& result){
 result={};std::array<uint8_t,16> b{};
 auto read=[&](uint64_t pos,size_t n){return readSlice(in,entry,pos,std::span<uint8_t>(b).first(n));};
 auto tag=[&](size_t p,const char* s){return std::memcmp(b.data()+p,s,4)==0;};
 auto u16=[&](size_t p){return unsigned(b[p])|(unsigned(b[p+1])<<8);};
 auto u32=[&](size_t p){uint32_t x=0;for(unsigned i=0;i<4;++i)x|=uint32_t(b[p+i])<<(8*i);return x;};
 if(entry.size<12||!read(0,12)||!tag(0,"RIFF")||!tag(8,"WAVE")||uint64_t(u32(4))+8!=entry.size)return false;
 WaveLayout w;w.entry=entry;bool fmt=false,data=false;uint64_t bytes=0;
 unsigned chunks=0;for(uint64_t p=12;p<entry.size;){
  if(++chunks>65536)return false;
  if(entry.size-p<8||!read(p,8))return false;
  const uint64_t len=u32(4),start=p+8;
  if(len>entry.size-start||len%2>entry.size-start-len)return false;
  if(tag(0,"fmt ")){
   if(fmt||len<16||!read(start,16))return false;fmt=true;
   w.type=u16(0);w.channels=u16(2);w.rate=u32(4);unsigned align=u16(12),bits=u16(14);w.width=bits/8;
   if((w.channels!=1&&w.channels!=2)||w.rate<8000||w.rate>384000||
      !((w.type==1&&(bits==8||bits==16||bits==24||bits==32))||(w.type==3&&bits==32))||
      align!=w.channels*w.width||u32(8)!=w.rate*align)return false;
  }else if(tag(0,"data")){if(data||!len)return false;data=true;w.data=start;bytes=len;}
  p=start+len+len%2;
 }
 if(!fmt||!data||bytes%(w.channels*w.width))return false;
 w.frames=bytes/(w.channels*w.width);result=w;return w.frames>0;
}
inline bool decodeStreamPage(const WaveLayout& w,std::span<const uint8_t> bytes,std::span<float> out){
 if(bytes.size()!=out.size()*w.width)return false;
 for(size_t i=0;i<out.size();++i){
  uint32_t v=0;for(unsigned j=0;j<w.width;++j)v|=uint32_t(bytes[i*w.width+j])<<(8*j);
  float x=0;unsigned bits=w.width*8;
  if(w.type==3){x=std::bit_cast<float>(v);if(!std::isfinite(x))return false;}
  else if(bits==8)x=float(int(v)-128)/128.f;
  else {int64_t q=v;if(v&(uint32_t(1)<<(bits-1)))q-=int64_t(1)<<bits;x=float(double(q)/double(uint64_t(1)<<(bits-1)));}
  out[i]=std::clamp(x,-1.f,1.f);
 }
 return true;
}
class DiskStreamer {
 static constexpr size_t sets=32,ways=4,requestCount=256;
 static constexpr int writer=-1;
 struct Slot {
  std::atomic<int> readers{0};std::atomic<uint64_t> key{0};
  std::array<float,streamPageFrames*2> data{};
 };
 struct Resource {WaveLayout wave;std::vector<uint32_t> crc;};
 std::ifstream input;
 std::vector<Resource> resources;
 std::unique_ptr<Slot[]> cache;
 std::array<std::atomic<uint64_t>,requestCount> requests{};
 std::array<unsigned,sets> replacement{};
 std::thread worker;
 std::atomic<bool> stopping{false},broken{false};
 std::atomic<uint64_t> misses{0},reads{0},dropped{0};
 static_assert(std::atomic<uint64_t>::is_always_lock_free&&std::atomic<int>::is_always_lock_free&&std::atomic<bool>::is_always_lock_free);
 static uint64_t key(size_t id,uint64_t page){return (uint64_t(id+1)<<32)|page;}
 static uint64_t hash(uint64_t x){x^=x>>33;x*=0xff51afd7ed558ccdull;x^=x>>33;return x;}
 size_t set(uint64_t k)const{return size_t(hash(k))%sets;}
 bool cached(uint64_t k)const noexcept {auto i=set(k)*ways;for(size_t j=0;j<ways;++j)if(cache[i+j].key.load(std::memory_order_acquire)==k)return true;return false;}
 bool readRaw(const WaveLayout& w,uint64_t page,std::span<uint8_t> raw){
  input.clear();return readSlice(input,w.entry,w.data+page*streamPageFrames*w.channels*w.width,raw);
 }
 void run() noexcept {
  std::array<uint8_t,streamPageFrames*2*4> raw{};unsigned idle=0;
  while(!stopping.load(std::memory_order_acquire)&&!broken.load(std::memory_order_acquire)){
   bool work=false;
   for(auto& q:requests){
    auto k=q.exchange(0,std::memory_order_acq_rel);if(!k||cached(k))continue;work=true;
    const auto id=size_t((k>>32)-1);const auto page=uint64_t(uint32_t(k));
    if(id>=resources.size()||page>=resources[id].wave.pages())continue;
    auto& r=resources[id];const auto index=set(k);Slot* dest=nullptr;
    for(size_t j=0;j<ways;++j){auto& s=cache[index*ways+(replacement[index]+j)%ways];int zero=0;if(s.readers.compare_exchange_strong(zero,writer,std::memory_order_acquire,std::memory_order_relaxed)){dest=&s;replacement[index]=unsigned((replacement[index]+j+1)%ways);break;}}
    if(!dest){dropped.fetch_add(1,std::memory_order_relaxed);continue;}
    dest->key.store(0,std::memory_order_release);
    auto n=r.wave.pageSamples(page);auto bytes=std::span<uint8_t>(raw).first(n*r.wave.width);
    bool ok=readRaw(r.wave,page,bytes)&&(crc32Update(0xffffffffu,bytes)^0xffffffffu)==r.crc[size_t(page)]&&decodeStreamPage(r.wave,bytes,std::span<float>(dest->data).first(n));
    if(ok){dest->key.store(k,std::memory_order_release);reads.fetch_add(1,std::memory_order_relaxed);}
    else broken.store(true,std::memory_order_release);
    dest->readers.store(0,std::memory_order_release);
    if(!ok||stopping.load(std::memory_order_relaxed))break;
   }
   if(!work){idle=std::min(24u,idle+1);std::this_thread::sleep_for(std::chrono::milliseconds(1+idle/8));}else idle=0;
  }
 }
public:
 explicit DiskStreamer(std::ifstream&& file):input(std::move(file)),cache(std::make_unique<Slot[]>(sets*ways)){}
 ~DiskStreamer(){stopping.store(true,std::memory_order_release);if(worker.joinable())worker.join();}
 DiskStreamer(const DiskStreamer&)=delete;DiskStreamer& operator=(const DiskStreamer&)=delete;
 static constexpr size_t cacheBytes(){return sets*ways*sizeof(Slot)+sizeof(DiskStreamer);}
 size_t indexBytes()const{size_t n=resources.capacity()*sizeof(Resource);for(auto& r:resources)n+=r.crc.capacity()*sizeof(uint32_t);return n;}
 std::istream& file(){return input;} // loader only, before start
 size_t addResource(WaveLayout wave){resources.push_back({wave,{}});return resources.size()-1;}
 // Verify and fingerprint every page on the loader thread; never retain full PCM.
 bool scan(size_t id,const std::vector<uint64_t>& preload,std::vector<std::pair<uint64_t,std::vector<float>>>& resident){
  auto& r=resources[id];r.crc.resize(size_t(r.wave.pages()));resident.reserve(preload.size());
  std::array<uint8_t,streamPageFrames*2*4> raw{};std::array<float,streamPageFrames*2> pcm{};
  for(uint64_t p=0;p<r.wave.pages();++p){
   size_t n=r.wave.pageSamples(p);auto bytes=std::span<uint8_t>(raw).first(n*r.wave.width);
   if(!readRaw(r.wave,p,bytes))return false;
   r.crc[size_t(p)]=crc32Update(0xffffffffu,bytes)^0xffffffffu;
   if(!decodeStreamPage(r.wave,bytes,std::span<float>(pcm).first(n)))return false;
   if(std::binary_search(preload.begin(),preload.end(),p))resident.emplace_back(p,std::vector<float>(pcm.begin(),pcm.begin()+n));
  }
  return true;
 }
 void start(){worker=std::thread([this]{run();});}
 bool failed()const noexcept{return broken.load(std::memory_order_acquire);}
 uint64_t underruns()const noexcept{return misses.load(std::memory_order_relaxed);}
 uint64_t pagesRead()const noexcept{return reads.load(std::memory_order_relaxed);}
 uint64_t droppedRequests()const noexcept{return dropped.load(std::memory_order_relaxed);}
 void request(size_t id,uint64_t page) noexcept {
  if(failed()||id>=resources.size()||page>=resources[id].wave.pages())return;
  auto k=key(id,page);if(cached(k))return;
  size_t slot=size_t(hash(k))%requestCount;
  for(size_t j=0;j<8;++j){auto& q=requests[(slot+j)%requestCount];auto old=q.load(std::memory_order_relaxed);if(old==k)return;if(old==0&&q.compare_exchange_strong(old,k,std::memory_order_release,std::memory_order_relaxed))return;}
  dropped.fetch_add(1,std::memory_order_relaxed);
 }
 // No wait, lock, allocation, file access or refcount ownership on audio threads.
 bool frame(size_t id,uint64_t frame,float& l,float& r) noexcept {
  if(failed()||id>=resources.size()||frame>=resources[id].wave.frames)return false;
  const auto& w=resources[id].wave;auto page=frame/streamPageFrames,k=key(id,page);
  auto base=set(k)*ways;
  for(size_t j=0;j<ways;++j){
   auto& s=cache[base+j];if(s.key.load(std::memory_order_acquire)!=k)continue;
   int count=s.readers.load(std::memory_order_relaxed);bool pinned=false;
   for(int attempt=0;attempt<3&&count>=0;++attempt)if(s.readers.compare_exchange_strong(count,count+1,std::memory_order_acquire,std::memory_order_relaxed)){pinned=true;break;}
   if(!pinned)continue;
   bool found=s.key.load(std::memory_order_acquire)==k;
   if(found){auto p=size_t(frame%streamPageFrames)*w.channels;l=s.data[p];r=w.channels==2?s.data[p+1]:l;}
   s.readers.fetch_sub(1,std::memory_order_release);if(found)return true;
  }
  misses.fetch_add(1,std::memory_order_relaxed);request(id,page);return false;
 }
};
struct StreamedSample {
 std::shared_ptr<DiskStreamer> source;size_t id=0;WaveLayout wave{};
 std::vector<std::pair<uint64_t,std::vector<float>>> resident;
 auto residentPage(uint64_t p)const{return std::lower_bound(resident.begin(),resident.end(),p,[](const auto& a,uint64_t k){return a.first<k;});}
 bool frame(uint64_t f,float& l,float& r)const noexcept {
  if(f>=wave.frames||source->failed())return false;
  auto page=f/streamPageFrames;auto it=residentPage(page);
  if(it!=resident.end()&&it->first==page){auto p=size_t(f%streamPageFrames)*wave.channels;l=it->second[p];r=wave.channels==2?it->second[p+1]:l;return true;}
  return source->frame(id,f,l,r);
 }
 void prefetch(uint64_t page)const noexcept{
  if(page>=wave.pages())return;auto it=residentPage(page);if(it==resident.end()||it->first!=page)source->request(id,page);
 }
 size_t residentBytes()const{size_t n=sizeof(StreamedSample)+resident.capacity()*sizeof(resident[0]);for(auto& p:resident)n+=p.second.capacity()*sizeof(float);return n;}
};
}
