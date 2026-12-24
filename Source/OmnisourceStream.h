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
#include <map>

namespace cosmos::omnisource {
inline constexpr uint64_t streamPageFrames=4096;
// RIFF resources can be indexed without allocating or reading their full PCM.
struct WaveLayout {
 Entry entry{};uint64_t data=0,frames=0;unsigned type=0,channels=0,rate=0,width=0;
 bool operator==(const WaveLayout&)const=default;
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
// Signed peak envelope spanning every PCM frame, with bounded storage.
inline constexpr size_t overviewBins=128;
inline void accumulateOverview(std::span<float> bins,std::span<const float> pcm,unsigned channels,uint64_t start,uint64_t frames) noexcept {
 if(bins.empty()||!channels||!frames)return;
 for(size_t f=0;f<pcm.size()/channels;++f){
  const auto b=size_t(std::min<uint64_t>(bins.size()-1,(start+f)*bins.size()/frames));
  for(unsigned c=0;c<channels;++c){const float x=pcm[f*channels+c];if(std::abs(x)>std::abs(bins[b]))bins[b]=x;}
 }
}
inline void normalizeOverview(std::span<float> bins) noexcept {float peak=0;for(float x:bins)peak=std::max(peak,std::abs(x));if(peak>0)for(float& x:bins)x/=peak;}
class DiskStreamer {
 static constexpr size_t slotCount=128,requestCount=256;
 static constexpr int writer=-1;
 struct Slot {
  std::atomic<int> readers{0};std::atomic<uint64_t> key{0};std::atomic<bool> recent{false};
  std::array<float,streamPageFrames*2> data{};
 };
 // One directly addressed atomic slot number per page; zero means absent.
 struct Resource {WaveLayout wave;std::vector<uint32_t> crc;std::unique_ptr<std::atomic<uint16_t>[]> directory;};
 std::unique_ptr<std::istream> ownedInput;
 std::istream& input;
 size_t extraInputBytes=0;
 std::vector<Resource> resources;
 std::unique_ptr<Slot[]> cache;
 using Queue=std::array<std::atomic<uint64_t>,requestCount>;
 Queue urgent{},speculative{};
 size_t replacement=0;
 std::thread worker;
 std::atomic<bool> stopping{false},broken{false};
 std::atomic<uint64_t> misses{0},reads{0},dropped{0},urgentDrops{0},evictions{0};
 static_assert(std::atomic<uint16_t>::is_always_lock_free&&std::atomic<uint64_t>::is_always_lock_free&&std::atomic<int>::is_always_lock_free&&std::atomic<bool>::is_always_lock_free);
 static uint64_t key(size_t id,uint64_t page){return (uint64_t(id+1)<<32)|page;}
 static uint64_t hash(uint64_t x){x^=x>>33;x*=0xff51afd7ed558ccdull;x^=x>>33;return x;}
 std::atomic<uint16_t>& directoryFor(uint64_t k)const noexcept {return resources[size_t((k>>32)-1)].directory[uint32_t(k)];}
 bool cached(uint64_t k,bool touch=false)const noexcept {
  auto mark=directoryFor(k).load(std::memory_order_acquire);
  if(!mark||cache[mark-1].key.load(std::memory_order_acquire)!=k)return false;
  if(touch)cache[mark-1].recent.store(true,std::memory_order_relaxed);return true;
 }
 bool readRaw(const WaveLayout& w,uint64_t page,std::span<uint8_t> raw){
  input.clear();return readSlice(input,w.entry,w.data+page*streamPageFrames*w.channels*w.width,raw);
 }
 Slot* acquireSlot(uint64_t)noexcept{
  // Global clock: no hash-set conflicts while unused pages are available.
  for(int pass=0;pass<3;++pass)for(size_t j=0;j<slotCount;++j){
   auto i=(replacement+j)%slotCount;auto& slot=cache[i];
   if(pass==0&&slot.key.load(std::memory_order_relaxed)!=0)continue;
   if(pass==1&&slot.recent.exchange(false,std::memory_order_relaxed))continue;
   int zero=0;if(!slot.readers.compare_exchange_strong(zero,writer,std::memory_order_acquire,std::memory_order_relaxed))continue;
   if(auto old=slot.key.exchange(0,std::memory_order_acq_rel)){directoryFor(old).store(0,std::memory_order_release);evictions.fetch_add(1,std::memory_order_relaxed);}
   replacement=(i+1)%slotCount;return &slot;
  }
  return nullptr;
 }
 bool deliver(uint64_t k,bool priority,std::span<uint8_t> raw)noexcept{
  if(!k)return true;
  const auto id=size_t((k>>32)-1);const auto page=uint64_t(uint32_t(k));
  if(id>=resources.size()||page>=resources[id].wave.pages()||cached(k))return true;
  auto& r=resources[id];auto* dest=acquireSlot(k);
  if(!dest){dropped.fetch_add(1,std::memory_order_relaxed);if(priority)urgentDrops.fetch_add(1,std::memory_order_relaxed);return true;}
  auto n=r.wave.pageSamples(page);auto bytes=raw.first(n*r.wave.width);
  bool ok=readRaw(r.wave,page,bytes)&&(crc32Update(0xffffffffu,bytes)^0xffffffffu)==r.crc[size_t(page)]&&decodeStreamPage(r.wave,bytes,std::span<float>(dest->data).first(n));
  if(ok){dest->recent.store(true,std::memory_order_relaxed);dest->key.store(k,std::memory_order_release);reads.fetch_add(1,std::memory_order_relaxed);}
  else broken.store(true,std::memory_order_release);
  dest->readers.store(0,std::memory_order_release);
  if(ok)directoryFor(k).store(uint16_t(dest-cache.get()+1),std::memory_order_release);return ok;
 }
 void run() noexcept {
  std::array<uint8_t,streamPageFrames*2*4> raw{};unsigned idle=0;size_t cursor=0;
  while(!stopping.load(std::memory_order_acquire)&&!broken.load(std::memory_order_acquire)){
   bool work=false;
   for(auto& q:urgent){auto k=q.exchange(0,std::memory_order_acq_rel);if(k){work=true;if(!deliver(k,true,raw))return;}if(stopping.load(std::memory_order_relaxed))return;}
   // Bound speculative work before checking urgent requests again.
   unsigned delivered=0;for(size_t j=0;j<requestCount&&delivered<8;++j){
    auto& q=speculative[cursor++%requestCount];auto k=q.exchange(0,std::memory_order_acq_rel);
    if(k){work=true;++delivered;if(!deliver(k,false,raw))return;}if(stopping.load(std::memory_order_relaxed))return;
   }
   if(!work){idle=std::min(240u,idle+1);std::this_thread::sleep_for(std::chrono::milliseconds(1+idle/80));}else idle=0;
  }
 }
public:
 explicit DiskStreamer(std::ifstream&& file):DiskStreamer(std::make_unique<std::ifstream>(std::move(file)),0){}
 explicit DiskStreamer(std::unique_ptr<std::istream> file,size_t extra):ownedInput(std::move(file)),input(*ownedInput),extraInputBytes(extra),cache(std::make_unique<Slot[]>(slotCount)){}
 ~DiskStreamer(){stopping.store(true,std::memory_order_release);if(worker.joinable())worker.join();}
 DiskStreamer(const DiskStreamer&)=delete;DiskStreamer& operator=(const DiskStreamer&)=delete;
 static constexpr size_t cacheBytes(){return slotCount*sizeof(Slot)+sizeof(DiskStreamer)+sizeof(std::ifstream);}
 size_t indexBytes(bool planned=false)const{size_t n=extraInputBytes+resources.capacity()*sizeof(Resource);for(auto& r:resources)n+=(planned?std::max(r.crc.capacity(),size_t(r.wave.pages())):r.crc.capacity())*sizeof(uint32_t)+size_t(r.wave.pages())*sizeof(std::atomic<uint16_t>);return n;}
 std::istream& file(){return input;} // loader only, before start
 size_t addResource(WaveLayout wave){resources.push_back({wave,{},{}});return resources.size()-1;}
 using ResidentPages=std::vector<std::pair<uint64_t,std::vector<float>>>;
 // One sequential pass verifies the sealed bytes and fingerprints their exact
 // PCM pages. Metadata/mapping read during indexing must match that same pass.
 bool scanVerified(const std::vector<Entry>& entries,uint32_t expected,
                   std::span<const uint8_t> manifest,std::span<const uint8_t> mapping,
                   const std::vector<std::vector<uint64_t>>& preload,const std::vector<ResidentPages*>& resident,
                   size_t previewId=size_t(-1),std::span<float> overview={}){
  if(resources.size()!=preload.size()||resources.size()!=resident.size()||entries.empty())return false;
  std::map<uint64_t,size_t> byOffset;for(size_t i=0;i<resources.size();++i)byOffset.emplace(resources[i].wave.entry.offset,i);
  input.clear();input.seekg(0);if(!input)return false;
  uint32_t state=0xffffffffu;std::array<uint8_t,65536> raw{};std::array<float,streamPageFrames*2> pcm{};
  auto fetch=[&](std::span<uint8_t> dest){if(!input.read(reinterpret_cast<char*>(dest.data()),std::streamsize(dest.size())))return false;state=crc32Update(state,dest);return true;};
  auto skip=[&](uint64_t n,std::span<const uint8_t> guard={}){
   if(!guard.empty()&&guard.size()!=n)return false;size_t pos=0;
   while(n){auto bytes=std::span<uint8_t>(raw).first(size_t(std::min<uint64_t>(n,raw.size())));
    if(!fetch(bytes)||(!guard.empty()&&!std::equal(bytes.begin(),bytes.end(),guard.begin()+pos)))return false;
    pos+=bytes.size();n-=bytes.size();
   }return true;
  };
  uint64_t length=entries.back().offset+entries.back().size;
  if(entries.front().offset!=16+uint64_t(entries.size())*24)return false;
  std::vector<uint8_t> header(size_t(entries.front().offset));std::vector<Entry> actual;
  if(!fetch(header)||!readIndex(header,length,actual)||actual!=entries)return false;
  for(const auto& e:entries){
   auto it=byOffset.find(e.offset);
   if(it==byOffset.end()){
    auto guard=e.kind==Kind::manifest?manifest:e.kind==Kind::mapping?mapping:std::span<const uint8_t>{};
    if(!skip(e.size,guard))return false;continue;
   }
   auto i=it->second;auto& r=resources[i];const auto& w=r.wave;
   if(!skip(w.data))return false;
   r.crc.resize(size_t(w.pages()));r.directory=std::make_unique<std::atomic<uint16_t>[]>(size_t(w.pages()));
   for(uint64_t page=0;page<w.pages();++page)r.directory[page].store(0,std::memory_order_relaxed);
   resident[i]->reserve(preload[i].size());
   for(uint64_t page=0;page<w.pages();++page){
    auto n=w.pageSamples(page);auto bytes=std::span<uint8_t>(raw).first(n*w.width);
    if(!fetch(bytes))return false;r.crc[size_t(page)]=crc32Update(0xffffffffu,bytes)^0xffffffffu;
    bool pinned=std::binary_search(preload[i].begin(),preload[i].end(),page);
    // Integer PCM is valid by construction; float PCM still needs finite checks.
    if((pinned||w.type==3||i==previewId)&&!decodeStreamPage(w,bytes,std::span<float>(pcm).first(n)))return false;
    if(i==previewId)accumulateOverview(overview,std::span<const float>(pcm).first(n),w.channels,page*streamPageFrames,w.frames);
    if(pinned)resident[i]->emplace_back(page,std::vector<float>(pcm.begin(),pcm.begin()+n));
   }
   if(!skip(e.size-w.data-w.frames*w.channels*w.width))return false;
  }
  if((state^0xffffffffu)!=expected)return false;
  // Recheck the small structural reads after the full verified pass.
  uint32_t identity=0;uint64_t finalLength=0;std::vector<Entry> checked;
  if(!inspectSealed(input,checked,identity,finalLength)||identity!=expected||finalLength!=length||checked!=entries)return false;
  for(auto& r:resources){WaveLayout checkedWave;if(!indexWave(input,r.wave.entry,checkedWave)||checkedWave!=r.wave)return false;}
  return true;
 }
 void start(){stopping.store(false,std::memory_order_release);worker=std::thread([this]{run();});}
 // Control/QA only: all render owners must be quiescent. No file reopen or
 // verification bypass. Each new timing case starts with only pinned pages.
 bool clearCacheAtQuiescence(){
  if(failed())return false;
  stopping.store(true,std::memory_order_release);if(worker.joinable())worker.join();
  for(size_t i=0;i<slotCount;++i)if(cache[i].readers.load(std::memory_order_acquire)!=0)return false;
  if(failed())return false;
  for(size_t i=0;i<slotCount;++i){
   auto& slot=cache[i];if(auto old=slot.key.exchange(0,std::memory_order_acq_rel))directoryFor(old).store(0,std::memory_order_release);
   slot.recent.store(false,std::memory_order_relaxed);
  }
  for(auto& q:urgent)q.store(0,std::memory_order_relaxed);for(auto& q:speculative)q.store(0,std::memory_order_relaxed);
  replacement=0;start();return true;
 }
 bool failed()const noexcept{return broken.load(std::memory_order_acquire);}
 uint64_t underruns()const noexcept{return misses.load(std::memory_order_relaxed);}
 uint64_t pagesRead()const noexcept{return reads.load(std::memory_order_relaxed);}
 uint64_t droppedRequests()const noexcept{return dropped.load(std::memory_order_relaxed);}
 uint64_t droppedUrgent()const noexcept{return urgentDrops.load(std::memory_order_relaxed);}
 uint64_t evictedPages()const noexcept{return evictions.load(std::memory_order_relaxed);}
 void request(size_t id,uint64_t page,bool priority=false) noexcept {
  if(failed()||id>=resources.size()||page>=resources[id].wave.pages())return;
  auto k=key(id,page);if(cached(k,true))return;
  size_t slot=size_t(hash(k))%requestCount;auto& queue=priority?urgent:speculative;
  for(size_t j=0;j<8;++j){auto& q=queue[(slot+j)%requestCount];auto old=q.load(std::memory_order_relaxed);if(old==k)return;if(old==0&&q.compare_exchange_strong(old,k,std::memory_order_release,std::memory_order_relaxed))return;}
  dropped.fetch_add(1,std::memory_order_relaxed);if(priority)urgentDrops.fetch_add(1,std::memory_order_relaxed);
 }
 // No wait, lock, allocation, file access or refcount ownership on audio threads.
 // Read an interpolation pair from one page with one bounded reader pin.
 // This does not hold a pin past the current call or change eviction policy.
 bool pair(size_t id,uint64_t a,uint64_t b,float& l,float& r,float& l2,float& r2) noexcept {
  if(failed()||id>=resources.size()||b>=resources[id].wave.frames||a>=resources[id].wave.frames)return false;
  const auto& w=resources[id].wave;
  const auto page=a/streamPageFrames;
  if(b/streamPageFrames!=page)return frame(id,a,l,r)&&frame(id,b,l2,r2);
  const auto k=key(id,page);const auto mark=directoryFor(k).load(std::memory_order_acquire);
  if(mark){
   auto& s=cache[mark-1];int count=s.readers.load(std::memory_order_relaxed);bool pinned=false;
   for(int attempt=0;attempt<3&&count>=0;++attempt)if(s.readers.compare_exchange_strong(count,count+1,std::memory_order_acquire,std::memory_order_relaxed)){pinned=true;break;}
   if(pinned){
    const bool found=s.key.load(std::memory_order_acquire)==k;
    if(found){
     s.recent.store(true,std::memory_order_relaxed);
     const auto p=size_t(a%streamPageFrames)*w.channels,q=size_t(b%streamPageFrames)*w.channels;
     l=s.data[p];r=w.channels==2?s.data[p+1]:l;l2=s.data[q];r2=w.channels==2?s.data[q+1]:l2;
    }
    s.readers.fetch_sub(1,std::memory_order_release);if(found)return true;
   }
  }
  misses.fetch_add(1,std::memory_order_relaxed);request(id,page,true);return false;
 }
 bool frame(size_t id,uint64_t frame,float& l,float& r) noexcept {
  if(failed()||id>=resources.size()||frame>=resources[id].wave.frames)return false;
  const auto& w=resources[id].wave;auto page=frame/streamPageFrames,k=key(id,page);
  const auto mark=directoryFor(k).load(std::memory_order_acquire);
  if(mark){
   auto& s=cache[mark-1];int count=s.readers.load(std::memory_order_relaxed);bool pinned=false;
   for(int attempt=0;attempt<3&&count>=0;++attempt)if(s.readers.compare_exchange_strong(count,count+1,std::memory_order_acquire,std::memory_order_relaxed)){pinned=true;break;}
   if(pinned){
    bool found=s.key.load(std::memory_order_acquire)==k;
    if(found){s.recent.store(true,std::memory_order_relaxed);auto p=size_t(frame%streamPageFrames)*w.channels;l=s.data[p];r=w.channels==2?s.data[p+1]:l;}
    s.readers.fetch_sub(1,std::memory_order_release);if(found)return true;
   }
  }
  misses.fetch_add(1,std::memory_order_relaxed);request(id,page,true);return false;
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
 bool pair(uint64_t a,uint64_t b,float& l,float& r,float& l2,float& r2)const noexcept {
  if(a>=wave.frames||b>=wave.frames||source->failed())return false;
  const auto page=a/streamPageFrames;
  if(b/streamPageFrames!=page)return frame(a,l,r)&&frame(b,l2,r2);
  auto it=residentPage(page);
  if(it!=resident.end()&&it->first==page){
   const auto p=size_t(a%streamPageFrames)*wave.channels,q=size_t(b%streamPageFrames)*wave.channels;
   l=it->second[p];r=wave.channels==2?it->second[p+1]:l;l2=it->second[q];r2=wave.channels==2?it->second[q+1]:l2;return true;
  }
  return source->pair(id,a,b,l,r,l2,r2);
 }
 void prefetch(uint64_t page)const noexcept{
  if(page>=wave.pages())return;auto it=residentPage(page);if(it==resident.end()||it->first!=page)source->request(id,page);
 }
 size_t residentBytes()const{size_t n=sizeof(StreamedSample)+resident.capacity()*sizeof(resident[0]);for(auto& p:resident)n+=p.second.capacity()*sizeof(float);return n;}
};
}

