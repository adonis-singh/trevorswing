// Original 29bfdf0 retained class graph; only required allocation/metadata/notice
// services are hosted. Original parent, graph ordering and installed CRT remain intact.
#include "msm2/components.h"
#include "msm2/strings.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <bit>
#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t seed=0x436f6d7054797065;
uint64_t Random() {seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
alignas(128) std::array<uint8_t,32768> memory;
void **types,**dependencies;
int32_t *count,*limit;
uint8_t* active;
unsigned trial,scratchCalls,cursor;
bool allocationFailed,actualMetadata;
constexpr int32_t limits[]{0,1,17,65535,1000000,0x7fffffff,-1,-17,std::bit_cast<int32_t>(0x80000000u)};
constexpr const char* names[]{"Hero","PhysicsComponent","SkinComponent","AnimGraph","","MSM2"};
struct Event {
  uint32_t kind;uint64_t bytes;uint32_t alignment,flags;std::string label;
  void* types;void* dependencies;int32_t count,limit;
  std::array<uint8_t,32768> memory;
  bool operator==(const Event&) const=default;
};
std::vector<Event> events;
std::array<uint32_t,64> metadataKeys;
std::array<void*,64> metadataRows;
msm2::settings::Reader reader;
struct DivisionFault {};
struct Errors final : msm2::settings::Errors {
  [[noreturn]] void Fatal(msm2::settings::Reader&,const char*) override {std::abort();}
  [[noreturn]] void DivisionFault(msm2::settings::Reader&) override {throw ::DivisionFault{};}
} errors;
msm2::components::TypeMetadataState* metadata;
struct Services final : msm2::components::TypeBuildServices {
  void Log(uint32_t kind,uint64_t bytes=0,uint32_t alignment=0,uint32_t flags=0,const char* label="") {
    events.push_back({kind,bytes,alignment,flags,label,*types,*dependencies,*count,*limit,memory});
  }
  void BeginScratch() override {
    Log(0);*limit=limits[trial%std::size(limits)];
    if(trial%37==0)memory[32000]^=0x41;
  }
  void EndScratch() override {Log(1);if(trial%31==0)memory[32001]^=0x71;}
  void* AllocatePermanent(uint64_t bytes,uint32_t alignment,const char* label) override {
    Log(2,bytes,alignment,0,label);
    if(alignment!=8 || std::strcmp(label,"ComponentRegistry"))std::abort();
    if(trial%41==0 && bytes<=24*8)++*count;
    return allocationFailed?nullptr:memory.data()+8192;
  }
  void* AllocateScratch(uint64_t bytes,uint32_t alignment,uint32_t flags) override {
    Log(3,bytes,alignment,flags);++scratchCalls;
    if(alignment!=8 || flags || bytes>16000 || cursor+bytes+16>30000)std::abort();
    auto* output=memory.data()+cursor;
    cursor+=unsigned((bytes+23)&~uint64_t(7));
    if(trial%43==0 && scratchCalls==5)++*count;
    return output;
  }
  void InitializeType(void* p) override {
    active=static_cast<uint8_t*>(p);
    if(actualMetadata) {msm2::components::InitializeType(p,*metadata,reader,errors);return;}
    Log(4,uintptr_t(p));
    const unsigned index=unsigned(active-memory.data())/256;
    Write(active+0xc8,memory.data()+30500+index*8);
    if(trial%5==0)*limit=limits[(index+trial)%std::size(limits)];
    if(trial%7==0)Write<uint32_t>(active+0x78,1+((index+trial)%2048));
    if(trial%11==0)Write<uint16_t>(active+0xe2,uint16_t(index*103+trial));
  }
  void ReducedCapacity(const char* name,uint32_t size,int32_t cap,uint32_t wanted,uint32_t allowed) override {
    Log(5,(uint64_t(size)<<32)|uint32_t(cap),wanted,allowed,name?name:"<null>");
    if(!actualMetadata && trial%13==0)Write<uint16_t>(active+0xe2,0);
  }
  [[noreturn]] void DivisionFault() override {throw ::DivisionFault{};}
} services;
void MSABI Begin(void*) {services.BeginScratch();}
void MSABI End(void*) {services.EndScratch();}
void* MSABI Permanent(uint64_t bytes,uint32_t align,const char* label) {return services.AllocatePermanent(bytes,align,label);}
void* MSABI Scratch(uint64_t bytes,uint32_t align,uint32_t flags) {return services.AllocateScratch(bytes,align,flags);}
void MSABI Initialize(void* p) {services.InitializeType(p);}
void MSABI Notice(const char*,const char* name,uint32_t size,uint32_t wanted,int32_t cap,uint32_t allowed) {
  services.ReducedCapacity(name,size,cap,wanted,allowed);
}
sigjmp_buf nativeFault;
void DivisionSignal(int) {siglongjmp(nativeFault,1);}
uint64_t checks=0,roots=0,successes=0,failures=0,empty=0,cycles=0,parentEdges=0,explicitEdges=0,
         initializers=0,notices=0,faults=0,retained=0;
bool Compare(bool(MSABI* native)(),msm2::components::TypeBuildState& state,unsigned id) {
  const auto before=memory;void* beforeTypes=*types;void* beforeDependencies=*dependencies;
  const int32_t beforeCount=*count,beforeLimit=*limit;
  events.clear();scratchCalls=0;cursor=9216;active=nullptr;
  bool expected=false;const bool expectedFault=sigsetjmp(nativeFault,1)!=0;
  if(!expectedFault)expected=native();
  const auto expectedMemory=memory;
  const auto expectedEvents=events;
  void* expectedTypes=*types;void* expectedDependencies=*dependencies;
  const int32_t expectedCount=*count,expectedLimit=*limit;
  memory=before;*types=beforeTypes;*dependencies=beforeDependencies;*count=beforeCount;*limit=beforeLimit;
  events.clear();scratchCalls=0;cursor=9216;active=nullptr;
  bool actual=false,actualFault=false;
  try {actual=msm2::components::BuildTypes(state,services);}catch(const DivisionFault&) {actualFault=true;}
  checks+=8;++roots;
  if(actualFault!=expectedFault || actual!=expected || memory!=expectedMemory || events!=expectedEvents ||
      *types!=expectedTypes || *dependencies!=expectedDependencies || *count!=expectedCount || *limit!=expectedLimit) {
    std::printf("FAIL type builder%u result%d/%d fault%d/%d heap%d events%zu/%zu count%d/%d limit%d/%d types%d\n",
      id,actual,expected,actualFault,expectedFault,memory!=expectedMemory,events.size(),expectedEvents.size(),
      *count,expectedCount,*limit,expectedLimit,*types!=expectedTypes);
    for(unsigned i=0;i<memory.size();++i)if(memory[i]!=expectedMemory[i]) {
      std::printf("heap first+%x:%02x/%02x\n",i,memory[i],expectedMemory[i]);break;
    }
    for(size_t i=0;i<std::min(events.size(),expectedEvents.size());++i)if(events[i]!=expectedEvents[i]) {
      const auto& a=events[i];const auto& b=expectedEvents[i];
      std::printf("event%zu kind%u/%u bytes%llu/%llu align%u/%u flags%u/%u heap%d count%d/%d\n",i,a.kind,b.kind,
        (unsigned long long)a.bytes,(unsigned long long)b.bytes,a.alignment,b.alignment,a.flags,b.flags,
        a.memory!=b.memory,a.count,b.count);break;
    }
    return false;
  }
  successes+=actual;failures+=!actual && !actualFault;faults+=actualFault;
  for(const auto& e:events) {initializers+=e.kind==4;notices+=e.kind==5;}
  return true;
}
}
int main() {
  const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
  const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
  exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
  exe.set_import("vcruntime140.dll!memcpy",reinterpret_cast<void*>(crt.export_va("memcpy")));
  exe.patch_jump(0x2af35f0,reinterpret_cast<void*>(&Begin));exe.patch_jump(0x2af3660,reinterpret_cast<void*>(&End));
  exe.patch_jump(0x2af4460,reinterpret_cast<void*>(&Permanent));exe.patch_jump(0x2af4490,reinterpret_cast<void*>(&Scratch));
  std::array<uint8_t,12> originalInitialize;
  std::copy_n(exe.at(0x29baad0),originalInitialize.size(),originalInitialize.begin());
  exe.patch_jump(0x29baad0,reinterpret_cast<void*>(&Initialize));exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Notice));
  types=&exe.ref<void*>(0xbae4930);count=&exe.ref<int32_t>(0xbae4938);
  dependencies=&exe.ref<void*>(0xbae4940);limit=&exe.ref<int32_t>(0xc144c08);
  msm2::components::TypeBuildState state{*types,*count,*dependencies,*limit};
  const auto native=reinterpret_cast<bool(MSABI*)()>(exe.at(0x29bfdf0));
  auto& gate=exe.ref<uint8_t>(0x9f017b8);
  msm2::components::TypeRegistrationState registration{*types,*count,*dependencies,gate};
  const auto nativeRegister=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x29bfb60));
  const auto nativeRegisterTwo=reinterpret_cast<void(MSABI*)(void*,void*)>(exe.at(0x29bfb00));
  const auto nativeDependency=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x29bfb90));
  const auto nativeDependencyTwo=reinterpret_cast<void(MSABI*)(void*,void*)>(exe.at(0x29bfb30));
  uint64_t registrations=0,dependencyRegistrations=0,gateStops=0,countWraps=0,linkNoWrites=0;
  const uint64_t builderSeed=seed;
  for(unsigned id=0;id<60000;++id) {
    Dirty(memory.data(),memory.size());*count=std::bit_cast<int32_t>(uint32_t(Random()));
    if(id%17==0)*count=-1;
    *types=id%3?memory.data()+256:nullptr;*dependencies=id%5?memory.data()+6144:nullptr;
    gate=id%7?uint8_t(Random()|1):0;
    void* type=id%13?memory.data():memory.data()+256;
    void* relation=memory.data()+6168;
    const auto before=memory;auto* beforeTypes=*types;auto* beforeDependencies=*dependencies;
    const int32_t beforeCount=*count;
    const unsigned kind=id%4;
    if(kind==0)nativeRegister(type);
    else if(kind==1)nativeRegisterTwo(reinterpret_cast<void*>(1),type);
    else if(kind==2)nativeDependency(relation);
    else nativeDependencyTwo(reinterpret_cast<void*>(1),relation);
    const auto expected=memory;auto* expectedTypes=*types;auto* expectedDependencies=*dependencies;
    const int32_t expectedCount=*count;
    memory=before;*types=beforeTypes;*dependencies=beforeDependencies;*count=beforeCount;
    if(kind<2)msm2::components::RegisterType(type,registration);
    else msm2::components::RegisterDependency(relation,registration);
    checks+=4;
    if(memory!=expected || *types!=expectedTypes || *dependencies!=expectedDependencies || *count!=expectedCount) {
      std::printf("FAIL component registration%u kind%u heap%d types%d deps%d count%d/%d\n",id,kind,
        memory!=expected,*types!=expectedTypes,*dependencies!=expectedDependencies,*count,expectedCount);return 1;
    }
    registrations+=kind<2;dependencyRegistrations+=kind>=2;gateStops+=kind>=2 && !gate;
    countWraps+=kind<2 && beforeCount==-1;linkNoWrites+=kind<2?!beforeTypes:!beforeDependencies;
  }
  seed=builderSeed;  // keep all existing retained builder/metadata inputs unchanged.
  std::signal(SIGFPE,DivisionSignal);
  std::array<unsigned,24> order,depth;
  for(trial=0;trial<20000;++trial) {
    Dirty(memory.data(),memory.size());*count=int32_t(trial%25);*limit=int32_t(Random());
    const unsigned n=unsigned(*count);allocationFailed=trial%23==0;actualMetadata=false;
    for(unsigned i=0;i<n;++i) {order[i]=i;depth[i]=0;}
    for(unsigned i=n;i>1;--i)std::swap(order[i-1],order[Random()%i]);
    for(unsigned i=0;i<n;++i) {
      auto* type=memory.data()+i*256;Write(type+0x60,names[(i+trial)%std::size(names)]);
      Write<uint32_t>(type+0x78,1+uint32_t(Random()%4096));
      if(i && trial%3!=0) {
        const unsigned parent=unsigned(Random()%i);
        if(depth[parent]<8) {Write(type+0x80,memory.data()+parent*256);depth[i]=depth[parent]+1;++parentEdges;}
        else Write<uint64_t>(type+0x80,0);
      } else Write<uint64_t>(type+0x80,0);
      Write<uint16_t>(type+0xe2,uint16_t(Random()));
    }
    for(unsigned i=0;i<n;++i)Write(memory.data()+order[i]*256+0x88,i+1<n?memory.data()+order[i+1]*256:nullptr);
    *types=n?memory.data()+order[0]*256:nullptr;
    const unsigned relations=n?unsigned(trial%17):0;
    for(unsigned i=0;i<relations;++i) {
      auto* relation=memory.data()+6144+i*24;
      Write(relation,i+1<relations?relation+24:nullptr);
      Write(relation+8,memory.data()+(Random()%n)*256);
      Write(relation+16,memory.data()+(Random()%n)*256);++explicitEdges;
    }
    *dependencies=relations?memory.data()+6144:nullptr;
    if(trial%29==0 && n)Write<uint32_t>(memory.data()+0x78,0);
    empty+=n==0;cycles+=relations!=0;
    if(!Compare(native,state,trial))return 1;
    // Repeat successful ordering on retained records after restoring the actual
    // registration links; flags/capacities/metadata from the first call persist.
    if(trial%19==0 && n && !allocationFailed && Read<void*>(memory.data()+0x68)==nullptr) {
      *count=int32_t(n);*types=memory.data()+order[0]*256;*dependencies=nullptr;
      for(unsigned i=0;i<n;++i)Write(memory.data()+order[i]*256+0x88,i+1<n?memory.data()+order[i+1]*256:nullptr);
      if(!Compare(native,state,trial))return 1;++retained;
    }
  }
  // Keep the original metadata/name/hash/registry closure inside the original
  // builder. The port calls its canonical metadata API on the same real map.
  std::copy(originalInitialize.begin(),originalInitialize.end(),exe.at(0x29baad0));
  auto* registry=exe.at(0xc14e4b0);auto& baseUid=exe.ref<uint32_t>(0xbae48ac);
  msm2::components::TypeMetadataState metadataState{registry,baseUid};metadata=&metadataState;
  uint64_t composed=0,schemas=0;
  for(trial=20000;trial<23000;++trial) {
    Dirty(memory.data(),memory.size());*count=1+int32_t(trial%24);*limit=int32_t(Random());
    const unsigned n=unsigned(*count);allocationFailed=trial%23==0;actualMetadata=true;
    metadataKeys.fill(0);metadataRows.fill(nullptr);baseUid=0x12340000;
    for(unsigned i=0;i<n;++i) {
      auto* type=memory.data()+i*256;
      Write(type+0x60,names[(i+trial)%std::size(names)]);
      Write<uint32_t>(type+0x78,1+uint32_t(Random()%4096));
      Write<uint32_t>(type+0x7c,i%3?baseUid+i:baseUid);
      Write(type+0x80,i%7?type-256:nullptr);
      Write(type+0x88,i+1<n?type+256:nullptr);
      Write<uint16_t>(type+0xe2,uint16_t(Random()));
      const std::string schemaName=std::string(Read<const char*>(type+0x60))+"Prius";
      const uint32_t hash=msm2::settings::NameHash(schemaName.c_str());
      const uint64_t product=uint64_t(hash)*0x9e3779b1;
      uint32_t slot=(uint32_t(product)^uint32_t(product>>32))%64;
      while(metadataKeys[slot] && metadataKeys[slot]!=hash)slot=(slot+1)%64;
      metadataKeys[slot]=hash;metadataRows[slot]=(i+trial)%4?memory.data()+30500+i*8:nullptr;
    }
    registry[2]=trial%17?1:0;
    Write(registry+0x10,metadataKeys.data());Write(registry+0x18,metadataRows.data());
    Write<uint32_t>(registry+0x24,64);Write<uint32_t>(registry+0x2c,8);
    // Feed the builder from the original static-registration writers, then
    // independently compare the port producer chain before advancing either.
    const auto unregistered=memory;*types=nullptr;*dependencies=nullptr;*count=0;
    for(unsigned i=n;i>0;--i)nativeRegister(memory.data()+(i-1)*256);
    const auto registered=memory;auto* registeredHead=*types;const int32_t registeredCount=*count;
    memory=unregistered;*types=nullptr;*count=0;
    for(unsigned i=n;i>0;--i)msm2::components::RegisterType(memory.data()+(i-1)*256,registration);
    checks+=3;
    if(memory!=registered || *types!=registeredHead || *count!=registeredCount)std::abort();
    if(!Compare(native,state,trial))return 1;++composed;
    for(unsigned i=0;i<n;++i)schemas+=Read<void*>(memory.data()+i*256+0xc8)!=nullptr;
  }
  if(!successes || !failures || !empty || !parentEdges || !explicitEdges || !initializers || !notices || !faults || !retained)std::abort();
  std::printf("component types original:%llu roots/%llu state-heap-globals-result-order checks0;success%llu failure%llu empty%llu dependencyCases%llu parentEdges%llu explicitEdges%llu init%llu notices%llu DIV%llu retained%llu\n",
    (unsigned long long)roots,(unsigned long long)checks,(unsigned long long)successes,(unsigned long long)failures,
    (unsigned long long)empty,(unsigned long long)cycles,(unsigned long long)parentEdges,(unsigned long long)explicitEdges,
    (unsigned long long)initializers,(unsigned long long)notices,(unsigned long long)faults,(unsigned long long)retained);
  std::printf("original builder -> original names/CRC/registry metadata:%llu roots/%llu retained schema pointers; no controlled metadata answers\n",
    (unsigned long long)composed,(unsigned long long)schemas);
  std::printf("original static type/dependency registration:%llu/%llu roots/%llu gate stops/%llu count wraps/%llu empty-head retained-link cases\n",
    (unsigned long long)registrations,(unsigned long long)dependencyRegistrations,(unsigned long long)gateStops,
    (unsigned long long)countWraps,(unsigned long long)linkNoWrites);
}
