#include "msm2/wwise_command.h"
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
