//Native Wwise command writers4d60390/4d65e60/4d63b20/4d66460; actual queue initialization/drain/thread services remain required.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace msm2::wwise {
//Actual initialized ring fields+10/+18/+20/+28/+b4; producer/consumer accesses must use atomic references.
struct AudioCommandRing {
  uint8_t*& read;
  uint8_t*& write;
  uint8_t*& begin;
  uint8_t*& end;
  int32_t& pendingWrites;
  uint32_t& capacity;            //actual queue+30; slow path guard after each failed retry
};
//Native0xd0 queue record4d7e6e0/4d80b50. Fields outside constructor writes retain caller bytes.
struct AudioCommandQueue {
  std::array<uint8_t,0x10> reserved00;
  uint8_t* read;uint8_t* write;uint8_t* begin;uint8_t* end;
  uint32_t capacity,reserved34;
  uint64_t head38,tail40;
  uint8_t* free48;uint8_t* owned50;uint32_t count58,live5c;
  uint64_t head60,tail68;
  uint8_t* free70;uint8_t* owned78;uint32_t count80,live84,count88,frameMarkers;
  uint64_t stamp90;uint8_t flag98;std::array<uint8_t,7> reserved99;
  int64_t countera0;uint64_t valuea8;uint32_t valueb0;int32_t pendingWrites;uint32_t valueb8;
  uint8_t flagbc;std::array<uint8_t,3> reservedbd;uint64_t valuec0,valuec8;
  AudioCommandRing Ring() {return {read,write,begin,end,pendingWrites,capacity};}
};
static_assert(sizeof(AudioCommandQueue)==0xd0&&offsetof(AudioCommandQueue,read)==0x10&&
              offsetof(AudioCommandQueue,capacity)==0x30&&offsetof(AudioCommandQueue,stamp90)==0x90&&
              offsetof(AudioCommandQueue,pendingWrites)==0xb4);
AudioCommandQueue* ConstructAudioCommandQueue(AudioCommandQueue&,uint64_t actualStamp); //actual globalc2ea780
struct AudioCommandQueueEnv {
  virtual uint8_t* Allocate(uint32_t pool,uint32_t bytes) = 0;
  virtual void Counter(int64_t&) = 0;
};
//4d80b50: configured c2e9d1c capacity, pool16 ring and two pool0 32x24-byte free lists; no failure cleanup here.
uint32_t InitializeAudioCommandQueue(AudioCommandQueue&,uint32_t configuredCapacity,AudioCommandQueueEnv&);
//4d85d50: rounds the requested size, reserves with native four-byte guard and wrap marker63.
//Success retains one pending writer for the caller to publish; failure rolls it back. No wait/drain substitute.
uint8_t* TryReserveAudioCommand(AudioCommandRing&,uint32_t& bytes);
struct AudioCommandWaitEnv {
  //Actual QueryPerformanceCounter/Sleep imports and platform CPU spin hint; return from Counter is ignored.
  virtual void Counter(int64_t&) = 0;
  virtual void SpinPause() = 0;
  virtual void Sleep(uint32_t milliseconds) = 0;
};
//4d7ed90: actual c2ea234 ticks-per-millisecond scalar, native0.01ms spin deadline, then one-millisecond sleeps.
void WaitForAudioCommandWriters(int32_t& pending,const float& ticksPerMillisecond,AudioCommandWaitEnv&);
struct AudioCommandReserveEnv {
  //Actual global c2e9dc0 critical section and4d7ed90 outstanding-writer wait.
  virtual void EnterCriticalSection() = 0;
  virtual void LeaveCriticalSection() = 0;
  virtual void WaitForWriters(int32_t&) = 0;
  //4d82b80: actual queue consumption; the returned status is ignored by this caller.
  virtual void Consume(AudioCommandRing&,uint8_t halfBuffer,uint8_t& notification) = 0;
};
//4d85e40: fast attempt, then locked wait/drain/retry. Success retains its writer until publication.
uint8_t* ReserveAudioCommand(AudioCommandRing&,uint16_t kind,uint32_t bytes,AudioCommandReserveEnv&);
struct AudioCommandState {
  uint8_t ready;                 //actual engine c2e9c5c
  const void* queue;             //actual live queue c2e9cf8
  int32_t* pendingWrites;        //actual current queue+b4; reloaded after reservation
};
struct AudioCommandEnv {
  //4d85e40: actual reservation initializes the command header, retains its storage and owns writer accounting.
  virtual std::span<uint8_t> Reserve(const void* queue,uint32_t kind,uint16_t bytes) = 0;
};
//Keys are actual registered audio object identities. Native source-pool callers use their live SourceRecord address.
//Register/unregister reject the top32 reserved keys; readiness is checked first. Native status1/31/102 retained.
uint32_t QueueRegisterAudioObject(AudioCommandState&,uint64_t key,AudioCommandEnv&);
uint32_t QueueUnregisterAudioObject(AudioCommandState&,uint64_t key,AudioCommandEnv&);
//4d66460: finite values except positive FLT_MAX, native simple/faded record selection, actual playing scope.
//4d63b20 uses the same writer with playing0. Status95 is an invalid float; no RTPC/playing id is manufactured.
uint32_t QueueRtpcValue(AudioCommandState&,uint32_t id,float value,uint64_t key,uint32_t playing,
                        uint32_t milliseconds,uint32_t curve,uint8_t bypass,AudioCommandEnv&);
}  // namespace msm2::wwise
