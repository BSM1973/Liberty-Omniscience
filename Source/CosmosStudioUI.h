// Artwork uses embedded images first and original instrument illustrations as a fallback.
class CosmosSourceArt final:public juce::Component{
 int kind=0,variant=0;juce::String source;juce::Image picture;
public:
 void set(int k,int v,juce::String path={}){
  if(k==kind&&v==variant&&path==source)return;kind=k;variant=v;source=path;picture=juce::Image{};
  if(path.isNotEmpty()){auto f=juce::File(path);for(auto* ext:{"png","jpg","jpeg"}){auto image=f.withFileExtension(ext);if(image.existsAsFile()&&image.getSize()>0&&image.getSize()<=16*1024*1024){auto decoded=juce::ImageFileFormat::loadFrom(image);if(decoded.isValid()&&decoded.getWidth()<=4096&&decoded.getHeight()<=4096){picture=decoded;break;}}}}
  repaint();
 }
 void setBank(juce::String key,juce::Image image){kind=15;variant=0;source=std::move(key);picture=std::move(image);repaint();}
 bool hasPhoto()const noexcept{return picture.isValid();}
 void paint(juce::Graphics& g)override{
  auto b=getLocalBounds().toFloat();if(b.isEmpty())return;
  if(picture.isValid()){g.fillAll(juce::Colour(0xff0c1019));g.drawImageWithin(picture,0,0,getWidth(),getHeight(),juce::RectanglePlacement::centred,false);return;}
  static constexpr unsigned colours[]={0xff4ca6da,0xff826bdb,0xffd38251,0xffc7a86c,0xff68c5a5,0xffa27bd0,0xffd46f92,0xff54b7a4,0xffc0a87c,0xff7c96db,0xff64a7d4,0xffa174ce,0xffc18b69,0xff72afc4,0xffd6b97b,0xff718096};
  auto c=juce::Colour(colours[std::clamp(kind,0,15)]);auto center=b.getCentre();
  g.setGradientFill(juce::ColourGradient(c.darker(2.6f),center.x,center.y,juce::Colour(0xff080b13),b.getRight(),b.getBottom(),true));g.fillRect(b);
  juce::Random rng(0x31f75+kind*7919+variant*17);
  for(int i=0;i<65;++i){float x=b.getX()+rng.nextFloat()*b.getWidth(),y=b.getY()+rng.nextFloat()*b.getHeight();g.setColour(c.withAlpha(.07f+rng.nextFloat()*.24f));g.fillEllipse(x,y,1.2f,1.2f);}
  float sz=std::min(b.getWidth(),b.getHeight())*.71f;auto r=juce::Rectangle<float>(sz,sz).withCentre(center);
  g.setColour(c.withAlpha(.13f));for(int i=0;i<5;++i)g.drawEllipse(r.expanded(i*4.f),.7f);
  g.setGradientFill(juce::ColourGradient(c.withAlpha(.45f),center.x,r.getY(),juce::Colour(0xff131a29),center.x,r.getBottom(),false));g.fillEllipse(r);
  g.setColour(c.withAlpha(.9f));g.drawEllipse(r,1.2f);
  juce::Path line;
  for(int i=0;i<130;++i){float q=i/129.f;float phase=q*juce::MathConstants<float>::twoPi;float wave=std::sin(phase*(2+kind%4))*.55f+std::sin(phase*(5+variant%5))*.18f;float x=r.getX()+r.getWidth()*(.12f+.76f*q),y=center.y+wave*sz*.28f;if(i==0)line.startNewSubPath(x,y);else line.lineTo(x,y);}
  g.setColour(c.withAlpha(.23f));g.strokePath(line,juce::PathStrokeType(5.f));g.setColour(c.brighter(.4f));g.strokePath(line,juce::PathStrokeType(1.7f));
  g.setColour(juce::Colour(0xff0b1019).withAlpha(.65f));g.fillRect(b.removeFromBottom(18));g.setFont(10.f);g.setColour(juce::Colours::white.withAlpha(.85f));g.drawFittedText(source.isNotEmpty()?"SOURCE AUDIO  /  ILLUSTRATION":"DARK COSMOS  /  ARTWORK",getLocalBounds().removeFromBottom(18),juce::Justification::centred,1);
 }
};
// Original Liberty interface, using the existing APVTS and engine.
// Included inside Plugin.cpp's anonymous namespace, after the existing components.

// Native front panel controls; no raster controls or fake interaction.
class StudioLook final:public Theme{
public:
 void drawRotarySlider(juce::Graphics& g,int x,int y,int w,int h,float pos,float start,float end,juce::Slider& s)override{
  auto b=juce::Rectangle<float>(float(x),float(y),float(w),float(h));auto c=b.getCentre();float radius=std::max(3.f,std::min(b.getWidth(),b.getHeight())*.34f);
  const int model=int(s.getProperties().getWithDefault("signatureFX",0));const int finish=int(s.getProperties().getWithDefault("signatureFinish",0));auto colour=juce::Colour(unsigned(juce::int64(s.getProperties().getWithDefault("signatureTrim",juce::var(juce::int64(0xff4fcce8u))))));
  const int ticks=model>0?(finish==1?12:finish==2?20:16):16;
  for(int j=0;j<=ticks;++j){float a=start+(end-start)*j/float(ticks);float rr=radius+5.f;g.setColour(juce::Colour(0xff9ca5b3).withAlpha(j%4==0?.8f:.43f));g.drawLine(c.x+std::sin(a)*rr,c.y-std::cos(a)*rr,c.x+std::sin(a)*(rr+2.5f),c.y-std::cos(a)*(rr+2.5f),1.f);}
  auto rim=juce::Rectangle<float>(radius*2,radius*2).withCentre(c);
  g.setColour(juce::Colour(0xff090c13));g.fillEllipse(rim.expanded(2));
  g.setGradientFill(juce::ColourGradient(juce::Colour(0xffa4adbc),c.x,c.y-radius,juce::Colour(0xff363a44),c.x,c.y+radius,false));g.fillEllipse(rim);
  auto face=rim.reduced(2.5f);g.setGradientFill(juce::ColourGradient(model>0&&finish==1?colour.darker(.65f):juce::Colour(0xff4f5664),c.x,c.y-radius,juce::Colour(0xff131720),c.x,c.y+radius,false));g.fillEllipse(face);
  if(model>0){if(finish==1||finish==2){const int grooves=finish==1?12:20;for(int i=0;i<grooves;++i){float a=juce::MathConstants<float>::twoPi*i/grooves;g.setColour((i%2?juce::Colours::black:juce::Colours::white).withAlpha(.23f));g.drawLine(c.x+std::sin(a)*radius*.76f,c.y-std::cos(a)*radius*.76f,c.x+std::sin(a)*radius*.92f,c.y-std::cos(a)*radius*.92f,1.f);}}else if(finish==3){g.setColour(colour.withAlpha(.55f));g.drawEllipse(face.reduced(2),1.f);}else{g.setColour(juce::Colours::white.withAlpha(.12f));g.drawEllipse(face.reduced(1),.8f);}}
  juce::Path arc;arc.addCentredArc(c.x,c.y,radius+2,radius+2,0,start,start+std::max(.001f,pos)*(end-start),true);g.setColour(colour);g.strokePath(arc,juce::PathStrokeType(model>0&&finish==3?2.4f:1.7f));
  float a=start+pos*(end-start);g.setColour(juce::Colour(0xfff0f3fa));if(model>0&&finish==3)g.fillEllipse(c.x+std::sin(a)*radius*.68f-1.8f,c.y-std::cos(a)*radius*.68f-1.8f,3.6f,3.6f);else g.drawLine(c.x+std::sin(a)*radius*.44f,c.y-std::cos(a)*radius*.44f,c.x+std::sin(a)*radius*.78f,c.y-std::cos(a)*radius*.78f,2.f);
 }
 void drawLinearSlider(juce::Graphics& g,int x,int y,int w,int h,float pos,float minPos,float maxPos,const juce::Slider::SliderStyle style,juce::Slider& s)override{
  if(style!=juce::Slider::LinearVertical&&style!=juce::Slider::LinearHorizontal){Theme::drawLinearSlider(g,x,y,w,h,pos,minPos,maxPos,style,s);return;}
  bool vertical=style==juce::Slider::LinearVertical;float cx=x+w*.5f,cy=y+h*.5f;auto track=vertical?juce::Rectangle<float>(cx-3,float(y),6,float(h)):juce::Rectangle<float>(float(x),cy-3,float(w),6);
  g.setColour(juce::Colour(0xff0e131b));g.fillRoundedRectangle(track,3);g.setColour(juce::Colour(0xff57606d));g.drawRoundedRectangle(track,3,.7f);
  auto thumb=vertical?juce::Rectangle<float>(23,13).withCentre({cx,pos}):juce::Rectangle<float>(13,21).withCentre({pos,cy});
  g.setGradientFill(juce::ColourGradient(juce::Colour(0xff929ba8),thumb.getX(),thumb.getY(),juce::Colour(0xff282d38),thumb.getX(),thumb.getBottom(),false));g.fillRoundedRectangle(thumb,2);
  g.setColour(juce::Colour(0xff10131a));g.drawRoundedRectangle(thumb,2,1);g.setColour(juce::Colour(0xff60d2e9));if(vertical)g.drawHorizontalLine(int(thumb.getCentreY()),thumb.getX()+3,thumb.getRight()-3);else g.drawVerticalLine(int(thumb.getCentreX()),thumb.getY()+3,thumb.getBottom()-3);
 }
};
class StudioLfoGraph final:public juce::Component{
 cosmos::LfoParams value{};float phase=-1;
public:
 void update(cosmos::LfoParams p,float ph){value=p;phase=ph;repaint();}
 void paint(juce::Graphics& g)override{
  g.fillAll(juce::Colour(0xff0c111c));auto b=getLocalBounds().toFloat().reduced(5);g.setColour(juce::Colour(0xff263343));
  for(int j=0;j<=4;++j)g.drawVerticalLine(int(b.getX()+b.getWidth()*j/4),b.getY(),b.getBottom());g.drawHorizontalLine(int(b.getCentreY()),b.getX(),b.getRight());
  juce::Path line;auto v=value;v.depth=1;for(int j=0;j<=128;++j){float q=j/128.f;float y=b.getCentreY()-cosmos::lfoAt(v,q)*b.getHeight()*.43f;if(j==0)line.startNewSubPath(b.getX(),y);else line.lineTo(b.getX()+q*b.getWidth(),y);}g.setColour(juce::Colour(0xff51cce8));g.strokePath(line,juce::PathStrokeType(1.6f));
  if(phase>=0&&phase<=1){g.setColour(juce::Colour(0xff79ddbc));g.drawVerticalLine(int(b.getX()+phase*b.getWidth()),b.getY(),b.getBottom());}
 }
};
class StudioAdsrGraph final:public juce::Component,public juce::SettableTooltipClient{
 std::array<float,4> values{};int handle=-1;float initial=0;juce::Point<float> origin;
 juce::Rectangle<float> graph()const{return getLocalBounds().toFloat().reduced(8);}
 std::array<juce::Point<float>,5> nodes()const{auto b=graph();auto x=[&](float q){return b.getX()+q*b.getWidth();};return {{{x(0),b.getBottom()},{x(.04f+.24f*values[0]),b.getY()},{x(.32f+.24f*values[1]),b.getBottom()-values[2]*b.getHeight()},{x(.66f),b.getBottom()-values[2]*b.getHeight()},{x(.73f+.27f*values[3]),b.getBottom()}}};}
public:
 std::function<void(int,float,bool,bool)> edit;
 void update(const std::array<float,4>& v){if(v!=values){values=v;repaint();}}
 void mouseDown(const juce::MouseEvent& e)override{auto n=nodes();int ids[]={0,1,2,3};int pts[]={1,2,3,4};float best=18;handle=-1;for(int i=0;i<4;++i){float dist=n[pts[i]].getDistanceFrom(e.position);if(dist<best){best=dist;handle=ids[i];}}if(handle>=0){initial=values[handle];origin=e.position;if(edit)edit(handle,initial,true,false);}}
 void mouseDrag(const juce::MouseEvent& e)override{if(handle>=0&&edit){auto b=graph();float delta=handle==2?(origin.y-e.position.y)/std::max(1.f,b.getHeight()):(e.position.x-origin.x)/std::max(1.f,b.getWidth()*.25f);edit(handle,std::clamp(initial+delta,0.f,1.f),false,false);}}
 void mouseUp(const juce::MouseEvent& e)override{if(handle>=0){mouseDrag(e);if(edit)edit(handle,values[handle],false,true);}handle=-1;}
 void paint(juce::Graphics& g)override{g.fillAll(juce::Colour(0xff0c111c));auto b=graph();g.setColour(juce::Colour(0xff283443));for(int j=0;j<5;++j)g.drawHorizontalLine(int(b.getY()+b.getHeight()*j/4),b.getX(),b.getRight());auto n=nodes();juce::Path line;line.startNewSubPath(n[0]);for(int j=1;j<5;++j)line.lineTo(n[j]);g.setColour(juce::Colour(0xff5ac9e6));g.strokePath(line,juce::PathStrokeType(1.8f));for(int j=1;j<5;++j){g.setColour(juce::Colour(0xffd0e1ed));g.fillEllipse(n[j].x-3,n[j].y-3,6,6);}}
};


// Original hardware-inspired panel metadata for the existing DSP effect IDs.
// A/B are normalized parameters; never imply a physical control that is not implemented.
struct StudioFxFace{
 const char* family;const char* a;const char* b;unsigned colour;int kind;
};
static StudioFxFace studioFxFace(int type){
 static constexpr const char* utilityA[]={"","Gain","Drive","Drive","Coupure","Coupure","Résolution","Largeur","Vitesse"};
 static constexpr const char* utilityB[]={"","","","","","","","","Profondeur"};
 static constexpr const char* dynamicB[]={"Ratio","Ratio","Ratio","Ratio","Ratio","","Expansion","Atténuation","Sustain","Fréquence"};
 if(type<=0)return {"EMPLACEMENT LIBRE","","",0xff30333c,0};
 if(type<=8)return {"SIGNAL LAB",utilityA[type],utilityB[type],0xff34485a,1};
 if(type<=18)return {"DYNAMIQUE",type==17?"Attaque":"Seuil",dynamicB[type-9],0xff443c30,2};
 if(type<=28){const char* tone=type==20||type==21||type==22||type==27?"":type==19||type==24?"Asymétrie":type==28?"Rectification":"Couleur";return {"ANALOG CIRCUIT","Drive",tone,0xff4c3031,3};}
 if(type<=48){
  const char* a="Vitesse",*b="Profondeur";if(type==42||type==43)a="Fréquence";if(type==43)b="Direction";if(type==45||type==46)a="";if(type==45)b="Largeur";if(type==46)b="Retard";if(type==48){a="Fréquence";b="Résonance";}
  return {"MODULATION",a,b,0xff263e4d,4};
 }
 if(type<=63)return {"ECHO LAB","Temps","Feedback G",0xff3e304e,5};
 if(type<=78)return {"ACOUSTIC SPACE","Décroissance","Diffusion",0xff294748,6};
 return {"SPECTRAL / CREATIVE",cosmos::creativeA[type-79],type==79||type==81?"":cosmos::creativeB[type-79],0xff303b60,7};
}

// Each model has an authored finish, not merely a shared family tint.
struct StudioFxFinish{unsigned base,trim;int texture;};
static constexpr StudioFxFinish studioFxFinishes[101]={
 {0x30333c,0x74808c,0},
 // Utility
 {0x273b48,0x8fc3d5,0},{0x47362b,0xd6ae77,1},{0x432b34,0xe5978d,2},{0x243e3d,0x8acbb8,0},{0x293c54,0x98b5eb,0},{0x332d4c,0xc3a4f2,3},{0x253c4d,0x86d6ed,3},{0x3e3449,0xd2a8e8,1},
 // Dynamics
 {0x303942,0xaac3ce,0},{0x473629,0xf2c982,1},{0x344137,0xbcd59c,2},{0x473037,0xf0b6a8,1},{0x30394d,0x8cb9eb,3},{0x3f3030,0xf1a796,0},{0x3c4531,0xc9d28b,2},{0x273b3e,0x8dd1c7,3},{0x4a392b,0xe3b57e,1},{0x393c50,0xb1b8f0,0},
 // Analog
 {0x49352b,0xf2c181,1},{0x3f382c,0xb6d0a3,2},{0x303b43,0xa6c8da,0},{0x482e33,0xe89f9b,1},{0x45372f,0xe2ac81,2},{0x383044,0xc4a3dd,3},{0x4b3030,0xf1a063,2},{0x263b3b,0x84d5ba,0},{0x36304c,0xc3b1f3,3},{0x3d432e,0xd1d689,1},
 // Modulation
 {0x28464a,0x81d0c5,0},{0x29415b,0x9bb8f2,3},{0x3d3959,0xc1aceb,1},{0x31484b,0x91cfd2,2},{0x403247,0xdab3ec,2},{0x293849,0x86bde1,0},{0x45342e,0xe6ba8d,1},{0x353d4e,0xb3c4ef,0},{0x443044,0xe6a8d5,3},{0x354638,0xb8dca2,2},{0x49382a,0xefc085,1},{0x343953,0xa1b4ee,3},{0x294947,0x8de0c5,0},{0x493345,0xefafd9,2},{0x343d52,0xb9c9ef,3},{0x3f4430,0xcad58d,2},{0x29404d,0x9cc8e3,0},{0x354248,0xadd6d9,1},{0x423b2d,0xe9cd8e,2},{0x34344c,0xc3b6ed,3},
 // Delays
 {0x283d54,0x86c7f2,0},{0x3d432e,0xc8d495,2},{0x49372c,0xeac190,1},{0x303d50,0x94dbdf,3},{0x353552,0xb6b0ed,3},{0x43334c,0xd8acec,2},{0x41303f,0xe6a8d2,1},{0x303d37,0xa4d4a6,2},{0x29494c,0x8edfd0,0},{0x3a3154,0xb6a6f3,3},{0x453b54,0xe0c1f5,1},{0x2d424f,0x9ad3ee,0},{0x293c53,0x9bb8eb,3},{0x3d4932,0xcedb91,2},{0x48392c,0xeac78f,1},
 // Reverbs
 {0x37483d,0xa9d0a6,2},{0x30454d,0xa0ccd8,0},{0x4a4032,0xe1c39a,1},{0x29474a,0x8fd9d0,0},{0x3c4540,0xb4e0cb,2},{0x38354d,0xd3bfeb,1},{0x3c454e,0xc5d7e4,0},{0x49402d,0xe5c882,2},{0x2c4050,0x98caeb,3},{0x443856,0xe1b5f3,3},{0x3e3048,0xd9a7d9,2},{0x3e3731,0xe0bb9b,1},{0x2d4946,0x8fddc7,3},{0x363d55,0xb6bff2,3},{0x293d47,0x9bdee3,0},
 // Creative
 {0x293b56,0xa6d5f7,3},{0x3c3557,0xd1b2f5,3},{0x32434f,0x9cdce7,0},{0x43354e,0xe3afee,2},{0x293e48,0x93cfcf,0},{0x393e52,0xb9c8eb,3},{0x35354a,0xbcb4ee,3},{0x3e324a,0xe5b4d9,1},{0x2f4355,0x98c8f4,0},{0x3b3d31,0xd8dba0,2},{0x493532,0xe7a9a0,1},{0x344b47,0x9de2cb,3},{0x2d4257,0x93c3ef,3},{0x403244,0xd7a9df,2},{0x443534,0xf2b0a0,3},{0x303b4d,0x9bc8ed,0},{0x374431,0xc8dc9c,2},{0x453d30,0xe7c48a,1},{0x3a3451,0xd0b4f0,3},{0x2d454c,0x99d9e1,0},{0x4a352c,0xf1bd8a,1},{0x323f56,0xb7c9f3,3}
};
static juce::Colour fxFinishColour(int t){return juce::Colour(0xff000000u|studioFxFinishes[std::clamp(t,0,100)].base);}
static juce::Colour fxFinishTrim(int t){return juce::Colour(0xff000000u|studioFxFinishes[std::clamp(t,0,100)].trim);}
static juce::Image makeFxPlate(int t){
 auto spec=studioFxFinishes[std::clamp(t,0,100)];juce::Image img(juce::Image::RGB,908,102,true);juce::Graphics g(img);auto base=fxFinishColour(t),trim=fxFinishTrim(t);
 g.setGradientFill(juce::ColourGradient(base.brighter(.18f),0,0,base.darker(.48f),0,102,false));g.fillAll();
 juce::Random rng(1709+t*811);
 if(spec.texture==0){for(int y=2;y<100;++y){g.setColour(juce::Colours::white.withAlpha(rng.nextFloat()*.055f));g.drawHorizontalLine(y,50,900);}}
 else if(spec.texture==1){for(int x=54;x<900;x+=3){g.setColour(juce::Colours::black.withAlpha(.055f+rng.nextFloat()*.08f));g.drawVerticalLine(x,2,100);}}
 else if(spec.texture==2){for(int n=0;n<3200;++n){float x=50+rng.nextFloat()*850,y=2+rng.nextFloat()*98;g.setColour((n%2?juce::Colours::white:juce::Colours::black).withAlpha(.09f));g.fillEllipse(x,y,1.3f,1.3f);}}
 else {for(int x=54;x<900;x+=9){g.setColour(trim.withAlpha(.045f));g.drawLine(float(x),2,float(x+42),100,.65f);}}
 g.setColour(trim.withAlpha(.35f));g.drawRoundedRectangle(2,2,904,98,4,1);g.setColour(juce::Colours::black.withAlpha(.35f));g.fillRoundedRectangle(287,18,395,80,5);g.setColour(trim.withAlpha(.19f));g.drawRoundedRectangle(287,18,395,80,5,.7f);
 return img;
}

static bool signatureStereo(int t){return t==7||t==45||t==46||t==98;}
static bool signatureModulation(int t){return (t>=29&&t<=41)||t==44||t==47;}
class StudioFxMeter final:public juce::Component{
 int type=0;bool enabled=false;float peak=0,gr=0,phase=0,correlation=0;juce::String setting;std::array<float,24> spectrum{};
public:
 void update(int t,bool on,float p,float reduction,juce::String readout,const std::array<float,24>& bins,float ph,float corr){phase=std::isfinite(ph)?ph:0;correlation=std::isfinite(corr)?std::clamp(corr,-1.f,1.f):0;type=t;enabled=on;peak=on&&std::isfinite(p)?std::max(0.f,p):0.f;gr=on&&std::isfinite(reduction)?std::max(0.f,reduction):0.f;setting=readout;spectrum=bins;repaint();}
 void paint(juce::Graphics& g)override{
  auto bounds=getLocalBounds().toFloat();g.setColour(juce::Colour(0xff0b1017));g.fillRoundedRectangle(bounds,4);g.setColour(juce::Colour(0xff65707b));g.drawRoundedRectangle(bounds,4,1);
  if(type==0){g.setFont(12.f);g.setColour(juce::Colour(0xff7f8998));g.drawText("LIBRE",getLocalBounds(),juce::Justification::centred);return;}
  bool dynamics=type>=9&&type<=18;float db=20*std::log10(std::max(peak,.000001f));
  g.setFont(10.f);g.setColour(juce::Colour(0xffc2d1de));g.drawText(dynamics?juce::String("GR (dB)"):cosmos::creativeSpectral(type)?juce::String("SPECTRE -72 / 0 dB"):signatureStereo(type)?juce::String::fromUTF8("CORRÉLATION"):signatureModulation(type)?juce::String("PHASE LFO"):juce::String::fromUTF8("CRÊTE (dBFS)"),4,2,getWidth()-8,14,juce::Justification::centred);
  if(dynamics){
   auto b=bounds.reduced(8);auto center=juce::Point<float>(b.getCentreX(),b.getBottom()-8);float radius=std::min(b.getWidth()*.44f,b.getHeight()*.7f);
   g.setColour(juce::Colour(0xffb8a17e));g.fillRoundedRectangle(b.withTrimmedTop(12),3);
   for(int i=0;i<=12;++i){float a=-1.1f+2.2f*i/12.f;g.setColour(juce::Colour(0xff4b3d2b));g.drawLine(center.x+std::sin(a)*radius*.8f,center.y-std::cos(a)*radius*.8f,center.x+std::sin(a)*radius,center.y-std::cos(a)*radius,1.f);}
   float a=-1.1f+2.2f*std::clamp(gr/30.f,0.f,1.f);g.setColour(juce::Colour(0xff642e25));g.drawLine(center.x,center.y,center.x+std::sin(a)*radius*.86f,center.y-std::cos(a)*radius*.86f,1.7f);
   g.setColour(juce::Colour(0xff302719));g.setFont(11.f);g.drawText(juce::String(gr,1),4,getHeight()-16,getWidth()-8,14,juce::Justification::centred);
  }else if(cosmos::creativeSpectral(type)){
   auto track=bounds.reduced(8).withTrimmedTop(15).withTrimmedBottom(22);float step=track.getWidth()/24.f;
   for(int i=0;i<24;++i){float v=enabled&&std::isfinite(spectrum[i])?std::clamp((20.f*std::log10(std::max(1e-6f,spectrum[i]))+72.f)/72.f,0.f,1.f):0.f;g.setColour(fxFinishTrim(type));g.fillRect(track.getX()+i*step,track.getBottom()-v*track.getHeight(),std::max(1.f,step-1),v*track.getHeight());}
   g.setColour(fxFinishTrim(type));g.setFont(11.f);g.drawText(setting,4,getHeight()-20,getWidth()-8,16,juce::Justification::centred);
  }else if(signatureStereo(type)){
   auto b=bounds.reduced(10).withTrimmedTop(19).withTrimmedBottom(27);g.setColour(juce::Colour(0xff293543));g.fillRoundedRectangle(b,3);
   g.setColour(juce::Colour(0xff8f5153));g.fillRect(b.withWidth(b.getWidth()*.5f));g.setColour(juce::Colour(0xff28594e));g.fillRect(b.withTrimmedLeft(b.getWidth()*.5f));
   g.setColour(juce::Colour(0xffdce7ec));g.drawVerticalLine(int(b.getCentreX()),b.getY(),b.getBottom());
   if(enabled){float x=b.getX()+(.5f+.5f*correlation)*b.getWidth();g.setColour(fxFinishTrim(type));g.fillRoundedRectangle(x-2,b.getY(),4,b.getHeight(),1);}
   g.setColour(juce::Colour(0xffaabcc8));g.setFont(10.f);g.drawText("-1",7,getHeight()-26,24,12,juce::Justification::centredLeft);g.drawText("+1",getWidth()-31,getHeight()-26,24,12,juce::Justification::centredRight);
   g.setColour(fxFinishTrim(type));g.setFont(11.f);g.drawText(enabled?juce::String(correlation,2):"OFF",4,getHeight()-17,getWidth()-8,15,juce::Justification::centred);
  }else if(signatureModulation(type)){
   auto b=bounds.reduced(8).withTrimmedTop(16).withTrimmedBottom(23);g.setColour(juce::Colour(0xff303c4b));g.drawHorizontalLine(int(b.getCentreY()),b.getX(),b.getRight());
   juce::Path path;for(int i=0;i<=96;++i){float q=i/96.f,x=b.getX()+q*b.getWidth(),y=b.getCentreY()-std::sin(q*juce::MathConstants<float>::twoPi)*b.getHeight()*.37f;if(i==0)path.startNewSubPath(x,y);else path.lineTo(x,y);}
   g.setColour(fxFinishTrim(type).withAlpha(.55f));g.strokePath(path,juce::PathStrokeType(1.2f));if(enabled){float q=phase-std::floor(phase);g.setColour(fxFinishTrim(type));g.fillEllipse(b.getX()+q*b.getWidth()-2.5f,b.getCentreY()-std::sin(q*juce::MathConstants<float>::twoPi)*b.getHeight()*.37f-2.5f,5,5);}
   g.setColour(fxFinishTrim(type));g.setFont(11.f);g.drawFittedText(setting,4,getHeight()-19,getWidth()-8,16,juce::Justification::centred,1);
  }else{
   auto track=bounds.reduced(9).withTrimmedTop(15).withTrimmedBottom(30);
   float level=std::clamp((db+60.f)/60.f,0.f,1.f);
   for(int i=0;i<16;++i){float width=track.getWidth()/16.f;auto bar=juce::Rectangle<float>(track.getX()+i*width,track.getY(),std::max(1.f,width-2),track.getHeight());auto c=i>=14?juce::Colour(0xffd66b59):i>=11?juce::Colour(0xffdeb265):juce::Colour(0xff55c9b0);g.setColour(c.withAlpha(enabled&&level>float(i)/16.f?1.f:.12f));g.fillRoundedRectangle(bar,1);}
   g.setColour(juce::Colour(0xffd8e1ea));g.setFont(12.f);g.drawText(!enabled?"OFF":db<=-119?"-inf":juce::String(db,1),4,getHeight()-30,getWidth()-8,15,juce::Justification::centred);g.setFont(10.f);g.setColour(fxFinishTrim(type));g.drawFittedText(setting,4,getHeight()-15,getWidth()-8,13,juce::Justification::centred,1);
  }
 }
};


class StudioArpGrid final:public juce::Component{
 Processor& p;int mode=0,selected=0,drag=-1,voice=0;juce::RangedAudioParameter* editing=nullptr;
 juce::Rectangle<float> plot()const{return getLocalBounds().toFloat().reduced(8).withTrimmedTop(8).withTrimmedBottom(50);}
 int stepAt(float x)const{auto b=plot();return std::clamp(int((x-b.getX())/std::max(1.f,b.getWidth())*32),0,31);}
 void apply(float y){if(!editing)return;auto b=plot();float v=std::clamp((b.getBottom()-y)/b.getHeight(),0.f,1.f);editing->setValueNotifyingHost(v);repaint();}
public:
 explicit StudioArpGrid(Processor& x):p(x){}
 void setMode(int v){mode=v;repaint();}void setVoice(int v){voice=v;repaint();}int selectedStep()const{return selected;}
 void mouseDown(const juce::MouseEvent& e)override{selected=stepAt(e.position.x);auto b=plot();if(e.position.y>b.getBottom()){auto key=arpId(selected,"on");p.setArpValue(key,p.arpSteps[selected][0]->load()>.5f?0.f:1.f);repaint();return;}drag=selected;const char* keys[3][4]={{"velocity","velocity2","velocity3","velocity4"},{"gate","gate2","gate3","gate4"},{"pitch","pitch2","pitch3","pitch4"}};if(voice>0&&mode<3){p.setArpValue(arpId(drag,"voices"),float(std::max(voice+1,int(p.arpSteps[drag][4]->load()))));p.setArpValue(arpId(drag,"independent"),1);}editing=p.state.getParameter(arpId(drag,mode<3?keys[mode][voice]:mode==3?"probability":"ratchet"));if(editing){editing->beginChangeGesture();apply(e.position.y);}}
 void mouseDrag(const juce::MouseEvent& e)override{apply(e.position.y);}
 void mouseUp(const juce::MouseEvent&)override{if(editing)editing->endChangeGesture();editing=nullptr;drag=-1;}
 void paint(juce::Graphics& g)override{
  auto b=plot();g.fillAll(juce::Colour(0xff0d121c));auto q=p.arpConfig();float dx=b.getWidth()/32;int play=p.arpPlayStep.load();
  for(int k=0;k<=4;++k){g.setColour(juce::Colour(0xff2c3949));g.drawHorizontalLine(int(b.getY()+b.getHeight()*k/4),b.getX(),b.getRight());}
  for(int j=0;j<32;++j){auto st=q.steps[j];float x=b.getX()+j*dx;auto cell=juce::Rectangle<float>(x+1,b.getY(),dx-2,b.getHeight());if(j>=q.length){g.setColour(juce::Colour(0xff080b11));g.fillRect(cell);}else if(j==play){g.setColour(juce::Colour(0xff233c52));g.fillRect(cell);}
   float v=mode==0?(voice&&st.independent?st.extraVelocity[voice-1]:st.velocity):mode==1?(voice&&st.independent?st.extraGate[voice-1]:st.gate):mode==2?((voice?st.extra[voice-1]:st.pitch)+24)/48.f:mode==3?st.probability:(st.ratchet-1)/3.f;auto colour=st.on&&j<q.length?juce::Colour(0xff3b9ec4):juce::Colour(0xff343b47);g.setGradientFill(juce::ColourGradient(colour.brighter(.25f),x,b.getBottom()-v*b.getHeight(),colour.darker(.45f),x,b.getBottom(),false));g.fillRoundedRectangle(cell.withTrimmedTop((1-v)*cell.getHeight()),2);
   g.setColour(juce::Colour(j%4==0?0xff455a70:0xff263343));g.drawVerticalLine(int(x),b.getY(),b.getBottom());
   auto button=juce::Rectangle<float>(x+2,b.getBottom()+7,dx-4,24);g.setColour(st.on&&j<q.length?juce::Colour(0xff297d9a):juce::Colour(0xff222831));g.fillRoundedRectangle(button,2);if(j==selected||j==play){g.setColour(juce::Colour(0xff92eaff));g.drawRoundedRectangle(button,2,1);}
   g.setColour(juce::Colour(0xffbdcbd9));g.setFont(11.f);g.drawText(juce::String(j+1),int(x),int(b.getBottom()+34),int(dx),15,juce::Justification::centred);if(st.voices>1&&st.on){g.setColour(juce::Colour(0xffd2b479));g.setFont(10.f);g.drawText(juce::String(st.voices),int(x),int(b.getY()+3),int(dx),13,juce::Justification::centred);}
  }
  if(mode==2){g.setColour(juce::Colour(0xff94a6bb));g.drawHorizontalLine(int(b.getCentreY()),b.getX(),b.getRight());}
 }
};
class StudioArpPage final:public juce::Component{
 Processor& p;using SA=State::SliderAttachment;using CA=State::ComboBoxAttachment;using BA=State::ButtonAttachment;
 StudioArpGrid grid;juce::ToggleButton enabled{"ARP"},latch{"Latch"},hostSync{"PPQ"};juce::ComboBox direction,division,patterns,groove,voice;juce::TextEditor search;juce::Slider grooveAmount;juce::TextButton audition{juce::String::fromUTF8("ÉCOUTER")};std::array<juce::Slider,5> sliders;std::array<juce::TextButton,5> modes;std::unique_ptr<CA> grooveAtt;std::unique_ptr<SA> grooveAmountAtt;juce::TextButton reset{"RESET"},importMidi{"IMPORT MIDI"},exportMidi{"EXPORT MIDI"},capture{"CAPTURE"},exportCapture{"EXPORT CAP."},mono{"MONO"};struct DragMidi:juce::TextButton{using juce::TextButton::TextButton;std::function<void()> drag;bool sent=false;void mouseDown(const juce::MouseEvent& e)override{sent=false;juce::TextButton::mouseDown(e);}void mouseDrag(const juce::MouseEvent& e)override{if(!sent&&e.getDistanceFromDragStart()>5){sent=true;if(drag)drag();}}}dragMidi{"GLISSER MIDI"};juce::Label status;
 std::array<std::unique_ptr<SA>,5> sa;std::array<std::unique_ptr<CA>,2> ca;std::array<std::unique_ptr<BA>,3> ba;std::unique_ptr<juce::FileChooser> chooser;
 void file(bool save,bool captured=false){chooser=std::make_unique<juce::FileChooser>(save?"Exporter le pattern MIDI":"Importer un pattern MIDI",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Cosmos-Arp.mid"),"*.mid;*.midi");auto safe=juce::Component::SafePointer<StudioArpPage>(this);chooser->launchAsync((save?juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting:juce::FileBrowserComponent::openMode)|juce::FileBrowserComponent::canSelectFiles,[safe,save,captured](const juce::FileChooser& fc){if(!safe||fc.getResult()==juce::File())return;bool ok=save?(captured?safe->writeCapture(fc.getResult().withFileExtension("mid")):safe->writeMidi(fc.getResult().withFileExtension("mid"))):safe->readMidi(fc.getResult());safe->status.setText(ok?(save?juce::String::fromUTF8("Pattern MIDI exporté"):juce::String::fromUTF8("Pattern MIDI importé")):juce::String::fromUTF8("Échec : fichier MIDI incompatible"),juce::dontSendNotification);});}
 bool writeMidi(const juce::File& f){auto q=p.arpConfig();juce::MidiMessageSequence seq;double tick=960*cosmos::arpBeats(q.division),pos=0;for(int j=0;j<q.length;++j){auto st=q.steps[j];double dur=tick*(1+(j%2==0?1:-1)*q.swing+cosmos::arpGroove(j+1,q.groove,q.grooveAmount)-cosmos::arpGroove(j,q.groove,q.grooveAmount));if(st.on&&st.probability>0){int repeats=std::clamp(st.ratchet,1,4);for(int repeat=0;repeat<repeats;++repeat)for(int k=0;k<std::clamp(st.voices,1,4);++k){int note=60+(k?st.extra[k-1]:st.pitch);auto on=juce::MidiMessage::noteOn(1,note,k&&st.independent?st.extraVelocity[k-1]:st.velocity);on.setTimeStamp(pos+repeat*dur/repeats);seq.addEvent(on);auto off=juce::MidiMessage::noteOff(1,note);off.setTimeStamp(pos+repeat*dur/repeats+std::max(1.,dur/repeats*(k&&st.independent?st.extraGate[k-1]:st.gate)*q.gate));seq.addEvent(off);}}pos+=dur;}seq.updateMatchedPairs();juce::MidiFile midi;midi.setTicksPerQuarterNote(960);midi.addTrack(seq);juce::FileOutputStream out(f);if(!out.openedOk())return false;out.setPosition(0);out.truncate();return midi.writeTo(out,0);}
 bool writeCapture(const juce::File& f){if(p.arpCaptureStatus.load(std::memory_order_acquire)!=2||p.arpCaptureRequest.load()!=0||p.arpCaptureCount.load()<=0)return false;juce::MidiMessageSequence seq;for(int i=0;i<p.arpCapture.size;++i){auto n=p.arpCapture.notes[i];auto on=juce::MidiMessage::noteOn(n.channel+1,n.pitch,juce::uint8(n.velocity));on.setTimeStamp(n.tick);seq.addEvent(on);auto off=juce::MidiMessage::noteOff(n.channel+1,n.pitch);off.setTimeStamp(n.tick+n.duration);seq.addEvent(off);}seq.updateMatchedPairs();juce::MidiFile midi;midi.setTicksPerQuarterNote(960);midi.addTrack(seq);juce::FileOutputStream out(f);if(!out.openedOk())return false;out.setPosition(0);out.truncate();return midi.writeTo(out,0);}
 void dragFile(){auto f=juce::File::getSpecialLocation(juce::File::tempDirectory).getNonexistentChildFile("Omniscience-Arp",".mid");bool captured=p.arpCaptureStatus.load()==2&&p.arpCaptureCount.load()>0;bool ok=captured?writeCapture(f):writeMidi(f);if(ok)juce::DragAndDropContainer::performExternalDragDropOfFiles({f.getFullPathName()},false,this);else status.setText("Export MIDI impossible",juce::dontSendNotification);}
 bool readMidi(const juce::File& f){if(f.getSize()>8*1024*1024)return false;juce::FileInputStream in(f);juce::MidiFile midi;if(!in.openedOk()||!midi.readFrom(in)||midi.getTimeFormat()<=0)return false;auto q=p.arpConfig();double tick=midi.getTimeFormat()*cosmos::arpBeats(q.division);for(auto& st:q.steps){st.on=false;st.voices=1;st.extra={};st.probability=1;st.ratchet=1;st.independent=false;}int last=-1;for(int k=0;k<midi.getNumTracks();++k){auto* seq=midi.getTrack(k);if(!seq)continue;for(int i=0;i<seq->getNumEvents();++i){auto* ev=seq->getEventPointer(i);auto m=ev->message;if(!m.isNoteOn())continue;int j=int(std::round(m.getTimeStamp()/tick));if(j<0||j>=32)continue;auto& st=q.steps[j];int pitch=std::clamp(m.getNoteNumber()-60,-24,24);if(st.on){bool duplicate=st.pitch==pitch;for(int v=1;v<st.voices;++v)duplicate|=st.extra[v-1]==pitch;if(!duplicate&&st.voices<4){int v=st.voices++-1;st.extra[v]=pitch;st.extraVelocity[v]=m.getFloatVelocity();int end=seq->getIndexOfMatchingKeyUp(i);st.extraGate[v]=end>=0?std::clamp(float((seq->getEventPointer(end)->message.getTimeStamp()-m.getTimeStamp())/tick),.05f,1.f):.85f;st.independent=true;}continue;}st.on=true;st.velocity=m.getFloatVelocity();st.pitch=std::clamp(m.getNoteNumber()-60,-24,24);int end=seq->getIndexOfMatchingKeyUp(i);st.gate=end>=0?std::clamp(float((seq->getEventPointer(end)->message.getTimeStamp()-m.getTimeStamp())/tick),.05f,1.f):.85f;last=std::max(last,j);}}if(last<0)return false;q.length=last+1;q.swing=0;q.gate=1;q.groove=0;q.grooveAmount=0;p.loadArp(q);grid.repaint();return true;}
 void refreshPatterns(){const char* names[]={"Pulse","Octave","Groove","Staccato","Minimal","Shuffle","Triplets","Evolution","Melodic","Human"};int current=patterns.getSelectedId();patterns.clear(juce::dontSendNotification);for(int i=0;i<100;++i){auto name=juce::String(names[i/10])+" "+juce::String(i%10+1);if(name.containsIgnoreCase(search.getText()))patterns.addItem(name,i+1);}patterns.setSelectedId(current,juce::dontSendNotification);}
public:
 void stopPreview(){p.arpPreviewRequest.store(-1);}
 ~StudioArpPage()override{stopPreview();}
 explicit StudioArpPage(Processor& x):p(x),grid(x){
  for(auto* c:std::array<juce::Component*,14>{&enabled,&latch,&hostSync,&direction,&division,&patterns,&reset,&importMidi,&exportMidi,&status,&capture,&exportCapture,&dragMidi,&mono})addAndMakeVisible(*c);addAndMakeVisible(grid);for(auto* c:std::array<juce::Component*,5>{&groove,&voice,&search,&grooveAmount,&audition})addAndMakeVisible(*c);groove.addItemList({"Straight","Pocket","Funk","Push Pull"},1);grooveAtt=std::make_unique<CA>(p.state,"arpGroove",groove);grooveAmount.setSliderStyle(juce::Slider::LinearHorizontal);grooveAmount.setTextBoxStyle(juce::Slider::TextBoxRight,false,46,20);grooveAmountAtt=std::make_unique<SA>(p.state,"arpGrooveAmount",grooveAmount);voice.addItemList({"Note 1","Note 2","Note 3","Note 4"},1);voice.setSelectedId(1);voice.onChange=[this]{grid.setVoice(std::max(0,voice.getSelectedId()-1));};search.setTextToShowWhenEmpty("Rechercher",juce::Colour(0xff9aabbc));search.onTextChange=[this]{refreshPatterns();};audition.onClick=[this]{if(p.arpPreviewActive.load()){stopPreview();return;}int i=patterns.getSelectedId();if(i>0)p.arpPreviewRequest.store(i-1);};
  ba[0]=std::make_unique<BA>(p.state,"arpEnabled",enabled);ba[1]=std::make_unique<BA>(p.state,"arpLatch",latch);ba[2]=std::make_unique<BA>(p.state,"arpHostSync",hostSync);hostSync.setTooltip("PPQ : grille absolue pendant la lecture du DAW");
  direction.addItemList({"Up","Down","Up/Down","Random","As Played"},1);division.addItemList({"1/4","1/8","1/16","1/32","1/8T","1/16T","1/32T"},1);ca[0]=std::make_unique<CA>(p.state,"arpMode",direction);ca[1]=std::make_unique<CA>(p.state,"arpDivision",division);
  const char* keys[]={"arpLength","arpOctaves","arpSwing","arpHuman","arpGate"};for(int i=0;i<5;++i){auto& v=sliders[i];v.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);v.setTextBoxStyle(juce::Slider::TextBoxBelow,false,62,18);addAndMakeVisible(v);sa[i]=std::make_unique<SA>(p.state,keys[i],v);v.setNumDecimalPlacesToDisplay(i<2?0:2);}
  const char* names[]={"Pulse","Octave","Groove","Staccato","Minimal","Shuffle","Triplets","Evolution","Melodic","Human"};for(int i=0;i<100;++i)patterns.addItem(juce::String(names[i/10])+" "+juce::String(i%10+1),i+1);patterns.setTextWhenNothingSelected("100 patterns");patterns.onChange=[this]{if(int i=patterns.getSelectedId();i>0){auto q=cosmos::arpFactory(i-1);q.enabled=p.arpConfig().enabled;q.hostSync=p.arpConfig().hostSync;p.loadArp(q);grid.repaint();}};
  const char* labels[]={"VELOCITY","GATE","PITCH","PROBA","RATCHET"};for(int j=0;j<5;++j){modes[j].setButtonText(labels[j]);addAndMakeVisible(modes[j]);modes[j].onClick=[this,j]{for(int k=0;k<5;++k)modes[k].setToggleState(k==j,juce::dontSendNotification);grid.setMode(j);};}modes[0].setToggleState(true,juce::dontSendNotification);
  reset.onClick=[this]{auto q=cosmos::ArpConfig{};q.enabled=p.arpConfig().enabled;p.loadArp(q);patterns.setSelectedId(0,juce::dontSendNotification);grid.repaint();};importMidi.onClick=[this]{file(false);};exportMidi.onClick=[this]{file(true);};status.setJustificationType(juce::Justification::centredLeft);status.setText(juce::String::fromUTF8("4 notes / pas : édition indépendante via Note 1–4"),juce::dontSendNotification);capture.onClick=[this]{int state=p.arpCaptureStatus.load();if(!p.arpCaptureRequest.load()&&state!=3){if(state!=1)p.arpCaptureStatus.store(3);p.arpCaptureRequest.store(state==1?2:1);}};exportCapture.onClick=[this]{file(true,true);};dragMidi.drag=[this]{dragFile();};mono.onClick=[this]{p.setArpValue(arpId(grid.selectedStep(),"voices"),1);grid.repaint();};
 }
 void update(){audition.setButtonText(p.arpPreviewActive.load()?juce::String("STOP"):juce::String::fromUTF8("ÉCOUTER"));audition.setEnabled(p.arpPreviewActive.load()||patterns.getSelectedId()>0);int state=p.arpCaptureStatus.load();capture.setButtonText(state==1?"STOP CAP.":state==3?"ATTENTE":"CAPTURE");capture.setToggleState(state==1,juce::dontSendNotification);exportCapture.setEnabled(state==2&&p.arpCaptureCount.load()>0);repaint();grid.repaint();}
 void paint(juce::Graphics& g)override{g.fillAll(juce::Colour(0xff151922));g.setColour(juce::Colour(0xff57cbe8));g.setFont(juce::Font(juce::FontOptions(22.f,juce::Font::bold)));g.drawText("COSMOS ARPEGGIATOR",12,4,getWidth()-24,32,juce::Justification::centred);g.setColour(juce::Colour(0xffc2cedc));g.setFont(12.f);const char* names[]={"PAS","OCTAVES","SWING","HUMANIZE","GATE"};for(int j=0;j<5;++j)g.drawText(names[j],320+j*108,52,104,16,juce::Justification::centred);g.drawText("TEMPO DAW / "+juce::String(p.studioTempo.load(),1)+" BPM",14,135,282,18,juce::Justification::centredLeft);g.drawText("CAPTURE : "+juce::String(p.arpCaptureCount.load())+" notes"+(p.arpCaptureFull.load()?" / MAX":""),430,490,455,22,juce::Justification::centredRight);}
 void resized()override{enabled.setBounds(14,42,88,28);latch.setBounds(108,42,90,28);hostSync.setBounds(206,42,90,28);patterns.setBounds(14,76,180,29);audition.setBounds(200,76,96,29);search.setBounds(14,110,282,25);direction.setBounds(14,155,139,30);division.setBounds(158,155,138,30);for(int j=0;j<5;++j)sliders[j].setBounds(333+j*108,70,80,90);for(int j=0;j<5;++j)modes[j].setBounds(320+j*91,166,86,28);voice.setBounds(777,166,117,28);groove.setBounds(14,190,139,25);grooveAmount.setBounds(158,190,138,25);grid.setBounds(12,220,getWidth()-24,221);reset.setBounds(12,451,100,32);importMidi.setBounds(122,451,142,32);exportMidi.setBounds(274,451,142,32);capture.setBounds(426,451,104,32);exportCapture.setBounds(536,451,116,32);dragMidi.setBounds(658,451,136,32);mono.setBounds(800,451,94,32);status.setBounds(12,490,412,22);}
 bool qualify(const juce::File& dir,bool roundtrip){bool ok=true;if(roundtrip){juce::MemoryBlock before;p.getStateInformation(before);auto q=cosmos::arpFactory(0);q.enabled=true;q.length=4;q.swing=0;q.gate=1;q.steps[0]={true,.7f,.5f,7};q.steps[1].on=false;q.steps[3].pitch=-5;q.steps[0].voices=3;q.steps[0].extra={10,14,0};q.steps[0].independent=true;q.steps[0].extraVelocity={.4f,.6f,1};q.steps[0].extraGate={.3f,.7f,1};q.steps[0].ratchet=3;q.steps[0].probability=.65f;q.groove=2;q.grooveAmount=.7f;q.hostSync=true;p.loadArp(q);juce::MemoryBlock saved;p.getStateInformation(saved);p.resetArpParameters();p.setStateInformation(saved.getData(),int(saved.getSize()));auto restored=p.arpConfig();ok&=restored.enabled&&restored.length==4&&restored.steps[0].pitch==7&&restored.hostSync&&restored.steps[0].voices==3&&restored.steps[0].extra[1]==14&&!restored.steps[1].on&&restored.steps[0].independent&&restored.steps[0].ratchet==3&&std::abs(restored.steps[0].probability-.65f)<.011f&&restored.groove==2&&std::abs(restored.grooveAmount-.7f)<.011f;restored.steps[0].ratchet=1;restored.steps[0].probability=1;restored.grooveAmount=0;p.loadArp(restored);auto f=dir.getChildFile("arp-roundtrip.mid");ok&=writeMidi(f);p.resetArpParameters();ok&=readMidi(f);auto read=p.arpConfig();ok&=read.length==4&&read.steps[0].pitch==7&&read.steps[0].voices==3&&read.steps[0].extra[1]==14&&read.steps[0].independent&&std::abs(read.steps[0].extraVelocity[0]-.4f)<.02f&&std::abs(read.steps[0].extraGate[0]-.3f)<.02f&&!read.steps[1].on&&read.steps[3].pitch==-5&&std::abs(read.steps[0].gate-.5f)<.02f&&std::abs(read.steps[0].velocity-.7f)<.02f;search.setText("Groove",false);refreshPatterns();ok&=patterns.getNumItems()==10;search.clear();refreshPatterns();ok&=patterns.getNumItems()==100;p.setStateInformation(before.getData(),int(before.getSize()));juce::Logger::writeToLog(ok?"ARP project state and MIDI file roundtrip passed":"ARP state/MIDI roundtrip FAILED");}for(int i=0;i<getNumChildComponents();++i){auto* a=getChildComponent(i);ok&=getLocalBounds().contains(a->getBounds());for(int j=i+1;j<getNumChildComponents();++j)ok&=!a->getBounds().intersects(getChildComponent(j)->getBounds());}return ok;}
};


class StudioMultiPage final:public juce::Component{
 Processor& p;
 struct Strip{juce::ComboBox preset,channel,out;juce::ToggleButton on{"ON"},mute{"M"},solo{"S"};juce::Slider gain,pan;};
 bool arpEditing=false;juce::TextButton arpView{"ARP 32 PAS"},arpBankView{"PAS / ACCORD"};juce::ComboBox arpGroove;juce::Slider arpGrooveAmount;int arpBank=0;bool updatingArpKnobs=false;juce::ToggleButton arpActive{"ARP ON"};juce::Slider arpLength;std::array<juce::TextButton,32> arpCells;std::array<juce::Slider,6> arpKnobs;int arpSelected=0;
 bool oscEditing=false,grainEditing=false;juce::TextButton oscView{"OSCILLATEURS"},grainView{"GRANULAIRE"};juce::ComboBox oscLayer,oscNumber,oscMode,oscSource;juce::TextButton multiSampleImport{"IMPORT AUDIO"};juce::Label multiSampleLabel;std::array<juce::Slider,30> oscControls;
 juce::ComboBox multiFactoryBrowser;juce::TextButton multiFactoryLoad{"CHARGER"};
 std::array<Strip,8> strips;juce::ToggleButton enabled{"MULTI"};juce::Label help;juce::TextButton edit{juce::String::fromUTF8("COUCHES")},save{"EXPORT MULTI"},load{"IMPORT MULTI"};juce::ComboBox part,arpPattern;juce::ToggleButton arpSync{"PPQ"};bool editing=false,fxEditing=false;juce::TextButton fxView{"FX PARTIE"};struct MultiFxRow{juce::ComboBox type,quality;juce::ToggleButton on{"ON"};std::array<juce::Slider,3> knobs;};std::array<MultiFxRow,8> fxRows;std::unique_ptr<juce::FileChooser> chooser;
 struct LayerRow{juce::ToggleButton on{"ON"};std::array<juce::Slider,8> sliders;};std::array<LayerRow,4> layers;
 int selected()const{return std::clamp(part.getSelectedId()-1,0,7);}
 void showEdit(bool on){editing=on;if(!on){fxEditing=false;oscEditing=false;grainEditing=false;arpEditing=false;}edit.setButtonText(on?"MIXER":"COUCHES");multiFactoryBrowser.setVisible(!on);multiFactoryLoad.setVisible(!on);for(auto& z:strips)for(auto* c:std::array<juce::Component*,8>{&z.preset,&z.channel,&z.out,&z.on,&z.mute,&z.solo,&z.gain,&z.pan})c->setVisible(!on);part.setVisible(on);fxView.setVisible(on);arpPattern.setVisible(on&&!fxEditing&&!oscEditing);arpSync.setVisible(on&&!fxEditing&&!oscEditing);arpView.setVisible(on&&!oscEditing);arpView.setButtonText(arpEditing?"COUCHES":"ARP 32 PAS");arpActive.setVisible(on&&arpEditing);arpLength.setVisible(on&&arpEditing);arpBankView.setVisible(on&&arpEditing);arpGroove.setVisible(on&&arpEditing);arpGrooveAmount.setVisible(on&&arpEditing);for(auto& x:arpCells)x.setVisible(on&&arpEditing);for(auto& x:arpKnobs)x.setVisible(on&&arpEditing);oscView.setVisible(on);grainView.setVisible(on&&oscEditing);oscLayer.setVisible(on&&oscEditing);oscNumber.setVisible(on&&oscEditing);oscMode.setVisible(on&&oscEditing&&!grainEditing);oscSource.setVisible(on&&oscEditing&&grainEditing);multiSampleImport.setVisible(on&&oscEditing);multiSampleLabel.setVisible(on&&oscEditing);for(int f=0;f<30;++f)oscControls[f].setVisible(on&&oscEditing&&(grainEditing?f>=14&&f<27:(f>0&&f<14)||f>=28));for(auto& l:layers){l.on.setVisible(on&&!fxEditing&&!oscEditing&&!arpEditing);for(auto& v:l.sliders)v.setVisible(on&&!fxEditing&&!oscEditing&&!arpEditing);}for(auto& f:fxRows){f.type.setVisible(on&&fxEditing);f.on.setVisible(on&&fxEditing);f.quality.setVisible(on&&fxEditing);for(auto& v:f.knobs)v.setVisible(on&&fxEditing);}fxView.setButtonText(fxEditing?"COUCHES":"FX PARTIE");oscView.setButtonText(oscEditing?"COUCHES":"OSCILLATEURS");grainView.setButtonText(grainEditing?juce::String::fromUTF8("SYNTHÈSE"):juce::String("GRANULAIRE"));update();}
 void chooseFile(bool writing){chooser=std::make_unique<juce::FileChooser>(writing?"Exporter MULTI":"Importer MULTI",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Cosmos.multi"),"*.multi");auto safe=juce::Component::SafePointer<StudioMultiPage>(this);chooser->launchAsync((writing?juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting:juce::FileBrowserComponent::openMode)|juce::FileBrowserComponent::canSelectFiles,[safe,writing](const juce::FileChooser& fc){if(!safe||fc.getResult()==juce::File())return;bool ok=writing?safe->p.writeMultiFile(fc.getResult().withFileExtension("multi")):safe->p.readMultiFile(fc.getResult());safe->update();safe->help.setText(ok?"MULTI OK":juce::String::fromUTF8("Échec : fichier MULTI incompatible"),juce::dontSendNotification);});}

public:
 explicit StudioMultiPage(Processor& x):p(x){
  addAndMakeVisible(enabled);enabled.onClick=[this]{p.multiOn.store(enabled.getToggleState());};addAndMakeVisible(help);help.setText(juce::String::fromUTF8("Partie 1 : éditeurs principaux • Parties 2–8 : couches, ARP et rack FX série"),juce::dontSendNotification);
  addAndMakeVisible(multiFactoryBrowser);addAndMakeVisible(multiFactoryLoad);multiFactoryBrowser.setTextWhenNothingSelected("100 configurations MULTI");for(int i=0;i<100;++i)multiFactoryBrowser.addItem(Processor::multiFactoryName(i),i+1);multiFactoryLoad.setEnabled(false);multiFactoryBrowser.onChange=[this]{multiFactoryLoad.setEnabled(multiFactoryBrowser.getSelectedId()>0);};multiFactoryLoad.onClick=[this]{if(multiFactoryBrowser.getSelectedId()>0){bool ok=p.loadMultiFactory(multiFactoryBrowser.getSelectedId()-1);update();help.setText(ok?juce::String::fromUTF8("Configuration MULTI chargée"):juce::String::fromUTF8("Échec du chargement"),juce::dontSendNotification);}};
  for(int j=0;j<8;++j){auto& z=strips[j];for(auto* c:std::array<juce::Component*,8>{&z.preset,&z.channel,&z.out,&z.on,&z.mute,&z.solo,&z.gain,&z.pan})addAndMakeVisible(*c);
   z.preset.setTextWhenNothingSelected("Choisir un son");for(int k=0;k<370;++k)z.preset.addItem(p.getProgramName(k),k+1);z.preset.onChange=[this,j]{int k=strips[j].preset.getSelectedId()-1;if(k<0)return;if(j==0)p.setCurrentProgram(k);else p.loadMultiPreset(j,k);update();};
   z.channel.addItem("Omni",1);for(int k=1;k<=16;++k)z.channel.addItem(juce::String(k),k+1);z.channel.onChange=[this,j]{p.multi[j].channel.store(std::max(0,strips[j].channel.getSelectedId()-1));};
   z.out.addItem("Main",1);for(int k=2;k<=8;++k)z.out.addItem("Out "+juce::String(k),k);z.out.setEnabled(j>0);z.out.onChange=[this,j]{p.multi[j].output.store(std::max(0,strips[j].out.getSelectedId()-1));};
   z.on.onClick=[this,j]{if(j>0&&strips[j].on.getToggleState()&&!p.multi[j].loaded.load())p.loadMultiPreset(j,0);p.multi[j].enabled.store(strips[j].on.getToggleState());};z.mute.onClick=[this,j]{p.multi[j].mute.store(strips[j].mute.getToggleState());};z.solo.onClick=[this,j]{p.multi[j].solo.store(strips[j].solo.getToggleState());};
   z.gain.setSliderStyle(juce::Slider::LinearVertical);z.gain.setTextBoxStyle(juce::Slider::TextBoxBelow,false,52,20);z.gain.setRange(0,1.5,.01);z.gain.setDoubleClickReturnValue(true,1.f);z.gain.setTooltip(juce::String::fromUTF8("Double-clic : 0 dB (gain unitaire). 0 = silence."));z.gain.onValueChange=[this,j]{p.multi[j].gain.store(float(strips[j].gain.getValue()));};
   z.pan.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);z.pan.setTextBoxStyle(juce::Slider::TextBoxBelow,false,48,18);z.pan.setRange(-1,1,.01);z.pan.onValueChange=[this,j]{p.multi[j].pan.store(float(strips[j].pan.getValue()));};
  }
  for(auto* c:std::array<juce::Component*,6>{&edit,&save,&load,&part,&arpPattern,&arpSync})addAndMakeVisible(*c);
  edit.onClick=[this]{showEdit(!editing);};save.onClick=[this]{chooseFile(true);};load.onClick=[this]{chooseFile(false);};
  for(int j=0;j<8;++j)part.addItem("Partie "+juce::String(j+1),j+1);part.setSelectedId(1,juce::dontSendNotification);part.onChange=[this]{update();};
  arpPattern.addItem("ARP OFF",1);const char* names[]={"Pulse","Octave","Groove","Staccato","Minimal","Shuffle","Triplets","Evolution","Melodic","Human"};for(int j=0;j<100;++j)arpPattern.addItem(juce::String(names[j/10])+" "+juce::String(j%10+1),j+2);
  arpPattern.onChange=[this]{int j=selected(),v=arpPattern.getSelectedId()-2;if(j&&p.multi[j].loaded.load())p.selectMultiArpPattern(j,v);update();};arpSync.onClick=[this]{int j=selected();if(j&&p.multi[j].loaded.load())p.multi[j].arpSync.store(arpSync.getToggleState());};
  for(int k=0;k<4;++k){auto& l=layers[k];addAndMakeVisible(l.on);l.on.onClick=[this,k]{p.writeMultiLayer(selected(),k,0,layers[k].on.getToggleState()?1.f:0.f);};for(int f=0;f<8;++f){auto& v=l.sliders[f];addAndMakeVisible(v);v.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);v.setTextBoxStyle(juce::Slider::TextBoxBelow,false,64,18);v.setRange(Processor::multiLayerMin[f+1],Processor::multiLayerMax[f+1],f==2||f==3?1:.001);if(f==3)v.setSkewFactorFromMidPoint(1000);v.setNumDecimalPlacesToDisplay(f==2||f==3?0:3);v.onValueChange=[this,k,f]{p.writeMultiLayer(selected(),k,f+1,float(layers[k].sliders[f].getValue()));};}}
  addAndMakeVisible(fxView);fxView.onClick=[this]{arpEditing=false;oscEditing=false;grainEditing=false;fxEditing=!fxEditing;showEdit(true);};
  for(int k=0;k<8;++k){auto& row=fxRows[k];addAndMakeVisible(row.type);row.type.addItemList(fxNames,1);addAndMakeVisible(row.on);addAndMakeVisible(row.quality);
   row.type.onChange=[this,k]{int j=selected();if(!j)return;auto q=p.readMultiFx(j,k);q.type=std::max(0,fxRows[k].type.getSelectedId()-1);q.enabled=q.type>0;p.writeMultiFx(j,k,q);update();};
   row.on.onClick=[this,k]{int j=selected();if(!j)return;auto q=p.readMultiFx(j,k);q.enabled=fxRows[k].on.getToggleState();p.writeMultiFx(j,k,q);update();};
   row.quality.onChange=[this,k]{int j=selected();if(!j)return;auto q=p.readMultiFx(j,k);int v=std::max(0,fxRows[k].quality.getSelectedId()-1);if(cosmos::creativeSpectral(q.type))q.fftQuality=v;else q.quality=v;p.writeMultiFx(j,k,q);};
   for(int f=0;f<3;++f){auto& v=row.knobs[f];addAndMakeVisible(v);v.setSliderStyle(juce::Slider::LinearHorizontal);v.setTextBoxStyle(juce::Slider::TextBoxRight,false,42,18);v.setRange(0,1,.01);v.setNumDecimalPlacesToDisplay(2);v.onValueChange=[this,k,f]{int j=selected();if(!j)return;auto q=p.readMultiFx(j,k);float v=float(fxRows[k].knobs[f].getValue());if(f==0)q.mix=v;else if(f==1)q.a=v;else q.b=v;p.writeMultiFx(j,k,q);};}
  }
  for(auto* v:std::array<juce::Component*,6>{&oscView,&grainView,&oscLayer,&oscNumber,&oscMode,&oscSource})addAndMakeVisible(*v);
  oscView.onClick=[this]{arpEditing=false;oscEditing=!oscEditing;fxEditing=false;grainEditing=false;showEdit(true);};
  grainView.onClick=[this]{grainEditing=!grainEditing;showEdit(true);};
  for(int k=0;k<4;++k)oscLayer.addItem("Couche "+juce::String::charToString(juce::juce_wchar(65+k)),k+1);
  for(int o=0;o<5;++o)oscNumber.addItem("OSC "+juce::String(o+1),o+1);
  oscLayer.setSelectedId(1,juce::dontSendNotification);oscNumber.setSelectedId(1,juce::dontSendNotification);oscLayer.onChange=[this]{update();};oscNumber.onChange=[this]{update();};
  addAndMakeVisible(multiSampleImport);addAndMakeVisible(multiSampleLabel);multiSampleLabel.setJustificationType(juce::Justification::centredLeft);
  multiSampleImport.onClick=[this]{
    const int j=selected(),k=oscLayer.getSelectedId()-1,o=oscNumber.getSelectedId()-1;const bool grain=grainEditing;
    if(k<0||k>=4||o<0||o>=5)return;
    juce::PopupMenu menu;menu.addItem(1,juce::String::fromUTF8("Importer SFZ / OMNISOURCE / WAV / AIFF…"));menu.addItem(2,juce::String::fromUTF8("Retirer OMNISOURCE"),p.recalledMultiOmnisource(j,k,o).isNotEmpty());if(p.recalledMultiOmnisource(j,k,o).isNotEmpty())addAcousticPerformanceMenu(menu,p,j,k,o);
    auto safe=juce::Component::SafePointer<StudioMultiPage>(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&multiSampleImport),[safe,j,k,o,grain](int choice){
      if(!safe||!choice)return;if(applyAcousticPerformanceMenu(choice,safe->p,j,k,o)){safe->update();return;}if(choice==2){safe->p.rememberMultiOmnisource(j,k,o,{});safe->update();return;}
      safe->chooser=std::make_unique<juce::FileChooser>(juce::String::fromUTF8("Importer une source audio"),juce::File{},"*.wav;*.aif;*.aiff;*.omnisource;*.sfz");
      safe->chooser->launchAsync(juce::FileBrowserComponent::openMode|juce::FileBrowserComponent::canSelectFiles,[safe,j,k,o,grain](const juce::FileChooser& f){
        if(!safe||f.getResult()==juce::File{})return;const auto file=f.getResult();auto bankFile=file;const bool sfz=file.hasFileExtension("sfz");const bool bank=sfz||file.hasFileExtension("omnisource");
        auto error=sfz?Processor::convertSfz(file,bankFile):juce::String{};
        if(error.isEmpty())error=bank?safe->p.loadMultiOmnisource(j,k,o,bankFile):safe->p.loadMultiSample(j,k,file);
        if(error.isNotEmpty()){juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,"Omniscience",error);return;}
        if(!bank)safe->p.rememberMultiOmnisource(j,k,o,{});
        safe->p.writeMultiOsc(j,k,o,0,bank?4.f:grain?5.f:4.f);safe->p.writeMultiOsc(j,k,o,27,0);safe->p.writeMultiOsc(j,k,o,2,1);
        if(bank){safe->p.writeMultiLayer(j,k,0,1);safe->grainEditing=false;safe->showEdit(true);}else safe->update();
      });
    });
  };
  oscMode.onChange=[this]{if(oscMode.getSelectedId()>0)p.writeMultiOsc(selected(),oscLayer.getSelectedId()-1,oscNumber.getSelectedId()-1,0,float(oscMode.getSelectedId()-1));update();};
  oscSource.onChange=[this]{if(oscSource.getSelectedId()>0)p.writeMultiOsc(selected(),oscLayer.getSelectedId()-1,oscNumber.getSelectedId()-1,27,float(oscSource.getSelectedId()-1));update();};
  for(int f=0;f<30;++f){auto& v=oscControls[f];addAndMakeVisible(v);v.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);v.setTextBoxStyle(juce::Slider::TextBoxBelow,false,95,20);v.setRange(Processor::multiOscMin[f],Processor::multiOscMax[f],Processor::multiOscDiscrete(f)?1:.001);v.setNumDecimalPlacesToDisplay(Processor::multiOscDiscrete(f)?0:3);
    v.textFromValueFunction=[f](double x){int i=int(std::round(x));if(f==1){const char* n[]={"Sinus","Scie","Carrée","Triangle"};return juce::String::fromUTF8(n[std::clamp(i,0,3)]);}if(f==13){const char* n[]={"Historique","HD 256","WAV perso."};return juce::String(n[std::clamp(i,0,2)]);}if(f==26){const char* n[]={"Hann","Triangle","Trapèze"};return juce::String::fromUTF8(n[std::clamp(i,0,2)]);}if(f==11||f==12||f==23||f==24||f==25)return juce::String(i?"ON":"OFF");return juce::String(x,Processor::multiOscDiscrete(f)?0:3);};
    v.onValueChange=[this,f]{p.writeMultiOsc(selected(),oscLayer.getSelectedId()-1,oscNumber.getSelectedId()-1,f,float(oscControls[f].getValue()));};}
  addAndMakeVisible(arpView);addAndMakeVisible(arpActive);addAndMakeVisible(arpLength);
  arpView.onClick=[this]{arpEditing=!arpEditing;fxEditing=false;oscEditing=false;grainEditing=false;showEdit(true);};
  arpActive.onClick=[this]{int j=selected();if(j==0)p.setArpValue("arpEnabled",arpActive.getToggleState()?1.f:0.f);else if(p.multi[j].loaded.load()){if(!arpActive.getToggleState())p.multi[j].arpPattern.store(-1);else if(p.multi[j].arpPattern.load()<0)p.selectMultiArpPattern(j,0);}update();};
  arpLength.setSliderStyle(juce::Slider::LinearHorizontal);arpLength.setRange(1,32,1);arpLength.setTextBoxStyle(juce::Slider::TextBoxRight,false,40,20);arpLength.onValueChange=[this]{p.writeMultiArpLength(selected(),int(arpLength.getValue()));};
  addAndMakeVisible(arpBankView);addAndMakeVisible(arpGroove);addAndMakeVisible(arpGrooveAmount);arpBankView.onClick=[this]{arpBank=(arpBank+1)%3;update();};arpGroove.addItemList({"Straight","Pocket","Funk","Push Pull"},1);arpGroove.onChange=[this]{if(arpGroove.getSelectedId()>0)p.writeMultiGroove(selected(),false,float(arpGroove.getSelectedId()-1));};arpGrooveAmount.setSliderStyle(juce::Slider::LinearHorizontal);arpGrooveAmount.setTextBoxStyle(juce::Slider::TextBoxRight,false,40,20);arpGrooveAmount.setRange(0,1,.01);arpGrooveAmount.onValueChange=[this]{p.writeMultiGroove(selected(),true,float(arpGrooveAmount.getValue()));};
  for(int n=0;n<32;++n){auto& b=arpCells[n];addAndMakeVisible(b);b.setButtonText(juce::String(n+1));b.onClick=[this,n]{arpSelected=n;update();};}
  for(int f=0;f<6;++f){auto& v=arpKnobs[f];addAndMakeVisible(v);v.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);v.setTextBoxStyle(juce::Slider::TextBoxBelow,false,80,20);v.setRange(Processor::multiArpMin[f],Processor::multiArpMax[f],Processor::multiArpDiscrete(f)?1:.01);v.setNumDecimalPlacesToDisplay(Processor::multiArpDiscrete(f)?0:2);v.onValueChange=[this,f]{int field=arpBank*6+f;if(!updatingArpKnobs&&field<Processor::multiArpFields)p.writeMultiArpStep(selected(),arpSelected,field,float(arpKnobs[f].getValue()));};}
  showEdit(false);
 }
 void update(){enabled.setToggleState(p.multiOn.load(),juce::dontSendNotification);for(int j=0;j<8;++j){auto& z=strips[j];auto& x=p.multi[j];z.preset.setSelectedId(j?(x.loaded.load()?x.preset.load()+1:0):p.getCurrentProgram()+1,juce::dontSendNotification);z.channel.setSelectedId(x.channel.load()+1,juce::dontSendNotification);z.out.setSelectedId(x.output.load()+1,juce::dontSendNotification);z.on.setToggleState(x.enabled.load(),juce::dontSendNotification);z.mute.setToggleState(x.mute.load(),juce::dontSendNotification);z.solo.setToggleState(x.solo.load(),juce::dontSendNotification);if(!z.gain.isMouseButtonDown())z.gain.setValue(x.gain.load(),juce::dontSendNotification);if(!z.pan.isMouseButtonDown())z.pan.setValue(x.pan.load(),juce::dontSendNotification);}if(editing&&arpEditing){int j=selected();bool ready=j==0||p.multi[j].loaded.load();bool active=j==0?p.state.getRawParameterValue("arpEnabled")->load()>.5f:p.multi[j].arpPattern.load()>=0;arpActive.setEnabled(ready);arpActive.setToggleState(ready&&active,juce::dontSendNotification);arpPattern.setEnabled(j>0&&ready);arpPattern.setSelectedId(j?p.multi[j].arpPattern.load()+2:1,juce::dontSendNotification);arpSync.setEnabled(j>0&&ready);arpSync.setToggleState(j&&p.multi[j].arpSync.load(),juce::dontSendNotification);int length=ready?p.readMultiArpLength(j):32;arpLength.setEnabled(ready&&(j==0||active));if(!arpLength.isMouseButtonDown())arpLength.setValue(length,juce::dontSendNotification);for(int n=0;n<32;++n){auto& b=arpCells[n];b.setEnabled(ready&&(j==0||active));b.setToggleState(n==arpSelected,juce::dontSendNotification);b.setColour(juce::TextButton::buttonColourId,juce::Colour(n<length&&ready&&p.readMultiArpStep(j,n,0)>.5f?0xff28536a:0xff202b3a));}arpBankView.setButtonText(arpBank==0?"PAS 1/3":arpBank==1?"ACCORD 2/3":"EXPRESSION 3/3");arpGroove.setEnabled(ready&&(j==0||active));arpGrooveAmount.setEnabled(ready&&(j==0||active));if(ready){arpGroove.setSelectedId(int(p.readMultiGroove(j,false))+1,juce::dontSendNotification);if(!arpGrooveAmount.isMouseButtonDown())arpGrooveAmount.setValue(p.readMultiGroove(j,true),juce::dontSendNotification);}for(int f=0;f<6;++f){auto& v=arpKnobs[f];int field=arpBank*6+f;bool valid=field<Processor::multiArpFields;v.setVisible(valid);v.setEnabled(valid&&ready&&(j==0||active));if(valid){double step=Processor::multiArpDiscrete(field)?1:.01;if(v.getMinimum()!=Processor::multiArpMin[field]||v.getMaximum()!=Processor::multiArpMax[field]||v.getInterval()!=step){juce::ScopedValueSetter<bool> guard(updatingArpKnobs,true);v.setRange(Processor::multiArpMin[field],Processor::multiArpMax[field],step);v.setNumDecimalPlacesToDisplay(Processor::multiArpDiscrete(field)?0:2);}if(ready&&!v.isMouseButtonDown())v.setValue(p.readMultiArpStep(j,arpSelected,field),juce::dontSendNotification);}}}else if(editing&&oscEditing){int j=selected(),k=oscLayer.getSelectedId()-1,o=oscNumber.getSelectedId()-1;bool ready=j==0||p.multi[j].loaded.load();multiSampleImport.setEnabled(ready);auto bankName=ready&&int(p.readMultiOsc(j,k,o,0))==4?p.multiOmnisourceName(j,k,o):juce::String{};multiSampleLabel.setText(ready?(bankName.isNotEmpty()?bankName+" | Pic voix "+juce::String(juce::Decibels::gainToDecibels(p.readMultiAcousticPeak(j,k,o),-60.f),1)+" dBFS":p.multiSampleName(j,k)):juce::String::fromUTF8("Partie non chargée"),juce::dontSendNotification);int modes=6;if(oscMode.getNumItems()!=modes){oscMode.clear(juce::dontSendNotification);const char* n[]={"Analogique","Wavetable HD","FM / PM","AM","Sample","Granulaire"};for(int m=0;m<6;++m)oscMode.addItem(n[m],m+1);}int sources=5;if(oscSource.getNumItems()!=sources){oscSource.clear(juce::dontSendNotification);const char* n[]={"Personnel","Cosmic Analog","Metal Resonance","Nebula Noise","Crystal Bell"};for(int m=0;m<5;++m)oscSource.addItem(n[m],m+1);}oscMode.setEnabled(ready);oscSource.setEnabled(ready);if(ready){oscMode.setSelectedId(int(p.readMultiOsc(j,k,o,0))+1,juce::dontSendNotification);oscSource.setSelectedId(int(p.readMultiOsc(j,k,o,27))+1,juce::dontSendNotification);}for(int f=0;f<30;++f){auto& v=oscControls[f];v.setEnabled(ready&&(f<28||bankName.isNotEmpty()));if(f==13&&v.getMaximum()!=(j==0?2:1))v.setRange(0,j==0?2:1,1);if(ready&&!v.isMouseButtonDown())v.setValue(p.readMultiOsc(j,k,o,f),juce::dontSendNotification);}}else if(editing&&fxEditing){int j=selected();bool ready=j>0&&p.multi[j].loaded.load();for(int k=0;k<8;++k){auto& row=fxRows[k];auto q=ready?p.readMultiFx(j,k):cosmos::FxParams{};row.type.setEnabled(ready);row.type.setSelectedId(q.type+1,juce::dontSendNotification);row.on.setEnabled(ready&&q.type>0);row.on.setToggleState(q.enabled,juce::dontSendNotification);bool spectral=cosmos::creativeSpectral(q.type),analog=q.type>=19&&q.type<=28;int count=spectral?4:analog?5:0;if(row.quality.getNumItems()!=count){row.quality.clear(juce::dontSendNotification);if(spectral)row.quality.addItemList({"512","1024","2048","4096"},1);else if(analog)row.quality.addItemList({"1x","2x","4x","8x","16x"},1);}row.quality.setEnabled(ready&&count>0);row.quality.setSelectedId(count?(spectral?q.fftQuality:q.quality)+1:0,juce::dontSendNotification);auto face=studioFxFace(q.type);float vals[]={q.mix,q.a,q.b};for(int f=0;f<3;++f){auto& v=row.knobs[f];v.setEnabled(ready&&q.type>0&&(f==0||(f==1?face.a[0]:face.b[0])));if(!v.isMouseButtonDown())v.setValue(vals[f],juce::dontSendNotification);}}}else if(editing){int j=selected();bool ready=j==0||p.multi[j].loaded.load();arpPattern.setEnabled(j>0&&ready);arpSync.setEnabled(j>0&&ready);arpPattern.setSelectedId(j?p.multi[j].arpPattern.load()+2:1,juce::dontSendNotification);arpSync.setToggleState(j&&p.multi[j].arpSync.load(),juce::dontSendNotification);for(int k=0;k<4;++k){auto& l=layers[k];l.on.setEnabled(ready);l.on.setToggleState(ready&&p.readMultiLayer(j,k,0)>.5f,juce::dontSendNotification);for(int f=0;f<8;++f){auto& v=l.sliders[f];v.setEnabled(ready);if(ready&&!v.isMouseButtonDown())v.setValue(p.readMultiLayer(j,k,f+1),juce::dontSendNotification);}}}repaint();}
 void resized()override{enabled.setBounds(12,12,100,30);multiFactoryBrowser.setBounds(120,12,280,30);multiFactoryLoad.setBounds(408,12,140,30);edit.setBounds(560,12,108,30);save.setBounds(674,12,108,30);load.setBounds(788,12,108,30);help.setBounds(12,470,884,36);part.setBounds(12,50,145,29);arpPattern.setBounds(167,50,200,29);arpSync.setBounds(375,50,80,29);fxView.setBounds(465,50,108,29);oscView.setBounds(580,50,150,29);grainView.setBounds(738,50,154,29);arpView.setBounds(738,50,154,29);arpActive.setBounds(18,96,110,28);arpLength.setBounds(218,96,210,28);arpBankView.setBounds(440,96,132,28);arpGroove.setBounds(580,96,145,28);arpGrooveAmount.setBounds(735,96,156,28);for(int n=0;n<32;++n)arpCells[n].setBounds(18+(n%16)*55,145+(n/16)*43,50,36);for(int f=0;f<6;++f)arpKnobs[f].setBounds(18+146*f,300,136,112);oscLayer.setBounds(167,50,96,29);oscNumber.setBounds(270,50,80,29);oscMode.setBounds(357,50,101,29);oscSource.setBounds(357,50,101,29);multiSampleImport.setBounds(18,440,144,26);multiSampleLabel.setBounds(170,440,720,26);for(int f=1;f<30;++f){if(f==27)continue;int i=f>=28?f-15:f<14?f-1:f-14;oscControls[f].setBounds(18+(i%5)*176,108+(i/5)*115,158,90);}for(int k=0;k<8;++k){int y=104+k*43;auto& row=fxRows[k];row.type.setBounds(43,y,210,29);row.on.setBounds(261,y,60,29);for(int f=0;f<3;++f)row.knobs[f].setBounds(325+153*f,y,145,29);row.quality.setBounds(790,y,102,29);}for(int k=0;k<4;++k){int y=95+k*90;layers[k].on.setBounds(14,y+28,65,25);for(int f=0;f<8;++f)layers[k].sliders[f].setBounds(86+100*f,y+21,90,65);}for(int j=0;j<8;++j){int x=12+j*110;auto& z=strips[j];z.preset.setBounds(x+3,81,100,27);z.channel.setBounds(x+3,130,100,27);z.out.setBounds(x+3,180,100,27);z.on.setBounds(x+3,219,49,26);z.mute.setBounds(x+53,219,24,26);z.solo.setBounds(x+78,219,25,26);z.pan.setBounds(x+22,265,62,68);z.gain.setBounds(x+24,343,50,113);}}
 void paint(juce::Graphics& g)override{g.fillAll(juce::Colour(0xff141b26));g.setColour(juce::Colour(0xff64cbe9));g.setFont(22.f);if(editing)g.drawText("MULTITIMBRAL STUDIO",120,9,430,32,juce::Justification::centred);
  if(editing&&arpEditing){g.setFont(14.f);g.drawText("LONGUEUR",135,96,80,28,juce::Justification::centred);g.drawText("PAS "+juce::String(arpSelected+1),18,240,870,30,juce::Justification::centredLeft);const char* n[]={"Actif","Vélocité","Durée","Transposition","Probabilité","Ratchet","Voix","Intervalle 2","Intervalle 3","Intervalle 4","Indépendant","Vélocité 2","Vélocité 3","Vélocité 4","Durée 2","Durée 3","Durée 4"};g.drawText("GROOVE",580,80,145,15,juce::Justification::centred);g.drawText("INTENSITÉ",735,80,156,15,juce::Justification::centred);for(int f=0;f<6&&arpBank*6+f<Processor::multiArpFields;++f)g.drawText(juce::String::fromUTF8(n[arpBank*6+f]),18+146*f,276,136,22,juce::Justification::centred);return;}
  if(editing&&oscEditing){g.setFont(13.f);const char* names[]={"Mode","Onde","Niveau","Accordage","Unisson","Dispersion","Dérive","Morphing","Ratio","Profondeur","Saturation","Sync","Ring","Table","Taille (ms)","Densité","Position","Dispersion","Stretch","Jitter","Blur","Début boucle","Fin boucle","Freeze","Reverse","Sync tempo","Fenêtre","Source"};for(int f=grainEditing?14:1;f<(grainEditing?27:14);++f){int i=grainEditing?f-14:f-1;g.drawText(juce::String::fromUTF8(names[f]),18+(i%5)*176,87+(i/5)*115,158,20,juce::Justification::centred);}if(!grainEditing){g.drawText("Gain acoustique (dB)",18+3*176,87+2*115,158,20,juce::Justification::centred);g.drawText(juce::String::fromUTF8("Dynamique acoustique"),18+4*176,87+2*115,158,20,juce::Justification::centred);}return;}
  if(editing&&fxEditing){g.setFont(12.f);g.drawText("MIX",325,84,145,16,juce::Justification::centred);g.drawText("PARAM. A",478,84,145,16,juce::Justification::centred);g.drawText("PARAM. B",631,84,145,16,juce::Justification::centred);g.drawText(juce::String::fromUTF8("QUALITÉ"),790,84,102,16,juce::Justification::centred);for(int k=0;k<8;++k){int y=104+k*43;g.setColour(juce::Colour(0xff263547));g.fillRoundedRectangle(12.f,float(y-4),884,37,4);g.setColour(juce::Colour(0xff64cbe9));g.drawText(juce::String(k+1),14,y,24,29,juce::Justification::centred);}return;}
  if(editing){g.setFont(12.f);const juce::String names[]={"NIVEAU","PAN","ACCORD","CUTOFF","ATTAQUE",juce::String::fromUTF8("DÉCLIN"),"SUSTAIN",juce::String::fromUTF8("RELÂCH.")};for(int k=0;k<4;++k){int y=95+k*90;g.setColour(juce::Colour(0xff263547));g.fillRoundedRectangle(12.f,float(y),884,87,4);g.setColour(juce::Colour(0xff64cbe9));g.drawText("COUCHE "+juce::String::charToString(juce::juce_wchar(65+k)),14,y+3,70,18,juce::Justification::centredLeft);for(int f=0;f<8;++f)g.drawText(names[f],86+100*f,y+3,90,16,juce::Justification::centred);}return;}
  for(int j=0;j<8;++j){int x=12+j*110;g.setColour(juce::Colour(j%2?0xff202c3b:0xff263547));g.fillRoundedRectangle(float(x),50,106,412,5);g.setColour(juce::Colour(0xff64cbe9));g.setFont(16.f);g.drawText("PART "+juce::String(j+1),x,53,106,24,juce::Justification::centred);g.setFont(11.f);g.setColour(juce::Colour(0xffb9c8da));for(auto label:std::array<std::pair<const char*,int>,4>{{{"MIDI",110},{"SORTIE",160},{"PAN",246},{"NIVEAU",330}}})g.drawText(label.first,x,label.second,106,18,juce::Justification::centred);
   float peak=p.multi[j].peak.load();float level=std::clamp((20.f*std::log10(std::max(1e-6f,peak))+60.f)/60.f,0.f,1.f);g.setColour(juce::Colour(0xff0c1119));g.fillRect(x+80,346,10,87);g.setColour(juce::Colour(0xff5cccb4));g.fillRect(float(x+80),433-87*level,10.f,87*level);}
 }
 bool qualify(){bool ok=true;for(int mode=0;mode<6;++mode){fxEditing=mode==2;oscEditing=mode==3||mode==4;grainEditing=mode==4;arpEditing=mode==5;showEdit(mode!=0);for(int i=0;i<getNumChildComponents();++i){auto* a=getChildComponent(i);if(!a->isVisible())continue;ok&=getLocalBounds().contains(a->getBounds());for(int j=i+1;j<getNumChildComponents();++j){auto* b=getChildComponent(j);if(b->isVisible()&&a->getBounds().intersects(b->getBounds())){ok=false;juce::Logger::writeToLog("MULTI overlap "+a->getBounds().toString()+" / "+b->getBounds().toString());}}}}showEdit(false);return ok;}
 void showLayerCapture(){arpEditing=false;oscEditing=false;grainEditing=false;fxEditing=false;showEdit(true);}void showFxCapture(){arpEditing=false;oscEditing=false;grainEditing=false;fxEditing=true;showEdit(true);}void showOscCapture(bool grain){arpEditing=false;fxEditing=false;oscEditing=true;grainEditing=grain;showEdit(true);}void showArpCapture(){arpEditing=true;oscEditing=false;grainEditing=false;fxEditing=false;showEdit(true);}void showMixerCapture(){showEdit(false);}
};

class StudioShell final : public juce::Component, private juce::ListBoxModel {
 using SA=State::SliderAttachment;using CA=State::ComboBoxAttachment;using BA=State::ButtonAttachment;
 static juce::Colour bg(){return juce::Colour(0xff15171e);}
 static juce::Colour card(){return juce::Colour(0xff30343f);}
 static juce::Colour accent(){return juce::Colour(0xff55cce8);}
 static juce::String letter(int k){return juce::String::charToString(juce::juce_wchar('A'+k));}
 Processor& p;StudioLook studioLook;
 juce::Component mainPage,layerPage,rackPage;StudioArpPage arpPage;StudioMultiPage multiPage;
 juce::Label patchName;juce::TextEditor query;juce::ComboBox library,category;juce::ListBox list;
 juce::TextButton previous{"<"},next{">"},expert{juce::String::fromUTF8("ÉDITION AVANCÉE")},favorite{"FAVORI"},previewButton{juce::String::fromUTF8("PRÉÉCOUTE")};juce::ToggleButton onlyFavorites{"Favoris"};juce::ComboBox sort;juce::Label metadata;CosmosSourceArt presetArt,sourceArt;juce::String displayedBankArt;bool audition=false;
 std::array<juce::TextButton,9> nav;
 juce::Slider master;juce::TextButton outputControl{"SORTIE / 0 dB"};
 std::unique_ptr<SA> masterAtt;std::array<juce::Slider,4> footerGain;std::array<std::unique_ptr<SA>,4> footerAtt;std::array<juce::TextButton,4> footerLayer;
 std::vector<int> visible;bool selecting=false;int shownProgram=-1,page=0,layer=0,osc=0,lfo=0,rack=4,bank=0;
 struct Strip {
  juce::ToggleButton active{"Actif"};juce::TextButton edit;
  std::array<juce::Slider,5> value;
  std::array<std::unique_ptr<SA>,5> att;
  std::unique_ptr<BA> enable;
 };
 std::array<Strip,4> strips;
 juce::ToggleButton layerOn{"Actif"},hardSync{"Sync"},ringMod{"Ring"};
 juce::ComboBox oscModeBox,oscWaveBox,filterBox,lfoShapeBox,lfoDestBox,lfoLayerBox;
 std::array<juce::TextButton,5> oscButtons;
 std::array<juce::TextButton,8> lfoButtons;
 juce::TextButton sampleImport{"SOURCE AUDIO"},oscDetail{"OSC +"},grainDetail{"GRAINS +"},filterDetail{"FILTRES +"},modDetail{"MATRICE +"},envDetail{"ENV +"},nexusDetail{"NEXUS"};
 WavePreview sourcePreview;juce::Label sourceName;juce::ComboBox norlMenu;int norlLayer=-1,norlOsc=-1;StudioLfoGraph lfoGraph;StudioAdsrGraph adsrGraph;FilterResponse miniFilter;std::array<juce::TextButton,5> moduleButtons;int module=0;juce::ComboBox grainSource,grainWindow;std::unique_ptr<CA> grainSourceAtt,grainWindowAtt;juce::ToggleButton grainFreeze{"Freeze"},grainReverse{"Reverse"},grainSync{"Tempo"};std::array<std::unique_ptr<BA>,3> grainFlagsAtt;int filterIndex=0;juce::TextButton filterSelect{"FILTRE A"};
 std::array<juce::Slider,7> layerKnob; // tune, volume, pan, cutoff, resonance, saturation, key tracking
 std::array<juce::Slider,4> adsr,oscKnob;
 std::array<juce::Slider,2> lfoKnob;
 std::array<std::unique_ptr<SA>,7> layerAtt;
 std::array<std::unique_ptr<SA>,4> adsrAtt,oscAtt;
 std::array<std::unique_ptr<SA>,2> lfoAtt;
 std::unique_ptr<BA> layerEnable,syncAtt,ringAtt;
 std::unique_ptr<CA> modeAtt,waveAtt,filterAtt,lfoShapeAtt,lfoDestAtt,lfoLayerAtt;
 struct RackRow {
  juce::ToggleButton active{"Actif"};
  FxSlotButton handle;juce::ComboBox type;
  std::array<juce::Slider,5> knobs;StudioFxMeter meter;juce::Image plate;juce::TextButton detail{"PLUS"};bool expanded=false;juce::ComboBox profile,macro;std::unique_ptr<CA> macroAtt;juce::ComboBox quality;juce::ToggleButton special,secondary;std::unique_ptr<CA> qualityAtt;std::unique_ptr<BA> specialAtt,secondaryAtt;int displayedType=-1;
  juce::TextButton edit{juce::String::fromUTF8("ÉDITER")},up{juce::String::fromUTF8("▲")},down{juce::String::fromUTF8("▼")};
  std::unique_ptr<BA> enabled;
  std::unique_ptr<CA> typeAtt;
  std::array<std::unique_ptr<SA>,5> att;
 };
 std::array<RackRow,4> rows;
 std::array<juce::TextButton,5> rackButtons;
 std::array<juce::TextButton,2> bankButtons;
 juce::ToggleButton parallel{juce::String::fromUTF8("Parallèle")};
 std::unique_ptr<BA> parallelAtt;
 static void add(juce::Component& parent,juce::Component& child){parent.addAndMakeVisible(child);}
 static void knob(juce::Component& parent,juce::Slider& s,bool vertical=false){
  s.setSliderStyle(vertical?juce::Slider::LinearVertical:juce::Slider::RotaryHorizontalVerticalDrag);
  s.setTextBoxStyle(juce::Slider::TextBoxBelow,false,62,18);
  add(parent,s);
 }
 static void button(juce::Component& parent,juce::TextButton& b,juce::String text,std::function<void()> action){
  b.setButtonText(text);b.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff303744));b.setColour(juce::TextButton::buttonOnColourId,juce::Colour(0xff187f9c));b.setColour(juce::TextButton::textColourOnId,juce::Colours::white);b.onClick=std::move(action);add(parent,b);
 }
 static void box(juce::Component& parent,juce::ComboBox& b,const juce::StringArray& names){b.addItemList(names,1);add(parent,b);}
 static void frame(juce::Graphics& g,juce::Rectangle<float> r,juce::String title,juce::Colour colour=card()){
  g.setGradientFill(juce::ColourGradient(colour.brighter(.08f),r.getX(),r.getY(),colour.darker(.22f),r.getX(),r.getBottom(),false));g.fillRoundedRectangle(r,4.f);
  g.setColour(juce::Colour(0xff535766));g.drawRoundedRectangle(r,4.f,1.f);
  if(title.isNotEmpty()){g.setColour(juce::Colour(0xffd9dce6));g.setFont(juce::Font(juce::FontOptions(14.f,juce::Font::bold)));g.drawText(title,r.removeFromTop(24).toNearestInt(),juce::Justification::centred); }
 }
 static void textAt(juce::Graphics& g,juce::String text,int x,int y,int w,int h,float size=12.f,juce::Colour colour=juce::Colour(0xffd4d8e1)){
  g.setColour(colour);g.setFont(juce::Font(juce::FontOptions(size)));g.drawFittedText(text,x,y,w,h,juce::Justification::centred,1);
 }
 void refreshList(){
  selecting=true;visible.clear();const int collection=library.getSelectedId(),cat=category.getSelectedId();auto q=query.getText();
  for(int i=0;i<370;++i){
   int group=i<100?2:i<200?3:i<270?4:5;
   int c=i<100?i/10:i<200?(i-100)/10:i<270?-1:(i-270)/10;
   if((collection<=1||collection==group)&&(cat<=1||c==cat-2)&&(!onlyFavorites.getToggleState()||p.browserFavorites[i].load())&&presetName(i).containsIgnoreCase(q))visible.push_back(i);
  }
  if(sort.getSelectedId()==2)std::stable_sort(visible.begin(),visible.end(),[](int a,int b){return presetName(a).compareNatural(presetName(b))<0;});else if(sort.getSelectedId()==3)std::stable_sort(visible.begin(),visible.end(),[](int a,int b){return presetName(a).compareNatural(presetName(b))>0;});
  list.updateContent();list.deselectAllRows();selecting=false;shownProgram=-1;syncPreset();
 }
 void restoreFactoryArtwork(){
  int program=p.getCurrentProgram();int c=program>=200&&program<270?10:(program%100)/10;if(program>=270)c=(program-270)/10;
  presetArt.set(c,program%10);
 }
 void syncPreset(){
  const int program=p.getCurrentProgram();if(program==shownProgram)return;shownProgram=program;
  patchName.setText(p.getProgramName(program),juce::dontSendNotification);favorite.setToggleState(p.browserFavorites[program].load(),juce::dontSendNotification);int c=program>=200&&program<270?10:(program%100)/10;if(program>=270)c=(program-270)/10;restoreFactoryArtwork();displayedBankArt.clear();metadata.setText(juce::String(visible.size())+juce::String::fromUTF8(" / 370  •  ")+(c==10?juce::String("Filtres"):juce::String(categories[c])),juce::dontSendNotification);selecting=true;
  auto it=std::find(visible.begin(),visible.end(),program);
  if(it!=visible.end())list.selectRow(int(it-visible.begin()),true,true);else list.deselectAllRows();selecting=false;
 }
 int getNumRows()override{return int(visible.size());}
 void paintListBoxItem(int row,juce::Graphics& g,int w,int h,bool selected)override{
  if(row<0||row>=int(visible.size()))return;g.fillAll(selected?juce::Colour(0xff344b80):row%2?juce::Colour(0xff1d2027):juce::Colour(0xff20232a));
  if(selected){g.setColour(accent());g.fillRect(0,0,3,h);}int index=visible[size_t(row)];g.setColour(juce::Colour(0xffe2e5ed));g.setFont(13.5f);g.drawFittedText(presetName(index),9,0,w-31,h,juce::Justification::centredLeft,1);if(p.browserFavorites[index].load()){g.setColour(juce::Colour(0xffe6bc70));g.fillEllipse(float(w-19),float(h/2-3),6.f,6.f);}
 }
 void selectedRowsChanged(int row)override{if(!selecting&&row>=0&&row<int(visible.size())){p.setCurrentProgram(visible[size_t(row)]);shownProgram=-1;syncPreset();if(audition)p.requestBrowserPreview(60);}}
 void step(int delta){if(visible.empty())return;int row=list.getSelectedRow();row=std::clamp(row<0?0:row+delta,0,int(visible.size())-1);list.selectRow(row); }
 void bindLayer(){
  layerEnable.reset();filterAtt.reset();for(auto& a:layerAtt)a.reset();for(auto& a:adsrAtt)a.reset();
  layerEnable=std::make_unique<BA>(p.state,id(layer,"enabled"),layerOn);
  filterAtt=std::make_unique<CA>(p.state,id(layer,filterIndex?"f2Model":"fModel"),filterBox);
  const char* lk[]={"tune","gain","pan",filterIndex?"f2Cutoff":"cutoff",filterIndex?"f2Res":"fRes",filterIndex?"f2Drive":"fDrive","fKey"};for(int j=0;j<7;++j)layerAtt[j]=std::make_unique<SA>(p.state,id(layer,lk[j]),layerKnob[j]);
  for(int j=0;j<4;++j){adsrAtt[j]=std::make_unique<SA>(p.state,id(layer,keys[j+4]),adsr[j]);format(adsr[j],3);}for(int j=0;j<7;++j)format(layerKnob[j],j==3?0:2);
  filterSelect.setButtonText(filterIndex?"FILTRE B":"FILTRE A");bindOsc();
 }
 static void format(juce::Slider& s,int decimals=2){s.setNumDecimalPlacesToDisplay(decimals);s.textFromValueFunction=[decimals](double v){return juce::String(std::abs(v)<.5*std::pow(10.,-decimals)?0.:v,decimals);};s.updateText();}
 void bindModule(){
  for(auto& a:oscAtt)a.reset();grainSourceAtt.reset();grainWindowAtt.reset();for(auto& a:grainFlagsAtt)a.reset();
  static constexpr const char* controls[5][4]={{"level","tune","morph","drive"},{"unison","detune","drift","level"},{"ratio","depth","tune","level"},{"ratio","depth","drive","level"},{"gSize","gDensity","gPosition","gSpread"}};
  for(int j=0;j<4;++j){oscAtt[j]=std::make_unique<SA>(p.state,oid(layer,osc,controls[module][j]),oscKnob[j]);format(oscKnob[j],module==1&&j==0?0:module==4&&j<2?1:2);}
  bool grains=module==4;grainSource.setVisible(grains);grainWindow.setVisible(grains);grainFreeze.setVisible(grains);grainReverse.setVisible(grains);grainSync.setVisible(grains);oscDetail.setVisible(!grains);grainDetail.setVisible(true);hardSync.setVisible(!grains);ringMod.setVisible(!grains);
  if(grains){grainSourceAtt=std::make_unique<CA>(p.state,oid(layer,osc,"gSource"),grainSource);grainWindowAtt=std::make_unique<CA>(p.state,oid(layer,osc,"gWindow"),grainWindow);std::array<juce::ToggleButton*,3> buttons{&grainFreeze,&grainReverse,&grainSync};for(int j=0;j<3;++j)grainFlagsAtt[j]=std::make_unique<BA>(p.state,oid(layer,osc,grainFlags[j]),*buttons[j]);}
  for(int j=0;j<5;++j)moduleButtons[j].setToggleState(j==module,juce::dontSendNotification);repaint();
 }
 void bindOsc(){
  modeAtt.reset();waveAtt.reset();syncAtt.reset();ringAtt.reset();for(auto& a:oscAtt)a.reset();
  modeAtt=std::make_unique<CA>(p.state,oid(layer,osc,"mode"),oscModeBox);
  waveAtt=std::make_unique<CA>(p.state,osc==0?id(layer,"wave"):oid(layer,osc,"wave"),oscWaveBox);
  syncAtt=std::make_unique<BA>(p.state,oid(layer,osc,"sync"),hardSync);ringAtt=std::make_unique<BA>(p.state,oid(layer,osc,"ring"),ringMod);
  bindModule();
  for(int j=0;j<5;++j)oscButtons[j].setToggleState(j==osc,juce::dontSendNotification);
 }
 void bindLfo(){
  lfoShapeAtt.reset();lfoDestAtt.reset();lfoLayerAtt.reset();for(auto& a:lfoAtt)a.reset();
  lfoShapeAtt=std::make_unique<CA>(p.state,lid(lfo,"shape"),lfoShapeBox);
  lfoDestAtt=std::make_unique<CA>(p.state,lid(lfo,"destination"),lfoDestBox);
  lfoLayerAtt=std::make_unique<CA>(p.state,lid(lfo,"layer"),lfoLayerBox);
  lfoAtt[0]=std::make_unique<SA>(p.state,lid(lfo,"rate"),lfoKnob[0]);lfoAtt[1]=std::make_unique<SA>(p.state,lid(lfo,"depth"),lfoKnob[1]);
  for(int j=0;j<8;++j)lfoButtons[j].setToggleState(j==lfo,juce::dontSendNotification);for(auto& k:lfoKnob)format(k);
 }
 void applyRackProfile(int j,int profile){
  int slot=bank*4+j,t=rows[j].displayedType;if(t<=0||profile<1||profile>3)return;
  auto set=[&](const char* key,float value){if(auto* par=p.state.getParameter(fxid(rack,slot,key))){par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(value));par->endChangeGesture();}};
  set("output",cosmos::fxProfileTrim(t,profile));
  if(t>=79){auto q=cosmos::creativePreset(t,profile);set("a",q[0]);set("b",q[1]);set("delayFreeze",0);}
  else if(t>=64){auto q=cosmos::reverbPreset(t,profile);const char* k[]={"a","b","delayFeedbackR","delayTone","stereo"};for(int m=0;m<5;++m)set(k[m],q[m]);set("delayFreeze",0);}
  else if(t>=49){auto q=cosmos::echoPreset(t,profile);const char* k[]={"a","b","delayFeedbackR","delayTone"};for(int m=0;m<4;++m)set(k[m],q[m]);set("delayFreeze",0);}
  else{set("a",profile==1?.2f:profile==2?.5f:.8f);set("b",profile==1?.2f:profile==2?.5f:.8f);}
  rows[j].profile.setSelectedId(0,juce::dontSendNotification);
 }
 void bindRackKnobs(int j){
  auto& r=rows[j];int slot=bank*4+j,t=r.displayedType;auto face=studioFxFace(t);bool delay=t>=49&&t<=63,reverb=t>=64&&t<=78,mod=t>=29&&t<=48&&t!=41&&t!=43&&t!=45&&t!=46&&t!=48;
  for(auto& a:r.att)a.reset();r.macroAtt.reset();
  const char* basic[]={"mix","input","a","b","output"};const char* more[]={"depth","delayFeedbackR","delayTone","stereo","output"};
  if(!delay&&!reverb){more[1]="input";more[2]="mix";}
  if(delay)more[3]="input";
  for(int m=0;m<5;++m){bool show=t>0&&(r.expanded?(m==0||(m==1&&(delay||reverb))||(m==2&&(delay||reverb))||(m==3&&(reverb||mod))):((m!=2||face.a[0])&&(m!=3||face.b[0])));
   r.knobs[m].setVisible(show);r.knobs[m].getProperties().set("signatureFX",t);r.knobs[m].getProperties().set("signatureFinish",studioFxFinishes[t].texture);r.knobs[m].getProperties().set("signatureTrim",juce::var(juce::int64(fxFinishTrim(t).getARGB())));if(show){r.att[m]=std::make_unique<SA>(p.state,fxid(rack,slot,r.expanded?more[m]:basic[m]),r.knobs[m]);format(r.knobs[m]);}}
  r.profile.setVisible(t>0&&r.expanded);r.macro.setVisible(t>0&&r.expanded);if(r.expanded&&t>0)r.macroAtt=std::make_unique<CA>(p.state,fxid(rack,slot,"macro"),r.macro);
  r.detail.setEnabled(t>0);r.detail.setButtonText(r.expanded?"BASE":"PLUS");repaint();
 }
 void refreshRackRow(int j){
  auto& r=rows[j];int slot=bank*4+j;int type=std::clamp(int(p.fxParams[rack][slot][0]->load()),0,cosmos::fxTypes-1);
  if(r.displayedType==type)return;r.displayedType=type;r.plate=makeFxPlate(type);
  r.qualityAtt.reset();r.specialAtt.reset();r.secondaryAtt.reset();r.quality.clear(juce::dontSendNotification);
  bool analog=type>=19&&type<=28,spectral=cosmos::creativeSpectral(type);
  r.quality.setVisible(analog||spectral);if(analog){r.quality.addItemList({"1x","2x","4x","8x","16x"},1);r.qualityAtt=std::make_unique<CA>(p.state,fxid(rack,slot,"quality"),r.quality);}else if(spectral){r.quality.addItemList({"512","1024","2048","4096"},1);r.qualityAtt=std::make_unique<CA>(p.state,fxid(rack,slot,"fftQuality"),r.quality);}
  const bool canSync=(type>=29&&type<=63&&type!=45&&type!=46&&type!=48&&type!=42&&type!=43)||(type>=79&&cosmos::creativeSync(type));
  const bool canFreeze=(type>=49&&type<=78)||(type>=79&&cosmos::creativeFreeze(type));
  const bool canAuto=(type>=9&&type<=13)||analog;
  r.special.setVisible(canSync||canFreeze||canAuto);r.secondary.setVisible(canSync&&canFreeze&&!analog&&!spectral);
  if(canSync){r.special.setButtonText("Sync");r.specialAtt=std::make_unique<BA>(p.state,fxid(rack,slot,"sync"),r.special);}
  else if(canFreeze){r.special.setButtonText("Freeze");r.specialAtt=std::make_unique<BA>(p.state,fxid(rack,slot,"delayFreeze"),r.special);}
  else if(canAuto){r.special.setButtonText("Auto");r.specialAtt=std::make_unique<BA>(p.state,fxid(rack,slot,"autoGain"),r.special);}
  if(canSync&&canFreeze&&!analog&&!spectral){r.secondary.setButtonText("Freeze");r.secondaryAtt=std::make_unique<BA>(p.state,fxid(rack,slot,"delayFreeze"),r.secondary);}
  bindRackKnobs(j);
  r.active.setEnabled(type>0);r.edit.setEnabled(type>0);
  r.type.setColour(juce::ComboBox::backgroundColourId,fxFinishColour(type).darker(.65f));r.type.setColour(juce::ComboBox::outlineColourId,fxFinishTrim(type).withAlpha(.6f));
  repaint();
 }
 void moveRackSlot(int from,int to){if(from<0||from>=8||to<0||to>=8||from==to)return;p.swapFX(rack,from,to);bank=to/4;bindRack();}
 void bindRack(){
  parallelAtt.reset();parallelAtt=std::make_unique<BA>(p.state,fxroute(rack),parallel);
  for(int j=0;j<5;++j)rackButtons[j].setToggleState(j==rack,juce::dontSendNotification);
  for(int j=0;j<2;++j)bankButtons[j].setToggleState(j==bank,juce::dontSendNotification);
  for(int j=0;j<4;++j){auto& r=rows[j];const int slot=bank*4+j;
   r.enabled.reset();r.typeAtt.reset();for(auto& a:r.att)a.reset();
   r.typeAtt=std::make_unique<CA>(p.state,fxid(rack,slot,"type"),r.type);
   r.enabled=std::make_unique<BA>(p.state,fxid(rack,slot,"enabled"),r.active);
   r.expanded=false;r.handle.index=slot;r.handle.setButtonText(juce::String(slot+1));
   r.up.setEnabled(slot>0);r.down.setEnabled(slot<7);r.displayedType=-1;refreshRackRow(j);
  }
  repaint();
 }
 void paintMain(juce::Graphics& g){
  textAt(g,"TABLEAU DE BORD",280,164,896,28,18.f,accent());
  for(int k=0;k<4;++k){int x=280+224*k;frame(g,{float(x),203.f,216.f,479.f},"COUCHE "+letter(k));
   textAt(g,"NIVEAU",x+10,272,196,19);textAt(g,"PAN",x+8,483,100,19);textAt(g,"FILTRE",x+108,483,100,19);
   textAt(g,"ATTAQUE",x+8,571,100,19);textAt(g,juce::String::fromUTF8("RELÂCH."),x+108,571,100,19);
  }
 }
 void paintLayer(juce::Graphics& g){
  frame(g,{280,203,238,479},"MODULATION / LFO");
  frame(g,{526,203,352,479},juce::String::fromUTF8("OSCILLATEUR  •  COUCHE ")+letter(layer),juce::Colour(0xff242730));
  frame(g,{886,203,302,236},"FILTRE");
  frame(g,{886,447,302,235},"ENVELOPPE AMP");
  textAt(g,"FORME",288,268,222,16);textAt(g,"DESTINATION",288,313,222,16);textAt(g,"COUCHE CIBLE",288,358,222,16);
  textAt(g,"VITESSE",290,466,106,18);textAt(g,"PROFONDEUR",402,466,106,18);
  textAt(g,"ACCORDAGE",288,562,72,16);textAt(g,"VOLUME",362,562,72,16);textAt(g,"PAN",436,562,72,16);
  static constexpr const char* on[5][4]={{"NIVEAU","ACCORDAGE","MORPH","SATURATION"},{"VOIX","DISPERSION","DÉRIVE","NIVEAU"},{"RATIO","PROFONDEUR","ACCORDAGE","NIVEAU"},{"RATIO","PROFONDEUR","SATURATION","NIVEAU"},{"TAILLE ms","DENSITÉ","POSITION","DISPERSION"}};for(int j=0;j<4;++j)textAt(g,juce::String::fromUTF8(on[module][j]),532+85*j,509,83,18);
  const char* fn[]={"CUTOFF","RÉSONANCE","SATURATION","CLAVIER"};for(int j=0;j<4;++j)textAt(g,juce::String::fromUTF8(fn[j]),892+73*j,337,72,18,11.f);
  const char* en[]={"A","D","S","R"};for(int j=0;j<4;++j)textAt(g,en[j],894+73*j,548,68,18);
 }
 void paintRack(juce::Graphics& g){
  textAt(g,"RACKS D'EFFETS  /  "+(rack==4?juce::String("MASTER"):letter(rack)),280,164,896,28,18.f,accent());
  for(int j=0;j<4;++j){int y=240+j*110;int slot=bank*4+j;int type=std::clamp(int(p.fxParams[rack][slot][0]->load()),0,cosmos::fxTypes-1);auto face=studioFxFace(type);auto colour=juce::Colour(face.colour);bool on=type>0&&p.fxParams[rack][slot][1]->load()>.5f;
   auto panel=juce::Rectangle<float>(280.f,float(y),908.f,102.f);
   g.setColour(juce::Colour(0xff090c12));g.fillRoundedRectangle(panel.expanded(1),4);
   if(rows[j].plate.isValid())g.drawImageAt(rows[j].plate,280,y);else frame(g,panel,{},colour);
   g.setGradientFill(juce::ColourGradient(juce::Colour(0xffc1c7d0),280.f,float(y),juce::Colour(0xff4a515c),280.f,float(y+102),false));g.fillRoundedRectangle(287.f,float(y+6),42.f,90.f,4);
   for(int dy:{13,88}){g.setColour(juce::Colour(0xff20252c));g.fillEllipse(299.f,float(y+dy-3),7,7);g.setColour(juce::Colour(0xffa4aab3));g.drawLine(301,float(y+dy),304,float(y+dy),1);}
   // The numbered handle is a real draggable control, not painted text.
   g.setColour(on?accent():juce::Colour(0xff58606c));g.fillEllipse(303.f,float(y+69),10,10);
   textAt(g,fxNames[type].toUpperCase()+juce::String("  /  FX ")+juce::String(type).paddedLeft('0',3),575,y+3,387,15,12.f,fxFinishTrim(type));
   const juce::String labels[]={"MIX",juce::String::fromUTF8("ENTRÉE"),juce::String::fromUTF8(face.a),juce::String::fromUTF8(face.b),"SORTIE"};
   const juce::String more[]={"MOD. MACRO",type>=64?juce::String::fromUTF8("RÉFLEXIONS"):juce::String("FEEDBACK D"),type>=64?"AMORTIS.":"FILTRE FB",type>=64?"MODULATION":"PHASE", ""};
   if(type>0)for(int m=0;m<5;++m)if(rows[j].knobs[m].isVisible())textAt(g,rows[j].expanded?more[m]:labels[m],570+78*m,y+20,77,15,10.5f);
   if(type==0)textAt(g,"Choisir un effet",575,y+38,387,35,15.f);
  }
 }
public:
 std::function<void(int,int,int)> openAdvanced; // page: 0 layer,1 oscillator,2 grains,3 filters,4 matrix,5 envelopes,6 FX,7 NEXUS
 std::function<void(int,int)> importAudio;
 juce::Component* audioMenuAnchor(){return &sampleImport;}
 explicit StudioShell(Processor& processor):p(processor),arpPage(processor),multiPage(processor){
  setLookAndFeel(&studioLook);
  addAndMakeVisible(mainPage);addAndMakeVisible(layerPage);addAndMakeVisible(rackPage);addAndMakeVisible(arpPage);addAndMakeVisible(multiPage);
  box(*this,library,{"Toutes les collections",juce::String::fromUTF8("Synthèse"),"Granulaire","Filtres","Mutations"});library.setSelectedId(1,juce::dontSendNotification);
  juce::StringArray cats{juce::String::fromUTF8("Toutes les catégories")};for(auto* name:categories)cats.add(name);
  box(*this,category,cats);category.setSelectedId(1,juce::dontSendNotification);
  query.setTextToShowWhenEmpty(juce::String::fromUTF8("Rechercher un son…"),juce::Colour(0xffa0a8bb));addAndMakeVisible(query);
  query.onTextChange=[this]{refreshList();};library.onChange=[this]{refreshList();};category.onChange=[this]{refreshList();};
  list.setModel(this);list.setRowHeight(25);addAndMakeVisible(list);
  addAndMakeVisible(presetArt);metadata.setJustificationType(juce::Justification::centred);metadata.setFont(juce::Font(juce::FontOptions(12.f)));addAndMakeVisible(metadata);
  box(*this,sort,{"Ordre usine",juce::String::fromUTF8("Nom A – Z"),juce::String::fromUTF8("Nom Z – A")});sort.setSelectedId(1,juce::dontSendNotification);sort.onChange=[this]{refreshList();};addAndMakeVisible(onlyFavorites);onlyFavorites.onClick=[this]{refreshList();};
  button(*this,favorite,"FAVORI",[this]{int i=p.getCurrentProgram();p.browserFavorites[i].store(!p.browserFavorites[i].load());refreshList();});
  button(*this,previewButton,juce::String::fromUTF8("PRÉÉCOUTE"),[this]{audition=!audition;previewButton.setToggleState(audition,juce::dontSendNotification);p.requestBrowserPreview(audition?60:-1);});
  patchName.setJustificationType(juce::Justification::centred);patchName.setColour(juce::Label::textColourId,accent());patchName.setFont(juce::Font(juce::FontOptions(19.f)));addAndMakeVisible(patchName);
  button(*this,previous,"<",[this]{step(-1);});button(*this,next,">",[this]{step(1);});
  button(*this,expert,juce::String::fromUTF8("AVANCÉ"),[this]{if(openAdvanced)openAdvanced(page==2?6:page==1?0:7,page==2?rack:layer,page==2?bank*4:osc);});
  knob(*this,master);masterAtt=std::make_unique<SA>(p.state,"master",master);format(master);
  button(*this,outputControl,"SORTIE / 0 dB",[this]{
   juce::PopupMenu menu;const auto level=juce::Decibels::gainToDecibels(p.finalOutputPeak.load(),-100.f);
   menu.addSectionHeader("Sortie moteur : "+juce::String(level,1)+" dBFS");
   menu.addSectionHeader("Gain usine actif : "+juce::String(p.appliedFactoryGainDb.load(),1)+" dB");
   juce::PopupMenu general,acoustic;
   for(int i=0;i<7;++i){int db=i*6;general.addItem(i+1,juce::String("+")+juce::String(db)+" dB",true,std::abs(p.userOutputGain->load()-db)<.01f);acoustic.addItem(i+11,juce::String("+")+juce::String(db)+" dB",true,std::abs(p.acousticOutputGain->load()-db)<.01f);}
   menu.addSubMenu(juce::String::fromUTF8("Compensation générale"),general);
   menu.addSubMenu("Compensation SFZ / OMNISOURCE",acoustic);
   if(p.multiOn.load()){
    menu.addSectionHeader(p.multi[0].gain.load()<=0.f?juce::String::fromUTF8("MULTI : partie 1 à volume nul"):!p.multiAudible(0)?juce::String::fromUTF8("MULTI : partie 1 muette / exclue"):juce::String("MULTI actif"));
    menu.addItem(30,juce::String::fromUTF8("Partie 1 : rétablir le fader à 0 dB"));
    menu.addItem(31,juce::String::fromUTF8("Désactiver MULTI (garder le mixage)"));
   }
   auto safe=juce::Component::SafePointer<StudioShell>(this);
   menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&outputControl),[safe](int result){if(!safe||result<=0)return;if(result==30){safe->p.multi[0].gain.store(1.f);return;}if(result==31){safe->p.multiOn.store(false);return;}if(auto* par=safe->p.state.getParameter(result>=11?"acousticOutputGain":"userOutputGain"))par->setValueNotifyingHost(par->convertTo0to1(float((result-(result>=11?11:1))*6)));});
  });
  outputControl.setTooltip(juce::String::fromUTF8("Niveau mesuré avant le périphérique audio. Cliquer pour régler la compensation supplémentaire."));
  const char* titles[]={"NEXUS","MAIN","A","B","C","D","FX","ARP","MULTI"};
  for(int j=0;j<9;++j)button(*this,nav[j],titles[j],[this,j]{if(j==0){if(openAdvanced)openAdvanced(7,layer,0);}else if(j==1)showPage(0);else if(j==6)showPage(2);else if(j==7)showPage(3);else if(j==8)showPage(4);else{layer=j-2;osc=0;bindLayer();showPage(1);}});
  for(int k=0;k<4;++k){footerGain[k].setSliderStyle(juce::Slider::LinearHorizontal);footerGain[k].setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);footerGain[k].setTooltip("Niveau de la couche "+letter(k));addAndMakeVisible(footerGain[k]);footerAtt[k]=std::make_unique<SA>(p.state,id(k,"gain"),footerGain[k]);button(*this,footerLayer[k],letter(k),[this,k]{layer=k;osc=0;bindLayer();showPage(1);});}
  for(int k=0;k<4;++k){auto& s=strips[k];add(mainPage,s.active);s.enable=std::make_unique<BA>(p.state,id(k,"enabled"),s.active);button(mainPage,s.edit,juce::String::fromUTF8("ÉDITER ")+letter(k),[this,k]{layer=k;osc=0;bindLayer();showPage(1);});
   const char* sk[]={"gain","pan","cutoff","attack","release"};for(int j=0;j<5;++j){knob(mainPage,s.value[j],j==0);s.att[j]=std::make_unique<SA>(p.state,id(k,sk[j]),s.value[j]);format(s.value[j],j==2?0:j>=3?3:2);}
  }
  add(layerPage,layerOn);add(layerPage,hardSync);add(layerPage,ringMod);
  box(layerPage,oscModeBox,{"Analogique","Wavetable HD","FM / PM","AM","Sample","Granulaire"});box(layerPage,oscWaveBox,{"Sinus","Dent de scie",juce::String::fromUTF8("Carrée"),"Triangle"});box(layerPage,filterBox,filterNames);
  box(layerPage,lfoShapeBox,lfoShapes);box(layerPage,lfoDestBox,lfoDest);box(layerPage,lfoLayerBox,lfoLayers);
  for(int j=0;j<5;++j)button(layerPage,oscButtons[j],"OSC "+juce::String(j+1),[this,j]{osc=j;bindOsc();});
  for(int j=0;j<8;++j)button(layerPage,lfoButtons[j],juce::String(j+1),[this,j]{lfo=j;bindLfo();});
  for(auto& s:layerKnob)knob(layerPage,s);for(auto& s:adsr)knob(layerPage,s,true);for(auto& s:oscKnob)knob(layerPage,s);for(auto& s:lfoKnob)knob(layerPage,s);
  add(layerPage,sourcePreview);add(layerPage,sourceArt);add(layerPage,lfoGraph);add(layerPage,adsrGraph);adsrGraph.setTooltip(juce::String::fromUTF8("ADSR : glisser les quatre poignées (échelle normalisée)."));add(layerPage,miniFilter);
  adsrGraph.edit=[this](int j,float v,bool begin,bool end){if(auto* par=p.state.getParameter(id(layer,keys[j+4]))){if(begin)par->beginChangeGesture();if(!end)par->setValueNotifyingHost(v);if(end)par->endChangeGesture();}};
  miniFilter.onCutoff=[this](int which,float hz,bool begin,bool end){if(auto* par=p.state.getParameter(id(layer,which?"f2Cutoff":"cutoff"))){if(begin)par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(juce::jlimit(20.f,20000.f,hz)));if(end)par->endChangeGesture();}};
  button(layerPage,filterSelect,"FILTRE A",[this]{filterIndex=1-filterIndex;bindLayer();});
  const char* modules[]={"WAVE","UNISON","FM","RING MOD","GRAINS"};for(int j=0;j<5;++j)button(layerPage,moduleButtons[j],modules[j],[this,j]{module=j;bindModule();});
  box(layerPage,grainSource,{"Sample personnel","Cosmic Analog","Metal Resonance","Nebula Noise","Crystal Bell"});box(layerPage,grainWindow,{"Hann","Triangle",juce::String::fromUTF8("Trapèze")});add(layerPage,grainFreeze);add(layerPage,grainReverse);add(layerPage,grainSync);
  sourcePreview.onLoopEdit=[this](int handle,float q,bool begin,bool end){auto* par=p.state.getParameter(oid(layer,osc,handle==1?"gStart":"gEnd"));if(!par)return;auto z=p.patch().layer[layer].osc[osc].grain;float v=handle==1?juce::jlimit(0.f,std::max(0.f,z.loopEnd-.001f),q):juce::jlimit(std::min(1.f,z.loopStart+.001f),1.f,q);if(begin)par->beginChangeGesture();par->setValueNotifyingHost(par->convertTo0to1(v));if(end)par->endChangeGesture();};sourceName.setJustificationType(juce::Justification::centred);sourceName.setColour(juce::Label::textColourId,accent());add(layerPage,sourceName);
  for(int n=1;n<=8;++n)norlMenu.addItem(juce::String("NorL Vintage Liberty 00")+juce::String(n),n);
  norlMenu.addSeparator();
  norlMenu.addItem("NorL Vintage Liberty - MIDI",9);
  norlMenu.setTooltip(juce::String::fromUTF8("Choisir un son ou suivre les notes MIDI 12 à 19"));
  norlMenu.onChange=[this]{
    const int id=norlMenu.getSelectedId();
    if(id>0&&layer==norlLayer&&osc==norlOsc){
      p.selectNorL(layer,osc,id==9?0:id);
      p.updateHostDisplay(juce::AudioProcessorListener::ChangeDetails().withNonParameterStateChanged(true));
    }
  };
  layerPage.addChildComponent(norlMenu);
  button(layerPage,sampleImport,"SOURCES...",[this]{if(importAudio)importAudio(layer,osc);});
  button(layerPage,oscDetail,"OSC +",[this]{if(openAdvanced)openAdvanced(1,layer,osc);});
  button(layerPage,grainDetail,"GRAINS +",[this]{if(openAdvanced)openAdvanced(2,layer,osc);});
  button(layerPage,filterDetail,"FILTRES +",[this]{if(openAdvanced)openAdvanced(3,layer,osc);});
  button(layerPage,modDetail,"MATRICE +",[this]{if(openAdvanced)openAdvanced(4,layer,osc);});
  button(layerPage,envDetail,"ENV +",[this]{if(openAdvanced)openAdvanced(5,layer,osc);});
  for(int j=0;j<5;++j)button(rackPage,rackButtons[j],j==4?juce::String("MASTER"):letter(j),[this,j]{rack=j;bindRack();});
  for(int j=0;j<2;++j)button(rackPage,bankButtons[j],j==0?juce::String::fromUTF8("1 – 4"):juce::String::fromUTF8("5 – 8"),[this,j]{bank=j;bindRack();});
  add(rackPage,parallel);
  for(int j=0;j<4;++j){auto& r=rows[j];add(rackPage,r.handle);r.handle.setTooltip(juce::String::fromUTF8("Glisser pour échanger deux emplacements"));r.handle.moved=[this](int from,int to){moveRackSlot(from,to);};r.handle.setColour(juce::TextButton::buttonColourId,juce::Colour(0xff454c58));box(rackPage,r.type,fxNames);add(rackPage,r.active);for(auto& s:r.knobs)knob(rackPage,s);add(rackPage,r.meter);button(rackPage,r.detail,"PLUS",[this,j]{rows[j].expanded=!rows[j].expanded;bindRackKnobs(j);});box(rackPage,r.profile,{"Doux",juce::String::fromUTF8("Équilibré"),"Intense"});r.profile.setTextWhenNothingSelected("Profil");r.profile.setTooltip(juce::String::fromUTF8("Charger un des trois réglages calibrés de cet effet"));r.macro.setTooltip(juce::String::fromUTF8("Macro assignée au paramètre principal"));r.profile.onChange=[this,j]{applyRackProfile(j,rows[j].profile.getSelectedId());};box(rackPage,r.macro,nexusMacroChoices);add(rackPage,r.quality);add(rackPage,r.special);add(rackPage,r.secondary);r.quality.setTooltip(juce::String::fromUTF8("Suréchantillonnage / FFT"));
   button(rackPage,r.edit,juce::String::fromUTF8("ÉDITER"),[this,j]{if(openAdvanced)openAdvanced(6,rack,bank*4+j);});
   button(rackPage,r.up,juce::String::fromUTF8("▲"),[this,j]{int slot=bank*4+j;if(slot>0)moveRackSlot(slot,slot-1);});
   button(rackPage,r.down,juce::String::fromUTF8("▼"),[this,j]{int slot=bank*4+j;if(slot<7)moveRackSlot(slot,slot+1);});
  }
  bindLayer();bindLfo();bindRack();refreshList();showPage(0);
 }
 ~StudioShell()override{p.studioSpectrumBank.store(-1);p.requestBrowserPreview(-1);list.setModel(nullptr);setLookAndFeel(nullptr);}
 void stopAudition(){arpPage.stopPreview();p.studioSpectrumBank.store(-1);audition=false;previewButton.setToggleState(false,juce::dontSendNotification);p.requestBrowserPreview(-1);}
 void showPage(int which){if(which!=3)arpPage.stopPreview();if(which!=2)p.studioSpectrumBank.store(-1);page=which;mainPage.setVisible(which==0);layerPage.setVisible(which==1);rackPage.setVisible(which==2);arpPage.setVisible(which==3);multiPage.setVisible(which==4);for(int j=0;j<9;++j)nav[j].setToggleState(j==(which==0?1:which==1?layer+2:which==2?6:which==3?7:8),juce::dontSendNotification);repaint();}
 void update(const cosmos::Patch& patch){
  auto meter=[](float amplitude){const float db=juce::Decibels::gainToDecibels(amplitude,-100.f);return db<=-99.f?juce::String("--"):juce::String(db,0);};const bool multiMuted=p.multiOn.load()&&(p.multi[0].gain.load()<=0.f||!p.multiAudible(0));outputControl.setButtonText((multiMuted?juce::String("MULTI 1 MUET | "):p.multiOn.load()?juce::String("MULTI | "):juce::String("SORTIE | "))+"G "+meter(p.finalOutputPeakL.load())+" D "+meter(p.finalOutputPeakR.load())+" dBFS");outputControl.setColour(juce::TextButton::buttonColourId,multiMuted?juce::Colour(0xff733b32):juce::Colour(0xff233a4b));
  if(page==3)arpPage.update();if(page==4)multiPage.update();syncPreset();favorite.setToggleState(p.browserFavorites[p.getCurrentProgram()].load(),juce::dontSendNotification);
  // The selected loaded acoustic source also replaces the factory illustration in the library sidebar.
  const auto& selectedLayer=patch.layer[layer];
  const bool selectedBank=selectedLayer.osc[osc].mode==cosmos::OscMode::sample&&selectedLayer.acoustic[osc]!=nullptr;
  if(selectedBank){
   auto art=p.omnisourceArtwork(layer,osc,displayedBankArt);
   if(art.first!=displayedBankArt){
    displayedBankArt=art.first;sourceArt.setBank(art.first,art.second);
    if(art.second.isValid())presetArt.setBank(art.first,art.second);else restoreFactoryArtwork();
   }
  }else if(displayedBankArt.isNotEmpty()){
   displayedBankArt.clear();restoreFactoryArtwork();sourceArt.setBank({},{});
  }
  if(page==1){const auto& l=patch.layer[layer];lfoGraph.update(patch.lfo[lfo],p.lfoPhaseView[lfo].load());miniFilter.update(l.filter1,l.filter2,p.getSampleRate()>0?p.getSampleRate():48000.);std::array<float,4> values{};for(int j=0;j<4;++j)if(auto* par=p.state.getParameter(id(layer,keys[j+4])))values[j]=par->getValue();adsrGraph.update(values);auto o=l.osc[osc];Processor::SamplePreviewSnapshot waveform;if(selectedBank)waveform=p.omnisourcePreviewSnapshot(layer,osc);else if(o.mode==cosmos::OscMode::sample||o.mode==cosmos::OscMode::granular)waveform=p.samplePreviewSnapshot(layer,o.mode==cosmos::OscMode::granular?o.grain.source:0);
   std::array<float,16> positions{};for(int i=0;i<16;++i)positions[i]=p.grainView[layer][osc][i].load(std::memory_order_relaxed);
   sourcePreview.update(o,waveform.points,waveform.available,positions,selectedBank,p.engine.acousticPeak(layer,osc));bool audio=o.mode==cosmos::OscMode::sample||o.mode==cosmos::OscMode::granular;sourceArt.setVisible(audio);sourcePreview.setBounds(audio?juce::Rectangle<int>(535,407,333,37):juce::Rectangle<int>(535,305,333,139));if(!selectedBank&&audio)sourceArt.set(o.mode==cosmos::OscMode::granular&&o.grain.source?10+o.grain.source:15,0,o.mode==cosmos::OscMode::granular&&o.grain.source?juce::String{}:p.sampleArtworkPath(layer));
   juce::String title=oscModeBox.getText();if(o.mode==cosmos::OscMode::sample||o.mode==cosmos::OscMode::granular)title=o.mode==cosmos::OscMode::sample&&l.acoustic[osc]?p.omnisourceName(layer,osc):o.grain.source&&o.mode==cosmos::OscMode::granular?juce::String("Source granulaire d'usine"):p.sampleName(layer);else if(o.mode==cosmos::OscMode::wavetable)title=o.tableSource==2?p.tableName(layer):juce::String(juce::String::fromUTF8("Wavetable • "))+oscWaveBox.getText();else title+=juce::String::fromUTF8(" • ")+oscWaveBox.getText();sourceName.setText(title,juce::dontSendNotification);
   const int choice=selectedBank?p.norlSelection(layer,osc):-1;
   if(layer!=norlLayer||osc!=norlOsc||choice<0){
     if(norlMenu.isPopupActive())norlMenu.hidePopup();
     norlLayer=layer;norlOsc=osc;
   }
   sourceName.setVisible(choice<0);
   norlMenu.setVisible(choice>=0);
   if(choice>=0&&!norlMenu.isPopupActive())norlMenu.setSelectedId(choice?choice:9,juce::dontSendNotification);
  }
  if(page==2){p.studioSpectrumBank.store(rack*2+bank);for(int j=0;j<4;++j){refreshRackRow(j);int slot=bank*4+j,t=rows[j].displayedType;const auto& z=patch.fx[rack].slots[slot];juce::String readout;float a=z.a;double bpm=p.studioTempo.load();if(t>=49&&t<=63)readout=juce::String(cosmos::delaySeconds(a,z.sync,bpm)*1000,0)+" ms (cible)";else if(t>=64&&t<=78)readout="RT60 cible "+juce::String(std::clamp(.25f*std::exp2(5*a)*cosmos::reverbProfiles[t-64].decay,.12f,24.f),2)+" s";else if(cosmos::creativeSpectral(t))readout="FFT "+juce::String(cosmos::fftSize(z.fftQuality));else if(t>=19&&t<=28)readout="FIR "+juce::String(1<<z.quality)+"x";else if(signatureModulation(t))readout=juce::String(cosmos::modulationHz(a,z.sync,bpm),2)+" Hz";else readout=juce::String::fromUTF8(studioFxFace(t).family);std::array<float,24> spec{};if(cosmos::creativeSpectral(t))for(int b=0;b<24;++b)spec[b]=p.studioSpectrum[rack][slot][b].load(std::memory_order_relaxed);rows[j].meter.update(t,z.enabled,p.fxPeakView[rack][slot].load(),p.fxReductionView[rack][slot].load(),readout,spec,p.fxPhaseView[rack][slot].load(),p.fxCorrView[rack][slot].load());}repaint(280,240,908,444);}else p.studioSpectrumBank.store(-1);
 }
 void paint(juce::Graphics& g)override{
  g.fillAll(bg());
  frame(g,{4,4,260,748},{},juce::Colour(0xff292c36));
  textAt(g,juce::String::fromUTF8("BIBLIOTHÈQUE"),16,10,236,32,17.f);textAt(g,"COLLECTION",14,47,236,18,11.f);textAt(g,juce::String::fromUTF8("CATÉGORIE"),14,99,236,18,11.f);
  // Factory art is restored when no selected loaded acoustic image is available.
  g.setGradientFill(juce::ColourGradient(juce::Colour(0xff333d6b),272,4,juce::Colour(0xff242a4a),1196,155,false));g.fillRoundedRectangle(272,4,924,151,5);
  textAt(g,"LIBERTY MUSIC SOFTWARE",288,12,276,22,12.f,accent());
  textAt(g,"O M N I S C I E N C E",377,36,715,48,32.f);

  textAt(g,"MASTER",1096,11,88,17,11.f);
  if(page==0)paintMain(g);else if(page==1){textAt(g,"COUCHE "+letter(layer)+juce::String::fromUTF8("   /   SYNTHÈSE HYBRIDE"),280,164,896,28,18.f,accent());paintLayer(g);}else if(page==2)paintRack(g);
  g.setColour(juce::Colour(0xff282e45));g.fillRoundedRectangle(272,695,924,57,4);
  textAt(g,"MIXAGE DES COUCHES",280,697,900,17,11.f,juce::Colour(0xffa8b6d0));
 }
 void resized()override{
  library.setBounds(14,67,240,30);category.setBounds(14,119,240,30);query.setBounds(14,157,240,30);presetArt.setBounds(14,198,240,108);metadata.setBounds(14,309,240,19);sort.setBounds(14,333,130,26);onlyFavorites.setBounds(149,333,105,26);list.setBounds(14,365,240,304);favorite.setBounds(14,674,116,29);previewButton.setBounds(138,674,116,29);previous.setBounds(14,709,116,32);next.setBounds(138,709,116,32);
  outputControl.setBounds(285,87,220,25);patchName.setBounds(510,87,531,29);master.setBounds(1106,28,76,77);expert.setBounds(1060,118,124,29);
  for(int j=0;j<9;++j)nav[j].setBounds(280+j*85,118,80,29);arpPage.setBounds(280,168,908,520);multiPage.setBounds(280,168,908,520);
  for(int j=0;j<4;++j){footerLayer[j].setBounds(287+224*j,719,38,25);footerGain[j].setBounds(331+224*j,719,169,25);}
  for(auto* c:{&mainPage,&layerPage,&rackPage})c->setBounds(0,0,1200,760);
  // Page containers must not intercept the persistent header/browser.
  for(auto* c:{&mainPage,&layerPage,&rackPage})c->setInterceptsMouseClicks(false,true);
  for(int k=0;k<4;++k){int x=280+224*k;auto& s=strips[k];s.active.setBounds(x+10,233,92,29);s.edit.setBounds(x+105,233,102,29);s.value[0].setBounds(x+66,294,84,178);
   s.value[1].setBounds(x+15,504,86,63);s.value[2].setBounds(x+115,504,86,63);s.value[3].setBounds(x+15,592,86,76);s.value[4].setBounds(x+115,592,86,76);}
  layerOn.setBounds(280,166,80,25);
  for(int j=0;j<8;++j)lfoButtons[j].setBounds(289+27*j,240,25,27);
  lfoShapeBox.setBounds(289,285,220,26);lfoDestBox.setBounds(289,330,220,26);lfoLayerBox.setBounds(289,375,220,26);lfoGraph.setBounds(289,406,220,58);
  for(int j=0;j<2;++j)lfoKnob[j].setBounds(298+112*j,484,90,67);
  for(int j=0;j<3;++j)layerKnob[j].setBounds(289+74*j,579,70,68);
  modDetail.setBounds(289,651,220,25);
  for(int j=0;j<5;++j)oscButtons[j].setBounds(535+67*j,233,65,27);
  oscModeBox.setBounds(535,268,166,30);oscWaveBox.setBounds(706,268,162,30);sourcePreview.setBounds(535,305,333,139);sourceArt.setBounds(535,305,333,98);sourceArt.setVisible(false);
  sourceName.setBounds(535,449,333,21);norlMenu.setBounds(535,447,333,25);for(int j=0;j<5;++j)moduleButtons[j].setBounds(535+67*j,475,65,28);sampleImport.setBounds(535,645,105,28);oscDetail.setBounds(644,645,108,28);grainDetail.setBounds(756,645,112,28);
  for(int j=0;j<4;++j)oscKnob[j].setBounds(537+85*j,528,75,76);
  hardSync.setBounds(538,610,91,27);ringMod.setBounds(637,610,91,27);grainSource.setBounds(535,607,134,28);grainWindow.setBounds(673,607,70,28);grainFreeze.setBounds(747,607,60,28);grainReverse.setBounds(810,607,60,28);grainSync.setBounds(644,645,108,28);
  filterSelect.setBounds(894,239,77,29);filterBox.setBounds(976,239,204,29);miniFilter.setBounds(894,273,286,62);for(int j=0;j<4;++j)layerKnob[j+3].setBounds(893+73*j,354,70,62);
  filterDetail.setBounds(894,418,286,19);adsrGraph.setBounds(894,475,286,70);for(int j=0;j<4;++j)adsr[j].setBounds(896+73*j,567,65,71);envDetail.setBounds(894,645,286,28);
  for(int j=0;j<5;++j)rackButtons[j].setBounds(280+113*j,203,108,28);
  for(int j=0;j<2;++j)bankButtons[j].setBounds(850+83*j,203,78,28);
  parallel.setBounds(1018,203,170,28);
  for(int j=0;j<4;++j){int y=240+j*110;auto& r=rows[j];r.handle.setBounds(291,y+29,34,33);r.type.setBounds(338,y+8,222,29);r.active.setBounds(338,y+40,77,26);r.quality.setBounds(420,y+40,140,26);r.special.setBounds(438,y+70,122,26);r.secondary.setBounds(420,y+40,140,26);r.edit.setBounds(338,y+70,95,26);
   for(int m=0;m<5;++m)r.knobs[m].setBounds(574+78*m,y+35,69,61);r.meter.setBounds(971,y+10,138,82);r.profile.setBounds(884,y+39,78,25);r.macro.setBounds(884,y+68,78,25);r.detail.setBounds(1118,y+70,58,26);
   r.up.setBounds(1118,y+8,58,27);r.down.setBounds(1118,y+39,58,27);}
 }
 bool qualifyBindings(){
  bool ok=true;layer=2;osc=3;bindLayer();auto verify=[&](juce::Slider& slider,const juce::String& key){auto* par=p.state.getParameter(key);if(!par){ok=false;return;}float old=par->getValue();float value=par->convertFrom0to1(.65f);slider.setValue(value,juce::sendNotificationSync);ok&=std::abs(par->getValue()-par->convertTo0to1(float(slider.getValue())))<.0001f;par->setValueNotifyingHost(old);};
  const char* first[]={"level","unison","ratio","ratio","gSize"};for(int j=0;j<5;++j){module=j;bindModule();verify(oscKnob[0],oid(layer,osc,first[j]));}
  for(int j=0;j<8;++j){lfo=j;bindLfo();verify(lfoKnob[0],lid(j,"rate"));}
  for(int j=0;j<2;++j){filterIndex=j;bindLayer();verify(layerKnob[3],id(layer,j?"f2Cutoff":"cutoff"));}
  for(int j=0;j<4;++j)verify(adsr[j],id(layer,keys[j+4]));
  layer=osc=lfo=module=filterIndex=0;bindLayer();bindLfo();juce::Logger::writeToLog(ok?"Studio modules, LFO, ADSR and filter bindings: passed":"Studio parameter binding QA FAILED");return ok;
 }
 bool qualifyRackMove(){
  bool ok=true;rack=4;bank=0;bindRack();std::array<std::array<float,18>,2> saved{},expected{};
  for(int k=0;k<2;++k)for(int i=0;i<18;++i){auto* par=p.state.getParameter(fxid(rack,3+k,fxKeys[i]));saved[k][i]=par->getValue();par->setValueNotifyingHost(k?.73f:.21f);expected[k][i]=par->getValue();}
  moveRackSlot(3,4);ok&=bank==1&&rows[0].handle.index==4;
  for(int k=0;k<2;++k)for(int i=0;i<18;++i)ok&=std::abs(p.state.getParameter(fxid(rack,3+k,fxKeys[i]))->getValue()-expected[1-k][i])<.0001f;
  moveRackSlot(4,3);ok&=bank==0&&rows[3].handle.index==3;
  for(int k=0;k<2;++k)for(int i=0;i<18;++i){auto* par=p.state.getParameter(fxid(rack,3+k,fxKeys[i]));ok&=std::abs(par->getValue()-expected[k][i])<.0001f;par->setValueNotifyingHost(saved[k][i]);}
  bindRack();juce::Logger::writeToLog(ok?"Studio FX cross-bank move QA passed":"Studio FX cross-bank move QA FAILED");return ok;
 }
 bool qualifyRackPlus(){
  bool ok=true;rack=4;bank=0;bindRack();
  auto key=[&](const char* k){return p.state.getParameter(fxid(rack,0,k));};
  std::array<float,18> saved{};for(int i=0;i<18;++i)saved[i]=key(fxKeys[i])->getValue();
  auto type=key("type");
  auto check=[&](bool pass,const juce::String& field,float expected,float actual){if(!pass)juce::Logger::writeToLog("Studio FX PLUS FAILED: "+field+" expected="+juce::String(expected,6)+" actual="+juce::String(actual,6));ok&=pass;};
  auto sliderCheck=[&](int i,const char* k){auto* par=key(k);float old=par->getValue(),v=par->convertFrom0to1(old>.5f?.29f:.71f);rows[0].knobs[i].setValue(v,juce::sendNotificationSync);float expected=par->convertTo0to1(v),actual=par->getValue();check(std::abs(actual-expected)<.0001f,juce::String(k),expected,actual);};
  for(int t:{19,49,64,79}){
   type->setValueNotifyingHost(type->convertTo0to1(float(t)));rows[0].expanded=true;refreshRackRow(0);bindRackKnobs(0);
   sliderCheck(0,"depth");if(t==49||t==64){sliderCheck(1,"delayFeedbackR");sliderCheck(2,"delayTone");}if(t==64)sliderCheck(3,"stereo");
   auto* macro=key("macro");int wanted=macro->convertFrom0to1(macro->getValue())==2.f?3:2;rows[0].macro.setSelectedId(wanted+1,juce::sendNotificationSync);float actual=macro->convertFrom0to1(macro->getValue());check(std::abs(actual-wanted)<.01f,"FX "+juce::String(t)+" macro",float(wanted),actual);
   for(int profile=1;profile<=3;++profile){
    auto* output=key("output");float trim=cosmos::fxProfileTrim(t,profile);
    // JUCE 8.0.6 AudioParameterFloat(min,max,default) uses a 0.01 interval.
    // Verify the actual legal value, exactly as the existing expert profile selector does.
    float expected=output->convertFrom0to1(output->convertTo0to1(trim));
    output->setValueNotifyingHost(output->convertTo0to1(expected>.5f?.2f:1.5f));
    applyRackProfile(0,profile);actual=output->convertFrom0to1(output->getValue());
    check(std::abs(actual-expected)<.0001f,"FX "+juce::String(t)+" profile "+juce::String(profile),expected,actual);
   }
  }
  for(int i=0;i<18;++i){key(fxKeys[i])->setValueNotifyingHost(saved[i]);}bindRack();juce::Logger::writeToLog(ok?"Studio FX PLUS binding/profile QA passed":"Studio FX PLUS binding/profile QA FAILED");return ok;
 }
#if defined(COSMOS_PRESET_QA)
 bool qualifySelectedArtwork(int k,int o,bool expected,const juce::File& screenshot={}){
  layer=k;osc=o;bindLayer();showPage(1);update(p.patch());
  bool ok=presetArt.hasPhoto()==expected&&sourceArt.hasPhoto()==expected;
  if(expected)ok&=sourceArt.isVisible()&&!sourceArt.getBounds().intersects(sourcePreview.getBounds());
  if(screenshot!=juce::File{}){
   auto img=createComponentSnapshot(getLocalBounds());juce::FileOutputStream stream(screenshot);juce::PNGImageFormat png;
   ok&=stream.openedOk()&&png.writeImageToStream(img,stream);
  }
  return ok;
 }
#endif
 bool qualify(const juce::File& dir,int width){
  bool ok=qualifyBindings();if(width==1200){ok&=qualifyRackPlus();ok&=qualifyRackMove();}library.setSelectedId(1,juce::dontSendNotification);category.setSelectedId(1,juce::dontSendNotification);query.clear();refreshList();ok&=visible.size()==370;query.setText("Dawn",false);refreshList();ok&=!visible.empty()&&visible.size()<370;query.clear();const bool old=p.browserFavorites[0].load();p.browserFavorites[0].store(true);onlyFavorites.setToggleState(true,juce::dontSendNotification);refreshList();ok&=std::find(visible.begin(),visible.end(),0)!=visible.end();for(int index:visible)ok&=p.browserFavorites[index].load();p.browserFavorites[0].store(old);onlyFavorites.setToggleState(false,juce::dontSendNotification);refreshList();for(int i=0;i<10;++i){if(i==0)showPage(0);else if(i==5){rack=4;bank=0;bindRack();showPage(2);}else{layer=i<=4?i-1:0;osc=0;module=i>=6?i-5:0;bindLayer();showPage(1);}
   update(p.patch());auto* panel=page==0?&mainPage:page==1?&layerPage:&rackPage;
   for(int j=0;j<panel->getNumChildComponents();++j){auto* a=panel->getChildComponent(j);if(!a->isVisible())continue;ok&=panel->getLocalBounds().contains(a->getBounds());for(int k=j+1;k<panel->getNumChildComponents();++k){auto* b=panel->getChildComponent(k);if(b->isVisible()&&a->getBounds().intersects(b->getBounds())){ok=false;juce::Logger::writeToLog("Studio layout overlap: "+juce::String(i)+" "+a->getBounds().toString()+" / "+b->getBounds().toString());}}}
   for(int j=0;j<getNumChildComponents();++j){auto* a=getChildComponent(j);if(!a->isVisible()||a==&mainPage||a==&layerPage||a==&rackPage||a==&arpPage||a==&multiPage)continue;ok&=getLocalBounds().contains(a->getBounds());for(int k=j+1;k<getNumChildComponents();++k){auto* b=getChildComponent(k);if(!b->isVisible()||b==&mainPage||b==&layerPage||b==&rackPage||b==&arpPage||b==&multiPage)continue;if(a->getBounds().intersects(b->getBounds())){ok=false;juce::Logger::writeToLog("Studio header/browser overlap width="+juce::String(width)+" page="+juce::String(i)+" "+a->getBounds().toString()+" / "+b->getBounds().toString());}}for(int k=0;k<panel->getNumChildComponents();++k){auto* b=panel->getChildComponent(k);if(b->isVisible())ok&=!a->getBounds().intersects(b->getBounds());}}
   auto img=createComponentSnapshot(getLocalBounds(),true,float(width)/1200.f);juce::FileOutputStream stream(dir.getChildFile("studio-"+juce::String(width)+"-page-"+juce::String(i)+".png"));juce::PNGImageFormat png;ok&=stream.openedOk()&&png.writeImageToStream(img,stream);
  }
  {showPage(3);ok&=arpPage.qualify(dir,width==1200);auto img=createComponentSnapshot(getLocalBounds(),true,float(width)/1200.f);juce::FileOutputStream stream(dir.getChildFile("studio-arp-"+juce::String(width)+".png"));juce::PNGImageFormat png;ok&=stream.openedOk()&&png.writeImageToStream(img,stream);}
  {showPage(4);multiPage.update();ok&=multiPage.qualify();auto img=createComponentSnapshot(getLocalBounds(),true,float(width)/1200.f);juce::FileOutputStream stream(dir.getChildFile("studio-multi-"+juce::String(width)+".png"));juce::PNGImageFormat png;ok&=stream.openedOk()&&png.writeImageToStream(img,stream);multiPage.showLayerCapture();auto layers=createComponentSnapshot(getLocalBounds(),true,float(width)/1200.f);juce::FileOutputStream out(dir.getChildFile("studio-multi-layers-"+juce::String(width)+".png"));ok&=out.openedOk()&&png.writeImageToStream(layers,out);multiPage.showFxCapture();auto fx=createComponentSnapshot(getLocalBounds(),true,float(width)/1200.f);juce::FileOutputStream fxOut(dir.getChildFile("studio-multi-fx-"+juce::String(width)+".png"));ok&=fxOut.openedOk()&&png.writeImageToStream(fx,fxOut);for(int grain=0;grain<2;++grain){multiPage.showOscCapture(grain!=0);auto oscImg=createComponentSnapshot(getLocalBounds(),true,float(width)/1200.f);juce::FileOutputStream oscOut(dir.getChildFile(juce::String(grain?"studio-multi-grain-":"studio-multi-osc-")+juce::String(width)+".png"));ok&=oscOut.openedOk()&&png.writeImageToStream(oscImg,oscOut);}multiPage.showArpCapture();auto arpImg=createComponentSnapshot(getLocalBounds(),true,float(width)/1200.f);juce::FileOutputStream arpOut(dir.getChildFile("studio-multi-arp-"+juce::String(width)+".png"));ok&=arpOut.openedOk()&&png.writeImageToStream(arpImg,arpOut);multiPage.showMixerCapture();}
  if(width==1200||width==1024){
   const bool precedingOk=ok;ok=true;
   rack=4;bank=0;bindRack();showPage(2);
   std::array<float,4> savedType{},savedEnabled{};for(int j=0;j<4;++j){savedType[j]=p.state.getParameter(fxid(rack,j,"type"))->getValue();savedEnabled[j]=p.state.getParameter(fxid(rack,j,"enabled"))->getValue();}
   for(int group=0;group<25;++group){
    for(int j=0;j<4;++j){rows[j].expanded=false;int t=1+group*4+j;auto* type=p.state.getParameter(fxid(rack,j,"type"));type->setValueNotifyingHost(type->convertTo0to1(float(t)));p.state.getParameter(fxid(rack,j,"enabled"))->setValueNotifyingHost(1.f);refreshRackRow(j);auto face=studioFxFace(t);ok&=rows[j].displayedType==t&&face.family[0]&&rows[j].knobs[2].isVisible()==bool(face.a[0])&&rows[j].knobs[3].isVisible()==bool(face.b[0]);}
    for(int detailMode=0;detailMode<2;++detailMode){for(int j=0;j<4;++j){rows[j].expanded=detailMode!=0;bindRackKnobs(j);}update(p.patch());
    for(int j=0;j<rackPage.getNumChildComponents();++j){auto* a=rackPage.getChildComponent(j);if(!a->isVisible())continue;ok&=rackPage.getLocalBounds().contains(a->getBounds());for(int k=j+1;k<rackPage.getNumChildComponents();++k){auto* b=rackPage.getChildComponent(k);if(b->isVisible())ok&=!a->getBounds().intersects(b->getBounds());}}
    auto img=createComponentSnapshot(getLocalBounds(),true,float(width)/1200.f);juce::FileOutputStream stream(dir.getChildFile("studio-fx-"+juce::String(width)+"-types-"+juce::String(group*4+1)+(detailMode?"-plus":"")+".png"));juce::PNGImageFormat png;ok&=stream.openedOk()&&png.writeImageToStream(img,stream);}
   }
   for(int j=0;j<4;++j){p.state.getParameter(fxid(rack,j,"type"))->setValueNotifyingHost(savedType[j]);p.state.getParameter(fxid(rack,j,"enabled"))->setValueNotifyingHost(savedEnabled[j]);}bindRack();
   juce::Logger::writeToLog(ok?"Studio 100 FX face layout QA passed":"Studio FX face layout QA FAILED");ok&=precedingOk;
  }
  module=0;bindModule();showPage(0);return ok;
 }
};
