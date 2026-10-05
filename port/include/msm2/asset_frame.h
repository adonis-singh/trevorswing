// MSM2's asset frame 295e980 (295ea30 then 295f010): manager priorities and deferred releases, the Ready Queue
// completion loop into 29606f0, finished load jobs, Localization/Zone/file-handle upkeep, pending-load gathering with
// catalogue dependencies into 295e1e0, completion-list flush, and the per-manager release sweep. Plus the
// AssetManagerBase default virtuals these reach, and the frame-time inputs of the load budgets.
#pragma once
#include <cstdint>
#include "msm2/actor.h"
#include "msm2/asset_queue.h"
#include "msm2/asset_startup.h"
#include "msm2/ring.h"
#include "msm2/scratch.h"

namespace msm2::actor {
// AssetManagerBase defaults (vtable 5d21080 slots inherited by the Localization manager and others).
bool AssetManagerPending(const void* manager);                            //2960f60 vf15
bool AssetManagerReloadable(const void* manager);                         //28a7420 vf14
void SettleAssetManager(void* manager);                                   //2962270 vf9
bool RequeueAssetRecord(void* manager,void* record,UidMapServices&);      //2961970 vf12
const char* PathExtension(const char* path);                              //30cfd10
struct AssetFailQueueServices : UidMapServices {
    virtual void FailBuild(void* callback,void* manager,void* record)=0;  //vf29(+e8)
};
void FailQueuedAssetRecord(void* manager,void* record,uint32_t index,AssetFailQueueServices&);  //2960290 vf17
// Record bookkeeping on the manager's lists.
void DeferAssetRelease(void* manager,void* record,UidMapServices&);       //295f610 (+d8 ring, +e0 head, +e2 count)
void DropPendingAssetRecord(void* manager,void* record,UidMapServices&);  //295f6a0 (+b8/+c0 pending, +a8 active)
void CompactPendingAssetRecords(void* manager);                           //295f780
struct PendingAssetRecords {void** records;uint64_t* ids;int32_t count;};
struct AssetScratchServices {
    virtual ~AssetScratchServices()=default;
    virtual void BeginScratch(scratch::Scope&)=0;                         //2af35f0
    virtual void EndScratch(scratch::Scope&)=0;                           //2af3660
    virtual void* AllocateScratch(uint64_t bytes,uint64_t alignment,uint64_t flags)=0;  //2af4500 (0 bytes asks 1)
    virtual void* AllocateCurrent(uint64_t bytes,uint64_t alignment,uint64_t flags)=0;  //2af4490
    virtual scratch::Header* ThreadScratch()=0;                           //2af4760
    virtual void* AllocateFrom(scratch::Header*,uint64_t bytes,uint64_t alignment)=0;  //3132ba0
};
PendingAssetRecords& GatherPendingAssetRecords(void* manager,PendingAssetRecords&,scratch::Header*,AssetScratchServices&);  //29601b0
// Catalogue dependencies (badd160: count+0, keys+8, kinds+10, first edge+18, edge list+20, chain table+28).
struct AssetDependencies {int32_t count;int64_t* ids;int8_t* kinds;};
uint32_t MarkAssetDependency(int32_t index,uint64_t* visited,const int32_t* first,const int32_t* chains,
                             const int32_t* edges,int32_t chainBase,int32_t depth);  //2967c40
AssetDependencies& QueryAssetDependencies(AssetDependencies&,const void* catalogue,const uint64_t* ids,int32_t count,
                                          int32_t chainBase,scratch::Header*,uint8_t all,
                                          AssetScratchServices&,UidMapServices&);  //2966760 (2967ae0 passes all=1)
struct AssetDependencyServices : AssetScratchServices,UidMapServices {
    virtual void Activate(void* callback,void* manager,void* record,uint8_t immediate)=0;  //vf23(+b8)
    virtual void* Create(void* manager,uint64_t assetId)=0;  //295f800 (description/parent/origin 0): the record or null
};
void AcquireAssetDependency(void* manager,uint64_t assetId,const uint32_t& sequence,AssetDependencyServices&);  //2961f70
// Finished load jobs (+f8 0xe8-byte entries, +100 count).
struct AssetJobServices : AssetCompletionServices {
    virtual uint8_t Status(void* callback,void* manager,void* record)=0;              //vf18(+90)
    virtual void FailRecord(void* callback,void* manager,void* record,uint32_t index)=0;  //vf17(+88)
};
void RetireAssetLoadJobs(void* manager,AssetJobServices&);  //2961700
struct AssetTimer {int64_t start;double frequency;};
struct AssetReleaseServices : AssetRecordLifecycleServices {
    virtual int64_t Counter()=0;  //QueryPerformanceCounter
};
bool ProcessDeferredAssetReleases(void* manager,const AssetTimer&,float budget,AssetReleaseServices&);  //295fcf0
struct AssetSweepServices : AssetServices,UidMapServices {};
void ReleaseUnreferencedAssetRecords(void* manager,uint32_t sequence,const uint32_t& debugReferenceCounts,
                                     AssetSweepServices&);  //2961be0
// Completion list (baa0f00): 0x18-byte entries {path+0, AssetId+8, value+10, kind+14}.
struct AssetPostState {const uint8_t& workerBucket;void* commitBuffer;};  //9f0d860 / bb8ee98
struct AssetPostServices : ring::Services {
    virtual double Frequency()=0;  //315b160
};
bool PostAssetMessage(const char* path,uint32_t value,uint64_t assetId,uint64_t packed,const AssetPostState&,
                      AssetPostServices&);  //2a41fe0, message kind 2
struct AssetFlushServices : AssetPostServices,UidMapServices {
    virtual uint8_t Accepts(void* callback,void* manager,void* record)=0;  //vf11(+58)
    virtual uint8_t Busy(void* callback,void* manager,void* record)=0;     //vf10(+50)
    virtual uint8_t Requeue(void* callback,void* manager,void* record)=0;  //vf12(+60), result ignored
};
bool PostAssetRecord(void* manager,void* record,const char* path,uint32_t value,const AssetPostState&,
                     AssetFlushServices&);  //29622d0
void FlushAssetCompletions(AssetCompletions&,void* const* registered,int32_t count,const uint64_t& debugHeap,
                           const AssetPostState&,AssetFlushServices&);  //2965bc0
// Ready Queue (loader+70) and the FileSystem version labels (c149d60).
bool VersionLabelCurrent(const uint64_t& label,const void* const* labels);  //307e5a0
bool PopReadyAssetJob(void*& job,AssetLoaderData&,const void* const* labels,ring::Services&);  //295cfc0
// Localization manager upkeep 2adc320 (+12c state) and its Acquire 2adc280.
void AcquireLocalizationAsset(void* manager,LocalizationServices&);  //2adc280
struct LocalizationUpdateServices {
    virtual ~LocalizationUpdateServices()=default;
    virtual uint8_t Pending(void* callback,void* manager)=0;  //vf15(+78)
    virtual LocalizationServices& Localization()=0;
};
void UpdateLocalizationManager(void* manager,LocalizationUpdateServices&);  //2adc320
// bd0f0a0: pointer-keyed map (keys+0, values+8 stride+20, count+10, capacity+14) aged by the frame counter c10e6f4.
bool ErasePointerKey(void* map,uint64_t key);  //3095f30
void PurgeStaleFileHandles(void* map,uint32_t frame,AssetScratchServices&);  //2a46b80
// Zone manager 9f9ace0: pending config AssetId +3b8 (applied when its high word is negative), handle list +2a0/+2a8.
void UpdateZoneConfig(void* zone);  //2e39cf0
// The Zone manager's static constructor 283b00 over its .data image (0x3c0 bytes from 9f9ace0): AssetManagerBase
// fields as 24ec80 writes them, the zone lists, the UID map +310 (30932f0) and bitmap +360 (312b440), then the
// atexit registration of 5291230. Returns the registration's result.
constexpr uint32_t kZoneManagerRva=0x9f9ace0,kZoneManagerBytes=0x3c0;
int32_t ConstructZoneManager(void* zone,const ActorAssetManagerStatic&,ActorAssetManagerStaticServices&);
void DestroyZoneManager(void* zone,const void* baseVtable);  //5291230: 312b440 +360, 3093340 (RET) +310, 295f230
// The file-handle map's static constructor 2600c0 (bd0f0a0, 0x40 bytes): 30932f0, +38 = 0. Its atexit entry
// 528ff80 is 3093340, a complete RET.
constexpr uint32_t kFileHandleMapRva=0xbd0f0a0,kFileHandleMapBytes=0x40;
void ConstructFileHandleMap(void* map);
// Frame timing: renderer history c0b46f0 (8 floats, cursor c0b4710), fixed frame time c0b2a68 (c0b28b0+1b8).
float FrameTimeAverage(const float* ring,int32_t count,int32_t cursor,int32_t size);  //2c8c1b0
struct FrameTimingState {const float* history;const int32_t& cursor;const float& fixedFrameTime;};
struct FrameTimingConstants {float minimum,maximum;};  //53b8f54 / 52fb460
struct DisplayServices {
    virtual ~DisplayServices()=default;
    virtual const uint8_t* DisplaySettings()=0;  //3175ee0()->vf32 (graphics settings +7a8), 0x10c bytes copied
    virtual uint32_t RefreshRate(const uint8_t* settings)=0;  //31faa30
};
float TargetFrameTime(const FrameTimingState&,const FrameTimingConstants&,DisplayServices&);  //2c83700
struct LoadingScaleConstants {float fixed,minimum,maximum;};  //52f5cb8 / 5d29b8c / 52f9954
float LoadingFrameScale(float value,const FrameTimingState&,const FrameTimingConstants&,const LoadingScaleConstants&,
                        DisplayServices&);  //295da80

// 295e980: frame state and services.
struct AssetFrameState {
    void* const* registered;     //baa0dd0, 25 managers
    uint8_t* priorities;         //9efcfc8: min release sequence+0, with zone+4, 25 x {int32 value,int8 kind,u8 flags}+8
    float& budgetFraction;       //baa0ea4
    float& completionBudget;     //baa0ec0
    int64_t& completionStart;    //baa0dc0
    double& completionFrequency; //baa0dc8
    void*& deferredJob;          //baa0e98
    const uint32_t& started;     //baa0ea0
    const uint64_t& configHandle;  //baa0ea8
    uint32_t& sequence;          //baa0ed0
    AssetLoaderData& loader;     //baa0c78
    AssetCompletions& completions;  //baa0f00
    const uint8_t* amortization; //EngineAmortization c142958 (+c,+10 min/max completion, +14 enable, +18/+1c release)
    const float& engineBudget;   //Engine c142b40+10c (c142c4c)
    const int32_t& applicationPhase;  //application bd53ce0->+8b8
    FrameTimingState timing;
    void* localization;          //9f15810
    void* zone;                  //9f9ace0
    void* fileHandles;           //bd0f0a0
    const uint32_t& frame;       //c10e6f4
    const uint32_t& debugReferenceCounts;  //c1b108c
    const uint64_t& debugHeap;   //c1b1790 (3134100)
    const void* catalogue;       //badd160
    const int32_t& dependencyChain;  //c0bd738
    const void* const* versionLabels;  //c149d60
    AssetPostState post;         //9f0d860 / bb8ee98
    const int32_t& readsPending; //FileSystem bb8ef78 (bb8ee98+e0)
    // The deferred completion's managers (295f010): Model 9f16630, Material 9f16170, 9f0d110, the renderer c0bd340
    // and 9f16c90.
    void* models;
    void* materials;
    void* manager9f0d110;
    void* renderer;
    void* object9f16c90;
};
struct AssetFrameConstants {
    float priorityStep;   //5367be0
    float phaseFloor;     //5308774
    float one;            //52f5cb8
    float scaleMinimum;   //5d29b8c
    float scaleMaximum;   //52f9954
    float budgetScale;    //54278ec
    float completionScale;  //530cc60
    FrameTimingConstants frame;
};
struct AssetFrameServices : AssetJobServices,AssetReleaseServices,AssetSweepServices,AssetFlushServices,
                            AssetDependencyServices,DisplayServices,LocalizationUpdateServices {
    virtual void Begin(void* callback,void* manager)=0;            //vf2(+10)
    virtual void End(void* callback,void* manager)=0;              //vf3(+18)
    virtual uint8_t Reloadable(void* callback,void* manager)=0;    //vf14(+70)
    virtual void Settle(void* callback,void* manager)=0;           //vf9(+48)
    // Ported subroutines the frame reaches through the Game: 29606f0 (HandleAssetLoad over the frame's completion
    // state), 295e1e0 (UpdateAssetManagers over the live registered managers) and the FileSystem's 2a45990.
    virtual uint8_t HandleLoad(void* manager,void* job,uint8_t forceReload,uint8_t reloadingEnabled)=0;  //29606f0
    virtual void UpdateLoads()=0;                                  //295e1e0
    virtual void SubmitReads()=0;                                  //2a45990
    // The job system (295ea30's 2bfe080(bec7150); 295f010's 2c8dce0(0) and 2a6ea90([bd24dd0]) before it retries the
    // deferred job).
    virtual void FlushJobQueue()=0;                                //2bfe080(bec7150)
    virtual void WaitForRender()=0;                                //2c8dce0(0), result unused
    virtual void WaitIdle()=0;                                     //2a6ea90([bd24dd0])
    // 295f010's deferred retry, after 29606f0 accepted the job: per kind.
    virtual void ModelLoaded(void* models,void* record)=0;         //2b21cd0 (kind 6)
    virtual void RenderModelLoaded(void* renderer,void* record)=0; //2cf2290 (kind 6)
    virtual void ModelAssetLoaded(void* object,uint64_t assetId)=0;  //2b645c0(9f16c90, job+14) (kind 6)
    virtual void MaterialLoaded(void* materials,void* record)=0;   //2aed8a0 (kind 10)
    virtual void RenderLoaded9f0d110(void* renderer,void* record)=0;  //2cf2150 (kind 23, job+10 == 0)
};
void UpdateAssetFrame(uint8_t blocking,AssetFrameState&,const AssetFrameConstants&,AssetFrameServices&);  //295e980
}  // namespace msm2::actor
