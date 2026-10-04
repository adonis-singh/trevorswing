//Intact30f7460/74e0/7670/7a90 with original CRC/relative access/CRT; declared malloc/free/callback services.
#include "msm2/object_allocation.h"
#include "msm2/settings.h"
#include "pe.h"
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
using namespace msm2::settings;
namespace {
template<class T>T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T>void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t randomState=0x536c6f704f626a73,checks=0,roots=0,mutations=0,budgets=0,negative=0,allocations=0,frees=0,startups=0;
uint64_t Random(){randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
uint64_t Hash(const uint8_t* p,size_t n){uint64_t h=0xcbf29ce484222325;while(n--)h=(h^*p++)*0x100000001b3;return h;}
template<class T>void Dirty(T& v){auto* p=reinterpret_cast<uint8_t*>(&v);for(size_t n=0;n<sizeof v;++n)p[n]=uint8_t(Random());}
alignas(16)std::array<uint8_t,0x180> tls;
alignas(16)std::array<uint8_t,0x100> teb;
std::array<void*,1> slots{tls.data()};
std::array<uint8_t,32> localeInfo;
int32_t(MSABI* originalLower)(int32_t);
alignas(16)std::array<uint8_t,0x400> allocation;
alignas(16)std::array<uint8_t,0x400> moduleImage;
uint8_t* configuration;ObjectStatistics* statistics;
std::array<std::array<char,24>,33> names;
struct State {
 std::array<uint8_t,0x480> config;
 ObjectStatistics stats;
 std::array<uint8_t,0x400> allocation,module;
 std::array<uint8_t,0x180> tls;
 bool operator==(const State& s)const{return config==s.config&&std::memcmp(&stats,&s.stats,sizeof stats)==0&&allocation==s.allocation&&module==s.module&&tls==s.tls;}
};
State Save(){State s{{},*statistics,allocation,moduleImage,tls};std::memcpy(s.config.data(),configuration,s.config.size());return s;}
void Restore(const State& s){std::memcpy(configuration,s.config.data(),s.config.size());*statistics=s.stats;allocation=s.allocation;moduleImage=s.module;tls=s.tls;}
struct Event {unsigned kind;std::array<uint64_t,5> args;State state;bool operator==(const Event&)const=default;};
struct Services final:ObjectAllocationServices,ObjectStatisticsStartup {
 unsigned trial=0;std::vector<Event> events;
 void Observe(unsigned kind,std::array<uint64_t,5> args={}){events.push_back({kind,args,Save()});}
 void Start(unsigned n){trial=n;events.clear();}
 void* Malloc(uint64_t n)override {
  Observe(1,{n});++allocations;
  if(trial%7==0){configuration[0x28]^=1;++mutations;}
  if(trial%11==0){tls[0xb8]^=1;++mutations;}
  return allocation.data();
 }
 void Free(void* p)override{Observe(2,{uintptr_t(p)});++frees;}
 uint8_t TrackingSuppressed()override{return tls[0xb8];}
 void BudgetExceeded(void* callback,uint32_t index,const char* name,uint64_t peak,uint64_t budget)override {
  Observe(3,{uintptr_t(callback),index,uintptr_t(name),peak,budget});++budgets;
  if(trial%5==0){configuration[0x28]^=1;++mutations;}
  if(trial%13==0){Write(statistics->b,0x120+uint64_t(index)*8,Read<uint64_t>(statistics->b,0x120+uint64_t(index)*8)^0x80000001);++mutations;}
 }
 void NegativeBalance(const char* format,const char* name)override{Observe(4,{uintptr_t(format),uintptr_t(name)});++negative;}
 const void* ModuleImage()override{Observe(5);if(trial%17==0){configuration[0x28]^=1;++mutations;}return moduleImage.data();}
 int32_t LowerCase(int32_t byte)override {Observe(7,{uint64_t(int64_t(byte))});return originalLower(byte);}
 void TrackingStart()override{} //Original3073ab0 RET0, no observable work or substituted result.
 void StartupCallback(void* callback)override{Observe(6,{uintptr_t(callback)});++startups;statistics->b[0x10]^=0x47;}
}services;
void* MSABI Malloc(uint64_t n){return services.Malloc(n);}
void MSABI Free(void* p){services.Free(p);}
void MSABI Budget(uint32_t i,const char* n,uint64_t p,uint64_t b){services.BudgetExceeded(reinterpret_cast<void*>(&Budget),i,n,p,b);}
void MSABI Negative(const char* f,const char* n){services.NegativeBalance(f,n);}
const void* MSABI Module(const char* n){Require(!n,"native module query must be NULL");return services.ModuleImage();}
void* MSABI Locale(){return localeInfo.data();}
int32_t MSABI Lower(int32_t b){return services.LowerCase(b);}
void MSABI Startup(){services.StartupCallback(reinterpret_cast<void*>(&Startup));}
void Compare(const State& expected,const std::vector<Event>& events,unsigned trial,const char* label){
 const auto actual=Save();checks+=3;++roots;
 if(actual!=expected||events!=services.events){
  std::fprintf(stderr,"FAIL%s trial%u cfg%d stats%d allocation%d module%d tls%d events%zu/%zu\n",label,trial,actual.config!=expected.config,std::memcmp(&actual.stats,&expected.stats,sizeof actual.stats)!=0,actual.allocation!=expected.allocation,actual.module!=expected.module,actual.tls!=expected.tls,events.size(),services.events.size());
  for(size_t i=0;i<events.size()&&i<services.events.size();++i)if(events[i]!=services.events[i]){std::fprintf(stderr,"firstevent%zu kind%u/%u\n",i,events[i].kind,services.events[i].kind);break;}
  throw std::runtime_error("whole state/order differs");
 }
}
}
int main(){try{
 auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
 auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
 constexpr std::array<std::pair<uint32_t,uint32_t>,6> bodies{{{0x30f7460,0x75},{0x30f74e0,0x10d},{0x30f7670,0x25a},{0x30f7a90,0x140},{0x316cb90,0x1a},{0x506fc05,6}}};
 //Hashes are recorded from the complete installed source before binding external services.
 constexpr std::array<uint64_t,6> hashes{0x7b3125f087fc42a5,0x59ff741166b19551,0xa3bf1726475cf891,0x4b6c29cb2b28f897,0x0288de4953b1cf8f,0xb50168ad75ca21bb};
 std::vector<std::vector<uint8_t>> source;
 for(size_t i=0;i<bodies.size();++i){auto [r,n]=bodies[i];Require(Hash(exe.at(r),n)==hashes[i],"original tracked object body changed");source.emplace_back(exe.at(r),exe.at(r)+n);}
 configuration=exe.at(0xc1c4858);statistics=reinterpret_cast<ObjectStatistics*>(exe.at(0xc1b0e40));
 //Use exact installed string identities from the original LEAs.
 const ObjectAllocationState inputs{configuration,*statistics,reinterpret_cast<const char*>(exe.at(0x837b140)),reinterpret_cast<const char*>(exe.at(0x837b160)),reinterpret_cast<const char*>(exe.at(0x837b178))};
 Require(std::string(inputs.slopName)=="Slop","installed Slop identity");Require(std::string(inputs.unbudgetedName)=="Unbudgeted (see TTY)","installed unbudgeted identity");
 services.exeName=reinterpret_cast<const char*>(exe.at(0x837b148));
 services.threadsName=reinterpret_cast<const char*>(exe.at(0x837b158));
 services.initAllocatorName=reinterpret_cast<const char*>(exe.at(0x52f5450));
 services.threadScratchName=reinterpret_cast<const char*>(exe.at(0x5d39d48));
 Require(std::string(services.exeName)=="EXE"&&std::string(services.threadsName)=="Threads"&&std::string(services.initAllocatorName)=="InitAllocator"&&std::string(services.threadScratchName)=="ThreadScratch","installed startup names");
 exe.ref<void*>(0x529b758)=reinterpret_cast<void*>(&Malloc);exe.ref<void*>(0x529b750)=reinterpret_cast<void*>(&Free);
 exe.ref<void*>(0x529a798)=reinterpret_cast<void*>(&Module);exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Negative));
 exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
 Write(localeInfo.data(),0,reinterpret_cast<const uint16_t*>(crt.export_va("_wctype"))+1);Write<uint32_t>(localeInfo.data(),8,1);crt.patch_jump(0x59660,reinterpret_cast<void*>(&Locale));
 originalLower=reinterpret_cast<int32_t(MSABI*)(int32_t)>(crt.export_va("tolower"));exe.set_import("api-ms-win-crt-string-l1-1-0.dll!tolower",reinterpret_cast<void*>(&Lower));
 const uint32_t tlsIndex=exe.ref<uint32_t>(0xc349cf0);Require(tlsIndex==0,"fixture TLS module index extent");Write(teb.data(),0x58,slots.data());
 uintptr_t priorGs=0;Require(!syscall(SYS_arch_prctl,ARCH_GET_GS,&priorGs)&&!syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()),"owned GS/TLS");
 struct RestoreGs{uintptr_t p;~RestoreGs(){if(syscall(SYS_arch_prctl,ARCH_SET_GS,p))std::abort();}}restoreGs{priorGs};
 using Alloc=void*(MSABI*)(uint64_t);using FreeFn=void(MSABI*)(void*);using Record=void(MSABI*)(const char*,uint64_t);using Init=void(MSABI*)(void*);
 const auto nativeAlloc=reinterpret_cast<Alloc>(exe.at(0x30f7460));const auto nativeFree=reinterpret_cast<FreeFn>(exe.at(0x30f74e0));
 const auto nativeRecord=reinterpret_cast<Record>(exe.at(0x30f7a90));const auto nativeInit=reinterpret_cast<Init>(exe.at(0x30f7670));
 const std::array<const char*,5> special{inputs.slopName,services.exeName,services.threadsName,services.initAllocatorName,services.threadScratchName};
 for(unsigned trial=0;trial<40000;++trial){
  State initial;Dirty(initial);Restore(initial);
  const int32_t count=trial%7==0?-1:trial%11==0?0:33;Write(configuration,0,trial%2?uintptr_t(configuration+0x40):0x8000000000000040ULL);Write(configuration,8,count);
  configuration[0x28]=uint8_t(trial%3!=0);configuration[0x2a]=uint8_t(trial%5==0);tls[0xb8]=uint8_t(trial%4==0);
  statistics->b[0]=uint8_t(trial%3==0);Write(statistics->b,8,reinterpret_cast<void*>(&Budget));Write(statistics->b,0x10,trial%2?reinterpret_cast<void*>(&Startup):nullptr);
  Write<int32_t>(statistics->b,0x230,int32_t(trial%11)-5);Write<uint64_t>(statistics->b,0x238,uint64_t(trial)*0x11224455);
  //InitAllocator and ThreadScratch are required native rows whenever startup adjustment is enabled.
  if(count<=0)configuration[0x2a]=0;
  const unsigned rotation=trial%33;
  for(unsigned i=0;i<33;++i){std::snprintf(names[i].data(),names[i].size(),"ObjectBudget%u",i);const char* n=i<special.size()?special[i]:names[i].data();const unsigned row=(i+rotation)%33;Write(configuration,0x40+row*32+0xc,NameHash(n));Write(configuration,0x40+row*32+0x10,trial%7==0?uint64_t(0):Random());}
  std::memset(moduleImage.data(),0,moduleImage.size());Write<int32_t>(moduleImage.data(),0x3c,0x80);Write<uint16_t>(moduleImage.data(),0x86,uint16_t(trial%5));Write<uint16_t>(moduleImage.data(),0x94,0x70);
  for(unsigned i=0;i<4;++i){auto* section=moduleImage.data()+0x108+i*40;std::memcpy(section,i==trial%4?(trial%2?".TLS":".tls"):".text",i==trial%4?5:6);Write<uint32_t>(section,8,trial%13==0?0:uint32_t(Random()%0x100000));Write<uint32_t>(section,0x10,trial%11==0?0:uint32_t(Random()%0x100000));}
  const unsigned family=trial%4;const uint64_t amount=trial%11==0?uint64_t(0):trial%13==0?0xfffffffffffffff0ULL:Random();
  void* argument=trial%5==0?nullptr:trial%7==0?allocation.data()+32:allocation.data()+16;
  Write(allocation.data(),0,trial%7==0?allocation.data()+1:allocation.data());Write(allocation.data(),8,amount);
  const char* name=trial%9==0?"missing allocation":special[trial%special.size()];
  const State saved=Save();services.Start(trial);void* expectedResult=nullptr;
  if(family==0)expectedResult=nativeAlloc(amount);
  else if(family==1)nativeFree(argument);
  else if(family==2)nativeRecord(name,amount);
  else nativeInit(reinterpret_cast<void*>(&Budget));
  const State expected=Save();const auto expectedEvents=services.events;
  Restore(saved);services.Start(trial);void* actualResult=nullptr;
  if(family==0)actualResult=AllocateTrackedObject(amount,inputs,services);
  else if(family==1)FreeTrackedObject(argument,inputs,services);
  else if(family==2)RecordObjectAllocation(name,amount,inputs,static_cast<ObjectAllocationServices&>(services));
  else InitializeObjectStatistics(reinterpret_cast<void*>(&Budget),inputs,services);
  Compare(expected,expectedEvents,trial,family==0?"allocate":family==1?"free":family==2?"record":"initialize");Require(expectedResult==actualResult,"allocation pointer result differs");++checks;
 }
 for(size_t i=0;i<bodies.size();++i)Require(std::memcmp(exe.at(bodies[i].first),source[i].data(),source[i].size())==0,"original object source was patched");
 Require(budgets&&negative&&allocations&&frees&&startups&&mutations,"tracked object coverage gap");
 std::printf("Tracked objects:%llu original roots/%llu whole-state-order-result checks0; alloc%llu free%llu budgets%llu negative%llu startup%llu mutations%llu;6 original parents/relative/CRT intact, actual ownedGS, external malloc/free/module/callback controlled; no runtimeActor claim\n",(unsigned long long)roots,(unsigned long long)checks,(unsigned long long)allocations,(unsigned long long)frees,(unsigned long long)budgets,(unsigned long long)negative,(unsigned long long)startups,(unsigned long long)mutations);
}catch(const std::exception& e){std::fprintf(stderr,"tracked object oracle:%s\n",e.what());return 1;}}
