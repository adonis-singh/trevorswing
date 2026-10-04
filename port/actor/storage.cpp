#include "msm2/actor.h"
#include "msm2/bitmap.h"
#include <bit>
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> void Write(void* p,T value) { std::memcpy(p,&value,sizeof value); }
template<class T> T Read(const void* p) { T value;std::memcpy(&value,p,sizeof value);return value; }
uint64_t Bytes(int32_t count,uint32_t stride) { return uint64_t(int64_t(count))*stride; }
}

// Original2ce9f90 actor step2ceb145..2ceb3bf; each Scene.ActorMax read stays at its native point.
bool InitializeActorStorage(Pool& pool,const int32_t& actorMax,StorageServices& s,Services& life) {
    if(!actorMax)return true;
    if(actorMax>0x100000)return false;
    void* actors=s.Allocate(Bytes(actorMax,0xc0),0x80,"Actors");
    Write(pool.b+0x1910,actors);
    if(!actors)return false;
    s.ClearLarge(actors,Bytes(actorMax,0xc0));

    Write(pool.b+0x1930,s.Allocate(Bytes(actorMax,4),0x80,"Actors"));
    void* inverse=s.Allocate(Bytes(actorMax,4),0x80,"Actors");
    Write(pool.b+0x1940,inverse);
    Write<uint32_t>(pool.b+0x1938,0);
    void* active=Read<void*>(pool.b+0x1930);
    if(!active || !inverse)return false;
    std::memset(active,0xff,Bytes(actorMax,4));
    std::memset(Read<void*>(pool.b+0x1940),0xff,Bytes(actorMax,4));

    const uint64_t nameBytes=uint64_t(int64_t(std::bit_cast<int32_t>(uint32_t(actorMax)*65)));
    auto* names=static_cast<uint8_t*>(s.Allocate(nameBytes,1,"Actor Names"));
    if(!names)return false;
    std::memset(names,0,nameBytes);
    for(int32_t i=0;i<actorMax;++i) {
        auto* base=Read<uint8_t*>(pool.b+0x1910);
        Write(base+uint64_t(i)*0xc0+0xb8,names);
        names+=65;
    }
    const int32_t words=std::bit_cast<int32_t>(uint32_t(actorMax)+63)>>6;
    const uint64_t flagBytes=Bytes(words,8);
    for(unsigned i=0;i<2;++i) {
        void* flags=s.Allocate(flagBytes,0x80,"ActorFlags");
        Write(pool.b+0x7a20+i*8,flags);
        if(!flags)return false;
    }

    void* extra=s.Allocate(Bytes(actorMax,8),0x80,"Actors");
    Write(pool.b+0x79e0,extra);
    if(!extra)return false;
    s.ClearLarge(extra,Bytes(actorMax,8));
    const uint64_t uidBytes=s.UidStorageBytes(actorMax,8);
    void* uid=s.Allocate(uidBytes,0x80,"UidActorLookup");
    if(!uid)return false;
    s.InitializeUidMap(pool.b+0x79e8,uid,uidBytes,8);
    s.SetUidUnused(pool.b+0x79e8,~uint64_t{0});

    Write(pool.b+0x1948,s.Allocate(Bytes(actorMax,4),4,"ActorTimeStepUpdates"));
    Write(pool.b+0x192c,actorMax);
    ResetPool(pool,life);
    return true;
}
bool InitializeAssetStorage(void* manager,void* records,uint64_t stride,int32_t capacity,uint16_t flags,AssetStorageServices& services) {
    auto* owner=static_cast<uint8_t*>(manager);
    const uint64_t count=uint64_t(int64_t(capacity));
    const uint64_t top=((count+0x3ffff)>>15)&0x1fffffffffff8;
    const uint64_t middle=((count+0xfff)>>9)&0x7ffffffffffff8;
    const uint64_t leaves=((count+0x3f)>>3)&0x1ffffffffffffff8;
    const uint64_t bitmapBytes=(top+middle+leaves+15)&~uint64_t(15);
    const uint64_t shortBytes=(count*2+15)&~uint64_t(15);
    const uint64_t integerBytes=(count*4+15)&~uint64_t(15);
    const uint64_t pointerBytes=(count*8+15)&~uint64_t(15);
    const uint64_t uidBytes=(UidStorageBytes(capacity,4)+15)&~uint64_t(15);
    const uint16_t retainedFlags=flags&0x80;
    const uint64_t jobBytes=retainedFlags?(count*0xe8+15)&~uint64_t(15):0;
    const uint64_t bytes=3*(shortBytes+integerBytes)+pointerBytes+uidBytes+bitmapBytes+jobBytes;
    void* backing=services.AllocateAssetStorage(bytes,0x80,"AssetManagerBase");
    if(bytes && !backing)return false;
    Write(owner+0x40,records);Write(owner+0x48,stride);
    bitmap::Init(owner+0x50,capacity,backing);
    uintptr_t cursor=uintptr_t(backing)+bitmapBytes;
    Write(owner+0xb8,reinterpret_cast<void*>(cursor));Write<uint16_t>(owner+0xc0,0);cursor+=shortBytes;
    Write(owner+0xd8,reinterpret_cast<void*>(cursor));Write<uint32_t>(owner+0xe0,0);cursor+=shortBytes;
    Write(owner+0xe8,reinterpret_cast<void*>(cursor));Write<uint16_t>(owner+0xf0,0);cursor+=shortBytes;
    InitializeUidMap(owner+8,reinterpret_cast<void*>(cursor),uidBytes,4,services);cursor+=uidBytes;
    Write<uint16_t>(owner+0x100,0);Write(owner+0x88,reinterpret_cast<void*>(cursor));cursor+=integerBytes;
    Write<uint32_t>(owner+0x104,UINT32_MAX);Write(owner+0x90,reinterpret_cast<void*>(cursor));cursor+=integerBytes;
    Write(owner+0x98,reinterpret_cast<void*>(cursor));cursor+=integerBytes;
    Write(owner+0xa0,reinterpret_cast<void*>(cursor));cursor+=pointerBytes;
    Write(owner+0xf8,jobBytes?reinterpret_cast<void*>(cursor):nullptr);
    for(int64_t i=0;i<capacity;++i) {
        Write<uint32_t>(Read<uint8_t*>(owner+0x88)+i*4,UINT32_MAX);
        Write<uint32_t>(Read<uint8_t*>(owner+0x90)+i*4,UINT32_MAX);
        Write<uint32_t>(Read<uint8_t*>(owner+0x98)+i*4,UINT32_MAX);
        Write<uint64_t>(Read<uint8_t*>(owner+0xa0)+i*8,0);
        const uint64_t offset=uint64_t(i)*Read<uint64_t>(owner+0x48);
        Read<uint8_t*>(owner+0x40)[offset+2]=owner[0x7a]|0x80;
    }
    Write<uint16_t>(owner+0xa8,0);Write<uint64_t>(owner+0xb0,0);
    Write<uint16_t>(owner+0x78,0);Write<uint16_t>(owner+0x102,0);
    if(retainedFlags)Write<uint16_t>(owner+0x78,0x80);
    return true;
}
bool InitializeActorAssetManager(void* manager,int32_t capacity,void* defaultRecord,const ActorAssetConstants& constants,ActorAssetManagerServices& services) {
    auto* owner=static_cast<uint8_t*>(manager);
    InitializeDefaultActorAsset(defaultRecord,constants,services);
    Write<uint32_t>(owner+0x13c,16);Write<uint32_t>(owner+0x138,0);
    void* first=services.AllocateReplacement(0x80,"Actor Replacement",0);
    uint64_t bytes=uint64_t(int64_t(Read<int32_t>(owner+0x13c)))<<3;
    Write(owner+0x120,first);
    void* second=services.AllocateReplacement(bytes,"Actor Replacement",0);
    bytes=uint64_t(int64_t(Read<int32_t>(owner+0x13c)))<<2;
    Write(owner+0x128,second);
    Write(owner+0x130,services.AllocateReplacement(bytes,"Actor Replacement",0));
    const uint64_t recordBytes=uint64_t(int64_t(capacity))*0x90;
    void* records=services.AllocateAssetStorage(recordBytes,0x80,"ActorAssetManager");
    Write(owner+0x118,records);
    if(!records)return false;
    std::memset(records,0,size_t(recordBytes));
    auto* record=Read<uint8_t*>(owner+0x118);
    for(int64_t i=0;i<capacity;++i,record+=0x90)InitializeActorAsset(record,constants,services);
    return InitializeAssetStorage(owner,Read<void*>(owner+0x118),0x90,capacity,0,services);
}
}  // namespace msm2::actor
