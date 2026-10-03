// Entire original lookup loader/header/section/ID helpers unmodified, actual installed compiled metadata.
#include "msm2/event_lookup.h"
#include "msm2/assets.h"
#include "oracle.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <random>

#define MSABI __attribute__((ms_abi))
using namespace msm2::audio;
namespace {
template<class T> T Get(const uint8_t* p) { T v;std::memcpy(&v,p,sizeof v);return v; }
template<class T> void Put(uint8_t* p,T v) { std::memcpy(p,&v,sizeof v); }
bool Same(const SourceEventMetadata* a,const uint8_t* native) {
  return native ? a && a->asset==Get<uint64_t>(native) && a->npcIndex==Get<int32_t>(native+0x1c) && a->flags==native[0x22] : !a;
}
}
int main() {
  auto& o=ts::Oracle::get();
  const auto init=o.fn<MSABI bool (*)(void*,const uint8_t*)>(0x2d53f90);
  const auto find=o.fn<MSABI const uint8_t* (*)(void*,uint32_t)>(0x2d54400);
  msm2::assets::Archives archives("/home/adityas/Games/MSM2");
  auto blob=archives.Extract("sound/banks/Events.wwiselookup");
  msm2::assets::Dat1 d(blob);
  EventLookup owned(blob);
  const auto wholeAsset=blob;
  std::mt19937 rng(0x2d53f90);
  size_t checks=0,bad=0,queries=0,npc=0;
  const auto check=[&](bool good,uint32_t n,const char* what) {
    ++checks;if(!good && bad++<12)std::printf("case%u %s differs\n",n,what);
  };
  alignas(8) std::array<uint8_t,0x80> native;
  for(auto& b:native)b=uint8_t(rng());
  auto port=native;EventLookupView view;
  std::memcpy(&view,port.data()+0x30,sizeof view);
  check(init(native.data(),d.base)==ReadEventLookup(d,view),0,"initializer return");
  std::memcpy(port.data()+0x30,&view,sizeof view);
  check(native==port,0,"complete initializer output/guards");
  const auto recordBytes=d.Find(0x739b21e0);
  for(uint32_t i=0;i<view.eventCount;++i) {
    const uint32_t id=Get<uint32_t>(view.ids+uint64_t(i)*4);
    const auto* row=find(native.data(),id);++queries;
    check(row==view.records+uint64_t(i)*36 && Same(owned.Find(id),row),i,"actual event ID/metadata");
    const int32_t ni=Get<int32_t>(row+0x1c);
    if(ni!=-1) {
      ++npc;const auto mapped=owned.NpcVersion(ni);
      check(mapped.id==Get<uint32_t>(view.ids+uint64_t(ni)*4) && Same(mapped.metadata,view.records+uint64_t(ni)*36),i,"NPC ID/metadata");
    }
  }
  for(uint32_t i=0;i<100000;++i) {
    const uint32_t id=rng();const auto* row=find(native.data(),id);++queries;
    check(Same(owned.Find(id),row),i,"missing/random event lookup");
  }
  check(blob==wholeAsset && native==port,0,"retained whole asset/view immutability");
  // Required-section misses preserve the whole output. Rename tags without disturbing native sorted order.
  uint8_t* base=blob.data()+(d.base-blob.data());
  for(uint32_t n=0;n<50000;++n) {
    for(auto& b:native)b=uint8_t(rng());port=native;
    std::memcpy(&view,port.data()+0x30,sizeof view);
    const uint32_t which=n%6;
    const size_t at=which<3?16+12*which:which==3?4:20+12*((n/6)%3);
    const uint32_t prior=Get<uint32_t>(base+at);
    // Last cases change section byte counts to verify floor division while retaining exact pointers.
    if(which<3)Put(base+at,prior+1);
    else if(which==3)Put(base+at,prior^1);
    else {
      const size_t descriptor=16+12*((n/6)%3);
      const uint32_t size=Get<uint32_t>(base+descriptor+8);
      Put(base+descriptor+8,uint32_t(rng()%(size+1)));
      const bool a=init(native.data(),base),b=ReadEventLookup(d,view);
      std::memcpy(port.data()+0x30,&view,sizeof view);
      check(a==b && native==port,n,"partial-count initializer/guards");
      Put(base+descriptor+8,size);continue;
    }
    const bool a=init(native.data(),base),b=ReadEventLookup(d,view);
    std::memcpy(port.data()+0x30,&view,sizeof view);
    check(a==b && native==port,n,"missing/type initializer/guards");
    Put(base+at,prior);
  }
  check(blob==wholeAsset,0,"restored complete input asset");
  auto moved=std::move(owned);
  check(Same(moved.Find(Get<uint32_t>(d.Find(0x7f9a96aa).data())),recordBytes.data()),0,"owned storage move lifetime");
  std::printf("event-lookup:%u installed events/%u banks/%zu queries/%zu NPC mappings/50000 retained initializer cases/%zu checks/%zu mismatches\n",
              moved.view().eventCount,moved.view().bankCount,queries,npc,checks,bad);
  return bad?1:0;
}
