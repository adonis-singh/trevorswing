// Intact queue getters/AssetId/CRC/concatenation against owned installed state.
#include "msm2/asset_queue_identity.h"
#include "msm2/installed_image.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p){T value;std::memcpy(&value,p,sizeof value);return value;}
uint64_t checks=0,aliases=0,cold=0,retained=0,truncated=0;
void Require(bool condition,const char* label){++checks;if(!condition)throw std::runtime_error(label);}
uint64_t Random(){static uint64_t state=0x4964656e74697479ull;state^=state<<13;state^=state>>7;state^=state<<17;return state;}
void Dirty(void* p,size_t bytes){auto* value=static_cast<uint8_t*>(p);for(size_t i=0;i<bytes;++i)value[i]=Random();}
uint64_t Hash(const uint8_t* p,size_t bytes){uint64_t value=14695981039346656037ull;for(size_t i=0;i<bytes;++i)value=(value^p[i])*1099511628211ull;return value;}
void Guard(const ts::PeImage& exe){
 for(const auto [rva,bytes,hash]:std::array<std::array<uint64_t,3>,6>{{
  {0x2d54730,30,0x80548bcfedda209dull},{0x2adc1e0,34,0x494b50fd6dc91b4cull},
  {0x2adc210,99,0x90b0e56d8aecf38eull},{0x3075160,89,0x58feca6dd0833957ull},
  {0x307b1e0,148,0xd8c926afaa85abfaull},{0x3082180,279,0x0f571caf332b1be6ull}}})
  Require(Hash(exe.at(rva),bytes)==hash,"original queue identity parent changed");
}
void Path(char* output,size_t bytes,unsigned trial){
 static constexpr char alphabet[]="AZaz09_/\\. -";
 for(size_t i=0;i<bytes;++i)output[i]=trial%5?alphabet[Random()%(sizeof alphabet-1)]:char(128+Random()%128);
 output[bytes]=0;
}
}
int main(){
 try{
  const std::string gameDir=std::string(std::getenv("HOME"))+"/Games/MSM2";
  auto exe=ts::PeImage::load(gameDir+"/Spider-Man2.exe");Guard(exe);
  auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
  exe.set_import("api-ms-win-crt-string-l1-1-0.dll!memcpy",reinterpret_cast<void*>(crt.export_va("memcpy")));
  const auto nativeEvent=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x2d54730));
  const auto nativeLocalization=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x2adc1e0));
  const auto nativePath=reinterpret_cast<const char*(MSABI*)()>(exe.at(0x2adc210));
  const auto nativeIdentity=reinterpret_cast<void*(MSABI*)(void*,const char*)>(exe.at(0x3075160));
  auto* event=reinterpret_cast<char*>(exe.at(0x81320a8));
  auto* directory=reinterpret_cast<char*>(exe.at(0x5d22a20));
  auto* filename=reinterpret_cast<char*>(exe.at(0x5d43028));
  auto* separator=reinterpret_cast<char*>(exe.at(0x5d43048));
  auto* global=exe.at(0xbd50bf0);auto& initialized=exe.ref<uint8_t>(0xbd50df0);
  std::array<uint8_t,256> originalEvent,originalFile;
  std::array<uint8_t,1024> originalDirectory;
  std::array<uint8_t,540> originalGlobals;
  std::memcpy(originalEvent.data(),event,256);std::memcpy(originalFile.data(),filename,256);
  std::memcpy(originalDirectory.data(),directory,1024);std::memcpy(originalGlobals.data(),global,540);
  msm2::assets::AssetQueueIdentityPaths paths{event,directory,separator,filename};
  msm2::assets::LocalizationPathState state{std::span<char,512>(reinterpret_cast<char*>(global),512),initialized};
  std::array<uint8_t,64> output;
  for(unsigned trial=0;trial<40000;++trial){
   Dirty(global,540);Dirty(output.data(),output.size());
   Path(event,Random()%201,trial);Path(directory,Random()%801,trial+1);Path(filename,Random()%29,trial+2);
   Path(separator,Random()%4,trial+3);
   // Preserve valid termination for an already-initialized native path.
   global[511]=0;initialized=(trial/4)%4?uint8_t(1+Random()%255):0;
   const unsigned family=trial%4;
   void* target=trial%7==0?global+(Random()%504):trial%7==1?global+512:output.data()+(Random()%57);
   if(uintptr_t(target)>=uintptr_t(global)&&uintptr_t(target)<uintptr_t(global+540))++aliases;
   auto controlled=paths;controlled.eventBank=trial%19==0?nullptr:event;
   std::array<uint8_t,540> before,expected;std::memcpy(before.data(),global,540);
   const auto beforeOutput=output;
   std::array<uint8_t,256> eventBefore,fileBefore;
   std::array<uint8_t,1024> directoryBefore;
   std::memcpy(eventBefore.data(),event,256);std::memcpy(fileBefore.data(),filename,256);std::memcpy(directoryBefore.data(),directory,1024);
   std::vector<uintptr_t> returns;
   auto run=[&](bool original){
    returns.clear();const unsigned repetitions=family==1||family==2?3:1;
    for(unsigned repeat=0;repeat<repetitions;++repeat){
     if(original&&(family==1||family==2)){if(!initialized)++cold;else ++retained;}
     void* result;
     if(family==0)result=original?nativeEvent(target):msm2::assets::EventBankIdentity(target,paths);
     else if(family==1)result=original?nativeLocalization(target):msm2::assets::LocalizationIdentity(target,state,paths);
     else if(family==2)result=original?const_cast<char*>(nativePath()):const_cast<char*>(msm2::assets::LocalizationAssetPath(state,paths));
     else result=original?nativeIdentity(target,controlled.eventBank):msm2::assets::EventBankIdentity(target,controlled);
     returns.push_back(uintptr_t(result));
    }
   };
   run(true);const auto expectedReturns=returns;std::memcpy(expected.data(),global,540);const auto expectedOutput=output;
   std::memcpy(global,before.data(),540);output=beforeOutput;run(false);
   Require(returns==expectedReturns,"returned output/path identity differs");
   Require(!std::memcmp(global,expected.data(),540),"whole localization path/flag/tail differs");
   Require(output==expectedOutput,"eight-byte identity/guard output differs");
   Require(!std::memcmp(event,eventBefore.data(),256),"event path source changed");
   Require(!std::memcmp(filename,fileBefore.data(),256),"localization filename/separator source changed");
   Require(!std::memcmp(directory,directoryBefore.data(),1024),"localization directory source changed");
   if((family==1||family==2)&&!before[512]&&std::strlen(directory)>=510)++truncated;
  }
  Require(cold>=5000&&retained>=50000&&aliases>11000&&truncated>1500,"cold/retained/alias/truncation coverage");
  std::memcpy(event,originalEvent.data(),256);std::memcpy(filename,originalFile.data(),256);
  std::memcpy(directory,originalDirectory.data(),1024);std::memcpy(global,originalGlobals.data(),540);
  // Owned installed inputs, independent of the mutable oracle PE buffers.
  msm2::assets::InstalledImage image(gameDir);msm2::assets::AssetQueueIdentities owner(image);
  std::array<uint8_t,32> nativeOut,actualOut;Dirty(nativeOut.data(),32);actualOut=nativeOut;
  Require(nativeEvent(nativeOut.data()+3)==nativeOut.data()+3,"native installed event return");
  Require(owner.eventBankIdentity(actualOut.data()+3)==actualOut.data()+3,"owned installed event return");
  Require(nativeOut==actualOut,"owned actual event bank identity differs");
  const uint64_t eventId=Read<uint64_t>(actualOut.data()+3);
  for(unsigned repeat=0;repeat<5;++repeat){
   Require(nativeLocalization(nativeOut.data()+5)==nativeOut.data()+5,"native installed localization return");
   Require(owner.localizationIdentity(actualOut.data()+5)==actualOut.data()+5,"owned installed localization return");
   Require(nativeOut==actualOut,"owned installed localization identity differs");
   Require(std::string(nativePath())==owner.localizationPath(),"owned installed lazy path differs");
  }
  // Identity output may alias the owner's own retained path, like native callers.
  const char* ownedPath=owner.localizationPath();nativeLocalization(global+9);
  owner.localizationIdentity(const_cast<char*>(ownedPath)+9);
  Require(!std::memcmp(global,ownedPath,512),"owned self-output path alias differs");
  Guard(exe);
  std::printf("Queue identity: 40000 roots/%llu whole-state-output-source checks0; outputAliases%llu cold%llu retained%llu truncationChecks%llu; actual event%016llx lazy installed path/cold/retained/self-output checked, 6 original parents intact\n",(unsigned long long)checks,(unsigned long long)aliases,(unsigned long long)cold,(unsigned long long)retained,(unsigned long long)truncated,(unsigned long long)eventId);
  return 0;
 }catch(const std::exception& error){std::fprintf(stderr,"queue identity: %s\n",error.what());return 1;}
}
