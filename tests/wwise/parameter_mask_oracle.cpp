// Original4d77330/3c0/450/78670; actual allocation and subscriber propagation are controlled services.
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
struct Call {
  uint64_t mask,subscriber;
  uint32_t property;
  bool operator==(const Call&) const = default;
};
alignas(16) std::array<uint8_t,0x90> heap;
struct Env : ParameterMaskEnv {
  bool available=true;
  std::vector<Call> calls;
  ParameterMasks* Allocate() override {
    calls.push_back({2,0,0x28});
    return available?reinterpret_cast<ParameterMasks*>(heap.data()+0x18):nullptr;
  }
  void Invalidate() override {
    const auto* mask=reinterpret_cast<const ParameterMasks*>(heap.data()+0x18);
    calls.push_back({mask->properties,mask->subscriptions,0xffffffff});
  }
} env;
MSABI void* Allocate(uint32_t pool,uint64_t size) {
  if(pool!=2||size!=0x28)std::abort();
  return env.Allocate();
}
MSABI void Invalidate() { env.Invalidate(); }
template<typename T> T get(const void* base,size_t offset) { T v;std::memcpy(&v,static_cast<const uint8_t*>(base)+offset,sizeof v);return v; }
template<typename T> void put(void* base,size_t offset,T value) { std::memcpy(static_cast<uint8_t*>(base)+offset,&value,sizeof value); }
}
int main() {
  auto& o=ts::Oracle::get();
  o.exe.patch_jump(0x4cec980,(const void*)&Allocate);o.exe.patch_jump(0x4d8b600,(const void*)&Invalidate);
  const auto subscription=o.fn<MSABI bool (*)(void*,uint32_t)>(0x4d77330);
  const auto property=o.fn<MSABI bool (*)(void*,uint32_t)>(0x4d773c0);
  const auto bits=o.fn<MSABI void (*)(void*,uint64_t)>(0x4d77450);
  const auto ensure=o.fn<MSABI void* (*)(void*)>(0x4d78670);
  std::mt19937_64 rng(0x4d77330);
  size_t checks=0,bad=0,calls=0,allocations=0,updates=0;
  const auto check=[&](bool good,unsigned scene,const char* label) {
    ++checks;if(!good&&bad++<8)std::printf("scene%u %s differs\n",scene,label);
  };
  for(unsigned n=0;n<100000;++n) {
    std::array<uint8_t,0xc0> context;
    for(auto& b:context)b=uint8_t(rng());
    for(auto& b:heap)b=uint8_t(rng());
    put(context.data(),0x58,rng()%3?reinterpret_cast<ParameterMasks*>(heap.data()+0x18):nullptr);
    put(context.data(),0x70,rng()%2?static_cast<void*>(context.data()+0x98):nullptr);
    uint32_t last=uint32_t(rng());
    for(unsigned step=0;step<8;++step) {
      const auto priorHeap=heap;const auto priorContext=context;
      const uint32_t id=rng()%2?last:uint32_t(rng());last=id;
      const uint64_t mask=rng();const unsigned operation=rng()%4;
      env.available=rng()%4;env.calls.clear();
      uintptr_t expectedReturn=0;
      if(operation==0)expectedReturn=subscription(context.data(),id);
      else if(operation==1)expectedReturn=property(context.data(),id);
      else if(operation==2)bits(context.data(),mask);
      else expectedReturn=reinterpret_cast<uintptr_t>(ensure(context.data()));
      const auto expectedHeap=heap;const auto expectedContext=context;const auto expectedCalls=env.calls;
      heap=priorHeap;context=priorContext;env.calls.clear();
      auto* state=get<ParameterMasks*>(context.data(),0x58);
      auto* subscriber=get<void*>(context.data(),0x70);uintptr_t actualReturn=0;
      if(operation<=1)actualReturn=AddParameterMask(state,operation==0,id,subscriber,env);
      else if(operation==2)AddParameterMaskBits(state,mask,env);
      else actualReturn=reinterpret_cast<uintptr_t>(EnsureParameterMasks(state,env));
      put(context.data(),0x58,state);
      check(heap==expectedHeap,n,"whole allocation/guards");
      check(context==expectedContext,n,"retained node/return-pointer bytes");
      check(env.calls==expectedCalls&&actualReturn==expectedReturn,n,"allocation/subscriber order/arguments/return");
      calls+=expectedCalls.size();for(const auto& c:expectedCalls) { allocations+=c.property==0x28;updates+=c.property==0xffffffff; }
    }
  }
  std::printf("parameter masks800000 retained operations/%zu service calls/%zu allocation attempts/%zu subscriber updates/%zu checks/%zu mismatches\n",
              calls,allocations,updates,checks,bad);
  return bad?1:0;
}
