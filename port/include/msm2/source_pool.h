// Native source-row initialization2d4c130 and manager creation2d4ea40; source slots retain their generations.
#pragma once
#include <array>
#include <cstdint>
#include <span>

namespace msm2::audio {
struct SourceRecord { alignas(8) std::array<uint8_t,0x78> bytes; };
static_assert(sizeof(SourceRecord)==0x78);
struct SourceSlot {
  union { SourceSlot* next; SourceRecord* source; };
  uint16_t index, generation;
  uint32_t reserved;
};
static_assert(sizeof(SourceSlot)==16);
struct SourcePool {
  std::span<SourceRecord> records;
  std::span<SourceSlot> slots;
  SourceSlot* free;
  uint32_t active;
  std::span<uint8_t> status;
  uint32_t propertyCount;
  uint64_t propertyMask;
  std::span<const bool> propertyReset;
};
struct SourcePoolEnv {
  virtual void ResetProperty(uint32_t property,uint16_t slot) = 0; //property vf7
  virtual void InitializeProperty(uint32_t property,uint16_t slot,uint32_t handle) = 0; //property vf2
  virtual int32_t RegisterSource(SourceRecord&,const char* name) = 0; //4d60390,1 success
  virtual void QueueSource(SourceRecord&,uint32_t kind,const std::array<float,4>& info) = 0; //31548c0
  virtual void QueuePosition(uint32_t key,const std::array<float,4>& info) = 0; //3158560
  virtual void RegistrationFailed(const char* name,int32_t status) = 0;
  virtual void SetDefaultListener(SourceRecord&,uint32_t enabled) = 0; //4d58980
};
//2d4c6e0: lookup ignores the generation's pending bit, preserving access to deferred live sources.
SourceRecord* FindPoolSource(const SourcePool&,uint32_t handle);
// Root transform may alias a source row; native copies and field writes retain their original order.
void InitializeSourceRecord(SourceRecord&,std::span<const float,16> root,const char* name);
// Empty pool writes8002 only. Failed registration retains the allocated slot and executes native queue/listener work.
bool CreatePoolSource(SourcePool&,uint32_t& handle,std::span<const float,16> root,const char* name,
                      uint32_t flags,uint32_t owner,SourcePoolEnv&);

struct SourceReleaseLink { std::array<uint8_t,0x38> bytes; }; //manager+378, next u16 at+34
struct SourceReleaseState {
  std::span<uint64_t> keys; //manager owner+18→table+3e8
  std::span<SourceReleaseLink> links;
  uint16_t freeLink; //manager+372
};
struct SourceReleaseEnv {
  virtual void ReleaseProperty(uint32_t property,uint16_t slot,SourceRecord&) = 0; //property vf3
  virtual void ClearSource(SourceRecord&,uint32_t first,uint32_t second) = 0; //4d62f50
  virtual void QueueRelease(uint32_t key) = 0; //31560d0
  virtual int32_t UnregisterSource(SourceRecord&) = 0; //4d65e60,1 success
  virtual void UnregistrationFailed(const char* name,int32_t status) = 0;
};
//2d4eff0→2d4df60: a live pending row marks the generation's high bit without releasing its storage.
bool DestroyPoolSource(SourcePool&,SourceReleaseState&,uint32_t handle,SourceReleaseEnv&);
}  // namespace msm2::audio
