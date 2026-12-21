#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <map>
#include <charconv>
#include <cctype>
#include <algorithm>
#include <cstdint>
#include <limits>
#include <cmath>
#include <sstream>
#include <locale>
namespace cosmos::omnisource {
enum class LoopMode { noLoop, continuous, sustain };
enum class Trigger { attack, release, first, legato };
inline constexpr uint64_t unspecifiedFrame=std::numeric_limits<uint64_t>::max();
struct SfzRegion {
 std::string sample; int low=0,high=127,root=60,lowVel=0,highVel=127;
 LoopMode loop=LoopMode::noLoop; Trigger trigger=Trigger::attack;
 uint64_t offset=0,end=unspecifiedFrame,loopStart=unspecifiedFrame,loopEnd=unspecifiedFrame;
 double crossfadeSeconds=0;
 int switchLow=-1,switchHigh=-1,switchLast=-1,switchDefault=-1;
 int seqLength=1,seqPosition=1;
 double pitchRandom=0,ampRandom=0;
 bool advanced()const{return switchLow>=0||switchLast>=0||seqLength>1||trigger==Trigger::first||trigger==Trigger::legato||pitchRandom>0||ampRandom>0;}
};
inline bool sfzMapping(std::string_view input,std::vector<SfzRegion>& out,std::string& error){
 out.clear();error.clear();std::vector<SfzRegion> result;
 using Fields=std::map<std::string,std::string>;
 Fields global,group,region,control;Fields* active=nullptr;bool pending=false, groupActive=false;
 auto fail=[&](const char* msg){error=msg;return false;};
 auto note=[](const std::string& s,int& n){
   auto p=std::from_chars(s.data(),s.data()+s.size(),n);
   if(p.ec==std::errc{}&&p.ptr==s.data()+s.size())return n>=0&&n<=127;
   if(s.size()<2)return false;
   int sem=-1;switch(std::tolower(static_cast<unsigned char>(s[0]))){case 'c':sem=0;break;case 'd':sem=2;break;case 'e':sem=4;break;case 'f':sem=5;break;case 'g':sem=7;break;case 'a':sem=9;break;case 'b':sem=11;break;}
   if(sem<0)return false;size_t i=1;if(s[i]=='#'||s[i]=='b'){sem+=s[i]=='#'?1:-1;++i;}
   int oct=0;auto q=std::from_chars(s.data()+i,s.data()+s.size(),oct);
   if(q.ec!=std::errc{}||q.ptr!=s.data()+s.size()||oct< -2||oct>10)return false;
   n=(oct+1)*12+sem;return n>=0&&n<=127;
 };
 auto finish=[&](){
   if(!pending)return true;
   SfzRegion x;auto sample=region.find("sample");if(sample==region.end()||sample->second.empty())return false;
   x.sample=sample->second; if(auto d=control.find("default_path");d!=control.end()&&!d->second.empty())x.sample=d->second+"/"+x.sample;std::replace(x.sample.begin(),x.sample.end(),'\\','/');
   if(x.sample.front()=='/'||x.sample.find(':')!=std::string::npos||x.sample.find('\0')!=std::string::npos)return false;
   for(size_t p=0;p<x.sample.size();){auto e=x.sample.find('/',p);if(x.sample.substr(p,e-p)=="..")return false;if(e==std::string::npos)break;p=e+1;}
   auto read=[&](const char* k,int& v){auto i=region.find(k);return i==region.end()||note(i->second,v);};
   auto vel=[&](const char* k,int& v){auto i=region.find(k);if(i==region.end())return true;auto& s=i->second;auto q=std::from_chars(s.data(),s.data()+s.size(),v);return q.ec==std::errc{}&&q.ptr==s.data()+s.size()&&v>=0&&v<=127;};
   if(region.count("key")){if(!read("key",x.root))return false;x.low=x.high=x.root;}
   if(!read("lokey",x.low)||!read("hikey",x.high)||!read("pitch_keycenter",x.root)||!vel("lovel",x.lowVel)||!vel("hivel",x.highVel)||x.low>x.high||x.lowVel>x.highVel)return false;
   auto frame=[&](const char* k,uint64_t& v){auto i=region.find(k);if(i==region.end())return true;auto& s=i->second;auto q=std::from_chars(s.data(),s.data()+s.size(),v);return q.ec==std::errc{}&&q.ptr==s.data()+s.size()&&v!=unspecifiedFrame;};
   if(!frame("offset",x.offset)||!frame("end",x.end)||!frame("loop_start",x.loopStart)||!frame("loop_end",x.loopEnd)||x.offset>x.end)return false;
   if(auto i=region.find("loop_mode");i!=region.end()){
    if(i->second=="no_loop")x.loop=LoopMode::noLoop;
    else if(i->second=="loop_continuous")x.loop=LoopMode::continuous;
    else if(i->second=="loop_sustain")x.loop=LoopMode::sustain;else return false;
   }
   if(auto i=region.find("trigger");i!=region.end()){
    if(i->second=="attack")x.trigger=Trigger::attack;
    else if(i->second=="release")x.trigger=Trigger::release;
    else if(i->second=="first")x.trigger=Trigger::first;
    else if(i->second=="legato")x.trigger=Trigger::legato;else return false;
   }
   auto real=[&](const char* k,double& v,double max){
    auto i=region.find(k);if(i==region.end())return true;
    std::istringstream value(i->second);value.imbue(std::locale::classic());value>>std::noskipws>>v;
    return value&&value.peek()==std::char_traits<char>::eof()&&std::isfinite(v)&&v>=0&&v<=max;
   };
   if(!real("loop_crossfade",x.crossfadeSeconds,10)||!real("pitch_random",x.pitchRandom,1200)||!real("amp_random",x.ampRandom,12))return false;
   if(!read("sw_lokey",x.switchLow)||!read("sw_hikey",x.switchHigh)||!read("sw_last",x.switchLast)||!read("sw_default",x.switchDefault))return false;
   if((x.switchLow<0)!=(x.switchHigh<0)||x.switchLow>x.switchHigh)return false;
   if(x.switchLast>=0&&(x.switchLast<x.switchLow||x.switchLast>x.switchHigh))return false;
   if(x.switchDefault>=0&&(x.switchDefault<x.switchLow||x.switchDefault>x.switchHigh))return false;
   auto seq=[&](const char* k,int& v){auto i=region.find(k);if(i==region.end())return true;auto& s=i->second;auto q=std::from_chars(s.data(),s.data()+s.size(),v);return q.ec==std::errc{}&&q.ptr==s.data()+s.size()&&v>=1&&v<=32;};
   if(!seq("seq_length",x.seqLength)||!seq("seq_position",x.seqPosition)||x.seqPosition>x.seqLength)return false;
   if(x.loop!=LoopMode::noLoop){
    if(x.loopStart==unspecifiedFrame||x.loopEnd==unspecifiedFrame||x.loopStart<x.offset||x.loopStart>=x.loopEnd||x.loopEnd>x.end||x.trigger==Trigger::release)return false;
   }else if(x.crossfadeSeconds!=0)return false;
   if(result.size()>=65536)return false;result.push_back(std::move(x));pending=false;return true;
 };
 if(input.size()>16*1024*1024)return fail("SFZ too large");
 size_t p=0;auto ws=[&](size_t i){return i<input.size()&&std::isspace(static_cast<unsigned char>(input[i]));};
 while(p<input.size()){
   if(ws(p)){++p;continue;}
   if(input.substr(p,2)=="//"){auto e=input.find('\n',p);p=e==input.npos?input.size():e+1;continue;}
   if(input[p]=='<'){if(!finish())return fail("Invalid region");auto e=input.find('>',p);if(e==input.npos)return fail("Unclosed header");auto tag=input.substr(p+1,e-p-1);p=e+1;
     if(tag=="control"){control.clear();active=&control;}
     else if(tag=="global"){global.clear();group.clear();groupActive=false;active=&global;}
     else if(tag=="group"){group=global;groupActive=true;active=&group;}
     else if(tag=="region"){region=groupActive?group:global;active=&region;pending=true;}
     else return fail("Unsupported SFZ header");
     continue;
   }
   if(!active)return fail("Missing SFZ header");
   auto eq=input.find('=',p);if(eq==input.npos)return fail("Missing opcode value");auto k=input.substr(p,eq-p);
   if(k.empty()||k.find_first_of(" \t\r\n<>")!=k.npos)return fail("Invalid opcode");
   if(k=="default_path"){if(active!=&control)return fail("default_path outside control");}else if(active==&control)return fail("Unsupported control opcode");
   else if(k!="sample"&&k!="key"&&k!="lokey"&&k!="hikey"&&k!="pitch_keycenter"&&k!="lovel"&&k!="hivel"&&k!="offset"&&k!="end"&&k!="loop_mode"&&k!="loop_start"&&k!="loop_end"&&k!="loop_crossfade"&&k!="trigger"&&k!="sw_lokey"&&k!="sw_hikey"&&k!="sw_last"&&k!="sw_default"&&k!="seq_length"&&k!="seq_position"&&k!="pitch_random"&&k!="amp_random")return fail("Unsupported SFZ opcode");
   p=eq+1;size_t start=p;
   while(p<input.size()&&input[p]!='<'&&input.substr(p,2)!="//"){
     if(ws(p)){size_t q=p;while(ws(q))++q;size_t z=q;while(z<input.size()&&(std::isalnum(static_cast<unsigned char>(input[z]))||input[z]=='_'))++z;if(z>q&&z<input.size()&&input[z]=='=')break;}
     ++p;
   }
   auto v=input.substr(start,p-start);while(!v.empty()&&std::isspace(static_cast<unsigned char>(v.back())))v.remove_suffix(1);
   if(v.empty())return fail("Empty opcode");(*active)[std::string(k)]=std::string(v);
 }
 if(!finish()||result.empty())return fail("No valid regions");out.swap(result);return true;
}
}
