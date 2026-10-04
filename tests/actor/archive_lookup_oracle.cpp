// Intact archive availability/lookup/search parents on controlled and installed TOC tables.
#include "msm2/archive_lookup.h"
#include "msm2/assets.h"
#include "msm2/actor.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p){T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value){std::memcpy(p,&value,sizeof value);}
uint64_t checks=0,positive=0,absent=0;
void Require(bool value,const char* label){++checks;if(!value)throw std::runtime_error(label);}
struct Errors final:msm2::assets::ArchiveLookupServices {
 [[noreturn]] void DivisionFault() override {throw std::runtime_error("native archive constant stride divided by zero");}
} errors;
uint64_t Random(){static uint64_t state=0xcf21387247f208a3ull;state^=state<<13;state^=state>>7;state^=state<<17;return state;}
uint64_t Hash(const uint8_t* p,uint32_t size){uint64_t result=14695981039346656037ull;for(uint32_t i=0;i<size;++i)result=(result^p[i])*1099511628211ull;return result;}
void Guard(const ts::PeImage& exe,uint32_t start,uint32_t bytes,uint64_t expected){Require(Hash(exe.at(start),bytes)==expected,"original archive parent source changed");}
struct View {
 alignas(8) std::array<uint8_t,0x48> fileSystem{};
 msm2::assets::ArchiveLookupTable table;
 explicit View(msm2::assets::ArchiveLookupTable input):table(input){
  Write(fileSystem.data()+0x18,table.spans);Write(fileSystem.data()+0x20,table.ids);Write(fileSystem.data()+0x38,table.entries);
 }
};
}
int main(){
 try{
  const char* home=std::getenv("HOME");Require(home,"installed data HOME");const std::string dir=std::string(home)+"/Games/MSM2";
  auto exe=ts::PeImage::load(dir+"/Spider-Man2.exe");
  Guard(exe,0x2a43bb0,0xc5,0x6dd1eb27386ff337ull);Guard(exe,0x2a40e10,0x63,0x279fad60c2381d00ull);
  Guard(exe,0x3074cb0,7,0x6ddad31f7f223664ull);Guard(exe,0x3074690,7,0x42e1a960defcf86aull);
  Guard(exe,0x308dd70,0x99,0x1a899f25ac5e80b8ull);
  const int32_t installedPrimary=exe.ref<int32_t>(0xa0160d8),installedSecondary=exe.ref<int32_t>(0xa0160d4);
  const uint64_t installedLocalized=exe.ref<uint64_t>(0xbd0ef80);
  const auto nativeFind=reinterpret_cast<const void*(MSABI*)(void*,uint64_t,int32_t,int32_t)>(exe.at(0x2a40e10));
  const auto nativeCanLoad=reinterpret_cast<bool(MSABI*)(void*,uint64_t,int32_t)>(exe.at(0x2a43bb0));
  int32_t primary=0,secondary=0;uint64_t localized=0;
  msm2::assets::ArchiveLanguageState languages{primary,secondary,localized};
  auto compare=[&](View& view,uint64_t id,int32_t flags){
   exe.ref<int32_t>(0xa0160d8)=primary;exe.ref<int32_t>(0xa0160d4)=secondary;exe.ref<uint64_t>(0xbd0ef80)=localized;
   const auto before=view.fileSystem;
   const void* a=nativeFind(view.fileSystem.data()+0x18,id,primary,flags);
   const void* b=msm2::assets::FindArchiveAsset(view.table,id,primary,flags,errors);
   Require(a==b,"whole native TOC lookup pointer differs");
   const bool expected=nativeCanLoad(view.fileSystem.data(),id,flags);
   const bool actual=msm2::assets::CanLoadArchiveAsset(view.table,id,flags,languages,errors);
   Require(expected==actual,"whole native archive availability differs");
   Require(before==view.fileSystem,"native archive lookup changed retained fields");
   if(expected)++positive;else++absent;return expected;
  };
  // Actual source takes signed language/flag addressing; middle-table negative
  // indices remain readable, without substituting an out-of-range result.
  for(unsigned trial=0;trial<30000;++trial){
   std::array<std::array<uint32_t,2>,64> spans;
   std::vector<uint64_t> keys;std::vector<std::array<uint8_t,16>> entries;
   for(auto& span:spans){span[0]=keys.size();span[1]=Random()%17;uint64_t key=Random()&0x3ff;
    for(uint32_t i=0;i<span[1];++i){key+=1+Random()%97;keys.push_back(key);std::array<uint8_t,16> entry;for(auto& c:entry)c=Random();entries.push_back(entry);}
   }
   View view({spans.data()+24,keys.data(),entries.data()});
   primary=int32_t(Random()%6)-3;secondary=int32_t(Random()%6)-3;
   const int32_t flags=int32_t(Random()%8);uint64_t id;
   if(trial%3 && !keys.empty())id=keys[Random()%keys.size()];else id=Random();
   localized=trial%4==0?id:Random();compare(view,id,flags);
  }
  std::ifstream stream(dir+"/toc",std::ios::binary);Require(bool(stream),"actual installed TOC open");
  std::vector<uint8_t> data((std::istreambuf_iterator<char>(stream)),{});
  Require(data.size()>8&&Read<uint32_t>(data.data())==0x34e89035,"actual installed TOC header");
  msm2::assets::Dat1 toc(std::span<const uint8_t>(data).subspan(8));
  const auto spans=toc.Section(0xede8ada9),keys=toc.Section(0x506d7b8a),entries=toc.Section(0x65bcf461);
  Require(spans.size()%64==0&&keys.size()%8==0&&entries.size()%16==0,"actual TOC table extents");
  const uint32_t languageCount=spans.size()/64;Require(languageCount>0,"actual TOC language groups");
  View installed({spans.data(),reinterpret_cast<const uint64_t*>(keys.data()),entries.data()});
  msm2::assets::Archives archives(dir);
  for(unsigned trial=0;trial<30000;++trial){
   primary=Random()%languageCount;secondary=Random()%languageCount;
   const int32_t flags=Random()%8;
   const uint64_t id=trial%3?Read<uint64_t>(keys.data()+(Random()%(keys.size()/8))*8):Random();
   localized=trial%4==0?id:Random();const bool expected=compare(installed,id,flags);
   Require(expected==archives.CanLoad(id,flags,languages,errors),"independent actual Archives TOC adapter differs");
  }
  const uint64_t originalPositive=positive;
  for(const char* actor:{"actors/HRM_BDY_firstHero/Hero_SpiderMan.actor","actors/HRM_BDY_firstHero/Hero_MilesMorales.actor"}){
   auto body=archives.Extract(actor);msm2::assets::Dat1 dat1(body);const auto refs=dat1.Find(0x3ab204b9);
   primary=installedPrimary;secondary=installedSecondary;localized=installedLocalized;
   compare(installed,msm2::assets::AssetId(actor),0);
   for(size_t offset=0;offset<refs.size();offset+=16){const uint64_t id=Read<uint64_t>(refs.data()+offset);
    const bool expected=compare(installed,id,0);
    Require(expected==archives.CanLoad(id,0,languages,errors),"actual BODY reference availability differs");
   }
  }
  Guard(exe,0x2a43bb0,0xc5,0x6dd1eb27386ff337ull);Guard(exe,0x2a40e10,0x63,0x279fad60c2381d00ull);
  Guard(exe,0x3074cb0,7,0x6ddad31f7f223664ull);Guard(exe,0x3074690,7,0x42e1a960defcf86aull);
  Guard(exe,0x308dd70,0x99,0x1a899f25ac5e80b8ull);
  std::printf("Archive lookup/availability: %llu checks0, %llu positive/%llu absent; actual independentTOC/88 BODY refs positive%llu, native parents intact\n",(unsigned long long)checks,(unsigned long long)positive,(unsigned long long)absent,(unsigned long long)(positive-originalPositive));
  return 0;
 }catch(const std::exception& error){std::fprintf(stderr,"archive lookup: %s\n",error.what());return 1;}
}
