#include "msm2/actor.h"
#include "tse/simd.h"
#include <atomic>
#include <bit>
#include <cstring>
#include <initializer_list>

namespace msm2::actor {
namespace {
template<class T> T read(const void* p) { T value; std::memcpy(&value,p,sizeof value); return value; }
template<class T> void write(void* p,T value) { std::memcpy(p,&value,sizeof value); }
template<class T> T* ptr(const Pool& pool, uint32_t offset) { return read<T*>(pool.b+offset); }

void ClearSlot(Pool& pool,int32_t index) {
    const uint64_t bit=uint64_t{1}<<(uint32_t(index)&63);
    for (const uint32_t offset : {0x7a20u,0x7a28u}) {
        auto* word=ptr<uint64_t>(pool,offset)+(int64_t(index)>>6);
        *word&=~bit;
    }
    ptr<uint64_t>(pool,0x79e0)[uint32_t(index)]=0;
}
int32_t Index(const Pool& pool,const Actor& actor) {
    const uint64_t delta=reinterpret_cast<uintptr_t>(&actor)-reinterpret_cast<uintptr_t>(ptr<Actor>(pool,0x1910));
    return int32_t(std::bit_cast<int64_t>(delta)/0xc0);
}
}  // namespace

Creation* BuildCreation(void* assetRecord,Creation* out) {
    write(out->b,assetRecord);
    write<uint64_t>(out->b+8,0);
    write<uint64_t>(out->b+0x10,0);
    write<uint64_t>(out->b+0x18,0);
    write<uint32_t>(out->b+0x20,0);
    return out;
}
void DestroyCreation(Creation& creation,Services& services) {
    if (auto* scene=read<void*>(creation.b+8)) {
        services.DeleteScene(scene);
        write<uint64_t>(creation.b+8,0);
    }
    services.DeleteOwnedData(creation.b+0x10);
    write<uint64_t>(creation.b,0);
}
void RetainAsset(void* assetRecord) {
    auto* b=static_cast<uint8_t*>(assetRecord);
    if (!b || !b[0]) return;
    std::atomic_ref<uint32_t>(*reinterpret_cast<uint32_t*>(b+4)).fetch_add(1);
    b[3]&=0xfa;
}
void Reset(Actor& actor,const uint32_t* id,double now) {
    auto* b=actor.b;
    write<uint16_t>(b+0xa,0xffff);
    write<uint64_t>(b,0);
    write<uint32_t>(b+0x10,0);
    write<uint32_t>(b+0xc,*id&0xfffff);
    const uint16_t generation=uint16_t((*id>>20)&0x7ff);
    write<uint32_t>(b+0x14,0);
    write<uint32_t>(b+0x18,0x10001);
    write<uint16_t>(b+8,generation);
    write<uint16_t>(b+0x1c,0xffff);
    write<uint32_t>(b+0x70,0);
    write(b+0x68,b+0x58);
    write<uint32_t>(b+0x74,1);
    write<uint64_t>(b+0x78,0);
    write<uint64_t>(b+0x20,0);
    write<uint32_t>(b+0x28,0);
    for (const uint32_t offset : {0x30u,0x38u,0x40u,0x48u}) write<uint64_t>(b+offset,0);
    write<uint32_t>(b+0x50,0);
    write<uint64_t>(b+0x80,0);  //29bd8c0
    write<uint32_t>(b+0x88,0);
    write<uint32_t>(b+0x90,0x3f800000);
    write<uint32_t>(b+0x94,0x3f800000);
    write(b+0x98,now);
    write(b+0xa0,now);
    write<uint32_t>(b+0xa8,0xffffffff);
    write<uint32_t>(b+0xac,0);
    write<uint64_t>(b+0xb0,0);
    *read<uint8_t*>(b+0xb8)=0;
}
void Initialize(Actor& actor,const Creation& creation,const uint32_t* id,double now) {
    Reset(actor,id,now);
    write<uint32_t>(actor.b+0x10,read<uint32_t>(actor.b+0x10)|0x208);
    std::memcpy(actor.b+0x30,creation.b,sizeof creation.b);
    RetainAsset(read<void*>(creation.b));
}
uint32_t Id(const Actor& actor) {
    return ((uint32_t(read<uint16_t>(actor.b+8))&0x7ff)<<20)|(read<uint32_t>(actor.b+0xc)&0xfffff);
}
double Time(const Actor& actor,double now) {
    const double elapsed=simd::sub_sd(now,read<double>(actor.b+0x98));
    const double rate=simd::cvtss_sd(read<float>(actor.b+0x90));
    return simd::add_sd(simd::mul_sd(elapsed,rate),read<double>(actor.b+0xa0));
}
Actor* Lookup(const Pool& pool,uint32_t id) {
    const uint32_t generation=(id>>20)&0x7ff;
    if (!generation) return nullptr;
    const uint32_t index=id&0xfffff;
    if (index>=read<uint32_t>(pool.b+0x192c)) return nullptr;
    auto* actor=ptr<Actor>(pool,0x1910)+index;
    return read<uint16_t>(actor->b+8)==generation ? actor : nullptr;
}
uint32_t* Acquire(Pool& pool,uint32_t* out,Creation& creation,double now,Services& services) {
    auto* actor=ptr<Actor>(pool,0x1918);
    if (!actor) {
        DestroyCreation(creation,services);
        *out=0;
        return out;
    }
    auto* next=read<Actor*>(actor->b);
    write(pool.b+0x1918,next);
    write<uint32_t>(pool.b+0x1928,read<uint32_t>(pool.b+0x1928)+1);
    if (!next) write<uint64_t>(pool.b+0x1920,0);
    const int32_t index=Index(pool,*actor);
    const uint16_t saved=read<uint16_t>(actor->b+8);
    const uint32_t id=((uint32_t(saved ? saved : 1)&0x7ff)<<20)|(uint32_t(index)&0xfffff);
    ClearSlot(pool,index);
    Initialize(*actor,creation,&id,now);
    *out=id;
    return out;
}
bool Free(Pool& pool,Actor& actor,double now,Services& services) {
    const int32_t index=Index(pool,actor);
    ClearSlot(pool,index);
    if (read<uint16_t>(actor.b+8)==0x7ff) services.GenerationExhausted(actor);
    const uint16_t saved=read<uint16_t>(actor.b+8);
    const uint32_t generation=saved==0x7ff ? 1 : uint32_t(saved)+1;
    if ((read<uint32_t>(actor.b+0x10)&0x80) && ptr<int32_t>(pool,0x1940)[uint32_t(index)]!=-1) {
        const int32_t slot=ptr<int32_t>(pool,0x1940)[uint32_t(index)];
        const int32_t count=read<int32_t>(pool.b+0x1938);
        const int32_t last=ptr<int32_t>(pool,0x1930)[int64_t(count)-1];
        ptr<int32_t>(pool,0x1930)[slot]=last;
        ptr<int32_t>(pool,0x1940)[last]=slot;
        write<uint32_t>(pool.b+0x1938,uint32_t(count)-1);
        ptr<int32_t>(pool,0x1940)[uint32_t(index)]=-1;
    }
    const uint32_t id=((generation&0x7ff)<<20)|(uint32_t(index)&0xfffff);
    Reset(actor,&id,now);
    if (auto* tail=ptr<Actor>(pool,0x1920)) write(tail->b,&actor);
    else write(pool.b+0x1918,&actor);
    write<uint32_t>(pool.b+0x1928,read<uint32_t>(pool.b+0x1928)-1);
    write(pool.b+0x1920,&actor);
    return true;
}
void ResetPool(Pool& pool,Services& services) {
    if (!read<uint32_t>(pool.b+0x192c)) {
        write<uint32_t>(pool.b+0x1928,0);
        write<uint64_t>(pool.b+0x1918,0);
        write<uint64_t>(pool.b+0x1920,0);
        write<uint32_t>(pool.b+0x1950,0);
        return;
    }
    auto* actor=ptr<Actor>(pool,0x1910);
    for (int32_t i=0;i<read<int32_t>(pool.b+0x192c);++i,++actor)
        if (read<uint32_t>(actor->b+0x10)&0x200) services.DestroyActor(*actor);
    auto* first=ptr<Actor>(pool,0x1910);
    const int32_t count=read<int32_t>(pool.b+0x192c);
    write(pool.b+0x1918,first);
    write<uint32_t>(pool.b+0x1928,0);
    write<uint32_t>(pool.b+0x1950,0);
    write(pool.b+0x1920,first+count-1);
    actor=first;
    for (int32_t i=0;i<read<int32_t>(pool.b+0x192c);++i,++actor) write(actor->b,actor+1);
    write<uint64_t>(ptr<Actor>(pool,0x1920)->b,0);
    const size_t flagBytes=size_t((uint32_t(read<int32_t>(pool.b+0x192c))+63)>>6)*8;
    std::memset(ptr<void>(pool,0x7a20),0,flagBytes);
    std::memset(ptr<void>(pool,0x7a28),0,flagBytes);
    std::memset(ptr<void>(pool,0x79e0),0,size_t(read<int32_t>(pool.b+0x192c))*8);
    std::memset(ptr<void>(pool,0x1930),0xff,size_t(read<int32_t>(pool.b+0x192c))*4);
    std::memset(ptr<void>(pool,0x1940),0xff,size_t(read<int32_t>(pool.b+0x192c))*4);
    write<uint32_t>(pool.b+0x1938,0);
    services.ClearUidMap(pool.b+0x79e8);
}
}  // namespace msm2::actor
