#include "msm2/actor.h"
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
}  // namespace msm2::actor
