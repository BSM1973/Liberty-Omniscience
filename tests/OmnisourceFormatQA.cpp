#include "OmnisourceFormat.h"
#include "OmnisourceSfz.h"
#include "OmnisourceMetadata.h"
#include "OmnisourceIntegrity.h"
#include "OmnisourceVoice.h"
#include "OmnisourceWave.h"
#include "OmnisourceLoader.h"
#include "OmnisourcePolyphony.h"
#include "OmnisourceImport.h"
#include <chrono>
#include <iostream>
#include <sstream>
using namespace cosmos::omnisource;
int main(){
 std::vector<uint8_t> b(88);const char magic[]="OMNISRC";for(int i=0;i<7;++i)b[i]=magic[i];
 auto put=[&](size_t p,uint64_t v,int n){for(int i=0;i<n;++i)b[p+i]=uint8_t(v>>(8*i));};
 put(8,1,4);put(12,3,4);
 for(int i=0;i<3;++i){size_t p=16+i*24;put(p,i+1,4);put(p+4,i+1,4);put(p+8,88+i*16,8);put(p+16,16,8);}
 std::vector<Entry> out;
 if(!readIndex(b,136,out)||out.size()!=3)return 1;
 auto good=b;auto reject=[&](){return !readIndex(b,136,out)&&out.empty();};
 put(8,2,4);if(!reject())return 2;b=good;
 put(12,65537,4);if(!reject())return 3;b=good;
 put(48,88,8);if(!reject())return 4;b=good;
 put(80,UINT64_MAX,8);if(!reject())return 5;b=good;
 put(44,1,4);if(!reject())return 6;b=good;
 if(readIndex(std::span<const uint8_t>(b).first(87),136,out))return 7;
 if(readIndex(b,135,out))return 8;
 put(64,5,4);if(!reject())return 9;
 std::array<uint8_t,4> manifest{1,2,3,4},mapping{5,6,7,8},audio{9,10,11,12};
 std::array<Payload,3> payloads{{{Kind::manifest,1,manifest},{Kind::mapping,2,mapping},{Kind::audio,3,audio}}};
 std::stringstream stream(std::ios::in|std::ios::out|std::ios::binary);
 if(!writeContainer(stream,payloads)||!openContainer(stream,out)||out.size()!=3)return 10;
 std::array<uint8_t,4> got{};
 if(!readSlice(stream,out[2],0,got)||got!=audio)return 11;
 std::array<uint8_t,2> slice{};
 if(!readSlice(stream,out[2],1,slice)||slice[0]!=10||slice[1]!=11)return 12;
 if(readSlice(stream,out[2],3,slice)||readSlice(stream,out[2],UINT64_MAX,slice))return 13;
 auto bytes=stream.str();bytes.pop_back();std::istringstream truncated(bytes,std::ios::binary);
 if(openContainer(truncated,out)||!out.empty())return 14;
 payloads[2].id=1;std::ostringstream invalid(std::ios::binary);
 if(writeContainer(invalid,payloads)||!invalid.str().empty())return 15;
 std::vector<SfzRegion> regions;std::string error;
 if(!sfzMapping("<global> lovel=1 <group> hivel=80 <region> sample=Samples/Grand Piano C4.wav lokey=C3 hikey=B4 pitch_keycenter=C4 <region> sample=Samples/D5.wav key=D5",regions,error)||regions.size()!=2)return 16;
 if(regions[0].sample!="Samples/Grand Piano C4.wav"||regions[0].low!=48||regions[0].high!=71||regions[0].root!=60||regions[0].lowVel!=1||regions[0].highVel!=80||regions[1].root!=74||regions[1].low!=74||regions[1].high!=74)return 17;
 for(auto bad:{"<region> sample=../bad.wav","<region> sample=C:/bad.wav","<region> sample=a.wav lokey=90 hikey=20","<region> sample=a.wav lovel=128","<region> sample=a.wav loop_mode=loop_continuous","<region> key=60","<region> sample=a.wav key=C#","<region> sample=a.wav key=128"})if(sfzMapping(bad,regions,error)||!regions.empty()||error.empty())return 18;
 Metadata meta{"Violon électrique","Cordes","Liberty Music Software","Préécoute réaliste",4,5},decoded;
 std::vector<uint8_t> encoded;
 if(!encodeMetadata(meta,encoded)||!decodeMetadata(encoded,decoded)||decoded.name!=meta.name||decoded.description!=meta.description||decoded.imageId!=4||decoded.previewId!=5)return 19;
 std::array<Entry,2> refs{{{Kind::image,4,0,33},{Kind::preview,5,33,8}}};
 if(!metadataReferences(decoded,refs))return 20;
 refs[0].kind=Kind::audio;if(metadataReferences(decoded,refs))return 21;
 encoded.pop_back();if(decodeMetadata(encoded,decoded))return 22;
 meta.name=std::string(1,char(0xff));if(encodeMetadata(meta,encoded))return 23;
 std::array<uint8_t,33> png{137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,4,0,0,0,3,0};
 uint32_t w=0,h=0;if(!pngDimensions(png,w,h)||w!=1024||h!=768)return 24;
 png[16]=255;if(pngDimensions(png,w,h))return 25;
 const std::array<uint8_t,9> known{'1','2','3','4','5','6','7','8','9'};
 if((crc32Update(0xffffffffu,known)^0xffffffffu)!=0xcbf43926u)return 26;
 payloads[2].id=3;
 std::stringstream sealed(std::ios::in|std::ios::out|std::ios::binary);
 if(!writeVerified(sealed,payloads)||!openVerified(sealed,out)||out.size()!=3)return 27;
 auto original=sealed.str();
 for(size_t i=0;i<original.size();++i){auto changed=original;changed[i]^=1;std::istringstream bad(changed,std::ios::binary);if(openVerified(bad,out)||!out.empty())return 28;}
 for(size_t i=0;i<original.size();++i){std::istringstream bad(original.substr(0,i),std::ios::binary);if(openVerified(bad,out)||!out.empty())return 29;}
 std::istringstream appended(original+"x",std::ios::binary);if(openVerified(appended,out))return 30;
 std::istringstream legacy(stream.str(),std::ios::binary);if(openVerified(legacy,out))return 31;
 std::vector<uint8_t> large(200000,123);payloads[2].bytes=large;
 std::stringstream big(std::ios::in|std::ios::out|std::ios::binary);
 if(!writeVerified(big,payloads)||!openVerified(big,out))return 32;
 // End-to-end sealed instrument fixture, using numeric resource filenames.
 Metadata instrument{"Guitare acoustique","Guitares","Liberty Music Software","Source de qualification",4,5};
 std::vector<uint8_t> manifestBytes;
 if(!encodeMetadata(instrument,manifestBytes))return 33;
 const std::string sfz="<region> sample=3.wav lokey=48 hikey=72 pitch_keycenter=60 lovel=1 hivel=127";
 std::vector<uint8_t> mappingBytes(sfz.begin(),sfz.end());
 png[16]=0;
 std::array<Payload,5> full{{{Kind::manifest,1,manifestBytes},{Kind::mapping,2,mappingBytes},{Kind::audio,3,audio},{Kind::image,4,png},{Kind::preview,5,audio}}};
 std::stringstream bank(std::ios::in|std::ios::out|std::ios::binary);
 if(!writeVerified(bank,full)||!openVerified(bank,out)||out.size()!=5)return 34;
 std::vector<uint8_t> readManifest(manifestBytes.size()),readMapping(mappingBytes.size());
 if(!readSlice(bank,out[0],0,readManifest)||!decodeMetadata(readManifest,decoded)||decoded.name!=instrument.name||!metadataReferences(decoded,out))return 35;
 if(!readSlice(bank,out[1],0,readMapping)||!sfzMapping(std::string(readMapping.begin(),readMapping.end()),regions,error)||regions.size()!=1)return 36;
 if(regions[0].sample!="3.wav"||regions[0].root!=60||regions[0].low!=48||regions[0].high!=72||out[2].id!=3||out[2].kind!=Kind::audio)return 37;
 if(!readSlice(bank,out[2],0,got)||got!=audio)return 38;
 std::array<uint8_t,33> imageHeader{};
 if(!readSlice(bank,out[3],0,imageHeader)||!pngDimensions(imageHeader,w,h)||w!=1024||h!=768)return 39;
 if(!readSlice(bank,out[4],0,got)||got!=audio)return 40;
 std::array<float,4> mono{0.f,.25f,.5f,.75f};
 MultisampleVoice voice;float l=0,r=0;
 if(selectRegion(regions,60,100)!=0||selectRegion(regions,47,100)!=-1||selectRegion(regions,60,0)!=-1)return 41;
 if(!voice.start({mono,1,48000},60,60,48000))return 42;
 for(auto expected:mono){voice.next(l,r);if(l!=expected||r!=expected)return 43;}
 voice.next(l,r);if(voice.active||l!=0||r!=0)return 44;
 if(!voice.start({mono,1,48000},60,72,48000))return 45;
 voice.next(l,r);voice.next(l,r);if(l!=.5f||voice.active)return 46;
 if(!voice.start({mono,1,48000},60,60,96000))return 47;
 voice.next(l,r);voice.next(l,r);if(l!=.125f)return 48;
 std::array<float,4> stereo{.25f,-.25f,.5f,-.5f};
 if(!voice.start({stereo,2,48000},60,60,48000))return 49;
 voice.next(l,r);if(l!=.25f||r!=-.25f)return 50;
 voice.stop();voice.next(l,r);if(l!=0||r!=0)return 51;
 if(voice.start({mono,3,48000},60,60,48000)||voice.start({mono,1,0},60,60,48000))return 52;
 auto wavFixture=[](unsigned type,unsigned bits,unsigned ch,std::vector<uint8_t> data){
  std::vector<uint8_t> w;
  auto tag=[&](const char* s){w.insert(w.end(),s,s+4);};
  auto put=[&](uint32_t v,unsigned n){for(unsigned i=0;i<n;++i)w.push_back(uint8_t(v>>(8*i)));};
  tag("RIFF");put(uint32_t(36+data.size()+data.size()%2),4);tag("WAVE");tag("fmt ");put(16,4);
  put(type,2);put(ch,2);put(48000,4);put(48000*ch*(bits/8),4);put(ch*(bits/8),2);put(bits,2);
  tag("data");put(uint32_t(data.size()),4);w.insert(w.end(),data.begin(),data.end());if(data.size()%2)w.push_back(0);return w;
 };
 DecodedWave wave;
 for(unsigned bits:{8u,16u,24u,32u}){
  unsigned width=bits/8;std::vector<uint8_t> data(width*2);
  if(bits==8){data[0]=0;data[1]=192;}else{data[width-1]=128;data[2*width-1]=64;}
  auto wav=wavFixture(1,bits,1,data);
  if(!decodeWave(wav,wave)||wave.pcm.size()!=2||wave.pcm[0]!=-1.f||wave.pcm[1]!=.5f)return 53;
  if(!voice.start(wave.view(),60,60,48000))return 54;
  voice.next(l,r);if(l!=-1.f||r!=-1.f)return 55;
  if(decodeWave(wav,wave,1))return 56;
  for(size_t i=0;i<wav.size();++i)if(decodeWave(std::span<const uint8_t>(wav).first(i),wave))return 57;
 }
 auto floatWav=wavFixture(3,32,2,{0,0,0,63,0,0,0,191});
 if(!decodeWave(floatWav,wave)||wave.channels!=2||wave.pcm[0]!=.5f||wave.pcm[1]!=-.5f)return 58;
 auto nanWav=wavFixture(3,32,1,{0,0,192,127});if(decodeWave(nanWav,wave))return 59;
 auto invalidWav=wavFixture(1,16,3,{0,0,0,0,0,0});if(decodeWave(invalidWav,wave))return 60;
 const std::string twoRegions="<region> sample=3.wav key=60 <region> sample=3.wav key=72 pitch_keycenter=60";
 std::vector<uint8_t> twoMapping(twoRegions.begin(),twoRegions.end());
 full[1].bytes=twoMapping;full[2].bytes=floatWav;
 std::stringstream playable(std::ios::in|std::ios::out|std::ios::binary);
 LoadedInstrument loaded;
 if(!writeVerified(playable,full)||!loadInstrument(playable,loaded)||loaded.samples.size()!=1||loaded.regions.size()!=2||loaded.regionSamples[0]!=loaded.regionSamples[1])return 61;
 if(!startInstrumentVoice(loaded,60,100,48000,voice))return 62;
 voice.next(l,r);if(l!=.5f||r!=-.5f)return 63;
 if(startInstrumentVoice(loaded,61,100,48000,voice)||voice.active)return 64;
 if(loadInstrument(playable,loaded,1)||!loaded.samples.empty())return 65;
 full[2].id=6;std::stringstream missing(std::ios::in|std::ios::out|std::ios::binary);
 if(!writeVerified(missing,full)||loadInstrument(missing,loaded)||!loaded.samples.empty())return 66;
 LoadedInstrument chord;
 chord.regions.push_back(SfzRegion{"3.wav",0,127,60,1,127});
 DecodedWave sustained;sustained.channels=1;sustained.rate=48000;sustained.pcm.assign(4096,.25f);
 chord.samples.push_back(std::move(sustained));chord.regionSamples.push_back(0);
 MultisamplePolyphony<2> poly;
 if(!poly.bind(chord,48000)||!poly.noteOn(1,60,127)||!poly.noteOn(2,64,127)||poly.activeCount()!=2)return 67;
 poly.next(l,r);if(l!=.5f||r!=.5f)return 68;
 poly.noteOff(1,60);for(int i=0;i<481;++i)poly.next(l,r);
 if(poly.activeCount()!=1||l!=.25f)return 69;
 if(!poly.noteOn(1,67,127)||!poly.noteOn(1,69,127)||poly.activeCount()!=2)return 70;
 poly.allNotesOff(2);for(int i=0;i<481;++i)poly.next(l,r);
 if(poly.activeCount()!=2)return 71;
 poly.allNotesOff(1);for(int i=0;i<481;++i)poly.next(l,r);
 if(poly.activeCount()!=0)return 72;
 if(!poly.noteOn(1,60,127)||!poly.noteOn(1,60,0))return 73;
 for(int i=0;i<481;++i)poly.next(l,r);if(poly.activeCount()!=0)return 74;
 poly.unbind();if(poly.noteOn(1,60,127))return 75;
 // Final multisample regression: inherited defaults must survive consecutive
 // regions, including a new global section after a group.
 if(!sfzMapping("<global> lovel=20 hivel=90 <region> sample=3.wav key=60 <region> sample=4.wav key=61 <group> lovel=40 <region> sample=3.wav key=62 <region> sample=4.wav key=63 <global> hivel=110 <region> sample=3.wav key=64 <region> sample=4.wav key=65",regions,error)||regions.size()!=6)return 76;
 for(size_t i=0;i<6;++i){
  const int low=i<2?20:i<4?40:0,high=i<4?90:110;
  if(regions[i].lowVel!=low||regions[i].highVel!=high)return 77;
 }
 // Distinct bank samples selected at exact key/velocity boundaries.
 const std::string layers="<region> sample=3.wav lokey=48 hikey=72 pitch_keycenter=60 lovel=1 hivel=63 <region> sample=6.wav lokey=48 hikey=72 pitch_keycenter=60 lovel=64 hivel=127";
 std::vector<uint8_t> layerBytes(layers.begin(),layers.end());
 auto soft=wavFixture(1,16,1,{0,32,0,32,0,32,0,32});
 auto hard=wavFixture(1,16,2,{0,64,0,192,0,64,0,192,0,64,0,192,0,64,0,192});
 std::array<Payload,4> layered{{{Kind::manifest,1,{},},{Kind::mapping,2,layerBytes},{Kind::audio,3,soft},{Kind::audio,6,hard}}};
 Metadata simple{"Layered QA","QA","Liberty Music Software","Synthetic PCM fixture",0,0};
 std::vector<uint8_t> simpleBytes;
 if(!encodeMetadata(simple,simpleBytes))return 78;
 layered[0].bytes=simpleBytes;
 std::stringstream layeredBank(std::ios::in|std::ios::out|std::ios::binary);
 if(!writeVerified(layeredBank,layered)||!loadInstrument(layeredBank,loaded,12)||loaded.samples.size()!=2)return 79;
 for(int note:{48,60,72})for(int vel:{1,63,64,127}){
  if(!startInstrumentVoice(loaded,note,vel,48000,voice))return 80;
  voice.next(l,r);
  if(l!=(vel<64?.25f:.5f)||r!=(vel<64?.25f:-.5f))return 81;
 }
 for(int note:{47,73})if(startInstrumentVoice(loaded,note,64,48000,voice)||voice.active)return 82;
 if(loadInstrument(layeredBank,loaded,11)||!loaded.samples.empty()||!loaded.regions.empty())return 83;
 // Full 64-slot pool, release isolation and deterministic reset across rates.
 chord.samples[0].pcm.assign(262144,.125f);
 for(double rate:{44100.,48000.,88200.,96000.,176400.,192000.,384000.}){
  MultisamplePolyphony<64> pool;
  if(!pool.bind(chord,rate))return 84;
  for(int n=0;n<64;++n)if(!pool.noteOn(unsigned(n%2+1),32+n,127))return 85;
  if(pool.activeCount()!=64)return 86;
  pool.next(l,r);if(l!=8.f||r!=8.f)return 87;
  if(pool.noteOn(0,60,127)||pool.noteOn(17,60,127)||pool.noteOn(1,128,127)||pool.noteOn(1,60,128)||pool.activeCount()!=64)return 88;
  pool.allNotesOff(1);
  // A new note steals a releasing voice, not an unrelated held note.
  if(!pool.noteOn(3,60,127)||pool.activeCount()!=64)return 89;
  for(int n=0;n<int(rate*.01)+8;++n){pool.next(l,r);if(!std::isfinite(l)||!std::isfinite(r))return 90;}
  if(pool.activeCount()!=33||l!=4.125f||r!=4.125f)return 91;
  pool.allNotesOff(2);pool.allNotesOff(3);
  for(int n=0;n<int(rate*.01)+8;++n)pool.next(l,r);
  if(pool.activeCount()!=0)return 92;
  pool.next(l,r);if(l!=0||r!=0)return 93;
  if(!pool.noteOn(1,60,127))return 94;
  pool.reset();if(pool.activeCount()!=0)return 95;
  pool.unbind();if(pool.noteOn(1,60,127))return 96;
 }
 // IEEE float WAV may contain finite samples far above nominal full scale.
 // The pool must never emit infinity when simultaneous voices sum.
 chord.samples[0].pcm.assign(4,std::numeric_limits<float>::max());
 if(!poly.bind(chord,48000)||!poly.noteOn(1,60,127)||!poly.noteOn(2,60,127))return 97;
 poly.next(l,r);if(!std::isfinite(l)||!std::isfinite(r)||l!=std::numeric_limits<float>::max()||r!=l)return 98;
 poly.unbind();
 // Explicit source-frame loop points, inclusive end and inherited articulation.
 const auto loopMapping="<global> offset=1 end=7 <group> loop_mode=loop_sustain loop_start=2 loop_end=5 <region> sample=3.wav key=60 <group> trigger=release <region> sample=3.wav key=60";
 if(!sfzMapping(loopMapping,regions,error)||regions.size()!=2||regions[0].loop!=LoopMode::sustain||regions[1].trigger!=Trigger::release||regions[1].loop!=LoopMode::noLoop)return 99;
 const std::array<float,8> ramp{0,.125f,.25f,.375f,.5f,.625f,.75f,.875f};
 if(!voice.start({ramp,1,48000},regions[0],60,48000))return 100;
 for(int ix:{1,2,3,4,5,2,3,4,5}){voice.next(l,r);if(l!=ramp[ix]||r!=l)return 101;}
 voice.release();for(int ix:{2,3,4,5,6,7}){voice.next(l,r);if(l!=ramp[ix]||r!=l)return 102;}
 if(voice.active)return 103;
 auto continuous=regions[0];continuous.loop=LoopMode::continuous;
 if(!voice.start({ramp,1,48000},continuous,60,96000))return 104;
 for(int i=0;i<9;++i)voice.next(l,r);
 voice.next(l,r);if(l!=.4375f)return 105; // interpolation 5 -> 2 at the seam.
 voice.release();for(int i=0;i<10000;++i){voice.next(l,r,256);if(!voice.active||!std::isfinite(l)||voice.position<2||voice.position>=6)return 106;}
 // Two-frame crossfade blends the end of the loop into the beginning.
 continuous.crossfadeSeconds=2./48000;
 if(!voice.start({ramp,1,48000},continuous,60,48000))return 107;
 for(int ix:{1,2,3,4}){voice.next(l,r);if(l!=ramp[ix])return 108;}
 voice.next(l,r);if(l!=.5f)return 109; // (frame 5 + frame 3)/2
 voice.next(l,r);if(l!=ramp[4])return 110;
 auto sustainFade=continuous;sustainFade.loop=LoopMode::sustain;
 if(!voice.start({ramp,1,48000},sustainFade,60,48000))return 111;
 for(int i=0;i<4;++i)voice.next(l,r);voice.release();
 for(float expected:{.5f,.5f,.625f,.75f,.875f}){voice.next(l,r);if(l!=expected)return 112;}
 if(voice.active)return 113;
 for(auto bad:{"<region> sample=3.wav offset=-1","<region> sample=3.wav end=2 offset=3","<region> sample=3.wav loop_mode=loop_sustain loop_start=3 loop_end=2","<region> sample=3.wav loop_mode=loop_sustain loop_start=0 loop_end=4 trigger=release","<region> sample=3.wav loop_crossfade=nan","<region> sample=3.wav loop_crossfade=.1","<region> sample=3.wav trigger=release_key","<region> sample=3.wav loop_mode=one_shot"})if(sfzMapping(bad,regions,error))return 114;
 // Valid CRC must not bypass playback bounds; shared WAV references checked independently.
 auto checkBank=[&](std::string mapping,bool expected){
  std::vector<uint8_t> data(mapping.begin(),mapping.end());layered[1].bytes=data;
  std::stringstream file(std::ios::in|std::ios::out|std::ios::binary);
  return writeVerified(file,layered)&&loadInstrument(file,loaded)==expected&&(expected||loaded.regions.empty());
 };
 if(!checkBank("<region> sample=3.wav loop_mode=loop_sustain loop_start=1 loop_end=3 <region> sample=3.wav key=60 trigger=release",true)||!prepareMidiLookup(loaded)||loaded.samples.size()!=1)return 115;
 if(!startInstrumentVoice(loaded,60,100,48000,voice,Trigger::release)||voice.loop!=LoopMode::noLoop)return 116;
 for(auto bad:{"<region> sample=3.wav offset=4","<region> sample=3.wav end=4","<region> sample=3.wav loop_mode=loop_continuous loop_start=1 loop_end=4","<region> sample=3.wav loop_mode=loop_continuous loop_start=0 loop_end=3 loop_crossfade=.1","<region> sample=3.wav key=60 <region> sample=3.wav key=61 end=99"})if(!checkBank(bad,false))return 117;
 // Stereo interpolation and extreme steps remain bounded across seven output rates.
 const std::array<float,16> stereoRamp{0,0,.125f,-.125f,.25f,-.25f,.375f,-.375f,.5f,-.5f,.625f,-.625f,.75f,-.75f,.875f,-.875f};
 for(double rate:{44100.,48000.,88200.,96000.,176400.,192000.,384000.}){
  if(!voice.start({stereoRamp,2,48000},continuous,60,rate))return 118;
  for(int n=0;n<10000;++n){voice.next(l,r,n%2?256.:1./256.);if(!voice.active||!std::isfinite(l)||l!=-r||voice.position>=6)return 119;}
 }
 // Advanced sealed mapping: switch selection, sequence, contextual specificity and reproducible random variation.
 const std::string performance="<global> sw_lokey=C1 sw_hikey=C#1 sw_default=C1 <group> sw_last=C1 seq_length=2 <region> sample=3.wav key=60 seq_position=1 <region> sample=6.wav key=60 seq_position=2 <group> sw_last=C#1 <region> sample=3.wav key=60 trigger=first pitch_random=35 amp_random=3 <region> sample=6.wav key=60 trigger=legato <region> sample=6.wav key=60 trigger=release";
 if(!checkBank(performance,true)||!prepareMidiLookup(loaded)||!loaded.advanced||loaded.switchDefault!=24||!loaded.isSwitch(25)||loaded.isSwitch(26))return 120;
 PerformanceContext ctx{24,0,false,123};
 if(performanceRegion(loaded,60,127,Trigger::attack,ctx)!=0)return 121;
 ctx.sequence=1;if(performanceRegion(loaded,60,127,Trigger::attack,ctx)!=1)return 122;
 ctx.sequence=2;if(performanceRegion(loaded,60,127,Trigger::attack,ctx)!=0)return 123;
 ctx.switchKey=25;if(performanceRegion(loaded,60,127,Trigger::attack,ctx)!=2||performanceRegion(loaded,60,127,Trigger::release,ctx)!=4)return 124;
 MultisampleVoice same,different;
 if(!startInstrumentVoice(loaded,60,127,48000,voice,Trigger::attack,&ctx)||!startInstrumentVoice(loaded,60,127,48000,same,Trigger::attack,&ctx)||same.step!=voice.step||same.gain!=voice.gain)return 125;
 ++ctx.seed;if(!startInstrumentVoice(loaded,60,127,48000,different,Trigger::attack,&ctx)||different.step==voice.step||different.gain==voice.gain)return 126;
 for(int k=0;k<1024;++k){ctx.seed=uint64_t(k);if(!startInstrumentVoice(loaded,60,127,48000,voice,Trigger::attack,&ctx)||std::abs(1200*std::log2(voice.step))>35.00001||std::abs(20*std::log10(voice.gain))>3.00001)return 127;}
 ctx.legato=true;if(performanceRegion(loaded,60,127,Trigger::attack,ctx)!=3||performanceRegion(loaded,24,127,Trigger::attack,ctx)!=-1)return 128;
 for(auto bad:{"<region> sample=3.wav sw_lokey=24","<region> sample=3.wav sw_last=24","<region> sample=3.wav sw_lokey=24 sw_hikey=25 sw_default=26","<region> sample=3.wav seq_length=0","<region> sample=3.wav seq_length=2 seq_position=3","<region> sample=3.wav seq_length=33","<region> sample=3.wav pitch_random=-3","<region> sample=3.wav amp_random=inf","<region> sample=3.wav amp_random=13"})if(sfzMapping(bad,regions,error))return 129;
 if(!checkBank("<region> sample=3.wav sw_lokey=24 sw_hikey=25 <region> sample=6.wav sw_lokey=26 sw_hikey=27",false))return 130;
 // Real file-to-sealed-bank conversion, with default_path, velocity mapping,
 // deduplicated WAV data, and embedded artwork.
 {
  namespace fs=std::filesystem;
  auto dir=fs::temp_directory_path()/("omni-sfz-import-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(dir/"Samples");
  struct Cleanup{fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{dir};
  auto write=[&](auto name,const auto& data){std::ofstream f(dir/name,std::ios::binary);f.write(reinterpret_cast<const char*>(data.data()),std::streamsize(data.size()));};
  write(fs::path("Samples")/"Grand Piano.wav",soft);write(fs::path("Samples")/"Fortissimo.wav",hard);
  const std::string source="<control> default_path=Samples/ <region> sample=Grand Piano.wav key=60 lovel=1 hivel=63 <region> sample=Fortissimo.wav key=60 lovel=64 hivel=127 <region> sample=Grand Piano.wav key=61";
  write("Piano.sfz",source);
  std::stringstream converted(std::ios::in|std::ios::out|std::ios::binary);
  Metadata m{"Piano","Acoustic","","",0,0};LoadedInstrument imported;
  if(!importSfz(dir/"Piano.sfz",converted,m,png,error)||!loadInstrument(converted,imported)||imported.regions.size()!=3||imported.samples.size()!=2||imported.regionSamples[0]!=imported.regionSamples[2]||imported.artwork.size()!=png.size())return 131;
  // The actual Cello exporter uses an exclusive sample count as end.
  // Four mono 16-bit frames: normalize end=4 to the final inclusive index 3.
  write("Piano.sfz",std::string("<control> default_path=Samples/ <region> sample=Grand Piano.wav key=60 end=4 <region> sample=Grand Piano.wav key=60 trigger=release offset=2 end=4"));
  std::stringstream eof(std::ios::in|std::ios::out|std::ios::binary);
  if(!importSfz(dir/"Piano.sfz",eof,m,{},error)||!loadInstrument(eof,imported)||imported.regions.size()!=2||imported.regions[0].end!=3||imported.regions[1].end!=3)return 133;
  write("Piano.sfz",std::string("<control> default_path=Samples/ <region> sample=Grand Piano.wav key=60 end=5"));
  std::stringstream tooFar(std::ios::in|std::ios::out|std::ios::binary);
  if(importSfz(dir/"Piano.sfz",tooFar,m,{},error)||error.find("end=5")==std::string::npos||error.find("trames=4")==std::string::npos)return 134;
  write("Piano.sfz",std::string("<region> sample=Missing.wav key=60"));
  std::stringstream bad(std::ios::in|std::ios::out|std::ios::binary);
  if(importSfz(dir/"Piano.sfz",bad,m,{},error)||error.empty())return 132;
 }
 std::cout<<"Advanced mapping: keyswitch, round robin, first/legato, deterministic bounded humanization and invalid mapping rejection passed\n";
 std::cout<<"Loop regression: inclusive points, seam interpolation, crossfade, sustain exit, stereo, extreme pitch and sealed bank bounds passed\n";
 std::cout<<"Omnisource final standalone regression passed: 64 voices, 7 sample rates, velocity layers, memory and finite output\n";
 std::cout<<"Omnisource polyphonic voice pool regression passed\n";
}
