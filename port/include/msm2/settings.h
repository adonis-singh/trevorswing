#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace msm2::settings {
// Native31514a0 reader and314ff30 token. Unwritten bytes belong to the retained parser.
struct alignas(8) Reader { uint8_t b[0xd98]{}; };
struct alignas(8) Token { uint8_t b[0x28]{}; };
struct alignas(8) InputState { uint8_t b[0x140]{}; };  //3153d40 retained input prefix+token
//31543f0/31546e0 registered container list and sorted hash table; metadata is runtime DDL.
struct Container { const char* name; void* object; void* metadata; Container* next; };
struct ContainerEntry { uint32_t hash,padding; const Container* container; };
struct alignas(8) Binding { uint8_t b[16]{}; };
// SceneSettings type a003090; ctor2ff7490/default callback2ff7460 ->2ff7500.
struct alignas(4) SceneSettings { uint8_t b[0x70]{}; };
struct alignas(4) EngineEventSettings {uint8_t b[0x14]{};};  //9ffbb20, five scalar event limits
struct alignas(8) EngineSettings {uint8_t b[0x118]{};};  //9ffbc70, actual context+110
struct EngineSettingsDefaults {const char* archiveTocPath;const char* archiveManifestTempDir;};
struct alignas(8) RenderSettings {uint8_t b[0x2d8]{};};  //a000690, native title+158/context+2d0
struct RenderSettingsDefaults {const char* windowTitle;};
struct alignas(4) AssetTypeSettings {uint8_t b[8]{};};  //9ffc910,MaxCount+0/AutoReloadEnable+4
struct alignas(8) AssetManagerSettings {uint8_t b[0x170]{};};
struct alignas(4) EngineAmortizationSettings {uint8_t b[0x24]{};};  //9ffb8b0, no context; c142958
// 9ffeff0, no context; c143be0: +4 SingleThreadedInZonePlaceLoads, +5 SingleThreadedInModelPlaceLoads, +b8 PhysicsEnable.
struct alignas(4) PhysicsSettings {uint8_t b[0xbc]{};};
struct alignas(8) EngineDebugSettings {uint8_t b[0x60]{};};  //9ffbf10, context+58; c142f40  //9ffca60, actual context+168
struct alignas(8) HeapTemplate {uint8_t b[0x60]{};};  //a024ee0, name+0/context+58
struct alignas(8) EngineAllocatorSettings {uint8_t b[0x2d8]{};};  //9ffbdc0, seven templates/context+2d0
struct alignas(8) AllocationLimit {uint8_t b[0x20]{};};  //a025ae0, name+0/size+10/context+18
struct alignas(8) SystemMemorySettings {uint8_t b[0x38]{};};  //a025c30, Limits array+0/context+30
//3093290/3095330 map;30bc4c0 owns the ready byte and map at registry+0x10.
struct alignas(8) HashMap { uint8_t b[0x30]{}; };
struct alignas(8) TypeRegistry { uint8_t b[0x40]{}; };
struct alignas(8) Heap { uint8_t b[0x4e8]{}; };  //312cc30;backend and platform state are retained
struct alignas(8) LinearHeap {uint8_t b[0x48]{};};  //3131670;permanent header, not the TLSF Heap layout
struct LinearHeapState {
    const uint64_t& pageSize;const uint64_t& largePageSize;const char* unknownName;  //837c948/837c938, actual platform sizes
};
struct LinearHeapEnv {
    virtual ~LinearHeapEnv()=default;
    [[noreturn]] virtual void DivisionFault()=0;  //3131a5a when selected page size is0
    virtual bool Commit(void* address,uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name)=0;  //3133f50
    virtual void AllocationFailure(void* callback,LinearHeap&,const char* name,uint64_t requested)=0;  //heap+40
    virtual void LogExhausted(const char* heapName)=0;  //307e3b0, actual837c7a8 diagnostic
};
struct LinearHeapBackingEnv : LinearHeapEnv {
    virtual void* Reserve(uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name)=0;  //31341e0
    virtual bool Decommit(void* address,uint64_t pageSize,uint64_t pages,const char* name)=0;  //3134020
    virtual void Release(void* address,uint64_t pageSize,const char* name)=0;  //3134190
};
struct PageMemoryEnv {
    virtual ~PageMemoryEnv()=default;
    virtual void* AllocateVirtual(void* address,uint64_t bytes,uint32_t allocationType,uint32_t protection)=0;  //IAT529a4b0
    virtual int32_t FreeVirtual(void* address,uint64_t bytes,uint32_t freeType)=0;  //IAT529a4a0
    virtual uint32_t LastError()=0;  //IAT529a7b8, only after native failure
    virtual void ReserveFailure(uint32_t bytes,const char* name,uint32_t error)=0;  //307e3b0/837c950
    virtual void DecommitFailure(void* address,uint32_t bytes,uint32_t error)=0;  //307e3b0/837c9d8
    virtual void ReleaseFailure(void* address,uint32_t error)=0;  //307e3b0/837c998
};
void* ReserveMemoryPages(uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name,PageMemoryEnv&);  //31341e0
bool CommitMemoryPages(void* address,uint64_t pageSize,uint64_t pages,uint32_t flags,PageMemoryEnv&);  //3133f50, exact returned-address equality
bool DecommitMemoryPages(void* address,uint64_t pageSize,uint64_t pages,PageMemoryEnv&);  //3134020, name argument unused
bool ReleaseMemoryPages(void* address,PageMemoryEnv&);  //3134190, page/name arguments unused
void* AllocateMemoryPages(uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name,PageMemoryEnv&);  //3133e00; reserve/commit, release on failed commit
struct HeapPageEnv : PageMemoryEnv {
    [[noreturn]] virtual void DivisionFault()=0;  //312bfde when selected native page size is0
};
bool AllocateHeapBacking(uint32_t flags,void*& memory,uint64_t& bytes,uint64_t requested,const char* name,
                         const LinearHeapState&,HeapPageEnv&);  //312bfa0; heap argument unused, outputs written only on success
bool FreeHeapBacking(uint32_t flags,void* memory,const LinearHeapState&,PageMemoryEnv&);  //312c3e0→3134090; same release body as3134190
struct HeapState {
    const uint8_t* const* types;const uint32_t& limitedMode;  //837c688/a019448;live native providers
};
uint64_t MemoryBudget(const void* configuredArray,const char* name);  //30f7cc0;actual c1c4858 array/count, row32 hash+c/bytes+10
struct HeapEnv {
    virtual ~HeapEnv() = default;
    virtual uint64_t Reserve(void* callback,void* parent) = 0;  //backend+48
    virtual void CriticalSection(void* section,uint32_t spin,const char* name,bool tracked) = 0;  //3083310
    virtual uint32_t ThreadId() = 0;  //30836f0;actual platform identity
    virtual bool Initialize(void* callback,Heap&,void* memory,uint64_t bytes,uint32_t flags,
                            uint64_t reserve,uint64_t alignment) = 0;  //backend vf0
    virtual void Snapshot(void* callback,Heap&,std::span<uint8_t,72> out) = 0;  //backend+58
};
struct ConfiguredHeapEnv : HeapEnv {
    virtual uint64_t Budget(const char* name)=0;  //30f7cc0;actual initialized MemoryConfig
    virtual void* AllocateBookkeeping(void* callback,uint64_t bytes,uint32_t alignment,const char* name)=0;
    virtual bool InitializeBookkeeping(void* callback,Heap&,void* memory,uint64_t bytes,
                                      void* bookkeeping,uint64_t reserve,uint64_t alignment)=0;  //backend vf0 full-width R9
    virtual void InitializePool(void* pool,uint64_t bytes,const uint16_t* sizes,int64_t count,
                                uint32_t exponent,const char* name,uint32_t flags)=0;  //31323b0 actual pool/platform services
};
bool InitializeHeapWithBookkeeping(Heap&,void* memory,uint64_t bytes,void* bookkeeping,uint64_t reserve,
                                   const char* name,uint32_t flags,uint64_t alignment,int32_t mode,
                                   const HeapState&,ConfiguredHeapEnv&);  //312d3b0, shared header/backend/snapshot path
bool InitializeConfiguredHeap(Heap&,const char* name,const void* config,void* pool,Heap* tracking,
                              void* allocator,const void* percentage,const uint64_t& largePageBytes,
                              const HeapState&,ConfiguredHeapEnv&);  //312c7b0;actual config readable through+53
struct ArenaEnv {
    virtual ~ArenaEnv() = default;
    virtual void Diagnostic(const char* format,uint64_t first,uint64_t second) = 0;  //741160
};
struct HeapBackingEnv : ArenaEnv {
    virtual bool Backing(Heap&,uint32_t flags,void*& memory,uint64_t& bytes,
                         uint64_t requested,const char* name) = 0;  //312bfa0;actual page/platform provider
    virtual void FreeBacking(uint32_t flags,void* memory) = 0;  //312c3e0
};
struct HeapAllocationState {uint8_t& failed;const char* unknownName;};  //c1b1290/[UNKNOWN] metadata
struct HeapAllocationEnv {
    virtual ~HeapAllocationEnv() = default;
    virtual void Lock(void* section) = 0;  //3083150;actual recursive platform critical section
    virtual void Unlock(void* section) = 0;  //3083340
    virtual void* BackendAllocate(void* callback,Heap&,uint64_t bytes,const char* name,uint64_t alignment) = 0;
    virtual void BackendFree(void* callback,Heap&,void* allocation) = 0;
    virtual uint64_t BackendSize(void* callback,Heap&,void* allocation) = 0;
    virtual bool BackendContains(void* callback,Heap&,void* allocation) = 0;
    virtual void* PoolAllocate(void* pool,uint64_t bytes) = 0;  //3132850
    virtual bool PoolFree(void* pool,void* allocation) = 0;  //31329a0
    virtual uint64_t PoolSize(void* pool,void* allocation) = 0;  //31322f0
    virtual uint32_t Random() = 0;  //307ec20
    virtual void Pattern(void* allocation,uint64_t bytes) = 0;  //3133850
    virtual void Failure(Heap&,uint32_t flags) = 0;  //312c060
};
struct HeapReallocationEnv : HeapAllocationEnv {
    virtual void* BackendReallocate(void* callback,Heap&,void* allocation,uint64_t bytes,
                                    const char* name,uint64_t alignment)=0;  //backend+28; actual required provider
};
struct Errors {
    virtual ~Errors() = default;
    [[noreturn]] virtual void Fatal(Reader&, const char* message) = 0;  // 3151b60
    [[noreturn]] virtual void DivisionFault(Reader&) = 0;  //314f240 DIV/IDIV exception
};
struct ParseFailure {};  //3151b60 diagnostic provider throws after reporting;3153f00 catches only this failure
using ParseCallback=void(*)(Reader&,void*);
struct SelectorEnv : Errors {
    virtual void* StructType(uint32_t hash) = 0;  //30bc390; actual initialized DDL registry
    virtual void Warning(Reader&,const char* format,uint32_t length,const char* name) = 0;  //314fc00
    [[noreturn]] virtual void FatalName(Reader&,const char* format,uint32_t length,const char* name) = 0;
};
struct MapEnv : Errors {
    virtual void* Allocate(void* heap,uint64_t bytes,const char* name,uint32_t alignment) = 0;  //312bd60
    virtual void Free(void* heap,void* allocation) = 0;  //312c2f0
};
struct AssetSettingsEnv : MapEnv {
    virtual void* DefaultContext()=0;  //30a47d0;actual platform/thread-backed settings context
};
struct StructArrayEnv : MapEnv {
    virtual void* Reallocate(void* context,uint64_t bytes,const char* name,uint32_t alignment,void* old)=0;  //312d1a0
    virtual void Construct(void* callback,void* object)=0;  //actual DDL+c8 identity, never a callable installed VA
    virtual void Copy(void* callback,void* object,const void* source)=0;  //actual DDL+d0
};
void ReserveStructArray(void* array,uint32_t count,uint32_t* capacity,uint32_t stride,uint32_t requested,
                        void* metadata,void* context,StructArrayEnv&);  //30c1450;owned reallocation vs borrowed row copy
uint32_t AppendStructArray(void* array,uint32_t* count,uint32_t* capacity,uint32_t stride,
                           void* metadata,void* context,StructArrayEnv&);  //30c1280;zero new row then increment live count
struct SystemState {
    uint8_t& initialized;void* heap;void* memory;
    int32_t& containerCount;Container*& containers;ContainerEntry*& table;
    int32_t& profileCount;uint32_t* profiles;
};
enum class SortKey { Container,Profile };
struct SystemEnv {
    virtual ~SystemEnv() = default;
    virtual void HeapInitialize(void* heap,void* memory,uint64_t bytes,const char* name,
                                uint32_t flags,uint64_t alignment,void* parent,uint32_t options) = 0;  //312cc30
    virtual void* Allocate(void* heap,uint64_t bytes,const char* name,uint32_t alignment) = 0;  //312bd60
    virtual void Sort(void* data,int64_t count,uint64_t stride,SortKey) = 0;  //3080580;3153fe0/3153ff0
    virtual void Initialize(void* callback,void* object,void* heap) = 0;  //DDL+100
    virtual void Reset(void* callback,void* object) = 0;  //DDL+d8
};
struct StatementEnv : MapEnv {
    virtual bool IsProfileActive(const char* name,uint32_t length) = 0;  //3154650
    virtual int32_t SelectExpression(Reader&) = 0;  //3152290; number of pushed selectors
    virtual void Assignment(Reader&) = 0;  //31525b0
    virtual void* AllocateAlias(void* heap,uint64_t bytes,uint32_t alignment,uint32_t options) = 0;  //3131670
};
struct ExpressionEnv : SelectorEnv {
    virtual void Index(Reader&,const Token&) = 0;  //3152fe0; named array selector
    virtual void* Insert(HashMap&,uint32_t hash,Reader&) = 0;  //3093350
    [[noreturn]] virtual void ExpectedToken(Reader&,uint32_t kind) = 0;  //3151c00
};
struct IndexEnv : SelectorEnv {
    [[noreturn]] virtual void ExpectedToken(Reader&,uint32_t kind) = 0;  //3151c00
    virtual void* StructContext(void* object,void* metadata) = 0;  //30bc7d0
    virtual uint32_t Append(void* array,uint32_t* count,uint32_t* capacity,uint32_t stride,
                            void* metadata,void* context) = 0;  //30c1280
    virtual void Construct(void* callback,void* object) = 0;  //DDL+c8
    virtual void Initialize(void* callback,void* object,void* context) = 0;  //DDL+100
    virtual void String(void* field,const char* text,uint32_t length,uint32_t hash,
                        void* context,bool raw) = 0;  //30c9440;3153ed0/raw or3153f40/escaped copy
};
struct ContextState {
    const uint8_t* const& entries;const uint64_t* const& threadIds;
    const int32_t& count;void* const& fallback;  //c14df68/70/7c/80;entry stridef8,context+f0
};
struct ContextEnv {
    virtual ~ContextEnv() = default;
    virtual uint32_t ThreadId() = 0;  //30836f0;actual platform thread identity
};
struct ContextLifecycleState {
    const uint32_t& capacity;const uint64_t& pageBytes;const uint8_t& createFallback;
    const uint64_t& fallbackBytes;void* const& parent;  //c1c47f4/837c948/c1c47f8/837c930/c1c4800
    uint8_t*& entries;uint64_t*& threadIds;uint32_t& spin;int32_t& count;
    void*& fallback;uint8_t& owned;Heap& defaultHeap;int32_t& staticGuard;
    void* sharedContext;const void* linearType;const void* heapType;void* destructor;
    //c14df68..88/c14dfb0/c14e498/c14df98; actual initialized DDL metadata and storage.
};
struct ContextLifecycleEnv {
    virtual ~ContextLifecycleEnv() = default;
    [[noreturn]] virtual void DivisionFault() = 0;  //30a40e6;native unsigned DIV
    virtual void* AllocatePages(uint64_t pageBytes,uint64_t pages,uint32_t flags,const char* name) = 0;  //3133e00
    virtual void FreePages(void* allocation,uint64_t pageBytes,const char* name) = 0;  //3134090
    virtual int32_t ThreadEpoch() = 0;  //actual TLS[c349cf0]+160,only on static fallback path
    virtual void BeginStatic(int32_t& guard) = 0;  //50673c8
    virtual void EndStatic(int32_t& guard) = 0;  //506735c
    virtual void RegisterDestructor(void* callback) = 0;  //50678b8
    virtual void ConstructHeap(Heap&) = 0;  //312bc80
    virtual void ConfigureHeap(Heap&,uint64_t bytes,const char* name,uint32_t flags,
                               uint64_t alignment,void* parent,int32_t mode) = 0;  //312cb60
    virtual void DestroyHeap(void* heap) = 0;  //312c1b0
};
struct BootstrapState {
    const uint8_t& enabled;const uint8_t& initialized;int32_t& profileCount;uint32_t* profiles;
    uint8_t& complete;  //a022340/c1b3d58/c1c3f78/c1c3f80/c1b10a4
};
struct BootstrapEnv {
    virtual ~BootstrapEnv() = default;
    virtual uint32_t ModuleFilename(void* module,std::span<char,256> out) = 0;  //IAT529a530 GetModuleFileNameA
    virtual int32_t LowerCase(int32_t byte) = 0;  //3081050;actual locale-aware UCRT tolower
    virtual void InitializeSystem() = 0;  //31543f0;registered heap/table/type callbacks
    virtual int32_t LoadBuffer(const char* text,uint64_t bytes,const char* name,void* map,
                                void* heap,uint8_t mode,void* context) = 0;  //3154060
};
struct NameAssignmentEnv : Errors {
    [[noreturn]] virtual void ExpectedToken(Reader&,uint32_t kind) = 0;  //3151c00
    [[noreturn]] virtual void FatalName(Reader&,const char* format,uint32_t length,const char* name) = 0;
};
struct StringAssignmentEnv : NameAssignmentEnv {
    virtual void* StructContext(void* object,void* metadata) = 0;  //30bc7d0;actual parent context
    [[noreturn]] virtual void StringArgumentError(Reader&,int32_t index,int32_t count) = 0;
    virtual void StringField(void* field,const char* text,uint32_t length,uint32_t hash,
                             void* context,bool raw) = 0;  //30c9440
    virtual uint64_t AssetHash(const char* text) = 0;  //3075160;actual installed asset identity
    virtual void AssetField(void* field,const char* text,uint32_t bytes,uint64_t hash,void* context) = 0;  //30c8730
};
struct ArrayEnv : StringAssignmentEnv {
    virtual void ResetArray(uint8_t type,void* storage,uint32_t* count,void* context) = 0;  //315060b..3150732;context only for string type10
    virtual void ClearStrings(void* storage,uint32_t count,void* context) = 0;  //30c4910
    virtual uint32_t AppendArray(uint8_t type,void* array,uint32_t* count,uint32_t* capacity,void* context) = 0;  //3150b00..3150bab
    virtual void ArrayWarning(Reader&,const char* format,uint64_t first,uint64_t second) = 0;  //314fc00
    [[noreturn]] virtual void ArrayArgumentError(Reader&,int32_t index,const char* alias,int32_t count) = 0;
    [[noreturn]] virtual void ArrayRangeError(Reader&,uint64_t value,uint8_t type) = 0;
    [[noreturn]] virtual void ArrayLiteralError(Reader&,uint32_t kind) = 0;
};
struct AssignmentEnv : StringAssignmentEnv {
    [[noreturn]] virtual void ExpectedToken(Reader&,uint32_t kind) = 0;  //3151c00
    [[noreturn]] virtual void ArgumentError(Reader&,int32_t index,const char* alias,int32_t count) = 0;
    [[noreturn]] virtual void UnexpectedArrayToken(Reader&,uint32_t kind) = 0;
    virtual void String(Reader&,uint32_t operation,const Token&);  //31511a0;native default
    virtual void SelectName(Reader&,uint32_t operation,const char* name,uint32_t length);  //3150f70;native default
    virtual void Array(Reader&,uint32_t operation) = 0;  //3150510
};
//Canonical parser composition. Tables belong to the initialized registry; storage/DDL/diagnostics remain required.
struct ParserEnv : StatementEnv,ExpressionEnv,AssignmentEnv,IndexEnv {
    ParserEnv(const int32_t& containerCount,const ContainerEntry* const& table,
              const int32_t& profileCount,const uint32_t* profiles)
        :containerCount_(containerCount),table_(table),profileCount_(profileCount),profiles_(profiles) {}
    bool IsProfileActive(const char*,uint32_t) override;
    int32_t SelectExpression(Reader&) override;
    void Assignment(Reader&) override;
    void Index(Reader&,const Token&) override;
    void* Insert(HashMap&,uint32_t,Reader&) override;
    void String(void* field,const char* text,uint32_t length,uint32_t hash,void* context,bool raw) override;
private:
    const int32_t& containerCount_;const ContainerEntry* const& table_;
    const int32_t& profileCount_;const uint32_t* profiles_;
};

void DecodeEmbedded(std::span<uint8_t> text, std::array<uint8_t,32>& key);  // 322e077..322e0d0
uint32_t ProfileHash(const char* name, uint32_t length);  // 3154650 prefix
uint32_t NameHash(const char* name,uint32_t length);  //307b020; case-sensitive, signed length gate
uint32_t NameHash(const char* name);  //307b620; case-sensitive NUL-terminated container name
uint32_t TokenHash(const Token&);  //314f8c0; raw or escaped string CRC
bool ProfileActive(const char* name, uint32_t length, std::span<const uint32_t> sortedProfiles);
void AddProfile(const char* name, uint8_t enabled, uint8_t initialized, int32_t& count, uint32_t* hashes);  //3154000
void RegisterContainer(Container*,uint8_t enabled,uint8_t initialized,int32_t& count,Container*& head);  //3154750
Binding* FindContainer(Binding* out, uint32_t hash, const int32_t& count,
                       const ContainerEntry* const& table);  //31546e0; retained/aliased globals
bool InitializeReader(Reader&, const char* text, uint64_t bytes, const char* filename,
                      uint8_t mode, void* context);  //31514a0, including first314ff30
bool NextToken(Reader&, void* token);  // 314ff30; token can alias reader+118
bool ReadNumber(Reader&, void* token);  // 31516f0
bool ReadString(Reader&, void* token, uint32_t mode);  // 31518f0
void RestartStringInput(Reader&);  //3153b80;actual C-locale whitespace/line count
InputState* SubstituteInput(Reader&,InputState&,const char* text,int32_t length);  //3153d40
bool ReadUnit(Reader&, void* value);  // 314f7a0; optional value+10 uint64, aliasing allowed
bool ReadFilter(Reader&, std::span<const uint32_t> sortedProfiles, Errors&);  // 31521f0
void SkipFilters(Reader&,Errors&);  //3153af0; inactive/alias statement prefix
SceneSettings* ConstructSceneSettings(SceneSettings&);  //2ff7490; zeros full type
bool ResetSceneSettings(SceneSettings&);  //2ff7460; native defaults preserve tail padding
EngineSettings* ConstructEngineSettings(EngineSettings&);  //2fdae50;strings/LightBar/context only
void ClearEngineSettings(EngineSettings&,AssetSettingsEnv&);  //2fdc620;five canonical scalar strings
void DefaultEngineSettings(EngineSettings&,const EngineSettingsDefaults&,AssetSettingsEnv&);  //2fdce20
bool ResetEngineSettings(EngineSettings&,const EngineSettingsDefaults&,AssetSettingsEnv&);  //2fdc8e0
bool InitializeEngineSettings(EngineSettings&,void* context,const EngineSettingsDefaults&,AssetSettingsEnv&);  //2fdaf70
EngineAmortizationSettings* ConstructEngineAmortizationSettings(EngineAmortizationSettings&);  //2fda7a0
bool ResetEngineAmortizationSettings(EngineAmortizationSettings&);  //2fda660 (DDL+d8; no +100 initializer)
PhysicsSettings* ConstructPhysicsSettings(PhysicsSettings&);  //2fea4e0
bool ResetPhysicsSettings(PhysicsSettings&);  //2fea5e0 (DDL+d8) -> 2feae10(0, object); no +100 initializer
EngineDebugSettings* ConstructEngineDebugSettings(EngineDebugSettings&);  //2fdac90 (static 291bd0 is the same)
//30c8730: scalar file set {text+0 owned by the context heap, length+8, hash+c}; 30986a0 releases the old text.
void SetFileSet(void* field,const char* text,uint32_t length,uint64_t hash,void* context,AssetSettingsEnv&);
bool InitializeEngineDebugSettings(EngineDebugSettings&,void* heap,AssetSettingsEnv&);  //2fdafb0 -> 2fdc7f0 -> 2fdda10
RenderSettings* ConstructRenderSettings(RenderSettings&);  //2fece80; masks/title/context only
void ClearRenderSettings(RenderSettings&,AssetSettingsEnv&);  //2fed0f0
void DefaultRenderSettings(RenderSettings&,const RenderSettingsDefaults&,AssetSettingsEnv&);  //2ff3760
bool ResetRenderSettings(RenderSettings&,const RenderSettingsDefaults&,AssetSettingsEnv&);  //2ff2370
bool InitializeRenderSettings(RenderSettings&,void* context,const RenderSettingsDefaults&,AssetSettingsEnv&);  //2fedbe0
AssetTypeSettings* ConstructAssetTypeSettings(AssetTypeSettings&);  //2fdfe30
bool ResetAssetTypeSettings(AssetTypeSettings&);  //2fdfd30;padding retained
void DefaultAssetTypeField(AssetTypeSettings&,int32_t index);  //2fdfd10
AssetManagerSettings* ConstructAssetManagerSettings(AssetManagerSettings&);  //2fdfe50;only strings/context zeroed
bool ResetAssetManagerSettings(AssetManagerSettings&,AssetSettingsEnv&);  //2fe0880
bool InitializeAssetManagerSettings(AssetManagerSettings&,void* context,AssetSettingsEnv&);  //2fdfe80
HeapTemplate* ConstructHeapTemplate(HeapTemplate&);  //3169c50; partial native constructor
void ClearHeapTemplate(HeapTemplate&,AssetSettingsEnv&);  //316a080; actual name lifetime
bool ResetHeapTemplate(HeapTemplate&,AssetSettingsEnv&);  //316a0b0; preserves padding+54
bool InitializeHeapTemplate(HeapTemplate&,void* context,AssetSettingsEnv&);  //316a380
EngineAllocatorSettings* ConstructEngineAllocatorSettings(EngineAllocatorSettings&);  //2fdb0c0
bool ResetEngineAllocatorSettings(EngineAllocatorSettings&,AssetSettingsEnv&);  //2fdc6d0; ordered native child defaults
bool InitializeEngineAllocatorSettings(EngineAllocatorSettings&,void* context,AssetSettingsEnv&);  //2fdbd80
AllocationLimit* ConstructAllocationLimit(AllocationLimit&);  //316aa60
bool ResetAllocationLimit(AllocationLimit&,AssetSettingsEnv&);  //316a5b0; cached selected context
void InitializeAllocationLimit(AllocationLimit&,void* context,AssetSettingsEnv&);  //316ac20;native result unspecified
SystemMemorySettings* ConstructSystemMemorySettings(SystemMemorySettings&);  //316aa90
void ClearSystemMemorySettings(SystemMemorySettings&,AssetSettingsEnv&);  //316cab0; borrowed arrays retain storage/capacity
bool ResetSystemMemorySettings(SystemMemorySettings&,AssetSettingsEnv&);  //316d040
bool InitializeSystemMemorySettings(SystemMemorySettings&,void* context,AssetSettingsEnv&);  //316aca0
void AssignInteger(Reader&, uint32_t operation, uint64_t value, Errors&);  //314f240; current typed selector
void AssignDouble(Reader&, uint32_t operation, double value, Errors&);  //314ec70
int32_t FindSelectValue(const void* metadata,uint32_t hash);  //30bcfd0;first matching enum index
bool FindBitMask(const void* metadata,uint32_t hash,uint32_t* out);  //30bc9a0;write only on match
void AssignName(Reader&,uint32_t operation,const char* name,uint32_t length,NameAssignmentEnv&);  //3150f70
char* CopyString(char* destination,const char* source,uint64_t bytes,bool raw);  //3153ed0/3153f40
void AssignString(Reader&,uint32_t operation,const Token&,StringAssignmentEnv&);  //31511a0
void SetArrayElement(void* array,int32_t index,const Token&,uint8_t type,void* context,
                     StringAssignmentEnv&);  //314f9c0;unsupported token/type pairs preserve storage
void AssignArray(Reader&,uint32_t operation,ArrayEnv&);  //3150510;actual selected array required
void ClearString(void* field,void* heap,MapEnv&);  //30986a0;owned vs high-bit borrowed pointer
void ClearScalarString(void* field,void* heap,MapEnv&);  //30c9170;clear then zero full16-byte record
void SetString(void* field,const char* text,uint32_t length,uint32_t hash,
               void* heap,bool raw,MapEnv&);  //30c9440;clear then allocate/copy in native order
//312cc30;memory==nullptr also implements312cb60→312d3b0 without duplicating its constructor.
bool InitializeHeap(Heap&,void* memory,uint64_t bytes,const char* name,uint32_t flags,
                    uint64_t alignment,void* parent,int32_t mode,const HeapState&,HeapEnv&);  //312cc30
void* InitializeArena(void* memory,uint64_t bytes,ArenaEnv&);  //3136100;actual mode1 TLSF storage
void* AllocateArena(void* arena,uint64_t alignment,uint64_t bytes);  //3136430
void FreeArena(void* arena,void* allocation);  //3136300
uint64_t ArenaSize(const void* allocation);  //3135cd0
bool InitializeTlsfHeap(Heap&,void* memory,uint64_t bytes,HeapBackingEnv&);  //31310e0
void ResetTlsfHeap(Heap&,ArenaEnv&);  //31311e0
void DestroyTlsfHeap(Heap&,HeapBackingEnv&);  //3131190;arena destroy31362f0 is empty
void SnapshotTlsfHeap(Heap&,std::span<uint8_t,72> out);  //3131320;ordered/aliased partial writes
void RecordHeapAllocation(Heap&,void* allocation,uint64_t bytes,bool skipCount);  //312c720
void RecordHeapFree(Heap&,uint64_t bytes);  //312c170
void* AllocateTlsfHeap(Heap&,uint64_t bytes,uint64_t alignment);  //3131210
void FreeTlsfHeap(Heap&,void* allocation);  //3131260
bool ContainsTlsfHeap(Heap&,void* allocation);  //31312a0;unsigned range,wrapped end
bool CommitLinearHeap(LinearHeap&,uint64_t requested,const LinearHeapState&,LinearHeapEnv&);  //3131a10;live committed-count add after provider
bool InitializeLinearHeap(LinearHeap&,uint64_t reserveBytes,uint64_t initialBytes,uint64_t commitBytes,
                          uint64_t alignment,const char* name,void* log,int32_t logCount,uint8_t largePages,
                          const LinearHeapState&,LinearHeapBackingEnv&);  //3131ab0;actual backing providers required
void DestroyLinearHeap(LinearHeap&,const LinearHeapState&,LinearHeapBackingEnv&);  //3131960;partial header clear after live release
void* AllocateLinearHeap(LinearHeap&,uint64_t bytes,uint64_t alignment,const char* name,
                         const LinearHeapState&,LinearHeapEnv&);  //3131670;2af4460 permanent allocation parent
void* AllocateHeap(Heap&,uint64_t bytes,const char* name,uint64_t alignment,
                    const HeapAllocationState&,HeapAllocationEnv&);  //312bd60
void* ReallocateHeap(Heap&,uint64_t bytes,const char* name,uint64_t alignment,void* allocation,
                      const HeapAllocationState&,HeapReallocationEnv&);  //312d1a0; cached backend/child and signed copy-count selection
void FreeHeap(Heap&,void* allocation,HeapAllocationEnv&);  //312c2f0
uint64_t HeapAllocationSize(Heap&,void* allocation,HeapAllocationEnv&);  //312c640
bool HeapContains(Heap&,void* allocation,HeapAllocationEnv&);  //312ce60
void ParseAssignment(Reader&,AssignmentEnv&);  //31525b0;literal/argument routing and retained parser restoration
int32_t FieldIndex(const void* metadata,uint32_t hash);  //30bd000
void* FieldAddress(const void* metadata,uint32_t index,void* object);  //30bcac0
void* LookupStruct(const void* registry,uint32_t hash,Reader&,Errors&);  //30bc390 ->3093b20; actual initialized registry
void* FindMap(const HashMap&,uint32_t hash,Reader&,Errors&);  //3093b20; matching row, not its contents
HashMap* ConstructMap(HashMap&);  //3093290; retained bytes preserved
bool SetupMap(HashMap&,void* storage,uint64_t bytes,uint64_t stride,Reader&,Errors&);  //3095330
int32_t MapSlot(const HashMap&,uint32_t hash,Reader&,Errors&);  //3093cf0; first matching or empty slot
void* InsertMap(HashMap&,uint32_t hash,Reader&,MapEnv&);  //3093350; retained allocation/growth
void RegisterStruct(TypeRegistry&,void* storage,void* metadata,Reader&,MapEnv&);  //30bc4c0; native0x4b000 storage
void InitializeSystem(SystemState&,SystemEnv&);  //31543f0;actual heap/table/profiles/default callbacks
void SortHashes(void* data,int64_t count,SortKey);  //3080580/307f6a0;native4/16-byte hash comparator
void ParseStatement(Reader&,StatementEnv&);  //3151dc0; filters, scope unwind and alias registration
void ParseAll(Reader&,StatementEnv&);  //314ec40; until actual EOF token
bool RunParser(ParseCallback,Reader&,void*);  //3153f00;preserve partial state and native failure FP control
bool ParseBuffer(Reader&,void* map,void* heap,StatementEnv&);  //3151c30;bind actual alias map/heap before parsing
int32_t LoadBuffer(const char* text,uint64_t bytes,const char* filename,void* map,void* heap,
                    uint8_t mode,void* context,StatementEnv&);  //3154060;0 success/1 failure
void Select(Reader&,const char* name,uint32_t length,const int32_t& containerCount,
            const ContainerEntry* const& table,SelectorEnv&);  //3153360
int32_t SelectExpression(Reader&,const int32_t& containerCount,
                         const ContainerEntry* const& table,ExpressionEnv&);  //3152290
void SelectNamedIndex(Reader&,const Token& name,IndexEnv&);  //3152fe0
void* DefaultContext(const ContextState&,ContextEnv&);  //30a47d0 ->308e490
void* StructContext(void* object,const void* metadata,const ContextState&,ContextEnv&);  //30bc7d0
void InitializeContexts(void* const* fallback,ContextLifecycleState&,ContextLifecycleEnv&);  //30a40a0
void DestroyContexts(ContextLifecycleState&,ContextLifecycleEnv&);  //30a44e0
void Bootstrap(const char* const* profiles,int32_t count,const char* text,uint64_t bytes,
                BootstrapState&,BootstrapEnv&);  //30f7ef0;native module/profile/bootstrap order
void BootstrapEmbedded(std::span<uint8_t,0x16481> text,std::array<uint8_t,32>& key,
                        const char* profile,BootstrapState&,BootstrapEnv&);  //322e066..322e0ea
}  // namespace msm2::settings
