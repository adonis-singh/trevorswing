// Original 29bfcc0 plus unpatched CRC/map constructor/setup/find/insert;
// registered type builder, permanent heap and diagnostics remain services.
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
uint64_t seed=0x436f6d7052656749;
uint64_t Random() {seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
alignas(128) std::array<uint8_t,16384> memory;
msm2::settings::HashMap* map;
int32_t* count;
void* const** types;
uint8_t* initialized;
unsigned mutation;
bool buildFailed,allocationFailed;
int32_t builtCount;
constexpr const char* names[]{"Hero", "PhysicsComponent", "hero", "", nullptr,
    "NativeAnimGraph", "SkinComponent", "PhysicsComponent", "\xff\xa0raw", "MSM2"};
struct Event {
  uint32_t kind;uint64_t bytes;uint32_t alignment;std::string first,second;
  std::array<uint8_t,48> map;
  std::array<uint8_t,16384> memory;
  int32_t count;void*const* types;uint8_t initialized;
  bool operator==(const Event&) const=default;
};
std::vector<Event> events;
msm2::settings::Reader reader;
struct Services final : msm2::components::RegistryServices {
  void Log(uint32_t kind,uint64_t bytes=0,uint32_t alignment=0,const char* first="",const char* second="") {
    Event e{kind,bytes,alignment,first?first:"<null>",second?second:"<null>",{},memory,*count,*types,*initialized};
    std::memcpy(e.map.data(),map,sizeof *map);events.push_back(e);
  }
  bool BuildTypes() override {
    Log(0);
    if(mutation&1)*count=builtCount;
    if(mutation&2)*types=reinterpret_cast<void*const*>(memory.data()+4352);
    if(mutation&4)*initialized^=0x65;
    return !buildFailed;
  }
  void* AllocatePermanent(uint64_t bytes,uint32_t alignment,const char* label) override {
    Log(1,bytes,alignment,label);
    if(bytes>4096 || alignment!=128 || std::strcmp(label,"ComponentRegistry"))std::abort();
    if(mutation&8)*count=builtCount;
    if(mutation&16)*types=reinterpret_cast<void*const*>(memory.data()+4096);
    if(mutation&32)Write(memory.data()+0x60,names[mutation%std::size(names)]);
    return allocationFailed?nullptr:memory.data()+8192;
  }
  void DuplicateType(const char* previous,const char* current) override {
    Log(2,0,0,previous,current);
    if(mutation&64)*count=3;
    if(mutation&128)*types=reinterpret_cast<void*const*>(memory.data()+4352);
    if(mutation&256)*initialized^=0x16;
  }
  [[noreturn]] void Fatal(msm2::settings::Reader&,const char*) override {std::abort();}
  [[noreturn]] void DivisionFault(msm2::settings::Reader&) override {std::abort();}
  void* Allocate(void*,uint64_t,const char*,uint32_t) override {std::abort();}
  void Free(void*,void*) override {std::abort();}
} services;
bool MSABI BuildTypes() {return services.BuildTypes();}
void* MSABI Allocate(uint64_t bytes,uint32_t alignment,const char* label) {return services.AllocatePermanent(bytes,alignment,label);}
void MSABI Duplicate(const char*,const char* previous,const char* current) {services.DuplicateType(previous,current);}
}
int main() {
  const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
  const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
  exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
  exe.set_import("vcruntime140.dll!memcpy",reinterpret_cast<void*>(crt.export_va("memcpy")));
  exe.patch_jump(0x29bfdf0,reinterpret_cast<void*>(&BuildTypes));
  exe.patch_jump(0x2af4460,reinterpret_cast<void*>(&Allocate));
  exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Duplicate));
  map=reinterpret_cast<msm2::settings::HashMap*>(exe.at(0xbae4948));
  count=&exe.ref<int32_t>(0xbae4938);types=&exe.ref<void*const*>(0xbae4930);initialized=&exe.ref<uint8_t>(0xbae4928);
  msm2::components::RegistryState state{*types,*count,*initialized};
  const auto native=reinterpret_cast<bool(MSABI*)(void*)>(exe.at(0x29bfcc0));
  uint64_t checks=0,builders=0,allocations=0,duplicates=0,early=0,successes=0,failed=0,negative=0,wrapped=0;
  constexpr int32_t counts[]{0,1,2,3,4,8,13,17,32,-1,0x40000000,0x7fffffff};
  for(unsigned trial=0;trial<60000;++trial) {
    Dirty(memory.data(),memory.size());Dirty(map,sizeof *map);
    *count=counts[trial%std::size(counts)];builtCount=int32_t(trial%33);
    mutation=trial%512;buildFailed=trial%17==0;allocationFailed=trial%19==0;
    // Huge initial values are read only for the native wrapping capacity edge;
    // actual allocator then publishes a bounded retained table/count.
    if(*count>=0x40000000)mutation|=8;
    if(trial%71==0)builtCount=-1;
    *types=reinterpret_cast<void*const*>(memory.data()+4096);*initialized=uint8_t(Random());
    for(unsigned i=0;i<32;++i) {
      auto* type=memory.data()+i*128;
      Write(type+0x60,names[(i+trial)%std::size(names)]);
      Write(memory.data()+4096+i*8,type);Write(memory.data()+4352+i*8,memory.data()+((i+3)%32)*128);
    }
    const auto beforeMap=*map;const auto beforeMemory=memory;
    const int32_t beforeCount=*count;auto* beforeTypes=*types;const uint8_t beforeInitialized=*initialized;
    events.clear();const bool expected=native(map);
    const auto expectedMap=*map;const auto expectedMemory=memory;
    const int32_t expectedCount=*count;auto* expectedTypes=*types;const uint8_t expectedInitialized=*initialized;
    const auto expectedEvents=events;
    *map=beforeMap;memory=beforeMemory;*count=beforeCount;*types=beforeTypes;*initialized=beforeInitialized;events.clear();
    const bool actual=msm2::components::InitializeRegistry(*map,state,reader,services);checks+=7;
    if(actual!=expected || std::memcmp(map,&expectedMap,sizeof *map) || memory!=expectedMemory ||
       *count!=expectedCount || *types!=expectedTypes || *initialized!=expectedInitialized || events!=expectedEvents) {
      std::printf("FAIL component registry%u result%d/%d map%d heap%d count%d/%d types%d flag%d events%zu/%zu\n",
          trial,actual,expected,std::memcmp(map,&expectedMap,sizeof *map)!=0,memory!=expectedMemory,
          *count,expectedCount,*types!=expectedTypes,*initialized!=expectedInitialized,events.size(),expectedEvents.size());
      for(size_t i=0;i<std::min(events.size(),expectedEvents.size());++i)if(events[i]!=expectedEvents[i]) {
        const auto& a=events[i];const auto& b=expectedEvents[i];
        std::printf("event%zu kind%u/%u bytes%llu/%llu alignment%u/%u count%d/%d types%d initialized%d map%d heap%d names%d/%d\n",
            i,a.kind,b.kind,(unsigned long long)a.bytes,(unsigned long long)b.bytes,a.alignment,b.alignment,
            a.count,b.count,a.types!=b.types,a.initialized!=b.initialized,a.map!=b.map,a.memory!=b.memory,
            a.first!=b.first,a.second!=b.second);break;
      }
      return 1;
    }
    early+=beforeCount==0;negative+=beforeCount<0;wrapped+=beforeCount>=0x40000000;successes+=actual;failed+=!actual;
    for(const auto& event:events) {builders+=event.kind==0;allocations+=event.kind==1;duplicates+=event.kind==2;}
  }
  if(!builders || !allocations || !duplicates || !early || !successes || !failed || !negative || !wrapped)std::abort();
  std::printf("component registry original:60000 retained roots/%llu state-heap-globals-result-order checks0;builder%llu alloc%llu duplicates%llu early%llu success%llu failed%llu negative%llu wrapped%llu\n",
      (unsigned long long)checks,(unsigned long long)builders,(unsigned long long)allocations,(unsigned long long)duplicates,
      (unsigned long long)early,(unsigned long long)successes,(unsigned long long)failed,(unsigned long long)negative,(unsigned long long)wrapped);
}
