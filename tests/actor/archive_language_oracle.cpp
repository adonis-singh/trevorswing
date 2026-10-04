// Intact30750c0/3075110 and295dae0's two-call prefix versus installed runtime languages.
#include "msm2/archive_language.h"
#include "msm2/ddl_source.h"
#include "msm2/installed_image.h"
#include "msm2_settings_host.h"
#include "msm2_settings.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
uint64_t checks=0,aliases=0,parents=0,retained=0;
void Require(bool condition,const char* name){++checks;if(!condition)throw std::runtime_error(name);}
uint64_t Random(){static uint64_t state=0x4c616e6775616765ull;state^=state<<13;state^=state>>7;state^=state<<17;return state;}
void Dirty(void* pointer,size_t size){auto* p=static_cast<uint8_t*>(pointer);for(size_t i=0;i<size;++i)p[i]=Random();}
uint64_t Hash(const uint8_t* p,size_t size){uint64_t h=14695981039346656037ull;for(size_t i=0;i<size;++i)h=(h^p[i])*1099511628211ull;return h;}
void Guard(const ts::PeImage& exe){
 Require(Hash(exe.at(0x30750c0),61)==0x8356b627dd1c7357ull,"secondary setter source changed");
 Require(Hash(exe.at(0x3075110),61)==0x16ed7432e781385bull,"primary setter source changed");
 Require(Hash(exe.at(0x295dae0),0x34)==0xb069371ab05cc200ull,"manager language prefix source changed");
}
}
int main(){
 try{
  const std::string gameDir=std::string(std::getenv("HOME"))+"/Games/MSM2";
  auto exe=ts::PeImage::load(gameDir+"/Spider-Man2.exe");Guard(exe);
  const auto secondary=reinterpret_cast<void(MSABI*)(int32_t)>(exe.at(0x30750c0));
  const auto primary=reinterpret_cast<void(MSABI*)(int32_t)>(exe.at(0x3075110));
  const auto manager=reinterpret_cast<void(MSABI*)(uint32_t)>(exe.at(0x295dae0));
  // Only the boundary after both original calls jumps to the original epilogue.
  const auto boundary=exe.at(0x295db14);std::array<uint8_t,5> boundaryBytes;
  std::memcpy(boundaryBytes.data(),boundary,boundaryBytes.size());boundary[0]=0xe9;
  Write<int32_t>(boundary+1,0x295defc-0x295db19);
  const auto global=exe.at(0xa0160c0),table=exe.at(0x8377a50),tableRegion=table-128;
  std::array<uint8_t,512> originalTable;std::memcpy(originalTable.data(),table,originalTable.size());
  std::array<uint8_t,256> originalRegion;std::memcpy(originalRegion.data(),tableRegion,originalRegion.size());
  std::array<uint8_t,32> originalGlobals;std::memcpy(originalGlobals.data(),global,originalGlobals.size());
  const uint64_t coldLocalized=exe.ref<uint64_t>(0xbd0ef80);
  auto& settings=*reinterpret_cast<msm2::settings::AssetManagerSettings*>(exe.at(0xc143090));
  msm2::assets::ArchiveLanguageWrites writes{reinterpret_cast<char*>(global+16),exe.ref<int32_t>(0xa0160d8),exe.ref<int32_t>(0xa0160d4)};
  std::array<std::array<uint8_t,32>,16> strings;
  for(unsigned trial=0;trial<60000;++trial){
   Dirty(global,32);Dirty(tableRegion,256);Dirty(settings.b,sizeof settings.b);
   for(auto& string:strings)Dirty(string.data(),string.size());
   const unsigned alias=trial%13;
   for(int32_t index=-8;index<8;++index){
    const char* source=alias?reinterpret_cast<const char*>(global+12+alias):reinterpret_cast<const char*>(strings[index+8].data());
    Write(table+int64_t(index)*16,source);
   }
   const int32_t a=int32_t(Random()%16)-8,b=int32_t(Random()%16)-8;
   Write(settings.b+0x128,a);Write(settings.b+0x12c,b);
   std::array<uint8_t,32> before,expected;std::memcpy(before.data(),global,32);
   std::array<uint8_t,256> tableBefore;std::memcpy(tableBefore.data(),tableRegion,256);
   const auto stringsBefore=strings;const auto settingsBefore=settings;
   const unsigned family=trial%3;
   if(family==0)secondary(a);else if(family==1)primary(b);else {manager(0);++parents;}
   std::memcpy(expected.data(),global,32);std::memcpy(global,before.data(),32);
   if(family==0)msm2::assets::SetSecondaryArchiveLanguage(a,table,writes);
   else if(family==1)msm2::assets::SetPrimaryArchiveLanguage(b,table,writes);
   else msm2::assets::InitializeArchiveLanguages(settings,table,writes);
   Require(!std::memcmp(global,expected.data(),32),"whole retained language globals differ");
   Require(!std::memcmp(tableRegion,tableBefore.data(),256),"setter changed pointer-table padding");
   Require(strings==stringsBefore,"setter changed source strings");
   Require(!std::memcmp(&settings,&settingsBefore,sizeof settings),"setter changed authored settings");
   if(alias)++aliases;
  }
  std::memcpy(tableRegion,originalRegion.data(),originalRegion.size());std::memcpy(table,originalTable.data(),originalTable.size());
  std::memcpy(global,originalGlobals.data(),originalGlobals.size());
  tse::Msm2SettingsHost host(gameDir);Require(host.initializeSettings(),host.settings().parseFailure().c_str());
  const auto authored=host.settings().assetManager();
  msm2::assets::ArchiveLanguages languages(host.image());
  bool blocked=false;try{(void)languages.state();}catch(const std::logic_error&){blocked=true;}Require(blocked,"cold state was exposed before authored startup");
  blocked=false;try{(void)languages.tag();}catch(const std::logic_error&){blocked=true;}Require(blocked,"cold tag was exposed before authored startup");
  // Count is independently read from the original shared Audio/Text enum.
  const auto metadata=exe.at(0x9ffca60);
  const auto offsets=Read<const uint32_t*>(metadata+0x88);const auto descriptors=Read<const uint8_t*>(metadata+0x50);
  int32_t count=0;
  for(uint32_t i=0;i<Read<uint16_t>(metadata+0x18);++i)if(offsets[i]==0x128){
   const auto indirect=Read<const uint8_t*>(descriptors+i*8);const auto descriptor=Read<const uint8_t*>(indirect);count=Read<int32_t>(descriptor+12);
  }
  Require(count>0,"actual language enum absent");
  for(int32_t a=0;a<count;++a)for(int32_t b=0;b<count;++b){
   auto configured=authored;Write(configured.b+0x128,a);Write(configured.b+0x12c,b);settings=configured;
   manager(0);languages.initialize(configured);const auto state=languages.state();const auto tag=languages.tag();
   Require(state.secondary==exe.ref<int32_t>(0xa0160d4),"installed secondary table differs");
   Require(state.primary==exe.ref<int32_t>(0xa0160d8),"installed primary table differs");
   Require(!std::memcmp(tag.data(),exe.at(0xa0160d0),4),"installed tag bytes differ");
   Require(state.localizedAsset==coldLocalized,"localized asset was replaced by locale producer");
   Require(!std::memcmp(&configured,&settings,sizeof settings),"installed prefix changed settings");
   ++retained;
  }
  settings=authored;manager(0);languages.initialize(authored);const auto state=languages.state();
  Require(state.secondary==Read<int32_t>(authored.b+0x128) && state.primary==Read<int32_t>(authored.b+0x12c),"whole-text authored indices differ");
  Require(!std::memcmp(languages.tag().data(),exe.at(0xa0160d0),4),"whole-text manager tag differs");
  const int32_t* primaryRef=&state.primary;const int32_t* secondaryRef=&state.secondary;
  auto changed=authored;Write<int32_t>(changed.b+0x128,(state.secondary+1)%count);Write<int32_t>(changed.b+0x12c,(state.primary+2)%count);
  languages.initialize(changed);Require(&languages.state().primary==primaryRef && &languages.state().secondary==secondaryRef,"language state reference lifetime changed");
  Require(state.secondary==Read<int32_t>(changed.b+0x128) && state.primary==Read<int32_t>(changed.b+0x12c),"borrowed language state did not observe reinitialization");
  for(int32_t invalid:{-1,count}){auto bad=authored;Write(bad.b+0x128,invalid);blocked=false;try{languages.initialize(bad);}catch(const std::runtime_error&){blocked=true;}Require(blocked,"unowned language index did not stop");}
  Guard(exe);std::memcpy(boundary,boundaryBytes.data(),boundaryBytes.size());
  std::printf("Archive language: 60000 controlled roots/%llu checks0; aliases%llu manager-prefix%llu installed-pairs%llu authoredAudio%d/Text%d/tag%.3s, localized source separate; original setters/prefix intact\n",(unsigned long long)checks,(unsigned long long)aliases,(unsigned long long)parents,(unsigned long long)retained,Read<int32_t>(authored.b+0x128),Read<int32_t>(authored.b+0x12c),exe.at(0xa0160d0));
  return 0;
 }catch(const std::exception& error){std::fprintf(stderr,"archive language: %s\n",error.what());return 1;}
}
