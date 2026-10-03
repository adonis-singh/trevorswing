//Complete original command writers/size getters; only actual queue reservation is controlled.
#include "msm2/wwise_command.h"
#include "oracle.h"
#include <array>
#include <atomic>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#define MSABI __attribute__((ms_abi))
using namespace msm2::wwise;
namespace {
struct Call {
  const void* queue;uint32_t kind;uint16_t bytes;
  bool operator==(const Call&) const = default;
};
struct Env : AudioCommandEnv {
  alignas(16) std::array<uint8_t,64> record;
  alignas(16) std::array<std::array<uint8_t,0x100>,2> queues;
  AudioCommandState* state=nullptr;
  ts::Oracle* oracle=nullptr;
  bool native=false,replace=false,alias=false;
  std::vector<Call> calls;
  std::span<uint8_t> Reserve(const void* queue,uint32_t kind,uint16_t bytes) override {
    calls.push_back({queue,kind,bytes});
    if(queue!=queues[0].data())std::abort();
    auto* initial=reinterpret_cast<int32_t*>(queues[0].data()+0xb4);
    std::atomic_ref<int32_t>(*initial).fetch_add(1,std::memory_order_seq_cst);
    if(replace) {
      state->queue=queues[1].data();state->pendingWrites=reinterpret_cast<int32_t*>(queues[1].data()+0xb4);
      if(native)oracle->exe.ref<const void*>(0xc2e9cf8)=queues[1].data();
    }
    //Actual reservation header supplied by this controlled service; writer must preserve it.
    auto out=alias?std::span(queues[0]).subspan(0xa0,bytes):std::span(record).subspan(8,bytes);
    const uint32_t header=0x3a5f0000|kind;
    std::memcpy(out.data(),&header,4);
    return out;
  }
} env;
MSABI void* Reserve(const void* queue,uint32_t kind,uint16_t bytes) {
  return env.Reserve(queue,kind,bytes).data();
}
}
int main() {
  auto& o=ts::Oracle::get();env.oracle=&o;
  o.exe.patch_jump(0x4d85e40,(const void*)&Reserve);
  const auto registerObject=o.fn<MSABI uint32_t (*)(uint64_t,const char*)>(0x4d60390);
  const auto unregisterObject=o.fn<MSABI uint32_t (*)(uint64_t)>(0x4d65e60);
  const auto rtpc=o.fn<MSABI uint32_t (*)(uint32_t,float,uint64_t,uint32_t,uint32_t,uint32_t,uint8_t)>(0x4d66460);
  const auto rtpcObject=o.fn<MSABI uint32_t (*)(uint32_t,float,uint64_t,uint32_t,uint32_t,uint8_t)>(0x4d63b20);
  constexpr uint64_t keys[]={0,1,UINT64_MAX,UINT64_MAX-31,UINT64_MAX-32,UINT64_MAX-30,UINT64_MAX-0x10000};
  constexpr uint32_t values[]={0,0x80000000,1,0x80000001,0x7f7fffff,0xff7fffff,0x7f800000,0xff800000,
                              0x7fc23456,0xffc34567,0x7fa12345,0x3f800000,0xbf800000};
  std::mt19937_64 rng(0x4d66460);
  size_t cases=0,checks=0,bad=0,reservations=0,queueChanges=0,overlaps=0;
  const auto check=[&](bool good,unsigned n,const char* label) {
    ++checks;if(!good&&bad++<12)std::printf("case%u %s differs\n",n,label);
  };
  for(unsigned n=0;n<400000;++n) {
    const unsigned operation=n%4;
    const uint64_t key=n%3?keys[rng()%std::size(keys)]:rng();
    const uint32_t id=rng(),playing=operation==3?0:uint32_t(rng());
    const float value=std::bit_cast<float>(n%3?values[rng()%std::size(values)]:uint32_t(rng()));
    const uint32_t milliseconds=n%5?rng():0,curve=rng();const uint8_t bypass=n%7?uint8_t(rng()):0;
    AudioCommandState state{uint8_t(n%5?1+rng()%255:0),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    env.state=&state;env.replace=n%11==0;env.alias=n%13==0;
    for(auto& b:env.record)b=uint8_t(rng());
    for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    const auto beforeRecord=env.record;const auto beforeQueues=env.queues;const auto beforeState=state;
    env.calls.clear();env.native=true;
    o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    uint32_t expected=0;
    if(operation==0)expected=registerObject(key,nullptr);
    else if(operation==1)expected=unregisterObject(key);
    else if(operation==2)expected=rtpc(id,value,key,playing,milliseconds,curve,bypass);
    else expected=rtpcObject(id,value,key,milliseconds,curve,bypass);
    const auto expectedRecord=env.record;const auto expectedQueues=env.queues;const auto expectedCalls=env.calls;
    const auto expectedState=state;
    env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;env.calls.clear();env.native=false;
    uint32_t actual=0;
    if(operation==0)actual=QueueRegisterAudioObject(state,key,env);
    else if(operation==1)actual=QueueUnregisterAudioObject(state,key,env);
    else actual=QueueRtpcValue(state,id,value,key,playing,milliseconds,curve,bypass,env);
    check(expected==actual,n,"native status");
    check(env.record==expectedRecord&&env.queues==expectedQueues,n,"whole records/guards/atomic counters/aliases");
    check(env.calls==expectedCalls,n,"reservation kind/size/actual queue");
    check(state.ready==expectedState.ready&&state.queue==expectedState.queue&&state.pendingWrites==expectedState.pendingWrites,n,"live queue reference");
    ++cases;reservations+=expectedCalls.size();queueChanges+=!expectedCalls.empty()&&env.replace;
    overlaps+=!expectedCalls.empty()&&env.alias;
  }
  std::printf("wwise-command:%zu cases/%zu reservations/%zu queue changes/%zu overlapping counters/%zu checks/%zu mismatches\n",
              cases,reservations,queueChanges,overlaps,checks,bad);
  return bad?1:0;
}
