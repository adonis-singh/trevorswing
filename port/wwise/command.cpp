#include "msm2/wwise_command.h"
#include "tse/simd.h"
#include <atomic>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace msm2::wwise {
namespace {
template<class T> void Put(std::span<uint8_t> record,size_t at,const T& value) {
  std::memcpy(record.data()+at,&value,sizeof value);
}
std::span<uint8_t> Reserve(AudioCommandState& state,uint32_t kind,uint16_t bytes,AudioCommandEnv& env) {
  auto record=env.Reserve(state.queue,kind,bytes);
  if(record.size()<bytes)throw std::invalid_argument("incomplete native audio command reservation");
  return record;
}
void Publish(AudioCommandState& state) {
  if(!state.pendingWrites)throw std::invalid_argument("missing actual audio command writer counter");
  std::atomic_ref<int32_t>(*state.pendingWrites).fetch_sub(1,std::memory_order_seq_cst);
}
}
uint8_t* TryReserveAudioCommand(AudioCommandRing& ring,uint32_t& bytes) {
  std::atomic_ref<int32_t> pending(ring.pendingWrites);
  pending.fetch_add(1,std::memory_order_seq_cst);
  bytes=(bytes+3)&~3u;
  auto writer=std::atomic_ref<uint8_t*>(ring.write);
  for(;;) {
    auto* current=writer.load(std::memory_order_acquire);
    const uintptr_t at=reinterpret_cast<uintptr_t>(current);
    const uintptr_t read=reinterpret_cast<uintptr_t>(std::atomic_ref<uint8_t*>(ring.read).load(std::memory_order_acquire));
    uintptr_t next=0;bool wrap=false;
    const uintptr_t amount=uint32_t(bytes+4);
    if(read>at) {
      if(amount>=read-at)break;
      next=at+bytes;
    } else if(amount<reinterpret_cast<uintptr_t>(ring.end)-at)next=at+bytes;
    else {
      const uintptr_t begin=reinterpret_cast<uintptr_t>(ring.begin);
      if(amount>=read-begin)break;
      next=begin+bytes;wrap=true;
    }
    if(!writer.compare_exchange_strong(current,reinterpret_cast<uint8_t*>(next),std::memory_order_seq_cst))continue;
    if(wrap) {
      const uintptr_t end=reinterpret_cast<uintptr_t>(ring.end);
      if(at+4<=end) {
        const uint16_t kind=63,length=uint16_t(end-at);
        std::memcpy(reinterpret_cast<void*>(at+2),&kind,2);
        std::memcpy(reinterpret_cast<void*>(at),&length,2);
      }
      current=ring.begin;
    }
    if(current)return current;
    break;
  }
  pending.fetch_sub(1,std::memory_order_seq_cst);
  return nullptr;
}
uint8_t* ReserveAudioCommand(AudioCommandRing& ring,uint16_t kind,uint32_t bytes,AudioCommandReserveEnv& env) {
  auto* record=TryReserveAudioCommand(ring,bytes);
  while(!record) {
    if(bytes>ring.capacity)return nullptr;
    env.EnterCriticalSection();
    record=TryReserveAudioCommand(ring,bytes);
    if(!record) {
      env.WaitForWriters(ring.pendingWrites);
      std::atomic_thread_fence(std::memory_order_seq_cst);
      uint8_t notification;
      env.Consume(ring,1,notification);
      record=TryReserveAudioCommand(ring,bytes);
    }
    env.LeaveCriticalSection();
  }
  const uint16_t length=uint16_t(bytes);
  std::memcpy(record,&length,2);
  std::memcpy(record+2,&kind,2);
  return record;
}
void WaitForAudioCommandWriters(int32_t& pending,const float& ticksPerMillisecond,AudioCommandWaitEnv& env) {
  int64_t deadline=0,current=0;
  env.Counter(deadline);
  const auto duration=simd::mul_sd(simd::cvtps_pd(simd::set_ss(ticksPerMillisecond)),simd::set_sd(0.01));
  deadline=std::bit_cast<int64_t>(uint64_t(deadline)+uint64_t(simd::cvttsd_si64(duration)));
  auto writers=std::atomic_ref<int32_t>(pending);
  if(writers.load(std::memory_order_acquire)) {
    do {
      env.SpinPause();env.Counter(current);
      if(current>deadline)break;
    } while(writers.load(std::memory_order_acquire));
  }
  if(writers.load(std::memory_order_acquire)) {
    do {env.Sleep(1);} while(writers.load(std::memory_order_acquire));
  }
}
uint32_t QueueRegisterAudioObject(AudioCommandState& state,uint64_t key,AudioCommandEnv& env) {
  if(!state.ready)return 102;
  if(key>=UINT64_MAX-31)return 31;
  auto record=Reserve(state,11,16,env);
  Put(record,4,key);record[0x0c]=0;
  Publish(state);return 1;
}
uint32_t QueueUnregisterAudioObject(AudioCommandState& state,uint64_t key,AudioCommandEnv& env) {
  if(!state.ready)return 102;
  if(key>=UINT64_MAX-31)return 31;
  auto record=Reserve(state,12,12,env);
  Put(record,4,key);
  Publish(state);return 1;
}
uint32_t QueueRtpcValue(AudioCommandState& state,uint32_t id,float value,uint64_t key,uint32_t playing,
                        uint32_t milliseconds,uint32_t curve,uint8_t bypass,AudioCommandEnv& env) {
  if(!state.ready)return 102;
  const uint32_t bits=std::bit_cast<uint32_t>(value);
  if((bits&0x7fffffff)>=0x7f800000||bits==0x7f7fffff)return 95;
  const bool faded=milliseconds||bypass;
  auto record=Reserve(state,faded?3:2,faded?36:24,env);
  if(faded) {Put(record,0x18,milliseconds);Put(record,0x1c,curve);record[0x20]=bypass;}
  Put(record,0x0c,id);Put(record,0x10,value);Put(record,4,key);Put(record,0x14,playing);
  Publish(state);return 1;
}
}  // namespace msm2::wwise
