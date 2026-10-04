// MSM2 actor0xc0 and EntityManager pool fields from28a48a0/28a5a40/2ce5240/2ce9260.
#pragma once
#include <cstdint>
#include "msm2/math.h"
#include <span>

namespace msm2::actor {
struct Actor { alignas(16) uint8_t b[0xc0]; };
struct Creation { alignas(8) uint8_t b[0x28]; };
struct Pool { alignas(16) uint8_t b[0x7a30]; };
static_assert(sizeof(Actor)==0xc0 && sizeof(Creation)==0x28 && sizeof(Pool)==0x7a30);

// Storage/pointers must be the actual initialized manager's, with its configured capacity.
// A metadata AssetId is not the manager-backed record pointer retained by Initialize.
struct Services {
    virtual ~Services()=default;
    virtual void DeleteScene(void* scene)=0;  //2af3ee0, optional Creation+8 allocation
    virtual void DeleteOwnedData(void* slot)=0;  //29bf510, address of Creation+10, including null slot
    virtual void GenerationExhausted(Actor& actor)=0;  //307e3b0 warning before generation reread
    virtual void DestroyActor(Actor& actor)=0;  //28a4ea0 actual components/asset/creation teardown
    virtual void ClearUidMap(void* map)=0;  //3096df0 on manager+79e8
};
struct SceneServices {
    virtual ~SceneServices()=default;
    virtual void* AllocateScene(uint32_t bytes,const char* purpose,uint32_t alignment)=0;  //2af3e10
};
void CopyScene(void* destination,const void* source,uint32_t bytes);  //2cf4380;clear copied+7c ownership bit
void PlaceScene(void* destination,const Mat4& transform);  //28a8cf0;actual source matrix may alias destination
void SetCreationTransform(Creation&,const Mat4&,SceneServices&);  //28a8c00;actual retained record+40 scene template
Creation* BuildCreation(void* assetRecord, Creation* out);  //28a7060; final4bytes untouched
void DestroyCreation(Creation& creation, Services& services);  //28a8a60, not asset release
void RetainAsset(void* assetRecord);  //2960c60, actual record valid/refcount/flags
void Reset(Actor& actor, const uint32_t* id, double now);  //28a48a0, actual frame clockC10e6e0
void Initialize(Actor& actor, const Creation& creation, const uint32_t* id, double now);  //28a5a40
uint32_t Id(const Actor& actor);  //29ba730 component's actual actor+10
double Time(const Actor& actor,double now);  //28a5340, actual globalC10e6e0 plus actor90/98/a0
Actor* Lookup(const Pool& pool, uint32_t id);  //28a8970, generation+capacity gates
uint32_t* Acquire(Pool& pool, uint32_t* out, Creation& creation, double now, Services& services);
//2ce9260 only resets/enqueues. Caller must run actual actor/component/asset teardown before Free.
bool Free(Pool& pool, Actor& actor, double now, Services& services);
void ResetPool(Pool& pool, Services& services);  //2cef7f0, already configured/allocated storage

// EntityManager init's actor storage step2ceb145..2ceb3bf. These services remain native manager boundaries.
// ActorMax must come from the installed Scene settings, not a smaller test/gameplay capacity.
struct StorageServices {
    virtual ~StorageServices()=default;
    virtual void* Allocate(uint64_t bytes,uint32_t alignment,const char* purpose)=0;  //2af4460
    virtual void ClearLarge(void* memory,uint64_t bytes)=0;  //3133b60(memory,0,bytes)
    virtual uint64_t UidStorageBytes(int32_t capacity,uint32_t entryBytes)=0;  //3094670
    virtual void InitializeUidMap(void* map,void* memory,uint64_t bytes,uint32_t entryBytes)=0;  //3095570
    virtual void SetUidUnused(void* map,uint64_t value)=0;  //3096e80
};
// Preserves partial allocation state on failure, as the original whole-manager init does.
// Caller still owns the other manager storage, allocator, asset records and component lifecycle.
bool InitializeActorStorage(Pool& pool,const int32_t& actorMax,StorageServices& storage,Services& lifecycle);
//Native64-bit-key map used by Actor UID storage; retained0x38-byte header, full width storage stride.
struct UidMapServices {
    virtual ~UidMapServices()=default;
    [[noreturn]] virtual void DivisionFault()=0;  //3095591 DIV when wrapped stride+8 is zero
};
uint64_t UidStorageBytes(int32_t capacity,uint64_t entryBytes);  //3094670
void* ConstructUidMap(void* map);  //30932d0; retained bytes outside its five writes
bool InitializeUidMap(void* map,void* memory,uint64_t bytes,uint64_t entryBytes,UidMapServices&);  //3095570
void SetUidUnused(void* map,uint64_t value);  //3096e80
void ClearUidMap(void* map);  //3096df0;native count0 preserves all storage
int32_t UidSlot(const void* map,uint64_t key,UidMapServices&);  //30942e0;raw key0 is a valid match
int32_t UidInsertSlot(const void* map,uint64_t key,UidMapServices&);  //3093e00;bounded two-pass key/empty scan
struct UidInsertServices : UidMapServices {
    virtual void* AllocateUid(void* heap,uint64_t bytes,const char* purpose,uint32_t alignment)=0;  //312bd60
    virtual void FreeUid(void* heap,void* allocation)=0;  //312c2f0
};
void* InsertUidMap(void* map,uint64_t key,UidInsertServices&);  //3093650;retained growth/rehash, actual heap required
void DestroyUidMap(void* map,UidInsertServices&);  //3093aa0;free only when the actual heap owner is nonnull
void* FindUidMap(const void* map,uint64_t key,UidMapServices&);  //3093c20;key0/null storage gate
void* LookupAssetRecord(const void* manager,uint64_t assetId,UidMapServices&);  //28a7760;manager+8 map, +40 records/+48 stride
struct AssetServices {
    virtual ~AssetServices()=default;
    virtual void LastOwner(void* manager,void* record)=0;  //actual asset-manager vf26(+d0)
    virtual void FinishRelease(void* manager,void* record)=0;  //295f610;loader/dispatch lifetime required
};
bool ReleaseAsset(void* manager,void* record,const uint32_t& debugReferenceCounts,AssetServices&);  //29618e0;actual c1b108c read at entry
struct AssetAcquireState {
    void* const& filter;uint32_t& sequence;const uint8_t& warnMissing;  //baa0ec8/baa0ed0/c1431c1;actual retained globals
};
struct AssetAcquireServices : UidMapServices {
    virtual bool Filter(void* callback,uint64_t assetId)=0;
    virtual void* Manager(uint8_t resourceClass)=0;  //295d8b0;actual registered manager for parent record
    virtual void Activate(void* manager,void* record,uint8_t immediate)=0;  //manager vf23(+b8)
    virtual void* Create(void* manager,uint64_t assetId,const char* description,void* parent,
                         void* origin,int32_t policy)=0;  //295f800;actual loader/record producer
    virtual bool CanLoad(uint64_t assetId,uint32_t flags)=0;  //2a41c50;actual selected FileSystem vf13
    virtual void Missing(uint64_t assetId,const char* description,const char* ownerName)=0;  //307e3b0;native diagnostic provider
    virtual void LoadFailure(void* manager,void* record,uint32_t recordIndex,uint32_t reason)=0;  //2960500;R8 preserved into vf17,R9 reason
    virtual void QueueLoad(void* manager,void* record)=0;  //295f4f0;retained pending/immediate queue
};
void* AcquireAssetRecord(void* manager,uint64_t assetId,void* consumer,const char* description,
                         void* parent,void* origin,int32_t policy,AssetAcquireState&,AssetAcquireServices&);  //2961000
struct AssetNameServices {
    virtual ~AssetNameServices()=default;
    virtual void DeleteName(void* allocation)=0;  //2af3ee0;actual record-owned name heap
};
struct AssetCatalogue {
    const uint32_t& count;const void* const& keys;const uint32_t* const& offsets;const char* const& strings;
};  //badd160/badd168/badd190/badd198; actual retained installed name catalogue
uint64_t AssetNameIndex(const void* keys,uint32_t stride,uint32_t count,uint64_t key,UidMapServices&);  //308dd70
const char* CatalogueAssetName(const AssetCatalogue&,uint64_t assetId,UidMapServices&);  //29673b0
struct AssetNameAllocationServices {
    virtual ~AssetNameAllocationServices()=default;
    virtual void* AllocateName(void* heap,uint64_t bytes,const char* purpose,uint32_t alignment)=0;  //312bd60
    virtual void FreeName(void* heap,void* allocation)=0;  //312c2f0
};
char* CopyAssetName(const char* text,const char* purpose,void* actualNameHeap,AssetNameAllocationServices&);  //2af3e60;bd523b0 heap
void DeleteAssetName(void* allocation,void* actualNameHeap,AssetNameAllocationServices&);  //2af3ee0
void SetOwnedAssetName(void* record,char* name,AssetNameServices&);  //295bd70
void SetBorrowedAssetName(void* record,const char* name,AssetNameServices&);  //295bdf0
struct alignas(8) AssetResult {uint8_t b[16];};  //295f800 writes pointer+0,byte+8; final7 bytes retained
struct AssetCreateServices : AssetNameServices {
    virtual const char* Name(uint64_t assetId)=0;  //29673b0;actual installed catalogue
    virtual int32_t FreeSlot(void* pool)=0;  //312af80;native manager+50 retained allocation state
    virtual char* CopyName(const char* text,const char* purpose)=0;  //2af3e60
    virtual void FormatId(std::span<char,64> destination,uint64_t assetId)=0;  //3085f70;native5d29f74 format
    virtual bool Immediate(void* callback,void* context,void* record)=0;  //manager+108/+110
    virtual void* Insert(void* map,uint64_t assetId)=0;  //3093650;real manager UID storage
    virtual void Created(void* callback,void* record)=0;  //baa0ed8 callback, after output publication
};
AssetResult* CreateAssetRecord(void* manager,AssetResult&,uint64_t assetId,const char* description,
                              void* parent,void* origin,void* const& createdCallback,AssetCreateServices&);  //295f800
struct ActorAssetConstants {
    const char* defaultName;const void* physicsComponent;  //5d20f50 text,bae5410 registered metadata identity
};
struct ActorAssetManagerStatic {
    const void* vtable;void* immediate;void* destructor;
    //24eccc stores the initializer's caller home-slot address. The native
    //28a74a0 callback never reads it; the runtime supplies its own scope slot.
    void* initializerSlot;
};
struct ActorAssetManagerStaticServices {
    virtual ~ActorAssetManagerStaticServices()=default;
    virtual int32_t RegisterDestructor(void* callback,void* manager)=0;  //50678b8, actual owned manager lifetime
};
int32_t ConstructActorAssetManager(void*,const ActorAssetManagerStatic&,ActorAssetManagerStaticServices&);  //24ec80
bool ActorAssetImmediate();  //28a74a0 complete leaf; all arguments unused
struct AssetManagerRegistrationServices {
    virtual ~AssetManagerRegistrationServices()=default;
    virtual bool Initialize(void* callback,void* manager,int32_t capacity)=0;  //actual manager vf0
};
//295dae0's descriptor registration step295db20..295dbb1. The actual25 mutable
//32-byte descriptors supply kind,manager,live capacity and initialized byte.
//Returns -1 on success or the descriptor index whose native vf0 failed. The
//whole parent's diagnostics, policies and worker startup remain caller-owned.
int32_t InitializeAssetManagerEntries(void* entries,void* registered,void* descriptions,
                                     uint32_t mask,AssetManagerRegistrationServices&);
//295dc2f..295dd85: same25 live descriptor capacity objects' KeepLoaded byte+4.
void ApplyAssetManagerKeepLoaded(void* entries,void* registered,uint32_t mask);
struct AssetManagerLifecycleServices : UidInsertServices {
    virtual void Cancel(void* manager,void* record,uint8_t force)=0;  //29619e0
    virtual void Remove(void* manager,void* record,uint8_t force)=0;  //295fc40
};
void ClearAssetManagerRecords(void* manager,AssetManagerLifecycleServices&);  //2961cc0;live stride/highest rereads
void ShutdownAssetStorage(void* manager,UidInsertServices&);  //2961ef0
void ShutdownActorAssetManager(void* manager,AssetManagerLifecycleServices&);  //28a7360, records retained by permanent allocator
void DestroyAssetManagerBase(void* manager,const void* baseVtable);  //295f230;3093330 is a no-op
// Active record teardown; virtual identities/profile TLS remain actual runtime providers.
struct AssetRecordLifecycleServices : AssetNameServices,UidMapServices {
    virtual void FinishRelease(void* manager,void* record)=0;  //295f610;state4 deferred release
    virtual void CancelVirtual(void* callback,void* manager,void* record)=0;  //vf25(+c8), no force argument
    virtual void RemoveVirtual(void* callback,void* manager,void* record,uint32_t force)=0;  //vf24(+c0),force0
    virtual void FreeBaseVirtual(void* callback,void* manager,uint64_t allocation)=0;  //vf6(+30)
    virtual const char* ProfileName()=0;  //3134290 TLS+c8
    virtual const char* ProfilePurpose()=0;  //31342b0 TLS+c0
    virtual void SetProfile(const char* name,const char* purpose)=0;  //31342d0, actual null fallback policy
};
bool EraseUidMap(void* map,uint64_t key,UidMapServices&);  //3095dd0;cluster rehash/retained rows
void* DetachOwnedAssetName(void* record);  //295be70;clear ownership only, borrowed name returnsnull
void FreeAssetBase(void* manager,void* record,uint64_t allocation,AssetRecordLifecycleServices&);  //295fea0
void CancelAssetRecord(void* manager,void* record,AssetRecordLifecycleServices&);  //29619e0;callerforce unused
void RemoveAssetRecord(void* manager,void* record,AssetRecordLifecycleServices&);  //295fc40;callerforce unused
//3099e70 mutates the owned DAT1 header/tables and resolves its native pointer fixups.
bool PrepareAssetData(void* buffer);
struct AssetLoadServices {
    virtual ~AssetLoadServices()=default;
    virtual uint8_t PlaceLoaded(void* callback,void* manager,void* record,void* data)=0;  //vf22(+b0), raw AL
    virtual void ActivateLoaded(void* callback,void* manager,void* record,uint32_t result)=0;  //vf23(+b8), raw byte widened
};
uint8_t LoadAssetRecord(void* manager,void* record,const void* loadContext,AssetLoadServices&);  //295f9e0, context+28 -> buffer table[0]
void QueueAssetRecord(void* manager,void* record,UidMapServices&);  //295f4f0, native c0/d0 lists
void* ParentAssetRecord(const void* record);  //295bb30, live parent generation/name gate
const char* AssetOriginDescription(const void* record);  //295bb70, negative parent index returnsnull
struct AssetFailureState {const uint8_t& forceDiagnostic;const uint8_t& warnMissing;};  //c142f4a/c1431c1
struct AssetFailureConstants {
    const char *unknownName,*buildFormat,*missingFormat,*loadFormat,*parentFormat,*originFormat;
};  //installed5d29e38/ec0/e48/e80/f20/f48
struct AssetFailureServices {
    virtual ~AssetFailureServices()=default;
    virtual void BeginFailure(void* callback,void* manager,void* record,uint32_t index)=0;  //vf17(+88), incoming R8 forwarded
    virtual void BuildFailure(void* callback,void* manager,void* record)=0;  //vf29(+e8)
    virtual void LoadFailure(void* callback,void* manager,void* record)=0;  //vf28(+e0)
    virtual void ReportFailure(void* manager,void* record,uint32_t missing,const char* format,
                               const char* name,uint64_t assetId)=0;  //2961da0, native diagnostic/lifetime
    virtual void LogFailure(const char* format,const char* name,uint64_t assetId)=0;  //307e3b0
    virtual void LogOrigin(const char* format,const char* origin)=0;  //307e3b0, only one authored argument
};
void FailAssetRecord(void* manager,void* record,uint32_t index,uint32_t reason,
                     const AssetFailureState&,const AssetFailureConstants&,AssetFailureServices&);  //2960500, restores48B after providers
struct AssetCompletionState {const uint8_t& forceLoadFailure;AssetFailureState failure;};
struct AssetCompletionConstants {
    const char *handleLoad,*changedAsset,*alreadyLoaded,*loadedRecord,*successfulLoad,*unsuccessfulLoad;
    AssetFailureConstants failure;
};
struct AssetCompletionServices : AssetFailureServices,UidMapServices {
    virtual const char* ProfileName()=0;
    virtual const char* ProfilePurpose()=0;
    virtual void SetProfile(const char* name,const char* purpose)=0;
    virtual void SpecialLoad(void* callback,void* manager,void* job)=0;  //vf8 stale /vf19 matched
    virtual void ReleaseLoadJob(void* callback,void* manager,void* job)=0;  //vf5
    virtual void RemoveForReload(void* callback,void* manager,void* record,uint8_t force)=0;  //vf24 force1
    virtual bool RetainReloadRecord(void* callback,void* manager)=0;  //vf32
    virtual void ReleaseLoadBacking(void* callback,void* manager,uint64_t allocation)=0;  //vf6
    virtual uint8_t PlaceLoadJob(void* callback,void* manager,void* record,void* job)=0;  //vf21
    virtual void LoadedNotify(void* callback,void* record)=0;  //manager+b0, recordRCX
};
void* CopyAssetLoadJob(void* destination,const void* source);  //295f260, ordered0xb0-byte fields
void CompleteAssetRecord(void* manager,void* record,uint32_t index,uint8_t notify,AssetCompletionServices&);  //2960330
uint8_t HandleAssetLoad(void* manager,void* job,uint8_t forceReload,uint8_t reloadingEnabled,
                       const AssetCompletionState&,const AssetCompletionConstants&,AssetCompletionServices&);  //29606f0
struct ActorAssetServices : AssetNameServices {
    virtual void PlaceComponents(void* destination,void* entries,uint32_t count,void* dat1,void* ownerName)=0;  //29bf5a0
    virtual void* AllocateReferences(uint64_t bytes,const char* purpose,int32_t alignment)=0;  //2af3e10
    virtual void PlaceReference(void* destination,uint64_t assetId,const char* name,uint32_t kind,void* origin)=0;  //2964f50;last two args0
    virtual void DestroyComponents(void* destination)=0;  //29bf510
    virtual void DestroyCompiled(void* compiled)=0;  //29ca630
    virtual void ReleaseReference(void* reference)=0;  //2964de0
    virtual void FreeReferences(void* allocation)=0;  //2af3ee0
};
void InitializeActorAsset(void* record,const ActorAssetConstants&,AssetNameServices&);  //28a7150;retained0x90-byte record
bool PlaceActorAsset(void* record,void* dat1,uint32_t flags,const ActorAssetConstants&,ActorAssetServices&);  //28a6e30
void DestroyActorAsset(void* record,const ActorAssetConstants&,ActorAssetServices&);  //28a7080
struct AssetReferenceState {
    void* const& bundleRecord;  //9f740e8, requires native ready byte4
    const void* excludedManagers[2];  //9f9ace0/9f103f0, actual manager identities
};
struct AssetReferenceServices {
    virtual ~AssetReferenceServices()=default;
    virtual void* ManagerByKind(uint32_t kind)=0;  //295d6f0; actual static manager mapping
    virtual void* BundleEntry(void* bundleRecord,uint32_t id)=0;  //2d54400
    virtual bool AcquireBundle(void* entry,const char* name,void* parent,void* origin)=0;  //2965440
    virtual void ReleaseBundle(void* entry)=0;  //29655c0
    virtual void* AcquireRecord(void* manager,uint64_t id,const char* name,void* parent,void* origin)=0;  //2961000;consumer/policy0
    virtual void ReleaseRecord(void* manager,void* record)=0;  //29618e0, actual retained reference state
};
bool PlaceAssetReference(void* reference,uint64_t id,const char* name,uint32_t kind,
                         void* parent,void* origin,const AssetReferenceState&,AssetReferenceServices&);  //2964f50,24-byte reference
void DestroyAssetReference(void* reference,const AssetReferenceState&,AssetReferenceServices&);  //2964de0;stale identities do not release
struct AssetStorageServices : UidMapServices {
    virtual void* AllocateAssetStorage(uint64_t bytes,uint32_t alignment,const char* purpose)=0;  //2af4460
};
//2960ce0: actual records and capacity supplied by the registered manager's initializer.
// Owns no allocator or record lifetime; native partial state remains on allocation failure.
bool InitializeAssetStorage(void* manager,void* records,uint64_t stride,int32_t capacity,uint16_t flags,AssetStorageServices&);
struct ActorAssetManagerServices : AssetStorageServices,AssetNameServices {
    virtual void* AllocateReplacement(uint64_t bytes,const char* purpose,uint32_t alignment)=0;  //2af3e10
};
void InitializeDefaultActorAsset(void* record,const ActorAssetConstants&,AssetNameServices&);  //28a6d40;actualba9c820
//28a7220: capacity is the registered resource manager's configured count, not Scene.ActorMax.
bool InitializeActorAssetManager(void* manager,int32_t capacity,void* defaultRecord,const ActorAssetConstants&,ActorAssetManagerServices&);
}  // namespace msm2::actor
