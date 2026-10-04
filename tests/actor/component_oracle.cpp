// Original 29bf5a0 -> 29bf720 and 29bf510; registry/heap/references controlled,
// original parents, temporary stack arrays and installed UCRT copies retained.
#include "msm2/components.h"
#include "msm2/settings.h"
#include "pe.h"
#include <asm/prctl.h>
#include <algorithm>
#include <array>
#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <pthread.h>
#include <sys/syscall.h>
#include <unistd.h>

#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t seed=0x436f6d706f6e656e;
uint64_t Random() {seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
alignas(16) std::array<uint8_t,64> list;
alignas(16) std::array<uint8_t,128*32> entries;
alignas(16) std::array<uint8_t,262144> memory;
std::array<const void*,128> payloads;
uint8_t *allocation,*activeEntry;
size_t allocationExtent;
void* registry;
uint32_t mutation,lookupIndex,releaseIndex;
bool failed,missingAll;
bool actualRegistry=false;
bool actualReferences=false;
void* referenceType;
uint8_t* currentReference;
msm2::settings::HashMap* typeMap;
void* const* const* typeTable;
msm2::settings::Reader mapReader;
struct DivisionFault {};
struct MapErrors final : msm2::settings::Errors {
  [[noreturn]] void Fatal(msm2::settings::Reader&,const char*) override {std::abort();}
  [[noreturn]] void DivisionFault(msm2::settings::Reader&) override {throw ::DivisionFault{};}
} mapErrors;
sigjmp_buf nativeFault;
void DivisionSignal(int) {siglongjmp(nativeFault,1);}
struct Event {
  uint32_t kind;uint64_t value;uint32_t alignment;std::string label;
  std::array<uint8_t,64> list;
  std::array<uint8_t,32> entry;
  bool operator==(const Event&) const=default;
};
std::vector<Event> events;
struct Services final : msm2::components::Services,msm2::components::ReferenceServices {
  void Log(uint32_t kind,uint64_t value,const char* label="",uint32_t alignment=0) {
    Event e{kind,value,alignment,label,list,{}};
    if(activeEntry)std::copy_n(activeEntry,32,e.entry.begin());
    events.push_back(e);
  }
  void* LookupType(uint32_t hash) override {
    if(actualRegistry)return msm2::components::LookupType(*typeMap,*typeTable,hash,mapReader,mapErrors);
    activeEntry=entries.data()+size_t(lookupIndex++)*32;
    Log(0,hash);
    if(mutation&1)Write<uint32_t>(activeEntry+0x18,Read<uint32_t>(activeEntry+0x18)&~1u);
    if(mutation&2)Write<uint32_t>(activeEntry+0x10,Read<uint32_t>(activeEntry+0x10)^0x17123456);
    if(mutation&4)Write<uint64_t>(list.data()+0x20,RandomMutation());
    return missingAll || (hash%5==0)?nullptr:reinterpret_cast<void*>(uintptr_t(0x12340000)+uint64_t(hash)*16);
  }
  static uint64_t RandomMutation() {return 0x7abcdef012345678;}  // identical callback state, no oracle-dependent RNG
  void* Allocate(uint64_t bytes,const char* label,uint32_t alignment) override {
    activeEntry=nullptr;Log(1,bytes,label,alignment);
    if(bytes>allocationExtent || alignment!=16 ||
       std::strcmp(label,"ComponentPriusList Init"))std::abort();
    if(mutation&8) {
      Write<uint64_t>(entries.data(),Read<uint64_t>(entries.data())^0xc123);
      // Keep payload extent safe; the original reads it after allocation.
      Write<uint32_t>(entries.data()+0x18,Read<uint32_t>(entries.data()+0x18)&~15u);
    }
    return failed?nullptr:allocation;
  }
  void ReleaseReference(void* object) override {
    if(actualReferences) {msm2::components::ReleaseReference(object,*this);return;}
    activeEntry=nullptr;Log(2,uintptr_t(object));++releaseIndex;
    if(mutation&1)Write(list.data()+8,memory.data()+196608);
    if(mutation&2)Write<uint16_t>(list.data()+0x10,0);
    if(mutation&4)Write<uint16_t>(list.data()+0x12,0);
    if(mutation&8)Write<uint16_t>(list.data()+0x12,73);
    if(mutation&16)memory[250000]^=uint8_t(releaseIndex);
  }
  void Free(void* p) override {
    activeEntry=nullptr;Log(3,uintptr_t(p));
    if(mutation&32)Write<uint64_t>(list.data()+0x20,0x9988776655443322);
  }
  void DeleteObject(void* type,void* object) override {
    if(type!=referenceType)std::abort();
    const uintptr_t offset=uintptr_t(object)-uintptr_t(memory.data()+48000);
    if(offset>256 || offset%16)std::abort();
    currentReference=memory.data()+32768+offset*2;
    activeEntry=nullptr;Log(4,uintptr_t(object));
    if(mutation&1)Write(list.data()+8,memory.data()+196608);
    if(mutation&2)Write<uint16_t>(list.data()+0x10,0);
    if(mutation&4)Write<uint16_t>(list.data()+0x12,0);
    if(mutation&8)Write<uint16_t>(list.data()+0x12,73);
    if(mutation&16)Write<uint64_t>(currentReference+0x10,0x12345678);
    if(mutation&32)Write<uint32_t>(currentReference+8,17);
  }
  void FreeReference(void* reference) override {Free(reference);}
} services;
void* MSABI Lookup(void* owner,uint32_t hash) {if(owner!=registry)std::abort();return services.LookupType(hash);}
void* MSABI Allocate(uint64_t bytes,const char* label,uint32_t alignment) {return services.Allocate(bytes,label,alignment);}
void MSABI Release(void* object) {services.ReleaseReference(object);}
void MSABI Free(void* p) {services.Free(p);}
void MSABI DeleteObject(void* object) {services.DeleteObject(referenceType,object);}
uint64_t checks=0,roots=0,lookups=0,allocations=0,failures=0,empty=0,releases=0,frees=0,
         liveRereads=0,extentWraps=0,aliasCases=0;
template<class Native,class Port> bool Compare(Native native,Port port,const char* label,unsigned trial) {
  const auto beforeList=list;const auto beforeEntries=entries;const auto beforeMemory=memory;
  lookupIndex=releaseIndex=0;activeEntry=nullptr;events.clear();
  const bool expected=native();
  const auto expectedList=list;const auto expectedEntries=entries;const auto expectedMemory=memory;
  const auto expectedEvents=events;
  list=beforeList;entries=beforeEntries;memory=beforeMemory;
  lookupIndex=releaseIndex=0;activeEntry=nullptr;events.clear();
  const bool actual=port();checks+=5;++roots;
  if(actual!=expected || list!=expectedList || entries!=expectedEntries || memory!=expectedMemory || events!=expectedEvents) {
    std::printf("FAIL component %s trial%u result%d/%d list%d entries%d memory%d events%zu/%zu\n",label,trial,
        actual,expected,list!=expectedList,entries!=expectedEntries,memory!=expectedMemory,events.size(),expectedEvents.size());
    for(size_t i=0;i<list.size();++i)if(list[i]!=expectedList[i]) {
      std::printf("list+%zx native%02x port%02x\n",i,expectedList[i],list[i]);break;
    }
    for(size_t i=0;i<memory.size();++i)if(memory[i]!=expectedMemory[i]) {
      std::printf("heap+%zx native%02x port%02x\n",i,expectedMemory[i],memory[i]);break;
    }
    for(size_t i=0;i<std::min(events.size(),expectedEvents.size());++i)if(events[i]!=expectedEvents[i]) {
      std::printf("event%zu kind%u/%u value%llu/%llu header%d entry%d\n",i,events[i].kind,expectedEvents[i].kind,
        (unsigned long long)events[i].value,(unsigned long long)expectedEvents[i].value,
        events[i].list!=expectedEvents[i].list,events[i].entry!=expectedEvents[i].entry);break;
    }
    std::exit(1);
  }
  for(const auto& e:events) {lookups+=e.kind==0;allocations+=e.kind==1;releases+=e.kind==2;frees+=e.kind==3;}
  failures+=!actual;empty+=Read<uint16_t>(list.data()+0x10)==0;
  return actual;
}
}
int main() {
  // Original __chkstk reads TEB.StackLimit. Supply this thread's real mapped
  // stack bounds and retain the original probe, rather than patching it away.
  alignas(16) std::array<uint8_t,0x100> teb{};
  pthread_attr_t threadAttributes;void* stackBase=nullptr;size_t stackBytes=0;
  if(pthread_getattr_np(pthread_self(),&threadAttributes) ||
     pthread_attr_getstack(&threadAttributes,&stackBase,&stackBytes))std::abort();
  pthread_attr_destroy(&threadAttributes);
  Write(teb.data()+8,reinterpret_cast<void*>(uintptr_t(stackBase)+stackBytes));
  Write(teb.data()+0x10,stackBase);
  uintptr_t priorGs=0;
  if(syscall(SYS_arch_prctl,ARCH_GET_GS,&priorGs) || syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()))std::abort();
  struct RestoreGs {uintptr_t prior;~RestoreGs(){if(syscall(SYS_arch_prctl,ARCH_SET_GS,prior))std::abort();}} restoreGs{priorGs};
  const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
  const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
  exe.set_import("vcruntime140.dll!memcpy",reinterpret_cast<void*>(crt.export_va("memcpy")));
  exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
  registry=exe.at(0xbae4948);
  typeMap=reinterpret_cast<msm2::settings::HashMap*>(registry);
  typeTable=reinterpret_cast<void* const* const*>(exe.at(0xbae4930));
  std::array<uint8_t,12> originalLookup;
  std::copy_n(exe.at(0x29bfbe0),originalLookup.size(),originalLookup.begin());
  std::array<uint8_t,12> originalRelease;
  std::copy_n(exe.at(0x29ba8f0),originalRelease.size(),originalRelease.begin());
  exe.patch_jump(0x29bfbe0,reinterpret_cast<void*>(&Lookup));
  exe.patch_jump(0x2af3e10,reinterpret_cast<void*>(&Allocate));
  exe.patch_jump(0x29ba8f0,reinterpret_cast<void*>(&Release));
  exe.patch_jump(0x2af3ee0,reinterpret_cast<void*>(&Free));
  const auto nativeInit=reinterpret_cast<bool(MSABI*)(void*,const void*,int32_t,const void*)>(exe.at(0x29bf5a0));
  const auto nativePointers=reinterpret_cast<bool(MSABI*)(void*,const void*,const void*const*,int32_t,const void*)>(exe.at(0x29bf720));
  const auto nativeDestroy=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x29bf510));
  for(unsigned trial=0;trial<30000;++trial) {
    Dirty(list.data(),list.size());Dirty(entries.data(),entries.size());Dirty(memory.data(),memory.size());
    const int32_t count=int32_t(trial%34);mutation=trial%64;failed=trial%17==0;missingAll=trial%19==0;
    allocation=memory.data()+65536;allocationExtent=memory.size()-65536;
    for(int32_t i=0;i<count;++i) {
      auto* e=entries.data()+i*32;
      Write<uint32_t>(e+0xc,uint32_t(Random()));Write<uint32_t>(e+0x14,uint32_t(i)*512);
      Write<uint32_t>(e+0x18,i%7==0?0:uint32_t(Random()%257));payloads[i]=memory.data()+i*512;
      // The native pointer initializer receives caller-owned sources independent of offsets.
      if(trial%2)payloads[i]=memory.data()+((i+3)%34)*512;
    }
    const bool ok=Compare([&] {return trial%2?nativePointers(list.data(),entries.data(),payloads.data(),count,memory.data()):
        nativeInit(list.data(),entries.data(),count,memory.data());},[&] {return trial%2?
        msm2::components::InitPointers(list.data(),entries.data(),payloads.data(),count,memory.data(),services):
        msm2::components::Init(list.data(),entries.data(),count,memory.data(),services);},"init",trial);
    if(ok) {
      const uint16_t rows=Read<uint16_t>(list.data()+0x10);
      for(uint32_t i=0;i<rows;++i) {
        const uintptr_t object=(i+trial)%3?0x11110000+uintptr_t(i)*64:0;
        Write<uint64_t>(allocation+i*32+0x18,object);
        Write<uint64_t>(memory.data()+196608+i*32+0x18,object?object+0x10000:0);
      }
      liveRereads+=rows>1 && (mutation&1);
      Compare([&] {nativeDestroy(list.data());return true;},[&] {msm2::components::Destroy(list.data(),services);return true;},"destroy",trial);
    }
  }
  // u16 allocation size and signed-u16 destruction count are native truncations.
  for(unsigned trial=0;trial<16;++trial) {
    Dirty(list.data(),list.size());Dirty(entries.data(),entries.size());Dirty(memory.data(),memory.size());
    allocation=memory.data()+65536;allocationExtent=memory.size()-65536;failed=missingAll=false;mutation=0;
    constexpr int32_t count=64;
    for(int32_t i=0;i<count;++i) {
      auto* e=entries.data()+i*32;Write<uint32_t>(e+0xc,1+trial*5);Write<uint32_t>(e+0x18,2048);
      payloads[i]=memory.data()+i*512;
    }
    Compare([&] {return nativePointers(list.data(),entries.data(),payloads.data(),count,memory.data());},
      [&] {return msm2::components::InitPointers(list.data(),entries.data(),payloads.data(),count,memory.data(),services);},"u16 extent",trial);
    extentWraps+=1;
    // Skip signed-negative counts but still free if the live byte-size is nonzero.
    Write<uint16_t>(list.data()+0x10,uint16_t(0x8000+trial));
    Compare([&] {nativeDestroy(list.data());return true;},[&] {msm2::components::Destroy(list.data(),services);return true;},"signed destroy",trial);
  }
  // memcpy may overwrite authored entry fields. Use disjoint source/target ranges;
  // the second-stage size/identifier/metadata reads must observe the copied bytes.
  for(unsigned trial=0;trial<1000;++trial) {
    Dirty(list.data(),list.size());Dirty(entries.data(),entries.size());Dirty(memory.data(),memory.size());
    mutation=0;failed=missingAll=false;allocation=entries.data();allocationExtent=entries.size();
    for(int32_t i=0;i<4;++i) {
      auto* e=entries.data()+i*32;Write<uint32_t>(e+0xc,1);Write<uint32_t>(e+0x18,32);
      payloads[i]=memory.data()+i*64;
    }
    // Only payload writes to rows 4+, leaving input rows 0..3 intact. Rows replace
    // entries in order; aliased identifier/metadata reads retain native publication.
    Compare([&] {return nativePointers(list.data(),entries.data(),payloads.data(),4,memory.data());},
      [&] {return msm2::components::InitPointers(list.data(),entries.data(),payloads.data(),4,memory.data(),services);},"entry alias",trial);
    ++aliasCases;
  }
  if(!lookups || !allocations || !failures || !releases || !frees || !liveRereads || !extentWraps || !aliasCases)std::abort();
  std::printf("component list: %llu roots/%llu state-result-heap-entry-order checks0;lookup%llu alloc%llu failed%llu empty%llu release%llu free%llu live-reread%llu extent-wrap%llu aliases%llu\n",
      (unsigned long long)roots,(unsigned long long)checks,(unsigned long long)lookups,(unsigned long long)allocations,
      (unsigned long long)failures,(unsigned long long)empty,(unsigned long long)releases,(unsigned long long)frees,
      (unsigned long long)liveRereads,(unsigned long long)extentWraps,(unsigned long long)aliasCases);
  // Preserve every prior case. Compose the original registry wrapper and map
  // search, with the actual map constructor/setup/insertion producing storage.
  std::copy(originalLookup.begin(),originalLookup.end(),exe.at(0x29bfbe0));
  const auto nativeLookup=reinterpret_cast<void*(MSABI*)(void*,uint32_t)>(exe.at(0x29bfbe0));
  const auto nativeMapCtor=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x3093290));
  const auto nativeMapSetup=reinterpret_cast<bool(MSABI*)(void*,void*,uint64_t,uint64_t)>(exe.at(0x3095330));
  const auto nativeInsert=reinterpret_cast<void*(MSABI*)(void*,uint32_t)>(exe.at(0x3093350));
  constexpr uint32_t hashes[]{1,3,7,11,17,29,31,0xfffffff1};
  auto setupRegistry=[&] {
    nativeMapCtor(typeMap);
    if(!nativeMapSetup(typeMap,memory.data()+250000,32*8,4))std::abort();
    // Actual table remains a required runtime provider; this fixture owns its
    // class pointers and publishes them into the original registry globals.
    auto** table=reinterpret_cast<void**>(memory.data()+48000);
    for(uint32_t i=0;i<std::size(hashes);++i) {
      table[i]=i==2?nullptr:memory.data()+49000+i*32;
      void* row=nativeInsert(typeMap,hashes[i]);if(!row)std::abort();Write(row,i);
    }
    exe.ref<void* const*>(0xbae4930)=table;
  };
  uint64_t directChecks=0,foundTypes=0,missingTypes=0,divisionFaults=0,composedRoots=0;
  struct sigaction handler{};handler.sa_handler=DivisionSignal;sigemptyset(&handler.sa_mask);
  if(sigaction(SIGFPE,&handler,nullptr))std::abort();
  for(unsigned trial=0;trial<100000;++trial) {
    Dirty(memory.data(),memory.size());setupRegistry();
    const uint32_t hash=trial%17==0?0:trial%11==0?uint32_t(Random()):hashes[trial%std::size(hashes)];
    if(trial%31==0)Write<void*>(typeMap->b,nullptr);
    if(trial%29==0)Write<uint32_t>(typeMap->b+0x14,0);
    const auto beforeMap=*typeMap;const auto beforeMemory=memory;
    volatile uintptr_t expected=0;volatile bool expectedFault=false;
    if(sigsetjmp(nativeFault,1))expectedFault=true;
    else expected=uintptr_t(nativeLookup(registry,hash));
    const auto expectedMap=*typeMap;const auto expectedMemory=memory;
    *typeMap=beforeMap;memory=beforeMemory;
    uintptr_t actual=0;bool actualFault=false;
    try {actual=uintptr_t(msm2::components::LookupType(*typeMap,*typeTable,hash,mapReader,mapErrors));}
    catch(const DivisionFault&) {actualFault=true;}
    directChecks+=4;
    if(actual!=expected || actualFault!=expectedFault || std::memcmp(typeMap,&expectedMap,sizeof expectedMap) || memory!=expectedMemory) {
      std::printf("FAIL component type%u result%lx/%lx fault%d/%d\n",trial,actual,uintptr_t(expected),actualFault,bool(expectedFault));return 1;
    }
    foundTypes+=actual!=0;missingTypes+=!actual&&!actualFault;divisionFaults+=actualFault;
  }
  actualRegistry=true;
  for(unsigned trial=0;trial<10000;++trial) {
    Dirty(list.data(),list.size());Dirty(entries.data(),entries.size());Dirty(memory.data(),memory.size());setupRegistry();
    allocation=memory.data()+65536;allocationExtent=memory.size()-65536;
    mutation=trial%16;failed=trial%13==0;missingAll=false;const int32_t count=trial%17;
    for(int32_t i=0;i<count;++i) {
      auto* e=entries.data()+i*32;
      Write<uint32_t>(e+0xc,(trial+i)%7==0?0:hashes[(trial+i)%std::size(hashes)]);
      Write<uint32_t>(e+0x18,i%7==0?0:trial%64);Write<uint32_t>(e+0x14,i*512);
    }
    Compare([&] {return nativeInit(list.data(),entries.data(),count,memory.data());},
      [&] {return msm2::components::Init(list.data(),entries.data(),count,memory.data(),services);},"actual registry",trial);
    ++composedRoots;
    Compare([&] {nativeDestroy(list.data());return true;},
      [&] {msm2::components::Destroy(list.data(),services);return true;},"actual registry destroy",trial);
    ++composedRoots;
  }
  if(!foundTypes || !missingTypes || !divisionFaults)std::abort();
  std::printf("component actual registry:100000 direct/%llu CPU-storage-result-fault checks0;found%llu missing%llu DIV%llu;composed%llu roots\n",
      (unsigned long long)directChecks,(unsigned long long)foundTypes,(unsigned long long)missingTypes,
      (unsigned long long)divisionFaults,(unsigned long long)composedRoots);
  std::printf("component combined:%llu retained roots/%llu state-order plus%llu direct lookup checks0\n",
      (unsigned long long)roots,(unsigned long long)checks,(unsigned long long)directChecks);
  // Retain all prior lists/lookups. Original reference teardown is now inside
  // original list destruction; only the actual class vf10 and heap stay services.
  std::copy(originalRelease.begin(),originalRelease.end(),exe.at(0x29ba8f0));
  const auto nativeReference=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x29ba8f0));
  std::array<void*,11> type{};type[10]=reinterpret_cast<void*>(&DeleteObject);referenceType=type.data();
  actualReferences=true;const uint64_t priorChecks=checks,priorRoots=roots;
  uint64_t lastOwners=0,retainedReferences=0,composedReleases=0;
  constexpr uint32_t counts[]{0,1,2,7,0x80000000,0xffffffff};
  for(unsigned trial=0;trial<100000;++trial) {
    Dirty(list.data(),list.size());Dirty(entries.data(),entries.size());Dirty(memory.data(),memory.size());
    mutation=trial%64;currentReference=memory.data()+32768;
    const uint32_t count=counts[trial%std::size(counts)];
    Write(currentReference,referenceType);Write(currentReference+8,count);
    Write(currentReference+0x10,memory.data()+48000);
    Compare([&] {nativeReference(currentReference);return true;},
      [&] {msm2::components::ReleaseReference(currentReference,services);return true;},"reference",trial);
    lastOwners+=count==1;retainedReferences+=count!=1;
  }
  for(unsigned trial=0;trial<10000;++trial) {
    Dirty(list.data(),list.size());Dirty(entries.data(),entries.size());Dirty(memory.data(),memory.size());
    mutation=trial%64;const uint16_t count=trial%17;
    Write(list.data()+8,memory.data()+65536);Write<uint16_t>(list.data()+0x10,count);
    Write<uint16_t>(list.data()+0x12,trial%7==0?0:count*32);
    // Each pair of row arrays refers to the same live wrappers. Release callback
    // can swap the allocation, alter count/free flag and mutate its own wrapper.
    for(uint32_t i=0;i<count;++i) {
      auto* reference=memory.data()+32768+i*32;
      Write(reference,referenceType);Write<uint32_t>(reference+8,1+i%3);
      Write(reference+0x10,memory.data()+48000+i*16);
      Write(memory.data()+65536+i*32+0x18,i%4==0?nullptr:reference);
      Write(memory.data()+196608+i*32+0x18,i%4==0?nullptr:reference);
    }
    // Mutation writes use the deleting wrapper, recovered from this fixture's
    // owned object argument by the same required native/ported type callback.
    currentReference=nullptr;
    Compare([&] {nativeDestroy(list.data());return true;},
      [&] {msm2::components::Destroy(list.data(),services);return true;},"actual references",trial);
    composedReleases+=count;
  }
  if(!lastOwners || !retainedReferences || !composedReleases)std::abort();
  std::printf("component reference:%llu roots/%llu new state-heap-order checks0;last-owner%llu retained%llu composed-row-visits%llu;combined%llu +lookup%llu checks0\n",
      (unsigned long long)(roots-priorRoots),(unsigned long long)(checks-priorChecks),
      (unsigned long long)lastOwners,(unsigned long long)retainedReferences,(unsigned long long)composedReleases,
      (unsigned long long)checks,(unsigned long long)directChecks);
}
