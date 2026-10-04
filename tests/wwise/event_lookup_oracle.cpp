// Entire original lookup loader/header/section/ID helpers unmodified, actual installed compiled metadata.
#include "msm2/event_lookup.h"
#include "msm2/assets.h"
#include "oracle.h"
#include "tse/simd.h"
#include <bit>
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

struct ExternalHeap {
  std::array<uint8_t,0x68> lookup;
  std::array<uint32_t,8> ids{0,1,2,3,4,0x7fffffff,0x80000000,0xffffffff};
  std::array<std::array<uint8_t,36>,8> rows;
  std::array<std::array<uint8_t,0x68>,5> banks;
  std::array<std::array<EventPolicyRow,8>,5> policies;
  std::array<uint32_t,4> indexes;
  alignas(8) std::array<uint8_t,40> output;
} externalHeap;
struct ExternalEnv : ExternalEventPolicyEnv {
  ExternalEventPolicyContext* context=nullptr;
  uint32_t mutation=0;
  bool found=true;
  size_t badBoundary=0;
  std::vector<uint64_t> calls;
  const uint32_t* ResolveBank(uint64_t asset) override {
    calls.push_back(asset);
    if(mutation&1)context->banks=reinterpret_cast<const std::byte*>(externalHeap.banks[1].data());
    if(mutation&2)ts::Oracle::get().exe.ref<uint64_t>(0x9f6ae08)=0;
    if(mutation&4)context->lookup=nullptr;
    if(mutation&8)ts::Oracle::get().exe.ref<float>(0x9f6aad0)=std::bit_cast<float>(uint32_t(0xffa1672b));
    return found?&externalHeap.indexes[asset%4]:nullptr;
  }
} externalEnv;
MSABI const uint32_t* ResolveExternalBank(const void* manager,uint64_t asset) {
  externalEnv.badBoundary+=uint64_t(manager)!=ts::Oracle::get().exe.base+0x9f6adc8;
  return externalEnv.ResolveBank(asset);
}
size_t ExternalPolicies(ts::Oracle& o,size_t& totalChecks) {
  //Complete original2d2bc80,2d54400 and2d331e0 remain unchanged; only actual asset registry service controlled.
  o.exe.patch_jump(0x3093c20,(const void*)&ResolveExternalBank);
  const auto read=o.fn<MSABI bool (*)(EventPlayPolicy*,uint32_t)>(0x2d2bc80);
  auto& lookup=o.exe.ref<const std::byte*>(0x9f740e8);auto& distance=o.exe.ref<float>(0x9f6aad0);
  auto& banks=o.exe.ref<const std::byte*>(0x9f6ae00);auto& stride=o.exe.ref<uint64_t>(0x9f6ae08);
  ExternalEventPolicyContext context{lookup,distance,reinterpret_cast<const std::byte*>(o.exe.base+0x52fa863),banks,stride};
  externalEnv.context=&context;
  constexpr uint32_t raw[]={0,1,0x80000001,0x3f800000,0xbf800000,0x7f800000,0xff800000,0x7fa163b2,0xffc263b2};
  std::mt19937 rng(0x2d2bc80);size_t checks=0,bad=0,special=0,resolves=0,success=0,aliases=0;
  const auto check=[&](bool good,unsigned n,const char* label) {++checks;if(!good&&bad++<10)std::printf("external-policy case%u %s differs\n",n,label);};
  const uint32_t csr=simd::getcsr();
  for(unsigned n=0;n<120000;++n) {
    simd::setcsr(n&1?0x9fc0:0x1f80);
    for(auto& b:externalHeap.lookup)b=uint8_t(rng());
    for(auto& row:externalHeap.rows)for(auto& b:row)b=uint8_t(rng());
    for(auto& bank:externalHeap.banks)for(auto& b:bank)b=uint8_t(rng());
    for(auto& b:externalHeap.output)b=uint8_t(rng());
    Put(externalHeap.lookup.data()+0x30,externalHeap.ids.data());Put(externalHeap.lookup.data()+0x40,externalHeap.rows.data());
    Put(externalHeap.lookup.data()+0x48,uint32_t(n%13?8:0));externalHeap.lookup[0]=uint8_t(n%7?4:rng()%7);
    for(size_t i=0;i<8;++i) {Put(externalHeap.rows[i].data(),n%9?uint64_t(rng())<<32|rng():0u);externalHeap.rows[i][0x22]=uint8_t(rng());}
    for(size_t i=0;i<5;++i) {
      auto* bank=externalHeap.banks[i].data();Put(bank+0x50,n%11?externalHeap.policies[i].data():static_cast<EventPolicyRow*>(nullptr));
      Put(bank+0x48,n%7?bank:static_cast<uint8_t*>(nullptr));Put(bank+0x3a,uint16_t(n%17?8:0));
      for(size_t j=0;j<8;++j)externalHeap.policies[i][j]={externalHeap.ids[j],uint16_t(rng()%4),uint16_t(rng()),std::bit_cast<float>(raw[rng()%std::size(raw)]),uint32_t(rng())};
    }
    for(auto& index:externalHeap.indexes)index=uint32_t(rng()%4);
    lookup=n%19?reinterpret_cast<const std::byte*>(externalHeap.lookup.data()):nullptr;
    banks=reinterpret_cast<const std::byte*>(externalHeap.banks[0].data());stride=n%13?0x68:0;
    auto* globalDistance=reinterpret_cast<uint8_t*>(o.exe.base+0x9f6aad0);
    std::array<uint8_t,32> beforeDistance;for(auto& b:beforeDistance)b=uint8_t(rng());
    std::memcpy(globalDistance,beforeDistance.data(),beforeDistance.size());distance=std::bit_cast<float>(raw[rng()%std::size(raw)]);
    const bool alias=n%23==0;
    auto* output=reinterpret_cast<EventPlayPolicy*>(alias?globalDistance:externalHeap.output.data()+8);
    const uint32_t id=n%3?externalHeap.ids[rng()%8]:uint32_t(rng());
    externalEnv.mutation=rng()%16;externalEnv.found=n%5!=0;externalEnv.calls.clear();externalEnv.badBoundary=0;
    const auto before=externalHeap;std::memcpy(beforeDistance.data(),globalDistance,beforeDistance.size());
    const auto beforeLookup=lookup,beforeBanks=banks;const auto beforeStride=stride;
    const bool expected=read(output,id);const auto after=externalHeap;const auto expectedCalls=externalEnv.calls;
    std::array<uint8_t,32> afterDistance;std::memcpy(afterDistance.data(),globalDistance,afterDistance.size());
    const auto afterLookup=lookup,afterBanks=banks;const auto afterStride=stride;const auto nativeBad=externalEnv.badBoundary;
    externalHeap=before;std::memcpy(globalDistance,beforeDistance.data(),beforeDistance.size());lookup=beforeLookup;banks=beforeBanks;stride=beforeStride;
    externalEnv.calls.clear();externalEnv.badBoundary=0;
    const bool actual=ReadExternalEventPlayPolicy(id,*output,context,externalEnv);
    check(actual==expected,n,"native ready/missing/special/resolved-bank policy status");
    check(std::memcmp(&externalHeap,&after,sizeof after)==0&&std::memcmp(globalDistance,afterDistance.data(),afterDistance.size())==0&&
      lookup==afterLookup&&banks==afterBanks&&stride==afterStride,n,"whole metadata/bank/policy/output/aliased-distance/guards/live globals");
    check(externalEnv.calls==expectedCalls&&nativeBad==0&&externalEnv.badBoundary==0,n,"actual registry arguments/order");
    success+=expected;special+=expected&&expectedCalls.empty();resolves+=!expectedCalls.empty();aliases+=alias;
  }
  simd::setcsr(csr);check(success>20000&&special>10000&&resolves>10000&&aliases>4000,0,"external policy branch coverage");
  std::printf("external-policy:120000 retained entries/%zu successful/%zu special/%zu actual asset resolutions/%zu distance-output aliases/%zu added checks/%zu mismatches\n",success,special,resolves,aliases,checks,bad);
  totalChecks+=checks;return bad;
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
  bad+=ExternalPolicies(o,checks);
  std::printf("event-lookup total:%zu checks/%zu mismatches\n",checks,bad);
  return bad?1:0;
}
