// Authored Sound/Dialog binding vs original DDL hash reader309f690 and enum descriptor832d5b0.
#include "msm2/animgraph.h"
#include "msm2/sound_event.h"
#include "oracle.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <stdexcept>

#define MSABI __attribute__((ms_abi))
using namespace msm2;
namespace {
size_t checks=0,bad=0;
void Check(bool good,const char* label) { ++checks;if(!good&&bad++<8)std::printf("%s differs\n",label); }
struct NativeReader { const uint8_t* position;uint64_t reserved=0;uint8_t flags=0; };
using HashReader=MSABI void (*)(NativeReader*,uint32_t*,const void*);
using EnumReader=MSABI int32_t (*)(const void*,uint32_t);
HashReader hashReader;
EnumReader enumReader;
const void* descriptor;
uint32_t NativeHash(const assets::ConfigNode& node) {
  std::vector<uint8_t> bytes;
  const auto word=[&](uint32_t value) { for(unsigned i=0;i<4;++i)bytes.push_back(uint8_t(value>>(8*i))); };
  if(node.kind==assets::ConfigNode::Kind::String) {
    word(uint32_t(node.text.size()));word(node.stringHash);word(0x27482358);word(0x62417593);
    bytes.insert(bytes.end(),node.text.begin(),node.text.end());bytes.push_back(0);
    while(bytes.size()%4)bytes.push_back(0x61);
  } else word(uint32_t(node.bits));
  NativeReader reader{bytes.data()};std::array<uint8_t,8> field{};field[4]=0x10;field[7]=node.type;
  uint32_t hash=0x7183a296;hashReader(&reader,&hash,field.data());
  Check(reader.position==bytes.data()+bytes.size(),"original scalar reader consumption");
  return hash;
}
void Compare(const assets::AnimEvent& event) {
  const auto bound=audio::BindAuthoredSoundEvent(event);
  const bool sound=event.type==0x3609711f||event.type==0xb3badb74;
  Check(bool(bound)==sound,"native Sound/Dialog type gate");
  if(!sound)return;
  const auto* action=event.payload.find("Action"),*locator=event.payload.find("TriggerLocator");
  const auto* id=event.payload.find("SoundEventId"),*npc=event.payload.find("UseNpcVersion");
  const auto* initiator=event.payload.find("EventInitiator");
  const uint32_t nativeAction=action?uint32_t(enumReader(descriptor,NativeHash(*action))):0;
  const uint32_t nativeLocator=locator?NativeHash(*locator):0;
  Check(bound->action==nativeAction&&bound->locator==nativeLocator,"original enum/hash binding");
  Check(bound->id==(id?uint32_t(id->bits):0)&&bound->useNpcVersion==(npc?npc->bits!=0:false),"authored id/npc/defaults");
  Check(bound->kind==(event.type==0xb3badb74?audio::SourceEventKind::Dialog:audio::SourceEventKind::Sound),"source event kind");
  Check(initiator?bound->initiator==initiator->text.c_str():!std::strcmp(bound->initiator,""),"borrowed initiator/default");
  Check(locator?bound->locatorName==locator->text.c_str():!std::strcmp(bound->locatorName,""),"borrowed locator/default");
}
assets::ConfigNode Number(uint64_t value,uint8_t type=2) {
  assets::ConfigNode n;n.kind=assets::ConfigNode::Kind::Number;n.number=double(value);n.bits=value;n.type=type;return n;
}
assets::ConfigNode Text(std::string value,uint32_t hash) {
  assets::ConfigNode n;n.kind=assets::ConfigNode::Kind::String;n.text=std::move(value);n.stringHash=hash;n.type=0x0a;return n;
}
void Add(assets::AnimEvent& event,const char* name,assets::ConfigNode node) {
  event.payload.names.push_back(name);event.payload.items.push_back(std::move(node));
}
void Installed(const assets::Archives& archives,const std::string& directory,const std::string& hero,size_t expected) {
  auto data=animgraph::Data::Load(directory+"/"+hero+".tsag");pose::Rig rig(archives.Extract(animgraph::HeroModel(hero)));
  const auto sets=animgraph::Animsets(archives,hero);animgraph::Clips clips(archives,sets,rig);
  size_t sounds=0,nonzero=0,stops=0,locators=0;
  for(const auto& [key,clip]:data->clips) {
    (void)key;if(clip.kind!=animgraph::ClipDef::Clip)continue;
    for(const auto& event:clips.Events(clip))if(event.authored) {
      Compare(*event.authored);
      if(const auto bound=audio::BindAuthoredSoundEvent(*event.authored)) {
        ++sounds;nonzero+=bound->id!=0;stops+=bound->action==3;locators+=bound->locator!=0;
      }
    }
  }
  Check(sounds==expected,"complete installed hero sound count");
  std::printf("%s authored binding:%zu sounds/%zu nonzero ids/%zu stops/%zu locators\n",hero.c_str(),sounds,nonzero,stops,locators);
}
}
int main(int argc,char** argv) {
  try {
    auto& o=ts::Oracle::get();
    hashReader=o.fn<HashReader>(0x309f690);enumReader=o.fn<EnumReader>(0x30bcfd0);
    descriptor=reinterpret_cast<const void*>(o.exe.base+0x832d5b0);
    constexpr uint32_t hashes[]={0x87e724f8,0x9d933326,0xbe3f2db4,0x6038ecf4};
    for(unsigned i=0;i<4;++i)Check(enumReader(descriptor,hashes[i])==int32_t(i),"compiled action descriptor");
    std::mt19937 rng(0x30c91f0);
    for(unsigned n=0;n<50000;++n) {
      assets::AnimEvent event{};event.type=n%11==0?0xf786c9b6:n%7==0?0xb3badb74:0x3609711f;
      event.payload.kind=assets::ConfigNode::Kind::Object;
      if(rng()%3)Add(event,"SoundEventId",Number(n%13==0?0:rng()));
      if(rng()%3)Add(event,"UseNpcVersion",Number(rng()%2,0x0f));
      if(rng()%3)Add(event,"SoundEventName",Text("not an id lookup",rng()));
      if(rng()%3)Add(event,"EventInitiator",Text(n%5==0?"":"Initiator",rng()));
      if(rng()%3)Add(event,"TriggerLocator",Text(n%3==0?"":"Locator with unrelated stored hash",rng()));
      if(rng()%3) {
        const uint32_t hash=n%17==0?0:rng()%3?hashes[rng()%4]:rng();
        //Text deliberately contradicts the stored hash; numeric values are hashes too, not enum indices.
        Add(event,"Action",rng()%2?Text("kSoundEventActionPlay",hash):Number(hash));
      }
      Compare(event);
    }
    if(argc==2) {
      assets::Archives archives(std::string(std::getenv("HOME"))+"/Games/MSM2");
      Installed(archives,argv[1],"peter",8891);Installed(archives,argv[1],"miles",10569);
    }
    std::printf("authored sound50000 scalar cases+installed/%zu checks/%zu differences\n",checks,bad);
    return bad?1:0;
  } catch(const std::exception& e) { std::fprintf(stderr,"authored sound FAIL:%s\n",e.what());return 1; }
}
