// Native source-row initialization2d4c130 and manager creation2d4ea40; source slots retain their generations.
#pragma once
#include <array>
#include <cstddef>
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
//2d4df60 with deferred=false: finish an already resolved slot, including a pending generation.
bool ReleasePoolSource(SourcePool&,SourceReleaseState&,uint32_t index,SourceReleaseEnv&);

struct SourceInstanceRecord { alignas(8) std::array<uint8_t,32> bytes; }; //manager+348, prev/next+1c/+1e
static_assert(sizeof(SourceInstanceRecord)==32);
using SourceInstanceManager = std::span<uint8_t,0x398>;
struct SourceInstanceContext {
  SourceInstanceManager manager;
  const SourceRecord*& propertySourceBase; //actual c0de078, reread for each property callback
};
struct SourceInstanceEnv {
  virtual void AllocationFailed(uint32_t line,const char* context,uint32_t maximum,const char* sourceName) = 0;
  virtual uint8_t* Actor(uint32_t& actualActorId) = 0; //28a8970, source+68
  virtual uint8_t* SoundSourceComponent(uint8_t* actualActor,bool indexed) = 0; //29bd860/29bea20, actual SoundSource class
  virtual void AddInstance(uint8_t* property,SourceRecord&,uint8_t* propertyRow,SourceInstanceRecord&) = 0; //vf5
  virtual void RemoveInstance(uint8_t* property,SourceRecord&,uint8_t* propertyRow,SourceInstanceRecord&) = 0; //vf6
  virtual void DeactivateSource(uint8_t* property,SourceRecord&,uint8_t* propertyRow) = 0; //vf4
  virtual void ReleaseSource(SourceInstanceManager,uint32_t slot) = 0; //existing ReleasePoolSource/2d4df60, flag0
  virtual void Position(uint8_t* actualQueue,uint32_t key,const std::array<float,4>& info) = 0; //3158560
};
//2d4d4c0/2d4da20: borrowed native manager/rows; actual registry/property/queue services are required.
SourceInstanceRecord* AcquireSourceInstance(SourceInstanceContext&,SourceRecord&,uint32_t flags,
                                          const char* context,SourceInstanceEnv&);
void ReleaseSourceInstance(SourceInstanceContext&,uint32_t index,SourceInstanceEnv&);
SourceInstanceRecord* FindSourceInstance(SourceInstanceContext&,const SourceRecord*,uint16_t index); //complete2d4d980
void SetSourceRadius(SourceInstanceManager,SourceRecord&,float radius,SourceInstanceEnv&); //2d4f8c0

struct SourceActorTransform { std::array<float,16> matrix; bool normalized; }; //actual root matrix,+5f flag
struct SourceActor {
  const SourceActorTransform* root;
  uint16_t generation;
  uint32_t index;
  const char* name;
};
struct ActorSoundSource {
  SourceActor* actor; //component+10, actual actor ownership
  uint16_t flags;    //component+160
  uint32_t value;    //component+188
  int32_t sharedSlot; //component+18c
};
struct SourcePropertyTable { std::span<uint8_t> bytes; size_t stride; };
struct ActorSourceProperties {
  SourcePropertyTable flags48;  //native9f73ce8/9f73cf0,row+48
  SourcePropertyTable flag4;    //native9f73938/9f73940,row+4 byte
  SourcePropertyTable activity; //native9f740f8/9f74100,row+0/+4/+c
};
struct ActorSourceEnv : SourcePoolEnv {
  virtual std::span<const float,16> NormalizeTransform(const SourceActorTransform&,std::array<float,16>& output) = 0; //404800
  virtual uint32_t AllocateSharedSlot() = 0; //2d55fb0, actual property manager
  virtual void RetainSharedSlot(int32_t slot) = 0; //2d56160, reference byte increment
};
//2d37330: uses native actor identity/root and persistent property rows; failed registration still applies properties.
void CreateActorSource(ActorSoundSource&,uint32_t& handle,SourcePool&,const ActorSourceProperties&,ActorSourceEnv&);

struct SourceSharedRecord { std::array<uint8_t,48> bytes; };
struct SourceSharedSlots {
  std::span<uint64_t> occupied; //manager+200,count of words+210,high bit first
  std::span<uint8_t> references; //manager+208, native byte counts wrap
  std::span<SourceSharedRecord> records; //manager+218, only first16 bytes reset
};
uint32_t AllocateSharedSourceSlot(SourceSharedSlots&); //2d55fb0,full=>ffffffff with no writes
void RetainSharedSourceSlot(SourceSharedSlots&,int32_t slot); //2d56160
void ReleaseSharedSourceSlot(SourceSharedSlots&,int32_t slot); //2d55f20,-1=>no writes
}  // namespace msm2::audio
