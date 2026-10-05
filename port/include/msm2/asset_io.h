// The asset loader's side of the FileSystem's Asset IO thread: load jobs (0xb0 bytes: version label +0/+8, status
// +10, AssetId +14, request dword +1c, kind +20, extra +21, flags +22, buffer count +24, buffers +28 -> +30 rows of
// {address, bytes, compressed}) are claimed in the Ready Queue ring (AssetLoaderData+70) and published to the asset
// frame. The loader section +d8 with owner thread +128 and outstanding count +10c gate the Asset IO thread's batch.
// Also the load callback 295d5c0 and the AssetManagerBase buffer callbacks vf4/vf7 it reaches.
#pragma once
#include <cstdint>
#include "msm2/asset_startup.h"
#include "msm2/ring.h"

namespace msm2::actor {
constexpr uint32_t kLoadJobBytes=0xb0;
// 295cc50: claims a job (waits for space unless `noWait`) and counts it outstanding; null when the ring is full.
void* ClaimLoadJob(AssetLoaderData&,uint8_t noWait,uint32_t status,uint64_t assetId,const void* entry,uint8_t extra,
                   ring::Services&);
void PublishLoadJobs(AssetLoaderData&,uint32_t count,ring::Services&);  //295cdf0
struct LoadJobLockServices {
    virtual ~LoadJobLockServices()=default;
    virtual bool TryLock(void* section)=0;  //3083370 TryEnterCriticalSection
};
// 295d170 / 295d310: the loader section held by `thread` while no job is outstanding.
bool LockLoadJobs(AssetLoaderData&,uint32_t thread,uint8_t wait,ring::Services&,LoadJobLockServices&);
bool UnlockLoadJobs(AssetLoaderData&,uint32_t thread,ring::Services&);
uint32_t AssetSectionBytes(const void* header,uint32_t index);  //295cf90: header+5 count, +8 rows (low 30 bits)
struct AssetLoadCallbackServices {
    virtual ~AssetLoadCallbackServices()=default;
    virtual uint8_t Prepare(void* callback,void* manager,void* job,const void* header)=0;  //manager vf4 (+20) / vf7 (+38)
};
// 295d5c0 (FileSystem load callback bd0efe8): the job's manager prepares its buffers; 0 without a manager.
uint8_t DispatchAssetLoad(void* job,const void* header,void* const* registered,AssetLoadCallbackServices&);
struct AssetBufferServices {
    virtual ~AssetBufferServices()=default;
    virtual void* AllocateAsset(uint64_t bytes,const char* purpose,uint64_t alignment)=0;  //2af3750
    virtual void* AllocateMain(uint64_t bytes,const char* purpose)=0;  //3133fb0
};
// AssetManagerBase vf4 295faf0 (Small/Large asset heaps, purpose 554298c) and vf7 295fbd0 (main heap, 5d29c20):
// one buffer of section 0's size.
uint8_t PrepareAssetBuffer(void* job,const void* header,const char* purpose,AssetBufferServices&);
uint8_t PrepareMainBuffer(void* job,const void* header,const char* purpose,AssetBufferServices&);
}  // namespace msm2::actor
