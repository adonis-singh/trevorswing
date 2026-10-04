// Three original complete static-class constructors, unpatched through their
// CRC/registration helpers; only duplicate diagnostics require an external service.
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
}
int main() {
  const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
  exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(&Duplicate));
  head=&exe.ref<void*>(0xbae4930);count=&exe.ref<int32_t>(0xbae4938);
  dependencies=&exe.ref<void*>(0xbae4940);gate=&exe.ref<uint8_t>(0x9f017b8);
  msm2::components::TypeRegistrationState state{*head,*count,*dependencies,*gate};
  auto relative=[&](uint32_t site)->void* {return exe.at(site+7+Read<int32_t>(exe.at(site+3)));};
  struct Input {uint32_t root,record;msm2::components::StaticTypeDefinition definition;};
  const std::array<Input,3> inputs{{
    {0x25ce60,0xbae4830,{static_cast<const char*>(relative(0x25ce7b)),nullptr,nullptr,relative(0x25cebe),nullptr,0x48,0x1000001,0x200}},
    {0x102e00,0xb1eff90,{static_cast<const char*>(relative(0x102e1b)),relative(0x102e73),relative(0x102e83),relative(0x102e5e),relative(0x102e99),0x140,0x90001,0x201}},
    {0x266820,0xbe27550,{static_cast<const char*>(relative(0x26683b)),relative(0x266893),relative(0x2668a3),relative(0x26687e),relative(0x2668b9),0x428,0x90100,0x201}}
  }};
  uint64_t checks=0,disabled=0,duplicates=0,created=0,wraps=0,retained=0;
  for(unsigned trial=0;trial<60000;++trial) {
    const auto& input=inputs[trial/20000];active=exe.at(input.record);
    const auto native=reinterpret_cast<void(MSABI*)()>(exe.at(input.root));
    Dirty(active,256);*gate=trial%6?uint8_t(Random()|1):0;
    *head=trial%3?exe.at(inputs[(trial+1)%inputs.size()].record):nullptr;
    *dependencies=trial%5?active+0x80:nullptr;*count=std::bit_cast<int32_t>(uint32_t(Random()));
    if(trial%17==0)*count=-1;
    const bool repeat=trial%7==0;
    Write(active+0x60,inputs[(trial+2)%inputs.size()].definition.name);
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
  std::printf("original Component/HeroLocal/PhysicsComponent static constructors:60000 roots+%llu retained/%llu whole-record-globals-order checks0;disabled%llu duplicates%llu created%llu wrapping-count%llu\n",
    (unsigned long long)retained,(unsigned long long)checks,(unsigned long long)disabled,(unsigned long long)duplicates,
    (unsigned long long)created,(unsigned long long)wraps);
}
