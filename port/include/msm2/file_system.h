// MSM2 FileSystem startup 2a418d0 and its ArchiveFileSystem (vtable 5d34f20): command ring, heaps, archive TOC.
// State lives in native-layout images of the original .data ranges; every OS, heap and IO-system call is a
// service. Threads, events and the StreamingFileSystem/DirectStorage layer (2a45a70, 3226xxx) are services.
#pragma once
#include <cstdint>
#include <initializer_list>
#include "msm2/archive_lookup.h"
#include "msm2/asset_io.h"
#include "msm2/ring.h"
#include "msm2/settings.h"

namespace msm2::fs {
// .data bb8ee98..bb8ef80: command ring+0 (0x68), s_FileCS+0x68, s_FileCV+0x98, worker+0xb8, ready+0xc0,
// request sequence+0xc4, dx_scrnrdr AssetId+0xc8, loose-read queue+0xd8, busy count+0xe0.
struct alignas(16) FileSystemData { uint8_t b[0xe8]{}; };
// .data 9f0d860..9f0d958: worker bucket+0, TOC path override+8, "FileSystem" LinearHeap+0x60 (failure callback
// +0xa0), "FileSystemDebug" LinearHeap+0xb0 (failure callback +0xf0).
struct alignas(16) FileSystemHeaps { uint8_t b[0xf8]{}; };
// .data bd0ef80..bd0f0a0 StreamingFileSystem: dx_scrnrdr AssetId+0, load callback+0x68, its context+0x70, IO
// system+0x78, s_CS+0x80, submitted versions+0xb0[4], queues+0xd0[4] (Immediate/High/Normal/Low), version label
// objects+0xf0[4], s_FileIds+0x110, file count+0x118.
struct alignas(16) StreamingData { uint8_t b[0x120]{}; };
// .data c149d60..c149de8: version labels by index (value>>60), c149dc0 registration byte.
struct alignas(16) VersionLabels { uint8_t b[0x88]{}; };
constexpr uint32_t kFileSystemDataRva=0xbb8ee98,kFileSystemHeapsRva=0x9f0d860,kStreamingRva=0xbd0ef80,kLabelsRva=0xc149d60;
constexpr uint32_t kArchiveFileSystemBytes=0x560;

// 3082180: copy `first`, then append each later piece, every step bounded by `capacity`; returns the length.
uint64_t ConcatenateBounded(char* destination,uint64_t capacity,const char* first,
                            std::initializer_list<const char*> rest);
uint64_t AppendBounded(char* destination,uint64_t capacity,const char* source);  //30820f0
uint64_t NormalizePath(char* path);  //30cf7b0: '/' becomes '\\', repeated separators collapse after the second byte
void ParentPath(const char* path,char* destination,uint64_t capacity);  //30d0b20
bool IsAbsolutePath(const char* path);  //30cf520: "X:" or "\\\\" prefix
// 3131c90: a LinearHeap over caller memory; the failure callback field +0x40 is left as it was.
void InitializeLinearHeapMemory(settings::LinearHeap&,void* memory,uint64_t bytes,uint64_t alignment,
                                const char* name,void* log,int32_t logCount);
// 2a40b50: section pointers of the parsed archive TOC (0x58 bytes at ArchiveFileSystem+0x18).
bool ParseArchiveToc(void* toc,const void* dat1);


// The IO system 3226xxx (Nixxes' DirectStorage layer) and the OS calls StreamingFileSystem makes.
struct StreamingServices : ring::Services {
    struct Queue {uint32_t capacity,stagingBytes;const char* name;};  // 5d35380..5d353b0
    virtual void* CreateSystem()=0;  //3226570
    virtual void SetErrorCallback(uint64_t callback,uint8_t enable,void* context)=0;  //32266e0 -> 32264a0
    virtual void* CreateQueue(void* system,const Queue&)=0;  //3226580
    virtual uint32_t OpenIoFile(void* system,const char* utf8Path)=0;  //3226630; 0 on failure
    virtual uint64_t IoFileBytes(void* system,uint32_t file)=0;  //32265e0
    // 32265a0 kind 0 (raw) / kind 1 (compressed): bytes of `file` at `offset` into memory; status may be null.
    virtual uint64_t ReadMemory(void* queue,void* destination,uint32_t file,uint32_t offset,uint32_t bytes,
                                uint32_t* status,uint8_t compressed)=0;
    virtual uint64_t ReadObject(void* queue,void* destination,uint32_t value,const void* descriptor,uint32_t file,
                                uint32_t offset,uint32_t bytes,uint32_t* status)=0;  //32265b0 kind 2 / 32265c0 kind 3 (descriptor null)
    virtual uint64_t Signal(void* queue,void* event,void* destination,uint64_t value)=0;  //32265d0
    virtual void Submit(void* queue)=0;  //3226710
    virtual uint32_t WaitAny(void* const* events,uint32_t milliseconds)=0;  //WaitForMultipleObjects(4,events,0,ms)
    virtual void* AllocatePermanent(uint64_t bytes,uint32_t alignment,const char* name)=0;  //2af4460
    virtual void* AllocateObject(uint64_t bytes)=0;  //30f7460
    virtual void LabelFailure()=0;  //307e3b0 "[StreamingFileSystem] Could not allocate the completed version label."
};
// 2a45a70 StreamingFileSystem init for `files` archives. Labels 3..6 track the four queues.
bool InitializeStreaming(StreamingData&,VersionLabels&,uint32_t files,uint64_t imageBase,StreamingServices&);
void RegisterVersionLabel(VersionLabels&,uint64_t* label);  //307e700
bool OpenStreamingFile(StreamingData&,int32_t index,const char* path,StreamingServices&);  //2a45c00 (+30d0940)
// 2a45e70: `count` 0x48-byte read records on queue `priority`, then signals its label (and, when `events` is
// the four-event block worker+0x308, that bucket's event and completion slot). Writes the batch version.
uint64_t* EnqueueReads(uint64_t* version,uint32_t count,const void* records,uint8_t* events,uint8_t priority,
                       StreamingData&,const VersionLabels&,StreamingServices&);
void SubmitReads(const StreamingData&,StreamingServices&);  //2a45990
// 2a46240: 0 event (version/bucket written), 1 timeout, 3 failure. timeout in microseconds, 0 waits forever.
uint32_t WaitReads(uint8_t* events,uint64_t* version,uint8_t* bucket,uint32_t timeout,StreamingServices&);

struct FileSystemServices : StreamingServices,actor::LoadJobLockServices,assets::ArchiveLookupServices {
    // Platform: the module directory (30d3ef0, c19d980) and files (30d2b90/30d36e0/30d3240/30d3510/30d1290/30d2150).
    virtual const char* ModuleDirectory()=0;
    virtual int64_t OpenFile(const char* path)=0;  // -1 on failure
    virtual int64_t FileSize(int64_t file)=0;
    virtual void ReadFile(int64_t file,void* destination,uint32_t bytes)=0;
    virtual void SeekFile(int64_t file,int64_t offset)=0;
    virtual void CloseFile(int64_t file)=0;
    virtual bool FileExists(const char* path)=0;
    // Memory: 3131ab0 (result unused by 2a418d0), 3131670, main heap 3133fb0.
    virtual void InitializeHeap(settings::LinearHeap&,uint64_t reserve,uint64_t initial,uint64_t commit,
                                uint64_t alignment,const char* name,uint8_t largePages)=0;
    virtual void* AllocateHeap(settings::LinearHeap&,uint64_t bytes,uint64_t alignment,const char* name)=0;
    virtual void* AllocateMain(uint64_t bytes,const char* name)=0;
    virtual uint64_t Budget(const char* name)=0;  //30f7cc0 over the live SystemMemory limits
    virtual void RingSize(uint32_t bytes)=0;  //307e3b0 "FS command ring buffer size: %d bytes\n" when c1431c1
    // ArchiveFileSystem vf0 (2a43610) boundaries.
    virtual uint32_t CreateThread(uint32_t procedure,void* worker,uint32_t stack,const char* name)=0;  //3083550, priority3, c149e20 affinity
    virtual void* CreateEvent()=0;  //CreateEventW(0,0,0,0)
    // The IO threads' boundaries.
    virtual void HandleAssetRequest(void* worker,uint8_t* message)=0;  //2a42eb0
    virtual bool DispatchReads(void* worker,uint8_t bucket,const void* commands,uint32_t count)=0;  //2a44e30
    virtual uint8_t LooseRead(void* queue,void* destination,uint32_t file,uint64_t offset,uint32_t bytes)=0;  //3226650
    virtual void ExitThread()=0;  //30835e0
    // 2a42eb0's boundaries.
    virtual uint32_t CurrentThreadId()=0;  //30836f0
    virtual bool ArchiveOpen(void* worker,int32_t index)=0;  //worker vf16 2a44050 (OpenArchive)
    virtual uint8_t LoadCallback(uint64_t callback,void* job,const void* header,void* context)=0;  //bd0efe8(job, header, bd0eff0)
};
struct FileSystemInputs {
    const void* assetManagerMetadata;  // 9ffca60 AssetManager DDL (count+0x18, hashes+0x58, kinds+0x68, flags+0x70, offsets+0x88, types+0x90)
    const settings::AssetManagerSettings& assetManager;  // c143090
    const settings::EngineSettings& engine;  // c142b40: TOC path +0x58, UseDirectStorage +0x79
    uint64_t dxIdentity;  // 2d2c030: sound\banks\dx_scrnrdr.soundbank
    uint64_t imageBase;   // native code identities (vtable 5d34f20, callbacks 2a41020/2a41030)
};
// 2a41906..2a419c3: AssetTypeSettings capacities over the AssetManager fields, times 32, plus 8.
uint64_t CommandRingBytes(const FileSystemInputs&);
// 2a418d0. Returns its native result byte; data/heaps are the caller's .data images.
struct FileSystemState {FileSystemData& data;FileSystemHeaps& heaps;StreamingData& streaming;VersionLabels& labels;};
bool InitializeFileSystem(FileSystemState&,const FileSystemInputs&,FileSystemServices&);
// 2a42ae0 ArchiveFileSystem construction over the "FileSystem" heap, reading the archive TOC (2a40cd0).
void* CreateArchiveFileSystem(settings::LinearHeap&,FileSystemHeaps&,const FileSystemInputs&,FileSystemServices&);
void ArchiveBasePath(void* worker,const FileSystemHeaps&,const FileSystemInputs&,FileSystemServices&);  //2a42d20
bool ArchiveDebugPaths(void* worker,char* dag,uint64_t dagCapacity,char* names,uint64_t namesCapacity,
                       const FileSystemHeaps&,const FileSystemInputs&,FileSystemServices&);  //vf5 2a42df0
// vf0 2a43610 with its command ring bb8ee98 (FileSystemData+0); writes bd0ef80 and, without DirectStorage, bb8ef70.
bool InitializeArchiveFileSystem(void* worker,FileSystemState&,settings::LinearHeap&,const FileSystemInputs&,
                                 FileSystemServices&);
bool OpenArchive(void* worker,int32_t index,FileSystemState&,FileSystemServices&);  //vf16 2a44050
// vf17 2a43c80 (through 2a41c80): opens the first non-screenreader archive of `language`; false when none.
bool OpenLanguageArchive(void* worker,uint32_t language,FileSystemState&,FileSystemServices&);
const char* FindIgnoringCase(const char* text,const char* part);  //3082af0
// The IO threads 2a429e0 / 2a43ef0 / 2a44730 on `worker`, returning when told to stop or their ring/events fail.
void AssetIoThread(void* worker,FileSystemState&,FileSystemServices&);
void LooseIoThread(void* worker,FileSystemState&,const FileSystemInputs&,FileSystemServices&);
void ResolveIoThread(void* worker,FileSystemState&,FileSystemServices&);
// 2a45220/2a454d0: one 0x68-byte asset message from the command ring (type+0x58: 0 stop, 1 request).
void ReceiveMessage(uint8_t* message,void* ring,FileSystemServices&);
void FinishMessage(uint8_t* message,FileSystemServices&);
bool ParseRequest(const void* request,uint32_t bytes,void* header,void* sections);  //2a426e0
bool ResolveReads(void* worker,uint8_t bucket,uint8_t completed,FileSystemState&,FileSystemServices&);  //2a44840
void SetReadStatus(void* read,uint32_t status,FileSystemState&,FileSystemServices&);  //2a42140
// The Asset IO request handler 2a42eb0. Rows of the request table bb8ef80 (0x18 bytes): request index +0, archive
// index +4, archive offset +8, TOC word +c, asset header offset +10 (from worker+50), language +14, flags +15 (bit 0
// unless the AssetId is one of 5d35168's seven).
constexpr uint32_t kRequestRows=0x10000;
struct AssetIoState {
    actor::AssetLoaderData& loader;          // baa0c78: jobs are claimed in its Ready Queue
    uint8_t* requests;                       // bb8ef80, kRequestRows rows
    const assets::ArchiveLanguageState& languages;
    const uint32_t* kindTypes;               // 5d28f20: the asset type hash per manager kind (295d6e0)
    const uint64_t* plainIds;                // 5d35168: seven AssetIds
};
// 2a44230: TOC rows for the request's AssetIds (archives opened on first use) sorted by flags/archive/offset;
// AssetIds without a row get a status-1 job published. Returns the row count.
uint32_t ResolveAssetRequests(void* worker,const uint64_t* ids,const uint8_t* entries,int32_t count,FileSystemState&,
                              const AssetIoState&,FileSystemServices&);
bool AssetTypeMatches(uint32_t type,uint8_t kind,const uint32_t* kindTypes);  //2a45890 over 295d6e0
void HandleAssetRequest(void* worker,const uint8_t* message,FileSystemState&,const AssetIoState&,FileSystemServices&);
}  // namespace msm2::fs
