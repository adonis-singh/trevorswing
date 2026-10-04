//Complete original command writers/size getters; only actual queue reservation is controlled.
#include "msm2/wwise_command.h"
#include "msm2/sound_source.h"
#include "msm2/sound_event.h"
#include "msm2/webmesh_tube.h"
#include "msm2/source_pool.h"
#include <string>
#include "oracle.h"
#include "tse/simd.h"
#include <array>
#include <atomic>
#include <cfenv>
#include <bit>
#include <cstdio>
#include <cstring>
#include <random>
#include <thread>
#include <type_traits>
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
  uint8_t* reserved=nullptr;
  std::vector<Call> calls;
  std::span<uint8_t> Reserve(const void* queue,uint32_t kind,uint16_t bytes) override {
    calls.push_back({queue,kind,bytes});
    const uint32_t owner=queue==queues[0].data()?0:queue==queues[1].data()?1:2;
    if(owner==2)std::abort();
    auto* initial=reinterpret_cast<int32_t*>(queues[owner].data()+0xb4);
    std::atomic_ref<int32_t>(*initial).fetch_add(1,std::memory_order_seq_cst);
    if(replace) {
      state->queue=queues[1].data();state->pendingWrites=reinterpret_cast<int32_t*>(queues[1].data()+0xb4);
      if(native)oracle->exe.ref<const void*>(0xc2e9cf8)=queues[1].data();
    }
    //Actual reservation header supplied by this controlled service; writer must preserve it.
    auto out=alias?std::span(queues[owner]).subspan(0xa0,bytes):std::span(record).subspan(8,bytes);
    reserved=out.data();
    const uint32_t header=0x3a5f0000|kind;
    std::memcpy(out.data(),&header,4);
    return out;
  }
} env;
MSABI void* Reserve(const void* queue,uint32_t kind,uint16_t bytes) {
  return env.Reserve(queue,kind,bytes).data();
}
template<class T> T Load(const void* p,size_t at) {
  T value;std::memcpy(&value,static_cast<const uint8_t*>(p)+at,sizeof value);return value;
}
template<class T> void Store(void* p,size_t at,const T& value) {
  static_assert(!std::is_array_v<T>,"pass the pointer explicitly instead of copying a raw array");
  std::memcpy(static_cast<uint8_t*>(p)+at,&value,sizeof value);
}
//Complete callback/delay queue primitives; original parent and actual WineCRT memcpy remain intact.
struct alignas(16) MessageHeap {
  std::array<uint8_t,16> head;
  SourceMessageQueue queue;
  std::array<uint8_t,16> padding;
  std::array<uint8_t,1024> buffer;
  std::array<std::array<uint8_t,64>,4> input;
  std::array<const void*,4> pointers;
  std::array<uint64_t,4> sizes;
  std::array<uint8_t,16> tail;
} messageHeap;
std::array<uint8_t,12> sourcePeekCode,sourceConsumeCode,messageCopyCode;
size_t SourceMessages(ts::Oracle& o,size_t& totalChecks) {
  const auto construct=o.fn<MSABI void (*)(void*)>(0x3097700);
  const auto initialize=o.fn<MSABI bool (*)(void*,uint8_t*,uint64_t)>(0x30978c0);
  const auto peek=o.fn<MSABI uint8_t* (*)(void*,uint64_t)>(0x3097930);
  const auto consume=o.fn<MSABI bool (*)(void*,uint64_t)>(0x3097b80);
  const auto reset=o.fn<MSABI void (*)(void*)>(0x3097bd0);
  const auto copy=o.fn<MSABI bool (*)(void*,const void* const*,const uint64_t*,int32_t)>(0x3097bf0);
  std::memcpy(sourcePeekCode.data(),o.exe.at(0x3097930),sourcePeekCode.size());
  std::memcpy(sourceConsumeCode.data(),o.exe.at(0x3097b80),sourceConsumeCode.size());
  std::memcpy(messageCopyCode.data(),o.exe.at(0x3097bf0),messageCopyCode.size());
  std::mt19937 rng(0x3097bf0);size_t checks=0,bad=0,copies=0,failed=0,wrapped=0,aliases=0,overlaps=0,nonpositive=0;
  const auto check=[&](bool good,unsigned n,const char* label) {
    ++checks;if(!good&&bad++<12)std::printf("source-message case%u %s differs\n",n,label);
  };
  const auto randomize=[&] {for(auto& b:std::span(reinterpret_cast<uint8_t*>(&messageHeap),sizeof messageHeap))b=uint8_t(rng());};
  const auto snapshot=[&] {std::array<uint8_t,sizeof messageHeap> bytes;std::memcpy(bytes.data(),&messageHeap,bytes.size());return bytes;};
  const auto restore=[&](const auto& bytes) {std::memcpy(&messageHeap,bytes.data(),bytes.size());};
  const auto same=[&](const auto& bytes) {return std::memcmp(&messageHeap,bytes.data(),bytes.size())==0;};
  const auto statusName=o.fn<MSABI const char* (*)(uint8_t)>(0x2d53ef0);
  for(unsigned status=0;status<256;++status)check(std::strcmp(statusName(uint8_t(status)),msm2::audio::WwiseBankStatusName(uint8_t(status)))==0,
                                              status,"native bank status complete enum/fallback");
  constexpr uint64_t capacities[]={0,4,40,64,128,512,1024};
  for(unsigned n=0;n<10000;++n) {
    randomize();const auto before=snapshot();construct(&messageHeap.queue);const auto after=snapshot();
    restore(before);ConstructSourceMessageQueue(messageHeap.queue);check(same(after),n,"constructor defined writes/whole guards");
    auto* storage=n%7?messageHeap.buffer.data():n%2?reinterpret_cast<uint8_t*>(&messageHeap.queue)+8:nullptr;
    const uint64_t size=n%3?capacities[rng()%std::size(capacities)]:uint64_t(rng())<<32|rng();
    const auto beforeInit=snapshot();const bool expected=initialize(&messageHeap.queue,storage,size);const auto afterInit=snapshot();
    restore(beforeInit);check(InitializeSourceMessageQueue(messageHeap.queue,storage,size)==expected,n,"initialize status/raw64 capacity");
    check(same(afterInit),n,"initialize order/storage alias/defined fields");
    const auto beforeReset=snapshot();reset(&messageHeap.queue);const auto afterReset=snapshot();
    restore(beforeReset);ResetSourceMessageQueue(messageHeap.queue);check(same(afterReset),n,"reset whole fields/packed producer");
  }
  size_t nulls=0,zero=0,huge=0;
  for(unsigned n=0;n<100000;++n) {
    randomize();auto& queue=messageHeap.queue;
    queue.storage=n%7?messageHeap.buffer.data():nullptr;queue.read=uint32_t(rng());queue.write=uint64_t(rng())<<32|rng();
    const uint64_t bytes=n%4?uint64_t(rng())<<32|rng():n%3?0:uint64_t(uint32_t(queue.write)-queue.read);
    nulls+=!queue.storage;zero+=bytes==0;huge+=bytes>UINT32_MAX;
    const auto before=snapshot();const auto expected=peek(&queue,bytes);const auto after=snapshot();
    restore(before);check(PeekSourceMessage(queue,bytes)==expected,n,"peek raw packed underflow/null/zero/64-bit gate");
    check(same(after),n,"peek entire borrowed queue unchanged");
    const bool consumed=consume(&queue,bytes);const auto afterConsume=snapshot();restore(before);
    check(ConsumeSourceMessage(queue,bytes)==consumed,n,"consume status/raw gate");
    check(same(afterConsume),n,"consume only read offset/native normalization");
  }
  constexpr unsigned lifetimes=10000,steps=24;
  for(unsigned n=0;n<lifetimes;++n) {
    randomize();auto& queue=messageHeap.queue;
    const uint32_t capacity=uint32_t(capacities[rng()%std::size(capacities)]);
    InitializeSourceMessageQueue(queue,messageHeap.buffer.data(),capacity);
    for(unsigned step=0;step<steps;++step) {
      const unsigned serial=n*steps+step,op=rng()%7;
      if(op<4) {
        const int32_t count=int32_t(rng()%7)-2;nonpositive+=count<=0;
        for(size_t i=0;i<4;++i) {
          messageHeap.sizes[i]=step%3?uint64_t(rng()%65):i%2?4:40;
          messageHeap.pointers[i]=(n+step+i)%3?messageHeap.input[i].data():messageHeap.buffer.data()+rng()%(messageHeap.buffer.size()-64);
          aliases+=messageHeap.pointers[i]>=static_cast<const void*>(messageHeap.buffer.data())&&
                   messageHeap.pointers[i]<static_cast<const void*>(messageHeap.buffer.data()+messageHeap.buffer.size());
        }
        const auto* pointers=count<=0&&step%2?nullptr:messageHeap.pointers.data();
        const auto* sizes=count<=0&&step%2?nullptr:messageHeap.sizes.data();
        const uint32_t prior=uint32_t(queue.write);const auto before=snapshot();
        const bool expected=copy(&queue,pointers,sizes,count);const auto after=snapshot();
        copies+=expected;failed+=!expected;wrapped+=expected&&uint32_t(queue.write)<prior;
        if(expected) {
          uint32_t position=prior;
          for(int32_t i=0;i<count;++i) {
            const uint64_t length=messageHeap.sizes[i];
            if(uint64_t(position)+length>capacity)position=0;
            const uintptr_t destination=reinterpret_cast<uintptr_t>(messageHeap.buffer.data())+position;
            const uintptr_t source=reinterpret_cast<uintptr_t>(messageHeap.pointers[i]);
            overlaps+=length&&source<destination+length&&destination<source+length;
            position+=uint32_t(length);
          }
        }
        restore(before);check(CopySourceMessages(queue,pointers,sizes,count)==expected,serial,"scatter-copy retained status/full/negative/zero");
        check(same(after),serial,"scatter-copy whole heap/overlaps/multi-chunk/native publication");
      } else if(op==4) {
        const uint64_t size=step%3?uint64_t(rng()%65):0;const auto before=snapshot();
        const auto expected=peek(&queue,size);const auto after=snapshot();restore(before);
        check(PeekSourceMessage(queue,size)==expected,serial,"retained peek contiguous end/wrap");
        check(same(after),serial,"retained peek guards");
      } else if(op==5) {
        const uint64_t size=step%3?uint64_t(rng()%65):0;const auto before=snapshot();
        const bool expected=consume(&queue,size);const auto after=snapshot();restore(before);
        check(ConsumeSourceMessage(queue,size)==expected,serial,"retained consume contiguous end/wrap");
        check(same(after),serial,"retained consume whole indices/storage guards");
      } else {
        const auto before=snapshot();reset(&queue);const auto after=snapshot();restore(before);
        ResetSourceMessageQueue(queue);check(same(after),serial,"retained reset current configured capacity");
      }
    }
  }
  for(unsigned n=0;n<50000;++n) {
    randomize();auto& queue=messageHeap.queue;queue.storage=reinterpret_cast<uint8_t*>(&queue)+8;
    queue.capacity=64;queue.read=rng()%65;queue.write=uint64_t(rng()%65)<<32|rng()%65;
    const int32_t count=1+int32_t(rng()%2);
    for(size_t i=0;i<4;++i) {messageHeap.sizes[i]=rng()%33;messageHeap.pointers[i]=messageHeap.input[i].data();}
    const auto before=snapshot();const bool expected=copy(&queue,messageHeap.pointers.data(),messageHeap.sizes.data(),count);
    const auto after=snapshot();restore(before);
    check(CopySourceMessages(queue,messageHeap.pointers.data(),messageHeap.sizes.data(),count)==expected,n,"storage aliases queue header/status");
    check(same(after),n,"storage aliases header/input/guards, captured native metadata");
  }
  check(copies>50000&&failed>10000&&wrapped>100&&aliases>10000&&overlaps>100&&nonpositive>10000&&nulls>10000&&zero>10000&&huge>10000,
        0,"native source message queue branch/retained lifetime coverage");
  std::printf("source-messages:10000 init/100000 raw gates/10000 retained24-step lifetimes/%zu copies/%zu failures/%zu wraps/%zu buffer sources/%zu actual overlaps/%zu nonpositive/50000 headeraliases/%zu added checks/%zu mismatches\n",
              copies,failed,wrapped,aliases,overlaps,nonpositive,checks,bad);
  totalChecks+=checks;return bad;
}

struct RingState {
  uint8_t* read;uint8_t* write;uint8_t* begin;uint8_t* end;int32_t pendingWrites;uint32_t capacity;
  AudioCommandRing View() {return {read,write,begin,end,pendingWrites,capacity};}
};
struct RingCall {
  uint32_t kind;RingState ring;uint64_t bytesHash;
  bool operator==(const RingCall& b) const {
    return kind==b.kind&&ring.read==b.ring.read&&ring.write==b.ring.write&&ring.begin==b.ring.begin&&
           ring.end==b.ring.end&&ring.pendingWrites==b.ring.pendingWrites&&ring.capacity==b.ring.capacity&&bytesHash==b.bytesHash;
  }
};
struct RingEnv : AudioCommandReserveEnv {
  AudioCommandRing* ring=nullptr;
  uint8_t* nativeQueue=nullptr;
  const void* critical=nullptr;
  std::span<uint8_t> bytes;
  bool native=false,allowEnter=false,shrinkAfterLeave=false;
  unsigned releaseAfter=1,consumes=0;
  std::vector<RingCall> calls;
  RingState Read() const {
    if(!native)return {ring->read,ring->write,ring->begin,ring->end,ring->pendingWrites,ring->capacity};
    return {Load<uint8_t*>(nativeQueue,0x10),Load<uint8_t*>(nativeQueue,0x18),Load<uint8_t*>(nativeQueue,0x20),
            Load<uint8_t*>(nativeQueue,0x28),Load<int32_t>(nativeQueue,0xb4),Load<uint32_t>(nativeQueue,0x30)};
  }
  void Write(const RingState& value) {
    if(!native) {
      ring->read=value.read;ring->write=value.write;ring->begin=value.begin;ring->end=value.end;
      ring->pendingWrites=value.pendingWrites;ring->capacity=value.capacity;return;
    }
    Store(nativeQueue,0x10,value.read);Store(nativeQueue,0x18,value.write);
    Store(nativeQueue,0x20,value.begin);Store(nativeQueue,0x28,value.end);
    Store(nativeQueue,0xb4,value.pendingWrites);Store(nativeQueue,0x30,value.capacity);
  }
  void Record(uint32_t kind) {
    uint64_t hash=0xcbf29ce484222325;
    for(auto b:bytes)hash=(hash^b)*0x100000001b3;
    calls.push_back({kind,Read(),hash});
  }
  void EnterCriticalSection() override {
    Record(0);
    if(allowEnter) {auto value=Read();value.read=value.begin+512;Write(value);}
  }
  void LeaveCriticalSection() override {
    Record(1);
    if(shrinkAfterLeave) {auto value=Read();value.capacity=0;Write(value);}
  }
  void WaitForWriters(int32_t& pending) override {
    if(&pending!=(native?reinterpret_cast<int32_t*>(nativeQueue+0xb4):&ring->pendingWrites))std::abort();
    Record(2);auto value=Read();value.pendingWrites=0;Write(value);
  }
  void Consume(AudioCommandRing&,uint8_t halfBuffer,uint8_t& rendered) override {
    if(halfBuffer!=1)std::abort();
    Record(3);
    if(++consumes>=releaseAfter) {auto value=Read();value.read=value.write;Write(value);}
    rendered=uint8_t(consumes);
  }
} ringEnv;
MSABI void Enter(const void* critical) {
  if(critical!=ringEnv.critical)std::abort();ringEnv.EnterCriticalSection();
}
MSABI void Leave(const void* critical) {
  if(critical!=ringEnv.critical)std::abort();ringEnv.LeaveCriticalSection();
}
MSABI void Wait(int32_t* pending) {ringEnv.WaitForWriters(*pending);}
MSABI uint8_t Consume(void* queue,uint8_t halfBuffer,uint8_t* rendered) {
  if(queue!=ringEnv.nativeQueue)std::abort();
  ringEnv.Consume(*ringEnv.ring,halfBuffer,*rendered);return 0;
}
struct WaitCall {
  uint32_t kind;int32_t pending;int64_t before,counter;uint32_t frequency,arg;
  bool operator==(const WaitCall&) const = default;
};
struct WaitEnv : AudioCommandWaitEnv {
  int32_t* pending=nullptr;
  float* frequency=nullptr;
  std::array<int64_t,5> counters{};
  std::vector<WaitCall> calls;
  uint32_t changedFrequency=0,writeMask=0;
  unsigned counterCalls=0,sleepCalls=0,releaseCounter=4,releaseSleep=1;
  bool native=false,changeFrequency=false,startWriters=false;
  void Counter(int64_t& out) override {
    const unsigned index=counterCalls++;
    if(index>=counters.size())std::abort();
    if(native&&index)SpinPause(); //The original PAUSE precedes each counter read after the first.
    calls.push_back({0,*pending,out,counters[index],std::bit_cast<uint32_t>(*frequency),(writeMask>>index)&1});
    if((writeMask>>index)&1)out=counters[index];
    if(index==0&&changeFrequency)*frequency=std::bit_cast<float>(changedFrequency);
    if(index==0&&startWriters)std::atomic_ref<int32_t>(*pending).store(5,std::memory_order_seq_cst);
    if(index==releaseCounter)std::atomic_ref<int32_t>(*pending).store(0,std::memory_order_seq_cst);
  }
  void SpinPause() override {calls.push_back({1,*pending,0,0,std::bit_cast<uint32_t>(*frequency),0});}
  void Sleep(uint32_t milliseconds) override {
    calls.push_back({2,*pending,0,0,std::bit_cast<uint32_t>(*frequency),milliseconds});
    if(++sleepCalls>=releaseSleep)std::atomic_ref<int32_t>(*pending).store(0,std::memory_order_seq_cst);
  }
} waitEnv;
MSABI uint32_t Counter(int64_t* out) {waitEnv.Counter(*out);return 1;}
MSABI void Sleep(uint32_t milliseconds) {waitEnv.Sleep(milliseconds);}
uint64_t Hash(std::span<const uint8_t> bytes) {
  uint64_t hash=0xcbf29ce484222325;for(auto b:bytes)hash=(hash^b)*0x100000001b3;return hash;
}
struct QueueEnv : AudioCommandQueueEnv {
  alignas(16) std::array<std::array<uint8_t,1024>,3> memory;
  AudioCommandQueue* queue=nullptr;
  std::vector<std::array<uint64_t,6>> calls;
  unsigned allocation=0,failAt=0;
  bool writeClock=false;
  int64_t clock=0;
  uint32_t changedPending=0;
  uint8_t* Allocate(uint32_t pool,uint32_t bytes) override {
    if(allocation>=memory.size())std::abort();
    auto* result=++allocation==failAt?nullptr:memory[allocation-1].data()+16;
    calls.push_back({0,pool,bytes,reinterpret_cast<uintptr_t>(result),Hash({reinterpret_cast<uint8_t*>(queue),sizeof *queue}),
                     Hash(memory[allocation-1])});
    queue->pendingWrites=std::bit_cast<int32_t>(changedPending+allocation);
    return result;
  }
  void Counter(int64_t& out) override {
    if(&out!=&queue->countera0)std::abort();
    calls.push_back({1,uint64_t(out),uint64_t(clock),writeClock,Hash({reinterpret_cast<uint8_t*>(queue),sizeof *queue}),0});
    if(writeClock)out=clock;
  }
} queueEnv;
MSABI uint8_t* Allocate(uint32_t pool,uint32_t bytes) {return queueEnv.Allocate(pool,bytes);}
MSABI uint32_t QueueCounter(int64_t* out) {queueEnv.Counter(*out);return queueEnv.writeClock;}
struct ReleaseEnv : AudioCommandQueueReleaseEnv {
  alignas(16) std::array<std::array<uint8_t,96>,16> actions,contexts;
  alignas(16) std::array<AudioCommandPending,4> outside;
  alignas(16) std::array<uint8_t,128> history;
  const void* manager=nullptr;
  AudioCommandQueue* queue=nullptr;
  std::vector<std::array<uint64_t,5>> calls;
  uint64_t mutations=0;
  void Record(uint64_t kind,const void* object,uint64_t argument=0) {
    calls.push_back({kind,reinterpret_cast<uintptr_t>(object),argument,
                     Hash({reinterpret_cast<uint8_t*>(queue),sizeof *queue}),
                     Hash({reinterpret_cast<uint8_t*>(actions.data()),sizeof actions})^
                     Hash({reinterpret_cast<uint8_t*>(contexts.data()),sizeof contexts})});
  }
  void DrainPending(AudioCommandQueue& actual) override {
    if(&actual!=queue)std::abort();Record(0,queue);
    queue->reserved00[3]^=uint8_t(mutations);queue->valueb0^=uint32_t(mutations);
  }
  void PrepareActionContext(uint8_t* context) override {Record(1,context);context[0x3e]^=0x67;}
  void ResetActionContext(uint8_t* context,uint32_t& state) override {
    Record(2,context,state);state=uint32_t(mutations);context[0x3d]^=0x81;
  }
  void CancelPlaying(uint32_t playing) override {Record(3,manager,playing);queue->reserved00[4]+=uint8_t(playing);}
  void DestroyActionContext(uint8_t* context) override {Record(4,context);context[0x3c]^=0x31;}
  void DestroyPendingAction(uint8_t* action,uint32_t flags) override {Record(5,action,flags);action[0x3c]^=0x97;}
  void Free(uint32_t pool,void* object) override {
    Record(6,object,pool);
    if(object==queue->begin)queue->capacity^=uint32_t(mutations);
    if(object==queue->history) {queue->historyCount+=uint32_t(mutations);queue->historyCapacity^=uint32_t(mutations);}
  }
} releaseEnv;
MSABI void Drain(AudioCommandQueue* queue) {releaseEnv.DrainPending(*queue);}
MSABI void Prepare(uint8_t* context) {releaseEnv.PrepareActionContext(context);}
MSABI void Reset(uint8_t* context,uint32_t* state) {releaseEnv.ResetActionContext(context,*state);}
MSABI void Cancel(const void* manager,uint32_t playing) {
  if(manager!=releaseEnv.manager)std::abort();releaseEnv.CancelPlaying(playing);
}
MSABI void DestroyContext(uint8_t* context) {releaseEnv.DestroyActionContext(context);}
MSABI void DestroyAction(uint8_t* action,uint32_t flags) {releaseEnv.DestroyPendingAction(action,flags);}
MSABI void Free(uint32_t pool,void* object) {releaseEnv.Free(pool,object);}
struct DrainEnv : AudioCommandDrainEnv {
  alignas(16) std::array<std::array<uint8_t,160>,8> contexts;
  alignas(16) std::array<std::array<uint8_t,96>,8> payloads;
  alignas(16) std::array<AudioCommandHistory,8> history;
  AudioCommandQueue* queue=nullptr;
  const void* manager=nullptr;
  uint64_t mutations=0,callback=0;
  std::vector<std::array<uint64_t,7>> calls;
  void Record(uint64_t kind,const void* object,uint64_t argument=0,const void* other=nullptr) {
    calls.push_back({kind,reinterpret_cast<uintptr_t>(object),argument,reinterpret_cast<uintptr_t>(other),
                     Hash({reinterpret_cast<uint8_t*>(queue),sizeof *queue}),Hash(queueEnv.memory[0]),
                     Hash({reinterpret_cast<uint8_t*>(contexts.data()),sizeof contexts})});
  }
  void CancelPlaying(uint32_t playing) override {Record(0,manager,playing);queue->reserved00[5]+=uint8_t(playing);}
  void DestroyActionContext(uint8_t* context) override {Record(1,context);context[0x3c]^=0x5b;}
  void Free(uint32_t pool,void* object) override {Record(2,object,pool);}
  void ReleaseCookie(uint8_t* cookie) override {Record(3,cookie);cookie[8]^=0x79;}
  void HistoryCallback(uint64_t actual,uint8_t* payload,uint32_t bytes,uint8_t* state) override {
    if(actual!=callback)std::abort();
    Record(4,payload,bytes,state);std::memcpy(state,&mutations,8);
    if(mutations&1)queue->historyCount=0;
  }
} drainEnv;
MSABI void DrainCancel(const void* manager,uint32_t playing) {
  if(manager!=drainEnv.manager)std::abort();drainEnv.CancelPlaying(playing);
}
MSABI void DrainDestroy(uint8_t* context) {drainEnv.DestroyActionContext(context);}
MSABI void DrainFree(uint32_t pool,void* object) {drainEnv.Free(pool,object);}
MSABI void Cookie(uint8_t* cookie) {drainEnv.ReleaseCookie(cookie);}
MSABI void HistoryCallback(uint8_t* payload,uint32_t bytes,uint8_t* state) {
  drainEnv.HistoryCallback(drainEnv.callback,payload,bytes,state);
}
struct SourceRtpcCall {
  msm2::audio::SourceRtpcDiagnosticKind kind;
  uint32_t source,id,curve;
  uint64_t value,time,sourceName,curveName;
  std::string name,context,sourceText;
  bool reset;
  bool operator==(const SourceRtpcCall&) const = default;
};
struct SourceRtpcEnv : msm2::audio::SourceRtpcDiagnosticEnv {
  std::vector<SourceRtpcCall> calls;
  uint32_t handle=0,id=0,curve=0;
  float value=0,time=0;
  uint8_t* flags=nullptr;int32_t* logLevel=nullptr;
  AudioCommandState* commands=nullptr;
  bool native=false;
  uint32_t mutation=0;
  void Diagnostic(const msm2::audio::SourceRtpcDiagnostic& d) override {
    //Native fallback is a PE literal; real source-owned name pointers must still agree.
    const bool fallback=d.reset&&d.kind==msm2::audio::SourceRtpcDiagnosticKind::InvalidId&&
      d.sourceName&&std::strcmp(d.sourceName,"<INVALID SOURCE>")==0;
    calls.push_back({d.kind,d.source,d.id,d.curve,std::bit_cast<uint64_t>(double(d.value)),std::bit_cast<uint64_t>(double(d.time)),
      fallback?0:uint64_t(d.sourceName),uint64_t(d.curveName),d.name?d.name:"<null>",d.context?d.context:"<null>",
      d.sourceName?d.sourceName:"<null>",d.reset});
    if(mutation&1)*flags^=0x20;
    if(mutation&2)*logLevel^=3;
    if(mutation&4) {
      commands->ready^=1;
      if(native)env.oracle->exe.ref<uint8_t>(0xc2e9c5c)=commands->ready;
    }
  }
} sourceRtpcEnv;
MSABI void SourceRtpcWarning(const char*,uint32_t line,const char*,const char* context,uint64_t a,uint64_t b,uint64_t c) {
  using namespace msm2::audio;
  SourceRtpcDiagnostic d{SourceRtpcDiagnosticKind::MissingName,sourceRtpcEnv.handle,sourceRtpcEnv.id,
    sourceRtpcEnv.value,sourceRtpcEnv.time,sourceRtpcEnv.curve,nullptr,context};
  if(line==0x52c) {d.id=uint32_t(a);d.value=float(std::bit_cast<double>(b));d.time=float(std::bit_cast<double>(c));}
  else if(line==0x54d) {d.kind=SourceRtpcDiagnosticKind::InvalidSource;d.name=reinterpret_cast<const char*>(a);d.source=uint32_t(b);}
  else if(line==0x553) {d.kind=SourceRtpcDiagnosticKind::InvalidId;d.name=reinterpret_cast<const char*>(a);d.id=uint32_t(b);}
  else std::abort();
  sourceRtpcEnv.Diagnostic(d);
}
MSABI void SourceRtpcSetLog(const char*,const char* context,const char* name,double value,double time,const char* source,const char* curve) {
  using namespace msm2::audio;
  SourceRtpcDiagnostic d{SourceRtpcDiagnosticKind::Set,sourceRtpcEnv.handle,sourceRtpcEnv.id,float(value),float(time),sourceRtpcEnv.curve,name,context,source,curve};
  sourceRtpcEnv.Diagnostic(d);
}
MSABI void SourceRtpcResetWarning(const char*,uint32_t line,const char*,const char* context,uint64_t a,uint64_t b,uint64_t c) {
  using namespace msm2::audio;
  SourceRtpcDiagnostic d{SourceRtpcDiagnosticKind::MissingName,sourceRtpcEnv.handle,sourceRtpcEnv.id,
    0,sourceRtpcEnv.time,sourceRtpcEnv.curve,nullptr,context,nullptr,nullptr,true};
  if(line==0x591) {d.id=uint32_t(a);d.time=float(std::bit_cast<double>(b));}
  else if(line==0x5a6) {d.kind=SourceRtpcDiagnosticKind::InvalidSource;d.name=reinterpret_cast<const char*>(a);d.source=uint32_t(b);}
  else if(line==0x5aa) {d.kind=SourceRtpcDiagnosticKind::InvalidId;d.name=reinterpret_cast<const char*>(a);d.sourceName=reinterpret_cast<const char*>(b);d.id=uint32_t(c);}
  else std::abort();
  sourceRtpcEnv.Diagnostic(d);
}
MSABI void SourceRtpcResetLog(const char*,const char* context,const char* name,double time,const char* source) {
  using namespace msm2::audio;
  sourceRtpcEnv.Diagnostic({SourceRtpcDiagnosticKind::Reset,sourceRtpcEnv.handle,sourceRtpcEnv.id,0,float(time),
    sourceRtpcEnv.curve,name,context,source,nullptr,true});
}
struct SourceTriggerCall {
  msm2::audio::SourceTriggerDiagnosticKind kind;
  uint32_t source,id;
  uint64_t sourceName;
  std::string name,context;
  bool operator==(const SourceTriggerCall&) const = default;
};
struct SourceTriggerEnv : msm2::audio::SourceTriggerDiagnosticEnv {
  std::vector<SourceTriggerCall> calls;
  uint32_t source=0,id=0,mutation=0;
  uint8_t* flags=nullptr;uint8_t* metadata=nullptr;
  AudioCommandState* commands=nullptr;
  bool native=false;
  void Diagnostic(const msm2::audio::SourceTriggerDiagnostic& d) override {
    calls.push_back({d.kind,d.source,d.id,uint64_t(d.sourceName),d.name?d.name:"<null>",d.context?d.context:"<null>"});
    if(mutation&1)*flags^=0x20;
    if(mutation&2) {
      commands->ready^=1;
      if(native)env.oracle->exe.ref<uint8_t>(0xc2e9c5c)=commands->ready;
    }
    if(mutation&4)metadata[0x43]^=3;
  }
} sourceTriggerEnv;
MSABI void SourceTriggerWarning(const char*,uint32_t line,const char*,const char* context,uint64_t a,uint64_t b) {
  using namespace msm2::audio;
  SourceTriggerDiagnostic d{SourceTriggerDiagnosticKind::MissingName,sourceTriggerEnv.source,sourceTriggerEnv.id,nullptr,context};
  if(line==0x4ae)d.id=uint32_t(a);
  else if(line==0x4b7) {d.kind=SourceTriggerDiagnosticKind::InitBankUnavailable;d.name=reinterpret_cast<const char*>(a);}
  else if(line==0x4c4) {d.kind=SourceTriggerDiagnosticKind::InvalidSource;d.name=reinterpret_cast<const char*>(a);d.source=uint32_t(b);}
  else if(line==0x4c8) {d.kind=SourceTriggerDiagnosticKind::InvalidId;d.name=reinterpret_cast<const char*>(a);d.id=uint32_t(b);}
  else std::abort();
  sourceTriggerEnv.Diagnostic(d);
}
MSABI void SourceTriggerLog(const char*,const char* context,const char* name,const char* sourceName) {
  sourceTriggerEnv.Diagnostic({msm2::audio::SourceTriggerDiagnosticKind::Post,sourceTriggerEnv.source,sourceTriggerEnv.id,name,context,sourceName});
}
struct SourceGamesyncCall {
  msm2::audio::SourceGamesyncDiagnosticKind kind;bool state;
  uint32_t source,group,value;
  std::string groupName,valueName,context;
  bool operator==(const SourceGamesyncCall&) const = default;
};
struct SourceGamesyncEnv : msm2::audio::SourceGamesyncDiagnosticEnv {
  std::vector<SourceGamesyncCall> calls;
  uint32_t source=0,group=0,value=0,mutation=0;
  bool state=false,native=false;
  uint8_t* flags=nullptr;
  AudioCommandState* commands=nullptr;
  void Diagnostic(const msm2::audio::SourceGamesyncDiagnostic& d) override {
    calls.push_back({d.kind,d.state,d.source,d.group,d.value,d.groupName?d.groupName:"<null>",
      d.valueName?d.valueName:"<null>",d.context?d.context:"<null>"});
    if(mutation&1)*flags^=0x60;
    if(mutation&2) {
      commands->ready^=1;
      if(native)env.oracle->exe.ref<uint8_t>(0xc2e9c5c)=commands->ready;
    }
  }
} sourceGamesyncEnv;
MSABI void SourceGamesyncWarning(const char*,uint32_t line,const char*,const char* context,uint64_t a,uint64_t b,uint64_t c,uint64_t d) {
  using namespace msm2::audio;
  SourceGamesyncDiagnostic detail{SourceGamesyncDiagnosticKind::MissingGroupName,sourceGamesyncEnv.state,sourceGamesyncEnv.source,
    sourceGamesyncEnv.group,sourceGamesyncEnv.value,nullptr,nullptr,context};
  switch(line) {
    case 0x5d0:case 0x4d1:detail.group=uint32_t(a);detail.valueName=reinterpret_cast<const char*>(b);detail.value=uint32_t(c);break;
    case 0x5d1:case 0x4d2:detail.kind=SourceGamesyncDiagnosticKind::MissingValueName;detail.groupName=reinterpret_cast<const char*>(a);detail.value=uint32_t(b);break;
    case 0x5e1:detail.kind=SourceGamesyncDiagnosticKind::InvalidIds;detail.groupName=reinterpret_cast<const char*>(a);detail.valueName=reinterpret_cast<const char*>(b);break;
    case 0x4e6:detail.kind=SourceGamesyncDiagnosticKind::InvalidSource;detail.groupName=reinterpret_cast<const char*>(a);detail.valueName=reinterpret_cast<const char*>(b);detail.source=uint32_t(c);break;
    case 0x4ea:detail.kind=SourceGamesyncDiagnosticKind::InvalidIds;detail.groupName=reinterpret_cast<const char*>(a);detail.valueName=reinterpret_cast<const char*>(b);detail.group=uint32_t(c);detail.value=uint32_t(d);break;
    default:std::abort();
  }
  sourceGamesyncEnv.Diagnostic(detail);
}
MSABI void SourceGamesyncLog(const char*,const char* context,const char* group,const char* value) {
  sourceGamesyncEnv.Diagnostic({msm2::audio::SourceGamesyncDiagnosticKind::SetState,true,0,
    sourceGamesyncEnv.group,sourceGamesyncEnv.value,group,value,context});
}
struct ExternalCookieHeap {
  alignas(16) std::array<std::array<uint8_t,320>,10> memory;
  alignas(16) std::array<std::array<uint8_t,32>,8> sources;
  std::array<std::array<uint16_t,24>,8> names;
  alignas(8) std::array<uint8_t,32> outputs;
} externalHeap;
struct ExternalCookieEnv : ExternalAudioCookieEnv {
  uint8_t** cookie=nullptr;
  uint32_t* flags=nullptr;
  const uint8_t* sources=nullptr;
  uint32_t count=0,failAt=0,allocations=0,mutation=0,status=1;
  size_t badBoundary=0;
  std::vector<std::array<uint64_t,9>> calls;
  void Log(uint32_t kind,const uint8_t* object,uint32_t bytes) {
    calls.push_back({kind,uint64_t(object),bytes,allocations,*flags,uint64_t(*cookie),
                    Hash({reinterpret_cast<const uint8_t*>(&externalHeap),sizeof externalHeap}),mutation,status});
  }
  uint8_t* Allocate(uint32_t bytes) override {
    if(allocations>=externalHeap.memory.size())std::abort();
    auto* result=++allocations==failAt?nullptr:externalHeap.memory[allocations-1].data()+16;
    Log(0,result,bytes);badBoundary+=bytes>288;
    if((mutation&1) && allocations>1 && count) {
      auto* source=const_cast<uint8_t*>(sources)+((allocations-2)%count)*32;
      Store(source,8,externalHeap.names[(allocations+1)%8].data());
    }
    return result;
  }
  void Free(uint8_t* object) override {
    Log(1,object,0);
    if(mutation&2)Store(externalHeap.memory[0].data()+16,4,uint32_t(0));
    if(mutation&4)Store(externalHeap.memory[0].data()+16,0,uint32_t(7));
    if(object) object[0x3f]^=0x91; //retained allocator-owned bytes, no actual deallocation in fixture
  }
  uint32_t InspectMemory(const uint8_t* memory,uint32_t bytes) override {
    Log(2,memory,bytes);badBoundary+=!memory || !bytes;
    if(mutation&8)*flags^=0x39a12077;
    return status;
  }
} externalEnv;
MSABI uint8_t* ExternalAllocate(uint32_t pool,uint32_t bytes) {
  externalEnv.badBoundary+=pool!=0;return externalEnv.Allocate(bytes);
}
MSABI void ExternalFree(uint32_t pool,uint8_t* object) {
  externalEnv.badBoundary+=pool!=0;externalEnv.Free(object);
}
MSABI uint32_t ExternalInspect(const uint8_t* memory,uint32_t bytes,uint8_t* a,uint32_t zero,
                              uint8_t* b,uint8_t* c,uint8_t* d,uint8_t* e,uint64_t f,uint64_t g,uint8_t h) {
  externalEnv.badBoundary+=!a||!b||!c||!d||!e||zero||f||g||h;
  return externalEnv.InspectMemory(memory,bytes);
}
size_t ExternalCookies(ts::Oracle& o,const std::array<uint8_t,16>& originalRelease,size_t& totalChecks) {
  o.exe.patch_jump(0x4cec980,(const void*)&ExternalAllocate);o.exe.patch_jump(0x4cec920,(const void*)&ExternalFree);
  o.exe.patch_jump(0x4daf740,(const void*)&ExternalInspect);
  o.exe.ref<std::array<uint8_t,16>>(0x4d607f0)=originalRelease;
  o.exe.set_import("vcruntime140.dll!memcpy",o.crt<const void*>("memcpy"));
  const auto build=o.fn<MSABI uint32_t (*)(uint32_t,const uint8_t*,uint8_t**,uint32_t*)>(0x4d59710);
  const auto release=o.fn<MSABI void (*)(uint8_t*)>(0x4d607f0);
  std::mt19937 rng(0x4d59710);size_t checks=0,bad=0,built=0,failures=0,inspections=0,frees=0,aliases=0,lastOwners=0;
  const auto check=[&](bool good,unsigned n,const char* label) {
    ++checks;if(!good && bad++<12)std::printf("external case%u %s differs\n",n,label);
  };
  for(unsigned n=0;n<100000;++n) {
    auto* bytes=reinterpret_cast<uint8_t*>(&externalHeap);for(size_t i=0;i<sizeof externalHeap;++i)bytes[i]=uint8_t(rng());
    const uint32_t count=n%9;const bool alias=n%17==0;
    const auto* sources=alias?externalHeap.memory[0].data()+24:externalHeap.sources[0].data();
    for(size_t i=0;i<8;++i) {
      externalHeap.names[i][rng()%23]=0;externalHeap.names[i][23]=0;
      auto* row=const_cast<uint8_t*>(sources)+i*32;
      Store(row,8,n%4==0?nullptr:n%4==1?externalHeap.names[i].data():static_cast<uint16_t*>(nullptr));
      Store(row,16,n%4==2?externalHeap.names[(i+1)%8].data():static_cast<uint16_t*>(nullptr));
      Store(row,24,uint32_t(rng()%3?1+rng()%128:0));
    }
    auto** cookie=reinterpret_cast<uint8_t**>(n%19==0?externalHeap.sources[0].data()+16:externalHeap.outputs.data()+8);
    auto* flags=reinterpret_cast<uint32_t*>(n%13==0?externalHeap.sources[0].data():externalHeap.outputs.data()+20);
    externalEnv.cookie=cookie;externalEnv.flags=flags;externalEnv.sources=sources;externalEnv.count=count;
    externalEnv.failAt=n%5==0?1+rng()%9:0;externalEnv.mutation=rng()%16;externalEnv.status=uint32_t(int32_t(rng()%5)-1);
    externalEnv.allocations=0;externalEnv.calls.clear();externalEnv.badBoundary=0;
    const auto before=externalHeap;
    const uint32_t expected=build(count,sources,cookie,flags);
    const auto after=externalHeap;const auto expectedCalls=externalEnv.calls;const size_t nativeBad=externalEnv.badBoundary;
    externalHeap=before;externalEnv.allocations=0;externalEnv.calls.clear();externalEnv.badBoundary=0;
    const uint32_t actual=BuildExternalAudioCookie(count,{sources,size_t(count)*32},*cookie,*flags,externalEnv);
    if(bad<4 && std::memcmp(&externalHeap,&after,sizeof externalHeap)) {
      const auto* a=reinterpret_cast<const uint8_t*>(&externalHeap),*b=reinterpret_cast<const uint8_t*>(&after);unsigned shown=0;
      for(size_t i=0;i<sizeof externalHeap && shown<6;++i)if(a[i]!=b[i]) { std::printf("  external+%zx native%02x port%02x\n",i,b[i],a[i]);++shown; }
    }
    check(actual==expected,n,"allocation/filename/memory status");
    check(std::memcmp(&externalHeap,&after,sizeof externalHeap)==0,n,"whole cookie/source/name/output/guards");
    check(externalEnv.calls==expectedCalls && nativeBad==0 && externalEnv.badBoundary==0,n,"ordered allocator/memory arguments");
    built+=expected==1;failures+=expected!=1;aliases+=alias;
    for(const auto& call:expectedCalls) {inspections+=call[0]==2;frees+=call[0]==1;}
    //Independent retained release checks live count changes and every non-last-owner no-free edge.
    auto* owned=externalHeap.memory[0].data()+16;const uint32_t references=rng()%5;
    Store(owned,0,references);Store(owned,4,uint32_t(rng()%9));
    for(size_t i=0;i<8;++i)Store(owned,0x10+i*32,n%3?externalHeap.memory[i+1].data()+16:static_cast<uint8_t*>(nullptr));
    externalEnv.calls.clear();externalEnv.badBoundary=0;const auto releaseBefore=externalHeap;
    release(owned);const auto releaseAfter=externalHeap;const auto releaseCalls=externalEnv.calls;const auto releaseBad=externalEnv.badBoundary;
    externalHeap=releaseBefore;externalEnv.calls.clear();externalEnv.badBoundary=0;
    ReleaseExternalAudioCookie(owned,externalEnv);
    check(std::memcmp(&externalHeap,&releaseAfter,sizeof externalHeap)==0,n,"retained references/live count/release guards");
    check(externalEnv.calls==releaseCalls,n,"ordered owned filename/cookie frees");
    check(releaseBad==0 && externalEnv.badBoundary==0,n,"release actual allocator arguments");
    lastOwners+=references==1;for(const auto& call:releaseCalls)frees+=call[0]==1;
  }
  check(built>50000 && failures>10000 && inspections>20000 && frees>30000 && aliases>5000 && lastOwners>10000,0,"external cookie branch coverage");
  std::printf("external-cookies:100000 builds/100000 retained releases/%zu built/%zu failures/%zu memory inspections/%zu frees/%zu input aliases/%zu last owners/%zu added checks/%zu mismatches\n",
              built,failures,inspections,frees,aliases,lastOwners,checks,bad);
  totalChecks+=checks;
  return bad;
}
std::vector<std::array<uint64_t,2>>* sourcePostTrace=nullptr;
std::array<uint8_t,12> playingRegisterOriginal;
std::array<uint8_t,12> playingCancelOriginal;
std::array<uint8_t,12> playingObserverOriginal;
bool playingComposition=false;
bool playingTokenComposition=false;
bool observerComposition=false;
void RemoveCheckedObserver(const void*,uint64_t,std::span<const uint8_t,48>);
uint8_t* ActualPlayingManager();
uint8_t* ActualLifetimeManager();
uint32_t RegisterCheckedPlaying(const void*,std::span<uint8_t,36>,uint64_t,uint64_t,uint32_t,uint32_t);
uint32_t RegisterLifetimePlaying(const void*,std::span<uint8_t,36>,uint64_t,uint64_t,uint32_t,uint32_t);
MSABI void PlayingEnter(const void*);
MSABI void PlayingLeave(const void*);
MSABI void LifetimeEnter(const void*);
MSABI void LifetimeLeave(const void*);
struct EventPostHeap {
  alignas(8) std::array<std::array<uint8_t,0x160>,2> registries;
  alignas(8) std::array<std::array<uint8_t,0x30>,8> nodes;
  std::array<std::array<uint8_t*,8>,2> buckets;
  std::array<uint8_t,20> external;
} eventPostHeap;
struct EventPostEnv : AudioEventPostEnv {
  AudioEventPostContext* context=nullptr;
  uint8_t* node=nullptr;
  bool native=false,retryLock=false;
  uint32_t mutation=0,status=1,enters=0;
  size_t badBoundary=0;
  std::vector<std::array<uint64_t,13>> calls;
  void Log(uint32_t kind,const void* object,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint64_t d=0,uint64_t e=0) {
    if(sourcePostTrace)sourcePostTrace->push_back({1,kind});
    calls.push_back({kind,uint64_t(object),a,b,c,d,e,uint64_t(context->eventRegistry),uint64_t(context->playingManager),
                    context->playingCounter,Hash({reinterpret_cast<const uint8_t*>(&eventPostHeap),sizeof eventPostHeap}),
                    Hash(env.record),Hash({env.queues[0].data(),sizeof env.queues})});
  }
  void EnterRegistry(const void* critical) override {
    badBoundary+=critical!=eventPostHeap.registries[0].data()+0x110;Log(0,critical);
    if(retryLock && !enters++)Store(eventPostHeap.registries[0].data(),0x108,uint32_t(0));
    if(mutation&1)context->eventRegistry=eventPostHeap.registries[1].data();
  }
  void LeaveRegistry(const void* critical) override {
    badBoundary+=critical!=eventPostHeap.registries[0].data()+0x110;Log(1,critical);
    if(mutation&2)Store(eventPostHeap.registries[0].data(),0x108,uint32_t(0));
  }
  void SignalRegistry(const void* event) override {
    badBoundary+=event!=eventPostHeap.registries[0].data()+0x158;Log(2,event);
    if(mutation&1)context->eventRegistry=eventPostHeap.registries[1].data();
  }
  std::span<uint8_t> Reserve(const void* queue,uint32_t kind,uint16_t bytes) override {
    Log(3,queue,kind,bytes);auto result=env.Reserve(queue,kind,bytes);
    badBoundary+=!((kind==1&&bytes==52)||(kind==34&&bytes==40))||!node;
    if(mutation&4)Store(node,0x10,Load<uint32_t>(node,0x10)^0x016173a1u);
    context->playingManager=playingComposition?ActualPlayingManager():eventPostHeap.registries[1].data();
    return result;
  }
  uint32_t RegisterPlaying(const void* manager,std::span<uint8_t,36> data,uint64_t callback,uint64_t user,
                           uint32_t flags,uint32_t event) override {
    if(playingComposition)return RegisterCheckedPlaying(manager,data,callback,user,flags,event);
    const auto* expected=env.reserved+4;
    badBoundary+=manager!=context->playingManager || data.data()!=expected || event!=Load<uint32_t>(node,0x10);
    Log(4,manager,Hash(data.first<12>()),callback,user,flags,event);
    if(mutation&8)Store(data.data(),8,uint32_t(0x16312eab));
    if(mutation&16) {
      context->commands.queue=env.queues[1].data();context->commands.pendingWrites=reinterpret_cast<int32_t*>(env.queues[1].data()+0xb4);
      if(native)ts::Oracle::get().exe.ref<const void*>(0xc2e9cf8)=env.queues[1].data();
    }
    if(mutation&32)Store(node,0x14,uint32_t(1));
    return status;
  }
  void DestroyEventContext(uint8_t* object) override {
    badBoundary+=object!=node;Log(5,object);object[0x28]^=0x59;
  }
} eventPostEnv;
MSABI void EventEnter(const void* critical) {
  if(playingComposition&&critical==ActualPlayingManager()+0x18) {
    if(playingTokenComposition)LifetimeEnter(critical);else PlayingEnter(critical);
  }
  else eventPostEnv.EnterRegistry(critical);
}
MSABI void EventLeave(const void* critical) {
  if(playingComposition&&critical==ActualPlayingManager()+0x18) {
    if(playingTokenComposition)LifetimeLeave(critical);else PlayingLeave(critical);
  }
  else eventPostEnv.LeaveRegistry(critical);
}
MSABI uint32_t EventSignal(const void* event) {eventPostEnv.SignalRegistry(event);return 1;}
MSABI uint8_t* EventReserve(const void* queue,uint32_t kind,uint16_t bytes) {return eventPostEnv.Reserve(queue,kind,bytes).data();}
MSABI uint32_t EventRegister(const void* manager,uint8_t* data,uint64_t callback,uint64_t user,uint32_t flags,uint32_t event) {
  return eventPostEnv.RegisterPlaying(manager,std::span<uint8_t,36>(data,36),callback,user,flags,event);
}
MSABI void EventDestroy(uint8_t* object) {eventPostEnv.DestroyEventContext(object);}
struct PostCookieHeap {
  alignas(16) std::array<std::array<uint8_t,160>,4> memory;
  std::array<std::array<uint8_t,32>,3> sources;
  std::array<std::array<uint16_t,24>,3> names;
} postCookieHeap;
struct PostCookieEnv : ExternalAudioCookieEnv {
  uint32_t allocations=0,failAt=0,status=1,mutation=0;
  size_t badBoundary=0;
  std::vector<std::array<uint64_t,5>> calls;
  void Log(uint32_t kind,const uint8_t* object,uint32_t bytes) {
    if(sourcePostTrace)sourcePostTrace->push_back({2,kind});
    calls.push_back({kind,uint64_t(object),bytes,allocations,Hash({reinterpret_cast<const uint8_t*>(&postCookieHeap),sizeof postCookieHeap})});
  }
  uint8_t* Allocate(uint32_t bytes) override {
    if(allocations>=4)std::abort();auto* result=++allocations==failAt?nullptr:postCookieHeap.memory[allocations-1].data()+16;
    Log(0,result,bytes);badBoundary+=bytes>128;
    if(mutation&1) {
      eventPostEnv.context->commands.ready^=1;
      if(eventPostEnv.native)ts::Oracle::get().exe.ref<uint8_t>(0xc2e9c5c)=eventPostEnv.context->commands.ready;
    }
    return result;
  }
  void Free(uint8_t* object) override {
    Log(1,object,0);object[0x3f]^=0x97;
    if(mutation&2)Store(postCookieHeap.memory[0].data()+16,4,uint32_t(0));
  }
  uint32_t InspectMemory(const uint8_t* memory,uint32_t bytes) override {
    Log(2,memory,bytes);badBoundary+=!memory||!bytes;return status;
  }
} postCookieEnv;
MSABI uint8_t* PostCookieAllocate(uint32_t pool,uint32_t bytes) {
  postCookieEnv.badBoundary+=pool!=0;return postCookieEnv.Allocate(bytes);
}
MSABI void PostCookieFree(uint32_t pool,uint8_t* object) {postCookieEnv.badBoundary+=pool!=0;postCookieEnv.Free(object);}
MSABI uint32_t PostCookieInspect(const uint8_t* memory,uint32_t bytes,uint8_t* a,uint32_t zero,
                                uint8_t* b,uint8_t* c,uint8_t* d,uint8_t* e,uint64_t f,uint64_t g,uint8_t h) {
  postCookieEnv.badBoundary+=!a||!b||!c||!d||!e||zero||f||g||h;return postCookieEnv.InspectMemory(memory,bytes);
}
size_t EventPosts(ts::Oracle& o,size_t& totalChecks) {
  o.exe.set_import("kernel32.dll!EnterCriticalSection",(const void*)&EventEnter);
  o.exe.set_import("kernel32.dll!LeaveCriticalSection",(const void*)&EventLeave);
  o.exe.set_import("kernel32.dll!SetEvent",(const void*)&EventSignal);
  o.exe.patch_jump(0x4d85e40,(const void*)&EventReserve);o.exe.patch_jump(0x4d730f0,(const void*)&EventRegister);
  const auto post=o.fn<MSABI uint32_t (*)(uint32_t,uint64_t,uint32_t,uint64_t,uint64_t,const std::array<uint8_t,20>*,uint32_t)>(0x4d5d700);
  const auto outer=o.fn<MSABI uint32_t (*)(uint32_t,uint64_t,uint32_t,uint64_t,uint64_t,uint32_t,const uint8_t*,uint32_t)>(0x4d5d620);
  const auto action=o.fn<MSABI uint32_t (*)(uint32_t,uint32_t,uint64_t,uint32_t,uint32_t,uint32_t)>(0x4d59e80);
  o.exe.patch_jump(0x4cec980,(const void*)&PostCookieAllocate);o.exe.patch_jump(0x4cec920,(const void*)&PostCookieFree);
  o.exe.patch_jump(0x4daf740,(const void*)&PostCookieInspect);
  std::array<void*,4> vtable{};vtable[3]=reinterpret_cast<void*>(&EventDestroy);
  auto& registry=o.exe.ref<uint8_t*>(0xc2e9cc8);auto& counter=o.exe.ref<uint32_t>(0xc2e9c58);
  auto& manager=o.exe.ref<const void*>(0xc2e9cd8);
  std::mt19937 rng(0x4d5d700),cookieRng(0x4d5d620);size_t checks=0,bad=0,reservations=0,failures=0,destroys=0,locks=0,signals=0,aliases=0,wrapped=0;
  size_t cookieAllocations=0,cookieFrees=0,cookieInspections=0,cookieTransfers=0;
  size_t actionChecks=0,actionWrites=0,actionMissing=0,actionUnready=0,actionLocks=0,actionSignals=0,actionAliases=0;
  const auto check=[&](bool good,unsigned n,const char* label) {
    ++checks;if(!good && bad++<12)std::printf("event-post case%u %s differs\n",n,label);
  };
  for(unsigned n=0;n<300000;++n) {
    auto* bytes=reinterpret_cast<uint8_t*>(&eventPostHeap);for(size_t i=0;i<sizeof eventPostHeap;++i)bytes[i]=uint8_t(rng());
    for(auto& b:env.record)b=uint8_t(rng());for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    const uint32_t buckets=n%11?4:0,event=rng()%12;
    eventPostHeap.buckets[0].fill(nullptr);
    for(size_t i=8;i-->0;) {
      auto* row=eventPostHeap.nodes[i].data();const uint32_t id=uint32_t(i+1);
      Store(row,0,vtable.data());Store(row,8,eventPostHeap.buckets[0][id%4]);Store(row,0x10,id);Store(row,0x14,uint32_t(rng()%5));
      eventPostHeap.buckets[0][id%4]=row;
    }
    Store(eventPostHeap.registries[0].data(),0x148,eventPostHeap.buckets[0].data());Store(eventPostHeap.registries[0].data(),0x150,buckets);
    Store(eventPostHeap.registries[0].data(),0x108,n%3==0?uint32_t(-1):uint32_t(rng()%4));
    Store(eventPostHeap.registries[0].data(),0x138,int32_t(rng()%5)-1);
    Store(eventPostHeap.registries[0].data(),0x140,eventPostHeap.registries[0].data()+0x158);
    AudioCommandState state{uint8_t(n%4?1:0),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    registry=eventPostHeap.registries[0].data();counter=n%17?uint32_t(rng()):UINT32_MAX;manager=eventPostHeap.registries[0].data();
    AudioEventPostContext runtime{registry,counter,manager,state};
    env.state=&state;env.alias=n%13==0;env.replace=n%7==0;
    eventPostEnv.context=&runtime;eventPostEnv.node=buckets && event>0 && event<=8?eventPostHeap.nodes[event-1].data():nullptr;
    eventPostEnv.mutation=rng()%64;eventPostEnv.status=uint32_t(int32_t(rng()%5)-1);eventPostEnv.retryLock=n%7==0;
    const auto* external=n%3?reinterpret_cast<const std::array<uint8_t,20>*>(n%5?eventPostHeap.external.data():(env.alias?env.queues[0].data()+0xb0:env.record.data()+24)):nullptr;
    const uint64_t key=uint64_t(rng())<<32|rng(),callback=uint64_t(rng())<<32|rng(),user=uint64_t(rng())<<32|rng();
    const uint32_t flags=rng(),scope=rng();
    const bool useOuter=n>=200000;uint32_t sourceCount=0;
    if(useOuter) {
      auto* data=reinterpret_cast<uint8_t*>(&postCookieHeap);for(size_t i=0;i<sizeof postCookieHeap;++i)data[i]=uint8_t(cookieRng());
      sourceCount=n%4;
      for(size_t i=0;i<3;++i) {
        postCookieHeap.names[i][cookieRng()%23]=0;postCookieHeap.names[i][23]=0;
        Store(postCookieHeap.sources[i].data(),8,n%3==0?postCookieHeap.names[i].data():static_cast<uint16_t*>(nullptr));
        Store(postCookieHeap.sources[i].data(),16,n%3==1?postCookieHeap.names[(i+1)%3].data():static_cast<uint16_t*>(nullptr));
        Store(postCookieHeap.sources[i].data(),24,uint32_t(cookieRng()%3?1+cookieRng()%96:0));
      }
      postCookieEnv.failAt=n%7==0?1+cookieRng()%4:0;postCookieEnv.status=uint32_t(int32_t(cookieRng()%5)-1);postCookieEnv.mutation=cookieRng()%4;
    }
    const auto before=eventPostHeap;const auto beforeRecord=env.record;const auto beforeQueues=env.queues;const auto beforeState=state;
    const auto beforeRegistry=registry;const auto beforeCounter=counter;const auto beforeManager=manager;
    eventPostEnv.calls.clear();eventPostEnv.badBoundary=0;eventPostEnv.enters=0;eventPostEnv.native=env.native=true;env.calls.clear();
    postCookieEnv.calls.clear();postCookieEnv.badBoundary=0;postCookieEnv.allocations=0;const auto beforeCookies=postCookieHeap;
    o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    const uint32_t expected=useOuter?outer(event,key,flags,callback,user,sourceCount,postCookieHeap.sources[0].data(),scope):
      post(event,key,flags,callback,user,external,scope);
    const auto after=eventPostHeap;const auto afterRecord=env.record;const auto afterQueues=env.queues;const auto afterState=state;
    const auto afterRegistry=registry;const auto afterCounter=counter;const auto afterManager=manager;
    const auto expectedCalls=eventPostEnv.calls;const auto queueCalls=env.calls;const auto nativeBad=eventPostEnv.badBoundary;
    const auto afterCookies=postCookieHeap;const auto cookieCalls=postCookieEnv.calls;const auto cookieBad=postCookieEnv.badBoundary;
    eventPostHeap=before;env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;registry=beforeRegistry;counter=beforeCounter;manager=beforeManager;
    eventPostEnv.calls.clear();eventPostEnv.badBoundary=0;eventPostEnv.enters=0;eventPostEnv.native=env.native=false;env.calls.clear();
    postCookieHeap=beforeCookies;postCookieEnv.calls.clear();postCookieEnv.badBoundary=0;postCookieEnv.allocations=0;
    const uint32_t actual=useOuter?PostAudioEvent(runtime,event,key,flags,callback,user,sourceCount,
      {postCookieHeap.sources[0].data(),size_t(sourceCount)*32},scope,eventPostEnv,postCookieEnv):
      QueueAudioEvent(runtime,event,key,flags,callback,user,external,scope,eventPostEnv);
    check(actual==expected,n,"native playing ID/readiness/lookup/registration result");
    check(std::memcmp(&eventPostHeap,&after,sizeof after)==0 && env.record==afterRecord && env.queues==afterQueues &&
      state.queue==afterState.queue && state.ready==afterState.ready && state.pendingWrites==afterState.pendingWrites && registry==afterRegistry && counter==afterCounter && manager==afterManager,
      n,"whole registry/context/cookie/command/queue/counter/guards");
    check(eventPostEnv.calls==expectedCalls && env.calls==queueCalls && nativeBad==0 && eventPostEnv.badBoundary==0,n,"ordered registry/registration/refcount/publication services");
    if(useOuter) {
      check(std::memcmp(&postCookieHeap,&afterCookies,sizeof afterCookies)==0 && cookieCalls==postCookieEnv.calls && cookieBad==0 && postCookieEnv.badBoundary==0,
            n,"full outer cookie ownership/allocation-before-readiness/zero external suffix");
      cookieTransfers+=sourceCount&&expected;
      for(const auto& call:cookieCalls) {cookieAllocations+=call[0]==0;cookieFrees+=call[0]==1;cookieInspections+=call[0]==2;}
    }
    reservations+=!queueCalls.empty();failures+=!queueCalls.empty()&&eventPostEnv.status!=1;
    aliases+=!queueCalls.empty()&&env.alias;wrapped+=!queueCalls.empty()&&beforeCounter==UINT32_MAX;
    for(const auto& call:expectedCalls) {destroys+=call[0]==5;locks+=call[0]==0;signals+=call[0]==2;}
    if(n<200000) {
      const auto resetAction=[&](bool native) {
        eventPostHeap=before;env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;
        registry=beforeRegistry;counter=beforeCounter;manager=beforeManager;
        eventPostEnv.calls.clear();eventPostEnv.badBoundary=0;eventPostEnv.enters=0;eventPostEnv.native=env.native=native;env.calls.clear();
        o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
      };
      resetAction(true);
      const uint32_t actionResult=action(event,flags,key,scope,uint32_t(callback),uint32_t(user));
      const auto actionAfter=eventPostHeap;const auto actionRecord=env.record;const auto actionQueues=env.queues;const auto actionState=state;
      const auto actionRegistry=registry;const auto actionCounter=counter;const auto actionManager=manager;
      const auto actionCalls=eventPostEnv.calls;const auto actionQueueCalls=env.calls;const auto actionBad=eventPostEnv.badBoundary;
      resetAction(false);
      const uint32_t actualAction=QueueAudioEventAction(registry,state,event,flags,key,scope,uint32_t(callback),uint32_t(user),eventPostEnv);
      check(actualAction==actionResult,n,"action writer actual102/15/1 status gates");
      check(std::memcmp(&eventPostHeap,&actionAfter,sizeof actionAfter)==0&&env.record==actionRecord&&env.queues==actionQueues&&
        state.ready==actionState.ready&&state.queue==actionState.queue&&state.pendingWrites==actionState.pendingWrites&&
        registry==actionRegistry&&counter==actionCounter&&manager==actionManager,n,"action writer whole registry/ref/record/counter/guards");
      check(eventPostEnv.calls==actionCalls&&env.calls==actionQueueCalls&&actionBad==0&&eventPostEnv.badBoundary==0,
            n,"action writer ordered retained-registry/reserve/publication arguments");
      actionChecks+=3;actionWrites+=actionResult==1;actionMissing+=actionResult==15;actionUnready+=actionResult==102;
      actionAliases+=actionResult==1&&env.alias;
      for(const auto& call:actionCalls) {actionLocks+=call[0]==0;actionSignals+=call[0]==2;}
    }
  }
  check(reservations>50000 && failures>30000 && destroys>5000 && locks>10000 && signals>10000 && aliases>3000 && wrapped>2000&&
        cookieTransfers>3000&&cookieAllocations>50000&&cookieFrees>30000&&cookieInspections>10000,0,"event registry/writer/outer native branch coverage");
  std::printf("event-post:200000 direct/100000 full outer entries/%zu reservations/%zu registration failures/%zu context destructions/%zu locks/%zu signals/%zu record aliases/%zu playing counter wraps/%zu added checks/%zu mismatches\n",
              reservations,failures,destroys,locks,signals,aliases,wrapped,checks-actionChecks,bad);
  std::printf("event-post-outer:%zu cookie allocations/%zu frees/%zu memory inspections/%zu cookie ownership transfers\n",cookieAllocations,cookieFrees,cookieInspections,cookieTransfers);
  check(actionWrites>50000&&actionMissing>30000&&actionUnready==50000&&actionLocks>10000&&actionSignals>10000&&actionAliases>3000,
        0,"action writer actual registry/ready/ref/live queue branch coverage");++actionChecks;
  std::printf("event-action:200000 entries/%zu writes/%zu missing/%zu unready/%zu locks/%zu signals/%zu recordaliases/%zu added checks/%zu mismatches\n",
              actionWrites,actionMissing,actionUnready,actionLocks,actionSignals,actionAliases,actionChecks,bad);
  totalChecks+=checks;return bad;
}

struct SourcePostHeap {
  std::array<msm2::audio::SourceRecord,4> sources;
  std::array<msm2::audio::SourceSlot,4> slots;
  std::array<msm2::audio::SourceInstanceRecord,16> instances;
  std::array<std::array<uint8_t,264>,4> active;
  std::array<uint16_t,64> activeSources;
  uint64_t occupied;
  std::array<msm2::audio::SourcePostCallback,64> callbacks;
  uint64_t callbackMask;
  std::array<std::byte,0x68> bank;
  std::array<msm2::audio::EventPolicyRow,8> policies;
  std::array<std::byte,64> resources;
  alignas(8) std::array<uint8_t,16> output;
} sourcePostHeap;
struct SourcePostCall {
  std::array<uint64_t,14> data;
  std::array<std::string,7> names;
  bool operator==(const SourcePostCall&) const=default;
};
std::array<uint8_t,12> sourceControlOriginal;
bool sourceActionActive=false;
struct SourceActionHeap {
  std::array<uint8_t,0x50> lookup;
  std::array<uint32_t,8> keys;
  std::array<std::array<uint8_t,36>,8> rows;
} sourceActionHeap;
struct SourceActionEnv : msm2::audio::SourceActionEnv {
  uint8_t* manager=nullptr;
  AudioCommandState* commands=nullptr;
  msm2::audio::SourceActionContext* context=nullptr;
  uint32_t mutation=0;
  bool native=false;
  std::vector<SourcePostCall> calls;
  std::vector<std::array<uint64_t,2>> trace;
  void Diagnostic(const msm2::audio::SourceActionDiagnostic& info) override {
    trace.push_back({3,info.line});
    SourcePostCall call{{info.line,info.value,Hash({reinterpret_cast<const uint8_t*>(&sourcePostHeap),sizeof sourcePostHeap}),
      Hash({manager,0x398}),Hash({reinterpret_cast<const uint8_t*>(&sourceActionHeap),sizeof sourceActionHeap}),
      uint64_t(context->eventLookup),context->externalEvent,commands->ready},{}};
    call.names[0]=info.context?info.context:"<null>";call.names[1]=info.operation?info.operation:"<null>";
    call.names[2]=info.eventName?info.eventName:"<null>";calls.push_back(std::move(call));
    if(info.line==0) {
      if(mutation&1)commands->ready^=1;
      if(mutation&2)ts::Oracle::get().exe.ref<uint32_t>(0x9f6aae8)^=0x18437u;
      if(mutation&4)Store(sourcePostHeap.instances[1].bytes.data(),0xc,uint32_t(0x87514u));
      if(native)ts::Oracle::get().exe.ref<uint8_t>(0xc2e9c5c)=commands->ready;
    }
  }
} sourceActionEnv;
struct SourcePostEnv : msm2::audio::SourcePostEnv,msm2::audio::SourceInstanceEnv {
  uint8_t* manager=nullptr;
  msm2::audio::SourcePostContext* runtime=nullptr;
  msm2::audio::EventPlayPolicy externalPolicy;
  const char* caller=nullptr;const char* name=nullptr;
  uint32_t event=0,handle=0,mutations=0;
  bool externalReady=true,delayed=true,dialog=false,pauseAnswer=true,delayPauseTest=false;
  uint32_t pauseMutation=0;msm2::audio::SourceDelayedEvent lastDelayed{};
  size_t badBoundary=0;
  std::vector<SourcePostCall> calls;
  std::vector<std::array<uint64_t,2>> trace;
  const char* Text(const char* p) {return p?p:"<null>";}
  void Log(uint32_t kind,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint64_t d=0,uint64_t e=0,uint64_t f=0,uint64_t g=0) {
    trace.push_back({0,kind});
    SourcePostCall call{{kind,a,b,c,d,e,f,g,Hash({reinterpret_cast<const uint8_t*>(&sourcePostHeap),sizeof sourcePostHeap}),
      Hash({manager,0x398}),runtime->flags,runtime->callbackCount,runtime->frame,runtime->pauseFrame},{}};
    calls.push_back(std::move(call));
  }
  void Diagnostic(const msm2::audio::SourcePostDiagnostic& info) override {
    using N=msm2::audio::SourcePostNotice;
    const auto kind=info.kind;Log(10+uint32_t(kind),info.line,kind==N::MissingName?info.event:0,
      kind==N::InvalidSource?info.source:0,kind==N::NegativeDistance?std::bit_cast<uint32_t>(info.distance):0,
      kind==N::Suppressed?uint64_t(info.disabled):0);
    auto& names=calls.back().names;names[0]=Text(info.context);names[1]=Text(info.eventName);
    if(kind==N::NoInstance||kind==N::InvalidExternalEvent||kind==N::NullBank||kind==N::BankError||kind==N::InvalidEvent||
       kind==N::NoCallback||kind==N::Suppressed||kind==N::Posting||kind==N::PostingExternal||kind==N::FailedPost)names[2]=Text(info.sourceName);
    if(kind==N::MissingName||kind==N::BankError||kind==N::Delayed||kind==N::InvalidEvent||kind==N::NegativeDistance)names[3]=Text(info.bankName);
    if(kind==N::BankError) {names[4]=Text(info.assetStatus);names[5]=Text(info.wwiseStatus);}
    if(kind==N::Suppressed)names[6]=Text(info.kindName);
    if(mutations&1)ts::Oracle::get().exe.ref<uint32_t>(0x9f6a5c0)^=0x800;
    if((mutations&2)&&kind==N::Posting)Store(sourcePostHeap.bank.data(),0x43,uint8_t(5));
  }
  bool ExternalPolicy(uint32_t id,msm2::audio::EventPlayPolicy& policy) override {
    Log(40,id);policy=externalPolicy;return externalReady;
  }
  bool Delay(const msm2::audio::SourceDelayedEvent& req) override {
    lastDelayed.bank=req.bank;lastDelayed.event=req.event;lastDelayed.source=req.source;lastDelayed.callback=req.callback;
    lastDelayed.user=req.user;lastDelayed.instance=req.instance;lastDelayed.flags=req.flags;
    Log(41,uint64_t(req.bank),req.event,req.source,req.callback,req.user,req.instance,req.flags);
    if(mutations&4)Store(sourcePostHeap.instances[req.instance].bytes.data(),0x10,uint32_t(0x876a5132));
    return delayed;
  }
  const char* AssetLoadStatus(uint8_t status) override {Log(42,status);return "actual asset status";}
  const char* WwiseLoadStatus(uint8_t status) override {Log(43,status);if(mutations&8)Store(sourcePostHeap.bank.data(),0,uint8_t(3));return "actual Wwise status";}
  bool DialogPlaying(uint32_t id) override {Log(44,id);if(mutations&16)ts::Oracle::get().exe.ref<uint32_t>(0x9f6a5c0)^=0x100;return dialog;}
  void RegisterDialog(uint32_t id,const char* eventName,bool playing) override {Log(45,id,playing);calls.back().names[0]=Text(eventName);}
  void Callback(uint64_t cb,const std::byte* bank,uint32_t id,uint32_t source,uint16_t instance,uint64_t user,uint32_t playing,uint16_t flags) override {
    Log(46,cb,uint64_t(bank),id,source,instance,user,uint64_t(playing)|(uint64_t(flags)<<32));
    if(mutations&32)ts::Oracle::get().exe.ref<uint64_t>(0x9f6ab08)=runtime->frame;
  }
  void Track(uint32_t source,const char* bank,const char* eventName,float distance,uint8_t flags) override {
    Log(47,source,std::bit_cast<uint32_t>(distance),flags);calls.back().names[0]=Text(bank);calls.back().names[1]=Text(eventName);
    if(mutations&64)Store(sourcePostHeap.sources[1].bytes.data(),0x60,std::bit_cast<float>(uint32_t(0x7fc163a1)));
    if(mutations&128)Store(sourcePostHeap.sources[1].bytes.data(),0x6e,uint16_t(2));
  }
  bool Pause(uint32_t source,uint32_t id,const char* eventName,const char* context,uint32_t flags,float time,uint16_t instance) override {
    Log(48,source,id,flags,std::bit_cast<uint32_t>(time),instance);calls.back().names[0]=Text(eventName);calls.back().names[1]=Text(context);
    if(flags==2&&delayPauseTest&&(pauseMutation&1))ts::Oracle::get().exe.ref<uint32_t>(0x9f6a688)=0;
    return pauseAnswer;
  }
  void AllocationFailed(uint32_t line,const char* context,uint32_t maximum,const char* sourceName) override {
    Log(50,line,maximum);calls.back().names[0]=Text(context);calls.back().names[1]=Text(sourceName);
  }
  uint8_t* Actor(uint32_t& id) override {Log(51,id);return nullptr;}
  uint8_t* SoundSourceComponent(uint8_t*,bool) override {std::abort();}
  void AddInstance(uint8_t*,msm2::audio::SourceRecord&,uint8_t*,msm2::audio::SourceInstanceRecord&) override {std::abort();}
  void RemoveInstance(uint8_t*,msm2::audio::SourceRecord&,uint8_t*,msm2::audio::SourceInstanceRecord&) override {std::abort();}
  void DeactivateSource(uint8_t*,msm2::audio::SourceRecord&,uint8_t*) override {std::abort();}
  void ReleaseSource(msm2::audio::SourceInstanceManager,uint32_t) override {std::abort();}
  void Position(uint8_t* queue,uint32_t key,const std::array<float,4>& info) override {
    badBoundary+=queue!=manager+0x58;Log(52,key,std::bit_cast<uint32_t>(info[0]),std::bit_cast<uint32_t>(info[1]),
      std::bit_cast<uint32_t>(info[2]),std::bit_cast<uint32_t>(info[3]));
  }
} sourcePostEnv;
MSABI bool SourceExternalPolicy(msm2::audio::EventPlayPolicy* policy,uint32_t event) {return sourcePostEnv.ExternalPolicy(event,*policy);}
MSABI bool SourceDelay(const void* object,msm2::audio::SourceDelayedEvent** request,uint64_t* bytes,uint32_t count) {
  sourcePostEnv.badBoundary+=uint64_t(object)!=ts::Oracle::get().exe.base+0x9f6a5d0||*bytes!=40||count!=1;
  return sourcePostEnv.Delay(**request);
}
MSABI const char* SourceAssetStatus(uint8_t status) {return sourcePostEnv.AssetLoadStatus(status);}
MSABI const char* SourceWwiseStatus(uint8_t status) {return sourcePostEnv.WwiseLoadStatus(status);}
MSABI bool SourceDialogPlaying(const void* owner,uint32_t id) {
  sourcePostEnv.badBoundary+=uint64_t(owner)!=ts::Oracle::get().exe.base+0xc0dd150;return sourcePostEnv.DialogPlaying(id);
}
MSABI void SourceDialogRegister(const void* owner,uint32_t id,const char* name,bool playing) {
  sourcePostEnv.badBoundary+=uint64_t(owner)!=ts::Oracle::get().exe.base+0xc0dd150;sourcePostEnv.RegisterDialog(id,name,playing);
}
MSABI void SourceCallback(const std::byte* bank,uint32_t id,uint32_t source,uint16_t instance,uint64_t user,uint32_t playing,uint16_t flags) {
  sourcePostEnv.Callback(uint64_t(&SourceCallback),bank,id,source,instance,user,playing,flags);
}
MSABI void SourceTrack(uint32_t source,const char* bank,const char* name,float distance,uint8_t flags) {sourcePostEnv.Track(source,bank,name,distance,flags);}
MSABI bool SourcePause(uint32_t source,uint32_t event,const char* name,const char* context,uint32_t flags,float time,uint16_t instance) {
  return sourcePostEnv.Pause(source,event,name,context,flags,time,instance);
}
MSABI uint8_t* SourceActor(uint32_t* id) {return sourcePostEnv.Actor(*id);}
MSABI void SourcePosition(uint8_t* queue,uint32_t key,const std::array<float,4>* info) {sourcePostEnv.Position(queue,key,*info);}

struct ConsumerHeap {
  std::array<std::array<uint16_t,2>,5> packets;
  std::array<msm2::audio::SourceCompletionRecord,4> completions;
} consumerHeap;
struct ConsumerEnv : msm2::audio::SourceCallbackConsumerEnv {
  uint32_t cursor=0,mutation=0;uint16_t slot=0;SourceMessageQueue* actualQueue=nullptr;
  const std::array<uint16_t,2>* PeekCallback() override {
    if(actualQueue)return reinterpret_cast<const std::array<uint16_t,2>*>(PeekSourceMessage(*actualQueue,4));
    sourcePostEnv.Log(60,cursor,cursor<5?consumerHeap.packets[cursor][0]:0,cursor<5?consumerHeap.packets[cursor][1]:0);
    return cursor<5?&consumerHeap.packets[cursor]:nullptr;
  }
  void ConsumeCallback() override {
    if(actualQueue) {if(!ConsumeSourceMessage(*actualQueue,4))std::abort();return;}
    sourcePostEnv.Log(61,cursor);
    consumerHeap.packets[cursor][0]^=0xfffc;consumerHeap.packets[cursor][1]^=0xa372;++cursor;
    if((mutation&1)&&cursor==1)sourcePostHeap.callbackMask&=~(UINT64_C(0x8000000000000000)>>(slot&63));
  }
} consumerEnv;
MSABI const std::array<uint16_t,2>* ConsumerPeek(const void* queue,uint32_t bytes) {
  sourcePostEnv.badBoundary+=uint64_t(queue)!=ts::Oracle::get().exe.base+0x9f6a620||bytes!=4;
  return consumerEnv.PeekCallback();
}
MSABI void ConsumerConsume(const void* queue,uint32_t bytes) {
  sourcePostEnv.badBoundary+=uint64_t(queue)!=ts::Oracle::get().exe.base+0x9f6a620||bytes!=4;
  consumerEnv.ConsumeCallback();
}
size_t CheckConsumer(ts::Oracle& o,msm2::audio::SourcePostContext& runtime,uint16_t instanceIndex,unsigned n,
                     std::mt19937& rng,size_t& bad,size_t& loops) {
  using namespace msm2::audio;
  auto* instance=sourcePostHeap.instances[instanceIndex].bytes.data();
  const uint16_t slot=Load<uint16_t>(instance,6);
  if(slot>=64||!Load<uint8_t>(instance,0)||!(sourcePostHeap.callbackMask&(UINT64_C(0x8000000000000000)>>slot)))return 0;
  const bool looping=rng()%2;loops+=looping;
  if(looping)Store(instance,0x10,Load<uint32_t>(instance,0x10)|0x10u);
  sourcePostHeap.resources.fill(std::byte{0});std::memcpy(sourcePostHeap.resources.data(),"Actual looping event",20);
  for(size_t i=0;i<5;++i)consumerHeap.packets[i]={uint16_t(slot|((i<3?i+1:0)<<12)),uint16_t(rng())};
  for(auto& record:consumerHeap.completions)for(auto& b:record.bytes)b=uint8_t(rng());
  Store(consumerHeap.completions[rng()%4].bytes.data(),0,instanceIndex);
  auto& completions=o.exe.ref<SourceCompletionRecord*>(0x9f6a690);auto& count=o.exe.ref<uint32_t>(0x9f6a69c);
  completions=consumerHeap.completions.data();count=rng()%5;
  SourceCallbackConsumerContext context{runtime,completions,count};
  consumerEnv.slot=slot;consumerEnv.mutation=rng()%2;sourcePostEnv.caller="Bank Reload - Looping Event Repost";
  auto& actualQueue=o.exe.ref<SourceMessageQueue>(0x9f6a620);
  InitializeSourceMessageQueue(actualQueue,reinterpret_cast<uint8_t*>(consumerHeap.packets.data()),sizeof consumerHeap.packets);
  const void* packet=consumerHeap.packets.data();const uint64_t packetBytes=sizeof consumerHeap.packets;
  //Populate through the checked actual scatter queue; native parent below uses original Peek/Consume unchanged.
  if(!CopySourceMessages(actualQueue,&packet,&packetBytes,1))std::abort();
  const auto memory=[&](bool restore,std::vector<uint8_t>& snapshot) {
    size_t at=0;
    const auto bytes=[&](void* p,size_t length) {
      if(restore)std::memcpy(p,snapshot.data()+at,length);
      else {const auto* b=static_cast<const uint8_t*>(p);snapshot.insert(snapshot.end(),b,b+length);}
      at+=length;
    };
    const auto object=[&]<class T>(T& value){bytes(&value,sizeof value);};
    object(sourcePostHeap);bytes(sourcePostEnv.manager,0x398);object(eventPostHeap);object(postCookieHeap);
    object(env.record);object(env.queues);object(consumerHeap);object(actualQueue);object(*env.state);
    object(o.exe.ref<uint32_t>(0x9f6a5c0));object(o.exe.ref<uint64_t>(0x9f6ab08));object(o.exe.ref<uint64_t>(0xbae7c78));
    object(runtime.callbackCount);object(completions);object(count);
    object(runtime.audio.eventRegistry);object(runtime.audio.playingCounter);object(runtime.audio.playingManager);
  };
  const auto reset=[&](bool native) {
    eventPostEnv.native=env.native=native;eventPostEnv.calls.clear();eventPostEnv.badBoundary=0;eventPostEnv.enters=0;env.calls.clear();
    postCookieEnv.calls.clear();postCookieEnv.allocations=0;postCookieEnv.badBoundary=0;
    sourcePostEnv.calls.clear();sourcePostEnv.trace.clear();sourcePostEnv.badBoundary=0;consumerEnv.cursor=0;
    o.exe.ref<uint8_t>(0xc2e9c5c)=env.state->ready;o.exe.ref<const void*>(0xc2e9cf8)=env.state->queue;
  };
  std::vector<uint8_t> before;memory(false,before);
  for(unsigned mode=0;mode<2;++mode) {
    memory(true,before);consumerEnv.actualQueue=mode?&actualQueue:nullptr;
    if(mode) {
      std::memcpy(o.exe.at(0x3097930),sourcePeekCode.data(),sourcePeekCode.size());
      std::memcpy(o.exe.at(0x3097b80),sourceConsumeCode.data(),sourceConsumeCode.size());
    } else {
      o.exe.patch_jump(0x3097930,(const void*)&ConsumerPeek);
      o.exe.patch_jump(0x3097b80,(const void*)&ConsumerConsume);
    }
    std::vector<uint8_t> after,actual;reset(true);
    o.fn<MSABI void (*)()>(0x2d51090)();memory(false,after);
    const auto sourceCalls=sourcePostEnv.calls;const auto eventCalls=eventPostEnv.calls;const auto cookieCalls=postCookieEnv.calls;
    const auto trace=sourcePostEnv.trace;const auto queueCalls=env.calls;
    const auto nativeBad=sourcePostEnv.badBoundary+eventPostEnv.badBoundary+postCookieEnv.badBoundary;
    memory(true,before);reset(false);
    DrainSourceInstanceCallbacks(context,consumerEnv,sourcePostEnv,sourcePostEnv,eventPostEnv,postCookieEnv);memory(false,actual);
    if(after!=actual&&bad<2) {
      unsigned shown=0;for(size_t i=0;i<after.size()&&shown<8;++i)if(after[i]!=actual[i]) {
        std::printf("  consumer mode%u +%zx native%02x port%02x\n",mode,i,after[i],actual[i]);++shown;
      }
    }
    const auto check=[&](bool good,const char* label){if(!good&&bad++<12)std::printf("consumer case%u mode%u %s differs\n",n,mode,label);};
    check(after==actual,"whole native retained sources/instances/callbacks/metadata/queue/guards/globals");
    check(sourceCalls==sourcePostEnv.calls&&eventCalls==eventPostEnv.calls&&cookieCalls==postCookieEnv.calls&&queueCalls==env.calls,
          "ordered original consumer+SourcePost service arguments/snapshots");
    check(trace==sourcePostEnv.trace,"whole queue consumption-before-dispatch/order");
    check(nativeBad==0&&sourcePostEnv.badBoundary==0&&eventPostEnv.badBoundary==0&&postCookieEnv.badBoundary==0&&(!mode||actualQueue.read==packetBytes),
          "actual queue/post/dialog boundaries and complete consumption");
  }
  consumerEnv.actualQueue=nullptr;
  o.exe.patch_jump(0x3097930,(const void*)&ConsumerPeek);o.exe.patch_jump(0x3097b80,(const void*)&ConsumerConsume);
  return 8;
}
MSABI void SourceWarning(const char*,uint32_t line,const char* format,...) {
  using namespace msm2::audio;
  __builtin_ms_va_list args;__builtin_ms_va_start(args,format);
  const char* context=__builtin_va_arg(args,const char*);
  if(sourceActionActive) {
    const char* operation=__builtin_va_arg(args,const char*);
    const char* name=nullptr;
    if(line!=0x37a)name=__builtin_va_arg(args,const char*);
    const uint32_t value=__builtin_va_arg(args,uint32_t);
    __builtin_ms_va_end(args);sourceActionEnv.Diagnostic({line,context,operation,name,value});return;
  }
  if(line==0x34b||line==0x364) {
    const uint32_t maximum=__builtin_va_arg(args,uint32_t);const char* source=__builtin_va_arg(args,const char*);
    sourcePostEnv.AllocationFailed(line,context,maximum,source);__builtin_ms_va_end(args);return;
  }
  SourcePostDiagnostic info{SourcePostNotice::MissingName,line,context,nullptr};
  if(line==0x1b8) {
    info.event=__builtin_va_arg(args,uint32_t);(void)__builtin_va_arg(args,const char*);info.bankName=__builtin_va_arg(args,const char*);
  } else {
    info.eventName=__builtin_va_arg(args,const char*);
    switch(line) {
    case 0x1ec:info.kind=SourcePostNotice::InvalidSource;info.source=__builtin_va_arg(args,uint32_t);break;
    case 0x201:info.kind=SourcePostNotice::NoInstance;info.sourceName=__builtin_va_arg(args,const char*);break;
    case 0x210:info.kind=SourcePostNotice::InvalidExternalEvent;info.sourceName=__builtin_va_arg(args,const char*);break;
    case 0x21c:info.kind=SourcePostNotice::NullBank;info.sourceName=__builtin_va_arg(args,const char*);break;
    case 0x7a6:case 0x221:info.kind=SourcePostNotice::BankError;info.sourceName=__builtin_va_arg(args,const char*);info.bankName=__builtin_va_arg(args,const char*);
      info.assetStatus=__builtin_va_arg(args,const char*);info.wwiseStatus=__builtin_va_arg(args,const char*);break;
    case 0x261:info.kind=SourcePostNotice::InvalidEvent;info.sourceName=__builtin_va_arg(args,const char*);(void)__builtin_va_arg(args,const char*);
      info.bankName=__builtin_va_arg(args,const char*);break;
    case 0x2a1:info.kind=SourcePostNotice::NoCallback;info.sourceName=__builtin_va_arg(args,const char*);break;
    case 0x2d8:info.kind=SourcePostNotice::FailedPost;info.sourceName=__builtin_va_arg(args,const char*);break;
    case 0x2e1:info.kind=SourcePostNotice::NegativeDistance;info.bankName=__builtin_va_arg(args,const char*);info.distance=float(__builtin_va_arg(args,double));break;
    default:++sourcePostEnv.badBoundary;break;
    }
  }
  __builtin_ms_va_end(args);sourcePostEnv.Diagnostic(info);
}
MSABI void SourceNotice(const char* format,...) {
  using namespace msm2::audio;
  __builtin_ms_va_list args;__builtin_ms_va_start(args,format);
  if(sourceActionActive) {
    const char* context=__builtin_va_arg(args,const char*);
    const char* operation=__builtin_va_arg(args,const char*);
    const char* name=__builtin_va_arg(args,const char*);
    __builtin_ms_va_end(args);sourceActionEnv.Diagnostic({0,context,operation,name,0});return;
  }
  SourcePostDiagnostic info{SourcePostNotice::Posting,0,nullptr,nullptr};
  if(std::strstr(format,"pause frame")) {info.kind=SourcePostNotice::Pause;info.context=sourcePostEnv.caller;info.eventName=__builtin_va_arg(args,const char*);}
  else {
    info.context=__builtin_va_arg(args,const char*);
    if(std::strstr(format,"not yet loaded")) {info.kind=SourcePostNotice::Delayed;info.bankName=__builtin_va_arg(args,const char*);info.eventName=__builtin_va_arg(args,const char*);}
    else {
      info.eventName=__builtin_va_arg(args,const char*);info.sourceName=__builtin_va_arg(args,const char*);
      if(std::strstr(format,"external source"))info.kind=SourcePostNotice::PostingExternal;
      else if(std::strstr(format,"not posted")) {
        info.kind=SourcePostNotice::Suppressed;info.kindName=__builtin_va_arg(args,const char*);
        info.disabled=std::strcmp(__builtin_va_arg(args,const char*),"playback is disabled")==0;
      }
    }
  }
  __builtin_ms_va_end(args);sourcePostEnv.Diagnostic(info);
}
struct alignas(16) DelayedHeap {
  std::array<uint8_t,16> head;
  std::array<msm2::audio::SourceDelayedEvent,3> requests;
  std::array<uint32_t,8> events,sources;
  std::array<uint8_t,16> tail;
} delayedHeap;
size_t CheckDelayed(ts::Oracle& o,msm2::audio::SourcePostContext& runtime,unsigned n,std::mt19937& rng,size_t& bad,
                    size_t& waits,size_t& errors,size_t& posts,size_t& pauses) {
  using namespace msm2::audio;
  const auto held=sourcePostEnv.lastDelayed;
  if(held.instance>=16||Load<uint16_t>(sourcePostHeap.instances[held.instance].bytes.data(),4)==0xffff)return 0;
  auto& queue=o.exe.ref<SourceMessageQueue>(0x9f6a5d0);
  auto& eventList=o.exe.ref<uint32_t*>(0x9f6a678);auto& sourceList=o.exe.ref<uint32_t*>(0x9f6a680);
  auto& count=o.exe.ref<uint32_t>(0x9f6a688);auto& capacity=o.exe.ref<uint32_t>(0x9f6a68c);
  std::array<uint8_t,sizeof delayedHeap> raw;for(auto& b:raw)b=uint8_t(rng());std::memcpy(&delayedHeap,raw.data(),raw.size());
  auto& request=delayedHeap.requests[0];
  request.bank=held.bank;request.event=held.event;request.source=held.source;request.callback=held.callback;
  request.user=held.user;request.instance=held.instance;request.flags=held.flags;
  eventList=delayedHeap.events.data()+1;sourceList=delayedHeap.sources.data()+1;capacity=4;count=rng()%5;
  if(count&&rng()%4) {const uint32_t slot=rng()%count;eventList[slot]=held.event;sourceList[slot]=held.source;}
  constexpr uint8_t firstStatuses[]={0,1,2,3,4,5,6,9};
  const uint8_t first=firstStatuses[rng()%std::size(firstStatuses)],asset=rng()%3?3:5;
  Store(sourcePostHeap.bank.data(),0x43,first);Store(sourcePostHeap.bank.data(),0,asset);
  const uint8_t second=rng()%3?3:2,secondAsset=rng()%4?3:0;
  const bool waiting=first!=3&&first!=2&&first!=5&&asset!=5&&asset!=0;
  waits+=waiting;errors+=first==2||first==5||(first!=3&&(asset==5||asset==0));posts+=first==3;
  InitializeSourceMessageQueue(queue,reinterpret_cast<uint8_t*>(delayedHeap.requests.data()),sizeof delayedHeap.requests);
  const void* packet=&request;const uint64_t size=sizeof request;
  if(!CopySourceMessages(queue,&packet,&size,1))std::abort();
  const char* empty=reinterpret_cast<const char*>(o.exe.base+0x52fa863);
  SourceDelayedConsumerContext context{runtime,queue,eventList,sourceList,count,capacity,empty};
  sourcePostEnv.caller=empty;sourcePostEnv.pauseAnswer=rng()%3!=0;sourcePostEnv.delayPauseTest=true;sourcePostEnv.pauseMutation=rng()%4;
  const auto memory=[&](bool restore,std::vector<uint8_t>& snapshot) {
    size_t at=0;
    const auto bytes=[&](void* p,size_t length) {
      if(restore)std::memcpy(p,snapshot.data()+at,length);
      else {const auto* b=static_cast<const uint8_t*>(p);snapshot.insert(snapshot.end(),b,b+length);}
      at+=length;
    };
    const auto object=[&]<class T>(T& value){bytes(&value,sizeof value);};
    object(sourcePostHeap);bytes(sourcePostEnv.manager,0x398);object(eventPostHeap);object(postCookieHeap);
    object(env.record);object(env.queues);object(delayedHeap);object(queue);object(*env.state);
    object(o.exe.ref<uint32_t>(0x9f6a5c0));object(o.exe.ref<uint64_t>(0x9f6ab08));object(o.exe.ref<uint64_t>(0xbae7c78));
    object(runtime.callbackCount);object(eventList);object(sourceList);object(count);object(capacity);
    object(runtime.audio.eventRegistry);object(runtime.audio.playingCounter);object(runtime.audio.playingManager);
  };
  const auto reset=[&](bool native) {
    eventPostEnv.native=env.native=native;eventPostEnv.calls.clear();eventPostEnv.badBoundary=0;eventPostEnv.enters=0;env.calls.clear();
    postCookieEnv.calls.clear();postCookieEnv.allocations=0;postCookieEnv.badBoundary=0;
    sourcePostEnv.calls.clear();sourcePostEnv.trace.clear();sourcePostEnv.badBoundary=0;
    o.exe.ref<uint8_t>(0xc2e9c5c)=env.state->ready;o.exe.ref<const void*>(0xc2e9cf8)=env.state->queue;
  };
  //Original queue code, not controlled answers, composes with original delayed consumer and SourcePost.
  std::memcpy(o.exe.at(0x3097930),sourcePeekCode.data(),sourcePeekCode.size());
  std::memcpy(o.exe.at(0x3097b80),sourceConsumeCode.data(),sourceConsumeCode.size());
  const auto copyCode=messageCopyCode;
  std::memcpy(o.exe.at(0x3097bf0),copyCode.data(),copyCode.size());
  const auto native=o.fn<MSABI void (*)()>(0x2d51340);
  std::vector<uint8_t> before,after,actual;memory(false,before);reset(true);
  native();Store(sourcePostHeap.bank.data(),0x43,second);Store(sourcePostHeap.bank.data(),0,secondAsset);native();memory(false,after);
  const auto sourceCalls=sourcePostEnv.calls;const auto eventCalls=eventPostEnv.calls;const auto cookieCalls=postCookieEnv.calls;
  const auto trace=sourcePostEnv.trace;const auto queueCalls=env.calls;
  const auto nativeBad=sourcePostEnv.badBoundary+eventPostEnv.badBoundary+postCookieEnv.badBoundary;
  memory(true,before);reset(false);
  DrainSourceDelayedEvents(context,sourcePostEnv,sourcePostEnv,eventPostEnv,postCookieEnv);
  Store(sourcePostHeap.bank.data(),0x43,second);Store(sourcePostHeap.bank.data(),0,secondAsset);
  DrainSourceDelayedEvents(context,sourcePostEnv,sourcePostEnv,eventPostEnv,postCookieEnv);memory(false,actual);
  if(after!=actual&&bad<2) {
    unsigned shown=0;for(size_t i=0;i<after.size()&&shown<8;++i)if(after[i]!=actual[i]) {
      std::printf("  delayed+%zx native%02x port%02x\n",i,after[i],actual[i]);++shown;
    }
  }
  const auto check=[&](bool good,const char* label){if(!good&&bad++<12)std::printf("delayed case%u first%u %s differs\n",n,first,label);};
  check(after==actual,"whole actual queue/source/instances/callbacks/pause arrays/globals/guards");
  check(sourceCalls==sourcePostEnv.calls&&eventCalls==eventPostEnv.calls&&cookieCalls==postCookieEnv.calls&&queueCalls==env.calls,
        "ordered native delayed+SourcePost services/arguments/snapshots");
  check(trace==sourcePostEnv.trace,"native cross-stage pause/failure/rotation order");
  check(nativeBad==0&&sourcePostEnv.badBoundary==0&&eventPostEnv.badBoundary==0&&postCookieEnv.badBoundary==0,
        "actual queue/post/source/registry required boundaries");
  for(const auto& call:sourceCalls)pauses+=call.data[0]==48&&call.data[3]==2;
  memory(true,before);sourcePostEnv.pauseAnswer=true;sourcePostEnv.delayPauseTest=false;sourcePostEnv.pauseMutation=0;
  o.exe.patch_jump(0x3097930,(const void*)&ConsumerPeek);o.exe.patch_jump(0x3097b80,(const void*)&ConsumerConsume);
  o.exe.patch_jump(0x3097bf0,(const void*)&SourceDelay);
  return 4;
}

size_t SourcePosts(ts::Oracle& o,size_t& totalChecks) {
  using namespace msm2::audio;
  //Parent2d51bf0 and checked native lookup/instance/policy/radius/cookie/writer stay intact.
  o.exe.patch_jump(0x2d2bc80,(const void*)&SourceExternalPolicy);o.exe.patch_jump(0x3097bf0,(const void*)&SourceDelay);
  o.exe.patch_jump(0x295bbf0,(const void*)&SourceAssetStatus);o.exe.patch_jump(0x2d53ef0,(const void*)&SourceWwiseStatus);
  o.exe.patch_jump(0x2d426e0,(const void*)&SourceDialogPlaying);o.exe.patch_jump(0x2d430c0,(const void*)&SourceDialogRegister);
  o.exe.patch_jump(0x2d396e0,(const void*)&SourceTrack);o.exe.patch_jump(0x2d50640,(const void*)&SourcePause);
  o.exe.patch_jump(0x28a8970,(const void*)&SourceActor);o.exe.patch_jump(0x3158560,(const void*)&SourcePosition);
  o.exe.patch_jump(0x2d2d430,(const void*)&SourceWarning);o.exe.patch_jump(0x2d2f1a0,(const void*)&SourceNotice);
  const auto post=o.fn<MSABI SourceEventResult* (*)(SourceEventResult*,uint32_t,const std::byte*,uint32_t,const char*,const char*,uint64_t,uint64_t,uint16_t,uint32_t)>(0x2d51bf0);
  const auto acquire=o.fn<MSABI SourceInstanceRecord* (*)(uint8_t*,SourceRecord*,uint32_t,const char*)>(0x2d4d4c0);
  o.exe.patch_jump(0x3097930,(const void*)&ConsumerPeek);o.exe.patch_jump(0x3097b80,(const void*)&ConsumerConsume);
  std::mt19937 consumerRng(0x2d51090);std::mt19937 delayRng(0x2d51340);
  size_t delayedChecks=0,delayWaits=0,delayErrors=0,delayPosts=0,delayPauses=0;size_t consumerChecks=0,consumerLoops=0;

  o.exe.set_import("vcruntime140.dll!memset",o.crt<const void*>("memset"));
  std::array<void*,4> vtable{};vtable[3]=reinterpret_cast<void*>(&EventDestroy);
  auto* nativeManager=reinterpret_cast<uint8_t*>(o.exe.base+0xc0de040);sourcePostEnv.manager=nativeManager;
  auto& base=o.exe.ref<const SourceRecord*>(0xc0de078);
  auto& registry=o.exe.ref<uint8_t*>(0xc2e9cc8);auto& counter=o.exe.ref<uint32_t>(0xc2e9c58);auto& manager=o.exe.ref<const void*>(0xc2e9cd8);
  auto& flags=o.exe.ref<uint32_t>(0x9f6a5c0);auto& extEvent=o.exe.ref<uint32_t>(0x9f6aae8);auto& codec=o.exe.ref<uint32_t>(0x9f6aaec);
  auto& pause=o.exe.ref<uint64_t>(0x9f6ab08);auto& frame=o.exe.ref<uint64_t>(0xbae7c78);
  const char* kindNames[]={"actual Other","actual Sound","actual Music","actual Dialog"};
  std::memcpy(reinterpret_cast<void*>(o.exe.base+0x9f6af68),kindNames,sizeof kindNames);
  const char* names[]={"Peter post","Miles post","",nullptr};
  constexpr uint32_t rawFloats[]={0,1,0x80000000,0x3f800000,0xbf800000,0x7f7fffff,0x7f800000,0xff800000,0x7fc163a1,0x7fa263b1};
  std::mt19937 rng(0x2d51bf0);size_t bad=0,checks=0,success=0,delays=0,suppressed=0,callbacks=0,positions=0,external=0,preallocated=0;
  const auto check=[&](bool good,unsigned n,const char* label){++checks;if(!good&&bad++<12)std::printf("source-post case%u %s differs\n",n,label);};
  const uint32_t csr=simd::getcsr();
  for(unsigned n=0;n<60000;++n) {
    simd::setcsr(n&1?0x9fc0:0x1f80);
    auto* data=reinterpret_cast<uint8_t*>(&sourcePostHeap);for(size_t i=0;i<sizeof sourcePostHeap;++i)data[i]=uint8_t(rng());
    std::memset(nativeManager,0,0x398);
    for(auto& b:env.record)b=uint8_t(rng());for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    for(size_t i=0;i<4;++i) {
      auto* p=sourcePostHeap.sources[i].bytes.data();Store(p,0x40,names[i]);Store(p,0x50,int32_t(-1));
      Store(p,0x6c,uint16_t(0xffff));Store(p,0x6e,uint16_t(0));Store(p,0x54,uint32_t(rng()));Store(p,0x68,uint32_t(rng()));
      sourcePostHeap.slots[i].source=&sourcePostHeap.sources[i];sourcePostHeap.slots[i].generation=uint16_t(1+rng()%0x7fff);
    }
    for(size_t i=0;i<16;++i)Store(sourcePostHeap.instances[i].bytes.data(),0x1e,uint16_t(i==15?0xffff:i+1));
    Store(nativeManager,0x34,uint32_t(4));Store(nativeManager,0x38,sourcePostHeap.sources.data());Store(nativeManager,0x40,sourcePostHeap.slots.data());
    Store(nativeManager,0x330,sourcePostHeap.active[0].data());Store(nativeManager,0x340,uint32_t(16));Store(nativeManager,0x348,sourcePostHeap.instances.data());
    Store(nativeManager,0x356,uint16_t(0));Store(nativeManager,0x358,uint32_t(4));Store(nativeManager,0x360,&sourcePostHeap.occupied);
    Store(nativeManager,0x368,sourcePostHeap.activeSources.data());sourcePostHeap.occupied=UINT64_MAX>>4;
    o.exe.ref<SourcePostCallback*>(0x9f6a600)=sourcePostHeap.callbacks.data();o.exe.ref<uint64_t*>(0x9f6a608)=&sourcePostHeap.callbackMask;
    o.exe.ref<uint32_t>(0x9f6a610)=rng();o.exe.ref<uint32_t>(0x9f6a614)=n%13?uint32_t(1+rng()%64):0;
    sourcePostHeap.callbackMask=n%7?uint64_t(rng())<<32|rng():UINT64_MAX;
    Store(sourcePostHeap.bank.data(),0x10,static_cast<const char*>("actual authored bank"));Store(sourcePostHeap.bank.data(),0x50,sourcePostHeap.policies.data());
    Store(sourcePostHeap.bank.data(),0x48,sourcePostHeap.resources.data());Store(sourcePostHeap.bank.data(),0x3a,uint16_t(n%17?8:0));
    Store(sourcePostHeap.bank.data(),0,uint8_t(n%11?4:rng()%6));Store(sourcePostHeap.bank.data(),0x43,uint8_t(n%5?3:rng()%6));
    for(size_t i=0;i<8;++i) {sourcePostHeap.policies[i]={uint32_t(i+1),uint16_t(rng()%4),uint16_t(rng()),std::bit_cast<float>(rawFloats[rng()%std::size(rawFloats)]),uint32_t(rng())};}
    const uint32_t id=uint32_t(rng()%12),handle=(uint32_t(sourcePostHeap.slots[1].generation)<<16)|1;
    const uint32_t actualHandle=n%17?handle:0x8001,callFlags=rng();const char* name=names[n%4],*caller=names[(n+1)%3];
    const auto* bank=n%7==0?reinterpret_cast<const std::byte*>(0x1274b991):n%19==0?nullptr:sourcePostHeap.bank.data();
    const uint64_t callback=n%3?uint64_t(&SourceCallback):0,user=uint64_t(rng())<<32|rng();
    flags=rng()%0x1000;extEvent=uint32_t(1+rng()%8);codec=rng();frame=uint64_t(rng());pause=n%3?frame:frame+1;
    for(auto& row:eventPostHeap.nodes)for(auto& b:row)b=uint8_t(rng());eventPostHeap.buckets[0].fill(nullptr);
    for(size_t i=8;i-->0;) {
      auto* row=eventPostHeap.nodes[i].data();const uint32_t event=uint32_t(i+1);
      Store(row,0,vtable.data());Store(row,8,eventPostHeap.buckets[0][event%4]);Store(row,0x10,event);Store(row,0x14,uint32_t(rng()%5));eventPostHeap.buckets[0][event%4]=row;
    }
    eventPostHeap.registries[0].fill(0);eventPostHeap.registries[1].fill(0);
    Store(eventPostHeap.registries[0].data(),0x148,eventPostHeap.buckets[0].data());Store(eventPostHeap.registries[0].data(),0x150,uint32_t(4));
    Store(eventPostHeap.registries[0].data(),0x108,n%3==0?uint32_t(-1):0u);Store(eventPostHeap.registries[0].data(),0x138,int32_t(1));
    Store(eventPostHeap.registries[0].data(),0x140,eventPostHeap.registries[0].data()+0x158);
    AudioCommandState state{uint8_t(n%5?1:0),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    registry=eventPostHeap.registries[0].data();counter=n%23?uint32_t(rng()):UINT32_MAX;manager=eventPostHeap.registries[0].data();
    AudioEventPostContext audio{registry,counter,manager,state};env.state=&state;env.alias=n%13==0;env.replace=n%7==0;
    eventPostEnv.context=&audio;eventPostEnv.node=id>0&&id<=8?eventPostHeap.nodes[id-1].data():nullptr;
    if(uintptr_t(bank)==0x1274b991)eventPostEnv.node=eventPostHeap.nodes[extEvent-1].data();
    eventPostEnv.mutation=rng()%64;eventPostEnv.status=n%5?1:0;eventPostEnv.retryLock=n%7==0;
    postCookieEnv.failAt=n%13==0?1:0;postCookieEnv.mutation=rng()%4;postCookieEnv.status=1;
    SourcePool pool{sourcePostHeap.sources,sourcePostHeap.slots,nullptr,4,{},0,0,{}};
    SourceInstanceContext instances{SourceInstanceManager(nativeManager,0x398),base};
    SourcePostContext runtime{pool,instances,o.exe.ref<SourceInstanceRecord*>(0xc0de388),o.exe.ref<uint32_t>(0xc0de380),
      o.exe.ref<SourcePostCallback*>(0x9f6a600),o.exe.ref<uint64_t*>(0x9f6a608),o.exe.ref<uint32_t>(0x9f6a610),o.exe.ref<uint32_t>(0x9f6a614),
      flags,extEvent,codec,pause,frame,kindNames,o.exe.base+0x2d52560,audio};
    sourcePostEnv.runtime=&runtime;sourcePostEnv.caller=caller;sourcePostEnv.name=name;sourcePostEnv.event=id;sourcePostEnv.handle=actualHandle;
    sourcePostEnv.mutations=rng()%256;sourcePostEnv.externalReady=n%5!=0;sourcePostEnv.delayed=n%3!=0;sourcePostEnv.dialog=n%7==0;
    sourcePostEnv.externalPolicy={sourcePostHeap.resources.data(),uint8_t(1+rng()%3),{},uint32_t(rng()),std::bit_cast<float>(rawFloats[rng()%std::size(rawFloats)]),uint8_t(rng()%4),uint8_t(rng()%2),{}};
    sourcePostTrace=&sourcePostEnv.trace;
    uint16_t instance=0xffff;
    if(n%4==0) {acquire(nativeManager,&sourcePostHeap.sources[1],callFlags,caller);instance=0;}
    else if(n%23==0)Store(nativeManager,0x356,uint16_t(0xffff));
    auto* output=reinterpret_cast<SourceEventResult*>(n%29==0?sourcePostHeap.sources[1].bytes.data()+0x24:sourcePostHeap.output.data());
    const auto before=sourcePostHeap;std::array<uint8_t,0x398> beforeManager;std::memcpy(beforeManager.data(),nativeManager,beforeManager.size());
    const auto beforeEvent=eventPostHeap;const auto beforeCookies=postCookieHeap;const auto beforeRecord=env.record;const auto beforeQueues=env.queues;
    const auto beforeFlags=flags;const auto beforePause=pause;const auto beforeFrame=frame;const auto beforeState=state;
    const uint32_t beforeCallbackCount=runtime.callbackCount;const auto beforeCounter=counter;
    const auto reset=[&](bool native) {
      eventPostEnv.native=env.native=native;eventPostEnv.calls.clear();eventPostEnv.badBoundary=0;eventPostEnv.enters=0;env.calls.clear();
      postCookieEnv.calls.clear();postCookieEnv.allocations=0;postCookieEnv.badBoundary=0;
      sourcePostEnv.calls.clear();sourcePostEnv.trace.clear();sourcePostEnv.badBoundary=0;
      o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    };
    reset(true);post(output,actualHandle,bank,id,name,caller,callback,user,instance,callFlags);
    const auto after=sourcePostHeap;std::array<uint8_t,0x398> afterManager;std::memcpy(afterManager.data(),nativeManager,afterManager.size());
    const auto afterEvent=eventPostHeap;const auto afterCookies=postCookieHeap;const auto afterRecord=env.record;const auto afterQueues=env.queues;
    const auto afterState=state;const auto afterRegistry=registry;const auto afterManagerPointer=manager;const auto afterCounter=counter;
    const auto afterFlags=flags;const auto afterPause=pause;const auto afterFrame=frame;const auto afterCallbackCount=runtime.callbackCount;
    const auto expectedCalls=sourcePostEnv.calls;const auto expectedEventCalls=eventPostEnv.calls;const auto expectedCookieCalls=postCookieEnv.calls;
    const auto expectedTrace=sourcePostEnv.trace;const auto expectedQueues=env.calls;
    const auto nativeBad=sourcePostEnv.badBoundary+eventPostEnv.badBoundary+postCookieEnv.badBoundary;
    sourcePostHeap=before;std::memcpy(nativeManager,beforeManager.data(),beforeManager.size());eventPostHeap=beforeEvent;postCookieHeap=beforeCookies;
    env.record=beforeRecord;env.queues=beforeQueues;flags=beforeFlags;pause=beforePause;frame=beforeFrame;runtime.callbackCount=beforeCallbackCount;
    state=beforeState;registry=eventPostHeap.registries[0].data();manager=eventPostHeap.registries[0].data();counter=beforeCounter;
    reset(false);PostSourceEvent(*output,actualHandle,bank,id,name,caller,callback,user,instance,callFlags,runtime,sourcePostEnv,sourcePostEnv,eventPostEnv,postCookieEnv);
    if(bad<2&&std::memcmp(&sourcePostHeap,&after,sizeof after)) {
      const auto* a=reinterpret_cast<const uint8_t*>(&sourcePostHeap),*b=reinterpret_cast<const uint8_t*>(&after);unsigned shown=0;
      for(size_t i=0;i<sizeof after&&shown<6;++i)if(a[i]!=b[i]){std::printf("  source-post+%zx native%02x port%02x\n",i,b[i],a[i]);++shown;}
    }
    check(std::memcmp(&sourcePostHeap,&after,sizeof after)==0&&std::memcmp(nativeManager,afterManager.data(),afterManager.size())==0,n,"whole source/instance/callback/bank/policy/manager/result guards");
    check(std::memcmp(&eventPostHeap,&afterEvent,sizeof afterEvent)==0&&std::memcmp(&postCookieHeap,&afterCookies,sizeof afterCookies)==0&&env.record==afterRecord&&env.queues==afterQueues,n,"whole native writer/cookie/registry/queue/counter objects");
    check(state.ready==afterState.ready&&state.queue==afterState.queue&&state.pendingWrites==afterState.pendingWrites&&registry==afterRegistry&&manager==afterManagerPointer&&counter==afterCounter&&
      flags==afterFlags&&pause==afterPause&&frame==afterFrame&&runtime.callbackCount==afterCallbackCount,n,"live globals/registry/queue/count/result state");
    check(sourcePostEnv.calls==expectedCalls&&eventPostEnv.calls==expectedEventCalls&&postCookieEnv.calls==expectedCookieCalls&&env.calls==expectedQueues&&sourcePostEnv.trace==expectedTrace&&
      nativeBad==0&&sourcePostEnv.badBoundary==0&&eventPostEnv.badBoundary==0&&postCookieEnv.badBoundary==0,n,"all ordered native service arguments/snapshots/callback boundaries");
    if(output->status==0&&output->token<16)consumerChecks+=CheckConsumer(o,runtime,output->token,n,consumerRng,bad,consumerLoops);
    else if(output->status==2)delayedChecks+=CheckDelayed(o,runtime,n,delayRng,bad,delayWaits,delayErrors,delayPosts,delayPauses);
    success+=output->status==0;delays+=output->status==2;suppressed+=output->status==3;external+=uintptr_t(bank)==0x1274b991;preallocated+=instance!=0xffff;
    for(const auto& call:expectedCalls) {callbacks+=call.data[0]==46;positions+=call.data[0]==52;}
  }
  simd::setcsr(csr);sourcePostTrace=nullptr;
  check(success>1000&&delays>1000&&suppressed>1000&&callbacks>1000&&positions>1000&&external>5000&&preallocated==15000,0,"source post lifecycle branch coverage");
  std::printf("source-post:60000 retained entries/%zu successes/%zu delays/%zu suppressed/%zu earlycallbacks/%zu positions/%zu external/%zu preallocated/%zu added checks/%zu mismatches\n",
    success,delays,suppressed,callbacks,positions,external,preallocated,checks,bad);
  check(consumerChecks>4000&&consumerLoops>500,0,"consumer retained successful release/reload coverage");
  std::printf("source-callback-consumer:%zu retained successful lifetimes/%zu looping/mock+actual queues/%zu composed checks/%zu mismatches\n",consumerChecks/8,consumerLoops,consumerChecks,bad);
  check(delayedChecks>1000&&delayWaits>100&&delayErrors>100&&delayPosts>100&&delayPauses>20,0,"delayed retained ready/error/rotation/pause coverage");
  std::printf("source-delayed-consumer:%zu retained two-step lifetimes/%zu waits/%zu errors/%zu ready/%zu pauses/%zu composed checks/%zu mismatches\n",
              delayedChecks/4,delayWaits,delayErrors,delayPosts,delayPauses,delayedChecks,bad);
  totalChecks+=checks+consumerChecks+delayedChecks;return bad;
}

size_t SourceActions(ts::Oracle& o,size_t& totalChecks) {
  using namespace msm2::audio;
  //Restore the unchanged source-control parent; instance search/external query/roundf/action writer stay original.
  o.exe.ref<std::array<uint8_t,12>>(0x2d50640)=sourceControlOriginal;
  o.exe.set_import("api-ms-win-crt-math-l1-1-0.dll!roundf",o.crt<const void*>("roundf"));
  const auto control=o.fn<MSABI bool (*)(uint32_t,uint32_t,const char*,const char*,uint32_t,float,uint16_t)>(0x2d50640);
  const auto find=o.fn<MSABI SourceInstanceRecord* (*)(uint8_t*,const SourceRecord*,uint16_t)>(0x2d4d980);
  auto* nativeManager=reinterpret_cast<uint8_t*>(o.exe.base+0xc0de040);
  auto& base=o.exe.ref<const SourceRecord*>(0xc0de078);
  auto& registry=o.exe.ref<uint8_t*>(0xc2e9cc8);auto& counter=o.exe.ref<uint32_t>(0xc2e9c58);
  auto& manager=o.exe.ref<const void*>(0xc2e9cd8);auto& lookup=o.exe.ref<const std::byte*>(0x9f740e8);
  auto& externalEvent=o.exe.ref<uint32_t>(0x9f6aae8);
  const auto* names=reinterpret_cast<const char* const*>(o.exe.base+0x9f73fa0);
  const char* eventNames[]={"Peter effort","Miles effort","",nullptr};
  constexpr uint16_t targets[]={1,3,7,5,0xffff};
  constexpr uint32_t rawTimes[]={0,1,0x80000000,0x3f800000,0xbf800000,0x3a03126f,0xba03126f,
    0x3ac49ba6,0xbac49ba6,0x7f7fffff,0x7f800000,0xff800000,0x7fc163a1,0x7fa263b1};
  constexpr int rounding[]={FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO};
  std::mt19937 rng(0x2d50640);size_t checks=0,bad=0,writes=0,missingNames=0,missingSources=0,
    missingInstances=0,failures=0,external=0,specific=0,empty=0,lookupGates=0,aliases=0;
  const auto check=[&](bool good,unsigned n,const char* what) {++checks;if(!good&&bad++<12)std::printf("source-action case%u %s differs\n",n,what);};
  const uint32_t csr=simd::getcsr();sourceActionActive=true;sourcePostTrace=&sourceActionEnv.trace;
  for(unsigned n=0;n<120000;++n) {
    simd::setcsr(n&1?0x9fc0:0x1f80);std::fesetround(rounding[(n/2)%4]);
    auto* heap=reinterpret_cast<uint8_t*>(&sourcePostHeap);for(size_t i=0;i<sizeof sourcePostHeap;++i)heap[i]=uint8_t(rng());
    for(auto& b:sourceActionHeap.lookup)b=uint8_t(rng());for(auto& row:sourceActionHeap.rows)for(auto& b:row)b=uint8_t(rng());
    std::memset(nativeManager,0,0x398);
    for(size_t i=0;i<4;++i) {
      sourcePostHeap.slots[i].source=&sourcePostHeap.sources[i];sourcePostHeap.slots[i].generation=uint16_t(i+1);
      Store(sourcePostHeap.sources[i].bytes.data(),0x6c,uint16_t(0xffff));
    }
    Store(nativeManager,0x34,uint32_t(4));Store(nativeManager,0x38,sourcePostHeap.sources.data());
    Store(nativeManager,0x40,sourcePostHeap.slots.data());Store(nativeManager,0x340,uint32_t(16));
    Store(nativeManager,0x348,sourcePostHeap.instances.data());
    Store(sourcePostHeap.sources[1].bytes.data(),0x6c,uint16_t(n%13?3:0xffff));
    Store(sourcePostHeap.instances[3].bytes.data(),0x1e,uint16_t(1));
    Store(sourcePostHeap.instances[1].bytes.data(),0x1e,uint16_t(7));
    Store(sourcePostHeap.instances[7].bytes.data(),0x1e,uint16_t(0xffff));
    uint16_t instance=targets[rng()%std::size(targets)];
    if(n%29==0) {Store(sourcePostHeap.sources[1].bytes.data(),0x6c,uint16_t(17));instance=17;}
    SourceInstanceContext instances{SourceInstanceManager(nativeManager,0x398),base};
    const auto* query=n%17?&sourcePostHeap.sources[1]:nullptr;
    check(find(nativeManager,query,instance)==FindSourceInstance(instances,query,instance),n,"unchanged native bounded instance-chain query");
    const uint32_t event=rng()%11,type=n%3;
    const char* name=eventNames[n%4],*caller=eventNames[(n+1)%3];
    const float time=std::bit_cast<float>(n%2?rawTimes[rng()%std::size(rawTimes)]:uint32_t(rng()));
    const uint32_t handle=n%19==0?0x8001:n%23==0?0x30001:0x20001;
    for(size_t i=0;i<8;++i)sourceActionHeap.keys[i]=uint32_t(n%5?i+1:i/2+1);
    Store(sourceActionHeap.lookup.data(),0,uint8_t(n%7?4:3));
    Store(sourceActionHeap.lookup.data(),0x30,sourceActionHeap.keys.data());
    Store(sourceActionHeap.lookup.data(),0x40,sourceActionHeap.rows.data());Store(sourceActionHeap.lookup.data(),0x48,uint32_t(n%9));
    lookup=n%11?reinterpret_cast<const std::byte*>(sourceActionHeap.lookup.data()):nullptr;externalEvent=uint32_t(1+rng()%8);
    for(auto& b:env.record)b=uint8_t(rng());for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    for(auto& row:eventPostHeap.nodes)for(auto& b:row)b=uint8_t(rng());eventPostHeap.buckets[0].fill(nullptr);
    for(size_t i=8;i-->0;) {
      auto* row=eventPostHeap.nodes[i].data();const uint32_t id=uint32_t(i+1);
      Store(row,8,eventPostHeap.buckets[0][id%4]);Store(row,0x10,id);Store(row,0x14,uint32_t(rng()%5));eventPostHeap.buckets[0][id%4]=row;
    }
    eventPostHeap.registries[0].fill(0);eventPostHeap.registries[1].fill(0);
    Store(eventPostHeap.registries[0].data(),0x148,eventPostHeap.buckets[0].data());Store(eventPostHeap.registries[0].data(),0x150,uint32_t(4));
    Store(eventPostHeap.registries[0].data(),0x108,n%3==0?uint32_t(-1):0u);Store(eventPostHeap.registries[0].data(),0x138,int32_t(1));
    Store(eventPostHeap.registries[0].data(),0x140,eventPostHeap.registries[0].data()+0x158);
    AudioCommandState state{uint8_t(n%5?1:0),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    registry=eventPostHeap.registries[0].data();counter=rng();manager=eventPostHeap.registries[0].data();
    AudioEventPostContext audio{registry,counter,manager,state};eventPostEnv.context=&audio;eventPostEnv.node=eventPostHeap.nodes[0].data();
    eventPostEnv.mutation=rng()%8;eventPostEnv.retryLock=n%7==0;env.state=&state;env.alias=n%13==0;env.replace=n%7==0;
    SourcePool pool{sourcePostHeap.sources,sourcePostHeap.slots,nullptr,4,{},0,0,{}};
    SourceActionContext context{pool,instances,lookup,externalEvent,{names,3},registry,state};
    sourceActionEnv.context=&context;sourceActionEnv.commands=&state;sourceActionEnv.manager=nativeManager;sourceActionEnv.mutation=rng()%8;
    const auto before=sourcePostHeap;std::array<uint8_t,0x398> beforeManager;std::memcpy(beforeManager.data(),nativeManager,beforeManager.size());
    const auto beforeAction=sourceActionHeap;const auto beforeEvent=eventPostHeap;const auto beforeRecord=env.record;const auto beforeQueues=env.queues;
    const auto beforeState=state;const auto beforeExternal=externalEvent;const auto beforeLookup=lookup;const auto beforeCounter=counter;
    const auto reset=[&](bool native) {
      sourceActionEnv.native=eventPostEnv.native=env.native=native;sourceActionEnv.calls.clear();sourceActionEnv.trace.clear();
      eventPostEnv.calls.clear();eventPostEnv.badBoundary=0;eventPostEnv.enters=0;env.calls.clear();
      o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    };
    reset(true);const bool expected=control(handle,event,name,caller,type,time,instance);
    const auto after=sourcePostHeap;std::array<uint8_t,0x398> afterManager;std::memcpy(afterManager.data(),nativeManager,afterManager.size());
    const auto afterAction=sourceActionHeap;const auto afterEvent=eventPostHeap;const auto afterRecord=env.record;const auto afterQueues=env.queues;
    const auto afterState=state;const auto afterRegistry=registry;const auto afterManagerPointer=manager;const auto afterCounter=counter;
    const auto afterExternal=externalEvent;const auto afterLookup=lookup;const auto calls=sourceActionEnv.calls;const auto eventCalls=eventPostEnv.calls;
    const auto queueCalls=env.calls;const auto trace=sourceActionEnv.trace;const auto nativeBad=eventPostEnv.badBoundary;
    sourcePostHeap=before;std::memcpy(nativeManager,beforeManager.data(),beforeManager.size());sourceActionHeap=beforeAction;
    eventPostHeap=beforeEvent;env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;externalEvent=beforeExternal;lookup=beforeLookup;counter=beforeCounter;
    registry=eventPostHeap.registries[0].data();manager=eventPostHeap.registries[0].data();
    reset(false);const bool actual=ControlSourceEvent(handle,event,name,caller,type,time,instance,context,sourceActionEnv,eventPostEnv);
    if(bad<3&&env.record!=afterRecord) {
      std::printf("  action duration=%08x rounding=%u FTZ=%u instance=%u\n",std::bit_cast<uint32_t>(time),(n/2)%4,n&1,instance);
      for(size_t i=0;i<env.record.size();++i)if(env.record[i]!=afterRecord[i])
        std::printf("  action record+%zx native%02x port%02x\n",i,afterRecord[i],env.record[i]);
    }
    check(expected==actual,n,"source control boolean status");
    check(std::memcmp(&sourcePostHeap,&after,sizeof after)==0&&std::memcmp(nativeManager,afterManager.data(),afterManager.size())==0&&
      std::memcmp(&sourceActionHeap,&afterAction,sizeof afterAction)==0&&std::memcmp(&eventPostHeap,&afterEvent,sizeof afterEvent)==0&&
      env.record==afterRecord&&env.queues==afterQueues,n,"whole source/instance/metadata/registry/command guards and raw milliseconds");
    check(state.ready==afterState.ready&&state.queue==afterState.queue&&state.pendingWrites==afterState.pendingWrites&&registry==afterRegistry&&
      manager==afterManagerPointer&&counter==afterCounter&&externalEvent==afterExternal&&lookup==afterLookup,n,"actual live globals/counter/queue references");
    check(calls==sourceActionEnv.calls&&eventCalls==eventPostEnv.calls&&queueCalls==env.calls&&trace==sourceActionEnv.trace&&
      nativeBad==0&&eventPostEnv.badBoundary==0,n,"ordered diagnostics/locks/reservation snapshots and arguments");
    writes+=!queueCalls.empty();missingInstances+=calls.empty();empty+=name&&!*name;lookupGates+=!beforeLookup||beforeAction.lookup[0]!=4;
    aliases+=!queueCalls.empty()&&env.alias;
    for(const auto& call:calls) {missingNames+=call.data[0]==0x37a;missingSources+=call.data[0]==0x385;failures+=call.data[0]==0x3b2;}
    if(!queueCalls.empty()) {
      const uint8_t* record=env.reserved;
      external+=Load<uint32_t>(record,0x14)!=event;specific+=Load<uint32_t>(record,0x24)!=0;
    }
  }
  std::fesetround(FE_TONEAREST);simd::setcsr(csr);sourceActionActive=false;sourcePostTrace=nullptr;
  o.exe.patch_jump(0x2d50640,(const void*)&SourcePause);
  check(writes>10000&&missingNames==30000&&missingSources>5000&&missingInstances>5000&&failures>5000&&
    external>5000&&specific>3000&&empty==30000&&lookupGates>10000&&aliases>500,0,"pause/resume/stop/external/specific/missing/raw-time branch coverage");
  std::printf("source-action:120000 entries/%zu writes/%zu nullnames/%zu invalidsources/%zu missinginstances/%zu Wwisefails/%zu externalevents/%zu specificplaying/%zu empty/%zu lookupgates/%zu recordaliases/%zu added checks/%zu mismatches\n",
    writes,missingNames,missingSources,missingInstances,failures,external,specific,empty,lookupGates,aliases,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) PlayingHeap {
  std::array<uint8_t,16> head;
  std::array<uint8_t,0x40> manager;
  std::array<uint8_t,36> record;
  std::array<std::array<uint8_t,128>,32> rows;
  std::array<std::array<uint8_t*,193>,3> buckets;
  std::array<uint8_t,16> cookie,tail;
} playingHeap;
struct PlayingEnv : AudioPlayingRegistryEnv {
  uint32_t mutation=0;bool failRow=false,failBuckets=false,aliasBuckets=false;
  size_t badBoundary=0;
  std::vector<std::array<uint64_t,5>> calls;
  void Log(uint32_t kind,const void* object,uint64_t bytes=0) {
    if(sourcePostTrace)sourcePostTrace->push_back({4,kind});
    calls.push_back({kind,uint64_t(object),bytes,Hash({reinterpret_cast<const uint8_t*>(&playingHeap),sizeof playingHeap}),0});
  }
  void EnterPlaying(const void* critical) override {
    badBoundary+=critical!=playingHeap.manager.data()+0x18;Log(0,critical);
    if(mutation&1)Store(playingHeap.manager.data(),0x10,Load<uint32_t>(playingHeap.manager.data(),8)+1);
  }
  void LeavePlaying(const void* critical) override {badBoundary+=critical!=playingHeap.manager.data()+0x18;Log(1,critical);}
  uint8_t* AllocatePlaying(uint32_t bytes) override {
    badBoundary+=bytes!=0x70;Log(2,nullptr,bytes);
    if(mutation&2)Store(playingHeap.manager.data(),0x10,uint32_t(0));
    return failRow?nullptr:playingHeap.rows[0].data()+8;
  }
  uint8_t* AllocateBuckets(uint64_t bytes) override {
    Log(3,nullptr,bytes);
    if(mutation&4)Store(playingHeap.manager.data(),0,playingHeap.buckets[2].data());
    return failBuckets||bytes>sizeof playingHeap.buckets[0]?nullptr:
      reinterpret_cast<uint8_t*>(playingHeap.buckets[aliasBuckets?0:1].data());
  }
  void FreePlaying(uint8_t* object) override {
    bool bound=false;for(auto& buckets:playingHeap.buckets)bound|=object==reinterpret_cast<uint8_t*>(buckets.data());
    badBoundary+=!bound;Log(4,object);object[sizeof(playingHeap.buckets[0])-1]^=0x71;
    if(mutation&8)Store(playingHeap.manager.data(),0x10,Load<uint32_t>(playingHeap.manager.data(),0x10)^1);
  }
} playingEnv;
uint8_t* ActualPlayingManager() {return playingTokenComposition?ActualLifetimeManager():playingHeap.manager.data();}
uint32_t RegisterCheckedPlaying(const void* manager,std::span<uint8_t,36> data,uint64_t callback,uint64_t user,uint32_t flags,uint32_t event) {
  if(playingTokenComposition)return RegisterLifetimePlaying(manager,data,callback,user,flags,event);
  playingEnv.badBoundary+=manager!=ActualPlayingManager();
  return RegisterAudioPlayingRecord(AudioPlayingRegistry(static_cast<uint8_t*>(const_cast<void*>(manager)),0x40),data,callback,user,flags,event,playingEnv);
}
MSABI void PlayingEnter(const void* critical) {playingEnv.EnterPlaying(critical);}
MSABI void PlayingLeave(const void* critical) {playingEnv.LeavePlaying(critical);}
MSABI uint8_t* PlayingAllocate(uint32_t pool,uint32_t bytes) {playingEnv.badBoundary+=pool!=0;return playingEnv.AllocatePlaying(bytes);}
MSABI uint8_t* PlayingAllocateBuckets(uint32_t pool,uint32_t flags,uint64_t bytes) {
  playingEnv.badBoundary+=pool||flags;return playingEnv.AllocateBuckets(bytes);
}
MSABI void PlayingFree(uint32_t pool,uint8_t* object) {playingEnv.badBoundary+=pool!=0;playingEnv.FreePlaying(object);}
size_t PlayingRegistries(ts::Oracle& o,size_t& totalChecks) {
  //Original core+wrapper+growth remain intact, only required heap/critical services controlled.
  o.exe.set_import("kernel32.dll!EnterCriticalSection",reinterpret_cast<const void*>(&PlayingEnter));
  o.exe.set_import("kernel32.dll!LeaveCriticalSection",reinterpret_cast<const void*>(&PlayingLeave));
  o.exe.patch_jump(0x4cec980,(const void*)&PlayingAllocate);o.exe.patch_jump(0x4cec990,(const void*)&PlayingAllocateBuckets);
  o.exe.patch_jump(0x4cec920,(const void*)&PlayingFree);
  const auto core=o.fn<MSABI uint32_t (*)(uint8_t*,uint32_t,uint64_t,const uint8_t*,uint64_t,uint64_t,uint32_t,uint32_t)>(0x4d73130);
  const auto wrapper=o.fn<MSABI uint32_t (*)(uint8_t*,const uint8_t*,uint64_t,uint64_t,uint32_t,uint32_t)>(0x4d730f0);
  const auto grow=o.fn<MSABI uint32_t (*)(uint8_t*,uint32_t)>(0x4d74860);
  o.exe.ref<std::array<uint8_t,12>>(0x4d730f0)=playingRegisterOriginal;
  constexpr uint32_t sizes[]={0,1,28,29,52,53,96,97,192,193,388,389,768,769,1542,1543,3078,3079,
    6150,6151,12288,12289,24592,24593,49156,49157,98316,98317,196612,196613,393240,393241,
    786432,786433,1572868,1572869,3145738,3145739,6291468,6291469,12582916,12582917,
    25165842,25165843,50331652,50331653,100663318,100663319,201326610,201326611,
    402653188,402653189,805306456,805306457,1610612740,1610612741,UINT32_MAX};
  constexpr int rounding[]={FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO};
  std::mt19937 rng(0x4d73130);size_t checks=0,bad=0,registered=0,rowFailures=0,growths=0,growFailures=0,
    rehashRows=0,aliasedInputs=0,cookies=0,nullCallbacks=0,wrappedCookies=0,unlinked=0,restored=0;
  const auto check=[&](bool good,unsigned n,const char* what) {++checks;if(!good&&bad++<12)std::printf("playing-registry case%u %s differs\n",n,what);};
  const uint32_t csr=simd::getcsr();
  for(unsigned n=0;n<100000;++n) {
    simd::setcsr(n&1?0x9fc0:0x1f80);std::fesetround(rounding[(n/2)%4]);
    auto* bytes=reinterpret_cast<uint8_t*>(&playingHeap);for(size_t i=0;i<sizeof playingHeap;++i)bytes[i]=uint8_t(rng());
    for(auto& buckets:playingHeap.buckets)buckets.fill(nullptr);
    const uint32_t count=n%7==0?0:n%3==0?29:53;
    Store(playingHeap.manager.data(),0,playingHeap.buckets[0].data());Store(playingHeap.manager.data(),8,count);
    Store(playingHeap.manager.data(),0xc,uint32_t(rng()));Store(playingHeap.manager.data(),0x10,n%11?uint32_t(rng()%64):UINT32_MAX);
    for(size_t i=1;i<=16;++i) {
      auto* row=playingHeap.rows[i].data()+8;const uint32_t id=rng()%128;
      Store(row,0x4c,id);Store(row,0x68,count?playingHeap.buckets[0][id%count]:nullptr);
      if(count)playingHeap.buckets[0][id%count]=row;
    }
    const uint32_t reference=n%13?uint32_t(rng()):UINT32_MAX;Store(playingHeap.cookie.data(),0,reference);
    const bool alias=n%17==0;const auto* record=alias?playingHeap.rows[0].data()+8:playingHeap.record.data();
    Store(playingHeap.record.data(),0x10,n%5?playingHeap.cookie.data():static_cast<uint8_t*>(nullptr));
    const uint64_t key=Load<uint64_t>(record,0);const uint32_t playing=Load<uint32_t>(record,8),flags=rng(),event=rng();
    const uint64_t callback=n%3?uint64_t(rng())<<32|rng():0,user=uint64_t(rng())<<32|rng();
    playingEnv.mutation=rng()%16;playingEnv.failRow=n%5==0;playingEnv.failBuckets=n%7==0;playingEnv.aliasBuckets=n%19==0;
    playingEnv.calls.clear();playingEnv.badBoundary=0;const auto before=playingHeap;
    const uint32_t expected=n&1?wrapper(playingHeap.manager.data(),record,callback,user,flags,event):
      core(playingHeap.manager.data(),playing,key,record+16,callback,user,flags,event);
    const auto after=playingHeap;const auto calls=playingEnv.calls;const auto nativeBad=playingEnv.badBoundary;
    playingHeap=before;playingEnv.calls.clear();playingEnv.badBoundary=0;
    const uint32_t actual=n&1?RegisterAudioPlayingRecord(AudioPlayingRegistry(playingHeap.manager),std::span<const uint8_t,36>(record,36),callback,user,flags,event,playingEnv):
      RegisterAudioPlaying(AudioPlayingRegistry(playingHeap.manager),playing,key,std::span<const uint8_t,20>(record+16,20),callback,user,flags,event,playingEnv);
    check(expected==actual,n,"original core/wrapper status");
    check(std::memcmp(&playingHeap,&after,sizeof after)==0,n,"whole registry/112B rows/cookie/rehash/storage/input guards");
    check(calls==playingEnv.calls&&nativeBad==0&&playingEnv.badBoundary==0,n,"ordered actual heap/critical-section arguments and snapshots");
    registered+=expected==1;rowFailures+=expected==0x34;aliasedInputs+=alias;nullCallbacks+=callback==0;
    cookies+=Load<uint32_t>(after.cookie.data(),0)!=reference;wrappedCookies+=reference==UINT32_MAX&&Load<uint32_t>(after.cookie.data(),0)==0;
    for(const auto& call:calls) {growths+=call[0]==3;rehashRows+=call[0]==3&&count?16:0;}
    unlinked+=expected==1&&Load<uint32_t>(after.manager.data(),8)==0;
    //Independent complete-growth calls cover every boundary of the native27-entry table and failure restoration.
    playingHeap=before;playingEnv.calls.clear();playingEnv.badBoundary=0;
    const uint32_t minimum=sizes[n%std::size(sizes)];const auto growthBefore=playingHeap;
    const uint32_t expectedGrow=grow(playingHeap.manager.data(),minimum);const auto growthAfter=playingHeap;
    const auto growthCalls=playingEnv.calls;const auto growthBad=playingEnv.badBoundary;
    playingHeap=growthBefore;playingEnv.calls.clear();playingEnv.badBoundary=0;
    const uint32_t actualGrow=GrowAudioPlayingRegistry(AudioPlayingRegistry(playingHeap.manager),minimum,playingEnv);
    check(expectedGrow==actualGrow&&std::memcmp(&playingHeap,&growthAfter,sizeof growthAfter)==0,n,"full27-size growth/rehash/failure restoration");
    check(growthCalls==playingEnv.calls&&growthBad==0&&playingEnv.badBoundary==0,n,"growth ordered allocation/free/live-manager snapshots");
    growFailures+=expectedGrow==2;restored+=expectedGrow==2&&Load<uint8_t*>(playingHeap.manager.data(),0)==Load<uint8_t*>(growthBefore.manager.data(),0);
  }
  std::fesetround(FE_TONEAREST);simd::setcsr(csr);
  check(registered==80000&&rowFailures==20000&&growths>10000&&growFailures>50000&&rehashRows>10000&&aliasedInputs>5000&&
    cookies>10000&&nullCallbacks>30000&&wrappedCookies>1000&&unlinked>1000&&restored>50000,0,"retained registry/growth/alias/cookie/callback/failure branches");
  std::printf("playing-registry:100000 core+wrapper/100000 growth/%zu registered/%zu allocationfails/%zu growths/%zu growfails/%zu existing rehashrows/%zu inputaliases/%zu cookies/%zu nullcallbacks/%zu cookiewraps/%zu unlinked/%zu restored/%zu added checks/%zu mismatches\n",
    registered,rowFailures,growths,growFailures,rehashRows,aliasedInputs,cookies,nullCallbacks,wrappedCookies,unlinked,restored,checks,bad);
  totalChecks+=checks;return bad;
}

size_t PlayingPosts(ts::Oracle& o,size_t& totalChecks) {
  //Original Post->Register->Grow composition, without controlled numeric registration results.
  o.exe.set_import("kernel32.dll!EnterCriticalSection",reinterpret_cast<const void*>(&EventEnter));
  o.exe.set_import("kernel32.dll!LeaveCriticalSection",reinterpret_cast<const void*>(&EventLeave));
  o.exe.ref<std::array<uint8_t,12>>(0x4d730f0)=playingRegisterOriginal;
  const auto post=o.fn<MSABI uint32_t (*)(uint32_t,uint64_t,uint32_t,uint64_t,uint64_t,const std::array<uint8_t,20>*,uint32_t)>(0x4d5d700);
  auto& registry=o.exe.ref<uint8_t*>(0xc2e9cc8);auto& counter=o.exe.ref<uint32_t>(0xc2e9c58);auto& manager=o.exe.ref<const void*>(0xc2e9cd8);
  std::array<void*,4> vtable{};vtable[3]=reinterpret_cast<void*>(&EventDestroy);
  std::mt19937 rng(0x4d730f0);size_t checks=0,bad=0,registrations=0,rowFails=0,growths=0,cookies=0,wrapped=0,aliases=0;
  const auto check=[&](bool good,unsigned n,const char* what) {++checks;if(!good&&bad++<12)std::printf("playing-post case%u %s differs\n",n,what);};
  std::vector<std::array<uint64_t,2>> trace;playingComposition=true;sourcePostTrace=&trace;
  for(unsigned n=0;n<50000;++n) {
    auto* bytes=reinterpret_cast<uint8_t*>(&playingHeap);for(size_t i=0;i<sizeof playingHeap;++i)bytes[i]=uint8_t(rng());
    for(auto& buckets:playingHeap.buckets)buckets.fill(nullptr);
    Store(playingHeap.manager.data(),0,playingHeap.buckets[0].data());Store(playingHeap.manager.data(),8,uint32_t(n%3?29:0));
    Store(playingHeap.manager.data(),0xc,uint32_t(29));Store(playingHeap.manager.data(),0x10,uint32_t(rng()%40));
    Store(playingHeap.cookie.data(),0,n%23?uint32_t(rng()):UINT32_MAX);
    playingEnv.failRow=n%7==0;playingEnv.failBuckets=n%13==0;playingEnv.aliasBuckets=n%19==0;playingEnv.mutation=rng()%16;
    for(auto& row:eventPostHeap.nodes)for(auto& b:row)b=uint8_t(rng());eventPostHeap.buckets[0].fill(nullptr);
    for(size_t i=8;i-->0;) {
      auto* row=eventPostHeap.nodes[i].data();const uint32_t id=uint32_t(i+1);
      Store(row,0,vtable.data());Store(row,8,eventPostHeap.buckets[0][id%4]);Store(row,0x10,id);Store(row,0x14,uint32_t(rng()%5));eventPostHeap.buckets[0][id%4]=row;
    }
    eventPostHeap.registries[0].fill(0);eventPostHeap.registries[1].fill(0);
    Store(eventPostHeap.registries[0].data(),0x148,eventPostHeap.buckets[0].data());Store(eventPostHeap.registries[0].data(),0x150,uint32_t(4));
    Store(eventPostHeap.registries[0].data(),0x108,n%3==0?uint32_t(-1):0u);Store(eventPostHeap.registries[0].data(),0x138,int32_t(1));
    Store(eventPostHeap.registries[0].data(),0x140,eventPostHeap.registries[0].data()+0x158);
    for(auto& b:env.record)b=uint8_t(rng());for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    const uint32_t event=rng()%11,flags=rng(),scope=rng();const uint64_t key=uint64_t(rng())<<32|rng();
    const uint64_t callback=n%3?uint64_t(rng())<<32|rng():0,user=uint64_t(rng())<<32|rng();
    for(auto& b:eventPostHeap.external)b=uint8_t(rng());Store(eventPostHeap.external.data(),0,n%5?playingHeap.cookie.data():static_cast<uint8_t*>(nullptr));
    const auto* external=n%7?&eventPostHeap.external:nullptr;
    AudioCommandState state{uint8_t(n%5?1:0),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    registry=eventPostHeap.registries[0].data();counter=n%23?uint32_t(rng()):UINT32_MAX;manager=eventPostHeap.registries[1].data();
    AudioEventPostContext context{registry,counter,manager,state};eventPostEnv.context=&context;eventPostEnv.node=event&&event<=8?eventPostHeap.nodes[event-1].data():nullptr;
    eventPostEnv.mutation=rng()%8;eventPostEnv.retryLock=n%7==0;env.state=&state;env.replace=n%7==0;env.alias=n%13==0;
    const auto before=playingHeap;const auto beforeEvent=eventPostHeap;const auto beforeRecord=env.record;const auto beforeQueues=env.queues;
    const auto beforeState=state;const auto beforeCounter=counter;
    const auto reset=[&](bool native) {
      eventPostEnv.native=env.native=native;eventPostEnv.calls.clear();eventPostEnv.enters=0;eventPostEnv.badBoundary=0;
      playingEnv.calls.clear();playingEnv.badBoundary=0;env.calls.clear();trace.clear();
      o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    };
    reset(true);const uint32_t expected=post(event,key,flags,callback,user,external,scope);
    const auto after=playingHeap;const auto afterEvent=eventPostHeap;const auto afterRecord=env.record;const auto afterQueues=env.queues;
    const auto afterState=state;const auto afterRegistry=registry;const auto afterCounter=counter;const auto afterManager=manager;
    const auto calls=playingEnv.calls;const auto eventCalls=eventPostEnv.calls;const auto queueCalls=env.calls;const auto order=trace;
    const auto nativeBad=playingEnv.badBoundary+eventPostEnv.badBoundary;
    playingHeap=before;eventPostHeap=beforeEvent;env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;counter=beforeCounter;
    registry=eventPostHeap.registries[0].data();manager=eventPostHeap.registries[1].data();
    reset(false);const uint32_t actual=QueueAudioEvent(context,event,key,flags,callback,user,external,scope,eventPostEnv);
    check(expected==actual,n,"native playing ID including zero wrap/failure");
    check(std::memcmp(&playingHeap,&after,sizeof after)==0&&std::memcmp(&eventPostHeap,&afterEvent,sizeof afterEvent)==0&&
      env.record==afterRecord&&env.queues==afterQueues,n,"whole registry/playing rows/external cookies/command guards");
    check(state.ready==afterState.ready&&state.queue==afterState.queue&&state.pendingWrites==afterState.pendingWrites&&
      registry==afterRegistry&&counter==afterCounter&&manager==afterManager,n,"live queue/counter/actual manager reread");
    check(calls==playingEnv.calls&&eventCalls==eventPostEnv.calls&&queueCalls==env.calls&&order==trace&&nativeBad==0&&
      playingEnv.badBoundary==0&&eventPostEnv.badBoundary==0,n,"composed original lock/heap/reserve/free/destructor order");
    registrations+=!calls.empty();rowFails+=!calls.empty()&&playingEnv.failRow;
    for(const auto& call:calls)growths+=call[0]==3;
    cookies+=Load<uint32_t>(before.cookie.data(),0)!=Load<uint32_t>(after.cookie.data(),0);
    wrapped+=!calls.empty()&&beforeCounter==UINT32_MAX;aliases+=!queueCalls.empty()&&env.alias;
  }
  playingComposition=false;sourcePostTrace=nullptr;
  check(registrations>20000&&rowFails>2000&&growths>5000&&cookies>10000&&wrapped>500&&aliases>1000,0,"actual registration/growth/cookie/failure/wrap composition coverage");
  std::printf("playing-post:50000 composed parents/%zu actualregistrations/%zu allocationfails/%zu growths/%zu cookies/%zu zero-ID wraps/%zu recordaliases/%zu added checks/%zu mismatches\n",
    registrations,rowFails,growths,cookies,wrapped,aliases,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) PlayingLifetimeHeap {
  std::array<uint8_t,0x48> manager;
  std::array<std::array<uint8_t,128>,3> rows;
  std::array<uint8_t*,7> buckets;
  std::array<uint64_t,8> observers;
  std::array<uint8_t,32> pending;
  std::array<std::array<uint8_t,112>,2> voices;
  std::array<uint8_t,72> cookie;
  std::array<std::array<uint8_t,16>,2> filenames,voiceManagers,observerManagers,events;
  std::array<uint8_t,16> guard;
} playingLifetimeHeap;
struct PlayingLifetimeEnv : AudioPlayingLifetimeEnv,ExternalAudioCookieEnv {
  uint32_t mutation=0;size_t badBoundary=0;unsigned removed=0;bool failAllocation=false;
  std::vector<std::array<uint64_t,10>> calls;
  uint8_t* Row() {return playingLifetimeHeap.rows[0].data()+8;}
  void Log(uint32_t kind,const void* object,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint64_t d=0,uint64_t e=0) {
    if(sourcePostTrace)sourcePostTrace->push_back({5,kind});
    auto& o=ts::Oracle::get();calls.push_back({kind,uint64_t(object),a,b,c,d,e,
      Hash({reinterpret_cast<const uint8_t*>(&playingLifetimeHeap),sizeof playingLifetimeHeap}),
      uint64_t(o.exe.ref<const void*>(0xc2e9cb0)),uint64_t(o.exe.ref<const void*>(0xc2e9cd0))});
  }
  void EnterPlaying(const void* critical) override {badBoundary+=critical!=playingLifetimeHeap.manager.data()+0x18;Log(0,critical);}
  void LeavePlaying(const void* critical) override {badBoundary+=critical!=playingLifetimeHeap.manager.data()+0x18;Log(1,critical);}
  uint8_t* AllocatePlaying(uint32_t bytes) override {
    if(!playingTokenComposition)std::abort();badBoundary+=bytes!=112;Log(10,nullptr,bytes);
    return failAllocation?nullptr:Row();
  }
  uint8_t* AllocateBuckets(uint64_t) override {std::abort();}
  uint8_t* Allocate(uint32_t) override {std::abort();}
  uint32_t InspectMemory(const uint8_t*,uint32_t) override {std::abort();}
  void FreePlaying(uint8_t* object) override {FreeStorage(0,object);}
  void FreeVoiceContext(uint8_t* object) override {FreeStorage(4,object);}
  void Free(uint8_t* object) override {FreeStorage(0,object);}
  void FreeStorage(uint32_t pool,uint8_t* object) {
    Log(2,object,pool);bool bound=false;
    for(auto& voice:playingLifetimeHeap.voices)bound|=pool==4&&object==voice.data();
    bound|=pool==0&&(object==Row()||object==playingLifetimeHeap.pending.data()||object==playingLifetimeHeap.cookie.data()||
      object==reinterpret_cast<uint8_t*>(playingLifetimeHeap.observers.data()));
    for(auto& name:playingLifetimeHeap.filenames)bound|=pool==0&&object==name.data();badBoundary+=!bound;
    object[0]^=0x35;
    if(object==playingLifetimeHeap.pending.data()&&(mutation&1)) {
      Store(Row(),0x60,Load<uint32_t>(Row(),0x60)^0x400001u);
      ts::Oracle::get().exe.ref<const void*>(0xc2e9cb0)=playingLifetimeHeap.voiceManagers[1].data();
    }
    if(object==playingLifetimeHeap.filenames[0].data()&&(mutation&16))Store(playingLifetimeHeap.cookie.data(),4,uint32_t(0));
  }
  void FinishVoice(const void* manager,uint32_t playing) override {
    Log(3,manager,playing);if(mutation&2)Store(Row(),0x60,Load<uint32_t>(Row(),0x60)^1u);
  }
  void RemoveObserver(const void* manager,uint64_t observer,std::span<const uint8_t,48> info) override {
    if(observerComposition) {RemoveCheckedObserver(manager,observer,info);return;}
    Log(4,manager,observer,Load<uint64_t>(info.data(),0),Load<uint32_t>(info.data(),8),Load<uint32_t>(info.data(),0x10),
      uint64_t(info[0x18])|(uint64_t(info[0x20])<<8));
    badBoundary+=Load<uint64_t>(info.data(),0x28)!=0;
    if(!removed++&&(mutation&4)) {
      Store(Row(),8,uint32_t(1));ts::Oracle::get().exe.ref<const void*>(0xc2e9cd0)=playingLifetimeHeap.observerManagers[1].data();
      Store(Row(),0x30,playingLifetimeHeap.voices[1].data());
    }
  }
  void RetireVoiceContext(uint8_t* voice) override {Log(5,voice);if(mutation&8)Store(voice,0x60,uint32_t(0));}
  void DestroyVoiceContext(uint8_t* voice,uint32_t argument) override {badBoundary+=argument!=0;Log(6,voice,argument);voice[0x68]^=0x61;}
  void ResetCompletionEvent(const void* event) override {
    Log(7,event);if(mutation&32)Store(playingLifetimeHeap.manager.data(),0x40,static_cast<const void*>(playingLifetimeHeap.events[1].data()));
  }
  void SetCompletionEvent(const void* event) override {Log(8,event);}
  void EndCallback(uint64_t callback,uint32_t type,std::span<const uint8_t,24> info) override {
    Log(9,reinterpret_cast<const void*>(callback),type,Load<uint64_t>(info.data(),0),Load<uint64_t>(info.data(),8),
      Load<uint32_t>(info.data(),0x10),Load<uint32_t>(info.data(),0x14));
    if(mutation&64)Store(playingLifetimeHeap.manager.data(),0x40,static_cast<const void*>(playingLifetimeHeap.events[0].data()));
  }
} playingLifetimeEnv;
uint8_t* ActualLifetimeManager() {return playingLifetimeHeap.manager.data();}
uint32_t RegisterLifetimePlaying(const void* manager,std::span<uint8_t,36> data,uint64_t callback,uint64_t user,uint32_t flags,uint32_t event) {
  playingLifetimeEnv.badBoundary+=manager!=ActualLifetimeManager();
  return RegisterAudioPlayingRecord(AudioPlayingRegistry(ActualLifetimeManager(),0x40),data,callback,user,flags,event,playingLifetimeEnv);
}
MSABI uint8_t* LifetimeAllocate(uint32_t pool,uint32_t bytes) {
  playingLifetimeEnv.badBoundary+=pool!=0;return playingLifetimeEnv.AllocatePlaying(bytes);
}
MSABI void LifetimeEnter(const void* critical) {playingLifetimeEnv.EnterPlaying(critical);}
MSABI void LifetimeLeave(const void* critical) {playingLifetimeEnv.LeavePlaying(critical);}
MSABI void LifetimeFree(uint32_t pool,uint8_t* object) {playingLifetimeEnv.FreeStorage(pool,object);}
MSABI void LifetimeFinish(const void* manager,uint32_t playing) {playingLifetimeEnv.FinishVoice(manager,playing);}
MSABI void LifetimeObserver(const void* manager,uint64_t observer,const uint8_t* info) {
  playingLifetimeEnv.RemoveObserver(manager,observer,std::span<const uint8_t,48>(info,48));
}
MSABI void LifetimeRetire(uint8_t* voice) {playingLifetimeEnv.RetireVoiceContext(voice);}
MSABI void LifetimeDestroy(uint8_t* voice,uint32_t argument) {playingLifetimeEnv.DestroyVoiceContext(voice,argument);}
MSABI uint32_t LifetimeReset(const void* event) {playingLifetimeEnv.ResetCompletionEvent(event);return 0;}
MSABI uint32_t LifetimeSet(const void* event) {
  if(playingTokenComposition&&event==eventPostHeap.registries[0].data()+0x158)eventPostEnv.SignalRegistry(event);
  else playingLifetimeEnv.SetCompletionEvent(event);return 0;
}
MSABI void LifetimeCallback(uint32_t type,const uint8_t* info) {
  playingLifetimeEnv.EndCallback(uint64_t(&LifetimeCallback),type,std::span<const uint8_t,24>(info,24));
}
size_t PlayingLifetimes(ts::Oracle& o,size_t& totalChecks) {
  //Cancel/release/observer drain/cookie release original bodies are all intact.
  o.exe.ref<std::array<uint8_t,12>>(0x4d747d0)=playingCancelOriginal;
  o.exe.set_import("kernel32.dll!EnterCriticalSection",reinterpret_cast<const void*>(&LifetimeEnter));
  o.exe.set_import("kernel32.dll!LeaveCriticalSection",reinterpret_cast<const void*>(&LifetimeLeave));
  o.exe.set_import("kernel32.dll!ResetEvent",reinterpret_cast<const void*>(&LifetimeReset));
  o.exe.set_import("kernel32.dll!SetEvent",reinterpret_cast<const void*>(&LifetimeSet));
  o.exe.patch_jump(0x4cec920,(const void*)&LifetimeFree);o.exe.patch_jump(0x4db0f60,(const void*)&LifetimeFinish);
  o.exe.patch_jump(0x4da3ab0,(const void*)&LifetimeObserver);o.exe.patch_jump(0x4d8ba30,(const void*)&LifetimeRetire);
  const auto release=o.fn<MSABI void (*)(uint8_t*,uint32_t,uint8_t*)>(0x4d73540);
  const auto cancel=o.fn<MSABI void (*)(uint8_t*,uint32_t)>(0x4d747d0);
  std::array<void*,1> vtable{reinterpret_cast<void*>(&LifetimeDestroy)};
  auto& voices=o.exe.ref<const void*>(0xc2e9cb0);auto& observers=o.exe.ref<const void*>(0xc2e9cd0);
  auto& event=*reinterpret_cast<const void**>(playingLifetimeHeap.manager.data()+0x40);
  std::mt19937 rng(0x4d73540);size_t checks=0,bad=0,released=0,retained=0,missing=0,observerCalls=0,retired=0,destroyed=0,
    endCallbacks=0,finished=0,cookieFrees=0,events=0;
  const auto check=[&](bool good,unsigned n,const char* what) {++checks;if(!good&&bad++<12)std::printf("playing-lifetime case%u %s differs\n",n,what);};
  for(unsigned n=0;n<100000;++n) {
    auto* heap=reinterpret_cast<uint8_t*>(&playingLifetimeHeap);for(size_t i=0;i<sizeof playingLifetimeHeap;++i)heap[i]=uint8_t(rng());
    playingLifetimeHeap.buckets.fill(nullptr);auto* row=playingLifetimeEnv.Row();
    const uint32_t id=rng();Store(playingLifetimeHeap.manager.data(),0,playingLifetimeHeap.buckets.data());
    Store(playingLifetimeHeap.manager.data(),8,uint32_t(n%17?7:0));Store(playingLifetimeHeap.manager.data(),0x10,uint32_t(rng()));
    for(size_t i=0;i<3;++i) {
      auto* node=playingLifetimeHeap.rows[i].data()+8;Store(node,0x4c,i?id+7*uint32_t(i):id);
      Store(node,0x68,static_cast<uint8_t*>(nullptr));
    }
    if(n%11) {
      constexpr uint8_t orders[][3]={{0,1,2},{1,0,2},{1,2,0}};const auto& order=orders[n%3];
      playingLifetimeHeap.buckets[id%7]=playingLifetimeHeap.rows[order[0]].data()+8;
      for(size_t i=0;i<2;++i)Store(playingLifetimeHeap.rows[order[i]].data()+8,0x68,playingLifetimeHeap.rows[order[i+1]].data()+8);
    }
    const bool isCancel=n&1;
    Store(row,0,playingLifetimeHeap.observers.data());Store(row,8,uint32_t(rng()%7));Store(row,0xc,uint32_t(8));
    Store(row,0x10,n%3?playingLifetimeHeap.pending.data():static_cast<uint8_t*>(nullptr));
    Store(row,0x18,uint32_t(n%13?0:1));Store(row,0x20,isCancel?uint32_t(n%7?1:rng()%4):uint32_t(n%7?0:rng()%4));
    Store(row,0x30,n%5?playingLifetimeHeap.voices[0].data():static_cast<uint8_t*>(nullptr));
    Store(row,0x38,n%7?playingLifetimeHeap.cookie.data():static_cast<uint8_t*>(nullptr));Store(row,0x50,uint64_t(&LifetimeCallback));
    Store(row,0x60,uint32_t((n%3?1:0)|(n%5?0x400000:0)));
    for(auto& voice:playingLifetimeHeap.voices) {Store(voice.data(),0,vtable.data());Store(voice.data(),0x60,uint32_t(rng()%5));voice[0x64]=uint8_t(rng()%2);}
    Store(playingLifetimeHeap.cookie.data(),0,uint32_t(1+rng()%3));Store(playingLifetimeHeap.cookie.data(),4,uint32_t(2));
    for(size_t i=0;i<2;++i)Store(playingLifetimeHeap.cookie.data(),0x10+i*32,playingLifetimeHeap.filenames[i].data());
    voices=playingLifetimeHeap.voiceManagers[0].data();observers=playingLifetimeHeap.observerManagers[0].data();event=playingLifetimeHeap.events[0].data();
    playingLifetimeEnv.mutation=rng()%128;playingLifetimeEnv.calls.clear();playingLifetimeEnv.badBoundary=playingLifetimeEnv.removed=0;
    const auto before=playingLifetimeHeap;const auto beforeVoices=voices;const auto beforeObservers=observers;
    if(isCancel)cancel(playingLifetimeHeap.manager.data(),id);else release(playingLifetimeHeap.manager.data(),id,row);
    const auto after=playingLifetimeHeap;const auto afterVoices=voices;const auto afterObservers=observers;
    const auto calls=playingLifetimeEnv.calls;const auto nativeBad=playingLifetimeEnv.badBoundary;
    playingLifetimeHeap=before;voices=beforeVoices;observers=beforeObservers;
    playingLifetimeEnv.calls.clear();playingLifetimeEnv.badBoundary=playingLifetimeEnv.removed=0;
    AudioPlayingLifetimeContext context{AudioPlayingRegistry(playingLifetimeHeap.manager.data(),0x40),voices,observers,event};
    if(isCancel)CancelAudioPlaying(context,id,playingLifetimeEnv,playingLifetimeEnv);
    else ReleaseAudioPlaying(context,id,std::span<uint8_t,112>(row,112),playingLifetimeEnv,playingLifetimeEnv);
    check(std::memcmp(&playingLifetimeHeap,&after,sizeof after)==0,n,"whole manager/playing rows/contexts/cookies/resources/guards");
    check(voices==afterVoices&&observers==afterObservers,n,"live native voice/observer manager rereads");
    check(calls==playingLifetimeEnv.calls&&nativeBad==0&&playingLifetimeEnv.badBoundary==0,n,"ordered frees/observer/removal/context/event/end callback defined payloads");
    bool freed=false;
    for(const auto& call:calls) {
      freed|=call[0]==2&&call[1]==uint64_t(row);observerCalls+=call[0]==4;retired+=call[0]==5;destroyed+=call[0]==6;
      endCallbacks+=call[0]==9;finished+=call[0]==3;events+=call[0]==7;
      cookieFrees+=call[0]==2&&call[1]==uint64_t(playingLifetimeHeap.cookie.data());
    }
    released+=freed;retained+=!freed;missing+=isCancel&&calls.size()==2;
  }
  check(released>40000&&retained>10000&&missing>5000&&observerCalls>50000&&retired>10000&&destroyed>10000&&
    endCallbacks>10000&&finished>20000&&cookieFrees>5000&&events==endCallbacks,0,"cancel/release/retained/missing/context/cookie/observer/end-event coverage");
  std::printf("playing-lifetime:100000 retained release/cancel cases/%zu released/%zu retained/%zu missing-or-retained cancels/%zu observers/%zu retired/%zu destroyed/%zu endcallbacks/%zu finishvoices/%zu cookiefrees/%zu reset-set pairs/%zu added checks/%zu mismatches\n",
    released,retained,missing,observerCalls,retired,destroyed,endCallbacks,finished,cookieFrees,events,checks,bad);
  totalChecks+=checks;return bad;
}

size_t PlayingTokenPosts(ts::Oracle& o,size_t& totalChecks) {
  //Unchanged Post->Register->Cancel->Release, using the returned native token rather than a fixture answer.
  o.exe.ref<std::array<uint8_t,12>>(0x4d730f0)=playingRegisterOriginal;
  o.exe.ref<std::array<uint8_t,12>>(0x4d747d0)=playingCancelOriginal;
  o.exe.set_import("kernel32.dll!EnterCriticalSection",reinterpret_cast<const void*>(&EventEnter));
  o.exe.set_import("kernel32.dll!LeaveCriticalSection",reinterpret_cast<const void*>(&EventLeave));
  o.exe.patch_jump(0x4cec980,reinterpret_cast<const void*>(&LifetimeAllocate));
  const auto post=o.fn<MSABI uint32_t (*)(uint32_t,uint64_t,uint32_t,uint64_t,uint64_t,const std::array<uint8_t,20>*,uint32_t)>(0x4d5d700);
  const auto cancel=o.fn<MSABI void (*)(uint8_t*,uint32_t)>(0x4d747d0);
  auto& registry=o.exe.ref<uint8_t*>(0xc2e9cc8);auto& counter=o.exe.ref<uint32_t>(0xc2e9c58);
  auto& manager=o.exe.ref<const void*>(0xc2e9cd8);auto& voices=o.exe.ref<const void*>(0xc2e9cb0);
  auto& observers=o.exe.ref<const void*>(0xc2e9cd0);
  auto& completion=*reinterpret_cast<const void**>(playingLifetimeHeap.manager.data()+0x40);
  std::array<void*,4> vtable{};vtable[3]=reinterpret_cast<void*>(&EventDestroy);
  std::mt19937 rng(0x4d747d0);size_t checks=0,bad=0,registered=0,rowFails=0,released=0,callbacks=0,cookieFrees=0,wrapped=0,aliases=0;
  const auto check=[&](bool good,unsigned n,const char* what) {++checks;if(!good&&bad++<12)std::printf("playing-token case%u %s differs\n",n,what);};
  std::vector<std::array<uint64_t,2>> trace;playingComposition=playingTokenComposition=true;sourcePostTrace=&trace;
  for(unsigned n=0;n<50000;++n) {
    auto* bytes=reinterpret_cast<uint8_t*>(&playingLifetimeHeap);for(size_t i=0;i<sizeof playingLifetimeHeap;++i)bytes[i]=uint8_t(rng());
    playingLifetimeHeap.buckets.fill(nullptr);Store(playingLifetimeHeap.manager.data(),0,playingLifetimeHeap.buckets.data());
    Store(playingLifetimeHeap.manager.data(),8,uint32_t(7));Store(playingLifetimeHeap.manager.data(),0xc,uint32_t(7));
    Store(playingLifetimeHeap.manager.data(),0x10,uint32_t(0));
    Store(playingLifetimeHeap.cookie.data(),0,n%9==0?uint32_t(0):n%9==1?UINT32_MAX:uint32_t(1));
    Store(playingLifetimeHeap.cookie.data(),4,uint32_t(2));
    for(size_t i=0;i<2;++i)Store(playingLifetimeHeap.cookie.data(),0x10+i*32,playingLifetimeHeap.filenames[i].data());
    playingLifetimeEnv.failAllocation=n%7==0;playingLifetimeEnv.mutation=rng()%128;
    voices=playingLifetimeHeap.voiceManagers[0].data();observers=playingLifetimeHeap.observerManagers[0].data();completion=playingLifetimeHeap.events[0].data();
    for(auto& row:eventPostHeap.nodes)for(auto& b:row)b=uint8_t(rng());eventPostHeap.buckets[0].fill(nullptr);
    for(size_t i=8;i-->0;) {
      auto* row=eventPostHeap.nodes[i].data();const uint32_t id=uint32_t(i+1);
      Store(row,0,vtable.data());Store(row,8,eventPostHeap.buckets[0][id%4]);Store(row,0x10,id);
      Store(row,0x14,uint32_t(rng()%5));eventPostHeap.buckets[0][id%4]=row;
    }
    eventPostHeap.registries[0].fill(0);eventPostHeap.registries[1].fill(0);
    Store(eventPostHeap.registries[0].data(),0x148,eventPostHeap.buckets[0].data());Store(eventPostHeap.registries[0].data(),0x150,uint32_t(4));
    Store(eventPostHeap.registries[0].data(),0x108,n%3==0?uint32_t(-1):0u);Store(eventPostHeap.registries[0].data(),0x138,int32_t(1));
    Store(eventPostHeap.registries[0].data(),0x140,eventPostHeap.registries[0].data()+0x158);
    for(auto& b:env.record)b=uint8_t(rng());for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    const uint32_t event=rng()%11,flags=rng(),scope=rng();const uint64_t key=uint64_t(rng())<<32|rng(),user=uint64_t(rng())<<32|rng();
    const uint64_t callback=n%3?uint64_t(&LifetimeCallback):0;
    //The required voice service cannot enable End on a record whose callback is null.
    if(!callback)playingLifetimeEnv.mutation&=~2u;
    for(auto& b:eventPostHeap.external)b=uint8_t(rng());
    Store(eventPostHeap.external.data(),0,n%5?playingLifetimeHeap.cookie.data():static_cast<uint8_t*>(nullptr));
    const auto* external=n%7?&eventPostHeap.external:nullptr;
    AudioCommandState state{uint8_t(n%5?1:0),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    registry=eventPostHeap.registries[0].data();counter=n%23?uint32_t(rng()):UINT32_MAX;manager=eventPostHeap.registries[1].data();
    AudioEventPostContext context{registry,counter,manager,state};
    AudioPlayingLifetimeContext lifetime{AudioPlayingRegistry(playingLifetimeHeap.manager.data(),0x40),voices,observers,completion};
    eventPostEnv.context=&context;eventPostEnv.node=event&&event<=8?eventPostHeap.nodes[event-1].data():nullptr;
    eventPostEnv.mutation=rng()%8;eventPostEnv.retryLock=n%7==0;env.state=&state;env.replace=n%7==0;env.alias=n%13==0;
    const auto before=playingLifetimeHeap;const auto beforeEvent=eventPostHeap;const auto beforeRecord=env.record;
    const auto beforeQueues=env.queues;const auto beforeState=state;const auto beforeCounter=counter;
    const auto beforeVoices=voices;const auto beforeObservers=observers;
    const auto reset=[&](bool native) {
      eventPostEnv.native=env.native=native;eventPostEnv.calls.clear();eventPostEnv.enters=0;eventPostEnv.badBoundary=0;
      playingLifetimeEnv.calls.clear();playingLifetimeEnv.badBoundary=playingLifetimeEnv.removed=0;env.calls.clear();trace.clear();
      o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    };
    reset(true);const uint32_t expected=post(event,key,flags,callback,user,external,scope);
    cancel(playingLifetimeHeap.manager.data(),expected);
    const auto after=playingLifetimeHeap;const auto afterEvent=eventPostHeap;const auto afterRecord=env.record;const auto afterQueues=env.queues;
    const auto afterState=state;const auto afterRegistry=registry;const auto afterCounter=counter;const auto afterManager=manager;
    const auto afterVoices=voices;const auto afterObservers=observers;
    const auto calls=playingLifetimeEnv.calls;const auto eventCalls=eventPostEnv.calls;const auto queueCalls=env.calls;const auto order=trace;
    const auto nativeBad=playingLifetimeEnv.badBoundary+eventPostEnv.badBoundary;
    playingLifetimeHeap=before;eventPostHeap=beforeEvent;env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;counter=beforeCounter;
    registry=eventPostHeap.registries[0].data();manager=eventPostHeap.registries[1].data();voices=beforeVoices;observers=beforeObservers;
    reset(false);const uint32_t actual=QueueAudioEvent(context,event,key,flags,callback,user,external,scope,eventPostEnv);
    CancelAudioPlaying(lifetime,actual,playingLifetimeEnv,playingLifetimeEnv);
    check(expected==actual,n,"returned native token including zero wrap/allocation failures");
    check(std::memcmp(&playingLifetimeHeap,&after,sizeof after)==0&&std::memcmp(&eventPostHeap,&afterEvent,sizeof afterEvent)==0&&
      env.record==afterRecord&&env.queues==afterQueues,n,"whole actual registration/cancel heaps/commands/guards/cookie ownership");
    check(state.ready==afterState.ready&&state.queue==afterState.queue&&state.pendingWrites==afterState.pendingWrites&&
      registry==afterRegistry&&counter==afterCounter&&manager==afterManager&&voices==afterVoices&&observers==afterObservers,n,"live globals/queue/token/event state");
    check(calls==playingLifetimeEnv.calls&&eventCalls==eventPostEnv.calls&&queueCalls==env.calls&&order==trace&&nativeBad==0&&
      playingLifetimeEnv.badBoundary==0&&eventPostEnv.badBoundary==0,n,"native registration-to-cancel/end callback/reset-set/free order");
    bool allocated=false,freed=false;
    for(const auto& call:calls) {
      allocated|=call[0]==10;freed|=call[0]==2&&call[1]==uint64_t(playingLifetimeEnv.Row());callbacks+=call[0]==9;
      cookieFrees+=call[0]==2&&call[1]==uint64_t(playingLifetimeHeap.cookie.data());
    }
    registered+=allocated&&!playingLifetimeEnv.failAllocation;rowFails+=allocated&&playingLifetimeEnv.failAllocation;released+=freed;
    wrapped+=allocated&&!playingLifetimeEnv.failAllocation&&beforeCounter==UINT32_MAX;aliases+=!queueCalls.empty()&&env.alias;
  }
  playingComposition=playingTokenComposition=false;sourcePostTrace=nullptr;
  check(registered>20000&&rowFails>2000&&released==registered&&callbacks>5000&&cookieFrees>1000&&wrapped>500&&aliases>1000,0,"actual registered-token/cancellation/callback/cookie/zero-ID-wrap/alias coverage");
  std::printf("playing-token:50000 actual Post-to-Cancel lifetimes/%zu registered/%zu allocationfails/%zu released/%zu endcallbacks/%zu cookiefrees/%zu zero-ID wraps/%zu recordaliases/%zu added checks/%zu mismatches\n",
    registered,rowFails,released,callbacks,cookieFrees,wrapped,aliases,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) ObserverHeap {
  std::array<uint8_t,0x50> manager;
  std::array<std::array<uint8_t,0x2c0>,2> registries;
  std::array<std::array<uint8_t,0x80>,3> typedNodes,eventNodes;
  std::array<std::array<uint8_t*,7>,3> typedBuckets;
  std::array<uint8_t*,7> eventBuckets;
  std::array<uint8_t,48> info;
  std::array<uint8_t,16> event,guard;
} observerHeap;
uint64_t DefinedObserverInfo(std::span<const uint8_t,48> info) {
  std::array<uint8_t,48> defined{};
  Store(defined.data(),0,Load<uint64_t>(info.data(),0));Store(defined.data(),8,Load<uint32_t>(info.data(),8));
  Store(defined.data(),0x10,Load<uint32_t>(info.data(),0x10));defined[0x18]=info[0x18];defined[0x20]=info[0x20];
  Store(defined.data(),0x28,Load<uint64_t>(info.data(),0x28));return Hash(defined);
}
struct ObserverEnv : AudioPlayingObserverEnv {
  uint32_t mutation=0,enters=0;bool retry=false;size_t badBoundary=0;
  std::vector<std::array<uint64_t,10>> calls;
  void Log(uint32_t kind,const void* object,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint64_t d=0,uint64_t e=0) {
    if(sourcePostTrace)sourcePostTrace->push_back({6,kind});
    calls.push_back({kind,uint64_t(object),a,b,c,d,e,
      Hash({reinterpret_cast<const uint8_t*>(&observerHeap),sizeof observerHeap}),
      uint64_t(ts::Oracle::get().exe.ref<uint8_t*>(0xc2e9cc8)),0});
  }
  void EnterRegistry(const void* critical) override {
    badBoundary+=critical!=observerHeap.registries[0].data()+0x270;Log(0,critical);
    if(retry&&!enters++)Store(observerHeap.registries[0].data(),0x268,uint32_t(0));
  }
  void LeaveRegistry(const void* critical) override {
    badBoundary+=critical!=observerHeap.registries[0].data()+0x270;Log(1,critical);
    if(mutation&1)Store(observerHeap.registries[0].data(),0x268,uint32_t(0));
  }
  void SignalRegistry(const void* event) override {
    badBoundary+=event!=observerHeap.event.data();Log(2,event);
    if(mutation&2)ts::Oracle::get().exe.ref<uint8_t*>(0xc2e9cc8)=observerHeap.registries[1].data();
  }
  void RemoveSubscriptions(uint8_t* active,uint8_t* deferred,std::span<const uint8_t,48> info,std::span<uint8_t,48> empty) override {
    uint8_t* node=active-0x48;badBoundary+=deferred!=node+0x30;
    bool bound=false;for(auto& row:observerHeap.typedNodes)bound|=row.data()+8==node;badBoundary+=!bound;
    Log(3,node,observerComposition?DefinedObserverInfo(info):uint64_t(info.data()),Load<uint64_t>(empty.data(),0),Load<uint32_t>(empty.data(),8),Load<uint32_t>(empty.data(),0x10),
      uint64_t(empty[0x18])|(uint64_t(empty[0x20])<<8));badBoundary+=Load<uint64_t>(empty.data(),0x28)!=0;
    //Required service may update the fields subsequently tested by its actual caller.
    if(mutation&4)node[0x4c]=0;if(mutation&8)Store(node,0x58,uint32_t(0));
    if(mutation&16)Store(observerHeap.manager.data(),0x48,uint16_t(0x8000));
    empty[0x18]=0x31;
  }
  void ReleaseSubscriptions(uint8_t* deferred) override {Log(4,deferred);deferred[0x1c]^=0x52;}
  void RemoveEventSubscriptions(uint8_t* active,uint8_t flag,std::span<const uint8_t,48> info) override {
    auto* node=active-0x58;bool bound=false;for(auto& row:observerHeap.eventNodes)bound|=row.data()+8==node;
    badBoundary+=!bound||flag!=0;Log(5,node,uint64_t(flag),observerComposition?DefinedObserverInfo(info):uint64_t(info.data()),
      observerComposition?DefinedObserverInfo(info):Hash(info));
    if(mutation&32)Store(node,0x14,uint32_t(1));if(mutation&64)Store(node,0x10,Load<uint32_t>(node,0x10)^0x317ce126u);
  }
  void DestroyObserverContext(uint8_t* node) override {Log(6,node);node[0x70]^=0x73;}
} observerEnv;
void RemoveCheckedObserver(const void* manager,uint64_t observer,std::span<const uint8_t,48> info) {
  observerEnv.badBoundary+=manager!=observerHeap.manager.data();
  RemoveAudioPlayingObserver(std::span<uint8_t>(const_cast<uint8_t*>(static_cast<const uint8_t*>(manager)),observerHeap.manager.size()),
    observer,info,ts::Oracle::get().exe.ref<uint8_t*>(0xc2e9cc8),observerEnv);
}
MSABI void ObserverEnter(const void* critical) {observerEnv.EnterRegistry(critical);}
MSABI void ObserverLeave(const void* critical) {observerEnv.LeaveRegistry(critical);}
MSABI uint32_t ObserverSignal(const void* event) {observerEnv.SignalRegistry(event);return 1;}
MSABI bool ObserverSubscriptions(uint8_t* active,uint8_t* deferred,const uint8_t* info,uint8_t* empty,uint8_t* other) {
  observerEnv.badBoundary+=empty!=other;
  observerEnv.RemoveSubscriptions(active,deferred,std::span<const uint8_t,48>(info,48),std::span<uint8_t,48>(empty,48));return false;
}
MSABI void ObserverRelease(uint8_t* deferred) {observerEnv.ReleaseSubscriptions(deferred);}
MSABI void ObserverEvent(uint8_t* active,uint8_t flag,const uint8_t* info) {
  observerEnv.RemoveEventSubscriptions(active,flag,std::span<const uint8_t,48>(info,48));
}
MSABI void ObserverDestroy(uint8_t* node) {observerEnv.DestroyObserverContext(node);}
MSABI void ObserverLifetimeEnter(const void* critical) {
  if(critical==playingLifetimeHeap.manager.data()+0x18)LifetimeEnter(critical);else ObserverEnter(critical);
}
MSABI void ObserverLifetimeLeave(const void* critical) {
  if(critical==playingLifetimeHeap.manager.data()+0x18)LifetimeLeave(critical);else ObserverLeave(critical);
}
MSABI uint32_t ObserverLifetimeSet(const void* event) {
  return event==observerHeap.event.data()?ObserverSignal(event):LifetimeSet(event);
}
std::array<uint8_t,12> subscriptionReleaseOriginal,subscriptionRemovalOriginal,subscriptionEntryRemovalOriginal,
  subscriptionPropertyRemovalOriginal,subscriptionValueRemovalOriginal,eventSubscriptionRemovalOriginal;
size_t ObserverRemovals(ts::Oracle& o,size_t& totalChecks) {
  //Original typed/event routers, entry cleanup and leaf argument forwarding remain unpatched.
  o.exe.ref<std::array<uint8_t,12>>(0x4da3ab0)=playingObserverOriginal;
  subscriptionRemovalOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4e19060);
  subscriptionEntryRemovalOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4e18940);
  subscriptionPropertyRemovalOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4e18d10);
  subscriptionValueRemovalOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4e18400);
  o.exe.patch_jump(0x4e19060,reinterpret_cast<const void*>(&ObserverSubscriptions));
  subscriptionReleaseOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4e1c2d0);
  o.exe.patch_jump(0x4e1c2d0,reinterpret_cast<const void*>(&ObserverRelease));
  eventSubscriptionRemovalOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4e01dd0);
  o.exe.patch_jump(0x4e01dd0,reinterpret_cast<const void*>(&ObserverEvent));
  o.exe.set_import("kernel32.dll!EnterCriticalSection",reinterpret_cast<const void*>(&ObserverEnter));
  o.exe.set_import("kernel32.dll!LeaveCriticalSection",reinterpret_cast<const void*>(&ObserverLeave));
  o.exe.set_import("kernel32.dll!SetEvent",reinterpret_cast<const void*>(&ObserverSignal));
  const auto remove=o.fn<MSABI void (*)(uint8_t*,uint64_t,const uint8_t*)>(0x4da3ab0);
  const auto entry=o.fn<MSABI void (*)(uint8_t*,const uint8_t*)>(0x4e1d230);
  const auto event=o.fn<MSABI void (*)(const void*,uint32_t,const uint8_t*)>(0x4dbd1c0);
  auto& registry=o.exe.ref<uint8_t*>(0xc2e9cc8);std::array<void*,4> vtable{};vtable[3]=reinterpret_cast<void*>(&ObserverDestroy);
  std::mt19937 rng(0x4da3ab0);size_t checks=0,bad=0,typed=0,events=0,cleanups=0,destroys=0,guarded=0,locks=0,signals=0,aliases=0;
  const auto check=[&](bool good,unsigned n,const char* what) {++checks;if(!good&&bad++<12)std::printf("observer-removal case%u %s differs\n",n,what);};
  for(unsigned n=0;n<150000;++n) {
    auto* bytes=reinterpret_cast<uint8_t*>(&observerHeap);for(size_t i=0;i<sizeof observerHeap;++i)bytes[i]=uint8_t(rng());
    for(auto& buckets:observerHeap.typedBuckets)buckets.fill(nullptr);observerHeap.eventBuckets.fill(nullptr);
    const uint32_t id=rng(),kind=n%4==3?4:n%4;
    for(size_t type=0;type<3;++type) {
      Store(observerHeap.manager.data(),type*24,observerHeap.typedBuckets[type].data());
      Store(observerHeap.manager.data(),type*24+8,uint32_t(n%13?7:0));
    }
    constexpr uint16_t guards[]={0,0,0,1,0xffff,0x8000,0x7fff,0x8001};
    Store(observerHeap.manager.data(),0x48,guards[rng()%std::size(guards)]);
    for(size_t i=0;i<3;++i) {
      auto* node=observerHeap.typedNodes[i].data()+8;Store(node,0,i<2?observerHeap.typedNodes[i+1].data()+8:static_cast<uint8_t*>(nullptr));
      Store(node,0xc,i==n%3?id:id+7*uint32_t(i+1));node[0x4c]=uint8_t(rng()%2);Store(node,0x58,uint32_t(rng()%3));
      auto* eventNode=observerHeap.eventNodes[i].data()+8;Store(eventNode,0,vtable.data());
      Store(eventNode,8,i<2?observerHeap.eventNodes[i+1].data()+8:static_cast<uint8_t*>(nullptr));
      Store(eventNode,0x10,i==n%3?id:id+7*uint32_t(i+1));Store(eventNode,0x14,uint32_t(rng()));
    }
    if(n%11) {for(auto& table:observerHeap.typedBuckets)table[id%7]=observerHeap.typedNodes[0].data()+8;observerHeap.eventBuckets[id%7]=observerHeap.eventNodes[0].data()+8;}
    observerHeap.registries[0].fill(0);observerHeap.registries[1].fill(0);
    Store(observerHeap.registries[0].data(),0x268,n%3?uint32_t(rng()%5):uint32_t(-1));
    Store(observerHeap.registries[0].data(),0x298,int32_t(rng()%3)-1);Store(observerHeap.registries[0].data(),0x2a0,observerHeap.event.data());
    Store(observerHeap.registries[0].data(),0x2a8,observerHeap.eventBuckets.data());Store(observerHeap.registries[0].data(),0x2b0,uint32_t(n%13?7:0));
    const uint64_t key=uint64_t(rng())<<40|uint64_t(kind)<<32|id;
    auto* info=n%17?observerHeap.info.data():observerHeap.typedNodes[2].data()+0x40;aliases+=n%17==0;
    observerEnv.mutation=rng()%128;observerEnv.retry=n%7==0;registry=observerHeap.registries[0].data();
    const auto before=observerHeap;const unsigned route=n%3;
    const auto reset=[&] {observerEnv.calls.clear();observerEnv.enters=0;observerEnv.badBoundary=0;};
    reset();
    if(route==0)remove(kind==4?nullptr:observerHeap.manager.data(),key,info);
    else if(route==1)entry(observerHeap.typedNodes[n%3].data()+8,info);
    else event(playingLifetimeHeap.observerManagers[0].data(),id,info);
    const auto after=observerHeap;const auto afterRegistry=registry;const auto calls=observerEnv.calls;const auto nativeBad=observerEnv.badBoundary;
    observerHeap=before;registry=observerHeap.registries[0].data();reset();const auto descriptor=std::span<const uint8_t,48>(info,48);
    if(route==0)RemoveAudioPlayingObserver(kind==4?std::span<uint8_t>():std::span<uint8_t>(observerHeap.manager),key,descriptor,registry,observerEnv);
    else if(route==1)RemoveAudioObserverSubscriptions(std::span<uint8_t,0x60>(observerHeap.typedNodes[n%3].data()+8,0x60),descriptor,observerEnv);
    else RemoveAudioEventObserver(registry,id,descriptor,observerEnv);
    check(std::memcmp(&observerHeap,&after,sizeof after)==0,n,"whole typed/event registry/nodes/descriptors/guards");
    check(registry==afterRegistry,n,"cached actual registry across signal callback global mutation");
    check(calls==observerEnv.calls&&nativeBad==0&&observerEnv.badBoundary==0,n,"actual lock/reader/table/release/destruction order and defined descriptors");
    for(const auto& call:calls) {typed+=call[0]==3;events+=call[0]==5;cleanups+=call[0]==4;destroys+=call[0]==6;locks+=call[0]==0;signals+=call[0]==2;}
    guarded+=route==0&&kind!=4&&std::bit_cast<int16_t>(Load<uint16_t>(before.manager.data(),0x48))>0;
  }
  check(typed>50000&&events>30000&&cleanups>20000&&destroys>10000&&guarded>5000&&locks>5000&&signals>1000&&aliases>5000,0,"typed/event/null-manager/recursion/cleanup/refwrap/lock/signal/alias coverage");
  std::printf("observer-removal:150000 typed/entry/event calls/%zu typed/%zu event/%zu cleanup/%zu destroy/%zu recursionguard/%zu locks/%zu signals/%zu aliases/%zu added checks/%zu mismatches\n",
    typed,events,cleanups,destroys,guarded,locks,signals,aliases,checks,bad);
  totalChecks+=checks;return bad;
}

size_t PlayingObserverLifetimes(ts::Oracle& o,size_t& totalChecks) {
  //Original Release->Drain->typed/event routes->entry cleanup, with only subscription/metadata services controlled.
  o.exe.ref<std::array<uint8_t,12>>(0x4da3ab0)=playingObserverOriginal;
  o.exe.set_import("kernel32.dll!EnterCriticalSection",reinterpret_cast<const void*>(&ObserverLifetimeEnter));
  o.exe.set_import("kernel32.dll!LeaveCriticalSection",reinterpret_cast<const void*>(&ObserverLifetimeLeave));
  o.exe.set_import("kernel32.dll!SetEvent",reinterpret_cast<const void*>(&ObserverLifetimeSet));
  const auto release=o.fn<MSABI void (*)(uint8_t*,uint32_t,uint8_t*)>(0x4d73540);
  auto& voices=o.exe.ref<const void*>(0xc2e9cb0);auto& observers=o.exe.ref<const void*>(0xc2e9cd0);
  auto& registry=o.exe.ref<uint8_t*>(0xc2e9cc8);auto& completion=*reinterpret_cast<const void**>(playingLifetimeHeap.manager.data()+0x40);
  std::array<void*,4> vtable{};vtable[3]=reinterpret_cast<void*>(&ObserverDestroy);
  std::mt19937 rng(0x4df88d0);size_t checks=0,bad=0,released=0,typed=0,events=0,cleanups=0,destroys=0,ends=0,cookieFrees=0;
  const auto check=[&](bool good,unsigned n,const char* what) {++checks;if(!good&&bad++<12)std::printf("playing-observer-lifetime case%u %s differs\n",n,what);};
  std::vector<std::array<uint64_t,2>> trace;observerComposition=true;sourcePostTrace=&trace;
  for(unsigned n=0;n<30000;++n) {
    auto* bytes=reinterpret_cast<uint8_t*>(&playingLifetimeHeap);for(size_t i=0;i<sizeof playingLifetimeHeap;++i)bytes[i]=uint8_t(rng());
    bytes=reinterpret_cast<uint8_t*>(&observerHeap);for(size_t i=0;i<sizeof observerHeap;++i)bytes[i]=uint8_t(rng());
    const uint32_t playing=rng(),id=rng();auto* row=playingLifetimeEnv.Row();playingLifetimeHeap.buckets.fill(nullptr);
    Store(playingLifetimeHeap.manager.data(),0,playingLifetimeHeap.buckets.data());Store(playingLifetimeHeap.manager.data(),8,uint32_t(7));
    Store(playingLifetimeHeap.manager.data(),0x10,uint32_t(1));playingLifetimeHeap.buckets[playing%7]=row;
    Store(row,0,playingLifetimeHeap.observers.data());Store(row,8,uint32_t(rng()%8));Store(row,0xc,uint32_t(8));
    Store(row,0x10,n%3?playingLifetimeHeap.pending.data():static_cast<uint8_t*>(nullptr));Store(row,0x18,uint32_t(0));
    Store(row,0x20,uint32_t(0));Store(row,0x30,static_cast<uint8_t*>(nullptr));Store(row,0x38,n%7?playingLifetimeHeap.cookie.data():static_cast<uint8_t*>(nullptr));
    Store(row,0x4c,playing);Store(row,0x50,uint64_t(&LifetimeCallback));Store(row,0x60,uint32_t((n%3?1:0)|(n%5?0x400000:0)));
    Store(row,0x68,static_cast<uint8_t*>(nullptr));
    for(size_t i=0;i<playingLifetimeHeap.observers.size();++i) {
      const uint32_t kind=i%4==3?4:uint32_t(i%4);
      playingLifetimeHeap.observers[i]=uint64_t(rng())<<40|uint64_t(kind)<<32|id;
    }
    Store(playingLifetimeHeap.cookie.data(),0,uint32_t(1+rng()%3));Store(playingLifetimeHeap.cookie.data(),4,uint32_t(2));
    for(size_t i=0;i<2;++i)Store(playingLifetimeHeap.cookie.data(),0x10+i*32,playingLifetimeHeap.filenames[i].data());
    for(size_t type=0;type<3;++type) {
      observerHeap.typedBuckets[type].fill(nullptr);observerHeap.typedBuckets[type][id%7]=observerHeap.typedNodes[0].data()+8;
      Store(observerHeap.manager.data(),type*24,observerHeap.typedBuckets[type].data());Store(observerHeap.manager.data(),type*24+8,uint32_t(n%13?7:0));
    }
    Store(observerHeap.manager.data(),0x48,n%7?uint16_t(0):uint16_t(1));
    for(size_t i=0;i<3;++i) {
      auto* node=observerHeap.typedNodes[i].data()+8;Store(node,0,i<2?observerHeap.typedNodes[i+1].data()+8:static_cast<uint8_t*>(nullptr));
      Store(node,0xc,i==n%3?id:id+7*uint32_t(i+1));node[0x4c]=uint8_t(rng()%2);Store(node,0x58,uint32_t(rng()%3));
      auto* eventNode=observerHeap.eventNodes[i].data()+8;Store(eventNode,0,vtable.data());
      Store(eventNode,8,i<2?observerHeap.eventNodes[i+1].data()+8:static_cast<uint8_t*>(nullptr));
      Store(eventNode,0x10,i==n%3?id:id+7*uint32_t(i+1));Store(eventNode,0x14,uint32_t(rng()));
    }
    observerHeap.eventBuckets.fill(nullptr);observerHeap.eventBuckets[id%7]=observerHeap.eventNodes[0].data()+8;
    observerHeap.registries[0].fill(0);observerHeap.registries[1].fill(0);
    Store(observerHeap.registries[0].data(),0x268,n%3?uint32_t(rng()%5):uint32_t(-1));
    Store(observerHeap.registries[0].data(),0x298,int32_t(rng()%3)-1);Store(observerHeap.registries[0].data(),0x2a0,observerHeap.event.data());
    Store(observerHeap.registries[0].data(),0x2a8,observerHeap.eventBuckets.data());Store(observerHeap.registries[0].data(),0x2b0,uint32_t(n%13?7:0));
    voices=playingLifetimeHeap.voiceManagers[0].data();observers=observerHeap.manager.data();registry=observerHeap.registries[0].data();completion=playingLifetimeHeap.events[0].data();
    playingLifetimeEnv.mutation=rng()%128;observerEnv.mutation=rng()%128;observerEnv.retry=n%7==0;
    const auto before=playingLifetimeHeap;const auto beforeObservers=observerHeap;const auto beforeVoices=voices;
    const auto reset=[&] {playingLifetimeEnv.calls.clear();playingLifetimeEnv.badBoundary=playingLifetimeEnv.removed=0;
      observerEnv.calls.clear();observerEnv.enters=0;observerEnv.badBoundary=0;trace.clear();};
    reset();release(playingLifetimeHeap.manager.data(),playing,row);
    const auto after=playingLifetimeHeap;const auto afterObservers=observerHeap;const auto afterVoices=voices;
    const auto afterManager=observers;const auto afterRegistry=registry;const auto calls=playingLifetimeEnv.calls;
    const auto observerCalls=observerEnv.calls;const auto order=trace;const auto nativeBad=playingLifetimeEnv.badBoundary+observerEnv.badBoundary;
    playingLifetimeHeap=before;observerHeap=beforeObservers;voices=beforeVoices;observers=observerHeap.manager.data();registry=observerHeap.registries[0].data();reset();
    AudioPlayingLifetimeContext context{AudioPlayingRegistry(playingLifetimeHeap.manager.data(),0x40),voices,observers,completion};
    ReleaseAudioPlaying(context,playing,std::span<uint8_t,112>(row,112),playingLifetimeEnv,playingLifetimeEnv);
    check(std::memcmp(&playingLifetimeHeap,&after,sizeof after)==0,n,"whole original release/playing/cookie/resource heap");
    check(std::memcmp(&observerHeap,&afterObservers,sizeof afterObservers)==0,n,"whole composed typed/event/subscription/descriptor registry heap");
    check(voices==afterVoices&&observers==afterManager&&registry==afterRegistry,n,"live actual voice/observer/registry globals");
    check(calls==playingLifetimeEnv.calls&&observerCalls==observerEnv.calls&&order==trace&&nativeBad==0&&
      playingLifetimeEnv.badBoundary==0&&observerEnv.badBoundary==0,n,"Release/Drain/route/entry/backend/free/callback complete order and defined scratch payloads");
    for(const auto& call:calls) {released+=call[0]==2&&call[1]==uint64_t(row);ends+=call[0]==9;cookieFrees+=call[0]==2&&call[1]==uint64_t(playingLifetimeHeap.cookie.data());}
    for(const auto& call:observerCalls) {typed+=call[0]==3;events+=call[0]==5;cleanups+=call[0]==4;destroys+=call[0]==6;}
  }
  observerComposition=false;sourcePostTrace=nullptr;
  check(released==30000&&typed>15000&&events>5000&&cleanups>10000&&destroys>2000&&ends>10000&&cookieFrees>5000,0,"actual release/drain/typed+event/end/cookie composition coverage");
  std::printf("playing-observer-lifetime:30000 retained releases/%zu released/%zu actualtyped/%zu actualevent/%zu cleanup/%zu contextdestroy/%zu End/%zu cookiefrees/%zu added checks/%zu mismatches\n",
    released,typed,events,cleanups,destroys,ends,cookieFrees,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) SubscriptionHeap {
  uint8_t head[16],state[0x30],rows[3][40],objects[4][48],rowData[3][32];
  uint8_t entries[2][32],levels[2][4][16][24],leaves[2][16][16],registry[32],tail[16];
} subscriptionHeap;
struct alignas(16) SubscriptionReferenceHeap {
  uint8_t references[4][0x40];
  uint8_t* observers[4][5];
} subscriptionReferenceHeap;
std::array<uint8_t,12> subscriptionUnregisterOriginal;
struct SubscriptionLifetimeEnv : AudioSubscriptionLifetimeEnv {
  std::vector<std::array<uint64_t,4>> calls;
  bool actualUnregister=false;
  uint32_t mutation=0;
  size_t p0=0,p16=0,unregisters=0,badBoundary=0;
  void Log(uint32_t kind,uint64_t a,uint64_t b=0) {
    calls.push_back({kind,a,b,Hash({reinterpret_cast<const uint8_t*>(&subscriptionHeap),sizeof subscriptionHeap})^
      (actualUnregister?Hash({reinterpret_cast<const uint8_t*>(&subscriptionReferenceHeap),sizeof subscriptionReferenceHeap}):0)});
  }
  void FreeSubscriptionResource(uint32_t pool,uint8_t* resource) override {
    badBoundary+=pool!=0&&pool!=16;Log(pool,uint64_t(resource));
    if(pool==0)++p0;else if(pool==16)++p16;
    if(mutation&1)subscriptionHeap.state[0x1c]^=0x48;
    if(mutation&2) {Store(subscriptionHeap.entries[0],0x18,0u);Store(subscriptionHeap.state,0x28,0u);}
    if((mutation&16)&&resource==subscriptionHeap.objects[1])Store(subscriptionHeap.rows[0],0,subscriptionHeap.objects[3]+0);
  }
  void UnregisterSubscriptionObject(uint8_t* reference,uint8_t* object) override {
    if(actualUnregister) {UnregisterAudioSubscriptionObject(std::span<uint8_t,0x34>(reference,0x34),object);return;}
    ++unregisters;Log(32,uint64_t(reference),uint64_t(object));
    badBoundary+=Load<const void*>(object,0)!=reinterpret_cast<void*>(ts::Oracle::get().exe.base+0x8c20d30);
    if(mutation&4)Store(subscriptionHeap.state,8,3u);
    if(mutation&8) {Store(subscriptionHeap.state,0x10,uint16_t(12));Store(object,8,uint64_t(0xfeed1234));}
  }
} subscriptionLifetimeEnv;
MSABI void FreeSubscriptionResource(uint32_t pool,uint8_t* resource) {subscriptionLifetimeEnv.FreeSubscriptionResource(pool,resource);}
MSABI void UnregisterSubscriptionObject(const void* registry,uint8_t* reference,uint8_t* object) {
  subscriptionLifetimeEnv.badBoundary+=registry!=subscriptionHeap.registry;
  subscriptionLifetimeEnv.UnregisterSubscriptionObject(reference,object);
}
size_t SubscriptionLifetimes(ts::Oracle& o,size_t& totalChecks,bool actualUnregister=false) {
  o.exe.ref<std::array<uint8_t,12>>(0x4e1c2d0)=subscriptionReleaseOriginal;
  o.exe.patch_jump(0x4cec920,reinterpret_cast<const void*>(&FreeSubscriptionResource));
  if(actualUnregister)o.exe.ref<std::array<uint8_t,12>>(0x4d8a300)=subscriptionUnregisterOriginal;
  else {subscriptionUnregisterOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4d8a300);
    o.exe.patch_jump(0x4d8a300,reinterpret_cast<const void*>(&UnregisterSubscriptionObject));}
  subscriptionLifetimeEnv.actualUnregister=actualUnregister;
  o.exe.ref<const void*>(0xc2e9cc0)=subscriptionHeap.registry;
  const auto destroy=o.fn<MSABI void(*)(void*)>(0x4e1c560);
  const auto reset=o.fn<MSABI void(*)(void*)>(0x4e1c920);
  const auto release=o.fn<MSABI void(*)(void*)>(0x4e1c2d0);
  const auto* vtable=reinterpret_cast<const void*>(o.exe.base+0x8c20d30);
  std::mt19937_64 rng(0xe1c2d0),referenceRng(0xd8a300);
  size_t checks=0,bad=0,p0=0,p16=0,unregisters=0,empty=0,negative=0,repopulated=0,actualRemoved=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks;if(!equal&&bad++<12)std::printf("subscription-lifetime case%u %s differs\n",n,label);
  };
  for(unsigned n=0;n<40000;++n) {
    auto* raw=reinterpret_cast<uint8_t*>(&subscriptionHeap);for(size_t i=0;i<sizeof subscriptionHeap;++i)raw[i]=uint8_t(rng());
    for(unsigned entry=0;entry<2;++entry) {
      auto* root=subscriptionHeap.entries[entry];const uint32_t count=uint32_t(rng()%3);
      Store(root,0x10,count||n&8?subscriptionHeap.levels[entry][0][0]:nullptr);
      Store(root,0x18,n%37==entry?UINT32_MAX:count);Store(root,0x1c,2u);
      negative+=n%37==entry;
      for(unsigned depth=0;depth<4;++depth)for(unsigned index=0;index<(2u<<depth);++index) {
        auto* row=subscriptionHeap.levels[entry][depth][index];const uint32_t children=uint32_t(rng()%3);
        auto* data=depth<3?subscriptionHeap.levels[entry][depth+1][index*2]:subscriptionHeap.leaves[entry][index];
        Store(row,8,children||n&16?data:nullptr);Store(row,0x10,children);Store(row,0x14,2u);
      }
    }
    const uint32_t count=uint32_t(rng()%3),deferred=uint32_t(rng()%3);empty+=!count;
    Store(subscriptionHeap.state,0,count||n&8?subscriptionHeap.rows[0]:nullptr);
    Store(subscriptionHeap.state,8,count);Store(subscriptionHeap.state,0xc,3u);
    Store(subscriptionHeap.state,0x20,deferred||n&16?subscriptionHeap.entries[0]:nullptr);
    Store(subscriptionHeap.state,0x28,n%31==0?UINT32_MAX:deferred);Store(subscriptionHeap.state,0x2c,2u);negative+=n%31==0;
    for(unsigned i=0;i<3;++i) {
      Store(subscriptionHeap.rows[i],0,n&(1u<<i)?subscriptionHeap.objects[i]:nullptr);
      Store(subscriptionHeap.rows[i],8,n&(4u<<i)?subscriptionHeap.rowData[i]:nullptr);
      Store(subscriptionHeap.rows[i],0x10,uint32_t(rng()%4));Store(subscriptionHeap.rows[i],0x14,3u);
    }
    for(unsigned i=0;i<4;++i)Store(subscriptionHeap.objects[i],0x10,n&32?subscriptionHeap.registry+i*8:nullptr);
    if(actualUnregister) {
      auto* referenceRaw=reinterpret_cast<uint8_t*>(&subscriptionReferenceHeap);
      for(size_t i=0;i<sizeof subscriptionReferenceHeap;++i)referenceRaw[i]=uint8_t(referenceRng());
      for(unsigned i=0;i<4;++i) {
        auto* reference=subscriptionReferenceHeap.references[i];
        Store(reference,0x28,static_cast<uint8_t**>(subscriptionReferenceHeap.observers[i]));
        Store(reference,0x30,uint32_t(referenceRng()%6));
        for(auto& observer:subscriptionReferenceHeap.observers[i])observer=subscriptionHeap.objects[referenceRng()%4];
        Store(subscriptionHeap.objects[i],0x10,n&32?reference:nullptr);
      }
    }
    subscriptionLifetimeEnv.mutation=uint32_t(rng())&31;
    //A growth callback needs a real nonnull row table; absent tables remain native no-write inputs.
    if(!Load<uint8_t*>(subscriptionHeap.state,0))subscriptionLifetimeEnv.mutation&=~4u;
    subscriptionLifetimeEnv.calls.clear();subscriptionLifetimeEnv.p0=subscriptionLifetimeEnv.p16=subscriptionLifetimeEnv.unregisters=subscriptionLifetimeEnv.badBoundary=0;
    const auto before=subscriptionHeap;const auto beforeReferences=subscriptionReferenceHeap;const unsigned mode=n%3;
    if(mode==0)destroy(subscriptionHeap.entries[n%2]);else if(mode==1)reset(subscriptionHeap.state);else release(subscriptionHeap.state);
    const auto expected=subscriptionHeap;const auto expectedReferences=subscriptionReferenceHeap;const auto calls=subscriptionLifetimeEnv.calls;const auto nativeBoundary=subscriptionLifetimeEnv.badBoundary;
    if(actualUnregister)for(unsigned i=0;i<4;++i)actualRemoved+=Load<uint32_t>(beforeReferences.references[i],0x30)-Load<uint32_t>(expectedReferences.references[i],0x30);
    p0+=subscriptionLifetimeEnv.p0;p16+=subscriptionLifetimeEnv.p16;unregisters+=subscriptionLifetimeEnv.unregisters;
    repopulated+=(subscriptionLifetimeEnv.mutation&16)&&subscriptionLifetimeEnv.p16>count;
    subscriptionHeap=before;subscriptionReferenceHeap=beforeReferences;subscriptionLifetimeEnv.calls.clear();subscriptionLifetimeEnv.badBoundary=0;
    if(mode==0)DestroyAudioSubscriptionEntry(std::span<uint8_t,0x20>(subscriptionHeap.entries[n%2],0x20),subscriptionLifetimeEnv);
    else if(mode==1)ResetAudioSubscriptionState(std::span<uint8_t,0x18>(subscriptionHeap.state,0x18),vtable,subscriptionLifetimeEnv);
    else ReleaseAudioSubscriptions(std::span<uint8_t,0x30>(subscriptionHeap.state,0x30),vtable,subscriptionLifetimeEnv);
    check(std::memcmp(&subscriptionHeap,&expected,sizeof expected)==0&&
      std::memcmp(&subscriptionReferenceHeap,&expectedReferences,sizeof expectedReferences)==0,n,"whole nested heap/state/rows/references");
    check(subscriptionLifetimeEnv.calls==calls,n,"heap/registry service args/order");
    check(!nativeBoundary&&!subscriptionLifetimeEnv.badBoundary,n,"actual metadata/registry/pool bindings");
  }
  check(p0&&p16&&(actualUnregister?actualRemoved:unregisters)&&empty&&negative&&repopulated,40000,"coverage");
  std::printf("subscription-lifetime%s:40000 original entry/reset/deferred roots/%zu pool0/%zu pool16/%zu unregisters/%zu empty/%zu negativecounts/%zu secondpassobjects/%zu added checks/%zu mismatches\n",
              actualUnregister?"-actual-registry":"",p0,p16,unregisters,empty,negative,repopulated,checks,bad);
  if(actualUnregister)std::printf("subscription-lifetime-actual-registry:%zu original observer removals/zero controlled registry answers\n",actualRemoved);
  subscriptionLifetimeEnv.actualUnregister=false;
  totalChecks+=checks;return bad;
}

size_t SubscriptionUnregisters(ts::Oracle& o,size_t& totalChecks) {
  const auto native=o.fn<MSABI uint32_t(*)(const void*,void*,const void*)>(0x4d8a300);
  std::mt19937_64 rng(0xd8a300);
  size_t checks=0,bad=0,found=0,missing=0,last=0,duplicates=0,nullObjects=0,empty=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks;if(!equal&&bad++<12)std::printf("subscription-unregister case%u %s differs\n",n,label);
  };
  for(unsigned n=0;n<100000;++n) {
    auto* raw=reinterpret_cast<uint8_t*>(&subscriptionReferenceHeap);
    for(size_t i=0;i<sizeof subscriptionReferenceHeap;++i)raw[i]=uint8_t(rng());
    auto* reference=subscriptionReferenceHeap.references[0];const uint32_t count=n%6;
    auto* data=count||n&1?subscriptionReferenceHeap.observers[0]:nullptr;
    Store(reference,0x28,data);Store(reference,0x30,count);empty+=!count;
    const void* object=n%7?subscriptionHeap.objects[n%4]:nullptr;nullObjects+=!object;
    unsigned matches=0;
    for(unsigned i=0;i<5;++i) {
      const unsigned choice=unsigned(rng()%5);auto* observer=choice==4?nullptr:subscriptionHeap.objects[choice];
      subscriptionReferenceHeap.observers[0][i]=observer;matches+=i<count&&observer==object;
    }
    duplicates+=matches>1;last+=count&&data[count-1]==object;
    const auto before=subscriptionReferenceHeap;
    const uint32_t want=native(subscriptionHeap.registry,reference,object);const auto expected=subscriptionReferenceHeap;
    found+=want==1;missing+=want==2;subscriptionReferenceHeap=before;
    const uint32_t got=UnregisterAudioSubscriptionObject(std::span<uint8_t,0x34>(reference,0x34),object);
    check(want==got,n,"status");check(std::memcmp(&subscriptionReferenceHeap,&expected,sizeof expected)==0,n,"entire references/slots/unusedtail");
  }
  check(found&&missing&&last&&duplicates&&nullObjects&&empty,100000,"coverage");
  std::printf("subscription-unregister:100000 original pointer-list roots/%zu found/%zu missing/%zu lastmatches/%zu duplicates/%zu nullobjects/%zu empty/%zu added checks/%zu mismatches\n",
              found,missing,last,duplicates,nullObjects,empty,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) SubscriptionRemovalHeap {
  uint8_t guard[16],active[24],arrays[2][4][32],info[48],scratch[48],removed[48],node[0x60],tail[16];
} subscriptionRemovalHeap;
struct SubscriptionRemovalEnv : AudioSubscriptionRemovalEnv {
  uint32_t mutation=0;bool result=false,composition=false;
  uint8_t* active=nullptr;uint8_t* deferred=nullptr;
  uint8_t* info=nullptr;uint8_t* scratch=nullptr;uint8_t* removed=nullptr;
  size_t badBoundary=0,entryCalls=0,p0=0,p16=0;
  std::vector<std::array<uint64_t,8>> calls;
  void Log(uint32_t kind,uint64_t a,uint64_t b=0,uint64_t c=0,uint64_t d=0,uint64_t e=0) {
    calls.push_back({kind,a,b,c,d,e,
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionRemovalHeap),sizeof subscriptionRemovalHeap}),
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionHeap),sizeof subscriptionHeap})^
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionReferenceHeap),sizeof subscriptionReferenceHeap})});
  }
  bool RemoveSubscriptionEntry(std::span<uint8_t,32> entry,std::span<uint8_t,48> deferred,
      std::span<const uint8_t,40> infoTail,std::span<uint8_t,48> work,std::span<uint8_t,40> removedTail) override {
    if(composition) {scratch=work.data();removed=removedTail.data()-8;badBoundary+=scratch!=removed;}
    Log(32,uint64_t(entry.data()),uint64_t(deferred.data()),uint64_t(infoTail.data()),
      composition?DefinedObserverInfo(work):uint64_t(work.data()),
      composition?DefinedObserverInfo(std::span<const uint8_t,48>(removed,48)):uint64_t(removedTail.data()));
    badBoundary+=deferred.data()!=this->deferred||infoTail.data()!=info+8||work.data()!=scratch||removedTail.data()!=removed+8;
    bool real=false;for(auto& array:subscriptionRemovalHeap.arrays)for(auto& row:array)real|=entry.data()==row;badBoundary+=!real;
    ++entryCalls;
    if(mutation&1) {
      auto* data=Load<uint8_t*>(active,8);
      auto* next=data==subscriptionRemovalHeap.arrays[0][0]?subscriptionRemovalHeap.arrays[1][0]:subscriptionRemovalHeap.arrays[0][0];
      std::memcpy(next,data,sizeof subscriptionRemovalHeap.arrays[0]);Store(active,8,next);
    }
    if(mutation&2)Store(active,0x10,uint32_t(4));
    if(mutation&4) {
      Store(info,0,uint64_t(0));Store(info,8,uint32_t(0));Store(info,0x10,uint32_t(0));
      info[0x18]=info[0x20]=0xff;Store(info,0x28,uint64_t(0));
    }
    if(mutation&8)Store(scratch,0,uint64_t(0x12345678));
    if(mutation&16)active[4]=0;
    if(mutation&32)Store(info,0,uint64_t(30));
    removedTail[0x19]^=0x37;
    return result;
  }
  void FreeSubscriptionResource(uint32_t pool,uint8_t* resource) override {
    badBoundary+=pool!=0&&pool!=16;Log(pool,uint64_t(resource));
    if(pool==0)++p0;else ++p16;
    if(mutation&64)Store(deferred,0x10,uint16_t(0x7ed3));
    if((mutation&128)&&resource==subscriptionHeap.objects[0])Store(active,2,uint16_t(2));
    if((mutation&256)&&resource==Load<uint8_t*>(active,8))Store(active,0x10,uint32_t(2));
  }
  void UnregisterSubscriptionObject(uint8_t* reference,uint8_t* object) override {
    UnregisterAudioSubscriptionObject(std::span<uint8_t,0x34>(reference,0x34),object);
  }
} subscriptionRemovalEnv;
MSABI bool RemoveSubscriptionEntry(uint8_t* entry,uint8_t* deferred,const uint8_t* info,uint8_t* scratch,uint8_t* removed) {
  return subscriptionRemovalEnv.RemoveSubscriptionEntry(std::span<uint8_t,32>(entry,32),std::span<uint8_t,48>(deferred,48),
    std::span<const uint8_t,40>(info,40),std::span<uint8_t,48>(scratch,48),std::span<uint8_t,40>(removed,40));
}
MSABI void FreeRemovedSubscriptionResource(uint32_t pool,uint8_t* resource) {subscriptionRemovalEnv.FreeSubscriptionResource(pool,resource);}
struct SubscriptionRemovalObserverEnv : AudioPlayingObserverEnv {
  const void* vtable=nullptr;size_t releases=0;
  void EnterRegistry(const void*) override {std::abort();}
  void LeaveRegistry(const void*) override {std::abort();}
  void SignalRegistry(const void*) override {std::abort();}
  void RemoveEventSubscriptions(uint8_t*,uint8_t,std::span<const uint8_t,48>) override {std::abort();}
  void DestroyObserverContext(uint8_t*) override {std::abort();}
  void RemoveSubscriptions(uint8_t* active,uint8_t* deferred,std::span<const uint8_t,48> info,std::span<uint8_t,48> empty) override {
    RemoveAudioSubscriptions(std::span<uint8_t,24>(active,24),std::span<uint8_t,48>(deferred,48),info,empty,empty,vtable,subscriptionRemovalEnv);
  }
  void ReleaseSubscriptions(uint8_t* deferred) override {
    ++releases;ReleaseAudioSubscriptions(std::span<uint8_t,48>(deferred,48),vtable,subscriptionRemovalEnv);
  }
} subscriptionRemovalObserverEnv;
size_t SubscriptionRemovals(ts::Oracle& o,size_t& totalChecks,bool composition=false) {
  //Only the unported property matcher and actual heap remain controlled. All parent/lookup/erase/reset/tree/registry bodies are original.
  o.exe.ref<std::array<uint8_t,12>>(0x4e19060)=subscriptionRemovalOriginal;
  o.exe.ref<std::array<uint8_t,12>>(0x4d8a300)=subscriptionUnregisterOriginal;
  o.exe.patch_jump(0x4e18940,reinterpret_cast<const void*>(&RemoveSubscriptionEntry));
  o.exe.patch_jump(0x4cec920,reinterpret_cast<const void*>(&FreeRemovedSubscriptionResource));
  o.exe.set_import("vcruntime140.dll!memmove",o.crt<const void*>("memmove"));
  const auto find=o.fn<MSABI uint8_t*(*)(uint8_t*,uint64_t)>(0x4e1a210);
  const auto erase=o.fn<MSABI bool(*)(uint8_t*,uint64_t)>(0x4e1d0d0);
  const auto reset=o.fn<MSABI void(*)(uint8_t*)>(0x4e1ca80);
  const auto remove=o.fn<MSABI bool(*)(uint8_t*,uint8_t*,const uint8_t*,uint8_t*,uint8_t*)>(0x4e19060);
  const auto outer=o.fn<MSABI void(*)(uint8_t*,const uint8_t*)>(0x4e1d230);
  const auto* vtable=reinterpret_cast<const void*>(o.exe.base+0x8c20d30);
  std::mt19937_64 rng(0xe19060);
  subscriptionRemovalObserverEnv.vtable=vtable;subscriptionRemovalEnv.composition=composition;
  size_t checks=0,bad=0,finds=0,erases=0,entries=0,freelist=0,p0=0,p16=0,aliases=0,relocations=0,negative=0,actualRemoved=0,liveFreeCounts=0,releases=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {
    ++checks;if(!equal&&bad++<12)std::printf("subscription-removal case%u %s differs\n",n,label);
  };
  const unsigned cases=composition?30000:100000;
  for(unsigned n=0;n<cases;++n) {
    auto fill=[&](auto& heap) {auto* bytes=reinterpret_cast<uint8_t*>(&heap);for(size_t i=0;i<sizeof heap;++i)bytes[i]=uint8_t(rng());};
    fill(subscriptionRemovalHeap);fill(subscriptionHeap);fill(subscriptionReferenceHeap);
    auto* active=subscriptionRemovalHeap.active;auto* deferred=subscriptionHeap.state;
    const unsigned mode=composition?3:n%4;const uint32_t count=uint32_t(rng()%5);
    Store(active,8,count||n&8?subscriptionRemovalHeap.arrays[0][0]:nullptr);Store(active,0x10,count);Store(active,0x14,uint32_t(4));
    Store(active,2,uint16_t(0));active[4]=uint8_t(n%3!=0);
    for(unsigned entry=0;entry<4;++entry) {
      auto* row=subscriptionRemovalHeap.arrays[0][entry];Store(row,0,uint64_t((entry+1)*10));
      Store(row,0x10,entry<2?subscriptionHeap.levels[entry][0][0]:nullptr);Store(row,0x18,uint32_t(entry<2?rng()%3:0));Store(row,0x1c,uint32_t(2));
      if(entry<2)for(unsigned depth=0;depth<4;++depth)for(unsigned index=0;index<(2u<<depth);++index) {
        auto* node=subscriptionHeap.levels[entry][depth][index];const uint32_t children=uint32_t(rng()%3);
        auto* data=depth<3?subscriptionHeap.levels[entry][depth+1][index*2]:subscriptionHeap.leaves[entry][index];
        Store(node,8,children||n&16?data:nullptr);Store(node,0x10,children);Store(node,0x14,uint32_t(2));
      }
    }
    std::memcpy(subscriptionRemovalHeap.arrays[1],subscriptionRemovalHeap.arrays[0],sizeof subscriptionRemovalHeap.arrays[0]);
    Store(subscriptionHeap.state,0,subscriptionHeap.rows[0]+0);Store(subscriptionHeap.state,8,uint32_t(3));Store(subscriptionHeap.state,0xc,uint32_t(3));
    Store(subscriptionHeap.state,0x10,uint16_t(rng()));
    for(unsigned i=0;i<3;++i) {
      Store(subscriptionHeap.rows[i],0,n&(1u<<i)?subscriptionHeap.objects[i]:nullptr);
      Store(subscriptionHeap.rows[i],8,subscriptionHeap.rowData[i]+0);Store(subscriptionHeap.rows[i],0x10,uint32_t(rng()%4));Store(subscriptionHeap.rows[i],0x14,uint32_t(4));
      auto* reference=subscriptionReferenceHeap.references[i];Store(reference,0x28,static_cast<uint8_t**>(subscriptionReferenceHeap.observers[i]));Store(reference,0x30,uint32_t(3));
      for(unsigned k=0;k<5;++k)subscriptionReferenceHeap.observers[i][k]=subscriptionHeap.objects[(i+k)%4];
      Store(subscriptionHeap.objects[i],0x10,n&32?reference:nullptr);
    }
    uint64_t key=n%7==0?uint64_t(0):n%7==1?UINT64_MAX:n%7==2?uint64_t(25):uint64_t((rng()%4+1)*10);
    auto* info=subscriptionRemovalHeap.info;auto* scratch=subscriptionRemovalHeap.scratch;auto* removed=n%3?subscriptionRemovalHeap.removed:scratch;
    if(n%13==0)info=removed;
    Store(info,0,key);Store(info,8,uint32_t(0));Store(info,0x10,uint32_t(0));info[0x18]=info[0x20]=0xff;Store(info,0x28,uint64_t(0));
    if(n%11==0)info[0x20]=0;
    if(composition) {
      std::memcpy(subscriptionRemovalHeap.node+0x30,subscriptionHeap.state,48);
      std::memcpy(subscriptionRemovalHeap.node+0x48,active,24);
      active=subscriptionRemovalHeap.node+0x48;deferred=subscriptionRemovalHeap.node+0x30;
    }
    subscriptionRemovalEnv.mutation=uint32_t(rng())&511u;subscriptionRemovalEnv.result=n%5!=0;
    subscriptionRemovalEnv.info=info;subscriptionRemovalEnv.scratch=scratch;subscriptionRemovalEnv.removed=removed;
    subscriptionRemovalEnv.active=active;subscriptionRemovalEnv.deferred=deferred;
    aliases+=removed==scratch||info==removed;
    //Negative signed counts are legal no-iteration inputs only on the all-entry branch.
    if(mode==3&&!key&&n%17==0) {Store(active,0x10,UINT32_MAX);++negative;}
    const auto before=subscriptionRemovalHeap;const auto beforeHeap=subscriptionHeap;const auto beforeReferences=subscriptionReferenceHeap;
    const size_t activeOffset=active-reinterpret_cast<uint8_t*>(&subscriptionRemovalHeap);
    const auto clear=[&] {subscriptionRemovalEnv.calls.clear();subscriptionRemovalEnv.badBoundary=subscriptionRemovalEnv.entryCalls=subscriptionRemovalEnv.p0=subscriptionRemovalEnv.p16=0;
      subscriptionRemovalObserverEnv.releases=0;};
    clear();uint64_t want=0;
    if(composition)outer(subscriptionRemovalHeap.node,info);
    else if(mode==0)want=uint64_t(find(active+8,key));else if(mode==1)want=erase(active+8,key);
    else if(mode==2)reset(subscriptionHeap.rows[0]);else want=remove(active,deferred,info,scratch,removed);
    const auto expected=subscriptionRemovalHeap;const auto expectedHeap=subscriptionHeap;const auto expectedReferences=subscriptionReferenceHeap;
    const auto calls=subscriptionRemovalEnv.calls;const auto boundary=subscriptionRemovalEnv.badBoundary;
    finds+=mode==0&&want;erases+=mode==1&&want;entries+=subscriptionRemovalEnv.entryCalls;p0+=subscriptionRemovalEnv.p0;p16+=subscriptionRemovalEnv.p16;
    const auto* beforeActive=reinterpret_cast<const uint8_t*>(&before)+activeOffset;
    const auto* expectedActive=reinterpret_cast<const uint8_t*>(&expected)+activeOffset;
    const auto* beforeDeferred=composition?before.node+0x30:beforeHeap.state;
    const auto* expectedDeferred=composition?expected.node+0x30:expectedHeap.state;
    relocations+=Load<uint8_t*>(beforeActive,8)!=Load<uint8_t*>(expectedActive,8)&&subscriptionRemovalEnv.entryCalls;
    freelist+=mode==3&&expectedActive[4]==0&&Load<uint16_t>(beforeDeferred,0x10)!=Load<uint16_t>(expectedDeferred,0x10);
    liveFreeCounts+=mode==3&&(subscriptionRemovalEnv.mutation&256)&&Load<uint32_t>(expectedActive,0x10)==2&&!Load<uint8_t*>(expectedActive,8);
    for(unsigned i=0;i<3;++i)actualRemoved+=Load<uint32_t>(beforeReferences.references[i],0x30)-Load<uint32_t>(expectedReferences.references[i],0x30);
    subscriptionRemovalHeap=before;subscriptionHeap=beforeHeap;subscriptionReferenceHeap=beforeReferences;clear();uint64_t got=0;
    if(composition)RemoveAudioObserverSubscriptions(std::span<uint8_t,0x60>(subscriptionRemovalHeap.node,0x60),std::span<const uint8_t,48>(info,48),subscriptionRemovalObserverEnv);
    else if(mode==0)got=uint64_t(FindAudioSubscriptionEntry(std::span<uint8_t,16>(active+8,16),key));
    else if(mode==1)got=EraseAudioSubscriptionEntry(std::span<uint8_t,16>(active+8,16),key);
    else if(mode==2)ResetAudioSubscriptionRow(std::span<uint8_t,40>(subscriptionHeap.rows[0],40),vtable,subscriptionRemovalEnv);
    else got=RemoveAudioSubscriptions(std::span<uint8_t,24>(active,24),std::span<uint8_t,48>(deferred,48),
      std::span<const uint8_t,48>(info,48),std::span<uint8_t,48>(scratch,48),std::span<uint8_t,48>(removed,48),vtable,subscriptionRemovalEnv);
    check(want==got,n,"native result/pointer");
    check(std::memcmp(&subscriptionRemovalHeap,&expected,sizeof expected)==0&&std::memcmp(&subscriptionHeap,&expectedHeap,sizeof expectedHeap)==0&&
      std::memcmp(&subscriptionReferenceHeap,&expectedReferences,sizeof expectedReferences)==0,n,"whole arrays/descriptors/tree/rows/observer registry/guards");
    check(calls==subscriptionRemovalEnv.calls,n,"required property-matcher/heap args/order/whole-state snapshots");
    check(!boundary&&!subscriptionRemovalEnv.badBoundary,n,"actual property/heap/metadata bindings");
    releases+=subscriptionRemovalObserverEnv.releases;
  }
  check((composition?releases:finds&&erases)&&entries&&freelist&&p0&&p16&&aliases&&relocations&&negative&&actualRemoved&&liveFreeCounts,cases,"coverage");
  std::printf("subscription-removal%s:%u original roots/%zu finds/%zu erases/%zu propertycalls/%zu freelists/%zu pool0/%zu pool16/%zu aliases/%zu relocations/%zu negativecounts/%zu actualunregisters/%zu livefreecounts/%zu releases/%zu added checks/%zu mismatches\n",
    composition?"-observer":"",cases,finds,erases,entries,freelist,p0,p16,aliases,relocations,negative,actualRemoved,liveFreeCounts,releases,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) SubscriptionPropertyHeap {
  uint8_t guard[16],active[24],entries[2][32],properties[2][2][4][24],info[48],scratch[48],removed[48],tail[16];
} subscriptionPropertyHeap;
struct SubscriptionPropertyEnv : AudioSubscriptionRemovalEnv,AudioSubscriptionPropertyRemovalEnv {
  const void* vtable=nullptr;uint8_t* info=nullptr;uint8_t* scratch=nullptr;uint8_t* removed=nullptr;
  uint32_t mutation=0;bool result=false;
  size_t badBoundary=0,propertyCalls=0,p0=0,p16=0;
  std::vector<std::array<uint64_t,8>> calls;
  void Log(uint32_t kind,uint64_t a,uint64_t b=0,uint64_t c=0,uint64_t d=0,uint64_t e=0) {
    calls.push_back({kind,a,b,c,d,e,
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionPropertyHeap),sizeof subscriptionPropertyHeap}),
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionHeap),sizeof subscriptionHeap})^
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionReferenceHeap),sizeof subscriptionReferenceHeap})});
  }
  bool RemoveSubscriptionEntry(std::span<uint8_t,32> entry,std::span<uint8_t,48> deferred,
      std::span<const uint8_t,40> infoTail,std::span<uint8_t,48> work,std::span<uint8_t,40> removedTail) override {
    return RemoveAudioSubscriptionEntry(entry,deferred,infoTail,work,removedTail,vtable,*this);
  }
  bool RemoveSubscriptionProperty(std::span<uint8_t,24> property,std::span<uint8_t,48> deferred,
      std::span<const uint8_t,32> infoTail,std::span<uint8_t,48> work,std::span<uint8_t,32> removedTail) override {
    Log(32,uint64_t(property.data()),uint64_t(deferred.data()),uint64_t(infoTail.data()),uint64_t(work.data()),uint64_t(removedTail.data()));
    badBoundary+=deferred.data()!=subscriptionHeap.state||infoTail.data()!=info+16||work.data()!=scratch||removedTail.data()!=removed+16;
    int owner=-1;
    for(unsigned entry=0;entry<2;++entry)for(auto& array:subscriptionPropertyHeap.properties[entry])for(auto& row:array)
      if(row==property.data())owner=int(entry);
    if(owner<0) {++badBoundary;return false;}
    ++propertyCalls;auto* root=subscriptionPropertyHeap.entries[owner];
    if(mutation&1) {
      auto* data=Load<uint8_t*>(root,0x10);
      auto* next=data==subscriptionPropertyHeap.properties[owner][0][0]?subscriptionPropertyHeap.properties[owner][1][0]:subscriptionPropertyHeap.properties[owner][0][0];
      std::memcpy(next,data,sizeof subscriptionPropertyHeap.properties[0][0]);Store(root,0x10,next);
    }
    if(mutation&2)Store(root,0x18,uint32_t(4));
    if(mutation&4) {
      Store(info,8,uint32_t(0));Store(info,0x10,uint32_t(0));info[0x18]=info[0x20]=0xff;Store(info,0x28,uint64_t(0));
    }
    if(mutation&8)Store(scratch,0,uint64_t(0x12345678));
    if(mutation&16)root[0xa]=0;
    if(mutation&32)Store(info,8,uint32_t(30));
    removedTail[0x19]^=0x27;return result;
  }
  void FreeSubscriptionResource(uint32_t pool,uint8_t* resource) override {
    badBoundary+=pool!=0&&pool!=16;Log(pool,uint64_t(resource));if(pool==0)++p0;else ++p16;
    if(mutation&64)Store(subscriptionHeap.state,0x10,uint16_t(0x736b));
    if((mutation&128)&&resource==subscriptionHeap.objects[0])for(auto& entry:subscriptionPropertyHeap.entries)Store(entry,8,uint16_t(2));
    if(mutation&256)for(auto& entry:subscriptionPropertyHeap.entries)
      if(resource==Load<uint8_t*>(entry,0x10))Store(entry,0x18,uint32_t(2));
  }
  void UnregisterSubscriptionObject(uint8_t* reference,uint8_t* object) override {
    UnregisterAudioSubscriptionObject(std::span<uint8_t,0x34>(reference,0x34),object);
  }
} subscriptionPropertyEnv;
MSABI bool RemoveSubscriptionProperty(uint8_t* property,uint8_t* deferred,const uint8_t* info,uint8_t* scratch,uint8_t* removed) {
  return subscriptionPropertyEnv.RemoveSubscriptionProperty(std::span<uint8_t,24>(property,24),std::span<uint8_t,48>(deferred,48),
    std::span<const uint8_t,32>(info,32),std::span<uint8_t,48>(scratch,48),std::span<uint8_t,32>(removed,32));
}
MSABI void FreeSubscriptionPropertyResource(uint32_t pool,uint8_t* resource) {subscriptionPropertyEnv.FreeSubscriptionResource(pool,resource);}
size_t SubscriptionProperties(ts::Oracle& o,size_t& totalChecks) {
  //Actual outer parent->4e18940->query/erase/cache/row/registry. Only lower4e18d10 and heap are controlled.
  o.exe.ref<std::array<uint8_t,12>>(0x4e18940)=subscriptionEntryRemovalOriginal;
  o.exe.patch_jump(0x4e18d10,reinterpret_cast<const void*>(&RemoveSubscriptionProperty));
  o.exe.patch_jump(0x4cec920,reinterpret_cast<const void*>(&FreeSubscriptionPropertyResource));
  const auto find=o.fn<MSABI uint8_t*(*)(uint8_t*,uint32_t)>(0x4e1a0c0);
  const auto erase=o.fn<MSABI bool(*)(uint8_t*,uint32_t)>(0x4e1d010);
  const auto destroy=o.fn<MSABI void(*)(uint8_t*)>(0x4e1c790);
  const auto remove=o.fn<MSABI bool(*)(uint8_t*,uint8_t*,const uint8_t*,uint8_t*,uint8_t*)>(0x4e18940);
  const auto parent=o.fn<MSABI bool(*)(uint8_t*,uint8_t*,const uint8_t*,uint8_t*,uint8_t*)>(0x4e19060);
  const auto* vtable=reinterpret_cast<const void*>(o.exe.base+0x8c20d30);subscriptionPropertyEnv.vtable=vtable;
  std::mt19937_64 rng(0xe18940);
  size_t checks=0,bad=0,finds=0,erases=0,properties=0,freelist=0,p0=0,p16=0,aliases=0,relocations=0,negative=0,actualRemoved=0,liveFreeCounts=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {++checks;if(!equal&&bad++<12)std::printf("subscription-property case%u %s differs\n",n,label);};
  for(unsigned n=0;n<100000;++n) {
    auto fill=[&](auto& heap) {auto* bytes=reinterpret_cast<uint8_t*>(&heap);for(size_t i=0;i<sizeof heap;++i)bytes[i]=uint8_t(rng());};
    fill(subscriptionPropertyHeap);fill(subscriptionHeap);fill(subscriptionReferenceHeap);
    const unsigned mode=n%5,owner=n%2;auto* active=subscriptionPropertyHeap.active;auto* entry=subscriptionPropertyHeap.entries[owner];
    Store(active,2,uint16_t(0));active[4]=uint8_t(n%3!=0);Store(active,8,subscriptionPropertyHeap.entries[0]+0);
    Store(active,0x10,uint32_t(rng()%3));Store(active,0x14,uint32_t(2));
    for(unsigned e=0;e<2;++e) {
      auto* root=subscriptionPropertyHeap.entries[e];Store(root,0,uint64_t((e+1)*40));Store(root,8,uint16_t(0));root[0xa]=uint8_t(n%3!=0);
      const uint32_t count=uint32_t(rng()%5);Store(root,0x10,count||n&8?subscriptionPropertyHeap.properties[e][0][0]:nullptr);
      Store(root,0x18,count);Store(root,0x1c,uint32_t(4));
      for(unsigned i=0;i<4;++i) {
        auto* property=subscriptionPropertyHeap.properties[e][0][i];Store(property,0,uint32_t((i+1)*10));
        Store(property,8,subscriptionHeap.levels[e][0][i]+0);Store(property,0x10,uint32_t(rng()%2));Store(property,0x14,uint32_t(1));
      }
      std::memcpy(subscriptionPropertyHeap.properties[e][1],subscriptionPropertyHeap.properties[e][0],sizeof subscriptionPropertyHeap.properties[e][0]);
      for(unsigned depth=0;depth<3;++depth)for(unsigned i=0;i<(4u<<depth);++i) {
        auto* node=subscriptionHeap.levels[e][depth][i];const uint32_t count=uint32_t(rng()%3);
        auto* data=depth<2?subscriptionHeap.levels[e][depth+1][i*2]:subscriptionHeap.leaves[e][i];
        Store(node,8,count||n&16?data:nullptr);Store(node,0x10,count);Store(node,0x14,uint32_t(2));
      }
    }
    Store(subscriptionHeap.state,0,subscriptionHeap.rows[0]+0);Store(subscriptionHeap.state,8,uint32_t(3));Store(subscriptionHeap.state,0xc,uint32_t(3));
    Store(subscriptionHeap.state,0x10,uint16_t(rng()));
    for(unsigned i=0;i<3;++i) {
      Store(subscriptionHeap.rows[i],0,n&(1u<<i)?subscriptionHeap.objects[i]:nullptr);
      Store(subscriptionHeap.rows[i],8,subscriptionHeap.rowData[i]+0);Store(subscriptionHeap.rows[i],0x10,uint32_t(rng()%4));Store(subscriptionHeap.rows[i],0x14,uint32_t(4));
      auto* reference=subscriptionReferenceHeap.references[i];Store(reference,0x28,static_cast<uint8_t**>(subscriptionReferenceHeap.observers[i]));Store(reference,0x30,uint32_t(3));
      for(unsigned k=0;k<5;++k)subscriptionReferenceHeap.observers[i][k]=subscriptionHeap.objects[(i+k)%4];
      Store(subscriptionHeap.objects[i],0x10,n&32?reference:nullptr);
    }
    const uint32_t key=n%7==0?0:n%7==1?UINT32_MAX:n%7==2?25:uint32_t((rng()%4+1)*10);
    auto* info=subscriptionPropertyHeap.info;auto* scratch=subscriptionPropertyHeap.scratch;auto* removed=n%3?subscriptionPropertyHeap.removed:scratch;
    if(n%13==0)info=removed;aliases+=removed==scratch||info==removed;
    Store(info,0,n%7?uint64_t((owner+1)*40):uint64_t(0));Store(info,8,key);Store(info,0x10,uint32_t(0));info[0x18]=info[0x20]=0xff;Store(info,0x28,uint64_t(0));
    if(n%11==0)info[0x20]=0;
    if(mode==3&&!key&&n%17==0) {Store(entry,0x18,UINT32_MAX);++negative;}
    subscriptionPropertyEnv.info=info;subscriptionPropertyEnv.scratch=scratch;subscriptionPropertyEnv.removed=removed;
    subscriptionPropertyEnv.mutation=uint32_t(rng())&511u;subscriptionPropertyEnv.result=n%3!=0;
    const auto before=subscriptionPropertyHeap;const auto beforeHeap=subscriptionHeap;const auto beforeReferences=subscriptionReferenceHeap;
    const auto clear=[&] {subscriptionPropertyEnv.calls.clear();subscriptionPropertyEnv.badBoundary=subscriptionPropertyEnv.propertyCalls=subscriptionPropertyEnv.p0=subscriptionPropertyEnv.p16=0;};
    clear();uint64_t want=0;
    if(mode==0)want=uint64_t(find(entry+0x10,key));else if(mode==1)want=erase(entry+0x10,key);
    else if(mode==2)destroy(subscriptionPropertyHeap.properties[owner][0][n%4]);
    else if(mode==3)want=remove(entry,subscriptionHeap.state,info+8,scratch,removed+8);
    else want=parent(active,subscriptionHeap.state,info,scratch,removed);
    const auto expected=subscriptionPropertyHeap;const auto expectedHeap=subscriptionHeap;const auto expectedReferences=subscriptionReferenceHeap;
    const auto calls=subscriptionPropertyEnv.calls;const auto boundary=subscriptionPropertyEnv.badBoundary;
    finds+=mode==0&&want;erases+=mode==1&&want;properties+=subscriptionPropertyEnv.propertyCalls;p0+=subscriptionPropertyEnv.p0;p16+=subscriptionPropertyEnv.p16;
    for(unsigned e=0;e<2;++e) {
      relocations+=Load<uint8_t*>(before.entries[e],0x10)!=Load<uint8_t*>(expected.entries[e],0x10)&&subscriptionPropertyEnv.propertyCalls;
      liveFreeCounts+=(subscriptionPropertyEnv.mutation&256)&&Load<uint32_t>(expected.entries[e],0x18)==2&&!Load<uint8_t*>(expected.entries[e],0x10);
    }
    freelist+=expected.entries[owner][0xa]==0&&Load<uint16_t>(beforeHeap.state,0x10)!=Load<uint16_t>(expectedHeap.state,0x10);
    for(unsigned i=0;i<3;++i)actualRemoved+=Load<uint32_t>(beforeReferences.references[i],0x30)-Load<uint32_t>(expectedReferences.references[i],0x30);
    subscriptionPropertyHeap=before;subscriptionHeap=beforeHeap;subscriptionReferenceHeap=beforeReferences;clear();uint64_t got=0;
    if(mode==0)got=uint64_t(FindAudioSubscriptionProperty(std::span<uint8_t,16>(entry+0x10,16),key));
    else if(mode==1)got=EraseAudioSubscriptionProperty(std::span<uint8_t,16>(entry+0x10,16),key);
    else if(mode==2)DestroyAudioSubscriptionProperty(std::span<uint8_t,24>(subscriptionPropertyHeap.properties[owner][0][n%4],24),static_cast<AudioSubscriptionPropertyRemovalEnv&>(subscriptionPropertyEnv));
    else if(mode==3)got=RemoveAudioSubscriptionEntry(std::span<uint8_t,32>(entry,32),std::span<uint8_t,48>(subscriptionHeap.state,48),
      std::span<const uint8_t,40>(info+8,40),std::span<uint8_t,48>(scratch,48),std::span<uint8_t,40>(removed+8,40),vtable,subscriptionPropertyEnv);
    else got=RemoveAudioSubscriptions(std::span<uint8_t,24>(active,24),std::span<uint8_t,48>(subscriptionHeap.state,48),
      std::span<const uint8_t,48>(info,48),std::span<uint8_t,48>(scratch,48),std::span<uint8_t,48>(removed,48),vtable,subscriptionPropertyEnv);
    check(want==got,n,"native result/pointer");
    check(std::memcmp(&subscriptionPropertyHeap,&expected,sizeof expected)==0&&std::memcmp(&subscriptionHeap,&expectedHeap,sizeof expectedHeap)==0&&
      std::memcmp(&subscriptionReferenceHeap,&expectedReferences,sizeof expectedReferences)==0,n,"whole entries/properties/descriptors/tree/free-list/registry/guards");
    check(calls==subscriptionPropertyEnv.calls,n,"required lower-matcher/heap args/order/whole-state snapshots");
    check(!boundary&&!subscriptionPropertyEnv.badBoundary,n,"actual property/heap/metadata bindings");
  }
  check(finds&&erases&&properties&&freelist&&p0&&p16&&aliases&&relocations&&negative&&actualRemoved&&liveFreeCounts,100000,"coverage");
  std::printf("subscription-property:100000 original query/erase/cache/entry/parent roots/%zu finds/%zu erases/%zu lowercalls/%zu freelists/%zu pool0/%zu pool16/%zu aliases/%zu relocations/%zu negativecounts/%zu actualunregisters/%zu livefreecounts/%zu added checks/%zu mismatches\n",
    finds,erases,properties,freelist,p0,p16,aliases,relocations,negative,actualRemoved,liveFreeCounts,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) SubscriptionValueHeap {
  uint8_t guard[16],values[2][4][2][4][24],branches[2][4][4][2][24],
    leaves[2][4][4][2][2][24],buffers[2][4][4][2][2][16],tail[16];
} subscriptionValueHeap;
struct SubscriptionValueEnv : SubscriptionPropertyEnv,AudioSubscriptionValueRemovalEnv {
  void UnregisterSubscriptionObject(uint8_t* reference,uint8_t* object) override {
    UnregisterAudioSubscriptionObject(std::span<uint8_t,0x34>(reference,0x34),object);
  }
  void Log(uint32_t kind,uint64_t a,uint64_t b=0,uint64_t c=0,uint64_t d=0,uint64_t e=0) {
    calls.push_back({kind,a,b,c,d,e,
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionPropertyHeap),sizeof subscriptionPropertyHeap})^
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionValueHeap),sizeof subscriptionValueHeap}),
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionHeap),sizeof subscriptionHeap})^
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionReferenceHeap),sizeof subscriptionReferenceHeap})});
  }
  bool RemoveSubscriptionProperty(std::span<uint8_t,24> property,std::span<uint8_t,48> deferred,
      std::span<const uint8_t,32> infoTail,std::span<uint8_t,48> work,std::span<uint8_t,32> removedTail) override {
    return RemoveAudioSubscriptionProperty(property,deferred,infoTail,work,removedTail,vtable,*this);
  }
  bool RemoveSubscriptionValue(std::span<uint8_t,24> value,std::span<uint8_t,48> deferred,
      std::span<const uint8_t,24> infoTail,std::span<uint8_t,48> work,std::span<uint8_t,24> removedTail) override {
    Log(24,uint64_t(value.data()),uint64_t(deferred.data()),uint64_t(infoTail.data()),uint64_t(work.data()),uint64_t(removedTail.data()));
    badBoundary+=deferred.data()!=subscriptionHeap.state||infoTail.data()!=info+24||work.data()!=scratch||removedTail.data()!=removed+24;
    uint8_t* root=nullptr;unsigned owner=0,property=0;
    for(unsigned e=0;e<2;++e)for(unsigned p=0;p<4;++p)for(auto& array:subscriptionValueHeap.values[e][p])for(auto& row:array)
      if(row==value.data()) {root=subscriptionPropertyHeap.properties[e][0][p];owner=e;property=p;}
    if(!root) {++badBoundary;return false;}
    ++propertyCalls;
    if(mutation&1) {
      auto* data=Load<uint8_t*>(root,8);
      auto* next=data==subscriptionValueHeap.values[owner][property][0][0]?subscriptionValueHeap.values[owner][property][1][0]:subscriptionValueHeap.values[owner][property][0][0];
      std::memcpy(next,data,sizeof subscriptionValueHeap.values[0][0][0]);Store(root,8,next);
    }
    if(mutation&2)Store(root,0x10,uint32_t(4));
    if(mutation&4) {Store(info,8,uint32_t(0));Store(info,0x10,uint32_t(0));info[0x18]=info[0x20]=0xff;Store(info,0x28,uint64_t(0));}
    if(mutation&8)Store(scratch,0,uint64_t(0x12345678));
    if(mutation&16)root[6]=0;
    if(mutation&32)Store(info,0x10,uint32_t(30));
    removedTail[0x11]^=0x27;return result;
  }
  void FreeSubscriptionResource(uint32_t pool,uint8_t* resource) override {
    badBoundary+=pool!=0&&pool!=16;Log(pool,uint64_t(resource));if(pool==0)++p0;else ++p16;
    if(mutation&64)Store(subscriptionHeap.state,0x10,uint16_t(0x736b));
    for(auto& entry:subscriptionPropertyHeap.properties)for(auto& array:entry)for(auto& property:array) {
      if((mutation&128)&&resource==subscriptionHeap.objects[0])Store(property,4,uint16_t(2));
      if((mutation&256)&&resource==Load<uint8_t*>(property,8))Store(property,0x10,uint32_t(2));
    }
  }
} subscriptionValueEnv;
MSABI bool RemoveSubscriptionValue(uint8_t* value,uint8_t* deferred,const uint8_t* info,uint8_t* scratch,uint8_t* removed) {
  return subscriptionValueEnv.RemoveSubscriptionValue(std::span<uint8_t,24>(value,24),std::span<uint8_t,48>(deferred,48),
    std::span<const uint8_t,24>(info,24),std::span<uint8_t,48>(scratch,48),std::span<uint8_t,24>(removed,24));
}
MSABI void FreeSubscriptionValueResource(uint32_t pool,uint8_t* resource) {subscriptionValueEnv.FreeSubscriptionResource(pool,resource);}
size_t SubscriptionValues(ts::Oracle& o,size_t& totalChecks) {
  //Original outer->entry->property parents and every cache/query/row/registry body remain intact.
  o.exe.ref<std::array<uint8_t,12>>(0x4e18d10)=subscriptionPropertyRemovalOriginal;
  o.exe.patch_jump(0x4e18400,reinterpret_cast<const void*>(&RemoveSubscriptionValue));
  o.exe.patch_jump(0x4cec920,reinterpret_cast<const void*>(&FreeSubscriptionValueResource));
  const auto find=o.fn<MSABI uint8_t*(*)(uint8_t*,uint32_t)>(0x4e1a010);
  const auto erase=o.fn<MSABI bool(*)(uint8_t*,uint32_t)>(0x4e1cfa0);
  const auto destroy=o.fn<MSABI void(*)(uint8_t*)>(0x4e1c380);
  const auto remove=o.fn<MSABI bool(*)(uint8_t*,uint8_t*,const uint8_t*,uint8_t*,uint8_t*)>(0x4e18d10);
  const auto entry=o.fn<MSABI bool(*)(uint8_t*,uint8_t*,const uint8_t*,uint8_t*,uint8_t*)>(0x4e18940);
  const auto parent=o.fn<MSABI bool(*)(uint8_t*,uint8_t*,const uint8_t*,uint8_t*,uint8_t*)>(0x4e19060);
  const auto* vtable=reinterpret_cast<const void*>(o.exe.base+0x8c20d30);subscriptionValueEnv.vtable=vtable;
  std::mt19937_64 rng(0xe18d10);
  size_t checks=0,bad=0,finds=0,erases=0,values=0,freelist=0,p0=0,p16=0,aliases=0,relocations=0,negative=0,actualRemoved=0,liveFreeCounts=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {++checks;if(!equal&&bad++<12)std::printf("subscription-value case%u %s differs\n",n,label);};
  for(unsigned n=0;n<100000;++n) {
    auto fill=[&](auto& heap) {auto* bytes=reinterpret_cast<uint8_t*>(&heap);for(size_t i=0;i<sizeof heap;++i)bytes[i]=uint8_t(rng());};
    fill(subscriptionValueHeap);fill(subscriptionPropertyHeap);fill(subscriptionHeap);fill(subscriptionReferenceHeap);
    const unsigned mode=n%6,owner=(n/6)%2,selected=(n/2)%4;auto* active=subscriptionPropertyHeap.active;
    auto* property=subscriptionPropertyHeap.properties[owner][0][selected];
    Store(active,2,uint16_t(0));active[4]=uint8_t(n%3!=0);Store(active,8,subscriptionPropertyHeap.entries[0]+0);
    Store(active,0x10,uint32_t(rng()%3));Store(active,0x14,uint32_t(2));
    for(unsigned e=0;e<2;++e) {
      auto* root=subscriptionPropertyHeap.entries[e];Store(root,0,uint64_t((e+1)*40));Store(root,8,uint16_t(0));root[0xa]=uint8_t(n%3!=0);
      const uint32_t count=uint32_t(rng()%5);Store(root,0x10,count||n&8?subscriptionPropertyHeap.properties[e][0][0]:nullptr);
      Store(root,0x18,count);Store(root,0x1c,uint32_t(4));
      for(unsigned p=0;p<4;++p) {
        auto* row=subscriptionPropertyHeap.properties[e][0][p];Store(row,0,uint32_t((p+1)*10));Store(row,4,uint16_t(0));row[6]=uint8_t(n%4!=0);
        const uint32_t count=uint32_t(rng()%5);Store(row,8,count||n&16?subscriptionValueHeap.values[e][p][0][0]:nullptr);
        Store(row,0x10,count);Store(row,0x14,uint32_t(4));
        for(unsigned v=0;v<4;++v) {
          auto* value=subscriptionValueHeap.values[e][p][0][v];Store(value,0,uint32_t((v+1)*10));
          Store(value,8,subscriptionValueHeap.branches[e][p][v][0]+0);Store(value,0x10,uint32_t(rng()%3));Store(value,0x14,uint32_t(2));
          for(unsigned b=0;b<2;++b) {
            auto* branch=subscriptionValueHeap.branches[e][p][v][b];const uint32_t count=uint32_t(rng()%3);
            Store(branch,8,count||n&16?subscriptionValueHeap.leaves[e][p][v][b][0]:nullptr);Store(branch,0x10,count);Store(branch,0x14,uint32_t(2));
            for(unsigned l=0;l<2;++l) {
              auto* leaf=subscriptionValueHeap.leaves[e][p][v][b][l];const uint32_t count=uint32_t(rng()%3);
              Store(leaf,8,count||n&16?subscriptionValueHeap.buffers[e][p][v][b][l]:nullptr);Store(leaf,0x10,count);Store(leaf,0x14,uint32_t(2));
            }
          }
        }
        std::memcpy(subscriptionValueHeap.values[e][p][1],subscriptionValueHeap.values[e][p][0],sizeof subscriptionValueHeap.values[e][p][0]);
      }
      std::memcpy(subscriptionPropertyHeap.properties[e][1],subscriptionPropertyHeap.properties[e][0],sizeof subscriptionPropertyHeap.properties[e][0]);
    }
    Store(subscriptionHeap.state,0,subscriptionHeap.rows[0]+0);Store(subscriptionHeap.state,8,uint32_t(3));Store(subscriptionHeap.state,0xc,uint32_t(3));
    Store(subscriptionHeap.state,0x10,uint16_t(rng()));
    for(unsigned i=0;i<3;++i) {
      Store(subscriptionHeap.rows[i],0,n&(1u<<i)?subscriptionHeap.objects[i]:nullptr);
      Store(subscriptionHeap.rows[i],8,subscriptionHeap.rowData[i]+0);Store(subscriptionHeap.rows[i],0x10,uint32_t(rng()%4));Store(subscriptionHeap.rows[i],0x14,uint32_t(4));
      auto* reference=subscriptionReferenceHeap.references[i];Store(reference,0x28,static_cast<uint8_t**>(subscriptionReferenceHeap.observers[i]));Store(reference,0x30,uint32_t(3));
      for(unsigned k=0;k<5;++k)subscriptionReferenceHeap.observers[i][k]=subscriptionHeap.objects[(i+k)%4];
      Store(subscriptionHeap.objects[i],0x10,n&32?reference:nullptr);
    }
    const uint32_t key=n%7==0?0:n%7==1?UINT32_MAX:n%7==2?25:uint32_t((rng()%4+1)*10);
    auto* info=subscriptionPropertyHeap.info;auto* scratch=subscriptionPropertyHeap.scratch;auto* removed=n%3?subscriptionPropertyHeap.removed:scratch;
    if(n%13==0)info=removed;aliases+=removed==scratch||info==removed;
    Store(info,0,n%7?uint64_t((owner+1)*40):uint64_t(0));Store(info,8,n%7?uint32_t((selected+1)*10):uint32_t(0));
    Store(info,0x10,key);info[0x18]=info[0x20]=0xff;Store(info,0x28,uint64_t(0));if(n%11==0)info[0x20]=0;
    if(mode==3&&!key&&n%17==0) {Store(property,0x10,UINT32_MAX);++negative;}
    subscriptionValueEnv.info=info;subscriptionValueEnv.scratch=scratch;subscriptionValueEnv.removed=removed;
    subscriptionValueEnv.mutation=uint32_t(rng())&511u;subscriptionValueEnv.result=n%3!=0;
    const auto before=subscriptionPropertyHeap;const auto beforeValues=subscriptionValueHeap;
    const auto beforeHeap=subscriptionHeap;const auto beforeReferences=subscriptionReferenceHeap;
    const auto clear=[&] {subscriptionValueEnv.calls.clear();subscriptionValueEnv.badBoundary=subscriptionValueEnv.propertyCalls=subscriptionValueEnv.p0=subscriptionValueEnv.p16=0;};
    clear();uint64_t want=0;
    if(mode==0)want=uint64_t(find(property+8,key));else if(mode==1)want=erase(property+8,key);
    else if(mode==2)destroy(subscriptionValueHeap.values[owner][selected][0][n%4]);
    else if(mode==3)want=remove(property,subscriptionHeap.state,info+16,scratch,removed+16);
    else if(mode==4)want=entry(subscriptionPropertyHeap.entries[owner],subscriptionHeap.state,info+8,scratch,removed+8);
    else want=parent(active,subscriptionHeap.state,info,scratch,removed);
    const auto expected=subscriptionPropertyHeap;const auto expectedValues=subscriptionValueHeap;
    const auto expectedHeap=subscriptionHeap;const auto expectedReferences=subscriptionReferenceHeap;
    const auto calls=subscriptionValueEnv.calls;const auto boundary=subscriptionValueEnv.badBoundary;
    finds+=mode==0&&want;erases+=mode==1&&want;values+=subscriptionValueEnv.propertyCalls;p0+=subscriptionValueEnv.p0;p16+=subscriptionValueEnv.p16;
    for(unsigned e=0;e<2;++e)for(unsigned p=0;p<4;++p) {
      relocations+=Load<uint8_t*>(before.properties[e][0][p],8)!=Load<uint8_t*>(expected.properties[e][0][p],8)&&subscriptionValueEnv.propertyCalls;
      liveFreeCounts+=(subscriptionValueEnv.mutation&256)&&Load<uint32_t>(expected.properties[e][0][p],0x10)==2&&!Load<uint8_t*>(expected.properties[e][0][p],8);
    }
    freelist+=expected.properties[owner][0][selected][6]==0&&Load<uint16_t>(beforeHeap.state,0x10)!=Load<uint16_t>(expectedHeap.state,0x10);
    for(unsigned i=0;i<3;++i)actualRemoved+=Load<uint32_t>(beforeReferences.references[i],0x30)-Load<uint32_t>(expectedReferences.references[i],0x30);
    subscriptionPropertyHeap=before;subscriptionValueHeap=beforeValues;subscriptionHeap=beforeHeap;subscriptionReferenceHeap=beforeReferences;clear();uint64_t got=0;
    if(mode==0)got=uint64_t(FindAudioSubscriptionProperty(std::span<uint8_t,16>(property+8,16),key));
    else if(mode==1)got=EraseAudioSubscriptionProperty(std::span<uint8_t,16>(property+8,16),key);
    else if(mode==2)DestroyAudioSubscriptionValue(std::span<uint8_t,24>(subscriptionValueHeap.values[owner][selected][0][n%4],24),static_cast<AudioSubscriptionValueRemovalEnv&>(subscriptionValueEnv));
    else if(mode==3)got=RemoveAudioSubscriptionProperty(std::span<uint8_t,24>(property,24),std::span<uint8_t,48>(subscriptionHeap.state,48),
      std::span<const uint8_t,32>(info+16,32),std::span<uint8_t,48>(scratch,48),std::span<uint8_t,32>(removed+16,32),vtable,subscriptionValueEnv);
    else if(mode==4)got=RemoveAudioSubscriptionEntry(std::span<uint8_t,32>(subscriptionPropertyHeap.entries[owner],32),std::span<uint8_t,48>(subscriptionHeap.state,48),
      std::span<const uint8_t,40>(info+8,40),std::span<uint8_t,48>(scratch,48),std::span<uint8_t,40>(removed+8,40),vtable,subscriptionValueEnv);
    else got=RemoveAudioSubscriptions(std::span<uint8_t,24>(active,24),std::span<uint8_t,48>(subscriptionHeap.state,48),
      std::span<const uint8_t,48>(info,48),std::span<uint8_t,48>(scratch,48),std::span<uint8_t,48>(removed,48),vtable,subscriptionValueEnv);
    check(want==got,n,"native result/pointer");
    check(std::memcmp(&subscriptionPropertyHeap,&expected,sizeof expected)==0&&std::memcmp(&subscriptionValueHeap,&expectedValues,sizeof expectedValues)==0&&
      std::memcmp(&subscriptionHeap,&expectedHeap,sizeof expectedHeap)==0&&std::memcmp(&subscriptionReferenceHeap,&expectedReferences,sizeof expectedReferences)==0,
      n,"whole parents/values/descriptors/tree/free-list/registry/guards");
    check(calls==subscriptionValueEnv.calls,n,"required lower-matcher/heap args/order/whole-state snapshots");
    check(!boundary&&!subscriptionValueEnv.badBoundary,n,"actual value/heap/metadata bindings");
  }
  check(finds&&erases&&values&&freelist&&p0&&p16&&aliases&&relocations&&negative&&actualRemoved&&liveFreeCounts,100000,"coverage");
  std::printf("subscription-value:100000 original query/erase/cache/property/entry/parent roots/%zu finds/%zu erases/%zu lowercalls/%zu freelists/%zu pool0/%zu pool16/%zu aliases/%zu relocations/%zu negativecounts/%zu actualunregisters/%zu livefreecounts/%zu added checks/%zu mismatches\n",
    finds,erases,values,freelist,p0,p16,aliases,relocations,negative,actualRemoved,liveFreeCounts,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) SubscriptionTreeHeap {
  uint8_t guard[16],contexts[2][4][4][2][2][2][4][16],tail[16];
} subscriptionTreeHeap;
struct alignas(16) SubscriptionObserverNode {uint8_t node[0x60],guard[16];} subscriptionObserverNode;
struct SubscriptionTreeHeapEnv : AudioSubscriptionLifetimeEnv {
  uint8_t* info=nullptr;uint8_t* scratch=nullptr;uint8_t* target=nullptr;uint8_t* targetData=nullptr;uint8_t* deferred=nullptr;uint32_t mutation=0;
  size_t badBoundary=0,p0=0,p16=0,relocations=0;
  std::vector<std::array<uint64_t,4>> calls;
  void FreeSubscriptionResource(uint32_t pool,uint8_t* resource) override {
    badBoundary+=pool!=0&&pool!=16;
    calls.push_back({pool,uint64_t(resource),
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionTreeHeap),sizeof subscriptionTreeHeap})^
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionValueHeap),sizeof subscriptionValueHeap})^
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionPropertyHeap),sizeof subscriptionPropertyHeap}),
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionHeap),sizeof subscriptionHeap})^
      Hash({reinterpret_cast<const uint8_t*>(&subscriptionReferenceHeap),sizeof subscriptionReferenceHeap})^
      (deferred?Hash({reinterpret_cast<const uint8_t*>(&subscriptionObserverNode),sizeof subscriptionObserverNode}):0)});
    if(pool==0)++p0;else ++p16;
    if(mutation&1)Store(deferred?deferred:subscriptionHeap.state,0x10,uint16_t(0x736b));
    if(pool==16) {
      if(mutation&2)Store(info,0x28,uint64_t(30));
      if(mutation&4)Store(scratch,0,uint64_t(0));
      if(mutation&8)for(unsigned e=0;e<2;++e)for(unsigned p=0;p<4;++p)for(unsigned v=0;v<4;++v)for(unsigned b=0;b<2;++b)for(unsigned l=0;l<2;++l) {
        auto* leaf=subscriptionValueHeap.leaves[e][p][v][b][l];auto* data=Load<uint8_t*>(leaf,8);if(!data)continue;
        auto* next=data==subscriptionTreeHeap.contexts[e][p][v][b][l][0][0]?subscriptionTreeHeap.contexts[e][p][v][b][l][1][0]:subscriptionTreeHeap.contexts[e][p][v][b][l][0][0];
        std::memcpy(next,data,sizeof subscriptionTreeHeap.contexts[0][0][0][0][0][0]);Store(leaf,8,next);++relocations;
      }
      if(mutation&16) {
        if(!Load<uint8_t*>(target,8))Store(target,8,targetData);
        Store(target,0x10,uint32_t(4));
      }
      if(mutation&32)Store(target,2,uint16_t(2));
    }
    if(pool==0&&(mutation&64)&&resource==Load<uint8_t*>(target,8))Store(target,0x10,uint32_t(2));
  }
  void UnregisterSubscriptionObject(uint8_t* reference,uint8_t* object) override {
    UnregisterAudioSubscriptionObject(std::span<uint8_t,0x34>(reference,0x34),object);
  }
} subscriptionTreeEnv;
MSABI void FreeSubscriptionTreeResource(uint32_t pool,uint8_t* resource) {subscriptionTreeEnv.FreeSubscriptionResource(pool,resource);}
size_t SubscriptionTrees(ts::Oracle& o,size_t& totalChecks,bool observer=false) {
  //Every native typed matcher/cache/row/registry body is original. Only the real heap boundary is controlled.
  o.exe.ref<std::array<uint8_t,12>>(0x4e18400)=subscriptionValueRemovalOriginal;
  o.exe.patch_jump(0x4cec920,reinterpret_cast<const void*>(&FreeSubscriptionTreeResource));
  const auto findKind=o.fn<MSABI uint8_t*(*)(uint8_t*,uint8_t)>(0x4e19f60);
  const auto findLeaf=o.fn<MSABI uint8_t*(*)(uint8_t*,uint8_t)>(0x4e19eb0);
  const auto eraseKind=o.fn<MSABI bool(*)(uint8_t*,uint8_t)>(0x4e1cf30);
  const auto eraseLeaf=o.fn<MSABI bool(*)(uint8_t*,uint8_t)>(0x4e1cec0);
  const auto findContext=o.fn<MSABI uint8_t*(*)(uint8_t*,uint64_t)>(0x4e1a170);
  const auto eraseContext=o.fn<MSABI bool(*)(uint8_t*,uint64_t)>(0x4e1d080);
  const auto destroyKind=o.fn<MSABI void(*)(uint8_t*)>(0x4e1c4b0);
  const auto destroyLeaf=o.fn<MSABI void(*)(uint8_t*)>(0x4e1c340);
  const auto removeLeaf=o.fn<MSABI bool(*)(uint8_t*,uint8_t*,const uint8_t*,uint8_t*,uint8_t*)>(0x4e18210);
  const auto removeKind=o.fn<MSABI bool(*)(uint8_t*,uint8_t*,const uint8_t*,uint8_t*,uint8_t*)>(0x4e18700);
  const auto removeValue=o.fn<MSABI bool(*)(uint8_t*,uint8_t*,const uint8_t*,uint8_t*,uint8_t*)>(0x4e18400);
  const auto removeTree=o.fn<MSABI bool(*)(uint8_t*,uint8_t*,const uint8_t*,uint8_t*,uint8_t*)>(0x4e19060);
  const auto* vtable=reinterpret_cast<const void*>(o.exe.base+0x8c20d30);
  const auto removeObserver=o.fn<MSABI void(*)(uint8_t*,const uint8_t*)>(0x4e1d230);
  struct UnusedEventDrain : AudioRegistrationDrainEnv {uint32_t RemoveRegistration(const void*,uint64_t,uint8_t*) override {std::abort();}} eventDrain;
  AudioPlayingObserverBackend backend(observerEnv,vtable,subscriptionTreeEnv,o.exe.ref<const void*>(0xc2e9cd0),eventDrain);
  std::mt19937_64 rng(observer?0x4e1d230:0xe18210);
  size_t checks=0,bad=0,finds=0,erases=0,freelist=0,p0=0,p16=0,aliases=0,relocations=0,negative=0,actualRemoved=0,liveFreeCounts=0,retainedKeyedBuffers=0,releases=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {++checks;if(!equal&&bad++<12)std::printf("subscription-tree case%u %s differs\n",n,label);};
  const unsigned cases=observer?20000:60000;
  subscriptionTreeEnv.deferred=observer?subscriptionObserverNode.node+0x30:nullptr;
  for(unsigned n=0;n<cases;++n) {
    auto fill=[&](auto& heap) {auto* bytes=reinterpret_cast<uint8_t*>(&heap);for(size_t i=0;i<sizeof heap;i+=8) {const auto word=rng();std::memcpy(bytes+i,&word,std::min(size_t(8),sizeof heap-i));}};
    fill(subscriptionTreeHeap);fill(subscriptionValueHeap);fill(subscriptionPropertyHeap);fill(subscriptionHeap);fill(subscriptionReferenceHeap);
    const unsigned mode=observer?11:n%12,pattern=observer?n:n/12,owner=pattern%2,p=pattern%4,v=(pattern/4)%4,b=(pattern/16)%2,l=(pattern/32)%2;
    auto* active=subscriptionPropertyHeap.active;auto* value=subscriptionValueHeap.values[owner][p][0][v];
    auto* kind=subscriptionValueHeap.branches[owner][p][v][b];auto* leaf=subscriptionValueHeap.leaves[owner][p][v][b][l];
    Store(active,2,uint16_t(rng()%3));active[4]=uint8_t(pattern%3!=0);Store(active,8,subscriptionPropertyHeap.entries[0]+0);
    Store(active,0x10,uint32_t(rng()%3));Store(active,0x14,uint32_t(2));
    for(unsigned e=0;e<2;++e) {
      auto* root=subscriptionPropertyHeap.entries[e];Store(root,0,uint64_t((e+1)*40));Store(root,8,uint16_t(rng()%3));root[0xa]=uint8_t(pattern%3!=0);
      const uint32_t count=uint32_t(rng()%5);Store(root,0x10,count||pattern&8?subscriptionPropertyHeap.properties[e][0][0]:nullptr);
      Store(root,0x18,count);Store(root,0x1c,uint32_t(4));
      for(unsigned pi=0;pi<4;++pi) {
        auto* row=subscriptionPropertyHeap.properties[e][0][pi];Store(row,0,uint32_t((pi+1)*10));Store(row,4,uint16_t(rng()%3));row[6]=uint8_t(pattern%4!=0);
        const uint32_t count=uint32_t(rng()%5);Store(row,8,count||pattern&16?subscriptionValueHeap.values[e][pi][0][0]:nullptr);
        Store(row,0x10,count);Store(row,0x14,uint32_t(4));
        for(unsigned vi=0;vi<4;++vi) {
          auto* value=subscriptionValueHeap.values[e][pi][0][vi];Store(value,0,uint32_t((vi+1)*10));Store(value,4,uint16_t(rng()%3));value[6]=uint8_t(pattern%3!=0);
          const uint32_t count=uint32_t(rng()%3);Store(value,8,count||pattern&16?subscriptionValueHeap.branches[e][pi][vi][0]:nullptr);
          Store(value,0x10,count);Store(value,0x14,uint32_t(2));
          for(unsigned bi=0;bi<2;++bi) {
            auto* branch=subscriptionValueHeap.branches[e][pi][vi][bi];branch[0]=uint8_t((bi+1)*10);Store(branch,2,uint16_t(rng()%3));branch[4]=uint8_t(pattern%3!=0);
            const uint32_t count=uint32_t(rng()%3);Store(branch,8,count||pattern&16?subscriptionValueHeap.leaves[e][pi][vi][bi][0]:nullptr);
            Store(branch,0x10,count);Store(branch,0x14,uint32_t(2));
            for(unsigned li=0;li<2;++li) {
              auto* leaf=subscriptionValueHeap.leaves[e][pi][vi][bi][li];leaf[0]=uint8_t((li+1)*10);Store(leaf,2,uint16_t(rng()%3));leaf[4]=uint8_t(pattern%4!=0);
              const uint32_t count=uint32_t(rng()%5);Store(leaf,8,count||pattern&16?subscriptionTreeHeap.contexts[e][pi][vi][bi][li][0][0]:nullptr);
              Store(leaf,0x10,count);Store(leaf,0x14,uint32_t(4));
              for(unsigned c=0;c<4;++c) {
                auto* context=subscriptionTreeHeap.contexts[e][pi][vi][bi][li][0][c];Store(context,0,uint64_t((c+1)*10));Store(context,8,uint16_t(rng()%3));
              }
              std::memcpy(subscriptionTreeHeap.contexts[e][pi][vi][bi][li][1],subscriptionTreeHeap.contexts[e][pi][vi][bi][li][0],sizeof subscriptionTreeHeap.contexts[0][0][0][0][0][0]);
            }
          }
        }
        std::memcpy(subscriptionValueHeap.values[e][pi][1],subscriptionValueHeap.values[e][pi][0],sizeof subscriptionValueHeap.values[e][pi][0]);
      }
      std::memcpy(subscriptionPropertyHeap.properties[e][1],subscriptionPropertyHeap.properties[e][0],sizeof subscriptionPropertyHeap.properties[e][0]);
    }
    Store(subscriptionHeap.state,0,subscriptionHeap.rows[0]+0);Store(subscriptionHeap.state,8,uint32_t(3));Store(subscriptionHeap.state,0xc,uint32_t(3));
    Store(subscriptionHeap.state,0x10,uint16_t(rng()));
    for(unsigned i=0;i<3;++i) {
      Store(subscriptionHeap.rows[i],0,pattern&(1u<<i)?subscriptionHeap.objects[i]:nullptr);
      Store(subscriptionHeap.rows[i],8,subscriptionHeap.rowData[i]+0);Store(subscriptionHeap.rows[i],0x10,uint32_t(rng()%4));Store(subscriptionHeap.rows[i],0x14,uint32_t(4));
      auto* reference=subscriptionReferenceHeap.references[i];Store(reference,0x28,static_cast<uint8_t**>(subscriptionReferenceHeap.observers[i]));Store(reference,0x30,uint32_t(3));
      for(unsigned k=0;k<5;++k)subscriptionReferenceHeap.observers[i][k]=subscriptionHeap.objects[(i+k)%4];
      Store(subscriptionHeap.objects[i],0x10,pattern&32?reference:nullptr);
    }
    const bool all=pattern%5==0;const uint8_t byteKey=all?uint8_t(0xff):pattern%5==1?uint8_t(25):uint8_t((rng()%2+1)*10);
    const uint64_t contextKey=all?0:pattern%5==1?UINT64_MAX:pattern%5==2?25:uint64_t((rng()%4+1)*10);
    auto* info=subscriptionPropertyHeap.info;auto* scratch=subscriptionPropertyHeap.scratch;auto* removed=pattern%3?subscriptionPropertyHeap.removed:scratch;
    if(pattern%13==0)info=removed;aliases+=removed==scratch||info==removed;
    Store(scratch,0,pattern%7?uint64_t(0x12345678):uint64_t(0));
    Store(info,0,all?uint64_t(0):uint64_t((owner+1)*40));Store(info,8,all?uint32_t(0):uint32_t((p+1)*10));
    Store(info,0x10,all?uint32_t(0):uint32_t((v+1)*10));info[0x18]=byteKey;info[0x20]=byteKey;Store(info,0x28,contextKey);
    if(mode==8&&!contextKey&&pattern%17==0) {Store(leaf,0x10,UINT32_MAX);leaf[4]=0;++negative;}
    subscriptionTreeEnv.info=info;subscriptionTreeEnv.scratch=scratch;subscriptionTreeEnv.target=leaf;
    subscriptionTreeEnv.targetData=subscriptionTreeHeap.contexts[owner][p][v][b][l][0][0];subscriptionTreeEnv.mutation=uint32_t(rng())&127u;
    if(observer) {fill(subscriptionObserverNode);std::memcpy(subscriptionObserverNode.node+0x30,subscriptionHeap.state,24);std::memcpy(subscriptionObserverNode.node+0x48,active,24);}
    const auto beforeNode=subscriptionObserverNode;
    const auto before=subscriptionPropertyHeap;const auto beforeValues=subscriptionValueHeap;const auto beforeTree=subscriptionTreeHeap;
    const auto beforeHeap=subscriptionHeap;const auto beforeReferences=subscriptionReferenceHeap;
    const auto clear=[&] {subscriptionTreeEnv.calls.clear();subscriptionTreeEnv.badBoundary=subscriptionTreeEnv.p0=subscriptionTreeEnv.p16=subscriptionTreeEnv.relocations=0;};
    clear();uint64_t want=0;
    if(observer)removeObserver(subscriptionObserverNode.node,info);
    else if(mode==0)want=uint64_t(findKind(value+8,byteKey));else if(mode==1)want=uint64_t(findLeaf(kind+8,byteKey));
    else if(mode==2)want=eraseKind(value+8,byteKey);else if(mode==3)want=eraseLeaf(kind+8,byteKey);
    else if(mode==4)want=uint64_t(findContext(leaf+8,contextKey));else if(mode==5)want=eraseContext(leaf+8,contextKey);
    else if(mode==6)destroyKind(kind);else if(mode==7)destroyLeaf(leaf);
    else if(mode==8)want=removeLeaf(leaf,subscriptionHeap.state,info+40,scratch,removed+40);
    else if(mode==9)want=removeKind(kind,subscriptionHeap.state,info+32,scratch,removed+32);
    else if(mode==10)want=removeValue(value,subscriptionHeap.state,info+24,scratch,removed+24);
    else want=removeTree(active,subscriptionHeap.state,info,scratch,removed);
    const auto expectedNode=subscriptionObserverNode;
    releases+=observer&&!Load<uint8_t*>(expectedNode.node,0x30)&&Load<uint8_t*>(beforeNode.node,0x30);
    const auto expected=subscriptionPropertyHeap;const auto expectedValues=subscriptionValueHeap;const auto expectedTree=subscriptionTreeHeap;
    const auto expectedHeap=subscriptionHeap;const auto expectedReferences=subscriptionReferenceHeap;
    const auto calls=subscriptionTreeEnv.calls;const auto boundary=subscriptionTreeEnv.badBoundary;
    finds+=mode<2&&want;finds+=mode==4&&want;erases+=(mode==2||mode==3||mode==5)&&want;
    p0+=subscriptionTreeEnv.p0;p16+=subscriptionTreeEnv.p16;relocations+=subscriptionTreeEnv.relocations;
    freelist+=observer?Load<uint16_t>(beforeNode.node,0x40)!=Load<uint16_t>(expectedNode.node,0x40):Load<uint16_t>(beforeHeap.state,0x10)!=Load<uint16_t>(expectedHeap.state,0x10);
    const auto* expectedLeaf=expectedValues.leaves[owner][p][v][b][l];
    liveFreeCounts+=(subscriptionTreeEnv.mutation&64)&&Load<uint32_t>(expectedLeaf,0x10)==2&&!Load<uint8_t*>(expectedLeaf,8);
    retainedKeyedBuffers+=mode==8&&contextKey&&Load<uint32_t>(leaf,0x10)==0&&Load<uint8_t*>(leaf,8)!=nullptr;
    for(unsigned i=0;i<3;++i)actualRemoved+=Load<uint32_t>(beforeReferences.references[i],0x30)-Load<uint32_t>(expectedReferences.references[i],0x30);
    subscriptionObserverNode=beforeNode;subscriptionPropertyHeap=before;subscriptionValueHeap=beforeValues;subscriptionTreeHeap=beforeTree;subscriptionHeap=beforeHeap;subscriptionReferenceHeap=beforeReferences;clear();uint64_t got=0;
    auto deferred=std::span<uint8_t,48>(subscriptionHeap.state,48);auto work=std::span<uint8_t,48>(scratch,48);
    if(observer)RemoveAudioObserverSubscriptions(std::span<uint8_t,0x60>(subscriptionObserverNode.node,0x60),std::span<const uint8_t,48>(info,48),backend);
    else if(mode<2)got=uint64_t(FindAudioSubscriptionKind(std::span<uint8_t,16>((mode?kind:value)+8,16),byteKey));
    else if(mode==2||mode==3)got=EraseAudioSubscriptionKind(std::span<uint8_t,16>((mode==3?kind:value)+8,16),byteKey);
    else if(mode==4)got=uint64_t(FindAudioSubscriptionContext(std::span<uint8_t,16>(leaf+8,16),contextKey));
    else if(mode==5)got=EraseAudioSubscriptionContext(std::span<uint8_t,16>(leaf+8,16),contextKey);
    else if(mode==6)DestroyAudioSubscriptionKind(std::span<uint8_t,24>(kind,24),subscriptionTreeEnv);
    else if(mode==7)DestroyAudioSubscriptionContext(std::span<uint8_t,24>(leaf,24),subscriptionTreeEnv);
    else if(mode==8)got=RemoveAudioSubscriptionContext(std::span<uint8_t,24>(leaf,24),deferred,std::span<const uint8_t,8>(info+40,8),work,std::span<uint8_t,8>(removed+40,8),vtable,subscriptionTreeEnv);
    else if(mode==9)got=RemoveAudioSubscriptionKind(std::span<uint8_t,24>(kind,24),deferred,std::span<const uint8_t,16>(info+32,16),work,std::span<uint8_t,16>(removed+32,16),vtable,subscriptionTreeEnv);
    else if(mode==10)got=RemoveAudioSubscriptionValue(std::span<uint8_t,24>(value,24),deferred,std::span<const uint8_t,24>(info+24,24),work,std::span<uint8_t,24>(removed+24,24),vtable,subscriptionTreeEnv);
    else got=RemoveAudioSubscriptionTree(std::span<uint8_t,24>(active,24),deferred,std::span<const uint8_t,48>(info,48),work,std::span<uint8_t,48>(removed,48),vtable,subscriptionTreeEnv);
    check(want==got,n,"native result/pointer");
    check(std::memcmp(&subscriptionPropertyHeap,&expected,sizeof expected)==0&&std::memcmp(&subscriptionValueHeap,&expectedValues,sizeof expectedValues)==0&&
      std::memcmp(&subscriptionTreeHeap,&expectedTree,sizeof expectedTree)==0&&std::memcmp(&subscriptionHeap,&expectedHeap,sizeof expectedHeap)==0&&
      std::memcmp(&subscriptionReferenceHeap,&expectedReferences,sizeof expectedReferences)==0&&(!observer||std::memcmp(&subscriptionObserverNode,&expectedNode,sizeof expectedNode)==0),n,"whole typed tree/descriptors/row/free-list/registry/guards");
    check(calls==subscriptionTreeEnv.calls,n,"actual heap args/order/whole-state snapshots");
    check(!boundary&&!subscriptionTreeEnv.badBoundary,n,"actual heap/metadata bindings");
  }
  subscriptionTreeEnv.deferred=nullptr;
  check(observer?(freelist&&p0&&p16&&aliases&&relocations&&actualRemoved&&releases):(finds&&erases&&freelist&&p0&&p16&&aliases&&relocations&&negative&&actualRemoved&&liveFreeCounts&&retainedKeyedBuffers),cases,"coverage");
  std::printf("subscription-%s:%u original query/erase/cache/context/kind/value/whole-tree roots/%zu finds/%zu erases/%zu freelists/%zu pool0/%zu pool16/%zu aliases/%zu relocations/%zu negativecounts/%zu actualunregisters/%zu livefreecounts/%zu keyedbuffersretained/%zu actualreleases/%zu added checks/%zu mismatches\n",
    observer?"observer-backend":"tree",cases,finds,erases,freelist,p0,p16,aliases,relocations,negative,actualRemoved,liveFreeCounts,retainedKeyedBuffers,releases,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) AudioRegistrationHeap {
  uint8_t guard[16],rowsHeader[24],rows[6][16],source[64],nodes[8][24],reference[0xc4];
  uint64_t observers[6];uint8_t managers[2][16],tail[16];
} audioRegistrationHeap;
struct AudioRegistrationEnv : AudioSubscriptionLifetimeEnv,AudioRegistrationDrainEnv {
  const void** manager=nullptr;uint32_t mutation=0;size_t removed=0,freed=0,badBoundary=0;
  std::vector<std::array<uint64_t,6>> calls;
  void Log(uint32_t kind,uint64_t a,uint64_t b=0,uint64_t c=0) {
    calls.push_back({kind,a,b,c,Hash({reinterpret_cast<const uint8_t*>(&audioRegistrationHeap),sizeof audioRegistrationHeap}),uint64_t(*manager)});
  }
  uint32_t RemoveRegistration(const void* actualManager,uint64_t observer,uint8_t* reference) override {
    Log(32,uint64_t(actualManager),observer,uint64_t(reference));
    badBoundary+=reference!=audioRegistrationHeap.reference||
      (actualManager!=audioRegistrationHeap.managers[0]&&actualManager!=audioRegistrationHeap.managers[1]);
    if(!removed++) {
      auto* data=Load<uint8_t*>(reference,0x38);
      if(mutation&1)Store(reference,0x40,uint32_t(4));
      if(mutation&2) {Store(reference,0x38,data+8);Store(reference,0x40,uint32_t(2));}
      if(mutation&4)*manager=*manager==audioRegistrationHeap.managers[0]?audioRegistrationHeap.managers[1]:audioRegistrationHeap.managers[0];
      if(mutation&8)Store(data,8,Load<uint64_t>(data,8)^uint64_t(0x12345678));
    }
    return observer&1?15:1;
  }
  void FreeSubscriptionResource(uint32_t pool,uint8_t* resource) override {
    badBoundary+=pool!=0;Log(pool,uint64_t(resource));++freed;
    if(mutation&16)Store(audioRegistrationHeap.source,0x34,uint32_t(0xfffffff1));
    if(mutation&32)audioRegistrationHeap.source[0x38]=1;
    if(mutation&64) {Store(audioRegistrationHeap.source,0x28,audioRegistrationHeap.nodes[4]+0);Store(audioRegistrationHeap.source,0x30,uint32_t(2));}
  }
  void UnregisterSubscriptionObject(uint8_t*,uint8_t*) override {++badBoundary;}
} audioRegistrationEnv;
MSABI uint32_t RemoveAudioRegistration(const void* manager,uint64_t observer,uint8_t* reference) {
  return audioRegistrationEnv.RemoveRegistration(manager,observer,reference);
}
MSABI void FreeAudioRegistration(uint32_t pool,uint8_t* resource) {audioRegistrationEnv.FreeSubscriptionResource(pool,resource);}
std::array<uint8_t,12> registrationRemovalOriginal;
size_t AudioRegistrations(ts::Oracle& o,size_t& totalChecks) {
  //Original flat rows, source list, ID drain and finalizer remain intact; only4da3730 and heap are controlled.
  registrationRemovalOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4da3730);
  o.exe.patch_jump(0x4da3730,reinterpret_cast<const void*>(&RemoveAudioRegistration));
  o.exe.patch_jump(0x4cec920,reinterpret_cast<const void*>(&FreeAudioRegistration));
  const auto removeRows=o.fn<MSABI uint32_t(*)(uint8_t*,const void*)>(0x4e06b50);
  const auto removeSource=o.fn<MSABI uint32_t(*)(uint8_t*,const void*)>(0x4d8d380);
  const auto drain=o.fn<MSABI void(*)(uint8_t*)>(0x4dac6e0);
  const auto finish=o.fn<MSABI void(*)(uint8_t*)>(0x4e15b10);
  auto& manager=o.exe.ref<const void*>(0xc2e9cd0);audioRegistrationEnv.manager=&manager;
  std::mt19937_64 rng(0x4dac6e0);
  size_t checks=0,bad=0,found=0,missing=0,duplicates=0,nulls=0,inlineNodes=0,heapNodes=0,deferredNodes=0,removals=0,
    liveManagers=0,shiftedBounds=0,expandedBounds=0,lateCounts=0,empty=0;
  const auto check=[&](bool equal,unsigned n,const char* label) {++checks;if(!equal&&bad++<12)std::printf("audio-registration case%u %s differs\n",n,label);};
  constexpr unsigned cases=80000;
  for(unsigned n=0;n<cases;++n) {
    auto* bytes=reinterpret_cast<uint8_t*>(&audioRegistrationHeap);
    for(size_t i=0;i<sizeof audioRegistrationHeap;++i)bytes[i]=uint8_t(rng());
    const unsigned mode=n%4;const void* reference=n%7?audioRegistrationHeap.reference:nullptr;nulls+=!reference;
    auto* rows=audioRegistrationHeap.rowsHeader;const uint32_t rowCount=uint32_t(rng()%7);
    Store(rows,0,rowCount||n&8?audioRegistrationHeap.rows[0]:nullptr);Store(rows,8,rowCount);Store(rows,0xc,uint32_t(6));
    unsigned matching=0;
    for(unsigned i=0;i<6;++i) {
      const void* value=i%3==0?reference:static_cast<void*>(audioRegistrationHeap.nodes[i]);
      Store(audioRegistrationHeap.rows[i],0,value);matching+=i<rowCount&&value==reference;
    }
    duplicates+=mode==0&&matching>1;
    auto* source=audioRegistrationHeap.source;const uint32_t nodes=uint32_t(rng()%9);
    Store(source,0x10,nodes?audioRegistrationHeap.nodes[0]:nullptr);Store(source,0x18,nodes?audioRegistrationHeap.nodes[nodes-1]:nullptr);
    Store(source,0x20,static_cast<uint8_t*>(nullptr));Store(source,0x28,audioRegistrationHeap.nodes[2]+0);
    Store(source,0x30,uint32_t(rng()%7));Store(source,0x34,uint32_t(rng()));source[0x38]=uint8_t(n%3==0);source[0x39]=uint8_t(rng());
    for(unsigned i=0;i<8;++i) {
      Store(audioRegistrationHeap.nodes[i],0,i+1<nodes?audioRegistrationHeap.nodes[i+1]:nullptr);
      Store(audioRegistrationHeap.nodes[i],8,i%3==0?reference:static_cast<void*>(audioRegistrationHeap.rows[i%6]));
    }
    auto* object=audioRegistrationHeap.reference;const unsigned start=rng()%3;const uint32_t count=uint32_t(rng()%5);
    Store(object,0x38,count||n&16?reinterpret_cast<uint8_t*>(audioRegistrationHeap.observers+start):nullptr);Store(object,0x40,count);
    for(auto& observer:audioRegistrationHeap.observers)observer=rng();
    manager=audioRegistrationHeap.managers[n%2];audioRegistrationEnv.mutation=uint32_t(rng())&127u;
    const auto before=audioRegistrationHeap;const auto beforeManager=manager;
    const auto clear=[&] {audioRegistrationEnv.calls.clear();audioRegistrationEnv.removed=audioRegistrationEnv.freed=audioRegistrationEnv.badBoundary=0;};
    clear();uint32_t want=0;
    if(mode==0)want=removeRows(rows,reference);else if(mode==1)want=removeSource(source,reference);
    else if(mode==2)drain(object);else finish(object);
    const auto expected=audioRegistrationHeap;const auto expectedManager=manager;const auto calls=audioRegistrationEnv.calls;const auto boundary=audioRegistrationEnv.badBoundary;
    found+=mode==0&&want==1;missing+=mode==0&&want==2;heapNodes+=audioRegistrationEnv.freed;removals+=audioRegistrationEnv.removed;
    if(mode==1) {
      for(unsigned i=0;i<nodes;++i) {
        inlineNodes+=Load<const void*>(before.nodes[i],8)==reference&&Load<const void*>(expected.nodes[i],8)==reference&&
          Load<uint8_t*>(expected.source,0x20)==audioRegistrationHeap.nodes[i];
        deferredNodes+=Load<const void*>(before.nodes[i],8)==reference&&!Load<const void*>(expected.nodes[i],8)&&expected.source[0x39]==1;
      }
      lateCounts+=audioRegistrationEnv.freed&&(audioRegistrationEnv.mutation&16)&&Load<uint32_t>(expected.source,0x34)==0xfffffff0;
    }
    if(mode>=2) {
      empty+=count==0;liveManagers+=audioRegistrationEnv.removed>1&&manager!=beforeManager;
      shiftedBounds+=audioRegistrationEnv.removed&&Load<uint8_t*>(expected.reference,0x38)!=Load<uint8_t*>(before.reference,0x38);
      expandedBounds+=count<4&&audioRegistrationEnv.removed==4;
    }
    audioRegistrationHeap=before;manager=beforeManager;clear();uint32_t got=0;
    if(mode==0)got=RemoveAudioRegistrationReference(std::span<uint8_t,0x11>(rows,0x11),reference);
    else if(mode==1)got=RemoveAudioRegistrationSource(std::span<uint8_t,0x3a>(source,0x3a),reference,audioRegistrationEnv);
    else if(mode==2)DrainAudioRegistrations(std::span<uint8_t,0x44>(object,0x44),manager,audioRegistrationEnv);
    else FinishAudioRegistrations(std::span<uint8_t,0xc4>(object,0xc4),manager,audioRegistrationEnv);
    check(want==got,n,"native status");
    check(std::memcmp(&audioRegistrationHeap,&expected,sizeof expected)==0&&manager==expectedManager,n,"whole reference rows/source lists/IDs/states/globals/guards");
    check(calls==audioRegistrationEnv.calls,n,"actual registered-manager/ID/reference and heap order/snapshots");
    check(!boundary&&!audioRegistrationEnv.badBoundary,n,"required registration/heap bindings");
  }
  check(found&&missing&&duplicates&&nulls&&inlineNodes&&heapNodes&&deferredNodes&&removals&&liveManagers&&shiftedBounds&&expandedBounds&&lateCounts&&empty,cases,"coverage");
  std::printf("audio-registration:%u original row/source/drain/finalizer roots/%zu found/%zu missing/%zu duplicates/%zu nulls/%zu inline/%zu heap/%zu deferred/%zu removals/%zu liveManagers/%zu shifted/%zu expanded/%zu latecounts/%zu empty/%zu added checks/%zu mismatches\n",
    cases,found,missing,duplicates,nulls,inlineNodes,heapNodes,deferredNodes,removals,liveManagers,shiftedBounds,expandedBounds,lateCounts,empty,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) AudioRegistrationRouterHeap {
  uint8_t managers[2][72],registries[2][0x2c0],typedNodes[3][0x88],eventNodes[3][0xa0];
  uint8_t* typedBuckets[3][7];uint8_t* eventBuckets[7];
  uint8_t reference[0xc4],descriptor[48],typedRow[40],eventRow[16],context[0x80],rows[4][6][16];
  uint8_t sources[2][64],sourceNodes[8][24],event[16],guard[16];uint64_t observers[6];
} audioRegistrationRouterHeap;
uint64_t RegistrationSelectorHash();
struct RegistrationRouterEnv : AudioRegistrationRemovalEnv,AudioRegistrationDrainEnv {
  uint32_t mutation=0,enters=0;bool retry=false,selected=false,alias=false,fullSelectors=false;size_t badBoundary=0;
  std::vector<std::array<uint64_t,8>> calls;
  void Log(uint32_t kind,const void* object,uint64_t a=0,uint64_t b=0) {
    auto& exe=ts::Oracle::get().exe;
    if(fullSelectors)b=RegistrationSelectorHash();
    calls.push_back({kind,uint64_t(object),a,b,Hash({reinterpret_cast<const uint8_t*>(&audioRegistrationRouterHeap),sizeof audioRegistrationRouterHeap}),
      uint64_t(exe.ref<const void*>(0xc2e9cd0)),uint64_t(exe.ref<uint8_t*>(0xc2e9cc8)),uint64_t(exe.ref<uint8_t*>(0xc2e9c80))});
  }
  std::span<const uint8_t,48> RegistrationDescriptor(uint8_t* reference) override {
    badBoundary+=reference!=audioRegistrationRouterHeap.reference;Log(0,reference);
    auto* info=alias?reference+0x78:audioRegistrationRouterHeap.descriptor;
    if(mutation&1)info[0]^=0xa1;
    return std::span<const uint8_t,48>(info,48);
  }
  uint8_t* SelectTypedRegistrationRows(std::span<uint8_t,48> state,std::span<uint8_t,48> descriptor) override {
    if(fullSelectors)return SelectAudioTypedRegistration(state,descriptor);
    bool bound=false;for(auto& node:audioRegistrationRouterHeap.typedNodes)bound|=state.data()==node+0x30;
    badBoundary+=!bound;Log(1,state.data(),Hash(descriptor));
    if(mutation&2) {Store(descriptor.data(),0,uint64_t(0));descriptor[0x18]=0xff;}
    if(mutation&4)Store(state.data()+0x30,8,uint32_t(1));
    ChangeManager();return selected?audioRegistrationRouterHeap.typedRow:nullptr;
  }
  uint8_t* SelectEventRegistrationRows(std::span<uint8_t,40> state,std::span<uint8_t,48> descriptor) override {
    if(fullSelectors)return SelectAudioEventRegistration(state,descriptor);
    bool bound=false;for(auto& node:audioRegistrationRouterHeap.eventNodes)bound|=state.data()==node+0x58;
    badBoundary+=!bound;Log(2,state.data(),Hash(descriptor));
    if(mutation&2) {Store(descriptor.data(),0,uint64_t(0));descriptor[0x20]=0xff;}
    if(mutation&8)Store(audioRegistrationRouterHeap.eventRow,0,static_cast<uint8_t*>(nullptr));
    if(mutation&16)Store(state.data()-0x58,0x14,uint32_t(1));
    ChangeManager();return selected?audioRegistrationRouterHeap.eventRow:nullptr;
  }
  void ChangeManager() {
    if(mutation&32) {
      auto& manager=ts::Oracle::get().exe.ref<const void*>(0xc2e9cd0);
      manager=manager==audioRegistrationRouterHeap.managers[0]?audioRegistrationRouterHeap.managers[1]:audioRegistrationRouterHeap.managers[0];
    }
  }
  void EnterRegistry(const void* critical) override {
    badBoundary+=critical!=audioRegistrationRouterHeap.registries[0]+0x270&&critical!=audioRegistrationRouterHeap.registries[1]+0x270;Log(3,critical);
    if(retry&&!enters++)Store(const_cast<uint8_t*>(static_cast<const uint8_t*>(critical))-0x270,0x268,uint32_t(0));
  }
  void LeaveRegistry(const void* critical) override {
    badBoundary+=critical!=audioRegistrationRouterHeap.registries[0]+0x270&&critical!=audioRegistrationRouterHeap.registries[1]+0x270;Log(4,critical);
    if(mutation&128)Store(const_cast<uint8_t*>(static_cast<const uint8_t*>(critical))-0x270,0x268,uint32_t(0));
  }
  void SignalRegistry(const void* event) override {
    badBoundary+=event!=audioRegistrationRouterHeap.event;Log(5,event);
    if(mutation&64)ts::Oracle::get().exe.ref<uint8_t*>(0xc2e9cc8)=audioRegistrationRouterHeap.registries[1];
  }
  void DestroyRegistrationContext(uint8_t* node) override {Log(6,node);node[0x90]^=0x73;}
  void FreeSubscriptionResource(uint32_t pool,uint8_t* resource) override {
    badBoundary+=pool!=0;Log(7,resource,pool);
    if(mutation&256)ts::Oracle::get().exe.ref<uint8_t*>(0xc2e9c80)=audioRegistrationRouterHeap.sources[1];
  }
  void UnregisterSubscriptionObject(uint8_t*,uint8_t*) override {++badBoundary;}
  uint32_t RemoveRegistration(const void* manager,uint64_t observer,uint8_t* reference) override {
    auto& exe=ts::Oracle::get().exe;
    const uint8_t type=uint8_t(observer>>32);
    badBoundary+=manager!=audioRegistrationRouterHeap.managers[0]&&manager!=audioRegistrationRouterHeap.managers[1];
    return msm2::wwise::RemoveAudioRegistration(type==3||type==4?std::span<uint8_t>():
      std::span<uint8_t>(const_cast<uint8_t*>(static_cast<const uint8_t*>(manager)),72),observer,reference,
      exe.ref<uint8_t*>(0xc2e9c80),exe.ref<uint8_t*>(0xc2e9cc8),*this);
  }
} registrationRouterEnv;
MSABI const uint8_t* RegistrationDescriptor(uint8_t* reference) {return registrationRouterEnv.RegistrationDescriptor(reference).data();}
MSABI uint8_t* RegistrationTypedRows(uint8_t* state,uint8_t* descriptor) {
  return registrationRouterEnv.SelectTypedRegistrationRows(std::span<uint8_t,48>(state,48),std::span<uint8_t,48>(descriptor,48));
}
MSABI uint8_t* RegistrationEventRows(uint8_t* state,uint8_t* descriptor) {
  return registrationRouterEnv.SelectEventRegistrationRows(std::span<uint8_t,40>(state,40),std::span<uint8_t,48>(descriptor,48));
}
MSABI void RegistrationRouterEnter(const void* critical) {registrationRouterEnv.EnterRegistry(critical);}
MSABI void RegistrationRouterLeave(const void* critical) {registrationRouterEnv.LeaveRegistry(critical);}
MSABI uint32_t RegistrationRouterSignal(const void* event) {registrationRouterEnv.SignalRegistry(event);return 1;}
MSABI void RegistrationRouterDestroy(uint8_t* node) {registrationRouterEnv.DestroyRegistrationContext(node);}
MSABI void RegistrationRouterFree(uint32_t pool,uint8_t* resource) {registrationRouterEnv.FreeSubscriptionResource(pool,resource);}
std::array<uint8_t,12> registrationTypedSelectOriginal,registrationEventSelectOriginal;
size_t AudioRegistrationRouting(ts::Oracle& o,size_t& totalChecks) {
  //All original routing, retention, reference/source removal and drain/finalizer parents remain intact.
  o.exe.ref<std::array<uint8_t,12>>(0x4da3730)=registrationRemovalOriginal;
  registrationTypedSelectOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4e1a420);
  registrationEventSelectOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4e04a10);
  o.exe.patch_jump(0x4e1a420,reinterpret_cast<const void*>(&RegistrationTypedRows));
  o.exe.patch_jump(0x4e04a10,reinterpret_cast<const void*>(&RegistrationEventRows));
  o.exe.patch_jump(0x4cec920,reinterpret_cast<const void*>(&RegistrationRouterFree));
  o.exe.set_import("kernel32.dll!EnterCriticalSection",reinterpret_cast<const void*>(&RegistrationRouterEnter));
  o.exe.set_import("kernel32.dll!LeaveCriticalSection",reinterpret_cast<const void*>(&RegistrationRouterLeave));
  o.exe.set_import("kernel32.dll!SetEvent",reinterpret_cast<const void*>(&RegistrationRouterSignal));
  const auto typed=o.fn<MSABI uint32_t(*)(uint8_t*,uint8_t*)>(0x4e1b040);
  const auto eventReference=o.fn<MSABI uint32_t(*)(uint8_t*,uint8_t*)>(0x4e06e90);
  const auto event=o.fn<MSABI uint32_t(*)(const void*,uint32_t,uint8_t*)>(0x4da37c0);
  const auto remove=o.fn<MSABI uint32_t(*)(const void*,uint64_t,uint8_t*)>(0x4da3730);
  const auto finish=o.fn<MSABI void(*)(uint8_t*)>(0x4e15b10);
  auto& manager=o.exe.ref<const void*>(0xc2e9cd0);auto& registry=o.exe.ref<uint8_t*>(0xc2e9cc8);auto& source=o.exe.ref<uint8_t*>(0xc2e9c80);
  std::array<void*,4> vtable{};vtable[0]=reinterpret_cast<void*>(&RegistrationDescriptor);vtable[3]=reinterpret_cast<void*>(&RegistrationRouterDestroy);
  std::mt19937_64 rng(0x4da3730);size_t checks=0,bad=0,found=0,missing=0,unregistered=0,typedCalls=0,eventCalls=0,
    destroys=0,locks=0,signals=0,heapFrees=0,managerChanges=0,sourceChanges=0,aliases=0,finalizers=0;
  const auto check=[&](bool good,unsigned n,const char* label) {++checks;if(!good&&bad++<12)std::printf("registration-router case%u %s differs\n",n,label);};
  constexpr unsigned cases=100000;
  for(unsigned n=0;n<cases;++n) {
    auto* bytes=reinterpret_cast<uint8_t*>(&audioRegistrationRouterHeap);
    for(size_t i=0;i<sizeof audioRegistrationRouterHeap;++i)bytes[i]=uint8_t(rng());
    auto& heap=audioRegistrationRouterHeap;const uint32_t id=uint32_t(rng()),kind=(n/5)%5;const unsigned mode=n%5;
    uint8_t* reference=heap.reference;Store(reference,0,vtable.data());
    for(auto& table:heap.typedBuckets)std::fill(std::begin(table),std::end(table),nullptr);std::fill(std::begin(heap.eventBuckets),std::end(heap.eventBuckets),nullptr);
    for(unsigned type=0;type<3;++type) {
      for(auto& actual:heap.managers) {Store(actual,type*24,heap.typedBuckets[type]+0);Store(actual,type*24+8,uint32_t(n%13?7:0));}
      if(n%11)heap.typedBuckets[type][id%7]=heap.typedNodes[0];
    }
    const auto rows=[&](uint8_t* header,unsigned index) {Store(header,0,heap.rows[index][0]+0);Store(header,8,uint32_t(rng()%7));Store(header,0xc,uint32_t(6));};
    for(unsigned i=0;i<3;++i) {
      auto* node=heap.typedNodes[i];Store(node,0,i<2?heap.typedNodes[i+1]:nullptr);Store(node,0xc,i==n%3?id:id+7*(i+1));rows(node+0x60,0);
      node=heap.eventNodes[i];Store(node,0,vtable.data());Store(node,8,i<2?heap.eventNodes[i+1]:nullptr);Store(node,0x10,i==n%3?id:id+7*(i+1));
      Store(node,0x14,uint32_t(rng()));rows(node+0x18,2);
    }
    rows(heap.typedRow+8,1);rows(heap.context+0x48,3);Store(heap.eventRow,0,n%7?heap.context:nullptr);
    for(auto& table:heap.rows)for(unsigned i=0;i<6;++i)Store(table[i],0,n%9&&i%3==0?reference:heap.guard);
    if(n%11)heap.eventBuckets[id%7]=heap.eventNodes[0];
    for(auto& actual:heap.registries) {
      Store(actual,0x268,n%3?uint32_t(rng()%5):uint32_t(-1));Store(actual,0x298,int32_t(rng()%3)-1);
      Store(actual,0x2a0,heap.event+0);Store(actual,0x2a8,heap.eventBuckets+0);Store(actual,0x2b0,uint32_t(n%13?7:0));
    }
    const uint32_t nodes=uint32_t(rng()%9);Store(heap.sources[0],0x10,nodes?heap.sourceNodes[0]:nullptr);
    Store(heap.sources[0],0x18,nodes?heap.sourceNodes[nodes-1]:nullptr);Store(heap.sources[0],0x20,static_cast<uint8_t*>(nullptr));
    Store(heap.sources[0],0x28,heap.sourceNodes[2]+0);Store(heap.sources[0],0x30,uint32_t(rng()%7));Store(heap.sources[0],0x34,uint32_t(rng()));
    heap.sources[0][0x38]=uint8_t(n%3==0);Store(heap.sources[1],0x10,static_cast<uint8_t*>(nullptr));
    for(unsigned i=0;i<8;++i) {Store(heap.sourceNodes[i],0,i+1<nodes?heap.sourceNodes[i+1]:nullptr);Store(heap.sourceNodes[i],8,i%3==0?reference:heap.guard);}
    for(unsigned i=0;i<6;++i)heap.observers[i]=(rng()&0xffffff0000000000ull)|(uint64_t(i%5)<<32)|id;
    Store(reference,0x38,heap.observers+0);Store(reference,0x40,uint32_t(rng()%7));
    registrationRouterEnv.mutation=uint32_t(rng())&511;registrationRouterEnv.retry=n%7==0;
    registrationRouterEnv.selected=n%3!=0;registrationRouterEnv.alias=n%17==0;aliases+=registrationRouterEnv.alias;
    manager=heap.managers[0];registry=heap.registries[0];source=heap.sources[0];const auto before=heap;
    const uint64_t observer=(rng()&0xffffff0000000000ull)|(uint64_t(kind)<<32)|id;
    const auto clear=[&] {registrationRouterEnv.calls.clear();registrationRouterEnv.enters=0;registrationRouterEnv.badBoundary=0;};
    clear();uint32_t want=0;
    if(mode==0)want=typed(heap.typedNodes[n%3],reference);
    else if(mode==1)want=eventReference(heap.eventNodes[n%3],reference);
    else if(mode==2)want=event(nullptr,id,reference);
    else if(mode==3)want=remove(kind==3||kind==4?nullptr:manager,observer,reference);
    else finish(reference);
    const auto expected=heap;const auto calls=registrationRouterEnv.calls;const auto nativeBad=registrationRouterEnv.badBoundary;
    const auto wantManager=manager;auto* wantRegistry=registry;auto* wantSource=source;
    found+=mode!=4&&want==1;missing+=mode!=4&&want==2;unregistered+=mode!=4&&want==15;finalizers+=mode==4;
    managerChanges+=manager!=heap.managers[0];sourceChanges+=source!=heap.sources[0];
    for(const auto& call:calls) {typedCalls+=call[0]==1;eventCalls+=call[0]==2;destroys+=call[0]==6;locks+=call[0]==3;signals+=call[0]==5;heapFrees+=call[0]==7;}
    heap=before;manager=heap.managers[0];registry=heap.registries[0];source=heap.sources[0];clear();uint32_t got=0;
    if(mode==0)got=RemoveAudioTypedRegistration(std::span<uint8_t,0x71>(heap.typedNodes[n%3],0x71),reference,registrationRouterEnv);
    else if(mode==1)got=RemoveAudioEventRegistrationReference(std::span<uint8_t,0x80>(heap.eventNodes[n%3],0x80),reference,registrationRouterEnv);
    else if(mode==2)got=RemoveAudioEventRegistration(registry,id,reference,registrationRouterEnv);
    else if(mode==3)got=msm2::wwise::RemoveAudioRegistration(kind==3||kind==4?std::span<uint8_t>():std::span<uint8_t>(heap.managers[0],72),observer,reference,source,registry,registrationRouterEnv);
    else FinishAudioRegistrations(std::span<uint8_t,0xc4>(reference,0xc4),manager,registrationRouterEnv);
    check(got==want,n,"native status");
    check(std::memcmp(&heap,&expected,sizeof expected)==0&&manager==wantManager&&registry==wantRegistry&&source==wantSource,n,"whole manager/registry/rows/source/reference/global/guards");
    check(calls==registrationRouterEnv.calls,n,"actual descriptor/selector/lock/signal/free/destruction order and snapshots");
    check(!nativeBad&&!registrationRouterEnv.badBoundary,n,"required descriptor/selector/registry/heap bindings");
  }
  check(found&&missing&&unregistered&&typedCalls&&eventCalls&&destroys&&locks&&signals&&heapFrees&&managerChanges&&sourceChanges&&aliases&&finalizers,cases,"coverage");
  std::printf("registration-router:%u original node/event/router/finalizer roots/%zu found/%zu missing/%zu unregistered/%zu typed/%zu event/%zu destroys/%zu locks/%zu signals/%zu heap/%zu managerchanges/%zu sourcechanges/%zu aliases/%zu finalizers/%zu added checks/%zu mismatches\n",
    cases,found,missing,unregistered,typedCalls,eventCalls,destroys,locks,signals,heapFrees,managerChanges,sourceChanges,aliases,finalizers,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) RegistrationSelectorHeap {
  uint8_t typedRoot[48],typedEntries[2][32],typedProperties[4][24],typedValues[8][24],typedKinds[16][24],typedContextKinds[32][24],typedContexts[64][16];
  uint8_t eventRoot[40],eventEntries[2][40],eventProperties[4][40],eventValues[8][40],eventKinds[16][40],eventContextKinds[32][40],eventContexts[64][16];
  uint8_t owners[8][40],contexts[8][0x80],guard[16];
} registrationSelectorHeap;
uint64_t RegistrationSelectorHash() {return Hash({reinterpret_cast<const uint8_t*>(&registrationSelectorHeap),sizeof registrationSelectorHeap});}
void InitRegistrationSelectors(std::mt19937_64& rng) {
  auto* bytes=reinterpret_cast<uint8_t*>(&registrationSelectorHeap);
  for(size_t i=0;i<sizeof registrationSelectorHeap;++i)bytes[i]=uint8_t(rng());
  auto& h=registrationSelectorHeap;
  const auto rows=[&](uint8_t* record,size_t at,uint8_t* data) {Store(record,at,data);Store(record,at+8,uint32_t(rng()%3));Store(record,at+12,uint32_t(2));};
  const auto typedOwner=[&](uint8_t* record,size_t at) {Store(record,at,uint16_t(rng()%8));record[at+2]=uint8_t(rng()%2);};
  const auto eventOwner=[&](uint8_t* record) {Store(record,8,rng()%5?h.contexts[rng()%8]:nullptr);record[0x10]=uint8_t(rng()%2);};
  Store(h.typedRoot,0,h.owners+0);typedOwner(h.typedRoot,0x1a);rows(h.typedRoot,0x20,h.typedEntries[0]);
  eventOwner(h.eventRoot);rows(h.eventRoot,0x18,h.eventEntries[0]);
  for(unsigned i=0;i<2;++i) {
    Store(h.typedEntries[i],0,uint64_t(i?0xabc:0));typedOwner(h.typedEntries[i],8);rows(h.typedEntries[i],0x10,h.typedProperties[i*2]);
    Store(h.eventEntries[i],0,uint64_t(i?0xabc:0));eventOwner(h.eventEntries[i]);rows(h.eventEntries[i],0x18,h.eventProperties[i*2]);
  }
  for(unsigned i=0;i<4;++i) {
    Store(h.typedProperties[i],0,uint32_t(i%2?0x123:0));typedOwner(h.typedProperties[i],4);rows(h.typedProperties[i],8,h.typedValues[i*2]);
    Store(h.eventProperties[i],0,uint32_t(i%2?0x123:0));eventOwner(h.eventProperties[i]);rows(h.eventProperties[i],0x18,h.eventValues[i*2]);
  }
  for(unsigned i=0;i<8;++i) {
    Store(h.typedValues[i],0,uint32_t(i%2?0x456:0));typedOwner(h.typedValues[i],4);rows(h.typedValues[i],8,h.typedKinds[i*2]);
    Store(h.eventValues[i],0,uint32_t(i%2?0x456:0));eventOwner(h.eventValues[i]);rows(h.eventValues[i],0x18,h.eventKinds[i*2]);
  }
  //Each value's first-byte branch leads to a second-byte branch, then two64-bit context rows.
  for(unsigned i=0;i<16;++i) {
    h.typedKinds[i][0]=h.eventKinds[i][0]=uint8_t(i%2?0xff:4);
    typedOwner(h.typedKinds[i],2);eventOwner(h.eventKinds[i]);
    rows(h.typedKinds[i],8,h.typedContextKinds[i*2]);rows(h.eventKinds[i],0x18,h.eventContextKinds[i*2]);
  }
  for(unsigned i=0;i<32;++i) {
    h.typedContextKinds[i][0]=h.eventContextKinds[i][0]=uint8_t(i%2?0xff:4);
    typedOwner(h.typedContextKinds[i],2);eventOwner(h.eventContextKinds[i]);
    rows(h.typedContextKinds[i],8,h.typedContexts[i*2]);rows(h.eventContextKinds[i],0x18,h.eventContexts[i*2]);
  }
  for(unsigned i=0;i<64;++i) {
    Store(h.typedContexts[i],0,uint64_t(i%2?0xeeee:0x111));Store(h.typedContexts[i],8,uint16_t(rng()%8));
    Store(h.eventContexts[i],0,uint64_t(i%2?0xeeee:0x111));Store(h.eventContexts[i],8,rng()%5?h.contexts[rng()%8]:nullptr);
  }
}
uint64_t DefinedRegistrationDescriptor(const uint8_t* info,size_t size) {
  std::array<uint8_t,48> full{};full[0x18]=full[0x20]=0xff;
  std::memcpy(full.data()+48-size,info,size);return DefinedObserverInfo(full);
}
size_t AudioRegistrationSelectors(ts::Oracle& o,size_t& totalChecks) {
  o.exe.ref<std::array<uint8_t,12>>(0x4e1a420)=registrationTypedSelectOriginal;
  o.exe.ref<std::array<uint8_t,12>>(0x4e04a10)=registrationEventSelectOriginal;
  using Native=MSABI uint8_t*(*)(uint8_t*,uint8_t*);
  constexpr uint32_t addresses[]={0x4e1a520,0x4e1a6a0,0x4e1a420,0x4e04710,0x4e04890,0x4e04a10};
  std::array<Native,6> native;for(unsigned i=0;i<6;++i)native[i]=o.fn<Native>(addresses[i]);
  std::mt19937_64 rng(0x4e1a420);size_t checks=0,bad=0,selected=0,missed=0,fallbacks=0,contextHits=0;
  const auto check=[&](bool good,unsigned n,const char* label) {++checks;if(!good&&bad++<12)std::printf("registration-select case%u %s differs\n",n,label);};
  constexpr unsigned cases=120000;
  for(unsigned n=0;n<cases;++n) {
    InitRegistrationSelectors(rng);auto& h=registrationSelectorHeap;const unsigned mode=n%6;
    std::array<uint8_t,48> info;for(auto& b:info)b=uint8_t(rng());
    constexpr uint64_t keys64[]={0,0xabc,UINT64_MAX};constexpr uint32_t properties[]={0,0x123,0xffffffff},values[]={0,0x456,0xffffffff};
    constexpr uint8_t kinds[]={4,0xff,37};constexpr uint64_t contexts[]={0,0x111,0xeeee,UINT64_MAX};
    Store(info.data(),0,keys64[rng()%3]);Store(info.data(),8,properties[rng()%3]);Store(info.data(),0x10,values[rng()%3]);
    info[0x18]=kinds[rng()%3];info[0x20]=kinds[rng()%3];Store(info.data(),0x28,contexts[rng()%4]);
    uint8_t* records[]={h.typedValues[rng()%8],h.typedEntries[rng()%2],h.typedRoot,h.eventValues[rng()%8],h.eventEntries[rng()%2],h.eventRoot};
    constexpr unsigned sizes[]={24,40,48,24,40,48};const size_t size=sizes[mode];auto* work=info.data()+48-size;
    const auto before=h;const auto beforeInfo=info;auto* want=native[mode](records[mode],work);const auto expected=h;const auto expectedInfo=info;
    selected+=want!=nullptr;missed+=!want;fallbacks+=DefinedRegistrationDescriptor(work,size)!=DefinedRegistrationDescriptor(beforeInfo.data()+48-size,size);
    contextHits+=Load<uint64_t>(expectedInfo.data(),0x28)!=0&&want!=nullptr;
    h=before;info=beforeInfo;uint8_t* got=nullptr;
    switch(mode) {
      case 0:got=SelectAudioRegistrationValue(std::span<uint8_t,24>(records[mode],24),std::span<uint8_t,24>(work,24));break;
      case 1:got=SelectAudioRegistrationEntry(std::span<uint8_t,32>(records[mode],32),std::span<uint8_t,40>(work,40));break;
      case 2:got=SelectAudioTypedRegistration(std::span<uint8_t,48>(records[mode],48),info);break;
      case 3:got=SelectAudioEventRegistrationValue(std::span<uint8_t,40>(records[mode],40),std::span<uint8_t,24>(work,24));break;
      case 4:got=SelectAudioEventRegistrationEntry(std::span<uint8_t,40>(records[mode],40),std::span<uint8_t,40>(work,40));break;
      case 5:got=SelectAudioEventRegistration(std::span<uint8_t,40>(records[mode],40),info);break;
    }
    check(got==want,n,"actual native selected row/index address");
    check(DefinedRegistrationDescriptor(work,size)==DefinedRegistrationDescriptor(expectedInfo.data()+48-size,size),n,"defined descriptor fields (native stack padding unspecified)");
    check(std::memcmp(&h,&expected,sizeof expected)==0,n,"whole tree/owner/guards");
  }
  check(selected&&missed&&fallbacks&&contextHits,cases,"coverage");
  std::printf("registration-select:%u original six-selector roots/%zu selected/%zu missed/%zu fallbacks/%zu contextHits/%zu added checks/%zu mismatches\n",cases,selected,missed,fallbacks,contextHits,checks,bad);
  totalChecks+=checks;return bad;
}

size_t AudioRegistrationTreeLifetimes(ts::Oracle& o,size_t& totalChecks) {
  //Original finalizer/drain/router/descriptor selection/reference/registry/source functions all remain intact.
  const auto finish=o.fn<MSABI void(*)(uint8_t*)>(0x4e15b10);
  auto& manager=o.exe.ref<const void*>(0xc2e9cd0);auto& registry=o.exe.ref<uint8_t*>(0xc2e9cc8);auto& source=o.exe.ref<uint8_t*>(0xc2e9c80);
  std::array<void*,4> vtable{};vtable[0]=reinterpret_cast<void*>(&RegistrationDescriptor);vtable[3]=reinterpret_cast<void*>(&RegistrationRouterDestroy);
  std::mt19937_64 rng(0x4e1b040);size_t checks=0,bad=0,descriptors=0,destroys=0,locks=0,signals=0,rowsRemoved=0,aliases=0;
  const auto check=[&](bool good,unsigned n,const char* label) {++checks;if(!good&&bad++<12)std::printf("registration-tree-lifetime case%u %s differs\n",n,label);};
  constexpr unsigned cases=30000;registrationRouterEnv.fullSelectors=true;
  for(unsigned n=0;n<cases;++n) {
    InitRegistrationSelectors(rng);auto& trees=registrationSelectorHeap;auto& heap=audioRegistrationRouterHeap;
    auto* bytes=reinterpret_cast<uint8_t*>(&heap);for(size_t i=0;i<sizeof heap;++i)bytes[i]=uint8_t(rng());
    const uint32_t id=uint32_t(rng());auto* reference=heap.reference;Store(reference,0,vtable.data());
    for(auto& table:heap.typedBuckets)std::fill(std::begin(table),std::end(table),nullptr);std::fill(std::begin(heap.eventBuckets),std::end(heap.eventBuckets),nullptr);
    for(unsigned type=0;type<3;++type) {
      for(auto& actual:heap.managers) {Store(actual,type*24,heap.typedBuckets[type]+0);Store(actual,type*24+8,uint32_t(n%13?7:0));}
      if(n%11)heap.typedBuckets[type][id%7]=heap.typedNodes[0];
    }
    const auto rows=[&](uint8_t* header,unsigned index) {Store(header,0,heap.rows[index][0]+0);Store(header,8,uint32_t(6));Store(header,0xc,uint32_t(6));};
    for(unsigned i=0;i<8;++i) {rows(trees.owners[i]+8,i%4);rows(trees.contexts[i]+0x48,i%4);}
    for(auto& table:heap.rows)for(unsigned i=0;i<6;++i)Store(table[i],0,n%9&&i%3==0?reference:heap.guard);
    for(unsigned i=0;i<3;++i) {
      auto* node=heap.typedNodes[i];Store(node,0,i<2?heap.typedNodes[i+1]:nullptr);Store(node,0xc,i==n%3?id:id+7*(i+1));
      std::memcpy(node+0x30,trees.typedRoot,48);rows(node+0x60,0);
      node=heap.eventNodes[i];Store(node,0,vtable.data());Store(node,8,i<2?heap.eventNodes[i+1]:nullptr);Store(node,0x10,i==n%3?id:id+7*(i+1));
      Store(node,0x14,uint32_t(n%3?0:rng()%4));rows(node+0x18,2);std::memcpy(node+0x58,trees.eventRoot,40);
    }
    if(n%11)heap.eventBuckets[id%7]=heap.eventNodes[0];
    for(auto& actual:heap.registries) {
      Store(actual,0x268,n%3?uint32_t(rng()%5):uint32_t(-1));Store(actual,0x298,int32_t(rng()%3)-1);
      Store(actual,0x2a0,heap.event+0);Store(actual,0x2a8,heap.eventBuckets+0);Store(actual,0x2b0,uint32_t(n%13?7:0));
    }
    Store(heap.sources[0],0x10,static_cast<uint8_t*>(nullptr));
    for(unsigned i=0;i<6;++i)heap.observers[i]=(rng()&0xffffff0000000000ull)|(uint64_t(i%5)<<32)|id;
    Store(reference,0x38,heap.observers+0);Store(reference,0x40,uint32_t(rng()%7));
    constexpr uint64_t keys64[]={0,0xabc,UINT64_MAX},contexts[]={0,0x111,0xeeee,UINT64_MAX};
    constexpr uint32_t properties[]={0,0x123,0xffffffff},values[]={0,0x456,0xffffffff};constexpr uint8_t kinds[]={4,0xff,37};
    Store(heap.descriptor,0,keys64[rng()%3]);Store(heap.descriptor,8,properties[rng()%3]);Store(heap.descriptor,0x10,values[rng()%3]);
    heap.descriptor[0x18]=kinds[rng()%3];heap.descriptor[0x20]=kinds[rng()%3];Store(heap.descriptor,0x28,contexts[rng()%4]);
    registrationRouterEnv.alias=n%17==0;aliases+=registrationRouterEnv.alias;
    if(registrationRouterEnv.alias)std::memcpy(reference+0x78,heap.descriptor,48);
    registrationRouterEnv.mutation=uint32_t(rng())&511;registrationRouterEnv.retry=n%7==0;
    manager=heap.managers[0];registry=heap.registries[0];source=heap.sources[0];const auto before=heap;const auto beforeTrees=trees;
    const auto clear=[&] {registrationRouterEnv.calls.clear();registrationRouterEnv.enters=0;registrationRouterEnv.badBoundary=0;};
    clear();finish(reference);const auto expected=heap;const auto expectedTrees=trees;const auto calls=registrationRouterEnv.calls;
    const auto nativeBad=registrationRouterEnv.badBoundary;const auto wantManager=manager;auto* wantRegistry=registry;auto* wantSource=source;
    for(const auto& call:calls) {descriptors+=call[0]==0;destroys+=call[0]==6;locks+=call[0]==3;signals+=call[0]==5;}
    for(unsigned i=0;i<8;++i)rowsRemoved+=Load<uint32_t>(expectedTrees.owners[i]+8,8)<6||Load<uint32_t>(expectedTrees.contexts[i]+0x48,8)<6;
    heap=before;trees=beforeTrees;manager=heap.managers[0];registry=heap.registries[0];source=heap.sources[0];clear();
    FinishAudioRegistrations(std::span<uint8_t,0xc4>(reference,0xc4),manager,registrationRouterEnv);
    check(std::memcmp(&heap,&expected,sizeof expected)==0&&std::memcmp(&trees,&expectedTrees,sizeof expectedTrees)==0,n,"whole native manager/registry/tree/reference/row/guards");
    check(manager==wantManager&&registry==wantRegistry&&source==wantSource,n,"actual globals after native callbacks");
    check(calls==registrationRouterEnv.calls,n,"actual descriptor/lock/signal/destruction full state/order snapshots");
    check(!nativeBad&&!registrationRouterEnv.badBoundary,n,"required metadata/OS/heap/vtable bindings");
  }
  registrationRouterEnv.fullSelectors=false;
  check(descriptors&&destroys&&locks&&signals&&rowsRemoved&&aliases,cases,"coverage");
  std::printf("registration-tree-lifetime:%u original finalizer-to-native-selector roots/%zu descriptors/%zu destroys/%zu locks/%zu signals/%zu rowsremoved/%zu aliases/%zu added checks/%zu mismatches\n",cases,descriptors,destroys,locks,signals,rowsRemoved,aliases,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) EventSubscriptionHeap {
  uint8_t record[40],nodes[4][40],alternate[4][40],contexts[4][6][16],references[5][64];
  uint8_t info[16],scratch[16],control[8],guard[16];
} eventSubscriptionHeap;
struct EventSubscriptionEnv : AudioEventSubscriptionEnv {
  uint32_t mutation=0;uint8_t* control=nullptr;size_t badBoundary=0;
  std::vector<std::array<uint64_t,3>> calls;
  void FinishRegistration(uint8_t* reference) override {
    calls.push_back({uint64_t(reference),Hash({reinterpret_cast<const uint8_t*>(&eventSubscriptionHeap),sizeof eventSubscriptionHeap}),Load<uint64_t>(control,0)});
    unsigned index=5;for(unsigned i=0;i<5;++i)if(reference==eventSubscriptionHeap.references[i])index=i;
    if(index==5) {++badBoundary;return;}
    auto& h=eventSubscriptionHeap;
    if(mutation&1)Store(control,0,uint64_t(0));
    if(mutation&2)Store(h.info,8,uint64_t(0x111));
    if(mutation&4)h.info[0]=9;
    if(mutation&8)h.scratch[1]^=0x17;
    if(index&&mutation&16) {
      Store(h.nodes[index-1],0x18,h.contexts[index-1][1]+0);Store(h.nodes[index-1],0x20,uint32_t(5));
      Store(h.alternate[index-1],0x18,h.contexts[index-1][1]+0);Store(h.alternate[index-1],0x20,uint32_t(5));
    }
    if(index&&mutation&32)h.nodes[index-1][0x10]=h.alternate[index-1][0x10]=0;
    if(!index&&mutation&64)Store(h.record,0x20,uint32_t(4));
    if(mutation&128)Store(h.record,0x18,h.alternate[0]+0);
    if(mutation&256)reference[0x20]^=0x49;
  }
} eventSubscriptionEnv;
MSABI void EventSubscriptionFinish(uint8_t* reference) {eventSubscriptionEnv.FinishRegistration(reference);}
std::array<uint8_t,12> registrationFinalizerOriginal;
size_t EventSubscriptionContexts(ts::Oracle& o,size_t& totalChecks) {
  //Both original context parents/query bodies remain intact; only required4e15b10 callback is controlled.
  registrationFinalizerOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4e15b10);
  o.exe.patch_jump(0x4e15b10,reinterpret_cast<const void*>(&EventSubscriptionFinish));
  const auto context=o.fn<MSABI void(*)(uint8_t*,uint8_t,const uint8_t*,const uint8_t*,uint8_t*)>(0x4e031b0);
  const auto kind=o.fn<MSABI void(*)(uint8_t*,uint8_t,const uint8_t*,const uint8_t*,uint8_t*)>(0x4e03550);
  std::mt19937_64 rng(0x4e031b0);size_t checks=0,bad=0,callbacks=0,rootCallbacks=0,aliases=0,negative=0,shifted=0,relocated=0,disabled=0;
  const auto check=[&](bool good,unsigned n,const char* label) {++checks;if(!good&&bad++<12)std::printf("event-subscription-context case%u %s differs\n",n,label);};
  constexpr unsigned cases=100000;
  for(unsigned n=0;n<cases;++n) {
    auto& h=eventSubscriptionHeap;auto* bytes=reinterpret_cast<uint8_t*>(&h);for(size_t i=0;i<sizeof h;++i)bytes[i]=uint8_t(rng());
    Store(h.record,8,h.references[0]+0);h.record[0x10]=uint8_t(rng()%2);Store(h.record,0x18,h.nodes[0]+0);
    const int32_t count=n%31?int32_t(rng()%5):-int32_t(1+rng()%3);Store(h.record,0x20,count);
    constexpr uint8_t kinds[]={4,9,37,0xff};constexpr uint64_t keys[]={0,1,0x111,0xeeee,0xffffffff,UINT64_MAX};
    for(unsigned i=0;i<4;++i) {
      h.nodes[i][0]=kinds[i];Store(h.nodes[i],8,h.references[i+1]+0);h.nodes[i][0x10]=uint8_t(rng()%2);
      Store(h.nodes[i],0x18,h.contexts[i][0]+0);Store(h.nodes[i],0x20,uint32_t(rng()%7));Store(h.nodes[i],0x24,uint32_t(6));
      for(unsigned j=0;j<6;++j) {Store(h.contexts[i][j],0,keys[j]);Store(h.contexts[i][j],8,h.references[i+1]+0);}
      std::memcpy(h.alternate[i],h.nodes[i],40);
    }
    h.info[0]=kinds[rng()%4];constexpr uint64_t contextKeys[]={0,0x111,0x222,UINT64_MAX};Store(h.info,8,contextKeys[rng()%4]);
    if(n%2&&count<0) {h.info[0]=0xff;h.record[0x10]=0;} //native signed all-branch only; no invalid unsigned query length
    uint8_t* control=n%13?h.control:h.scratch;Store(control,0,n%4?uint64_t(rng()|1):uint64_t(0));disabled+=!Load<uint64_t>(control,0);
    auto* scratch=n%17?h.scratch:h.info;aliases+=scratch==h.info||control==h.scratch;
    auto* record=n%2?h.record:h.nodes[n%4];const uint8_t flag=uint8_t(rng());
    eventSubscriptionEnv.control=control;eventSubscriptionEnv.mutation=uint32_t(rng())&511;const auto before=h;
    eventSubscriptionEnv.calls.clear();eventSubscriptionEnv.badBoundary=0;
    if(n%2)kind(record,flag,h.info,control,scratch);else context(record,flag,h.info+8,control,scratch+8);
    const auto expected=h;const auto calls=eventSubscriptionEnv.calls;const auto nativeBad=eventSubscriptionEnv.badBoundary;
    callbacks+=calls.size();for(const auto& call:calls)rootCallbacks+=call[0]==uint64_t(h.references[0]);
    negative+=n%2&&count<0;shifted+=Load<uint8_t*>(expected.nodes[0],0x18)!=Load<uint8_t*>(before.nodes[0],0x18);
    relocated+=Load<uint8_t*>(expected.record,0x18)!=Load<uint8_t*>(before.record,0x18);
    h=before;eventSubscriptionEnv.calls.clear();eventSubscriptionEnv.badBoundary=0;
    if(n%2)RemoveAudioEventSubscriptionContextKind(std::span<uint8_t,40>(record,40),flag,std::span<const uint8_t,16>(h.info,16),std::span<const uint8_t,8>(control,8),std::span<uint8_t,16>(scratch,16),eventSubscriptionEnv);
    else RemoveAudioEventSubscriptionContext(std::span<uint8_t,40>(record,40),flag,std::span<const uint8_t,8>(h.info+8,8),std::span<const uint8_t,8>(control,8),std::span<uint8_t,8>(scratch+8,8),eventSubscriptionEnv);
    check(std::memcmp(&h,&expected,sizeof expected)==0,n,"whole record/children/live contexts/metadata/control/scratch/reference/guards");
    check(calls==eventSubscriptionEnv.calls,n,"actual finalizer references/order/whole-state snapshots");
    check(!nativeBad&&!eventSubscriptionEnv.badBoundary,n,"required finalizer bindings");
  }
  check(callbacks&&rootCallbacks&&aliases&&negative&&shifted&&relocated&&disabled,cases,"coverage");
  std::printf("event-subscription-context:%u original leaf/context-kind roots/%zu callbacks/%zu rootcallbacks/%zu aliases/%zu signednegative/%zu shifted/%zu relocated/%zu disabled/%zu added checks/%zu mismatches\n",cases,callbacks,rootCallbacks,aliases,negative,shifted,relocated,disabled,checks,bad);
  totalChecks+=checks;return bad;
}

struct alignas(16) EventSubscriptionBranchHeap {
  uint8_t references[8][0xc4],info[48],scratch[48],control[8],alternate[2][40],guard[16];
} eventSubscriptionBranchHeap;
struct EventSubscriptionBranchEnv : AudioEventSubscriptionEnv {
  uint32_t mutation=0;uint8_t* record=nullptr;uint8_t* control=nullptr;size_t badBoundary=0;
  std::vector<std::array<uint64_t,4>> calls;
  void FinishRegistration(uint8_t* reference) override {
    calls.push_back({uint64_t(reference),RegistrationSelectorHash(),Hash({reinterpret_cast<const uint8_t*>(&eventSubscriptionBranchHeap),sizeof eventSubscriptionBranchHeap}),Load<uint64_t>(control,0)});
    bool bound=false;for(auto& row:eventSubscriptionBranchHeap.references)bound|=reference==row;badBoundary+=!bound;
    auto& h=eventSubscriptionBranchHeap;
    if(mutation&1)Store(control,0,uint64_t(0));
    if(mutation&2)Store(h.info,0x28,uint64_t(0x111));
    if(mutation&4)Store(record,0x18,h.alternate[0]+0);
    if(mutation&8)Store(record,0x20,uint32_t(0));
    if(mutation&16)Store(control,0,uint64_t(1));
    if(mutation&32)h.scratch[0x2f]^=0x49;
    if(mutation&64) {
      auto& trees=registrationSelectorHeap;
      for(auto& row:trees.eventKinds)row[0x10]=0;
      for(auto& row:trees.eventContextKinds)row[0x10]=0;
    }
    if(mutation&128)reference[0x98]^=0x73;
  }
} eventSubscriptionBranchEnv;
MSABI void EventSubscriptionBranchFinish(uint8_t* reference) {eventSubscriptionBranchEnv.FinishRegistration(reference);}
size_t EventSubscriptionBranches(ts::Oracle& o,size_t& totalChecks,bool outer=false) {
  //All original parent/lower/query roots remain unpatched; only required4e15b10 boundary controlled.
  o.exe.patch_jump(0x4e15b10,reinterpret_cast<const void*>(&EventSubscriptionBranchFinish));
  if(outer)o.exe.ref<std::array<uint8_t,12>>(0x4e01dd0)=eventSubscriptionRemovalOriginal;
  const auto whole=o.fn<MSABI void(*)(uint8_t*,uint8_t,const uint8_t*)>(0x4e01dd0);
  using Native=MSABI void(*)(uint8_t*,uint8_t,const uint8_t*,const uint8_t*,uint8_t*);
  constexpr uint32_t addresses[]={0x4e03290,0x4e03950,0x4e03720};std::array<Native,3> native;
  for(unsigned i=0;i<3;++i)native[i]=o.fn<Native>(addresses[i]);
  std::mt19937_64 rng(outer?0x4e01dd0:0x4e03720);size_t checks=0,bad=0,callbacks=0,aliases=0,negative=0,relocated=0,lateCounts=0,disabled=0;
  const auto check=[&](bool good,unsigned n,const char* label) {++checks;if(!good&&bad++<12)std::printf("event-subscription-branch case%u %s differs\n",n,label);};
  const unsigned cases=outer?40000:60000;
  for(unsigned n=0;n<cases;++n) {
    InitRegistrationSelectors(rng);auto& trees=registrationSelectorHeap;auto& h=eventSubscriptionBranchHeap;
    auto* bytes=reinterpret_cast<uint8_t*>(&h);for(size_t i=0;i<sizeof h;++i)bytes[i]=uint8_t(rng());
    unsigned index=0;const auto refs=[&](uint8_t* node) {Store(node,8,h.references[index++%8]+0);};
    refs(trees.eventRoot);for(auto& row:trees.eventEntries)refs(row);for(auto& row:trees.eventProperties)refs(row);
    for(auto& row:trees.eventValues)refs(row);for(auto& row:trees.eventKinds)refs(row);for(auto& row:trees.eventContextKinds)refs(row);
    for(auto& row:trees.eventContexts)Store(row,8,h.references[index++%8]+0);
    constexpr uint32_t properties[]={0,0x123,0xffffffff},values[]={0,0x456,0xffffffff};constexpr uint8_t kinds[]={4,0xff,37};
    constexpr uint64_t contexts[]={0,0x111,0xeeee,UINT64_MAX};Store(h.info,8,properties[rng()%3]);Store(h.info,0x10,values[rng()%3]);
    h.info[0x18]=kinds[rng()%3];h.info[0x20]=kinds[rng()%3];Store(h.info,0x28,contexts[rng()%4]);
    if(outer) {constexpr uint64_t entries[]={0,1,0xabc,UINT64_MAX};Store(h.info,0,entries[rng()%4]);Store(trees.eventEntries[0],0,uint64_t(1));}
    const unsigned mode=outer?3:n%3;constexpr unsigned sizes[]={24,32,40,48};const size_t size=sizes[mode];
    uint8_t* records[]={trees.eventValues[rng()%8],trees.eventProperties[rng()%4],trees.eventEntries[rng()%2],trees.eventRoot};auto* record=records[mode];
    std::memcpy(h.alternate,Load<uint8_t*>(record,0x18),80);
    auto* scratch=n%17?h.scratch:h.info;auto* control=n%13?h.control:scratch+48-size;
    if(outer) {scratch=h.scratch;control=h.control;}
    Store(control,0,n%4?uint64_t(1):uint64_t(0));aliases+=scratch==h.info||control!=h.control;disabled+=!Load<uint64_t>(control,0);
    if(n%31==0) {
      Store(record,0x20,-int32_t(1+rng()%3));record[0x10]=0;
      if(mode==0)h.info[48-size]=0xff;else if(outer)Store(h.info,0,uint64_t(0));else Store(h.info,48-size,uint32_t(0));++negative;
    }
    auto* info=h.info+48-size;auto* work=scratch+48-size;const uint8_t flag=uint8_t(rng());
    if(outer&&n%17==0) {std::memcpy(h.references[0]+0x78,info,48);info=h.references[0]+0x78;++aliases;}
    eventSubscriptionBranchEnv.record=record;eventSubscriptionBranchEnv.control=control;eventSubscriptionBranchEnv.mutation=uint32_t(rng())&255;
    const auto before=h;const auto beforeTrees=trees;eventSubscriptionBranchEnv.calls.clear();eventSubscriptionBranchEnv.badBoundary=0;
    if(outer)whole(record,flag,info);else native[mode](record,flag,info,control,work);
    const auto expected=h;const auto expectedTrees=trees;const auto calls=eventSubscriptionBranchEnv.calls;const auto nativeBad=eventSubscriptionBranchEnv.badBoundary;
    callbacks+=calls.size();relocated+=Load<uint8_t*>(record,0x18)==h.alternate[0];lateCounts+=!calls.empty()&&Load<uint32_t>(record,0x20)==0;
    h=before;trees=beforeTrees;eventSubscriptionBranchEnv.calls.clear();eventSubscriptionBranchEnv.badBoundary=0;
    if(mode==0)RemoveAudioEventSubscriptionKind(std::span<uint8_t,40>(record,40),flag,std::span<const uint8_t,24>(info,24),std::span<const uint8_t,8>(control,8),std::span<uint8_t,24>(work,24),eventSubscriptionBranchEnv);
    else if(mode==1)RemoveAudioEventSubscriptionEntry(std::span<uint8_t,40>(record,40),flag,std::span<const uint8_t,32>(info,32),std::span<const uint8_t,8>(control,8),std::span<uint8_t,32>(work,32),eventSubscriptionBranchEnv);
    else if(outer)RemoveAudioEventSubscriptions(std::span<uint8_t,40>(record,40),flag,std::span<const uint8_t,48>(info,48),eventSubscriptionBranchEnv);
    else RemoveAudioEventSubscriptionProperty(std::span<uint8_t,40>(record,40),flag,std::span<const uint8_t,40>(info,40),std::span<const uint8_t,8>(control,8),std::span<uint8_t,40>(work,40),eventSubscriptionBranchEnv);
    check(std::memcmp(&h,&expected,sizeof expected)==0&&std::memcmp(&trees,&expectedTrees,sizeof expectedTrees)==0,n,"whole tree/metadata/control/scratch/reference/storage/guards");
    check(calls==eventSubscriptionBranchEnv.calls,n,"actual finalizer references/order/two-heap snapshots");
    check(!nativeBad&&!eventSubscriptionBranchEnv.badBoundary,n,"required reference/finalizer binding");
  }
  check(callbacks&&aliases&&negative&&relocated&&lateCounts&&disabled,cases,"coverage");
  std::printf("event-subscription-%s:%u original roots/%zu callbacks/%zu aliases/%zu signednegative/%zu relocated/%zu latecounts/%zu disabled/%zu added checks/%zu mismatches\n",outer?"outer":"branch",cases,callbacks,aliases,negative,relocated,lateCounts,disabled,checks,bad);
  totalChecks+=checks;return bad;
}


struct alignas(16) EventObserverIds {uint64_t rows[8][3];uint8_t guard[16];} eventObserverIds;
size_t EventObserverSubscriptionLifetimes(ts::Oracle& o,size_t& totalChecks) {
  //Original observer/leaf/outer/lower/query/finalizer/drain/router/source bodies all intact.
  o.exe.ref<std::array<uint8_t,12>>(0x4e01dd0)=eventSubscriptionRemovalOriginal;
  o.exe.ref<std::array<uint8_t,12>>(0x4e15b10)=registrationFinalizerOriginal;
  o.exe.set_import("kernel32.dll!EnterCriticalSection",reinterpret_cast<const void*>(&ObserverEnter));
  o.exe.set_import("kernel32.dll!LeaveCriticalSection",reinterpret_cast<const void*>(&ObserverLeave));
  o.exe.set_import("kernel32.dll!SetEvent",reinterpret_cast<const void*>(&ObserverSignal));
  const auto native=o.fn<MSABI void(*)(const void*,uint32_t,const uint8_t*)>(0x4dbd1c0);
  auto& manager=o.exe.ref<const void*>(0xc2e9cd0);auto& registry=o.exe.ref<uint8_t*>(0xc2e9cc8);auto& source=o.exe.ref<uint8_t*>(0xc2e9c80);
  std::array<void*,4> vtable{};vtable[3]=reinterpret_cast<void*>(&ObserverDestroy);
  std::mt19937_64 rng(0x4e04d10);size_t checks=0,bad=0,finalized=0,drained=0,removed=0,deferred=0,locks=0,signals=0,destroys=0,aliases=0,negative=0,missing=0;
  const auto check=[&](bool good,unsigned n,const char* label) {++checks;if(!good&&bad++<12)std::printf("event-observer-lifetime case%u %s differs\n",n,label);};
  constexpr unsigned cases=40000;
  AudioPlayingObserverBackend backend(observerEnv,reinterpret_cast<const void*>(o.exe.base+0x8c20d30),subscriptionTreeEnv,manager,registrationRouterEnv);
  for(unsigned n=0;n<cases;++n) {
    InitRegistrationSelectors(rng);auto& trees=registrationSelectorHeap;auto& h=eventSubscriptionBranchHeap;auto& routes=audioRegistrationRouterHeap;
    const auto randomize=[&](auto& object) {auto* bytes=reinterpret_cast<uint8_t*>(&object);for(size_t i=0;i<sizeof object;++i)bytes[i]=uint8_t(rng());};
    randomize(h);randomize(routes);randomize(observerHeap);randomize(eventObserverIds);
    unsigned index=0;const auto refs=[&](uint8_t* row) {Store(row,8,h.references[index++%8]+0);};
    refs(trees.eventRoot);for(auto& row:trees.eventEntries)refs(row);for(auto& row:trees.eventProperties)refs(row);
    for(auto& row:trees.eventValues)refs(row);for(auto& row:trees.eventKinds)refs(row);for(auto& row:trees.eventContextKinds)refs(row);
    for(auto& row:trees.eventContexts)Store(row,8,h.references[index++%8]+0);
    Store(trees.eventEntries[0],0,uint64_t(1));
    constexpr uint64_t entries[]={0,1,0xabc,UINT64_MAX},contexts[]={0,0x111,0xeeee,UINT64_MAX};
    constexpr uint32_t properties[]={0,0x123,0xffffffff},values[]={0,0x456,0xffffffff};constexpr uint8_t kinds[]={4,0xff,37};
    Store(h.info,0,entries[rng()%4]);Store(h.info,8,n%4?properties[rng()%3]:0);Store(h.info,0x10,n%4?values[rng()%3]:0);
    h.info[0x18]=n%4?kinds[rng()%3]:0xff;h.info[0x20]=n%4?kinds[rng()%3]:0xff;Store(h.info,0x28,n%4?contexts[rng()%4]:0);
    if(n%31==0) {Store(trees.eventRoot,0x20,-int32_t(1+rng()%3));Store(h.info,0,uint64_t(0));++negative;}
    for(unsigned i=0;i<8;++i) {
      for(auto& id:eventObserverIds.rows[i])id=(rng()&0xffffff0000000000ull)|(uint64_t(3)<<32)|uint32_t(rng());
      Store(h.references[i],0x38,eventObserverIds.rows[i]+0);Store(h.references[i],0x40,uint32_t(rng()%4));
      Store(h.references[i],0xc0,uint32_t(0));Store(h.references[i],0x98,uint32_t(0x76349821));
      Store(routes.sourceNodes[i],0,i<7?routes.sourceNodes[i+1]:nullptr);Store(routes.sourceNodes[i],8,h.references[i]+0);
    }
    Store(routes.sources[0],0x10,routes.sourceNodes[0]+0);Store(routes.sources[0],0x18,routes.sourceNodes[7]+0);
    Store(routes.sources[0],0x20,static_cast<uint8_t*>(nullptr));Store(routes.sources[0],0x28,routes.sourceNodes[0]+0);
    Store(routes.sources[0],0x30,uint32_t(8));Store(routes.sources[0],0x34,uint32_t(8));routes.sources[0][0x38]=uint8_t(n%5==0);routes.sources[0][0x39]=0;
    const uint32_t id=uint32_t(rng());observerHeap.eventBuckets.fill(nullptr);
    for(unsigned i=0;i<3;++i) {
      auto* node=observerHeap.eventNodes[i].data();Store(node,0,vtable.data());Store(node,8,i<2?observerHeap.eventNodes[i+1].data():nullptr);
      Store(node,0x10,i==n%3?id:id+7*(i+1));Store(node,0x14,n%4?uint32_t(rng()%4):uint32_t(0));std::memcpy(node+0x58,trees.eventRoot,40);
    }
    if(n%17)observerHeap.eventBuckets[id%7]=observerHeap.eventNodes[0].data();else ++missing;
    for(auto& actual:observerHeap.registries) {
      Store(actual.data(),0x268,n%3?uint32_t(rng()%5):uint32_t(-1));Store(actual.data(),0x298,int32_t(rng()%3)-1);
      Store(actual.data(),0x2a0,observerHeap.event.data());Store(actual.data(),0x2a8,observerHeap.eventBuckets.data());Store(actual.data(),0x2b0,uint32_t(n%13?7:0));
    }
    auto* info=h.info;if(n%19==0) {std::memcpy(h.references[0]+0x78,h.info,48);info=h.references[0]+0x78;++aliases;}
    observerEnv.mutation=uint32_t(rng())&3;observerEnv.retry=n%7==0;
    registrationRouterEnv.mutation=0;registrationRouterEnv.retry=false;
    manager=routes.managers[0];registry=observerHeap.registries[0].data();source=routes.sources[0];
    const auto before=h;const auto beforeTrees=trees;const auto beforeRoutes=routes;const auto beforeObserver=observerHeap;const auto beforeIds=eventObserverIds;
    const auto clear=[&] {observerEnv.calls.clear();observerEnv.enters=observerEnv.badBoundary=0;registrationRouterEnv.calls.clear();registrationRouterEnv.badBoundary=0;};
    clear();native(nullptr,id,info);const auto after=h;const auto afterTrees=trees;const auto afterRoutes=routes;const auto afterObserver=observerHeap;const auto afterIds=eventObserverIds;
    const auto calls=observerEnv.calls;auto* wantRegistry=registry;const auto wantManager=manager;auto* wantSource=source;const auto nativeBad=observerEnv.badBoundary;
    for(unsigned i=0;i<8;++i) {finalized+=Load<uint32_t>(after.references[i],0xc0)==3;drained+=Load<uint32_t>(before.references[i],0x40)>0&&Load<uint32_t>(after.references[i],0x40)==0;deferred+=!Load<uint8_t*>(afterRoutes.sourceNodes[i],8);}
    removed+=8-Load<uint32_t>(afterRoutes.sources[0],0x34);for(const auto& call:calls) {locks+=call[0]==0;signals+=call[0]==2;destroys+=call[0]==6;}
    h=before;trees=beforeTrees;routes=beforeRoutes;observerHeap=beforeObserver;eventObserverIds=beforeIds;
    manager=routes.managers[0];registry=observerHeap.registries[0].data();source=routes.sources[0];clear();
    RemoveAudioEventObserver(registry,id,std::span<const uint8_t,48>(info,48),backend);
    check(std::memcmp(&h,&after,sizeof h)==0&&std::memcmp(&trees,&afterTrees,sizeof trees)==0&&std::memcmp(&routes,&afterRoutes,sizeof routes)==0&&std::memcmp(&observerHeap,&afterObserver,sizeof observerHeap)==0&&std::memcmp(&eventObserverIds,&afterIds,sizeof eventObserverIds)==0,n,"whole observer/tree/reference/ID/source/free-list/guards");
    check(registry==wantRegistry&&manager==wantManager&&source==wantSource,n,"actual globals after native signal callback");
    check(calls==observerEnv.calls,n,"actual OS/vf3 order/whole observer snapshots");
    check(!nativeBad&&!observerEnv.badBoundary&&!registrationRouterEnv.badBoundary&&registrationRouterEnv.calls.empty(),n,"required OS/vf3 binding with original finalizer/source router");
  }
  check(finalized&&drained&&removed&&deferred&&locks&&signals&&destroys&&aliases&&negative&&missing,cases,"coverage");
  std::printf("event-observer-lifetime:%u intact observer-to-outer/finalizer/source roots/%zu finalized/%zu drained/%zu removed/%zu deferred/%zu locks/%zu signals/%zu destroys/%zu aliases/%zu signednegative/%zu missing/%zu added checks/%zu mismatches\n",cases,finalized,drained,removed,deferred,locks,signals,destroys,aliases,negative,missing,checks,bad);
  totalChecks+=checks;return bad;
}


std::array<uint8_t,12> commandConsumerOriginal;
struct alignas(16) CommandConsumerHeap {
  AudioCommandQueue queue;uint8_t storage[544],object[32],target[32],notification,guard[15];
} commandConsumerHeap;
struct CommandConsumerEnv : AudioCommandExecutionEnv {
  uint8_t* cache=nullptr;uint32_t* processed=nullptr;uint32_t mutation=0,status=0;size_t badBoundary=0;
  std::vector<std::array<uint64_t,5>> calls;
  void Log(uint32_t kind,const void* object,uint64_t value=0) {
    calls.push_back({kind,uint64_t(object),value,Hash({reinterpret_cast<const uint8_t*>(&commandConsumerHeap),sizeof commandConsumerHeap}),
      Hash({cache,0x1c})^uint64_t(*processed)});
  }
  void Change() {
    auto& h=commandConsumerHeap;
    if(mutation&1)h.queue.frameMarkers=0;
    if(mutation&2)cache[0]^=0x49;
    if(mutation&4)*processed+=0x317u;
    if(mutation&8)h.queue.begin=h.storage+32;
    if(mutation&16)h.queue.read+=32;
  }
  void ResetOutput(uint8_t* object,uint8_t flag) override {
    badBoundary+=object!=commandConsumerHeap.object||flag!=1;Log(0,object,flag);
    commandConsumerHeap.object[7]^=0x31;Change();
  }
  uint32_t ConfigureOutput(uint8_t* descriptor,uint8_t* target) override {
    badBoundary+=target!=commandConsumerHeap.target||descriptor<commandConsumerHeap.storage+4||descriptor>=commandConsumerHeap.storage+512;
    Log(1,descriptor,uint64_t(target));descriptor[0xc]^=0x83;Change();return status;
  }
  void Counter(int64_t& value) override {
    badBoundary+=&value!=&commandConsumerHeap.queue.countera0;Log(2,&value);value=std::bit_cast<int64_t>(uint64_t(value)^0x34121572983764ull);
  }
  void Execute(AudioCommandConsumerContext&,uint16_t kind,uint8_t*,uint16_t,uint8_t&) override {
    ++badBoundary;std::printf("unbound normal command kind%u\n",kind);std::abort(); //required backend, never a discard path
  }
} commandConsumerEnv;
MSABI void ConsumerResetOutput(uint8_t* object,uint8_t flag) {commandConsumerEnv.ResetOutput(object,flag);}
MSABI uint32_t ConsumerConfigureOutput(uint8_t* descriptor,uint8_t* target) {return commandConsumerEnv.ConfigureOutput(descriptor,target);}
MSABI uint32_t ConsumerClock(int64_t* value) {commandConsumerEnv.Counter(*value);return 1;}
size_t CommandConsumerControl(ts::Oracle& o,size_t& totalChecks) {
  //Intact normal4d82b80 switch/loop. Only required output/reset/clock primitives controlled.
  o.exe.ref<std::array<uint8_t,12>>(0x4d82b80)=commandConsumerOriginal;
  o.exe.patch_jump(0x4dcfa60,reinterpret_cast<const void*>(&ConsumerResetOutput));
  o.exe.patch_jump(0x4dcfba0,reinterpret_cast<const void*>(&ConsumerConfigureOutput));
  o.exe.set_import("kernel32.dll!QueryPerformanceCounter",reinterpret_cast<const void*>(&ConsumerClock));
  const auto native=o.fn<MSABI bool(*)(AudioCommandQueue*,uint8_t,uint8_t*)>(0x4d82b80);
  auto cache=std::span<uint8_t,0x1c>(reinterpret_cast<uint8_t*>(o.exe.base+0xc2ea1dc),0x1c);auto& count=o.exe.ref<uint32_t>(0xc2eaa58);
  commandConsumerEnv.cache=cache.data();commandConsumerEnv.processed=&count;
  std::mt19937_64 rng(0x4d82b80);size_t checks=0,bad=0,entered=0,skipped=0,wrapped=0,markers=0,configured=0,clocks=0,resets=0,aliases=0,cacheChanges=0,stoppedBeforeMarker=0;
  const auto check=[&](bool good,unsigned n,const char* label) {++checks;if(!good&&bad++<12)std::printf("normal-command-control case%u %s differs\n",n,label);};
  constexpr unsigned cases=100000;
  for(unsigned n=0;n<cases;++n) {
    auto& h=commandConsumerHeap;auto* bytes=reinterpret_cast<uint8_t*>(&h);for(size_t i=0;i<sizeof h;++i)bytes[i]=uint8_t(rng());
    for(auto& byte:cache)byte=uint8_t(rng());count=uint32_t(rng());
    constexpr uint16_t kinds[]={4,9,15,30,31,50,51,63,64,65,66,0xffff};
    for(unsigned i=0;i<16;++i) {
      auto* record=h.storage+i*32;Store(record,0,uint16_t(29+rng()%4));uint16_t kind=kinds[rng()%std::size(kinds)];
      if(i==3||i==14||i==15)kind=0;Store(record,2,kind);
      if(kind==30)Store(record,4,h.object+0);else if(kind==31)Store(record,0x14,h.target+0);
    }
    h.queue.begin=h.storage;h.queue.end=h.storage+512;h.queue.capacity=512;
    const unsigned shape=n%5;
    h.queue.read=h.storage+(shape==1?448:shape==2?510:0);
    h.queue.write=shape==3?h.queue.read:h.storage+(shape==4?128:320);
    h.queue.frameMarkers=n%4==0?0:n%7==0?2:1;
    const uint8_t half=uint8_t(n%2?0:1+(rng()%255));
    auto* notification=n%11==0?cache.data():n%13==0?reinterpret_cast<uint8_t*>(&h.queue.frameMarkers):&h.notification;aliases+=notification!=&h.notification;
    //Each callback may change live read/begin, marker count, listener cache or wrapped process counter.
    commandConsumerEnv.mutation=uint32_t(rng())&31;commandConsumerEnv.status=n%3?uint32_t(rng()):1;
    if(n%17==0) {std::memcpy(cache.data()+4,h.storage+4,24);h.storage[2]=65;h.storage[3]=0;}
    const auto before=h;const std::array<uint8_t,0x1c> beforeCache=o.exe.ref<std::array<uint8_t,0x1c>>(0xc2ea1dc);const auto beforeCount=count;
    const auto clear=[&] {commandConsumerEnv.calls.clear();commandConsumerEnv.badBoundary=0;};
    clear();const bool want=native(&h.queue,half,notification);const auto after=h;
    const auto afterCache=o.exe.ref<std::array<uint8_t,0x1c>>(0xc2ea1dc);const auto afterCount=count;const auto calls=commandConsumerEnv.calls;const auto nativeBad=commandConsumerEnv.badBoundary;
    entered+=want;skipped+=!want;wrapped+=want&&(shape==1||shape==2);cacheChanges+=afterCache!=beforeCache;
    markers+=want&&h.queue.frameMarkers!=before.queue.frameMarkers;stoppedBeforeMarker+=want&&h.queue.read&&Load<uint16_t>(h.queue.read,2)==0;
    for(const auto& call:calls) {resets+=call[0]==0;configured+=call[0]==1;clocks+=call[0]==2;}
    h=before;o.exe.ref<std::array<uint8_t,0x1c>>(0xc2ea1dc)=beforeCache;count=beforeCount;clear();
    AudioCommandConsumerContext context{h.queue,count,cache};const bool got=ConsumeAudioCommands(context,half,*notification,commandConsumerEnv);
    check(want==got,n,"native entry/half-buffer/marker result");
    check(std::memcmp(&h,&after,sizeof h)==0&&o.exe.ref<std::array<uint8_t,0x1c>>(0xc2ea1dc)==afterCache&&count==afterCount,n,"whole queue/storage/notification/cache/processed-count/guards");
    check(calls==commandConsumerEnv.calls,n,"actual output/reset/clock arguments/order/whole-state snapshots");
    check(!nativeBad&&!commandConsumerEnv.badBoundary,n,"required execution/output/clock boundaries");
  }
  check(entered&&skipped&&wrapped&&markers&&configured&&clocks&&resets&&aliases&&cacheChanges&&stoppedBeforeMarker,cases,"coverage");
  std::printf("normal-command-control:%u intact roots/%zu entered/%zu skipped/%zu wrapping/%zu markerchanges/%zu configurations/%zu clocks/%zu resets/%zu aliases/%zu cachechanges/%zu markerstops/%zu added checks/%zu mismatches\n",cases,entered,skipped,wrapped,markers,configured,clocks,resets,aliases,cacheChanges,stoppedBeforeMarker,checks,bad);
  totalChecks+=checks;return bad;
}

struct CallbackHeap {
  std::array<uint64_t,1024> bitmap;
  msm2::audio::SourceInstanceRecord instance;
  alignas(8) std::array<uint8_t,40> info;
} callbackHeap;
struct InstanceCallbackEnv : msm2::audio::SourceInstanceCallbackEnv {
  MSABI uint16_t (*encode)(float)=nullptr;
  uint32_t mutation=0;
  const uint8_t* info=nullptr;
  std::vector<std::array<uint64_t,4>> calls;
  size_t badBoundary=0;
  uint16_t EncodeDuration(float value) override {return msm2::ToHalf(value);} //single canonical3079ae0 implementation
  void QueueCallback(const std::array<uint16_t,2>& message) override {
    calls.push_back({0,uint64_t(message[0])|(uint64_t(message[1])<<16),Hash({reinterpret_cast<const uint8_t*>(&callbackHeap),sizeof callbackHeap}),0});
    if(mutation&1)callbackHeap.info[0x20]^=0x52;
    if(mutation&2)Store(callbackHeap.instance.bytes.data(),6,uint16_t(0xffff));
  }
  void DialogCallback(uint32_t type,std::span<const uint8_t> payload) override {
    badBoundary+=payload.data()!=info;
    calls.push_back({1,type,Hash({reinterpret_cast<const uint8_t*>(&callbackHeap),sizeof callbackHeap}),uint64_t(payload.data())});
    if(mutation&4)callbackHeap.bitmap[0]^=0x528a1732u;
  }
} instanceCallbackEnv;
MSABI bool QueueInstanceCallback(const void* queue,const std::array<uint16_t,2>** message,uint64_t* bytes,uint32_t count) {
  instanceCallbackEnv.badBoundary+=uint64_t(queue)!=ts::Oracle::get().exe.base+0x9f6a620||*bytes!=4||count!=1;
  instanceCallbackEnv.QueueCallback(**message);return false;
}
MSABI void InstanceDialogCallback(const void* owner,uint32_t type,const uint8_t* payload) {
  instanceCallbackEnv.badBoundary+=uint64_t(owner)!=ts::Oracle::get().exe.base+0xc0dd150;
  instanceCallbackEnv.DialogCallback(type,{payload,payload?callbackHeap.info.size():0});
}
size_t InstanceCallbacks(ts::Oracle& o,size_t& totalChecks) {
  o.exe.patch_jump(0x3097bf0,(const void*)&QueueInstanceCallback);o.exe.patch_jump(0x2d42930,(const void*)&InstanceDialogCallback);
  const auto callback=o.fn<MSABI void (*)(uint32_t,const uint8_t*)>(0x2d52560);
  const auto gate=o.fn<MSABI bool (*)(uint32_t)>(0x2d42d00);
  instanceCallbackEnv.encode=o.fn<MSABI uint16_t (*)(float)>(0x3079ae0); //original six-ins conversion never patched
  auto& bitmap=o.exe.ref<uint64_t*>(0x9f6a608);msm2::audio::SourceInstanceCallbackContext context{bitmap};
  constexpr uint32_t types[]={1,8,0x80,0,0x100,0x200,0x400,0x800,0x1000,0x2000,0x4000,0x3000,0x101,0x80000000,0xffffffff};
  constexpr uint16_t indexes[]={0,1,63,64,4095,4096,8191,8192,65534,0xffff};
  constexpr uint32_t floats[]={0,1,0x80000000,0x3f800000,0xbf800000,0x477fe000,0x477ff000,0x7f800000,0xff800000,0x7fa163b2,0xffc263b2};
  std::mt19937 rng(0x2d52560);size_t bad=0,checks=0,queued=0,duration=0,dialogs=0,sentinels=0;
  const auto check=[&](bool good,unsigned n,const char* label){++checks;if(!good&&bad++<12)std::printf("instance-callback case%u %s differs\n",n,label);};
  const uint32_t csr=simd::getcsr();
  for(unsigned n=0;n<100000;++n) {
    simd::setcsr(n&1?0x9fc0:0x1f80);
    constexpr int rounding[]={FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO};
    std::fesetround(rounding[n%4]);
    const uint32_t type=n%3?types[rng()%std::size(types)]:uint32_t(rng());
    const uint16_t index=n%3?indexes[rng()%std::size(indexes)]:uint16_t(rng());
    for(auto& b:callbackHeap.info)b=uint8_t(rng());for(auto& b:callbackHeap.instance.bytes)b=uint8_t(rng());
    const bool special=type==1||type==8||type==0x80;
    const auto* info=n%11||special?callbackHeap.info.data():nullptr;
    Store(callbackHeap.info.data(),0,n%7?callbackHeap.instance.bytes.data():static_cast<uint8_t*>(nullptr));
    Store(callbackHeap.instance.bytes.data(),6,index);
    Store(callbackHeap.info.data(),0x18,std::bit_cast<float>(n%2?floats[rng()%std::size(floats)]:uint32_t(rng())));
    const float input=Load<float>(callbackHeap.info.data(),0x18);
    check(instanceCallbackEnv.encode(input)==msm2::ToHalf(input),n,"canonical half raw specials/all caller rounding modes");
    callbackHeap.bitmap[index>>6]=n%3?uint64_t(rng())<<32|rng():0;
    bitmap=callbackHeap.bitmap.data();instanceCallbackEnv.info=info;instanceCallbackEnv.mutation=rng()%8;
    instanceCallbackEnv.calls.clear();instanceCallbackEnv.badBoundary=0;
    const auto before=callbackHeap;callback(type,info);const auto after=callbackHeap;
    const auto expectedCalls=instanceCallbackEnv.calls;const auto nativeBad=instanceCallbackEnv.badBoundary;
    callbackHeap=before;instanceCallbackEnv.calls.clear();instanceCallbackEnv.badBoundary=0;
    msm2::audio::DispatchSourceInstanceCallback(type,{info,info?callbackHeap.info.size():0},context,instanceCallbackEnv);
    check(std::memcmp(&callbackHeap,&after,sizeof after)==0,n,"whole callback/instance/bitmap/guards and no direct teardown");
    check(instanceCallbackEnv.calls==expectedCalls&&nativeBad==0&&instanceCallbackEnv.badBoundary==0,n,"exact four-byte queue/dialog arguments/order");
    check(gate(type)==msm2::audio::IsSourceDialogCallback(type),n,"actual signed enum gate, combined flags rejected");
    for(const auto& call:expectedCalls) {queued+=call[0]==0;duration+=call[0]==0&&type==8;dialogs+=call[0]==1;}
    sentinels+=special&&index==0xffff;
  }
  std::fesetround(FE_TONEAREST);simd::setcsr(csr);check(queued>3000&&duration>1000&&dialogs>20000&&sentinels>1000,0,"instance callback enum/occupied/duration branch coverage");
  std::printf("instance-callback:100000 retained entries/%zu four-byte queues/%zu durations/%zu dialogs/%zu sentinels/canonical half raw modes checked/%zu added checks/%zu mismatches\n",
    queued,duration,dialogs,sentinels,checks,bad);totalChecks+=checks;return bad;
}
}
int main() {
  auto& o=ts::Oracle::get();env.oracle=&o;
  sourceControlOriginal=o.exe.ref<std::array<uint8_t,12>>(0x2d50640);
  playingRegisterOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4d730f0);
  playingCancelOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4d747d0);
  playingObserverOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4da3ab0);
  const auto originalReserve=o.exe.ref<std::array<uint8_t,16>>(0x4d85e40);
  const auto originalWait=o.exe.ref<std::array<uint8_t,16>>(0x4d7ed90);
  const auto originalDrain=o.exe.ref<std::array<uint8_t,16>>(0x4d85670);
  const auto originalCookieRelease=o.exe.ref<std::array<uint8_t,16>>(0x4d607f0);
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
    RingState state{read,write,begin,end,pending,768};auto ring=state.View();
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
    RingState state{concurrentBytes.data(),concurrentBytes.data(),concurrentBytes.data(),concurrentBytes.data()+concurrentBytes.size(),0,8192};
    auto ring=state.View();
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

  o.exe.ref<std::array<uint8_t,16>>(0x4d85e40)=originalReserve;
  o.exe.set_import("kernel32.dll!EnterCriticalSection",(const void*)&Enter);
  o.exe.set_import("kernel32.dll!LeaveCriticalSection",(const void*)&Leave);
  o.exe.patch_jump(0x4d7ed90,(const void*)&Wait);
  commandConsumerOriginal=o.exe.ref<std::array<uint8_t,12>>(0x4d82b80);
  o.exe.patch_jump(0x4d82b80,(const void*)&Consume);
  const auto reserve=o.fn<MSABI uint8_t* (*)(void*,uint16_t,uint32_t)>(0x4d85e40);
  ringEnv.nativeQueue=env.queues[0].data();ringEnv.bytes=ringBytes;
  ringEnv.critical=&o.exe.ref<uint8_t>(0xc2e9dc0);
  size_t slowCases=0,slowSuccess=0,waits=0,drains=0,retries=0;
  for(unsigned n=0;n<100000;++n) {
    for(auto& b:ringBytes)b=uint8_t(rng());
    for(auto& b:env.queues[0])b=uint8_t(rng());
    auto* begin=ringBytes.data()+16;auto* end=begin+768;
    auto* read=n%3?begin:begin+4*(rng()%193);
    auto* write=n%3?end-4:begin+4*(rng()%193);
    const int32_t pending=std::bit_cast<int32_t>(uint32_t(rng()));
    const uint32_t capacity=n%17?768:uint32_t(rng()%80);
    const uint16_t kind=uint16_t(rng());
    const uint32_t requested=n%11?uint32_t(rng()%129):uint32_t(769+rng()%64);
    RingState state{read,write,begin,end,pending,capacity};auto ring=state.View();ringEnv.ring=&ring;
    ringEnv.allowEnter=n%7==0;ringEnv.shrinkAfterLeave=n%13==0;ringEnv.releaseAfter=1+n%4;
    Store(env.queues[0].data(),0x10,read);Store(env.queues[0].data(),0x18,write);
    Store(env.queues[0].data(),0x20,begin);Store(env.queues[0].data(),0x28,end);
    Store(env.queues[0].data(),0xb4,pending);Store(env.queues[0].data(),0x30,capacity);
    const auto beforeRing=ringBytes;const auto beforeQueue=env.queues[0];
    ringEnv.calls.clear();ringEnv.consumes=0;ringEnv.native=true;
    auto* expected=reserve(env.queues[0].data(),kind,requested);
    const auto expectedRing=ringBytes;const auto expectedQueue=env.queues[0];const auto expectedCalls=ringEnv.calls;
    ringBytes=beforeRing;env.queues[0]=beforeQueue;ringEnv.calls.clear();ringEnv.consumes=0;ringEnv.native=false;
    auto* actual=ReserveAudioCommand(ring,kind,requested,ringEnv);
    auto actualQueue=beforeQueue;
    Store(actualQueue.data(),0x10,ring.read);Store(actualQueue.data(),0x18,ring.write);
    Store(actualQueue.data(),0x20,ring.begin);Store(actualQueue.data(),0x28,ring.end);
    Store(actualQueue.data(),0xb4,ring.pendingWrites);Store(actualQueue.data(),0x30,ring.capacity);
    check(actual==expected,n,"slow reservation actual address/size rejection");
    check(actualQueue==expectedQueue&&ringBytes==expectedRing,n,"slow whole ring/header/guards/counters");
    check(ringEnv.calls==expectedCalls,n,"slow ordered actual lock/wait/drain state/bytes");
    ++slowCases;slowSuccess+=actual!=nullptr;
    const auto count=[&](uint32_t kind) {size_t total=0;for(const auto& c:expectedCalls)total+=c.kind==kind;return total;};
    waits+=count(2);drains+=count(3);retries+=count(0)>1;
  }
  std::printf("command-reserve:%zu cases/%zu successes/%zu waits/%zu drains/%zu repeated locks;%zu checks/%zu mismatches\n",
              slowCases,slowSuccess,waits,drains,retries,checks,bad);

  o.exe.ref<std::array<uint8_t,16>>(0x4d7ed90)=originalWait;
  o.exe.set_import("kernel32.dll!QueryPerformanceCounter",(const void*)&Counter);
  o.exe.set_import("kernel32.dll!Sleep",(const void*)&Sleep);
  const auto wait=o.fn<MSABI void (*)(int32_t*)>(0x4d7ed90);
  const auto oldCsr=simd::getcsr();
  size_t waitCases=0,counterCalls=0,sleepCalls=0,frequencyChanges=0;
  constexpr uint32_t frequencies[]={0,0x80000000,1,0x80000001,0x4b189680,0x3f800000,0xbf800000,0x7f800000,
                                   0xff800000,0x7fc34567,0x7f7fffff,0x5f800000};
  for(unsigned n=0;n<100000;++n) {
    simd::setcsr(n&1?0x9fc0:0x1f80);
    int32_t pending=n%3?std::bit_cast<int32_t>(uint32_t(rng())):0;const auto beforePending=pending;
    const float frequency=std::bit_cast<float>(n%3?frequencies[rng()%std::size(frequencies)]:uint32_t(rng()));
    float actualFrequency=frequency;
    waitEnv.pending=&pending;waitEnv.frequency=&o.exe.ref<float>(0xc2ea234);*waitEnv.frequency=frequency;
    for(auto& counter:waitEnv.counters)counter=std::bit_cast<int64_t>(rng());
    waitEnv.writeMask=rng();waitEnv.changedFrequency=uint32_t(rng());waitEnv.changeFrequency=n%11==0;
    waitEnv.startWriters=n%13==0;waitEnv.releaseCounter=n%7?4:0;waitEnv.releaseSleep=1+n%5;
    waitEnv.counterCalls=waitEnv.sleepCalls=0;waitEnv.calls.clear();waitEnv.native=true;
    wait(&pending);
    const auto expectedPending=pending;const auto expectedCalls=waitEnv.calls;
    const uint32_t expectedFrequency=std::bit_cast<uint32_t>(*waitEnv.frequency);
    pending=beforePending;waitEnv.frequency=&actualFrequency;
    waitEnv.counterCalls=waitEnv.sleepCalls=0;waitEnv.calls.clear();waitEnv.native=false;
    WaitForAudioCommandWriters(pending,actualFrequency,waitEnv);
    check(pending==expectedPending,n,"writer wait actual atomic count");
    check(std::bit_cast<uint32_t>(actualFrequency)==expectedFrequency,n,"writer wait live frequency after counter service");
    check(waitEnv.calls==expectedCalls,n,"writer wait exact spin/counter/sleep order/inputs");
    ++waitCases;counterCalls+=waitEnv.counterCalls;sleepCalls+=waitEnv.sleepCalls;frequencyChanges+=waitEnv.changeFrequency;
  }
  simd::setcsr(oldCsr);
  std::printf("command-wait:%zu cases/%zu actual counter reads/%zu sleeps/%zu live frequency changes;%zu checks/%zu mismatches\n",
              waitCases,counterCalls,sleepCalls,frequencyChanges,checks,bad);

  o.exe.patch_jump(0x4cec980,(const void*)&Allocate);
  o.exe.set_import("kernel32.dll!QueryPerformanceCounter",(const void*)&QueueCounter);
  const auto construct=o.fn<MSABI AudioCommandQueue* (*)(AudioCommandQueue*)>(0x4d7e6e0);
  const auto initialize=o.fn<MSABI uint32_t (*)(AudioCommandQueue*)>(0x4d80b50);
  queueEnv.queue=reinterpret_cast<AudioCommandQueue*>(env.queues[0].data());
  size_t queueCases=0,allocations=0,allocationFailures=0,zeroCapacities=0,omittedClockWrites=0;
  for(unsigned n=0;n<100000;++n) {
    for(auto& b:env.queues[0])b=uint8_t(rng());
    const auto beforeConstructor=env.queues[0];const uint64_t stamp=rng();o.exe.ref<uint64_t>(0xc2ea780)=stamp;
    auto* expectedObject=construct(queueEnv.queue);const auto expectedConstructed=env.queues[0];
    env.queues[0]=beforeConstructor;auto* actualObject=ConstructAudioCommandQueue(*queueEnv.queue,stamp);
    check(actualObject==expectedObject,n,"queue constructor actual record address");
    check(env.queues[0]==expectedConstructed,n,"queue constructor whole fields/reserved/guards/native stamp");
    //Some initialized inputs retain prior native field bytes, to expose partial failure and overwrite edges.
    if(n%3==0)env.queues[0]=beforeConstructor;
    for(auto& block:queueEnv.memory)for(auto& b:block)b=uint8_t(rng());
    queueEnv.allocation=0;queueEnv.failAt=n%5;queueEnv.clock=std::bit_cast<int64_t>(rng());
    queueEnv.writeClock=n%7!=0;queueEnv.changedPending=uint32_t(rng());
    uint32_t capacity=n%11?uint32_t(rng()%769):0;
    if(n%19==0) {capacity=UINT32_MAX;queueEnv.failAt=1;}
    o.exe.ref<uint32_t>(0xc2e9d1c)=capacity;
    const auto beforeQueue=env.queues[0];const auto beforeMemory=queueEnv.memory;
    queueEnv.calls.clear();const auto expected=initialize(queueEnv.queue);
    const auto expectedQueue=env.queues[0];const auto expectedMemory=queueEnv.memory;const auto expectedCalls=queueEnv.calls;
    env.queues[0]=beforeQueue;queueEnv.memory=beforeMemory;queueEnv.calls.clear();queueEnv.allocation=0;
    const auto actual=InitializeAudioCommandQueue(*queueEnv.queue,capacity,queueEnv);
    check(actual==expected,n,"queue initialization native1/2/52 status");
    check(env.queues[0]==expectedQueue&&queueEnv.memory==expectedMemory,n,"queue entire partial metadata/free chains/payload/guards");
    check(queueEnv.calls==expectedCalls,n,"queue actual pool/size/counter/side-effect order");
    auto borrowed=queueEnv.queue->Ring();
    if(&borrowed.pendingWrites!=&queueEnv.queue->pendingWrites||&borrowed.read!=&queueEnv.queue->read||
       &borrowed.capacity!=&queueEnv.queue->capacity)std::abort();
    ++queueCases;allocations+=queueEnv.allocation;allocationFailures+=actual!=1;zeroCapacities+=capacity==0;
    omittedClockWrites+=!queueEnv.writeClock;
  }
  std::printf("command-queue:%zu cases/%zu actual allocations/%zu allocation failures/%zu zero capacities/%zu omitted clock writes;%zu checks/%zu mismatches\n",
              queueCases,allocations,allocationFailures,zeroCapacities,omittedClockWrites,checks,bad);

  o.exe.patch_jump(0x4d85670,(const void*)&Drain);
  o.exe.patch_jump(0x4dfef70,(const void*)&Prepare);
  o.exe.patch_jump(0x4d747d0,(const void*)&Cancel);
  o.exe.patch_jump(0x4cec920,(const void*)&Free);
  const auto release=o.fn<MSABI void (*)(AudioCommandQueue*)>(0x4d87b40);
  const auto releaseList=o.fn<MSABI void (*)(AudioCommandPendingList*)>(0x4d87a50);
  const auto destroy=o.fn<MSABI void (*)(AudioCommandQueue*)>(0x4d7e820);
  std::array<uint64_t,11> contextVtable{};contextVtable[3]=reinterpret_cast<uintptr_t>(&DestroyContext);
  contextVtable[10]=reinterpret_cast<uintptr_t>(&Reset);
  std::array<uint64_t,2> actionVtable{};actionVtable[1]=reinterpret_cast<uintptr_t>(&DestroyAction);
  const auto* contextTable=contextVtable.data();const auto* actionTable=actionVtable.data();
  releaseEnv.queue=queueEnv.queue;releaseEnv.manager=&releaseEnv;
  o.exe.ref<const void*>(0xc2e9cd8)=releaseEnv.manager;
  size_t releaseCases=0,activeNodes=0,outsideFrees=0,contextDestroys=0,historyFrees=0;
  constexpr uint16_t kinds[]={0x403,0x503,0,0x513};
  constexpr uint32_t refs[]={1,2,0,UINT32_MAX};
  for(unsigned n=0;n<120000;++n) {
    for(auto& b:env.queues[0])b=uint8_t(rng());
    for(auto& block:queueEnv.memory)for(auto& b:block)b=uint8_t(rng());
    for(auto& block:releaseEnv.actions)for(auto& b:block)b=uint8_t(rng());
    for(auto& block:releaseEnv.contexts)for(auto& b:block)b=uint8_t(rng());
    for(auto& b:releaseEnv.history)b=uint8_t(rng());
    std::array<uint8_t,sizeof releaseEnv.outside> outsideBytes;
    for(auto& b:outsideBytes)b=uint8_t(rng());std::memcpy(releaseEnv.outside.data(),outsideBytes.data(),outsideBytes.size());
    o.exe.ref<uint64_t>(0xc2ea780)=rng();construct(queueEnv.queue);
    o.exe.ref<uint32_t>(0xc2e9d1c)=rng()%769;
    queueEnv.allocation=0;queueEnv.failAt=0;queueEnv.writeClock=n%5!=0;queueEnv.calls.clear();
    if(initialize(queueEnv.queue)!=1)std::abort();
    releaseEnv.mutations=rng();
    releaseEnv.queue->history=n%5?releaseEnv.history.data()+16:nullptr;
    releaseEnv.queue->historyCount=uint32_t(rng());releaseEnv.queue->historyCapacity=uint32_t(rng());
    const unsigned operation=n%3;
    unsigned row=0;
    for(unsigned side=0;side<2;++side) {
      auto& list=side?queueEnv.queue->list60:queueEnv.queue->list38;
      const unsigned nodes=rng()%8;
      for(unsigned i=0;i<nodes;++i,++row) {
        auto* node=list.free;list.free=node->next;
        auto* action=releaseEnv.actions[row].data()+16;auto* context=releaseEnv.contexts[row].data()+16;
        Store(action,0,actionTable);Store(action,8,context);Store(action,0x30,uint32_t(rng()));
        Store(context,0,contextTable);Store(context,0x14,refs[rng()%std::size(refs)]);Store(context,0x34,kinds[rng()%std::size(kinds)]);
        node->action=action;node->next=nullptr;
        if(list.tail)list.tail->next=node;else list.head=node;
        list.tail=node;++list.live;
      }
      if(n%7==0) {auto* node=&releaseEnv.outside[side];node->next=list.free;list.free=node;}
      if(n%11==0)list.live=uint32_t(rng()); //Native decrement wrap is independent of list length.
    }
    activeNodes+=row;
    const auto beforeQueue=env.queues[0];const auto beforeMemory=queueEnv.memory;
    const auto beforeActions=releaseEnv.actions;const auto beforeContexts=releaseEnv.contexts;const auto beforeOutside=releaseEnv.outside;
    const auto beforeHistory=releaseEnv.history;
    releaseEnv.calls.clear();
    if(operation==0)release(releaseEnv.queue);
    else if(operation==1)releaseList(n&1?&releaseEnv.queue->list60:&releaseEnv.queue->list38);
    else destroy(releaseEnv.queue);
    const auto expectedQueue=env.queues[0];const auto expectedMemory=queueEnv.memory;
    const auto expectedActions=releaseEnv.actions;const auto expectedContexts=releaseEnv.contexts;const auto expectedOutside=releaseEnv.outside;
    const auto expectedHistory=releaseEnv.history;const auto expectedCalls=releaseEnv.calls;
    env.queues[0]=beforeQueue;queueEnv.memory=beforeMemory;releaseEnv.actions=beforeActions;releaseEnv.contexts=beforeContexts;
    releaseEnv.outside=beforeOutside;releaseEnv.history=beforeHistory;releaseEnv.calls.clear();
    if(operation==0)ReleaseAudioCommandQueue(*releaseEnv.queue,releaseEnv);
    else if(operation==1)ReleaseAudioCommandPendingList(n&1?releaseEnv.queue->list60:releaseEnv.queue->list38,releaseEnv);
    else DestroyAudioCommandQueue(*releaseEnv.queue,releaseEnv);
    check(env.queues[0]==expectedQueue&&queueEnv.memory==expectedMemory,n,"queue teardown entire record/pools/guards/partial resets");
    check(releaseEnv.actions==expectedActions&&releaseEnv.contexts==expectedContexts&&releaseEnv.history==expectedHistory&&
          std::memcmp(releaseEnv.outside.data(),expectedOutside.data(),sizeof expectedOutside)==0,n,"queue teardown action/context/refcount/links/history");
    check(releaseEnv.calls==expectedCalls,n,"queue teardown exact drain/prepare/reset/cancel/release/destroy/free order and input state");
    for(const auto& call:expectedCalls) {
      outsideFrees+=call[0]==6&&(call[1]==reinterpret_cast<uintptr_t>(&releaseEnv.outside[0])||call[1]==reinterpret_cast<uintptr_t>(&releaseEnv.outside[1]));
      contextDestroys+=call[0]==4;historyFrees+=call[0]==6&&call[1]==reinterpret_cast<uintptr_t>(releaseEnv.history.data()+16);
    }
    ++releaseCases;
  }
  std::printf("command-release:%zu cases/%zu active nodes/%zu outside pool frees/%zu context destroys/%zu history frees;%zu checks/%zu mismatches\n",
              releaseCases,activeNodes,outsideFrees,contextDestroys,historyFrees,checks,bad);

  o.exe.ref<std::array<uint8_t,16>>(0x4d85670)=originalDrain;
  o.exe.patch_jump(0x4d747d0,(const void*)&DrainCancel);
  o.exe.patch_jump(0x4cec920,(const void*)&DrainFree);
  o.exe.patch_jump(0x4d607f0,(const void*)&Cookie);
  contextVtable[3]=reinterpret_cast<uintptr_t>(&DrainDestroy);
  drainEnv.queue=queueEnv.queue;drainEnv.manager=&drainEnv;drainEnv.callback=reinterpret_cast<uintptr_t>(&HistoryCallback);
  o.exe.ref<const void*>(0xc2e9cd8)=drainEnv.manager;
  const auto discard=o.fn<MSABI void (*)(AudioCommandQueue*)>(0x4d85670);
  constexpr uint16_t commandKinds[]={1,2,3,11,12,18,25,34,35,36,40,43,49,57,61,0,64,0xffff};
  size_t drainCases=0,drainRecords=0,drainWraps=0,callbacks=0,cookies=0,cancels=0,payloadFrees=0;
  for(unsigned n=0;n<100000;++n) {
    for(auto& b:env.queues[0])b=uint8_t(rng());
    for(auto& block:queueEnv.memory)for(auto& b:block)b=uint8_t(rng());
    for(auto& block:drainEnv.contexts)for(auto& b:block)b=uint8_t(rng());
    for(auto& block:drainEnv.payloads)for(auto& b:block)b=uint8_t(rng());
    for(auto& row:drainEnv.history) {
      std::array<uint8_t,32> raw;for(auto& b:raw)b=uint8_t(rng());std::memcpy(&row,raw.data(),32);
    }
    o.exe.ref<uint64_t>(0xc2ea780)=rng();construct(queueEnv.queue);
    o.exe.ref<uint32_t>(0xc2e9d1c)=768;queueEnv.allocation=0;queueEnv.failAt=0;queueEnv.calls.clear();
    if(initialize(queueEnv.queue)!=1)std::abort();
    drainEnv.mutations=rng();
    drainEnv.queue->history=reinterpret_cast<uint8_t*>(drainEnv.history.data());drainEnv.queue->historyCount=n%7?3:0;
    for(unsigned i=0;i<3;++i) {drainEnv.history[i].id=i==1?11:7;drainEnv.history[i].callback=drainEnv.callback;}
    auto* begin=queueEnv.queue->begin;
    const unsigned count=n%11?1+rng()%4:0;
    const bool wrap=n%4==0&&count>2;const unsigned start=n%4==0?384:0;
    queueEnv.queue->read=begin+start;
    unsigned at=start;
    for(unsigned i=0;i<count;++i) {
      if(at==640&&n%4==0) {Store(begin+at,0,uint16_t(128));Store(begin+at,2,uint16_t(63));at=0;}
      auto* record=begin+at;const uint16_t kind=commandKinds[rng()%std::size(commandKinds)];
      Store(record,0,uint16_t(128));Store(record,2,kind);
      auto* context=drainEnv.contexts[i].data()+16;auto* owned=drainEnv.payloads[i].data()+16;
      Store(context,0,contextTable);Store(context,0x14,refs[rng()%std::size(refs)]);Store(context,0x74,uint32_t(rng()));
      if(kind==1) {Store(record,0x0c,uint32_t(rng()));Store(record,0x28,context);Store(record,0x14,n%3?owned:nullptr);}
      else if(kind==25) {Store(record,4,context);Store(record,0x0c,uint32_t(n%2?3:rng()));}
      else if(kind==34||kind==35||kind==36||kind==40) {
        Store(record,0x0c,kind==36&&n%3==0?nullptr:context);
        if(kind==35)Store(record,0x18,uint32_t(rng()));
      } else if(kind==18)Store(record,0x0c,n%3?owned:nullptr);
      else if(kind==43||kind==49)Store(record,4,n%3?owned:nullptr);
      else if(kind==61)Store(record,0x14,n%3?owned:nullptr);
      else if(kind==57)Store(record,4,uint32_t(n%3?7:99));
      at+=128;
    }
    queueEnv.queue->write=begin+at;
    const auto beforeQueue=env.queues[0];const auto beforeMemory=queueEnv.memory;
    const auto beforeContexts=drainEnv.contexts;const auto beforePayloads=drainEnv.payloads;const auto beforeHistory=drainEnv.history;
    drainEnv.calls.clear();discard(drainEnv.queue);
    const auto expectedQueue=env.queues[0];const auto expectedMemory=queueEnv.memory;
    const auto expectedContexts=drainEnv.contexts;const auto expectedPayloads=drainEnv.payloads;const auto expectedHistory=drainEnv.history;
    const auto expectedCalls=drainEnv.calls;
    env.queues[0]=beforeQueue;queueEnv.memory=beforeMemory;drainEnv.contexts=beforeContexts;drainEnv.payloads=beforePayloads;
    drainEnv.history=beforeHistory;drainEnv.calls.clear();DiscardAudioCommands(*drainEnv.queue,drainEnv);
    check(env.queues[0]==expectedQueue&&queueEnv.memory==expectedMemory,n,"discard whole queue/ring/owned payload clears/guards/cursors");
    check(drainEnv.contexts==expectedContexts&&drainEnv.payloads==expectedPayloads&&
          std::memcmp(drainEnv.history.data(),expectedHistory.data(),sizeof expectedHistory)==0,n,"discard context refs/cookie/history user-state/guards");
    check(drainEnv.calls==expectedCalls,n,"discard exact cancel/ref/destructor/free/cookie/registered callback inputs/order");
    for(const auto& call:expectedCalls) {callbacks+=call[0]==4;cookies+=call[0]==3;cancels+=call[0]==0;payloadFrees+=call[0]==2;}
    ++drainCases;drainRecords+=count;drainWraps+=wrap;
  }
  std::printf("command-discard:%zu cases/%zu records/%zu wraps/%zu callbacks/%zu cookies/%zu cancels/%zu payload frees;%zu checks/%zu mismatches\n",
              drainCases,drainRecords,drainWraps,callbacks,cookies,cancels,payloadFrees,checks,bad);
  o.exe.patch_jump(0x4d85e40,(const void*)&Reserve);
  o.exe.patch_jump(0x2d2d430,(const void*)&SourceRtpcWarning);
  o.exe.patch_jump(0x2d2f1a0,(const void*)&SourceRtpcSetLog);
  const auto sourceRtpc=o.fn<MSABI bool (*)(uint32_t,uint32_t,float,const char*,const char*,float,uint32_t)>(0x2d53300);
  std::array<msm2::audio::SourceRecord,8> sources;
  std::array<msm2::audio::SourceSlot,8> sourceSlots;
  msm2::audio::SourcePool sourcePool{sources,sourceSlots,nullptr,8,{},0,0,{}};
  o.exe.ref<msm2::audio::SourceSlot*>(0xc0de080)=sourceSlots.data();o.exe.ref<uint32_t>(0xc0de074)=sourceSlots.size();
  alignas(8) std::array<uint8_t,0x68> metadata;
  std::array<std::array<uint8_t,16>,16> policies;
  const char* curveNames[]={"Linear","Exponential","Sine","Logarithmic","unknown4","unknown5","unknown6","unknown7"};
  for(unsigned i=0;i<std::size(curveNames);++i)o.exe.ref<const char*>(0x9f73fb8+i*8)=curveNames[i];
  size_t backendPosts=0,backendLogs=0,backendSkip=0,sourceKeys=0,backendAliases=0;
  constexpr uint32_t fadeBits[]={0,0x80000000,1,0x80000001,0x3a03126f,0xba03126f,0x3a449ba6,0xba449ba6,
    0x3f800000,0xbf800000,0x7f800000,0xff800000,0x7fc23456,0x7fa34567,0x49ffffff,0xc9ffffff};
  for(unsigned n=0;n<120000;++n) {
    simd::setcsr(n<60000?0x1f80:0x9fc0);
    for(auto& record:sources)for(auto& b:record.bytes)b=uint8_t(rng());
    for(auto& b:metadata)b=uint8_t(rng());
    for(auto& row:policies)for(auto& b:row)b=uint8_t(rng());
    for(unsigned i=0;i<sources.size();++i) {
      Store(sources[i].bytes.data(),0x40,curveNames[i]);
      sourceSlots[i].source=&sources[i];sourceSlots[i].index=uint16_t(i);sourceSlots[i].generation=uint16_t(1+rng()%0x7fff);
      sourceSlots[i].reserved=uint32_t(rng());
      Store(policies[i*2].data(),0,uint32_t(i));Store(policies[i*2+1].data(),0,uint32_t(i));
      Store(policies[i*2].data(),6,uint16_t(rng()));Store(policies[i*2+1].data(),6,uint16_t(rng()));
    }
    uint32_t handle=(uint32_t(sourceSlots[n%8].generation)<<16)|(n%8);
    switch(n%7) {case 0:handle=0;break;case 1:handle=0x8001;break;case 2:handle^=0x10000;break;case 3:handle|=0x80000000;break;default:break;}
    if(n%11==0)sourceSlots[n%8].generation|=0x8000;
    const uint32_t id=rng()%10,curve=rng()%8;
    const float value=std::bit_cast<float>(n%3?values[rng()%std::size(values)]:uint32_t(rng()));
    const float time=std::bit_cast<float>(n%3?fadeBits[rng()%std::size(fadeBits)]:uint32_t(rng()));
    const char* name=n%9==0?nullptr:n%5==0?"":"LandVelocity";
    const char* context=n%13==0?nullptr:"Conduit RTPC";
    auto* rows=policies.data();
    if(n%17==0)rows=reinterpret_cast<std::array<uint8_t,16>*>(sources.data()),++backendAliases;
    Store(metadata.data(),0x50,rows);Store(metadata.data(),0x3a,uint16_t(n%17==0?0:rng()%17));
    const auto* metadataPointer=n%9==0?nullptr:reinterpret_cast<const std::byte*>(metadata.data());
    o.exe.ref<const std::byte*>(0x9f6aed8)=metadataPointer;
    auto& flags=o.exe.ref<uint8_t>(0x9f6a5c0);auto& level=o.exe.ref<int32_t>(0x9f6a5c4);
    flags=uint8_t(rng());level=int32_t(rng()%5)-1;
    AudioCommandState state{uint8_t(rng()%3),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    env.state=&state;env.replace=n%11==0;env.alias=n%13==0;
    for(auto& b:env.record)b=uint8_t(rng());
    for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    const auto beforeRecord=env.record;const auto beforeQueues=env.queues;const auto beforeState=state;
    const auto beforeSources=sources;const auto beforeSlots=sourceSlots;const auto beforeMetadata=metadata;const auto beforeRows=policies;
    const auto beforeFlags=flags;const auto beforeLevel=level;
    sourceRtpcEnv.handle=handle;sourceRtpcEnv.id=id;sourceRtpcEnv.curve=curve;sourceRtpcEnv.value=value;sourceRtpcEnv.time=time;
    sourceRtpcEnv.flags=&flags;sourceRtpcEnv.logLevel=&level;sourceRtpcEnv.commands=&state;sourceRtpcEnv.mutation=rng()%8;
    sourceRtpcEnv.native=true;sourceRtpcEnv.calls.clear();env.calls.clear();env.native=true;
    o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    const bool expected=sourceRtpc(handle,id,value,name,context,time,curve);
    const auto expectedRecord=env.record;const auto expectedQueues=env.queues;const auto expectedState=state;
    const auto expectedCalls=env.calls;const auto expectedLogs=sourceRtpcEnv.calls;
    const auto expectedFlags=flags;const auto expectedLevel=level;
    env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;flags=beforeFlags;level=beforeLevel;
    env.calls.clear();env.native=false;sourceRtpcEnv.calls.clear();sourceRtpcEnv.native=false;
    msm2::audio::SourceRtpcContext runtime{flags,level,o.exe.ref<const std::byte*>(0x9f6aed8),curveNames,sourcePool,state};
    const bool actual=msm2::audio::SetSourceRtpc(handle,id,value,name,context,time,curve,runtime,sourceRtpcEnv,env);
    check(actual==expected,n,"source RTPC status/policy/name/skip gates");
    check(env.record==expectedRecord&&env.queues==expectedQueues&&state.queue==expectedState.queue&&state.ready==expectedState.ready&&
      state.pendingWrites==expectedState.pendingWrites&&flags==expectedFlags&&level==expectedLevel,n,"source RTPC entire command/counters/current queue/state");
    check(env.calls==expectedCalls&&sourceRtpcEnv.calls==expectedLogs,n,"source RTPC diagnostic and reservation args/order");
    check(std::memcmp(sources.data(),beforeSources.data(),sizeof sources)==0&&std::memcmp(sourceSlots.data(),beforeSlots.data(),sizeof sourceSlots)==0&&
      metadata==beforeMetadata&&policies==beforeRows,n,"source RTPC actual borrowed source/slot/metadata/guards unchanged");
    backendPosts+=!expectedCalls.empty();backendLogs+=expectedLogs.size();backendSkip+=name&&(beforeFlags&0x20);
    if(!expectedCalls.empty()) {
      const auto* record=env.alias?expectedQueues[0].data()+0xa0:expectedRecord.data()+8;
      const uint64_t key=Load<uint64_t>(record,4);
      bool actualKey=false;for(auto& source:sources)actualKey|=key==uint64_t(&source);
      sourceKeys+=actualKey;
    }
  }
  check(backendPosts>1000&&backendLogs>10000&&backendSkip>10000&&sourceKeys==backendPosts&&backendAliases>1000,
    0,"source RTPC actual SourceRecord key and branch coverage");
  simd::setcsr(0x1f80);
  std::printf("source-rtpc:120000 retained calls/%zu posts/%zu diagnostics/%zu suppressed/%zu actual source keys/%zu aliases;480001 added checks/%zu combined checks/%zu mismatches\n",
    backendPosts,backendLogs,backendSkip,sourceKeys,backendAliases,checks,bad);
  const auto stateWriter=o.fn<MSABI uint32_t (*)(uint32_t,uint32_t)>(0x4d640e0);
  const auto switchWriter=o.fn<MSABI uint32_t (*)(uint32_t,uint32_t,uint64_t)>(0x4d642f0);
  size_t gamesyncWrites=0;
  for(unsigned n=0;n<100000;++n) {
    const uint32_t group=rng(),value=rng();const uint64_t key=n%3?keys[rng()%std::size(keys)]:rng();
    AudioCommandState state{uint8_t(n%4?rng()%255+1:0),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    env.state=&state;env.replace=n%11==0;env.alias=n%13==0;
    for(auto& b:env.record)b=uint8_t(rng());
    for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    const auto beforeRecord=env.record;const auto beforeQueues=env.queues;const auto beforeState=state;
    env.calls.clear();env.native=true;
    o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    const uint32_t expected=n%2?switchWriter(group,value,key):stateWriter(group,value);
    const auto expectedRecord=env.record;const auto expectedQueues=env.queues;const auto expectedState=state;const auto expectedCalls=env.calls;
    env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;env.calls.clear();env.native=false;
    const auto actual=n%2?QueueAudioSwitch(state,group,value,key,env):QueueAudioState(state,group,value,env);
    check(actual==expected,n,"state/switch writer status/readiness");
    check(env.record==expectedRecord&&env.queues==expectedQueues&&state.queue==expectedState.queue&&state.pendingWrites==expectedState.pendingWrites,
      n,"state/switch writer complete record/counters/queue");
    check(env.calls==expectedCalls,n,"state/switch writer exact reservation/kind/size");gamesyncWrites+=expectedCalls.size();
  }
  std::printf("gamesync-writers:100000 state/switch calls/%zu writes/300000 added checks\n",gamesyncWrites);
  o.exe.patch_jump(0x2d2d430,(const void*)&SourceGamesyncWarning);o.exe.patch_jump(0x2d2f1a0,(const void*)&SourceGamesyncLog);
  const auto setState=o.fn<MSABI bool (*)(uint32_t,uint32_t,const char*,const char*,const char*)>(0x2d53550);
  const auto setSwitch=o.fn<MSABI bool (*)(uint32_t,uint32_t,uint32_t,const char*,const char*,const char*)>(0x2d536a0);
  size_t statePosts=0,switchPosts=0,gamesyncLogs=0,stateSkipped=0,switchUnknownValues=0,noneStates=0;
  for(unsigned n=0;n<200000;++n) {
    for(auto& record:sources)for(auto& b:record.bytes)b=uint8_t(rng());
    for(auto& b:metadata)b=uint8_t(rng());
    for(auto& row:policies)for(auto& b:row)b=uint8_t(rng());
    for(unsigned i=0;i<sources.size();++i) {
      sourceSlots[i].source=&sources[i];sourceSlots[i].index=uint16_t(i);sourceSlots[i].generation=uint16_t(1+rng()%0x7fff);
      sourceSlots[i].reserved=uint32_t(rng());
      Store(policies[i*2].data(),0,uint32_t(i));Store(policies[i*2+1].data(),0,uint32_t(i));
      Store(policies[i*2].data(),6,uint16_t(rng()));Store(policies[i*2+1].data(),6,uint16_t(rng()));
    }
    uint32_t handle=(uint32_t(sourceSlots[n%8].generation)<<16)|(n%8);
    if(n%5==0)handle=0x8001;if(n%11==0)handle^=0x10000;
    if(n%17==0)sourceSlots[n%8].generation|=0x8000;
    const bool isState=n%2==0;const uint32_t group=rng()%10,value=rng()%12;
    const char* groupName=n%13==0?nullptr:n%7==0?"":"material";
    const char* valueName=n%17==0?nullptr:n%11==0?"":"suit";
    const char* context=n%19==0?nullptr:"Native suit audio";
    Store(metadata.data(),0x50,policies.data());Store(metadata.data(),0x3a,uint16_t(rng()%17));
    o.exe.ref<const std::byte*>(0x9f6aed8)=n%9==0?nullptr:reinterpret_cast<const std::byte*>(metadata.data());
    auto& flags=o.exe.ref<uint8_t>(0x9f6a5c0);flags=uint8_t(rng());
    AudioCommandState state{uint8_t(rng()%3),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    env.state=&state;env.replace=n%11==0;env.alias=n%13==0;
    for(auto& b:env.record)b=uint8_t(rng());
    for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    const auto beforeRecord=env.record;const auto beforeQueues=env.queues;const auto beforeState=state;const auto beforeFlags=flags;
    const auto beforeSources=sources;const auto beforeSlots=sourceSlots;const auto beforeMetadata=metadata;const auto beforeRows=policies;
    sourceGamesyncEnv.source=isState?0:handle;sourceGamesyncEnv.group=group;sourceGamesyncEnv.value=value;
    sourceGamesyncEnv.state=isState;sourceGamesyncEnv.flags=&flags;sourceGamesyncEnv.commands=&state;sourceGamesyncEnv.mutation=rng()%4;
    sourceGamesyncEnv.native=true;sourceGamesyncEnv.calls.clear();env.calls.clear();env.native=true;
    o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    const bool expected=isState?setState(group,value,groupName,valueName,context):setSwitch(handle,group,value,groupName,valueName,context);
    const auto expectedRecord=env.record;const auto expectedQueues=env.queues;const auto expectedState=state;const auto expectedFlags=flags;
    const auto expectedCalls=env.calls;const auto expectedLogs=sourceGamesyncEnv.calls;
    env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;flags=beforeFlags;env.calls.clear();env.native=false;
    sourceGamesyncEnv.calls.clear();sourceGamesyncEnv.native=false;
    msm2::audio::SourceGamesyncContext runtime{flags,o.exe.ref<const std::byte*>(0x9f6aed8),sourcePool,state};
    const bool actual=isState?msm2::audio::SetAudioState(group,value,groupName,valueName,context,runtime,sourceGamesyncEnv,env):
      msm2::audio::SetSourceSwitch(handle,group,value,groupName,valueName,context,runtime,sourceGamesyncEnv,env);
    check(actual==expected,n,"source state/switch status/policy/name/skip gates");
    check(env.record==expectedRecord&&env.queues==expectedQueues&&state.queue==expectedState.queue&&state.ready==expectedState.ready&&
      state.pendingWrites==expectedState.pendingWrites&&flags==expectedFlags,n,"source state/switch entire command/counters/current queue/state");
    check(env.calls==expectedCalls&&sourceGamesyncEnv.calls==expectedLogs,n,"source state/switch diagnostic and reservation args/order");
    check(std::memcmp(sources.data(),beforeSources.data(),sizeof sources)==0&&std::memcmp(sourceSlots.data(),beforeSlots.data(),sizeof sourceSlots)==0&&
      metadata==beforeMetadata&&policies==beforeRows,n,"source state/switch borrowed source/slot/metadata/guards unchanged");
    statePosts+=isState&&!expectedCalls.empty();switchPosts+=!isState&&!expectedCalls.empty();gamesyncLogs+=expectedLogs.size();
    stateSkipped+=isState&&groupName&&valueName&&(beforeFlags&0x40);
    switchUnknownValues+=!isState&&value>=8&&!expectedCalls.empty();noneStates+=isState&&value==0&&!expectedCalls.empty();
  }
  check(statePosts>1000&&switchPosts>1000&&gamesyncLogs>10000&&stateSkipped>10000&&switchUnknownValues>500&&noneStates>100,
    0,"source state/switch branch coverage, unknown switch values and native None state");
  std::printf("source-gamesync:200000 retained entries/%zu state posts/%zu switch posts/%zu diagnostics/%zu state bypasses/%zu unknown switch values/%zu None states;1100001 added checks/%zu combined checks/%zu mismatches\n",
    statePosts,switchPosts,gamesyncLogs,stateSkipped,switchUnknownValues,noneStates,checks,bad);
  const auto resetWriter=o.fn<MSABI uint32_t (*)(uint32_t,uint64_t,uint32_t,uint32_t,uint8_t)>(0x4d60c40);
  size_t resetPlain=0,resetFaded=0,resetWriterAliases=0;
  for(unsigned n=0;n<100000;++n) {
    const uint32_t id=rng(),milliseconds=n%5?rng():0,curve=rng();
    const uint64_t key=n%3?keys[rng()%std::size(keys)]:rng();
    const uint8_t bypass=n%7?uint8_t(rng()):0;
    AudioCommandState state{uint8_t(n%4?rng()%255+1:0),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    env.state=&state;env.replace=n%11==0;env.alias=n%13==0;
    for(auto& b:env.record)b=uint8_t(rng());
    for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    const auto beforeRecord=env.record;const auto beforeQueues=env.queues;const auto beforeState=state;
    env.calls.clear();env.native=true;
    o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    const uint32_t expected=resetWriter(id,key,milliseconds,curve,bypass);
    const auto expectedRecord=env.record;const auto expectedQueues=env.queues;const auto expectedState=state;const auto expectedCalls=env.calls;
    env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;env.calls.clear();env.native=false;
    const uint32_t actual=QueueResetRtpc(state,id,key,milliseconds,curve,bypass,env);
    check(actual==expected,n,"reset writer status/readiness");
    check(env.record==expectedRecord&&env.queues==expectedQueues&&state.queue==expectedState.queue&&state.ready==expectedState.ready&&
      state.pendingWrites==expectedState.pendingWrites,n,"reset writer entire record/guards/counters/current queue");
    check(env.calls==expectedCalls,n,"reset writer reservation kind/size/queue");
    resetPlain+=!expectedCalls.empty()&&expectedCalls[0].kind==5;
    resetFaded+=!expectedCalls.empty()&&expectedCalls[0].kind==6;resetWriterAliases+=!expectedCalls.empty()&&env.alias;
  }
  std::printf("reset-writer:100000 calls/%zu plain/%zu faded/%zu aliases/300000 added checks\n",resetPlain,resetFaded,resetWriterAliases);
  o.exe.patch_jump(0x2d2d430,(const void*)&SourceRtpcResetWarning);o.exe.patch_jump(0x2d2f1a0,(const void*)&SourceRtpcResetLog);
  const auto resetSourceRtpc=o.fn<MSABI bool (*)(uint32_t,uint32_t,const char*,const char*,float,uint32_t)>(0x2d52830);
  size_t resetPosts=0,resetLogs=0,resetSkip=0,resetKeys=0,resetAliases=0,resetCurve5=0;
  for(unsigned n=0;n<120000;++n) {
    simd::setcsr(n<60000?0x1f80:0x9fc0);
    for(auto& record:sources)for(auto& b:record.bytes)b=uint8_t(rng());
    for(auto& b:metadata)b=uint8_t(rng());
    for(auto& row:policies)for(auto& b:row)b=uint8_t(rng());
    for(unsigned i=0;i<sources.size();++i) {
      Store(sources[i].bytes.data(),0x40,curveNames[i]);
      sourceSlots[i].source=&sources[i];sourceSlots[i].index=uint16_t(i);sourceSlots[i].generation=uint16_t(1+rng()%0x7fff);
      sourceSlots[i].reserved=uint32_t(rng());
      Store(policies[i*2].data(),0,uint32_t(i));Store(policies[i*2+1].data(),0,uint32_t(i));
      Store(policies[i*2].data(),6,uint16_t(rng()));Store(policies[i*2+1].data(),6,uint16_t(rng()));
    }
    uint32_t handle=(uint32_t(sourceSlots[n%8].generation)<<16)|(n%8);
    switch(n%7) {case 0:handle=0;break;case 1:handle=0x8001;break;case 2:handle^=0x10000;break;case 3:handle|=0x80000000;break;default:break;}
    if(n%11==0)sourceSlots[n%8].generation|=0x8000;
    const uint32_t id=rng()%10,curve=n%3?uint32_t(rng()%8):uint32_t(rng());
    const float time=std::bit_cast<float>(n%3?fadeBits[rng()%std::size(fadeBits)]:uint32_t(rng()));
    const char* name=n%9==0?nullptr:n%5==0?"":"LandVelocity";
    const char* context=n%13==0?nullptr:"Conduit RTPC";
    auto* rows=policies.data();
    if(n%17==0)rows=reinterpret_cast<std::array<uint8_t,16>*>(sources.data()),++resetAliases;
    Store(metadata.data(),0x50,rows);Store(metadata.data(),0x3a,uint16_t(n%17==0?0:rng()%17));
    const auto* metadataPointer=n%9==0?nullptr:reinterpret_cast<const std::byte*>(metadata.data());
    o.exe.ref<const std::byte*>(0x9f6aed8)=metadataPointer;
    auto& flags=o.exe.ref<uint8_t>(0x9f6a5c0);auto& level=o.exe.ref<int32_t>(0x9f6a5c4);
    flags=uint8_t(rng());level=int32_t(rng()%5)-1;
    AudioCommandState state{uint8_t(rng()%3),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    env.state=&state;env.replace=n%11==0;env.alias=n%13==0;
    for(auto& b:env.record)b=uint8_t(rng());
    for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    const auto beforeRecord=env.record;const auto beforeQueues=env.queues;const auto beforeState=state;
    const auto beforeSources=sources;const auto beforeSlots=sourceSlots;const auto beforeMetadata=metadata;const auto beforeRows=policies;
    const auto beforeFlags=flags;const auto beforeLevel=level;
    sourceRtpcEnv.handle=handle;sourceRtpcEnv.id=id;sourceRtpcEnv.curve=curve;sourceRtpcEnv.value=0;sourceRtpcEnv.time=time;
    sourceRtpcEnv.flags=&flags;sourceRtpcEnv.logLevel=&level;sourceRtpcEnv.commands=&state;sourceRtpcEnv.mutation=rng()%8;
    sourceRtpcEnv.native=true;sourceRtpcEnv.calls.clear();env.calls.clear();env.native=true;
    o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    const bool expected=resetSourceRtpc(handle,id,name,context,time,curve);
    const auto expectedRecord=env.record;const auto expectedQueues=env.queues;const auto expectedState=state;
    const auto expectedCalls=env.calls;const auto expectedLogs=sourceRtpcEnv.calls;
    const auto expectedFlags=flags;const auto expectedLevel=level;
    env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;flags=beforeFlags;level=beforeLevel;
    env.calls.clear();env.native=false;sourceRtpcEnv.calls.clear();sourceRtpcEnv.native=false;
    msm2::audio::SourceRtpcContext runtime{flags,level,o.exe.ref<const std::byte*>(0x9f6aed8),curveNames,sourcePool,state};
    const bool actual=msm2::audio::ResetSourceRtpc(handle,id,name,context,time,curve,runtime,sourceRtpcEnv,env);
    check(actual==expected,n,"source reset RTPC status/policy/name/skip gates");
    check(env.record==expectedRecord&&env.queues==expectedQueues&&state.queue==expectedState.queue&&state.ready==expectedState.ready&&
      state.pendingWrites==expectedState.pendingWrites&&flags==expectedFlags&&level==expectedLevel,n,"source reset RTPC entire command/counters/current queue/state");
    check(env.calls==expectedCalls&&sourceRtpcEnv.calls==expectedLogs,n,"source reset RTPC diagnostic and reservation args/order");
    check(std::memcmp(sources.data(),beforeSources.data(),sizeof sources)==0&&std::memcmp(sourceSlots.data(),beforeSlots.data(),sizeof sourceSlots)==0&&
      metadata==beforeMetadata&&policies==beforeRows,n,"source reset RTPC actual borrowed source/slot/metadata/guards unchanged");
    resetPosts+=!expectedCalls.empty();resetLogs+=expectedLogs.size();resetSkip+=name&&(beforeFlags&0x20);
    if(!expectedCalls.empty()) {
      const auto* record=env.alias?expectedQueues[0].data()+0xa0:expectedRecord.data()+8;
      const uint64_t key=Load<uint64_t>(record,4);
      bool actualKey=false;for(auto& source:sources)actualKey|=key==uint64_t(&source);
      resetKeys+=actualKey;
      resetCurve5+=curve==1&&expectedCalls[0].kind==6&&Load<uint32_t>(record,0x18)==5;
    }
  }
  check(resetPosts>1000&&resetLogs>10000&&resetSkip>10000&&resetKeys==resetPosts&&resetAliases>1000&&resetPlain>1000&&resetFaded>50000&&resetWriterAliases>1000&&resetCurve5>100,
    0,"source reset RTPC actual SourceRecord key and branch coverage");
  simd::setcsr(0x1f80);
  std::printf("source-reset:120000 retained calls/%zu posts/%zu diagnostics/%zu suppressed/%zu actual source keys/%zu aliases/%zu curve5;480001 added checks/%zu combined checks/%zu mismatches\n",
    resetPosts,resetLogs,resetSkip,resetKeys,resetAliases,resetCurve5,checks,bad);
  const auto triggerWriter=o.fn<MSABI uint32_t (*)(uint32_t,uint64_t)>(0x4d5e450);
  size_t triggerWrites=0,triggerWriterAliases=0;
  for(unsigned n=0;n<100000;++n) {
    const uint32_t id=rng();
    const uint64_t key=n%3?keys[rng()%std::size(keys)]:rng();
    AudioCommandState state{uint8_t(n%4?rng()%255+1:0),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    env.state=&state;env.replace=n%11==0;env.alias=n%13==0;
    for(auto& b:env.record)b=uint8_t(rng());
    for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    const auto beforeRecord=env.record;const auto beforeQueues=env.queues;const auto beforeState=state;
    env.calls.clear();env.native=true;
    o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    const uint32_t expected=triggerWriter(id,key);
    const auto expectedRecord=env.record;const auto expectedQueues=env.queues;const auto expectedState=state;const auto expectedCalls=env.calls;
    env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;env.calls.clear();env.native=false;
    const uint32_t actual=QueueAudioTrigger(state,id,key,env);
    check(actual==expected,n,"trigger writer status/readiness");
    check(env.record==expectedRecord&&env.queues==expectedQueues&&state.queue==expectedState.queue&&state.ready==expectedState.ready&&
      state.pendingWrites==expectedState.pendingWrites,n,"trigger writer entire record/guards/counters/current queue");
    check(env.calls==expectedCalls,n,"trigger writer reservation kind/size/queue");
    triggerWrites+=!expectedCalls.empty();triggerWriterAliases+=!expectedCalls.empty()&&env.alias;
  }
  std::printf("trigger-writer:100000 calls/%zu writes/%zu aliases/300000 added checks\n",triggerWrites,triggerWriterAliases);
  o.exe.patch_jump(0x2d2d430,(const void*)&SourceTriggerWarning);o.exe.patch_jump(0x2d2f1a0,(const void*)&SourceTriggerLog);
  const auto sourceTrigger=o.fn<MSABI bool (*)(uint32_t,uint32_t,const char*,const char*)>(0x2d53810);
  size_t triggerPosts=0,triggerLogs=0,triggerNoBypass=0,triggerKeys=0,triggerAliases=0,triggerNoBank=0;
  for(unsigned n=0;n<120000;++n) {
    simd::setcsr(n<60000?0x1f80:0x9fc0);
    for(auto& record:sources)for(auto& b:record.bytes)b=uint8_t(rng());
    for(auto& b:metadata)b=uint8_t(rng());
    for(auto& row:policies)for(auto& b:row)b=uint8_t(rng());
    for(unsigned i=0;i<sources.size();++i) {
      Store(sources[i].bytes.data(),0x40,curveNames[i]);
      sourceSlots[i].source=&sources[i];sourceSlots[i].index=uint16_t(i);sourceSlots[i].generation=uint16_t(1+rng()%0x7fff);
      sourceSlots[i].reserved=uint32_t(rng());
      Store(policies[i*2].data(),0,uint32_t(i));Store(policies[i*2+1].data(),0,uint32_t(i));
      Store(policies[i*2].data(),6,uint16_t(rng()));Store(policies[i*2+1].data(),6,uint16_t(rng()));
    }
    uint32_t handle=(uint32_t(sourceSlots[n%8].generation)<<16)|(n%8);
    switch(n%7) {case 0:handle=0;break;case 1:handle=0x8001;break;case 2:handle^=0x10000;break;case 3:handle|=0x80000000;break;default:break;}
    if(n%11==0)sourceSlots[n%8].generation|=0x8000;
    const uint32_t id=rng()%10;
    const char* name=n%9==0?nullptr:n%5==0?"":"HeroFootstep";
    const char* context=n%13==0?nullptr:"Conduit Trigger";
    auto* rows=policies.data();
    if(n%17==0)rows=reinterpret_cast<std::array<uint8_t,16>*>(sources.data()),++triggerAliases;
    Store(metadata.data(),0x50,rows);Store(metadata.data(),0x3a,uint16_t(n%17==0?0:rng()%17));
    constexpr uint8_t bankStates[]={0,1,2,3,3,3,3,4,255};
    metadata[0x43]=bankStates[rng()%std::size(bankStates)];
    const auto* metadataPointer=n%11==0?nullptr:reinterpret_cast<const std::byte*>(metadata.data());
    o.exe.ref<const std::byte*>(0x9f6aed8)=metadataPointer;
    auto& flags=o.exe.ref<uint8_t>(0x9f6a5c0);auto& level=o.exe.ref<int32_t>(0x9f6a5c4);
    flags=uint8_t(rng());level=int32_t(rng()%5)-1;
    AudioCommandState state{uint8_t(rng()%3),env.queues[0].data(),reinterpret_cast<int32_t*>(env.queues[0].data()+0xb4)};
    env.state=&state;env.replace=n%11==0;env.alias=n%13==0;
    for(auto& b:env.record)b=uint8_t(rng());
    for(auto& queue:env.queues)for(auto& b:queue)b=uint8_t(rng());
    const auto beforeRecord=env.record;const auto beforeQueues=env.queues;const auto beforeState=state;
    const auto beforeSources=sources;const auto beforeSlots=sourceSlots;const auto beforeMetadata=metadata;const auto beforeRows=policies;
    const auto beforeFlags=flags;const auto beforeLevel=level;
    sourceTriggerEnv.source=handle;sourceTriggerEnv.id=id;
    sourceTriggerEnv.flags=&flags;sourceTriggerEnv.metadata=metadata.data();sourceTriggerEnv.commands=&state;sourceTriggerEnv.mutation=rng()%8;
    sourceTriggerEnv.native=true;sourceTriggerEnv.calls.clear();env.calls.clear();env.native=true;
    o.exe.ref<uint8_t>(0xc2e9c5c)=state.ready;o.exe.ref<const void*>(0xc2e9cf8)=state.queue;
    const bool expected=sourceTrigger(handle,id,name,context);
    const auto expectedRecord=env.record;const auto expectedQueues=env.queues;const auto expectedState=state;
    const auto expectedCalls=env.calls;const auto expectedLogs=sourceTriggerEnv.calls;
    const auto expectedFlags=flags;const auto expectedLevel=level;const auto expectedMetadata=metadata;
    env.record=beforeRecord;env.queues=beforeQueues;state=beforeState;flags=beforeFlags;level=beforeLevel;metadata=beforeMetadata;
    env.calls.clear();env.native=false;sourceTriggerEnv.calls.clear();sourceTriggerEnv.native=false;
    msm2::audio::SourceTriggerContext runtime{o.exe.ref<const std::byte*>(0x9f6aed8),sourcePool,state};
    const bool actual=msm2::audio::PostSourceTrigger(handle,id,name,context,runtime,sourceTriggerEnv,env);
    check(actual==expected,n,"source trigger status/policy/name/skip gates");
    check(env.record==expectedRecord&&env.queues==expectedQueues&&state.queue==expectedState.queue&&state.ready==expectedState.ready&&
      state.pendingWrites==expectedState.pendingWrites&&flags==expectedFlags&&level==expectedLevel&&metadata==expectedMetadata,n,"source trigger entire command/counters/current queue/state");
    check(env.calls==expectedCalls&&sourceTriggerEnv.calls==expectedLogs,n,"source trigger diagnostic and reservation args/order");
    check(std::memcmp(sources.data(),beforeSources.data(),sizeof sources)==0&&std::memcmp(sourceSlots.data(),beforeSlots.data(),sizeof sourceSlots)==0&&
      policies==beforeRows,n,"source trigger borrowed source/slot/policy rows/guards unchanged");
    triggerPosts+=!expectedCalls.empty();triggerLogs+=expectedLogs.size();triggerNoBypass+=!expectedCalls.empty()&&(beforeFlags&0x20);
    triggerNoBank+=name&&(!metadataPointer||beforeMetadata[0x43]!=3);
    if(!expectedCalls.empty()) {
      const auto* record=env.alias?expectedQueues[0].data()+0xa0:expectedRecord.data()+8;
      const uint64_t key=Load<uint64_t>(record,4);
      bool actualKey=false;for(auto& source:sources)actualKey|=key==uint64_t(&source);
      triggerKeys+=actualKey;
    }
  }
  check(triggerPosts>1000&&triggerLogs>10000&&triggerNoBypass>500&&triggerKeys==triggerPosts&&triggerAliases>1000&&triggerWrites>50000&&triggerWriterAliases>1000&&triggerNoBank>10000,
    0,"source trigger actual SourceRecord key and branch coverage");
  simd::setcsr(0x1f80);
  std::printf("source-trigger:120000 retained calls/%zu posts/%zu diagnostics/%zu posts with bit20/%zu actual source keys/%zu aliases/%zu InitBank unavailable;480001 added checks/%zu combined checks/%zu mismatches\n",
    triggerPosts,triggerLogs,triggerNoBypass,triggerKeys,triggerAliases,triggerNoBank,checks,bad);
  bad+=ExternalCookies(o,originalCookieRelease,checks);
  bad+=EventPosts(o,checks);
  bad+=SourceMessages(o,checks);
  bad+=SourcePosts(o,checks);
  bad+=SourceActions(o,checks);
  bad+=InstanceCallbacks(o,checks);
  bad+=PlayingRegistries(o,checks);
  bad+=PlayingPosts(o,checks);
  bad+=PlayingLifetimes(o,checks);
  bad+=PlayingTokenPosts(o,checks);
  bad+=ObserverRemovals(o,checks);
  bad+=PlayingObserverLifetimes(o,checks);
  bad+=SubscriptionLifetimes(o,checks);
  bad+=SubscriptionLifetimes(o,checks,true);
  bad+=SubscriptionUnregisters(o,checks);
  bad+=SubscriptionRemovals(o,checks);
  bad+=SubscriptionRemovals(o,checks,true);
  bad+=SubscriptionProperties(o,checks);
  bad+=SubscriptionValues(o,checks);
  bad+=SubscriptionTrees(o,checks);
  bad+=SubscriptionTrees(o,checks,true);
  bad+=AudioRegistrations(o,checks);
  bad+=AudioRegistrationRouting(o,checks);
  bad+=AudioRegistrationSelectors(o,checks);
  bad+=AudioRegistrationTreeLifetimes(o,checks);
  bad+=EventSubscriptionContexts(o,checks);
  bad+=EventSubscriptionBranches(o,checks);
  bad+=EventSubscriptionBranches(o,checks,true);
  bad+=EventObserverSubscriptionLifetimes(o,checks);
  bad+=CommandConsumerControl(o,checks);
  std::printf("wwise-command total:%zu checks/%zu mismatches\n",checks,bad);
  return bad?1:0;
}
