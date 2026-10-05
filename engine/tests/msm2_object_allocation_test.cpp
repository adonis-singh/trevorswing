//Real SettingsHost CRT objects/TLS/config against intact allocation/statistics roots, no captured runtime state.
#include "msm2_settings_host.h"
#include "msm2_settings.h"
#include "msm2/assets.h"
#include "msm2/installed_image.h"
#include "msm2/object_allocation.h"
#include "pe.h"
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <stdexcept>
#include <string>
#include <thread>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T>T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T>void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t checks=0,physicalBytes=0;
void Require(bool v,const char* why){if(!v)throw std::runtime_error(why);++checks;}
void* nativeImage;
std::array<uint8_t,32> localeInfo;
void* MSABI Malloc(uint64_t n){return std::malloc(size_t(n));}
void MSABI Free(void* p){std::free(p);}
void* MSABI Module(const char* name){Require(!name,"original module name must be NULL");return nativeImage;}
void* MSABI Locale(){return localeInfo.data();}
}
int main(){try {
 const std::string gameDir=std::string(std::getenv("HOME"))+"/Games/MSM2";
 tse::Msm2SettingsHost host(gameDir);
 auto exe=ts::PeImage::load(gameDir+"/Spider-Man2.exe");
 auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
 nativeImage=exe.at(0);exe.ref<void*>(0x529a798)=reinterpret_cast<void*>(&Module);
 exe.ref<void*>(0x529b758)=reinterpret_cast<void*>(&Malloc);exe.ref<void*>(0x529b750)=reinterpret_cast<void*>(&Free);
 exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
 Write(localeInfo.data(),0,reinterpret_cast<const uint16_t*>(crt.export_va("_wctype"))+1);Write<uint32_t>(localeInfo.data(),8,1);crt.patch_jump(0x59660,reinterpret_cast<void*>(&Locale));
 exe.set_import("api-ms-win-crt-string-l1-1-0.dll!tolower",reinterpret_cast<void*>(crt.export_va("tolower")));
 const auto initialize=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x30f7670));
 Require(std::memcmp(exe.at(0xc1b0e40),host.objectStatistics().b,sizeof host.objectStatistics().b)==0,"actual cold statistics source differs");
 Require(host.initializeSettings(),"real authored settings startup");
 const auto& memory=host.settings().memory();
 //The real host may adjust two authored budgets during30f7670. Reproduce the
 //pre-statistics producer with the checked full parser, not an inverse/default.
 tse::Msm2SettingsHost parseHost(gameDir);
 auto& parsed=parseHost.settings();
 Require(parsed.initialize(),"actual independent parser before native statistics");
 Require(host.settings().budget("Slop")==msm2::settings::MemoryBudget(memory.b,"Slop"),"Slop budget uses actual shared SystemMemory");
 //The native oracle borrows this same actual authored container, not a chosen limit or captured manager.
 std::memcpy(exe.at(0xc1c4858),parsed.memory().b,sizeof memory.b);
 initialize(exe.at(0x2a6bcc0));
 {std::vector<uint8_t> expected(exe.at(0xc1b0e40),exe.at(0xc1b0e40)+sizeof host.objectStatistics().b);
  ts::Rebase(expected.data(),expected.size(),exe.base,host.image().imageBase(),host.image().imageBytes());
  Require(std::memcmp(expected.data(),host.objectStatistics().b,expected.size())==0,"actual post-parse statistics startup differs");}
 const auto bounds=host.image().bytes(0x8ce1380,16);const uint64_t templateAddress=Read<uint64_t>(bounds.data());
 const auto copied=host.image().bytes(host.image().rva(templateAddress),0xb9);
 std::array<uint8_t,0x180> tls{};std::memcpy(tls.data(),copied.data(),copied.size());
 std::array<void*,1> slots{tls.data()};std::array<uint8_t,0x100> teb{};Write(teb.data(),0x58,slots.data());
 Require(exe.ref<uint32_t>(0xc349cf0)==0,"native fixture module TLS slot");
 uintptr_t priorGs=0;Require(!syscall(SYS_arch_prctl,ARCH_GET_GS,&priorGs)&&!syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()),"real-source TLS oracle GS");
 struct RestoreGs{uintptr_t p;~RestoreGs(){if(syscall(SYS_arch_prctl,ARCH_SET_GS,p))std::abort();}}restoreGs{priorGs};
 Require(host.trackingSuppressed()==tls[0xb8],"runtime real-thread suppression differs from installed TLS template");
 const auto allocate=reinterpret_cast<void*(MSABI*)(uint64_t)>(exe.at(0x30f7460));
 const auto release=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x30f74e0));
 std::array<void*,48> allocations{},original{};
 for(unsigned i=0;i<allocations.size();++i) {
  const uint64_t bytes=i%7==0?0:i%11==0?0x1ab8:uint64_t(i)*37;
  original[i]=allocate(bytes);allocations[i]=host.allocateObject(bytes);
  auto* prefix=static_cast<uint8_t*>(allocations[i])-16;
  Require(Read<void*>(prefix)==prefix,"real CRT prefix must point to its own base");
  Require(Read<uint64_t>(prefix,8)==Read<uint64_t>(static_cast<uint8_t*>(original[i])-16,8),"real suppression/prefix size differs");
  if(bytes){std::memset(allocations[i],int(i),size_t(bytes));Require(static_cast<uint8_t*>(allocations[i])[bytes-1]==uint8_t(i),"real CRT payload missing");}
  {std::vector<uint8_t> e(exe.at(0xc1b0e40),exe.at(0xc1b0e40)+sizeof host.objectStatistics().b);ts::Rebase(e.data(),e.size(),exe.base,host.image().imageBase(),host.image().imageBytes());Require(std::memcmp(e.data(),host.objectStatistics().b,e.size())==0,"real allocation statistics differ");}
  physicalBytes+=bytes;
 }
 for(unsigned i=0;i<allocations.size();++i) {
  const unsigned index=(i*17)%allocations.size();release(original[index]);host.releaseObject(allocations[index]);
  {std::vector<uint8_t> e(exe.at(0xc1b0e40),exe.at(0xc1b0e40)+sizeof host.objectStatistics().b);ts::Rebase(e.data(),e.size(),exe.base,host.image().imageBase(),host.image().imageBytes());Require(std::memcmp(e.data(),host.objectStatistics().b,e.size())==0,"real release statistics differ");}
 }
 release(nullptr);host.releaseObject(nullptr);
 {std::vector<uint8_t> e(exe.at(0xc1b0e40),exe.at(0xc1b0e40)+sizeof host.objectStatistics().b);ts::Rebase(e.data(),e.size(),exe.base,host.image().imageBase(),host.image().imageBytes());Require(std::memcmp(e.data(),host.objectStatistics().b,e.size())==0,"real NULL release statistics differ");}
 //A second physical C++ thread gets its own module slot from the installed TLS template.
 bool workerPass=false;std::thread worker([&]{host.process().attach();workerPass=host.trackingSuppressed()==tls[0xb8];host.process().detach();});worker.join();
 Require(workerPass,"worker TLS does not use the installed suppression template");
 Require(host.trackingSuppressed()==tls[0xb8],"worker query changed the main module TLS slot");
 std::printf("Actual tracked objects:%llu startup/config/TLS/physical-prefix/payload/statistics checks0,48allocations+48releases/%llu bytes,tracking%u/Slop%llu; native roots intact, actual owned settings and real CRT/thread services; no loadedActor claim\n",(unsigned long long)checks,(unsigned long long)physicalBytes,memory.b[0x28],(unsigned long long)host.settings().budget("Slop"));
}catch(const std::exception& e){std::fprintf(stderr,"actual object allocation:%s\n",e.what());return 1;}}
