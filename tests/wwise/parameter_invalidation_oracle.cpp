// Original4d8b600 with live table/link mutations at subscriber vf8 and the actual thread-query boundary.
#include "msm2/wwise_parameter.h"
#include "oracle.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;
namespace {
constexpr size_t kNodes=24,kBuckets=12;
struct NativeSubscriber { void* vtable;std::array<uint8_t,0x40> body;NativeSubscriber* next; };
struct NativeEntry { NativeEntry* next;std::array<uint8_t,0x10> body;NativeSubscriber* subscribers; };
static_assert(offsetof(NativeSubscriber,next)==0x48&&offsetof(NativeEntry,subscribers)==0x18);
std::array<NativeSubscriber,kNodes> nativeSubscribers;
std::array<NativeEntry,kNodes> nativeEntries;
std::array<ParameterSubscriber,kNodes> subscribers;
std::array<ParameterSubscriberEntry,kNodes> entries;
std::array<std::array<NativeEntry*,kBuckets>,2> nativeBuckets;
std::array<std::array<ParameterSubscriberEntry*,kBuckets>,2> buckets;
ParameterInvalidationState state;
ts::Oracle* oracle;
struct Mutation { uint8_t table,count,skip,dirty; };
std::array<Mutation,128> mutations;
uint32_t currentThread,threadChange;
unsigned tableIndex,step;
bool original;
std::vector<uint32_t> calls;
void Dirty(uint8_t value) {
  if(original)oracle->exe.ref<uint8_t>(0xc2ea1f8)=value;else state.dirty=value;
}
void Table(unsigned table,unsigned count) {
  tableIndex=table;
  if(original) {
    oracle->exe.ref<void*>(0xc2ea200)=nativeBuckets[table].data();
    auto& word=oracle->exe.ref<uint64_t>(0xc2ea208);word=(word&0xffffffff00000000ull)|count;
  } else state.buckets=std::span(buckets[table]).first(count);
}
uint32_t Thread() {
  calls.push_back(UINT32_MAX);
  //The native function reads its globals after this required service.
  if(original)oracle->exe.ref<uint32_t>(0xc2ea9c0)=threadChange;else state.audioThread=threadChange;
  return currentThread;
}
void Callback(size_t index) {
  calls.push_back(uint32_t(index));const auto& m=mutations[step++%mutations.size()];
  Table(m.table,m.count);Dirty(m.dirty);
  const size_t next=index+1+m.skip;
  if(original)nativeSubscribers[index].next=next<kNodes?&nativeSubscribers[next]:nullptr;
  else subscribers[index].next=next<kNodes?&subscribers[next]:nullptr;
}
MSABI uint32_t CurrentThread() { return Thread(); }
MSABI void NativeCallback(NativeSubscriber* p) { Callback(size_t(p-nativeSubscribers.data())); }
struct Env : ParameterInvalidationEnv {
  uint32_t CurrentThread() override { return Thread(); }
  void Invalidate(ParameterSubscriber& p) override { Callback(size_t(&p-subscribers.data())); }
} env;
int nativeIndex(const NativeSubscriber* p) { return p?int(p-nativeSubscribers.data()):-1; }
int index(const ParameterSubscriber* p) { return p?int(p-subscribers.data()):-1; }
}
int main() {
  auto& o=ts::Oracle::get();oracle=&o;
  o.exe.ref<uint64_t>(0x529a928)=reinterpret_cast<uint64_t>(&CurrentThread);
  const auto invalidate=o.fn<MSABI void (*)()>(0x4d8b600);
  std::array<void*,9> vtable{};vtable[8]=reinterpret_cast<void*>(&NativeCallback);
  std::mt19937_64 rng(0x4d8b600);
  size_t checks=0,bad=0,callbackCount=0,audioCalls=0;
  const auto check=[&](bool good,unsigned scene,const char* label) {
    ++checks;if(!good&&bad++<8)std::printf("scene%u %s differs\n",scene,label);
  };
  for(unsigned n=0;n<60000;++n) {
    for(size_t i=0;i<kNodes;++i) {
      const size_t next=i+1+rng()%4,sub=rng()%kNodes;
      const bool link=rng()%4,hasSubscribers=rng()%3;
      entries[i]={link&&next<kNodes?&entries[next]:nullptr,hasSubscribers?&subscribers[sub]:nullptr};
      nativeEntries[i]={link&&next<kNodes?&nativeEntries[next]:nullptr,{},hasSubscribers?&nativeSubscribers[sub]:nullptr};
      for(auto& b:nativeEntries[i].body)b=uint8_t(rng());
      const size_t following=i+1+rng()%5;const bool more=rng()%3;
      subscribers[i]={more&&following<kNodes?&subscribers[following]:nullptr};
      nativeSubscribers[i]={vtable.data(),{},more&&following<kNodes?&nativeSubscribers[following]:nullptr};
      for(auto& b:nativeSubscribers[i].body)b=uint8_t(rng());
    }
    for(size_t t=0;t<2;++t)for(size_t i=0;i<kBuckets;++i) {
      const size_t e=rng()%kNodes;const bool present=rng()%3;
      buckets[t][i]=present?&entries[e]:nullptr;nativeBuckets[t][i]=present?&nativeEntries[e]:nullptr;
    }
    for(auto& m:mutations)m={uint8_t(rng()%2),uint8_t(rng()%(kBuckets+1)),uint8_t(rng()%3),uint8_t(rng())};
    const unsigned initialTable=rng()%2,initialCount=rng()%(kBuckets+1);
    const uint8_t initialDirty=uint8_t(rng());
    const uint32_t initialThread=uint32_t(rng());threadChange=uint32_t(rng());
    currentThread=rng()%3?uint32_t(rng()):threadChange;
    const auto beforeSubscribers=nativeSubscribers;const auto beforeEntries=nativeEntries;
    const auto beforeBuckets=nativeBuckets;
    original=true;step=0;calls.clear();
    o.exe.ref<uint64_t>(0xc2ea208)=rng()<<32;Table(initialTable,initialCount);Dirty(initialDirty);
    const uint32_t highCount=o.exe.ref<uint64_t>(0xc2ea208)>>32;
    o.exe.ref<uint32_t>(0xc2ea9c0)=initialThread;
    invalidate();
    const auto expectedCalls=calls;const unsigned expectedTable=tableIndex;
    const auto expectedCount=uint32_t(o.exe.ref<uint64_t>(0xc2ea208));
    const auto expectedDirty=o.exe.ref<uint8_t>(0xc2ea1f8);
    original=false;step=0;calls.clear();Table(initialTable,initialCount);state.audioThread=initialThread;Dirty(initialDirty);
    InvalidateParameters(state,env);
    check(calls==expectedCalls,n,"thread query/callback order");
    check(tableIndex==expectedTable&&state.buckets.size()==expectedCount&&state.dirty==expectedDirty&&
          state.audioThread==o.exe.ref<uint32_t>(0xc2ea9c0)&&uint32_t(o.exe.ref<uint64_t>(0xc2ea208)>>32)==highCount,
          n,"dirty/thread/live bucket header");
    bool links=true;
    for(size_t i=0;i<kNodes;++i) {
      links&=nativeIndex(nativeSubscribers[i].next)==index(subscribers[i].next);
      links&=nativeSubscribers[i].vtable==beforeSubscribers[i].vtable&&nativeSubscribers[i].body==beforeSubscribers[i].body;
    }
    check(links&&!std::memcmp(nativeEntries.data(),beforeEntries.data(),sizeof nativeEntries)&&nativeBuckets==beforeBuckets,
          n,"whole entries/subscriber links/bodies/buckets");
    callbackCount+=expectedCalls.size()-1;audioCalls+=currentThread==threadChange;
  }
  std::printf("parameter invalidation60000 live cases/%zu callbacks/%zu audio-thread dirty calls/%zu checks/%zu mismatches\n",
              callbackCount,audioCalls,checks,bad);
  return bad?1:0;
}
