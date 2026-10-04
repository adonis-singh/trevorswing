// Original static-class constructors through Build/Prius/registry and the
// permanent allocator; only diagnostics, scratch and OS commitment are external.
#include "msm2/components.h"
#include "pe.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t seed=0x5374617469635479;
uint64_t Random() {seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
uint8_t* active;
void **head,**dependencies;
int32_t* count;
uint8_t* gate;
unsigned mutation;
alignas(128) std::array<uint8_t,32768> heap;
uint32_t cursor,permanentCalls,failureCall;
bool actualPermanent,commitRejected,commitMutation;
unsigned permanentCase;
msm2::settings::LinearHeap* permanentHeap;
msm2::settings::LinearHeapState* permanentState;
alignas(16) std::array<uint8_t,2048> permanentLog;
std::vector<std::string> permanentNames;
std::vector<std::array<uint64_t,4>> allocations;
msm2::settings::Reader reader;
msm2::settings::HashMap* typeMap;
msm2::components::TypeMetadataState* metadata;
msm2::components::TypeBuildState* builder;
struct Event {
  const char* name;std::array<uint8_t,256> type;
  void* head;void* dependencies;int32_t count;uint8_t gate;
  bool operator==(const Event&) const=default;
};
std::vector<Event> events;
struct Services final : msm2::components::StaticTypeServices {
  void DuplicateClass(const char* name) override {
    Event event{name,{},*head,*dependencies,*count,*gate};
    std::memcpy(event.type.data(),active,event.type.size());events.push_back(event);
    if(mutation&1)*count=std::bit_cast<int32_t>(uint32_t(*count)+0x7fffffff);
    if(mutation&2)*head=active;
    if(mutation&4)*dependencies=active+0x80;
    if(mutation&8)*gate^=0x71;
    if(mutation&16)Write<uint64_t>(active+0x68,0x123456789abcdef0);
    if(mutation&32)Write<uint16_t>(active+0xdc,0x7184);
    if(mutation&64)Write<uint64_t>(active+0xc8,0x2468135713572468);
  }
} services;
void MSABI Duplicate(const char*,const char* name) {services.DuplicateClass(name);}
struct BuildServices final : msm2::components::TypeBuildServices,msm2::components::RegistryServices,msm2::settings::LinearHeapEnv {
  void BeginScratch() override {allocations.push_back({0,0,0,0});}
  void EndScratch() override {allocations.push_back({1,0,0,0});}
  void* AllocatePermanent(uint64_t bytes,uint32_t alignment,const char* label) override {
    if(std::strcmp(label,"ComponentRegistry"))std::abort();
    if(actualPermanent)return msm2::settings::AllocateLinearHeap(*permanentHeap,bytes,alignment,label,*permanentState,*this);
    allocations.push_back({2,bytes,alignment,0});
    if(++permanentCalls==failureCall)return nullptr;
    return AllocateBytes(bytes,alignment);
  }
  void* AllocateScratch(uint64_t bytes,uint32_t alignment,uint32_t flags) override {
    allocations.push_back({3,bytes,alignment,flags});return AllocateBytes(bytes,alignment);
  }
  void* AllocateBytes(uint64_t bytes,uint32_t alignment) {
    cursor=(cursor+alignment-1)&~(alignment-1);
    if(bytes>32768 || cursor+bytes+16>heap.size())std::abort();
    auto* p=heap.data()+cursor;cursor+=uint32_t(bytes)+16;return p;
  }
  void InitializeType(void* type) override {msm2::components::InitializeType(type,*metadata,reader,*this);}
  bool BuildTypes() override {return msm2::components::BuildTypes(*builder,*this);}
  [[noreturn]] void DivisionFault() override {std::abort();}
  [[noreturn]] void DivisionFault(msm2::settings::Reader&) override {std::abort();}
  [[noreturn]] void Fatal(msm2::settings::Reader&,const char*) override {std::abort();}
  void ReducedCapacity(const char*,uint32_t,int32_t,uint32_t,uint32_t) override {std::abort();}
  void DuplicateType(const char*,const char*) override {std::abort();}
  void* Allocate(void*,uint64_t,const char*,uint32_t) override {std::abort();}
  void Free(void*,void*) override {std::abort();}
  bool Commit(void* address,uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name) override {
    allocations.push_back({4,uint64_t(address),pageSize,pages});
    allocations.push_back({5,flags,uint64_t(name),0});
    if(commitMutation) {
      Write<uint32_t>(permanentHeap->b+0x18,permanentCase%32);
      Write<uint32_t>(permanentHeap->b+0x1c,permanentCase%16);
      Write<uint32_t>(permanentHeap->b+0x38,permanentCase%64);
      Write(permanentHeap->b+8,heap.data()+16);
      Write(permanentHeap->b+0x28,permanentLog.data()+152);
    }
    return !commitRejected;
  }
  void AllocationFailure(void* callback,msm2::settings::LinearHeap& storage,const char* name,uint64_t bytes) override {
    allocations.push_back({6,bytes,uint64_t(&storage),uint64_t(callback)});permanentNames.emplace_back(name);
    if(commitMutation)storage.b[0x25]^=0x13;
  }
  void LogExhausted(const char* name) override {allocations.push_back({7,uint64_t(name),0,0});}
} buildServices;
void MSABI Begin(void*) {buildServices.BeginScratch();}
void MSABI End(void*) {buildServices.EndScratch();}
void* MSABI Permanent(uint64_t bytes,uint32_t alignment,const char* label) {return buildServices.AllocatePermanent(bytes,alignment,label);}
void* MSABI Scratch(uint64_t bytes,uint32_t alignment,uint32_t flags) {return buildServices.AllocateScratch(bytes,alignment,flags);}
bool MSABI Commit(void* address,uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name) {return buildServices.Commit(address,pageSize,pages,flags,name);}
void MSABI StorageFailure(msm2::settings::LinearHeap* storage,const char* name,uint64_t bytes) {
  buildServices.AllocationFailure(reinterpret_cast<void*>(&StorageFailure),*storage,name,bytes);
}
void MSABI StorageExhausted(const char*,const char* name) {buildServices.LogExhausted(name);}
bool SamePermanentLog(const std::array<uint8_t,2048>& expectedLog) {
  auto actual=permanentLog,expected=expectedLog;
  // Authored label pointers live in PE .rdata versus C++ literals; compare their
  // contents, retaining all addresses/sizes and every unused byte of the log.
  for(size_t offset=128;offset<128+65*24;offset+=24) {
    const auto* a=Read<const char*>(actual.data()+offset);const auto* e=Read<const char*>(expected.data()+offset);
    if(bool(a)!=bool(e) || (a && std::strcmp(a,e)))return false;
    Write<uint64_t>(actual.data()+offset,0);Write<uint64_t>(expected.data()+offset,0);
  }
  return actual==expected;
}
}
int main() {
  const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
  std::array<uint8_t,12> originalAllocator;std::memcpy(originalAllocator.data(),exe.at(0x2af4460),originalAllocator.size());
  exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Duplicate));
  head=&exe.ref<void*>(0xbae4930);count=&exe.ref<int32_t>(0xbae4938);
  dependencies=&exe.ref<void*>(0xbae4940);gate=&exe.ref<uint8_t>(0x9f017b8);
  msm2::components::TypeRegistrationState state{*head,*count,*dependencies,*gate};
  auto relative=[&](uint32_t site)->void* {return exe.at(site+7+Read<int32_t>(exe.at(site+3)));};
  struct Input {uint32_t root,record;msm2::components::StaticTypeDefinition definition;};
  const std::array<Input,5> inputs{{
    {0x25ce60,0xbae4830,{static_cast<const char*>(relative(0x25ce7b)),nullptr,nullptr,relative(0x25cebe),nullptr,0x48,0x1000001,0x200}},
    {0x102e00,0xb1eff90,{static_cast<const char*>(relative(0x102e1b)),relative(0x102e73),relative(0x102e83),relative(0x102e5e),relative(0x102e99),0x140,0x90001,0x201}},
    {0x266820,0xbe27550,{static_cast<const char*>(relative(0x26683b)),relative(0x266893),relative(0x2668a3),relative(0x26687e),relative(0x2668b9),0x428,0x90100,0x201}},
    {0xf4060,0xb1e7120,{static_cast<const char*>(relative(0xf407b)),relative(0xf40d3),relative(0xf40e3),relative(0xf40be),relative(0xf40f9),0x128,0x1090001,0x201}},
    {0x2d4530,0xc2200c0,{static_cast<const char*>(relative(0x2d454b)),nullptr,nullptr,relative(0x2d458e),relative(0x2d45c2),0x60,0x1000001,0x201}}
  }};
  uint64_t checks=0,disabled=0,duplicates=0,created=0,wraps=0,retained=0;
  for(unsigned trial=0;trial<100000;++trial) {
    const auto& input=inputs[trial/20000];active=exe.at(input.record);
    const auto native=reinterpret_cast<void(MSABI*)()>(exe.at(input.root));
    Dirty(active,256);*gate=trial%6?uint8_t(Random()|1):0;
    const size_t caseTypes=trial<60000?3:inputs.size();
    *head=trial%3?exe.at(inputs[(trial+1)%caseTypes].record):nullptr;
    *dependencies=trial%5?active+0x80:nullptr;*count=std::bit_cast<int32_t>(uint32_t(Random()));
    if(trial%17==0)*count=-1;
    const bool repeat=trial%7==0;
    Write(active+0x60,inputs[(trial+2)%caseTypes].definition.name);
    Write(active+0x7c,repeat?msm2::settings::NameHash(input.definition.name):0);
    mutation=trial%128;
    std::array<uint8_t,256> before,expected;
    std::memcpy(before.data(),active,before.size());
    auto* beforeHead=*head;auto* beforeDependencies=*dependencies;
    const int32_t beforeCount=*count;const uint8_t beforeGate=*gate;
    events.clear();native();std::memcpy(expected.data(),active,expected.size());
    auto* expectedHead=*head;auto* expectedDependencies=*dependencies;
    const int32_t expectedCount=*count;const uint8_t expectedGate=*gate;const auto expectedEvents=events;
    std::memcpy(active,before.data(),before.size());*head=beforeHead;*dependencies=beforeDependencies;
    *count=beforeCount;*gate=beforeGate;events.clear();
    msm2::components::InitializeStaticType(active,input.definition,state,services);checks+=6;
    if(std::memcmp(active,expected.data(),expected.size()) || *head!=expectedHead || *dependencies!=expectedDependencies ||
        *count!=expectedCount || *gate!=expectedGate || events!=expectedEvents) {
      std::printf("FAIL component static%u root%x type%d head%d deps%d count%d/%d gate%d/%d events%zu/%zu\n",
        trial,input.root,std::memcmp(active,expected.data(),expected.size())!=0,*head!=expectedHead,*dependencies!=expectedDependencies,
        *count,expectedCount,*gate,expectedGate,events.size(),expectedEvents.size());
      for(unsigned i=0;i<expected.size();++i)if(active[i]!=expected[i]) {std::printf("first+%x:%02x/%02x\n",i,active[i],expected[i]);break;}
      return 1;
    }
    disabled+=!beforeGate;duplicates+=bool(beforeGate) && repeat;created+=bool(beforeGate) && !repeat;
    wraps+=bool(beforeGate) && !repeat && beforeCount==-1;
    if(beforeGate && !repeat) {
      // Repeated native/port constructors must run the real duplicate gate and
      // retain all already constructed bytes before the required diagnostic.
      const int32_t savedCount=*count;auto* savedHead=*head;auto* savedDependencies=*dependencies;const auto savedGate=*gate;
      std::memcpy(before.data(),active,before.size());events.clear();native();
      std::memcpy(expected.data(),active,expected.size());const auto duplicateEvents=events;
      auto* afterHead=*head;auto* afterDependencies=*dependencies;const auto afterCount=*count;const auto afterGate=*gate;
      std::memcpy(active,before.data(),before.size());*count=savedCount;*head=savedHead;*dependencies=savedDependencies;*gate=savedGate;events.clear();
      msm2::components::InitializeStaticType(active,input.definition,state,services);checks+=6;++retained;
      if(std::memcmp(active,expected.data(),expected.size()) || *count!=afterCount || *head!=afterHead ||
          *dependencies!=afterDependencies || *gate!=afterGate || events!=duplicateEvents) {std::printf("FAIL retained static%u\n",trial);return 1;}
    }
  }
  if(!disabled || !duplicates || !created || !wraps || !retained)std::abort();
  std::printf("original five hero static constructors:100000 roots+%llu retained/%llu whole-record-globals-order checks0;disabled%llu duplicates%llu created%llu wrapping-count%llu\n",
    (unsigned long long)retained,(unsigned long long)checks,(unsigned long long)disabled,(unsigned long long)duplicates,
    (unsigned long long)created,(unsigned long long)wraps);
  const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
  exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
  exe.set_import("vcruntime140.dll!memcpy",reinterpret_cast<void*>(crt.export_va("memcpy")));
  exe.patch_jump(0x2af35f0,reinterpret_cast<void*>(&Begin));exe.patch_jump(0x2af3660,reinterpret_cast<void*>(&End));
  exe.patch_jump(0x2af4460,reinterpret_cast<void*>(&Permanent));exe.patch_jump(0x2af4490,reinterpret_cast<void*>(&Scratch));
  auto& initialized=exe.ref<uint8_t>(0xbae4928);auto& limit=exe.ref<int32_t>(0xc144c08);
  typeMap=reinterpret_cast<msm2::settings::HashMap*>(exe.at(0xbae4948));
  auto* ddl=exe.at(0xc14e4b0);auto& baseUid=exe.ref<uint32_t>(0xbae48ac);
  msm2::components::TypeMetadataState metadataState{ddl,baseUid};metadata=&metadataState;
  msm2::components::TypeBuildState builderState{*head,*count,*dependencies,limit};builder=&builderState;
  const auto& constHead=reinterpret_cast<void*const* const&>(*head);
  const msm2::components::RegistryState registryState{constHead,*count,initialized};
  const auto nativeRegistry=reinterpret_cast<bool(MSABI*)(void*)>(exe.at(0x29bfcc0));
  std::array<uint32_t,64> schemaKeys;
  std::array<void*,64> schemaRows;
  std::array<std::array<uint8_t,256>,5> beforeClasses,expectedClasses;
  const auto saveClasses=[&](auto& output) {for(unsigned i=0;i<inputs.size();++i)std::memcpy(output[i].data(),exe.at(inputs[i].record),256);};
  const auto restoreClasses=[&](const auto& input) {for(unsigned i=0;i<inputs.size();++i)std::memcpy(exe.at(inputs[i].record),input[i].data(),256);};
  permanentHeap=reinterpret_cast<msm2::settings::LinearHeap*>(exe.at(0x9f162e0));
  msm2::settings::LinearHeapState linearState{exe.ref<uint64_t>(0x837c948),exe.ref<uint64_t>(0x837c938),
    reinterpret_cast<const char*>(exe.at(0x5d29e38))};permanentState=&linearState;
  uint64_t chains=0,ready=0,allocationFailures=0,noWrites=0,derivedBase=0;
  uint64_t permanentChecks=0,permanentReady=0,permanentFailures=0,commits=0,failedCommits=0,mutatingCommits=0,failureCallbacks=0;
  for(unsigned trial=0;trial<20000;++trial) {
    if(trial==10000) {
      if(!ready || !allocationFailures || !noWrites || !derivedBase)std::abort();
      std::printf("original five-class initialization -> original builder/metadata/registry:%llu roots/%llu total checks0;ready%llu allocationFailure%llu disabled%llu producedBaseUID%llu; only heap/scratch services controlled\n",
        (unsigned long long)chains,(unsigned long long)checks,(unsigned long long)ready,(unsigned long long)allocationFailures,
        (unsigned long long)noWrites,(unsigned long long)derivedBase);
      // Append after every prior input/RNG call; original permanent wrapper,
      // allocation and commit parent remain intact in this additional phase.
      actualPermanent=true;std::memcpy(exe.at(0x2af4460),originalAllocator.data(),originalAllocator.size());
      exe.patch_jump(0x3133f50,reinterpret_cast<void*>(&Commit));exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&StorageExhausted));
      exe.ref<uint64_t>(0x837c948)=64;exe.ref<uint64_t>(0x837c938)=256;
    }
    for(const auto& input:inputs) {Dirty(exe.at(input.record),256);Write<uint32_t>(exe.at(input.record)+0x7c,0);}
    Dirty(heap.data(),heap.size());Dirty(typeMap,sizeof *typeMap);
    *gate=trial%11?1:0;*count=0;*head=nullptr;*dependencies=nullptr;limit=1000000;
    schemaKeys.fill(0);schemaRows.fill(nullptr);
    for(unsigned i=0;i<inputs.size();++i) {
      if((i+trial)%4==0)continue;
      const auto name=std::string(inputs[i].definition.name)+"Prius";
      const uint32_t hash=msm2::settings::NameHash(name.c_str());
      const uint64_t product=uint64_t(hash)*0x9e3779b1;
      uint32_t slot=(uint32_t(product)^uint32_t(product>>32))%64;
      while(schemaKeys[slot] && schemaKeys[slot]!=hash)slot=(slot+1)%64;
      schemaKeys[slot]=hash;schemaRows[slot]=heap.data()+30000+i*16;
    }
    ddl[2]=1;Write(ddl+0x10,schemaKeys.data());Write(ddl+0x18,schemaRows.data());
    Write<uint32_t>(ddl+0x24,64);Write<uint32_t>(ddl+0x2c,8);
    failureCall=trial%17==0?1:trial%19==0?2:0;
    if(actualPermanent) {
      permanentCase=trial-10000;commitRejected=permanentCase%7==0;commitMutation=permanentCase%3==0;
      Dirty(permanentHeap->b,sizeof permanentHeap->b);permanentLog.fill(0);
      Dirty(permanentLog.data(),128);Dirty(permanentLog.data()+128+65*24,permanentLog.size()-128-65*24);
      Write(permanentHeap->b,"Component permanent heap");Write(permanentHeap->b+8,heap.data());
      constexpr uint32_t capacities[]{32,64,128,256,8192};
      Write(permanentHeap->b+0x10,capacities[permanentCase%5]);
      Write<uint32_t>(permanentHeap->b+0x14,permanentCase%2?64:512);Write<uint32_t>(permanentHeap->b+0x18,0);
      Write<uint32_t>(permanentHeap->b+0x1c,uint32_t(Random()%128));Write<uint32_t>(permanentHeap->b+0x20,8);
      permanentHeap->b[0x24]=uint8_t(permanentCase%4);
      Write(permanentHeap->b+0x28,permanentLog.data()+128);Write<uint32_t>(permanentHeap->b+0x30,0);
      Write<uint32_t>(permanentHeap->b+0x34,64);Write(permanentHeap->b+0x40,reinterpret_cast<void*>(&StorageFailure));
    }
    saveClasses(beforeClasses);const auto beforeHeap=heap;const auto beforeMap=*typeMap;
    const auto beforeStorage=*permanentHeap;const auto beforeLog=permanentLog;
    const uint8_t beforeInitialized=initialized;const uint8_t beforeGate=*gate;
    allocations.clear();permanentNames.clear();permanentCalls=0;cursor=actualPermanent?16384:0;
    for(const auto& input:inputs)reinterpret_cast<void(MSABI*)()>(exe.at(input.root))();
    const bool expected=nativeRegistry(typeMap);saveClasses(expectedClasses);
    const auto expectedHeap=heap;const auto expectedMap=*typeMap;const auto expectedAllocations=allocations;
    const auto expectedStorage=*permanentHeap;const auto expectedLog=permanentLog;const auto expectedNames=permanentNames;
    auto* expectedHead=*head;const int32_t expectedCount=*count;const uint8_t expectedInitialized=initialized;
    restoreClasses(beforeClasses);heap=beforeHeap;*typeMap=beforeMap;
    *permanentHeap=beforeStorage;permanentLog=beforeLog;
    initialized=beforeInitialized;*gate=beforeGate;*head=nullptr;*count=0;*dependencies=nullptr;
    allocations.clear();permanentNames.clear();permanentCalls=0;cursor=actualPermanent?16384:0;
    for(const auto& input:inputs)msm2::components::InitializeStaticType(exe.at(input.record),input.definition,state,services);
    const bool actual=msm2::components::InitializeRegistry(*typeMap,registryState,reader,buildServices);
    std::array<std::array<uint8_t,256>,5> actualClasses;saveClasses(actualClasses);
    if(actualPermanent)permanentChecks+=11;else {checks+=8;++chains;}
    if(actual!=expected || actualClasses!=expectedClasses || heap!=expectedHeap || std::memcmp(typeMap,&expectedMap,sizeof *typeMap) ||
        *head!=expectedHead || *count!=expectedCount || initialized!=expectedInitialized || allocations!=expectedAllocations ||
        (actualPermanent && (std::memcmp(permanentHeap->b,expectedStorage.b,sizeof expectedStorage.b) || !SamePermanentLog(expectedLog) || permanentNames!=expectedNames))) {
      std::printf("FAIL static→registry%u result%d/%d records%d heap%d map%d head%d count%d/%d initialized%d calls%d storage%d log%d names%d\n",trial,
        actual,expected,actualClasses!=expectedClasses,heap!=expectedHeap,std::memcmp(typeMap,&expectedMap,sizeof *typeMap)!=0,
        *head!=expectedHead,*count,expectedCount,initialized!=expectedInitialized,allocations!=expectedAllocations,
        actualPermanent && std::memcmp(permanentHeap->b,expectedStorage.b,sizeof expectedStorage.b)!=0,
        actualPermanent && !SamePermanentLog(expectedLog),permanentNames!=expectedNames);return 1;
    }
    if(actualPermanent) {
      permanentReady+=actual && beforeGate;permanentFailures+=!actual;
      for(const auto& call:allocations)if(call[0]==4) {++commits;failedCommits+=commitRejected;mutatingCommits+=commitMutation;}
      failureCallbacks+=permanentNames.size();
    } else {ready+=actual && beforeGate;allocationFailures+=!actual;noWrites+=!beforeGate;}
    if(beforeGate) {
      if(baseUid!=msm2::settings::NameHash(inputs[0].definition.name))std::abort();
      if(!actualPermanent)++derivedBase;
    }
  }
  if(!permanentReady || !permanentFailures || !commits || !failedCommits || !mutatingCommits || !failureCallbacks)std::abort();
  std::printf("original five-class -> registry -> permanent allocator:10000 roots/%llu added state/order/log checks0;ready%llu failures%llu commits%llu rejectedCommits%llu mutatingCommits%llu failureCallbacks%llu; prior1108568 checks unchanged, scratch/OS commit required\n",
    (unsigned long long)permanentChecks,(unsigned long long)permanentReady,(unsigned long long)permanentFailures,(unsigned long long)commits,
    (unsigned long long)failedCommits,(unsigned long long)mutatingCommits,(unsigned long long)failureCallbacks);
  // Original class registration supplies its real +d0 constructor, rather
  // than a controlled callback or a fabricated runtime class binding.
  *gate=1;*head=nullptr;*count=0;*dependencies=nullptr;
  Write<uint32_t>(exe.at(inputs[0].record)+0x7c,0);
  reinterpret_cast<void(MSABI*)()>(exe.at(inputs[0].root))();
  const auto nativeConstruct=reinterpret_cast<void(MSABI*)(void*)>(Read<void*>(exe.at(inputs[0].record)+0xd0));
  if(reinterpret_cast<void*>(nativeConstruct)!=exe.at(0x29ba280))std::abort();
  const void* componentVtable=relative(0x29ba286);
  alignas(16) std::array<uint8_t,128> component;
  uint64_t componentChecks=0;
  for(unsigned trial=0;trial<50000;++trial) {
    Dirty(component.data(),component.size());const auto before=component;
    auto* object=component.data()+trial%16;
    nativeConstruct(object);const auto expected=component;component=before;
    msm2::components::Construct(object,componentVtable);++componentChecks;
    if(component!=expected) {std::printf("FAIL base Component constructor%u offset%u\n",trial,trial%16);return 1;}
  }
  std::printf("original base Component constructor +original handle leaf:50000 roots/%llu full-object/guard/retained-byte checks0; supplied callable vtable required\n",(unsigned long long)componentChecks);
  Write<uint32_t>(exe.at(inputs[1].record)+0x7c,0);
  reinterpret_cast<void(MSABI*)()>(exe.at(inputs[1].root))();
  const auto nativeHeroConstruct=reinterpret_cast<void(MSABI*)(void*)>(Read<void*>(exe.at(inputs[1].record)+0xd0));
  if(reinterpret_cast<void*>(nativeHeroConstruct)!=exe.at(0xf017c0))std::abort();
  const void* heroLocalVtable=relative(0xf017e5);
  alignas(16) std::array<uint8_t,0x180> hero;
  uint64_t heroChecks=0;
  for(unsigned trial=0;trial<50000;++trial) {
    Dirty(hero.data(),hero.size());const auto before=hero;auto* object=hero.data()+trial%16;
    nativeHeroConstruct(object);const auto expected=hero;hero=before;
    msm2::components::ConstructHero(object,componentVtable,heroLocalVtable);++heroChecks;
    if(hero!=expected) {std::printf("FAIL HeroLocal constructor%u offset%u\n",trial,trial%16);return 1;}
  }
  std::printf("original HeroLocal class +d0 -> full object constructor:50000 roots/%llu full-object/guard/retained-byte checks0; actual Actor/cache and callable vtables required\n",(unsigned long long)heroChecks);
  // Complete the same five-class family with actual registered constructors;
  // old base/HeroLocal records and RNG inputs above stay unchanged.
  enum class Kind {Base,Hero,Physics};
  struct Extra {unsigned input;uint32_t constructor,vtableSite;Kind kind;};
  const std::array<Extra,3> extras{{
    {3,0xef68a0,0xef68c5,Kind::Hero},
    {4,0x347ccb0,0x347ccd3,Kind::Base},
    {2,0x2be3e80,0x2be3ead,Kind::Physics}}};
  alignas(16) std::array<uint8_t,0x480> extraObject;
  for(const auto& extra:extras) {
    const auto& input=inputs[extra.input];
    Write<uint32_t>(exe.at(input.record)+0x7c,0);
    reinterpret_cast<void(MSABI*)()>(exe.at(input.root))();
    const auto original=reinterpret_cast<void(MSABI*)(void*)>(Read<void*>(exe.at(input.record)+0xd0));
    if(reinterpret_cast<void*>(original)!=exe.at(extra.constructor))std::abort();
    const void* vtable=relative(extra.vtableSite);
    for(unsigned trial=0;trial<50000;++trial) {
      Dirty(extraObject.data(),extraObject.size());const auto before=extraObject;auto* object=extraObject.data()+trial%16;
      original(object);const auto expected=extraObject;extraObject=before;
      switch(extra.kind) {
        case Kind::Base:msm2::components::Construct(object,vtable);break;
        case Kind::Hero:msm2::components::ConstructHero(object,componentVtable,vtable);break;
        case Kind::Physics:msm2::components::ConstructPhysics(object,componentVtable,vtable);break;
      }
      if(extraObject!=expected) {std::printf("FAIL %s object constructor%u offset%u\n",input.definition.name,trial,trial%16);return 1;}
    }
    std::printf("original %s class +d0 -> full object constructor:50000 full-object/guard/retained-byte checks0; callable class bindings required\n",input.definition.name);
  }
  // Append after all prior five-class inputs/RNG. Both installed BODY assets
  // reference this sixth class; its original static/constructor/helpers stay intact.
  const Input animation{0x250380,0xba9e3a0,
    {static_cast<const char*>(relative(0x25039b)),relative(0x2503d8),nullptr,relative(0x2503e6),relative(0x250422),
      0xe08,0x10040,1,{relative(0x2503f6),relative(0x25040d),relative(0x250429),relative(0x250442),relative(0x250450)},0x80}};
  if(msm2::settings::NameHash(animation.definition.name)!=0xeff0c38f || animation.definition.constructor!=exe.at(0x28cac10))std::abort();
  exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Duplicate));
  active=exe.at(animation.record);
  const auto nativeAnimationType=reinterpret_cast<void(MSABI*)()>(exe.at(animation.root));
  uint64_t animationStaticChecks=0,animationDisabled=0,animationDuplicates=0,animationCreated=0;
  for(unsigned trial=0;trial<20000;++trial) {
    Dirty(active,256);*gate=trial%6?uint8_t(Random()|1):0;
    *head=trial%3?exe.at(inputs[trial%inputs.size()].record):nullptr;
    *dependencies=trial%5?active+0x80:nullptr;*count=std::bit_cast<int32_t>(uint32_t(Random()));
    if(trial%17==0)*count=-1;
    Write(active+0x60,inputs[trial%inputs.size()].definition.name);
    Write<uint32_t>(active+0x7c,trial%7?0:0xeff0c38f);mutation=trial%128;
    std::array<uint8_t,256> before,expected;std::memcpy(before.data(),active,before.size());
    auto* beforeHead=*head;auto* beforeDependencies=*dependencies;const auto beforeCount=*count;const auto beforeGate=*gate;
    events.clear();nativeAnimationType();std::memcpy(expected.data(),active,expected.size());
    auto* afterHead=*head;auto* afterDependencies=*dependencies;const auto afterCount=*count;const auto afterGate=*gate;const auto afterEvents=events;
    std::memcpy(active,before.data(),before.size());*head=beforeHead;*dependencies=beforeDependencies;*count=beforeCount;*gate=beforeGate;events.clear();
    msm2::components::InitializeStaticType(active,animation.definition,state,services);animationStaticChecks+=6;
    if(std::memcmp(active,expected.data(),expected.size()) || *head!=afterHead || *dependencies!=afterDependencies ||
        *count!=afterCount || *gate!=afterGate || events!=afterEvents) {
      std::printf("FAIL AnimController static%u\n",trial);
      for(unsigned i=0;i<expected.size();++i)if(active[i]!=expected[i]) {std::printf("first+%x:%02x/%02x\n",i,active[i],expected[i]);break;}
      return 1;
    }
    animationDisabled+=!beforeGate;animationDuplicates+=bool(beforeGate) && trial%7==0;animationCreated+=bool(beforeGate) && trial%7!=0;
  }
  if(!animationDisabled || !animationDuplicates || !animationCreated)std::abort();
  std::printf("original AnimController static:20000 roots/%llu whole-record/globals/order checks0;disabled%llu duplicates%llu created%llu; prior five-class RNG unchanged\n",
    (unsigned long long)animationStaticChecks,(unsigned long long)animationDisabled,(unsigned long long)animationDuplicates,(unsigned long long)animationCreated);
  *gate=1;*head=nullptr;*count=0;*dependencies=nullptr;Write<uint32_t>(active+0x7c,0);nativeAnimationType();
  const auto nativeAnimationConstruct=reinterpret_cast<void(MSABI*)(void*)>(Read<void*>(active+0xd0));
  if(reinterpret_cast<void*>(nativeAnimationConstruct)!=exe.at(0x28cac10))std::abort();
  const void* controllerVtable=relative(0x28cac3d);
  alignas(16) std::array<uint8_t,0xe80> controller;
  for(unsigned trial=0;trial<50000;++trial) {
    Dirty(controller.data(),controller.size());const auto before=controller;auto* object=controller.data()+trial%16;
    nativeAnimationConstruct(object);const auto expected=controller;controller=before;
    msm2::components::ConstructAnimController(object,componentVtable,controllerVtable);
    if(controller!=expected) {
      std::printf("FAIL AnimController object%u offset%u\n",trial,trial%16);
      for(unsigned i=0;i<expected.size();++i)if(controller[i]!=expected[i]) {std::printf("first+%x:%02x/%02x\n",i,controller[i],expected[i]);break;}
      return 1;
    }
  }
  std::printf("original AnimController class+d0 -> full constructor+graph header/RNG leaves:50000 full-object/guard/retained-byte checks0; no clock or allocator defaults\n");
  // Six native classes produce the actual registry, metadata and ordered type
  // table together. Old five-class fixtures above are not regenerated or widened.
  const std::array<Input,6> allInputs{{inputs[0],inputs[1],inputs[2],inputs[3],inputs[4],animation}};
  std::array<std::array<uint8_t,256>,6> sixBefore,sixExpected,sixActual;
  const auto saveSix=[&](auto& output) {for(size_t i=0;i<allInputs.size();++i)std::memcpy(output[i].data(),exe.at(allInputs[i].record),256);};
  const auto restoreSix=[&](const auto& input) {for(size_t i=0;i<allInputs.size();++i)std::memcpy(exe.at(allInputs[i].record),input[i].data(),256);};
  actualPermanent=false;exe.patch_jump(0x2af4460,reinterpret_cast<void*>(&Permanent));
  uint64_t sixReady=0,sixFailures=0,sixDisabled=0,sixLookup=0,sixChecks=0;
  for(unsigned trial=0;trial<10000;++trial) {
    for(const auto& input:allInputs) {Dirty(exe.at(input.record),256);Write<uint32_t>(exe.at(input.record)+0x7c,0);}
    Dirty(heap.data(),heap.size());Dirty(typeMap,sizeof *typeMap);
    *gate=trial%11?1:0;*head=nullptr;*count=0;*dependencies=nullptr;limit=1000000;
    schemaKeys.fill(0);schemaRows.fill(nullptr);
    for(size_t i=0;i<allInputs.size();++i) {
      if((i+trial)%4==0)continue;
      const auto name=std::string(allInputs[i].definition.name)+"Prius";
      const uint32_t hash=msm2::settings::NameHash(name.c_str());const uint64_t product=uint64_t(hash)*0x9e3779b1;
      uint32_t slot=(uint32_t(product)^uint32_t(product>>32))%64;
      while(schemaKeys[slot] && schemaKeys[slot]!=hash)slot=(slot+1)%64;
      schemaKeys[slot]=hash;schemaRows[slot]=heap.data()+30000+i*16;
    }
    ddl[2]=1;Write(ddl+0x10,schemaKeys.data());Write(ddl+0x18,schemaRows.data());Write<uint32_t>(ddl+0x24,64);Write<uint32_t>(ddl+0x2c,8);
    failureCall=trial%17==0?1:trial%19==0?2:0;
    saveSix(sixBefore);const auto beforeHeap=heap;const auto beforeMap=*typeMap;const auto beforeInitialized=initialized,beforeGate=*gate;
    allocations.clear();permanentNames.clear();permanentCalls=0;cursor=0;
    for(const auto& input:allInputs)reinterpret_cast<void(MSABI*)()>(exe.at(input.root))();
    const bool expected=nativeRegistry(typeMap);saveSix(sixExpected);
    const auto expectedHeap=heap;const auto expectedMap=*typeMap;const auto expectedAllocations=allocations;
    auto* expectedHead=*head;const auto expectedCount=*count;const auto expectedInitialized=initialized;
    restoreSix(sixBefore);heap=beforeHeap;*typeMap=beforeMap;initialized=beforeInitialized;*gate=beforeGate;*head=nullptr;*count=0;*dependencies=nullptr;
    allocations.clear();permanentNames.clear();permanentCalls=0;cursor=0;
    for(const auto& input:allInputs)msm2::components::InitializeStaticType(exe.at(input.record),input.definition,state,services);
    const bool actual=msm2::components::InitializeRegistry(*typeMap,registryState,reader,buildServices);saveSix(sixActual);sixChecks+=8;
    if(actual!=expected || sixActual!=sixExpected || heap!=expectedHeap || std::memcmp(typeMap,&expectedMap,sizeof *typeMap) ||
        *head!=expectedHead || *count!=expectedCount || initialized!=expectedInitialized || allocations!=expectedAllocations) {
      std::printf("FAIL six-class registry%u result%d/%d records%d heap%d map%d count%d/%d calls%d\n",trial,actual,expected,
        sixActual!=sixExpected,heap!=expectedHeap,std::memcmp(typeMap,&expectedMap,sizeof *typeMap)!=0,*count,expectedCount,allocations!=expectedAllocations);return 1;
    }
    if(actual && beforeGate) {
      if(baseUid!=msm2::settings::NameHash(inputs[0].definition.name))std::abort();
      const auto lookup=msm2::components::LookupType(*typeMap,constHead,0xeff0c38f,reader,buildServices);++sixChecks;
      if(lookup!=exe.at(animation.record)) {std::printf("FAIL produced AnimController registry%u\n",trial);return 1;}
      ++sixLookup;
    }
    sixReady+=actual && beforeGate;sixFailures+=!actual;sixDisabled+=!beforeGate;
  }
  if(!sixReady || !sixFailures || !sixDisabled || !sixLookup)std::abort();
  std::printf("original six-class -> Build/Prius/registry -> AnimController lookup:10000 roots/%llu added whole-state/order checks0;ready%llu failures%llu disabled%llu actualLookup%llu; actual DDL/heap/callable class bindings required\n",
    (unsigned long long)sixChecks,(unsigned long long)sixReady,(unsigned long long)sixFailures,(unsigned long long)sixDisabled,(unsigned long long)sixLookup);
}
