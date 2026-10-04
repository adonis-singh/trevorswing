//Complete original command writers/size getters; only actual queue reservation is controlled.
#include "msm2/wwise_command.h"
#include "oracle.h"
#include <array>
#include <atomic>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <thread>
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

  const auto reserveFast=o.fn<MSABI uint8_t* (*)(void*,uint32_t*)>(0x4d85d50);
  alignas(16) std::array<uint8_t,1024> ringBytes;
  size_t fastCases=0,fastSuccess=0,wrapCases=0,sizeAliases=0;
  constexpr uint32_t sizes[]={0,1,3,4,12,16,24,36,63,64,125,0xfffffffd,0xfffffffc,0xfffffffe,0xffffffff};
  const auto put=[]<class T>(void* p,size_t at,const T& value) {std::memcpy(static_cast<uint8_t*>(p)+at,&value,sizeof value);};
  for(unsigned n=0;n<120000;++n) {
    for(auto& b:ringBytes)b=uint8_t(rng());
    for(auto& b:env.queues[0])b=uint8_t(rng());
    auto* begin=ringBytes.data()+16;auto* end=begin+768;
    auto* read=begin+4*(rng()%193);auto* write=begin+4*(rng()%193);
    put(env.queues[0].data(),0x10,read);put(env.queues[0].data(),0x18,write);
    put(env.queues[0].data(),0x20,begin);put(env.queues[0].data(),0x28,end);
    const int32_t pending=std::bit_cast<int32_t>(uint32_t(rng()));put(env.queues[0].data(),0xb4,pending);
    uint32_t requested=n%2?sizes[rng()%std::size(sizes)]:uint32_t(rng()%130),actualSize=requested;
    const bool alias=n%31==0;
    const auto beforeRing=ringBytes;const auto beforeQueue=env.queues[0];
    auto* size=alias?reinterpret_cast<uint32_t*>(env.queues[0].data()+0xb4):&requested;
    auto* expected=reserveFast(env.queues[0].data(),size);
    const auto expectedRing=ringBytes;const auto expectedQueue=env.queues[0];const uint32_t expectedSize=*size;
    ringBytes=beforeRing;env.queues[0]=beforeQueue;
    AudioCommandRing ring{read,write,begin,end,pending};
    auto* actual=TryReserveAudioCommand(ring,alias?*reinterpret_cast<uint32_t*>(&ring.pendingWrites):actualSize);
    auto actualQueue=beforeQueue;
    put(actualQueue.data(),0x10,ring.read);put(actualQueue.data(),0x18,ring.write);
    put(actualQueue.data(),0x20,ring.begin);put(actualQueue.data(),0x28,ring.end);put(actualQueue.data(),0xb4,ring.pendingWrites);
    check(expected==actual,n,"fast reservation actual address");
    check(actualQueue==expectedQueue&&ringBytes==expectedRing,n,"fast whole ring/header/guards/counters/wrap");
    check(expectedSize==(alias?std::bit_cast<uint32_t>(ring.pendingWrites):actualSize),n,"fast aligned size/counter alias");
    ++fastCases;fastSuccess+=actual!=nullptr;wrapCases+=actual==begin&&write!=begin;sizeAliases+=alias;
  }
  //Both original and port contend on the same initialized ring: unique reservations, exact contents and published count.
  alignas(16) std::array<uint8_t,8192> concurrentBytes{};
  const auto beforeConcurrent=concurrentBytes;
  std::array<std::array<uint8_t,8192>,2> completed;
  std::array<uintptr_t,2> completedWrite{};std::array<uint32_t,2> completedCount{};
  std::array<int32_t,2> completedPending{};
  for(unsigned side=0;side<2;++side) {
    concurrentBytes=beforeConcurrent;
    AudioCommandRing ring{concurrentBytes.data(),concurrentBytes.data(),concurrentBytes.data(),concurrentBytes.data()+concurrentBytes.size(),0};
    put(env.queues[0].data(),0x10,ring.read);put(env.queues[0].data(),0x18,ring.write);
    put(env.queues[0].data(),0x20,ring.begin);put(env.queues[0].data(),0x28,ring.end);put(env.queues[0].data(),0xb4,int32_t(0));
    std::atomic<uint32_t> total=0;
    std::vector<std::thread> workers;
    for(unsigned worker=0;worker<8;++worker)workers.emplace_back([&] {
      for(unsigned n=0;n<256;++n) {
        uint32_t bytes=16;auto* slot=side?TryReserveAudioCommand(ring,bytes):reserveFast(env.queues[0].data(),&bytes);
        if(!slot)continue;
        const uint32_t marker=uint32_t(slot-concurrentBytes.data())^0x23719468;
        std::memcpy(slot,&marker,4);
        auto* counter=side?&ring.pendingWrites:reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4);
        std::atomic_ref<int32_t>(*counter).fetch_sub(1,std::memory_order_seq_cst);
        total.fetch_add(1,std::memory_order_relaxed);
      }
    });
    for(auto& worker:workers)worker.join();
    completed[side]=concurrentBytes;completedCount[side]=total;
    uint8_t* write=nullptr;int32_t pending=0;
    std::memcpy(&write,env.queues[0].data()+0x18,sizeof write);std::memcpy(&pending,env.queues[0].data()+0xb4,4);
    completedWrite[side]=reinterpret_cast<uintptr_t>(side?ring.write:write);
    completedPending[side]=side?ring.pendingWrites:pending;
  }
  check(completed[0]==completed[1],0,"contended native/port entire reservation contents/guards");
  check(completedCount[0]==511&&completedCount[1]==511&&completedWrite[0]==completedWrite[1]&&
        completedPending[0]==0&&completedPending[1]==0,0,"contended native/port unique reservations/write/counter");
  std::printf("command-fast:%zu cases/%zu successes/%zu wraps/%zu size-counter aliases;8-thread native/port %u/%u reservations;%zu checks/%zu mismatches\n",
              fastCases,fastSuccess,wrapCases,sizeAliases,completedCount[0],completedCount[1],checks,bad);
  return bad?1:0;
}
