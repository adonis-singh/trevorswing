#include "msm2/asset_startup.h"
#include "msm2/asset_queue_identity.h"
#include "msm2/assets.h"
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p,uint64_t o=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+o,sizeof v);return v;}
template<class T> void Write(void* p,uint64_t o,T v) {std::memcpy(static_cast<uint8_t*>(p)+o,&v,sizeof v);}
uint8_t* At(void* p,uint64_t o) {return static_cast<uint8_t*>(p)+o;}
}  // namespace
bool StartAssetManagers(uint32_t mask,AssetStartupState& s,AssetStartupServices& services,uint64_t imageBase) {
    services.ApplyLanguages(s.assetManager);
    s.loader.b[0]=s.assetManager[0xe8];  //295bc60(c143178)
    const int32_t failed=InitializeAssetManagerEntries(s.entries,s.registered,s.descriptions,mask,services);
    if(failed!=-1) {
        services.RegistrationFailed(Read<int8_t>(s.entries,uint64_t(int64_t(failed))*32));
        return false;
    }
    const auto* entries=static_cast<const uint8_t*>(s.entries);
    if(s.assetManager[0x145]&&!s.configHandle&&entries[6*32+0x18]&&entries[9*32+0x18]&&entries[10*32+0x18])
        throw std::logic_error("MSM2 asset startup requires the Config manager bootstrap 29d92f0/2a99560");
    if(mask&0x40)s.assetManager[4]=0;
    if(mask&2) {s.assetManager[0xc]=0;s.assetManager[0x6c]=0;s.assetManager[0x74]=0;}
    ApplyAssetManagerKeepLoaded(s.entries,s.registered,mask);
    if(((mask>>13)&1)&&s.renderEnable)
        throw std::logic_error("MSM2 asset startup requires the VisualEffect manager setup 2ddd440");
    s.started=1;
    uint8_t& loaderStarted=s.loader.b[0x13c];
    if(loaderStarted) {loaderStarted=1;return true;}
    // 2965950
    std::memset(s.completions.b,0,0x3c000);
    Write<uint32_t>(s.completions.b,0x3c000,0);
    services.InitializeSection(At(s.completions.b,0x3c008),0x50);
    if(!loaderStarted) {
        // 295d0b0 over the permanent heap 2af3f90 (9f162e0).
        const uint32_t tempBytes=Read<uint32_t>(s.assetManager,0x114);
        void* temp=services.AllocatePermanent(tempBytes,0x40,"Asset Loader Temp Allocator");
        ring::Initialize(At(s.loader.b,8),temp,tempBytes,services);
        void* ready=services.AllocatePermanent(0x1600000,0x40,"Asset Loader Ready Queue");
        ring::Initialize(At(s.loader.b,0x70),ready,0x1600000,services);
        Write<uint64_t>(s.loader.b,0x118,0);
        Write<uint64_t>(s.loader.b,0x120,services.CurrentThreadId());
        services.InitializeSection(At(s.loader.b,0xd8),0x50);
        Write<uint64_t>(s.loader.b,0x128,0);
        services.SetLoadCallback(imageBase+0x295d5c0,nullptr);
        // 295ddfc..295deef: the thread scratch keeps its extent unless the FileSystem names extra loader memory.
        scratch::Header& h=s.scratch;
        uint32_t bytes=Read<uint32_t>(h.b,0xc);
        const uint32_t committed=Read<uint32_t>(h.b,0x10),reserve=Read<uint32_t>(h.b,0x28);
        if(services.WorkerScratchProbe(h))throw std::logic_error("MSM2 asset startup requires the FileSystem scratch extent walk 295de74");
        if(!(Read<uint32_t>(h.b,0x18)&1)) {
            if(Read<uint32_t>(h.b,0x18)&2) {
                const uint64_t page=services.PageSize();
                bytes=uint32_t(((page-1)+uint64_t(bytes))&~(page-1));
            }
            Write(h.b,0xc,bytes);
            Write(h.b,0x10,committed);
        }
        Write(h.b,0x28,reserve);
    }
    loaderStarted=1;
    return true;
}
int32_t ConstructLocalizationManager(void* manager,const ActorAssetManagerStatic& source,ActorAssetManagerStaticServices& services) {
    // 264c80 is 24ec80's AssetManagerBase construction plus +0x133.
    static_cast<uint8_t*>(manager)[0x133]=0;
    return ConstructActorAssetManager(manager,source,services);
}
bool InitializeLocalizationManager(void* manager,int32_t capacity,LocalizationServices& services,
                                   AssetStorageServices& storage,AssetNameServices& names) {
    auto* m=static_cast<uint8_t*>(manager);
    Write<uint32_t>(m,0x12c,0);
    SetBorrowedAssetName(m+0x130,"Default Localization Asset",names);
    m[0x133]|=0x80;
    const uint64_t bytes=uint64_t(int64_t(capacity))*0x78;
    Write(m,0x128,capacity);
    auto* records=static_cast<uint8_t*>(services.AllocatePermanent(bytes,0x80,"LocalizationAssetManager"));
    Write(m,0x120,records);
    if(!records)return false;
    std::memset(records,0,bytes);
    for(int32_t i=0;i<capacity;++i)SetBorrowedAssetName(Read<uint8_t*>(m,0x120)+uint64_t(i)*0x78,"Default Localization Asset",names);
    if(!InitializeAssetStorage(m,Read<void*>(m,0x120),0x78,capacity,0,storage))return false;
    Write<uint16_t>(m,0x78,uint16_t(Read<uint16_t>(m,0x78)|8));
    if(!Read<uint64_t>(m,0x118)) {
        void* record=services.Acquire(m,services.LocalizationPath(),nullptr,nullptr,"Localization Manager",0);
        Write(m,0x118,record?record:static_cast<void*>(m+0x130));
    }
    return true;
}
void* AcquireAssetByPath(void* manager,const char* path,void* consumer,void* parent,const char* origin,int32_t policy,
                         uint64_t& assetId,const AssetAcquireState& state,AssetAcquireServices& services) {
    if(!path||!*path)return nullptr;
    msm2::assets::PathIdentity(&assetId,path);
    AssetAcquireState copy=state;
    return AcquireAssetRecord(manager,assetId,consumer,path,parent,const_cast<char*>(origin),policy,copy,services);
}
uint8_t PlaceLocalizationAsset(void* record,const void* data) {
    if(Read<uint32_t>(data,4)!=0x97f26013)return 0;  //295bad0
    constexpr uint32_t tags[9]{0xd540a903,0x6a58050,0xc43731b5,0xcd2cfe9,0xa4ea55b2,0xf80deeb4,0xb0653243,0x4d73cebd,0x70a382b8};
    const uint8_t* sections[9];
    for(int k=0;k<9;++k)sections[k]=assets::FindSectionHeader(data,tags[k]);
    for(const uint8_t* section:sections)if(!section)return 0;
    const auto* base=static_cast<const uint8_t*>(data);
    Write(record,0x30,Read<uint32_t>(base,Read<uint32_t>(sections[0],4)));
    for(int k=1;k<9;++k)Write(record,0x30+uint64_t(k)*8,base+Read<uint32_t>(sections[k],4));
    return 1;
}
}  // namespace msm2::actor
