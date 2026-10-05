#include "msm2/asset_io.h"
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p,uint64_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,uint64_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
uint8_t* At(void* p,uint64_t offset) {return static_cast<uint8_t*>(p)+offset;}
}  // namespace
void* ClaimLoadJob(AssetLoaderData& loader,uint8_t noWait,uint32_t status,uint64_t assetId,const void* entry,uint8_t extra,
                   ring::Services& services) {
    auto* job=static_cast<uint8_t*>(ring::Allocate(At(loader.b,0x70),kLoadJobBytes,uint8_t(~noWait&1),services));
    if(!job)return nullptr;
    Write(job,0x10,status);
    Write(loader.b,0x10c,Read<uint32_t>(loader.b,0x10c)+1);
    Write<uint64_t>(job,0,0);Write<uint64_t>(job,8,0);
    Write(job,0x14,assetId);
    Write(job,0x1c,Read<uint32_t>(entry,4));
    job[0x20]=Read<uint8_t>(entry,0);job[0x21]=extra;job[0x22]=Read<uint8_t>(entry,2);
    Write(job,0x28,job+0x30);
    Write<uint32_t>(job,0x24,0);
    std::memset(job+0x30,0,0x60);
    std::memset(job+0x90,0,0x20);
    return job;
}
void PublishLoadJobs(AssetLoaderData& loader,uint32_t count,ring::Services& services) {
    ring::Publish(At(loader.b,0x70),count*kLoadJobBytes,services);
    Write(loader.b,0x10c,Read<uint32_t>(loader.b,0x10c)-count);
}
bool LockLoadJobs(AssetLoaderData& loader,uint32_t thread,uint8_t wait,ring::Services& services,LoadJobLockServices& locks) {
    void* section=At(loader.b,0xd8);
    if(wait)services.Lock(section);
    else if(!locks.TryLock(section))return false;
    if(Read<uint32_t>(loader.b,0x10c)) {services.Unlock(section);return false;}
    Write<uint64_t>(loader.b,0x128,thread);
    return true;
}
bool UnlockLoadJobs(AssetLoaderData& loader,uint32_t thread,ring::Services& services) {
    if(Read<uint32_t>(loader.b,0x10c))return false;
    const uint64_t owner=Read<uint64_t>(loader.b,0x128);
    if(owner&&owner!=thread)return false;
    Write<uint64_t>(loader.b,0x128,0);
    services.Unlock(At(loader.b,0xd8));
    return true;
}
uint32_t AssetSectionBytes(const void* header,uint32_t index) {
    if(index>=Read<uint8_t>(header,5))return 0;
    return Read<uint32_t>(header,8+uint64_t(index)*8)&0x3fffffff;
}
uint8_t DispatchAssetLoad(void* job,const void* header,void* const* registered,AssetLoadCallbackServices& services) {
    void* manager=registered[Read<int8_t>(job,0x20)];
    if(!manager)return 0;
    const auto* table=Read<const uint8_t*>(manager);
    void* callback=Read<void*>(table,Read<uint8_t>(job,0x22)&1?0x38:0x20);
    return services.Prepare(callback,manager,job,header);
}
namespace {
uint8_t Prepare(void* job,uint32_t bytes,void* buffer) {
    if(!buffer)return 0;
    auto* rows=Read<uint8_t*>(job,0x28);
    Write<uint32_t>(job,0x24,1);
    Write<uint64_t>(rows,8,bytes);
    Write(Read<uint8_t*>(job,0x28),0,buffer);
    Read<uint8_t*>(job,0x28)[0x10]=0;
    return 1;
}
}  // namespace
uint8_t PrepareAssetBuffer(void* job,const void* header,const char* purpose,AssetBufferServices& services) {
    const uint32_t bytes=AssetSectionBytes(header,0);
    return Prepare(job,bytes,services.AllocateAsset(bytes,purpose,0));
}
uint8_t PrepareMainBuffer(void* job,const void* header,const char* purpose,AssetBufferServices& services) {
    const uint32_t bytes=AssetSectionBytes(header,0);
    return Prepare(job,bytes,services.AllocateMain(bytes,purpose));
}
}  // namespace msm2::actor
