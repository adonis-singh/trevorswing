//Native Wwise command writers4d60390/4d65e60/4d63b20/4d66460; actual queue initialization/drain/thread services remain required.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace msm2::wwise {
//3097700/30978c0/3097930/3097b80/3097bd0/3097bf0: actual9f6a620 callbacks and9f6a5d0 delayed events.
//Borrows initialized storage; producer serialization and storage lifetime belong to the native caller.
struct SourceMessageQueue {
  uint8_t* storage;uint32_t reserved08,capacity,read;
  std::array<uint8_t,12> reserved14;
  uint64_t write; //low32 producer offset,high32 retained contiguous end
};
static_assert(sizeof(SourceMessageQueue)==0x28&&offsetof(SourceMessageQueue,capacity)==0xc&&
              offsetof(SourceMessageQueue,read)==0x10&&offsetof(SourceMessageQueue,write)==0x20);
void ConstructSourceMessageQueue(SourceMessageQueue&);
bool InitializeSourceMessageQueue(SourceMessageQueue&,uint8_t* storage,uint64_t bytes);
uint8_t* PeekSourceMessage(SourceMessageQueue&,uint64_t bytes);
bool ConsumeSourceMessage(SourceMessageQueue&,uint64_t bytes);
void ResetSourceMessageQueue(SourceMessageQueue&);
//Complete scatter-copy3097bf0. Nonpositive native count retains final packed-index normalization.
bool CopySourceMessages(SourceMessageQueue&,const void* const* messages,const uint64_t* sizes,int32_t count);
//Actual initialized ring fields+10/+18/+20/+28/+b4; producer/consumer accesses must use atomic references.
struct AudioCommandRing {
  uint8_t*& read;
  uint8_t*& write;
  uint8_t*& begin;
  uint8_t*& end;
  int32_t& pendingWrites;
  uint32_t& capacity;            //actual queue+30; slow path guard after each failed retry
};
struct AudioCommandPending {
  AudioCommandPending* next;uint64_t reserved08;uint8_t* action;
};
struct AudioCommandPendingList {
  AudioCommandPending* head;AudioCommandPending* tail;AudioCommandPending* free;AudioCommandPending* owned;
  uint32_t capacity,live;
};
static_assert(sizeof(AudioCommandPending)==24&&sizeof(AudioCommandPendingList)==40);
//Native0xd0 queue record4d7e6e0/4d80b50. Fields outside constructor writes retain caller bytes.
struct AudioCommandQueue {
  std::array<uint8_t,0x10> reserved00;
  uint8_t* read;uint8_t* write;uint8_t* begin;uint8_t* end;
  uint32_t capacity,reserved34;
  AudioCommandPendingList list38,list60;
  uint32_t count88,frameMarkers;
  uint64_t stamp90;uint8_t flag98;std::array<uint8_t,7> reserved99;
  int64_t countera0;uint64_t valuea8;uint32_t valueb0;int32_t pendingWrites;uint32_t valueb8;
  uint8_t flagbc;std::array<uint8_t,3> reservedbd;uint8_t* history;uint32_t historyCount,historyCapacity;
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
struct AudioCommandResourceEnv {
  virtual void CancelPlaying(uint32_t playing) = 0; //4d747d0 on actual current c2e9cd8
  virtual void DestroyActionContext(uint8_t*) = 0;  //actual context vf3 when refcount+14 was1
  virtual void Free(uint32_t pool,void*) = 0;
};
struct AudioCommandQueueReleaseEnv : AudioCommandResourceEnv {
  virtual void DrainPending(AudioCommandQueue&) = 0; //4d85670; required native action/queue processing
  virtual void PrepareActionContext(uint8_t*) = 0;  //4dfef70 for native kind503
  virtual void ResetActionContext(uint8_t*,uint32_t& state) = 0; //actual context vf10 for kind403/503
  virtual void DestroyPendingAction(uint8_t*,uint32_t flags) = 0; //actual pending-action vf1
};
void ReleaseAudioCommandPendingList(AudioCommandPendingList&,AudioCommandQueueReleaseEnv&); //4d87a50
void ReleaseAudioCommandQueue(AudioCommandQueue&,AudioCommandQueueReleaseEnv&); //4d87b40; drain/cancel then free storage
void DestroyAudioCommandQueue(AudioCommandQueue&,AudioCommandQueueReleaseEnv&); //4d7e820; only history, record free is caller's
struct AudioCommandHistory {
  uint32_t id,reserved04;uint64_t state,callback,reserved18;
};
static_assert(sizeof(AudioCommandHistory)==32);
struct AudioCommandDrainEnv : AudioCommandResourceEnv {
  virtual void ReleaseCookie(uint8_t*) = 0; //4d607f0
  //Actual registered callback and ADDRESS of row+8, not the stored state value; native payload length is headerLength-4.
  virtual void HistoryCallback(uint64_t callback,uint8_t* payload,uint32_t bytes,uint8_t* state) = 0;
};
//4d85670: discard queued records during teardown, releasing their ownership; distinct from normal command execution.
//The caller supplies an initialized, published queue with quiesced producers, as the native parent does.
void DiscardAudioCommands(AudioCommandQueue&,AudioCommandDrainEnv&);
struct AudioCommandConsumerContext {
  AudioCommandQueue& queue;
  uint32_t& processedCommands; //actualc2eaa58 wrapping per-record count
  std::span<uint8_t,0x1c> listenerCache; //actualc2ea1dc changed byte, five words+4, current word+18
};
struct AudioCommandExecutionEnv {
  virtual void ResetOutput(uint8_t* object,uint8_t flag)=0; //required4dcfa60, kind30
  virtual uint32_t ConfigureOutput(uint8_t* descriptor,uint8_t* target)=0; //required4dcfba0, kind31
  virtual void Counter(int64_t&)=0; //actual QueryPerformanceCounter, return ignored
  //Other authored0..65 cases require their actual execution backend; no discard/no-op fallback.
  virtual void Execute(AudioCommandConsumerContext&,uint16_t kind,uint8_t* record,uint16_t bytes,uint8_t& notification)=0;
  virtual ~AudioCommandExecutionEnv()=default;
};
//4d82b80 control loop +inline kinds0/30/31/65 and native no-op table cases. Other execution remains required.
//Borrowed initialized queue/cache/global count; producers and storage lifetime belong to caller.
bool ConsumeAudioCommands(AudioCommandConsumerContext&,uint8_t halfBuffer,uint8_t& notification,AudioCommandExecutionEnv&);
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
//4d640e0/4d642f0, complete native state/switch writers; actual initialized queue/readiness required.
uint32_t QueueAudioState(AudioCommandState&,uint32_t group,uint32_t value,AudioCommandEnv&);
uint32_t QueueAudioSwitch(AudioCommandState&,uint32_t group,uint32_t value,uint64_t key,AudioCommandEnv&);
uint32_t QueueResetRtpc(AudioCommandState&,uint32_t id,uint64_t key,uint32_t milliseconds,uint32_t curve,
                        uint8_t bypass,AudioCommandEnv&); //complete4d60c40, native kinds5/6
uint32_t QueueAudioTrigger(AudioCommandState&,uint32_t id,uint64_t key,AudioCommandEnv&); //complete4d5e450, kind10

struct ExternalAudioCookieEnv {
  virtual uint8_t* Allocate(uint32_t bytes) = 0; //4cec980, pool0
  virtual void Free(uint8_t*) = 0; //4cec920, pool0
  virtual uint32_t InspectMemory(const uint8_t* memory,uint32_t bytes) = 0; //4daf740, actual memory service; auxiliary outputs ignored by caller
};
//4d59710:32B authored external-source rows, owned cookie+copied UTF-16 filenames. Actual allocator/memory services required.
uint32_t BuildExternalAudioCookie(uint32_t count,std::span<const uint8_t> sources,uint8_t*& cookie,
                                 uint32_t& flags,ExternalAudioCookieEnv&);
void ReleaseExternalAudioCookie(uint8_t* cookie,ExternalAudioCookieEnv&); //4d607f0; reload live count after each free

struct AudioEventPostContext {
  uint8_t*& eventRegistry; //actual c2e9cc8, held across the lookup's callbacks
  uint32_t& playingCounter; //actual c2e9c58, native atomic fetch-add, no zero skip
  const void*& playingManager; //actual c2e9cd8, reread before registration
  AudioCommandState& commands;
};
struct AudioRegistryLockEnv {
  virtual void EnterRegistry(const void* actualCriticalSection) = 0;
  virtual void LeaveRegistry(const void* actualCriticalSection) = 0;
  virtual void SignalRegistry(const void* actualEvent) = 0;
};
struct AudioEventRegistryEnv : AudioCommandEnv,AudioRegistryLockEnv {};
struct AudioEventPostEnv : AudioEventRegistryEnv {
  virtual uint32_t RegisterPlaying(const void* actualManager,std::span<uint8_t,36> keyPlayingAndExternal,
                                  uint64_t callback,uint64_t user,uint32_t flags,uint32_t event) = 0; //4d730f0
  virtual void DestroyEventContext(uint8_t*) = 0; //actual event context vf3
};
//Complete4d5d700: actual event registry, source key and initialized command queue required. Return is native playing ID or0.
uint32_t QueueAudioEvent(AudioEventPostContext&,uint32_t event,uint64_t key,uint32_t flags,
                        uint64_t callback,uint64_t user,const std::array<uint8_t,20>* external,
                        uint32_t playingScope,AudioEventPostEnv&);
//4d5d620: construct external cookie before readiness/registry lookup; transfer ownership only on nonzero playing ID.
uint32_t PostAudioEvent(AudioEventPostContext&,uint32_t event,uint64_t key,uint32_t flags,
                       uint64_t callback,uint64_t user,uint32_t externalCount,std::span<const uint8_t> externalSources,
                       uint32_t playingScope,AudioEventPostEnv&,ExternalAudioCookieEnv&);
//Complete4d59e80/size4d86b60: kind34 event action, actual retained registry context; status102/15/1.
uint32_t QueueAudioEventAction(uint8_t*& actualRegistry,AudioCommandState&,uint32_t event,uint32_t action,
                              uint64_t key,uint32_t milliseconds,uint32_t curve,uint32_t playing,AudioEventRegistryEnv&);
using AudioPlayingRegistry = std::span<uint8_t,0x40>; //actualc2e9cd8, buckets0/count8/capacityc/live10/critical18
// Identical native prime tables8c18750/8c1e210; zero means no larger supported bucket count.
uint32_t NextAudioBucketCountAbove(uint32_t minimum);
// Complete base constructor4d8b810: supplied class metadata, actual key58/ref60/deferred64.
uint8_t* ConstructAudioVoiceContext(std::span<uint8_t,0x68>,uint64_t key,const void* vtable);
struct AudioPlayingRegistryEnv {
  virtual void EnterPlaying(const void* criticalSection) = 0;
  virtual void LeavePlaying(const void* criticalSection) = 0;
  virtual uint8_t* AllocatePlaying(uint32_t bytes) = 0; //4cec980(pool0),112B
  virtual uint8_t* AllocateBuckets(uint64_t bytes) = 0; //4cec990(pool0,flags0)
  virtual void FreePlaying(uint8_t*) = 0; //4cec920(pool0)
};
uint32_t GrowAudioPlayingRegistry(AudioPlayingRegistry,uint32_t minimum,AudioPlayingRegistryEnv&); //complete4d74860
uint32_t RegisterAudioPlaying(AudioPlayingRegistry,uint32_t playing,uint64_t key,
                              std::span<const uint8_t,20> external,uint64_t callback,uint64_t user,
                              uint32_t flags,uint32_t event,AudioPlayingRegistryEnv&); //complete4d73130
uint32_t RegisterAudioPlayingRecord(AudioPlayingRegistry,std::span<const uint8_t,36> keyPlayingAndExternal,
                                    uint64_t callback,uint64_t user,uint32_t flags,uint32_t event,
                                    AudioPlayingRegistryEnv&); //complete4d730f0
struct AudioPlayingLifetimeContext {
  AudioPlayingRegistry registry;
  const void*& voiceManager;const void*& observerManager; //actualc2e9cb0/c2e9cd0
  const void*& completionEvent; //actual playing manager+40, reread after callback
};
struct AudioVoiceContextReleaseEnv {
  virtual void RetireVoiceContext(uint8_t*) = 0; //4d8ba30
  virtual void DestroyVoiceContext(uint8_t*,uint32_t argument) = 0; //actual context vf0
  virtual void FreeVoiceContext(uint8_t*) = 0; //4cec920(pool4)
  virtual ~AudioVoiceContextReleaseEnv() = default;
};
// Shared native count60/deferred64 release path in4d73540 and4db7710; live count reread after retirement.
void ReleaseAudioVoiceContext(std::span<uint8_t,0x68>,AudioVoiceContextReleaseEnv&);
struct AudioObserverDrainEnv {
  virtual void RemoveObserver(const void* actualManager,uint64_t observer,std::span<const uint8_t,48> info) = 0; //4da3ab0
  virtual ~AudioObserverDrainEnv() = default;
};
//Complete4df88d0: only12B are read, shared by playing rows and object+68 tails.
void DrainAudioObservers(std::span<uint8_t,0xc> row,std::span<const uint8_t,48> info,
                          const void*& actualObserverManager,AudioObserverDrainEnv&);
struct AudioVoiceContextDestroyEnv {
  virtual void DestroyVoiceComponent(uint8_t*,uint32_t argument) = 0; //actual component vf0
  virtual void FreeVoiceComponent(uint8_t*) = 0; //pool4
  virtual ~AudioVoiceContextDestroyEnv() = default;
};
//Complete4d8b850:10 cached component slots, actual vf0/free4, then clear the current slot.
void DestroyAudioVoiceContext(std::span<uint8_t,0x68>,const void* vtable,AudioVoiceContextDestroyEnv&);
struct AudioPlayingLifetimeEnv : AudioPlayingRegistryEnv,AudioVoiceContextReleaseEnv,AudioObserverDrainEnv {
  virtual void FinishVoice(const void* actualManager,uint32_t playing) = 0; //4db0f60
  virtual void ResetCompletionEvent(const void*) = 0; //actualResetEvent, return ignored
  virtual void SetCompletionEvent(const void*) = 0; //actualSetEvent, return ignored
  virtual void EndCallback(uint64_t callback,uint32_t type,std::span<const uint8_t,24> info) = 0;
};
//Complete4d73540: caller already holds the actual playing critical section; every return releases it.
void ReleaseAudioPlaying(AudioPlayingLifetimeContext&,uint32_t playing,std::span<uint8_t,112> row,
                          AudioPlayingLifetimeEnv&,ExternalAudioCookieEnv&);
void CancelAudioPlaying(AudioPlayingLifetimeContext&,uint32_t playing,AudioPlayingLifetimeEnv&,
                         ExternalAudioCookieEnv&); //complete4d747d0, decrements native ref before release
//4d8a300: actual reference+28 pointer array/+30 count; manager argument unused by native.
uint32_t UnregisterAudioSubscriptionObject(std::span<uint8_t,0x34> reference,const void* object);
struct AudioSubscriptionLifetimeEnv {
  virtual void FreeSubscriptionResource(uint32_t pool,uint8_t* resource)=0; //actual pool0/16
  virtual void UnregisterSubscriptionObject(uint8_t* reference,uint8_t* object)=0; //4d8a300,actual c2e9cc0
  virtual ~AudioSubscriptionLifetimeEnv()=default;
};
//4e1c560: four nested24B arrays, cached reverse counts/live storage pointers and native flag clears.
void DestroyAudioSubscriptionEntry(std::span<uint8_t,0x20>,AudioSubscriptionLifetimeEnv&);
//4e1ca80: observer teardown/count reset/flag update; the row's property buffer stays owned.
void ResetAudioSubscriptionRow(std::span<uint8_t,40>,const void* observerVtable,AudioSubscriptionLifetimeEnv&);
//4e1c920: two live/cached40B-row passes,actual observer metadata,then owned buffers/free-list sentinel.
void ResetAudioSubscriptionState(std::span<uint8_t,0x18>,const void* observerVtable,AudioSubscriptionLifetimeEnv&);
//4e1c2d0: reverse32B deferred entries,current buffer free,flag1c clear and native state reset.
void ReleaseAudioSubscriptions(std::span<uint8_t,0x30>,const void* observerVtable,AudioSubscriptionLifetimeEnv&);
//4e1a210/4e1d0d0: header=data0/count8/capc, sorted32B entries with unsigned64 key0.
uint8_t* FindAudioSubscriptionEntry(std::span<uint8_t,16> entries,uint64_t key);
bool EraseAudioSubscriptionEntry(std::span<uint8_t,16> entries,uint64_t key);
struct AudioSubscriptionRemovalEnv : AudioSubscriptionLifetimeEnv {
  virtual bool RemoveSubscriptionEntry(std::span<uint8_t,32> entry,std::span<uint8_t,48> deferred,
    std::span<const uint8_t,40> infoTail,std::span<uint8_t,48> scratch,std::span<uint8_t,40> removedTail)=0; //required4e18940
};
//Complete4e19060: active24/deferred48, actual observer metadata; scratch and removed may alias.
bool RemoveAudioSubscriptions(std::span<uint8_t,24> active,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,48> info,std::span<uint8_t,48> scratch,std::span<uint8_t,48> removed,
  const void* observerVtable,AudioSubscriptionRemovalEnv&);
//4e1a0c0/4e1a010 and4e1d010/4e1cfa0: identical unsigned32-key24B queries/erases.
uint8_t* FindAudioSubscriptionProperty(std::span<uint8_t,16> properties,uint32_t key);
bool EraseAudioSubscriptionProperty(std::span<uint8_t,16> properties,uint32_t key);
//4e1c790: four24B array levels.
void DestroyAudioSubscriptionProperty(std::span<uint8_t,24>,AudioSubscriptionLifetimeEnv&);
struct AudioSubscriptionPropertyRemovalEnv : AudioSubscriptionLifetimeEnv {
  virtual bool RemoveSubscriptionProperty(std::span<uint8_t,24> property,std::span<uint8_t,48> deferred,
    std::span<const uint8_t,32> infoTail,std::span<uint8_t,48> scratch,std::span<uint8_t,32> removedTail)=0; //required4e18d10
};
//Complete4e18940: live property storage, cached matching pointers and native row/free-list teardown.
bool RemoveAudioSubscriptionEntry(std::span<uint8_t,32> entry,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,40> infoTail,std::span<uint8_t,48> scratch,std::span<uint8_t,40> removedTail,
  const void* observerVtable,AudioSubscriptionPropertyRemovalEnv&);
//4e1c380: three24B array levels, root flag6 and child/leaf flag4.
void DestroyAudioSubscriptionValue(std::span<uint8_t,24>,AudioSubscriptionLifetimeEnv&);
struct AudioSubscriptionValueRemovalEnv : AudioSubscriptionLifetimeEnv {
  virtual bool RemoveSubscriptionValue(std::span<uint8_t,24> value,std::span<uint8_t,48> deferred,
    std::span<const uint8_t,24> infoTail,std::span<uint8_t,48> scratch,std::span<uint8_t,24> removedTail)=0; //required4e18400
};
//Complete4e18d10: property free-index4/flag6, live24B value storage and cached matched pointers.
bool RemoveAudioSubscriptionProperty(std::span<uint8_t,24> property,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,32> infoTail,std::span<uint8_t,48> scratch,std::span<uint8_t,32> removedTail,
  const void* observerVtable,AudioSubscriptionValueRemovalEnv&);
//4e19f60/4e19eb0 and4e1cf30/4e1cec0: identical unsigned-byte24B queries/erases.
uint8_t* FindAudioSubscriptionKind(std::span<uint8_t,16> kinds,uint8_t key);
bool EraseAudioSubscriptionKind(std::span<uint8_t,16> kinds,uint8_t key);
//4e1a170/4e1d080: unsigned64-key16B rows, each holding an actual deferred free-index8.
uint8_t* FindAudioSubscriptionContext(std::span<uint8_t,16> contexts,uint64_t key);
bool EraseAudioSubscriptionContext(std::span<uint8_t,16> contexts,uint64_t key);
void DestroyAudioSubscriptionKind(std::span<uint8_t,24>,AudioSubscriptionLifetimeEnv&); //4e1c4b0,depth1
void DestroyAudioSubscriptionContext(std::span<uint8_t,24>,AudioSubscriptionLifetimeEnv&); //4e1c340,depth0
//Complete4e18400/4e18700/4e18210; all lower matching/cache/row bodies are owned here.
bool RemoveAudioSubscriptionValue(std::span<uint8_t,24>,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,24> infoTail,std::span<uint8_t,48> scratch,std::span<uint8_t,24> removedTail,
  const void* observerVtable,AudioSubscriptionLifetimeEnv&);
bool RemoveAudioSubscriptionKind(std::span<uint8_t,24>,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,16> infoTail,std::span<uint8_t,48> scratch,std::span<uint8_t,16> removedTail,
  const void* observerVtable,AudioSubscriptionLifetimeEnv&);
bool RemoveAudioSubscriptionContext(std::span<uint8_t,24>,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,8> contextKey,std::span<uint8_t,48> scratch,std::span<uint8_t,8> removedKey,
  const void* observerVtable,AudioSubscriptionLifetimeEnv&);
//4e19060 through4e18210: complete typed subscription tree; actual metadata/heap/registry remain required.
bool RemoveAudioSubscriptionTree(std::span<uint8_t,24> active,std::span<uint8_t,48> deferred,
  std::span<const uint8_t,48> info,std::span<uint8_t,48> scratch,std::span<uint8_t,48> removed,
  const void* observerVtable,AudioSubscriptionLifetimeEnv&);
//4e06b50: first matching reference in16B rows, preserving remaining order and native flag10 recode.
uint32_t RemoveAudioRegistrationReference(std::span<uint8_t,0x11> rows,const void* reference);
//4d8d380: actual source list head10/tail18/free20/owned28/counts30,34/deferred38,39.
uint32_t RemoveAudioRegistrationSource(std::span<uint8_t,0x3a> source,const void* reference,AudioSubscriptionLifetimeEnv&);
struct AudioRegistrationDrainEnv {
  virtual uint32_t RemoveRegistration(const void* actualManager,uint64_t observer,uint8_t* reference)=0; //required4da3730
  virtual ~AudioRegistrationDrainEnv()=default;
};
//4dac6e0: live pointer-array38/count40 bounds; actualc2e9cd0 is reread for each ID, then count40 cleared.
void DrainAudioRegistrations(std::span<uint8_t,0x44> reference,const void*& actualManager,AudioRegistrationDrainEnv&);
//4e15b10: statec0=3 before drain, state98=0 after; other caller fields retain their bytes.
void FinishAudioRegistrations(std::span<uint8_t,0xc4> reference,const void*& actualManager,AudioRegistrationDrainEnv&);
//40B event branches4e04660/4510/4460/43b0/4300; terminal16B query reuses FindAudioSubscriptionContext.
uint8_t* FindAudioEventSubscriptionEntry(std::span<uint8_t,16>,uint64_t key);
uint8_t* FindAudioEventSubscriptionProperty(std::span<uint8_t,16>,uint32_t key);
uint8_t* FindAudioEventSubscriptionKind(std::span<uint8_t,16>,uint8_t key);
//4e1a520/6a0/420 and4e04710/4890/4a10: descriptor padding is unspecified after native reset.
uint8_t* SelectAudioRegistrationValue(std::span<uint8_t,24>,std::span<uint8_t,24> descriptor);
uint8_t* SelectAudioRegistrationEntry(std::span<uint8_t,32>,std::span<uint8_t,40> descriptor);
uint8_t* SelectAudioTypedRegistration(std::span<uint8_t,48>,std::span<uint8_t,48> descriptor);
uint8_t* SelectAudioEventRegistrationValue(std::span<uint8_t,40>,std::span<uint8_t,24> descriptor);
uint8_t* SelectAudioEventRegistrationEntry(std::span<uint8_t,40>,std::span<uint8_t,40> descriptor);
uint8_t* SelectAudioEventRegistration(std::span<uint8_t,40>,std::span<uint8_t,48> descriptor);
struct AudioRegistrationRemovalEnv : AudioSubscriptionLifetimeEnv,AudioRegistryLockEnv {
  virtual std::span<const uint8_t,48> RegistrationDescriptor(uint8_t* reference)=0; //actual reference vf0
  virtual uint8_t* SelectTypedRegistrationRows(std::span<uint8_t,48> state,std::span<uint8_t,48> descriptor) {return SelectAudioTypedRegistration(state,descriptor);}
  virtual uint8_t* SelectEventRegistrationRows(std::span<uint8_t,40> state,std::span<uint8_t,48> descriptor) {return SelectAudioEventRegistration(state,descriptor);}
  virtual void DestroyRegistrationContext(uint8_t*)=0; //actual event context vf3
};
uint32_t RemoveAudioTypedRegistration(std::span<uint8_t,0x71> node,uint8_t* reference,AudioRegistrationRemovalEnv&); //4e1b040
uint32_t RemoveAudioEventRegistrationReference(std::span<uint8_t,0x80> node,uint8_t* reference,AudioRegistrationRemovalEnv&); //4e06e90
uint32_t RemoveAudioEventRegistration(uint8_t* actualEventRegistry,uint32_t event,uint8_t* reference,AudioRegistrationRemovalEnv&); //4da37c0
//4da3730: type3 uses actualc2e9c80, type4 actualc2e9cc8; neither reads the typed manager.
uint32_t RemoveAudioRegistration(std::span<uint8_t> actualManager,uint64_t observer,uint8_t* reference,
  uint8_t* actualSource,uint8_t* actualEventRegistry,AudioRegistrationRemovalEnv&);
struct AudioEventSubscriptionEnv {
  virtual void FinishRegistration(uint8_t* reference)=0; //actual4e15b10, control qword gates each call
  virtual ~AudioEventSubscriptionEnv()=default;
};
//4e031b0: flag is unused by native; control qword stays live, terminal16B bounds reload after callbacks.
void RemoveAudioEventSubscriptionContext(std::span<uint8_t,40>,uint8_t flag,std::span<const uint8_t,8> key,
  std::span<const uint8_t,8> control,std::span<uint8_t,8> scratch,AudioEventSubscriptionEnv&);
//4e03550: byteff visits cached signed40B count with live data; scratch key resets preserve untouched bytes.
void RemoveAudioEventSubscriptionContextKind(std::span<uint8_t,40>,uint8_t flag,std::span<const uint8_t,16> info,
  std::span<const uint8_t,8> control,std::span<uint8_t,16> scratch,AudioEventSubscriptionEnv&);
void RemoveAudioEventSubscriptionKind(std::span<uint8_t,40>,uint8_t flag,std::span<const uint8_t,24> info,
  std::span<const uint8_t,8> control,std::span<uint8_t,24> scratch,AudioEventSubscriptionEnv&); //4e03290
void RemoveAudioEventSubscriptionEntry(std::span<uint8_t,40>,uint8_t flag,std::span<const uint8_t,32> info,
  std::span<const uint8_t,8> control,std::span<uint8_t,32> scratch,AudioEventSubscriptionEnv&); //4e03950
void RemoveAudioEventSubscriptionProperty(std::span<uint8_t,40>,uint8_t flag,std::span<const uint8_t,40> info,
  std::span<const uint8_t,8> control,std::span<uint8_t,40> scratch,AudioEventSubscriptionEnv&); //4e03720
void RemoveAudioEventSubscriptions(std::span<uint8_t,40>,uint8_t flag,std::span<const uint8_t,48> info,
  AudioEventSubscriptionEnv&); //complete4e01dd0, caller-private descriptor/control
struct AudioObserverLifetimeEnv : AudioRegistryLockEnv {
  virtual void DestroyObserverContext(uint8_t*) = 0; //actual event context vf3
};
struct AudioPlayingObserverEnv : AudioObserverLifetimeEnv {
  //4e19060: the same initialized 48B empty descriptor is passed as native fourth AND fifth argument.
  virtual void RemoveSubscriptions(uint8_t* active,uint8_t* deferred,std::span<const uint8_t,48> info,
                                    std::span<uint8_t,48> empty) = 0;
  virtual void ReleaseSubscriptions(uint8_t* deferred) = 0; //4e1c2d0
  virtual void RemoveEventSubscriptions(uint8_t* active,uint8_t flag,std::span<const uint8_t,48> info) = 0; //4e01dd0
};
//Concrete checked typed/event backend; all native lifetime/metadata/manager providers are borrowed.
class AudioPlayingObserverBackend final : public AudioPlayingObserverEnv {
 public:
  AudioPlayingObserverBackend(AudioObserverLifetimeEnv&,const void* actualObserverVtable,
    AudioSubscriptionLifetimeEnv&,const void*& actualRegistrationManager,AudioRegistrationDrainEnv&);
  void EnterRegistry(const void*) override;
  void LeaveRegistry(const void*) override;
  void SignalRegistry(const void*) override;
  void DestroyObserverContext(uint8_t*) override;
  void RemoveSubscriptions(uint8_t* active,uint8_t* deferred,std::span<const uint8_t,48> info,std::span<uint8_t,48> empty) override;
  void ReleaseSubscriptions(uint8_t* deferred) override;
  void RemoveEventSubscriptions(uint8_t* active,uint8_t flag,std::span<const uint8_t,48> info) override;
 private:
  AudioObserverLifetimeEnv& lifetime_;
  const void* vtable_;
  AudioSubscriptionLifetimeEnv& heap_;
  const void*& manager_;
  AudioRegistrationDrainEnv& registrations_;
};
void RemoveAudioObserverSubscriptions(std::span<uint8_t,0x60> node,std::span<const uint8_t,48> info,
                                       AudioPlayingObserverEnv&); //complete4e1d230
void RemoveAudioEventObserver(uint8_t*& actualEventRegistry,uint32_t event,std::span<const uint8_t,48> info,
                               AudioPlayingObserverEnv&); //complete4dbd1c0 +leaf4e04d10
//4da3ab0: actual typed manager extent/registry required; type4 does not read the typed manager or recursion guard.
void RemoveAudioPlayingObserver(std::span<uint8_t> actualManager,uint64_t observer,std::span<const uint8_t,48> info,
                                 uint8_t*& actualEventRegistry,AudioPlayingObserverEnv&);
}  // namespace msm2::wwise
