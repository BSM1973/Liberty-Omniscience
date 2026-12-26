#include <fstream>
#include <filesystem>
#include <algorithm>
#include <juce_audio_utils/juce_audio_utils.h>
#include "CosmosEngine.h"
#include "FactoryPresetGain.h"
#include "FactoryPresetDesign.h"
#include "FactoryPresetDesignGain.h"
#include "OmnisourceImport.h"
#include "OmnisourceLibrary.h"
#include "OmnisourceArtwork.h"
#include "MultiRenderExchange.h"
#include "CosmosArp.h"
#include "CosmosMotion.h"
#include "CosmosTrajectory.h"
#include "CosmosMutation.h"
#include <memory>
#include <vector>
#include <atomic>
#include <mutex>
#include <map>
#include <set>
#include <future>
#include <chrono>
#if defined(COSMOS_PRESET_QA)
#include <thread>
#include <condition_variable>
#include <functional>
#include <chrono>
#include <iostream>
#include "SampleAuditEpoch.h"
#include "CosmosRealtimeClock.h"
#endif
#if defined(COSMOS_PRESET_QA) && JUCE_MAC
#include <mach/mach.h>
#elif defined(COSMOS_PRESET_QA) && JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#endif

namespace {
using State=juce::AudioProcessorValueTreeState;
using ID=juce::ParameterID;
using F=juce::AudioParameterFloat;
using B=juce::AudioParameterBool;
using C=juce::AudioParameterChoice;
const juce::StringArray filterNames={"Historique","Bypass","Passe-bas 6","Passe-haut 6","Passe-bas 12","Passe-haut 12","Passe-bande 12","Coupe-bande 12","Passe-bas 24","Passe-haut 24","Passe-bande cascade","Coupe-bande cascade","Passe-bas 36","Passe-haut 36","Passe-bas 48","Passe-haut 48","Passe-bas 18","Passe-haut 18","Ladder 24","Transistor Ladder 24","Diode Ladder 24","OTA 12","OTA 24","Analogique 12","Analogique HP 24","Analogique HP 12",juce::String::fromUTF8("Comb rétroaction +"),juce::String::fromUTF8("Comb rétroaction −"),"Comb direct +",juce::String::fromUTF8("Comb direct −"),"Formant A","Formant E","Formant I","Formant O","Formant U",juce::String::fromUTF8("All-Pass 2 pôles"),"All-Pass cascade","Cloche boost","Cloche cut","Shelf grave","Shelf aigu",juce::String::fromUTF8("Triple résonance"),"Morph LP BP HP","Morph LP Notch","Morph BP HP","Harmoniques 1 2 3","Harmoniques impaires",juce::String::fromUTF8("Phaser 4 pôles"),juce::String::fromUTF8("Phaser 6 pôles"),"Comb amorti +",juce::String::fromUTF8("Comb amorti −"),"Morph vocal A I","Morph vocal O U","Morph vocal A O","Vactrol doux","Low Pass Gate rapide","Vactrol passe-bande",juce::String::fromUTF8("Asymétrique LP"),juce::String::fromUTF8("Asymétrique HP"),juce::String::fromUTF8("Métal cloche"),juce::String::fromUTF8("Métal plaque"),juce::String::fromUTF8("Métal barre"),juce::String::fromUTF8("Métal membrane"),juce::String::fromUTF8("Multibande serré"),"Multibande large",juce::String::fromUTF8("Cloche alternée serrée"),juce::String::fromUTF8("Cloche alternée large"),"Hybride BP cloche","Hybride BP shelf","Hybride phase cloche","Hybride double shelf",juce::String::fromUTF8("Résonateur auto-oscillant")};
const std::array<const char*,9> filterModKeys={"fMorph","f2Morph","fKey","fVel","fDepth","fAttack","fDecay","fSustain","fRelease"};
const std::array<const char*,9> filterModLabels={"Morphing A","Morphing B","Suivi clavier","Vélocité","Env. (octaves)","Attaque filtre","Déclin filtre","Sustain filtre","Relâchement"};
const std::array<const char*,8> filterKeys={"cutoff","fRes","fDrive","f2Cutoff","f2Res","f2Drive","fMix","fTrim"};
const std::array<const char*,8> filterLabels={"Fréquence 1","Résonance 1","Saturation 1","Fréquence 2","Résonance 2","Saturation 2","Balance parallèle","Niveau"};
const std::array<const char*,8> keys={"gain","pan","tune","cutoff","attack","decay","sustain","release"};
const std::array<const char*,8> names={"Volume","Panoramique","Accordage","Fréquence","Attaque","Déclin","Sustain","Relâchement"};
const std::array<const char*,10> categories={"Analog","Pads","Bass","Keys","Plucks","Cinematic","Leads","Textures","Bells","Soft"};
const std::array<const char*,10> adjectives={"Dawn","Orbit","Nebula","Horizon","Nova","Eclipse","Zenith","Vortex","Halo","Astra"};
juce::String id(int k,const char* key){return juce::String::charToString(juce::juce_wchar('A'+k))+"_"+juce::String::fromUTF8(key);}
const std::array<const char*,9> oscKeys={"level","tune","unison","detune","drift","morph","ratio","depth","drive"};
const std::array<const char*,9> oscNames={"Niveau","Accordage","Unisson","Dispersion","Dérive","Morphing","Ratio","Profondeur","Saturation"};
const std::array<const char*,9> grainKeys={"gSize","gDensity","gPosition","gSpread","gStretch","gPitch","gBlur","gStart","gEnd"};
const std::array<const char*,9> grainNames={"Taille (ms)","Densité","Position","Dispersion","Stretch","Jitter (cents)","Blur","Début boucle","Fin boucle"};
const std::array<const char*,3> grainFlags={"gFreeze","gReverse","gSync"};
juce::String oid(int k,int o,const char* key){return id(k,(juce::String("osc")+juce::String(o+1)+"_"+key).toRawUTF8());}
juce::String presetName(int i){if(i>=270)return juce::String("Mutation / ")+categories[size_t((i-270)/10)]+" "+adjectives[size_t(i%10)];if(i>=200)return "Filtres / "+filterNames[i-198];if(i>=100)return juce::String("Granular / ")+categories[size_t((i-100)/10)]+" "+adjectives[size_t(i%10)];return juce::String(categories[size_t(i/10)])+" / "+adjectives[size_t(i%10)];}
const juce::StringArray lfoShapes={"Sinus","Triangle","Dent montante","Dent descendante",juce::String::fromUTF8("Carrée"),"Sample & Hold","Exponentielle","Logarithmique",juce::String::fromUTF8("S & H lissé"),juce::String::fromUTF8("Aléatoire progressif"),juce::String::fromUTF8("Cosinus relevé"),"Escalier 8"};
const juce::StringArray lfoDest={"Aucune",juce::String::fromUTF8("Fréquence filtre A"),juce::String::fromUTF8("Fréquence filtre B"),"Amplitude","Panoramique","Accordage","Morphing Wavetable","Position granulaire",juce::String::fromUTF8("Densité granulaire")};
const juce::StringArray lfoLayers={"Toutes","Couche A","Couche B","Couche C","Couche D"};
const juce::StringArray lfoDivisions={"Libre (Hz)","1 mesure (4/4)","Blanche","Noire","Croche","Double croche","Triolet de croche",juce::String::fromUTF8("Croche pointée")};
const juce::StringArray lfoPolarities={"Bipolaire","Unipolaire"},lfoModes={juce::String::fromUTF8("Redéclenchement"),"Free Run","Transport"};
const std::array<const char*,9> lfoKeys={"shape","destination","layer","division","rate","depth","phase","polarity","mode"};
juce::String lid(int i,const char* k){return "lfo"+juce::String(i+1)+"_"+k;}
const juce::StringArray envModes={"ADSR","AHDSR","Multisegment 5"},envPlay={"Maintien","Boucle","One Shot"},envCurves={juce::String::fromUTF8("Linéaire"),"Exponentielle","Logarithmique"},envSync={"Secondes","Temps (BPM)"};
const std::array<const char*,15> envKeys={"mode","play","curve","sync","destination","layer","attack","hold","decay","sustain","release","segmentTime","segmentLevel","depth","velocity"};
juce::String freeKey(int j){if(j==0)return "freeEnabled";if(j==1)return "freeCount";return juce::String(j<18?"freeX":j<34?"freeY":"freeCurve")+juce::String((j-2)%16);}
juce::String eid(int i,const char* k){return "modenv"+juce::String(i+1)+"_"+k;}
const juce::StringArray matrixSources=[](){juce::StringArray a{"Aucune"};for(int i=1;i<=8;++i)a.add("LFO "+juce::String(i));for(int i=1;i<=12;++i)a.add("ENV "+juce::String(i));a.addArray({juce::String::fromUTF8("Vélocité"),"Suivi clavier","Molette (CC1)","Aftertouch canal","Aftertouch polyphonique","Pitch Bend"});for(int i=0;i<128;++i)a.add("MIDI CC "+juce::String(i));for(int i=1;i<=8;++i)a.add("Macro "+juce::String(i));a.add("NEXUS X");a.add("NEXUS Y");return a;}();
const juce::StringArray matrixDests=[](){auto a=lfoDest;a.addArray({"Profondeur FM / AM","Ratio FM / AM",juce::String::fromUTF8("Résonance A"),juce::String::fromUTF8("Résonance B")});for(int i=1;i<=8;++i)a.add("Profondeur LFO "+juce::String(i));return a;}();
const juce::StringArray matrixOscs={"Tous","OSC 1","OSC 2","OSC 3","OSC 4","OSC 5"},matrixCurves={juce::String::fromUTF8("Linéaire"),"Quadratique","Racine","Seuil",juce::String::fromUTF8("Personnalisée")};
const std::array<const char*,14> matrixKeys={"enabled","source","destination","layer","polarity","amount","oscillator","curve","smoothing","point0","point1","point2","point3","point4"};
juce::String macroId(int i){return "macro"+juce::String(i+1);}
juce::String mid(int i,const char* k){return "matrix"+juce::String(i+1)+"_"+k;}
const std::array<const char*,14> nexusKeys={"nexusEnabled","nexusX","nexusY","nexusPower","nexusSmooth","nexusLockX","nexusLockY","nexusCenter","nexusInvertX","nexusInvertY","nexusMacroX","nexusMacroY","nexusCCX","nexusCCY"};
const juce::StringArray nexusMacroChoices={"Manuel / MIDI","Macro 1","Macro 2","Macro 3","Macro 4","Macro 5","Macro 6","Macro 7","Macro 8"};
const std::array<const char*,10> morphKeys={"morphEnabled","morphAmount","morphCurve","morphLayer","morphOsc","morphGrain","morphFilter","morphEnv","morphProtectTune","morphProtectGain"};
const juce::StringArray morphCurves={juce::String::fromUTF8("Linéaire"),"Quadratique","Racine"};
const std::array<const char*,8> motionKeys={"motionPlay","motionSync","motionBars","motionMode","motionSpeed","motionIntensity","motionRotate","motionFreeSeconds"};
const juce::StringArray motionModes={"One Shot","Loop","Reverse","Ping-Pong"},motionBars={"1","2","4","8","16","32"};
const std::array<const char*,8> trajectoryKeys={"trajEnabled","trajScaleX","trajScaleY","trajCenterX","trajCenterY","trajEase","trajJitter","trajMacro"};
const std::array<const char*,7> qcKeys={"snapshotXY","snapshotCornerA","snapshotCornerB","snapshotCornerC","snapshotCornerD","motionOverdub","motionQuantize"};
const std::array<const char*,5> snapshotKeys={"snapshotTime","snapshotProtectTune","snapshotProtectGain","snapshotMidi","snapshotMacro"};
const juce::StringArray mutationModes={"Subtle","Musical","Organic","Cinematic","Experimental","Chaos","Custom"};
const std::array<const char*,13> mutationKeys={"mutationMode","mutationAmount","mutationSeed","mutationTune","mutationGain","mutationOsc","mutationWT","mutationFM","mutationGrain","mutationFilter","mutationEnv","mutationLFO","mutationMatrix"};
const juce::StringArray fxNames={"Aucun","Gain","Saturation douce","Clipping","Passe-bas","Passe-haut","Bitcrusher",juce::String::fromUTF8("Largeur stéréo"),juce::String::fromUTF8("Trémolo"),"VCA","FET","Optique","Vari-Mu","Multibande","Limiteur","Expandeur","Noise Gate","Transient Shaper","De-Esser","Lampes","Bandes","Transistors","Soft Clipper","Overdrive",juce::String::fromUTF8("Asymétrique"),"Fuzz","Waveshaper","Wavefolder","Rectification","Chorus analogique",juce::String::fromUTF8("Chorus stéréo"),"Ensemble Chorus","Dimension Chorus","Flanger analogique","Through-Zero Flanger",juce::String::fromUTF8("Phaser 4 pôles"),juce::String::fromUTF8("Phaser 8 pôles"),juce::String::fromUTF8("Phaser 12 pôles"),"Uni-Vibe","Rotary Speaker","Vibrato","Auto Pan","Ring Modulator","Frequency Shifter","Doppler","Stereo Enhancer","Haas Spatializer","Auto Wah","Resonator","Digital Delay","Analog Delay","Tape Echo","Ping-Pong Delay","Stereo Dual Delay","Multitap Delay","Reverse Delay","Ducking Delay","Diffusion Delay","Granular Delay","Shimmer Delay","Modulated Delay","Spectral Delay","Filter Delay","Space Echo","Room Reverb","Studio Reverb","Chamber Reverb","Hall Reverb","Concert Hall","Cathedral Reverb","Plate Reverb","Spring Reverb","Ambient Reverb","Shimmer Reverb","Reverse Reverb","Gated Reverb","Modulated Reverb","Granular Reverb","Infinite Reverb","Spectral Freeze","Spectral Blur","Spectral Morph","Spectral Shifter","Spectral Gate","Spectral Compressor","Pitch Shifter","Harmonizer","Octaver","Formant Shifter","Vocoder","Granular Processor","Time Stretcher","Stutter","Glitch Processor","Beat Repeat","Comb Filter","Resonator Bank","Ring Resonator","Stereo Imager","Transient Designer Pro","Cosmos Multi-FX"};
const std::array<const char*,18> fxKeys={"type","enabled","mix","input","output","a","b","macro","depth","autoGain","quality","cc","sync","stereo","delayFeedbackR","delayTone","delayFreeze","fftQuality"};
juce::String fxid(int rack,int slot,const char* key){return "fx"+juce::String(rack+1)+"_"+juce::String(slot+1)+"_"+key;}
juce::String fxroute(int rack){return "fxroute"+juce::String(rack+1);}
static juce::String arpId(int step,const char* field){return "arpStep"+juce::String(step+1)+"_"+field;}
// Quantise the two bipolar acoustic controls on an exact zero-centred decimal
// grid. JUCE's default start + interval * index can leave a nonzero midpoint
// under fused multiply-add on ARM64 (e.g. 2.68221e-7 dB instead of 0).
juce::NormalisableRange<float> acousticControlRange(float limit,int ticksPerUnit){
  using Range=juce::NormalisableRange<float>;
  Range range(-limit,limit,Range::ValueRemapFunction{},Range::ValueRemapFunction{},
    [ticksPerUnit](float lo,float hi,float value){
      return std::clamp(float(std::floor(double(value)*ticksPerUnit+.5)/ticksPerUnit),lo,hi);
    });
  range.interval=1.f/float(ticksPerUnit); // retain host step count
  return range;
}
State::ParameterLayout layout(){
  State::ParameterLayout p;
  p.add(std::make_unique<F>(ID{"master",1},juce::String::fromUTF8("Volume général"),0.f,1.f,.7f));
  p.add(std::make_unique<B>(ID{"arpEnabled",1},"ARP actif",false));p.add(std::make_unique<B>(ID{"arpLatch",1},"ARP Latch",false));p.add(std::make_unique<B>(ID{"arpHostSync",1},"ARP PPQ",false));p.add(std::make_unique<C>(ID{"arpGroove",1},"ARP Groove",juce::StringArray{"Straight","Pocket","Funk","Push Pull"},0));p.add(std::make_unique<F>(ID{"arpGrooveAmount",1},"ARP Groove amount",0.f,1.f,0.f));
  p.add(std::make_unique<C>(ID{"arpMode",1},"ARP Mode",juce::StringArray{"Up","Down","Up/Down","Random","As Played"},0));
  p.add(std::make_unique<C>(ID{"arpDivision",1},"ARP Division",juce::StringArray{"1/4","1/8","1/16","1/32","1/8T","1/16T","1/32T"},2));
  p.add(std::make_unique<F>(ID{"arpLength",1},"ARP Pas",juce::NormalisableRange<float>(1,32,1),16));p.add(std::make_unique<F>(ID{"arpOctaves",1},"ARP Octaves",juce::NormalisableRange<float>(1,4,1),1));
  p.add(std::make_unique<F>(ID{"arpSwing",1},"ARP Swing",0.f,.48f,0.f));p.add(std::make_unique<F>(ID{"arpHuman",1},"ARP Humanize",0.f,.4f,0.f));p.add(std::make_unique<F>(ID{"arpGate",1},"ARP Gate",.05f,1.f,.85f));
  for(int j=0;j<32;++j){p.add(std::make_unique<B>(ID{arpId(j,"on"),1},"ARP pas actif",true));p.add(std::make_unique<F>(ID{arpId(j,"velocity"),1},"ARP vitesse",.01f,1.f,.8f));p.add(std::make_unique<F>(ID{arpId(j,"gate"),1},juce::String::fromUTF8("ARP durée"),.05f,1.f,.85f));p.add(std::make_unique<F>(ID{arpId(j,"pitch"),1},"ARP transposition",juce::NormalisableRange<float>(-24,24,1),0));p.add(std::make_unique<F>(ID{arpId(j,"voices"),1},"ARP chord size",juce::NormalisableRange<float>(1,4,1),1));for(auto k:{"pitch2","pitch3","pitch4"})p.add(std::make_unique<F>(ID{arpId(j,k),1},"ARP chord interval",juce::NormalisableRange<float>(-24,24,1),0));p.add(std::make_unique<F>(ID{arpId(j,"probability"),1},"ARP Probability",0.f,1.f,1.f));p.add(std::make_unique<F>(ID{arpId(j,"ratchet"),1},"ARP Ratchet",juce::NormalisableRange<float>(1,4,1),1));p.add(std::make_unique<B>(ID{arpId(j,"independent"),1},"ARP Independent",false));for(auto k:{"velocity2","velocity3","velocity4","gate2","gate3","gate4"})p.add(std::make_unique<F>(ID{arpId(j,k),1},"ARP Note expression",.01f,1.f,1.f));}
  for(int k=0;k<4;++k){
    auto add=[&](const char* key,const char* name,float lo,float hi,float def,float skew=1.f){
      p.add(std::make_unique<F>(ID{id(k,key),1},id(k,name),juce::NormalisableRange<float>(lo,hi,0.f,skew),def));
    };
    p.add(std::make_unique<B>(ID{id(k,"enabled"),1},id(k,"Actif"),true));
    p.add(std::make_unique<C>(ID{id(k,"wave"),1},id(k,"Onde"),juce::StringArray{"Sinus","Dent de scie",juce::String::fromUTF8("Carrée"),"Triangle"},k%4));
    add("gain","Volume",0,1,k==0?.5f:.17f);add("pan","Panoramique",-1,1,k==1?-.35f:k==2?.35f:0);
    add("tune","Accordage",-24,24,k==2?12.f:0.f);
    add("cutoff","Fréquence",20,20000,8000,.3f);
    p.add(std::make_unique<C>(ID{id(k,"fModel"),1},id(k,"Filtre 1"),filterNames,0));
    p.add(std::make_unique<C>(ID{id(k,"f2Model"),1},id(k,"Filtre 2"),filterNames,1));
    p.add(std::make_unique<C>(ID{id(k,"fRoute"),1},id(k,"Routage"),juce::StringArray{juce::String::fromUTF8("Série"),juce::String::fromUTF8("Parallèle")},0));
    add("fRes","Résonance 1",0,1,0);add("fDrive","Saturation 1",0,1,0);add("f2Cutoff","Fréquence 2",20,20000,8000,.3f);
    add("f2Res","Résonance 2",0,1,0);add("f2Drive","Saturation 2",0,1,0);add("fMix","Balance",0,1,.5f);add("fTrim","Niveau filtres",0,2,1);
    p.add(std::make_unique<B>(ID{id(k,"fAuto"),1},id(k,"Compensation automatique"),false));
    add("fMorph","Morphing A",0,1,.5f);add("f2Morph","Morphing B",0,1,.5f);add("fKey","Suivi clavier",-1,1,0);add("fVel","Vélocité filtre",-1,1,0);add("fDepth","Enveloppe filtre",-6,6,0);
    add("fAttack","Attaque filtre",.001f,8,.02f,.3f);add("fDecay","Déclin filtre",.005f,8,.3f,.3f);add("fSustain","Sustain filtre",0,1,.5f);add("fRelease","Relâchement filtre",.005f,10,.4f,.3f);
    add("attack","Attaque",.001f,8,.03f,.3f);add("decay","Déclin",.005f,8,.35f,.3f);
    add("sustain","Sustain",0,1,.75f);add("release","Relâchement",.005f,10,.5f,.3f);
    for(int o=0;o<5;++o){
      auto key=[&](const char* n){return oid(k,o,n);};
      auto of=[&](const char* n,float lo,float hi,float def,float step=0.f){p.add(std::make_unique<F>(ID{key(n),1},key(n),juce::NormalisableRange<float>(lo,hi,step),def));};
      p.add(std::make_unique<C>(ID{key("mode"),1},key("mode"),juce::StringArray{"Analogique","Wavetable HD","FM / PM","AM","Sample","Granulaire"},0));
      if(o!=0)p.add(std::make_unique<C>(ID{key("wave"),1},key("wave"),juce::StringArray{"Sinus","Dent de scie",juce::String::fromUTF8("Carrée"),"Triangle"},1));
      p.add(std::make_unique<F>(ID{key("acousticTrim"),1},key("acousticTrim"),acousticControlRange(18.f,10),0.f));
      p.add(std::make_unique<F>(ID{key("acousticDynamics"),1},key("acousticDynamics"),acousticControlRange(1.f,100),0.f));
      of("acousticExpression",0,1,0,.01f);of("acousticVibrato",0,60,0,1.f);of("acousticGlide",0,150,0,1.f);of("level",0,1,o==0?1.f:0.f);of("tune",-24,24,0);of("unison",1,16,1,1);of("detune",0,100,0);of("drift",0,35,0);of("morph",0,1,0);of("ratio",.125f,16,2);of("depth",0,1,0);of("drive",0,1,0);
      p.add(std::make_unique<C>(ID{key("tableSource"),1},key("tableSource"),juce::StringArray{"Historique 16","Factory HD 256","WAV personnel"},0));
      of("gSize",5,500,100);of("gDensity",1,80,20);of("gPosition",0,1,.5f);of("gSpread",0,1,.12f);of("gStretch",.125f,8,1);of("gPitch",0,1200,0);of("gBlur",0,1,0);of("gStart",0,1,0);of("gEnd",0,1,1);
      for(auto flag:grainFlags)p.add(std::make_unique<B>(ID{key(flag),1},key(flag),false));
      p.add(std::make_unique<C>(ID{key("gWindow"),1},key("gWindow"),juce::StringArray{"Hann","Triangle",juce::String::fromUTF8("Trapèze")},0));
      p.add(std::make_unique<C>(ID{key("gSource"),1},key("gSource"),juce::StringArray{"Sample personnel","Cosmic Analog","Metal Resonance","Nebula Noise","Crystal Bell"},0));
      p.add(std::make_unique<B>(ID{key("sync"),1},key("sync"),false));p.add(std::make_unique<B>(ID{key("ring"),1},key("ring"),false));
    }
  }
  for(int i=0;i<cosmos::lfoCount;++i){
    auto addChoice=[&](const char* key,const juce::StringArray& choices){p.add(std::make_unique<C>(ID{lid(i,key),1},lid(i,key),choices,0));};
    addChoice("shape",lfoShapes);addChoice("destination",lfoDest);addChoice("layer",lfoLayers);addChoice("division",lfoDivisions);addChoice("polarity",lfoPolarities);addChoice("mode",lfoModes);
    p.add(std::make_unique<F>(ID{lid(i,"rate"),1},lid(i,"rate"),juce::NormalisableRange<float>(.01f,40.f,0.f,.3f),1.f));
    p.add(std::make_unique<F>(ID{lid(i,"depth"),1},lid(i,"depth"),-1.f,1.f,0.f));
    p.add(std::make_unique<F>(ID{lid(i,"phase"),1},lid(i,"phase"),0.f,1.f,0.f));
  }
  for(int i=0;i<cosmos::modEnvCount;++i){
    auto choice=[&](const char* key,const juce::StringArray& values){p.add(std::make_unique<C>(ID{eid(i,key),1},eid(i,key),values,0));};
    choice("mode",envModes);choice("play",envPlay);choice("curve",envCurves);choice("sync",envSync);choice("destination",lfoDest);choice("layer",lfoLayers);
    auto add=[&](const char* key,float lo,float hi,float def,float skew=1.f){p.add(std::make_unique<F>(ID{eid(i,key),1},eid(i,key),juce::NormalisableRange<float>(lo,hi,0.f,skew),def));};
    add("attack",.001f,8,.05f,.3f);add("hold",0,8,.1f,.3f);add("decay",.001f,8,.3f,.3f);add("sustain",0,1,.5f);add("release",.001f,10,.4f,.3f);
    add("segmentTime",.001f,8,.2f,.3f);add("segmentLevel",0,1,.7f);add("depth",-1,1,0);add("velocity",0,1,0);
    p.add(std::make_unique<B>(ID{eid(i,"freeEnabled"),1},eid(i,"freeEnabled"),false));p.add(std::make_unique<F>(ID{eid(i,"freeCount"),1},eid(i,"freeCount"),juce::NormalisableRange<float>(2,16,1),4));cosmos::FreeEnvelope defaults;for(int j=0;j<16;++j){auto x=freeKey(2+j),y=freeKey(18+j),c=freeKey(34+j);add(x.toRawUTF8(),0,1,defaults.x[j]);add(y.toRawUTF8(),0,1,defaults.y[j]);p.add(std::make_unique<F>(ID{eid(i,c.toRawUTF8()),1},eid(i,c.toRawUTF8()),juce::NormalisableRange<float>(0,2,1),0));}
  }
  for(int i=0;i<cosmos::matrixCount;++i){
    auto choice=[&](const char* key,const juce::StringArray& a){p.add(std::make_unique<C>(ID{mid(i,key),1},mid(i,key),a,0));};
    p.add(std::make_unique<B>(ID{mid(i,"enabled"),1},mid(i,"enabled"),false));choice("source",matrixSources);choice("destination",matrixDests);choice("layer",lfoLayers);choice("polarity",juce::StringArray{"Unipolaire","Bipolaire"});
    p.add(std::make_unique<F>(ID{mid(i,"amount"),1},mid(i,"amount"),-1.f,1.f,0.f));choice("oscillator",matrixOscs);choice("curve",matrixCurves);p.add(std::make_unique<F>(ID{mid(i,"smoothing"),1},mid(i,"smoothing"),0.f,200.f,0.f));for(int j=0;j<5;++j)p.add(std::make_unique<F>(ID{mid(i,matrixKeys[9+j]),1},mid(i,matrixKeys[9+j]),0.f,1.f,j*.25f));
  }
  for(int i=0;i<8;++i)p.add(std::make_unique<F>(ID{macroId(i),1},macroId(i),0.f,1.f,0.f));
  for(int j:{0,3,5,6,7,8,9})p.add(std::make_unique<B>(ID{nexusKeys[j],1},nexusKeys[j],false));
  for(int j:{1,2})p.add(std::make_unique<F>(ID{nexusKeys[j],1},nexusKeys[j],0.f,1.f,.5f));
  p.add(std::make_unique<F>(ID{nexusKeys[4],1},nexusKeys[4],0.f,500.f,30.f));
  for(int j:{10,11})p.add(std::make_unique<C>(ID{nexusKeys[j],1},nexusKeys[j],nexusMacroChoices,0));
  for(int j:{12,13})p.add(std::make_unique<F>(ID{nexusKeys[j],1},nexusKeys[j],juce::NormalisableRange<float>(-1,127,1),-1));
  p.add(std::make_unique<B>(ID{morphKeys[0],1},morphKeys[0],false));p.add(std::make_unique<F>(ID{morphKeys[1],1},morphKeys[1],0.f,1.f,1.f));p.add(std::make_unique<C>(ID{morphKeys[2],1},morphKeys[2],morphCurves,0));for(int j=3;j<10;++j)p.add(std::make_unique<B>(ID{morphKeys[j],1},morphKeys[j],true));
  p.add(std::make_unique<B>(ID{motionKeys[0],1},"Motion lecture",false));p.add(std::make_unique<B>(ID{motionKeys[1],1},"Motion synchro",true));p.add(std::make_unique<C>(ID{motionKeys[2],1},"Motion mesures",motionBars,2));p.add(std::make_unique<C>(ID{motionKeys[3],1},"Motion mode",motionModes,1));p.add(std::make_unique<F>(ID{motionKeys[4],1},"Motion vitesse",.25f,4.f,1.f));p.add(std::make_unique<F>(ID{motionKeys[5],1},juce::String::fromUTF8("Motion intensité"),0.f,1.f,1.f));p.add(std::make_unique<F>(ID{motionKeys[6],1},"Motion rotation",-180.f,180.f,0.f));p.add(std::make_unique<F>(ID{motionKeys[7],1},"Motion secondes",1.f,120.f,8.f));
  p.add(std::make_unique<B>(ID{trajectoryKeys[0],1},"Trajectoire active",false));
  for(int j=1;j<=2;++j)p.add(std::make_unique<F>(ID{trajectoryKeys[j],1},trajectoryKeys[j],0.f,2.f,1.f));
  for(int j=3;j<=4;++j)p.add(std::make_unique<F>(ID{trajectoryKeys[j],1},trajectoryKeys[j],0.f,1.f,.5f));
  p.add(std::make_unique<C>(ID{trajectoryKeys[5],1},"Trajectoire vitesse",juce::StringArray{"Constante",juce::String::fromUTF8("Accélérer"),"Ralentir",juce::String::fromUTF8("Lissée")},0));
  p.add(std::make_unique<F>(ID{trajectoryKeys[6],1},"Trajectoire variation",0.f,1.f,0.f));p.add(std::make_unique<C>(ID{trajectoryKeys[7],1},"Trajectoire macro",nexusMacroChoices,0));
  p.add(std::make_unique<F>(ID{snapshotKeys[0],1},"Transition snapshot (s)",juce::NormalisableRange<float>(.01f,60.f,0.f,.3f),.01f));
  for(int j=1;j<=3;++j)p.add(std::make_unique<B>(ID{snapshotKeys[j],1},snapshotKeys[j],j!=3));
  p.add(std::make_unique<C>(ID{snapshotKeys[4],1},"Macro snapshots",nexusMacroChoices,0));
  p.add(std::make_unique<C>(ID{mutationKeys[0],1},"Mutation mode",mutationModes,1));p.add(std::make_unique<F>(ID{mutationKeys[1],1},juce::String::fromUTF8("Mutation intensité"),0.f,1.f,.35f));p.add(std::make_unique<F>(ID{mutationKeys[2],1},"Mutation graine",juce::NormalisableRange<float>(1.f,16777215.f,1.f),12345.f));for(int j=3;j<13;++j)p.add(std::make_unique<B>(ID{mutationKeys[j],1},mutationKeys[j],true));
  p.add(std::make_unique<B>(ID{qcKeys[0],1},"Morphing snapshots XY",false));
  juce::StringArray corners{"Vide"};for(int j=1;j<=16;++j)corners.add("S"+juce::String(j));
  for(int j=1;j<=4;++j)p.add(std::make_unique<C>(ID{qcKeys[j],1},qcKeys[j],corners,j));
  p.add(std::make_unique<B>(ID{qcKeys[5],1},"Motion overdub",false));
  p.add(std::make_unique<C>(ID{qcKeys[6],1},"Motion quantification",juce::StringArray{"Libre","1/4","1/8","1/16","1/32"},0));
  for(int k=0;k<cosmos::fxRacks;++k){p.add(std::make_unique<B>(ID{fxroute(k),1},juce::String::fromUTF8("FX parallèle"),false));for(int j=0;j<cosmos::fxSlots;++j){auto key=[&](int i){return ID{fxid(k,j,fxKeys[i]),1};};p.add(std::make_unique<C>(key(0),"FX type",fxNames,0));p.add(std::make_unique<B>(key(1),"FX actif",false));p.add(std::make_unique<F>(key(2),"FX Dry/Wet",0.f,1.f,1.f));p.add(std::make_unique<F>(key(3),juce::String::fromUTF8("FX entrée"),0.f,2.f,1.f));p.add(std::make_unique<F>(key(4),"FX sortie",0.f,2.f,1.f));p.add(std::make_unique<F>(key(5),"FX A",0.f,1.f,.5f));p.add(std::make_unique<F>(key(6),"FX B",0.f,1.f,.5f));p.add(std::make_unique<C>(key(7),"FX macro",nexusMacroChoices,0));p.add(std::make_unique<F>(key(8),"FX profondeur",-1.f,1.f,0.f));p.add(std::make_unique<B>(key(9),"FX compensation",false));p.add(std::make_unique<C>(key(10),juce::String::fromUTF8("FX sous-échantillons"),juce::StringArray{"1x","2x","4x","8x","16x"},0));p.add(std::make_unique<F>(key(11),"FX CC",juce::NormalisableRange<float>(-1.f,127.f,1.f),-1.f));p.add(std::make_unique<B>(key(12),"FX tempo",false));p.add(std::make_unique<F>(key(13),juce::String::fromUTF8("FX phase stéréo"),0.f,1.f,.5f));p.add(std::make_unique<F>(key(14),"Feedback droit",0.f,1.f,.5f));p.add(std::make_unique<F>(key(15),"Filtre feedback",0.f,1.f,.75f));p.add(std::make_unique<B>(key(16),juce::String::fromUTF8("Freeze délai"),false));p.add(std::make_unique<C>(key(17),juce::String::fromUTF8("Résolution FFT"),juce::StringArray{"512","1024","2048","4096"},0));}}
  p.add(std::make_unique<F>(ID{"presetGain",2},juce::String::fromUTF8("Gain preset (dB)"),juce::NormalisableRange<float>(0.f,30.f,.1f),0.f));
  p.add(std::make_unique<F>(ID{"factoryOutputGain",3},juce::String::fromUTF8("Niveau de sortie preset (dB)"),juce::NormalisableRange<float>(0.f,12.f,.1f),0.f));
  p.add(std::make_unique<F>(ID{"userOutputGain",4},juce::String::fromUTF8("Compensation sortie utilisateur (dB)"),juce::NormalisableRange<float>(0.f,36.f,.1f),0.f));
  p.add(std::make_unique<F>(ID{"acousticOutputGain",5},juce::String::fromUTF8("Compensation banque acoustique (dB)"),juce::NormalisableRange<float>(0.f,36.f,.1f),0.f));
  p.add(std::make_unique<F>(ID{"factoryBalance",6},juce::String::fromUTF8("Équilibre du preset (dB)"),juce::NormalisableRange<float>(0.f,14.f,.1f),0.f));
  return p;
}
class Processor final:public juce::AudioProcessor,private juce::Timer {
public:
  State state{*this,nullptr,"OMNISCIENCE",layout()};
  std::array<std::atomic<bool>,370> browserFavorites{};std::atomic<int> browserPreviewRequest{-2};int previewSamplesLeft=0;
  void requestBrowserPreview(int note)noexcept{browserPreviewRequest.store(note,std::memory_order_release);}
  juce::String sampleArtworkPath(int layer)const{std::lock_guard<std::mutex> lock(sampleMutex);if(layer<0||layer>=4||samplePaths[layer].isEmpty())return {};return samplePaths[layer];}
  // Control-thread-owned immutable banks. Audio snapshots only raw atomic pointers;
  // no file IO, allocation, reference-count release or locking in the callback.
  using AcousticBank=cosmos::omnisource::LoadedInstrument;
  struct AcousticCacheEntry {juce::String path;juce::int64 size;juce::Time modified;uint32_t checksum;size_t bytes;std::unique_ptr<AcousticBank> bank;};
  static constexpr size_t acousticLimit=128u*1024u*1024u;
  mutable std::mutex omnisourceRecallMutex;
  std::array<std::array<juce::String,5>,4> omnisourcePaths{};
  std::array<std::array<std::atomic<const AcousticBank*>,5>,4> acousticSlots{};
  std::array<std::array<juce::int64,5>,4> acousticChecksums{};
  std::vector<AcousticCacheEntry> acousticCache;
  size_t acousticBytes=0;
  static const AcousticBank* missingAcoustic(){static const AcousticBank empty;return &empty;}
  void rememberOmnisource(int k,int o,const juce::String& path,juce::int64 checksum=-1){
    if(k<0||k>=4||o<0||o>=5)return;
    std::lock_guard<std::mutex> lock(omnisourceRecallMutex);norlChoice[k][o].store(0);omnisourcePaths[k][o]=path;acousticChecksums[k][o]=checksum;
    acousticSlots[k][o].store(path.isEmpty()?nullptr:missingAcoustic(),std::memory_order_release);
  }
  juce::String recalledOmnisource(int k,int o)const{if(k<0||k>=4||o<0||o>=5)return {};std::lock_guard<std::mutex> lock(omnisourceRecallMutex);return omnisourcePaths[k][o];}
  std::array<std::array<std::atomic<int>,5>,4> norlChoice{};
  static bool isNorL(const AcousticBank* bank){
    return bank && bank->switchLow==12 && bank->switchHigh==19 &&
           bank->metadata.name=="NorL Vintage Liberty";
  }
  int norlSelection(int k,int o)const{
    std::lock_guard<std::mutex> lock(omnisourceRecallMutex);
    return isNorL(acousticSlots[k][o].load())?norlChoice[k][o].load():-1;
  }
  void selectNorL(int k,int o,int choice){
    if(choice<0||choice>8)return;
    std::lock_guard<std::mutex> lock(omnisourceRecallMutex);
    if(isNorL(acousticSlots[k][o].load()))norlChoice[k][o].store(choice);
  }
  void clearOmnisources(){for(auto& row:norlChoice)for(auto& c:row)c.store(0);std::lock_guard<std::mutex> lock(omnisourceRecallMutex);omnisourcePaths={};for(auto& row:acousticChecksums)row.fill(-1);for(auto& row:acousticSlots)for(auto& slot:row)slot.store(nullptr,std::memory_order_release);}
  juce::String loadAcousticLocked(juce::String& targetPath,juce::int64& targetChecksum,std::atomic<const AcousticBank*>& targetSlot,const juce::File& file,juce::int64 expected,bool reuseGenerated=false){
    const auto path=file.getFullPathName();const auto size=file.getSize();const auto stamp=file.getLastModificationTime();
    if(!file.existsAsFile()||!path.endsWithIgnoreCase(".omnisource")||path.length()>4096||size<=0||size>juce::int64(cosmos::omnisource::protected_bank::maxFile))return juce::String::fromUTF8("Banque absente ou supérieure à 64 Gio.");
    try{
      bool encrypted=false;size_t protectedBytes=0;auto opened=cosmos::omnisource::protected_bank::open(std::filesystem::u8path(path.toStdString()),encrypted,&protectedBytes);
      if(!opened)return juce::String::fromUTF8(encrypted?"Banque protégée : clé absente, incorrecte ou contenu altéré.":"Banque inaccessible.");
      auto& input=*opened;
      if(!encrypted&&uint64_t(size)>cosmos::omnisource::streamContainerLimit)return juce::String::fromUTF8("Banque supérieure à 64 Gio.");
      uint32_t identity=0;uint64_t length=0;std::vector<cosmos::omnisource::Entry> index;
      if(!input||!cosmos::omnisource::inspectSealed(input,index,identity,length)||(expected>=0&&juce::int64(identity)!=expected))
        return juce::String::fromUTF8("Banque corrompue ou différente du projet enregistré.");
      for(const auto& e:acousticCache)if(e.path==path&&e.size==size&&e.checksum==identity&&(!e.bank->streamService||!e.bank->streamService->failed())){
        uint32_t actual=0;if(!cosmos::omnisource::containerChecksum(input,length,actual)||actual!=identity||file.getSize()!=size||file.getLastModificationTime()!=stamp)return juce::String::fromUTF8("Banque corrompue ou modifiée.");
        targetPath=path;targetChecksum=identity;targetSlot.store(e.bank.get(),std::memory_order_release);return {};}
      // Consecutive SFZ imports produce identical sealed files under distinct
      // names. Share the existing immutable bank only after byte-for-byte
      // comparison (CRC is a filter, not an equality proof).
      if(reuseGenerated&&!encrypted)for(const auto& e:acousticCache){
        if(e.size!=size||e.checksum!=identity||(e.bank->streamService&&e.bank->streamService->failed()))continue;
        juce::File existing(e.path);if(existing.getSize()!=size||existing.getLastModificationTime()!=e.modified)continue;
        std::ifstream a(std::filesystem::u8path(e.path.toStdString()),std::ios::binary);
        input.clear();input.seekg(0);std::array<char,65536> x{},y{};juce::int64 left=size;bool same=bool(a)&&bool(input);
        while(same&&left>0){auto n=std::streamsize(std::min<juce::int64>(left,x.size()));same=bool(a.read(x.data(),n))&&bool(input.read(y.data(),n))&&std::equal(x.begin(),x.begin()+n,y.begin());left-=n;}
        if(same&&file.getSize()==size&&file.getLastModificationTime()==stamp&&existing.getSize()==size&&existing.getLastModificationTime()==e.modified){
          targetPath=e.path;targetChecksum=identity;targetSlot.store(e.bank.get(),std::memory_order_release);return {};
        }
      }
      input.clear();
      auto bank=std::make_unique<AcousticBank>();
      const size_t available=acousticLimit-acousticBytes,budget=available/sizeof(float);uint32_t decodedIdentity=0;
      bool loaded=false;std::string diagnostic;
      if(!encrypted&&uint64_t(size)<=cosmos::omnisource::streamThreshold)
        loaded=cosmos::omnisource::loadInstrument(input,*bank,std::min<size_t>(budget,16777216),&decodedIdentity)&&decodedIdentity==identity;
      if(!loaded){
        input.clear();loaded=cosmos::omnisource::loadStreamedInstrument(std::move(opened),index,identity,*bank,available,&diagnostic,protectedBytes);
      }
      if(!loaded)return juce::String::fromUTF8(diagnostic.c_str())+juce::String::fromUTF8("\nMémoire disponible : ")+juce::String(double(available)/1048576.,1)+" Mio sur 128 Mio.";
      // PCM entering the synth/filter chain is bounded at nominal full scale.
      const size_t bytes=cosmos::omnisource::instrumentMemory(*bank);
      for(auto& wave:bank->samples)for(auto& value:wave.pcm)value=std::clamp(value,-1.f,1.f);
      if(bytes>acousticLimit-acousticBytes||file.getSize()!=size||file.getLastModificationTime()!=stamp)return juce::String::fromUTF8("Mémoire OMNISOURCE saturée ou fichier modifié.");
      const auto* ptr=bank.get();acousticCache.push_back({path,size,stamp,identity,bytes,std::move(bank)});acousticBytes+=bytes;
      targetPath=path;targetChecksum=identity;targetSlot.store(ptr,std::memory_order_release);return {};
    }catch(const std::exception&){return juce::String::fromUTF8("Chargement OMNISOURCE impossible.");}
  }
  static juce::File librarySettings(){
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Liberty Music Software").getChildFile("Omniscience").getChildFile("OMNISOURCE-location.txt");
  }
  static juce::File libraryKeySettings(){return librarySettings().getSiblingFile("OMNISOURCE-key-location.txt");}
  static void refreshLibraryKey(){
    auto settings=libraryKeySettings();juce::String path;
    if(settings.existsAsFile()&&settings.getSize()<16384)path=settings.loadFileAsString().trim();
    cosmos::omnisource::protected_bank::setLocalKeyLocation(juce::File::isAbsolutePath(path)?std::filesystem::u8path(path.toStdString()):std::filesystem::path{});
  }
  static bool setLibraryKey(const juce::File& key){
    auto settings=libraryKeySettings();
    if(key==juce::File{}){if(settings.existsAsFile()&&!settings.deleteFile())return false;refreshLibraryKey();return true;}
    cosmos::omnisource::protected_bank::Key candidate;
    if(!cosmos::omnisource::protected_bank::readKey(std::filesystem::u8path(key.getFullPathName().toStdString()),candidate))return false;
    if(settings.getParentDirectory().createDirectory().failed())return false;
    juce::TemporaryFile temp(settings);
    if(!temp.getFile().replaceWithText(key.getFullPathName())||!temp.overwriteTargetFileWithTemporary())return false;
    refreshLibraryKey();return true;
  }
  static juce::File libraryFavorites(){return librarySettings().getSiblingFile("OMNISOURCE-favorites.txt");}
  static juce::StringArray readLibraryFavorites(){
    auto f=libraryFavorites();juce::StringArray result;
    if(f.existsAsFile()&&f.getSize()<16384)result.addLines(f.loadFileAsString());
    return result;
  }
  static bool toggleLibraryFavorite(juce::int64 crc){
    if(crc<0)return false;auto items=readLibraryFavorites();auto key=juce::String(crc);
    if(items.contains(key))items.removeString(key);else{if(items.size()>=1024)return false;items.add(key);}
    auto f=libraryFavorites();if(f.getParentDirectory().createDirectory().failed())return false;
    juce::TemporaryFile temp(f);
    return temp.getFile().replaceWithText(items.joinIntoString("\n"))&&temp.overwriteTargetFileWithTemporary();
  }
  static juce::File libraryRoot(){
    auto settings=librarySettings();
    if(settings.existsAsFile()&&settings.getSize()<16384){
      auto path=settings.loadFileAsString().trim();
      if(juce::File::isAbsolutePath(path))return juce::File(path);
    }
    return settings.getParentDirectory().getChildFile("OMNISOURCE");
  }
  static bool setLibraryRoot(const juce::File& root){
    if(!root.isDirectory())return false;
    auto settings=librarySettings();
    if(settings.getParentDirectory().createDirectory().failed())return false;
    juce::TemporaryFile temp(settings);
    return temp.getFile().replaceWithText(root.getFullPathName())&&temp.overwriteTargetFileWithTemporary();
  }
  static juce::String libraryRelative(const juce::String& path){
    using namespace cosmos::omnisource::library;
    if(!juce::File::isAbsolutePath(path))return {};
    try{auto relative=relativeTo(fs::u8path(libraryRoot().getFullPathName().toStdString()),fs::u8path(path.toStdString()));
      auto utf8=relative.generic_u8string();return juce::String::fromUTF8(reinterpret_cast<const char*>(utf8.c_str()));}
    catch(...){return {};}
  }
  static juce::File libraryResolve(const juce::String& relative,juce::int64 checksum=-1){
    using namespace cosmos::omnisource::library;
    if((relative.isEmpty()&&checksum<0)||relative.length()>4096)return {};
    try{auto file=locate(fs::u8path(libraryRoot().getFullPathName().toStdString()),fs::u8path(relative.toStdString()),checksum);
      if(file){auto utf8=file->u8string();return juce::File(juce::String::fromUTF8(reinterpret_cast<const char*>(utf8.c_str())));}}
    catch(...){}
    return {};
  }
  static juce::String convertSfz(const juce::File& sfz,juce::File& result){
    auto folder=libraryRoot();
    if(librarySettings().existsAsFile()&&!folder.isDirectory())return juce::String::fromUTF8("Bibliothèque OMNISOURCE déconnectée. Reconnectez le disque ou choisissez son emplacement.");
    if(folder.createDirectory().failed())return "Dossier OMNISOURCE inaccessible.";
    result=folder.getNonexistentChildFile(sfz.getFileNameWithoutExtension(),".omnisource",false);
    juce::MemoryBlock artwork;
    for(auto ext:{".png",".jpg",".jpeg"}){auto file=sfz.withFileExtension(ext);if(!file.existsAsFile())file=sfz.getSiblingFile(sfz.getFileNameWithoutExtension()+"-artwork"+ext);if(!file.existsAsFile()||file.getSize()>16*1024*1024)continue;auto photo=juce::ImageFileFormat::loadFrom(file);
      if(photo.isValid()&&photo.getWidth()<=4096&&photo.getHeight()<=4096){juce::MemoryOutputStream img;juce::PNGImageFormat png;if(png.writeImageToStream(photo,img))artwork=img.getMemoryBlock();break;}}
    cosmos::omnisource::Metadata metadata;metadata.name=sfz.getFileNameWithoutExtension().toStdString();metadata.category="Acoustic";
    std::string error;bool ok=false;
    {std::ofstream out(std::filesystem::u8path(result.getFullPathName().toStdString()),std::ios::binary);
     if(out)ok=cosmos::omnisource::importSfz(std::filesystem::u8path(sfz.getFullPathName().toStdString()),out,metadata,
       std::span<const uint8_t>(static_cast<const uint8_t*>(artwork.getData()),artwork.getSize()),error);}
    if(!ok){result.deleteFile();return error.empty()?juce::String("Import SFZ impossible."):juce::String::fromUTF8(error.c_str());}
    try{using namespace cosmos::omnisource::library;
      if(auto existing=exactDuplicate(fs::u8path(folder.getFullPathName().toStdString()),fs::u8path(result.getFullPathName().toStdString()))){
        auto path=existing->u8string();auto kept=juce::File(juce::String::fromUTF8(reinterpret_cast<const char*>(path.c_str())));
        if(kept!=result&&result.deleteFile())result=kept; // only the just-created duplicate
      }
    }catch(...){} // conversion remains usable if catalogue comparison fails
    return {};
  }
  std::pair<juce::String,juce::Image> omnisourceArtwork(int k,int o,const juce::String& previous)const{
    std::lock_guard<std::mutex> lock(omnisourceRecallMutex);
    const auto* bank=acousticSlots[k][o].load(std::memory_order_acquire);
    const bool loaded=bank&&bank!=missingAcoustic();
    // Include loaded/missing state so a successfully relinked bank refreshes even at identical path/CRC.
    auto key=omnisourcePaths[k][o]+":"+juce::String(acousticChecksums[k][o])+(loaded?":loaded":":missing");
    if(key==previous)return {key,{}};
    if(!loaded)return {key,{}};
    if(!bank->artwork.empty()){
      auto embedded=juce::ImageFileFormat::loadFrom(bank->artwork.data(),bank->artwork.size());
      if(embedded.isValid())return {key,embedded};
    }
    const auto path=juce::File(omnisourcePaths[k][o]);
    // Optional sidecar beside an already sealed bank; no reconversion needed.
    for(const auto* ext:{".png",".jpg",".jpeg"}){
      auto image=path.getSiblingFile(path.getFileNameWithoutExtension()+"-artwork"+ext);
      if(!image.existsAsFile()||image.getSize()>16*1024*1024)continue;
      auto decoded=juce::ImageFileFormat::loadFrom(image);
      if(decoded.isValid()&&decoded.getWidth()<=4096&&decoded.getHeight()<=4096)return {key,decoded};
    }
    const auto stem=path.getFileNameWithoutExtension().toStdString();
    if(cosmos::artwork::celloName(bank->metadata.name)||cosmos::artwork::celloName(stem)){
      static const auto illustration=juce::ImageFileFormat::loadFrom(cosmos::artwork::celloArtworkJpeg,sizeof(cosmos::artwork::celloArtworkJpeg));
      return {key,illustration};
    }
    return {key,{}};
  }
  juce::String loadOmnisource(int k,int o,const juce::File& file,juce::int64 expected=-1,bool reuseGenerated=false){
    if(k<0||k>=4||o<0||o>=5)return "Oscillateur invalide."; 
    std::lock_guard<std::mutex> lock(omnisourceRecallMutex);
    auto error=loadAcousticLocked(omnisourcePaths[k][o],acousticChecksums[k][o],acousticSlots[k][o],file,expected,reuseGenerated);
    if(error.isEmpty())norlChoice[k][o].store(0);
    return error;
  }
  // Bank references are never reclaimed while a host callback can still own them.
  void reclaimAcousticAtQuiescence(){std::lock_guard<std::mutex> partLock(multiMutex);std::lock_guard<std::mutex> lock(omnisourceRecallMutex);
    for(size_t i=acousticCache.size();i>0;){--i;auto* ptr=acousticCache[i].bank.get();bool used=false;
      for(const auto& row:acousticSlots)for(const auto& slot:row)used|=slot.load(std::memory_order_acquire)==ptr;
      for(int j=1;j<8;++j)if(auto* v=multi[j].voice.get())for(const auto& row:v->acousticSlots)for(const auto& slot:row)used|=slot.load(std::memory_order_acquire)==ptr;
      if(!used){acousticBytes-=acousticCache[i].bytes;acousticCache.erase(acousticCache.begin()+i);}
    }
  }
  juce::String omnisourceName(int k,int o)const{
    std::lock_guard<std::mutex> lock(omnisourceRecallMutex);
    const auto* bank=acousticSlots[k][o].load(std::memory_order_acquire);if(!bank)return {};
    if(bank==missingAcoustic())return juce::String::fromUTF8("OMNISOURCE — banque absente ou invalide");
    return juce::String::fromUTF8("OMNISOURCE — ")+juce::String::fromUTF8(bank->metadata.name.c_str())+" / "+juce::String(int(bank->regions.size()))+" zones"+(bank->streamService?(bank->streamService->failed()?juce::String::fromUTF8(" — erreur disque"):juce::String::fromUTF8(" — streaming SSD")):juce::String{});
  }
  void restoreOmnisources(const juce::ValueTree& tree){
    clearOmnisources();auto refs=tree.getChildWithName("OMNISOURCE_RECALL");
    for(int i=0;i<std::min(20,refs.getNumChildren());++i){auto ref=refs.getChild(i);if(!ref.hasType("SOURCE"))continue;
      int k=int(ref.getProperty("layer",-1)),o=int(ref.getProperty("osc",-1));auto path=ref.getProperty("path").toString();
      if(k<0||k>=4||o<0||o>=5||path.length()>4096||!path.endsWithIgnoreCase(".omnisource"))continue;
      auto checksum=juce::int64(ref.getProperty("crc32",juce::int64(-1)));if(checksum<0||checksum>juce::int64(UINT32_MAX))checksum=-1;
      rememberOmnisource(k,o,path,checksum);
      if(juce::File::isAbsolutePath(path)){auto original=juce::File(path);if(original.existsAsFile())loadOmnisource(k,o,original,checksum);else if(checksum>=0){auto moved=libraryResolve(ref.getProperty("libraryRelative").toString(),checksum);if(moved!=juce::File{})loadOmnisource(k,o,moved,checksum);}}
      selectNorL(k,o,int(ref.getProperty("norlChoice",0)));
    }
  }
  cosmos::Engine engine;
  static constexpr int multiOscFields=33;
  // A preset and its editable synthesis controls share a lifetime. A block
  // rendering the previous voice cannot pick up the incoming preset's values.
  struct MultiVoice{
    cosmos::Engine synth{false};
    const cosmos::Patch patch;
    std::array<std::array<std::atomic<float>,9>,4> layer{};
    std::array<std::array<std::array<std::atomic<float>,multiOscFields>,5>,4> osc{};
    // Assignments travel with this pinned preset owner, not with a mutable global part.
    std::array<std::array<std::atomic<const AcousticBank*>,5>,4> acousticSlots{};
    std::array<std::array<juce::String,5>,4> acousticPaths{};
    std::array<std::array<juce::int64,5>,4> acousticChecksums{};
    cosmos::FxAlignment align;
    cosmos::ArpEngine arp;
    bool running=false,wasPlaying=false,preparedSynthUnused=false;
    int lastChannel=-1,lastPattern=-1;
    // The control side owns the mutable rack description and allocates effects.
    // Once installed, effect storage stays alive for the lifetime of the voice.
    cosmos::FxRack rack;
    int rackDelay;
    std::array<std::unique_ptr<cosmos::FxSlotState>,8> effects;
    explicit MultiVoice(const cosmos::Patch& q):patch(q),rack(q.fx[4]),rackDelay(cosmos::rackLatency(rack)){
      align.prepare(65536);for(auto& row:acousticChecksums)row.fill(-1);
      for(int k=0;k<4;++k){
        auto values=multiLayerValues(q.layer[k]);
        for(int f=0;f<9;++f)layer[k][f].store(values[f],std::memory_order_relaxed);
        for(int o=0;o<5;++o){
          auto fields=multiOscValues(q.layer[k],o);
          for(int f=0;f<multiOscFields;++f)osc[k][o][f].store(fields[f],std::memory_order_relaxed);
        }
      }
    }
    void setRackSlot(int slot,const cosmos::FxParams& params){rack.slots[slot]=params;rackDelay=cosmos::rackLatency(rack);}
    void prepare(double rate){synth.prepareDry(rate);for(auto& fx:effects)if(fx)fx->prepare(rate);align.reset();arp=cosmos::ArpEngine{};running=false;wasPlaying=false;lastChannel=-1;lastPattern=-1;preparedSynthUnused=true;}
  };
  struct MultiRenderPart{
    std::shared_ptr<MultiVoice> owner;
    cosmos::FxRack rack{};
    std::array<cosmos::FxSlotState*,8> effects{};
    int rackDelay=0;
    void resetEffects()const noexcept{for(auto* fx:effects)if(fx)fx->reset();}
  };
  using MultiBank=std::array<MultiRenderPart,8>;
  using RetiredVoices=std::array<std::shared_ptr<MultiVoice>,8>;
  cosmos::MultiRenderExchange<MultiBank> multiRender;
  struct MultiSlot{
    std::atomic<int> preset{0},channel{1},output{0};std::atomic<float> gain{1.f},pan{0.f},peak{0.f};std::atomic<bool> enabled{false},mute{false},solo{false},loaded{false};
    std::shared_ptr<MultiVoice> voice;
    std::array<std::atomic<const cosmos::SampleData*>,4> sample{};
    std::atomic<int> arpPattern{-1};std::atomic<bool> arpSync{false};std::array<std::array<std::atomic<float>,17>,32> arpEdit{};std::atomic<int> arpLengthOverride{0},arpGrooveOverride{-1};std::atomic<float> arpGrooveAmountOverride{-1.f};
  };
  std::array<MultiSlot,8> multi;std::atomic<bool> multiOn{false};std::atomic<int> multiExtraLatency{0};cosmos::FxAlignment multiMainAlign;mutable std::mutex multiMutex;std::array<juce::AudioBuffer<float>,7> multiScratch;std::array<std::array<cosmos::MultiParameterRamp,2>,8> multiGainRamp;std::array<cosmos::MultiParameterRamp,8> multiAcousticRamp;std::array<std::array<cosmos::MultiParameterRamp,4>,8> multiCutoffRamp;
#if defined(COSMOS_PRESET_QA)
  // Offline only. Never instantiated or called by the distributed plugin.
  struct MultiOfflinePool {
    std::mutex mutex;std::condition_variable wake,done;std::array<std::thread,3> workers;bool stop=false;unsigned generation=0;int remaining=0;std::atomic<int> next{1};std::array<int,8> order{};void* context=nullptr;void(*task)(void*,int)=nullptr;
    MultiOfflinePool(){try{for(auto& worker:workers)worker=std::thread([this]{unsigned seen=0;for(;;){std::unique_lock<std::mutex> lock(mutex);wake.wait(lock,[&]{return stop||generation!=seen;});if(stop)return;seen=generation;auto f=task;auto p=context;lock.unlock();for(int j;(j=next.fetch_add(1))<8;)f(p,order[j]);lock.lock();if(--remaining==0)done.notify_one();}});}catch(...){shutdown();throw;}}
    void shutdown() noexcept {{std::lock_guard<std::mutex> lock(mutex);stop=true;}wake.notify_all();for(auto& worker:workers)if(worker.joinable())worker.join();}
    ~MultiOfflinePool(){shutdown();}
    template<class F> void run(F& f,const std::array<int,8>& priorities){{std::lock_guard<std::mutex> lock(mutex);context=&f;task=[](void* p,int j){(*static_cast<F*>(p))(j);};order=priorities;next.store(1);remaining=int(workers.size());++generation;}wake.notify_all();for(int j;(j=next.fetch_add(1))<8;)f(order[j]);std::unique_lock<std::mutex> lock(mutex);done.wait(lock,[&]{return remaining==0;});}
  };
  MultiOfflinePool* multiOfflinePool=nullptr;unsigned multiOfflineDispatches=0;unsigned qaAH12CompleteBlocks=0;
  std::function<void()> multiAfterAcquireForQA;
#endif
  // Control side lock order is always multiMutex -> omnisourceRecallMutex.
  juce::String loadMultiOmnisource(int j,int k,int o,const juce::File& file,juce::int64 expected=-1){
    if(j==0)return loadOmnisource(k,o,file,expected);
    if(j<1||j>=8||k<0||k>=4||o<0||o>=5)return "Oscillateur invalide.";
    std::lock_guard<std::mutex> partLock(multiMutex);auto* v=multi[j].voice.get();
    if(!v)return juce::String::fromUTF8("Partie non chargée.");
    std::lock_guard<std::mutex> cacheLock(omnisourceRecallMutex);
    return loadAcousticLocked(v->acousticPaths[k][o],v->acousticChecksums[k][o],v->acousticSlots[k][o],file,expected);
  }
  void rememberMultiOmnisource(int j,int k,int o,const juce::String& path,juce::int64 checksum=-1){
    if(j==0){rememberOmnisource(k,o,path,checksum);return;}
    if(j<1||j>=8||k<0||k>=4||o<0||o>=5)return;
    std::lock_guard<std::mutex> lock(multiMutex);if(auto* v=multi[j].voice.get()){
      v->acousticPaths[k][o]=path;v->acousticChecksums[k][o]=checksum;
      v->acousticSlots[k][o].store(path.isEmpty()?nullptr:missingAcoustic(),std::memory_order_release);
    }
  }
  juce::String recalledMultiOmnisource(int j,int k,int o)const{
    if(j==0)return recalledOmnisource(k,o);
    if(j<1||j>=8||k<0||k>=4||o<0||o>=5)return {};
    std::lock_guard<std::mutex> lock(multiMutex);auto* v=multi[j].voice.get();return v?v->acousticPaths[k][o]:juce::String{};
  }
  juce::String multiOmnisourceName(int j,int k,int o)const{
    if(j<0||j>=8||k<0||k>=4||o<0||o>=5)return {};
    if(j==0)return omnisourceName(k,o);
    std::lock_guard<std::mutex> lock(multiMutex);auto* v=multi[j].voice.get();if(!v)return {};
    auto* bank=v->acousticSlots[k][o].load(std::memory_order_acquire);
    if(!bank)return {};
    if(bank==missingAcoustic())return juce::String::fromUTF8("OMNISOURCE — banque absente ou invalide");
    return juce::String::fromUTF8("OMNISOURCE — ")+juce::String::fromUTF8(bank->metadata.name.c_str())+" / "+juce::String(int(bank->regions.size()))+" zones"+(bank->streamService?(bank->streamService->failed()?juce::String::fromUTF8(" — erreur disque"):juce::String::fromUTF8(" — streaming SSD")):juce::String{});
  }
  cosmos::omnisource::AcousticGainMeasurement multiAcousticMeasurement(int j,int k,int o)const{
    if(j<0||j>=8||k<0||k>=4||o<0||o>=5)return {};
    std::lock_guard<std::mutex> partLock(multiMutex);
    std::lock_guard<std::mutex> cacheLock(omnisourceRecallMutex);
    const AcousticBank* bank=nullptr;
    if(j==0)bank=acousticSlots[k][o].load(std::memory_order_acquire);
    else if(auto* v=multi[j].voice.get())bank=v->acousticSlots[k][o].load(std::memory_order_acquire);
    return bank&&bank!=missingAcoustic()?cosmos::omnisource::measureAcousticGain(*bank):cosmos::omnisource::AcousticGainMeasurement{};
  }
  cosmos::omnisource::AcousticLoudnessProfile multiAcousticLoudness(int j,int k,int o)const{
    if(j<0||j>=8||k<0||k>=4||o<0||o>=5)return {};
    std::lock_guard<std::mutex> partLock(multiMutex);
    std::lock_guard<std::mutex> cacheLock(omnisourceRecallMutex);
    const AcousticBank* bank=nullptr;
    if(j==0)bank=acousticSlots[k][o].load(std::memory_order_acquire);
    else if(auto* v=multi[j].voice.get())bank=v->acousticSlots[k][o].load(std::memory_order_acquire);
    return bank&&bank!=missingAcoustic()?cosmos::omnisource::measureAcousticLoudness(*bank):cosmos::omnisource::AcousticLoudnessProfile{};
  }
  double multiRate=48000.;int multiCapacity=0;bool multiWasOn=false;int multiLastChannel=0;const bool factoryOnly;
  static BusesProperties makeBuses(bool single){auto b=BusesProperties().withOutput("Output",juce::AudioChannelSet::stereo(),true);if(!single)for(int j=1;j<8;++j)b=b.withOutput("Part "+juce::String(j+1),juce::AudioChannelSet::stereo(),false);return b;}
  static constexpr const char* multiLayerKeys[]={"enabled","gain","pan","tune","cutoff","attack","decay","sustain","release"};
  static constexpr float multiLayerMin[]={0,0,-1,-24,20,.001f,.005f,0,.005f},multiLayerMax[]={1,1,1,24,20000,8,8,1,10};
  static std::array<float,9> multiLayerValues(const cosmos::Layer& l){return {float(l.enabled),l.gain,l.pan,l.tune,l.cutoff,l.attack,l.decay,l.sustain,l.release};}
  // Editor and state access only. Rendering uses the pinned voice directly.
  float readMultiLayer(int part,int layer,int field)const{
    if(part==0)return state.getRawParameterValue(id(layer,multiLayerKeys[field]))->load();
    std::lock_guard<std::mutex> lock(multiMutex);
    auto* v=multi[part].voice.get();return v?v->layer[layer][field].load():0.f;
  }
  void writeMultiLayer(int part,int layer,int field,float value){
    if(!std::isfinite(value))return;
    value=std::clamp(value,multiLayerMin[field],multiLayerMax[field]);
    if(part==0){setArpValue(id(layer,multiLayerKeys[field]),value);return;}
    std::lock_guard<std::mutex> lock(multiMutex);
    if(auto* v=multi[part].voice.get())v->layer[layer][field].store(value);
  }
  static void applyMultiLayer(cosmos::Layer& l,const MultiVoice& slot,int k){auto& a=slot.layer[k];l.enabled=a[0].load()>.5f;l.gain=a[1].load();l.pan=a[2].load();l.tune=a[3].load();l.cutoff=a[4].load();l.filter1.cutoff=l.cutoff;l.attack=a[5].load();l.decay=a[6].load();l.sustain=a[7].load();l.release=a[8].load();}
  static constexpr const char* multiOscKeys[]={"mode","wave","level","tune","unison","detune","drift","morph","ratio","depth","drive","sync","ring","tableSource","gSize","gDensity","gPosition","gSpread","gStretch","gPitch","gBlur","gStart","gEnd","gFreeze","gReverse","gSync","gWindow","gSource","acousticTrim","acousticDynamics","acousticExpression","acousticVibrato","acousticGlide"};
  static constexpr float multiOscMin[]={0,0,0,-24,1,0,0,0,.125f,0,0,0,0,0,5,1,0,0,.125f,0,0,0,0,0,0,0,0,0,-18,-1,0,0,0};
  static constexpr float multiOscMax[]={5,3,1,24,16,100,35,1,16,1,1,1,1,2,500,80,1,1,8,1200,1,1,1,1,1,1,2,4,18,1,1,60,150};
  static bool multiOscDiscrete(int f){return f==0||f==1||f==4||(f>=11&&f<=13)||(f>=23&&f<28);}
  static std::array<float,multiOscFields> multiOscValues(const cosmos::Layer& l,int o){
    const auto& v=l.osc[o];const auto& g=v.grain;
    return {float(v.mode),float(o==0?l.wave:v.wave),v.level,v.tune,float(v.unison),v.detune,v.drift,v.morph,v.ratio,v.depth,v.drive,float(v.sync),float(v.ring),float(v.tableSource),g.size,g.density,g.position,g.spread,g.stretch,g.pitchJitter,g.blur,g.loopStart,g.loopEnd,float(g.freeze),float(g.reverse),float(g.sync),float(g.window),float(g.source),v.acousticTrim,v.acousticDynamics,v.acousticExpression,v.acousticVibrato,v.acousticGlide};
  }
  static juce::String multiOscId(int k,int o,int f){return o==0&&f==1?id(k,"wave"):oid(k,o,multiOscKeys[f]);}
  float readMultiOsc(int j,int k,int o,int f)const{
    if(j<0||j>=8||k<0||k>=4||o<0||o>=5||f<0||f>=multiOscFields)return 0;
    if(j==0){if(auto* a=state.getRawParameterValue(multiOscId(k,o,f)))return a->load();return 0;}
    std::lock_guard<std::mutex> lock(multiMutex);
    auto* v=multi[j].voice.get();return v?v->osc[k][o][f].load(std::memory_order_relaxed):0.f;
  }
  float readMultiAcousticPeak(int j,int k,int o)const {
    if(j<0||j>=8||k<0||k>=4||o<0||o>=5)return 0;
    if(j==0)return engine.acousticPeak(k,o);
    std::lock_guard<std::mutex> lock(multiMutex);auto* v=multi[j].voice.get();return v?v->synth.acousticPeak(k,o):0.f;
  }
  void writeMultiOsc(int j,int k,int o,int f,float x){
    if(j<0||j>=8||k<0||k>=4||o<0||o>=5||f<0||f>=multiOscFields||!std::isfinite(x))return;
    x=std::clamp(x,multiOscMin[f],multiOscMax[f]);if(multiOscDiscrete(f))x=std::round(x);
    if(j==0){setArpValue(multiOscId(k,o,f),x);return;}
    if(f==13&&x==2)return;
    std::lock_guard<std::mutex> lock(multiMutex);
    if(auto* v=multi[j].voice.get())v->osc[k][o][f].store(x,std::memory_order_relaxed);
  }
  static void applyMultiOsc(cosmos::Layer& l,const MultiVoice& slot,int k){
    for(int o=0;o<5;++o){const auto& a=slot.osc[k][o];auto r=[&](int f){return a[f].load(std::memory_order_relaxed);};auto& v=l.osc[o];auto& g=v.grain;
      v.mode=cosmos::OscMode(int(r(0)));v.wave=int(r(1));if(o==0)l.wave=v.wave;l.acoustic[o]=v.mode==cosmos::OscMode::sample?slot.acousticSlots[k][o].load(std::memory_order_acquire):nullptr;
      v.level=r(2);v.tune=r(3);v.unison=int(r(4));v.detune=r(5);v.drift=r(6);v.morph=r(7);v.ratio=r(8);v.depth=r(9);v.drive=r(10);v.sync=r(11)>.5f;v.ring=r(12)>.5f;v.tableSource=int(r(13));
      g.size=r(14);g.density=r(15);g.position=r(16);g.spread=r(17);g.stretch=r(18);g.pitchJitter=r(19);g.blur=r(20);g.loopStart=r(21);g.loopEnd=r(22);g.freeze=r(23)>.5f;g.reverse=r(24)>.5f;g.sync=r(25)>.5f;g.window=int(r(26));g.source=int(r(27));v.acousticTrim=r(28);v.acousticDynamics=r(29);v.acousticExpression=r(30);v.acousticVibrato=r(31);v.acousticGlide=r(32);
    }
  }
  static void saveMultiOsc(juce::ValueTree& layer,const MultiVoice& slot,int k){
    for(int o=0;o<5;++o){juce::ValueTree node("OSC");node.setProperty("index",o,nullptr);for(int f=0;f<multiOscFields;++f)node.setProperty(multiOscKeys[f],slot.osc[k][o][f].load(),nullptr);if(slot.acousticPaths[k][o].isNotEmpty()){node.setProperty("omnisourcePath",slot.acousticPaths[k][o],nullptr);if(slot.acousticChecksums[k][o]>=0){node.setProperty("omnisourceCRC",slot.acousticChecksums[k][o],nullptr);auto relative=libraryRelative(slot.acousticPaths[k][o]);if(relative.isNotEmpty())node.setProperty("libraryRelative",relative,nullptr);}}layer.addChild(node,-1,nullptr);}
  }
  void restoreMultiOsc(int j,int k,const juce::ValueTree& layer){
    for(int n=0;n<layer.getNumChildren();++n){auto node=layer.getChild(n);if(!node.hasType("OSC"))continue;int o=int(node.getProperty("index",-1));if(o<0||o>=5)continue;for(int f=0;f<multiOscFields;++f)if(node.hasProperty(multiOscKeys[f]))writeMultiOsc(j,k,o,f,float(node.getProperty(multiOscKeys[f])));
      auto path=node.getProperty("omnisourcePath").toString();
      if(path.isNotEmpty()&&path.length()<=4096&&path.endsWithIgnoreCase(".omnisource")){
        auto crc=juce::int64(node.getProperty("omnisourceCRC",juce::int64(-1)));if(crc<0||crc>juce::int64(UINT32_MAX))crc=-1;
        rememberMultiOmnisource(j,k,o,path,crc);if(juce::File::isAbsolutePath(path)){auto original=juce::File(path);if(original.existsAsFile())loadMultiOmnisource(j,k,o,original,crc);else if(crc>=0){auto moved=libraryResolve(node.getProperty("libraryRelative").toString(),crc);if(moved!=juce::File{})loadMultiOmnisource(j,k,o,moved,crc);}}
      }
    }
  }
  static constexpr int multiArpFields=17;
  static constexpr const char* multiArpKeys[]={"on","velocity","gate","pitch","probability","ratchet","voices","pitch2","pitch3","pitch4","independent","velocity2","velocity3","velocity4","gate2","gate3","gate4"};
  static constexpr float multiArpMin[]={0,.01f,.05f,-24,0,1,1,-24,-24,-24,0,.01f,.01f,.01f,.01f,.01f,.01f},multiArpMax[]={1,1,1,24,1,4,4,24,24,24,1,1,1,1,1,1,1};
  static bool multiArpDiscrete(int f){return f==0||f==3||(f>=5&&f<=10);}
  static std::array<float,multiArpFields> multiArpValues(const cosmos::ArpStep& x){return {float(x.on),x.velocity,x.gate,float(x.pitch),x.probability,float(x.ratchet),float(x.voices),float(x.extra[0]),float(x.extra[1]),float(x.extra[2]),float(x.independent),x.extraVelocity[0],x.extraVelocity[1],x.extraVelocity[2],x.extraGate[0],x.extraGate[1],x.extraGate[2]};}
  static void clearMultiArpEdits(MultiSlot& slot){for(auto& step:slot.arpEdit)for(auto& f:step)f.store(0);slot.arpLengthOverride.store(0);slot.arpGrooveOverride.store(-1);slot.arpGrooveAmountOverride.store(-1.f);}
  void selectMultiArpPattern(int j,int pattern){if(j<1||j>=8||!multi[j].loaded.load())return;auto& slot=multi[j];clearMultiArpEdits(slot);slot.arpPattern.store(std::clamp(pattern,-1,99));}
  static cosmos::ArpConfig multiArpConfig(const MultiSlot& slot,int pattern,bool sync){
    auto q=pattern>=0?cosmos::arpFactory(pattern):cosmos::ArpConfig{};q.enabled=pattern>=0;q.hostSync=sync;
    if(!q.enabled)return q;
    if(int length=slot.arpLengthOverride.load();length>0)q.length=std::clamp(length,1,32);if(int groove=slot.arpGrooveOverride.load();groove>=0)q.groove=std::clamp(groove,0,3);if(float amount=slot.arpGrooveAmountOverride.load();amount>=0)q.grooveAmount=std::clamp(amount,0.f,1.f);
    for(int n=0;n<32;++n){auto& x=q.steps[n];auto a=multiArpValues(x);for(int f=0;f<multiArpFields;++f){float v=slot.arpEdit[n][f].load(std::memory_order_relaxed);if(v!=0)a[f]=v-32.f;}x.on=a[0]>.5f;x.velocity=a[1];x.gate=a[2];x.pitch=int(a[3]);x.probability=a[4];x.ratchet=int(a[5]);x.voices=int(a[6]);x.independent=a[10]>.5f;for(int k=0;k<3;++k){x.extra[k]=int(a[7+k]);x.extraVelocity[k]=a[11+k];x.extraGate[k]=a[14+k];}}
    return q;
  }
  float readMultiArpStep(int j,int n,int f)const{
    if(j<0||j>=8||n<0||n>=32||f<0||f>=multiArpFields)return 0;
    if(j==0){if(auto* p=state.getRawParameterValue(arpId(n,multiArpKeys[f])))return p->load();return 0;}
    const auto& slot=multi[j];float v=slot.arpEdit[n][f].load();if(v!=0)return v-32.f;return multiArpValues(cosmos::arpFactory(std::max(0,slot.arpPattern.load())).steps[n])[f];
  }
  void writeMultiArpStep(int j,int n,int f,float v){
    if(j<0||j>=8||n<0||n>=32||f<0||f>=multiArpFields||!std::isfinite(v))return;
    v=std::clamp(v,multiArpMin[f],multiArpMax[f]);if(multiArpDiscrete(f))v=std::round(v);
    if(j==0){setArpValue(arpId(n,multiArpKeys[f]),v);return;}if(multi[j].loaded.load())multi[j].arpEdit[n][f].store(v+32.f);
  }
  int readMultiArpLength(int j)const{if(j==0)return int(state.getRawParameterValue("arpLength")->load());auto& slot=multi[j];int n=slot.arpLengthOverride.load();return n>0?n:cosmos::arpFactory(std::max(0,slot.arpPattern.load())).length;}
  void writeMultiArpLength(int j,int n){n=std::clamp(n,1,32);if(j==0)setArpValue("arpLength",float(n));else if(multi[j].loaded.load())multi[j].arpLengthOverride.store(n);}
  float readMultiGroove(int j,bool amount)const{if(j==0)return state.getRawParameterValue(amount?"arpGrooveAmount":"arpGroove")->load();auto& slot=multi[j];auto q=cosmos::arpFactory(std::max(0,slot.arpPattern.load()));float v=amount?slot.arpGrooveAmountOverride.load():float(slot.arpGrooveOverride.load());return v>=0?v:(amount?q.grooveAmount:float(q.groove));}
  void writeMultiGroove(int j,bool amount,float value){if(j<0||j>=8||!std::isfinite(value))return;value=amount?std::clamp(value,0.f,1.f):std::round(std::clamp(value,0.f,3.f));if(j==0){setArpValue(amount?"arpGrooveAmount":"arpGroove",value);return;}if(!multi[j].loaded.load())return;if(amount)multi[j].arpGrooveAmountOverride.store(value);else multi[j].arpGrooveOverride.store(int(value));}
  static void saveMultiArp(juce::ValueTree& v,const MultiSlot& slot){juce::ValueTree a("ARP_EDIT");a.setProperty("length",slot.arpLengthOverride.load(),nullptr);a.setProperty("groove",slot.arpGrooveOverride.load(),nullptr);a.setProperty("grooveAmount",slot.arpGrooveAmountOverride.load(),nullptr);for(int n=0;n<32;++n){juce::ValueTree step("STEP");step.setProperty("index",n,nullptr);bool changed=false;for(int f=0;f<multiArpFields;++f){float x=slot.arpEdit[n][f].load();if(x!=0){step.setProperty(multiArpKeys[f],x-32.f,nullptr);changed=true;}}if(changed)a.addChild(step,-1,nullptr);}v.addChild(a,-1,nullptr);}
  void restoreMultiArp(int j,const juce::ValueTree& v){clearMultiArpEdits(multi[j]);auto a=v.getChildWithName("ARP_EDIT");if(!a.isValid())return;int n=int(a.getProperty("length",0));if(n>0)writeMultiArpLength(j,n);float groove=float(a.getProperty("groove",-1)),amount=float(a.getProperty("grooveAmount",-1));if(groove>=0)writeMultiGroove(j,false,groove);if(amount>=0)writeMultiGroove(j,true,amount);for(int i=0;i<a.getNumChildren();++i){auto step=a.getChild(i);if(!step.hasType("STEP"))continue;int index=int(step.getProperty("index",-1));for(int f=0;f<multiArpFields;++f)if(step.hasProperty(multiArpKeys[f]))writeMultiArpStep(j,index,f,float(step.getProperty(multiArpKeys[f])));}}
  bool writeMultiFile(const juce::File& f){juce::MemoryBlock data;getStateInformation(data);return f.replaceWithData(data.getData(),data.getSize());}
  bool readMultiFile(const juce::File& f){if(f.getSize()<=0||f.getSize()>32*1024*1024)return false;juce::MemoryBlock data;if(!f.loadFileAsData(data))return false;auto xml=getXmlFromBinary(data.getData(),int(data.getSize()));if(!xml)return false;auto t=juce::ValueTree::fromXml(*xml);if(!t.hasType(state.state.getType())||!t.getChildWithName("COSMOS_MULTI").isValid()||int(t.getProperty("schema",0))>37)return false;setStateInformation(data.getData(),int(data.getSize()));return true;}
  void updateMultiLatencyLocked(){int n=0;for(int j=1;j<8;++j)if(multi[j].voice&&multi[j].enabled.load())n=std::max(n,multi[j].voice->rackDelay);multiExtraLatency.store(n,std::memory_order_relaxed);}
  static void retireMultiBank(MultiBank& bank,RetiredVoices& retired){
    for(int j=1;j<8;++j)if(bank[j].owner){
      retired[j]=std::move(bank[j].owner);
      bank[j].effects={};
      bank[j].rackDelay=0;
    }
  }
  // Message thread. No new edit is needed to retire a bank after the last
  // block using it. Destructors run only after releasing the control lock.
  void collectReturnedMulti(){
    if(factoryOnly)return;
    RetiredVoices retired;
    std::lock_guard<std::mutex> lock(multiMutex);
    if(auto* returned=multiRender.returnedBank())retireMultiBank(*returned,retired);
    if(multiOn.load())updateMultiLatencyLocked();
  }
  // The caller holds multiMutex, and keeps retired alive until after unlocking.
  void publishMultiLocked(RetiredVoices& retired){
    auto& next=multiRender.staging();
    for(int j=1;j<8;++j){
      auto& view=next[j];
      view.owner=multi[j].voice;
      auto* v=view.owner.get();
      if(!v){view.effects={};view.rackDelay=0;continue;}
      view.rack=v->rack;
      view.rackDelay=v->rackDelay;
      for(int k=0;k<8;++k)view.effects[k]=v->effects[k].get();
    }
    retireMultiBank(multiRender.publish(),retired);
    updateMultiLatencyLocked();
  }
  // Only from prepareToPlay/releaseResources with no audio work in flight.
  // Leave the latest parts pending, so replacing them before the next block
  // does not retain an entire previous setup in the stopped reader.
  void refreshStoppedMultiLocked(RetiredVoices& pinned,RetiredVoices& mailbox){
    retireMultiBank(multiRender.stoppedReader(),pinned);
    publishMultiLocked(mailbox);
  }
  cosmos::FxParams readMultiFx(int part,int slot){std::lock_guard<std::mutex> lock(multiMutex);if(part<1||part>=8||slot<0||slot>=8||!multi[part].voice)return {};return multi[part].voice->rack.slots[slot];}
  bool writeMultiFx(int part,int slot,cosmos::FxParams q){
    if(part<1||part>=8||slot<0||slot>=8||!multi[part].loaded.load())return false;
    q.type=std::clamp(q.type,0,cosmos::fxTypes-1);q.enabled=q.type>0&&q.enabled;auto safe=[](float v,float lo,float hi,float fallback){return std::isfinite(v)?std::clamp(v,lo,hi):fallback;};q.mix=safe(q.mix,0,1,1);q.a=safe(q.a,0,1,.5f);q.b=safe(q.b,0,1,.5f);q.input=safe(q.input,0,2,1);q.output=safe(q.output,0,2,1);q.quality=std::clamp(q.quality,0,4);q.fftQuality=std::clamp(q.fftQuality,0,3);
    RetiredVoices retired;
    std::shared_ptr<MultiVoice> owner;
    double rate;
    {
      std::lock_guard<std::mutex> lock(multiMutex);
      owner=multi[part].voice;if(!owner)return false;
      if(!q.enabled||owner->effects[slot]){
        owner->setRackSlot(slot,q);publishMultiLocked(retired);return true;
      }
      rate=multiRate;
    }
    auto prepared=std::make_unique<cosmos::FxSlotState>();prepared->prepare(rate);
    {
      std::lock_guard<std::mutex> lock(multiMutex);
      if(multi[part].voice!=owner||rate!=multiRate)return false;
      if(!owner->effects[slot])owner->effects[slot]=std::move(prepared);
      owner->setRackSlot(slot,q);publishMultiLocked(retired);
    }
    return true;
  }
  static void saveMultiFx(juce::ValueTree& part,const cosmos::FxRack& rack){for(int j=0;j<8;++j){const auto& f=rack.slots[j];juce::ValueTree v("FX");v.setProperty("slot",j,nullptr);v.setProperty("type",f.type,nullptr);v.setProperty("enabled",f.enabled,nullptr);v.setProperty("mix",f.mix,nullptr);v.setProperty("a",f.a,nullptr);v.setProperty("b",f.b,nullptr);v.setProperty("input",f.input,nullptr);v.setProperty("output",f.output,nullptr);v.setProperty("quality",f.quality,nullptr);v.setProperty("fft",f.fftQuality,nullptr);part.addChild(v,-1,nullptr);}}
  void restoreMultiFx(int part,const juce::ValueTree& tree){for(int j=0;j<tree.getNumChildren();++j){auto v=tree.getChild(j);if(!v.hasType("FX"))continue;cosmos::FxParams f;f.type=int(v.getProperty("type",0));f.enabled=bool(v.getProperty("enabled",false));f.mix=float(v.getProperty("mix",1));f.a=float(v.getProperty("a",.5f));f.b=float(v.getProperty("b",.5f));f.input=float(v.getProperty("input",1));f.output=float(v.getProperty("output",1));f.quality=int(v.getProperty("quality",0));f.fftQuality=int(v.getProperty("fft",0));writeMultiFx(part,int(v.getProperty("slot",-1)),f);}}
  bool loadMultiPreset(int part,int preset){
    if(factoryOnly||part<1||part>7||preset<0||preset>=370)return false;
    auto source=std::make_unique<Processor>(true);source->loadFactoryProgram(preset,true);auto q=source->patch();
    // Secondary parts start with an independent, empty FX rack; saved user FX are restored separately.
    q.fx={};
    auto voice=std::make_shared<MultiVoice>(q);
    RetiredVoices retired;
    for(;;){
      double rate;
      {std::lock_guard<std::mutex> lock(multiMutex);rate=multiRate;}
      voice->prepare(rate);
      std::lock_guard<std::mutex> lock(multiMutex);
      if(rate!=multiRate)continue;
      auto& slot=multi[part];
      slot.voice=std::move(voice);
      slot.preset.store(preset);slot.loaded.store(true);slot.enabled.store(true);
      publishMultiLocked(retired);
      return true;
    }
  }
  struct MultiFactorySetup{int count=2;std::array<int,8> preset{},channel{},output{};std::array<float,8> gain{},pan{};};
  static juce::String multiFactoryName(int index){
    static constexpr const char* family[]={"Analog Stack","Ambient Layers","Bass and Keys","Cinematic Ensemble","Rhythmic Split","Lead and Pad","Granular Motion","Bell Textures","Hybrid Ensemble","Eight Part Studio"};
    return juce::String(family[std::clamp(index,0,99)/10])+" / "+adjectives[std::clamp(index,0,99)%10];
  }
  static MultiFactorySetup multiFactory(int index){
    index=std::clamp(index,0,99);int family=index/10,variant=index%10;
    static constexpr int counts[]={2,3,2,4,4,2,3,3,4,8};
    static constexpr int cats[10][8]={{0,0,1,3,4,5,6,9},{1,7,9,5,8,3,4,0},{2,3,0,1,4,5,6,7},{5,1,7,8,9,3,0,4},{4,2,3,6,8,1,7,0},{6,1,0,3,4,5,8,9},{7,1,5,8,0,2,3,9},{8,7,9,1,0,3,4,5},{0,3,5,7,1,2,4,8},{2,3,1,4,5,6,7,8}};
    MultiFactorySetup q;q.count=counts[family];for(int j=0;j<8;++j){int bank=(family==6||(family==8&&j%2))?100:0;q.preset[j]=bank+10*cats[family][j]+(variant+3*j)%10;q.channel[j]=family==4||family==9?j+1:1;q.output[j]=family==9?j:0;q.gain[j]=.8f/float(q.count);q.pan[j]=j==0?0.f:((j%2)?-.18f:.18f)*float(1+(j-1)/2);}
    return q;
  }
  bool loadMultiFactory(int index){
    if(factoryOnly||index<0||index>=100)return false;const auto q=multiFactory(index);
    // Construct all secondary voices before publishing. No allocation or file I/O in processBlock.
    std::array<std::shared_ptr<MultiVoice>,8> prepared;RetiredVoices retired;
    auto source=std::make_unique<Processor>(true);
    for(int j=1;j<q.count;++j){source->loadFactoryProgram(q.preset[j],true);auto p=source->patch();p.fx={};prepared[j]=std::make_shared<MultiVoice>(p);}
    source.reset();
    for(;;){double rate;{std::lock_guard<std::mutex> lock(multiMutex);rate=multiRate;}
      for(int j=1;j<q.count;++j)prepared[j]->prepare(rate);
      std::unique_lock<std::mutex> lock(multiMutex);if(rate!=multiRate)continue;
      // Disable MULTI while the primary program changes; this is a preset load, not a seamless transition.
      multiOn.store(false);lock.unlock();loadFactoryProgram(q.preset[0],true);lock.lock();
      if(rate!=multiRate){lock.unlock();continue;}
      for(int j=0;j<8;++j){auto& slot=multi[j];if(j){slot.voice=std::move(prepared[j]);clearMultiArpEdits(slot);}
        slot.preset.store(q.preset[j]);slot.loaded.store(j<q.count);slot.enabled.store(j<q.count);slot.channel.store(q.channel[j]);slot.output.store(q.output[j]);slot.gain.store(q.gain[j]);slot.pan.store(q.pan[j]);slot.mute.store(false);slot.solo.store(false);slot.peak.store(0);slot.arpPattern.store(-1);slot.arpSync.store(false);}
      publishMultiLocked(retired);multiOn.store(true);break;
    }return true;
  }
  bool qualifyMultiFactory(){
    bool ok=true;std::set<juce::String> names;std::set<std::array<int,8>> combinations;
    for(int i=0;i<100;++i){auto q=multiFactory(i);ok&=names.insert(multiFactoryName(i)).second&&combinations.insert(q.preset).second&&q.count>=2&&q.count<=8;for(int j=0;j<q.count;++j)ok&=q.preset[j]>=0&&q.preset[j]<370&&q.channel[j]>=1&&q.channel[j]<=16&&q.output[j]>=0&&q.output[j]<8&&q.gain[j]>0&&std::abs(q.pan[j])<=1;}
    juce::MemoryBlock before;getStateInformation(before);const auto layout=getBusesLayout();prepareToPlay(48000,128);
    for(int index:{0,99}){ok&=loadMultiFactory(index);auto q=multiFactory(index);ok&=multiOn.load()&&getCurrentProgram()==q.preset[0];for(int j=0;j<8;++j){auto& x=multi[j];ok&=x.loaded.load()==(j<q.count)&&x.enabled.load()==(j<q.count)&&x.channel.load()==q.channel[j]&&x.output.load()==q.output[j]&&std::abs(x.gain.load()-q.gain[j])<.0001f;if(j<q.count&&j>0)ok&=x.preset.load()==q.preset[j]&&bool(x.voice);}}
    juce::MemoryBlock saved;getStateInformation(saved);multiOn.store(false);setStateInformation(saved.getData(),int(saved.getSize()));ok&=multiOn.load()&&multi[7].loaded.load()&&multi[7].channel.load()==8&&multi[7].output.load()==7;
    setStateInformation(before.getData(),int(before.getSize()));ok&=setBusesLayout(layout);timerCallback();juce::Logger::writeToLog(ok?"MULTI factory 100 unique configurations / 2 and 8 part load and state: passed":"MULTI factory qualification FAILED");return ok;
  }
  bool multiAudible(int j)const{if(!multi[j].enabled.load()||multi[j].mute.load())return false;bool solo=false;for(const auto& slot:multi)solo|=slot.enabled.load()&&slot.solo.load();return !solo||multi[j].solo.load();}
  void prepareMulti(double rate,int block){
    if(factoryOnly)return;
    RetiredVoices pinned,mailbox;
    std::lock_guard<std::mutex> lock(multiMutex);
    multiRate=rate;
    for(auto& part:multiGainRamp)for(auto& r:part)r.reset();for(auto& r:multiAcousticRamp)r.reset();
    for(auto& part:multiCutoffRamp)for(auto& r:part)r.reset();
    multiCapacity=std::max(8192,block);
    for(int j=1;j<8;++j)multiScratch[j-1].setSize(2,multiCapacity);
    multiMainAlign.prepare(65536);
    for(int j=1;j<8;++j)if(multi[j].voice)multi[j].voice->prepare(rate);
    refreshStoppedMultiLocked(pinned,mailbox);
    multiWasOn=false;multiLastChannel=0;
  }
  void releaseMulti(){
    if(factoryOnly)return;
    RetiredVoices pinned,mailbox;
    std::lock_guard<std::mutex> lock(multiMutex);
    for(int j=1;j<8;++j)if(auto* v=multi[j].voice.get()){
      v->synth.reset();v->running=false;v->arp=cosmos::ArpEngine{};
    }
    refreshStoppedMultiLocked(pinned,mailbox);
  }
  static bool hasActiveAcoustic(const cosmos::Patch& patch){
    for(const auto& layer:patch.layer)for(int o=0;o<5;++o)
      if(layer.enabled&&layer.gain>0&&layer.osc[o].mode==cosmos::OscMode::sample&&layer.osc[o].level>0&&layer.acoustic[o]&&layer.acoustic[o]!=missingAcoustic())return true;
    return false;
  }
  static float acousticStage(float x,float gain){if(gain==1.f)return x;x*=gain;const float a=std::abs(x);return a<=.75f?x:std::copysign(.75f+.25f*std::tanh((a-.75f)*4.f),x);}
  void mixMulti(juce::AudioBuffer<float>& b,const juce::MidiBuffer& midi,double bpm,double ppq,bool valid,int latency,bool on,bool hostPlaying,bool mainAcoustic){
    if(factoryOnly)return;
    int n=b.getNumSamples();auto* l=b.getWritePointer(0);auto* r=b.getWritePointer(1);
    auto gains=[&](int j){float gain=multi[j].gain.load(),pan=multi[j].pan.load();return std::array<float,2>{gain*std::min(1.f,1.f-pan),gain*std::min(1.f,1.f+pan)};};
    const auto& bank=multiRender.beginBlock();
#if defined(COSMOS_PRESET_QA)
    if(multiAfterAcquireForQA)multiAfterAcquireForQA();
#endif
    int totalLatency=on?latency:0;
    if(on)for(int j=1;j<8;++j)if(multi[j].enabled.load())
      totalLatency=std::max(totalLatency,bank[j].rackDelay);
    const int rampSamples=std::max(1,int(multiRate*.005));
    const float acousticGain=juce::Decibels::decibelsToGain(acousticOutputGain->load());
    if(!on){multiAcousticRamp[0].reset();multiMainAlign.reset();for(auto& r:multiGainRamp[0])r.reset();}
    if(on){auto& trim=multiAcousticRamp[0];trim.set(mainAcoustic?acousticGain:1.f,rampSamples);auto g=gains(0);if(!multiAudible(0))g={0,0};auto& ramp=multiGainRamp[0];ramp[0].set(g[0],rampSamples);ramp[1].set(g[1],rampSamples);float peak=0;for(int i=0;i<n;++i){multiMainAlign.tick(l[i],r[i],totalLatency-latency);const float boost=trim.tick();l[i]=acousticStage(l[i],boost)*ramp[0].tick();r[i]=acousticStage(r[i],boost)*ramp[1].tick();peak=std::max(peak,std::max(std::abs(l[i]),std::abs(r[i])));}multi[0].peak.store(peak);}
    std::array<bool,8> rendered{};
    auto renderPart=[&](int j){auto& slot=multi[j];const auto& view=bank[j];auto* v=view.owner.get();if(!v)return;v->synth.clearAcousticPeaks();
      int channel=slot.channel.load()-1;bool run=on&&slot.enabled.load()&&n<=multiCapacity;
      if(!run){if(v->running){v->synth.reset();view.resetEffects();v->align.reset();v->arp=cosmos::ArpEngine{};v->running=false;multiAcousticRamp[j].reset();for(auto& r:multiGainRamp[j])r.reset();for(auto& r:multiCutoffRamp[j])r.reset();}slot.peak.store(0);return;}
      if(!v->running||v->lastChannel!=channel){if(!v->preparedSynthUnused)v->synth.reset();view.resetEffects();v->align.reset();v->arp=cosmos::ArpEngine{};v->lastPattern=-1;v->wasPlaying=false;v->running=true;v->lastChannel=channel;multiAcousticRamp[j].reset();for(auto& r:multiGainRamp[j])r.reset();for(auto& r:multiCutoffRamp[j])r.reset();}
      v->preparedSynthUnused=false;
      auto& scratch=multiScratch[j-1];scratch.clear(0,n);auto* a=scratch.getWritePointer(0);auto* z=scratch.getWritePointer(1);
      auto q=v->patch;q.fx[4]=view.rack;for(int k=0;k<4;++k){applyMultiLayer(q.layer[k],*v,k);applyMultiOsc(q.layer[k],*v,k);q.layer[k].sample=slot.sample[k].load(std::memory_order_acquire);auto& ramp=multiCutoffRamp[j][k];ramp.set(std::log2(std::clamp(q.layer[k].cutoff,20.f,20000.f)),std::max(1,int(multiRate*.02)));}q.bpm=bpm;q.ppq=ppq;q.transportValid=valid;v->synth.bindPerformancePatch(q);int pos=0;
      int pattern=slot.arpPattern.load();bool sync=slot.arpSync.load();auto emit=[&](bool on,int ch,int note,float velocity){if(on)v->synth.noteOn(ch,note,velocity,false,false);else v->synth.noteOff(ch,note);};
      if(pattern!=v->lastPattern){v->arp.clear(emit);for(int ch=0;ch<16;++ch){v->synth.sustain(ch,false);v->synth.allOff(ch,false);}v->lastPattern=pattern;}
      auto config=multiArpConfig(slot,pattern,sync);v->arp.configure(config,emit);if(sync&&v->wasPlaying&&!hostPlaying)v->arp.clear(emit);v->wasPlaying=hostPlaying;
      auto render=[&](int at){at=std::clamp(at,pos,n);int start=pos;auto chunk=[&](int offset,int frames){bool moving=false;for(auto& r:multiCutoffRamp[j])moving|=r.remaining>0;for(int done=0;done<frames;){int count=moving?std::min(32,frames-done):frames-done;if(moving)for(int k=0;k<4;++k)q.layer[k].cutoff=std::exp2(multiCutoffRamp[j][k].advance(count));v->synth.renderSynth(a+start+offset+done,z+start+offset+done,count,q);if(valid)q.ppq+=count*bpm/(60*std::max(8000.,multiRate));done+=count;}};if(config.enabled)v->arp.advanceHost(at-pos,std::max(8000.,multiRate),bpm,q.ppq,valid,emit,chunk);else chunk(0,at-pos);pos=at;};
      for(const auto event:midi){auto m=event.getMessage();int ch=m.getChannel()-1;if(channel>=0&&channel!=ch)continue;if(ch<0||ch>=16)continue;render(event.samplePosition);
       if(m.isNoteOn()){if(config.enabled){if(!v->synth.consumeKeyswitch(ch,m.getNoteNumber()))v->arp.noteOn(ch,m.getNoteNumber(),m.getFloatVelocity());}else v->synth.noteOn(ch,m.getNoteNumber(),m.getFloatVelocity());}else if(m.isNoteOff()){if(config.enabled)v->arp.noteOff(ch,m.getNoteNumber(),emit);else v->synth.noteOff(ch,m.getNoteNumber());}else if(m.isPitchWheel())v->synth.pitch(ch,m.getPitchWheelValue());else if(m.isAllSoundOff()){v->arp.clear(emit);v->synth.allOff(ch,true);}else if(m.isAllNotesOff()){v->arp.clear(emit);v->synth.allOff(ch,false);}else if(m.isController()){v->synth.controller(ch,m.getControllerNumber(),m.getControllerValue());if(m.getControllerNumber()==64){if(config.enabled)v->arp.sustain(ch,m.getControllerValue()>=64,emit);else v->synth.sustain(ch,m.getControllerValue()>=64);}}else if(m.isChannelPressure())v->synth.pressure(ch,m.getChannelPressureValue());else if(m.isAftertouch())v->synth.polyAftertouch(ch,m.getNoteNumber(),m.getAfterTouchValue());
      }render(n);
      auto& trim=multiAcousticRamp[j];trim.set(hasActiveAcoustic(q)?acousticGain:1.f,rampSamples);auto g=gains(j);if(!multiAudible(j))g={0,0};auto& ramp=multiGainRamp[j];ramp[0].set(g[0],rampSamples);ramp[1].set(g[1],rampSamples);float peak=0;
      const int ownLatency=view.rackDelay;for(auto& fx:q.fx[4].slots)fx.bpm=bpm;
      if(std::none_of(view.effects.begin(),view.effects.end(),[](const auto& fx){return bool(fx);})){
        for(int i=0;i<n;++i){float x=a[i],y=z[i];x=std::tanh(x);y=std::tanh(y);v->align.tick(x,y,totalLatency-ownLatency);const float boost=trim.tick();x=acousticStage(x,boost)*ramp[0].tick();y=acousticStage(y,boost)*ramp[1].tick();a[i]=x;z[i]=y;peak=std::max(peak,std::max(std::abs(x),std::abs(y)));}
      }else{
        for(int i=0;i<n;++i){float x=a[i],y=z[i];for(int k=0;k<8;++k)if(view.effects[k])view.effects[k]->tick(x,y,q.fx[4].slots[k],multiRate,q.macros);x=std::tanh(x);y=std::tanh(y);v->align.tick(x,y,totalLatency-ownLatency);const float boost=trim.tick();x=acousticStage(x,boost)*ramp[0].tick();y=acousticStage(y,boost)*ramp[1].tick();a[i]=x;z[i]=y;peak=std::max(peak,std::max(std::abs(x),std::abs(y)));}
      }
      slot.peak.store(peak,std::memory_order_relaxed);rendered[j]=true;
    };
#if defined(COSMOS_PRESET_QA)
    int activeSecondary=0;for(int j=1;j<8;++j)activeSecondary+=on&&bank[j].owner&&multi[j].enabled.load()&&n<=multiCapacity;
    if(multiOfflinePool&&n>=512&&activeSecondary>=7){++multiOfflineDispatches;std::array<int,8> order{0,1,2,3,4,5,6,7};std::array<float,8> cost{};for(int j=1;j<8;++j)cost[j]=multi[j].peak.load(std::memory_order_relaxed);for(int i=2;i<8;++i){int part=order[i],k=i;while(k>1&&cost[part]>cost[order[k-1]]){order[k]=order[k-1];--k;}order[k]=part;}multiOfflinePool->run(renderPart,order);}else
#endif
    for(int j=1;j<8;++j)renderPart(j);
    // Stable summation order; no worker touches the host output buffer.
    for(int j=1;j<8;++j)if(rendered[j]){int bus=multi[j].output.load(),dest=0;if(bus>0&&bus<getBusCount(false)&&getBus(false,bus)->isEnabled()){int idx=getChannelIndexInProcessBlockBuffer(false,bus,0);if(idx>=0&&idx+1<b.getNumChannels())dest=idx;}b.addFrom(dest,0,multiScratch[j-1],0,0,n);b.addFrom(dest+1,0,multiScratch[j-1],1,0,n);}
#if defined(COSMOS_PRESET_QA)
    // AH12 enables all eight parts. Any absent secondary render counts, regardless of cause.
    if(on&&std::all_of(rendered.begin()+1,rendered.end(),[](bool done){return done;}))
      ++qaAH12CompleteBlocks;
#endif
    finishSampleAudit(bank);
  }
  void saveMulti(juce::ValueTree& t){if(factoryOnly)return;auto old=t.getChildWithName("COSMOS_MULTI");if(old.isValid())t.removeChild(old,nullptr);juce::ValueTree m("COSMOS_MULTI");m.setProperty("enabled",multiOn.load(),nullptr);for(int j=0;j<8;++j){auto& x=multi[j];juce::ValueTree v("PART");v.setProperty("index",j,nullptr);v.setProperty("preset",j?x.preset.load():getCurrentProgram(),nullptr);v.setProperty("loaded",j?bool(x.voice):true,nullptr);v.setProperty("enabled",x.enabled.load(),nullptr);v.setProperty("channel",x.channel.load(),nullptr);v.setProperty("output",x.output.load(),nullptr);v.setProperty("gain",x.gain.load(),nullptr);v.setProperty("pan",x.pan.load(),nullptr);v.setProperty("mute",x.mute.load(),nullptr);v.setProperty("solo",x.solo.load(),nullptr);if(j&&x.voice){v.setProperty("arpPattern",x.arpPattern.load(),nullptr);v.setProperty("arpSync",x.arpSync.load(),nullptr);for(int k=0;k<4;++k){juce::ValueTree layer("LAYER");for(int f=0;f<9;++f)layer.setProperty(multiLayerKeys[f],x.voice->layer[k][f].load(),nullptr);saveMultiOsc(layer,*x.voice,k);{std::lock_guard<std::mutex> sampleLock(sampleMutex);layer.setProperty("samplePath",multiSamplePaths[j][k],nullptr);}v.addChild(layer,-1,nullptr);}saveMultiFx(v,x.voice->rack);saveMultiArp(v,x);}m.addChild(v,-1,nullptr);}t.addChild(m,-1,nullptr);}
  void restoreMulti(const juce::ValueTree& t){if(factoryOnly)return;multiOn.store(false);auto m=t.getChildWithName("COSMOS_MULTI");if(!m.isValid())m=juce::ValueTree("COSMOS_MULTI");for(int j=0;j<8;++j){auto& x=multi[j];auto v=m.getChild(j);if(!v.isValid())v=juce::ValueTree("PART");bool loaded=j>0&&bool(v.getProperty("loaded",false));int preset=std::clamp(int(v.getProperty("preset",0)),0,369);if(loaded)loadMultiPreset(j,preset);else if(j){RetiredVoices retired;{std::lock_guard<std::mutex> lock(multiMutex);x.voice.reset();publishMultiLocked(retired);}}x.preset.store(preset);x.loaded.store(j==0||loaded);x.enabled.store(bool(v.getProperty("enabled",j==0))&&(j==0||loaded));x.channel.store(std::clamp(int(v.getProperty("channel",j+1)),0,16));x.output.store(j?std::clamp(int(v.getProperty("output",0)),0,7):0);x.gain.store(std::clamp(float(v.getProperty("gain",1.f)),0.f,1.5f));x.pan.store(std::clamp(float(v.getProperty("pan",0.f)),-1.f,1.f));x.mute.store(bool(v.getProperty("mute",false)));x.solo.store(bool(v.getProperty("solo",false)));x.arpPattern.store(j&&loaded?std::clamp(int(v.getProperty("arpPattern",-1)),-1,99):-1);x.arpSync.store(j&&loaded&&bool(v.getProperty("arpSync",false)));if(j&&loaded)for(int k=0;k<4;++k){auto layer=v.getChild(k);if(layer.hasType("LAYER")){for(int f=0;f<9;++f)writeMultiLayer(j,k,f,float(layer.getProperty(multiLayerKeys[f],readMultiLayer(j,k,f))));restoreMultiOsc(j,k,layer);auto path=layer.getProperty("samplePath",juce::String()).toString();clearMultiSample(j,k,path);if(path.isNotEmpty())loadMultiSample(j,k,juce::File(path));}}if(j){if(loaded){restoreMultiFx(j,v);restoreMultiArp(j,v);}else {clearMultiArpEdits(x);for(int k=0;k<4;++k)clearMultiSample(j,k);}}} {std::lock_guard<std::mutex> lock(multiMutex);updateMultiLatencyLocked();}multiOn.store(bool(m.getProperty("enabled",false)));}
  cosmos::ArpEngine arp;std::atomic<int> arpPlayStep{-1};std::array<std::atomic<float>*,12> arpGlobals{};std::array<std::array<std::atomic<float>*,17>,32> arpSteps{};cosmos::ArpEngine arpPreview;std::atomic<int> arpPreviewRequest{-2};std::atomic<bool> arpPreviewActive{false};int arpPreviewSamples=0;bool arpWasPlaying=false;cosmos::ArpCapture arpCapture;std::atomic<int> arpCaptureRequest{0},arpCaptureStatus{0},arpCaptureCount{0};std::atomic<bool> arpCaptureFull{false};
  static constexpr const char* arpGlobalKeys[]={"arpEnabled","arpLatch","arpMode","arpDivision","arpLength","arpOctaves","arpSwing","arpHuman","arpGate","arpHostSync","arpGroove","arpGrooveAmount"};
  static constexpr const char* arpStepKeys[]={"on","velocity","gate","pitch","voices","pitch2","pitch3","pitch4","probability","ratchet","independent","velocity2","velocity3","velocity4","gate2","gate3","gate4"};
  cosmos::ArpConfig arpConfig()const{cosmos::ArpConfig q;q.enabled=arpGlobals[0]->load()>.5f;q.latch=arpGlobals[1]->load()>.5f;q.mode=int(arpGlobals[2]->load());q.division=int(arpGlobals[3]->load());q.length=int(arpGlobals[4]->load());q.octaves=int(arpGlobals[5]->load());q.swing=arpGlobals[6]->load();q.human=arpGlobals[7]->load();q.gate=arpGlobals[8]->load();q.hostSync=arpGlobals[9]->load()>.5f;q.groove=int(arpGlobals[10]->load());q.grooveAmount=arpGlobals[11]->load();for(int j=0;j<32;++j){auto& a=arpSteps[j];q.steps[j]={a[0]->load()>.5f,a[1]->load(),a[2]->load(),int(a[3]->load())};q.steps[j].voices=int(a[4]->load());for(int k=0;k<3;++k)q.steps[j].extra[k]=int(a[5+k]->load());q.steps[j].probability=a[8]->load();q.steps[j].ratchet=int(a[9]->load());q.steps[j].independent=a[10]->load()>.5f;for(int k=0;k<3;++k){q.steps[j].extraVelocity[k]=a[11+k]->load();q.steps[j].extraGate[k]=a[14+k]->load();}}return q;}
  void setArpValue(const juce::String& key,float v){if(auto* par=state.getParameter(key)){par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(v));par->endChangeGesture();}}
  void loadArp(const cosmos::ArpConfig& q){const float g[]={float(q.enabled),float(q.latch),float(q.mode),float(q.division),float(q.length),float(q.octaves),q.swing,q.human,q.gate,float(q.hostSync),float(q.groove),q.grooveAmount};for(int j=0;j<12;++j)setArpValue(arpGlobalKeys[j],g[j]);for(int j=0;j<32;++j){auto a=q.steps[j];const float v[]={float(a.on),a.velocity,a.gate,float(a.pitch),float(a.voices),float(a.extra[0]),float(a.extra[1]),float(a.extra[2]),a.probability,float(a.ratchet),float(a.independent),a.extraVelocity[0],a.extraVelocity[1],a.extraVelocity[2],a.extraGate[0],a.extraGate[1],a.extraGate[2]};for(int k=0;k<17;++k)setArpValue(arpId(j,arpStepKeys[k]),v[k]);}}
  void resetArpParameters(){for(auto key:arpGlobalKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());for(int j=0;j<32;++j)for(auto key:arpStepKeys)if(auto* par=state.getParameter(arpId(j,key)))par->setValueNotifyingHost(par->getDefaultValue());}

  std::array<std::array<std::array<std::atomic<float>*,18>,8>,5> fxParams{};std::array<std::array<std::atomic<float>,8>,5> fxPhaseView{};std::array<std::array<std::atomic<float>,8>,5> fxReductionView{};std::array<std::atomic<float>,128> fxCCValue{};std::atomic<int> fxLearn{-1},fxLearnResult{-1},fxSpectrumSlot{-1},studioSpectrumBank{-1};std::atomic<float> studioTempo{120.f};std::array<std::array<std::array<std::atomic<float>,24>,8>,5> studioSpectrum{};std::array<std::atomic<float>,24> fxSpectrumView{};std::array<std::array<std::atomic<float>,8>,5> fxPeakView{},fxCorrView{};std::array<std::atomic<float>*,5> fxRoute{};std::array<std::atomic<bool>,cosmos::fxTypes> fxFav{};
  void resetFX(){fxLearn.store(-1);fxLearnResult.store(-1);for(auto& v:fxCCValue)v.store(-1);for(int k=0;k<5;++k){if(auto* par=state.getParameter(fxroute(k)))par->setValueNotifyingHost(par->getDefaultValue());for(int j=0;j<8;++j)for(auto key:fxKeys)if(auto* par=state.getParameter(fxid(k,j,key)))par->setValueNotifyingHost(par->getDefaultValue());}}
  void swapFX(int k,int a,int b){if(k<0||k>=5||a<0||a>=8||b<0||b>=8||a==b)return;for(auto key:fxKeys){auto* x=state.getParameter(fxid(k,a,key));auto* y=state.getParameter(fxid(k,b,key));if(x&&y){float u=x->getValue(),v=y->getValue();x->setValueNotifyingHost(v);y->setValueNotifyingHost(u);}}}

  std::array<std::atomic<float>*,5> snapshotParams{};
  std::array<std::atomic<float>*,7> qcParams{};
  std::atomic<int> bankRevision{0};int cornerRevision=-1;std::array<int,4> cornerIds{-1,-1,-1,-1};
  struct CornerValue{juce::RangedAudioParameter* parameter=nullptr;std::array<float,4> v{};};
  std::vector<CornerValue> cornerPlan;float lastCornerX=-1,lastCornerY=-1;bool cornerTune=false,cornerGain=false;
  void updateSnapshotCorners(){
    std::array<int,4> ids;for(int j=0;j<4;++j)ids[j]=int(qcParams[j+1]->load())-1;
    bool tune=snapshotParams[1]->load()>.5f,gain=snapshotParams[2]->load()>.5f;
    int revision=bankRevision.load();
    if(revision!=cornerRevision||ids!=cornerIds||tune!=cornerTune||gain!=cornerGain){
      cornerRevision=revision;cornerIds=ids;cornerTune=tune;cornerGain=gain;cornerPlan.clear();lastCornerX=lastCornerY=-1;
      std::array<juce::ValueTree,4> slots;for(int j=0;j<4;++j){slots[j]=snapshotSlot(ids[j]);if(!slots[j].isValid())return;}
      std::array<std::map<juce::String,float>,4> values;for(int j=0;j<4;++j)for(auto v:slots[j]){float f=float(v.getProperty("value",0));if(std::isfinite(f))values[j][v.getProperty("id").toString()]=std::clamp(f,0.f,1.f);}
      for(const auto& item:values[0]){const auto& key=item.first;auto* par=state.getParameter(key);if(!par||par->isDiscrete()||key.startsWith("snapshot")||key.startsWith("nexus")||key.startsWith("motion")||key.startsWith("traj")||key.startsWith("morph")||key.startsWith("mutation")||key.startsWith("macro"))continue;
        if(tune&&(key.endsWithIgnoreCase("tune")||key.endsWithIgnoreCase("detune")||key.endsWithIgnoreCase("drift")||key.endsWith("gPitch")))continue;
        if(gain&&(key=="master"||key.endsWithIgnoreCase("gain")||key.endsWithIgnoreCase("level")||key.endsWithIgnoreCase("fTrim")))continue;
        if(mutationFamily(key)<0||!values[1].count(key)||!values[2].count(key)||!values[3].count(key))continue;
        cornerPlan.push_back({par,{item.second,values[1][key],values[2][key],values[3][key]}});
      }
    }
    float x=nexusView[0].load(),y=nexusView[1].load();if(std::abs(x-lastCornerX)<.0005f&&std::abs(y-lastCornerY)<.0005f)return;
    lastCornerX=x;lastCornerY=y;auto w=cosmos::nexusWeights(x,y,false);for(auto& c:cornerPlan){float v=0;for(int j=0;j<4;++j)v+=w[j]*c.v[j];v=std::clamp(v,0.f,1.f);if(std::abs(c.parameter->getValue()-v)>1e-6f)c.parameter->setValueNotifyingHost(v);}
  }

  std::array<std::atomic<float>*,13> mutationParams{};
  std::atomic<int> mutationEpoch{0};
  struct MutationItem{juce::String key;float before=0,after=0;};
  using MutationBatch=std::vector<MutationItem>;
  static int mutationFamily(const juce::String& key){
    if(key.startsWith("matrix"))return key.endsWith("_amount")?7:-1;
    if(key.startsWith("lfo"))return key.endsWith("_rate")||key.endsWith("_depth")||key.endsWith("_phase")?6:-1;
    if(key.startsWith("modenv"))return key.endsWith("_attack")||key.endsWith("_hold")||key.endsWith("_decay")||key.endsWith("_sustain")||key.endsWith("_release")||key.endsWith("_segmentTime")||key.endsWith("_segmentLevel")||key.endsWith("_depth")||key.endsWith("_velocity")?5:-1;
    if(key.length()<3||key[0]<'A'||key[0]>'D'||key[1]!='_')return -1;
    auto tail=key.fromFirstOccurrenceOf("_",false,false);
    if(tail.startsWith("osc")){auto field=tail.fromFirstOccurrenceOf("_",false,false);if(field.startsWith("g")&&field!="gain")return field=="gSize"||field=="gDensity"||field=="gPosition"||field=="gSpread"||field=="gStretch"||field=="gPitch"||field=="gBlur"?3:-1;if(field=="morph")return 1;if(field=="ratio"||field=="depth")return 2;return field=="level"||field=="tune"||field=="detune"||field=="drift"||field=="drive"?0:-1;}
    if(tail=="gain"||tail=="pan"||tail=="tune")return 0;
    if(tail=="attack"||tail=="decay"||tail=="sustain"||tail=="release"||tail=="fAttack"||tail=="fDecay"||tail=="fSustain"||tail=="fRelease")return 5;
    return tail=="cutoff"||tail=="f2Cutoff"||tail=="fRes"||tail=="f2Res"||tail=="fDrive"||tail=="f2Drive"||tail=="fMorph"||tail=="f2Morph"||tail=="fMix"||tail=="fTrim"?4:-1;
  }
  MutationBatch makeMutation(int mode,float amount,std::uint32_t seed,const std::array<bool,8>& family,bool tune,bool gain,bool factory=false){
    MutationBatch batch;cosmos::MutationRng rng(seed);auto original=patch();
    bool routedPitchOrGain=false;for(const auto& m:original.matrix)if(m.enabled&&((tune&&m.destination==5)||(gain&&m.destination==3)))routedPitchOrGain=true;
    for(auto* raw:getParameters())if(auto* par=dynamic_cast<juce::AudioProcessorParameterWithID*>(raw)){
      auto key=par->paramID;int f=mutationFamily(key);if(f<0||!family[f]||raw->isDiscrete())continue;
      if(tune&&(key.endsWithIgnoreCase("tune")||key.endsWithIgnoreCase("detune")||key.endsWithIgnoreCase("drift")||key.endsWith("gPitch")||f==2))continue;
      if(gain&&(key.endsWithIgnoreCase("gain")||key.endsWithIgnoreCase("level")||key.endsWith("fTrim")||key.endsWith("Drive")||key.endsWith("_drive")))continue;
      if(f==7){int row=key.fromFirstOccurrenceOf("matrix",false,false).getIntValue()-1;if(row<0||row>=64)continue;auto m=original.matrix[row];if(!m.enabled||(tune&&m.destination==5)||(gain&&m.destination==3))continue;}
      if(f==6||key.startsWith("modenv")){if(routedPitchOrGain)continue;int row=key.fromFirstOccurrenceOf(f==6?"lfo":"modenv",false,false).getIntValue()-1;if(row<0||row>=(f==6?8:12))continue;int dest=f==6?original.lfo[row].destination:original.modEnv[row].destination;if((tune&&dest==5)||(gain&&dest==3))continue;}
      float before=raw->getValue();float after=cosmos::mutationValue(before,amount,mode,f,rng);
      if(factory&&key.endsWithIgnoreCase("Res"))after=std::min(after,.55f);
      if(before!=after)batch.push_back({key,before,after});
    }return batch;
  }
  void applyMutation(const MutationBatch& batch,bool forward){for(const auto& item:batch)if(auto* par=state.getParameter(item.key)){par->beginChangeGesture();par->setValueNotifyingHost(forward?item.after:item.before);par->endChangeGesture();}}

  mutable std::mutex snapshotMutex,trajectoryMutex;
  juce::ValueTree snapshotBank{"COSMOS_SNAPSHOTS"};
  cosmos::Trajectory savedTrajectory;
  std::atomic<int> trajectoryRevision{0},snapshotRequest{-1},snapshotEpoch{0},snapshotActive{-1};
  std::atomic<float> snapshotProgress{0};
  int seenSnapshotEpoch=-1,lastMacroSlot=-1,lastMacroSource=0;
  struct SnapshotChange{juce::AudioProcessorParameter* parameter=nullptr;float from=0,to=0;};
  std::vector<SnapshotChange> snapshotChanges;
  double snapshotStarted=0,snapshotDuration=0;
  cosmos::Trajectory readTrajectory()const{std::lock_guard<std::mutex> lock(trajectoryMutex);return savedTrajectory;}
  void saveTrajectory(const cosmos::Trajectory& t){{std::lock_guard<std::mutex> lock(trajectoryMutex);savedTrajectory=t;}trajectoryRevision.fetch_add(1);}
  std::pair<juce::String,int> snapshotMetadata(int i)const{std::lock_guard<std::mutex> lock(snapshotMutex);for(auto c:snapshotBank)if(int(c.getProperty("slot",-1))==i)return {c.getProperty("name",juce::String::fromUTF8("Mémoire")).toString(),std::clamp(int(c.getProperty("colour",0)),0,5)};return {"Vide",-1};}
  juce::ValueTree snapshotSlot(int i)const{std::lock_guard<std::mutex> lock(snapshotMutex);for(auto c:snapshotBank)if(int(c.getProperty("slot",-1))==i)return c.createCopy();return {};}
  void putSnapshot(int i,juce::ValueTree t){if(i<0||i>=16)return;std::lock_guard<std::mutex> lock(snapshotMutex);for(int j=snapshotBank.getNumChildren()-1;j>=0;--j)if(int(snapshotBank.getChild(j).getProperty("slot",-1))==i)snapshotBank.removeChild(j,nullptr);if(t.isValid()){t.setProperty("slot",i,nullptr);snapshotBank.addChild(t,-1,nullptr);}bankRevision.fetch_add(1);}
  bool captureSnapshot(int i,juce::String name,int colour){if(i<0||i>=16)return false;juce::ValueTree t("SNAPSHOT");t.setProperty("name",name.substring(0,40),nullptr);t.setProperty("colour",std::clamp(colour,0,5),nullptr);for(auto* raw:getParameters())if(auto* par=dynamic_cast<juce::AudioProcessorParameterWithID*>(raw)){if(par->paramID.startsWith("snapshot"))continue;juce::ValueTree v("V");v.setProperty("id",par->paramID,nullptr);v.setProperty("value",par->getValue(),nullptr);t.addChild(v,-1,nullptr);}putSnapshot(i,t);return true;}
  void clearSnapshots(){snapshotRequest.store(-1);snapshotActive.store(-1);snapshotProgress.store(0);snapshotEpoch.fetch_add(1);std::lock_guard<std::mutex> lock(snapshotMutex);snapshotBank=juce::ValueTree("COSMOS_SNAPSHOTS");bankRevision.fetch_add(1);}
  bool startSnapshot(int i){auto t=snapshotSlot(i);if(!t.isValid())return false;snapshotChanges.clear();int macro=int(snapshotParams[4]->load());bool tune=snapshotParams[1]->load()>.5f,gain=snapshotParams[2]->load()>.5f;for(auto v:t){auto key=v.getProperty("id").toString();if(key.startsWith("snapshot")||(macro>0&&key==macroId(macro-1)))continue;if(tune&&(key.endsWithIgnoreCase("tune")||key.endsWithIgnoreCase("detune")||key.endsWithIgnoreCase("drift")))continue;if(gain&&(key=="master"||key.endsWithIgnoreCase("gain")||key.endsWithIgnoreCase("level")||key.endsWithIgnoreCase("fTrim")))continue;if(auto* par=state.getParameter(key)){float target=float(v.getProperty("value",par->getValue()));if(std::isfinite(target))snapshotChanges.push_back({par,par->getValue(),std::clamp(target,0.f,1.f)});}}
    snapshotActive.store(i);snapshotStarted=juce::Time::getMillisecondCounterHiRes();snapshotDuration=1000.*snapshotParams[0]->load();snapshotProgress.store(0);if(snapshotDuration<=10.1)advanceSnapshot(1);return true;}
  void advanceSnapshot(float t){for(auto& c:snapshotChanges){if(c.parameter->isDiscrete()&&t<1)continue;float v=std::lerp(c.from,c.to,t);if(c.parameter->getValue()!=v)c.parameter->setValueNotifyingHost(v);}snapshotProgress.store(t);if(t>=1)snapshotChanges.clear();}
  void timerCallback()override{
    collectReturnedMulti();
    int wantedLatency=0,layerLatency=0;for(int k=0;k<5;++k){int rack=0;bool parallel=fxRoute[k]->load()>.5f;for(int j=0;j<8;++j){const auto& x=fxParams[k][j];cosmos::FxParams f;f.enabled=x[1]->load()>.5f;f.type=int(x[0]->load());f.quality=int(x[10]->load());f.fftQuality=int(x[17]->load());int n=cosmos::fxLatency(f);rack=parallel?std::max(rack,n):rack+n;}if(k<4)layerLatency=std::max(layerLatency,rack);else wantedLatency=layerLatency+rack;}if(multiOn.load())wantedLatency=std::max(wantedLatency,multiExtraLatency.load());if(wantedLatency!=getLatencySamples())setLatencySamples(wantedLatency);
    int learned=fxLearnResult.exchange(-1);if(learned>=0&&learned<40*128){int k=(learned/128)/8,j=(learned/128)%8;if(auto* par=state.getParameter(fxid(k,j,"cc")))par->setValueNotifyingHost(par->convertTo0to1(float(learned%128)));}
    int epoch=snapshotEpoch.load();if(epoch!=seenSnapshotEpoch){seenSnapshotEpoch=epoch;snapshotChanges.clear();lastMacroSlot=-1;lastMacroSource=0;}
    if(qcParams[0]->load()>.5f){snapshotChanges.clear();snapshotRequest.store(-1);updateSnapshotCorners();return;}lastCornerX=lastCornerY=-1;
    int source=int(snapshotParams[4]->load());if(source>0&&source<=8){int slot=std::clamp(int(macroParams[source-1]->load()*16),0,15);if(source!=lastMacroSource||slot!=lastMacroSlot){snapshotRequest.store(slot);lastMacroSlot=slot;}}else lastMacroSlot=-1;lastMacroSource=source;
    int request=snapshotRequest.exchange(-1);if(request>=0)startSnapshot(request);
    if(!snapshotChanges.empty())advanceSnapshot(float(std::clamp((juce::Time::getMillisecondCounterHiRes()-snapshotStarted)/std::max(10.,snapshotDuration),0.,1.)));
  }

  std::array<std::atomic<float>*,8> motionParams{},trajectoryParams{};
  std::atomic<int> trajectoryFactory{0};std::atomic<bool> trajectoryClosed{true},trajectoryCurve{false};std::array<std::atomic<bool>,50> trajectoryFav{};
  // Atomic publication: UI/state readers never access the audio-owned recorder.
  std::array<std::atomic<float>,cosmos::motionPoints> motionX{},motionY{};
  std::atomic<int> motionCount{0},motionCommand{0},motionGeneration{0};std::atomic<double> motionDuration{4};std::atomic<bool> motionClipSync{true},motionRecording{false};std::atomic<float> motionPhaseView{0};
  cosmos::MotionRecorder recorder;cosmos::MotionClip playbackClip,overdubBase;bool recordingOverdub=false;int seenMotion=-1;double motionElapsed=0,motionOrigin=0;bool motionWasPlaying=false,motionHadTransport=false;
  void publishMotion(const cosmos::MotionClip& c){motionCount.store(0);for(int j=0;j<c.count;++j){motionX[j].store(c.x[j]);motionY[j].store(c.y[j]);}motionDuration.store(c.duration);motionClipSync.store(c.sync);motionCount.store(c.count);motionGeneration.fetch_add(1);}
  cosmos::MotionClip readMotion()const{cosmos::MotionClip c;c.count=std::clamp(motionCount.load(),0,cosmos::motionPoints);c.duration=motionDuration.load();c.sync=motionClipSync.load();for(int j=0;j<c.count;++j){c.x[j]=motionX[j].load();c.y[j]=motionY[j].load();}return c;}
  void resetMotion(){motionCommand.store(3);motionCount.store(0);motionGeneration.fetch_add(1);}
  void processMotion(cosmos::Patch& p,int samples){
    int cmd=motionCommand.exchange(0);double seconds=samples/std::max(8000.,getSampleRate()),beats=seconds*std::clamp(p.bpm,20.,400.)/60.;
    if(cmd==3){motionRecording.store(false);motionWasPlaying=false;motionElapsed=0;recorder.clip.count=0;}
    if(cmd==1){bool sync=motionParams[1]->load()>.5f;recordingOverdub=qcParams[5]->load()>.5f;overdubBase=recordingOverdub?readMotion():cosmos::MotionClip{};recordingOverdub&=overdubBase.count>1;recorder.start(recordingOverdub?overdubBase.duration:sync?4.*(1<<std::clamp(int(motionParams[2]->load()),0,5)):motionParams[7]->load(),recordingOverdub?overdubBase.sync:sync);motionRecording.store(true);}
    auto finish=[&]{if(recordingOverdub){auto c=overdubBase;for(int j=0;j<c.count;++j){float phase=float(j)/std::max(1,c.count-1);float pos=phase*(cosmos::motionPoints-1);if(pos>recorder.clip.count-1)continue;int a=int(pos),b=std::min(a+1,recorder.clip.count-1);c.x[j]=.5f*(c.x[j]+std::lerp(recorder.clip.x[a],recorder.clip.x[b],pos-a));c.y[j]=.5f*(c.y[j]+std::lerp(recorder.clip.y[a],recorder.clip.y[b],pos-a));}publishMotion(c);}else{recorder.finish();publishMotion(recorder.clip);}};
    if(cmd==2&&motionRecording.exchange(false))finish();
    if(motionRecording.load()){bool done=recorder.capture(p.nexus.x,p.nexus.y,recorder.clip.sync?beats:seconds);motionPhaseView.store(float(std::clamp(recorder.elapsed/recorder.clip.duration,0.,1.)));if(done){motionRecording.store(false);finish();}return;}
    int gen=motionGeneration.load();if(gen!=seenMotion){playbackClip=readMotion();seenMotion=gen;motionWasPlaying=false;}
    bool play=motionParams[0]->load()>.5f&&playbackClip.count>1;
    if(!play){motionWasPlaying=false;motionPhaseView.store(0);return;}
    bool host=playbackClip.sync&&p.transportValid;
    if(!motionWasPlaying){motionElapsed=0;motionOrigin=p.ppq;}
    else if(host&&!motionHadTransport)motionOrigin=p.ppq-motionElapsed;
    double elapsed=host?std::max(0.,p.ppq-motionOrigin):motionElapsed;
    double phase=elapsed*motionParams[4]->load()/std::max(.01,playbackClip.duration);
    int quant=int(qcParams[6]->load());if(quant>0&&playbackClip.sync){double steps=playbackClip.duration*(1<<std::clamp(quant-1,0,3));phase=std::floor(phase*steps+1e-9)/std::max(1.,steps);}
    int mode=int(motionParams[3]->load());double eval=phase;
    const bool shaped=trajectoryParams[0]->load()>.5f;
    if(shaped){double whole=std::floor(phase),f=phase-whole;if(mode==0&&phase>=1)f=1,whole=0;int ease=int(trajectoryParams[5]->load());if(ease==1)f*=f;else if(ease==2)f=std::sqrt(f);else if(ease==3)f=f*f*(3-2*f);eval=whole+f;}
    auto xy=cosmos::motionTransform(playbackClip.at(eval,mode),motionParams[5]->load(),motionParams[6]->load(),false,false);
    if(shaped){int macro=int(trajectoryParams[7]->load());float scale=macro>0&&macro<=8?p.macros[macro-1]:1.f;xy=cosmos::shapeTrajectory(xy,trajectoryParams[1]->load()*scale,trajectoryParams[2]->load()*scale,trajectoryParams[3]->load(),trajectoryParams[4]->load(),trajectoryParams[6]->load(),float(eval-std::floor(eval)));}
    p.nexus.x=xy[0];p.nexus.y=xy[1];p.nexus.macroX=p.nexus.macroY=0;p.nexus.ccX=p.nexus.ccY=-1;
    motionElapsed=elapsed+(playbackClip.sync?beats:seconds);motionWasPlaying=true;motionHadTransport=host;motionPhaseView.store(float(mode==0?std::clamp(phase,0.,1.):phase-std::floor(phase)));
  }

  std::array<std::array<std::atomic<float>*,10>,4> params{};
  // Derived from the 370 RC2 single-note renders (48 kHz, MIDI 60, velocity .75).
  // Aim for -12 dBFS RMS, with +6 to +14 dB of makeup before linked peak control.
  static constexpr std::array<float,370> factoryBalanceDb{
    6.0f, 6.0f, 6.0f, 6.0f, 9.1f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    7.1f, 7.1f, 7.1f, 7.0f, 7.0f, 7.0f, 7.0f, 7.1f, 7.1f, 7.1f,
    6.0f, 6.0f, 6.0f, 6.0f, 8.6f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    6.0f, 6.0f, 6.0f, 6.0f, 8.0f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    11.9f, 13.6f, 11.3f, 13.2f, 14.0f, 8.8f, 12.0f, 12.6f, 11.2f, 11.8f,
    7.0f, 7.1f, 7.6f, 7.4f, 10.0f, 7.1f, 7.0f, 7.1f, 7.0f, 7.0f,
    6.0f, 6.0f, 6.0f, 6.0f, 9.2f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    13.8f, 14.0f, 14.0f, 14.0f, 14.0f, 12.9f, 14.0f, 13.8f, 13.6f, 13.7f,
    6.0f, 6.0f, 6.0f, 6.0f, 7.8f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    7.1f, 7.1f, 7.1f, 7.1f, 7.8f, 7.1f, 7.1f, 7.1f, 7.1f, 7.1f,
    7.5f, 6.3f, 6.0f, 6.6f, 8.8f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    7.1f, 7.1f, 7.2f, 7.0f, 7.7f, 7.0f, 7.0f, 7.1f, 7.1f, 7.1f,
    6.0f, 6.8f, 6.0f, 6.0f, 8.6f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    6.3f, 6.0f, 6.0f, 7.6f, 6.1f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    9.7f, 10.0f, 8.6f, 14.0f, 12.8f, 7.0f, 8.0f, 10.1f, 8.3f, 8.9f,
    7.0f, 7.0f, 7.1f, 7.0f, 7.5f, 7.9f, 7.1f, 7.1f, 7.0f, 7.0f,
    6.0f, 6.0f, 6.0f, 6.4f, 8.3f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    13.3f, 14.0f, 12.5f, 7.0f, 7.1f, 8.9f, 7.1f, 7.0f, 7.1f, 7.1f,
    6.0f, 7.1f, 6.0f, 6.3f, 8.0f, 6.0f, 6.0f, 7.3f, 6.1f, 6.0f,
    7.0f, 7.0f, 7.1f, 7.1f, 9.4f, 7.1f, 7.1f, 7.0f, 7.0f, 7.0f,
    6.0f, 13.2f, 6.0f, 11.9f, 8.2f, 6.0f, 6.0f, 11.1f, 6.0f, 6.0f,
    6.0f, 11.6f, 6.0f, 11.4f, 6.0f, 13.2f, 6.0f, 6.0f, 6.0f, 6.0f,
    6.0f, 6.0f, 6.0f, 14.0f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    6.0f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f, 12.1f, 6.0f,
    14.0f, 12.5f, 9.0f, 11.4f, 11.2f, 10.0f, 10.1f, 9.0f, 10.7f, 11.2f,
    6.0f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f, 10.3f, 6.0f, 6.2f, 6.0f,
    14.0f, 6.4f, 6.0f, 6.0f, 6.0f, 6.9f, 6.0f, 6.0f, 10.1f, 6.0f,
    6.0f, 6.0f, 6.0f, 7.6f, 9.2f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    7.1f, 7.1f, 7.0f, 7.1f, 7.1f, 7.1f, 7.1f, 7.0f, 7.0f, 7.0f,
    6.0f, 6.0f, 6.0f, 6.0f, 9.1f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    6.0f, 6.0f, 6.0f, 6.0f, 8.0f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    11.4f, 13.4f, 10.8f, 13.2f, 14.0f, 9.3f, 11.3f, 13.8f, 11.4f, 11.6f,
    7.0f, 7.0f, 7.1f, 7.0f, 7.1f, 7.0f, 7.0f, 7.0f, 7.1f, 7.1f,
    6.0f, 6.0f, 6.0f, 6.0f, 9.5f, 6.0f, 6.0f, 6.5f, 6.0f, 6.0f,
    14.0f, 14.0f, 13.4f, 14.0f, 12.8f, 11.4f, 13.7f, 10.8f, 14.0f, 14.0f,
    6.0f, 6.0f, 6.0f, 6.0f, 8.1f, 6.0f, 6.0f, 6.0f, 6.0f, 6.0f,
    7.1f, 7.0f, 7.0f, 7.1f, 7.0f, 7.1f, 7.1f, 7.1f, 7.1f, 7.0f,
  };
  std::atomic<float>* factoryBalance=nullptr;
  float balanceEnvelope=0.f,balanceRelease=0.f;
  std::atomic<float>* master=nullptr;std::atomic<float>* presetGain=nullptr;std::atomic<float>* factoryOutputGain=nullptr;std::atomic<float>* userOutputGain=nullptr;std::atomic<float>* acousticOutputGain=nullptr;std::atomic<float> finalOutputPeak{0.f},finalOutputPeakL{0.f},finalOutputPeakR{0.f},appliedFactoryGainDb{0.f},appliedUserGainDb{0.f};juce::SmoothedValue<float> presetGainRamp{1.f},factoryOutputRamp{1.f},userOutputRamp{1.f},multiMasterRamp{1.f};bool presetGainStarted=false,userOutputStarted=false,multiMasterStarted=false;std::array<std::atomic<float>*,14> nexusParams{};std::array<std::atomic<float>*,10> morphParams{};std::array<std::atomic<float>,2> nexusView{};std::array<std::atomic<float>,4> nexusGainView{};
  std::array<std::array<std::atomic<float>*,9>,cosmos::lfoCount> lfoParams{};
  std::array<std::array<std::atomic<float>*,15>,cosmos::modEnvCount> modEnvParams{};std::array<std::array<std::atomic<float>*,50>,cosmos::modEnvCount> freeEnvParams{};
  std::array<std::array<std::atomic<float>*,14>,cosmos::matrixCount> matrixParams{};
  std::array<std::atomic<float>*,8> macroParams{};std::array<std::atomic<float>,cosmos::matrixCount> matrixView{};std::array<std::atomic<float>,8> lfoPhaseView{};std::atomic<int> learnRow{-1},learnResult{-1};
  std::array<std::array<std::atomic<float>*,11>,4> filterParams{};
  std::array<std::array<std::atomic<float>*,9>,4> filterModParams{};
  std::atomic<int> program{-1};
  std::array<std::array<std::array<std::atomic<float>*,18>,5>,4> oscillators{};
  std::array<std::atomic<const cosmos::SampleData*>,4> samples{};
  std::array<std::array<std::array<std::atomic<float>*,14>,5>,4> grainParams{};
  std::array<std::array<std::array<std::atomic<float>,16>,5>,4> grainView{};
  std::array<std::array<std::atomic<float>*,5>,4> tableParams{};
  std::array<std::atomic<const cosmos::HDTable*>,4> tables{};
  std::vector<std::unique_ptr<cosmos::HDTable>> retainedTables;
  std::array<juce::String,4> tablePaths{};
  std::vector<juce::String> retainedTablePaths,retainedSamplePaths;
  std::vector<juce::int64> retainedTableSizes,retainedSampleSizes;
  std::vector<juce::Time> retainedTableTimes,retainedSampleTimes;
  juce::String loadTable(int k,const juce::File& file){
    std::lock_guard<std::mutex> lock(sampleMutex);
    if(k<0||k>=4)return "Couche invalide.";
    if(!file.existsAsFile())return "Fichier absent.";
    const auto path=file.getFullPathName();const auto bytes=file.getSize();const auto modified=file.getLastModificationTime();
    for(size_t i=0;i<retainedTables.size();++i)if(retainedTablePaths[i]==path&&retainedTableSizes[i]==bytes&&retainedTableTimes[i]==modified){tablePaths[k]=path;tables[k].store(retainedTables[i].get(),std::memory_order_release);return {};}
    auto reader=std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(file));
    if(!reader||reader->lengthInSamples<cosmos::tableSize||reader->lengthInSamples%cosmos::tableSize||reader->lengthInSamples>cosmos::hdFrames*cosmos::tableSize)
      return juce::String::fromUTF8("WAV requis : 1 à 256 cycles de 2048 échantillons.");
    if(retainedTables.size()>=8)return juce::String::fromUTF8("Limite de huit tables importées par session.");
    int n=int(reader->lengthInSamples);juce::AudioBuffer<float> buffer(2,n);
    if(!reader->read(&buffer,0,n,0,true,true))return "Lecture impossible.";
    std::vector<float> input(static_cast<size_t>(n));
    for(int i=0;i<n;++i)input[size_t(i)]=reader->numChannels>1?.5f*(buffer.getSample(0,i)+buffer.getSample(1,i)):buffer.getSample(0,i);
    auto table=std::make_unique<cosmos::HDTable>(input);auto* ptr=table.get();
    retainedTablePaths.push_back(path);retainedTableSizes.push_back(bytes);retainedTableTimes.push_back(modified);retainedTables.push_back(std::move(table));tablePaths[k]=path;tables[k].store(ptr,std::memory_order_release);return {};
  }
  juce::String tableName(int k)const{
    std::lock_guard<std::mutex> lock(sampleMutex);
    return tablePaths[k].isEmpty()?"Aucune table personnelle":juce::File(tablePaths[k]).getFileName()+(tables[k].load()?"":" (absente)");
  }
  juce::AudioFormatManager formats;
  mutable std::mutex sampleMutex;
  std::vector<std::unique_ptr<cosmos::SampleData>> retainedSamples;
  std::array<juce::String,4> samplePaths{};std::array<std::array<juce::String,4>,8> multiSamplePaths{};
  size_t retainedBytes=0;
  struct SamplePreviewSnapshot {std::array<float,2048> points{};bool available=false;};
  SamplePreviewSnapshot samplePreviewSnapshot(int layer,int factorySource=0)const{
    SamplePreviewSnapshot result;std::lock_guard<std::mutex> lock(sampleMutex);
    const cosmos::SampleData* s=nullptr;
    if(factorySource>0&&size_t(factorySource)<=cosmos::factoryGrains().size())s=&cosmos::factoryGrains()[size_t(factorySource-1)];
    else if(layer>=0&&layer<4)s=samples[layer].load(std::memory_order_acquire);
    if(!s||s->mono.empty())return result;
    result.available=true;for(size_t i=0;i<result.points.size();++i)result.points[i]=cosmos::sampleRead(s,double(i)*double(s->mono.size()-1)/double(result.points.size()-1));
    return result;
  }
  SamplePreviewSnapshot omnisourcePreviewSnapshot(int layer,int osc)const{
    SamplePreviewSnapshot result;std::lock_guard<std::mutex> lock(omnisourceRecallMutex);
    if(layer<0||layer>=4||osc<0||osc>=5)return result;
    auto* bank=acousticSlots[layer][osc].load(std::memory_order_acquire);
    if(bank&&bank!=missingAcoustic())result.available=cosmos::omnisource::fullPreview(*bank,result.points);
    return result;
  }
  // Single-flight reference audit: UI owns cache, audio owns voice histories. No live deletion yet.
  std::atomic<const cosmos::SampleData*> sampleAuditRequest{nullptr};std::atomic<int> sampleAuditResult{0};
  std::atomic<std::uint64_t> samplePublicationGeneration{0},sampleAuditGeneration{0};
  void publishSample(std::atomic<const cosmos::SampleData*>& slot,const cosmos::SampleData* ptr)noexcept{if(slot.load(std::memory_order_relaxed)==ptr)return;samplePublicationGeneration.fetch_add(1,std::memory_order_acq_rel);slot.store(ptr,std::memory_order_release);samplePublicationGeneration.fetch_add(1,std::memory_order_release);}
  bool sampleAuditEligibleLocked()const noexcept{
    auto* ptr=sampleAuditRequest.load(std::memory_order_acquire);
    const auto generation=samplePublicationGeneration.load(std::memory_order_acquire);
    if(!ptr||sampleAuditResult.load(std::memory_order_acquire)!=2||generation!=sampleAuditGeneration.load(std::memory_order_acquire)||(generation&1u)||samplePublished(ptr))return false;
#if defined(COSMOS_PRESET_QA)
    return sampleAuditEpochForQA.hasCompleted(sampleAuditBoundaryForQA.load(std::memory_order_relaxed));
#else
    return true;
#endif
  }
  bool sampleAuditEligible()const{std::lock_guard<std::mutex> lock(sampleMutex);return sampleAuditEligibleLocked();}
#if defined(COSMOS_PRESET_QA)
  // Offline-only injection point for a deterministic publication during the audit scan.
  std::function<void()> sampleAuditAfterScanForQA;
  cosmos::SampleAuditEpoch sampleAuditEpochForQA;
  std::atomic<std::uint64_t> sampleAuditBoundaryForQA{0};
  std::function<void()> sampleAuditAfterAckForQA,sampleSnapshotForQA;
  // Experimental only: caller owns the offline QA render sequence; no concurrent callback or editor.
  size_t reclaimAuditedSampleForQA(){std::lock_guard<std::mutex> lock(sampleMutex);if(!sampleAuditEligibleLocked())return 0;auto* ptr=sampleAuditRequest.load(std::memory_order_acquire);for(size_t i=0;i<retainedSamples.size();++i)if(retainedSamples[i].get()==ptr){auto bytes=(ptr->mono.size()+ptr->right.size())*sizeof(float);sampleAuditRequest.store(nullptr,std::memory_order_release);sampleAuditResult.store(0,std::memory_order_release);retainedSamples.erase(retainedSamples.begin()+i);retainedSamplePaths.erase(retainedSamplePaths.begin()+i);retainedSampleSizes.erase(retainedSampleSizes.begin()+i);retainedSampleTimes.erase(retainedSampleTimes.begin()+i);retainedBytes-=bytes;return bytes;}return 0;}
#endif
  bool samplePublished(const cosmos::SampleData* ptr)const noexcept{for(const auto& s:samples)if(s.load(std::memory_order_acquire)==ptr)return true;for(int j=1;j<8;++j)for(const auto& s:multi[j].sample)if(s.load(std::memory_order_acquire)==ptr)return true;return false;}
  void requestSampleAudit(){std::lock_guard<std::mutex> lock(sampleMutex);if(sampleAuditRequest.load(std::memory_order_acquire))return;for(const auto& s:retainedSamples)if(!samplePublished(s.get())){sampleAuditGeneration.store(samplePublicationGeneration.load(std::memory_order_acquire),std::memory_order_relaxed);sampleAuditResult.store(0,std::memory_order_relaxed);sampleAuditRequest.store(s.get(),std::memory_order_release);break;}}
  void finishSampleAudit(const MultiBank& bank){
    // Observe the result first: a completed request may be cleared by a QA worker.
    if(sampleAuditResult.load(std::memory_order_acquire)!=0)return;
    auto* candidate=sampleAuditRequest.load(std::memory_order_acquire);
    if(!candidate)return;
    const auto requested=sampleAuditGeneration.load(std::memory_order_relaxed);
    const auto before=samplePublicationGeneration.load(std::memory_order_acquire);
    if(before!=requested||(before&1u)){sampleAuditResult.store(3,std::memory_order_release);return;}
    bool used=engine.referencesSample(candidate);
    for(int j=1;j<8;++j)if(auto* v=bank[j].owner.get())used|=v->synth.referencesSample(candidate);
    const bool published=samplePublished(candidate);
#if defined(COSMOS_PRESET_QA)
    if(sampleAuditAfterScanForQA)sampleAuditAfterScanForQA();
#endif
    const auto after=samplePublicationGeneration.load(std::memory_order_acquire);
    const int result=after!=before||(after&1u)||published?3:used?1:2;
#if defined(COSMOS_PRESET_QA)
    if(result==2)sampleAuditBoundaryForQA.store(sampleAuditEpochForQA.acknowledgementBoundary(),std::memory_order_relaxed);
#endif
    sampleAuditResult.store(result,std::memory_order_release);
#if defined(COSMOS_PRESET_QA)
    if(sampleAuditAfterAckForQA)sampleAuditAfterAckForQA();
#endif
  }
  // Only called at host releaseResources, after all voice engines have reset and callbacks have stopped.
  size_t reclaimSamplesAtQuiescence(){std::lock_guard<std::mutex> lock(sampleMutex);sampleAuditRequest.store(nullptr,std::memory_order_release);sampleAuditResult.store(0,std::memory_order_release);size_t freed=0;for(size_t i=retainedSamples.size();i>0;){--i;auto* ptr=retainedSamples[i].get();bool used=false;for(auto& s:samples)used|=s.load(std::memory_order_acquire)==ptr;for(int j=1;j<8;++j)for(auto& s:multi[j].sample)used|=s.load(std::memory_order_acquire)==ptr;if(used)continue;freed+=(ptr->mono.size()+ptr->right.size())*sizeof(float);retainedSamples.erase(retainedSamples.begin()+i);retainedSamplePaths.erase(retainedSamplePaths.begin()+i);retainedSampleSizes.erase(retainedSampleSizes.begin()+i);retainedSampleTimes.erase(retainedSampleTimes.begin()+i);}retainedBytes-=freed;return freed;}
  juce::String loadSample(int layer,const juce::File& file){return loadMultiSample(0,layer,file);}
  juce::String loadMultiSample(int part,int layer,const juce::File& file){
    if(part<0||part>=8||layer<0||layer>=4)return "Couche invalide.";
    if(part>0&&!multi[part].loaded.load())return juce::String::fromUTF8("Partie non chargée.");
    std::lock_guard<std::mutex> lock(sampleMutex);
    auto& targetPath=part==0?samplePaths[layer]:multiSamplePaths[part][layer];auto& target=part==0?samples[layer]:multi[part].sample[layer];
    if(!file.existsAsFile())return "Fichier absent.";
    const auto path=file.getFullPathName();const auto bytes=file.getSize();const auto modified=file.getLastModificationTime();
    for(size_t i=0;i<retainedSamples.size();++i)if(retainedSamplePaths[i]==path&&retainedSampleSizes[i]==bytes&&retainedSampleTimes[i]==modified){targetPath=path;publishSample(target,retainedSamples[i].get());return {};}
    auto reader=std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(file));
    if(!reader || reader->lengthInSamples<=0 || reader->lengthInSamples>5760000 || reader->sampleRate<=0 || reader->lengthInSamples>reader->sampleRate*30)
      return juce::String::fromUTF8("Fichier incompatible ou supérieur à 30 secondes.");
    auto n=int(reader->lengthInSamples);
    const bool stereo=reader->numChannels>1;const size_t sampleBytes=size_t(n)*sizeof(float)*(stereo?2:1);if(retainedBytes+sampleBytes>64u*1024u*1024u)return juce::String::fromUTF8("Limite mémoire de session atteinte (64 Mio).");
    juce::AudioBuffer<float> buffer(2,n);
    if(!reader->read(&buffer,0,n,0,true,true))return "Lecture impossible.";
    auto s=std::make_unique<cosmos::SampleData>();s->rate=reader->sampleRate;s->mono.resize(size_t(n));if(stereo)s->right.resize(size_t(n));
    for(int i=0;i<n;++i){
      auto clean=[](float x){return std::isfinite(x)?std::clamp(x,-1.f,1.f):0.f;};s->mono[size_t(i)]=clean(buffer.getSample(0,i));if(stereo)s->right[size_t(i)]=clean(buffer.getSample(1,i));
    }
    auto ptr=s.get();retainedSamplePaths.push_back(path);retainedSampleSizes.push_back(bytes);retainedSampleTimes.push_back(modified);retainedSamples.push_back(std::move(s));retainedBytes+=sampleBytes;
    targetPath=path;publishSample(target,ptr);
    return {};
  }
  void clearMultiSample(int part,int layer,const juce::String& missing={}){
    if(part<1||part>=8||layer<0||layer>=4)return;std::lock_guard<std::mutex> lock(sampleMutex);
    multiSamplePaths[part][layer]=missing;publishSample(multi[part].sample[layer],nullptr);
  }
  juce::String multiSampleName(int part,int layer)const{
    if(part==0)return sampleName(layer);
    if(part<1||part>=8||layer<0||layer>=4)return {};
    std::lock_guard<std::mutex> lock(sampleMutex);const auto& path=multiSamplePaths[part][layer];if(path.isEmpty())return "Aucun sample";
    return juce::File(path).getFileName()+(multi[part].sample[layer].load()?"":" (absent)");
  }
  juce::String sampleName(int layer) const {
    std::lock_guard<std::mutex> lock(sampleMutex);
    if(samplePaths[layer].isEmpty())return "Aucun sample";
    return juce::File(samplePaths[layer]).getFileName()+(samples[layer].load()?"":" (absent)");
  }
  void resetOscillators(){
    for(int k=0;k<4;++k)for(int o=0;o<5;++o){
      auto reset=[&](const char* key){if(auto* p=state.getParameter(oid(k,o,key)))p->setValueNotifyingHost(p->getDefaultValue());};
      reset("acousticTrim");reset("acousticDynamics");reset("acousticExpression");reset("acousticVibrato");reset("acousticGlide");reset("mode");if(o!=0)reset("wave");for(auto key:oscKeys)reset(key);reset("sync");reset("ring");for(auto key:grainKeys)reset(key);for(auto key:grainFlags)reset(key);reset("gWindow");reset("gSource");reset("tableSource");
    }
  }
  explicit Processor(bool factory=false):AudioProcessor(makeBuses(factory)),engine(!factory),factoryOnly(factory){
    if(!factory)refreshLibraryKey();
    for(int j=0;j<8;++j){multi[j].channel.store(j+1);multi[j].enabled.store(j==0);multi[j].loaded.store(j==0);}
    formats.registerBasicFormats();
    factoryBalance=state.getRawParameterValue("factoryBalance");master=state.getRawParameterValue("master");presetGain=state.getRawParameterValue("presetGain");factoryOutputGain=state.getRawParameterValue("factoryOutputGain");userOutputGain=state.getRawParameterValue("userOutputGain");acousticOutputGain=state.getRawParameterValue("acousticOutputGain");for(int j=0;j<12;++j)arpGlobals[j]=state.getRawParameterValue(arpGlobalKeys[j]);for(int j=0;j<32;++j)for(int k=0;k<17;++k)arpSteps[j][k]=state.getRawParameterValue(arpId(j,arpStepKeys[k]));
    for(int k=0;k<4;++k)for(int o=0;o<5;++o){
      auto& a=oscillators[k][o];a[0]=state.getRawParameterValue(oid(k,o,"mode"));a[1]=state.getRawParameterValue(o==0?id(k,"wave"):oid(k,o,"wave"));
      for(int j=0;j<9;++j)a[j+2]=state.getRawParameterValue(oid(k,o,oscKeys[j]));
      a[11]=state.getRawParameterValue(oid(k,o,"sync"));a[12]=state.getRawParameterValue(oid(k,o,"ring"));a[13]=state.getRawParameterValue(oid(k,o,"acousticTrim"));a[14]=state.getRawParameterValue(oid(k,o,"acousticDynamics"));a[15]=state.getRawParameterValue(oid(k,o,"acousticExpression"));a[16]=state.getRawParameterValue(oid(k,o,"acousticVibrato"));a[17]=state.getRawParameterValue(oid(k,o,"acousticGlide"));
      tableParams[k][o]=state.getRawParameterValue(oid(k,o,"tableSource"));
      auto& g=grainParams[k][o];for(int j=0;j<9;++j)g[j]=state.getRawParameterValue(oid(k,o,grainKeys[j]));
      for(int j=0;j<3;++j)g[9+j]=state.getRawParameterValue(oid(k,o,grainFlags[j]));
      g[12]=state.getRawParameterValue(oid(k,o,"gWindow"));g[13]=state.getRawParameterValue(oid(k,o,"gSource"));
      for(auto& x:grainView[k][o])x.store(-1.f);
    }
    for(int k=0;k<4;++k){params[k][0]=state.getRawParameterValue(id(k,"enabled"));params[k][1]=state.getRawParameterValue(id(k,"wave"));for(int j=0;j<8;++j)params[k][j+2]=state.getRawParameterValue(id(k,keys[j]));}
    for(int k=0;k<4;++k){const char* fk[]={"fModel","f2Model","fRoute","fRes","fDrive","f2Cutoff","f2Res","f2Drive","fMix","fTrim","fAuto"};for(int j=0;j<11;++j)filterParams[k][j]=state.getRawParameterValue(id(k,fk[j]));}
    for(int k=0;k<4;++k)for(int j=0;j<9;++j)filterModParams[k][j]=state.getRawParameterValue(id(k,filterModKeys[j]));
    for(int i=0;i<cosmos::lfoCount;++i)for(int j=0;j<9;++j)lfoParams[i][j]=state.getRawParameterValue(lid(i,lfoKeys[j]));
    for(int i=0;i<cosmos::modEnvCount;++i)for(int j=0;j<15;++j)modEnvParams[i][j]=state.getRawParameterValue(eid(i,envKeys[j]));
    for(int i=0;i<cosmos::modEnvCount;++i)for(int j=0;j<50;++j)freeEnvParams[i][j]=state.getRawParameterValue(eid(i,freeKey(j).toRawUTF8()));
    for(int i=0;i<cosmos::matrixCount;++i)for(int j=0;j<14;++j)matrixParams[i][j]=state.getRawParameterValue(mid(i,matrixKeys[j]));
    for(int i=0;i<8;++i)macroParams[i]=state.getRawParameterValue(macroId(i));
    for(int j=0;j<14;++j)nexusParams[j]=state.getRawParameterValue(nexusKeys[j]);
    for(int j=0;j<10;++j)morphParams[j]=state.getRawParameterValue(morphKeys[j]);
    for(int j=0;j<8;++j){motionParams[j]=state.getRawParameterValue(motionKeys[j]);trajectoryParams[j]=state.getRawParameterValue(trajectoryKeys[j]);}
    for(int j=0;j<5;++j)snapshotParams[j]=state.getRawParameterValue(snapshotKeys[j]);for(int j=0;j<13;++j)mutationParams[j]=state.getRawParameterValue(mutationKeys[j]);
    for(int j=0;j<7;++j)qcParams[j]=state.getRawParameterValue(qcKeys[j]);
    for(int k=0;k<5;++k){fxRoute[k]=state.getRawParameterValue(fxroute(k));for(int j=0;j<8;++j)for(int i=0;i<18;++i)fxParams[k][j][i]=state.getRawParameterValue(fxid(k,j,fxKeys[i]));}
    for(auto& v:fxCCValue)v.store(-1);setCurrentProgram(0);if(!factoryOnly)startTimerHz(50);
  }
  ~Processor()override{stopTimer();}
  const juce::String getName() const override{return "Omniscience";}
  bool acceptsMidi()const override{return true;} bool producesMidi()const override{return false;} bool isMidiEffect()const override{return false;}
  double getTailLengthSeconds()const override{return 10;}
  bool isBusesLayoutSupported(const BusesLayout& l)const override{if(l.getMainOutputChannelSet()!=juce::AudioChannelSet::stereo())return false;for(const auto& x:l.outputBuses)if(!x.isDisabled()&&x!=juce::AudioChannelSet::stereo())return false;return l.inputBuses.isEmpty();}
  void prepareToPlay(double sr,int block)override{balanceEnvelope=0.f;balanceRelease=float(std::exp(-1./(.1*std::max(sr,1.))));prepareMulti(sr,block);presetGainRamp.reset(sr,.02);factoryOutputRamp.reset(sr,.02);userOutputRamp.reset(sr,.02);userOutputRamp.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(userOutputGain->load()));finalOutputPeak.store(0);finalOutputPeakL.store(0);finalOutputPeakR.store(0);multiMasterRamp.reset(sr,.02);multiMasterStarted=false;presetGainStarted=false;userOutputStarted=false;if(arpCapture.recording){arpCapture.stop();arpCaptureCount.store(arpCapture.size);arpCaptureStatus.store(2,std::memory_order_release);}arp=cosmos::ArpEngine{};arpPreview=cosmos::ArpEngine{};arpPreviewSamples=0;arpPreviewActive.store(false);arpPreviewRequest.store(-2);arpWasPlaying=false;arpPlayStep.store(-1);previewSamplesLeft=0;browserPreviewRequest.store(-2);engine.prepare(sr);setLatencySamples(std::max(cosmos::Engine::latency(patch()),multiOn.load()?multiExtraLatency.load():0));}
  void releaseResources()override{if(arpCapture.recording){arpCapture.stop();arpCaptureCount.store(arpCapture.size);arpCaptureStatus.store(2,std::memory_order_release);}arpCaptureRequest.store(0);arp=cosmos::ArpEngine{};arpPreview=cosmos::ArpEngine{};arpPreviewSamples=0;arpPreviewActive.store(false);arpPreviewRequest.store(-2);arpWasPlaying=false;arpPlayStep.store(-1);previewSamplesLeft=0;browserPreviewRequest.store(-2);engine.reset();releaseMulti();reclaimSamplesAtQuiescence();reclaimAcousticAtQuiescence();}
  bool referenceDSPForQA=false;
  cosmos::Patch patch() const {
    cosmos::Patch p;p.master=master->load();for(int k=0;k<5;++k){p.fx[k].parallel=fxRoute[k]->load()>.5f;for(int j=0;j<8;++j){const auto& x=fxParams[k][j];p.fx[k].slots[j]={int(x[0]->load()),x[1]->load()>.5f,x[2]->load(),x[3]->load(),x[4]->load(),x[5]->load(),x[6]->load(),int(x[7]->load()),x[8]->load(),x[9]->load()>.5f,int(x[10]->load()),int(x[11]->load()),-1};auto& f=p.fx[k].slots[j];if(f.cc>=0&&f.cc<128)f.ccValue=fxCCValue[f.cc].load();f.sync=x[12]->load()>.5f;f.stereo=x[13]->load();f.delayFeedbackR=x[14]->load();f.delayTone=x[15]->load();f.delayFreeze=x[16]->load()>.5f;f.fftQuality=int(x[17]->load());}}p.morph.enabled=morphParams[0]->load()>.5f;p.morph.amount=morphParams[1]->load();p.morph.curve=int(morphParams[2]->load());for(int j=0;j<5;++j)p.morph.family[j]=morphParams[3+j]->load()>.5f;p.morph.protectTune=morphParams[8]->load()>.5f;p.morph.protectGain=morphParams[9]->load()>.5f;const auto& z=nexusParams;p.nexus={z[0]->load()>.5f,z[1]->load(),z[2]->load(),z[3]->load()>.5f,z[4]->load(),z[5]->load()>.5f,z[6]->load()>.5f,z[7]->load()>.5f,z[8]->load()>.5f,z[9]->load()>.5f,int(z[10]->load()),int(z[11]->load()),int(z[12]->load()),int(z[13]->load())};
    for(int i=0;i<cosmos::lfoCount;++i){const auto& x=lfoParams[i];p.lfo[i]={int(x[0]->load()),int(x[1]->load()),int(x[2]->load()),int(x[3]->load()),x[4]->load(),x[5]->load(),x[6]->load(),int(x[7]->load()),int(x[8]->load())};}
    for(int i=0;i<cosmos::modEnvCount;++i){const auto& x=modEnvParams[i];p.modEnv[i]={int(x[0]->load()),int(x[1]->load()),int(x[2]->load()),int(x[3]->load()),int(x[4]->load()),int(x[5]->load()),x[6]->load(),x[7]->load(),x[8]->load(),x[9]->load(),x[10]->load(),x[11]->load(),x[12]->load(),x[13]->load(),x[14]->load()};const auto& f=freeEnvParams[i];auto& free=p.modEnv[i].free;free.enabled=f[0]->load()>.5f;if(free.enabled){free.count=int(f[1]->load());for(int j=0;j<16;++j){free.x[j]=f[2+j]->load();free.y[j]=f[18+j]->load();free.curve[j]=int(f[34+j]->load());}}}
    for(int i=0;i<cosmos::matrixCount;++i){const auto& x=matrixParams[i];p.matrix[i]={x[0]->load()>.5f,int(x[1]->load()),int(x[2]->load()),int(x[3]->load()),int(x[4]->load()),x[5]->load(),int(x[6]->load()),int(x[7]->load()),x[8]->load()};for(int j=0;j<5;++j)p.matrix[i].points[j]=x[9+j]->load();}
    for(int i=0;i<8;++i)p.macros[i]=macroParams[i]->load();
    p.experimentalGrouped=true;p.experimentalTiled=true;p.experimentalInterpolation=1;
#if defined(_M_X64)
    p.experimentalInterpolation=2;
#endif
#if defined(__aarch64__)
    p.experimentalGrainWindow=true;p.experimentalGrainPrepared=true;p.experimentalAnalog=true;p.experimentalEnv=true;
#endif
    if(referenceDSPForQA){p.experimentalGrouped=false;p.experimentalTiled=false;p.experimentalInterpolation=0;p.experimentalGrainWindow=false;p.experimentalGrainPrepared=false;p.experimentalAnalog=false;p.experimentalEnv=false;p.experimentalMatrixFast=false;p.experimentalNexusShared=false;}
    for(int k=0;k<4;++k){auto& l=p.layer[k];auto& a=params[k];l.enabled=a[0]->load()>.5f;l.wave=int(a[1]->load());l.gain=a[2]->load();l.pan=a[3]->load();l.tune=a[4]->load();l.cutoff=a[5]->load();l.attack=a[6]->load();l.decay=a[7]->load();l.sustain=a[8]->load();l.release=a[9]->load();l.sample=samples[k].load(std::memory_order_acquire);
      const auto& f=filterParams[k];l.filter1={int(f[0]->load()),l.cutoff,f[3]->load(),f[4]->load()};l.filter2={int(f[1]->load()),f[5]->load(),f[6]->load(),f[7]->load()};l.filterParallel=f[2]->load()>.5f;l.filterMix=f[8]->load();l.filterTrim=f[9]->load();l.filter1.autoGain=l.filter2.autoGain=f[10]->load()>.5f;
      const auto& m=filterModParams[k];l.filter1.morph=m[0]->load();l.filter2.morph=m[1]->load();l.filterKey=m[2]->load();l.filterVelocity=m[3]->load();l.filterDepth=m[4]->load();l.filterAttack=m[5]->load();l.filterDecay=m[6]->load();l.filterSustain=m[7]->load();l.filterRelease=m[8]->load();
      for(int o=0;o<5;++o){
        const auto& q=oscillators[k][o];auto& v=l.osc[o];v.mode=cosmos::OscMode(int(q[0]->load()));v.wave=int(q[1]->load());v.level=q[2]->load();v.tune=q[3]->load();v.unison=int(q[4]->load());v.detune=q[5]->load();v.drift=q[6]->load();v.morph=q[7]->load();v.ratio=q[8]->load();v.depth=q[9]->load();v.drive=q[10]->load();v.sync=q[11]->load()>.5f;v.ring=q[12]->load()>.5f;v.acousticTrim=q[13]->load();v.acousticDynamics=q[14]->load();v.acousticExpression=q[15]->load();v.acousticVibrato=q[16]->load();v.acousticGlide=q[17]->load();
        if(v.mode==cosmos::OscMode::sample){
          l.acoustic[o]=acousticSlots[k][o].load(std::memory_order_acquire);
          const int choice=norlChoice[k][o].load();
          l.manualSwitch[o]=choice?12+choice:0;
        }
        v.tableSource=int(tableParams[k][o]->load());v.userTable=tables[k].load(std::memory_order_acquire);
        const auto& g=grainParams[k][o];auto& z=v.grain;
        z.size=g[0]->load();z.density=g[1]->load();z.position=g[2]->load();z.spread=g[3]->load();z.stretch=g[4]->load();z.pitchJitter=g[5]->load();z.blur=g[6]->load();z.loopStart=g[7]->load();z.loopEnd=g[8]->load();
        z.freeze=g[9]->load()>.5f;z.reverse=g[10]->load()>.5f;z.sync=g[11]->load()>.5f;z.window=int(g[12]->load());z.source=juce::jlimit(0,4,int(g[13]->load()));
      }
    }
    return p;
  }
  int consumeLearn(){int learned=learnResult.exchange(-1);if(learned>=64*128&&learned<66*128){if(auto* par=state.getParameter(nexusKeys[12+learned/128-64])){par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(float(learned%128)));par->endChangeGesture();}return learned;}if(learned>=0)if(auto* par=state.getParameter(mid(learned/128,"source"))){par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(float(27+learned%128)));par->endChangeGesture();if(auto* enabled=state.getParameter(mid(learned/128,"enabled"))){enabled->beginChangeGesture();enabled->setValueNotifyingHost(1.f);enabled->endChangeGesture();}}return learned;}
  void processBlock(juce::AudioBuffer<float>& b,juce::MidiBuffer& midi)override{
#if defined(COSMOS_PRESET_QA)
    // Nonblocking offline epoch: publish completion only after all callback locals die.
    auto sampleScopeForQA=sampleAuditEpochForQA.enterCallback();
#endif
    juce::ScopedNoDenormals nd;engine.clearAcousticPeaks();b.clear();if(b.getNumChannels()<2)return;
    auto p=patch();
#if defined(COSMOS_PRESET_QA)
    if(sampleSnapshotForQA)sampleSnapshotForQA();
#endif
    bool hostPlaying=false;const bool multiMode=multiOn.load();const int mainChannel=multi[0].channel.load()-1;
    // In MULTI, preserve the part-1 pre-FX reference level and apply MASTER once to every output after summation.
    const float multiMasterGain=multiMode?std::clamp(p.master,0.f,1.f)/.7f:1.f;
    if(multiMode)p.master=.7f;
    if(auto* ph=getPlayHead())if(auto position=ph->getPosition()){hostPlaying=position->getIsPlaying();if(auto bpm=position->getBpm())p.bpm=*bpm;if(auto ppq=position->getPpqPosition()){p.ppq=*ppq;p.transportValid=position->getIsPlaying()&&std::isfinite(*ppq);}}
    const double multiPPQ=p.ppq;studioTempo.store(float(p.bpm),std::memory_order_relaxed);for(auto& rack:p.fx)for(auto& f:rack.slots)f.bpm=p.bpm;
    processMotion(p,b.getNumSamples());engine.bindPerformancePatch(p);
    auto* l=b.getWritePointer(0);auto* r=b.getWritePointer(1);int pos=0,n=b.getNumSamples();
    int preview=browserPreviewRequest.exchange(-2,std::memory_order_acq_rel);if(preview>=0){arpPreviewRequest.store(-1);engine.startBrowserPreview(preview);previewSamplesLeft=std::max(1,int(getSampleRate()*.65));}else if(preview==-1){engine.stopBrowserPreview();previewSamplesLeft=0;}
    if(previewSamplesLeft>0){previewSamplesLeft-=n;if(previewSamplesLeft<=0)engine.stopBrowserPreview();}
    auto config=arpGlobals[0]->load()>.5f?arpConfig():cosmos::ArpConfig{};if(int request=arpCaptureRequest.exchange(0);request==1){arpCapture.start();arpCaptureCount.store(0);arpCaptureFull.store(false);arpCaptureStatus.store(1);}else if(request==2){arpCapture.stop();arpCaptureCount.store(arpCapture.size);arpCaptureFull.store(arpCapture.full);arpCaptureStatus.store(2,std::memory_order_release);}auto emit=[&](bool on,int ch,int note,float vel){arpCapture.event(on,ch,note,vel);if(on)engine.noteOn(ch,note,vel,false,false);else engine.noteOff(ch,note);};
    if(config.enabled!=arp.config.enabled){for(int ch=0;ch<16;++ch){engine.sustain(ch,false);engine.allOff(ch,false);}}
    arp.configure(config,emit);if(multiMode!=multiWasOn||(multiMode&&mainChannel!=multiLastChannel)){arp.clear(emit);for(int ch=0;ch<16;++ch){engine.sustain(ch,false);engine.allOff(ch,false);}multiWasOn=multiMode;multiLastChannel=mainChannel;}if(arpWasPlaying&&!hostPlaying&&config.hostSync){arp.clear(emit);}arpWasPlaying=hostPlaying;
    auto previewEmit=[&](bool on,int ch,int note,float vel){if(on)engine.noteOn(ch,note,vel,true);else engine.noteOffBrowserPreview(ch,note);};if(int req=arpPreviewRequest.exchange(-2);req!=-2){arpPreview.clear(previewEmit);arpPreviewSamples=0;arpPreviewActive.store(false);if(req>=0){previewSamplesLeft=0;engine.stopBrowserPreview();auto q=cosmos::arpFactory(req);q.enabled=true;arpPreview.configure(q,previewEmit);arpPreview.noteOn(0,48,.65f);arpPreview.noteOn(0,55,.65f);arpPreview.noteOn(0,60,.65f);arpPreviewSamples=int(std::max(8000.,getSampleRate())*4);arpPreviewActive.store(true);}}
    auto render=[&](int frames){int start=pos;auto chunk=[&](int offset,int size){auto sound=[&](int at,int len){engine.render(l+start+offset+at,r+start+offset+at,len,p);};if(arpPreviewSamples>0){int count=std::min(size,arpPreviewSamples);arpPreview.advance(count,std::max(8000.,getSampleRate()),p.bpm,previewEmit,sound);arpPreviewSamples-=count;if(!arpPreviewSamples){arpPreview.clear(previewEmit);arpPreviewActive.store(false);}if(count<size)sound(count,size-count);}else sound(0,size);arpCapture.advance(size,std::max(8000.,getSampleRate()),p.bpm);if(p.transportValid)p.ppq+=size*std::clamp(p.bpm,20.,400.)/(60*std::max(8000.,getSampleRate()));};if(config.enabled)arp.advanceHost(frames,std::max(8000.,getSampleRate()),p.bpm,p.ppq,p.transportValid,emit,chunk);else chunk(0,frames);pos+=frames;};
    for(const auto meta:midi){
      int at=juce::jlimit(pos,n,meta.samplePosition);render(at-pos);
      auto m=meta.getMessage();int ch=m.getChannel()-1;if(multiMode&&mainChannel>=0&&ch!=mainChannel)continue;
      if(m.isNoteOn()){if(config.enabled){if(!engine.consumeKeyswitch(ch,m.getNoteNumber()))arp.noteOn(ch,m.getNoteNumber(),m.getFloatVelocity());}else engine.noteOn(ch,m.getNoteNumber(),m.getFloatVelocity());}
      else if(m.isNoteOff()){if(config.enabled)arp.noteOff(ch,m.getNoteNumber(),emit);else engine.noteOff(ch,m.getNoteNumber());}
      else if(m.isPitchWheel())engine.pitch(ch,m.getPitchWheelValue());
      else if(m.isAllSoundOff()){arp.clear(emit);engine.allOff(ch,true);}
      else if(m.isAllNotesOff()){arp.clear(emit);engine.allOff(ch,false);}
      else if(m.isController()){fxCCValue[m.getControllerNumber()].store(m.getControllerValue()/127.f);for(auto& rack:p.fx)for(auto& f:rack.slots)if(f.cc==m.getControllerNumber())f.ccValue=m.getControllerValue()/127.f;if(int slot=fxLearn.exchange(-1);slot>=0&&slot<40)fxLearnResult.store(slot*128+m.getControllerNumber());if(snapshotParams[3]->load()>.5f&&m.getControllerNumber()==119&&m.getControllerValue()<16)snapshotRequest.store(m.getControllerValue());engine.controller(ch,m.getControllerNumber(),m.getControllerValue());if(int row=learnRow.exchange(-1);row>=0&&row<66)learnResult.store(row*128+m.getControllerNumber());if(m.getControllerNumber()==64){if(config.enabled)arp.sustain(ch,m.getControllerValue()>=64,emit);else engine.sustain(ch,m.getControllerValue()>=64);}}
      else if(m.isChannelPressure())engine.pressure(ch,m.getChannelPressureValue());else if(m.isAftertouch())engine.polyAftertouch(ch,m.getNoteNumber(),m.getAfterTouchValue());
    }
    render(n-pos);if(arpCapture.recording){arpCaptureCount.store(arpCapture.size);arpCaptureFull.store(arpCapture.full);if(arpCapture.full){arpCapture.stop();arpCaptureCount.store(arpCapture.size);arpCaptureStatus.store(2,std::memory_order_release);}}arpPlayStep.store(config.enabled?arp.playingStep:-1,std::memory_order_relaxed);for(int k=0;k<5;++k)for(int j=0;j<8;++j){fxReductionView[k][j].store(engine.fxReduction(k,j),std::memory_order_relaxed);fxPeakView[k][j].store(engine.fxOutputPeak(k,j),std::memory_order_relaxed);fxPhaseView[k][j].store(engine.fxPhase(k,j),std::memory_order_relaxed);}
    if(int bank=studioSpectrumBank.load(std::memory_order_relaxed);bank>=0&&bank<10){int k=bank/2;for(int j=(bank%2)*4;j<(bank%2)*4+4;++j){const auto& z=p.fx[k].slots[j];fxCorrView[k][j].store(z.enabled?engine.fxCorrelation(k,j):0.f,std::memory_order_relaxed);if(z.enabled&&cosmos::creativeSpectral(z.type)){const auto& bins=engine.fxSpectrum(k,j);for(int b=0;b<24;++b)studioSpectrum[k][j][b].store(bins[b],std::memory_order_relaxed);}else for(auto& b:studioSpectrum[k][j])b.store(0.f,std::memory_order_relaxed);}}
    if(int selected=fxSpectrumSlot.load(std::memory_order_relaxed);selected>=0&&selected<40){fxPeakView[selected/8][selected%8].store(engine.fxOutputPeak(selected/8,selected%8),std::memory_order_relaxed);fxCorrView[selected/8][selected%8].store(engine.fxCorrelation(selected/8,selected%8),std::memory_order_relaxed);const auto& spec=engine.fxSpectrum(selected/8,selected%8);for(int j=0;j<24;++j)fxSpectrumView[j].store(spec[j],std::memory_order_relaxed);}
    auto nx=engine.nexusPosition();auto nw=engine.nexusGains(p.nexus.power);for(int j=0;j<2;++j)nexusView[j].store(nx[j],std::memory_order_relaxed);for(int j=0;j<4;++j)nexusGainView[j].store(nw[j],std::memory_order_relaxed);auto phases=engine.lfoPhases();for(int j=0;j<8;++j)lfoPhaseView[j].store(phases[j],std::memory_order_relaxed);auto mv=engine.matrixValues();for(int j=0;j<cosmos::matrixCount;++j)matrixView[j].store(mv[j],std::memory_order_relaxed);
    // A measured factory trim is post-FX: original rack levels and drive are unchanged.
    // User sample banks and MULTI retain their independently established gain staging.
    bool externalSource=false,activeAcoustic=false;
    for(const auto& layer:p.layer){if(layer.sample)externalSource=true;for(int o=0;o<5;++o){if(layer.acoustic[o]||layer.osc[o].userTable)externalSource=true;if(layer.enabled&&layer.gain>0&&layer.osc[o].level>0&&layer.acoustic[o]&&layer.acoustic[o]!=missingAcoustic())activeAcoustic=true;}}
    const float trim=multiMode||externalSource?1.f:juce::Decibels::decibelsToGain(std::clamp(presetGain->load(),0.f,30.f));
    const float balance=multiMode||externalSource?0.f:std::clamp(factoryBalance->load(),0.f,14.f);
    const float output=multiMode||externalSource?1.f:juce::Decibels::decibelsToGain(std::clamp(factoryOutputGain->load(),0.f,12.f)+balance);
    appliedFactoryGainDb.store(juce::Decibels::gainToDecibels(output),std::memory_order_relaxed);
    if(!presetGainStarted){presetGainRamp.setCurrentAndTargetValue(trim);factoryOutputRamp.setCurrentAndTargetValue(output);presetGainStarted=true;}
    else {presetGainRamp.setTargetValue(trim);factoryOutputRamp.setTargetValue(output);}
    // Preserve the frozen design gain path exactly at 0 dB. The optional
    // output makeup is linear below -2.5 dBFS, softly bounded above it.
    auto outputStage=[](float x,float g){if(g==1.f)return x;x*=g;const float a=std::abs(x);return a<=.75f?x:std::copysign(.75f+.25f*std::tanh((a-.75f)*4.f),x);};
    for(int i=0;i<n;++i){const float gain=presetGainRamp.getNextValue(),out=factoryOutputRamp.getNextValue(); 
      const float left=std::tanh(l[i]*gain),right=std::tanh(r[i]*gain);
      if(balance>0.f){
        // One detector for both channels. Immediate attack and 100 ms decay.
        balanceEnvelope=std::max(balanceEnvelope*balanceRelease,std::max(std::abs(left),std::abs(right))*out);
        const float linked=out*(.88f/std::max(.88f,balanceEnvelope));
        l[i]=left*linked;r[i]=right*linked;
      }else{
        balanceEnvelope=0.f;
        l[i]=outputStage(left,out);r[i]=outputStage(right,out);
      }
    }
    for(int k=0;k<4;++k)for(int o=0;o<5;++o){
      const auto& z=p.layer[k].osc[o];
      std::array<float,16> positions;positions.fill(-1);
      if(z.mode==cosmos::OscMode::granular&&z.level>0&&p.layer[k].enabled)
        positions=engine.grainPositions(k,o,z.grain.source?&cosmos::factoryGrains()[size_t(z.grain.source-1)]:p.layer[k].sample);
      for(size_t i=0;i<positions.size();++i)grainView[k][o][i].store(positions[i],std::memory_order_relaxed);
    }
    mixMulti(b,midi,p.bpm,multiPPQ,p.transportValid,multiMode?cosmos::Engine::latency(p):0,multiMode,hostPlaying,hasActiveAcoustic(p));
    // MULTI applies acoustic trim per acoustic part, before the fader and bus sum.
    const float userDb=std::clamp(userOutputGain->load()+(!multiMode&&activeAcoustic?acousticOutputGain->load():0.f),0.f,36.f);
    appliedUserGainDb.store(userDb,std::memory_order_relaxed);
    if(!userOutputStarted)userOutputRamp.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(userDb));else userOutputRamp.setTargetValue(juce::Decibels::decibelsToGain(userDb));userOutputStarted=true;
    if(!multiMode){multiMasterRamp.setCurrentAndTargetValue(1.f);multiMasterStarted=false;}
    else if(!multiMasterStarted){multiMasterRamp.setCurrentAndTargetValue(multiMasterGain);multiMasterStarted=true;}
    else multiMasterRamp.setTargetValue(multiMasterGain);
    // One pair of ramp steps per frame, shared by every enabled output bus.
    // Unity remains transparent; the soft output ceiling protects boosted signals.
    if(userOutputRamp.isSmoothing()||userOutputRamp.getCurrentValue()!=1.f||
       multiMasterRamp.isSmoothing()||multiMasterRamp.getCurrentValue()!=1.f){
      const int channels=multiMode?b.getNumChannels():2;
      for(int i=0;i<n;++i){const float g=userOutputRamp.getNextValue(),m=multiMasterRamp.getNextValue();
        for(int ch=0;ch<channels;++ch){auto* dst=b.getWritePointer(ch);dst[i]=m==0.f?0.f:outputStage(dst[i],g*m);}
      }
    }
    const float leftPeak=n>0?b.getMagnitude(0,0,n):0.f,rightPeak=n>0?b.getMagnitude(1,0,n):0.f;
    const float decay=float(std::exp(-double(n)/std::max(8000.,getSampleRate())/.45));
    finalOutputPeakL.store(std::max(leftPeak,finalOutputPeakL.load(std::memory_order_relaxed)*decay),std::memory_order_relaxed);
    finalOutputPeakR.store(std::max(rightPeak,finalOutputPeakR.load(std::memory_order_relaxed)*decay),std::memory_order_relaxed);
    finalOutputPeak.store(std::max(std::max(leftPeak,rightPeak),finalOutputPeak.load(std::memory_order_relaxed)*decay),std::memory_order_relaxed);midi.clear();
  }
  int getNumPrograms()override{return 370;} int getCurrentProgram()override{return juce::jmax(0,program.load());}
  const juce::String getProgramName(int i)override{return presetName(juce::jlimit(0,369,i));}
  void changeProgramName(int,const juce::String&)override{}
  bool legacyPresetQA=false;
  void setCurrentProgram(int i)override{loadFactoryProgram(i,legacyPresetQA||factoryOnly);}
  void loadFactoryProgram(int i,bool legacy){
    if(i<0||i>=370)return;clearOmnisources();
    // A factory recipe must not inherit a personal WAV/table from the
    // previous sound: stale pointers disable the measured preset trim.
    // Keep retained assets alive for outstanding audio callbacks; files and
    // saved project references are never deleted.
    {std::lock_guard<std::mutex> lock(sampleMutex);for(int k=0;k<4;++k){publishSample(samples[k],nullptr);samplePaths[k].clear();tables[k].store(nullptr,std::memory_order_release);tablePaths[k].clear();}}
    resetArpParameters();resetFX();int requested=i;if(i>=270)i-=270;mutationEpoch.fetch_add(1);for(auto key:mutationKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());
    for(auto key:qcKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());
    clearSnapshots();saveTrajectory(cosmos::factoryTrajectory(0));for(auto key:snapshotKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());
    trajectoryFactory.store(0);trajectoryClosed.store(true);trajectoryCurve.store(false);for(auto key:trajectoryKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());
    resetMotion();for(auto key:motionKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());
    for(auto key:morphKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());
    for(auto key:nexusKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());
    resetOscillators();for(int j=0;j<8;++j)state.state.removeProperty(juce::Identifier(macroId(j)+"Name"),nullptr);
    for(int j=0;j<cosmos::lfoCount;++j)for(auto key:lfoKeys)if(auto* par=state.getParameter(lid(j,key)))par->setValueNotifyingHost(par->getDefaultValue());
    for(int j=0;j<cosmos::modEnvCount;++j)for(auto key:envKeys)if(auto* par=state.getParameter(eid(j,key)))par->setValueNotifyingHost(par->getDefaultValue());
    for(int i=0;i<cosmos::modEnvCount;++i)for(int j=0;j<50;++j)if(auto* par=state.getParameter(eid(i,freeKey(j).toRawUTF8())))par->setValueNotifyingHost(par->getDefaultValue());
    for(int j=0;j<cosmos::matrixCount;++j)for(auto key:matrixKeys)if(auto* par=state.getParameter(mid(j,key)))par->setValueNotifyingHost(par->getDefaultValue());
    for(int j=0;j<8;++j)if(auto* par=state.getParameter(macroId(j)))par->setValueNotifyingHost(0.f);learnRow.store(-1);learnResult.store(-1);
    auto set=[&](const juce::String& key,float v){if(auto* p=state.getParameter(key))p->setValueNotifyingHost(p->convertTo0to1(v));};
    int cat=(i%100)/10,var=i%10;
    const float attacks[]={.015f,.75f,.006f,.008f,.004f,.5f,.025f,.9f,.003f,.12f};
    const float decays[]={.4f,1.4f,.22f,.7f,.18f,1.7f,.5f,2.f,1.1f,.65f};
    const float sustains[]={.72f,.85f,.7f,.45f,.12f,.78f,.65f,.65f,.08f,.7f};
    const float releases[]={.35f,2.1f,.12f,.45f,.25f,2.5f,.4f,3.f,1.2f,1.f};
    const float cutoffs[]={6500,3300,950,5500,7200,4200,11000,2400,13000,1900};
    set("master",.7f);set("presetGain",cosmos::factoryPresetGainDb[size_t(requested)]);set("factoryOutputGain",legacy?0.f:10.f);set("factoryBalance",legacy?0.f:factoryBalanceDb[size_t(requested)]);set("acousticOutputGain",0.f);
    for(int k=0;k<4;++k){
      set(id(k,"fModel"),0);set(id(k,"f2Model"),1);set(id(k,"fRoute"),0);set(id(k,"fRes"),0);set(id(k,"fDrive"),0);set(id(k,"f2Cutoff"),8000);set(id(k,"f2Res"),0);set(id(k,"f2Drive"),0);set(id(k,"fMix"),.5f);set(id(k,"fTrim"),1);set(id(k,"fAuto"),0);for(auto key:filterModKeys)if(auto* par=state.getParameter(id(k,key)))par->setValueNotifyingHost(par->getDefaultValue());
      set(id(k,"enabled"),k==0||((cat==1||cat==5||cat==7)?true:k<=1+(var%3==2)));
      set(id(k,"wave"),float((cat+k+var/3)%4));
      set(id(k,"gain"),k==0?.55f:.12f+.025f*float((var+k)%5));
      set(id(k,"pan"),k==0?0.f:(k%2?-.2f:.2f)*(1+float(var%4)*.4f));
      set(id(k,"tune"),k==0?0.f:k==1?(float(var)-4.f)*.035f:k==2?(cat==2?-12.f:12.f):float(var%2?7:0));
      set(id(k,"cutoff"),cutoffs[cat]*(.65f+.09f*var)*(1.f+.12f*k));
      set(id(k,"attack"),attacks[cat]*(1+.16f*k+.09f*var));
      set(id(k,"decay"),decays[cat]*(.8f+.1f*var));set(id(k,"sustain"),sustains[cat]);
      set(id(k,"release"),releases[cat]*(.75f+.1f*var+.1f*k));
    }
    if(i>=100&&i<200){
      set(id(0,"attack"),.05f+.03f*var);set(id(0,"release"),.5f+.15f*cat);
      for(int k=0;k<2;++k){
        set(id(k,"enabled"),1);set(oid(k,0,"mode"),5);set(oid(k,0,"gSource"),1+(cat+k)%4);
        set(oid(k,0,"gSize"),35+cat*35+var*3);set(oid(k,0,"gDensity"),8+var*5);
        set(oid(k,0,"gPosition"),.08f+.085f*var);set(oid(k,0,"gStretch"),.5f+.3f*cat);
        set(oid(k,0,"gSpread"),.04f+.07f*cat);set(oid(k,0,"gPitch"),var*8);set(oid(k,0,"gBlur"),float(cat%4)*.2f);
        set(oid(k,0,"gFreeze"),var%3==0);set(oid(k,0,"gReverse"),cat%3==2);set(oid(k,0,"gWindow"),cat%3);
      }
      set(oid(0,1,"level"),.12f);set(oid(0,1,"mode"),1);set(oid(0,1,"morph"),var/9.f);
    }
    if(i>=200){for(int k=0;k<4;++k){set(id(k,"enabled"),k==0);set(id(k,"wave"),1);set(id(k,"fModel"),i-198);set(id(k,"cutoff"),1200);set(id(k,"fRes"),i>=216?.72f:.25f);if(i>=216&&i<224){set(id(k,"fDrive"),.28f);set(id(k,"fAuto"),1);}if(i>=224){set(id(k,"cutoff"),i<228?330.f:1200.f);set(id(k,"fRes"),.55f);set(id(k,"fDrive"),0);set(id(k,"gain"),k==0?.24f:.1f);}}}
    if(i>=240&&i<252){set(id(0,"fMorph"),.35f+.05f*(i-240));set(id(0,"fKey"),.35f);set(id(0,"fVel"),.2f);set(id(0,"fDepth"),1.2f);}
    if(i>=252){set(id(0,"fMorph"),.2f+.15f*((i-252)%5));set(id(0,"fRes"),i==269?.99f:.45f+.1f*((i-252)%4));set(id(0,"cutoff"),i==269?330.f:450.f+150.f*((i-252)%7));set(id(0,"fDrive"),i==255||i==256?.22f:0.f);set(id(0,"gain"),.35f);}
    if(requested>=270){std::array<bool,8> families{false,false,false,false,true,true,false,false};auto batch=makeMutation(1,.40f,std::uint32_t(0x43ad123u+requested*7919u),families,true,true,true);applyMutation(batch,true);}
    const std::array<int,10> colour={19,30,19,29,17,31,23,36,29,30};
    const std::array<int,10> space={65,67,64,70,65,68,67,72,70,66};
    const std::array<float,10> wet={.14f,.32f,.07f,.22f,.16f,.34f,.23f,.30f,.24f,.20f};
    auto fx=[&](int slot,int type,float mix,float a,float b){set(fxid(4,slot,"type"),float(type));set(fxid(4,slot,"mix"),mix);set(fxid(4,slot,"a"),a);set(fxid(4,slot,"b"),b);set(fxid(4,slot,"enabled"),1);};
    fx(0,colour[cat],.15f+.025f*var,.22f+.035f*var,.27f+.035f*(var%5));
    if(cat!=2&&cat!=9)fx(1,cat==1||cat==5||cat==7?52:50,.09f+.012f*var,.18f+.045f*var,.22f+.02f*var);
    fx(2,space[cat],wet[cat]+.006f*var,.22f+.04f*var,.38f+.03f*(var%5));
    if(!legacy){
      const auto& d=cosmos::factoryVoiceDesigns[size_t(cat)];
      const auto& v=cosmos::factoryArticulations[size_t(var)];
      const bool granular=i>=100&&i<200,mutation=requested>=270;
      if(i<200){
        // A core voice, a complementary pitched voice, and a quiet stereo layer
        // for the broad families. Bass and pluck preserve focused transients.
        const bool wide=cat==1||cat==5||cat==7;
        for(int k=0;k<4;++k){
          const bool active=k<2||(wide&&k==2);
          set(id(k,"enabled"),active);set(id(k,"gain"),k==0?.62f:k==1?.24f:.12f);
          set(id(k,"pan"),k==0?0.f:k==1?-v.spread:v.spread);
          set(id(k,"tune"),k==0?0.f:k==1?float(cat==2?-12:d.companionTune):12.f);
          set(id(k,"attack"),std::max(.001f,d.attack*v.attack*(1+.25f*k)));
          set(id(k,"decay"),d.decay*v.decay);set(id(k,"sustain"),std::min(1.f,d.sustain*v.sustain));
          set(id(k,"release"),d.release*v.release);set(id(k,"fModel"),float(d.filter));
          set(id(k,"cutoff"),std::clamp(d.cutoff*v.brightness*(1+.15f*k),100.f,18000.f));
          set(id(k,"fRes"),d.res);set(id(k,"fDrive"),cat==0||cat==6?.07f:0.f);
          set(id(k,"fKey"),.22f);set(id(k,"fVel"),.10f);
          set(id(k,"fDepth"),cat==2||cat==4?1.1f:.25f);
          set(id(k,"fDecay"),d.decay*v.decay);set(id(k,"fSustain"),.25f);
          set(id(k,"wave"),float(k==0?d.wave:d.companionWave));
          if(!(granular&&k<2)){
            set(oid(k,0,"mode"),float(k==0?d.mode:d.companionMode));
            set(oid(k,0,"morph"),.10f+.085f*var);
            set(oid(k,0,"ratio"),d.ratio);set(oid(k,0,"depth"),d.depth);
            set(oid(k,0,"unison"),wide?2.f:1.f);set(oid(k,0,"detune"),wide?8.f+var:0.f);
          }else{
            set(oid(k,0,"gPosition"),.08f+.085f*var);set(oid(k,0,"gSize"),30.f+27.f*cat+17.f*var);
            set(oid(k,0,"gDensity"),14.f+3.f*var);set(oid(k,0,"gSpread"),v.spread);
          }
          // Supplemental oscillator adds true timbral variation, not gain-only differences.
          set(oid(k,1,"level"),k==0?d.companionLevel*v.companion:0.f);
          set(oid(k,1,"mode"),float(d.companionMode));set(oid(k,1,"wave"),float(d.companionWave));
          set(oid(k,1,"tune"),float(cat==2?-12:(var%3==1?d.companionTune:v.interval)));
          set(oid(k,1,"ratio"),d.ratio);set(oid(k,1,"depth"),d.depth);set(oid(k,1,"morph"),.15f+.07f*var);
        }
        set(lid(0,"shape"),float(var%2));set(lid(0,"destination"),wide?4.f:1.f);
        set(lid(0,"layer"),wide?0.f:1.f);set(lid(0,"rate"),v.modRate);set(lid(0,"depth"),v.modDepth);
        if(mutation){set(oid(0,0,"morph"),.18f+.07f*((var+3)%10));set(oid(0,1,"mode"),var%2?2.f:3.f);set(oid(0,1,"ratio"),1.5f+.5f*var);set(oid(0,1,"depth"),.14f+.025f*var);}
        resetFX();
        fx(0,d.colour,.12f+.015f*var,.21f+.03f*var,.28f+.02f*var);
        if(cat!=2)fx(1,d.delay,.06f+.009f*var,.15f+.03f*var,.22f+.025f*var);
        fx(2,d.space,d.wet,.22f+.035f*var,.38f+.03f*(var%5));
        // Both native reports show seven weak granular textures (174..180)
        // after their band-pass redesign. Retain the two granular layers and
        // use the existing third layer as a quiet pitched low-pass support.
        if(i>=173&&i<=179){
          set(id(2,"gain"),.18f);set(id(2,"wave"),3);
          set(id(2,"tune"),0);set(id(2,"fModel"),4);
          set(id(2,"cutoff"),1700.f+130.f*var);set(id(2,"fRes"),.10f);
          set(oid(2,0,"mode"),0);set(oid(2,0,"unison"),1);set(oid(2,0,"detune"),0);
        }
      }else if(cosmos::isQuietFilter(i)){
        set(id(0,"gain"),.62f);set(id(0,"fTrim"),1.5f);
        set(id(0,"f2Model"),2);set(id(0,"f2Cutoff"),2600.f+180.f*var);
        set(id(0,"fRoute"),1);set(id(0,"fMix"),.20f);
        // Preset 243 is peak-limited even with the computed gain. Lengthen
        // its envelope and slightly reinforce the parallel low-pass support.
        // The selected Morph BP HP model remains active.
        if(i==242){set(id(0,"sustain"),.50f);set(id(0,"decay"),.45f);set(id(0,"fMix"),.30f);}
      }
      // Separate native design table: existing saved project state and
      // historical/MULTI factory voicings keep their prior gain parameters.
      set("presetGain",cosmos::factoryPresetDesignGainDb[size_t(requested)]);
    }
    program.store(requested);
  }
  void getStateInformation(juce::MemoryBlock& dest)override{
    auto tree=state.copyState();tree.setProperty("program",program.load(),nullptr);tree.setProperty("schema",42,nullptr);juce::String favPresets;for(auto& f:browserFavorites)favPresets+=f.load()?"1":"0";tree.setProperty("browserFavorites",favPresets,nullptr);juce::String favFX;for(auto& f:fxFav)favFX+=f.load()?"1":"0";tree.setProperty("fxFavorites",favFX,nullptr);{std::lock_guard<std::mutex> lock(snapshotMutex);if(auto old=tree.getChildWithName("COSMOS_SNAPSHOTS");old.isValid())tree.removeChild(old,nullptr);tree.addChild(snapshotBank.createCopy(),-1,nullptr);}auto tr=readTrajectory();juce::ValueTree geom("TRAJECTORY_GEOMETRY");geom.setProperty("closed",tr.closed,nullptr);geom.setProperty("curve",tr.curve,nullptr);for(int j=0;j<tr.count;++j){juce::ValueTree pt("P");pt.setProperty("x",tr.x[j],nullptr);pt.setProperty("y",tr.y[j],nullptr);geom.addChild(pt,-1,nullptr);}if(auto old=tree.getChildWithName("TRAJECTORY_GEOMETRY");old.isValid())tree.removeChild(old,nullptr);tree.addChild(geom,-1,nullptr);tree.setProperty("trajFactory",trajectoryFactory.load(),nullptr);tree.setProperty("trajClosed",trajectoryClosed.load(),nullptr);tree.setProperty("trajCurve",trajectoryCurve.load(),nullptr);juce::String fav;for(int j=0;j<50;++j)fav+=trajectoryFav[j].load()?"1":"0";tree.setProperty("trajFav",fav,nullptr);auto motion=readMotion();juce::ValueTree mt("NEXUS_MOTION");mt.setProperty("duration",motion.duration,nullptr);mt.setProperty("sync",motion.sync,nullptr);for(int j=0;j<motion.count;++j){juce::ValueTree point("P");point.setProperty("x",motion.x[j],nullptr);point.setProperty("y",motion.y[j],nullptr);mt.addChild(point,-1,nullptr);}if(auto old=tree.getChildWithName("NEXUS_MOTION");old.isValid())tree.removeChild(old,nullptr);tree.addChild(mt,-1,nullptr);
    {std::lock_guard<std::mutex> lock(sampleMutex);for(int k=0;k<4;++k){tree.setProperty(juce::Identifier("sample"+juce::String(k)),samplePaths[k],nullptr);tree.setProperty(juce::Identifier("table"+juce::String(k)),tablePaths[k],nullptr);}}
    {std::lock_guard<std::mutex> lock(omnisourceRecallMutex);juce::ValueTree refs("OMNISOURCE_RECALL");for(int k=0;k<4;++k)for(int o=0;o<5;++o)if(omnisourcePaths[k][o].isNotEmpty()){juce::ValueTree ref("SOURCE");ref.setProperty("layer",k,nullptr);ref.setProperty("osc",o,nullptr);ref.setProperty("path",omnisourcePaths[k][o],nullptr);ref.setProperty("norlChoice",norlChoice[k][o].load(),nullptr);if(acousticChecksums[k][o]>=0){ref.setProperty("crc32",acousticChecksums[k][o],nullptr);auto relative=libraryRelative(omnisourcePaths[k][o]);if(relative.isNotEmpty())ref.setProperty("libraryRelative",relative,nullptr);}refs.addChild(ref,-1,nullptr);}if(auto old=tree.getChildWithName("OMNISOURCE_RECALL");old.isValid())tree.removeChild(old,nullptr);tree.addChild(refs,-1,nullptr);}
    {std::lock_guard<std::mutex> lock(multiMutex);saveMulti(tree);}if(auto xml=tree.createXml())copyXmlToBinary(*xml,dest);
  }
  void setStateInformation(const void* data,int size)override{
    if(auto xml=getXmlFromBinary(data,size)){auto t=juce::ValueTree::fromXml(*xml);if(t.hasType(state.state.getType())){

      if(int(t.getProperty("schema",1))<2)resetOscillators();
      if(int(t.getProperty("schema",1))<3)for(int k=0;k<4;++k)for(int o=0;o<5;++o){
        auto reset=[&](const char* key){if(auto* par=state.getParameter(oid(k,o,key)))par->setValueNotifyingHost(par->getDefaultValue());};
        for(auto key:grainKeys)reset(key);for(auto key:grainFlags)reset(key);reset("gWindow");reset("gSource");
      }
      if(int(t.getProperty("schema",1))<4)for(int k=0;k<4;++k)for(int o=0;o<5;++o)if(auto* par=state.getParameter(oid(k,o,"tableSource")))par->setValueNotifyingHost(0.f);
      program.store(juce::jlimit(0,369,int(t.getProperty("program",0))));state.replaceState(t);if(int(t.getProperty("schema",1))<42)if(auto* par=state.getParameter("factoryBalance"))par->setValueNotifyingHost(0.f);if(int(t.getProperty("schema",1))<41)for(int k=0;k<4;++k)for(int o=0;o<5;++o)for(auto key:{"acousticExpression","acousticVibrato","acousticGlide"})if(auto* par=state.getParameter(oid(k,o,key)))par->setValueNotifyingHost(par->getDefaultValue());if(int(t.getProperty("schema",1))<40)for(int k=0;k<4;++k)for(int o=0;o<5;++o)for(auto key:{"acousticTrim","acousticDynamics"})if(auto* par=state.getParameter(oid(k,o,key)))par->setValueNotifyingHost(par->getDefaultValue());if(int(t.getProperty("schema",1))<39)for(auto key:{"userOutputGain","acousticOutputGain"})if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());if(int(t.getProperty("schema",1))<38)if(auto* par=state.getParameter("factoryOutputGain"))par->setValueNotifyingHost(par->getDefaultValue());if(int(t.getProperty("schema",1))<37)if(auto* par=state.getParameter("presetGain"))par->setValueNotifyingHost(par->getDefaultValue());if(int(t.getProperty("schema",1))<27)resetArpParameters();else if(int(t.getProperty("schema",1))<28){setArpValue("arpHostSync",0);for(int j=0;j<32;++j){setArpValue(arpId(j,"voices"),1);for(auto k:{"pitch2","pitch3","pitch4"})setArpValue(arpId(j,k),0);}}if(int(t.getProperty("schema",1))<29){for(int j=10;j<12;++j)if(auto* par=state.getParameter(arpGlobalKeys[j]))par->setValueNotifyingHost(par->getDefaultValue());for(int j=0;j<32;++j)for(int k=8;k<17;++k)if(auto* par=state.getParameter(arpId(j,arpStepKeys[k])))par->setValueNotifyingHost(par->getDefaultValue());}if(int(t.getProperty("schema",1))<22)resetFX();else if(int(t.getProperty("schema",1))<23)for(int k=0;k<5;++k)for(int j=0;j<8;++j)for(int i=9;i<12;++i)if(auto* par=state.getParameter(fxid(k,j,fxKeys[i])))par->setValueNotifyingHost(par->getDefaultValue());if(int(t.getProperty("schema",1))<24)for(int k=0;k<5;++k)for(int j=0;j<8;++j)for(int i=12;i<14;++i)if(auto* par=state.getParameter(fxid(k,j,fxKeys[i])))par->setValueNotifyingHost(par->getDefaultValue());if(int(t.getProperty("schema",1))<25)for(int k=0;k<5;++k)for(int j=0;j<8;++j)for(int i=14;i<17;++i)if(auto* par=state.getParameter(fxid(k,j,fxKeys[i])))par->setValueNotifyingHost(par->getDefaultValue());if(int(t.getProperty("schema",1))<26)for(int k=0;k<5;++k)for(int j=0;j<8;++j)if(auto* par=state.getParameter(fxid(k,j,"fftQuality")))par->setValueNotifyingHost(par->getDefaultValue());auto favPresets=t.getProperty("browserFavorites","").toString();for(int j=0;j<370;++j)browserFavorites[j].store(j<favPresets.length()&&favPresets[j]=='1');auto favFX=t.getProperty("fxFavorites","").toString();for(int j=0;j<cosmos::fxTypes;++j)fxFav[j].store(j<favFX.length()&&favFX[j]=='1');if(int(t.getProperty("schema",1))<21)for(auto key:qcKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());mutationEpoch.fetch_add(1);if(int(t.getProperty("schema",1))<20)for(auto key:mutationKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());clearSnapshots();{auto bank=t.getChildWithName("COSMOS_SNAPSHOTS");if(bank.isValid()){for(int j=0;j<std::min(16,bank.getNumChildren());++j){auto c=bank.getChild(j);int slot=int(c.getProperty("slot",-1));if(slot>=0&&slot<16)putSnapshot(slot,c.createCopy());}}}if(int(t.getProperty("schema",1))<19)for(auto key:snapshotKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());auto geom=t.getChildWithName("TRAJECTORY_GEOMETRY");auto tr=cosmos::factoryTrajectory(std::clamp(int(t.getProperty("trajFactory",0)),0,49));if(geom.isValid()&&geom.getNumChildren()>=2){tr.count=std::min(cosmos::trajectoryCapacity,geom.getNumChildren());tr.closed=bool(geom.getProperty("closed",true));tr.curve=bool(geom.getProperty("curve",false));for(int j=0;j<tr.count;++j){auto pt=geom.getChild(j);tr.x[j]=std::clamp(float(pt.getProperty("x",.5)),0.f,1.f);tr.y[j]=std::clamp(float(pt.getProperty("y",.5)),0.f,1.f);}}saveTrajectory(tr);trajectoryFactory.store(std::clamp(int(t.getProperty("trajFactory",0)),0,49));trajectoryClosed.store(bool(t.getProperty("trajClosed",true)));trajectoryCurve.store(bool(t.getProperty("trajCurve",false)));auto fav=t.getProperty("trajFav","").toString();for(int j=0;j<50;++j)trajectoryFav[j].store(j<fav.length()&&fav[j]=='1');if(int(t.getProperty("schema",1))<18)for(auto key:trajectoryKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());resetMotion();cosmos::MotionClip restored;auto mt=t.getChildWithName("NEXUS_MOTION");if(mt.isValid()){restored.duration=std::clamp(double(mt.getProperty("duration",4)),.01,128.);restored.sync=bool(mt.getProperty("sync",true));restored.count=std::min(cosmos::motionPoints,mt.getNumChildren());for(int j=0;j<restored.count;++j){auto pt=mt.getChild(j);restored.x[j]=std::clamp(float(pt.getProperty("x",.5)),0.f,1.f);restored.y[j]=std::clamp(float(pt.getProperty("y",.5)),0.f,1.f);}}publishMotion(restored);if(int(t.getProperty("schema",1))<17)for(auto key:motionKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());if(int(t.getProperty("schema",1))<16)for(auto key:morphKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());if(int(t.getProperty("schema",1))<15)for(auto key:nexusKeys)if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->getDefaultValue());if(int(t.getProperty("schema",1))<14)for(int i=0;i<cosmos::modEnvCount;++i)for(int j=0;j<50;++j)if(auto* par=state.getParameter(eid(i,freeKey(j).toRawUTF8())))par->setValueNotifyingHost(par->getDefaultValue());if(int(t.getProperty("schema",1))<13)for(int i=0;i<cosmos::matrixCount;++i)for(int j=9;j<14;++j)if(auto* par=state.getParameter(mid(i,matrixKeys[j])))par->setValueNotifyingHost(par->getDefaultValue());learnRow.store(-1);learnResult.store(-1);
      if(int(t.getProperty("schema",1))<12){for(int j=0;j<cosmos::matrixCount;++j)for(auto key:{"oscillator","curve","smoothing"})if(auto* par=state.getParameter(mid(j,key)))par->setValueNotifyingHost(par->getDefaultValue());for(int j=0;j<8;++j)if(auto* par=state.getParameter(macroId(j)))par->setValueNotifyingHost(0.f);}
      if(int(t.getProperty("schema",1))<11)for(int j=0;j<cosmos::matrixCount;++j)for(auto key:matrixKeys)if(auto* par=state.getParameter(mid(j,key)))par->setValueNotifyingHost(par->getDefaultValue());
      if(int(t.getProperty("schema",1))<10)for(int j=0;j<cosmos::modEnvCount;++j)for(auto key:envKeys)if(auto* par=state.getParameter(eid(j,key)))par->setValueNotifyingHost(par->getDefaultValue());
      if(int(t.getProperty("schema",1))<9)for(int j=0;j<cosmos::lfoCount;++j)for(auto key:{"polarity","mode"})if(auto* par=state.getParameter(lid(j,key)))par->setValueNotifyingHost(par->getDefaultValue());
      if(int(t.getProperty("schema",1))<8)for(int j=0;j<cosmos::lfoCount;++j)for(auto key:lfoKeys)if(auto* par=state.getParameter(lid(j,key)))par->setValueNotifyingHost(par->getDefaultValue());
      if(int(t.getProperty("schema",1))<7)for(int k=0;k<4;++k)for(auto key:filterModKeys)if(auto* par=state.getParameter(id(k,key)))par->setValueNotifyingHost(par->getDefaultValue());
      if(int(t.getProperty("schema",1))<6)for(int k=0;k<4;++k)if(auto* par=state.getParameter(id(k,"fAuto")))par->setValueNotifyingHost(0.f);
      if(int(t.getProperty("schema",1))<5)for(int k=0;k<4;++k){const char* fk[]={"fModel","f2Model","fRoute","fRes","fDrive","f2Cutoff","f2Res","f2Drive","fMix","fTrim"};for(auto key:fk)if(auto* par=state.getParameter(id(k,key)))par->setValueNotifyingHost(par->getDefaultValue());}
      for(int k=0;k<4;++k){
        auto path=t.getProperty(juce::Identifier("sample"+juce::String(k))).toString();
        {std::lock_guard<std::mutex> lock(sampleMutex);publishSample(samples[k],nullptr);samplePaths[k]=path;}
        if(path.isNotEmpty())loadSample(k,juce::File(path));
        auto tab=t.getProperty(juce::Identifier("table"+juce::String(k))).toString();
        {std::lock_guard<std::mutex> lock(sampleMutex);tables[k].store(nullptr);tablePaths[k]=tab;}
        if(tab.isNotEmpty())loadTable(k,juce::File(tab));
      }
      restoreOmnisources(t);
      restoreMulti(t);
    }}
  }
  bool qualifyMultiOutputRecovery(){
    juce::MemoryBlock before;getStateInformation(before);const auto originalLayout=getBusesLayout();
    const double originalRate=getSampleRate();const int originalBlock=getBlockSize();
    auto layout=originalLayout;layout.outputBuses.set(1,juce::AudioChannelSet::stereo());
    bool ok=setBusesLayout(layout);setCurrentProgram(0);
    ok=loadMultiPreset(1,0)&&ok;
    auto setParam=[&](const char* key,float value){if(auto* par=state.getParameter(key))par->setValueNotifyingHost(par->convertTo0to1(value));};
    for(int j=0;j<8;++j){auto& slot=multi[j];slot.enabled.store(j<2);slot.mute.store(false);slot.solo.store(false);slot.gain.store(1.f);slot.pan.store(0.f);slot.channel.store(j+1);slot.output.store(j==1?1:0);slot.arpPattern.store(-1);}
    multiOn.store(true);
    auto measure=[&](float masterLevel,float trim,int noteChannel,bool preview=false){
      setParam("master",masterLevel);setParam("userOutputGain",trim);releaseResources();
      // Host wrappers set these details before prepareToPlay. Calling prepareToPlay
      // alone leaves JUCE currentSampleRate at 0, so preview expires before rendering.
      setRateAndBufferSizeDetails(48000,128);prepareToPlay(48000,128);
      ok&=getSampleRate()==48000.&&getBlockSize()==128;
      {juce::AudioBuffer<float> warmup(4,128);juce::MidiBuffer empty;processBlock(warmup,empty);}
      if(preview)requestBrowserPreview(60);
      std::array<double,2> energy{};
      for(int block=0;block<40;++block){juce::AudioBuffer<float> audio(4,128);juce::MidiBuffer midi;if(!block&&!preview)midi.addEvent(juce::MidiMessage::noteOn(noteChannel,60,.75f),0);
        processBlock(audio,midi);for(int ch=0;ch<4;++ch)for(int i=0;i<128;++i){float v=audio.getSample(ch,i);ok&=std::isfinite(v)&&std::abs(v)<=1.f;energy[ch/2]+=double(v)*v;}}
      return energy;
    };
    auto main=measure(.7f,0.f,1),aux=measure(.7f,0.f,2);
    ok&=main[0]>1e-8&&main[1]<1e-10&&aux[1]>1e-8&&aux[0]<1e-10;
    auto louderMain=measure(.7f,6.f,1),louderAux=measure(.7f,6.f,2);
    ok&=louderMain[0]>main[0]*2.0&&louderAux[1]>aux[1]*2.0;
    auto silentMain=measure(0.f,6.f,1),silentAux=measure(0.f,6.f,2);
    ok&=silentMain[0]+silentMain[1]+silentAux[0]+silentAux[1]<1e-10;
    multi[0].gain.store(0.f);auto silentPart=measure(.7f,0.f,1),silentPreview=measure(.7f,0.f,1,true);
    ok&=silentPart[0]+silentPart[1]+silentPreview[0]+silentPreview[1]<1e-10;
    juce::MemoryBlock mutedMix;getStateInformation(mutedMix);multi[0].gain.store(1.f);setStateInformation(mutedMix.getData(),int(mutedMix.getSize()));ok&=multi[0].gain.load()==0.f&&multiOn.load();
    multiOn.store(false);auto single=measure(.7f,0.f,1),singlePreview=measure(.7f,0.f,1,true);
    ok&=single[0]>1e-8&&singlePreview[0]>1e-8&&multi[0].gain.load()==0.f;
    multiOn.store(true);multi[0].gain.store(1.f);auto recovered=measure(.7f,0.f,1,true);ok&=recovered[0]>1e-8;
#if defined(COSMOS_PRESET_QA)
    // Publish individual measured energies on both native runners, not just an aggregate verdict.
    const std::array<std::pair<const char*,std::array<double,2>>,11> cases{{
      {"main",main},{"aux",aux},{"boosted-main",louderMain},{"boosted-aux",louderAux},
      {"master-zero-main",silentMain},{"master-zero-aux",silentAux},{"part-zero-midi",silentPart},
      {"part-zero-preview",silentPreview},{"single-midi",single},{"single-preview",singlePreview},
      {"recovered-preview",recovered}
    }};
    for(const auto& item:cases)std::cout<<"MULTI OUTPUT RECOVERY,"<<item.first<<","<<item.second[0]<<","<<item.second[1]<<'\n';
    std::cout<<"MULTI output recovery: "<<(ok?"passed":"FAILED")<<" (render, state and routing checks before restoration)"<<std::endl;
#endif
    releaseResources();setStateInformation(before.getData(),int(before.getSize()));ok&=setBusesLayout(originalLayout);setRateAndBufferSizeDetails(originalRate,originalBlock);prepareToPlay(48000,128);timerCallback();
    juce::Logger::writeToLog(ok?"MULTI output recovery: MIDI, preview, unity fader, saved silence, global master and compensation on main/aux passed":"MULTI output recovery FAILED");
    return ok;
  }
  bool qualifyMulti(){
    juce::MemoryBlock before;getStateInformation(before);auto originalLayout=getBusesLayout();auto testLayout=originalLayout;testLayout.outputBuses.set(1,juce::AudioChannelSet::stereo());bool ok=setBusesLayout(testLayout);setCurrentProgram(0);prepareToPlay(48000,128);ok&=loadMultiPreset(1,21)&&loadMultiPreset(2,103);multiOn.store(true);multi[0].enabled.store(false);multi[1].channel.store(2);multi[1].output.store(1);multi[2].channel.store(3);multi[2].output.store(0);multi[1].gain.store(.65f);multi[1].pan.store(-.2f);writeMultiLayer(1,0,1,.37f);writeMultiLayer(1,0,4,4321.f);if(multi[1].loaded.load()&&multi[2].loaded.load()){const auto otherOsc=readMultiOsc(2,3,4,3);writeMultiOsc(1,3,4,3,7.f);writeMultiOsc(1,3,4,14,123.f);writeMultiOsc(1,3,4,4,3.f);ok&=readMultiOsc(2,3,4,3)==otherOsc;auto q=multi[1].voice->patch;applyMultiOsc(q.layer[3],*multi[1].voice,3);ok&=q.layer[3].osc[4].tune==7.f&&q.layer[3].osc[4].grain.size==123.f&&q.layer[3].osc[4].unison==3;}
    auto measure=[&](int ch){std::array<double,2> energy{};for(int block=0;block<24;++block){juce::AudioBuffer<float> audio(4,128);juce::MidiBuffer midi;if(block==0)midi.addEvent(juce::MidiMessage::noteOn(ch,60,.8f),0);if(block==12)midi.addEvent(juce::MidiMessage::allSoundOff(ch),0);processBlock(audio,midi);for(int k=0;k<4;++k)for(int i=0;i<128;++i){float sample=audio.getSample(k,i);ok&=std::isfinite(sample);energy[k/2]+=double(sample)*sample;}}return energy;};
    // Mute/solo are now ramped over 5 ms. Test silence after settling, without discarding the transition from the DSP path.
    auto settleMixer=[&](){for(int block=0;block<3;++block){juce::AudioBuffer<float> audio(4,128);juce::MidiBuffer midi;processBlock(audio,midi);for(int ch=0;ch<4;++ch)for(int i=0;i<128;++i)ok&=std::isfinite(audio.getSample(ch,i));}};
    if(ok){auto a=measure(2);ok&=a[1]>1e-8&&a[0]<1e-10;auto b=measure(3);ok&=b[0]>1e-8&&b[1]<1e-10;multi[1].mute.store(true);settleMixer();ok&=multiGainRamp[1][0].current==0&&multiGainRamp[1][1].current==0&&multiGainRamp[1][0].remaining==0&&multiGainRamp[1][1].remaining==0;auto c=measure(2);ok&=c[0]+c[1]<1e-10;multi[1].mute.store(false);multi[1].solo.store(true);settleMixer();ok&=multiGainRamp[2][0].current==0&&multiGainRamp[2][1].current==0&&multiGainRamp[2][0].remaining==0&&multiGainRamp[2][1].remaining==0;auto e=measure(3);ok&=e[0]+e[1]<1e-10;multi[1].solo.store(false);settleMixer();multi[1].arpPattern.store(0);auto arped=measure(2);ok&=arped[1]>1e-8&&arped[0]<1e-10;multi[1].arpSync.store(true);writeMultiArpLength(1,32);writeMultiArpStep(1,0,3,7);writeMultiArpStep(1,31,4,.25f);writeMultiArpStep(1,31,5,3);writeMultiArpStep(1,0,6,3);writeMultiArpStep(1,0,7,4);writeMultiArpStep(1,0,8,7);writeMultiArpStep(1,0,10,1);writeMultiArpStep(1,0,11,.5f);writeMultiArpStep(1,0,14,.25f);writeMultiGroove(1,false,2);writeMultiGroove(1,true,.5f);auto edited=multiArpConfig(multi[1],0,true);ok&=edited.length==32&&edited.steps[0].pitch==7&&edited.steps[31].probability==.25f&&edited.steps[31].ratchet==3&&edited.steps[0].voices==3&&edited.steps[0].extra[0]==4&&edited.steps[0].extra[1]==7&&edited.steps[0].independent&&edited.steps[0].extraVelocity[0]==.5f&&edited.steps[0].extraGate[0]==.25f&&edited.groove==2&&edited.grooveAmount==.5f&&readMultiArpStep(2,0,3)!=7;auto audible=measure(2);ok&=audible[1]>1.e-8&&audible[0]<1.e-10&&multi[1].voice->arp.config.steps[0].pitch==7;}
    for(int part:{1,2})for(int slot=0;slot<8;++slot){auto f=readMultiFx(part,slot);ok&=f.type==0&&!f.enabled;}
    cosmos::FxParams testFx;testFx.type=79;testFx.enabled=true;testFx.mix=0;testFx.fftQuality=0;ok&=writeMultiFx(1,0,testFx);timerCallback();ok&=multiExtraLatency.load()==512&&getLatencySamples()==512;auto f=readMultiFx(1,0);ok&=f.enabled&&f.type==79&&f.mix==0;testFx.enabled=false;ok&=writeMultiFx(1,1,testFx);ok&=readMultiFx(2,0).type==0;
    juce::MemoryBlock saved;getStateInformation(saved);multi[1].gain.store(0);multiOn.store(false);setStateInformation(saved.getData(),int(saved.getSize()));ok&=multiOn.load()&&multi[1].loaded.load()&&multi[1].preset.load()==21&&multi[2].preset.load()==103&&multi[1].channel.load()==2&&multi[1].output.load()==1&&std::abs(multi[1].gain.load()-.65f)<.001f&&std::abs(multi[1].pan.load()+.2f)<.001f&&std::abs(readMultiLayer(1,0,1)-.37f)<.001f&&std::abs(readMultiLayer(1,0,4)-4321.f)<.01f&&multi[1].arpPattern.load()==0&&multi[1].arpSync.load()&&readMultiFx(1,0).type==79&&readMultiFx(1,0).enabled&&multiExtraLatency.load()==512&&readMultiOsc(1,3,4,3)==7.f&&readMultiOsc(1,3,4,14)==123.f&&readMultiOsc(1,3,4,4)==3.f&&readMultiArpLength(1)==32&&readMultiArpStep(1,0,3)==7&&readMultiArpStep(1,31,4)==.25f&&readMultiArpStep(1,31,5)==3&&readMultiArpStep(1,0,6)==3&&readMultiArpStep(1,0,7)==4&&readMultiArpStep(1,0,11)==.5f&&readMultiArpStep(1,0,14)==.25f&&readMultiGroove(1,false)==2&&readMultiGroove(1,true)==.5f;
    setStateInformation(before.getData(),int(before.getSize()));setBusesLayout(originalLayout);timerCallback();juce::Logger::writeToLog(ok?"MULTI independent MIDI, stereo buses, mute/solo and state: passed":"MULTI processor qualification FAILED");return ok;
  }
  // Actual processor callback qualification, independent of the offline engine benchmarks.
  static std::uint64_t multiResidentBytes(){
#if defined(COSMOS_PRESET_QA) && JUCE_MAC
    mach_task_basic_info_data_t info{};mach_msg_type_number_t count=MACH_TASK_BASIC_INFO_COUNT;
    if(task_info(mach_task_self(),MACH_TASK_BASIC_INFO,reinterpret_cast<task_info_t>(&info),&count)==KERN_SUCCESS)return std::uint64_t(info.resident_size);
#elif defined(COSMOS_PRESET_QA) && JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS info{};info.cb=sizeof(info);if(GetProcessMemoryInfo(GetCurrentProcess(),&info,sizeof(info)))return std::uint64_t(info.WorkingSetSize);
#endif
    return 0;
  }
  bool qualifyMultiParallel(){
#if defined(COSMOS_PRESET_QA)
    juce::MemoryBlock before;getStateInformation(before);const auto originalLayout=getBusesLayout();auto target=originalLayout;
    for(int j=0;j<8;++j)target.outputBuses.set(j,juce::AudioChannelSet::stereo());bool ok=setBusesLayout(target);
    MultiOfflinePool pool;juce::String csv="parts,rate,frames,blocks,serial_mean_pct,adaptive_mean_pct,serial_misses,adaptive_misses,max_sample_error,finite,parallel_selected,serial_p95_pct,adaptive_p95_pct,serial_max_pct,adaptive_max_pct\n";
    if(ok){setCurrentProgram(0);prepareToPlay(48000,128);for(int j=1;j<8;++j)ok=loadMultiPreset(j,j)&&ok;for(int j=0;j<8;++j){auto& slot=multi[j];slot.channel.store(j+1);slot.output.store(j);slot.gain.store(.5f);slot.pan.store(0);slot.mute.store(false);slot.solo.store(false);slot.arpPattern.store(-1);}multiOn.store(true);
      constexpr int blocks=512;
      for(double rate:{44100.,48000.,96000.,192000.})for(int frames:{32,64,128,256,512})for(int parts:{1,4,8}){
        if(!ok)break;std::vector<float> reference(size_t(blocks)*16*frames);std::array<double,2> sums{};std::array<std::array<double,blocks>,2> timings{};std::array<int,2> misses{};float error=0;bool finite=true;std::array<double,8> energy{};
        unsigned dispatches=0;for(int mode=0;mode<2;++mode){prepareToPlay(rate,frames);for(int j=0;j<8;++j)multi[j].enabled.store(j<parts);multiOfflineDispatches=0;multiOfflinePool=mode?&pool:nullptr;juce::AudioBuffer<float> audio(16,frames);juce::MidiBuffer midi;midi.ensureSize(4096);
          for(int block=0;block<blocks;++block){midi.clear();if(block==0)for(int j=0;j<parts;++j)midi.addEvent(juce::MidiMessage::noteOn(j+1,60+j,.65f),j);if(block==blocks-16)for(int j=0;j<parts;++j)midi.addEvent(juce::MidiMessage::allSoundOff(j+1),j);double start=juce::Time::getMillisecondCounterHiRes();processBlock(audio,midi);double pct=(juce::Time::getMillisecondCounterHiRes()-start)*rate/(10.*frames);sums[mode]+=pct;timings[mode][block]=pct;misses[mode]+=pct>100.;for(int ch=0;ch<16;++ch)for(int i=0;i<frames;++i){float v=audio.getSample(ch,i);finite&=std::isfinite(v);size_t index=(size_t(block)*16+ch)*frames+i;if(mode==0){reference[index]=v;energy[ch/2]+=double(v)*v;}else error=std::max(error,std::abs(v-reference[index]));}}
          if(mode==0)ok&=multiOfflineDispatches==0;else dispatches=multiOfflineDispatches;multiOfflinePool=nullptr;
        }
        ok&=dispatches==unsigned(frames>=512&&parts>=8?blocks:0);bool routing=true;for(int j=0;j<8;++j)routing&=j<parts?energy[j]>1.e-8:energy[j]<1.e-10;ok&=finite&&routing&&error<1.e-5f;
        for(auto& t:timings)std::sort(t.begin(),t.end());csv<<parts<<","<<int(rate)<<","<<frames<<","<<blocks<<","<<sums[0]/blocks<<","<<sums[1]/blocks<<","<<misses[0]<<","<<misses[1]<<","<<error<<","<<int(finite)<<","<<int(dispatches>0)<<","<<timings[0][(blocks*95+99)/100-1]<<","<<timings[1][(blocks*95+99)/100-1]<<","<<timings[0].back()<<","<<timings[1].back()<<"\n";
      }
    }
    multiOfflinePool=nullptr;juce::Logger::writeToLog("MULTI offline serial/adaptive comparison:\n"+csv);bool report=juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-multi-parallel.csv").replaceWithText(csv);setStateInformation(before.getData(),int(before.getSize()));bool restored=setBusesLayout(originalLayout);timerCallback();return ok&&report&&restored;
#else
    return true;
#endif
  }
  bool qualifyMultiPerformance(){
    juce::MemoryBlock before;getStateInformation(before);const auto originalLayout=getBusesLayout();auto target=originalLayout;
    for(int j=0;j<8;++j)target.outputBuses.set(j,juce::AudioChannelSet::stereo());
    bool ok=setBusesLayout(target);
    constexpr int frames=128, blocks=8192;constexpr double rate=48000.;
    const auto baselineBytes=multiResidentBytes();
    juce::String csv="active_parts,sample_rate,block_size,blocks,mean_budget_pct,p95_budget_pct,max_budget_pct,deadline_misses,finite,all_active_buses_audible,inactive_buses_silent,rss_baseline_bytes,rss_loaded_bytes,rss_before_render_bytes,rss_after_render_bytes\n";
    if(ok){
      setCurrentProgram(0);prepareToPlay(rate,frames);
      for(int j=1;j<8;++j)ok=loadMultiPreset(j,j)&&ok;
      for(int j=0;j<8;++j){auto& slot=multi[j];slot.channel.store(j+1);slot.output.store(j);slot.gain.store(.5f);slot.pan.store(0);slot.mute.store(false);slot.solo.store(false);slot.arpPattern.store(-1);}
      multiOn.store(true);const auto loadedBytes=multiResidentBytes();
      if(ok)for(int count:{1,4,8}){
        prepareToPlay(rate,frames);
        for(int j=0;j<8;++j)multi[j].enabled.store(j<count);
        juce::AudioBuffer<float> audio(16,frames);juce::MidiBuffer midi;midi.ensureSize(4096);
        std::array<double,8> energy{};std::vector<double> times(blocks);bool finite=true;int misses=0;double sum=0;
        const auto beforeRenderBytes=multiResidentBytes();
        for(int block=0;block<blocks;++block){
          midi.clear();
          // Deterministic edits between callbacks, without claiming concurrent realtime certification.
          if(block>0&&block%64==0)for(int j=1;j<count;++j){writeMultiLayer(j,0,1,.4f+.1f*float((block/64)%3));writeMultiOsc(j,0,0,7,float((block/64)%5)*.2f);}
          if(block==0)for(int j=0;j<count;++j)midi.addEvent(juce::MidiMessage::noteOn(j+1,60+j,.65f),j);
          if(block==blocks-32)for(int j=0;j<count;++j)midi.addEvent(juce::MidiMessage::allSoundOff(j+1),j);
          const double start=juce::Time::getMillisecondCounterHiRes();
          processBlock(audio,midi);
          const double budget=(juce::Time::getMillisecondCounterHiRes()-start)*rate/(10.*frames);
          times[block]=budget;sum+=budget;misses+=budget>100.;
          for(int ch=0;ch<16;++ch)for(int i=0;i<frames;++i){const float x=audio.getSample(ch,i);finite&=std::isfinite(x);energy[ch/2]+=double(x)*x;}
        }
        const auto afterRenderBytes=multiResidentBytes();
        bool active=true,inactive=true;
        for(int j=0;j<8;++j)if(j<count)active&=energy[j]>1.e-8;else inactive&=energy[j]<1.e-10;
        std::sort(times.begin(),times.end());ok=ok&&finite&&active&&inactive;
        csv<<count<<","<<int(rate)<<","<<frames<<","<<blocks<<","<<sum/blocks<<","<<times[(blocks*95+99)/100-1]<<","<<times.back()<<","<<misses<<","<<int(finite)<<","<<int(active)<<","<<int(inactive)<<","<<juce::String(juce::int64(baselineBytes))<<","<<juce::String(juce::int64(loadedBytes))<<","<<juce::String(juce::int64(beforeRenderBytes))<<","<<juce::String(juce::int64(afterRenderBytes))<<"\n";
      }
      if(ok){
        juce::MemoryBlock multiState;getStateInformation(multiState);
        for(auto& slot:multi)slot.enabled.store(false);
        setStateInformation(multiState.getData(),int(multiState.getSize()));
        ok=multiOn.load();
        for(int j=0;j<8;++j)ok=ok&&multi[j].enabled.load()&&multi[j].loaded.load()&&multi[j].channel.load()==j+1&&multi[j].output.load()==j&&(j==0||multi[j].preset.load()==j);
      }
    }
    juce::Logger::writeToLog("MULTI measured callback budget / process resident memory (bytes):\n"+csv);
    const bool report=juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-multi-performance.csv").replaceWithText(csv);
    setStateInformation(before.getData(),int(before.getSize()));const bool restored=setBusesLayout(originalLayout);timerCallback();
    juce::Logger::writeToLog(ok&&report&&restored?"MULTI 1/4/8-part callback, routing and state qualification passed":"MULTI performance qualification FAILED");
    return ok&&report&&restored;
  }
  bool hasEditor()const override{return true;} juce::AudioProcessorEditor* createEditor()override;
};
const auto cyan=juce::Colour(0xff64cbe9), ink=juce::Colour(0xff101722), panel=juce::Colour(0xff202b3a), light=juce::Colour(0xffd9e7f3);
class Theme:public juce::LookAndFeel_V4{
public:
  Theme(){setColour(juce::Slider::textBoxTextColourId,light);setColour(juce::Slider::textBoxBackgroundColourId,ink);setColour(juce::Slider::textBoxOutlineColourId,panel);setColour(juce::TextButton::buttonColourId,panel);setColour(juce::TextButton::buttonOnColourId,juce::Colour(0xff326181));setColour(juce::TextButton::textColourOffId,light);setColour(juce::TextButton::textColourOnId,juce::Colours::white);setColour(juce::ComboBox::backgroundColourId,panel);setColour(juce::PopupMenu::backgroundColourId,juce::Colour(0xff141e2b));setColour(juce::PopupMenu::textColourId,light);setColour(juce::PopupMenu::highlightedBackgroundColourId,juce::Colour(0xff28536a));setColour(juce::PopupMenu::highlightedTextColourId,juce::Colours::white);setColour(juce::ComboBox::textColourId,light);setColour(juce::ToggleButton::textColourId,light);setColour(juce::ListBox::backgroundColourId,ink);}
  juce::Font getPopupMenuFont() override { return juce::Font(juce::FontOptions(15.f)); }
  void drawPopupMenuBackground(juce::Graphics& g,int w,int h) override {
    g.fillAll(juce::Colour(0xff141e2b));g.setColour(juce::Colour(0xff40566b));g.drawRect(0,0,w,h,1);
  }
  void getIdealPopupMenuItemSize(const juce::String& text,bool separator,int standardHeight,int& w,int& h) override {
    juce::LookAndFeel_V4::getIdealPopupMenuItemSize(text,separator,standardHeight,w,h);
    if(!separator){h=std::max(h,32);w+=24;}
  }
  void drawPopupMenuItem(juce::Graphics& g,const juce::Rectangle<int>& area,bool separator,bool active,bool highlighted,bool ticked,bool submenu,const juce::String& text,const juce::String& shortcut,const juce::Drawable* icon,const juce::Colour* textColour) override {
    auto r=area.reduced(5,2);
    if(separator){g.setColour(juce::Colour(0xff34485d));g.drawHorizontalLine(area.getCentreY(),float(area.getX()+14),float(area.getRight()-14));return;}
    if(active&&highlighted){g.setColour(juce::Colour(0xff28485c));g.fillRoundedRectangle(r.toFloat(),5.f);}
    if(ticked){g.setColour(cyan.withAlpha(active?1.f:.4f));g.fillRoundedRectangle(float(r.getX()),float(r.getY()+4),3.f,float(std::max(1,r.getHeight()-8)),1.5f);}
    auto content=r.reduced(9,0);auto leading=content.removeFromLeft(22);
    if(icon)icon->drawWithin(g,leading.toFloat().reduced(3),juce::RectanglePlacement::centred,active?1.f:.4f);
    else if(ticked){juce::Path check;float x=float(leading.getCentreX()),y=float(leading.getCentreY());check.startNewSubPath(x-5,y);check.lineTo(x-1,y+4);check.lineTo(x+6,y-4);g.setColour(cyan);g.strokePath(check,juce::PathStrokeType(1.7f));}
    auto trailing=content.removeFromRight(18);
    if(submenu){juce::Path arrow;float x=float(trailing.getCentreX()),y=float(trailing.getCentreY());arrow.startNewSubPath(x-3,y-5);arrow.lineTo(x+2,y);arrow.lineTo(x-3,y+5);g.setColour(light.withAlpha(active?1.f:.4f));g.strokePath(arrow,juce::PathStrokeType(1.5f));}
    g.setFont(getPopupMenuFont());g.setColour((textColour?*textColour:light).withMultipliedAlpha(active?1.f:.45f));
    if(shortcut.isNotEmpty()){auto keys=content.removeFromRight(std::min(content.getWidth()/2,juce::roundToInt(g.getCurrentFont().getStringWidthFloat(shortcut))+12));g.drawFittedText(shortcut,keys,juce::Justification::centredRight,1);}
    g.drawFittedText(text,content,juce::Justification::centredLeft,1);
  }
  void drawPopupMenuSectionHeader(juce::Graphics& g,const juce::Rectangle<int>& area,const juce::String& text) override {
    g.setColour(cyan.withAlpha(.85f));g.setFont(juce::Font(juce::FontOptions(13.f,juce::Font::bold)));g.drawFittedText(text,area.reduced(14,0),juce::Justification::centredLeft,1);
  }
  void drawComboBox(juce::Graphics& g,int w,int h,bool down,int,int,int,int,juce::ComboBox& box) override {
    auto r=juce::Rectangle<float>(0,0,float(w),float(h)).reduced(.75f);
    g.setColour(juce::Colour(down?0xff253b4e:0xff182635));g.fillRoundedRectangle(r,5.f);
    g.setColour(box.hasKeyboardFocus(true)?cyan:juce::Colour(0xff40566b));g.drawRoundedRectangle(r,5.f,1.f);
    juce::Path arrow;float x=float(w)-14.f,y=float(h)*.5f;arrow.startNewSubPath(x-4,y-2);arrow.lineTo(x,y+2);arrow.lineTo(x+4,y-2);
    g.setColour(box.isEnabled()?cyan:light.withAlpha(.4f));g.strokePath(arrow,juce::PathStrokeType(1.6f));
  }
  void drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float pos,float start,float end,juce::Slider& slider)override{
    auto rect=juce::Rectangle<float>(float(x),float(y),float(w),float(h)).reduced(12);
    float r=std::min(rect.getWidth(),rect.getHeight())*.43f;auto c=rect.getCentre();auto knob=juce::Rectangle<float>(2*r,2*r).withCentre(c);
    g.setColour(juce::Colour(0xff0b1119));g.fillEllipse(knob.expanded(5));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff53677f),c.x,c.y-r,juce::Colour(0xff192331),c.x,c.y+r,false));g.fillEllipse(knob);
    g.setColour(juce::Colour(0xff72859b));g.drawEllipse(knob,1.f);
    juce::Path arc;arc.addCentredArc(c.x,c.y,r+5,r+5,0,start,start+pos*(end-start),true);juce::Path track;track.addCentredArc(c.x,c.y,r+5,r+5,0,start,end,true);g.setColour(juce::Colour(0xff34485d));g.strokePath(track,juce::PathStrokeType(2.5f));g.setColour(cyan.withAlpha(.18f));g.strokePath(arc,juce::PathStrokeType(6.f));g.setColour(cyan);g.strokePath(arc,juce::PathStrokeType(2.5f));
    if(bool(slider.getProperties().getWithDefault("modAssigned",false))){float v=float(slider.getProperties().getWithDefault("modValue",0.f));float target=std::clamp(pos+v*.25f,0.f,1.f);juce::Path mod;mod.addCentredArc(c.x,c.y,r+9,r+9,0,start+std::min(pos,target)*(end-start),start+std::max(pos,target)*(end-start)+.015f,true);g.setColour(juce::Colour(0xff5de0bb));g.strokePath(mod,juce::PathStrokeType(2.f));g.setColour(juce::Colour(0xff5de0bb).withAlpha(.6f));g.drawEllipse(knob.expanded(9),.7f);g.setColour(cyan);}
    float a=start+pos*(end-start);g.drawLine(c.x+std::sin(a)*r*.45f,c.y-std::cos(a)*r*.45f,c.x+std::sin(a)*r*.83f,c.y-std::cos(a)*r*.83f,2.5f);
  }
};
class WavePreview final:public juce::Component{
  cosmos::OscParams osc;std::array<float,2048> samplePoints{};bool sampleAvailable=false,acousticPreview=false;float acousticPeak=0;std::array<float,16> grains{};int dragging=0;
public:
  std::function<void(int,float,bool,bool)> onLoopEdit;
  void mouseDown(const juce::MouseEvent& e)override{
    if(osc.mode!=cosmos::OscMode::granular||!sampleAvailable||!onLoopEdit)return;
    float q=juce::jlimit(0.f,1.f,float(e.x)/std::max(1,getWidth()-1));
    dragging=std::abs(q-osc.grain.loopStart)<=std::abs(q-osc.grain.loopEnd)?1:2;
    onLoopEdit(dragging,q,true,false);
  }
  void mouseDrag(const juce::MouseEvent& e)override{if(dragging&&onLoopEdit)onLoopEdit(dragging,juce::jlimit(0.f,1.f,float(e.x)/std::max(1,getWidth()-1)),false,false);}
  void mouseUp(const juce::MouseEvent& e)override{if(dragging&&onLoopEdit)onLoopEdit(dragging,juce::jlimit(0.f,1.f,float(e.x)/std::max(1,getWidth()-1)),false,true);dragging=0;}
  void update(cosmos::OscParams o,const std::array<float,2048>& points,bool available,std::array<float,16> positions,bool acoustic=false,float peak=0){acousticPeak=peak;osc=o;samplePoints=points;sampleAvailable=available;acousticPreview=acoustic;grains=positions;repaint();}
  void paint(juce::Graphics& g)override{
    g.fillAll(ink);g.setColour(juce::Colour(0xff35495e));g.drawRect(getLocalBounds());
    const float mid=getHeight()*.5f;g.drawHorizontalLine(int(mid),0,float(getWidth()));
    juce::Path path;
    for(int i=0;i<getWidth();++i){
      double phase=double(i)/std::max(1,getWidth()-1);float y=0;
      switch(osc.mode){
        case cosmos::OscMode::wavetable:y=cosmos::readTable(osc,phase,1./2048);break;
        case cosmos::OscMode::fm:y=float(std::sin(2*cosmos::pi*phase+6*osc.depth*std::sin(2*cosmos::pi*phase*osc.ratio)));break;
        case cosmos::OscMode::am:y=cosmos::oscillator(osc.wave,phase,1./2048)*(1-osc.depth*.5f+osc.depth*.5f*float(std::sin(2*cosmos::pi*phase*osc.ratio)));break;
        case cosmos::OscMode::granular:
        case cosmos::OscMode::sample:{double at=phase*double(samplePoints.size()-1);auto i0=std::min(size_t(at),samplePoints.size()-1),i1=std::min(i0+1,samplePoints.size()-1);y=sampleAvailable?std::lerp(samplePoints[i0],samplePoints[i1],float(at-i0)):0;break;}
        default:y=cosmos::oscillator(osc.wave,phase,1./2048);break;
      }
      if(!acousticPreview&&osc.ring)y*=float(std::sin(2*cosmos::pi*phase*osc.ratio));
      if(!acousticPreview&&osc.drive>0){float d=1+12*osc.drive;y=std::tanh(d*y)/std::tanh(d);}
      float py=mid-y*mid*.85f;
      if(i==0)path.startNewSubPath(float(i),py);else path.lineTo(float(i),py);
    }
    g.setColour(cyan);
    if(acousticPreview&&sampleAvailable){for(int i=0;i<getWidth();++i){auto at=std::min(samplePoints.size()-1,size_t(i)*samplePoints.size()/std::max(1,getWidth()));float a=std::abs(samplePoints[at])*mid*.85f;g.drawVerticalLine(i,mid-a,mid+a);}}
    else g.strokePath(path,juce::PathStrokeType(1.5f));
    if(acousticPreview){g.setColour(ink.withAlpha(.85f));g.fillRect(3,2,112,13);g.setColour(juce::Colours::lightgrey);g.setFont(10.f);g.drawText(sampleAvailable?juce::String::fromUTF8("PCM intégral (aperçu)"):juce::String("PCM indisponible"),4,2,110,13,juce::Justification::centredLeft);if(getWidth()>250){const auto db=juce::Decibels::gainToDecibels(acousticPeak,-60.f);g.setColour(ink);g.fillRect(getWidth()-125,2,122,13);g.setColour(cyan);g.fillRect(getWidth()-125,13,int(122*std::clamp((db+60.f)/60.f,0.f,1.f)),2);g.setColour(juce::Colours::lightgrey);g.drawText("Pic voix "+juce::String(db,1)+" dBFS",getWidth()-125,2,122,12,juce::Justification::centredRight);}}
    if(osc.mode==cosmos::OscMode::granular){
      g.setColour(juce::Colour(0xff456fa0).withAlpha(.22f));
      float lo=osc.grain.loopStart*getWidth(),hi=osc.grain.loopEnd*getWidth();
      g.fillRect(lo,0.f,std::max(0.f,hi-lo),float(getHeight()));
      g.setColour(juce::Colour(0xfff0bc75));g.drawVerticalLine(int(lo),0,float(getHeight()));g.drawVerticalLine(std::min(getWidth()-1,int(hi)),0,float(getHeight()));
      g.fillRect(int(lo),0,7,12);g.fillRect(std::max(0,int(hi)-7),0,7,12);
      g.setColour(juce::Colour(0xff80e7be));for(float x:grains)if(x>=0&&x<=1)g.drawVerticalLine(int(x*(getWidth()-1)),0,float(getHeight()));
    }
  }
};
class FilterResponse final:public juce::Component{
    std::array<std::array<float,96>,2> curves{};
    std::array<cosmos::FilterParams,2> prior{};double rate=0;
    int dragging=-1;
    float frequencyAt(int x)const{double q=std::clamp((x-12.)/std::max(1.,getWidth()-24.),0.,1.);return float(20*std::pow(std::min(20000.,std::max(8000.,rate)*.45)/20.,q));}
public:
    std::function<void(int,float,bool,bool)> onCutoff;
    void mouseDown(const juce::MouseEvent& e)override{dragging=e.mods.isShiftDown()?1:0;if(onCutoff)onCutoff(dragging,frequencyAt(e.x),true,false);}
    void mouseDrag(const juce::MouseEvent& e)override{if(dragging>=0&&onCutoff)onCutoff(dragging,frequencyAt(e.x),false,false);}
    void mouseUp(const juce::MouseEvent& e)override{if(dragging>=0&&onCutoff)onCutoff(dragging,frequencyAt(e.x),false,true);dragging=-1;}
    void update(cosmos::FilterParams a,cosmos::FilterParams b,double sr){
      sr=std::max(8000.,sr);std::array<cosmos::FilterParams,2> next{a,b};
      auto same=[](auto x,auto y){return x.model==y.model&&x.cutoff==y.cutoff&&x.resonance==y.resonance&&x.drive==y.drive&&x.autoGain==y.autoGain&&x.morph==y.morph;};
      if(rate==sr&&same(next[0],prior[0])&&same(next[1],prior[1]))return;
      rate=sr;prior=next;
      for(int k=0;k<2;++k){
        cosmos::FilterState st;cosmos::FilterPlan plan(next[k],sr);
        std::array<float,4096> impulse{};
        constexpr float amplitude=.0001f;
        for(int i=0;i<int(impulse.size());++i)impulse[i]=st.tick(i==0?amplitude:0.f,plan)/amplitude;
        for(int j=0;j<96;++j){
          double hz=20*std::pow(std::min(20000.,sr*.45)/20.,j/95.);
          double w=2*cosmos::pi*hz/sr,c=std::cos(w),s=std::sin(w),cr=1,ci=0,re=0,im=0;
          for(float x:impulse){re+=x*cr;im+=x*ci;double z=cr*c-ci*s;ci=ci*c+cr*s;cr=z;}
          curves[k][j]=float(std::clamp(20*std::log10(std::max(1e-8,std::hypot(re,im))),-60.,24.));
        }
      }
      repaint();
    }
    void paint(juce::Graphics& g)override{
      g.fillAll(juce::Colour(0xff0b131e));g.setColour(juce::Colour(0xff40566f));g.drawRect(getLocalBounds());
      g.setFont(11);g.setColour(light);g.drawText(getWidth()<400?juce::String::fromUTF8("Réponse A / B"):juce::String::fromUTF8("Réponse impulsionnelle — glisser : A / Maj + glisser : B"),12,2,getWidth()-24,17,juce::Justification::centredLeft);
      auto bounds=getLocalBounds().toFloat().reduced(12);bounds.removeFromTop(14);bounds.removeFromBottom(14);
      auto y=[&](float db){return bounds.getY()+(24-db)/84*bounds.getHeight();};
      for(int db:{0,-12,-24,-36,-48,-60}){g.setColour(juce::Colour(0xff2d4053));g.drawHorizontalLine(int(y(float(db))),bounds.getX(),bounds.getRight());}
      for(double hz:{20.,100.,1000.,10000.,20000.}){
        double maximum=std::min(20000.,std::max(8000.,rate)*.45);if(hz>maximum)continue;
        float x=bounds.getX()+bounds.getWidth()*float(std::log(hz/20)/std::log(maximum/20));
        g.setColour(juce::Colour(0xff304559));g.drawVerticalLine(int(x),bounds.getY(),bounds.getBottom());
        g.setColour(juce::Colour(0xff9ab6ce));g.setFont(10);g.drawText(hz>=1000?juce::String(int(hz/1000))+"k":juce::String(int(hz)),juce::jlimit(0,std::max(0,getWidth()-36),int(x)-18),int(bounds.getBottom())+1,36,12,juce::Justification::centred);
      }
      for(int k=0;k<2;++k){juce::Path path;for(int i=0;i<96;++i){float x=bounds.getX()+bounds.getWidth()*i/95.f;if(i==0)path.startNewSubPath(x,y(curves[k][i]));else path.lineTo(x,y(curves[k][i]));}g.setColour(k==0?cyan:juce::Colour(0xffe5b16d));g.strokePath(path,juce::PathStrokeType(1.7f));}
    }
};
class LfoOverview final:public juce::Component{
  std::array<cosmos::LfoParams,cosmos::lfoCount> values{};int selected=0;std::array<float,8> phases{};
public:
  void update(const std::array<cosmos::LfoParams,cosmos::lfoCount>& p,int index,const std::array<float,8>& phase){bool changed=selected!=index||phases!=phase;for(int j=0;j<8;++j)changed|=values[j].shape!=p[j].shape||values[j].phase!=p[j].phase||values[j].polarity!=p[j].polarity;if(changed){values=p;selected=index;phases=phase;repaint();}}
  void paint(juce::Graphics& g)override{
    float w=getWidth()/8.f;
    for(int k=0;k<8;++k){auto area=juce::Rectangle<float>(k*w,0,w, float(getHeight())).reduced(3);g.setColour(juce::Colour(0xff101b29));g.fillRoundedRectangle(area,5);g.setColour(k==selected?cyan:juce::Colour(0xff40566f));g.drawRoundedRectangle(area,5,1);
      auto graph=area.reduced(5);graph.removeFromTop(15);graph.removeFromBottom(4);g.setFont(11);g.drawText("LFO "+juce::String(k+1),area.toNearestInt().removeFromTop(15),juce::Justification::centred);
      juce::Path path;for(int j=0;j<=96;++j){float x=graph.getX()+j*graph.getWidth()/96;auto v=values[k];v.depth=1;float y=graph.getCentreY()-cosmos::lfoAt(v,j/96.)*graph.getHeight()*.44f;if(j==0)path.startNewSubPath(x,y);else path.lineTo(x,y);}g.strokePath(path,juce::PathStrokeType(1.3f));if(phases[k]>=0){g.setColour(juce::Colour(0xff5de0bb));g.drawVerticalLine(int(graph.getX()+phases[k]*graph.getWidth()),graph.getY(),graph.getBottom());}}
  }
};
class ModEnvelopeView final:public juce::Component{
    cosmos::ModEnvParams p{};int handle=-1;
    std::array<juce::Point<float>,6> points{};int count=0,sustainIndex=0,segmentIndex=-1;
    void geometry(){
      count=0;segmentIndex=-1;auto b=getLocalBounds().toFloat().reduced(12);
      float total=p.attack+p.decay+p.release+(p.mode?p.hold:0)+(p.mode==2?p.segmentTime:0);
      float x=b.getX(),scale=(b.getWidth()*.82f)/std::max(.001f,total);
      auto node=[&](float dt,float level){x+=dt*scale;points[count++]={x,b.getBottom()-level*b.getHeight()};};
      node(0,0);node(p.attack,1);if(p.mode)node(p.hold,1);
      if(p.mode==2){segmentIndex=count;node(p.segmentTime,p.segmentLevel);}
      sustainIndex=count;node(p.decay,p.sustain);node(p.release,0);
    }
    float valueAt(float y)const{auto b=getLocalBounds().toFloat().reduced(12);return std::clamp((b.getBottom()-y)/std::max(1.f,b.getHeight()),0.f,1.f);}
public:
    std::function<void(int,float,bool,bool)> onEdit;
    void update(cosmos::ModEnvParams value){p=value;geometry();repaint();}
    void mouseDown(const juce::MouseEvent& e)override{geometry();handle=(segmentIndex>=0&&std::abs(e.position.x-points[segmentIndex].x)<std::abs(e.position.x-points[sustainIndex].x))?1:0;if(onEdit)onEdit(handle,valueAt(e.position.y),true,false);}
    void mouseDrag(const juce::MouseEvent& e)override{if(handle>=0&&onEdit)onEdit(handle,valueAt(e.position.y),false,false);}
    void mouseUp(const juce::MouseEvent& e)override{if(handle>=0&&onEdit)onEdit(handle,valueAt(e.position.y),false,true);handle=-1;}
    void paint(juce::Graphics& g)override{
      geometry();g.fillAll(juce::Colour(0xff0b131e));g.setColour(juce::Colour(0xff40566f));g.drawRect(getLocalBounds());
      auto b=getLocalBounds().toFloat().reduced(12);g.setColour(juce::Colour(0xff2f4456));for(int i=0;i<=4;++i)g.drawHorizontalLine(int(b.getY()+b.getHeight()*i/4),b.getX(),b.getRight());
      juce::Path path;path.startNewSubPath(points[0]);for(int i=1;i<count;++i)for(int j=1;j<=32;++j){float t=j/32.f;path.lineTo(std::lerp(points[i-1].x,points[i].x,t),std::lerp(points[i-1].y,points[i].y,cosmos::envelopeCurve(t,p.curve)));}
      g.setColour(cyan);g.strokePath(path,juce::PathStrokeType(1.7f));
      for(int k=0;k<count;++k){g.setColour(k==sustainIndex||k==segmentIndex?juce::Colour(0xffe5b16d):cyan);g.fillEllipse(points[k].x-3,points[k].y-3,6,6);}
    }
};
class FreeEnvelopeEditor final:public juce::Component{
  cosmos::FreeEnvelope f{};int handle=-1;
  juce::Rectangle<float> graph()const{return getLocalBounds().toFloat().reduced(10).withTrimmedTop(19);}
  juce::Point<float> xy(int i)const{auto b=graph();return {b.getX()+b.getWidth()*f.x[i],b.getBottom()-b.getHeight()*f.y[i]};}
  int nearest(juce::Point<float> pos)const{int best=-1;float distance=13;for(int i=0;i<f.count;++i){float d=xy(i).getDistanceFrom(pos);if(d<distance){best=i;distance=d;}}return best;}
  void publish(){if(onEdit)onEdit(f);repaint();}
public:
  std::function<void(const cosmos::FreeEnvelope&)> onEdit;
  void update(cosmos::FreeEnvelope value){if(handle>=0)return;value=cosmos::sanitizeFreeEnvelope(value);if(f.count!=value.count||f.x!=value.x||f.y!=value.y||f.curve!=value.curve){f=value;repaint();}}
  void mouseDown(const juce::MouseEvent& e)override{
    handle=-1;int i=nearest(e.position);
    if(e.mods.isPopupMenu()){if(i>0&&i<f.count-1&&f.count>2){for(int j=i;j<f.count-1;++j){f.x[j]=f.x[j+1];f.y[j]=f.y[j+1];f.curve[j]=f.curve[j+1];}--f.count;publish();}return;}
    if(e.mods.isShiftDown()){if(i>=0&&i<f.count-1){f.curve[i]=(f.curve[i]+1)%3;publish();}return;}
    if(i>0)handle=i;
  }
  void mouseDoubleClick(const juce::MouseEvent& e)override{
    handle=-1;if(nearest(e.position)>=0||f.count>=cosmos::freeEnvMax||!graph().contains(e.position))return;
    auto b=graph();float x=(e.position.x-b.getX())/b.getWidth();int i=1;while(i<f.count-1&&f.x[i]<x)++i;
    if(x<=f.x[i-1]+.002f||x>=f.x[i]-.002f)return;for(int j=f.count;j>i;--j){f.x[j]=f.x[j-1];f.y[j]=f.y[j-1];f.curve[j]=f.curve[j-1];}++f.count;f.x[i]=x;f.y[i]=std::clamp((b.getBottom()-e.position.y)/b.getHeight(),0.f,1.f);f.curve[i]=0;publish();
  }
  void mouseDrag(const juce::MouseEvent& e)override{if(handle<1)return;auto b=graph();if(handle<f.count-1)f.x[handle]=std::clamp((e.position.x-b.getX())/b.getWidth(),f.x[handle-1]+.002f,f.x[handle+1]-.002f);f.y[handle]=std::clamp((b.getBottom()-e.position.y)/b.getHeight(),0.f,1.f);repaint();}
  void mouseUp(const juce::MouseEvent&)override{if(handle>=1){handle=-1;publish();}}
  void paint(juce::Graphics& g)override{g.fillAll(juce::Colour(0xff0b131e));auto b=graph();g.setColour(light);g.setFont(12);g.drawText(juce::String(f.count)+juce::String::fromUTF8("/16 points • double-clic : ajouter • clic droit : retirer • Maj + clic : courbe"),getLocalBounds().removeFromTop(24),juce::Justification::centred);g.setColour(juce::Colour(0xff34485d));for(int i=0;i<=8;++i)g.drawVerticalLine(int(b.getX()+b.getWidth()*i/8),b.getY(),b.getBottom());for(int i=0;i<=4;++i)g.drawHorizontalLine(int(b.getY()+b.getHeight()*i/4),b.getX(),b.getRight());juce::Path path;path.startNewSubPath(xy(0));for(int i=0;i<f.count-1;++i){auto a=xy(i),z=xy(i+1);for(int j=1;j<=32;++j){float t=j/32.f;path.lineTo(std::lerp(a.x,z.x,t),std::lerp(a.y,z.y,cosmos::envelopeCurve(t,f.curve[i])));}}g.setColour(cyan);g.strokePath(path,juce::PathStrokeType(1.7f));for(int i=0;i<f.count;++i){auto v=xy(i);g.setColour(i==handle?juce::Colour(0xff5de0bb):cyan);g.fillEllipse(v.x-4,v.y-4,8,8);}}
};
class RouteNumber final:public juce::TextButton{
public:
  std::function<void()> onLearn;
  void mouseDown(const juce::MouseEvent& e)override{if(e.mods.isPopupMenu()){if(onLearn)onLearn();return;}juce::TextButton::mouseDown(e);}
  void mouseUp(const juce::MouseEvent& e)override{if(!e.mods.isPopupMenu())juce::TextButton::mouseUp(e);}
};
class ModSlider final:public juce::Slider,public juce::DragAndDropTarget{
public:
  int destination=0;bool individual=false;
  std::function<void(int)> assign;
  bool isInterestedInDragSource(const SourceDetails& d)override{auto s=d.description.toString();int source=s.fromFirstOccurrenceOf(":",false,false).getIntValue();return destination>0&&s.startsWith("cosmos-source:")&&source>0&&source<cosmos::matrixSourceCount;}
  void itemDropped(const SourceDetails& d)override{if(isInterestedInDragSource(d)&&assign)assign(d.description.toString().fromFirstOccurrenceOf(":",false,false).getIntValue());}
  void mouseDown(const juce::MouseEvent& e)override{if(destination>0&&e.mods.isPopupMenu()){if(assign)assign(-1);return;}juce::Slider::mouseDown(e);}
  void mouseUp(const juce::MouseEvent& e)override{if(!(destination>0&&e.mods.isPopupMenu()))juce::Slider::mouseUp(e);}
};
class ModDrag final:public juce::TextButton{
public:
  std::function<int()> source;
  void mouseDrag(const juce::MouseEvent& e)override{if(e.getDistanceFromDragStart()>5)if(auto* d=juce::DragAndDropContainer::findParentDragContainerFor(this))if(!d->isDragAndDropActive()&&source){int i=source();if(i>0)d->startDragging("cosmos-source:"+juce::String(i),this);}}
};
class CustomRouteCurve final:public juce::Component{
  std::array<float,5> points{0,.25f,.5f,.75f,1};int handle=-1;
  void edit(const juce::MouseEvent& e,bool begin,bool end){if(handle>=0&&onEdit)onEdit(handle,std::clamp(1.f-(e.position.y-8)/std::max(1.f,getHeight()-16.f),0.f,1.f),begin,end);}
public:
  std::function<void(int,float,bool,bool)> onEdit;
  void update(std::array<float,5> p){if(points!=p){points=p;repaint();}}
  void mouseDown(const juce::MouseEvent& e)override{handle=std::clamp(int(std::round((e.position.x-8)*4/std::max(1.f,getWidth()-16.f))),0,4);edit(e,true,false);}
  void mouseDrag(const juce::MouseEvent& e)override{edit(e,false,false);}
  void mouseUp(const juce::MouseEvent& e)override{edit(e,false,true);handle=-1;}
  void paint(juce::Graphics& g)override{g.fillAll(juce::Colour(0xff101b29));juce::Path line;for(int i=0;i<5;++i){float x=8+(getWidth()-16.f)*i/4,y=8+(getHeight()-16.f)*(1-points[i]);g.setColour(juce::Colour(0xff34485d));g.drawVerticalLine(int(x),0,float(getHeight()));if(i==0)line.startNewSubPath(x,y);else line.lineTo(x,y);}g.setColour(cyan);g.strokePath(line,juce::PathStrokeType(2));for(int i=0;i<5;++i)g.fillEllipse(4+(getWidth()-16.f)*i/4,4+(getHeight()-16.f)*(1-points[i]),8,8);}
};
class NexusPad final:public juce::Component{
  float x=.5f,y=.5f;std::array<float,4> weights{1,1,1,1};bool active=false,dragging=false;
  juce::Rectangle<float> graph()const{return getLocalBounds().toFloat().reduced(28).withTrimmedBottom(42);}
  void move(const juce::MouseEvent& e,bool begin,bool end){auto b=graph();if(onMove)onMove(std::clamp((e.position.x-b.getX())/b.getWidth(),0.f,1.f),std::clamp((b.getBottom()-e.position.y)/b.getHeight(),0.f,1.f),begin,end);}
public:
  std::function<void(float,float,bool,bool)> onMove;
  void update(float a,float b,std::array<float,4> w,bool en){if(std::abs(a-x)>.001f||std::abs(b-y)>.001f||w!=weights||active!=en){x=a;y=b;weights=w;active=en;repaint();}}
  void mouseDown(const juce::MouseEvent& e)override{dragging=true;move(e,true,false);}
  void mouseDrag(const juce::MouseEvent& e)override{if(dragging)move(e,false,false);}
  void mouseUp(const juce::MouseEvent& e)override{if(dragging){dragging=false;move(e,false,true);}}
  void paint(juce::Graphics& g)override{
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff263b57),0,0,juce::Colour(0xff09131d),float(getWidth()),float(getHeight()),false));g.fillRoundedRectangle(getLocalBounds().toFloat(),8);auto b=graph();g.setColour(juce::Colour(0xff0b1521));g.fillRoundedRectangle(b,5);g.setColour(juce::Colour(0xff344f67));for(int j=0;j<=10;++j){g.drawVerticalLine(int(b.getX()+b.getWidth()*j/10),b.getY(),b.getBottom());g.drawHorizontalLine(int(b.getY()+b.getHeight()*j/10),b.getX(),b.getRight());}
    auto q=juce::Point<float>(b.getX()+b.getWidth()*x,b.getBottom()-b.getHeight()*y);g.setColour(cyan.withAlpha(.7f));g.drawVerticalLine(int(q.x),b.getY(),b.getBottom());g.setColour(juce::Colour(0xff5de0bb));g.drawHorizontalLine(int(q.y),b.getX(),b.getRight());for(int j=3;j>=1;--j){float radius=7.f+j*5;g.setColour(juce::Colour(0xff5de0bb).withAlpha(.45f/j));g.drawEllipse(q.x-radius,q.y-radius,2*radius,2*radius,1.2f);}g.setColour(juce::Colour(0xff9aefd9));g.fillEllipse(q.x-5,q.y-5,10,10);
    g.setFont(16);g.setColour(light);g.drawText("A",b.toNearestInt().removeFromTop(22).removeFromLeft(22),juce::Justification::centred);g.drawText("B",b.toNearestInt().removeFromTop(22).removeFromRight(22),juce::Justification::centred);g.drawText("C",b.toNearestInt().removeFromBottom(22).removeFromLeft(22),juce::Justification::centred);g.drawText("D",b.toNearestInt().removeFromBottom(22).removeFromRight(22),juce::Justification::centred);
    for(int j=0;j<4;++j){float w=(getWidth()-32.f)/4,x0=16+j*w,y0=getHeight()-48.f;g.setColour(juce::Colour(0xff30475d));g.fillRoundedRectangle(x0,y0,w-6,9,3);g.setColour(cyan);g.fillRoundedRectangle(x0,y0,(w-6)*std::clamp(weights[j],0.f,1.f),9,3);g.setColour(light);g.setFont(13);g.drawText(juce::String::charToString(juce::juce_wchar('A'+j))+" "+juce::String(weights[j]*100,1)+" %",int(x0),int(y0+12),int(w-6),20,juce::Justification::centred);}
    g.setColour(light);g.setFont(11);g.drawText(active?"NEXUS ACTIF":"NEXUS INACTIF",0,4,getWidth(),18,juce::Justification::centred);
  }
};
class MotionGraph final:public juce::Component{
 cosmos::MotionClip clip;float phase=0;bool rec=false;
public:
 void update(const cosmos::MotionClip& c,float p,bool r){clip=c;phase=p;rec=r;repaint();}
 void paint(juce::Graphics& g)override{g.fillAll(juce::Colour(0xff0b1723));auto b=getLocalBounds().toFloat().reduced(10);g.setColour(juce::Colour(0xff344b60));for(int j=0;j<=8;++j)g.drawVerticalLine(int(b.getX()+b.getWidth()*j/8),b.getY(),b.getBottom());for(int j=0;j<=4;++j)g.drawHorizontalLine(int(b.getY()+b.getHeight()*j/4),b.getX(),b.getRight());for(int axis=0;axis<2;++axis){juce::Path path;for(int j=0;j<clip.count;++j){float x=b.getX()+b.getWidth()*j/std::max(1,clip.count-1),y=b.getBottom()-b.getHeight()*(axis?clip.y[j]:clip.x[j]);if(j==0)path.startNewSubPath(x,y);else path.lineTo(x,y);}g.setColour(juce::Colour(axis?0xff5de0bb:0xff51bddd));g.strokePath(path,juce::PathStrokeType(1.5f));}g.setColour(juce::Colours::white);g.drawVerticalLine(int(b.getX()+b.getWidth()*phase),b.getY(),b.getBottom());if(rec){g.setColour(juce::Colours::red);g.fillEllipse(12,12,9,9);}}
};
class TrajectoryEditor final:public juce::Component{
 int grabbed=-1;cosmos::Trajectory path;
 juce::Rectangle<float> area()const{return getLocalBounds().toFloat().reduced(12);}
 std::array<float,2> point(const juce::MouseEvent& e)const{auto b=area();return {std::clamp((e.position.x-b.getX())/b.getWidth(),0.f,1.f),std::clamp((b.getBottom()-e.position.y)/b.getHeight(),0.f,1.f)};}
 int nearest(std::array<float,2> xy)const{int k=-1;float best=.0025f;for(int j=0;j<path.count;++j){float dx=xy[0]-path.x[j],dy=xy[1]-path.y[j],d=dx*dx+dy*dy;if(d<best){best=d;k=j;}}return k;}
public:
 std::function<void()> changed,beforeEdit;
 const cosmos::Trajectory& value()const{return path;}
 void set(const cosmos::Trajectory& t){path=t;repaint();}
 void mouseDown(const juce::MouseEvent& e)override{auto xy=point(e);grabbed=nearest(xy);if(e.mods.isRightButtonDown()){if(grabbed>=0&&path.count>2){if(beforeEdit)beforeEdit();for(int j=grabbed;j<path.count-1;++j){path.x[j]=path.x[j+1];path.y[j]=path.y[j+1];}--path.count;if(changed)changed();repaint();}grabbed=-1;return;}if(grabbed>=0&&beforeEdit)beforeEdit();else if(e.getNumberOfClicks()>1&&path.count<cosmos::trajectoryCapacity){if(beforeEdit)beforeEdit();grabbed=path.count++;path.x[grabbed]=xy[0];path.y[grabbed]=xy[1];if(changed)changed();repaint();}}
 void mouseDrag(const juce::MouseEvent& e)override{if(grabbed>=0){auto xy=point(e);path.x[grabbed]=xy[0];path.y[grabbed]=xy[1];repaint();}}
 void mouseUp(const juce::MouseEvent&)override{if(grabbed>=0&&changed)changed();grabbed=-1;}
 void paint(juce::Graphics& g)override{g.fillAll(juce::Colour(0xff0b1723));auto b=area();g.setColour(juce::Colour(0xff344b60));for(int j=0;j<=8;++j){g.drawVerticalLine(int(b.getX()+b.getWidth()*j/8),b.getY(),b.getBottom());g.drawHorizontalLine(int(b.getY()+b.getHeight()*j/8),b.getX(),b.getRight());}juce::Path line;for(int j=0;j<=256;++j){auto q=path.at(j/256.f);float x=b.getX()+b.getWidth()*q[0],y=b.getBottom()-b.getHeight()*q[1];if(j==0)line.startNewSubPath(x,y);else line.lineTo(x,y);}g.setColour(juce::Colour(0xff51bddd));g.strokePath(line,juce::PathStrokeType(1.8f));g.setColour(juce::Colour(0xff5de0bb));for(int j=0;j<path.count;++j)g.fillEllipse(b.getX()+b.getWidth()*path.x[j]-2,b.getBottom()-b.getHeight()*path.y[j]-2,4,4);}
};
class FxSlotButton final:public juce::TextButton,public juce::DragAndDropTarget{
 public:int index=0;std::function<void(int,int)> moved;
 void mouseDrag(const juce::MouseEvent& e)override{if(e.getDistanceFromDragStart()>5)if(auto* d=juce::DragAndDropContainer::findParentDragContainerFor(this))if(!d->isDragAndDropActive())d->startDragging("cosmos-fx:"+juce::String(index),this);}
 bool isInterestedInDragSource(const SourceDetails& d)override{return d.description.toString().startsWith("cosmos-fx:")&&d.description.toString().fromFirstOccurrenceOf(":",false,false).getIntValue()!=index;}
 void itemDropped(const SourceDetails& d)override{int n=d.description.toString().fromFirstOccurrenceOf(":",false,false).getIntValue();if(n>=0&&n<8&&moved)moved(n,index);}
};
class FxMeter final:public juce::Component{
 int type=0;float a=.5f,b=.5f,gr=0,phase=0;std::array<float,24> spectrum{};float actualPeak=0,correlation=0;
 public:void setSignal(float peak,float corr){if(std::abs(peak-actualPeak)>.005f||std::abs(corr-correlation)>.01f){actualPeak=peak;correlation=corr;repaint();}}void setSpectrum(const std::array<float,24>& v){spectrum=v;repaint();}void update(int t,float x,float y,float g,float ph=0){if(t!=type||x!=a||y!=b||std::abs(g-gr)>.05f||std::abs(ph-phase)>.002f){type=t;a=x;b=y;gr=g;phase=ph;repaint();}}
 void paint(juce::Graphics& g)override{g.fillAll(juce::Colour(0xff0b1723));auto z=getLocalBounds().toFloat().reduced(6);auto plot=z.removeFromLeft(z.getWidth()*.67f);g.setColour(juce::Colour(0xff344b60));g.drawRect(plot);g.drawLine(plot.getX(),plot.getCentreY(),plot.getRight(),plot.getCentreY());juce::Path line;if(type>=79){g.setColour(juce::Colour(0xffa6c4d9));g.setFont(12);if(cosmos::creativeSpectral(type)){g.setColour(juce::Colour(0xff51bddd));for(int j=0;j<24;++j){float db=20*std::log10(std::max(1e-5f,spectrum[j])),h=std::clamp((db+70)/76,0.f,1.f)*plot.getHeight();float width=plot.getWidth()/24;g.fillRect(plot.getX()+j*width,plot.getBottom()-h,std::max(1.f,width-2),h);}}else g.drawFittedText("CREATIVE DSP",plot.toNearestInt(),juce::Justification::centred,1);g.drawFittedText(juce::String::fromUTF8("CRÊTE ")+juce::String(20*std::log10(std::max(actualPeak,1e-5f)),1)+" dB",z.removeFromTop(20).toNearestInt(),juce::Justification::centred,1);g.setColour(juce::Colour(0xff344b60));g.fillRect(z);g.setColour(juce::Colour(0xff5de0bb));g.fillRect(z.withWidth(z.getWidth()*std::clamp(actualPeak,0.f,1.f)));return;}else if(type>=64){for(int j=0;j<=100;++j){float x=j/100.f;float y=std::exp(-x*(8.f-6.f*a))*(.8f+.2f*std::sin(x*80.f)*b);float px=plot.getX()+plot.getWidth()*x,py=plot.getBottom()-plot.getHeight()*.85f*y;if(j==0)line.startNewSubPath(px,py);else line.lineTo(px,py);}g.setColour(juce::Colour(0xff51bddd));g.strokePath(line,juce::PathStrokeType(1.5f));g.setFont(11);g.drawFittedText(juce::String::fromUTF8("CRÊTE ")+juce::String(20*std::log10(std::max(actualPeak,1e-5f)),1)+" dB",z.removeFromTop(20).toNearestInt(),juce::Justification::centred,1);g.setColour(juce::Colour(0xff344b60));g.fillRect(z);g.setColour(juce::Colour(0xff5de0bb));g.fillRect(z.withWidth(z.getWidth()*std::clamp(actualPeak,0.f,1.f)));return;}else if(type>=49){g.setColour(juce::Colour(0xff51bddd));for(int j=0;j<7;++j){float x=plot.getX()+plot.getWidth()*(j+.5f)/7.f;float h=plot.getHeight()*.85f*std::pow(.94f*b,float(j));g.drawLine(x,plot.getBottom(),x,plot.getBottom()-h,2.f);}g.setColour(juce::Colour(0xffa6c4d9));g.setFont(11);g.drawFittedText(juce::String::fromUTF8("CRÊTE ")+juce::String(20*std::log10(std::max(actualPeak,1e-5f)),1)+" dB",z.toNearestInt(),juce::Justification::centred,1);return;}else if(type>=29){for(int j=0;j<=100;++j){float y=std::sin(6.2831853f*j/100);float px=plot.getX()+plot.getWidth()*j/100,py=plot.getCentreY()-y*plot.getHeight()*.42f;if(j==0)line.startNewSubPath(px,py);else line.lineTo(px,py);}g.setColour(juce::Colour(0xff51bddd));g.strokePath(line,juce::PathStrokeType(1.4f));g.setColour(juce::Colour(0xff5de0bb));float x=plot.getX()+plot.getWidth()*phase;g.drawLine(x,plot.getY(),x,plot.getBottom());}else if(type>=19){for(int j=0;j<=100;++j){float x=j/50.f-1,y=std::clamp(cosmos::analogShape(type,x,a,b),-1.f,1.f);float px=plot.getX()+plot.getWidth()*j/100,py=plot.getCentreY()-y*plot.getHeight()*.48f;if(j==0)line.startNewSubPath(px,py);else line.lineTo(px,py);}g.setColour(juce::Colour(0xff51bddd));g.strokePath(line,juce::PathStrokeType(1.4f));}else{g.setColour(juce::Colour(0xffa6c4d9));g.setFont(12);g.drawFittedText(type>=9&&type<=18?"DYNAMIQUE":"SIGNAL FX",plot.toNearestInt(),juce::Justification::centred,1);}g.setColour(juce::Colour(0xffa6c4d9));g.setFont(12);g.drawText(type>=9&&type<=18?"GR "+juce::String(gr,1)+" dB":"CORR "+juce::String(correlation,2),z.removeFromTop(20).toNearestInt(),juce::Justification::centred);z.reduce(5,5);g.setColour(juce::Colour(0xff344b60));g.fillRect(z);g.setColour(juce::Colour(0xff5de0bb));g.fillRect(z.withWidth(z.getWidth()*(type>=9&&type<=18?std::clamp(gr/36,0.f,1.f):.5f+.5f*correlation)));}
};
// Fixed IDs are used only in source menus, never the bank catalogue.
static void addAcousticPerformanceMenu(juce::PopupMenu& menu,Processor& p,int j,int k,int o){
  juce::PopupMenu performance;
  auto choices=[&](int field,int base,const char* name,std::initializer_list<float> values,const char* suffix){
    juce::PopupMenu sub;int i=0;for(float x:values){
      auto label=juce::String(x,field==29||field==30?2:0)+suffix;
      sub.addItem(base+i++,label,true,std::abs(p.readMultiOsc(j,k,o,field)-x)<.001f);
    }performance.addSubMenu(juce::String::fromUTF8(name),sub);
  };
  const auto measurement=p.multiAcousticMeasurement(j,k,o);
  if(measurement.available){
    performance.addItem(160,juce::String::fromUTF8("Calibrer l’attaque : ")+juce::String(measurement.trimDb,1)+" dB");
    performance.addItem(161,"RMS "+juce::String(measurement.rmsDb,1)+" / "+juce::String::fromUTF8("crête ")+juce::String(measurement.peakDb,1)+" dBFS",false);
  }else performance.addItem(161,juce::String::fromUTF8("Calibration : attaque non mesurable"),false);
  const auto profile=p.multiAcousticLoudness(j,k,o);
  if(profile.available){
    performance.addItem(162,juce::String::fromUTF8("Équilibrer la banque : ")+juce::String(profile.trimDb,1)+" dB");
    performance.addItem(163,"RMS "+juce::String(profile.minDb,1)+" / "+juce::String(profile.maxDb,1)+" dBFS",false);
    performance.addItem(164,juce::String(int(profile.measured))+"/"+juce::String(int(profile.eligible))+juce::String::fromUTF8(" zones mesurées — gain commun"),false);
    performance.addItem(165,juce::String::fromUTF8("Médiane ")+juce::String(profile.medianDb,1)+juce::String::fromUTF8(" / crête ")+juce::String(profile.peakDb,1)+" dBFS",false);
  }else performance.addItem(164,juce::String::fromUTF8("Équilibrage : mesure insuffisante"),false);
  choices(28,100,"Gain acoustique",{-18,-15,-12,-9,-6,-3,0,3,6,9,12,15,18}," dB");
  choices(29,120,"Réponse dynamique",{-1,-.5f,0,.5f,1},"");
  choices(30,130,"Expression CC11 (0 = désactivée)",{0,.25f,.5f,.75f,1},"");
  choices(31,140,"Vibrato CC1 (5,5 Hz)",{0,10,20,30,40,60}," cents");
  choices(32,150,"Glissé sur notes liées",{0,20,40,80,120,150}," ms");
  menu.addSubMenu("Expression acoustique",performance);
}
static bool applyAcousticPerformanceMenu(int choice,Processor& p,int j,int k,int o){
  if(choice==160){const auto m=p.multiAcousticMeasurement(j,k,o);if(m.available)p.writeMultiOsc(j,k,o,28,m.trimDb);}
  else if(choice==162){const auto m=p.multiAcousticLoudness(j,k,o);if(m.available)p.writeMultiOsc(j,k,o,28,m.trimDb);}
  else if(choice>=100&&choice<113)p.writeMultiOsc(j,k,o,28,float(-18+(choice-100)*3));
  else if(choice>=120&&choice<125)p.writeMultiOsc(j,k,o,29,float(choice-122)*.5f);
  else if(choice>=130&&choice<135)p.writeMultiOsc(j,k,o,30,float(choice-130)*.25f);
  else if(choice>=140&&choice<146)p.writeMultiOsc(j,k,o,31,std::array<float,6>{0,10,20,30,40,60}[choice-140]);
  else if(choice>=150&&choice<156)p.writeMultiOsc(j,k,o,32,std::array<float,6>{0,20,40,80,120,150}[choice-150]);
  else return false;
  return true;
}
#include "CosmosStudioUI.h"
class Editor final:public juce::AudioProcessorEditor,public juce::DragAndDropContainer,private juce::ListBoxModel,private juce::Timer{
  Processor& p;Theme theme;juce::Component canvas;std::unique_ptr<StudioShell> studio;juce::TextButton studioReturn{"RETOUR STUDIO"};
  juce::TextEditor search;juce::ListBox browser;juce::Label patchLabel,layerTitle,masterLabel;
  juce::Slider master;juce::ComboBox wave;juce::ToggleButton enabled{"Couche active"};
  std::array<juce::TextButton,4> tabs;std::array<ModSlider,8> knobs;std::array<juce::Label,8> labels;
  using SA=State::SliderAttachment;using CA=State::ComboBoxAttachment;using BA=State::ButtonAttachment;
  std::unique_ptr<SA> masterAtt;std::array<std::unique_ptr<SA>,8> att;std::unique_ptr<CA> waveAtt;std::unique_ptr<BA> enabledAtt;
  std::vector<int> visible;int selected=0,selectedOsc=0;bool oscPage=false;
  juce::TextButton oscPageButton{"OSCILLATEURS"},importButton{"Importer WAV / AIFF"};
  std::array<juce::TextButton,5> oscTabs;
  juce::ComboBox oscMode,oscWave;
  std::array<ModSlider,9> oscKnobs;std::array<juce::Label,9> oscLabels;
  juce::ToggleButton oscSync{"Hard Sync"},oscRing{"Ring Mod"};
  juce::Label sampleLabel;
  WavePreview preview;
  std::array<std::unique_ptr<SA>,9> oscAtt;std::unique_ptr<CA> modeAtt,oscWaveAtt;std::unique_ptr<BA> syncAtt,ringAtt;
  std::unique_ptr<juce::FileChooser> chooser;
  std::future<cosmos::omnisource::library::InstallResult> pendingLibraryInstall;
  bool nexusPage=false;NexusPad nexusPad;juce::TextButton nexusButton{"NEXUS"};std::array<juce::ToggleButton,7> nxToggles;std::array<std::unique_ptr<BA>,7> nxToggleAtt;std::array<juce::Slider,3> nxSliders;std::array<juce::Label,3> nxSliderLabels;std::array<std::unique_ptr<SA>,3> nxSliderAtt;std::array<juce::ComboBox,2> nxMacros;std::array<std::unique_ptr<CA>,2> nxMacroAtt;std::array<juce::Label,2> nxMacroLabels,nxCCLabels;std::array<juce::TextButton,2> nxLearn,nxClear;bool nxGesture[2]{};
  bool grainPage=false,filterPage=false,filterModPage=false,lfoPage=false;
  void showNexus(bool show){setLfoPage(false);nexusPage=show;lfoPage=show;setOscPage(false);}
  bool morphPage=false;juce::TextButton morphButton{"MORPH ZONE"};std::array<juce::ToggleButton,8> morphToggles;std::array<std::unique_ptr<BA>,8> morphToggleAtt;juce::Slider morphAmount;juce::ComboBox morphCurve;juce::Label morphAmountLabel,morphCurveLabel,morphInfo;std::unique_ptr<SA> morphAmountAtt;std::unique_ptr<CA> morphCurveAtt;
  bool motionPage=false;juce::TextButton motionButton{"MOTION"},motionRec{"REC"},motionStop{"STOP"},motionClear{"Effacer"};juce::ToggleButton motionPlay{"Lecture"},motionSync{"Synchro tempo"};MotionGraph motionGraph;juce::ComboBox motionLength,motionMode;std::array<juce::Slider,4> motionSliders;std::array<juce::Label,4> motionLabels;juce::Label motionStatus;std::unique_ptr<BA> motionPlayAtt,motionSyncAtt;std::unique_ptr<CA> motionLengthAtt,motionModeAtt;std::array<std::unique_ptr<SA>,4> motionSliderAtt;
  bool trajectoryPage=false;juce::TextButton trajectoryButton{"TRAJECTOIRES"},trajectoryApply{"Appliquer / lire"},trajectoryUndo{"Annuler"},trajectoryRedo{juce::String::fromUTF8("Rétablir")},trajectoryStar{"Favori"};juce::ComboBox trajectoryList,trajectoryEase,trajectoryMacro;juce::TextEditor trajectorySearch;juce::ToggleButton trajectoryOnlyFav{"Favoris"},trajectoryClose{juce::String::fromUTF8("Fermée")},trajectoryBezier{juce::String::fromUTF8("Bézier")},trajectoryEnable{"Transformation"};TrajectoryEditor trajectoryEditor;std::array<juce::Slider,5> trajectorySliders;std::array<juce::Label,5> trajectoryLabels;std::array<std::unique_ptr<SA>,5> trajectoryAtt;std::unique_ptr<BA> trajectoryEnableAtt;std::unique_ptr<CA> trajectoryEaseAtt,trajectoryMacroAtt;std::vector<cosmos::Trajectory> trajectoryBack,trajectoryForward;
  void rememberTrajectory(){if(trajectoryBack.size()>=32)trajectoryBack.erase(trajectoryBack.begin());trajectoryBack.push_back(trajectoryEditor.value());trajectoryForward.clear();}
  void refreshTrajectoryList(){auto filter=trajectorySearch.getText();int current=p.trajectoryFactory.load();trajectoryList.clear(juce::dontSendNotification);for(int j=0;j<50;++j){auto name=juce::String::fromUTF8(cosmos::trajectoryFamily(j))+" "+juce::String(j%5+1);if((!trajectoryOnlyFav.getToggleState()||p.trajectoryFav[j].load())&&name.containsIgnoreCase(filter))trajectoryList.addItem(name,j+1);}trajectoryList.setSelectedId(current+1,juce::dontSendNotification);}
  void loadTrajectory(const cosmos::Trajectory& t){p.saveTrajectory(t);trajectoryEditor.set(t);trajectoryClose.setToggleState(t.closed,juce::dontSendNotification);trajectoryBezier.setToggleState(t.curve,juce::dontSendNotification);}
  void applyTrajectory(){if(p.motionRecording.load())return;auto t=trajectoryEditor.value();p.trajectoryClosed.store(t.closed);p.trajectoryCurve.store(t.curve);bool sync=p.motionParams[1]->load()>.5f;double duration=sync?4.*(1<<std::clamp(int(p.motionParams[2]->load()),0,5)):p.motionParams[7]->load();p.publishMotion(t.clip(duration,sync));if(auto* par=p.state.getParameter(motionKeys[0]))par->setValueNotifyingHost(1);if(auto* par=p.state.getParameter(nexusKeys[0]))par->setValueNotifyingHost(1);}
  bool snapshotPage=false;int snapshotSelected=0,snapshotSeenTrajectory=-1;juce::TextButton snapshotButton{"SNAPSHOTS"},snapshotCapture{"Capturer"},snapshotRecall{"Rappeler"},snapshotDelete{"Supprimer"},snapshotCopy{"Copier"},snapshotPaste{"Coller"},snapshotAB{"Comparer A/B"};std::array<juce::TextButton,16> snapshotSlots;juce::TextEditor snapshotName;juce::ComboBox snapshotColour,snapshotMacro;juce::ToggleButton snapshotTune{juce::String::fromUTF8("Protéger accordage")},snapshotGain{juce::String::fromUTF8("Protéger volume")},snapshotMidi{"MIDI CC119"};juce::Slider snapshotTime;juce::Label snapshotStatus,snapshotTimeLabel,snapshotMacroLabel;juce::ValueTree snapshotClipboard;std::unique_ptr<SA> snapshotTimeAtt;std::unique_ptr<CA> snapshotMacroAtt;std::array<std::unique_ptr<BA>,3> snapshotToggleAtt;
  void selectSnapshot(int i){snapshotSelected=i;auto t=p.snapshotSlot(i);snapshotName.setText(t.getProperty("name",juce::String::fromUTF8("Mémoire ")+juce::String(i+1)).toString(),false);snapshotColour.setSelectedId(std::clamp(int(t.getProperty("colour",0)),0,5)+1,juce::dontSendNotification);}
  void refreshSnapshots(){const juce::Colour palette[]={juce::Colour(0xff29465f),juce::Colour(0xff23645b),juce::Colour(0xff684b84),juce::Colour(0xff825d34),juce::Colour(0xff703b48),juce::Colour(0xff3d677c)};for(int j=0;j<16;++j){auto t=p.snapshotMetadata(j);auto name=juce::String(j+1).paddedLeft('0',2)+"  "+t.first;if(snapshotSlots[j].getButtonText()!=name)snapshotSlots[j].setButtonText(name);auto colour=t.second>=0?palette[t.second]:juce::Colour(0xff182737);if(snapshotSlots[j].findColour(juce::TextButton::buttonColourId)!=colour)snapshotSlots[j].setColour(juce::TextButton::buttonColourId,colour);snapshotSlots[j].setToggleState(j==snapshotSelected,juce::dontSendNotification);}snapshotStatus.setText(p.snapshotActive.load()<0?juce::String::fromUTF8("Sélectionner une mémoire"):juce::String::fromUTF8("Mémoire ")+juce::String(p.snapshotActive.load()+1)+juce::String::fromUTF8(" • ")+juce::String(p.snapshotProgress.load()*100,0)+" %",juce::dontSendNotification);}
  bool mutationPage=false;int seenMutationEpoch=-1;std::vector<Processor::MutationBatch> mutationBack,mutationForward;bool mutationOriginal=false;
  juce::TextButton mutationButton{"MUTATION"},mutationGenerate{juce::String::fromUTF8("Générer")},mutationUndo{"Annuler"},mutationRedo{juce::String::fromUTF8("Rétablir")},mutationAB{"Comparer A/B"},mutationSnapshot{"Vers snapshot"},mutationExport{"Exporter preset"};juce::ComboBox mutationMode;juce::Slider mutationAmount;juce::TextEditor mutationSeed;std::array<juce::ToggleButton,10> mutationToggles;std::array<std::unique_ptr<BA>,10> mutationToggleAtt;std::unique_ptr<CA> mutationModeAtt;std::unique_ptr<SA> mutationAmountAtt;juce::Label mutationInfo,mutationAmountLabel,mutationSeedLabel;
  void syncMutationHistory(){int epoch=p.mutationEpoch.load();if(epoch!=seenMutationEpoch){seenMutationEpoch=epoch;mutationBack.clear();mutationForward.clear();mutationOriginal=false;}}
  void generateMutation(){syncMutationHistory();if(mutationOriginal&&!mutationBack.empty())p.applyMutation(mutationBack.back(),true);mutationOriginal=false;std::array<bool,8> families;for(int j=0;j<8;++j)families[j]=p.mutationParams[5+j]->load()>.5f;auto batch=p.makeMutation(int(p.mutationParams[0]->load()),p.mutationParams[1]->load(),std::uint32_t(p.mutationParams[2]->load()),families,p.mutationParams[3]->load()>.5f,p.mutationParams[4]->load()>.5f);if(batch.empty())return;p.applyMutation(batch,true);if(mutationBack.size()>=32)mutationBack.erase(mutationBack.begin());mutationBack.push_back(std::move(batch));mutationForward.clear();}
  juce::ToggleButton snapshotXY{"Morphing XY"},motionOverdub{"Overdub"};std::array<juce::ComboBox,4> snapshotCorners;std::array<std::unique_ptr<CA>,4> cornerAtt;std::unique_ptr<BA> snapshotXYAtt,overdubAtt;juce::ComboBox motionQuant;std::unique_ptr<CA> motionQuantAtt;juce::TextButton trajectoryImport{"Importer"},trajectoryExport{"Exporter"};juce::Label trajectoryIO;
  void trajectoryFile(bool save){chooser=std::make_unique<juce::FileChooser>(save?"Exporter trajectoire":"Importer trajectoire",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Trajectoire.cosmostraj"),"*.cosmostraj");auto safe=juce::Component::SafePointer<Editor>(this);chooser->launchAsync((save?juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting:juce::FileBrowserComponent::openMode)|juce::FileBrowserComponent::canSelectFiles,[safe,save](const juce::FileChooser& f){if(!safe||f.getResult()==juce::File())return;bool ok=false;if(save){auto tr=safe->trajectoryEditor.value();juce::XmlElement xml("COSMOS_TRAJECTORY");xml.setAttribute("closed",tr.closed?1:0);xml.setAttribute("curve",tr.curve?1:0);for(int j=0;j<tr.count;++j){auto* pt=xml.createNewChildElement("P");pt->setAttribute("x",double(tr.x[j]));pt->setAttribute("y",double(tr.y[j]));}ok=xml.writeTo(f.getResult().withFileExtension("cosmostraj"));}else if(f.getResult().getSize()<=65536){auto xml=juce::XmlDocument::parse(f.getResult());if(xml&&xml->hasTagName("COSMOS_TRAJECTORY")){cosmos::Trajectory tr;tr.closed=xml->getBoolAttribute("closed",true);tr.curve=xml->getBoolAttribute("curve",false);ok=true;for(auto* pt:xml->getChildIterator()){if(!pt->hasTagName("P")||tr.count>=cosmos::trajectoryCapacity){ok=false;break;}double x=pt->getDoubleAttribute("x",-1),y=pt->getDoubleAttribute("y",-1);if(!std::isfinite(x)||!std::isfinite(y)||x<0||x>1||y<0||y>1){ok=false;break;}tr.x[tr.count]=float(x);tr.y[tr.count++]=float(y);}ok&=tr.count>=2;if(ok){safe->rememberTrajectory();safe->loadTrajectory(tr);}}}safe->trajectoryIO.setText(ok?"Fichier OK":"Fichier non valide",juce::dontSendNotification);});}
  bool fxPage=false;int fxRack=0,fxSlot=0;juce::TextButton fxButton{"FX"},fxUp{"Monter"},fxDown{"Descendre"},fxFavorite{"Favori"},fxLoad{"Charger"},fxPreset{juce::String::fromUTF8("Réglage initial")};std::array<juce::TextButton,5> fxRackButtons;std::array<FxSlotButton,8> fxSlotButtons;juce::ToggleButton fxAuto{"Gain auto"},fxSync{"Tempo"};juce::Slider fxStereo,fxDelayRight,fxDelayTone;juce::Label fxDelayToneLabel,fxEarlyLabel,fxModLabel;juce::ToggleButton fxFreeze{"Freeze"};std::unique_ptr<SA> fxDelayRightAtt,fxDelayToneAtt;std::unique_ptr<BA> fxFreezeAtt;std::unique_ptr<BA> fxSyncAtt;std::unique_ptr<SA> fxStereoAtt;juce::ComboBox fxQuality,fxProfile,fxFFT;std::unique_ptr<CA> fxFFTAtt;juce::TextButton fxMidi{"MIDI Learn"},fxMidiClear{"Effacer CC"};FxMeter fxMeter;std::unique_ptr<BA> fxAutoAtt;std::unique_ptr<CA> fxQualityAtt;juce::ComboBox fxType,fxMacro,fxBrowser;juce::ToggleButton fxEnabled{"Actif"},fxParallel{juce::String::fromUTF8("Parallèle")},fxOnlyFav{"Favoris"};juce::TextEditor fxSearch;std::array<juce::Slider,6> fxSliders;std::array<juce::Label,6> fxLabels;std::array<std::unique_ptr<SA>,6> fxAtt;std::unique_ptr<CA> fxTypeAtt,fxMacroAtt;std::unique_ptr<BA> fxEnableAtt,fxParallelAtt;
  void refreshFXBrowser(){fxBrowser.clear(juce::dontSendNotification);for(int j=1;j<cosmos::fxTypes;++j)if((!fxOnlyFav.getToggleState()||p.fxFav[j].load())&&fxNames[j].containsIgnoreCase(fxSearch.getText()))fxBrowser.addItem(fxNames[j],j+1);}
  void bindFX(){fxFFTAtt.reset();fxFFTAtt=std::make_unique<CA>(p.state,fxid(fxRack,fxSlot,"fftQuality"),fxFFT);fxDelayRightAtt.reset();fxDelayToneAtt.reset();fxFreezeAtt.reset();fxDelayRightAtt=std::make_unique<SA>(p.state,fxid(fxRack,fxSlot,"delayFeedbackR"),fxDelayRight);fxDelayToneAtt=std::make_unique<SA>(p.state,fxid(fxRack,fxSlot,"delayTone"),fxDelayTone);fxFreezeAtt=std::make_unique<BA>(p.state,fxid(fxRack,fxSlot,"delayFreeze"),fxFreeze);fxSyncAtt.reset();fxStereoAtt.reset();fxSyncAtt=std::make_unique<BA>(p.state,fxid(fxRack,fxSlot,"sync"),fxSync);fxStereoAtt=std::make_unique<SA>(p.state,fxid(fxRack,fxSlot,"stereo"),fxStereo);fxAutoAtt.reset();fxQualityAtt.reset();fxAutoAtt=std::make_unique<BA>(p.state,fxid(fxRack,fxSlot,"autoGain"),fxAuto);fxQualityAtt=std::make_unique<CA>(p.state,fxid(fxRack,fxSlot,"quality"),fxQuality);fxTypeAtt.reset();fxMacroAtt.reset();fxEnableAtt.reset();fxParallelAtt.reset();for(auto& a:fxAtt)a.reset();fxTypeAtt=std::make_unique<CA>(p.state,fxid(fxRack,fxSlot,fxKeys[0]),fxType);fxEnableAtt=std::make_unique<BA>(p.state,fxid(fxRack,fxSlot,fxKeys[1]),fxEnabled);fxParallelAtt=std::make_unique<BA>(p.state,fxroute(fxRack),fxParallel);fxMacroAtt=std::make_unique<CA>(p.state,fxid(fxRack,fxSlot,fxKeys[7]),fxMacro);for(int j=0;j<6;++j)fxAtt[j]=std::make_unique<SA>(p.state,fxid(fxRack,fxSlot,fxKeys[j==5?8:j+2]),fxSliders[j]);}
  void fxDelayVisibility(bool fx,int t){bool cr=fx&&t>=79,d=fx&&t>=49&&t<79,rv=fx&&t>=64&&t<79;fxFreeze.setVisible(d||(cr&&cosmos::creativeFreeze(t)));fxDelayRight.setVisible(d);fxDelayTone.setVisible(d);fxDelayToneLabel.setVisible(d);fxEarlyLabel.setVisible(rv);fxModLabel.setVisible(rv);fxStereo.setVisible(fx&&!cr&&(!d||rv));fxAuto.setVisible(fx&&!d&&!cr);fxQuality.setVisible(fx&&!d&&!cr&&t>=19&&t<29);fxFFT.setVisible(cr&&cosmos::creativeSpectral(t));fxSync.setVisible(fx&&!rv&&(!cr||cosmos::creativeSync(t)));fxStereo.setBounds(rv?438:1033,rv?630:626,rv?82:132,28);fxStereo.setTextBoxStyle(rv?juce::Slider::NoTextBox:juce::Slider::TextBoxRight,false,45,22);fxStereo.setTooltip(rv?juce::String::fromUTF8("Modulation de la réverbération"):juce::String::fromUTF8("Décalage de phase stéréo"));fxDelayRight.setTooltip(rv?juce::String::fromUTF8("Niveau des premières réflexions"):"Feedback droit");fxDelayToneLabel.setText(rv?"Amortissement":"Filtre feedback",juce::dontSendNotification);fxDelayTone.setTooltip(rv?"Amortissement des aigus":juce::String::fromUTF8("Fréquence de coupure dans la boucle"));}void refreshFX(){int t=int(p.fxParams[fxRack][fxSlot][0]->load());p.fxSpectrumSlot.store(nexusPage&&fxPage?fxRack*8+fxSlot:-1);if(cosmos::creativeSpectral(t)){std::array<float,24> spec{};for(int j=0;j<24;++j)spec[j]=p.fxSpectrumView[j].load(std::memory_order_relaxed);fxMeter.setSpectrum(spec);}fxDelayVisibility(nexusPage&&fxPage,t);fxMeter.setSignal(p.fxPeakView[fxRack][fxSlot].load(),p.fxCorrView[fxRack][fxSlot].load());fxMeter.update(t,p.fxParams[fxRack][fxSlot][5]->load(),p.fxParams[fxRack][fxSlot][6]->load(),p.fxReductionView[fxRack][fxSlot].load(),p.fxPhaseView[fxRack][fxSlot].load());int cc=int(p.fxParams[fxRack][fxSlot][11]->load());fxMidi.setButtonText(p.fxLearn.load()==fxRack*8+fxSlot?juce::String::fromUTF8("En écoute…"):cc>=0?"CC "+juce::String(cc):"MIDI Learn");fxLabels[3].setText(t>=9&&t<=18&&t!=17?"Seuil":t==17?"Attaque":t>=79?juce::String::fromUTF8(cosmos::creativeA[std::clamp(t-79,0,21)]):t>=64?juce::String::fromUTF8("Décroissance"):t>=49?"Temps":t>=29?juce::String::fromUTF8("Vitesse / fréquence"):t>=19?"Drive":juce::String::fromUTF8("Paramètre A"),juce::dontSendNotification);fxSliders[4].setVisible(nexusPage&&fxPage&&t!=79&&t!=81);fxLabels[4].setVisible(nexusPage&&fxPage&&t!=79&&t!=81);fxLabels[4].setText(t>=9&&t<=18&&t!=17?juce::String::fromUTF8("Ratio / réglage"):t==17?"Sustain":t>=79?juce::String::fromUTF8(cosmos::creativeB[std::clamp(t-79,0,21)]):t>=64?"Diffusion":t>=49?"Feedback G":t>=29?"Profondeur":t>=19?"Couleur":juce::String::fromUTF8("Paramètre B"),juce::dontSendNotification);for(int j=0;j<5;++j)fxRackButtons[j].setToggleState(j==fxRack,juce::dontSendNotification);for(int j=0;j<8;++j){int type=std::clamp(int(p.fxParams[fxRack][j][0]->load()),0,cosmos::fxTypes-1);auto name=juce::String(j+1)+"  "+fxNames[type]+(p.fxParams[fxRack][j][1]->load()>.5f?juce::String::fromUTF8(" • ON"):juce::String::fromUTF8(" • OFF"));if(fxSlotButtons[j].getButtonText()!=name)fxSlotButtons[j].setButtonText(name);fxSlotButtons[j].setToggleState(j==fxSlot,juce::dontSendNotification);}}
  void nexusVisibility(){nexusButton.setButtonText(nexusPage?"COUCHE":"NEXUS");nexusPad.setVisible(nexusPage);morphButton.setVisible(nexusPage);morphButton.setButtonText(morphPage?juce::String::fromUTF8("CONTRÔLES XY"):"MORPH ZONE");bool xy=nexusPage&&!fxPage&&!morphPage&&!motionPage&&!trajectoryPage&&!snapshotPage&&!mutationPage,mv=nexusPage&&!fxPage&&morphPage&&!motionPage&&!trajectoryPage&&!snapshotPage&&!mutationPage,mo=nexusPage&&!fxPage&&motionPage&&!trajectoryPage&&!snapshotPage&&!mutationPage,tr=nexusPage&&!fxPage&&trajectoryPage&&!snapshotPage&&!mutationPage,ss=nexusPage&&!fxPage&&snapshotPage&&!mutationPage,mu=nexusPage&&!fxPage&&mutationPage,fx=nexusPage&&fxPage;fxButton.setButtonText(fxPage?"RETOUR":"FX");fxSync.setVisible(fx);fxStereo.setVisible(fx);fxAuto.setVisible(fx);fxQuality.setVisible(fx);fxProfile.setVisible(fx);fxDelayVisibility(fx,int(p.fxParams[fxRack][fxSlot][0]->load()));fxMidi.setVisible(fx);fxMidiClear.setVisible(fx);fxMeter.setVisible(fx);for(auto& b:fxRackButtons)b.setVisible(fx);for(auto& b:fxSlotButtons)b.setVisible(fx);for(auto& s:fxSliders)s.setVisible(fx);for(auto& l:fxLabels)l.setVisible(fx);for(auto* c:std::array<juce::Component*,12>{&fxUp,&fxDown,&fxFavorite,&fxLoad,&fxPreset,&fxType,&fxMacro,&fxBrowser,&fxEnabled,&fxParallel,&fxOnlyFav,&fxSearch})c->setVisible(fx);snapshotXY.setVisible(ss);for(auto& c:snapshotCorners)c.setVisible(ss);motionOverdub.setVisible(mo);motionQuant.setVisible(mo);trajectoryImport.setVisible(tr);trajectoryExport.setVisible(tr);trajectoryIO.setVisible(tr);mutationButton.setVisible(nexusPage);mutationButton.setButtonText(mutationPage?"RETOUR XY":"MUTATION");for(auto* c:std::array<juce::Component*,12>{&mutationGenerate,&mutationUndo,&mutationRedo,&mutationAB,&mutationSnapshot,&mutationExport,&mutationMode,&mutationAmount,&mutationSeed,&mutationInfo,&mutationAmountLabel,&mutationSeedLabel})c->setVisible(mu);for(auto& b:mutationToggles)b.setVisible(mu);snapshotButton.setVisible(nexusPage);snapshotButton.setButtonText(snapshotPage?juce::String::fromUTF8("CONTRÔLES XY"):"SNAPSHOTS");layerTitle.setVisible(!nexusPage);nexusPad.setVisible(nexusPage&&!snapshotPage&&!mutationPage&&!fxPage);for(auto& b:snapshotSlots)b.setVisible(ss);for(auto* c:std::array<juce::Component*,16>{&snapshotCapture,&snapshotRecall,&snapshotDelete,&snapshotCopy,&snapshotPaste,&snapshotAB,&snapshotName,&snapshotColour,&snapshotMacro,&snapshotTune,&snapshotGain,&snapshotMidi,&snapshotTime,&snapshotStatus,&snapshotTimeLabel,&snapshotMacroLabel})c->setVisible(ss);trajectoryButton.setVisible(nexusPage);lfoButton.setVisible(!nexusPage);trajectoryButton.setButtonText(trajectoryPage?juce::String::fromUTF8("CONTRÔLES XY"):"TRAJECTOIRES");for(auto* c:std::array<juce::Component*,13>{&trajectoryEditor,&trajectoryList,&trajectorySearch,&trajectoryOnlyFav,&trajectoryClose,&trajectoryBezier,&trajectoryEnable,&trajectoryApply,&trajectoryUndo,&trajectoryRedo,&trajectoryStar,&trajectoryEase,&trajectoryMacro})c->setVisible(tr);for(auto& s:trajectorySliders)s.setVisible(tr);for(auto& l:trajectoryLabels)l.setVisible(tr);motionButton.setVisible(nexusPage);motionButton.setButtonText(motionPage?juce::String::fromUTF8("CONTRÔLES XY"):"MOTION");motionRec.setVisible(mo);motionStop.setVisible(mo);motionClear.setVisible(mo);motionPlay.setVisible(mo);motionSync.setVisible(mo);motionGraph.setVisible(mo);motionLength.setVisible(mo);motionMode.setVisible(mo);motionStatus.setVisible(mo);for(auto& s:motionSliders)s.setVisible(mo);for(auto& l:motionLabels)l.setVisible(mo);for(auto& t:morphToggles)t.setVisible(mv);morphAmount.setVisible(mv);morphCurve.setVisible(mv);morphAmountLabel.setVisible(mv);morphCurveLabel.setVisible(mv);morphInfo.setVisible(mv);for(auto& t:nxToggles)t.setVisible(xy);for(auto& t:nxSliders)t.setVisible(xy);for(auto& t:nxSliderLabels)t.setVisible(xy);for(int j=0;j<2;++j){nxMacros[j].setVisible(xy);nxMacroLabels[j].setVisible(xy);nxCCLabels[j].setVisible(xy);nxLearn[j].setVisible(xy);nxClear[j].setVisible(xy);}}
  juce::ComboBox dragSource;ModDrag dragChip;juce::Label dragStatus;CustomRouteCurve customCurve;juce::TextButton curveButton{"COURBE"};bool curvePage=false;
  bool matrixPage=false,macroPage=false;int matrixBank=0,detailRow=0;juce::TextButton macroButton{"MACROS"};juce::Label detailLabel,detailLive;juce::ComboBox detailOsc,detailCurve;juce::Slider detailSmooth;std::unique_ptr<CA> detailOscAtt,detailCurveAtt;std::unique_ptr<SA> detailSmoothAtt;
  std::array<juce::Slider,8> macroKnobs;std::array<juce::Label,8> macroLabels;std::array<std::unique_ptr<SA>,8> macroAtt;
  void routeTo(int source,int dest,bool individual){if(dest<=0||dest>cosmos::matrixDestCount||source==0||source>=cosmos::matrixSourceCount)return;if(p.learnRow.load()>=0||p.learnResult.load()>=0){dragStatus.setText("MIDI Learn en cours",juce::dontSendNotification);return;}int free=-1;auto patch=p.patch();for(int i=0;i<64;++i)if(!patch.matrix[i].enabled&&patch.matrix[i].source==0){free=i;break;}if(free<0){dragStatus.setText("Matrice pleine",juce::dontSendNotification);return;}auto set=[&](const char* key,float v){if(auto* par=p.state.getParameter(mid(free,key))){par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(v));par->endChangeGesture();}};set("curve",0);set("smoothing",0);set("destination",float(dest));set("layer",float(selected+1));set("oscillator",individual?float(selectedOsc+1):0.f);set("amount",.25f);set("polarity",source>0&&source<=8?1.f:0.f);if(source>0){set("source",float(source));set("enabled",1);dragStatus.setText("Route "+juce::String(free+1),juce::dontSendNotification);}else{set("enabled",0);p.learnResult.store(-1);p.learnRow.store(free);dragStatus.setText(juce::String::fromUTF8("MIDI Learn…"),juce::dontSendNotification);}}
  void setupTarget(ModSlider& s,int d,bool individual=false){s.destination=d;s.individual=individual;if(d>0){s.assign=[this,d,individual](int source){routeTo(source,d,individual);};s.setTooltip(juce::String::fromUTF8("Déposer une source / clic droit : MIDI Learn CC"));}}
  void updateHalo(ModSlider& s,const cosmos::Patch& patch){if(!s.isVisible()||s.destination==0)return;float sum=0;bool assigned=false;for(int i=0;i<64;++i){const auto& m=patch.matrix[i];if(cosmos::validRoute(m)&&m.destination==s.destination&&(m.layer==0||m.layer==selected+1)&&(!s.individual||m.oscillator==0||m.oscillator==selectedOsc+1)&& (s.individual||m.oscillator==0)){assigned=true;sum+=p.matrixView[i].load(std::memory_order_relaxed);}}float q=std::clamp(sum,-1.f,1.f);auto& props=s.getProperties();if(bool(props.getWithDefault("modAssigned",false))!=assigned||std::abs(float(props.getWithDefault("modValue",0.f))-q)>.005f){props.set("modAssigned",assigned);props.set("modValue",q);s.repaint();}}
  void bindDetail(int row){detailRow=row;int i=matrixBank*8+row;detailOscAtt.reset();detailCurveAtt.reset();detailSmoothAtt.reset();detailOscAtt=std::make_unique<CA>(p.state,mid(i,"oscillator"),detailOsc);detailCurveAtt=std::make_unique<CA>(p.state,mid(i,"curve"),detailCurve);detailSmoothAtt=std::make_unique<SA>(p.state,mid(i,"smoothing"),detailSmooth);detailLabel.setText("Route "+juce::String(i+1),juce::dontSendNotification);for(int j=0;j<8;++j)matrixNumbers[j].setToggleState(j==row,juce::dontSendNotification);}juce::TextButton matrixButton{"MATRICE"};std::array<juce::TextButton,8> matrixBanks;
  std::array<juce::Label,7> matrixHeaders;std::array<RouteNumber,8> matrixNumbers;std::array<juce::ToggleButton,8> matrixEnabled;std::array<std::array<juce::ComboBox,4>,8> matrixBoxes;std::array<juce::Slider,8> matrixAmounts;
  std::array<std::unique_ptr<BA>,8> matrixEnabledAtt;std::array<std::array<std::unique_ptr<CA>,4>,8> matrixChoiceAtt;std::array<std::unique_ptr<SA>,8> matrixAmountAtt;
  void bindMatrix(int bank){matrixBank=bank;for(int row=0;row<8;++row){int i=bank*8+row;matrixEnabledAtt[row].reset();matrixAmountAtt[row].reset();for(auto& a:matrixChoiceAtt[row])a.reset();matrixEnabledAtt[row]=std::make_unique<BA>(p.state,mid(i,"enabled"),matrixEnabled[row]);for(int j=0;j<4;++j)matrixChoiceAtt[row][j]=std::make_unique<CA>(p.state,mid(i,matrixKeys[j+1]),matrixBoxes[row][j]);matrixAmountAtt[row]=std::make_unique<SA>(p.state,mid(i,"amount"),matrixAmounts[row]);matrixNumbers[row].setButtonText(juce::String(i+1));matrixBanks[row].setToggleState(row==bank,juce::dontSendNotification);}bindDetail(detailRow);}
  bool envPage=false;int selectedEnv=0;juce::TextButton envButton{"ENVELOPPES"};std::array<juce::TextButton,12> envTabs;
  ModEnvelopeView envView;FreeEnvelopeEditor freeView;juce::ToggleButton freeToggle{"Points libres"};std::unique_ptr<BA> freeToggleAtt;
  void layoutFree(bool free){envView.setVisible(!free);freeView.setVisible(free);freeToggle.setVisible(true);// Preserve validated v0.5.6 geometry clearance.
    freeToggle.setBounds(free?310:460,free?465:396,130,19);envBoxLabels[0].setBounds(310,398,145,18);for(int j=0;j<6;++j){int x=310+285*(j%3),y=(free?492:398)+50*(j/3);envBoxes[j].setVisible(!free||(j!=0&&j!=2));envBoxLabels[j].setVisible(!free||(j!=0&&j!=2));if(j!=0||free)envBoxLabels[j].setBounds(x,y,270,18);envBoxes[j].setBounds(x,y+19,270,27);}for(int j=0;j<9;++j){bool show=!free||j==4||j==5||j==7||j==8;envKnobs[j].setVisible(show);envLabels[j].setVisible(show);int slot=j==4?0:j==5?1:j==7?2:3;int x=free?310+216*slot:310+172*(j%5),y=free?600:501+108*(j/5);envLabels[j].setBounds(x,y,free?200:162,19);envKnobs[j].setBounds(x+(free?44:25),y+20,112,83);}envLabels[5].setText(free?juce::String::fromUTF8("Durée totale"):juce::String::fromUTF8("Durée segment"),juce::dontSendNotification);}std::array<juce::ComboBox,6> envBoxes;std::array<juce::Label,6> envBoxLabels;std::array<juce::Slider,9> envKnobs;std::array<juce::Label,9> envLabels;std::array<std::unique_ptr<CA>,6> envChoiceAtt;std::array<std::unique_ptr<SA>,9> envSliderAtt;
  void bindEnvelope(int i){selectedEnv=i;freeToggleAtt.reset();freeToggleAtt=std::make_unique<BA>(p.state,eid(i,"freeEnabled"),freeToggle);for(auto& a:envChoiceAtt)a.reset();for(auto& a:envSliderAtt)a.reset();for(int j=0;j<6;++j)envChoiceAtt[j]=std::make_unique<CA>(p.state,eid(i,envKeys[j]),envBoxes[j]);for(int j=0;j<9;++j)envSliderAtt[j]=std::make_unique<SA>(p.state,eid(i,envKeys[j+6]),envKnobs[j]);for(int j=0;j<12;++j)envTabs[j].setToggleState(i==j,juce::dontSendNotification);}
  int selectedLfo=0;juce::TextButton lfoButton{"LFO"};std::array<juce::TextButton,8> lfoTabs;
  LfoOverview lfoOverview;std::array<juce::ComboBox,6> lfoBoxes;std::array<juce::Label,6> lfoBoxLabels;std::array<juce::Slider,3> lfoKnobs;std::array<juce::Label,3> lfoLabels;std::array<std::unique_ptr<CA>,6> lfoChoiceAtt;std::array<std::unique_ptr<SA>,3> lfoSliderAtt;
  void bindLfo(int i){selectedLfo=i;for(auto& a:lfoChoiceAtt)a.reset();for(auto& a:lfoSliderAtt)a.reset();for(int j=0;j<6;++j)lfoChoiceAtt[j]=std::make_unique<CA>(p.state,lid(i,lfoKeys[j<4?j:j+3]),lfoBoxes[j]);for(int j=0;j<3;++j)lfoSliderAtt[j]=std::make_unique<SA>(p.state,lid(i,lfoKeys[j+4]),lfoKnobs[j]);for(int j=0;j<8;++j)lfoTabs[j].setToggleState(i==j,juce::dontSendNotification);}
  void setLfoPage(bool show){nexusPage=false;morphPage=false;motionPage=false;trajectoryPage=false;snapshotPage=false;mutationPage=false;fxPage=false;curvePage=false;macroPage=false;matrixPage=false;envPage=false;lfoPage=show;filterPage=false;filterModPage=false;setOscPage(false);if(show)bindLfo(selectedLfo);}
  juce::TextButton filterModButton{"MODULATION"};
  std::array<juce::Slider,9> filterModKnobs;std::array<juce::Label,9> filterModText;std::array<std::unique_ptr<SA>,9> filterModAtt;
  juce::ToggleButton filterAuto{"Compensation auto"};std::unique_ptr<BA> filterAutoAtt;FilterResponse filterResponse;
  juce::TextButton filterButton{"FILTRES"};juce::ComboBox filterA,filterB,filterRoute;
  std::array<ModSlider,8> filterKnobs;std::array<juce::Label,8> filterText;
  std::array<std::unique_ptr<SA>,8> filterAtt;std::array<std::unique_ptr<CA>,3> filterChoice;
  void bindFilters(){for(auto& a:filterModAtt)a.reset();for(int j=0;j<9;++j)filterModAtt[j]=std::make_unique<SA>(p.state,id(selected,filterModKeys[j]),filterModKnobs[j]);filterAutoAtt.reset();filterAutoAtt=std::make_unique<BA>(p.state,id(selected,"fAuto"),filterAuto);for(auto& a:filterAtt)a.reset();for(auto& a:filterChoice)a.reset();for(int j=0;j<8;++j)filterAtt[j]=std::make_unique<SA>(p.state,id(selected,filterKeys[j]),filterKnobs[j]);filterChoice[0]=std::make_unique<CA>(p.state,id(selected,"fModel"),filterA);filterChoice[1]=std::make_unique<CA>(p.state,id(selected,"f2Model"),filterB);filterChoice[2]=std::make_unique<CA>(p.state,id(selected,"fRoute"),filterRoute);}
  void setFilterPage(bool show){if(!show)filterModPage=false;filterPage=show;setOscPage(false);bindFilters();}
  juce::ComboBox tableBox;juce::TextButton tableImport{"Importer table WAV"};std::unique_ptr<CA> tableAtt;
  juce::TextButton grainButton{"GRAINS"};
  std::array<ModSlider,9> grainKnobs;
  std::array<juce::Label,9> grainLabels;
  std::array<juce::ToggleButton,3> grainToggles;
  juce::ComboBox grainWindowBox,grainSourceBox;
  std::array<std::unique_ptr<SA>,9> grainAtt;
  std::array<std::unique_ptr<BA>,3> grainToggleAtt;
  std::unique_ptr<CA> grainWindowAtt,grainSourceAtt;
  void grainVisibility(){
    bool show=oscPage&&grainPage;
    grainButton.setVisible(oscPage);grainButton.setButtonText(show?juce::String::fromUTF8("SYNTHÈSE"):"GRAINS");
    for(int j=0;j<9;++j){oscKnobs[j].setVisible(oscPage&&!show);oscLabels[j].setVisible(oscPage&&!show);grainKnobs[j].setVisible(show);grainLabels[j].setVisible(show);}
    oscSync.setVisible(oscPage&&!show);oscRing.setVisible(oscPage&&!show);
    for(auto& t:grainToggles)t.setVisible(show);
    grainWindowBox.setVisible(show);grainSourceBox.setVisible(show);
    oscWave.setVisible(oscPage&&!show);tableBox.setVisible(oscPage&&!show&&oscMode.getSelectedId()==2);tableImport.setVisible(oscPage&&!show&&oscMode.getSelectedId()==2);
    repaint();
  }
  void setOscPage(bool show){
    if(show)filterPage=false;oscPage=show;oscPageButton.setButtonText(show?"COUCHE":"OSCILLATEURS");
    wave.setVisible(!show&&!filterPage&&!lfoPage);enabled.setVisible(!show&&!filterPage&&!lfoPage);
    lfoButton.setButtonText(lfoPage?"COUCHE":"LFO");bool lf=lfoPage&&!envPage&&!matrixPage&&!nexusPage,ev=lfoPage&&envPage&&!matrixPage,mx=lfoPage&&matrixPage&&!macroPage&&!curvePage,mc=lfoPage&&matrixPage&&macroPage,cv=lfoPage&&matrixPage&&curvePage;curveButton.setVisible(lfoPage&&matrixPage&&!macroPage);curveButton.setButtonText(cv?"RETOUR":"COURBE");customCurve.setVisible(cv);macroButton.setVisible(lfoPage&&matrixPage&&!curvePage);macroButton.setButtonText(mc?"ROUTAGES":"MACROS");detailLabel.setVisible(mx);detailOsc.setVisible(mx);detailCurve.setVisible(mx);detailSmooth.setVisible(mx);detailLive.setVisible(mx);for(int j=0;j<8;++j){macroKnobs[j].setVisible(mc);macroLabels[j].setVisible(mc);}envButton.setVisible(lfoPage&&!matrixPage&&!nexusPage);matrixButton.setVisible(lfoPage&&!nexusPage);matrixButton.setButtonText(mx?"LFO":"MATRICE");for(auto& t:matrixBanks)t.setVisible(mx);for(auto& t:matrixHeaders)t.setVisible(mx);for(int row=0;row<8;++row){matrixNumbers[row].setVisible(mx);matrixEnabled[row].setVisible(mx);matrixAmounts[row].setVisible(mx);for(auto& b:matrixBoxes[row])b.setVisible(mx);}envButton.setButtonText(ev?"LFO":"ENVELOPPES");for(auto& t:lfoTabs)t.setVisible(lf);lfoOverview.setVisible(lf);for(int j=0;j<6;++j){lfoBoxes[j].setVisible(lf);lfoBoxLabels[j].setVisible(lf);envBoxes[j].setVisible(ev);envBoxLabels[j].setVisible(ev);}for(int j=0;j<3;++j){lfoKnobs[j].setVisible(lf);lfoLabels[j].setVisible(lf);}for(auto& t:envTabs)t.setVisible(ev);envView.setVisible(ev);freeView.setVisible(false);freeToggle.setVisible(ev);for(int j=0;j<9;++j){envKnobs[j].setVisible(ev);envLabels[j].setVisible(ev);}
    filterButton.setVisible(!show&&!lfoPage);filterButton.setButtonText(filterPage?"COUCHE":"FILTRES");oscPageButton.setVisible(!filterPage&&!lfoPage);
    bool mainFilter=filterPage&&!filterModPage,modFilter=filterPage&&filterModPage;filterModButton.setVisible(filterPage);filterModButton.setButtonText(modFilter?juce::String::fromUTF8("RÉPONSE"):"MODULATION");filterAuto.setVisible(modFilter);filterResponse.setVisible(mainFilter);filterA.setVisible(mainFilter);filterB.setVisible(mainFilter);filterRoute.setVisible(mainFilter);for(int j=0;j<8;++j){filterKnobs[j].setVisible(mainFilter);filterText[j].setVisible(mainFilter);}for(int j=0;j<9;++j){filterModKnobs[j].setVisible(modFilter);filterModText[j].setVisible(modFilter);}
    for(int j=0;j<8;++j){knobs[j].setVisible(!show&&!filterPage&&!lfoPage);labels[j].setVisible(!show&&!filterPage&&!lfoPage);}
    for(auto& t:oscTabs)t.setVisible(show);
    for(int j=0;j<9;++j){oscKnobs[j].setVisible(show);oscLabels[j].setVisible(show);}
    oscMode.setVisible(show);oscWave.setVisible(show);oscSync.setVisible(show);oscRing.setVisible(show);
    importButton.setVisible(show);sampleLabel.setVisible(show);preview.setVisible(show);
    if(show)bindOsc(selectedOsc);grainVisibility();nexusVisibility();repaint();
  }
  void bindOsc(int o){
    selectedOsc=o;tableAtt.reset();tableAtt=std::make_unique<CA>(p.state,oid(selected,o,"tableSource"),tableBox);
    for(auto& a:grainAtt)a.reset();for(auto& a:grainToggleAtt)a.reset();grainWindowAtt.reset();grainSourceAtt.reset();
    for(int j=0;j<9;++j)grainAtt[j]=std::make_unique<SA>(p.state,oid(selected,o,grainKeys[j]),grainKnobs[j]);
    for(int j=0;j<3;++j)grainToggleAtt[j]=std::make_unique<BA>(p.state,oid(selected,o,grainFlags[j]),grainToggles[j]);
    grainWindowAtt=std::make_unique<CA>(p.state,oid(selected,o,"gWindow"),grainWindowBox);grainSourceAtt=std::make_unique<CA>(p.state,oid(selected,o,"gSource"),grainSourceBox);
    for(auto& a:oscAtt)a.reset();modeAtt.reset();oscWaveAtt.reset();syncAtt.reset();ringAtt.reset();
    for(int j=0;j<9;++j)oscAtt[j]=std::make_unique<SA>(p.state,oid(selected,o,oscKeys[j]),oscKnobs[j]);
    modeAtt=std::make_unique<CA>(p.state,oid(selected,o,"mode"),oscMode);
    oscWaveAtt=std::make_unique<CA>(p.state,o==0?id(selected,"wave"):oid(selected,o,"wave"),oscWave);
    syncAtt=std::make_unique<BA>(p.state,oid(selected,o,"sync"),oscSync);ringAtt=std::make_unique<BA>(p.state,oid(selected,o,"ring"),oscRing);
    for(int j=0;j<5;++j)oscTabs[j].setToggleState(j==o,juce::dontSendNotification);
    timerCallback();
  }
  void importTable(){
    const int k=selected,o=selectedOsc;
    chooser=std::make_unique<juce::FileChooser>("Wavetable : cycles de 2048",juce::File{},"*.wav");
    auto safe=juce::Component::SafePointer<Editor>(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe,k,o](const juce::FileChooser& f){
      if(auto* e=safe.getComponent()){
        auto file=f.getResult();if(file==juce::File{})return;
        auto error=e->p.loadTable(k,file);if(error.isNotEmpty()){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Omniscience",error);return;}
        auto set=[&](const char* key,float v){if(auto* par=e->p.state.getParameter(oid(k,o,key)))par->setValueNotifyingHost(par->convertTo0to1(v));};
        set("mode",1);set("level",1);set("tableSource",2);e->timerCallback();
      }
    });
  }
  void activateAcousticImport(int k,int o){
    auto set=[&](const juce::String& key,float v){if(auto* par=p.state.getParameter(key))par->setValueNotifyingHost(par->convertTo0to1(v));};
    set(oid(k,o,"mode"),4.f);set(oid(k,o,"level"),1.f);set(id(k,"enabled"),1.f);
    if(p.state.getRawParameterValue(id(k,"gain"))->load()<=.001f)set(id(k,"gain"),.6f);
    if(p.acousticOutputGain->load()<=.001f)set("acousticOutputGain",24.f);
  }
  juce::Component* sourceMenuAnchor(){return studio&&studio->isVisible()?studio->audioMenuAnchor():&importButton;}
  void chooseOmnisourceRoot(int k=-1,int o=-1){
    if(k<0)k=selected;if(o<0)o=selectedOsc;
    chooser=std::make_unique<juce::FileChooser>(juce::String::fromUTF8("Choisir le dossier OMNISOURCE (interne ou externe)"),Processor::libraryRoot());
    auto safe=juce::Component::SafePointer<Editor>(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectDirectories,[safe,k,o](const juce::FileChooser& f){
      if(!safe||f.getResult()==juce::File{})return;
      if(!Processor::setLibraryRoot(f.getResult()))juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"OMNISOURCE",juce::String::fromUTF8("Impossible d’enregistrer cet emplacement."));
      else safe->browseOmnisource({},k,o);
    });
  }
  void chooseOmnisourceKey(){
    chooser=std::make_unique<juce::FileChooser>(juce::String::fromUTF8("Choisir le fichier de clé privé (32 octets)"),juce::File{});
    auto safe=juce::Component::SafePointer<Editor>(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe](const juce::FileChooser& f){
      if(!safe||f.getResult()==juce::File{})return;
      if(!Processor::setLibraryKey(f.getResult()))juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"OMNISOURCE",juce::String::fromUTF8("Clé invalide ou emplacement non enregistrable (32 octets requis)."));
      else juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,"OMNISOURCE",juce::String::fromUTF8("Emplacement de la clé enregistré. Rechargez la banque. La variable OMNISOURCE_KEY_FILE reste prioritaire."));
    });
  }
  void installOmnisource(){
    if(pendingLibraryInstall.valid()){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,"OMNISOURCE","Installation en cours.");return;}
    auto root=Processor::libraryRoot();
    if(!root.isDirectory()){
      if(Processor::librarySettings().existsAsFile()||root.createDirectory().failed()){
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"OMNISOURCE",juce::String::fromUTF8("Bibliothèque inaccessible. Reconnectez le disque ou choisissez son emplacement."));return;}
    }
    chooser=std::make_unique<juce::FileChooser>(juce::String::fromUTF8("Installer une banque OMNISOURCE"),juce::File{},"*.omnisource");
    auto safe=juce::Component::SafePointer<Editor>(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe,root](const juce::FileChooser& f){
      if(!safe||f.getResult()==juce::File{}||root!=Processor::libraryRoot())return;
      if(safe->pendingLibraryInstall.valid())return;
      auto source=f.getResult();
      try{
        safe->pendingLibraryInstall=std::async(std::launch::async,[root,source]{
          using namespace cosmos::omnisource::library;
          try{return install(fs::u8path(root.getFullPathName().toStdString()),fs::u8path(source.getFullPathName().toStdString()),fs::path("User")/fs::u8path(source.getFileName().toStdString()));}
          catch(...){return InstallResult::io;}
        });
        juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon,"OMNISOURCE",juce::String::fromUTF8("Installation et vérification en arrière-plan. Laissez ce disque connecté."));
      }catch(...){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"OMNISOURCE","Installation impossible.");}
    });
  }
  void finishOmnisourceInstall(){
    using namespace cosmos::omnisource::library;
    if(!pendingLibraryInstall.valid()||pendingLibraryInstall.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
    auto result=pendingLibraryInstall.get();juce::String msg;
    switch(result){
      case InstallResult::success:msg=juce::String::fromUTF8("Banque vérifiée et installée dans User.");break;
      case InstallResult::exists:msg=juce::String::fromUTF8("Une banque porte déjà ce nom. Aucun fichier remplacé.");break;
      case InstallResult::integrity:msg=juce::String::fromUTF8("Banque invalide, corrompue ou clé absente/incorrecte.");break;
      default:msg=juce::String::fromUTF8("Installation impossible : accès, espace disque ou système de fichiers incompatible.");break;
    }
    juce::AlertWindow::showMessageBoxAsync(result==InstallResult::success?juce::MessageBoxIconType::InfoIcon:juce::MessageBoxIconType::WarningIcon,"OMNISOURCE",msg);
  }
  void searchOmnisource(int k,int o){
    auto* dialog=new juce::AlertWindow("OMNISOURCE",juce::String::fromUTF8("Rechercher un instrument, une catégorie ou un auteur."),juce::MessageBoxIconType::NoIcon);
    dialog->addTextEditor("query",{},"Recherche");
    dialog->addButton("Rechercher",1);dialog->addButton("Annuler",0);
    auto safe=juce::Component::SafePointer<Editor>(this);auto window=juce::Component::SafePointer<juce::AlertWindow>(dialog);
    dialog->enterModalState(true,juce::ModalCallbackFunction::create([safe,window,k,o](int result){if(safe&&window&&result==1)safe->browseOmnisource(window->getTextEditorContents("query"),k,o);}),true);
  }
  void browseOmnisource(juce::String query={},int k=-1,int o=-1){
    if(k<0)k=selected;if(o<0)o=selectedOsc;
    auto root=Processor::libraryRoot();
    if(!root.isDirectory()){chooseOmnisourceRoot(k,o);return;}
    std::vector<cosmos::omnisource::library::Bank> banks;
    bool exhaustive=false;try{banks=cosmos::omnisource::library::scan(std::filesystem::u8path(root.getFullPathName().toStdString()),&exhaustive);}
    catch(...){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"OMNISOURCE","Lecture du catalogue impossible.");return;}
    auto favorites=Processor::readLibraryFavorites();juce::PopupMenu menu,fav;menu.setLookAndFeel(&theme);
    juce::PopupMenu favoriteActions;int matches=0;
    for(size_t i=0;i<banks.size();++i){
      auto& b=banks[i];auto name=juce::String::fromUTF8(b.metadata.name.c_str()),category=juce::String::fromUTF8(b.metadata.category.c_str());
      auto path=b.relative.generic_u8string();auto label=name+juce::String::fromUTF8(" — ")+juce::String::fromUTF8(reinterpret_cast<const char*>(path.c_str()));
      if(query.isNotEmpty()&&!(label+" "+category+" "+juce::String::fromUTF8(b.metadata.author.c_str())).containsIgnoreCase(query))continue;
      ++matches;menu.addItem(int(i)+100,label,b.checksum>=0);
      bool star=b.checksum>=0&&favorites.contains(juce::String(juce::int64(b.checksum)));
      favoriteActions.addItem(int(i)+2000,(star?"Retirer : ":"Ajouter : ")+label,b.checksum>=0);
      if(star)fav.addItem(int(i)+100,label);
    }
    menu.addSeparator();menu.addItem(1,juce::String::fromUTF8("Rechercher un instrument…"));menu.addItem(3,juce::String::fromUTF8("Changer le dossier de bibliothèque…"));
    juce::PopupMenu advanced;advanced.addItem(2,juce::String::fromUTF8("Copier une banque dans la bibliothèque…"));advanced.addItem(4,juce::String::fromUTF8("Choisir la clé locale…"));advanced.addItem(5,juce::String::fromUTF8("Oublier la clé locale"));if(favoriteActions.getNumItems()>0)advanced.addSubMenu(juce::String::fromUTF8("Gérer les favoris"),favoriteActions);menu.addSubMenu(juce::String::fromUTF8("Gestion avancée"),advanced);
    if(fav.getNumItems()>0)menu.addSubMenu("Favoris",fav);
    if(matches==0)menu.addItem(6,juce::String::fromUTF8("Aucune banque trouvée dans ce dossier"),false);
    if(!exhaustive)menu.addItem(7,juce::String::fromUTF8("Recherche limitée : choisissez un dossier plus précis"),false);
    auto safe=juce::Component::SafePointer<Editor>(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(sourceMenuAnchor()),[safe,k,o,root,banks=std::move(banks),query](int choice){
      if(!safe||choice<=0||root!=Processor::libraryRoot())return;
      if(choice==1){safe->searchOmnisource(k,o);return;}if(choice==2){safe->installOmnisource();return;}if(choice==3){safe->chooseOmnisourceRoot(k,o);return;}if(choice==4){safe->chooseOmnisourceKey();return;}
      if(choice==5){if(!Processor::setLibraryKey({}))juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"OMNISOURCE",juce::String::fromUTF8("Impossible d’oublier cet emplacement."));return;}
      if(choice>=2000&&size_t(choice-2000)<banks.size()){if(!Processor::toggleLibraryFavorite(banks[size_t(choice-2000)].checksum))juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"OMNISOURCE",juce::String::fromUTF8("Favori non enregistré."));return;}
      if(choice<100||size_t(choice-100)>=banks.size())return;
      auto& bank=banks[size_t(choice-100)];auto relative=bank.relative.generic_u8string();
      auto file=Processor::libraryResolve(juce::String::fromUTF8(reinterpret_cast<const char*>(relative.c_str())),bank.checksum);
      auto error=safe->p.loadOmnisource(k,o,file,bank.checksum);
      if(error.isNotEmpty()){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"OMNISOURCE",error);return;}
      safe->activateAcousticImport(k,o);safe->timerCallback();
    });
  }
  void inspectOmnisource(){
    const int k=selected,o=selectedOsc;
    chooser=std::make_unique<juce::FileChooser>(juce::String::fromUTF8("Charger une banque OMNISOURCE"),Processor::libraryRoot(),"*.omnisource");
    auto safe=juce::Component::SafePointer<Editor>(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe,k,o](const juce::FileChooser& f){
      if(!safe||f.getResult()==juce::File{})return;
      auto error=safe->p.loadOmnisource(k,o,f.getResult());
      if(error.isNotEmpty()){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"OMNISOURCE",error);return;}
      safe->activateAcousticImport(k,o);
      safe->timerCallback();
    });
  }
  void importSample(){showSourceMenu(selected,selectedOsc,grainPage);}
  void showSourceMenu(int k,int o,bool granular){
    juce::PopupMenu menu,advanced;menu.setLookAndFeel(&theme);
    menu.addItem(1,juce::String::fromUTF8("Charger depuis ma bibliothèque…"));
    menu.addItem(2,juce::String::fromUTF8("Ouvrir un fichier OMNISOURCE…"));
    menu.addItem(3,juce::String::fromUTF8("Importer un SFZ et jouer…"));
    menu.addItem(4,juce::String::fromUTF8("Ouvrir un WAV / AIFF…"));
    menu.addSeparator();menu.addItem(5,juce::String::fromUTF8("Convertir un SFZ (sans charger)…"));
    menu.addItem(6,juce::String::fromUTF8("Retrouver une banque : choisir son dossier…"));
    menu.addItem(7,"Retirer la banque de cet oscillateur",p.recalledOmnisource(k,o).isNotEmpty());
    advanced.addItem(8,juce::String::fromUTF8("Copier une banque dans la bibliothèque…"));advanced.addItem(9,juce::String::fromUTF8("Choisir la clé locale…"));
    menu.addSubMenu(juce::String::fromUTF8("Gestion avancée"),advanced);
    if(p.recalledOmnisource(k,o).isNotEmpty())addAcousticPerformanceMenu(menu,p,0,k,o);
    auto safe=juce::Component::SafePointer<Editor>(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(sourceMenuAnchor()),[safe,k,o,granular](int choice){
      if(!safe)return;
      if(choice==1)safe->browseOmnisource({},k,o);
      else if(choice==2)safe->importAudioSource(k,o,granular,2);
      else if(choice==3)safe->importAudioSource(k,o,granular,3);
      else if(choice==4)safe->importAudioSource(k,o,granular,4);
      else if(choice==5)safe->importAudioSource(k,o,granular,5);
      else if(choice==6)safe->chooseOmnisourceRoot(k,o);
      else if(choice==7){safe->p.rememberOmnisource(k,o,{});safe->timerCallback();}
      else if(choice==8)safe->installOmnisource();
      else if(choice==9)safe->chooseOmnisourceKey();
      else applyAcousticPerformanceMenu(choice,safe->p,0,k,o);
    });
  }
  void importAudioSource(int k,int o,bool importGranular,int kind=0){
    auto filter=kind==2?"*.omnisource":(kind==3||kind==5)?"*.sfz":kind==4?"*.wav;*.aif;*.aiff":"*.wav;*.aif;*.aiff;*.sfz;*.omnisource";
    chooser=std::make_unique<juce::FileChooser>(kind==5?"Convertir un SFZ en OMNISOURCE":juce::String::fromUTF8("Choisir le fichier à ouvrir"),kind==2?Processor::libraryRoot():juce::File{},filter);
    auto safe=juce::Component::SafePointer<Editor>(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe,k,o,importGranular,kind](const juce::FileChooser& f){
      if(auto* e=safe.getComponent()){
        auto file=f.getResult();if(file==juce::File{})return;
        auto bankFile=file;const bool sfz=file.hasFileExtension("sfz");const bool bank=sfz||file.hasFileExtension("omnisource");
        if(kind==5&&!sfz){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"OMNISOURCE",juce::String::fromUTF8("Sélectionnez un fichier SFZ."));return;}
        auto error=sfz?Processor::convertSfz(file,bankFile):juce::String{};
        if(kind==5){juce::AlertWindow::showMessageBoxAsync(error.isEmpty()?juce::MessageBoxIconType::InfoIcon:juce::MessageBoxIconType::WarningIcon,"OMNISOURCE",error.isEmpty()?juce::String::fromUTF8("Banque créée :\n")+bankFile.getFullPathName():error);return;}
        if(error.isEmpty())error=bank?e->p.loadOmnisource(k,o,bankFile,-1,sfz):e->p.loadSample(k,file);
        if(sfz&&bankFile!=file&&bankFile.hasFileExtension("omnisource")&&(error.isEmpty()&&e->p.recalledOmnisource(k,o)!=bankFile.getFullPathName()))bankFile.deleteFile();
        if(error.isNotEmpty()){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Omniscience",error);return;}
        if(bank)e->activateAcousticImport(k,o);
        if(!bank)e->p.rememberOmnisource(k,o,{});
        if(auto* par=e->p.state.getParameter(oid(k,o,"mode")))par->setValueNotifyingHost(par->convertTo0to1(!bank&&importGranular?5.f:4.f));
        if(auto* par=e->p.state.getParameter(oid(k,o,"gSource")))par->setValueNotifyingHost(0.f);
        if(auto* par=e->p.state.getParameter(oid(k,o,"level")))par->setValueNotifyingHost(par->convertTo0to1(1.f));
        e->timerCallback();
      }
    });
  }
  void add(juce::Component& c){canvas.addAndMakeVisible(c);}
  void label(juce::Label& l,juce::String text,float size){l.setText(text,juce::dontSendNotification);l.setFont(juce::Font(juce::FontOptions(size)));l.setColour(juce::Label::textColourId,light);l.setJustificationType(juce::Justification::centred);add(l);}
  void configure(juce::Slider& s){s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);s.setTextBoxStyle(juce::Slider::TextBoxBelow,false,85,22);add(s);}
  void filter(){visible.clear();auto q=search.getText();for(int i=0;i<370;++i)if(presetName(i).containsIgnoreCase(q))visible.push_back(i);browser.deselectAllRows();browser.updateContent();}
  int getNumRows()override{return int(visible.size());}
  void paintListBoxItem(int row,juce::Graphics& g,int w,int h,bool sel)override{if(row<0||row>=int(visible.size()))return;g.fillAll(ink);auto tile=juce::Rectangle<float>(3.f,2.f,float(std::max(1,w-6)),float(std::max(1,h-4)));g.setColour(sel?juce::Colour(0xff28485c):juce::Colour(0xff172331));g.fillRoundedRectangle(tile,5.f);if(sel){g.setColour(cyan);g.fillRoundedRectangle(4.f,5.f,3.f,float(std::max(1,h-10)),1.5f);}g.setColour(light);g.setFont(juce::Font(juce::FontOptions(14.f)));g.drawFittedText(presetName(visible[size_t(row)]),juce::Rectangle<int>(14,0,std::max(1,w-24),h),juce::Justification::centredLeft,1);}
  void selectedRowsChanged(int row)override{if(row>=0&&row<int(visible.size()))p.setCurrentProgram(visible[size_t(row)]);}
  void timerCallback()override{
    finishOmnisourceInstall();
    patchLabel.setText(p.getProgramName(p.getCurrentProgram()),juce::dontSendNotification);
    if(int learned=p.consumeLearn();learned>=0)dragStatus.setText("CC "+juce::String(learned%128)+(learned/128>=64?juce::String(learned/128==64?juce::String::fromUTF8(" → NEXUS X"):juce::String::fromUTF8(" → NEXUS Y")):juce::String::fromUTF8(" → route ")+juce::String(learned/128+1)),juce::dontSendNotification);
    if(lfoPage&&matrixPage&&!macroPage){int i=matrixBank*8+detailRow;detailLive.setText(p.learnRow.load()==i?juce::String::fromUTF8("MIDI Learn…"):juce::String("Mod. ")+juce::String(p.matrixView[i].load()*100,1)+" %",juce::dontSendNotification);}
    auto viewPatch=p.patch();if(studio&&studio->isVisible())studio->update(viewPatch);for(auto& s:knobs)updateHalo(s,viewPatch);for(auto& s:filterKnobs)updateHalo(s,viewPatch);for(auto& s:oscKnobs)updateHalo(s,viewPatch);for(auto& s:grainKnobs)updateHalo(s,viewPatch);
    if(curvePage&&lfoPage&&matrixPage)customCurve.update(viewPatch.matrix[matrixBank*8+detailRow].points);
    if(macroPage&&lfoPage&&matrixPage)for(int j=0;j<8;++j)if(!macroLabels[j].isBeingEdited()){auto name=p.state.state.getProperty(juce::Identifier(macroId(j)+"Name"),"MACRO "+juce::String(j+1)).toString();macroLabels[j].setText(name,juce::dontSendNotification);}
    if(nexusPage&&fxPage)refreshFX();if(nexusPage&&mutationPage){syncMutationHistory();mutationUndo.setEnabled(!mutationBack.empty());mutationRedo.setEnabled(!mutationForward.empty());mutationAB.setEnabled(!mutationBack.empty());}if(nexusPage&&snapshotPage)refreshSnapshots();if(nexusPage&&trajectoryPage&&snapshotSeenTrajectory!=p.trajectoryRevision.load()){snapshotSeenTrajectory=p.trajectoryRevision.load();auto t=p.readTrajectory();trajectoryEditor.set(t);trajectoryClose.setToggleState(t.closed,juce::dontSendNotification);trajectoryBezier.setToggleState(t.curve,juce::dontSendNotification);}
    if(nexusPage&&motionPage){auto clip=p.readMotion();motionGraph.update(clip,p.motionPhaseView.load(),p.motionRecording.load());motionStatus.setText(p.motionRecording.load()?juce::String::fromUTF8("Enregistrement…"):juce::String(clip.count)+juce::String::fromUTF8(" points enregistrés"),juce::dontSendNotification);}
    if(nexusPage){const auto& nx=viewPatch.nexus;std::array<float,4> w;for(int j=0;j<4;++j)w[j]=p.nexusGainView[j].load(std::memory_order_relaxed);nexusPad.update(p.nexusView[0].load(),p.nexusView[1].load(),w,nx.enabled);nxSliders[0].setEnabled(!nx.lockX);nxSliders[1].setEnabled(!nx.lockY);for(int j=0;j<2;++j){int cc=j?nx.ccY:nx.ccX;nxCCLabels[j].setText(p.learnRow.load()==64+j?juce::String::fromUTF8("En écoute…"):cc>=0?juce::String("CC ")+juce::String(cc):juce::String::fromUTF8("CC —"),juce::dontSendNotification);}}
    if(lfoPage&&!matrixPage&&!nexusPage){if(envPage){const auto& ep=viewPatch.modEnv[selectedEnv];layoutFree(ep.free.enabled);if(ep.free.enabled)freeView.update(ep.free);else envView.update(ep);}else{std::array<float,8> phases;for(int j=0;j<8;++j)phases[j]=p.lfoPhaseView[j].load(std::memory_order_relaxed);lfoOverview.update(viewPatch.lfo,selectedLfo,phases);}}
    if(filterPage&&!filterModPage){auto layer=viewPatch.layer[selected];filterResponse.update(layer.filter1,layer.filter2,p.getSampleRate()>0?p.getSampleRate():48000.);}
    if(oscPage){if(!grainPage){const bool table=oscMode.getSelectedId()==2;tableBox.setVisible(table);tableImport.setVisible(table);}const auto& l=viewPatch.layer[selected];auto o=l.osc[selectedOsc];Processor::SamplePreviewSnapshot waveform;if(o.mode==cosmos::OscMode::sample&&l.acoustic[selectedOsc])waveform=p.omnisourcePreviewSnapshot(selected,selectedOsc);else if(o.mode==cosmos::OscMode::sample||o.mode==cosmos::OscMode::granular)waveform=p.samplePreviewSnapshot(selected,o.mode==cosmos::OscMode::granular?o.grain.source:0);
      std::array<float,16> positions;for(size_t i=0;i<positions.size();++i)positions[i]=p.grainView[selected][selectedOsc][i].load(std::memory_order_relaxed);
      preview.update(o,waveform.points,waveform.available,positions,o.mode==cosmos::OscMode::sample&&l.acoustic[selectedOsc],p.engine.acousticPeak(selected,selectedOsc));sampleLabel.setText(l.acoustic[selectedOsc]?p.omnisourceName(selected,selectedOsc):o.mode==cosmos::OscMode::wavetable?(o.tableSource==2?p.tableName(selected):o.tableSource==1?juce::String::fromUTF8("Factory HD 256 × 2048"):juce::String::fromUTF8("Historique 16 × 2048")):o.mode==cosmos::OscMode::granular&&o.grain.source?juce::String("Source d'usine"):p.sampleName(selected),juce::dontSendNotification);}
  }
  void selectLayer(int k){
    selected=k;for(auto& a:att)a.reset();waveAtt.reset();enabledAtt.reset();
    for(int j=0;j<8;++j)att[j]=std::make_unique<SA>(p.state,id(k,keys[j]),knobs[j]);
    waveAtt=std::make_unique<CA>(p.state,id(k,"wave"),wave);enabledAtt=std::make_unique<BA>(p.state,id(k,"enabled"),enabled);
    for(int j=0;j<4;++j)tabs[j].setToggleState(j==k,juce::dontSendNotification);
    layerTitle.setText(juce::String::fromUTF8("ÉDITION DE LA COUCHE ")+juce::String::charToString(juce::juce_wchar('A'+k)),juce::dontSendNotification);
    if(oscPage)bindOsc(selectedOsc);if(filterPage)bindFilters();
  }
public:
  explicit Editor(Processor& pr):AudioProcessorEditor(pr),p(pr){
    setLookAndFeel(&theme);addAndMakeVisible(canvas);canvas.setSize(1200,760);
    search.setTextToShowWhenEmpty(juce::String::fromUTF8("Rechercher un preset…"),juce::Colour(0xff91a8c0));search.setColour(juce::TextEditor::backgroundColourId,ink);search.setColour(juce::TextEditor::textColourId,light);search.onTextChange=[this]{filter();};add(search);
    browser.setModel(this);browser.setRowHeight(28);add(browser);filter();
    label(patchLabel,"",22);label(layerTitle,"",18);label(masterLabel,"MASTER",14);configure(master);masterAtt=std::make_unique<SA>(p.state,"master",master);
    for(int k=0;k<4;++k){tabs[k].setButtonText("COUCHE "+juce::String::charToString(juce::juce_wchar('A'+k)));tabs[k].onClick=[this,k]{selectLayer(k);};add(tabs[k]);}
    wave.addItemList({"Sinus","Dent de scie",juce::String::fromUTF8("Carrée"),"Triangle"},1);add(wave);add(enabled);
    for(int j=0;j<8;++j){configure(knobs[j]);label(labels[j],juce::String::fromUTF8(names[j]),15);}
    oscPageButton.onClick=[this]{setOscPage(!oscPage);};add(oscPageButton);
    for(int o=0;o<5;++o){oscTabs[o].setButtonText("OSC "+juce::String(o+1));oscTabs[o].onClick=[this,o]{bindOsc(o);};add(oscTabs[o]);}
    oscMode.addItemList({"Analogique","Wavetable HD","FM / PM","AM","Sample","Granulaire"},1);add(oscMode);
    oscWave.addItemList({"Sinus","Dent de scie",juce::String::fromUTF8("Carrée"),"Triangle"},1);add(oscWave);
    importButton.setButtonText("SOURCES AUDIO...");
    importButton.onClick=[this]{importSample();};add(importButton);label(sampleLabel,"Aucun sample",11);add(preview);
    tableBox.addItemList({"Historique 16","Factory HD 256","WAV personnel"},1);add(tableBox);tableImport.onClick=[this]{importTable();};add(tableImport);
    preview.onLoopEdit=[this](int handle,float q,bool begin,bool end){
      auto* par=p.state.getParameter(oid(selected,selectedOsc,handle==1?"gStart":"gEnd"));if(!par)return;
      auto z=p.patch().layer[selected].osc[selectedOsc].grain;
      float value=handle==1?juce::jlimit(0.f,std::max(0.f,z.loopEnd-.001f),q):juce::jlimit(std::min(1.f,z.loopStart+.001f),1.f,q);
      if(begin)par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(value));if(end)par->endChangeGesture();timerCallback();
    };
    for(int j=0;j<9;++j){configure(oscKnobs[j]);label(oscLabels[j],juce::String::fromUTF8(oscNames[j]),13);}
    add(oscSync);add(oscRing);
    grainButton.onClick=[this]{grainPage=!grainPage;grainVisibility();};add(grainButton);
    for(int j=0;j<9;++j){configure(grainKnobs[j]);label(grainLabels[j],juce::String::fromUTF8(grainNames[j]),13);}
    const char* flagNames[]={"Freeze","Reverse","Tempo"};
    for(int j=0;j<3;++j){grainToggles[j].setButtonText(flagNames[j]);add(grainToggles[j]);}
    grainWindowBox.addItemList({"Hann","Triangle",juce::String::fromUTF8("Trapèze")},1);add(grainWindowBox);
    grainSourceBox.addItemList({"Sample personnel","Cosmic Analog","Metal Resonance","Nebula Noise","Crystal Bell"},1);add(grainSourceBox);
    filterA.addItemList(filterNames,1);filterB.addItemList(filterNames,1);filterRoute.addItemList({juce::String::fromUTF8("Série"),juce::String::fromUTF8("Parallèle")},1);add(filterA);add(filterB);add(filterRoute);add(filterAuto);add(filterResponse);filterResponse.onCutoff=[this](int which,float hz,bool begin,bool end){if(auto* par=p.state.getParameter(id(selected,which==0?"cutoff":"f2Cutoff"))){if(begin)par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(juce::jlimit(20.f,20000.f,hz)));if(end)par->endChangeGesture();}};for(int j=0;j<8;++j){configure(filterKnobs[j]);label(filterText[j],juce::String::fromUTF8(filterLabels[j]),14);}
    for(int j=0;j<9;++j){configure(filterModKnobs[j]);label(filterModText[j],juce::String::fromUTF8(filterModLabels[j]),14);}
    filterModButton.onClick=[this]{filterModPage=!filterModPage;setOscPage(false);};add(filterModButton);
    filterButton.onClick=[this]{setFilterPage(!filterPage);};add(filterButton);
    lfoButton.onClick=[this]{setLfoPage(!lfoPage);};add(lfoButton);for(int j=0;j<8;++j){lfoTabs[j].setButtonText("LFO "+juce::String(j+1));lfoTabs[j].onClick=[this,j]{bindLfo(j);};add(lfoTabs[j]);}
    add(lfoOverview);const juce::StringArray* lists[]={&lfoShapes,&lfoDest,&lfoLayers,&lfoDivisions,&lfoPolarities,&lfoModes};const char* boxNames[]={"Forme","Destination","Couche cible","Synchronisation","Polarité","Déclenchement"};const char* knobNames[]={"Fréquence (Hz)","Profondeur","Phase initiale"};
    for(int j=0;j<6;++j){lfoBoxes[j].addItemList(*lists[j],1);add(lfoBoxes[j]);label(lfoBoxLabels[j],juce::String::fromUTF8(boxNames[j]),14);}for(int j=0;j<3;++j){configure(lfoKnobs[j]);label(lfoLabels[j],juce::String::fromUTF8(knobNames[j]),15);}
    envButton.onClick=[this]{envPage=!envPage;setOscPage(false);if(envPage)bindEnvelope(selectedEnv);else bindLfo(selectedLfo);};add(envButton);
    for(int j=0;j<12;++j){envTabs[j].setButtonText("ENV "+juce::String(j+1));envTabs[j].onClick=[this,j]{bindEnvelope(j);};add(envTabs[j]);}
    const juce::StringArray* envLists[]={&envModes,&envPlay,&envCurves,&envSync,&lfoDest,&lfoLayers};const char* envBoxNames[]={"Structure","Lecture","Courbe","Unité de temps","Destination","Couche cible"};const char* envKnobNames[]={"Attaque","Maintien","Déclin","Sustain","Relâchement","Durée segment","Niveau segment","Profondeur","Vélocité"};
    for(int j=0;j<6;++j){envBoxes[j].addItemList(*envLists[j],1);add(envBoxes[j]);label(envBoxLabels[j],juce::String::fromUTF8(envBoxNames[j]),13);}
    for(int j=0;j<9;++j){configure(envKnobs[j]);label(envLabels[j],juce::String::fromUTF8(envKnobNames[j]),13);}
    add(freeView);add(freeToggle);freeView.onEdit=[this](const cosmos::FreeEnvelope& f){auto set=[&](int j,float v){if(auto* par=p.state.getParameter(eid(selectedEnv,freeKey(j).toRawUTF8()))){if(std::abs(par->convertFrom0to1(par->getValue())-v)<1e-6f)return;par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(v));par->endChangeGesture();}};for(int j=0;j<16;++j){set(2+j,f.x[j]);set(18+j,f.y[j]);set(34+j,float(f.curve[j]));}set(1,float(f.count));};
    add(envView);envView.onEdit=[this](int which,float v,bool begin,bool end){if(auto* par=p.state.getParameter(eid(selectedEnv,which?"segmentLevel":"sustain"))){if(begin)par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(v));if(end)par->endChangeGesture();}};
    matrixButton.onClick=[this]{curvePage=false;macroPage=false;matrixPage=!matrixPage;envPage=false;setOscPage(false);if(matrixPage)bindMatrix(matrixBank);else bindLfo(selectedLfo);};add(matrixButton);
    const char* headers[]={"N°","Actif","Source","Destination","Couche","Polarité","Profondeur"};
    for(int j=0;j<7;++j)label(matrixHeaders[j],juce::String::fromUTF8(headers[j]),13);
    const juce::StringArray polarity{"Unipolaire","Bipolaire"};const juce::StringArray* matrixLists[]={&matrixSources,&matrixDests,&lfoLayers,&polarity};
    for(int row=0;row<8;++row){matrixBanks[row].setButtonText(juce::String(row*8+1)+juce::String::fromUTF8("–")+juce::String(row*8+8));matrixBanks[row].onClick=[this,row]{bindMatrix(row);};add(matrixBanks[row]);add(matrixNumbers[row]);matrixNumbers[row].onClick=[this,row]{bindDetail(row);};matrixNumbers[row].onLearn=[this,row]{bindDetail(row);p.learnResult.store(-1);p.learnRow.store(matrixBank*8+row);detailLive.setText(juce::String::fromUTF8("MIDI Learn…"),juce::dontSendNotification);};matrixNumbers[row].setTooltip(juce::String::fromUTF8("Clic : détails / clic droit : MIDI Learn CC"));add(matrixEnabled[row]);for(int j=0;j<4;++j){matrixBoxes[row][j].addItemList(*matrixLists[j],1);add(matrixBoxes[row][j]);}matrixAmounts[row].setSliderStyle(juce::Slider::LinearHorizontal);matrixAmounts[row].setTextBoxStyle(juce::Slider::TextBoxRight,false,48,24);add(matrixAmounts[row]);}
    macroButton.onClick=[this]{curvePage=false;macroPage=!macroPage;setOscPage(false);if(!macroPage)bindMatrix(matrixBank);};add(macroButton);
    for(int j=0;j<8;++j){configure(macroKnobs[j]);label(macroLabels[j],"MACRO "+juce::String(j+1),15);macroAtt[j]=std::make_unique<SA>(p.state,macroId(j),macroKnobs[j]);macroLabels[j].setEditable(false,true,false);macroLabels[j].onTextChange=[this,j]{auto name=macroLabels[j].getText().trim().substring(0,24);p.state.state.setProperty(juce::Identifier(macroId(j)+"Name"),name,nullptr);};}
    label(detailLabel,"Route",13);label(detailLive,"",12);detailOsc.addItemList(matrixOscs,1);detailOsc.setTooltip("Oscillateur cible (destinations oscillateurs uniquement)");add(detailOsc);detailCurve.addItemList(matrixCurves,1);detailCurve.setTooltip("Courbe de transformation");add(detailCurve);detailSmooth.setSliderStyle(juce::Slider::LinearHorizontal);detailSmooth.setTextBoxStyle(juce::Slider::TextBoxRight,false,55,24);detailSmooth.setTextValueSuffix(" ms");detailSmooth.setTooltip("Lissage MIDI");add(detailSmooth);
    dragSource.addItemList(matrixSources,1);dragSource.setSelectedId(2,juce::dontSendNotification);add(dragSource);dragChip.setButtonText("GLISSER");dragChip.source=[this]{return dragSource.getSelectedId()-1;};dragChip.setTooltip(juce::String::fromUTF8("Glisser la source sur un potentiomètre compatible"));add(dragChip);label(dragStatus,"",11);
    setupTarget(knobs[0],3);setupTarget(knobs[1],4);setupTarget(knobs[2],5);setupTarget(knobs[3],1);setupTarget(filterKnobs[0],1);setupTarget(filterKnobs[1],11);setupTarget(filterKnobs[3],2);setupTarget(filterKnobs[4],12);setupTarget(oscKnobs[1],5,true);setupTarget(oscKnobs[5],6,true);setupTarget(oscKnobs[6],10,true);setupTarget(oscKnobs[7],9,true);setupTarget(grainKnobs[1],8,true);setupTarget(grainKnobs[2],7,true);
    curveButton.onClick=[this]{curvePage=!curvePage;setOscPage(false);};add(curveButton);add(customCurve);customCurve.onEdit=[this](int j,float v,bool begin,bool end){int i=matrixBank*8+detailRow;if(auto* par=p.state.getParameter(mid(i,matrixKeys[9+j]))){if(begin)par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(v));if(end)par->endChangeGesture();}};
    mutationButton.onClick=[this]{mutationPage=!mutationPage;snapshotPage=trajectoryPage=motionPage=morphPage=false;syncMutationHistory();mutationSeed.setText(juce::String(int(p.mutationParams[2]->load())),false);nexusVisibility();};add(mutationButton);
    for(auto* c:std::array<juce::Component*,9>{&mutationGenerate,&mutationUndo,&mutationRedo,&mutationAB,&mutationSnapshot,&mutationExport,&mutationMode,&mutationAmount,&mutationSeed})add(*c);
    mutationMode.addItemList(mutationModes,1);mutationModeAtt=std::make_unique<CA>(p.state,mutationKeys[0],mutationMode);mutationAmount.setSliderStyle(juce::Slider::LinearHorizontal);mutationAmount.setTextBoxStyle(juce::Slider::TextBoxRight,false,70,22);mutationAmountAtt=std::make_unique<SA>(p.state,mutationKeys[1],mutationAmount);mutationSeed.setInputRestrictions(8,"0123456789");mutationSeed.onTextChange=[this]{if(auto* par=p.state.getParameter(mutationKeys[2]))par->setValueNotifyingHost(par->convertTo0to1(float(std::clamp(mutationSeed.getText().getIntValue(),1,16777215))));};
    const char* mn[]={"Protéger accordage","Protéger volume","Oscillateurs","Wavetable","FM / AM","Granulaire","Filtres","Enveloppes","LFO","Matrice"};for(int j=0;j<10;++j){mutationToggles[j].setButtonText(juce::String::fromUTF8(mn[j]));add(mutationToggles[j]);mutationToggleAtt[j]=std::make_unique<BA>(p.state,mutationKeys[j+3],mutationToggles[j]);}
    label(mutationAmountLabel,juce::String::fromUTF8("Intensité"),14);label(mutationSeedLabel,"Graine",14);label(mutationInfo,juce::String::fromUTF8("Mutation déterministe et non destructive pour les presets Factory"),15);
    mutationGenerate.onClick=[this]{generateMutation();};mutationUndo.onClick=[this]{syncMutationHistory();if(!mutationBack.empty()){p.applyMutation(mutationBack.back(),false);mutationForward.push_back(std::move(mutationBack.back()));mutationBack.pop_back();mutationOriginal=false;}};mutationRedo.onClick=[this]{syncMutationHistory();if(!mutationForward.empty()){p.applyMutation(mutationForward.back(),true);mutationBack.push_back(std::move(mutationForward.back()));mutationForward.pop_back();mutationOriginal=false;}};mutationAB.onClick=[this]{syncMutationHistory();if(!mutationBack.empty()){mutationOriginal=!mutationOriginal;p.applyMutation(mutationBack.back(),!mutationOriginal);}};mutationSnapshot.onClick=[this]{p.captureSnapshot(snapshotSelected,"Mutation "+juce::String(int(p.mutationParams[2]->load())),1);};
    mutationExport.onClick=[this]{chooser=std::make_unique<juce::FileChooser>("Exporter preset Omniscience",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Mutation.omniscience"),"*.omniscience");auto safe=juce::Component::SafePointer<Editor>(this);chooser->launchAsync(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::canSelectFiles|juce::FileBrowserComponent::warnAboutOverwriting,[safe](const juce::FileChooser& f){if(safe&&f.getResult()!=juce::File()){juce::MemoryBlock b;safe->p.getStateInformation(b);bool ok=f.getResult().withFileExtension("omniscience").replaceWithData(b.getData(),b.getSize());safe->mutationInfo.setText(ok?juce::String::fromUTF8("Preset exporté"):juce::String::fromUTF8("Échec de l'export"),juce::dontSendNotification);}});};
    add(fxButton);fxButton.onClick=[this]{if(fxPage){showNexus(false);}else{showNexus(true);fxPage=true;nexusVisibility();bindFX();refreshFX();}};
    const char* rackNames[]={"A","B","C","D","MASTER"};for(int j=0;j<5;++j){add(fxRackButtons[j]);fxRackButtons[j].setButtonText(rackNames[j]);fxRackButtons[j].onClick=[this,j]{fxRack=j;bindFX();refreshFX();};}
    for(int j=0;j<8;++j){add(fxSlotButtons[j]);fxSlotButtons[j].index=j;fxSlotButtons[j].moved=[this](int a,int b){p.swapFX(fxRack,a,b);fxSlot=b;bindFX();refreshFX();};fxSlotButtons[j].onClick=[this,j]{fxSlot=j;bindFX();refreshFX();};}
    for(auto* c:std::array<juce::Component*,12>{&fxUp,&fxDown,&fxFavorite,&fxLoad,&fxPreset,&fxType,&fxMacro,&fxBrowser,&fxEnabled,&fxParallel,&fxOnlyFav,&fxSearch})add(*c);
    add(fxSync);add(fxStereo);add(fxFreeze);add(fxDelayRight);add(fxDelayTone);add(fxDelayToneLabel);add(fxEarlyLabel);add(fxModLabel);fxEarlyLabel.setText(juce::String::fromUTF8("Réflexions"),juce::dontSendNotification);fxModLabel.setText("Mod.",juce::dontSendNotification);fxDelayToneLabel.setText("Filtre feedback",juce::dontSendNotification);for(auto* s:{&fxDelayRight,&fxDelayTone}){s->setSliderStyle(juce::Slider::LinearHorizontal);s->setTextBoxStyle(juce::Slider::TextBoxRight,false,45,22);}fxDelayRight.setTooltip("Feedback droit");fxDelayTone.setTooltip(juce::String::fromUTF8("Fréquence de coupure dans la boucle"));fxStereo.setSliderStyle(juce::Slider::LinearHorizontal);fxStereo.setTextBoxStyle(juce::Slider::TextBoxRight,false,45,22);fxStereo.setTooltip(juce::String::fromUTF8("Décalage de phase stéréo"));add(fxAuto);add(fxQuality);add(fxFFT);fxFFT.addItemList({"512","1024","2048","4096"},1);fxFFT.setTooltip(juce::String::fromUTF8("Résolution FFT"));add(fxProfile);add(fxMidi);add(fxMidiClear);add(fxMeter);fxQuality.addItemList({"1x","2x","4x","8x","16x"},1);fxProfile.addItemList({"Doux",juce::String::fromUTF8("Équilibré"),"Intense"},1);fxProfile.onChange=[this]{int i=fxProfile.getSelectedId();if(i>0){int t=int(p.fxParams[fxRack][fxSlot][0]->load());if(auto* par=p.state.getParameter(fxid(fxRack,fxSlot,"output")))par->setValueNotifyingHost(par->convertTo0to1(cosmos::fxProfileTrim(t,i)));if(t>=79){auto q=cosmos::creativePreset(t,i);for(int j=0;j<2;++j)if(auto* par=p.state.getParameter(fxid(fxRack,fxSlot,fxKeys[5+j])))par->setValueNotifyingHost(q[j]);if(auto* par=p.state.getParameter(fxid(fxRack,fxSlot,"delayFreeze")))par->setValueNotifyingHost(0);return;}if(t>=64){auto q=cosmos::reverbPreset(t,i);const int keys[]={5,6,14,15,13};for(int j=0;j<5;++j)if(auto* par=p.state.getParameter(fxid(fxRack,fxSlot,fxKeys[keys[j]])))par->setValueNotifyingHost(q[j]);if(auto* par=p.state.getParameter(fxid(fxRack,fxSlot,"delayFreeze")))par->setValueNotifyingHost(0);return;}if(t>=49){auto q=cosmos::echoPreset(t,i);const int keys[]={5,6,14,15};for(int j=0;j<4;++j)if(auto* par=p.state.getParameter(fxid(fxRack,fxSlot,fxKeys[keys[j]])))par->setValueNotifyingHost(q[j]);if(auto* par=p.state.getParameter(fxid(fxRack,fxSlot,"delayFreeze")))par->setValueNotifyingHost(0);return;}for(int j=5;j<=6;++j)if(auto* par=p.state.getParameter(fxid(fxRack,fxSlot,fxKeys[j])))par->setValueNotifyingHost(i==1?.2f:i==2?.5f:.8f);}};fxMidi.onClick=[this]{p.learnRow.store(-1);p.fxLearn.store(fxRack*8+fxSlot);};fxMidiClear.onClick=[this]{p.fxLearn.store(-1);p.fxLearnResult.store(-1);if(auto* par=p.state.getParameter(fxid(fxRack,fxSlot,"cc")))par->setValueNotifyingHost(0);};
    fxType.addItemList(fxNames,1);fxMacro.addItemList(nexusMacroChoices,1);fxSearch.setTextToShowWhenEmpty(juce::String::fromUTF8("Rechercher un effet…"),juce::Colour(0xff7893aa));fxSearch.onTextChange=[this]{refreshFXBrowser();};fxOnlyFav.onClick=[this]{refreshFXBrowser();};fxFavorite.onClick=[this]{int j=std::clamp(int(p.fxParams[fxRack][fxSlot][0]->load()),0,cosmos::fxTypes-1);if(j){p.fxFav[j].store(!p.fxFav[j].load());refreshFXBrowser();}};
    fxLoad.onClick=[this]{int j=fxBrowser.getSelectedId()-1;if(j>0&&j<cosmos::fxTypes){auto* type=p.state.getParameter(fxid(fxRack,fxSlot,"type"));auto* on=p.state.getParameter(fxid(fxRack,fxSlot,"enabled"));type->setValueNotifyingHost(type->convertTo0to1(float(j)));on->setValueNotifyingHost(1);refreshFX();}};
    fxUp.onClick=[this]{if(fxSlot>0){p.swapFX(fxRack,fxSlot,fxSlot-1);--fxSlot;bindFX();refreshFX();}};fxDown.onClick=[this]{if(fxSlot<7){p.swapFX(fxRack,fxSlot,fxSlot+1);++fxSlot;bindFX();refreshFX();}};fxPreset.onClick=[this]{for(int j=2;j<18;++j)if(auto* par=p.state.getParameter(fxid(fxRack,fxSlot,fxKeys[j])))par->setValueNotifyingHost(par->getDefaultValue());};
    const char* fl[]={"Dry / Wet","Entrée","Sortie","Paramètre A","Paramètre B","Macro profondeur"};for(int j=0;j<6;++j){label(fxLabels[j],juce::String::fromUTF8(fl[j]),13);add(fxSliders[j]);fxSliders[j].setSliderStyle(juce::Slider::LinearHorizontal);fxSliders[j].setTextBoxStyle(juce::Slider::TextBoxRight,false,65,22);}bindFX();refreshFXBrowser();refreshFX();
    add(snapshotXY);snapshotXYAtt=std::make_unique<BA>(p.state,qcKeys[0],snapshotXY);for(int j=0;j<4;++j){add(snapshotCorners[j]);snapshotCorners[j].addItem("Vide",1);for(int i=1;i<=16;++i)snapshotCorners[j].addItem(juce::String::charToString(juce::juce_wchar('A'+j))+" : S"+juce::String(i),i+1);cornerAtt[j]=std::make_unique<CA>(p.state,qcKeys[j+1],snapshotCorners[j]);}
    add(motionOverdub);overdubAtt=std::make_unique<BA>(p.state,qcKeys[5],motionOverdub);add(motionQuant);motionQuant.addItemList({"Libre","1/4","1/8","1/16","1/32"},1);motionQuantAtt=std::make_unique<CA>(p.state,qcKeys[6],motionQuant);
    add(trajectoryImport);add(trajectoryExport);label(trajectoryIO,"",12);trajectoryImport.onClick=[this]{trajectoryFile(false);};trajectoryExport.onClick=[this]{trajectoryFile(true);};
    snapshotButton.onClick=[this]{snapshotPage=!snapshotPage;trajectoryPage=motionPage=morphPage=mutationPage=false;nexusVisibility();if(snapshotPage){selectSnapshot(snapshotSelected);refreshSnapshots();}};add(snapshotButton);
    for(int j=0;j<16;++j){add(snapshotSlots[j]);snapshotSlots[j].onClick=[this,j]{selectSnapshot(j);refreshSnapshots();};}
    for(auto* c:std::array<juce::Component*,13>{&snapshotCapture,&snapshotRecall,&snapshotDelete,&snapshotCopy,&snapshotPaste,&snapshotAB,&snapshotName,&snapshotColour,&snapshotMacro,&snapshotTune,&snapshotGain,&snapshotMidi,&snapshotTime})add(*c);
    snapshotColour.addItemList({"Bleu",juce::String::fromUTF8("Émeraude"),"Violet","Or","Rouge","Cyan"},1);snapshotColour.setSelectedId(1,juce::dontSendNotification);
    snapshotName.setTextToShowWhenEmpty(juce::String::fromUTF8("Nom de la mémoire"),juce::Colour(0xff7893aa));snapshotCapture.onClick=[this]{p.captureSnapshot(snapshotSelected,snapshotName.getText(),snapshotColour.getSelectedId()-1);refreshSnapshots();};snapshotRecall.onClick=[this]{p.snapshotRequest.store(snapshotSelected);};snapshotDelete.onClick=[this]{p.putSnapshot(snapshotSelected,{});selectSnapshot(snapshotSelected);refreshSnapshots();};snapshotCopy.onClick=[this]{snapshotClipboard=p.snapshotSlot(snapshotSelected);};snapshotPaste.onClick=[this]{if(snapshotClipboard.isValid()){p.putSnapshot(snapshotSelected,snapshotClipboard.createCopy());selectSnapshot(snapshotSelected);refreshSnapshots();}};snapshotAB.onClick=[this]{p.snapshotRequest.store(p.snapshotActive.load()==0?1:0);};
    snapshotTime.setSliderStyle(juce::Slider::LinearHorizontal);snapshotTime.setTextBoxStyle(juce::Slider::TextBoxRight,false,70,22);snapshotTime.setTextValueSuffix(" s");snapshotTimeAtt=std::make_unique<SA>(p.state,snapshotKeys[0],snapshotTime);snapshotMacro.addItemList(nexusMacroChoices,1);snapshotMacroAtt=std::make_unique<CA>(p.state,snapshotKeys[4],snapshotMacro);std::array<juce::ToggleButton*,3> sb{&snapshotTune,&snapshotGain,&snapshotMidi};for(int j=0;j<3;++j)snapshotToggleAtt[j]=std::make_unique<BA>(p.state,snapshotKeys[j+1],*sb[j]);label(snapshotTimeLabel,"Transition",13);label(snapshotMacroLabel,juce::String::fromUTF8("Sélection"),13);label(snapshotStatus,juce::String::fromUTF8("Sélectionner une mémoire"),13);selectSnapshot(0);refreshSnapshots();
    trajectoryButton.onClick=[this]{trajectoryPage=!trajectoryPage;motionPage=morphPage=snapshotPage=mutationPage=false;nexusVisibility();};add(trajectoryButton);add(trajectoryEditor);add(trajectoryList);add(trajectorySearch);add(trajectoryOnlyFav);add(trajectoryClose);add(trajectoryBezier);add(trajectoryEnable);add(trajectoryApply);add(trajectoryUndo);add(trajectoryRedo);add(trajectoryStar);add(trajectoryEase);add(trajectoryMacro);
    trajectorySearch.setTextToShowWhenEmpty(juce::String::fromUTF8("Rechercher…"),juce::Colour(0xff7893aa));trajectorySearch.onTextChange=[this]{refreshTrajectoryList();};trajectoryOnlyFav.onClick=[this]{refreshTrajectoryList();};trajectoryList.onChange=[this]{int i=trajectoryList.getSelectedId()-1;if(i>=0&&i<50){rememberTrajectory();p.trajectoryFactory.store(i);loadTrajectory(cosmos::factoryTrajectory(i));}};trajectoryStar.onClick=[this]{int i=p.trajectoryFactory.load();p.trajectoryFav[i].store(!p.trajectoryFav[i].load());refreshTrajectoryList();};trajectoryEditor.beforeEdit=[this]{rememberTrajectory();};trajectoryEditor.changed=[this]{p.saveTrajectory(trajectoryEditor.value());};
    trajectoryClose.onClick=[this]{rememberTrajectory();auto t=trajectoryEditor.value();t.closed=trajectoryClose.getToggleState();loadTrajectory(t);};trajectoryBezier.onClick=[this]{rememberTrajectory();auto t=trajectoryEditor.value();t.curve=trajectoryBezier.getToggleState();loadTrajectory(t);};trajectoryApply.onClick=[this]{applyTrajectory();};trajectoryUndo.onClick=[this]{if(!trajectoryBack.empty()){trajectoryForward.push_back(trajectoryEditor.value());loadTrajectory(trajectoryBack.back());trajectoryBack.pop_back();}};trajectoryRedo.onClick=[this]{if(!trajectoryForward.empty()){trajectoryBack.push_back(trajectoryEditor.value());loadTrajectory(trajectoryForward.back());trajectoryForward.pop_back();}};
    trajectoryEnableAtt=std::make_unique<BA>(p.state,trajectoryKeys[0],trajectoryEnable);trajectoryEase.addItemList({"Constante",juce::String::fromUTF8("Accélérer"),"Ralentir",juce::String::fromUTF8("Lissée")},1);trajectoryEaseAtt=std::make_unique<CA>(p.state,trajectoryKeys[5],trajectoryEase);trajectoryMacro.addItemList(nexusMacroChoices,1);trajectoryMacroAtt=std::make_unique<CA>(p.state,trajectoryKeys[7],trajectoryMacro);const char* tl[]={"Échelle X","Échelle Y","Centre X","Centre Y","Variation"};for(int j=0;j<5;++j){label(trajectoryLabels[j],juce::String::fromUTF8(tl[j]),13);trajectorySliders[j].setSliderStyle(juce::Slider::LinearHorizontal);trajectorySliders[j].setTextBoxStyle(juce::Slider::TextBoxRight,false,60,22);add(trajectorySliders[j]);trajectoryAtt[j]=std::make_unique<SA>(p.state,trajectoryKeys[j==4?6:j+1],trajectorySliders[j]);}refreshTrajectoryList();loadTrajectory(p.readTrajectory());
    motionButton.onClick=[this]{motionPage=!motionPage;morphPage=false;trajectoryPage=false;snapshotPage=mutationPage=false;nexusVisibility();};add(motionButton);add(motionGraph);add(motionRec);add(motionStop);add(motionClear);add(motionPlay);add(motionSync);motionRec.onClick=[this]{p.motionCommand.store(1);};motionStop.onClick=[this]{p.motionCommand.store(2);if(auto* par=p.state.getParameter(motionKeys[0]))par->setValueNotifyingHost(0);};motionClear.onClick=[this]{p.resetMotion();};motionPlayAtt=std::make_unique<BA>(p.state,motionKeys[0],motionPlay);motionSyncAtt=std::make_unique<BA>(p.state,motionKeys[1],motionSync);motionLength.addItemList(motionBars,1);add(motionLength);motionLengthAtt=std::make_unique<CA>(p.state,motionKeys[2],motionLength);motionMode.addItemList(motionModes,1);add(motionMode);motionModeAtt=std::make_unique<CA>(p.state,motionKeys[3],motionMode);const char* ml[]={"Vitesse","Intensité","Rotation","Durée libre (s)"};for(int j=0;j<4;++j){label(motionLabels[j],juce::String::fromUTF8(ml[j]),13);motionSliders[j].setSliderStyle(juce::Slider::LinearHorizontal);motionSliders[j].setTextBoxStyle(juce::Slider::TextBoxRight,false,65,22);add(motionSliders[j]);motionSliderAtt[j]=std::make_unique<SA>(p.state,motionKeys[4+j],motionSliders[j]);}label(motionStatus,"Aucun mouvement",13);
    morphButton.onClick=[this]{morphPage=!morphPage;motionPage=false;trajectoryPage=false;snapshotPage=mutationPage=false;nexusVisibility();};add(morphButton);const char* morphNames[]={"Activer morphing","Volume / panoramique","Oscillateurs","Granulaire","Filtres","Enveloppes","Protéger accordage","Protéger volume"};for(int j=0;j<8;++j){morphToggles[j].setButtonText(juce::String::fromUTF8(morphNames[j]));add(morphToggles[j]);morphToggleAtt[j]=std::make_unique<BA>(p.state,morphKeys[j==0?0:j+2],morphToggles[j]);}label(morphAmountLabel,juce::String::fromUTF8("Intensité"),13);morphAmount.setSliderStyle(juce::Slider::LinearHorizontal);morphAmount.setTextBoxStyle(juce::Slider::TextBoxRight,false,65,22);add(morphAmount);morphAmountAtt=std::make_unique<SA>(p.state,morphKeys[1],morphAmount);label(morphCurveLabel,"Courbe",13);morphCurve.addItemList(morphCurves,1);add(morphCurve);morphCurveAtt=std::make_unique<CA>(p.state,morphKeys[2],morphCurve);label(morphInfo,"Les couches originales restent intactes.",14);
    nexusButton.onClick=[this]{showNexus(!nexusPage);};add(nexusButton);add(nexusPad);
    const char* nxNames[]={"Activer NEXUS","Puissance constante","Verrouiller X","Verrouiller Y","Retour au centre","Inverser X","Inverser Y"};const int nxIds[]={0,3,5,6,7,8,9};
    for(int j=0;j<7;++j){nxToggles[j].setButtonText(juce::String::fromUTF8(nxNames[j]));add(nxToggles[j]);nxToggleAtt[j]=std::make_unique<BA>(p.state,nexusKeys[nxIds[j]],nxToggles[j]);}
    for(int j=0;j<3;++j){label(nxSliderLabels[j],j==0?"Axe X":j==1?"Axe Y":"Lissage",13);nxSliders[j].setSliderStyle(juce::Slider::LinearHorizontal);nxSliders[j].setTextBoxStyle(juce::Slider::TextBoxRight,false,60,22);if(j==2)nxSliders[j].setTextValueSuffix(" ms");add(nxSliders[j]);nxSliderAtt[j]=std::make_unique<SA>(p.state,nexusKeys[j==2?4:j+1],nxSliders[j]);}
    for(int j=0;j<2;++j){label(nxMacroLabels[j],j==0?"Source X":"Source Y",13);nxMacros[j].addItemList(nexusMacroChoices,1);add(nxMacros[j]);nxMacroAtt[j]=std::make_unique<CA>(p.state,nexusKeys[10+j],nxMacros[j]);label(nxCCLabels[j],juce::String::fromUTF8("CC —"),12);nxLearn[j].setButtonText("MIDI Learn");add(nxLearn[j]);nxLearn[j].onClick=[this,j]{if(p.learnRow.load()<0&&p.learnResult.load()<0)p.learnRow.store(64+j);};nxClear[j].setButtonText("Effacer");add(nxClear[j]);nxClear[j].onClick=[this,j]{if(p.learnRow.load()==64+j)p.learnRow.store(-1);if(auto* par=p.state.getParameter(nexusKeys[12+j])){par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(-1.f));par->endChangeGesture();}};}
    nexusPad.onMove=[this](float x,float y,bool begin,bool end){auto nx=p.patch().nexus;for(int j=0;j<2;++j)if(auto* par=p.state.getParameter(nexusKeys[j+1])){bool locked=j?nx.lockY:nx.lockX;if(begin&&!locked){par->beginChangeGesture();nxGesture[j]=true;}if(nxGesture[j]&&!locked)par->setValueNotifyingHost(end&&nx.center?.5f:j?y:x);if(end&&nxGesture[j]){par->endChangeGesture();nxGesture[j]=false;}}};
    selectLayer(0);setOscPage(false);timerCallback();startTimerHz(20);
    add(studioReturn);studioReturn.onClick=[this]{canvas.setVisible(false);studio->setVisible(true);studio->update(p.patch());};
    studio=std::make_unique<StudioShell>(p);addAndMakeVisible(*studio);canvas.setVisible(false);
    studio->openAdvanced=[this](int page,int k,int o){studio->stopAudition();studio->setVisible(false);canvas.setVisible(true);setLfoPage(false);selectLayer(std::clamp(k,0,3));if(page==1||page==2){grainPage=page==2;setOscPage(true);bindOsc(o);}else if(page==3)setFilterPage(true);else if(page==4||page==5){setLfoPage(true);if(page==4){matrixPage=true;bindMatrix(matrixBank);}else{envPage=true;bindEnvelope(selectedEnv);}setOscPage(false);}else if(page==6||page==7){showNexus(true);if(page==6){fxPage=true;fxRack=k;fxSlot=o;bindFX();nexusVisibility();}}timerCallback();};
    studio->importAudio=[this](int k,int o){studio->stopAudition();showSourceMenu(k,o,false);};
    setResizable(true,true);setResizeLimits(900,570,1800,1140);if(auto* c=getConstrainer())c->setFixedAspectRatio(1200./760.);setSize(1200,760);
  }
  #ifdef COSMOS_PRESET_QA
  bool qualifyModulationUI(const juce::File& folder){
    if(studio){studio->setVisible(false);canvas.setVisible(true);}
    p.setCurrentProgram(0);selectLayer(1);setLfoPage(false);
    juce::DragAndDropTarget::SourceDetails drop(juce::var("cosmos-source:155"),&dragChip,{0,0});
    juce::DragAndDropTarget::SourceDetails invalid(juce::var("cosmos-source:999"),&dragChip,{0,0});
    bool ok=knobs[0].isInterestedInDragSource(drop)&&!knobs[0].isInterestedInDragSource(invalid)&&!knobs[4].isInterestedInDragSource(drop);
    knobs[0].itemDropped(drop);auto patch=p.patch();ok&=patch.matrix[0].enabled&&patch.matrix[0].source==155&&patch.matrix[0].destination==3&&patch.matrix[0].layer==2;
    // Use real processor telemetry, not fabricated UI state.
    if(auto* m=p.state.getParameter(macroId(0)))m->setValueNotifyingHost(.8f);
    p.prepareToPlay(48000,128);juce::AudioBuffer<float> b(2,128);juce::MidiBuffer midi;midi.addEvent(juce::MidiMessage::noteOn(1,60,.8f),0);p.processBlock(b,midi);
    timerCallback();ok&=bool(knobs[0].getProperties().getWithDefault("modAssigned",false))&&std::abs(float(knobs[0].getProperties().getWithDefault("modValue",0.f))-.2f)<1e-5f;
    auto file=folder.getChildFile("modulation-halo.png");juce::FileOutputStream out(file);juce::PNGImageFormat png;ok&=out.openedOk()&&png.writeImageToStream(createComponentSnapshot(getLocalBounds()),out);
    knobs[0].itemDropped(drop);patch=p.patch();ok&=patch.matrix[0].enabled&&patch.matrix[1].enabled&&patch.matrix[1].source==155;
    selectLayer(2);setOscPage(true);bindOsc(3);oscKnobs[5].itemDropped(drop);patch=p.patch();ok&=patch.matrix[2].layer==3&&patch.matrix[2].oscillator==4&&patch.matrix[2].destination==6;
    p.setCurrentProgram(0);selectLayer(0);setLfoPage(false);return ok;
  }
  bool qualifyPremiumMenus(const juce::File& folder){
    const auto expected=juce::String::fromUTF8("Fréquence, Résonance, Vélocité, Relâchement, Carrée");
    bool ok=id(0,"Fréquence")==juce::String::fromUTF8("A_Fréquence");
    ok&=lfoShapes.contains(juce::String::fromUTF8("Carrée"));
    ok&=lfoDest.contains(juce::String::fromUTF8("Fréquence filtre A"));
    ok&=matrixSources.contains(juce::String::fromUTF8("Vélocité"));
    int w=0,h=0;theme.getIdealPopupMenuItemSize(expected,false,0,w,h);ok&=h>=32&&w>0;
    juce::Image image(juce::Image::RGB,std::max(480,w+20),180,true);
    juce::Graphics g(image);theme.drawPopupMenuBackground(g,image.getWidth(),image.getHeight());
    theme.drawPopupMenuSectionHeader(g,{0,0,image.getWidth(),30},juce::String::fromUTF8("Réglages"));
    theme.drawPopupMenuItem(g,{0,30,image.getWidth(),36},false,true,true,true,false,expected,{},nullptr,nullptr);
    theme.drawPopupMenuItem(g,{0,66,image.getWidth(),36},false,true,false,false,true,"Modulation",{},nullptr,nullptr);
    theme.drawPopupMenuItem(g,{0,102,image.getWidth(),36},false,false,false,false,false,juce::String::fromUTF8("Désactivé"),{},nullptr,nullptr);
    theme.drawPopupMenuItem(g,{0,138,image.getWidth(),12},true,true,false,false,false,{}, {},nullptr,nullptr);
    juce::FileOutputStream out(folder.getChildFile("premium-menu-regression.png"));juce::PNGImageFormat png;
    ok&=out.openedOk()&&png.writeImageToStream(image,out);
    juce::Logger::writeToLog(ok?"Premium menu UTF-8 and rendering smoke test: passed":"Premium menu UTF-8 and rendering smoke test: FAILED");
    return ok;
  }
  bool qualifyLayout(const juce::File& folder){
    const bool premiumOk=qualifyPremiumMenus(folder);
    bool ok=true;{const bool old=p.browserFavorites[0].load();p.browserFavorites[0].store(true);juce::MemoryBlock saved;p.getStateInformation(saved);p.browserFavorites[0].store(false);p.setStateInformation(saved.getData(),int(saved.getSize()));ok&=p.browserFavorites[0].load();p.browserFavorites[0].store(old);}if(studio){canvas.setVisible(false);studio->setVisible(true);for(int width:{900,1024,1200,1800}){setSize(width,int(width*760./1200.));ok&=studio->qualify(folder,width);}studio->setVisible(false);canvas.setVisible(true);}const bool studioOk=ok;ok=true;p.setCurrentProgram(0);auto* cutoff=p.state.getParameter(id(0,"cutoff"));if(!cutoff)return false;for(int j=0;j<16;++j){cutoff->setValueNotifyingHost(.2f+.03f*j);ok&=p.captureSnapshot(j,"QA "+juce::String(j+1),j%6);}
    auto tr=cosmos::factoryTrajectory(7);tr.x[0]=.123f;p.saveTrajectory(tr);juce::MemoryBlock saved;p.getStateInformation(saved);p.setCurrentProgram(1);p.setStateInformation(saved.getData(),int(saved.getSize()));for(int j=0;j<16;++j)ok&=p.snapshotMetadata(j).first=="QA "+juce::String(j+1);ok&=std::abs(p.readTrajectory().x[0]-.123f)<1e-6f;ok&=p.startSnapshot(0);p.advanceSnapshot(1);ok&=std::abs(cutoff->getValue()-.2f)<1e-5f;
    p.nexusView[0].store(1);p.nexusView[1].store(1);p.updateSnapshotCorners();ok&=std::abs(cutoff->getValue()-.23f)<1e-5f;p.setCurrentProgram(0);
    juce::Logger::writeToLog(ok?"NEXUS snapshot bank, recall, XY corners and editable trajectory state: passed":"NEXUS snapshot QA FAILED");ok&=studioOk;
    for(int width:{900,1024,1200,1800})for(int page=0;page<18;++page){
      setSize(width,int(width*760./1200.));grainPage=page==2;filterPage=false;lfoPage=false;matrixPage=false;nexusPage=false;setOscPage(page==1||page==2);if(page==3||page==4){filterModPage=page==4;setFilterPage(true);}if(page>=5){setLfoPage(true);if(page==6||page==10){envPage=true;setOscPage(false);bindEnvelope(0);if(auto* par=p.state.getParameter(eid(0,"freeEnabled")))par->setValueNotifyingHost(page==10?1.f:0.f);}if(page>=7&&page<=9){matrixPage=true;macroPage=page==8;curvePage=page==9;setOscPage(false);bindMatrix(7);}}if(page>=11){showNexus(true);morphPage=page==12;motionPage=page==13;trajectoryPage=page==14;snapshotPage=page==15;mutationPage=page==16;fxPage=page==17;nexusVisibility();}timerCallback();
      for(int i=0;i<canvas.getNumChildComponents();++i){auto* a=canvas.getChildComponent(i);if(!a->isVisible())continue;
        ok&=canvas.getLocalBounds().contains(a->getBounds());
        for(int j=i+1;j<canvas.getNumChildComponents();++j){auto* b=canvas.getChildComponent(j);if(b->isVisible()&&a->getBounds().intersects(b->getBounds())){ok=false;juce::Logger::writeToLog("Layout overlap: width="+juce::String(width)+" page="+juce::String(page)+" "+a->getName()+" ["+a->getBounds().toString()+"] / "+b->getName()+" ["+b->getBounds().toString()+"]");}}
      }
      auto image=createComponentSnapshot(getLocalBounds());auto file=folder.getChildFile(juce::String(width)+"-page-"+juce::String(page)+".png");
      juce::FileOutputStream out(file);juce::PNGImageFormat png;ok&=out.openedOk()&&png.writeImageToStream(image,out);
    }
    if(auto* par=p.state.getParameter(eid(0,"freeEnabled")))par->setValueNotifyingHost(0.f);return ok&&premiumOk;
  }
  #endif
  ~Editor()override{p.fxSpectrumSlot.store(-1);p.learnRow.store(-1);stopTimer();browser.setModel(nullptr);setLookAndFeel(nullptr);}
  void paint(juce::Graphics& g)override{
    g.fillAll(ink);auto sc=float(getWidth())/1200.f;g.addTransform(juce::AffineTransform::scale(sc));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff253d62),0,0,ink,1200,142,false));g.fillRect(0,0,1200,138);
    g.setColour(cyan);g.setFont(juce::Font(juce::FontOptions(14.f)));g.drawText("LIBERTY MUSIC SOFTWARE",22,13,260,24,juce::Justification::centredLeft);
    g.setColour(light);g.setFont(juce::Font(juce::FontOptions(38.f)));g.drawText("O M N I S C I E N C E",286,19,730,52,juce::Justification::centred);
    g.setColour(juce::Colour(0xff99b9d3));g.setFont(14);g.drawText("COSMOS ENGINE  /  HYBRID SYNTHESIZER",286,72,730,25,juce::Justification::centred);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff202d40),14,150,juce::Colour(0xff111924),14,730,false));g.fillRoundedRectangle(14,150,266,580,8);
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff202b3c),292,216,juce::Colour(0xff141c28),292,730,false));g.fillRoundedRectangle(292,216,894,514,8);
    g.setColour(juce::Colour(0xff40566f));g.drawRoundedRectangle(14,150,266,580,8,1);g.drawRoundedRectangle(292,216,894,514,8,1);
    g.setColour(cyan.withAlpha(.65f));g.fillRect(303,218,870,2);
    g.setColour(cyan);g.setFont(17);g.drawText(juce::String::fromUTF8("BIBLIOTHÈQUE  /  370"),25,162,242,28,juce::Justification::centred);
    g.setColour(juce::Colour(0xff35495e));if(!oscPage&&!filterPage&&!lfoPage)for(int j=0;j<8;++j)g.drawRoundedRectangle(310.f+216.f*(j%4),316.f+180.f*(j/4),204.f,168.f,6.f,1.f);
    if(oscPage)for(int j=0;j<10;++j)g.drawRoundedRectangle(310.f+172.f*(j%5),449.f+132.f*(j/5),164.f,126.f,6.f,1.f);
    g.setColour(juce::Colour(0xff9ab6ce));g.setFont(13);g.drawText(juce::String::fromUTF8("v0.8.5.1  MULTITIMBRAL PROFESSIONAL  •  4 couches / 20 oscillateurs / 32 voix"),18,733,1155,24,juce::Justification::centredRight);
  }
  void resized()override{
    canvas.setTransform(juce::AffineTransform::scale(float(getWidth())/1200.f));canvas.setBounds(0,0,1200,760);if(studio){studio->setTransform(juce::AffineTransform::scale(float(getWidth())/1200.f));studio->setBounds(0,0,1200,760);}studioReturn.setBounds(26,110,242,28);
    search.setBounds(26,199,242,30);browser.setBounds(26,239,242,478);nexusButton.setBounds(290,101,118,32);patchLabel.setBounds(414,101,336,32);dragSource.setBounds(755,101,160,30);dragChip.setBounds(920,101,100,30);dragStatus.setBounds(755,78,265,20);
    masterLabel.setBounds(1040,8,140,20);master.setBounds(1045,30,130,102);
    for(int k=0;k<4;++k)tabs[k].setBounds(292+225*k,151,219,52);
    layerTitle.setBounds(312,227,280,32);lfoButton.setBounds(600,230,150,30);envButton.setBounds(760,230,175,30);matrixButton.setBounds(945,230,220,30);macroButton.setBounds(760,230,85,30);curveButton.setBounds(850,230,85,30);customCurve.setBounds(310,310,855,390);
    mutationButton.setBounds(455,230,137,30);mutationMode.setBounds(310,280,410,32);mutationAmountLabel.setBounds(310,328,105,28);mutationAmount.setBounds(420,328,300,28);mutationSeedLabel.setBounds(310,370,105,28);mutationSeed.setBounds(420,370,300,28);for(int j=0;j<10;++j)mutationToggles[j].setBounds(765+200*(j%2),280+55*(j/2),195,35);mutationGenerate.setBounds(310,425,410,42);mutationUndo.setBounds(310,478,200,32);mutationRedo.setBounds(520,478,200,32);mutationAB.setBounds(310,521,410,32);mutationSnapshot.setBounds(310,566,200,32);mutationExport.setBounds(520,566,200,32);mutationInfo.setBounds(310,650,855,48);
    patchLabel.setBounds(414,101,270,32);dragSource.setBounds(689,101,150,30);dragChip.setBounds(844,101,110,30);fxButton.setBounds(959,101,60,30);
    for(int j=0;j<5;++j)fxRackButtons[j].setBounds(310+171*j,270,165,30);for(int j=0;j<8;++j)fxSlotButtons[j].setBounds(310,310+j*32,400,29);fxMeter.setBounds(310,570,400,55);fxAuto.setBounds(310,630,125,25);fxQuality.setBounds(440,630,80,25);fxFFT.setBounds(440,630,80,25);fxProfile.setBounds(525,630,185,25);fxMidi.setBounds(310,697,195,28);fxMidiClear.setBounds(515,697,195,28);fxUp.setBounds(310,660,195,30);fxDown.setBounds(515,660,195,30);fxSearch.setBounds(735,310,280,28);fxOnlyFav.setBounds(1020,310,145,28);fxBrowser.setBounds(735,342,300,28);fxLoad.setBounds(1040,342,125,28);fxType.setBounds(735,376,255,28);fxEnabled.setBounds(995,376,85,28);fxParallel.setBounds(1085,376,80,28);for(int j=0;j<6;++j){fxLabels[j].setBounds(735,411+j*35,125,28);fxSliders[j].setBounds(865,411+j*35,300,28);}fxMacro.setBounds(735,626,210,28);fxSync.setBounds(950,626,78,28);fxStereo.setBounds(1033,626,132,28);fxFreeze.setBounds(310,630,88,25);fxEarlyLabel.setBounds(950,626,78,28);fxModLabel.setBounds(399,630,38,25);fxDelayRight.setBounds(1033,626,132,28);fxDelayToneLabel.setBounds(735,697,125,28);fxDelayTone.setBounds(865,697,300,28);fxFavorite.setBounds(735,660,205,30);fxPreset.setBounds(950,660,215,30);fxDelayVisibility(nexusPage&&fxPage,int(p.fxParams[fxRack][fxSlot][0]->load()));
    snapshotButton.setBounds(312,230,137,30);for(int j=0;j<16;++j)snapshotSlots[j].setBounds(310+225*(j%2),270+55*(j/2),219,48);snapshotName.setBounds(775,270,390,30);snapshotColour.setBounds(775,306,390,30);snapshotCapture.setBounds(775,345,190,30);snapshotRecall.setBounds(970,345,195,30);snapshotCopy.setBounds(775,382,125,30);snapshotPaste.setBounds(905,382,125,30);snapshotDelete.setBounds(1035,382,130,30);snapshotAB.setBounds(775,419,390,30);snapshotTimeLabel.setBounds(775,459,95,30);snapshotTime.setBounds(875,459,290,30);snapshotTune.setBounds(775,500,390,26);snapshotGain.setBounds(775,532,390,26);snapshotMidi.setBounds(775,564,390,26);snapshotMacroLabel.setBounds(775,604,95,28);snapshotMacro.setBounds(875,604,290,28);snapshotXY.setBounds(775,637,135,25);snapshotStatus.setBounds(915,637,250,25);for(int j=0;j<4;++j)snapshotCorners[j].setBounds(775+98*j,674,94,28);
    trajectoryButton.setBounds(600,230,150,30);trajectoryEditor.setBounds(775,270,390,115);trajectoryImport.setBounds(775,390,120,28);trajectoryExport.setBounds(900,390,120,28);trajectoryIO.setBounds(1025,390,140,28);trajectorySearch.setBounds(775,430,190,25);trajectoryList.setBounds(970,430,195,25);trajectoryOnlyFav.setBounds(775,459,100,24);trajectoryStar.setBounds(880,459,80,24);trajectoryClose.setBounds(965,459,95,24);trajectoryBezier.setBounds(1065,459,100,24);trajectoryEnable.setBounds(775,487,145,24);trajectoryEase.setBounds(925,487,115,24);trajectoryMacro.setBounds(1045,487,120,24);for(int j=0;j<5;++j){trajectoryLabels[j].setBounds(775,516+j*32,100,26);trajectorySliders[j].setBounds(880,516+j*32,285,26);}trajectoryApply.setBounds(775,682,160,28);trajectoryUndo.setBounds(940,682,110,28);trajectoryRedo.setBounds(1055,682,110,28);
    motionButton.setBounds(760,230,175,30);motionGraph.setBounds(775,270,390,145);motionRec.setBounds(775,422,90,28);motionStop.setBounds(870,422,90,28);motionClear.setBounds(965,422,200,28);motionPlay.setBounds(775,454,190,26);motionSync.setBounds(970,454,195,26);motionLength.setBounds(775,486,190,28);motionMode.setBounds(970,486,195,28);for(int j=0;j<4;++j){motionLabels[j].setBounds(775,521+j*39,115,28);motionSliders[j].setBounds(895,521+j*39,270,28);}motionOverdub.setBounds(775,680,110,28);motionQuant.setBounds(890,680,90,28);motionStatus.setBounds(985,680,180,28);
    morphButton.setBounds(945,230,220,30);for(int j=0;j<8;++j)morphToggles[j].setBounds(775,270+j*35,390,30);morphAmountLabel.setBounds(775,560,85,30);morphAmount.setBounds(865,560,300,30);morphCurveLabel.setBounds(775,605,85,30);morphCurve.setBounds(865,605,300,30);morphInfo.setBounds(775,660,390,30);
    nexusPad.setBounds(310,270,450,445);for(int j=0;j<7;++j)nxToggles[j].setBounds(775+195*(j%2),270+30*(j/2),190,26);for(int j=0;j<3;++j){int y=402+45*j;nxSliderLabels[j].setBounds(775,y,85,28);nxSliders[j].setBounds(865,y,300,28);}for(int j=0;j<2;++j){int y=545+j*78;nxMacroLabels[j].setBounds(775,y,85,28);nxMacros[j].setBounds(865,y,300,28);nxCCLabels[j].setBounds(775,y+32,110,28);nxLearn[j].setBounds(890,y+32,135,28);nxClear[j].setBounds(1030,y+32,135,28);}
    detailLabel.setBounds(310,699,90,25);detailOsc.setBounds(403,699,130,25);detailCurve.setBounds(537,699,150,25);detailSmooth.setBounds(692,699,295,25);detailLive.setBounds(992,699,173,25);
    for(int j=0;j<8;++j){int x=310+216*(j%4),y=300+200*(j/4);macroLabels[j].setBounds(x,y,200,24);macroKnobs[j].setBounds(x+22,y+27,160,145);}
    for(int j=0;j<8;++j)matrixBanks[j].setBounds(310+107*j,270,102,30);
    constexpr int mxX[]={310,349,396,572,770,895,1016},mxW[]={35,43,172,194,121,117,149};
    for(int j=0;j<7;++j)matrixHeaders[j].setBounds(mxX[j],313,mxW[j],24);
    for(int row=0;row<8;++row){int y=344+44*row;matrixNumbers[row].setBounds(mxX[0],y,mxW[0],32);matrixEnabled[row].setBounds(mxX[1],y,mxW[1],32);for(int j=0;j<4;++j)matrixBoxes[row][j].setBounds(mxX[j+2],y,mxW[j+2],32);matrixAmounts[row].setBounds(mxX[6],y,mxW[6],32);}
    for(int j=0;j<12;++j)envTabs[j].setBounds(310+71*j,270,68,30);envView.setBounds(310,308,855,85);freeView.setBounds(310,308,855,152);
    for(int j=0;j<6;++j){int x=310+285*(j%3),y=398+50*(j/3);envBoxLabels[j].setBounds(x,y,270,18);envBoxes[j].setBounds(x,y+19,270,27);}
    for(int j=0;j<9;++j){int x=310+172*(j%5),y=501+108*(j/5);envLabels[j].setBounds(x,y,162,19);envKnobs[j].setBounds(x+25,y+20,112,83);}
    for(int j=0;j<8;++j)lfoTabs[j].setBounds(310+107*j,270,102,32);
    lfoOverview.setBounds(310,310,855,98);
    for(int j=0;j<6;++j){int x=310+285*(j%3),y=414+61*(j/3);lfoBoxLabels[j].setBounds(x,y,270,20);lfoBoxes[j].setBounds(x,y+22,270,30);}
    for(int j=0;j<3;++j){int x=310+285*j;lfoLabels[j].setBounds(x,540,270,22);lfoKnobs[j].setBounds(x+55,565,160,145);}wave.setBounds(312,270,350,32);enabled.setBounds(704,270,220,32);
    for(int j=0;j<8;++j){int x=310+216*(j%4),y=316+180*(j/4);labels[j].setBounds(x+4,y+5,196,24);knobs[j].setBounds(x+20,y+31,164,130);}
    oscPageButton.setBounds(945,230,220,30);filterButton.setBounds(760,230,175,30);
    filterModButton.setBounds(945,230,220,30);filterAuto.setBounds(310,270,250,30);
    for(int j=0;j<9;++j){int x=310+172*(j%5),y=310+192*(j/5);filterModText[j].setBounds(x+3,y+4,158,22);filterModKnobs[j].setBounds(x+7,y+28,150,150);}filterResponse.setBounds(310,310,855,106);
    filterA.setBounds(312,270,270,32);filterB.setBounds(590,270,270,32);filterRoute.setBounds(868,270,297,32);
    for(int j=0;j<8;++j){int x=310+216*(j%4),y=422+148*(j/4);filterText[j].setBounds(x+4,y+2,196,22);filterKnobs[j].setBounds(x+20,y+25,164,113);}
    for(int o=0;o<5;++o)oscTabs[o].setBounds(310+172*o,270,164,30);
    oscMode.setBounds(310,310,185,30);oscWave.setBounds(500,310,155,30);tableBox.setBounds(660,310,165,30);tableImport.setBounds(830,310,160,30);importButton.setBounds(995,310,170,30);
    sampleLabel.setBounds(310,342,855,20);preview.setBounds(310,365,855,74);
    for(int j=0;j<9;++j){int x=310+172*(j%5),y=449+132*(j/5);oscLabels[j].setBounds(x+3,y+2,158,20);oscKnobs[j].setBounds(x+5,y+22,154,100);}
    oscSync.setBounds(1010,598,145,33);oscRing.setBounds(1010,640,145,33);
    grainButton.setBounds(760,230,175,30);grainSourceBox.setBounds(500,310,325,30);
    for(int j=0;j<9;++j){int x=310+172*(j%5),y=449+132*(j/5);grainLabels[j].setBounds(x+3,y+2,158,20);grainKnobs[j].setBounds(x+5,y+22,154,100);}
    grainWindowBox.setBounds(1004,584,158,26);
    for(int j=0;j<3;++j)grainToggles[j].setBounds(1008,612+28*j,146,26);
  }
};
juce::AudioProcessorEditor* Processor::createEditor(){return new Editor(*this);}
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new Processor();}

#ifdef COSMOS_PRESET_QA
// This qualifies persisted references only; it is not a multisample audio test.
bool cosmosTestOmnisourceRecall(juce::AudioProcessor& source,juce::AudioProcessor& destination){
  auto& a=static_cast<Processor&>(source);auto& b=static_cast<Processor&>(destination);
  juce::MemoryBlock originalA,originalB,filled;
  a.getStateInformation(originalA);b.getStateInformation(originalB);
  auto path=[](int k,int o){return juce::String::fromUTF8("QA/Échantillons/source-")+juce::String(k)+"-"+juce::String(o)+".omnisource";};
  for(int k=0;k<4;++k)for(int o=0;o<5;++o)a.rememberOmnisource(k,o,path(k,o));
  a.getStateInformation(filled);b.setStateInformation(filled.getData(),int(filled.getSize()));
  bool ok=true;
  for(int k=0;k<4;++k)for(int o=0;o<5;++o)ok&=b.recalledOmnisource(k,o)==path(k,o);
  b.setStateInformation(originalB.getData(),int(originalB.getSize()));
  for(int k=0;k<4;++k)for(int o=0;o<5;++o)ok&=b.recalledOmnisource(k,o).isEmpty();
  a.setStateInformation(originalA.getData(),int(originalA.getSize()));
  return ok;
}
// Qualify the actual JUCE processor callback and fresh project recall.
bool cosmosTestNativeOmnisource(juce::AudioProcessor& source,juce::AudioProcessor& destination){
  using namespace cosmos::omnisource;
  auto& a=static_cast<Processor&>(source);auto& b=static_cast<Processor&>(destination);
  juce::MemoryBlock originalA,originalB,saved;a.getStateInformation(originalA);b.getStateInformation(originalB);
  auto folder=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("omnisource-native-qa","",false);
  if(folder.createDirectory().failed())return false;
  auto file=folder.getChildFile(juce::String::fromUTF8("Échantillon.omnisource"));
  auto makeWave=[](int channels,int first,int second,int frames=8192){
    std::vector<uint8_t> bytes;auto tag=[&](const char* q){bytes.insert(bytes.end(),q,q+4);};auto put=[&](uint32_t v,int n){for(int i=0;i<n;++i)bytes.push_back(uint8_t(v>>(8*i)));};
    const int length=frames*channels*2;bytes.reserve(size_t(length)+44);
    tag("RIFF");put(36+length,4);tag("WAVE");tag("fmt ");put(16,4);put(1,2);put(channels,2);put(48000,4);put(48000*channels*2,4);put(channels*2,2);put(16,2);tag("data");put(length,4);
    for(int i=0;i<frames;++i){put(uint16_t(first),2);if(channels==2)put(uint16_t(second),2);}return bytes;
  };
  auto soft=makeWave(1,8192,0),hard=makeWave(2,16384,-16384);
  const std::string sfz="<region> sample=3.wav key=60 lovel=1 hivel=63 <region> sample=4.wav key=60 lovel=64 hivel=127";
  std::vector<uint8_t> mapping(sfz.begin(),sfz.end()),meta;Metadata metadata{"Native QA","QA","Liberty Music Software","Synthetic fixture",0,0};
  bool ok=encodeMetadata(metadata,meta);
  auto writeBank=[&](){std::ofstream out(std::filesystem::u8path(file.getFullPathName().toStdString()),std::ios::binary|std::ios::trunc);
    std::array<Payload,4> payloads{{{Kind::manifest,1,meta},{Kind::mapping,2,mapping},{Kind::audio,3,soft},{Kind::audio,4,hard}}};return writeVerified(out,payloads);};
  // Independent synthetic artwork fixtures: no private sample or production bank needed.
  {
    auto check=std::make_unique<Processor>();check->setCurrentProgram(0);
    auto* mode=check->state.getParameter(oid(0,0,"mode"));mode->setValueNotifyingHost(mode->convertTo0to1(4.f));
    auto panel=std::make_unique<StudioShell>(*check);panel->setSize(1200,760);
    auto photoDir=juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-ui-qa");
    bool artworkOK=photoDir.createDirectory().wasOk();
    const auto fallbackFile=folder.getChildFile("Cello_Solo_1.omnisource"),customFile=folder.getChildFile("Custom_Cello.omnisource"),otherFile=folder.getChildFile("Piano.omnisource");
    auto writeArtBank=[&](const juce::File& path,const std::string& name,bool embedded){
      std::vector<uint8_t> header,pngBytes;Metadata m{name,"Acoustic","Liberty Music Software","Synthetic artwork QA",embedded?5u:0u,0};
      if(!encodeMetadata(m,header))return false;
      std::vector<Payload> payloads{{Kind::manifest,1,header},{Kind::mapping,2,mapping},{Kind::audio,3,soft},{Kind::audio,4,hard}};
      if(embedded){
        juce::Image image(juce::Image::RGB,24,16,true);image.clear(image.getBounds(),juce::Colours::red);
        juce::MemoryOutputStream bytes;juce::PNGImageFormat png;if(!png.writeImageToStream(image,bytes))return false;
        const auto* begin=static_cast<const uint8_t*>(bytes.getData());pngBytes.assign(begin,begin+bytes.getDataSize());
        payloads.push_back({Kind::image,5,pngBytes});
      }
      std::ofstream out(std::filesystem::u8path(path.getFullPathName().toStdString()),std::ios::binary);
      return writeVerified(out,payloads);
    };
    artworkOK&=writeArtBank(fallbackFile,"Cello_Solo_1",false)&&writeArtBank(customFile,"Cello with embedded artwork",true)&&writeArtBank(otherFile,"Piano",false);
    artworkOK&=check->loadOmnisource(0,0,fallbackFile).isEmpty();
    auto fallback=check->omnisourceArtwork(0,0,{});
    artworkOK&=fallback.second.isValid()&&fallback.second.getWidth()==768&&fallback.second.getHeight()==512;
    artworkOK&=!check->omnisourceArtwork(0,0,fallback.first).second.isValid();
    artworkOK&=panel->qualifySelectedArtwork(0,0,true,photoDir.getChildFile("studio-cello-artwork.png"));
    artworkOK&=check->loadOmnisource(0,0,customFile).isEmpty();
    auto custom=check->omnisourceArtwork(0,0,{});
    artworkOK&=custom.second.isValid()&&custom.second.getWidth()==24&&custom.second.getHeight()==16&&custom.second.getPixelAt(0,0)==juce::Colours::red;
    artworkOK&=panel->qualifySelectedArtwork(0,0,true);
    artworkOK&=check->loadOmnisource(0,0,otherFile).isEmpty()&&!check->omnisourceArtwork(0,0,{}).second.isValid();
    artworkOK&=panel->qualifySelectedArtwork(0,0,false);
    const auto sidecar=otherFile.getSiblingFile("Piano-artwork.png");
    {juce::Image image(juce::Image::RGB,24,16,true);image.clear(image.getBounds(),juce::Colours::green);
     juce::FileOutputStream stream(sidecar);juce::PNGImageFormat png;artworkOK&=stream.openedOk()&&png.writeImageToStream(image,stream);}
    auto side=check->omnisourceArtwork(0,0,{});artworkOK&=side.second.isValid()&&side.second.getPixelAt(0,0)==juce::Colours::green;
    artworkOK&=sidecar.deleteFile();
    check->rememberOmnisource(0,0,fallbackFile.getFullPathName());
    artworkOK&=!check->omnisourceArtwork(0,0,{}).second.isValid()&&panel->qualifySelectedArtwork(0,0,false);
    artworkOK&=check->loadOmnisource(0,0,fallbackFile).isEmpty()&&panel->qualifySelectedArtwork(0,0,true);
    check->rememberOmnisource(0,0,{});
    artworkOK&=panel->qualifySelectedArtwork(0,0,false);
    std::cout<<"OMNISOURCE Cello artwork fallback, embedded priority, sidebar/source, cache and missing/clear/relink: "<<(artworkOK?"PASS":"FAIL")<<std::endl;
    ok&=artworkOK;
  }
  auto nativeCheck=[&](bool passed,const char* label){if(!passed)std::cerr<<"OMNISOURCE native QA detail: "<<label<<std::endl;ok&=passed;};
  ok=ok&&writeBank();
  if(!ok)std::cerr<<"OMNISOURCE native QA detail: initial artwork/fixture"<<std::endl;
  a.setCurrentProgram(0);a.resetFX(); // dry mapping/stereo assertions isolate the sampler
  auto set=[&](const juce::String& key,float value){if(auto* par=a.state.getParameter(key))par->setValueNotifyingHost(par->convertTo0to1(value));else ok=false;};
  for(int k=0;k<4;++k){set(id(k,"enabled"),k==0?1.f:0.f);set(id(k,"gain"),k==0?1.f:0.f);for(int o=0;o<5;++o)set(oid(k,o,"level"),0.f);}
  set(id(0,"pan"),0);set(id(0,"tune"),0);set(id(0,"attack"),.001f);set(id(0,"decay"),.01f);set(id(0,"sustain"),1);set(id(0,"release"),.01f);set(id(0,"fModel"),1);set(id(0,"f2Model"),1);set(id(0,"fTrim"),1);set("master",1);
  // Use oscillator 3 to verify independent addressing, not a layer-wide WAV slot.
  set(oid(0,2,"mode"),4);set(oid(0,2,"tune"),0);set(oid(0,2,"level"),1);
  {auto error=a.loadOmnisource(0,2,file);if(error.isNotEmpty())std::cerr<<"OMNISOURCE native QA detail: load resident: "<<error.toStdString()<<std::endl;nativeCheck(error.isEmpty(),"load resident");}
  auto* bank=a.patch().layer[0].acoustic[2];nativeCheck(bank&&bank!=Processor::missingAcoustic()&&!a.patch().layer[0].acoustic[0],"independent resident slot");
  const auto cached=a.acousticBytes;nativeCheck(a.loadOmnisource(0,2,file).isEmpty()&&a.acousticBytes==cached,"resident cache reuse");
  {const auto m=a.multiAcousticMeasurement(0,0,2);const auto old=a.readMultiOsc(0,0,2,28);
   nativeCheck(m.available&&!a.multiAcousticMeasurement(0,0,0).available,"acoustic calibration measurement");
   nativeCheck(applyAcousticPerformanceMenu(160,a,0,0,2)&&std::abs(a.readMultiOsc(0,0,2,28)-m.trimDb)<.001f,"acoustic calibration menu");
   const auto profile=a.multiAcousticLoudness(0,0,2);
   nativeCheck(profile.available&&profile.measured>0&&applyAcousticPerformanceMenu(162,a,0,0,2)&&std::abs(a.readMultiOsc(0,0,2,28)-profile.trimDb)<.001f,"acoustic calibration menu shared loudness");
   a.writeMultiOsc(0,0,2,28,old);}

  for(int k=1;k<4;++k){const auto duplicate=folder.getChildFile("Duplicate-"+juce::String(k)+".omnisource");
    nativeCheck(file.copyFileTo(duplicate)&&a.loadOmnisource(k,2,duplicate,-1,true).isEmpty(),"exact duplicate load");
    nativeCheck(a.acousticBytes==cached&&a.recalledOmnisource(k,2)==file.getFullPathName()&&a.acousticSlots[k][2].load()==bank,"exact duplicate shared slot");
    nativeCheck(duplicate.deleteFile(),"duplicate cleanup");a.rememberOmnisource(k,2,{});
  }

  auto render=[&](Processor& p,int note,int velocity,double rate,int expression=-1){
    p.releaseResources();p.prepareToPlay(rate,128);
    std::vector<float> out;out.reserve(2048);
    for(int block=0;block<8;++block){juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;if(!block){if(expression>=0)midi.addEvent(juce::MidiMessage::controllerEvent(1,11,expression),0);midi.addEvent(juce::MidiMessage::noteOn(1,note,juce::uint8(velocity)),31);}p.processBlock(audio,midi);
      for(int j=0;j<128;++j)for(int ch=0;ch<2;++ch){float x=audio.getSample(ch,j);ok&=std::isfinite(x);out.push_back(x);}}
    return out;
  };
  auto energy=[](const std::vector<float>& data){double e=0;for(float x:data)e+=double(x)*x;return e;};
  auto stereo=[](const std::vector<float>& data){double e=0;for(size_t i=0;i<data.size();i+=2)e+=double(data[i]-data[i+1])*(data[i]-data[i+1]);return e;};
  auto low=render(a,60,32,48000),high=render(a,60,100,48000),gap=render(a,61,100,48000);
  set("userOutputGain",12);auto louder=render(a,60,100,48000);
  nativeCheck(energy(louder)>energy(high)*9.0,"general gain");
  nativeCheck(std::all_of(louder.begin(),louder.end(),[](float v){return std::isfinite(v)&&std::abs(v)<=1.f;}),"general gain finite bounds");
  set("userOutputGain",0);
  set("acousticOutputGain",12);auto acousticLouder=render(a,60,100,48000);
  nativeCheck(energy(acousticLouder)>energy(high)*9.0,"acoustic output gain");set("acousticOutputGain",0);

  // Every legal decimal step must round-trip on the host's normalised grid,
  // including exact zero for both bipolar controls of all twenty oscillators.
  bool exactGrid=true;
  for(int k=0;k<4;++k)for(int o=0;o<5;++o)for(int f:{28,29}){
    auto* param=a.state.getParameter(Processor::multiOscId(k,o,f));
    if(!param){exactGrid=false;continue;}
    const int extent=f==28?180:100,units=f==28?10:100;
    exactGrid&=param->convertFrom0to1(param->getDefaultValue())==0.f&&a.readMultiOsc(0,k,o,f)==0.f;
    for(int tick=-extent;tick<=extent;++tick){const float expected=float(double(tick)/units);exactGrid&=param->convertFrom0to1(param->convertTo0to1(expected))==expected;}
  }
  nativeCheck(exactGrid,"exact acoustic control grid and neutral defaults");
  // Native APVTS and MULTI independent oscillator controls, recalled with the project.
  set(oid(0,2,"acousticTrim"),6);set(oid(0,2,"acousticDynamics"),.5f);
  auto custom=render(a,60,100,48000);
  std::cout<<"OMNISOURCE native QA energy low/high/gap/general/acoustic/custom: "<<energy(low)<<' '<<energy(high)<<' '<<energy(gap)<<' '<<energy(louder)<<' '<<energy(acousticLouder)<<' '<<energy(custom)<<" peaks selected/other: "<<a.engine.acousticPeak(0,2)<<' '<<a.engine.acousticPeak(0,1)<<std::endl;
  nativeCheck(energy(custom)>energy(high)*2.0&&a.engine.acousticPeak(0,2)>0&&a.engine.acousticPeak(0,1)==0,"per oscillator gain and peaks");
  juce::MemoryBlock customState;a.getStateInformation(customState);b.setStateInformation(customState.getData(),int(customState.getSize()));
  std::cout<<"OMNISOURCE native QA recall trim/dynamics/other trim: "<<b.readMultiOsc(0,0,2,28)<<' '<<b.readMultiOsc(0,0,2,29)<<' '<<b.readMultiOsc(0,0,1,28)<<std::endl;
  nativeCheck(std::abs(b.readMultiOsc(0,0,2,28)-6.f)<.01f&&std::abs(b.readMultiOsc(0,0,2,29)-.5f)<.01f&&b.readMultiOsc(0,0,1,28)==0.f,"per oscillator parameter recall");
  bool otherNeutral=true;
  for(int k=0;k<4;++k)for(int o=0;o<5;++o)if(k!=0||o!=2)
    otherNeutral&=b.readMultiOsc(0,k,o,28)==0.f&&b.readMultiOsc(0,k,o,29)==0.f;
  nativeCheck(otherNeutral,"all untouched acoustic controls recall exact neutral");
  auto customRecall=render(b,60,100,48000);bool customSame=true;float customDiff=0;
  for(size_t i=0;i<custom.size();++i){const float d=std::abs(custom[i]-customRecall[i]);customSame&=d<1e-6f;customDiff=std::max(customDiff,d);}
  std::cout<<"OMNISOURCE native QA custom recall energy/max diff: "<<energy(customRecall)<<' '<<customDiff<<std::endl;
  nativeCheck(customSame,"per oscillator sample accurate recall");
  set(oid(0,2,"acousticTrim"),0);set(oid(0,2,"acousticDynamics"),0);
  nativeCheck(a.readMultiOsc(0,0,2,28)==0.f&&a.readMultiOsc(0,0,2,29)==0.f,"explicit acoustic reset exact neutral");
  // The new expression fields must survive APVTS recall and remain neutral elsewhere.
  a.writeMultiOsc(0,0,2,30,.75f);a.writeMultiOsc(0,0,2,31,40);a.writeMultiOsc(0,0,2,32,80);
  juce::MemoryBlock expressiveState;a.getStateInformation(expressiveState);
  b.setStateInformation(expressiveState.getData(),int(expressiveState.getSize()));
  nativeCheck(std::abs(b.readMultiOsc(0,0,2,30)-.75f)<.001f&&b.readMultiOsc(0,0,2,31)==40.f&&b.readMultiOsc(0,0,2,32)==80.f&&b.readMultiOsc(0,0,1,30)==0.f,"acoustic expression parameter recall");
  a.writeMultiOsc(0,0,2,30,1);
  nativeCheck(energy(render(a,60,100,48000,0))<1e-12&&energy(render(a,60,100,48000,127))>1e-8,"native MIDI CC11 zero and full expression");
  for(int f:{30,31,32})a.writeMultiOsc(0,0,2,f,0);

  nativeCheck(energy(low)>1e-8&&stereo(low)<1e-10&&energy(high)>energy(low)&&stereo(high)>1e-8&&energy(gap)<1e-12,"velocity mapping/stereo/gap");
  {bool same=true;for(size_t i=0;i<62;++i)same&=high[i]==0;nativeCheck(same,"MIDI offset");}
  a.getStateInformation(saved);b.setStateInformation(saved.getData(),int(saved.getSize()));
  auto restored=render(b,60,100,48000);nativeCheck(b.recalledOmnisource(0,2)==file.getFullPathName()&&energy(restored)>1e-8,"resident bank recall");
  {bool same=true;for(size_t i=0;i<high.size();++i)same&=std::abs(high[i]-restored[i])<1e-6f;nativeCheck(same,"neutral sample accurate recall");}
  auto hiRate=render(b,60,100,96000);nativeCheck(energy(hiRate)>1e-8&&stereo(hiRate)>1e-8,"96 kHz recall");
  // A different but valid container must not replace the bank referenced by the project.
  hard=makeWave(2,4096,-4096);ok=writeBank()&&ok;
  b.setStateInformation(saved.getData(),int(saved.getSize()));nativeCheck(b.patch().layer[0].acoustic[2]==Processor::missingAcoustic()&&energy(render(b,60,100,48000))<1e-12,"changed CRC remains silent");
  // Missing file similarly remains silent and retains the path for manual relink.
  ok=file.deleteFile()&&ok;b.setStateInformation(saved.getData(),int(saved.getSize()));
  nativeCheck(b.recalledOmnisource(0,2)==file.getFullPathName()&&b.patch().layer[0].acoustic[2]==Processor::missingAcoustic()&&energy(render(b,60,100,48000))<1e-12,"missing source remains silent");
  nativeCheck(a.loadOmnisource(0,2,file).isNotEmpty()&&a.patch().layer[0].acoustic[2]==bank,"failed relink preserves bank");
  // Automatic streaming selection in the actual processor, project recall,
  // and cache ownership. The separate disk QA exercises cold page delivery.
  const auto streamingFile=folder.getChildFile("Streaming.omnisource");
  {auto primary=file;file=streamingFile;hard=makeWave(2,16384,-16384,4500000);ok=writeBank()&&ok;file=primary;}
  {auto error=a.loadOmnisource(0,2,streamingFile);if(error.isNotEmpty())std::cerr<<"OMNISOURCE native QA detail: streaming load: "<<error.toStdString()<<std::endl;nativeCheck(error.isEmpty(),"streaming load");}
  const auto* streamedBank=a.patch().layer[0].acoustic[2];
  nativeCheck(streamedBank&&streamedBank->streamService&&streamedBank->samples.size()==2&&streamedBank->samples[1].pcm.empty(),"automatic streaming selection");
  auto streamedPreview=a.omnisourcePreviewSnapshot(0,2);nativeCheck(streamedPreview.available&&std::any_of(streamedPreview.points.begin(),streamedPreview.points.end(),[](float x){return std::isfinite(x)&&std::abs(x)>.01f;}),"streaming preview");
  auto diskAudio=render(a,60,100,48000);nativeCheck(energy(diskAudio)>1e-8&&stereo(diskAudio)>1e-8,"streaming audio energy");
  juce::MemoryBlock streamingState;a.getStateInformation(streamingState);b.setStateInformation(streamingState.getData(),int(streamingState.getSize()));
  auto diskRecall=render(b,60,100,48000);{bool same=true;for(size_t i=0;i<diskAudio.size();++i)same&=std::abs(diskAudio[i]-diskRecall[i])<1e-6f;nativeCheck(same,"streaming sample accurate recall");}
  std::cout<<"OMNISOURCE automatic disk streaming and recall: "<<(ok?"passed":"FAILED")<<std::endl;
  a.setStateInformation(originalA.getData(),int(originalA.getSize()));b.setStateInformation(originalB.getData(),int(originalB.getSize()));
  a.releaseResources();b.releaseResources();ok&=a.acousticBytes==0&&b.acousticBytes==0;hard.clear();hard.shrink_to_fit();
  // Multitimbral qualification: eight independent MIDI channels and stereo buses,
  // two immutable banks shared by four parts each, different layer/oscillator slots.
  const auto originalLayout=a.getBusesLayout();auto eightBuses=originalLayout;
  for(int j=0;j<8;++j)eightBuses.outputBuses.set(j,juce::AudioChannelSet::stereo());
  ok=a.setBusesLayout(eightBuses)&&ok;
  const auto alternate=folder.getChildFile("Alternate.omnisource");
  hard=makeWave(2,16384,-16384);ok=writeBank()&&ok;
  {auto primary=file;file=alternate;hard=makeWave(2,-16384,16384);ok=writeBank()&&ok;file=primary;}
  a.setCurrentProgram(0);a.resetFX();
  for(int j=0;j<8;++j){
    if(j)ok=a.loadMultiPreset(j,0)&&ok;
    a.multi[j].enabled.store(true);a.multi[j].channel.store(j+1);a.multi[j].output.store(j);a.multi[j].gain.store(1);a.multi[j].pan.store(0);a.multi[j].mute.store(false);a.multi[j].solo.store(false);a.multi[j].arpPattern.store(-1);
    const int k=j%4,o=(j+2)%5;
    for(int layer=0;layer<4;++layer){a.writeMultiLayer(j,layer,0,layer==k?1.f:0.f);a.writeMultiLayer(j,layer,1,layer==k?1.f:0.f);for(int osc=0;osc<5;++osc)a.writeMultiOsc(j,layer,osc,2,0);}
    a.writeMultiLayer(j,k,2,0);a.writeMultiLayer(j,k,3,0);a.writeMultiLayer(j,k,4,18000);
    a.writeMultiLayer(j,k,5,.001f);a.writeMultiLayer(j,k,6,.01f);a.writeMultiLayer(j,k,7,1);a.writeMultiLayer(j,k,8,.01f);
    a.writeMultiOsc(j,k,o,0,4);a.writeMultiOsc(j,k,o,2,1);a.writeMultiOsc(j,k,o,3,0);a.writeMultiOsc(j,k,o,10,0);
    ok=a.loadMultiOmnisource(j,k,o,j%2?alternate:file).isEmpty()&&ok;
  }
  {const int j=7,k=j%4,o=(j+2)%5;const auto m=a.multiAcousticMeasurement(j,k,o);const auto old=a.readMultiOsc(j,k,o,28);
   nativeCheck(m.available&&applyAcousticPerformanceMenu(160,a,j,k,o)&&std::abs(a.readMultiOsc(j,k,o,28)-m.trimDb)<.001f,"MULTI acoustic calibration menu");
   const auto profile=a.multiAcousticLoudness(j,k,o);
   nativeCheck(profile.available&&profile.measured>0&&applyAcousticPerformanceMenu(162,a,j,k,o)&&std::abs(a.readMultiOsc(j,k,o,28)-profile.trimDb)<.001f,"MULTI acoustic calibration menu shared loudness");
   a.writeMultiOsc(j,k,o,28,old);}
  std::cout<<"OMNISOURCE MULTI assignment/cache: "<<(ok&&a.acousticCache.size()==2?"passed":"FAILED")<<std::endl;
  ok&=a.acousticCache.size()==2;
  a.multiOn.store(true);
  auto renderMulti=[&](int onlyChannel){
    a.releaseResources();a.prepareToPlay(48000,128);
    std::array<double,8> energy{},balance{};
    for(int block=0;block<8;++block){
      juce::AudioBuffer<float> audio(16,128);juce::MidiBuffer midi;
      if(!block)for(int j=0;j<8;++j)if(onlyChannel==0||onlyChannel==j+1)midi.addEvent(juce::MidiMessage::noteOn(j+1,60,juce::uint8(100)),31);
      a.processBlock(audio,midi);
      for(int j=0;j<8;++j)for(int n=0;n<128;++n){
        const float l=audio.getSample(2*j,n),r=audio.getSample(2*j+1,n);
        ok&=std::isfinite(l)&&std::isfinite(r);energy[j]+=double(l)*l+double(r)*r;balance[j]+=double(l)-r;
      }
    }return std::pair{energy,balance};
  };
  auto [eightE,eightLR]=renderMulti(0);for(int j=0;j<8;++j)ok&=eightE[j]>1e-8&&(j%2?eightLR[j]<0:eightLR[j]>0);
  set("acousticOutputGain",12);auto [boostE,boostLR]=renderMulti(0);for(int j=0;j<8;++j)ok&=boostE[j]>eightE[j]*2.;a.multi[0].gain.store(0);auto [muteE,muteLR]=renderMulti(0);ok&=muteE[0]<1e-12&&muteE[7]>1e-8;a.multi[0].gain.store(1);set("acousticOutputGain",0);
  auto [soloE,soloLR]=renderMulti(8);for(int j=0;j<8;++j)ok&=j==7?soloE[j]>1e-8:soloE[j]<1e-12;
  a.writeMultiOsc(7,3,4,30,.5f);a.writeMultiOsc(7,3,4,31,30);a.writeMultiOsc(7,3,4,32,40);
  juce::MemoryBlock multiState;a.getStateInformation(multiState);
  a.releaseResources();a.setStateInformation(multiState.getData(),int(multiState.getSize()));
  for(int j=0;j<8;++j)ok&=a.recalledMultiOmnisource(j,j%4,(j+2)%5)==(j%2?alternate:file).getFullPathName();
  nativeCheck(a.readMultiOsc(7,3,4,30)==.5f&&a.readMultiOsc(7,3,4,31)==30.f&&a.readMultiOsc(7,3,4,32)==40.f&&a.readMultiOsc(6,3,4,30)==0.f,"MULTI expression recall and isolation");
  auto [recallE,recallLR]=renderMulti(0);
  for(int j=0;j<8;++j)ok&=std::abs(recallE[j]-eightE[j])<1e-5&&std::abs(recallLR[j]-eightLR[j])<1e-4;
  // Advanced MIDI performance through the actual processor and all eight buses.
  a.releaseResources();const auto performanceFile=folder.getChildFile("Performance.omnisource");
  {auto primary=file;file=performanceFile;hard=makeWave(2,16384,-16384);
   const std::string performanceMapping="<global> sw_lokey=24 sw_hikey=25 sw_default=24 <group> sw_last=24 seq_length=2 <region> sample=3.wav key=60 seq_position=1 <region> sample=4.wav key=60 seq_position=2 <group> sw_last=25 <region> sample=4.wav key=60";
   mapping.assign(performanceMapping.begin(),performanceMapping.end());ok=writeBank()&&ok;file=primary;}
  for(int j=0;j<8;++j)ok=a.loadMultiOmnisource(j,j%4,(j+2)%5,performanceFile).isEmpty()&&ok;
  a.prepareToPlay(48000,128);
  auto performanceBlock=[&](juce::MidiBuffer& midi){juce::AudioBuffer<float> audio(16,128);a.processBlock(audio,midi);std::array<double,8> e{},lr{};
   for(int j=0;j<8;++j)for(int n=0;n<128;++n){const float x=audio.getSample(2*j,n),y=audio.getSample(2*j+1,n);ok&=std::isfinite(x)&&std::isfinite(y);e[j]+=double(x)*x+double(y)*y;lr[j]+=double(x)-y;}return std::pair{e,lr};};
  juce::MidiBuffer switches;switches.addEvent(juce::MidiMessage::noteOn(2,25,juce::uint8(100)),31);switches.addEvent(juce::MidiMessage::noteOn(8,25,juce::uint8(100)),31);
  auto [switchE,switchLR]=performanceBlock(switches);for(double e:switchE)ok&=e<1e-12;
  auto performanceAttack=[&](){juce::MidiBuffer events;for(int j=0;j<8;++j)events.addEvent(juce::MidiMessage::noteOn(j+1,60,juce::uint8(100)),31);performanceBlock(events);
   juce::MidiBuffer empty;for(int i=0;i<3;++i)performanceBlock(empty);return performanceBlock(empty);};
  auto [firstE,firstLR]=performanceAttack();
  for(int j=0;j<8;++j)ok&=firstE[j]>1e-8&&((j==1||j==7)?firstLR[j]>1e-4:std::abs(firstLR[j])<1e-5);
  juce::MidiBuffer offs;for(int j=0;j<8;++j)offs.addEvent(juce::MidiMessage::noteOff(j+1,60),0);performanceBlock(offs);
  juce::MidiBuffer empty;for(int i=0;i<12;++i)performanceBlock(empty);
  auto [secondE,secondLR]=performanceAttack();for(int j=0;j<8;++j)ok&=secondE[j]>1e-8&&secondLR[j]>1e-4;
  std::cout<<"OMNISOURCE performance eight-channel keyswitch and round robin: "<<(ok?"passed":"FAILED")<<std::endl;
  a.releaseResources();ok=alternate.deleteFile()&&ok;a.setStateInformation(multiState.getData(),int(multiState.getSize()));
  auto [missingE,missingLR]=renderMulti(0);for(int j=0;j<8;++j)ok&=j%2?missingE[j]<1e-12:missingE[j]>1e-8;
  // Replacing a secondary preset clears only that owner's assignments.
  a.releaseResources();ok=a.loadMultiPreset(1,0)&&ok;
  ok&=a.recalledMultiOmnisource(1,1,3).isEmpty()&&a.recalledMultiOmnisource(2,2,4)==file.getFullPathName();
  a.setStateInformation(originalA.getData(),int(originalA.getSize()));a.releaseResources();
  ok&=a.acousticBytes==0;ok=a.setBusesLayout(originalLayout)&&ok;
  std::cout<<"OMNISOURCE eight-channel/bus playback, recall, missing source and isolated reset: "<<(ok?"passed":"FAILED")<<std::endl;
  folder.deleteRecursively();return ok;
}
bool cosmosTestMidiLearn(juce::AudioProcessor& p){auto& x=static_cast<Processor&>(p);x.prepareToPlay(48000,128);x.learnRow.store(63);juce::AudioBuffer<float> b(2,128);juce::MidiBuffer midi;midi.addEvent(juce::MidiMessage::controllerEvent(1,74,100),17);x.processBlock(b,midi);bool matrix=x.consumeLearn()==63*128+74&&int(x.state.getRawParameterValue(mid(63,"source"))->load())==101;x.fxLearn.store(39);juce::MidiBuffer fxMidi;fxMidi.addEvent(juce::MidiMessage::controllerEvent(1,21,100),23);x.processBlock(b,fxMidi);x.timerCallback();bool fx=int(x.state.getRawParameterValue(fxid(4,7,"cc"))->load())==21;auto* type=x.state.getParameter(fxid(4,7,"type"));auto* enabled=x.state.getParameter(fxid(4,7,"enabled"));auto* quality=x.state.getParameter(fxid(4,7,"fftQuality"));type->setValueNotifyingHost(type->convertTo0to1(80.f));enabled->setValueNotifyingHost(1.f);quality->setValueNotifyingHost(quality->convertTo0to1(3.f));x.timerCallback();bool latency=x.getLatencySamples()==4096;x.resetFX();x.timerCallback();return matrix&&fx&&latency&&x.getLatencySamples()==0;}
void cosmosSetLegacyPresetQA(juce::AudioProcessor& p,bool legacy){static_cast<Processor&>(p).legacyPresetQA=legacy;}
void cosmosSetReferenceDSP(juce::AudioProcessor& p,bool ref){static_cast<Processor&>(p).referenceDSPForQA=ref;}
bool cosmosTestMultiImports(juce::AudioProcessor& p,const juce::File& wav,const juce::File& aiff){
  auto& x=static_cast<Processor&>(p);bool ok=x.loadMultiPreset(1,0)&&x.loadMultiPreset(2,0);
  ok=x.loadMultiSample(1,0,wav).isEmpty()&&x.loadMultiSample(2,0,aiff).isEmpty()&&ok;
  auto* a=x.multi[1].sample[0].load();auto* b=x.multi[2].sample[0].load();ok=ok&&a&&b&&a!=b&&a->stereo()&&b->stereo()&&a->mono!=a->right&&b->mono!=b->right&&!x.multi[1].sample[1].load();
  x.writeMultiOsc(1,0,0,0,4);x.writeMultiOsc(2,0,0,0,5);x.writeMultiOsc(2,0,0,27,0);
  x.multiOn.store(true);juce::MemoryBlock state;x.getStateInformation(state);x.clearMultiSample(1,0);x.clearMultiSample(2,0);x.setStateInformation(state.getData(),int(state.getSize()));
  ok=ok&&x.multi[1].sample[0].load()==a&&x.multi[2].sample[0].load()==b&&x.readMultiOsc(1,0,0,0)==4&&x.readMultiOsc(2,0,0,0)==5&&x.multiSampleName(1,0)==wav.getFileName()&&x.multiSampleName(2,0)==aiff.getFileName();
  ok=ok&&x.loadMultiSample(1,0,wav.getSiblingFile("nonexistent.wav")).isNotEmpty()&&x.multi[1].sample[0].load()==a;
  // Actual MIDI/render path, not only inspection of the stored pointers.
  auto layout=x.getBusesLayout();layout.outputBuses.set(1,juce::AudioChannelSet::stereo());layout.outputBuses.set(2,juce::AudioChannelSet::stereo());ok=x.setBusesLayout(layout)&&ok;x.prepareToPlay(48000,128);
  x.multi[0].enabled.store(false);for(int j=1;j<=2;++j){x.multi[j].channel.store(j+1);x.multi[j].output.store(j);for(int k=1;k<4;++k)x.writeMultiLayer(j,k,0,0);x.writeMultiLayer(j,0,0,1);x.writeMultiLayer(j,0,1,.8f);x.writeMultiOsc(j,0,0,2,1);for(int o=1;o<5;++o)x.writeMultiOsc(j,0,o,2,0);}
  std::array<double,3> energy{},difference{};for(int block=0;block<32;++block){juce::AudioBuffer<float> audio(6,128);juce::MidiBuffer midi;if(block==0){midi.addEvent(juce::MidiMessage::noteOn(2,60,.8f),0);midi.addEvent(juce::MidiMessage::noteOn(3,60,.8f),0);}if(block==24){midi.addEvent(juce::MidiMessage::allSoundOff(2),0);midi.addEvent(juce::MidiMessage::allSoundOff(3),0);}x.processBlock(audio,midi);for(int ch=0;ch<6;++ch)for(int i=0;i<128;++i){float v=audio.getSample(ch,i);ok&=std::isfinite(v);energy[ch/2]+=double(v)*v;if(ch%2){double d=v-audio.getSample(ch-1,i);difference[ch/2]+=d*d;}}}
  ok=ok&&energy[0]<1.e-10&&energy[1]>1.e-8&&energy[2]>1.e-8&&difference[1]>1.e-8&&difference[2]>1.e-8;
  // Release only unreferenced buffers at a host lifecycle boundary; preserve a shared, published source.
  ok=x.loadMultiSample(1,1,aiff).isEmpty()&&ok;auto bytesBefore=x.retainedBytes;auto bBytes=(b->mono.size()+b->right.size())*sizeof(float);x.clearMultiSample(2,0);x.releaseResources();ok&=x.retainedBytes==bytesBefore&&x.multi[1].sample[1].load()==b;x.clearMultiSample(1,1);x.releaseResources();ok&=x.retainedBytes+bBytes==bytesBefore&&x.retainedSamples.size()==1&&x.multi[1].sample[0].load()==a;ok=x.loadMultiSample(2,0,aiff).isEmpty()&&ok;ok&=x.retainedBytes==bytesBefore&&x.retainedSamples.size()==2;x.prepareToPlay(48000,128);
  auto visual=x.samplePreviewSnapshot(0,1);ok&=visual.available&&std::all_of(visual.points.begin(),visual.points.end(),[](float f){return std::isfinite(f);});x.clearMultiSample(2,0);x.requestSampleAudit();ok&=x.sampleAuditRequest.load()!=nullptr;{juce::AudioBuffer<float> audio(6,128);juce::MidiBuffer midi;x.processBlock(audio,midi);}ok&=x.sampleAuditResult.load()==2&&x.retainedBytes==bytesBefore&&x.sampleAuditEligible();ok=x.loadMultiSample(2,0,aiff).isEmpty()&&ok;ok&=!x.sampleAuditEligible()&&x.reclaimAuditedSampleForQA()==0;x.clearMultiSample(2,0);ok&=!x.sampleAuditEligible()&&x.reclaimAuditedSampleForQA()==0;x.releaseResources();ok&=x.retainedBytes+bBytes==bytesBefore&&x.sampleAuditRequest.load()==nullptr;x.prepareToPlay(48000,128);
  // A candidate republished after request but before acknowledgement must be rejected.
  // Sequential, deterministic interleaving only; live deletion is deliberately disabled.
  ok=x.loadMultiSample(2,0,aiff).isEmpty()&&ok;
  x.clearMultiSample(2,0);x.requestSampleAudit();
  ok&=x.sampleAuditRequest.load()!=nullptr&&x.sampleAuditResult.load()==0;
  ok=x.loadMultiSample(2,0,aiff).isEmpty()&&ok;
  {juce::AudioBuffer<float> audio(6,128);juce::MidiBuffer midi;x.processBlock(audio,midi);}
  ok&=x.sampleAuditResult.load()==3&&!x.sampleAuditEligible()&&x.reclaimAuditedSampleForQA()==0&&x.retainedBytes==bytesBefore;
  x.clearMultiSample(2,0);x.releaseResources();
  ok&=x.retainedBytes+bBytes==bytesBefore&&x.sampleAuditRequest.load()==nullptr;x.prepareToPlay(48000,128);
  // Reclaim between actual callbacks without releaseResources or engine reset, then reimport.
  for(int cycle=0;cycle<384;++cycle){ok=x.loadMultiSample(2,0,aiff).isEmpty()&&ok;ok&=x.retainedBytes==bytesBefore;x.clearMultiSample(2,0);x.requestSampleAudit();{juce::AudioBuffer<float> audio(6,128);juce::MidiBuffer midi;if(cycle==0)midi.addEvent(juce::MidiMessage::noteOn(2,60,.8f),0);x.processBlock(audio,midi);for(int ch=0;ch<6;++ch)for(int i=0;i<128;++i)ok&=std::isfinite(audio.getSample(ch,i));}ok&=x.sampleAuditEligible()&&x.reclaimAuditedSampleForQA()==bBytes;ok&=x.retainedBytes+bBytes==bytesBefore&&x.retainedSamples.size()==1&&x.multi[1].sample[0].load()==a;}
  // Eight independent MIDI channels, all 32 layers and 160 oscillators, six-mode rotation.
  auto stressLayout=x.getBusesLayout();for(int j=0;j<8;++j)stressLayout.outputBuses.set(j,juce::AudioChannelSet::stereo());ok=x.setBusesLayout(stressLayout)&&ok;
  for(int j=1;j<8;++j)ok=x.loadMultiPreset(j,0)&&ok;
  x.prepareToPlay(48000,128);x.multiOn.store(true);
  for(int j=0;j<8;++j){x.multi[j].enabled.store(true);x.multi[j].channel.store(j+1);x.multi[j].output.store(j);x.multi[j].gain.store(.5f);x.multi[j].mute.store(false);x.multi[j].solo.store(false);x.multi[j].arpPattern.store(-1);}
  for(int j=0;j<8;++j)for(int k=0;k<4;++k){ok=x.loadMultiSample(j,k,wav).isEmpty()&&ok;x.writeMultiLayer(j,k,0,1);x.writeMultiLayer(j,k,1,.25f);for(int o=0;o<5;++o){x.writeMultiOsc(j,k,o,0,4);x.writeMultiOsc(j,k,o,2,.1f);x.writeMultiOsc(j,k,o,4,1);x.writeMultiOsc(j,k,o,13,0);x.writeMultiOsc(j,k,o,27,0);x.writeMultiOsc(j,k,o,15,8);}}
  constexpr int stressBlocks=4096;std::array<double,8> stressEnergy{};std::array<double,6> modeSum{},modePeak{};std::array<int,6> modeCount{},modeMisses{};int currentMode=4;double sum=0,peak=0;int misses=0;const auto before=x.multiResidentBytes();juce::AudioBuffer<float> audio(16,128);juce::MidiBuffer midi;midi.ensureSize(4096);
  for(int block=0;block<stressBlocks;++block){midi.clear();if(block%64==0){for(int j=0;j<8;++j){midi.addEvent(juce::MidiMessage::allSoundOff(j+1),0);midi.addEvent(juce::MidiMessage::noteOn(j+1,60+j,.65f),1);}}
    if(block%8==4){const int mode=(block/8+5)%6;currentMode=mode;for(int j=0;j<8;++j)for(int k=0;k<4;++k){ok=x.loadMultiSample(j,k,(block/8)%2?wav:aiff).isEmpty()&&ok;for(int o=0;o<5;++o)x.writeMultiOsc(j,k,o,0,float(mode));}}
    auto start=juce::Time::getMillisecondCounterHiRes();x.processBlock(audio,midi);double budget=(juce::Time::getMillisecondCounterHiRes()-start)*48000./1280.;sum+=budget;peak=std::max(peak,budget);misses+=budget>100.;modeSum[currentMode]+=budget;modePeak[currentMode]=std::max(modePeak[currentMode],budget);++modeCount[currentMode];modeMisses[currentMode]+=budget>100.;
    for(int ch=0;ch<16;++ch)for(int i=0;i<128;++i){auto f=audio.getSample(ch,i);ok&=std::isfinite(f);stressEnergy[ch/2]+=double(f)*f;}}
  for(auto energy:stressEnergy)ok&=energy>1.e-8;
  juce::String report="MULTI ULTIMATE 8-part / 160 configured oscillators: mean_budget_pct="+juce::String(sum/stressBlocks,6)+", peak_budget_pct="+juce::String(peak,6)+", misses="+juce::String(misses)+", rss_before="+juce::String(juce::int64(before))+", rss_after="+juce::String(juce::int64(x.multiResidentBytes()));
  juce::Logger::writeToLog(report);for(int mode=0;mode<6;++mode){ok&=modeCount[mode]>0;juce::Logger::writeToLog("MULTI MODE BUDGET,"+juce::String(mode)+","+juce::String(modeCount[mode])+","+juce::String(modeSum[mode]/std::max(1,modeCount[mode]),6)+","+juce::String(modePeak[mode],6)+","+juce::String(modeMisses[mode]));}x.releaseResources();
  // Preserve the 4096 x 128 baseline above; independently qualify five buffer sizes.
  // The matrix uses equal callback counts and equal edit cadence in callbacks,
  // not equal rendered time. All timing samples are observations, not pass gates.
  juce::String bufferCsv="frames,sample_rate,blocks,rendered_seconds,mean_budget_pct,p95_budget_pct,p99_budget_pct,peak_budget_pct,deadline_misses,rss_before,rss_after,finite,all_buses_energy\n";
  juce::String detailCsv="frames,sample_rate,target_mode,edit_callback,blocks,mean_budget_pct,peak_budget_pct,deadline_misses\n";
  constexpr int matrixBlocks=768;
  for(int rate:{44100,48000,88200,96000,176400,192000})for(int frames:{32,64,128,256,512}){
    x.prepareToPlay(rate,frames);x.multiOn.store(true);
    for(int j=0;j<8;++j)for(int k=0;k<4;++k){ok=x.loadMultiSample(j,k,wav).isEmpty()&&ok;for(int o=0;o<5;++o)x.writeMultiOsc(j,k,o,0,4);}
    juce::AudioBuffer<float> matrixAudio(16,frames);juce::MidiBuffer matrixMidi;matrixMidi.ensureSize(4096);
    std::array<double,matrixBlocks> budgets{};std::array<double,8> energies{};std::array<int,6> modeVisits{};
    std::array<std::array<double,2>,6> detailSum{},detailPeak{};std::array<std::array<int,2>,6> detailCount{},detailMiss{};
    double total=0,maxBudget=0;int missed=0,mode=4;bool finite=true;const auto rssStart=x.multiResidentBytes();
    for(int block=0;block<matrixBlocks;++block){
      matrixAudio.clear();matrixMidi.clear();
      if(block%64==0)for(int j=0;j<8;++j){matrixMidi.addEvent(juce::MidiMessage::allSoundOff(j+1),0);matrixMidi.addEvent(juce::MidiMessage::noteOn(j+1,60+j,.65f),1);}
      if(block%8==4){mode=(block/8+5)%6;for(int j=0;j<8;++j)for(int k=0;k<4;++k){ok=x.loadMultiSample(j,k,(block/8)%2?wav:aiff).isEmpty()&&ok;for(int o=0;o<5;++o)x.writeMultiOsc(j,k,o,0,float(mode));}}
      ++modeVisits[mode];const auto start=juce::Time::getMillisecondCounterHiRes();x.processBlock(matrixAudio,matrixMidi);
      auto budget=(juce::Time::getMillisecondCounterHiRes()-start)*double(rate)/(10.*frames);
      if(!std::isfinite(budget)||budget<0){finite=false;budget=0;}
      budgets[block]=budget;total+=budget;maxBudget=std::max(maxBudget,budget);missed+=budget>100.;
      const int edited=block%8==4?1:0;detailSum[mode][edited]+=budget;detailPeak[mode][edited]=std::max(detailPeak[mode][edited],budget);++detailCount[mode][edited];detailMiss[mode][edited]+=budget>100.;
      for(int ch=0;ch<16;++ch)for(int i=0;i<frames;++i){const float f=matrixAudio.getSample(ch,i);finite&=std::isfinite(f);energies[ch/2]+=double(f)*f;}
    }
    const auto rssEnd=x.multiResidentBytes();std::sort(budgets.begin(),budgets.end());
    const bool audible=std::all_of(energies.begin(),energies.end(),[](double e){return std::isfinite(e)&&e>1.e-8;});
    ok&=finite&&audible&&std::all_of(modeVisits.begin(),modeVisits.end(),[](int count){return count>0;});
    const auto row=juce::String(frames)+","+juce::String(rate)+","+juce::String(matrixBlocks)+","+juce::String(double(matrixBlocks)*frames/rate,6)+","+juce::String(total/matrixBlocks,6)+","+juce::String(budgets[(95*matrixBlocks+99)/100-1],6)+","+juce::String(budgets[(99*matrixBlocks+99)/100-1],6)+","+juce::String(maxBudget,6)+","+juce::String(missed)+","+juce::String(juce::int64(rssStart))+","+juce::String(juce::int64(rssEnd))+","+juce::String(int(finite))+","+juce::String(int(audible));
    bufferCsv+=row+"\n";juce::Logger::writeToLog("MULTI BUFFER MATRIX,"+row);
    int detailTotal=0,detailMisses=0;
    for(int m=0;m<6;++m)for(int e=0;e<2;++e){const int n=detailCount[m][e];detailTotal+=n;detailMisses+=detailMiss[m][e];ok&=n>0;const auto detail=juce::String(frames)+","+juce::String(rate)+","+juce::String(m)+","+juce::String(e)+","+juce::String(n)+","+juce::String(detailSum[m][e]/std::max(1,n),6)+","+juce::String(detailPeak[m][e],6)+","+juce::String(detailMiss[m][e]);detailCsv+=detail+"\n";juce::Logger::writeToLog("MULTI BUFFER DETAIL,"+detail);}
    ok&=detailTotal==matrixBlocks&&detailMisses==missed;x.releaseResources();
  }
  ok&=juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-multi-buffer-matrix.csv").replaceWithText(bufferCsv);
  ok&=juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-multi-buffer-detail.csv").replaceWithText(detailCsv);
  // Additional time-aligned offline endurance, same edit/note schedule at all five sizes.
  // Cache is warmed before measuring. No concurrent deletion is attempted.
  juce::String enduranceCsv="frames,sample_rate,blocks,rendered_seconds,edits,mean_budget_pct,p95_budget_pct,p99_budget_pct,peak_budget_pct,deadline_misses,rss_start,rss_peak_sampled,rss_end,cache_bytes_start,cache_bytes_end,cache_entries_start,cache_entries_end,finite,all_buses_energy,cache_stable\n";
  constexpr int baseEditPeriod=1024,baseNotePeriod=8192;
  juce::String enduranceModesCsv="frames,sample_rate,target_mode,callbacks,mean_budget_pct,peak_budget_pct,deadline_misses\n";
  juce::String transitionCsv="frames,sample_rate,target_mode,edit_window,callbacks,mean_budget_pct,peak_budget_pct,deadline_misses\n";
  for(int rate:{48000,192000})for(int frames:{32,64,128,256,512}){
    const int enduranceSamples=rate*32,editPeriod=baseEditPeriod*(rate/48000),notePeriod=baseNotePeriod*(rate/48000);
    x.prepareToPlay(rate,frames);x.multiOn.store(true);
    for(int j=0;j<8;++j)for(int k=0;k<4;++k){
      ok=x.loadMultiSample(j,k,aiff).isEmpty()&&ok;
      ok=x.loadMultiSample(j,k,wav).isEmpty()&&ok;
      for(int o=0;o<5;++o)x.writeMultiOsc(j,k,o,0,5);
    }
    const auto cacheStart=x.retainedBytes,entriesStart=x.retainedSamples.size();
    const auto rssStart=x.multiResidentBytes();auto rssPeak=rssStart;
    const int blocks=enduranceSamples/frames;
    std::vector<double> timings(static_cast<std::size_t>(blocks),0.);
    juce::AudioBuffer<float> b(16,frames);juce::MidiBuffer m;m.ensureSize(4096);
    std::array<double,8> energies{};std::array<int,6> modeVisits{};
    std::array<double,6> modeTotal{},modePeak{};std::array<int,6> modeMiss{};
    std::array<std::array<double,2>,6> transitionTotal{},transitionPeak{};std::array<std::array<int,2>,6> transitionCount{},transitionMiss{};
    bool finite=true,cacheStable=true;int mode=5,edits=0,misses=0;double total=0,peak=0;
    for(int block=0;block<blocks;++block){
      const int offset=block*frames;b.clear();m.clear();
      if(offset%notePeriod==0)for(int j=0;j<8;++j){
        m.addEvent(juce::MidiMessage::allSoundOff(j+1),0);
        m.addEvent(juce::MidiMessage::noteOn(j+1,60+j,.65f),1);
      }
      if(offset%editPeriod==0){
        mode=(offset/editPeriod)%6;++edits;
        for(int j=0;j<8;++j)for(int k=0;k<4;++k){
          ok=x.loadMultiSample(j,k,edits%2?wav:aiff).isEmpty()&&ok;
          for(int o=0;o<5;++o)x.writeMultiOsc(j,k,o,0,float(mode));
        }
      }
      ++modeVisits[mode];
      const auto begin=juce::Time::getMillisecondCounterHiRes();x.processBlock(b,m);
      double budget=(juce::Time::getMillisecondCounterHiRes()-begin)*double(rate)/(10.*frames);
      if(!std::isfinite(budget)||budget<0){finite=false;budget=0;}
      timings[static_cast<std::size_t>(block)]=budget;total+=budget;peak=std::max(peak,budget);misses+=budget>100.;
      modeTotal[mode]+=budget;modePeak[mode]=std::max(modePeak[mode],budget);modeMiss[mode]+=budget>100.;
      // Classify by scheduled edit age; this is not direct instrumentation of active fades.
      const int nearEdit=(offset%editPeriod)<std::max(2,int(rate*.005))?1:0;
      ++transitionCount[mode][nearEdit];transitionTotal[mode][nearEdit]+=budget;transitionPeak[mode][nearEdit]=std::max(transitionPeak[mode][nearEdit],budget);transitionMiss[mode][nearEdit]+=budget>100.;
      for(int ch=0;ch<16;++ch)for(int i=0;i<frames;++i){const float f=b.getSample(ch,i);finite&=std::isfinite(f);energies[ch/2]+=double(f)*f;}
      cacheStable&=x.retainedBytes==cacheStart&&x.retainedSamples.size()==entriesStart;
      if(offset%notePeriod==0)rssPeak=std::max(rssPeak,x.multiResidentBytes());
    }
    const auto rssEnd=x.multiResidentBytes();rssPeak=std::max(rssPeak,rssEnd);
    std::sort(timings.begin(),timings.end());
    const bool audible=std::all_of(energies.begin(),energies.end(),[](double e){return std::isfinite(e)&&e>1.e-8;});
    ok&=finite&&audible&&cacheStable&&edits==(enduranceSamples+editPeriod-1)/editPeriod&&std::all_of(modeVisits.begin(),modeVisits.end(),[](int count){return count>0;});
    const auto row=juce::String(frames)+","+juce::String(rate)+","+juce::String(blocks)+","+juce::String(enduranceSamples/rate)+","+juce::String(edits)+","+juce::String(total/blocks,6)+","+juce::String(timings[(95*blocks+99)/100-1],6)+","+juce::String(timings[(99*blocks+99)/100-1],6)+","+juce::String(peak,6)+","+juce::String(misses)+","+juce::String(juce::int64(rssStart))+","+juce::String(juce::int64(rssPeak))+","+juce::String(juce::int64(rssEnd))+","+juce::String(juce::int64(cacheStart))+","+juce::String(juce::int64(x.retainedBytes))+","+juce::String(juce::int64(entriesStart))+","+juce::String(juce::int64(x.retainedSamples.size()))+","+juce::String(int(finite))+","+juce::String(int(audible))+","+juce::String(int(cacheStable));
    enduranceCsv+=row+"\n";juce::Logger::writeToLog("MULTI SHORT BUFFER ENDURANCE,"+row);
    int counted=0,countedMisses=0;
    for(int m=0;m<6;++m){const int n=modeVisits[m];counted+=n;countedMisses+=modeMiss[m];ok&=n>0;
      enduranceModesCsv+=juce::String(frames)+","+juce::String(rate)+","+juce::String(m)+","+juce::String(n)+","+juce::String(modeTotal[m]/std::max(1,n),6)+","+juce::String(modePeak[m],6)+","+juce::String(modeMiss[m])+"\n";
    }
    int transitionBlocks=0,transitionMisses=0;
    for(int m=0;m<6;++m)for(int e=0;e<2;++e){const int n=transitionCount[m][e];transitionBlocks+=n;transitionMisses+=transitionMiss[m][e];ok&=n>0;
      transitionCsv+=juce::String(frames)+","+juce::String(rate)+","+juce::String(m)+","+juce::String(e)+","+juce::String(n)+","+juce::String(transitionTotal[m][e]/std::max(1,n),6)+","+juce::String(transitionPeak[m][e],6)+","+juce::String(transitionMiss[m][e])+"\n";
    }
    ok&=counted==blocks&&countedMisses==misses&&transitionBlocks==blocks&&transitionMisses==misses;x.releaseResources();
  }
  ok&=juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-multi-short-buffer-endurance.csv").replaceWithText(enduranceCsv);
  ok&=juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-multi-endurance-modes.csv").replaceWithText(enduranceModesCsv);
  ok&=juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-multi-transition-budget.csv").replaceWithText(transitionCsv);
  // Real processor with one audio owner and two cache-publishing threads.
  // All sample objects remain retained until both publishers and rendering stop.
  juce::String concurrentCsv="frames,callbacks,publishers,load_calls,overlap_observations,forced_conflicts,cache_bytes_before,cache_bytes_after,entries_before,entries_after,finite,all_buses_energy,cache_stable,deadline_misses\n";
  constexpr int concurrentBlocks=512,conflictTrials=8;
  for(int frames:{32,64}){
    x.prepareToPlay(48000,frames);x.multiOn.store(true);
    for(int j=0;j<8;++j)for(int k=0;k<4;++k){
      ok=x.loadMultiSample(j,k,aiff).isEmpty()&&ok;
      ok=x.loadMultiSample(j,k,wav).isEmpty()&&ok;
      for(int o=0;o<5;++o)x.writeMultiOsc(j,k,o,0,5);
    }
    const auto cacheBefore=x.retainedBytes,entriesBefore=x.retainedSamples.size();
    std::atomic<int> epoch{0},done{0},loadCalls{0},overlap{0};
    std::atomic<bool> rendering{false},loadOK{true};
    auto publish=[&](int worker){
      for(int round=1;round<=concurrentBlocks;++round){
        while(epoch.load(std::memory_order_acquire)<round)std::this_thread::yield();
        const auto& file=round%2?aiff:wav;
        for(int j=worker*4;j<(worker+1)*4;++j)for(int k=0;k<4;++k){
          if(!x.loadMultiSample(j,k,file).isEmpty())loadOK.store(false);
          loadCalls.fetch_add(1,std::memory_order_relaxed);
          if(rendering.load(std::memory_order_acquire))overlap.fetch_add(1,std::memory_order_relaxed);
        }
        done.fetch_add(1,std::memory_order_release);
      }
    };
    juce::AudioBuffer<float> concurrentAudio(16,frames);juce::MidiBuffer concurrentMidi;concurrentMidi.ensureSize(4096);
    std::array<double,8> energies{};bool finite=true;int misses=0;
    std::thread first(publish,0),second(publish,1);
    for(int round=1;round<=concurrentBlocks;++round){
      concurrentAudio.clear();concurrentMidi.clear();
      if((round-1)%64==0)for(int j=0;j<8;++j){
        concurrentMidi.addEvent(juce::MidiMessage::allSoundOff(j+1),0);
        concurrentMidi.addEvent(juce::MidiMessage::noteOn(j+1,60+j,.65f),1);
      }
      if(round%8==0)for(int j=0;j<8;++j)for(int k=0;k<4;++k)for(int o=0;o<5;++o)
        x.writeMultiOsc(j,k,o,0,float((round/8)%2?4:5));
      epoch.store(round,std::memory_order_release);
      rendering.store(true,std::memory_order_release);
      const auto begin=juce::Time::getMillisecondCounterHiRes();
      x.processBlock(concurrentAudio,concurrentMidi);
      const auto budget=(juce::Time::getMillisecondCounterHiRes()-begin)*48000./(10.*frames);
      rendering.store(false,std::memory_order_release);
      misses+=budget>100.;finite&=std::isfinite(budget)&&budget>=0.;
      while(done.load(std::memory_order_acquire)<round*2)std::this_thread::yield();
      for(int ch=0;ch<16;++ch)for(int i=0;i<frames;++i){const float f=concurrentAudio.getSample(ch,i);finite&=std::isfinite(f);energies[ch/2]+=double(f)*f;}
    }
    first.join();second.join();
    // Force publication from another thread strictly after the scan and before its final generation check.
    // The test hook and waits are QA-only, never compiled into the distributed plugin.
    int conflicts=0;
    for(int trial=0;trial<conflictTrials;++trial){
      for(int j=0;j<8;++j)for(int k=0;k<4;++k)ok=x.loadMultiSample(j,k,wav).isEmpty()&&ok;
      x.requestSampleAudit();
      ok&=x.sampleAuditRequest.load()!=nullptr&&x.sampleAuditResult.load()==0;
      std::mutex gateMutex;std::condition_variable gate;
      bool scanReached=false,writerDone=false,abort=false,writerOK=false,hookOK=false;
      std::thread writer([&]{
        std::unique_lock<std::mutex> lock(gateMutex);
        if(!gate.wait_for(lock,std::chrono::seconds(5),[&]{return scanReached||abort;})||abort)return;
        lock.unlock();
        const bool loaded=x.loadMultiSample(7,3,aiff).isEmpty();
        lock.lock();writerOK=loaded;writerDone=true;gate.notify_all();
      });
      x.sampleAuditAfterScanForQA=[&]{
        std::unique_lock<std::mutex> lock(gateMutex);scanReached=true;gate.notify_all();
        hookOK=gate.wait_for(lock,std::chrono::seconds(5),[&]{return writerDone;});
      };
      concurrentMidi.clear();concurrentAudio.clear();x.processBlock(concurrentAudio,concurrentMidi);
      x.sampleAuditAfterScanForQA={};
      {std::lock_guard<std::mutex> lock(gateMutex);abort=true;gate.notify_all();}
      writer.join();
      const bool rejected=hookOK&&writerOK&&x.sampleAuditResult.load()==3&&!x.sampleAuditEligible();
      conflicts+=rejected;ok&=rejected;
      // No reclamation here. Reset the single-flight request only after the writer and callback stopped.
      {std::lock_guard<std::mutex> lock(x.sampleMutex);x.sampleAuditRequest.store(nullptr,std::memory_order_release);x.sampleAuditResult.store(0,std::memory_order_release);}
      for(int ch=0;ch<16;++ch)for(int i=0;i<frames;++i)finite&=std::isfinite(concurrentAudio.getSample(ch,i));
    }
    const bool audible=std::all_of(energies.begin(),energies.end(),[](double e){return std::isfinite(e)&&e>1.e-8;});
    const bool cacheStable=x.retainedBytes==cacheBefore&&x.retainedSamples.size()==entriesBefore;
    ok&=loadOK.load()&&loadCalls.load()==concurrentBlocks*32&&conflicts==conflictTrials&&finite&&audible&&cacheStable;
    const auto row=juce::String(frames)+","+juce::String(concurrentBlocks)+",2,"+juce::String(loadCalls.load())+","+juce::String(overlap.load())+","+juce::String(conflicts)+","+juce::String(juce::int64(cacheBefore))+","+juce::String(juce::int64(x.retainedBytes))+","+juce::String(juce::int64(entriesBefore))+","+juce::String(juce::int64(x.retainedSamples.size()))+","+juce::String(int(finite))+","+juce::String(int(audible))+","+juce::String(int(cacheStable))+","+juce::String(misses);
    concurrentCsv+=row+"\n";juce::Logger::writeToLog("MULTI CONCURRENT PUBLICATION,"+row);
    x.releaseResources();
  }
  ok&=juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-multi-concurrent-publication.csv").replaceWithText(concurrentCsv);
  // Epoch reclamation experiment: actual deletion in a later callback, after the
  // audited callback has exited. No lifecycle/preset replacement or untracked readers.
  juce::String reclaimCsv="frames,cycles,blocked_after_ack_before_exit,reclaimed_during_next_callback,reimported,bytes_reclaimed,post_callbacks,finite,all_buses_energy,cache_stable\n";
  constexpr int reclaimCycles=256,postBlocks=16;
  for(int frames:{32,64}){
    x.prepareToPlay(48000,frames);x.multiOn.store(true);
    for(int j=0;j<8;++j)for(int k=0;k<4;++k){
      ok=x.loadMultiSample(j,k,wav).isEmpty()&&ok;
      for(int o=0;o<5;++o)x.writeMultiOsc(j,k,o,0,5);
    }
    ok=x.loadMultiSample(7,3,aiff).isEmpty()&&ok;
    auto* candidate=x.multi[7].sample[3].load();
    const auto sampleBytes=candidate?(candidate->mono.size()+candidate->right.size())*sizeof(float):0;
    ok&=sampleBytes>0;
    ok=x.loadMultiSample(7,3,wav).isEmpty()&&ok;
    const auto warmBytes=x.retainedBytes,warmEntries=x.retainedSamples.size();
    juce::AudioBuffer<float> audio(16,frames);juce::MidiBuffer midi;midi.ensureSize(4096);
    std::array<double,8> energies{};bool finite=true,stable=true;int blocked=0,reclaimed=0,reimported=0;
    size_t totalFreed=0;
    for(int cycle=0;cycle<reclaimCycles;++cycle){
      x.requestSampleAudit();
      ok&=x.sampleAuditRequest.load()!=nullptr&&x.sampleAuditResult.load()==0;
      std::mutex gateMutex;std::condition_variable cv;
      bool ackReached=false,attempted=false,nextEntered=false,workerDone=false,abort=false,hookOK=false,nextOK=false;
      size_t prematureBytes=0,freedBytes=0;
      std::thread worker([&]{
        std::unique_lock<std::mutex> lock(gateMutex);
        if(!cv.wait_for(lock,std::chrono::seconds(5),[&]{return ackReached||abort;})||abort)return;
        lock.unlock();prematureBytes=x.reclaimAuditedSampleForQA();
        lock.lock();attempted=true;cv.notify_all();
        if(!cv.wait_for(lock,std::chrono::seconds(5),[&]{return nextEntered||abort;})||abort)return;
        lock.unlock();freedBytes=x.reclaimAuditedSampleForQA();
        lock.lock();workerDone=true;cv.notify_all();
      });
      x.sampleAuditAfterAckForQA=[&]{
        std::unique_lock<std::mutex> lock(gateMutex);ackReached=true;cv.notify_all();
        hookOK=cv.wait_for(lock,std::chrono::seconds(5),[&]{return attempted;});
      };
      audio.clear();midi.clear();
      if(cycle==0)for(int j=0;j<8;++j)midi.addEvent(juce::MidiMessage::noteOn(j+1,60+j,.65f),1);
      x.processBlock(audio,midi);x.sampleAuditAfterAckForQA={};
      const bool eligible=x.sampleAuditEligible();
      {std::lock_guard<std::mutex> lock(gateMutex);abort=!hookOK||!eligible;cv.notify_all();}
      // Force actual deletion in the next callback after its main patch snapshot.
      // Test waits are QA injection only; the epoch itself never waits.
      x.sampleSnapshotForQA=[&]{
        std::unique_lock<std::mutex> lock(gateMutex);nextEntered=true;cv.notify_all();
        if(!abort)nextOK=cv.wait_for(lock,std::chrono::seconds(5),[&]{return workerDone;});
      };
      for(int block=0;block<postBlocks;++block){
        audio.clear();midi.clear();x.processBlock(audio,midi);
        if(block==0)x.sampleSnapshotForQA={};
        for(int ch=0;ch<16;++ch)for(int i=0;i<frames;++i){const float f=audio.getSample(ch,i);finite&=std::isfinite(f);energies[ch/2]+=double(f)*f;}
      }
      {std::lock_guard<std::mutex> lock(gateMutex);abort=true;cv.notify_all();}
      worker.join();
      blocked+=hookOK&&prematureBytes==0;reclaimed+=nextOK&&freedBytes==sampleBytes&&sampleBytes>0;totalFreed+=freedBytes;
      stable&=x.retainedBytes+sampleBytes==warmBytes&&x.retainedSamples.size()+1==warmEntries;
      ok&=eligible&&hookOK&&nextOK&&prematureBytes==0&&freedBytes==sampleBytes&&sampleBytes>0;
      if(freedBytes!=sampleBytes||!sampleBytes)break;
      // Reimport from disk, then unpublish without rendering this new object.
      const bool loaded=x.loadMultiSample(7,3,aiff).isEmpty()&&x.loadMultiSample(7,3,wav).isEmpty();
      reimported+=loaded;ok&=loaded;stable&=x.retainedBytes==warmBytes&&x.retainedSamples.size()==warmEntries;
    }
    const bool audible=std::all_of(energies.begin(),energies.end(),[](double e){return std::isfinite(e)&&e>1.e-8;});
    ok&=blocked==reclaimCycles&&reclaimed==reclaimCycles&&reimported==reclaimCycles&&finite&&audible&&stable;
    const auto row=juce::String(frames)+","+juce::String(reclaimCycles)+","+juce::String(blocked)+","+juce::String(reclaimed)+","+juce::String(reimported)+","+juce::String(juce::int64(totalFreed))+","+juce::String(reclaimCycles*postBlocks)+","+juce::String(int(finite))+","+juce::String(int(audible))+","+juce::String(int(stable));
    reclaimCsv+=row+"\n";juce::Logger::writeToLog("MULTI DEFERRED RECLAIM QA,"+row);x.releaseResources();
  }
  ok&=juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-multi-deferred-reclaim.csv").replaceWithText(reclaimCsv);
  return ok;
}
bool cosmosTestMemorySaturation(juce::AudioProcessor& p,const juce::File& dir){
  auto& x=static_cast<Processor&>(p);constexpr size_t limit=64u*1024u*1024u,chunk=8u*1024u*1024u;
  bool ok=x.loadMultiPreset(1,0);x.prepareToPlay(48000,128);x.multiOn.store(true);
  for(int j=0;j<8;++j){auto file=dir.getChildFile("memory-"+juce::String(j)+".wav");ok=x.loadMultiSample(1,0,file).isEmpty()&&ok;ok&=x.retainedBytes==size_t(j+1)*chunk;}
  auto* last=x.multi[1].sample[0].load();auto extra=dir.getChildFile("memory-8.wav");
  ok&=x.retainedBytes==limit&&x.retainedSamples.size()==8;
  ok&=x.loadMultiSample(1,0,extra).isNotEmpty()&&x.multi[1].sample[0].load()==last&&x.retainedBytes==limit;
  ok&=x.loadMultiSample(1,1,dir.getChildFile("memory-7.wav")).isEmpty()&&x.multi[1].sample[1].load()==last&&x.retainedBytes==limit;
  x.requestSampleAudit();{juce::AudioBuffer<float> audio(2,128);juce::MidiBuffer midi;x.processBlock(audio,midi);}
  ok&=x.sampleAuditEligible()&&x.reclaimAuditedSampleForQA()==chunk&&x.retainedBytes==limit-chunk;
  ok=x.loadMultiSample(1,0,extra).isEmpty()&&ok;ok&=x.retainedBytes==limit&&x.multi[1].sample[1].load()==last;
  x.clearMultiSample(1,0);x.clearMultiSample(1,1);x.releaseResources();ok&=x.retainedBytes==0&&x.retainedSamples.empty()&&x.retainedSamplePaths.empty()&&x.retainedSampleSizes.empty()&&x.retainedSampleTimes.empty();
  return ok;
}
bool cosmosTestImport(juce::AudioProcessor& p,const juce::File& f,bool table){auto& x=static_cast<Processor&>(p);return (table?x.loadTable(0,f):x.loadSample(0,f)).isEmpty();}
bool cosmosTestAssets(juce::AudioProcessor& p,bool expected){auto& x=static_cast<Processor&>(p);return (x.samples[0].load()!=nullptr)==expected&&(x.tables[0].load()!=nullptr)==expected;}
bool cosmosTestLayout(juce::AudioProcessor& p,const juce::File& dir){auto& processor=static_cast<Processor&>(p);bool multiOk=processor.qualifyMulti();multiOk=processor.qualifyMultiOutputRecovery()&&multiOk;bool performanceOk=processor.qualifyMultiPerformance();bool factoryOk=processor.qualifyMultiFactory();bool parallelOk=processor.qualifyMultiParallel();std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());auto& e=static_cast<Editor&>(*editor);bool ui=e.qualifyModulationUI(dir);juce::Logger::writeToLog(ui?"Modulation drop target and halo: passed":"Modulation drop target and halo: FAILED");return e.qualifyLayout(dir)&&ui&&multiOk&&performanceOk&&factoryOk&&parallelOk;}
// Deterministic processor test, independent of host timing. Run only on a fresh instance.
bool cosmosTestMultiContinuity(juce::AudioProcessor& processor){
  auto& x=static_cast<Processor&>(processor);
  auto layout=x.getBusesLayout();
  for(int j=0;j<8;++j)layout.outputBuses.set(j,juce::AudioChannelSet::stereo());
  if(!x.setBusesLayout(layout))return false;
  x.setCurrentProgram(0);
  for(int j=1;j<8;++j)if(!x.loadMultiPreset(j,0))return false;
  for(int j=0;j<8;++j){
    x.multi[j].enabled.store(true);x.multi[j].channel.store(j+1);x.multi[j].output.store(j);
    x.multi[j].gain.store(.5f);
  }
  for(int k=0;k<4;++k)x.writeMultiLayer(2,k,8,.005f);
  x.multiOn.store(true);
  constexpr int blocks=48;
  for(int rate:{48000,176400}){
    const int frames=rate==48000?64:32;
    juce::AudioBuffer<float> reference(16,frames*blocks),audio(16,frames);
    juce::MidiBuffer midi;midi.ensureSize(4096);
    for(bool contend:{false,true}){
      if(!x.loadMultiPreset(1,0))return false;
      x.prepareToPlay(rate,frames);
      x.qaAH12CompleteBlocks=0;
      std::weak_ptr<Processor::MultiVoice> previous=x.multi[1].voice;
      bool ok=true,ready=false,release=false,timedOut=false;
      std::mutex gate;std::condition_variable cv;std::thread holder;
      auto unlock=[&]{
        if(!holder.joinable())return;
        {std::lock_guard<std::mutex> l(gate);release=true;}
        cv.notify_one();holder.join();
      };
      for(int block=0;block<blocks;++block){
        if(contend&&block==2){
          holder=std::thread([&]{
            std::lock_guard<std::mutex> control(x.multiMutex);
            std::unique_lock<std::mutex> l(gate);ready=true;cv.notify_one();
            timedOut=!cv.wait_for(l,std::chrono::seconds(5),[&]{return release;});
          });
          std::unique_lock<std::mutex> l(gate);cv.wait(l,[&]{return ready;});
        }
        if(contend&&block==8){
          unlock();
          if(timedOut)return false;
          // Publish twice while the old bank is pinned. Neither allocation nor
          // waiting is part of production rendering or the paced AH12 run.
          x.multiAfterAcquireForQA=[&]{
            std::thread publisher([&]{
              ok=x.loadMultiPreset(1,7)&&ok;
              ok=x.loadMultiPreset(1,21)&&ok;
              x.collectReturnedMulti();
              ok&=!previous.expired();
            });
            publisher.join();
          };
        }
        midi.clear();audio.clear();
        if(block==0)for(int j=0;j<8;++j)midi.addEvent(juce::MidiMessage::noteOn(j+1,48+j,.67f),1);
        if(block==3)midi.addEvent(juce::MidiMessage::noteOff(3,50),5);
        if(block==4)midi.addEvent(juce::MidiMessage::allSoundOff(4),7);
        if(block==10)midi.addEvent(juce::MidiMessage::noteOn(2,64,.55f),1);
        x.processBlock(audio,midi);
        x.multiAfterAcquireForQA={};
        if(contend&&block==9){
          x.collectReturnedMulti();
          ok&=previous.expired();
        }
        for(int ch=0;ch<16;++ch){
          if(!contend)reference.copyFrom(ch,block*frames,audio,ch,0,frames);
          for(int i=0;i<frames;++i){
            const auto v=audio.getSample(ch,i);
            ok&=std::isfinite(v);
            if(contend&&(ch/2!=1||block<=8))ok&=v==reference.getSample(ch,block*frames+i);
            if(ch/2==3&&(block>4||(block==4&&i>=7)))ok&=v==0.f;
            if(ch/2==2&&block==blocks-1)ok&=v==0.f;
            if(contend&&ch/2==1&&block==9)ok&=v==0.f;
          }
        }
        if(block==2||block==blocks-1)for(int j=1;j<8;++j){
          if(block==blocks-1&&(j==2||j==3))continue;
          ok&=audio.getMagnitude(2*j,0,frames)>0.f;
        }
      }
      unlock();
      ok&=x.qaAH12CompleteBlocks==blocks;
      x.releaseResources();
      if(!ok)return false;
    }
  }
  // A stopped host can replace all seven parts before its next callback.
  // No old synth may remain pinned, even without a timer or another edit.
  for(bool viaRelease:{false,true}){
    x.prepareToPlay(48000,64);
    juce::AudioBuffer<float> audio(16,64);
    juce::MidiBuffer midi;audio.clear();
    x.processBlock(audio,midi);
    if(viaRelease)x.releaseResources();else x.prepareToPlay(96000,128);
    for(int j=1;j<8;++j){
      std::weak_ptr<Processor::MultiVoice> previous=x.multi[j].voice;
      if(!x.loadMultiPreset(j,j+1)||!previous.expired())return false;
    }
  }
  return true;
}
bool cosmosTestRealtimeEnduranceAH12(juce::AudioProcessor& p){
  using Pacer=cosmos::qa::RealtimeClock;
  using Clock=Pacer::Clock;
  // The macOS runner lost entire periods when sleeping for larger buffers.
  // Restrict active waiting to this standalone test. Windows keeps its usual guard.
#if JUCE_MAC
  constexpr auto mode=Pacer::Mode::poll;
#else
  constexpr auto mode=Pacer::Mode::guardedSleep;
#endif
  juce::String control="rate,frames,wait_mode,seconds,expected,delivered,skipped,peak_wake_us,used_in_matrix\n";
  for(int rate:{48000,192000})for(int frames:{32,128,256,1024}){
    for(auto candidate:{Pacer::Mode::guardedSleep,Pacer::Mode::poll}){
      const auto data=Pacer::probe(rate,frames,candidate,2);
      auto line=juce::String(rate)+","+juce::String(frames)+","+
          (candidate==Pacer::Mode::poll?"poll":"sleep")+",2,"+juce::String(data.expected)+","+
          juce::String(data.delivered)+","+juce::String(data.skipped)+","+juce::String(data.peakUs,3)+","+
          juce::String(int(candidate==mode));
      control+=line+"\n";
      juce::Logger::writeToLog("AH12 CLOCK,"+line);
    }
  }
  if(!juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-ah12-clock.csv").replaceWithText(control))
    juce::Logger::writeToLog("Cannot save the clock control CSV");
  auto& x=static_cast<Processor&>(p);
  auto layout=x.getBusesLayout();
  for(int j=0;j<8;++j)layout.outputBuses.set(j,juce::AudioChannelSet::stereo());
  if(!x.setBusesLayout(layout))return false;
  auto configurePart=[&](int j){
    x.multi[j].enabled.store(true);x.multi[j].channel.store(j+1);x.multi[j].output.store(j);
    x.multi[j].gain.store(.5f);x.multi[j].mute.store(false);x.multi[j].solo.store(false);x.multi[j].arpPattern.store(-1);
    for(int k=0;k<4;++k){x.writeMultiLayer(j,k,0,1);x.writeMultiLayer(j,k,1,.25f);
      for(int o=0;o<5;++o){x.writeMultiOsc(j,k,o,0,0);x.writeMultiOsc(j,k,o,2,o==0?.4f:0.f);x.writeMultiOsc(j,k,o,4,1);}}
  };
  juce::String report="rate,frames,scheduled_seconds,wall_seconds,expected_callbacks,rendered_callbacks,skipped_callbacks,late_callbacks,callback_overruns,mean_budget_pct,p95_budget_pct,p99_budget_pct,peak_budget_pct,rss_start,rss_peak,rss_end,automation_events,preset_changes,finite,all_buses_audible,strict_deadline_pass,completed_presets,multi_render_misses,pre_callback_deadline_misses,worker_preset_peak_us,rss_samples,wake_peak_us,preparation_peak_us,verification_peak_us,verification_deadline_misses\n";
  auto file=juce::File::getCurrentWorkingDirectory().getChildFile("cosmos-ah12-realtime.csv");
  if(!file.replaceWithText(report))return false;
  bool all=true;
  // Reuse the QA measurement allocation across the matrix; no audio-path allocation.
  std::vector<double> timings;
  timings.reserve(192000*100/32);
  for(int rate:{44100,48000,88200,96000,176400,192000})for(int frames:{32,64,128,256,512,1024}){
    x.releaseResources();x.setCurrentProgram(0);x.prepareToPlay(rate,frames);
    bool setup=true;for(int j=1;j<8;++j)setup=x.loadMultiPreset(j,0)&&setup;
    for(int j=0;j<8;++j)configurePart(j);
    x.multiOn.store(true);
    juce::AudioBuffer<float> audio(16,frames);juce::MidiBuffer midi;midi.ensureSize(4096);
    const int expected=rate*100/frames;
    // Allocate and touch measurement storage before starting the deadline clock.
    timings.assign(static_cast<size_t>(expected),0.);size_t rendered=0;
    std::array<double,8> energy{};
    const auto rssStart=x.multiResidentBytes();auto rssPeak=rssStart;
    int skipped=0,late=0,overruns=0,preLate=0,edits=0,presets=0,lastNote=-1,lastEdit=-1,lastPreset=0,lastCompleted=0;
    double sum=0,peak=0,wakePeak=0,prepPeak=0,verifyPeak=0;int verifyMisses=0;bool finite=true;
    // AH12.7 demonstrated the benefit of moving private preset construction off the render loop.
    // No production scheduling change: this worker exists only in the QA harness.
    x.qaAH12CompleteBlocks=0;
    std::atomic<int> requested{0},completed{0};
    std::atomic<bool> stopWorker{false},workerOK{true};
    std::mutex workerMutex;std::condition_variable workerWake;
    double workerPeak=0.;int rssSamples=0;
    std::thread worker([&]{
      int done=0;auto nextRss=Clock::now();
      for(;;){
        {
          std::unique_lock<std::mutex> lk(workerMutex);
          workerWake.wait_until(lk,nextRss,[&]{return stopWorker.load()||requested.load()>done;});
        }
        if(stopWorker.load())break;
        if(Clock::now()>=nextRss){
          const auto rss=x.multiResidentBytes();
          if(rss==0)workerOK.store(false);
          rssPeak=std::max(rssPeak,rss);++rssSamples;
          nextRss=Clock::now()+std::chrono::seconds(1);
        }
        if(done<requested.load()){
          const int next=done+1,part=1+(next-1)%7;
          const auto before=Clock::now();
          if(!x.loadMultiPreset(part,next%10))workerOK.store(false);
          configurePart(part);
          workerPeak=std::max(workerPeak,std::chrono::duration<double,std::micro>(Clock::now()-before).count());
          done=next;completed.store(done);
        }
      }
    });
    const Pacer timer{rate,frames};
    const auto start=timer.start;
    auto at=[&](int slot){return timer.at(slot);};
    for(int slot=0;slot<expected;){
      const auto target=at(slot);
      const auto now=Pacer::wait(target,mode);
      wakePeak=std::max(wakePeak,std::chrono::duration<double,std::micro>(now-target).count());
      if(now>=at(slot+1)){
        const int next=timer.nextSlot(slot,expected,now);
        skipped+=next-slot;slot=next;continue;
      }
      const auto offset=std::int64_t(slot)*frames;
      const int note=int(offset*2/rate),edit=int(offset*50/rate),preset=int(offset/(20LL*rate));
      audio.clear();midi.clear();
      if(preset!=lastPreset){requested.store(preset);workerWake.notify_one();++presets;lastPreset=preset;}
      const int published=completed.load();if(published!=lastCompleted){lastCompleted=published;lastNote=-1;}
      if(note!=lastNote){for(int j=0;j<8;++j){midi.addEvent(juce::MidiMessage::allSoundOff(j+1),0);midi.addEvent(juce::MidiMessage::noteOn(j+1,48+j+(note%7),.65f),1);}lastNote=note;}
      if(edit!=lastEdit){for(int j=0;j<8;++j)for(int k=0;k<4;++k)x.writeMultiLayer(j,k,1,.15f+.02f*float(edit%10));++edits;lastEdit=edit;}
      const auto begin=Clock::now();prepPeak=std::max(prepPeak,std::chrono::duration<double,std::micro>(begin-now).count());preLate+=begin>at(slot+1);x.processBlock(audio,midi);const auto finish=Clock::now();
      const double budget=100.*std::chrono::duration<double>(finish-begin).count()*rate/frames;
      if(!std::isfinite(budget)||budget<0)finite=false;
      timings[rendered++]=budget;sum+=budget;peak=std::max(peak,budget);overruns+=budget>100.;late+=finish>at(slot+1);
      for(int ch=0;ch<16;++ch)for(int i=0;i<frames;++i){const float f=audio.getSample(ch,i);finite&=std::isfinite(f);energy[ch/2]+=double(f)*f;}
      const auto verified=Clock::now();verifyPeak=std::max(verifyPeak,std::chrono::duration<double,std::micro>(verified-finish).count());verifyMisses+=finish<=at(slot+1)&&verified>at(slot+1);
      ++slot;
    }
    std::this_thread::sleep_until(start+std::chrono::seconds(100));
    const double wall=std::chrono::duration<double>(Clock::now()-start).count();
    const int finishedBeforeStop=completed.load();
    stopWorker.store(true);workerWake.notify_one();worker.join();setup=setup&&workerOK.load();
    const auto rssEnd=x.multiResidentBytes();rssPeak=std::max(rssPeak,rssEnd);
    timings.resize(rendered);std::sort(timings.begin(),timings.end());
    auto pct=[&](double q){return timings.empty()?0.:timings[size_t(q*(timings.size()-1))];};
    const bool audible=std::all_of(energy.begin(),energy.end(),[](double e){return std::isfinite(e)&&e>1.e-8;});
    const auto missedRenders=static_cast<juce::int64>(rendered)-x.qaAH12CompleteBlocks;
    const bool strict=setup&&finite&&audible&&rssStart>0&&rssEnd>0&&edits>0&&presets==4&&finishedBeforeStop==4&&rssSamples>0&&skipped==0&&late==0&&overruns==0&&preLate==0&&missedRenders==0&&int(timings.size())==expected;
    all&=strict;
    auto row=juce::String(rate)+","+juce::String(frames)+",100,"+juce::String(wall,6)+","+juce::String(expected)+","+juce::String(int(timings.size()))+","+juce::String(skipped)+","+juce::String(late)+","+juce::String(overruns)+","+juce::String(sum/std::max<size_t>(1,timings.size()),6)+","+juce::String(pct(.95),6)+","+juce::String(pct(.99),6)+","+juce::String(peak,6)+","+juce::String(juce::int64(rssStart))+","+juce::String(juce::int64(rssPeak))+","+juce::String(juce::int64(rssEnd))+","+juce::String(edits)+","+juce::String(presets)+","+juce::String(int(finite))+","+juce::String(int(audible))+","+juce::String(int(strict))+","+juce::String(finishedBeforeStop)+","+juce::String(juce::int64(missedRenders))+","+juce::String(preLate)+","+juce::String(workerPeak,6)+","+juce::String(rssSamples)+","+juce::String(wakePeak,6)+","+juce::String(prepPeak,6)+","+juce::String(verifyPeak,6)+","+juce::String(verifyMisses);
    report+=row+"\n";if(!file.replaceWithText(report))return false;juce::Logger::writeToLog("AH12 REALTIME,"+row);
  }
  x.releaseResources();
  return all;
}

bool cosmosTestCache(juce::AudioProcessor& p){auto& x=static_cast<Processor&>(p);return x.retainedSamples.size()==1&&x.retainedTables.size()==1;}
#endif
