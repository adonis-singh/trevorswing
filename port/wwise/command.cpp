#include "msm2/wwise_command.h"
#include "sorted_keys.h"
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
template<class T> T Get(const uint8_t* record,size_t at) {
  T value;std::memcpy(&value,record+at,sizeof value);return value;
}
void ReleaseContext(uint8_t* context,AudioCommandResourceEnv& env) {
  const auto prior=std::atomic_ref<int32_t>(*reinterpret_cast<int32_t*>(context+0x14)).fetch_sub(1,std::memory_order_seq_cst);
  if(prior==1)env.DestroyActionContext(context);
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
void ConstructSourceMessageQueue(SourceMessageQueue& queue) {
  queue.storage=nullptr;queue.capacity=queue.read=0;queue.write=0;
}
bool InitializeSourceMessageQueue(SourceMessageQueue& queue,uint8_t* storage,uint64_t bytes) {
  queue.capacity=uint32_t(bytes);queue.read=0;queue.write=bytes<<32;queue.storage=storage;
  return true;
}
namespace {
struct SourceQueueRead {
  uint8_t* storage;uint32_t offset,available;
};
SourceQueueRead ReadSourceQueue(uint8_t* storage,uint32_t read,uint64_t packed) {
  const uint32_t write=uint32_t(packed),end=uint32_t(packed>>32);
  if(read>write&&read>=end)read=0;
  return {storage,read,(write<read?end:write)-read};
}
}
uint8_t* PeekSourceMessage(SourceMessageQueue& queue,uint64_t bytes) {
  const uint32_t read=std::atomic_ref<uint32_t>(queue.read).load(std::memory_order_acquire);
  auto* storage=std::atomic_ref<uint8_t*>(queue.storage).load(std::memory_order_acquire);
  const uint64_t packed=std::atomic_ref<uint64_t>(queue.write).load(std::memory_order_acquire);
  const auto state=ReadSourceQueue(storage,read,packed);
  if(!state.storage||bytes>state.available)return nullptr;
  return reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(state.storage)+state.offset);
}
bool ConsumeSourceMessage(SourceMessageQueue& queue,uint64_t bytes) {
  const uint32_t read=std::atomic_ref<uint32_t>(queue.read).load(std::memory_order_acquire);
  const uint64_t packed=std::atomic_ref<uint64_t>(queue.write).load(std::memory_order_acquire);
  auto* storage=std::atomic_ref<uint8_t*>(queue.storage).load(std::memory_order_acquire);
  const auto state=ReadSourceQueue(storage,read,packed);
  if(!state.storage||bytes>state.available||reinterpret_cast<uintptr_t>(state.storage)+state.offset==0)return false;
  std::atomic_ref<uint32_t>(queue.read).store(state.offset+uint32_t(bytes),std::memory_order_release);
  return true;
}
void ResetSourceMessageQueue(SourceMessageQueue& queue) {
  const uint64_t end=uint64_t(queue.capacity)<<32;
  std::atomic_ref<uint32_t>(queue.read).store(0,std::memory_order_release);
  std::atomic_ref<uint64_t>(queue.write).store(end,std::memory_order_release);
}
bool CopySourceMessages(SourceMessageQueue& queue,const void* const* messages,const uint64_t* sizes,int32_t count) {
  auto* storage=std::atomic_ref<uint8_t*>(queue.storage).load(std::memory_order_acquire);
  const uint32_t read=std::atomic_ref<uint32_t>(queue.read).load(std::memory_order_acquire);
  const uint64_t packed=std::atomic_ref<uint64_t>(queue.write).load(std::memory_order_acquire);
  uint32_t write=uint32_t(packed),end=uint32_t(packed>>32);
  const uint32_t capacity=queue.capacity;
  if(!storage)return false;
  if(count>0&&(!messages||!sizes))throw std::invalid_argument("native source queue chunks are unbound");
  bool wrapped=write<read;uint64_t total=write;
  for(int32_t i=0;i<count;++i) {
    const uint64_t size=sizes[i];total+=size;
    if(!wrapped&&total>capacity) {total=size;wrapped=true;}
  }
  if(wrapped&&total>=read)return false;
  for(int32_t i=0;i<count;++i) {
    const uint64_t size=sizes[i];
    uint32_t offset=write,nextEnd=end;
    if(uint64_t(write)+size>capacity) {offset=0;nextEnd=write;}
    //Native CRT memcpy permits retained source/destination overlap; chunks copy in authored order.
    std::memmove(reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(storage)+offset),messages[i],size_t(size));
    write=offset+uint32_t(size);end=nextEnd;
  }
  const uint32_t high=end>write?end:write;
  std::atomic_ref<uint64_t>(queue.write).store(uint64_t(high)<<32|write,std::memory_order_release);
  return true;
}
AudioCommandQueue* ConstructAudioCommandQueue(AudioCommandQueue& queue,uint64_t actualStamp) {
  queue.read=queue.write=queue.begin=queue.end=nullptr;
  queue.list38={nullptr,nullptr,nullptr,nullptr,0,0};queue.list60={nullptr,nullptr,nullptr,nullptr,0,0};
  queue.count88=queue.frameMarkers=0;queue.stamp90=actualStamp;queue.flag98=0;
  queue.countera0=0;queue.valuea8=0;queue.valueb0=0;queue.pendingWrites=0;queue.valueb8=0;
  queue.flagbc=0;queue.history=nullptr;queue.historyCount=queue.historyCapacity=0;
  return &queue;
}
uint32_t InitializeAudioCommandQueue(AudioCommandQueue& queue,uint32_t configuredCapacity,AudioCommandQueueEnv& env) {
  uint32_t status=2;
  queue.begin=env.Allocate(16,configuredCapacity);
  if(queue.begin) {
    queue.read=queue.begin;queue.write=queue.begin;queue.capacity=configuredCapacity;
    queue.end=reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(queue.begin)+configuredCapacity);
    queue.list38.owned=reinterpret_cast<AudioCommandPending*>(env.Allocate(0,0x300));
    if(queue.list38.owned) {
      queue.list38.capacity=32;queue.list38.free=queue.list38.owned;
      auto* row=queue.list38.owned;
      for(uint32_t n=0;n<queue.list38.capacity;++n,++row) {
        row->next=row+1;
      }
      (row-1)->next=nullptr;
      queue.list60.owned=reinterpret_cast<AudioCommandPending*>(env.Allocate(0,0x300));
      if(queue.list60.owned) {
        queue.list60.capacity=32;queue.list60.free=queue.list60.owned;row=queue.list60.owned;
        for(uint32_t n=0;n<queue.list60.capacity;++n,++row) {
          row->next=row+1;
        }
        (row-1)->next=nullptr;
        status=1;
      } else status=52;
    } else status=52;
  }
  env.Counter(queue.countera0);
  return status;
}
void ReleaseAudioCommandPendingList(AudioCommandPendingList& list,AudioCommandQueueReleaseEnv& env) {
  while(list.head) {
    auto* node=list.head;list.head=node->next;
    if(node==list.tail)list.tail=nullptr;
    node->next=list.free;--list.live;list.free=node;
  }
  for(auto* node=list.free;node;) {
    auto* next=node->next;
    const auto address=reinterpret_cast<uintptr_t>(node),begin=reinterpret_cast<uintptr_t>(list.owned);
    const auto end=begin+uint64_t(list.capacity)*24;
    if(address<begin||address>=end)env.Free(0,node);
    node=next;
  }
  if(list.owned) {env.Free(0,list.owned);list.owned=nullptr;}
  list.head=list.tail=list.free=nullptr;list.capacity=0;
}
namespace {
void CancelPendingList(AudioCommandPendingList& list,AudioCommandQueueReleaseEnv& env) {
  for(auto* node=list.head;node;) {
    auto* action=node->action;
    auto* context=Get<uint8_t*>(action,8);const auto kind=Get<uint16_t>(context,0x34);
    uint32_t state=0;
    if(kind==0x503)env.PrepareActionContext(context);
    if(kind==0x403||kind==0x503)env.ResetActionContext(Get<uint8_t*>(action,8),state);
    env.CancelPlaying(Get<uint32_t>(action,0x30));
    auto* next=node->next;
    if(node!=list.head)throw std::invalid_argument("native queued audio action lost its list head");
    list.head=next;if(node==list.tail)list.tail=nullptr;
    node->next=list.free;--list.live;list.free=node;
    context=Get<uint8_t*>(action,8);
    ReleaseContext(context,env);
    env.DestroyPendingAction(action,0);env.Free(0,action);
    node=next;
  }
}
}
void ReleaseAudioCommandQueue(AudioCommandQueue& queue,AudioCommandQueueReleaseEnv& env) {
  env.DrainPending(queue);
  CancelPendingList(queue.list60,env);CancelPendingList(queue.list38,env);
  if(queue.begin) {env.Free(16,queue.begin);queue.begin=nullptr;}
  ReleaseAudioCommandPendingList(queue.list38,env);ReleaseAudioCommandPendingList(queue.list60,env);
}
void DestroyAudioCommandQueue(AudioCommandQueue& queue,AudioCommandQueueReleaseEnv& env) {
  if(queue.history) {
    auto* history=queue.history;queue.historyCount=0;env.Free(0,history);
    queue.history=nullptr;queue.historyCapacity=0;
  }
}
void DiscardAudioCommands(AudioCommandQueue& queue,AudioCommandDrainEnv& env) {
  auto read=std::atomic_ref<uint8_t*>(queue.read),write=std::atomic_ref<uint8_t*>(queue.write);
  while(read.load(std::memory_order_acquire)!=write.load(std::memory_order_acquire)) {
    auto* record=read.load(std::memory_order_acquire);const auto kind=Get<uint16_t>(record,2);
    switch(kind) { //Original two-level table4d85888/4d858b8; unlisted0..65535 kinds only advance.
      case 1:
        env.CancelPlaying(Get<uint32_t>(record,0x0c));ReleaseContext(Get<uint8_t*>(record,0x28),env);
        if(auto* cookie=Get<uint8_t*>(record,0x14))env.ReleaseCookie(cookie);
        break;
      case 25:
        if(Get<uint32_t>(record,0x0c)==3) {
          env.CancelPlaying(Get<uint32_t>(Get<uint8_t*>(record,4),0x74));
          ReleaseContext(Get<uint8_t*>(record,4),env);
        }
        ReleaseContext(Get<uint8_t*>(record,4),env);break;
      case 34:case 40:ReleaseContext(Get<uint8_t*>(record,0x0c),env);break;
      case 35:
        env.CancelPlaying(Get<uint32_t>(record,0x18));ReleaseContext(Get<uint8_t*>(record,0x0c),env);break;
      case 36:if(auto* context=Get<uint8_t*>(record,0x0c))ReleaseContext(context,env);break;
      case 43: {
        env.Free(0,Get<uint8_t*>(record,4));uint8_t* empty=nullptr;std::memcpy(record+4,&empty,sizeof empty);break;
      }
      case 18:
        if(auto* owned=Get<uint8_t*>(record,0x0c)) {env.Free(0,owned);uint8_t* empty=nullptr;std::memcpy(record+0x0c,&empty,sizeof empty);}break;
      case 49:if(auto* owned=Get<uint8_t*>(record,4))env.Free(0,owned);break;
      case 61:if(auto* owned=Get<uint8_t*>(record,0x14))env.Free(0,owned);break;
      case 57: {
        const auto id=Get<uint32_t>(record,4);
        auto* row=reinterpret_cast<AudioCommandHistory*>(queue.history);
        for(uint32_t n=0;n<queue.historyCount;++n,++row) {
          if(row->id!=id)continue;
          env.HistoryCallback(row->callback,record+8,uint32_t(Get<uint16_t>(record,0))-4,reinterpret_cast<uint8_t*>(&row->state));
          break;
        }
        break;
      }
    }
    const uint32_t bytes=kind==63?(queue.capacity+3)&~3u:(uint32_t(Get<uint16_t>(record,0))+3)&~3u;
    const uintptr_t next=reinterpret_cast<uintptr_t>(read.load(std::memory_order_acquire))+bytes;
    read.store(next>=reinterpret_cast<uintptr_t>(queue.end)?queue.begin:reinterpret_cast<uint8_t*>(next),std::memory_order_release);
  }
}
bool ConsumeAudioCommands(AudioCommandConsumerContext& context,uint8_t halfBuffer,uint8_t& notification,AudioCommandExecutionEnv& env) {
  notification=0;auto& queue=context.queue;
  auto read=std::atomic_ref<uint8_t*>(queue.read);
  std::atomic_thread_fence(std::memory_order_seq_cst);
  uint32_t available=uint32_t(reinterpret_cast<uintptr_t>(std::atomic_ref<uint8_t*>(queue.write).load(std::memory_order_acquire)))-
    uint32_t(reinterpret_cast<uintptr_t>(read.load(std::memory_order_acquire)));
  if(std::bit_cast<int32_t>(available)<0)available+=queue.capacity;
  if(!available)return false;
  if(halfBuffer) {if(available<=queue.capacity/2u)return false;}
  else if(!std::atomic_ref<uint32_t>(queue.frameMarkers).load(std::memory_order_acquire))return false;
  const uint32_t budget=available/2u;uint32_t processed=0;bool stop=false;
  for(;;) {
    auto* record=read.load(std::memory_order_acquire);const uint16_t bytes=Get<uint16_t>(record,0);
    const auto advance=[&](uint32_t amount) {
      const auto next=reinterpret_cast<uintptr_t>(read.load(std::memory_order_acquire))+amount;
      read.store(next>=reinterpret_cast<uintptr_t>(queue.end)?queue.begin:reinterpret_cast<uint8_t*>(next),std::memory_order_release);
    };
    if(reinterpret_cast<uintptr_t>(record)+4>reinterpret_cast<uintptr_t>(queue.end)) {advance((queue.capacity+3u)&~3u);continue;}
    const uint16_t kind=Get<uint16_t>(record,2);
    switch(kind) {
      case 0: {
        auto markers=std::atomic_ref<uint32_t>(queue.frameMarkers);
        if(!markers.load(std::memory_order_acquire))return true; //native stop before advancing/counting this record
        stop=markers.fetch_sub(1,std::memory_order_seq_cst)==1;break;
      }
      case 4:case 9:case 15:case 50:case 51:case 63:case 64:break; //actual two-level table no-op targets
      case 30:env.ResetOutput(Get<uint8_t*>(record,4),1);break;
      case 31:
        if(env.ConfigureOutput(record+4,Get<uint8_t*>(record,0x14))==1)env.Counter(queue.countera0);
        notification=1;break;
      case 65: {
        bool changed=false;
        for(size_t at=4;at<0x18;at+=4)changed|=Get<uint32_t>(record,at)!=Get<uint32_t>(context.listenerCache.data(),at);
        if(changed) {
          for(size_t at=4;at<0x18;at+=4)Put(context.listenerCache,at,Get<uint32_t>(record,at));
          context.listenerCache[0]=1;
        }
        Put(context.listenerCache,0x18,Get<uint32_t>(record,0x18));break;
      }
      default:if(kind<=65)env.Execute(context,kind,record,bytes,notification);break;
    }
    advance((uint32_t(bytes)+3u)&~3u);
    if(halfBuffer) {processed+=bytes;stop=stop||processed>=budget;}
    ++context.processedCommands;
    if(stop)return true;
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
uint32_t QueueAudioState(AudioCommandState& state,uint32_t group,uint32_t value,AudioCommandEnv& env) {
  if(!state.ready)return 102;
  auto record=Reserve(state,7,16,env);
  Put(record,8,value);Put(record,4,group);Put(record,12,uint32_t(0));
  Publish(state);return 1;
}
uint32_t QueueAudioSwitch(AudioCommandState& state,uint32_t group,uint32_t value,uint64_t key,AudioCommandEnv& env) {
  if(!state.ready)return 102;
  auto record=Reserve(state,8,20,env);
  Put(record,4,key);Put(record,12,group);Put(record,16,value);
  Publish(state);return 1;
}
uint32_t QueueResetRtpc(AudioCommandState& state,uint32_t id,uint64_t key,uint32_t milliseconds,uint32_t curve,
                        uint8_t bypass,AudioCommandEnv& env) {
  if(!state.ready)return 102;
  const bool faded=milliseconds||bypass;
  auto record=Reserve(state,faded?6:5,faded?32:20,env);
  if(faded) {Put(record,0x14,milliseconds);Put(record,0x18,curve);record[0x1c]=bypass;}
  Put(record,4,key);Put(record,0x10,uint32_t(0));Put(record,0x0c,id);
  Publish(state);return 1;
}
uint32_t QueueAudioTrigger(AudioCommandState& state,uint32_t id,uint64_t key,AudioCommandEnv& env) {
  if(!state.ready)return 102;
  auto record=Reserve(state,10,16,env);
  Put(record,4,key);Put(record,0x0c,id);
  Publish(state);return 1;
}
void ReleaseExternalAudioCookie(uint8_t* cookie,ExternalAudioCookieEnv& env) {
  const uint32_t remaining=Get<uint32_t>(cookie,0)-1;
  Put(std::span<uint8_t>(cookie,4),0,remaining);
  if(remaining)return;
  for(uint32_t index=0;index<Get<uint32_t>(cookie,4);++index) {
    auto* filename=Get<uint8_t*>(cookie,0x10+size_t(index)*32);
    if(filename)env.Free(filename);
  }
  env.Free(cookie);
}
uint32_t BuildExternalAudioCookie(uint32_t count,std::span<const uint8_t> sources,uint8_t*& cookie,
                                 uint32_t& flags,ExternalAudioCookieEnv& env) {
  if(uint64_t(count)*32>sources.size())throw std::invalid_argument("incomplete native external source rows");
  flags=0;cookie=env.Allocate((count-1u)*32u+40u);
  if(!cookie)return 52;
  Put(std::span<uint8_t>(cookie,8),0,uint32_t(1));Put(std::span<uint8_t>(cookie,8),4,count);
  for(uint32_t index=0;index<count;++index) {
    const auto* source=sources.data()+size_t(index)*32;
    auto* row=cookie+size_t(index)*32;
    std::array<uint8_t,16> part;
    std::memcpy(part.data(),source,16);std::memcpy(row+8,part.data(),16);
    std::memcpy(part.data(),source+16,16);std::memcpy(row+24,part.data(),16);
    const auto* filename=Get<const uint8_t*>(source,8);
    uint32_t status=1;
    if(filename) {
      size_t length=0;while(Get<uint16_t>(filename,length*2))++length;
      const uint32_t bytes=uint32_t(length*2+2);
      auto* owned=env.Allocate(bytes);Put(std::span<uint8_t>(row,24),0x10,owned);
      if(!owned)status=52;
      else std::memcpy(owned,Get<const uint8_t*>(source,8),bytes);
    } else if(const auto* memory=Get<const uint8_t*>(row,0x18)) {
      const uint32_t bytes=Get<uint32_t>(row,0x20);
      if(!bytes) {flags=97;status=31;}
      else if(env.InspectMemory(memory,bytes)!=1)flags=16;
    }
    if(status!=1) {
      Put(std::span<uint8_t>(cookie,8),4,index);
      ReleaseExternalAudioCookie(cookie,env);cookie=nullptr;return status;
    }
  }
  return 1;
}
namespace {
//Original reader-lock/retention sequence shared by4d5d700/4d59e80(108),4dbd1c0/4da37c0(268).
uint8_t* RetainAudioRegistryContext(uint8_t* registry,uint32_t event,size_t readerOffset,AudioRegistryLockEnv& env) {
  if(!registry)throw std::invalid_argument("audio event registry has no native binding");
  auto readers=std::atomic_ref<uint32_t>(*reinterpret_cast<uint32_t*>(registry+readerOffset));
  uint32_t value=readers.load(std::memory_order_seq_cst);
  for(;;) {
    if(std::bit_cast<int32_t>(value)>=0) {
      if(readers.compare_exchange_strong(value,value+1,std::memory_order_seq_cst))break;
    } else {
      env.EnterRegistry(registry+readerOffset+8);value=readers.load(std::memory_order_seq_cst);
      if(std::bit_cast<int32_t>(value)<0)break;
      env.LeaveRegistry(registry+readerOffset+8);value=readers.load(std::memory_order_seq_cst);
    }
  }
  uint8_t* eventContext=nullptr;
  const uint32_t buckets=Get<uint32_t>(registry,readerOffset+0x48);
  if(buckets) {
    eventContext=Get<uint8_t**>(registry,readerOffset+0x40)[event%buckets];
    while(eventContext && Get<uint32_t>(eventContext,0x10)!=event)eventContext=Get<uint8_t*>(eventContext,8);
    if(eventContext)std::atomic_ref<uint32_t>(*reinterpret_cast<uint32_t*>(eventContext+0x14)).fetch_add(1,std::memory_order_seq_cst);
  }
  value=readers.load(std::memory_order_seq_cst);
  for(;;) {
    if(std::bit_cast<int32_t>(value)<0) {env.LeaveRegistry(registry+readerOffset+8);break;}
    const uint32_t next=value-1;
    if(!readers.compare_exchange_strong(value,next,std::memory_order_seq_cst))continue;
    if(!next && Get<int32_t>(registry,readerOffset+0x30)>0)env.SignalRegistry(Get<const void*>(registry,readerOffset+0x38));
    break;
  }
  return eventContext;
}
}
uint32_t QueueAudioEvent(AudioEventPostContext& context,uint32_t event,uint64_t key,uint32_t flags,
                        uint64_t callback,uint64_t user,const std::array<uint8_t,20>* external,
                        uint32_t playingScope,AudioEventPostEnv& env) {
  if(!context.commands.ready)return 0;
  auto* eventContext=RetainAudioRegistryContext(context.eventRegistry,event,0x108,env);
  if(!eventContext)return 0;
  auto record=Reserve(context.commands,1,52,env);
  Put(record,0x28,eventContext);Put(record,0x30,event);
  if(external) {
    std::array<uint8_t,16> first;std::memcpy(first.data(),external->data(),16);
    std::memcpy(record.data()+0x14,first.data(),16);Put(record,0x24,Get<uint32_t>(external->data(),0x10));
  } else {Put(record,0x1c,uint64_t(0));Put(record,0x24,uint32_t(0));Put(record,0x14,uint64_t(0));}
  const uint32_t playing=std::atomic_ref<uint32_t>(context.playingCounter).fetch_add(1,std::memory_order_seq_cst)+1;
  Put(record,0xc,playing);Put(record,0x10,playingScope);Put(record,4,key);
  const auto* actualEventContext=Get<uint8_t*>(record.data(),0x28);
  const uint32_t status=env.RegisterPlaying(context.playingManager,std::span<uint8_t,36>(record.data()+4,36),
                                           callback,user,flags,Get<uint32_t>(actualEventContext,0x10));
  uint32_t result=0;
  if(status==1)result=Get<uint32_t>(record.data(),0xc);
  else {
    const auto previous=std::atomic_ref<uint32_t>(*reinterpret_cast<uint32_t*>(eventContext+0x14)).fetch_sub(1,std::memory_order_seq_cst);
    if(previous==1)env.DestroyEventContext(eventContext);
    Put(record,2,uint16_t(0x40));
  }
  Publish(context.commands);return result;
}
uint32_t PostAudioEvent(AudioEventPostContext& context,uint32_t event,uint64_t key,uint32_t flags,
                       uint64_t callback,uint64_t user,uint32_t count,std::span<const uint8_t> sources,
                       uint32_t playingScope,AudioEventPostEnv& env,ExternalAudioCookieEnv& externalEnv) {
  if(!count)return QueueAudioEvent(context,event,key,flags,callback,user,nullptr,playingScope,env);
  uint8_t* cookie=nullptr;uint32_t ignored;
  if(BuildExternalAudioCookie(count,sources,cookie,ignored,externalEnv)!=1)return 0;
  std::array<uint8_t,20> external{};Put(std::span<uint8_t>(external),0,cookie);
  const uint32_t playing=QueueAudioEvent(context,event,key,flags,callback,user,&external,playingScope,env);
  if(!playing)ReleaseExternalAudioCookie(cookie,externalEnv);
  return playing;
}
uint32_t QueueAudioEventAction(uint8_t*& registry,AudioCommandState& commands,uint32_t event,uint32_t action,
                              uint64_t key,uint32_t milliseconds,uint32_t curve,uint32_t playing,AudioEventRegistryEnv& env) {
  if(!commands.ready)return 102;
  auto* eventContext=RetainAudioRegistryContext(registry,event,0x108,env);
  if(!eventContext)return 15;
  auto record=Reserve(commands,34,40,env);
  Put(record,0x20,curve);Put(record,0x24,playing);Put(record,0xc,eventContext);Put(record,0x14,event);
  Put(record,4,key);Put(record,0x18,action);Put(record,0x1c,milliseconds);
  Publish(commands);return 1;
}
uint32_t NextAudioBucketCountAbove(uint32_t minimum) {
  //Native8c18750/8c1e210, compared across all27 entries before sharing the playing/object policy.
  constexpr uint32_t sizes[]={29,53,97,193,389,769,1543,3079,6151,12289,24593,49157,98317,196613,
    393241,786433,1572869,3145739,6291469,12582917,25165843,50331653,100663319,201326611,
    402653189,805306457,1610612741};
  for(uint32_t size:sizes)if(size>minimum)return size;
  return 0;
}
uint8_t* ConstructAudioVoiceContext(std::span<uint8_t,0x68> context,uint64_t key,const void* vtable) {
  Put(context,0x58,key);Put(context,0x60,1u);Put(context,0,vtable);Put(context,0x64,uint8_t(1));
  for(size_t offset=8;offset<0x58;offset+=0x10)std::memset(context.data()+offset,0,0x10);
  return context.data();
}
uint32_t GrowAudioPlayingRegistry(AudioPlayingRegistry registry,uint32_t minimum,AudioPlayingRegistryEnv& env) {
  const uint32_t next=NextAudioBucketCountAbove(minimum);
  if(!next)return 2;
  auto* p=registry.data();const uint32_t oldCapacity=Get<uint32_t>(p,0xc),oldCount=Get<uint32_t>(p,8);
  auto* oldBuckets=Get<uint8_t*>(p,0);
  Put(registry,0,uint64_t(0));Put(registry,8,uint64_t(0));
  auto* buckets=env.AllocateBuckets(uint64_t(next)*8);
  if(!buckets) {
    if(auto* current=Get<uint8_t*>(p,0)) {Put(registry,8,uint32_t(0));env.FreePlaying(current);}
    Put(registry,0,oldBuckets);Put(registry,8,oldCount);Put(registry,0xc,oldCapacity);return 2;
  }
  Put(registry,0,buckets);Put(registry,0xc,next);
  uint32_t capacity=next;
  for(uint32_t remaining=next;remaining;--remaining) {
    const uint32_t count=Get<uint32_t>(p,8);
    if(uint64_t(count)<capacity) {
      Put(registry,8,count+1);
      auto* slot=Get<uint8_t*>(p,0)+uint64_t(count)*8;
      if(slot) {std::memset(slot,0,8);capacity=Get<uint32_t>(p,0xc);}
    }
  }
  for(uint32_t i=0;i<oldCount;++i) {
    auto* row=Get<uint8_t*>(oldBuckets,uint64_t(i)*8);
    while(row) {
      const uint32_t index=Get<uint32_t>(row,0x4c)%next;
      auto* following=Get<uint8_t*>(row,0x68);
      auto* current=Get<uint8_t*>(p,0);
      std::memcpy(row+0x68,current+uint64_t(index)*8,8);
      current=Get<uint8_t*>(p,0);std::memcpy(current+uint64_t(index)*8,&row,8);
      row=following;
    }
  }
  if(oldBuckets)env.FreePlaying(oldBuckets);
  return 1;
}
uint32_t RegisterAudioPlaying(AudioPlayingRegistry registry,uint32_t playing,uint64_t key,
                              std::span<const uint8_t,20> external,uint64_t callback,uint64_t user,
                              uint32_t flags,uint32_t event,AudioPlayingRegistryEnv& env) {
  auto* p=registry.data();env.EnterPlaying(p+0x18);
  auto* row=env.AllocatePlaying(0x70);
  if(!row) {env.LeavePlaying(p+0x18);return 0x34;}
  std::memset(row,0,0x70); //native seven ordered16B zero stores, before any aliased external reads
  auto bytes=std::span<uint8_t>(row,0x70);
  Put(bytes,0x20,uint32_t(1));Put(bytes,0x24,event);Put(bytes,0x28,key);Put(bytes,0x4c,playing);
  Put(bytes,0x40,Get<uint64_t>(external.data(),8));Put(bytes,0x48,Get<uint32_t>(external.data(),0x10));
  auto* cookie=Get<uint8_t*>(external.data(),0);
  //The newly zeroed row's previous cookie38 is necessarily null; native release branch makes no call.
  if(cookie) {const uint32_t references=Get<uint32_t>(cookie,0)+1;std::memcpy(cookie,&references,4);}
  Put(bytes,0x38,cookie);Put(bytes,0x58,user);Put(bytes,0x50,callback);
  Put(bytes,0x60,callback?flags:flags&0xfff02004u);
  const uint32_t count=Get<uint32_t>(p,8);
  bool grow=!count;
  if(count) {
    const auto denominator=simd::cvtsi64_ss(simd::setzero_ps(),int64_t(count));
    const auto numerator=simd::cvtsi64_ss(simd::setzero_ps(),int64_t(Get<uint32_t>(p,0x10)));
    const auto ratio=simd::div_ss(numerator,denominator);
    const auto comparison=simd::comi_ss(ratio,simd::set_ss(.9f));grow=!comparison.cf&&!comparison.zf;
  }
  if(grow)GrowAudioPlayingRegistry(registry,count,env);
  const uint32_t current=Get<uint32_t>(p,8);
  if(current) {
    const uint32_t index=Get<uint32_t>(row,0x4c)%current;
    auto* buckets=Get<uint8_t*>(p,0);Put(bytes,0x68,Get<uint8_t*>(buckets,uint64_t(index)*8));
    buckets=Get<uint8_t*>(p,0);std::memcpy(buckets+uint64_t(index)*8,&row,8);
    Put(registry,0x10,Get<uint32_t>(p,0x10)+1);
  }
  env.LeavePlaying(p+0x18);return 1;
}
uint32_t RegisterAudioPlayingRecord(AudioPlayingRegistry registry,std::span<const uint8_t,36> data,
                                    uint64_t callback,uint64_t user,uint32_t flags,uint32_t event,AudioPlayingRegistryEnv& env) {
  const uint64_t key=Get<uint64_t>(data.data(),0);const uint32_t playing=Get<uint32_t>(data.data(),8);
  return RegisterAudioPlaying(registry,playing,key,data.subspan<16,20>(),callback,user,flags,event,env);
}
void DrainAudioObservers(std::span<uint8_t,0xc> row,std::span<const uint8_t,48> info,
                          const void*& manager,AudioObserverDrainEnv& env) {
  int32_t index=0;
  while(index<Get<int32_t>(row.data(),8)) {
    const auto* observers=Get<uint8_t*>(row.data(),0);
    env.RemoveObserver(manager,Get<uint64_t>(observers,uint64_t(uint32_t(index))*8),info);
    index=std::bit_cast<int32_t>(uint32_t(index)+1);
  }
  Put(row,8,uint32_t(0));
}
void DestroyAudioVoiceContext(std::span<uint8_t,0x68> context,const void* vtable,AudioVoiceContextDestroyEnv& env) {
  Put(context,0,vtable);
  for(size_t slot=8;slot<0x58;slot+=8)
    if(auto* component=Get<uint8_t*>(context.data(),slot)) {
      env.DestroyVoiceComponent(component,0);env.FreeVoiceComponent(component);
      Put(context,slot,static_cast<uint8_t*>(nullptr));
    }
}
void ReleaseAudioVoiceContext(std::span<uint8_t,0x68> context,AudioVoiceContextReleaseEnv& env) {
  auto* voice=context.data();
  const uint32_t before=Get<uint32_t>(voice,0x60);
  const bool notify=before>1||Get<uint8_t>(voice,0x64)==0;
  const uint32_t after=before-1;Put(context,0x60,after);
  if(!after||(notify&&after<=1&&Get<uint8_t>(voice,0x64)!=0))env.RetireVoiceContext(voice);
  if(Get<uint32_t>(voice,0x60)==0) {env.DestroyVoiceContext(voice,0);env.FreeVoiceContext(voice);}
}
void ReleaseAudioPlaying(AudioPlayingLifetimeContext& context,uint32_t playing,std::span<uint8_t,112> row,
                          AudioPlayingLifetimeEnv& env,ExternalAudioCookieEnv& cookies) {
  auto registry=context.registry;auto* p=registry.data();auto* r=row.data();
  if(Get<uint32_t>(r,0x18)||Get<uint32_t>(r,0x20)) {env.LeavePlaying(p+0x18);return;}
  if(auto* pending=Get<uint8_t*>(r,0x10)) {
    Put(row,0x18,uint32_t(0));env.FreePlaying(pending);Put(row,0x10,uint64_t(0));Put(row,0x1c,uint32_t(0));
  }
  if(Get<uint32_t>(r,0x60)&0x400000)env.FinishVoice(context.voiceManager,playing);
  const uint64_t callback=Get<uint64_t>(r,0x50);const uint32_t flags=Get<uint32_t>(r,0x60);
  std::array<uint8_t,24> info;
  Put(info,0,Get<uint64_t>(r,0x58));Put(info,8,Get<uint64_t>(r,0x28));Put(info,0x10,playing);Put(info,0x14,Get<uint32_t>(r,0x24));
  const uint32_t count=Get<uint32_t>(p,8);
  if(count) {
    auto* bucket=Get<uint8_t*>(p,0)+uint64_t(playing%count)*8;
    auto* current=Get<uint8_t*>(bucket,0);uint8_t* previous=nullptr;
    while(current&&Get<uint32_t>(current,0x4c)!=playing) {previous=current;current=Get<uint8_t*>(current,0x68);}
    if(current) {
      auto* next=Get<uint8_t*>(current,0x68);
      if(previous)std::memcpy(previous+0x68,&next,8);else std::memcpy(bucket,&next,8);
      Put(registry,0x10,Get<uint32_t>(p,0x10)-1);
    }
  }
  //Native scratch descriptor has undefined padding; only these six fields belong to its callback contract.
  std::array<uint8_t,48> observerInfo{};
  Put(observerInfo,0,Get<uint8_t*>(r,0x30));Put(observerInfo,8,Get<uint32_t>(r,0x4c));Put(observerInfo,0x10,uint32_t(0));
  Put(observerInfo,0x18,uint8_t(0xff));Put(observerInfo,0x20,uint8_t(0xff));Put(observerInfo,0x28,uint64_t(0));
  DrainAudioObservers(row.first<0xc>(),observerInfo,context.observerManager,env);
  if(auto* voice=Get<uint8_t*>(r,0x30))ReleaseAudioVoiceContext(std::span<uint8_t,0x68>(voice,0x68),env);
  if(auto* cookie=Get<uint8_t*>(r,0x38))ReleaseExternalAudioCookie(cookie,cookies);
  if(auto* observers=Get<uint8_t*>(r,0)) {
    Put(row,8,uint32_t(0));env.FreePlaying(observers);Put(row,0,uint64_t(0));Put(row,0xc,uint32_t(0));
  }
  env.FreePlaying(r);
  if(flags&1) {
    env.ResetCompletionEvent(context.completionEvent);env.LeavePlaying(p+0x18);
    env.EndCallback(callback,1,info);env.SetCompletionEvent(context.completionEvent);
  } else env.LeavePlaying(p+0x18);
}
void CancelAudioPlaying(AudioPlayingLifetimeContext& context,uint32_t playing,AudioPlayingLifetimeEnv& env,
                         ExternalAudioCookieEnv& cookies) {
  auto* p=context.registry.data();env.EnterPlaying(p+0x18);
  const uint32_t count=Get<uint32_t>(p,8);
  if(count) {
    auto* row=Get<uint8_t*>(Get<uint8_t*>(p,0),uint64_t(playing%count)*8);
    while(row&&Get<uint32_t>(row,0x4c)!=playing)row=Get<uint8_t*>(row,0x68);
    if(row) {
      const uint32_t references=Get<uint32_t>(row,0x20)-1;std::memcpy(row+0x20,&references,4);
      ReleaseAudioPlaying(context,playing,std::span<uint8_t,112>(row,112),env,cookies);return;
    }
  }
  env.LeavePlaying(p+0x18);
}
uint32_t UnregisterAudioSubscriptionObject(std::span<uint8_t,0x34> reference,const void* object) {
  auto* record=reference.data();auto* current=Get<uint8_t*>(record,0x28);
  const auto end=reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(current)+uint64_t(Get<uint32_t>(record,0x30))*8);
  while(current!=end) {
    if(Get<const void*>(current,0)==object) {
      auto* last=end-8;
      if(current<last)Put(std::span<uint8_t>(current,8),0,Get<const void*>(last,0));
      Put(reference,0x30,Get<uint32_t>(record,0x30)-1u);return 1;
    }
    current+=8;
  }
  return 2;
}
namespace {
void FreeSubscriptionBuffer(uint8_t* node,size_t pointer,AudioSubscriptionLifetimeEnv& env) {
  if(auto* data=Get<uint8_t*>(node,pointer)) {
    auto record=std::span<uint8_t>(node,pointer+0x10);Put(record,pointer+8,0u);
    env.FreeSubscriptionResource(0,data);
    Put(record,pointer,static_cast<uint8_t*>(nullptr));Put(record,pointer+12,0u);
  }
}
int64_t SubscriptionLast(uint32_t count) {return std::bit_cast<int32_t>(count-1u);}
uint8_t* SubscriptionAt(uint8_t* data,int64_t index,uint32_t stride) {
  return reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(data)+uint64_t(index)*stride);
}
void DestroySubscriptionBranch(uint8_t* node,unsigned depth,AudioSubscriptionLifetimeEnv& env) {
  if(!depth)node[4]=0;
  else {
    for(int64_t index=SubscriptionLast(Get<uint32_t>(node,0x10));index>=0;--index)
      DestroySubscriptionBranch(SubscriptionAt(Get<uint8_t*>(node,8),index,24),depth-1,env);
  }
  FreeSubscriptionBuffer(node,8,env);
  if(depth)node[depth==1?4:6]=0;
}
void DestroySubscriptionObject(uint8_t* slot,const void* vtable,AudioSubscriptionLifetimeEnv& env) {
  if(auto* object=Get<uint8_t*>(slot,0)) {
    auto record=std::span<uint8_t>(object,0x30);Put(record,0,vtable);
    if(auto* reference=Get<uint8_t*>(object,0x10)) {
      env.UnregisterSubscriptionObject(reference,object);Put(record,0x10,static_cast<uint8_t*>(nullptr));
    }
    object[0x28]=0;Put(record,8,uint64_t(0));env.FreeSubscriptionResource(16,object);
    Put(std::span<uint8_t>(slot,8),0,static_cast<uint8_t*>(nullptr));
  }
}
}
void DestroyAudioSubscriptionEntry(std::span<uint8_t,0x20> entry,AudioSubscriptionLifetimeEnv& env) {
  auto* record=entry.data();
  for(int64_t index=SubscriptionLast(Get<uint32_t>(record,0x18));index>=0;--index)
    DestroySubscriptionBranch(SubscriptionAt(Get<uint8_t*>(record,0x10),index,24),3,env);
  FreeSubscriptionBuffer(record,0x10,env);record[0xa]=0;
}
void ResetAudioSubscriptionRow(std::span<uint8_t,40> row,const void* vtable,AudioSubscriptionLifetimeEnv& env) {
  DestroySubscriptionObject(row.data(),vtable,env);Put(row,0x10,0u);
  const uint8_t flags=row[0x18];row[0x18]=(flags&0xfe)|uint8_t((flags&0xfc)!=0);
}
void ResetAudioSubscriptionState(std::span<uint8_t,0x18> state,const void* vtable,AudioSubscriptionLifetimeEnv& env) {
  auto* record=state.data();auto* row=Get<uint8_t*>(record,0);uint32_t count=Get<uint32_t>(record,8);
  auto* end=SubscriptionAt(row,count,40);
  if(row!=end) {
    for(;;) {
      ResetAudioSubscriptionRow(std::span<uint8_t,40>(row,40),vtable,env);
      row+=40;count=Get<uint32_t>(record,8);auto* data=Get<uint8_t*>(record,0);
      if(row==SubscriptionAt(data,count,40)) {row=data;break;}
    }
  }
  if(row) {
    end=SubscriptionAt(row,count,40);
    while(row!=end) {
      DestroySubscriptionObject(row,vtable,env);FreeSubscriptionBuffer(row,8,env);row+=40;
    }
    auto* allocation=Get<uint8_t*>(record,0);Put(state,8,0u);
    env.FreeSubscriptionResource(0,allocation);
    Put(state,0,static_cast<uint8_t*>(nullptr));Put(state,0xc,0u);
  }
  Put(state,0x10,uint16_t(0xffff));
}
void ReleaseAudioSubscriptions(std::span<uint8_t,0x30> state,const void* vtable,AudioSubscriptionLifetimeEnv& env) {
  auto* record=state.data();
  for(int64_t index=SubscriptionLast(Get<uint32_t>(record,0x28));index>=0;--index)
    DestroyAudioSubscriptionEntry(std::span<uint8_t,0x20>(SubscriptionAt(Get<uint8_t*>(record,0x20),index,32),32),env);
  FreeSubscriptionBuffer(record,0x20,env);record[0x1c]=0;
  ResetAudioSubscriptionState(std::span<uint8_t,0x18>(record,0x18),vtable,env);
}
uint8_t* FindAudioSubscriptionEntry(std::span<uint8_t,16> entries,uint64_t key) {
  const auto result=detail::FindSortedAudioKey(Get<const uint8_t*>(entries.data(),0),Get<uint32_t>(entries.data(),8),32,key);
  return result.found?const_cast<uint8_t*>(result.slot):nullptr;
}
bool EraseAudioSubscriptionEntry(std::span<uint8_t,16> entries,uint64_t key) {
  auto* slot=FindAudioSubscriptionEntry(entries,key);
  if(!slot)return false;
  auto* last=SubscriptionAt(Get<uint8_t*>(entries.data(),0),uint64_t(Get<uint32_t>(entries.data(),8)-1u),32);
  if(slot<last)std::memmove(slot,slot+32,uint32_t(reinterpret_cast<uintptr_t>(last)-reinterpret_cast<uintptr_t>(slot))&0xffffffe0u);
  Put(entries,8,Get<uint32_t>(entries.data(),8)-1u);return true;
}
namespace {
void ReturnSubscriptionRowIndex(uint16_t index,std::span<uint8_t,48> deferred,
    const void* vtable,AudioSubscriptionLifetimeEnv& env) {
  auto* row=SubscriptionAt(Get<uint8_t*>(deferred.data(),0),index,40);
  ResetAudioSubscriptionRow(std::span<uint8_t,40>(row,40),vtable,env);
  Put(std::span<uint8_t,40>(row,40),0x20,Get<uint16_t>(deferred.data(),0x10));
  Put(deferred,0x10,index);
}
void ReturnSubscriptionRow(uint8_t* owner,size_t indexOffset,size_t flagOffset,std::span<uint8_t,48> deferred,
    const void* vtable,AudioSubscriptionLifetimeEnv& env) {
  const uint16_t index=Get<uint16_t>(owner,indexOffset);
  ReturnSubscriptionRowIndex(index,deferred,vtable,env);owner[flagOffset]=0;
}
}
bool RemoveAudioSubscriptions(std::span<uint8_t,24> active,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,48> info,std::span<uint8_t,48> scratch,std::span<uint8_t,48> removed,
  const void* vtable,AudioSubscriptionRemovalEnv& env) {
  const uint64_t key=Get<uint64_t>(info.data(),0);
  auto entries=active.subspan<8,16>();
  const auto remove=[&](uint8_t* entry) {
    return env.RemoveSubscriptionEntry(std::span<uint8_t,32>(entry,32),deferred,info.subspan<8,40>(),scratch,removed.subspan<8,40>());
  };
  if(!key) {
    for(int64_t index=SubscriptionLast(Get<uint32_t>(active.data(),0x10));index>=0;--index) {
      auto* entry=SubscriptionAt(Get<uint8_t*>(active.data(),8),index,32);
      Put(removed,0,Get<uint64_t>(entry,0));
      if(remove(entry)) {
        DestroyAudioSubscriptionEntry(std::span<uint8_t,32>(entry,32),env);
        auto* slot=SubscriptionAt(Get<uint8_t*>(active.data(),8),index,32);
        const uint32_t count=Get<uint32_t>(active.data(),0x10);
        if(uint32_t(index)+1<count)std::memmove(slot,slot+32,uint32_t((count-uint32_t(index)-1u)*32));
        Put(active,0x10,Get<uint32_t>(active.data(),0x10)-1u);
      }
    }
  } else if(auto* entry=FindAudioSubscriptionEntry(entries,key)) {
    Put(removed,0,key);
    if(remove(entry)) {
      DestroyAudioSubscriptionEntry(std::span<uint8_t,32>(entry,32),env);
      EraseAudioSubscriptionEntry(entries,Get<uint64_t>(info.data(),0));
    }
  }
  Put(removed,0,uint64_t(0));
  if(!Get<uint64_t>(info.data(),0)&&!Get<uint32_t>(info.data(),8)&&!Get<uint32_t>(info.data(),0x10)&&
     info[0x18]==0xff&&info[0x20]==0xff&&!Get<uint64_t>(info.data(),0x28)&&active[4]&&Get<uint64_t>(scratch.data(),0)) {
    ReturnSubscriptionRow(active.data(),2,4,deferred,vtable,env);
  }
  if(!Get<uint32_t>(active.data(),0x10))FreeSubscriptionBuffer(active.data(),8,env);
  return !active[4]&&!Get<uint32_t>(active.data(),0x10);
}
uint8_t* FindAudioSubscriptionProperty(std::span<uint8_t,16> properties,uint32_t key) {
  const auto result=detail::FindSortedAudioKey(Get<const uint8_t*>(properties.data(),0),Get<uint32_t>(properties.data(),8),24,key);
  return result.found?const_cast<uint8_t*>(result.slot):nullptr;
}
bool EraseAudioSubscriptionProperty(std::span<uint8_t,16> properties,uint32_t key) {
  auto* slot=FindAudioSubscriptionProperty(properties,key);
  if(!slot)return false;
  auto* last=SubscriptionAt(Get<uint8_t*>(properties.data(),0),uint64_t(Get<uint32_t>(properties.data(),8)-1u),24);
  if(slot<last) {
    const int64_t bytes=std::bit_cast<int64_t>(uint64_t(reinterpret_cast<uintptr_t>(last)-reinterpret_cast<uintptr_t>(slot)));
    std::memmove(slot,slot+24,uint32_t(bytes/24)*24u);
  }
  Put(properties,8,Get<uint32_t>(properties.data(),8)-1u);return true;
}
void DestroyAudioSubscriptionProperty(std::span<uint8_t,24> property,AudioSubscriptionLifetimeEnv& env) {
  DestroySubscriptionBranch(property.data(),3,env);
}
bool RemoveAudioSubscriptionEntry(std::span<uint8_t,32> entry,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,40> info,std::span<uint8_t,48> scratch,std::span<uint8_t,40> removed,
  const void* vtable,AudioSubscriptionPropertyRemovalEnv& env) {
  const uint32_t key=Get<uint32_t>(info.data(),0);
  auto properties=entry.subspan<0x10,16>();
  const auto remove=[&](uint8_t* property) {
    return env.RemoveSubscriptionProperty(std::span<uint8_t,24>(property,24),deferred,info.subspan<8,32>(),scratch,removed.subspan<8,32>());
  };
  if(!key) {
    for(int64_t index=SubscriptionLast(Get<uint32_t>(entry.data(),0x18));index>=0;--index) {
      auto* property=SubscriptionAt(Get<uint8_t*>(entry.data(),0x10),index,24);
      Put(removed,0,Get<uint32_t>(property,0));
      if(remove(property)) {
        DestroyAudioSubscriptionProperty(std::span<uint8_t,24>(property,24),env);
        auto* slot=SubscriptionAt(Get<uint8_t*>(entry.data(),0x10),index,24);
        const uint32_t count=Get<uint32_t>(entry.data(),0x18);
        if(uint32_t(index)+1<count)std::memmove(slot,slot+24,uint32_t((count-uint32_t(index)-1u)*24));
        Put(entry,0x18,Get<uint32_t>(entry.data(),0x18)-1u);
      }
    }
  } else if(auto* property=FindAudioSubscriptionProperty(properties,key)) {
    Put(removed,0,key);
    if(remove(property)) {
      DestroyAudioSubscriptionProperty(std::span<uint8_t,24>(property,24),env);
      EraseAudioSubscriptionProperty(properties,Get<uint32_t>(info.data(),0));
    }
  }
  Put(removed,0,uint32_t(0));
  if(!Get<uint32_t>(info.data(),0)&&!Get<uint32_t>(info.data(),8)&&info[0x10]==0xff&&
     info[0x18]==0xff&&!Get<uint64_t>(info.data(),0x20)&&entry[0xa]&&Get<uint64_t>(scratch.data(),0))
    ReturnSubscriptionRow(entry.data(),8,0xa,deferred,vtable,env);
  if(!Get<uint32_t>(entry.data(),0x18))FreeSubscriptionBuffer(entry.data(),0x10,env);
  return !entry[0xa]&&!Get<uint32_t>(entry.data(),0x18);
}
void DestroyAudioSubscriptionValue(std::span<uint8_t,24> value,AudioSubscriptionLifetimeEnv& env) {
  DestroySubscriptionBranch(value.data(),2,env);
}
bool RemoveAudioSubscriptionProperty(std::span<uint8_t,24> property,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,32> info,std::span<uint8_t,48> scratch,std::span<uint8_t,32> removed,
  const void* vtable,AudioSubscriptionValueRemovalEnv& env) {
  const uint32_t key=Get<uint32_t>(info.data(),0);
  auto values=property.subspan<8,16>();
  const auto remove=[&](uint8_t* value) {
    return env.RemoveSubscriptionValue(std::span<uint8_t,24>(value,24),deferred,info.subspan<8,24>(),scratch,removed.subspan<8,24>());
  };
  if(!key) {
    for(int64_t index=SubscriptionLast(Get<uint32_t>(property.data(),0x10));index>=0;--index) {
      auto* value=SubscriptionAt(Get<uint8_t*>(property.data(),8),index,24);
      Put(removed,0,Get<uint32_t>(value,0));
      if(remove(value)) {
        DestroyAudioSubscriptionValue(std::span<uint8_t,24>(value,24),env);
        auto* slot=SubscriptionAt(Get<uint8_t*>(property.data(),8),index,24);
        const uint32_t count=Get<uint32_t>(property.data(),0x10);
        if(uint32_t(index)+1<count)std::memmove(slot,slot+24,uint32_t((count-uint32_t(index)-1u)*24));
        Put(property,0x10,Get<uint32_t>(property.data(),0x10)-1u);
      }
    }
  } else if(auto* value=FindAudioSubscriptionProperty(values,key)) {
    Put(removed,0,key);
    if(remove(value)) {
      DestroyAudioSubscriptionValue(std::span<uint8_t,24>(value,24),env);
      EraseAudioSubscriptionProperty(values,Get<uint32_t>(info.data(),0));
    }
  }
  Put(removed,0,uint32_t(0));
  if(!Get<uint32_t>(info.data(),0)&&info[8]==0xff&&info[0x10]==0xff&&
     !Get<uint64_t>(info.data(),0x18)&&property[6]&&Get<uint64_t>(scratch.data(),0))
    ReturnSubscriptionRow(property.data(),4,6,deferred,vtable,env);
  if(!Get<uint32_t>(property.data(),0x10))FreeSubscriptionBuffer(property.data(),8,env);
  return !property[6]&&!Get<uint32_t>(property.data(),0x10);
}
uint8_t* FindAudioSubscriptionKind(std::span<uint8_t,16> kinds,uint8_t key) {
  const auto result=detail::FindSortedAudioKey(Get<const uint8_t*>(kinds.data(),0),Get<uint32_t>(kinds.data(),8),24,key);
  return result.found?const_cast<uint8_t*>(result.slot):nullptr;
}
bool EraseAudioSubscriptionKind(std::span<uint8_t,16> kinds,uint8_t key) {
  auto* slot=FindAudioSubscriptionKind(kinds,key);
  if(!slot)return false;
  auto* last=SubscriptionAt(Get<uint8_t*>(kinds.data(),0),uint64_t(Get<uint32_t>(kinds.data(),8)-1u),24);
  if(slot<last) {
    const int64_t bytes=std::bit_cast<int64_t>(uint64_t(reinterpret_cast<uintptr_t>(last)-reinterpret_cast<uintptr_t>(slot)));
    std::memmove(slot,slot+24,uint32_t(bytes/24)*24u);
  }
  Put(kinds,8,Get<uint32_t>(kinds.data(),8)-1u);return true;
}
uint8_t* FindAudioSubscriptionContext(std::span<uint8_t,16> contexts,uint64_t key) {
  const auto result=detail::FindSortedAudioKey(Get<const uint8_t*>(contexts.data(),0),Get<uint32_t>(contexts.data(),8),16,key);
  return result.found?const_cast<uint8_t*>(result.slot):nullptr;
}
bool EraseAudioSubscriptionContext(std::span<uint8_t,16> contexts,uint64_t key) {
  auto* slot=FindAudioSubscriptionContext(contexts,key);
  if(!slot)return false;
  auto* last=SubscriptionAt(Get<uint8_t*>(contexts.data(),0),uint64_t(Get<uint32_t>(contexts.data(),8)-1u),16);
  if(slot<last)std::memmove(slot,slot+16,uint32_t(reinterpret_cast<uintptr_t>(last)-reinterpret_cast<uintptr_t>(slot))&0xfffffff0u);
  Put(contexts,8,Get<uint32_t>(contexts.data(),8)-1u);return true;
}
void DestroyAudioSubscriptionKind(std::span<uint8_t,24> kind,AudioSubscriptionLifetimeEnv& env) {
  DestroySubscriptionBranch(kind.data(),1,env);
}
void DestroyAudioSubscriptionContext(std::span<uint8_t,24> context,AudioSubscriptionLifetimeEnv& env) {
  DestroySubscriptionBranch(context.data(),0,env);
}
bool RemoveAudioSubscriptionContext(std::span<uint8_t,24> context,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,8> info,std::span<uint8_t,48> scratch,std::span<uint8_t,8> removed,
  const void* vtable,AudioSubscriptionLifetimeEnv& env) {
  if(context[4]&&Get<uint64_t>(scratch.data(),0))ReturnSubscriptionRow(context.data(),2,4,deferred,vtable,env);
  //4e18289 reads the context key after the observer-row callbacks, including descriptor aliases.
  const uint64_t key=Get<uint64_t>(info.data(),0);auto rows=context.subspan<8,16>();
  if(!key) {
    for(int64_t index=SubscriptionLast(Get<uint32_t>(context.data(),0x10));index>=0;--index) {
      auto* row=SubscriptionAt(Get<uint8_t*>(context.data(),8),index,16);Put(removed,0,Get<uint64_t>(row,0));
      if(Get<uint64_t>(scratch.data(),0)) {
        ReturnSubscriptionRowIndex(Get<uint16_t>(row,8),deferred,vtable,env);
        auto* slot=SubscriptionAt(Get<uint8_t*>(context.data(),8),index,16);
        const uint32_t count=Get<uint32_t>(context.data(),0x10);
        if(uint32_t(index)+1<count)std::memmove(slot,slot+16,uint32_t((count-uint32_t(index)-1u)*16));
        Put(context,0x10,Get<uint32_t>(context.data(),0x10)-1u);
      }
    }
    if(!Get<uint32_t>(context.data(),0x10))FreeSubscriptionBuffer(context.data(),8,env);
  } else if(auto* row=FindAudioSubscriptionContext(rows,key)) {
    Put(removed,0,key);
    if(Get<uint64_t>(scratch.data(),0)) {
      ReturnSubscriptionRowIndex(Get<uint16_t>(row,8),deferred,vtable,env);
      EraseAudioSubscriptionContext(rows,Get<uint64_t>(info.data(),0));
    }
  }
  Put(removed,0,uint64_t(0));return !context[4]&&!Get<uint32_t>(context.data(),0x10);
}
namespace {
template<size_t N> bool RemoveSubscriptionByteBranches(std::span<uint8_t,24> root,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,N> info,std::span<uint8_t,48> scratch,std::span<uint8_t,N> removed,
  const void* vtable,AudioSubscriptionLifetimeEnv& env) {
  //4e18400/4e18700 have the same byte-key24B removal; the owned depth and free-index/flag differ.
  constexpr unsigned depth=N==24?1:0;constexpr size_t indexOffset=N==24?4:2,flagOffset=N==24?6:4;
  const uint8_t key=info[0];auto kinds=root.subspan<8,16>();
  const auto remove=[&](uint8_t* kind) {
    if constexpr(N==24)return RemoveAudioSubscriptionKind(std::span<uint8_t,24>(kind,24),deferred,
      info.template subspan<8,16>(),scratch,removed.template subspan<8,16>(),vtable,env);
    else return RemoveAudioSubscriptionContext(std::span<uint8_t,24>(kind,24),deferred,
      info.template subspan<8,8>(),scratch,removed.template subspan<8,8>(),vtable,env);
  };
  if(key==0xff) {
    for(int64_t index=SubscriptionLast(Get<uint32_t>(root.data(),0x10));index>=0;--index) {
      auto* kind=SubscriptionAt(Get<uint8_t*>(root.data(),8),index,24);removed[0]=kind[0];
      if(remove(kind)) {
        DestroySubscriptionBranch(kind,depth,env);
        auto* slot=SubscriptionAt(Get<uint8_t*>(root.data(),8),index,24);
        const uint32_t count=Get<uint32_t>(root.data(),0x10);
        if(uint32_t(index)+1<count)std::memmove(slot,slot+24,uint32_t((count-uint32_t(index)-1u)*24));
        Put(root,0x10,Get<uint32_t>(root.data(),0x10)-1u);
      }
    }
  } else if(auto* kind=FindAudioSubscriptionKind(kinds,key)) {
    removed[0]=key;
    if(remove(kind)) {DestroySubscriptionBranch(kind,depth,env);EraseAudioSubscriptionKind(kinds,info[0]);}
  }
  removed[0]=0xff;
  bool empty=info[0]==0xff&&!Get<uint64_t>(info.data(),N-8);
  if constexpr(N==24)empty=empty&&info[8]==0xff;
  if(empty&&root[flagOffset]&&Get<uint64_t>(scratch.data(),0))
    ReturnSubscriptionRow(root.data(),indexOffset,flagOffset,deferred,vtable,env);
  if(!Get<uint32_t>(root.data(),0x10))FreeSubscriptionBuffer(root.data(),8,env);
  return !root[flagOffset]&&!Get<uint32_t>(root.data(),0x10);
}
struct SubscriptionTreeEnv final : AudioSubscriptionRemovalEnv,AudioSubscriptionPropertyRemovalEnv,AudioSubscriptionValueRemovalEnv {
  const void* vtable;AudioSubscriptionLifetimeEnv& heap;
  SubscriptionTreeEnv(const void* vtable,AudioSubscriptionLifetimeEnv& heap):vtable(vtable),heap(heap) {}
  void FreeSubscriptionResource(uint32_t pool,uint8_t* resource) override {heap.FreeSubscriptionResource(pool,resource);}
  void UnregisterSubscriptionObject(uint8_t* reference,uint8_t* object) override {heap.UnregisterSubscriptionObject(reference,object);}
  bool RemoveSubscriptionEntry(std::span<uint8_t,32> entry,std::span<uint8_t,48> deferred,
    std::span<const uint8_t,40> info,std::span<uint8_t,48> scratch,std::span<uint8_t,40> removed) override {
    return RemoveAudioSubscriptionEntry(entry,deferred,info,scratch,removed,vtable,*this);
  }
  bool RemoveSubscriptionProperty(std::span<uint8_t,24> property,std::span<uint8_t,48> deferred,
    std::span<const uint8_t,32> info,std::span<uint8_t,48> scratch,std::span<uint8_t,32> removed) override {
    return RemoveAudioSubscriptionProperty(property,deferred,info,scratch,removed,vtable,*this);
  }
  bool RemoveSubscriptionValue(std::span<uint8_t,24> value,std::span<uint8_t,48> deferred,
    std::span<const uint8_t,24> info,std::span<uint8_t,48> scratch,std::span<uint8_t,24> removed) override {
    return RemoveAudioSubscriptionValue(value,deferred,info,scratch,removed,vtable,heap);
  }
};
}
bool RemoveAudioSubscriptionValue(std::span<uint8_t,24> value,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,24> info,std::span<uint8_t,48> scratch,std::span<uint8_t,24> removed,
  const void* vtable,AudioSubscriptionLifetimeEnv& env) {
  return RemoveSubscriptionByteBranches(value,deferred,info,scratch,removed,vtable,env);
}
bool RemoveAudioSubscriptionKind(std::span<uint8_t,24> kind,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,16> info,std::span<uint8_t,48> scratch,std::span<uint8_t,16> removed,
  const void* vtable,AudioSubscriptionLifetimeEnv& env) {
  return RemoveSubscriptionByteBranches(kind,deferred,info,scratch,removed,vtable,env);
}
bool RemoveAudioSubscriptionTree(std::span<uint8_t,24> active,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,48> info,std::span<uint8_t,48> scratch,std::span<uint8_t,48> removed,
  const void* vtable,AudioSubscriptionLifetimeEnv& heap) {
  SubscriptionTreeEnv env(vtable,heap);return RemoveAudioSubscriptions(active,deferred,info,scratch,removed,vtable,env);
}
uint32_t RemoveAudioRegistrationReference(std::span<uint8_t,0x11> rows,const void* reference) {
  auto* record=rows.data();auto* current=Get<uint8_t*>(record,0);const uint32_t count=Get<uint32_t>(record,8);
  auto* end=SubscriptionAt(current,count,16);
  while(current!=end) {
    if(Get<const void*>(current,0)==reference) {
      auto* last=SubscriptionAt(Get<uint8_t*>(record,0),uint64_t(count-1u),16);
      if(current<last)std::memmove(current,current+16,uint32_t(reinterpret_cast<uintptr_t>(last)-reinterpret_cast<uintptr_t>(current))&0xfffffff0u);
      Put(rows,8,Get<uint32_t>(record,8)-1u);
      const uint8_t flags=rows[0x10];rows[0x10]=(flags&0xfe)|uint8_t((flags&0xfc)!=0);return 1;
    }
    current+=16;
  }
  return 2;
}
uint32_t RemoveAudioRegistrationSource(std::span<uint8_t,0x3a> source,const void* reference,AudioSubscriptionLifetimeEnv& env) {
  auto* record=source.data();auto* current=Get<uint8_t*>(record,0x10);uint8_t* prior=nullptr;
  while(current) {
    if(Get<const void*>(current,8)==reference) {
      auto* next=Get<uint8_t*>(current,0);
      if(source[0x38]) {Put(std::span<uint8_t>(current,16),8,static_cast<const void*>(nullptr));prior=current;source[0x39]=1;}
      else {
        if(current==Get<uint8_t*>(record,0x10))Put(source,0x10,next);
        else Put(std::span<uint8_t>(prior,8),0,next);
        if(current==Get<uint8_t*>(record,0x18))Put(source,0x18,prior);
        auto* owned=Get<uint8_t*>(record,0x28);
        const auto start=reinterpret_cast<uintptr_t>(owned),address=reinterpret_cast<uintptr_t>(current);
        if(address>=start&&address<reinterpret_cast<uintptr_t>(SubscriptionAt(owned,Get<uint32_t>(record,0x30),24))) {
          Put(std::span<uint8_t>(current,8),0,Get<uint8_t*>(record,0x20));
          Put(source,0x34,Get<uint32_t>(record,0x34)-1u);Put(source,0x20,current);
        } else {env.FreeSubscriptionResource(0,current);Put(source,0x34,Get<uint32_t>(record,0x34)-1u);}
      }
      current=next;
    } else {prior=current;current=Get<uint8_t*>(current,0);}
  }
  return 1;
}
void DrainAudioRegistrations(std::span<uint8_t,0x44> reference,const void*& actualManager,AudioRegistrationDrainEnv& env) {
  auto* record=reference.data();auto* current=Get<uint8_t*>(record,0x38);
  while(current!=SubscriptionAt(Get<uint8_t*>(record,0x38),Get<uint32_t>(record,0x40),8)) {
    env.RemoveRegistration(actualManager,Get<uint64_t>(current,0),record);current+=8;
  }
  Put(reference,0x40,0u);
}
void FinishAudioRegistrations(std::span<uint8_t,0xc4> reference,const void*& actualManager,AudioRegistrationDrainEnv& env) {
  Put(reference,0xc0,3u);DrainAudioRegistrations(reference.first<0x44>(),actualManager,env);Put(reference,0x98,0u);
}
namespace {
template<class Key> uint8_t* FindEventSubscription(std::span<uint8_t,16> rows,Key key) {
  const auto found=detail::FindSortedAudioKey(Get<uint8_t*>(rows.data(),0),Get<uint32_t>(rows.data(),8),40,key);
  return found.found?const_cast<uint8_t*>(found.slot):nullptr;
}
bool EmptyRegistrationDescriptor(std::span<const uint8_t> info) {
  return (info.size()!=48||!Get<uint64_t>(info.data(),0))&&
    (info.size()<40||!Get<uint32_t>(info.data(),info.size()-40))&&
    (info.size()<32||!Get<uint32_t>(info.data(),info.size()-32))&&
    info[info.size()-24]==0xff&&info[info.size()-16]==0xff&&!Get<uint64_t>(info.data(),info.size()-8);
}
void ResetRegistrationDescriptor(std::span<uint8_t> info) {
  if(info.size()==48)Put(info,0,uint64_t(0));
  if(info.size()>=40)Put(info,info.size()-40,0u);
  if(info.size()>=32)Put(info,info.size()-32,0u);
  info[info.size()-24]=info[info.size()-16]=0xff;Put(info,info.size()-8,uint64_t(0));
}
template<bool Event> uint8_t* SelectRegistrationValue(uint8_t* record,std::span<uint8_t,24> info) {
  constexpr size_t data=Event?0x18:8,childOwner=Event?8:2,childFlag=Event?0x10:4,owner=Event?8:4,flag=Event?0x10:6;
  const auto find=[&](uint8_t* node,uint8_t key) {
    const auto rows=std::span<uint8_t,16>(node+data,16);
    if constexpr(Event)return FindAudioEventSubscriptionKind(rows,key);else return FindAudioSubscriptionKind(rows,key);
  };
  if(!EmptyRegistrationDescriptor(info)) {
    const uint8_t key=info[0];auto* first=find(record,key);
    if(!first&&key!=0xff) {info[0]=0xff;first=find(record,0xff);}
    if(first) {
      if(info[8]!=0xff||Get<uint64_t>(info.data(),16)) {
        const uint8_t kind=info[8];auto* second=find(first,kind);
        if(!second&&kind!=0xff) {info[8]=0xff;second=find(first,0xff);}
        if(second) {
          const uint64_t context=Get<uint64_t>(info.data(),16);
          if(context)if(auto* row=FindAudioSubscriptionContext(std::span<uint8_t,16>(second+data,16),context))return row+8;
          Put(info,16,uint64_t(0));if(second[childFlag])return second+childOwner;
        }
      }
      info[8]=0xff;Put(info,16,uint64_t(0));if(first[childFlag])return first+childOwner;
    }
  }
  ResetRegistrationDescriptor(info);return record[flag]?record+owner:nullptr;
}
template<bool Event> uint8_t* SelectRegistrationEntry(uint8_t* record,std::span<uint8_t,40> info) {
  constexpr size_t data=Event?0x18:0x10,childData=Event?0x18:8,childOwner=Event?8:4,childFlag=Event?0x10:6,flag=Event?0x10:0xa;
  const auto find=[&](uint8_t* node,size_t at,uint32_t key) {
    const auto rows=std::span<uint8_t,16>(node+at,16);
    if constexpr(Event)return FindAudioEventSubscriptionProperty(rows,key);else return FindAudioSubscriptionProperty(rows,key);
  };
  if(!EmptyRegistrationDescriptor(info)) {
    const uint32_t key=Get<uint32_t>(info.data(),0);auto* first=find(record,data,key);
    if(!first&&key) {Put(info,0,0u);first=find(record,data,0);}
    if(first) {
      if(!EmptyRegistrationDescriptor(info.subspan<8,32>())) {
        const uint32_t value=Get<uint32_t>(info.data(),8);auto* second=find(first,childData,value);
        if(!second&&value) {Put(info,8,0u);second=find(first,childData,0);}
        if(second)if(auto* owner=SelectRegistrationValue<Event>(second,info.subspan<16,24>()))return owner;
      }
      Put(info,8,0u);info[16]=info[24]=0xff;Put(info,32,uint64_t(0));if(first[childFlag])return first+childOwner;
    }
  }
  ResetRegistrationDescriptor(info);return record[flag]?record+8:nullptr;
}
}
uint8_t* FindAudioEventSubscriptionEntry(std::span<uint8_t,16> rows,uint64_t key) {return FindEventSubscription(rows,key);}
uint8_t* FindAudioEventSubscriptionProperty(std::span<uint8_t,16> rows,uint32_t key) {return FindEventSubscription(rows,key);}
uint8_t* FindAudioEventSubscriptionKind(std::span<uint8_t,16> rows,uint8_t key) {return FindEventSubscription(rows,key);}
uint8_t* SelectAudioRegistrationValue(std::span<uint8_t,24> record,std::span<uint8_t,24> info) {return SelectRegistrationValue<false>(record.data(),info);}
uint8_t* SelectAudioRegistrationEntry(std::span<uint8_t,32> record,std::span<uint8_t,40> info) {return SelectRegistrationEntry<false>(record.data(),info);}
uint8_t* SelectAudioEventRegistrationValue(std::span<uint8_t,40> record,std::span<uint8_t,24> info) {return SelectRegistrationValue<true>(record.data(),info);}
uint8_t* SelectAudioEventRegistrationEntry(std::span<uint8_t,40> record,std::span<uint8_t,40> info) {return SelectRegistrationEntry<true>(record.data(),info);}
uint8_t* SelectAudioTypedRegistration(std::span<uint8_t,48> record,std::span<uint8_t,48> info) {
  uint8_t* owner=nullptr;
  if(!EmptyRegistrationDescriptor(info)) {
    const uint64_t key=Get<uint64_t>(info.data(),0);auto* entry=FindAudioSubscriptionEntry(record.subspan<0x20,16>(),key);
    if(!entry&&key) {Put(info,0,uint64_t(0));entry=FindAudioSubscriptionEntry(record.subspan<0x20,16>(),0);}
    if(entry)owner=SelectAudioRegistrationEntry(std::span<uint8_t,32>(entry,32),info.subspan<8,40>());
  }
  if(!owner) {ResetRegistrationDescriptor(info);if(record[0x1c])owner=record.data()+0x1a;}
  return owner?SubscriptionAt(Get<uint8_t*>(record.data(),0),Get<uint16_t>(owner,0),40):nullptr;
}
uint8_t* SelectAudioEventRegistration(std::span<uint8_t,40> record,std::span<uint8_t,48> info) {
  if(!EmptyRegistrationDescriptor(info)) {
    const uint64_t key=Get<uint64_t>(info.data(),0);auto* entry=FindAudioEventSubscriptionEntry(record.subspan<0x18,16>(),key);
    if(!entry&&key) {Put(info,0,uint64_t(0));entry=FindAudioEventSubscriptionEntry(record.subspan<0x18,16>(),0);}
    if(entry)if(auto* owner=SelectAudioEventRegistrationEntry(std::span<uint8_t,40>(entry,40),info.subspan<8,40>()))return owner;
  }
  ResetRegistrationDescriptor(info);return record[0x10]?record.data()+8:nullptr;
}
uint32_t RemoveAudioTypedRegistration(std::span<uint8_t,0x71> node,uint8_t* reference,AudioRegistrationRemovalEnv& env) {
  const auto info=env.RegistrationDescriptor(reference);std::array<uint8_t,48> descriptor;
  std::memcpy(descriptor.data(),info.data(),48);
  auto* row=env.SelectTypedRegistrationRows(std::span<uint8_t,48>(node.data()+0x30,48),descriptor);
  auto* rows=row?row+8:node.data()+0x60;
  return RemoveAudioRegistrationReference(std::span<uint8_t,0x11>(rows,0x11),reference);
}
uint32_t RemoveAudioEventRegistrationReference(std::span<uint8_t,0x80> node,uint8_t* reference,AudioRegistrationRemovalEnv& env) {
  const auto info=env.RegistrationDescriptor(reference);std::array<uint8_t,48> descriptor;
  std::memcpy(descriptor.data(),info.data(),48);
  auto* row=env.SelectEventRegistrationRows(std::span<uint8_t,40>(node.data()+0x58,40),descriptor);
  auto* context=row?Get<uint8_t*>(row,0):nullptr;
  auto* rows=context?context+0x48:node.data()+0x18;
  return RemoveAudioRegistrationReference(std::span<uint8_t,0x11>(rows,0x11),reference);
}
uint32_t RemoveAudioEventRegistration(uint8_t* registry,uint32_t event,uint8_t* reference,AudioRegistrationRemovalEnv& env) {
  auto* node=RetainAudioRegistryContext(registry,event,0x268,env);
  if(!node)return 15;
  const uint32_t status=RemoveAudioEventRegistrationReference(std::span<uint8_t,0x80>(node,0x80),reference,env);
  const auto prior=std::atomic_ref<uint32_t>(*reinterpret_cast<uint32_t*>(node+0x14)).fetch_sub(1,std::memory_order_seq_cst);
  if(prior==1)env.DestroyRegistrationContext(node);
  return status;
}
uint32_t RemoveAudioRegistration(std::span<uint8_t> manager,uint64_t observer,uint8_t* reference,
  uint8_t* source,uint8_t* registry,AudioRegistrationRemovalEnv& env) {
  const uint8_t type=uint8_t(observer>>32);
  if(type==3) {
    if(!source)throw std::invalid_argument("audio registration source has no native binding");
    return RemoveAudioRegistrationSource(std::span<uint8_t,0x3a>(source,0x3a),reference,env);
  }
  if(type==4)return RemoveAudioEventRegistration(registry,uint32_t(observer),reference,env);
  const size_t at=size_t(type)*24;
  if(at+12>manager.size())throw std::invalid_argument("audio registration type table has no native binding");
  const uint32_t count=Get<uint32_t>(manager.data(),at+8);
  if(!count)return 15;
  auto* node=Get<uint8_t**>(manager.data(),at)[uint32_t(observer)%count];
  while(node&&Get<uint32_t>(node,0xc)!=uint32_t(observer))node=Get<uint8_t*>(node,0);
  return node?RemoveAudioTypedRegistration(std::span<uint8_t,0x71>(node,0x71),reference,env):15;
}
namespace {
void FinishEventSubscriptionDefault(uint8_t* record,std::span<const uint8_t,8> control,AudioEventSubscriptionEnv& env) {
  if(record[0x10]&&Get<uint64_t>(control.data(),0))env.FinishRegistration(Get<uint8_t*>(record,8));
}
void FinishEventSubscriptionContexts(uint8_t* record,uint64_t key,std::span<const uint8_t,8> control,
  std::span<uint8_t,8> scratch,AudioEventSubscriptionEnv& env) {
  if(!key) {
    auto* current=Get<uint8_t*>(record,0x18);
    while(current!=SubscriptionAt(Get<uint8_t*>(record,0x18),Get<uint32_t>(record,0x20),16)) {
      Put(scratch,0,Get<uint64_t>(current,0));
      if(Get<uint64_t>(control.data(),0))env.FinishRegistration(Get<uint8_t*>(current,8));
      current+=16;
    }
  } else if(auto* row=FindAudioSubscriptionContext(std::span<uint8_t,16>(record+0x18,16),key)) {
    Put(scratch,0,key);if(Get<uint64_t>(control.data(),0))env.FinishRegistration(Get<uint8_t*>(row,8));
  }
  Put(scratch,0,uint64_t(0));
}
}
void RemoveAudioEventSubscriptionContext(std::span<uint8_t,40> record,uint8_t,std::span<const uint8_t,8> key,
  std::span<const uint8_t,8> control,std::span<uint8_t,8> scratch,AudioEventSubscriptionEnv& env) {
  FinishEventSubscriptionDefault(record.data(),control,env);
  FinishEventSubscriptionContexts(record.data(),Get<uint64_t>(key.data(),0),control,scratch,env);
}
void RemoveAudioEventSubscriptionContextKind(std::span<uint8_t,40> record,uint8_t flag,std::span<const uint8_t,16> info,
  std::span<const uint8_t,8> control,std::span<uint8_t,16> scratch,AudioEventSubscriptionEnv& env) {
  if(info[0]==0xff&&!Get<uint64_t>(info.data(),8))FinishEventSubscriptionDefault(record.data(),control,env);
  const uint8_t kind=info[0];
  if(kind==0xff) {
    const int32_t count=Get<int32_t>(record.data(),0x20);
    for(int32_t i=0;i<count;++i) {
      auto* child=SubscriptionAt(Get<uint8_t*>(record.data(),0x18),uint32_t(i),40);scratch[0]=child[0];
      FinishEventSubscriptionDefault(child,control,env);
      FinishEventSubscriptionContexts(child,Get<uint64_t>(info.data(),8),control,scratch.subspan<8,8>(),env);
    }
  } else if(auto* child=FindAudioEventSubscriptionKind(record.subspan<0x18,16>(),kind)) {
    scratch[0]=kind;RemoveAudioEventSubscriptionContext(std::span<uint8_t,40>(child,40),flag,info.subspan<8,8>(),control,scratch.subspan<8,8>(),env);
  }
  scratch[0]=0xff;
}
namespace {
template<size_t N> void RemoveEventSubscriptionBranch(std::span<uint8_t,40> record,uint8_t flag,std::span<const uint8_t,N> info,
  std::span<const uint8_t,8> control,std::span<uint8_t,N> scratch,AudioEventSubscriptionEnv& env) {
  using Key=std::conditional_t<N==24,uint8_t,uint32_t>;constexpr Key all=N==24?0xff:0;
  if(EmptyRegistrationDescriptor(info))FinishEventSubscriptionDefault(record.data(),control,env);
  const auto child=[&](uint8_t* row) {
    const auto node=std::span<uint8_t,40>(row,40);
    if constexpr(N==24)RemoveAudioEventSubscriptionContextKind(node,flag,info.template subspan<8,16>(),control,scratch.template subspan<8,16>(),env);
    else if constexpr(N==32)RemoveAudioEventSubscriptionKind(node,flag,info.template subspan<8,24>(),control,scratch.template subspan<8,24>(),env);
    else RemoveAudioEventSubscriptionEntry(node,flag,info.template subspan<8,32>(),control,scratch.template subspan<8,32>(),env);
  };
  const Key key=Get<Key>(info.data(),0);
  if(key==all) {
    const int32_t count=Get<int32_t>(record.data(),0x20);
    for(int32_t i=0;i<count;++i) {
      auto* row=SubscriptionAt(Get<uint8_t*>(record.data(),0x18),uint32_t(i),40);
      Put(scratch,0,Get<Key>(row,0));child(row);
    }
  } else {
    uint8_t* row;
    if constexpr(N==24)row=FindAudioEventSubscriptionKind(record.subspan<0x18,16>(),key);
    else row=FindAudioEventSubscriptionProperty(record.subspan<0x18,16>(),key);
    if(row) {Put(scratch,0,key);child(row);}
  }
  Put(scratch,0,all);
}
}
void RemoveAudioEventSubscriptionKind(std::span<uint8_t,40> record,uint8_t flag,std::span<const uint8_t,24> info,
  std::span<const uint8_t,8> control,std::span<uint8_t,24> scratch,AudioEventSubscriptionEnv& env) {
  RemoveEventSubscriptionBranch(record,flag,info,control,scratch,env);
}
void RemoveAudioEventSubscriptionEntry(std::span<uint8_t,40> record,uint8_t flag,std::span<const uint8_t,32> info,
  std::span<const uint8_t,8> control,std::span<uint8_t,32> scratch,AudioEventSubscriptionEnv& env) {
  RemoveEventSubscriptionBranch(record,flag,info,control,scratch,env);
}
void RemoveAudioEventSubscriptionProperty(std::span<uint8_t,40> record,uint8_t flag,std::span<const uint8_t,40> info,
  std::span<const uint8_t,8> control,std::span<uint8_t,40> scratch,AudioEventSubscriptionEnv& env) {
  RemoveEventSubscriptionBranch(record,flag,info,control,scratch,env);
}
void RemoveAudioEventSubscriptions(std::span<uint8_t,40> record,uint8_t flag,std::span<const uint8_t,48> info,AudioEventSubscriptionEnv& env) {
  std::array<uint8_t,48> scratch{};scratch[0x18]=scratch[0x20]=0xff;
  const uint64_t key=Get<uint64_t>(info.data(),0);
  const auto visit=[&](uint8_t* row,uint64_t entry) {
    Put(scratch,0,entry);
    //Native R15 caches entry; only lower scratch+8 is exposed, so local control cannot change.
    RemoveAudioEventSubscriptionProperty(std::span<uint8_t,40>(row,40),flag,info.subspan<8,40>(),
      std::span<const uint8_t,8>(scratch.data(),8),std::span<uint8_t,40>(scratch.data()+8,40),env);
  };
  if(!key) {
    const int32_t count=Get<int32_t>(record.data(),0x20);
    for(int32_t i=0;i<count;++i) {
      auto* row=SubscriptionAt(Get<uint8_t*>(record.data(),0x18),uint32_t(i),40);visit(row,Get<uint64_t>(row,0));
    }
  } else if(auto* row=FindAudioEventSubscriptionEntry(record.subspan<0x18,16>(),key))visit(row,key);
}
AudioPlayingObserverBackend::AudioPlayingObserverBackend(AudioObserverLifetimeEnv& lifetime,const void* vtable,
  AudioSubscriptionLifetimeEnv& heap,const void*& manager,AudioRegistrationDrainEnv& registrations)
  :lifetime_(lifetime),vtable_(vtable),heap_(heap),manager_(manager),registrations_(registrations) {}
void AudioPlayingObserverBackend::EnterRegistry(const void* critical) {lifetime_.EnterRegistry(critical);}
void AudioPlayingObserverBackend::LeaveRegistry(const void* critical) {lifetime_.LeaveRegistry(critical);}
void AudioPlayingObserverBackend::SignalRegistry(const void* event) {lifetime_.SignalRegistry(event);}
void AudioPlayingObserverBackend::DestroyObserverContext(uint8_t* context) {lifetime_.DestroyObserverContext(context);}
void AudioPlayingObserverBackend::RemoveSubscriptions(uint8_t* active,uint8_t* deferred,std::span<const uint8_t,48> info,std::span<uint8_t,48> empty) {
  RemoveAudioSubscriptionTree(std::span<uint8_t,24>(active,24),std::span<uint8_t,48>(deferred,48),info,empty,empty,vtable_,heap_);
}
void AudioPlayingObserverBackend::ReleaseSubscriptions(uint8_t* deferred) {
  ReleaseAudioSubscriptions(std::span<uint8_t,48>(deferred,48),vtable_,heap_);
}
void AudioPlayingObserverBackend::RemoveEventSubscriptions(uint8_t* active,uint8_t flag,std::span<const uint8_t,48> info) {
  struct Finalizer final : AudioEventSubscriptionEnv {
    const void*& manager;AudioRegistrationDrainEnv& registrations;
    Finalizer(const void*& manager,AudioRegistrationDrainEnv& registrations):manager(manager),registrations(registrations) {}
    void FinishRegistration(uint8_t* reference) override {FinishAudioRegistrations(std::span<uint8_t,0xc4>(reference,0xc4),manager,registrations);}
  } finalizer(manager_,registrations_);
  RemoveAudioEventSubscriptions(std::span<uint8_t,40>(active,40),flag,info,finalizer);
}
void RemoveAudioObserverSubscriptions(std::span<uint8_t,0x60> node,std::span<const uint8_t,48> info,
                                       AudioPlayingObserverEnv& env) {
  std::array<uint8_t,48> empty{};empty[0x18]=empty[0x20]=0xff;
  env.RemoveSubscriptions(node.data()+0x48,node.data()+0x30,info,std::span<uint8_t,48>(empty));
  if(!node[0x4c]&&!Get<uint32_t>(node.data(),0x58))env.ReleaseSubscriptions(node.data()+0x30);
}
void RemoveAudioEventObserver(uint8_t*& registry,uint32_t event,std::span<const uint8_t,48> info,
                               AudioPlayingObserverEnv& env) {
  auto* node=RetainAudioRegistryContext(registry,event,0x268,env);
  if(!node)return;
  //4e04d10: active=node+58, byte flag0, info forwarded unchanged.
  env.RemoveEventSubscriptions(node+0x58,0,info);
  const auto prior=std::atomic_ref<uint32_t>(*reinterpret_cast<uint32_t*>(node+0x14)).fetch_sub(1,std::memory_order_seq_cst);
  if(prior==1)env.DestroyObserverContext(node);
}
void RemoveAudioPlayingObserver(std::span<uint8_t> manager,uint64_t observer,std::span<const uint8_t,48> info,
                                 uint8_t*& registry,AudioPlayingObserverEnv& env) {
  const uint8_t type=uint8_t(observer>>32);
  if(type==4) {RemoveAudioEventObserver(registry,uint32_t(observer),info,env);return;}
  if(manager.size()<0x4a)throw std::invalid_argument("native audio observer manager guard is unbound");
  const uint16_t guard=Get<uint16_t>(manager.data(),0x48);
  if(std::bit_cast<int16_t>(guard)>0)return;
  const size_t at=size_t(type)*24;
  if(at+12>manager.size())throw std::invalid_argument("native audio observer type table is unbound");
  Put(manager,0x48,uint16_t(guard+1));
  const uint32_t buckets=Get<uint32_t>(manager.data(),at+8);
  if(buckets) {
    auto* node=Get<uint8_t**>(manager.data(),at)[uint32_t(observer)%buckets];
    while(node&&Get<uint32_t>(node,0xc)!=uint32_t(observer))node=Get<uint8_t*>(node,0);
    if(node)RemoveAudioObserverSubscriptions(std::span<uint8_t,0x60>(node,0x60),info,env);
  }
  Put(manager,0x48,uint16_t(Get<uint16_t>(manager.data(),0x48)-1));
}
}  // namespace msm2::wwise
