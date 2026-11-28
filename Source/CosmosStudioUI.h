// Original Liberty interface, using the existing APVTS and engine.
// Included inside Plugin.cpp's anonymous namespace, after the existing components.
class StudioShell final : public juce::Component, private juce::ListBoxModel {
 using SA=State::SliderAttachment;using CA=State::ComboBoxAttachment;using BA=State::ButtonAttachment;
 static juce::Colour bg(){return juce::Colour(0xff15171e);}
 static juce::Colour card(){return juce::Colour(0xff30343f);}
 static juce::Colour accent(){return juce::Colour(0xff55cce8);}
 static juce::String letter(int k){return juce::String::charToString(juce::juce_wchar('A'+k));}
 Processor& p;
 juce::Component mainPage,layerPage,rackPage;
 juce::Label patchName;juce::TextEditor query;juce::ComboBox library,category;juce::ListBox list;
 juce::TextButton previous{"<"},next{">"},expert{"ÉDITION AVANCÉE"};
 std::array<juce::TextButton,7> nav;
 juce::Slider master;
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
 WavePreview sourcePreview;juce::Label sourceName;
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
  juce::ComboBox type;
  std::array<juce::Slider,4> knobs;
  juce::TextButton edit{"ÉDITER"},up{"▲"},down{"▼"};
  std::unique_ptr<BA> enabled;
  std::unique_ptr<CA> typeAtt;
  std::array<std::unique_ptr<SA>,4> att;
 };
 std::array<RackRow,4> rows;
 std::array<juce::TextButton,5> rackButtons;
 std::array<juce::TextButton,2> bankButtons;
 juce::ToggleButton parallel{"Parallèle"};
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
   if((collection<=1||collection==group)&&(cat<=1||c==cat-2)&&presetName(i).containsIgnoreCase(q))visible.push_back(i);
  }
  list.updateContent();list.deselectAllRows();selecting=false;shownProgram=-1;syncPreset();
 }
 void syncPreset(){
  const int program=p.getCurrentProgram();if(program==shownProgram)return;shownProgram=program;
  patchName.setText(p.getProgramName(program),juce::dontSendNotification);selecting=true;
  auto it=std::find(visible.begin(),visible.end(),program);
  if(it!=visible.end())list.selectRow(int(it-visible.begin()),true,true);else list.deselectAllRows();selecting=false;
 }
 int getNumRows()override{return int(visible.size());}
 void paintListBoxItem(int row,juce::Graphics& g,int w,int h,bool selected)override{
  if(row<0||row>=int(visible.size()))return;g.fillAll(selected?juce::Colour(0xff344b80):row%2?juce::Colour(0xff1d2027):juce::Colour(0xff20232a));
  if(selected){g.setColour(accent());g.fillRect(0,0,3,h);}g.setColour(juce::Colour(0xffe2e5ed));g.setFont(13.5f);g.drawFittedText(presetName(visible[size_t(row)]),9,0,w-15,h,juce::Justification::centredLeft,1);
 }
 void selectedRowsChanged(int row)override{if(!selecting&&row>=0&&row<int(visible.size())){p.setCurrentProgram(visible[size_t(row)]);shownProgram=-1;syncPreset();}}
 void step(int delta){if(visible.empty())return;int row=list.getSelectedRow();row=std::clamp(row<0?0:row+delta,0,int(visible.size())-1);list.selectRow(row); }
 void bindLayer(){
  layerEnable.reset();filterAtt.reset();for(auto& a:layerAtt)a.reset();for(auto& a:adsrAtt)a.reset();
  layerEnable=std::make_unique<BA>(p.state,id(layer,"enabled"),layerOn);
  filterAtt=std::make_unique<CA>(p.state,id(layer,"fModel"),filterBox);
  const char* lk[]={"tune","gain","pan","cutoff","fRes","fDrive","fKey"};for(int j=0;j<7;++j)layerAtt[j]=std::make_unique<SA>(p.state,id(layer,lk[j]),layerKnob[j]);
  for(int j=0;j<4;++j)adsrAtt[j]=std::make_unique<SA>(p.state,id(layer,keys[j+4]),adsr[j]);
  bindOsc();
 }
 void bindOsc(){
  modeAtt.reset();waveAtt.reset();syncAtt.reset();ringAtt.reset();for(auto& a:oscAtt)a.reset();
  modeAtt=std::make_unique<CA>(p.state,oid(layer,osc,"mode"),oscModeBox);
  waveAtt=std::make_unique<CA>(p.state,osc==0?id(layer,"wave"):oid(layer,osc,"wave"),oscWaveBox);
  syncAtt=std::make_unique<BA>(p.state,oid(layer,osc,"sync"),hardSync);ringAtt=std::make_unique<BA>(p.state,oid(layer,osc,"ring"),ringMod);
  const char* k[]={"level","unison","detune","morph"};for(int j=0;j<4;++j)oscAtt[j]=std::make_unique<SA>(p.state,oid(layer,osc,k[j]),oscKnob[j]);
  for(int j=0;j<5;++j)oscButtons[j].setToggleState(j==osc,juce::dontSendNotification);
 }
 void bindLfo(){
  lfoShapeAtt.reset();lfoDestAtt.reset();lfoLayerAtt.reset();for(auto& a:lfoAtt)a.reset();
  lfoShapeAtt=std::make_unique<CA>(p.state,lid(lfo,"shape"),lfoShapeBox);
  lfoDestAtt=std::make_unique<CA>(p.state,lid(lfo,"destination"),lfoDestBox);
  lfoLayerAtt=std::make_unique<CA>(p.state,lid(lfo,"layer"),lfoLayerBox);
  lfoAtt[0]=std::make_unique<SA>(p.state,lid(lfo,"rate"),lfoKnob[0]);lfoAtt[1]=std::make_unique<SA>(p.state,lid(lfo,"depth"),lfoKnob[1]);
  for(int j=0;j<8;++j)lfoButtons[j].setToggleState(j==lfo,juce::dontSendNotification);
 }
 void bindRack(){
  parallelAtt.reset();parallelAtt=std::make_unique<BA>(p.state,fxroute(rack),parallel);
  for(int j=0;j<5;++j)rackButtons[j].setToggleState(j==rack,juce::dontSendNotification);
  for(int j=0;j<2;++j)bankButtons[j].setToggleState(j==bank,juce::dontSendNotification);
  for(int j=0;j<4;++j){auto& r=rows[j];const int slot=bank*4+j;
   r.enabled.reset();r.typeAtt.reset();for(auto& a:r.att)a.reset();
   r.typeAtt=std::make_unique<CA>(p.state,fxid(rack,slot,"type"),r.type);
   r.enabled=std::make_unique<BA>(p.state,fxid(rack,slot,"enabled"),r.active);
   const char* k[]={"mix","a","b","output"};for(int m=0;m<4;++m)r.att[m]=std::make_unique<SA>(p.state,fxid(rack,slot,k[m]),r.knobs[m]);
   r.up.setEnabled(slot>0);r.down.setEnabled(slot<7);
  }
  repaint();
 }
 void paintMain(juce::Graphics& g){
  textAt(g,"TABLEAU DE BORD",280,164,896,28,18.f,accent());
  for(int k=0;k<4;++k){int x=280+224*k;frame(g,{float(x),203.f,216.f,479.f},"COUCHE "+letter(k));
   textAt(g,"NIVEAU",x+10,272,196,19);textAt(g,"PAN",x+8,483,100,19);textAt(g,"FILTRE",x+108,483,100,19);
   textAt(g,"ATTAQUE",x+8,571,100,19);textAt(g,"RELÂCH.",x+108,571,100,19);
  }
 }
 void paintLayer(juce::Graphics& g){
  frame(g,{280,203,238,479},"MODULATION / LFO");
  frame(g,{526,203,352,479},"OSCILLATEUR  •  COUCHE "+letter(layer),juce::Colour(0xff242730));
  frame(g,{886,203,302,236},"FILTRE");
  frame(g,{886,447,302,235},"ENVELOPPE AMP");
  textAt(g,"FORME",288,277,222,16);textAt(g,"DESTINATION",288,331,222,16);textAt(g,"COUCHE CIBLE",288,385,222,16);
  textAt(g,"VITESSE",290,455,106,18);textAt(g,"PROFONDEUR",402,455,106,18);
  textAt(g,"ACCORDAGE",288,562,72,16);textAt(g,"VOLUME",362,562,72,16);textAt(g,"PAN",436,562,72,16);
  const char* on[]={"NIVEAU","UNISSON","DISPERSION","MORPH"};for(int j=0;j<4;++j)textAt(g,on[j],532+85*j,509,83,18);
  const char* fn[]={"CUTOFF","RÉSONANCE","SATURATION","CLAVIER"};for(int j=0;j<4;++j)textAt(g,fn[j],892+73*j,293,72,18,11.f);
  const char* en[]={"A","D","S","R"};for(int j=0;j<4;++j)textAt(g,en[j],894+73*j,485,68,18);
 }
 void paintRack(juce::Graphics& g){
  textAt(g,"RACKS D'EFFETS  /  "+(rack==4?juce::String("MASTER"):letter(rack)),280,164,896,28,18.f,accent());
  for(int j=0;j<4;++j){int y=240+j*110;int slot=bank*4+j;int type=int(p.fxParams[rack][slot][0]->load());
   juce::Colour colour=type>=79?juce::Colour(0xff30354f):type>=64?juce::Colour(0xff293c42):type>=49?juce::Colour(0xff343c50):type>=19&&type<29?juce::Colour(0xff45322b):juce::Colour(0xff34363d);
   frame(g,{280.f,float(y),908.f,102.f},{},colour);
   g.setGradientFill(juce::ColourGradient(juce::Colour(0xffb2b7c2),280.f,float(y),juce::Colour(0xff515966),280.f,float(y+102),false));g.fillRoundedRectangle(287.f,float(y+6),42.f,90.f,4.f);
   textAt(g,juce::String(slot+1),289,y+33,38,30,20.f,juce::Colour(0xff171b23));
   juce::String a="A",b="B";if(type>=79){a=juce::String::fromUTF8(cosmos::creativeA[type-79]);b=juce::String::fromUTF8(cosmos::creativeB[type-79]);}juce::String k[]={"MIX",a,b,"SORTIE"};for(int m=0;m<4;++m)textAt(g,k[m],629+94*m,y+7,91,16);
  }
 }
public:
 std::function<void(int,int,int)> openAdvanced; // page: 0 layer,1 oscillator,2 grains,3 filters,4 matrix,5 envelopes,6 FX,7 NEXUS
 std::function<void(int,int)> importAudio;
 explicit StudioShell(Processor& processor):p(processor){
  addAndMakeVisible(mainPage);addAndMakeVisible(layerPage);addAndMakeVisible(rackPage);
  box(*this,library,{"Toutes les collections","Synthèse","Granulaire","Filtres","Mutations"});library.setSelectedId(1,juce::dontSendNotification);
  juce::StringArray cats{"Toutes les catégories"};for(auto* name:categories)cats.add(name);
  box(*this,category,cats);category.setSelectedId(1,juce::dontSendNotification);
  query.setTextToShowWhenEmpty("Rechercher un son…",juce::Colour(0xffa0a8bb));addAndMakeVisible(query);
  query.onTextChange=[this]{refreshList();};library.onChange=[this]{refreshList();};category.onChange=[this]{refreshList();};
  list.setModel(this);list.setRowHeight(25);addAndMakeVisible(list);
  patchName.setJustificationType(juce::Justification::centred);patchName.setColour(juce::Label::textColourId,accent());patchName.setFont(juce::Font(juce::FontOptions(19.f)));addAndMakeVisible(patchName);
  button(*this,previous,"<",[this]{step(-1);});button(*this,next,">",[this]{step(1);});
  button(*this,expert,"AVANCÉ",[this]{if(openAdvanced)openAdvanced(page==2?6:page==1?0:7,page==2?rack:layer,page==2?bank*4:osc);});
  knob(*this,master);masterAtt=std::make_unique<SA>(p.state,"master",master);
  const char* titles[]={"NEXUS","MAIN","A","B","C","D","FX"};
  for(int j=0;j<7;++j)button(*this,nav[j],titles[j],[this,j]{if(j==0){if(openAdvanced)openAdvanced(7,layer,0);}else if(j==1)showPage(0);else if(j==6)showPage(2);else{layer=j-2;osc=0;bindLayer();showPage(1);}});
  for(int k=0;k<4;++k){footerGain[k].setSliderStyle(juce::Slider::LinearHorizontal);footerGain[k].setTextBoxStyle(juce::Slider::NoTextBox,false,0,0);footerGain[k].setTooltip("Niveau de la couche "+letter(k));addAndMakeVisible(footerGain[k]);footerAtt[k]=std::make_unique<SA>(p.state,id(k,"gain"),footerGain[k]);button(*this,footerLayer[k],letter(k),[this,k]{layer=k;osc=0;bindLayer();showPage(1);});}
  for(int k=0;k<4;++k){auto& s=strips[k];add(mainPage,s.active);s.enable=std::make_unique<BA>(p.state,id(k,"enabled"),s.active);button(mainPage,s.edit,"ÉDITER "+letter(k),[this,k]{layer=k;osc=0;bindLayer();showPage(1);});
   const char* sk[]={"gain","pan","cutoff","attack","release"};for(int j=0;j<5;++j){knob(mainPage,s.value[j],j==0);s.att[j]=std::make_unique<SA>(p.state,id(k,sk[j]),s.value[j]);}
  }
  add(layerPage,layerOn);add(layerPage,hardSync);add(layerPage,ringMod);
  box(layerPage,oscModeBox,{"Analogique","Wavetable HD","FM / PM","AM","Sample","Granulaire"});box(layerPage,oscWaveBox,{"Sinus","Dent de scie","Carrée","Triangle"});box(layerPage,filterBox,filterNames);
  box(layerPage,lfoShapeBox,lfoShapes);box(layerPage,lfoDestBox,lfoDest);box(layerPage,lfoLayerBox,lfoLayers);
  for(int j=0;j<5;++j)button(layerPage,oscButtons[j],"OSC "+juce::String(j+1),[this,j]{osc=j;bindOsc();});
  for(int j=0;j<8;++j)button(layerPage,lfoButtons[j],juce::String(j+1),[this,j]{lfo=j;bindLfo();});
  for(auto& s:layerKnob)knob(layerPage,s);for(auto& s:adsr)knob(layerPage,s,true);for(auto& s:oscKnob)knob(layerPage,s);for(auto& s:lfoKnob)knob(layerPage,s);
  add(layerPage,sourcePreview);sourceName.setJustificationType(juce::Justification::centred);sourceName.setColour(juce::Label::textColourId,accent());add(layerPage,sourceName);
  button(layerPage,sampleImport,"IMPORT AUDIO",[this]{if(importAudio)importAudio(layer,osc);});
  button(layerPage,oscDetail,"OSC +",[this]{if(openAdvanced)openAdvanced(1,layer,osc);});
  button(layerPage,grainDetail,"GRAINS +",[this]{if(openAdvanced)openAdvanced(2,layer,osc);});
  button(layerPage,filterDetail,"FILTRES +",[this]{if(openAdvanced)openAdvanced(3,layer,osc);});
  button(layerPage,modDetail,"MATRICE +",[this]{if(openAdvanced)openAdvanced(4,layer,osc);});
  button(layerPage,envDetail,"ENV +",[this]{if(openAdvanced)openAdvanced(5,layer,osc);});
  for(int j=0;j<5;++j)button(rackPage,rackButtons[j],j==4?juce::String("MASTER"):letter(j),[this,j]{rack=j;bindRack();});
  for(int j=0;j<2;++j)button(rackPage,bankButtons[j],j==0?"1 – 4":"5 – 8",[this,j]{bank=j;bindRack();});
  add(rackPage,parallel);
  for(int j=0;j<4;++j){auto& r=rows[j];box(rackPage,r.type,fxNames);add(rackPage,r.active);for(auto& s:r.knobs)knob(rackPage,s);
   button(rackPage,r.edit,"ÉDITER",[this,j]{if(openAdvanced)openAdvanced(6,rack,bank*4+j);});
   button(rackPage,r.up,"▲",[this,j]{int slot=bank*4+j;if(slot>0){p.swapFX(rack,slot,slot-1);bindRack();}});
   button(rackPage,r.down,"▼",[this,j]{int slot=bank*4+j;if(slot<7){p.swapFX(rack,slot,slot+1);bindRack();}});
  }
  bindLayer();bindLfo();bindRack();refreshList();showPage(0);
 }
 ~StudioShell()override{list.setModel(nullptr);}
 void showPage(int which){page=which;mainPage.setVisible(which==0);layerPage.setVisible(which==1);rackPage.setVisible(which==2);for(int j=0;j<7;++j)nav[j].setToggleState(j==(which==0?1:which==1?layer+2:6),juce::dontSendNotification);repaint();}
 void update(const cosmos::Patch& patch){
  syncPreset();
  if(page==1){const auto& l=patch.layer[layer];auto o=l.osc[osc];auto* sample=l.sample;
   if(o.mode==cosmos::OscMode::granular&&o.grain.source>0&&o.grain.source<=int(cosmos::factoryGrains().size()))sample=&cosmos::factoryGrains()[size_t(o.grain.source-1)];
   std::array<float,16> positions{};for(int i=0;i<16;++i)positions[i]=p.grainView[layer][osc][i].load(std::memory_order_relaxed);
   sourcePreview.update(o,sample,positions);
   juce::String title=oscModeBox.getText();if(o.mode==cosmos::OscMode::sample||o.mode==cosmos::OscMode::granular)title=o.grain.source&&o.mode==cosmos::OscMode::granular?juce::String("Source granulaire d'usine"):p.sampleName(layer);else if(o.mode==cosmos::OscMode::wavetable)title=o.tableSource==2?p.tableName(layer):juce::String("Wavetable • ")+oscWaveBox.getText();else title+=" • "+oscWaveBox.getText();sourceName.setText(title,juce::dontSendNotification);
  }
  if(page==2)repaint(280,240,908,444);
 }
 void paint(juce::Graphics& g)override{
  g.fillAll(bg());
  frame(g,{4,4,260,748},{},juce::Colour(0xff292c36));
  textAt(g,"BIBLIOTHÈQUE",16,10,236,32,17.f);textAt(g,"COLLECTION",14,47,236,18,11.f);textAt(g,"CATÉGORIE",14,99,236,18,11.f);
  // Original vector cosmic artwork, no third-party images.
  auto art=juce::Rectangle<float>(14,198,240,108);g.setGradientFill(juce::ColourGradient(juce::Colour(0xff253b6b),14,198,juce::Colour(0xff10121e),254,306,false));g.fillRoundedRectangle(art,4.f);
  for(int i=0;i<4;++i){g.setColour(accent().withAlpha(.08f+.035f*i));g.drawEllipse(art.getCentreX()-23-12*i,art.getCentreY()-23-12*i,46+24*i,46+24*i,1.f);}
  textAt(g,"DARK COSMOS",14,223,240,34,21.f);textAt(g,"370 PRESETS D'USINE",14,262,240,24,11.f,accent());
  g.setGradientFill(juce::ColourGradient(juce::Colour(0xff333d6b),272,4,juce::Colour(0xff242a4a),1196,155,false));g.fillRoundedRectangle(272,4,924,151,5);
  textAt(g,"LIBERTY MUSIC SOFTWARE",288,12,276,22,12.f,accent());
  textAt(g,"O M N I S C I E N C E",377,36,715,48,32.f);
  textAt(g,"HYBRID POWER SYNTHESIZER",285,87,220,18,11.f);
  textAt(g,"MASTER",1096,11,88,17,11.f);
  if(page==0)paintMain(g);else if(page==1){textAt(g,"COUCHE "+letter(layer)+"   /   SYNTHÈSE HYBRIDE",280,164,896,28,18.f,accent());paintLayer(g);}else paintRack(g);
  g.setColour(juce::Colour(0xff282e45));g.fillRoundedRectangle(272,695,924,57,4);
  textAt(g,"MIXAGE DES COUCHES",280,697,900,17,11.f,juce::Colour(0xffa8b6d0));
 }
 void resized()override{
  library.setBounds(14,67,240,30);category.setBounds(14,119,240,30);query.setBounds(14,157,240,30);list.setBounds(14,316,240,383);previous.setBounds(14,709,116,32);next.setBounds(138,709,116,32);
  patchName.setBounds(510,87,531,29);master.setBounds(1106,28,76,77);expert.setBounds(1060,118,124,29);
  for(int j=0;j<7;++j)nav[j].setBounds(280+j*110,118,105,29);
  for(int j=0;j<4;++j){footerLayer[j].setBounds(287+224*j,719,38,25);footerGain[j].setBounds(331+224*j,719,169,25);}
  for(auto* c:{&mainPage,&layerPage,&rackPage})c->setBounds(0,0,1200,760);
  // Page containers must not intercept the persistent header/browser.
  for(auto* c:{&mainPage,&layerPage,&rackPage})c->setInterceptsMouseClicks(false,true);
  for(int k=0;k<4;++k){int x=280+224*k;auto& s=strips[k];s.active.setBounds(x+10,233,92,29);s.edit.setBounds(x+105,233,102,29);s.value[0].setBounds(x+66,294,84,178);
   s.value[1].setBounds(x+15,504,86,63);s.value[2].setBounds(x+115,504,86,63);s.value[3].setBounds(x+15,592,86,76);s.value[4].setBounds(x+115,592,86,76);}
  layerOn.setBounds(280,166,80,25);
  for(int j=0;j<8;++j)lfoButtons[j].setBounds(289+27*j,240,25,27);
  lfoShapeBox.setBounds(289,295,220,29);lfoDestBox.setBounds(289,349,220,29);lfoLayerBox.setBounds(289,403,220,29);
  for(int j=0;j<2;++j)lfoKnob[j].setBounds(298+112*j,474,90,77);
  for(int j=0;j<3;++j)layerKnob[j].setBounds(289+74*j,579,70,68);
  modDetail.setBounds(289,651,220,25);
  for(int j=0;j<5;++j)oscButtons[j].setBounds(535+67*j,233,65,27);
  oscModeBox.setBounds(535,268,166,30);oscWaveBox.setBounds(706,268,162,30);sourcePreview.setBounds(535,305,333,139);
  sourceName.setBounds(535,449,333,21);sampleImport.setBounds(535,475,159,28);oscDetail.setBounds(699,475,169,28);
  for(int j=0;j<4;++j)oscKnob[j].setBounds(537+85*j,528,75,76);
  hardSync.setBounds(538,610,91,27);ringMod.setBounds(637,610,91,27);grainDetail.setBounds(535,645,333,28);
  filterBox.setBounds(894,241,286,36);for(int j=0;j<4;++j)layerKnob[j+3].setBounds(893+73*j,312,70,76);
  filterDetail.setBounds(894,398,286,28);for(int j=0;j<4;++j)adsr[j].setBounds(896+73*j,505,65,130);envDetail.setBounds(894,645,286,28);
  for(int j=0;j<5;++j)rackButtons[j].setBounds(280+113*j,203,108,28);
  for(int j=0;j<2;++j)bankButtons[j].setBounds(850+83*j,203,78,28);
  parallel.setBounds(1018,203,170,28);
  for(int j=0;j<4;++j){int y=240+j*110;auto& r=rows[j];r.type.setBounds(338,y+12,276,31);r.active.setBounds(338,y+52,83,31);r.edit.setBounds(426,y+52,188,31);
   for(int m=0;m<4;++m)r.knobs[m].setBounds(636+94*m,y+24,78,70);
   r.up.setBounds(1118,y+12,58,31);r.down.setBounds(1118,y+52,58,31);}
 }
 bool qualify(const juce::File& dir,int width){
  bool ok=true;for(int i=0;i<6;++i){if(i==0)showPage(0);else if(i==5){rack=4;bank=0;bindRack();showPage(2);}else{layer=i-1;osc=0;bindLayer();showPage(1);}
   auto* panel=page==0?&mainPage:page==1?&layerPage:&rackPage;
   for(int j=0;j<panel->getNumChildComponents();++j){auto* a=panel->getChildComponent(j);if(!a->isVisible())continue;ok&=panel->getLocalBounds().contains(a->getBounds());for(int k=j+1;k<panel->getNumChildComponents();++k){auto* b=panel->getChildComponent(k);if(b->isVisible()&&a->getBounds().intersects(b->getBounds())){ok=false;juce::Logger::writeToLog("Studio layout overlap: "+juce::String(i)+" "+a->getBounds().toString()+" / "+b->getBounds().toString());}}}
   for(int j=0;j<getNumChildComponents();++j){auto* a=getChildComponent(j);if(!a->isVisible()||a==&mainPage||a==&layerPage||a==&rackPage)continue;ok&=getLocalBounds().contains(a->getBounds());for(int k=j+1;k<getNumChildComponents();++k){auto* b=getChildComponent(k);if(!b->isVisible()||b==&mainPage||b==&layerPage||b==&rackPage)continue;ok&=!a->getBounds().intersects(b->getBounds());}for(int k=0;k<panel->getNumChildComponents();++k){auto* b=panel->getChildComponent(k);if(b->isVisible())ok&=!a->getBounds().intersects(b->getBounds());}}
   auto img=createComponentSnapshot(getLocalBounds(),true,float(width)/1200.f);juce::FileOutputStream stream(dir.getChildFile("studio-"+juce::String(width)+"-page-"+juce::String(i)+".png"));juce::PNGImageFormat png;ok&=stream.openedOk()&&png.writeImageToStream(img,stream);
  }showPage(0);return ok;
 }
};
