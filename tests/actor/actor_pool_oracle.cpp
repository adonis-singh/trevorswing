// Real28a48a0/28a5a40/29bd8c0/2960c60 remain intact; teardown/warning/UID-map services are controlled.
#include "msm2/actor.h"
#include "pe.h"
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace msm2::actor;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T rd(const void* p) { T value; std::memcpy(&value,p,sizeof value); return value; }
template<class T> void wr(void* p,T value) { std::memcpy(p,&value,sizeof value); }
struct Random {
    uint64_t state=0x504f4f4c;
    uint64_t next() { uint64_t v=(state+=0x9e3779b97f4a7c15); v=(v^(v>>30))*0xbf58476d1ce4e5b9; v=(v^(v>>27))*0x94d049bb133111eb; return v^(v>>31); }
    void dirty(void* p,size_t n) { auto* b=static_cast<uint8_t*>(p); while(n>=8) { wr(b,next()); b+=8;n-=8; } while(n--) *b++=uint8_t(next()); }
} actorRandom;
constexpr unsigned capacity=96;
struct State {
    Pool pool;
    Actor actors[capacity];
    uint8_t names[capacity][65];
    uint64_t flags[2][2], extra[capacity];
    int32_t active[capacity], inverse[capacity];
    alignas(8) uint8_t assets[3][0x50];
    uint8_t scene[16], owned[16], component[32];
    Creation creation;
    uint32_t id, output;
    uint64_t result, now;
} live, before, expected;
std::vector<uint8_t> logs[2];
unsigned side, failures;
uint16_t warningGeneration;
bool mutateWarning;
bool shrinkOnDestroy;
uint64_t calls[10]{}, warnings, scenes, slots, emptyAcquires, destroys, clears, zeroResets;
template<class T> void log(const T& value) { auto* p=reinterpret_cast<const uint8_t*>(&value); logs[side].insert(logs[side].end(),p,p+sizeof value); }
struct Env final : Services {
    void DeleteScene(void* scene) override {
        log(uint32_t(1));log(uint64_t(scene));log(live.creation);
        if(side)++scenes;
        static_cast<uint8_t*>(scene)[0]^=0x37;
    }
    void DeleteOwnedData(void* slot) override {
        log(uint32_t(2));log(uint64_t(slot));log(live.creation);
        if(side)++slots;
        wr<uint64_t>(slot,0);
    }
    void GenerationExhausted(Actor& actor) override {
        log(uint32_t(3));log(uint64_t(&actor));log(actor);log(rd<uint32_t>(live.pool.b+0x1928));
        if(side)++warnings;
        if(mutateWarning)wr(actor.b+8,warningGeneration);
    }
    void DestroyActor(Actor& actor) override {
        log(uint32_t(4));log(uint64_t(&actor));log(actor);
        if(side)++destroys;
        wr<uint32_t>(actor.b+0x10,rd<uint32_t>(actor.b+0x10)&~uint32_t(0x200));
        const auto n=rd<uint32_t>(live.pool.b+0x192c);
        if(shrinkOnDestroy && n>1)wr<uint32_t>(live.pool.b+0x192c,n-1);
    }
    void ClearUidMap(void* map) override {
        log(uint32_t(5));log(uint64_t(map));log(rd<uint32_t>(live.pool.b+0x1938));
        if(side)++clears;
        wr<uint64_t>(map,rd<uint64_t>(map)^0xa1704de0);
    }
} env;
MSABI void sceneDelete(void* scene) { env.DeleteScene(scene); }
MSABI void ownedDelete(void* slot) { env.DeleteOwnedData(slot); }
MSABI void generationWarning(const char*,Actor* actor) { env.GenerationExhausted(*actor); }
MSABI void actorDestroy(Actor* actor) { env.DestroyActor(*actor); }
MSABI void uidClear(void* map) { env.ClearUidMap(map); }

void prepare() {
    actorRandom.dirty(&live,sizeof live);
    const unsigned n=unsigned(actorRandom.next()%capacity)+1, free=unsigned(actorRandom.next()%(n+1));
    wr(live.pool.b+0x1910,live.actors);
    wr(live.pool.b+0x1918,free ? live.actors : nullptr);
    wr(live.pool.b+0x1920,free ? live.actors+free-1 : nullptr);
    wr<uint32_t>(live.pool.b+0x1928,n-free);wr<uint32_t>(live.pool.b+0x192c,n);
    wr(live.pool.b+0x1930,live.active);wr(live.pool.b+0x1940,live.inverse);
    wr(live.pool.b+0x7a20,live.flags[0]);wr(live.pool.b+0x7a28,live.flags[1]);wr(live.pool.b+0x79e0,live.extra);
    std::fill_n(live.inverse,capacity,-1);
    unsigned count=0;
    for(unsigned i=0;i<n;++i) {
        wr(live.actors[i].b+0xb8,live.names[i]);
        wr(live.actors[i].b+0xc,i);
        const uint16_t generations[]={0,1,0x7fe,0x7ff,0xffff,uint16_t(actorRandom.next())};
        wr(live.actors[i].b+8,generations[actorRandom.next()%6]);
        uint32_t flags=rd<uint32_t>(live.actors[i].b+0x10)&~uint32_t(0x280);
        if(i<free) wr(live.actors[i].b,i+1<free ? live.actors+i+1 : nullptr);
        else {
            flags|=0x200;
            if(actorRandom.next()&1) { flags|=0x80;live.active[count]=i;live.inverse[i]=int32_t(count++); }
        }
        wr(live.actors[i].b+0x10,flags);
    }
    wr<uint32_t>(live.pool.b+0x1938,count);
}
void creation(bool owned) {
    actorRandom.dirty(&live.creation,sizeof live.creation);
    wr(live.creation.b,actorRandom.next()%4 ? live.assets[actorRandom.next()%3] : nullptr);
    wr(live.creation.b+8,owned && (actorRandom.next()&1) ? live.scene : nullptr);
    wr(live.creation.b+0x10,owned && (actorRandom.next()&1) ? live.owned : nullptr);
}
void run(ts::PeImage& exe,unsigned kind,unsigned index,unsigned alias,bool native) {
    Actor& actor=live.actors[index];
    const double now=std::bit_cast<double>(live.now);
    wr(exe.at(0xc10e6e0),live.now);
    wr(exe.at(0xc0bec50),live.actors);wr(exe.at(0xc0bec6c),rd<uint32_t>(live.pool.b+0x192c));
    const uint32_t offsets[]={0xc,0x14,0x30,0x10};
    const uint32_t* id=alias<4 ? reinterpret_cast<uint32_t*>(actor.b+offsets[alias]) : &live.id;
    void* asset=rd<void*>(live.creation.b);
    switch(kind) {
    case 0:
        live.result=reinterpret_cast<uint64_t>(native ? reinterpret_cast<Creation*(MSABI*)(void*,Creation*)>(exe.at(0x28a7060))(asset,&live.creation) : BuildCreation(asset,&live.creation));break;
    case 1:
        if(native)reinterpret_cast<void(MSABI*)(Creation*)>(exe.at(0x28a8a60))(&live.creation);else DestroyCreation(live.creation,env);break;
    case 2:
        if(native)reinterpret_cast<void(MSABI*)(void*,void*)>(exe.at(0x2960c60))(exe.at(0x9efbfa0),asset);else RetainAsset(asset);break;
    case 3:
        if(native)reinterpret_cast<void(MSABI*)(Actor*,const uint32_t*)>(exe.at(0x28a48a0))(&actor,id);else Reset(actor,id,now);break;
    case 4: {
        auto* input=alias==5 ? reinterpret_cast<Creation*>(actor.b+0x30) : &live.creation;
        if(native)reinterpret_cast<void(MSABI*)(Actor*,const Creation*,const uint32_t*)>(exe.at(0x28a5a40))(&actor,input,id);else Initialize(actor,*input,id,now);break;
    }
    case 5:
        wr(live.component+0x10,&actor);
        if(native)live.result=reinterpret_cast<uint64_t>(reinterpret_cast<uint32_t*(MSABI*)(void*,uint32_t*)>(exe.at(0x29ba730))(live.component,&live.output));
        else { live.output=Id(actor);live.result=reinterpret_cast<uint64_t>(&live.output); }break;
    case 6:
        live.result=reinterpret_cast<uint64_t>(native ? reinterpret_cast<Actor*(MSABI*)(const uint32_t*)>(exe.at(0x28a8970))(&live.id) : Lookup(live.pool,live.id));break;
    case 7:
        live.result=reinterpret_cast<uint64_t>(native ? reinterpret_cast<uint32_t*(MSABI*)(Pool*,uint32_t*,Creation*)>(exe.at(0x2ce5240))(&live.pool,&live.output,&live.creation) : Acquire(live.pool,&live.output,live.creation,now,env));break;
    case 8:
        live.result=native ? reinterpret_cast<bool(MSABI*)(Pool*,Actor*)>(exe.at(0x2ce9260))(&live.pool,&actor) : Free(live.pool,actor,now,env);break;
    case 9:
        if(native)reinterpret_cast<void(MSABI*)(Pool*)>(exe.at(0x2cef7f0))(&live.pool);else ResetPool(live.pool,env);break;
    }
}
}  // namespace

int main() {
    const std::string path=std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe";
    auto exe=ts::PeImage::load(path);
    const auto ucrt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memset",reinterpret_cast<const void*>(ucrt.export_va("memset")));
    exe.patch_jump(0x2af3ee0,reinterpret_cast<void*>(sceneDelete));
    exe.patch_jump(0x29bf510,reinterpret_cast<void*>(ownedDelete));
    exe.patch_jump(0x307e3b0,reinterpret_cast<void*>(generationWarning));
    exe.patch_jump(0x28a4ea0,reinterpret_cast<void*>(actorDestroy));
    exe.patch_jump(0x3096df0,reinterpret_cast<void*>(uidClear));
    constexpr unsigned chains=20000, steps=16;
    for(unsigned chain=0;chain<chains;++chain) {
        prepare();
        for(unsigned step=0;step<steps;++step) {
            if(!rd<uint32_t>(live.pool.b+0x192c))prepare();
            unsigned kind=unsigned(actorRandom.next()%10), index=unsigned(actorRandom.next()%rd<uint32_t>(live.pool.b+0x192c));
            // Reset/Initialize only detached actor fixtures; retain valid free-list pointers for later pool calls.
            if(kind==3 || kind==4) prepare();
            index%=rd<uint32_t>(live.pool.b+0x192c);
            if(kind==8 && !(rd<uint32_t>(live.actors[index].b+0x10)&0x200))kind=7;
            const unsigned alias=unsigned(actorRandom.next()%8);
            creation(kind==1 || kind==7);
            live.id=uint32_t(actorRandom.next());
            if(kind==6 && (actorRandom.next()&1))live.id=Id(live.actors[index]) ^ ((actorRandom.next()%3) ? 0u : 0x100000u);
            if(kind==4 && alias==5)std::memcpy(live.actors[index].b+0x30,live.creation.b,sizeof live.creation.b);
            live.now=actorRandom.next();
            mutateWarning=bool(actorRandom.next()&1);warningGeneration=uint16_t(actorRandom.next());
            shrinkOnDestroy=bool(actorRandom.next()&1);
            if(kind==9 && actorRandom.next()%8==0) { wr<uint32_t>(live.pool.b+0x192c,0);++zeroResets; }
            if(kind==7 && !rd<Actor*>(live.pool.b+0x1918))++emptyAcquires;
            std::memcpy(&before,&live,sizeof live);logs[0].clear();logs[1].clear();
            side=0;run(exe,kind,index,alias,true);std::memcpy(&expected,&live,sizeof live);
            std::memcpy(&live,&before,sizeof live);side=1;run(exe,kind,index,alias,false);
            ++calls[kind];
            if(std::memcmp(&live,&expected,sizeof live) || logs[0]!=logs[1]) {
                if(++failures<8) {
                    const auto* a=reinterpret_cast<const uint8_t*>(&live);const auto* b=reinterpret_cast<const uint8_t*>(&expected);
                    size_t first=0;while(first<sizeof live && a[first]==b[first])++first;
                    std::printf("FAIL chain%u step%u kind%u alias%u first%zx port%02x/native%02x logs%zu/%zu\n",chain,step,kind,alias,first,first<sizeof live?a[first]:0,first<sizeof live?b[first]:0,logs[1].size(),logs[0].size());
                }
            }
            // Standalone reset/initialize specimens deliberately bypass the pool lifecycle; start the next chain clean.
            if(kind==3 || kind==4)prepare();
        }
    }
    for(unsigned kind=0;kind<10;++kind) { std::printf("root%u calls%llu\n",kind,(unsigned long long)calls[kind]);if(!calls[kind])++failures; }
    if(!warnings || !slots || !scenes || !emptyAcquires || !destroys || !clears || !zeroResets)++failures;
    std::printf("actor_pool_oracle %u retained chains/%u calls, warnings%llu/scene%llu/owned%llu/empty%llu/destroy%llu/mapClear%llu/zeroReset%llu, whole-state+order failures%u\n",chains,chains*steps,(unsigned long long)warnings,(unsigned long long)scenes,(unsigned long long)slots,(unsigned long long)emptyAcquires,(unsigned long long)destroys,(unsigned long long)clears,(unsigned long long)zeroResets,failures);
    return failures ? 1 : 0;
}
