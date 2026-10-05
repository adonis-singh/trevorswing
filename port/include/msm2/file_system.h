// MSM2 FileSystem startup 2a418d0 and its ArchiveFileSystem (vtable 5d34f20): command ring, heaps, archive TOC.
// State lives in native-layout images of the original .data ranges; every OS, heap and IO-system call is a
// service. Threads, events and the StreamingFileSystem/DirectStorage layer (2a45a70, 3226xxx) are services.
#pragma once
#include <cstdint>
#include <initializer_list>
#include "msm2/settings.h"

namespace msm2::fs {
// .data bb8ee98..bb8ef80: command ring+0 (0x68), s_FileCS+0x68, s_FileCV+0x98, worker+0xb8, ready+0xc0,
// request sequence+0xc4, dx_scrnrdr AssetId+0xc8, loose-read queue+0xd8, busy count+0xe0.
struct alignas(16) FileSystemData { uint8_t b[0xe8]{}; };
// .data 9f0d860..9f0d958: worker bucket+0, TOC path override+8, "FileSystem" LinearHeap+0x60 (failure callback
// +0xa0), "FileSystemDebug" LinearHeap+0xb0 (failure callback +0xf0).
struct alignas(16) FileSystemHeaps { uint8_t b[0xf8]{}; };
constexpr uint32_t kFileSystemDataRva=0xbb8ee98,kFileSystemHeapsRva=0x9f0d860;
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

struct SyncServices {
    virtual ~SyncServices()=default;
    virtual bool InitializeSection(void* section,uint32_t spinCount)=0;  //3083310
    virtual void InitializeCondition(void* condition)=0;  //30832f0 (always succeeds)
};
// 3134a60 RingAllocator: header, its section+0x28 (spin 0x50) and two conditions+0x58/+0x60.
void InitializeRing(void* ring,void* memory,uint32_t bytes,SyncServices&);

struct FileSystemServices : SyncServices {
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
    virtual void StreamingInitialize(uint32_t archives)=0;  //2a45a70; result unused
    virtual void* CreateLooseQueue()=0;  //3226580(bd0eff8,{0x80,0x2000000,"Loose reads"}) when !UseDirectStorage
    virtual uint32_t CreateThread(uint32_t procedure,void* worker,uint32_t stack,const char* name)=0;  //3083550, priority3, c149e20 affinity
    virtual void* CreateEvent()=0;  //CreateEventW(0,0,0,0)
    virtual bool OpenArchive(void* worker,int32_t index)=0;  //2a44050 (vf16)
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
// streamingIdentity is bd0ef80, which vf0 writes.
bool InitializeFileSystem(FileSystemData&,FileSystemHeaps&,uint64_t& streamingIdentity,const FileSystemInputs&,
                          FileSystemServices&);
// 2a42ae0 ArchiveFileSystem construction over the "FileSystem" heap, reading the archive TOC (2a40cd0).
void* CreateArchiveFileSystem(settings::LinearHeap&,FileSystemHeaps&,const FileSystemInputs&,FileSystemServices&);
void ArchiveBasePath(void* worker,const FileSystemHeaps&,const FileSystemInputs&,FileSystemServices&);  //2a42d20
bool ArchiveDebugPaths(void* worker,char* dag,uint64_t dagCapacity,char* names,uint64_t namesCapacity,
                       const FileSystemHeaps&,const FileSystemInputs&,FileSystemServices&);  //vf5 2a42df0
// vf0 2a43610 with its command ring bb8ee98 (FileSystemData+0); writes bd0ef80 and, without DirectStorage, bb8ef70.
bool InitializeArchiveFileSystem(void* worker,FileSystemData&,settings::LinearHeap&,uint64_t& streamingIdentity,
                                 const FileSystemHeaps&,const FileSystemInputs&,FileSystemServices&);
}  // namespace msm2::fs
