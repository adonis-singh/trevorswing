#include "msm2/actor.h"
#include "msm2/strings.h"
#include "msm2/assets.h"
#include "msm2/bitmap.h"
#include <atomic>
#include <bit>
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
//2961000 repeated range/index calculation: signed bounds, full-width division, final index narrowed to32 bits.
int32_t RecordIndex(const uint8_t* manager,const void* record,UidMapServices& services) {
    const uint64_t delta=uintptr_t(record)-uintptr_t(Read<void*>(manager+0x40));
    if(std::bit_cast<int64_t>(delta)<0)return -1;
    const int32_t count=std::bit_cast<int32_t>(Read<uint32_t>(manager+0x70)+1);
    const uint64_t stride=Read<uint64_t>(manager+0x48),extent=uint64_t(int64_t(count))*stride;
    if(std::bit_cast<int64_t>(delta)>=std::bit_cast<int64_t>(extent))return -1;
    if(!stride)services.DivisionFault();
    return std::bit_cast<int32_t>(uint32_t(delta/stride));
}
void AcquireReference(uint8_t* record) {
    std::atomic_ref<uint32_t>(*reinterpret_cast<uint32_t*>(record+4)).fetch_add(1);
    record[3]&=0xfa;  //this path increments even if activation changed the validity byte
}
void SetName(uint8_t* record,const char* name,bool owned,AssetNameServices& services) {
    if(record[3]&8)services.DeleteName(Read<void*>(record+0x10));
    record[3]=owned?record[3]|8:record[3]&0xf7;
    constexpr uint64_t mask=0xffffffffffff003f;
    Write(record+0x18,Read<uint64_t>(record+0x18)&mask);
    Write(record+0x10,name);
    if(const char* basename=msm2::PathBasename(name)) {
        const uint64_t offset=uint64_t(uint16_t(uintptr_t(basename)-uintptr_t(name)))<<6;
        Write(record+0x18,((offset^Read<uint64_t>(record+0x18))&mask)^offset);
    }
    Write<uint64_t>(record+0x20,0);Write<uint64_t>(record+0x28,0);
}
}
int32_t ConstructActorAssetManager(void* manager,const ActorAssetManagerStatic& source,ActorAssetManagerStaticServices& services) {
    auto* out=static_cast<uint8_t*>(manager);
    ConstructUidMap(out+8);
    Write<uint32_t>(out+0x70,UINT32_MAX);Write<uint64_t>(out+0x68,0);
    Write<uint32_t>(out+0x74,0);Write<uint64_t>(out+0x60,0);Write<uint16_t>(out+0x78,0);
    Write(out+0x108,source.immediate);Write(out+0x110,source.initializerSlot);
    Write(out,source.vtable);std::memset(out+0x50,0,16);
    return services.RegisterDestructor(source.destructor,manager);
}
bool ActorAssetImmediate() {return true;}
int32_t InitializeAssetManagerEntries(void* entries,void* registered,void* descriptions,
                                     uint32_t mask,AssetManagerRegistrationServices& services) {
    auto* first=static_cast<uint8_t*>(entries);
    auto slot=[&](int8_t kind) {return reinterpret_cast<uint8_t*>(uintptr_t(registered)+uint64_t(int64_t(kind)*8));};
    for(int32_t i=0;i<25;++i) {
        auto* entry=first+int64_t(i)*32;
        const int8_t kind=Read<int8_t>(entry);
        if(!(mask&(uint32_t(1)<<(uint8_t(kind)&31))))continue;
        auto* manager=Read<uint8_t*>(entry+8);
        Write(slot(kind),manager);manager[0x7a]=uint8_t(kind);
        //The original rereads the descriptor kind and published manager here.
        const int8_t namedKind=Read<int8_t>(entry);
        const auto* description=reinterpret_cast<const void*>(uintptr_t(descriptions)+uint64_t(int64_t(namedKind)*12));
        Write(Read<uint8_t*>(slot(namedKind))+0x80,description);
        manager=Read<uint8_t*>(slot(Read<int8_t>(entry)));
        const auto* vtable=Read<const uint8_t*>(manager);
        void* callback=Read<void*>(vtable);
        const int32_t capacity=Read<int32_t>(Read<const void*>(entry+0x10));
        if(!services.Initialize(callback,manager,capacity))return i;
        entry[0x18]=1;
    }
    return -1;
}
void ApplyAssetManagerKeepLoaded(void* entries,void* registered,uint32_t mask) {
    const auto* first=static_cast<const uint8_t*>(entries);
    for(int32_t i=0;i<25;++i) {
        const auto* entry=first+int64_t(i)*32;
        const int8_t kind=Read<int8_t>(entry);
        if(!(mask&(uint32_t(1)<<(uint8_t(kind)&31))))continue;
        const auto* config=Read<const uint8_t*>(entry+0x10);
        const uint8_t keepLoaded=config[4];
        auto* manager=Read<uint8_t*>(reinterpret_cast<const void*>(uintptr_t(registered)+uint64_t(int64_t(kind)*8)));
        const uint16_t flags=Read<uint16_t>(manager+0x78);
        Write<uint16_t>(manager+0x78,keepLoaded?flags|4:flags&0xfffb);
    }
}
void ClearAssetManagerRecords(void* manager,AssetManagerLifecycleServices& services) {
    auto* owner=static_cast<uint8_t*>(manager);
    auto* record=Read<uint8_t*>(owner+0x40);
    uint32_t index=0;
    while(std::bit_cast<int32_t>(index)<=Read<int32_t>(owner+0x70)) {
        services.Cancel(owner,record,1);services.Remove(owner,record,1);
        record=reinterpret_cast<uint8_t*>(uintptr_t(record)+Read<uint64_t>(owner+0x48));
        ++index;
    }
    bitmap::Reset(owner+0x50);
    ClearUidMap(owner+8); //3096d90 and checked3096df0 have identical complete bodies.
    Write<uint16_t>(owner+0xc0,0);Write<uint32_t>(owner+0xe0,0);
    Write<uint16_t>(owner+0xf0,0);Write<uint16_t>(owner+0xa8,0);Write<uint16_t>(owner+0x100,0);
}
void ShutdownAssetStorage(void* manager,UidInsertServices& services) {
    auto* owner=static_cast<uint8_t*>(manager);
    Write<uint64_t>(owner+0x40,0);Write<uint64_t>(owner+0x48,0);
    bitmap::Init(owner+0x50,0,nullptr); //312b440's whole0x28-byte clear matches Init's empty branch.
    DestroyUidMap(owner+8,services);
    Write<uint64_t>(owner+0xb8,0);Write<uint16_t>(owner+0xc0,0);
    Write<uint64_t>(owner+0xc8,0);Write<uint16_t>(owner+0xd0,0);
    Write<uint64_t>(owner+0xd8,0);Write<uint32_t>(owner+0xe0,0);
    Write<uint64_t>(owner+0xe8,0);Write<uint16_t>(owner+0xf0,0);
    Write<uint64_t>(owner+0xf8,0);Write<uint16_t>(owner+0x100,0);Write<uint16_t>(owner+0xa8,0);
}
void ShutdownActorAssetManager(void* manager,AssetManagerLifecycleServices& services) {
    ClearAssetManagerRecords(manager,services);
    Write<uint64_t>(static_cast<uint8_t*>(manager)+0x118,0);
    ShutdownAssetStorage(manager,services);
}
void DestroyAssetManagerBase(void* manager,const void* vtable) {
    auto* owner=static_cast<uint8_t*>(manager);
    Write(owner,vtable);bitmap::Init(owner+0x50,0,nullptr);
    //3093330, the native UID-map destructor, is a complete no-op.
}
void* LookupAssetRecord(const void* manager,uint64_t assetId,UidMapServices& services) {
    if(!assetId)return nullptr;
    const auto* owner=static_cast<const uint8_t*>(manager);
    void* found=FindUidMap(owner+8,assetId,services);
    if(!found)return nullptr;
    const uint64_t offset=uint64_t(Read<uint32_t>(found))*Read<uint64_t>(owner+0x48);
    return reinterpret_cast<void*>(uintptr_t(Read<void*>(owner+0x40))+offset);
}
bool ReleaseAsset(void* manager,void* record,const uint32_t& debugReferenceCounts,AssetServices& services) {
    const uint32_t debug=debugReferenceCounts;
    const auto* owner=static_cast<const uint8_t*>(manager);
    const uintptr_t base=uintptr_t(Read<void*>(owner+0x40)),address=uintptr_t(record);
    if(!base || !record)return false;
    const uint64_t bytes=uint64_t(int64_t(Read<int32_t>(owner+0x68)))*Read<uint64_t>(owner+0x48);
    if(address<base || address>=base+bytes)return true;
    auto* resource=static_cast<uint8_t*>(record);
    if(!resource[0])return false;
    std::atomic_ref<uint32_t> references(*reinterpret_cast<uint32_t*>(resource+4));
    const uint32_t previous=references.fetch_sub(1);
    if(std::bit_cast<int32_t>(previous)<=0) {
        references.fetch_add(1);
        if(!debug)return false;
    }
    if(previous==1) {
        services.LastOwner(manager,record);
        services.FinishRelease(manager,record);
    }
    return true;
}
void* AcquireAssetRecord(void* manager,uint64_t assetId,void* consumer,const char* description,
                         void* parent,void* origin,int32_t policy,AssetAcquireState& state,AssetAcquireServices& services) {
    if(void* filter=state.filter;filter && services.Filter(filter,assetId))return nullptr;
    auto* owner=static_cast<uint8_t*>(manager);
    auto* record=static_cast<uint8_t*>(LookupAssetRecord(manager,assetId,services));
    uint32_t priority=UINT32_MAX;
    if(parent) {
        const auto* parentBytes=static_cast<const uint8_t*>(parent);
        const auto* parentOwner=static_cast<const uint8_t*>(services.Manager(parentBytes[2]&0x7f));
        const int32_t index=RecordIndex(parentOwner,parent,services);
        priority=Read<uint32_t>(Read<const uint8_t*>(parentOwner+0x88)+int64_t(index)*4);
    }
    if(record) {
        const int32_t index=RecordIndex(owner,record,services);
        if(uint8_t(record[0]-2)<=1) {
            auto* first=Read<uint8_t*>(owner+0x88)+int64_t(index)*4;
            const auto* limits=Read<const uint8_t*>(owner+0x90)+int64_t(index)*4;
            const uint32_t current=Read<uint32_t>(first),limit=Read<uint32_t>(limits);
            if(current<priority)priority=current;
            if(limit<priority)priority=limit;
            Write(first,priority);Write<uint16_t>(owner+0x78,Read<uint16_t>(owner+0x78)|0x20);
        }
        if(Read<int32_t>(record+4)<=0)services.Activate(manager,record,1);
        if(!Read<void*>(record+0x20) && Read<int32_t>(record+0x2c)>=0) {
            if(parent) {
                Write(record+0x20,parent);Write(record+0x28,Read<uint64_t>(static_cast<const uint8_t*>(parent)+8));
                AcquireReference(record);return record;
            }
            Write(record+0x20,origin);Write<uint64_t>(record+0x28,0);
        }
        AcquireReference(record);return record;
    }
    record=static_cast<uint8_t*>(services.Create(manager,assetId,description,parent,origin,policy));
    if(!record)return nullptr;
    const int32_t index=RecordIndex(owner,record,services);
    Write(Read<uint8_t*>(owner+0xa0)+int64_t(index)*8,consumer);
    if(record[0]==2) {
        if(priority==UINT32_MAX)priority=++state.sequence;
        Write(Read<uint8_t*>(owner+0x88)+int64_t(index)*4,priority);
        Write<uint16_t>(owner+0x78,Read<uint16_t>(owner+0x78)|0x20);
    }
    if(description && description[0]=='*')return record;
    if(services.CanLoad(assetId,0))services.QueueLoad(manager,record);
    else {
        if(state.warnMissing)services.Missing(assetId,description?description:"(null)",parent?
            Read<const char*>(static_cast<const uint8_t*>(parent)+0x10):"(nowhere)");
        services.LoadFailure(manager,record,uint32_t(index),1);
    }
    return record;
}
void SetOwnedAssetName(void* record,char* name,AssetNameServices& services) {SetName(static_cast<uint8_t*>(record),name,true,services);}
void SetBorrowedAssetName(void* record,const char* name,AssetNameServices& services) {SetName(static_cast<uint8_t*>(record),name,false,services);}
uint64_t AssetNameIndex(const void* keys,uint32_t stride,uint32_t count,uint64_t key,UidMapServices& services) {
    if(!count)return UINT64_MAX;
    const uintptr_t base=uintptr_t(keys);
    uintptr_t middle=base+uint64_t(int64_t(std::bit_cast<int32_t>((count>>1)*stride)));
    for(;;) {
        const uint64_t found=Read<uint64_t>(reinterpret_cast<void*>(middle));
        if(found>key) {count>>=1;middle-=uint32_t((count-(count>>1))*stride);}
        else if(found<key) {count=(count-1)>>1;middle+=uint32_t(((count>>1)+1)*stride);}
        else {
            if(!stride)services.DivisionFault();
            return uint64_t(middle-base)/stride;
        }
        if(!count)return UINT64_MAX;
    }
}
const char* CatalogueAssetName(const AssetCatalogue& catalogue,uint64_t assetId,UidMapServices& services) {
    const uint32_t count=catalogue.count;
    if(!count || !catalogue.strings)return nullptr;
    const uint64_t index=AssetNameIndex(catalogue.keys,8,count,assetId,services);
    if(index==UINT64_MAX)return nullptr;
    return reinterpret_cast<const char*>(uintptr_t(catalogue.strings)+Read<uint32_t>(reinterpret_cast<const uint8_t*>(catalogue.offsets)+index*4));
}
char* CopyAssetName(const char* text,const char* purpose,void* heap,AssetNameAllocationServices& services) {
    if(!text || !*text)return nullptr;
    const uint64_t bytes=std::strlen(text)+1;
    auto* out=static_cast<char*>(services.AllocateName(heap,bytes,purpose,0));
    if(out)std::memcpy(out,text,size_t(bytes));
    return out;
}
void DeleteAssetName(void* allocation,void* heap,AssetNameAllocationServices& services) {services.FreeName(heap,allocation);}
AssetResult* CreateAssetRecord(void* manager,AssetResult& out,uint64_t assetId,const char* description,
                              void* parent,void* origin,void* const& createdCallback,AssetCreateServices& services) {
    Write<uint64_t>(out.b,0);out.b[8]=0;
    if(!(assetId>>63))return &out;
    auto* owner=static_cast<uint8_t*>(manager);
    const char* name=services.Name(assetId);
    const int32_t slot=services.FreeSlot(owner+0x50);
    if(slot<0)return &out;
    char* copied=nullptr;
    if(!name) {
        if(description)copied=services.CopyName(description,"Asset Name String");
        if(!copied) {
            std::array<char,64> formatted;
            services.FormatId(formatted,assetId);
            copied=services.CopyName(formatted.data(),"Asset Name String");
        }
    }
    const int64_t count=Read<int32_t>(owner+0x6c);
    const uint16_t high=Read<uint16_t>(owner+0x102);
    Write<uint16_t>(owner+0x102,int64_t(high)>count?high:uint16_t(count));
    auto* record=reinterpret_cast<uint8_t*>(uintptr_t(Read<void*>(owner+0x40))+uint64_t(int64_t(slot))*Read<uint64_t>(owner+0x48));
    Write(record+0x18,Read<uint64_t>(record+0x18)&0xffc0);
    record[1]=0;Write<uint32_t>(record+4,1);Write(record+8,assetId);record[3]=0;
    if(copied)SetOwnedAssetName(record,copied,services);
    else SetBorrowedAssetName(record,name,services);
    if(parent) {Write(record+0x20,parent);Write(record+0x28,Read<uint64_t>(static_cast<const uint8_t*>(parent)+8));}
    else {Write(record+0x20,origin);Write<uint64_t>(record+0x28,0);}
    uint8_t status=2;
    if((owner[0x78]&0x40) && services.Immediate(Read<void*>(owner+0x108),Read<void*>(owner+0x110),record))status=1;
    record[0]=status;
    if(void* row=services.Insert(owner+8,assetId))Write<uint32_t>(row,uint32_t(slot));
    Write(out.b,record);
    if(void* callback=createdCallback)services.Created(callback,record);
    return &out;
}
namespace {
void ClearActorAssetFields(uint8_t* out) {
    for(unsigned offset=0x30;offset<=0x50;offset+=8)Write<uint64_t>(out+offset,0);
    Write<uint32_t>(out+0x58,0);Write<uint64_t>(out+0x80,0);Write<uint32_t>(out+0x88,0);
}
}
void InitializeActorAsset(void* record,const ActorAssetConstants& constants,AssetNameServices& services) {
    auto* out=static_cast<uint8_t*>(record);
    SetBorrowedAssetName(out,constants.defaultName,services);
    ClearActorAssetFields(out);
}
void InitializeDefaultActorAsset(void* record,const ActorAssetConstants& constants,AssetNameServices& services) {
    auto* out=static_cast<uint8_t*>(record);
    SetBorrowedAssetName(out,constants.defaultName,services);
    out[3]|=0x80;
    ClearActorAssetFields(out);
}
bool PlaceActorAsset(void* record,void* dat1,uint32_t flags,const ActorAssetConstants& constants,ActorAssetServices& services) {
    auto* out=static_cast<uint8_t*>(record);auto* data=static_cast<uint8_t*>(dat1);
    if(Read<uint32_t>(data+4)!=0x521beeb8)return false;
    const auto* model=assets::FindSectionHeader(data,0x32fac8e0);
    const auto* scene=assets::FindSectionHeader(data,0x364a6c7c);
    if(!model)return false;
    Write(out+0x30,dat1);
    if(scene) {
        const char* modelName=reinterpret_cast<const char*>(data+Read<uint32_t>(data+Read<uint32_t>(model+4)));
        Write(out+0x38,*modelName?modelName:nullptr);
        Write(out+0x40,data+Read<uint32_t>(scene+4));
    } else {Write<uint64_t>(out+0x38,0);Write<uint64_t>(out+0x40,0);}
    const auto* componentHeader=assets::FindSectionHeader(data,0x135832c8);
    uint32_t componentCount=0;void* entries=nullptr;
    if(componentHeader) {
        entries=data+Read<uint32_t>(componentHeader+4);componentCount=Read<uint32_t>(componentHeader+8)>>5;
        services.PlaceComponents(out+0x48,entries,componentCount,dat1,Read<void*>(out+0x10));
    }
    Write(out+0x60,componentCount);Write(out+0x68,entries);Write<uint64_t>(out+0x70,0);out[0x78]=0;
    if(!(flags&2)) {
        const int32_t count=Read<int16_t>(out+0x58);const auto* components=Read<const uint8_t*>(out+0x50);
        for(int32_t i=0;i<count;++i) {
            const auto* component=components+int64_t(i)*32;
            if(Read<const void*>(component+8)==constants.physicsComponent) {
                if(Read<uint16_t>(component+0x12))out[0x78]=1;
                break;
            }
        }
    }
    if(flags&1) {Write<uint64_t>(out+0x80,0);Write<uint32_t>(out+0x88,0);return true;}
    const auto* refs=assets::FindSectionHeader(data,0x3ab204b9);
    if(!refs)return true;
    const uint32_t count=Read<uint32_t>(refs+8)>>4;
    void* allocation=services.AllocateReferences(uint64_t(count)*24,"Actor Asset Refs",0);
    Write(out+0x80,allocation);
    if(!allocation)return true;
    Write(out+0x88,count);
    const auto* reference=data+Read<uint32_t>(refs+4);
    for(uint64_t i=0;i<count;++i,reference+=16) {
        const char* name=reinterpret_cast<const char*>(data+Read<uint32_t>(reference+8));
        services.PlaceReference(Read<uint8_t*>(out+0x80)+i*24,Read<uint64_t>(reference),name,Read<uint32_t>(reference+12),record);
    }
    return true;
}
void DestroyActorAsset(void* record,const ActorAssetConstants& constants,ActorAssetServices& services) {
    auto* out=static_cast<uint8_t*>(record);
    services.DestroyComponents(out+0x48);
    if(void* compiled=Read<void*>(out+0x70)) {services.DestroyCompiled(compiled);Write<uint64_t>(out+0x70,0);}
    if(Read<int32_t>(out+0x88)) {
        for(int32_t i=0;Read<int32_t>(out+0x88)>i;++i)
            services.ReleaseReference(Read<uint8_t*>(out+0x80)+int64_t(i)*24);
        services.FreeReferences(Read<void*>(out+0x80));Write<uint64_t>(out+0x80,0);Write<uint32_t>(out+0x88,0);
    }
    InitializeActorAsset(record,constants,services);
}
}  //namespace msm2::actor
