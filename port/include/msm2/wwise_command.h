//Native Wwise command writers4d60390/4d65e60/4d63b20/4d66460; queue reservation/drain remain actual services.
#pragma once
#include <cstdint>
#include <span>

namespace msm2::wwise {
//Actual initialized ring fields+10/+18/+20/+28/+b4; producer/consumer accesses must use atomic references.
struct AudioCommandRing {
  uint8_t* read;
  uint8_t* write;
  uint8_t* begin;
  uint8_t* end;
  int32_t pendingWrites;
};
//4d85d50: rounds the requested size, reserves with native four-byte guard and wrap marker63.
//Success retains one pending writer for the caller to publish; failure rolls it back. No wait/drain substitute.
uint8_t* TryReserveAudioCommand(AudioCommandRing&,uint32_t& bytes);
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
