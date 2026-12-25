#pragma once
#include <string>
#include <array>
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
#include <type_traits>
namespace cosmos::omnisource {
enum class LoopMode { noLoop, continuous, sustain };
enum class Trigger { attack, release, first, legato };
inline constexpr uint64_t unspecifiedFrame=std::numeric_limits<uint64_t>::max();
struct SfzControl {int cc1Default=-1;std::string cc1Label;};
inline float ccFadeAmplitude(const std::array<uint8_t,4>& e,bool power,float cc){
 auto ramp=[&](unsigned i){return e[i]==e[i+1]?float(cc>=e[i]):std::clamp((cc-e[i])/float(e[i+1]-e[i]),0.f,1.f);};
 float gain=1.f;if(e[0]!=255)gain*=ramp(0);if(e[2]!=255)gain*=1.f-ramp(2);
 return power?std::sqrt(gain):gain;
}
struct SfzRegion {
 std::string sample; int low=0,high=127,root=60,lowVel=0,highVel=127;
 LoopMode loop=LoopMode::noLoop; Trigger trigger=Trigger::attack;
 uint64_t offset=0,end=unspecifiedFrame,loopStart=unspecifiedFrame,loopEnd=unspecifiedFrame;
 double crossfadeSeconds=0;
 int16_t switchLow=-1,switchHigh=-1,switchLast=-1,switchDefault=-1,previousNote=-1;
 float rtDecay=0; // dB per second, release samples only
 int16_t seqLength=1,seqPosition=1;
 std::array<uint8_t,4> velFade{255,255,255,255};
 double pitchRandom=0,ampRandom=0;
 std::string globalLabel,groupLabel;
 double volume=0,tune=0,bendUp=200,bendDown=-200,attack=0,decay=0,sustain=100,release=0,attackShape=0,pan=0;
 bool hasEnvelope=false,hasCurve=false,extended=false,ccPower=true,velPower=true;
 std::array<float,128> velocityCurve{};
 // 101 is the legacy/absent marker: existing sealed banks keep their exact gain.
 double ampVeltrack=101;
 float velAttack=0;
 std::array<uint8_t,4> ccFade{255,255,255,255};
 bool hasVelFade()const{return velFade[0]!=255||velFade[2]!=255;}
 double velocityFadeAmplitude(int velocity)const{
   const float v=float(std::clamp(velocity,1,127));
   auto ramp=[&](unsigned i){return velFade[i]==velFade[i+1]?float(v>=velFade[i]):std::clamp((v-velFade[i])/float(velFade[i+1]-velFade[i]),0.f,1.f);};
   float g=1.f;
   if(velFade[0]!=255)g*=ramp(0);
   if(velFade[2]!=255)g*=velFade[2]==velFade[3]?float(v<=velFade[2]):1.f-ramp(2);
   return velPower?std::sqrt(g):g;
 }
 bool hasCcFade()const{return ccFade[0]!=255||ccFade[2]!=255;}
 bool hasVeltrack()const{return ampVeltrack>=-100&&ampVeltrack<=100;}
 double velocityAmplitude(int velocity)const{
   const int v=std::clamp(velocity,1,127);
   if(hasCurve)return velocityCurve[v];
   if(!hasVeltrack())return 1.;
   const double track=std::abs(ampVeltrack)*.01;
   const double x=ampVeltrack<0?double(127-v)/126.:double(v)/127.;
   return (1.-track)+track*x*x;
 }

 bool advanced()const{return switchLow>=0||switchLast>=0||previousNote>=0||rtDecay>0||seqLength>1||trigger==Trigger::first||trigger==Trigger::legato||pitchRandom>0||ampRandom>0;}
};
inline bool sfzMapping(std::string_view input,std::vector<SfzRegion>& out,std::string& error,SfzControl* settings=nullptr){
 out.clear();error.clear();if(settings)*settings={};SfzControl parsedControl;std::vector<SfzRegion> result;
 using Fields=std::map<std::string,std::string>;
 Fields global,group,region,control;Fields* active=nullptr;bool pending=false, groupActive=false;
 auto fail=[&](std::string msg){error=std::move(msg);return false;};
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
   auto read=[&](const char* k,auto& v){auto i=region.find(k);if(i==region.end())return true;int n=0;if(!note(i->second,n))return false;v=static_cast<std::remove_reference_t<decltype(v)>>(n);return true;};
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
   auto real=[&](const char* k,double& v,double max,double min=0.){
    auto i=region.find(k);if(i==region.end())return true;
    std::istringstream value(i->second);value.imbue(std::locale::classic());value>>std::noskipws>>v;
    return value&&value.peek()==std::char_traits<char>::eof()&&std::isfinite(v)&&v>=min&&v<=max;
   };
   if(auto i=region.find("global_label");i!=region.end())x.globalLabel=i->second;
   if(auto i=region.find("group_label");i!=region.end())x.groupLabel=i->second;
   x.hasEnvelope=region.count("ampeg_attack")||region.count("ampeg_decay")||region.count("ampeg_sustain")||region.count("ampeg_release")||region.count("ampeg_attack_shape")||region.count("ampeg_vel2attack");
   x.extended=x.hasEnvelope||region.count("volume")||region.count("tune")||region.count("pan")||region.count("bend_up")||region.count("bend_down");
   if(!real("amp_veltrack",x.ampVeltrack,100,-100)||!real("volume",x.volume,24,-144)||!real("tune",x.tune,1200,-1200)||!real("pan",x.pan,100,-100)||
      !real("bend_up",x.bendUp,9600,-9600)||!real("bend_down",x.bendDown,9600,-9600)||
      !real("ampeg_attack",x.attack,100)||!real("ampeg_decay",x.decay,100)||!real("ampeg_sustain",x.sustain,100)||
      !real("ampeg_release",x.release,100)||!real("ampeg_attack_shape",x.attackShape,10,-10))return false;
   double velocityAttack=0;if(!real("ampeg_vel2attack",velocityAttack,100,-100))return false;x.velAttack=float(velocityAttack);
   if(auto i=region.find("xf_cccurve");i!=region.end()){if(i->second=="gain")x.ccPower=false;else if(i->second!="power")return false;}
   const char* edges[]={"xfin_locc1","xfin_hicc1","xfout_locc1","xfout_hicc1"};
   for(unsigned i=0;i<4;i+=2)if(region.count(edges[i])||region.count(edges[i+1])){
    int lo=0,hi=127;if(!vel(edges[i],lo)||!vel(edges[i+1],hi)||lo>hi)return false;
    x.ccFade[i]=uint8_t(lo);x.ccFade[i+1]=uint8_t(hi);x.extended=true;
   }
   if(auto i=region.find("xf_velcurve");i!=region.end()){if(i->second=="gain")x.velPower=false;else if(i->second!="power")return false;}
   const char* velEdges[]={"xfin_lovel","xfin_hivel","xfout_lovel","xfout_hivel"};
   for(unsigned i=0;i<4;i+=2)if(region.count(velEdges[i])||region.count(velEdges[i+1])){
    int lo=i==0?0:127,hi=lo;if(!vel(velEdges[i],lo)||!vel(velEdges[i+1],hi)||lo>hi)return false;
    x.velFade[i]=uint8_t(lo);x.velFade[i+1]=uint8_t(hi);x.extended=true;
   }
   std::array<double,128> points;points.fill(-1);points[0]=0;
   for(int v=1;v<=127;++v){auto key="amp_velcurve_"+std::to_string(v);if(region.count(key)){x.hasCurve=true;if(!real(key.c_str(),points[v],1))return false;}}
   if(x.hasCurve){x.extended=true;if(points[127]<0)points[127]=1;int lo=0;for(int hi=1;hi<=127;++hi)if(points[hi]>=0){for(int v=lo;v<=hi;++v)x.velocityCurve[v]=float(points[lo]+(points[hi]-points[lo])*double(v-lo)/(hi-lo));lo=hi;}}
   if(!real("loop_crossfade",x.crossfadeSeconds,10)||!real("pitch_random",x.pitchRandom,1200)||!real("amp_random",x.ampRandom,12))return false;
   double rt=0;if(!real("rt_decay",rt,200))return false;x.rtDecay=float(rt);
   if(!read("sw_previous",x.previousNote)||!read("sw_lokey",x.switchLow)||!read("sw_hikey",x.switchHigh)||!read("sw_last",x.switchLast)||!read("sw_default",x.switchDefault))return false;
   if((x.switchLow<0)!=(x.switchHigh<0)||x.switchLow>x.switchHigh)return false;
   if(x.switchLast>=0&&(x.switchLast<x.switchLow||x.switchLast>x.switchHigh))return false;
   if(x.switchDefault>=0&&(x.switchDefault<x.switchLow||x.switchDefault>x.switchHigh))return false;
   auto seq=[&](const char* k,int16_t& v){auto i=region.find(k);if(i==region.end())return true;auto& s=i->second;auto q=std::from_chars(s.data(),s.data()+s.size(),v);return q.ec==std::errc{}&&q.ptr==s.data()+s.size()&&v>=1&&v<=32;};
   if(!seq("seq_length",x.seqLength)||!seq("seq_position",x.seqPosition)||x.seqPosition>x.seqLength)return false;
   if(x.loop!=LoopMode::noLoop){
    if(x.loopStart==unspecifiedFrame||x.loopEnd==unspecifiedFrame||x.loopStart<x.offset||x.loopStart>=x.loopEnd||x.loopEnd>x.end||x.trigger==Trigger::release)return false;
   }else if(x.crossfadeSeconds!=0)return false;
   if(result.size()>=65536)return false;result.push_back(std::move(x));pending=false;return true;
 };
 if(input.size()>16*1024*1024)return fail("Fichier SFZ trop volumineux");
 if(input.substr(0,3)=="\xef\xbb\xbf")input.remove_prefix(3);
 size_t p=0;auto ws=[&](size_t i){return i<input.size()&&std::isspace(static_cast<unsigned char>(input[i]));};
 while(p<input.size()){
   if(ws(p)){++p;continue;}
   if(input.substr(p,2)=="//"){auto e=input.find('\n',p);p=e==input.npos?input.size():e+1;continue;}
   if(input[p]=='<'){if(!finish())return fail("Région SFZ invalide avant la ligne "+std::to_string(1+std::count(input.begin(),input.begin()+p,'\n')));auto e=input.find('>',p);if(e==input.npos)return fail("En-tête SFZ non fermé");auto tag=input.substr(p+1,e-p-1);p=e+1;
     if(tag=="control"){control.clear();active=&control;}
     else if(tag=="global"){global.clear();group.clear();groupActive=false;active=&global;}
     else if(tag=="group"){group=global;groupActive=true;active=&group;}
     else if(tag=="region"){region=groupActive?group:global;active=&region;pending=true;}
     else return fail("En-tête SFZ non pris en charge : "+std::string(tag));
     continue;
   }
   if(!active)return fail("En-tête SFZ manquant");
   auto eq=input.find('=',p);if(eq==input.npos)return fail("Valeur d’opcode manquante");auto k=input.substr(p,eq-p);
   if(k.empty()||k.find_first_of(" \t\r\n<>")!=k.npos)return fail("Opcode invalide");
   if(k=="default_path"){if(active!=&control)return fail("default_path hors de control");}else if(active==&control){if(k!="set_cc1"&&k!="label_cc1")return fail("Opcode control non pris en charge : "+std::string(k));if(!result.empty())return fail("Commande CC1 après la première région");}
   else if(k.starts_with("amp_velcurve_")){int v=0;auto a=k.substr(13);auto q=std::from_chars(a.data(),a.data()+a.size(),v);if(q.ec!=std::errc{}||q.ptr!=a.data()+a.size()||v<1||v>127)return fail("Opcode SFZ invalide : "+std::string(k));}
   else if(k!="xf_velcurve"&&k!="xfin_lovel"&&k!="xfin_hivel"&&k!="xfout_lovel"&&k!="xfout_hivel"&&k!="sw_previous"&&k!="rt_decay"&&k!="ampeg_vel2attack"&&k!="xf_cccurve"&&k!="xfin_locc1"&&k!="xfin_hicc1"&&k!="xfout_locc1"&&k!="xfout_hicc1"&&k!="amp_veltrack"&&k!="global_label"&&k!="group_label"&&k!="volume"&&k!="tune"&&k!="pan"&&k!="bend_up"&&k!="bend_down"&&k!="ampeg_attack"&&k!="ampeg_decay"&&k!="ampeg_sustain"&&k!="ampeg_release"&&k!="ampeg_attack_shape"&&k!="sample"&&k!="key"&&k!="lokey"&&k!="hikey"&&k!="pitch_keycenter"&&k!="lovel"&&k!="hivel"&&k!="offset"&&k!="end"&&k!="loop_mode"&&k!="loop_start"&&k!="loop_end"&&k!="loop_crossfade"&&k!="trigger"&&k!="sw_lokey"&&k!="sw_hikey"&&k!="sw_last"&&k!="sw_default"&&k!="seq_length"&&k!="seq_position"&&k!="pitch_random"&&k!="amp_random")return fail("Opcode SFZ non pris en charge : "+std::string(k)+" (ligne "+std::to_string(1+std::count(input.begin(),input.begin()+p,'\n'))+")");
   p=eq+1;size_t start=p;
   while(p<input.size()&&input[p]!='<'&&input.substr(p,2)!="//"){
     if(ws(p)){size_t q=p;while(ws(q))++q;size_t z=q;while(z<input.size()&&(std::isalnum(static_cast<unsigned char>(input[z]))||input[z]=='_'))++z;if(z>q&&z<input.size()&&input[z]=='=')break;}
     ++p;
   }
   auto v=input.substr(start,p-start);while(!v.empty()&&std::isspace(static_cast<unsigned char>(v.back())))v.remove_suffix(1);
   if(v.empty())return fail("Opcode vide");
   if(k=="set_cc1"){int n=0;auto q=std::from_chars(v.data(),v.data()+v.size(),n);if(q.ec!=std::errc{}||q.ptr!=v.data()+v.size()||n<0||n>127)return fail("set_cc1 invalide");parsedControl.cc1Default=n;}
   if(k=="label_cc1"){if(v.size()>128||v.find_first_of("\r\n")!=v.npos)return fail("label_cc1 invalide");parsedControl.cc1Label=std::string(v);}
   (*active)[std::string(k)]=std::string(v);
 }
 if(!finish()||result.empty())return fail("Aucune région SFZ valide ou dernière région invalide");out.swap(result);if(settings)*settings=std::move(parsedControl);return true;
}
}
