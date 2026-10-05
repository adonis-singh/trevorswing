#include "msm2/asset_managers.h"
#include "msm2/asset_queue_identity.h"
#include "msm2/bitmap.h"
#include <cstring>
#include <stdexcept>

namespace msm2::actor {
namespace {
template<class T> void Write(void* p,uint64_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
void Zero(void* p,uint64_t offset,uint64_t bytes) {std::memset(static_cast<uint8_t*>(p)+offset,0,bytes);}
// The AssetManagerBase part every constructor writes (24ec80's without the atexit).
void Base(uint8_t* m,const ActorAssetManagerStatic& source) {
    ConstructUidMap(m+8);
    Write<uint64_t>(m,0x68,0);Write<uint32_t>(m,0x70,UINT32_MAX);Write<uint32_t>(m,0x74,0);
    Zero(m,0x50,16);Write<uint64_t>(m,0x60,0);Write<uint16_t>(m,0x78,0);
    Write(m,0x108,source.immediate);Write(m,0x110,source.initializerSlot);Write(m,0,source.vtable);
}
void SmallMap(uint8_t* p) {  //3093290
    Write<uint64_t>(p,0,0);Write<uint64_t>(p,8,0);Write<uint64_t>(p,0x10,0);Write<uint64_t>(p,0x28,0);Write<uint32_t>(p,0x1c,0);
}
}  // namespace
const std::array<AssetManagerStatic,22> kAssetManagerStatics{{
    {7,0x9efc1f0,0x2502f0,0x2502f0,0x5d22bf8,0x528fa40,0},
    {8,0x9efc5e0,0x250930,0x250930,0x5d24c78,0x528fa80,0},
    {12,0x9efd5a0,0x250f60,0x250f60,0x5d2a8d8,0x528fa90,0},
    {19,0x9efdb60,0x25a200,0x25a200,0x5d2bb80,0x528faa0,0},
    {5,0x9eff460,0x25c410,0x25c410,0x5d2d3a8,0x528fb00,0},
    {3,0x9f0c3a0,0x25dbe0,0x25dbe0,0x5d2ef98,0x528fba0,0},
    {4,0x9f0c520,0x25e030,0x25e030,0x5d2f568,0x528fc50,0},
    {23,0x9f0d110,0x25e350,0x25e350,0x5d31570,0x528fd50,0},
    {24,0x9f10250,0x2647e0,0x2647e0,0x5d3a600,0x5290010,0},
    {0,0x9f103f0,0x264870,0x264870,0x5d3acf8,0x5290020,0},
    {17,0xbd4d3b0,0x264b60,0x2aa3a70,0x5d402a0,0x5290110,0x4d0},
    {9,0x9f15f40,0x264d80,0x264d80,0x5d43fe8,0x52902a0,0},
    {10,0x9f16170,0x264e40,0x264e40,0x5d440f8,0x52902e0,0},
    {6,0x9f16630,0x2653f0,0x2653f0,0x5d46038,0x5290420,0x148},
    {18,0x9f46fe0,0x266360,0x266360,0x5d4c218,0x52906a0,0},
    {14,0x9f6adc0,0x280730,0x280730,0x812c4e8,0x5290d10,0},
    {20,0x9f73fd0,0x281dd0,0x281dd0,0x8131f98,0x5290e60,0},
    {22,0x9f7e6b0,0x2826b0,0x2826b0,0x8134010,0x5290f90,0},
    {11,0xc108d70,0x282930,0x2da0dc0,0x82b6708,0x5291060,0},
    {21,0x9f97dd0,0x282e80,0x282e80,0x82b7ae8,0x52910d0,0},
    {13,0x9f99430,0x2831d0,0x2831d0,0x82b9aa8,0x52911b0,0},
    {16,0x9f9abb0,0x283a70,0x283a70,0x82bcaa0,0x5291220,0},
}};
const AssetManagerStatic& AssetManagerStaticFor(uint32_t rva) {
    for(const auto& s:kAssetManagerStatics)if(s.rva==rva)return s;
    throw std::logic_error("no static asset manager at rva "+std::to_string(rva));
}
int32_t ConstructAssetManager(const AssetManagerStatic& which,void* manager,const ActorAssetManagerStatic& source,
                              const AssetManagerConstants& constants,ActorAssetManagerStaticServices& services) {
    auto* m=static_cast<uint8_t*>(manager);
    Base(m,source);
    switch(which.constructor) {
    case 0x25e030:  // Config: two UID maps, +1f8
        ConstructUidMap(m+0x128);ConstructUidMap(m+0x160);Write<uint32_t>(m,0x1f8,0);break;
    case 0x2653f0:  // Model: 2c88ee0 +130, +160 from 5336fb0, +148/+150/+1a0
        Zero(m,0x130,0x18);std::memcpy(m+0x160,constants.modelDefaults.data(),16);Write<uint64_t>(m,0x148,0);
        Zero(m,0x150,16);Write<uint32_t>(m,0x1a0,0);break;
    case 0x2502f0:Zero(m,0x138,0x28);break;  // AnimClip: 30830c0 +138
    case 0x264d80:  // Material: 2c88ee0 +138, maps +178/+1b0 (30932f0), 3093290 +1e8, +218
        Zero(m,0x138,0x18);ConstructUidMap(m+0x178);ConstructUidMap(m+0x1b0);SmallMap(m+0x1e8);Write<uint32_t>(m,0x218,0);break;
    case 0x250f60:Zero(m,0x144,0x80);break;  // 9efd5a0
    case 0x2831d0:  // VisualEffect: +130, 3093290 +138, +168
        Write<uint32_t>(m,0x130,0);SmallMap(m+0x138);Write<uint32_t>(m,0x168,0);break;
    case 0x280730:Zero(m,0x130,0x28);break;  // SoundBank: 30830c0 +130
    case 0x266360:ConstructUidMap(m+0x118);ConstructUidMap(m+0x150);break;  // NodeGraph
    case 0x25a200:case 0x25e350:Write<uint64_t>(m,0x118,0);break;  // 9efdb60, 9f0d110
    case 0x2826b0:Write<uint32_t>(m,0x118,UINT32_MAX);Zero(m,0x11c,0x80);break;  // Terrain
    case 0x2da0dc0:  // c108d70
        for(uint32_t at:{0x118u,0x120u,0x128u,0x130u})Write<uint64_t>(m,at,0);
        for(uint32_t at=0x248;at<=0x2a0;at+=8)Write<uint64_t>(m,at,0);
        for(uint32_t at=0x2d8;at<=0x310;at+=8)Write<uint64_t>(m,at,0);
        for(uint32_t at=0x358;at<=0x370;at+=8)Write<uint64_t>(m,at,0);
        ConstructUidMap(m+0x380);Zero(m,0x3b8,0x400);Zero(m,0x7b8,0x800);Write<uint32_t>(m,0xfb8,0);
        for(uint32_t at=0xfc8;at<=0x1020;at+=8)Write<uint64_t>(m,at,0);
        for(uint32_t at:{0x1038u,0x1040u,0x1048u})Write<uint64_t>(m,at,0);
        Write(m,0x1030,constants.c108d70SubVtable);m[0x1050]=0;break;
    case 0x2aa3a70:  // bd4d3b0
        for(uint32_t at:{0x120u,0x128u,0x130u,0x138u})Write<uint64_t>(m,at,0);
        Zero(m,0x290,0x18);Write<uint32_t>(m,0x310,0);
        for(uint32_t at:{0x0u,0x8u,0x10u,0x18u,0x20u,0x30u,0x38u})Write<uint64_t>(m,0x3c0+at,0);  //2c88cf0 (+28 kept)
        for(uint32_t at:{0x400u,0x418u,0x430u,0x448u,0x460u})Zero(m,at,0x18);  //2c88ee0
        Zero(m,0x478,0x18);Zero(m,0x490,0x18);
        bitmap::Init(m+0x4d0,0,nullptr);
        Zero(m,0x4f8,0x18);Zero(m,0x510,0x28);Zero(m,0x590,0x18);break;
    default:break;  // AssetManagerBase only
    }
    return services.RegisterDestructor(source.destructor,manager);
}
void DestroyAssetManager(const AssetManagerStatic& which,void* manager,const void* baseVtable) {
    if(which.clearedBitmap)bitmap::Init(static_cast<uint8_t*>(manager)+which.clearedBitmap,0,nullptr);
    DestroyAssetManagerBase(manager,baseVtable);
}
void ClearAssetName(void* record,const char* empty,AssetNameServices& names) {
    auto* r=static_cast<uint8_t*>(record);
    if(r[3]&8)names.DeleteName(*reinterpret_cast<void**>(r+0x10));
    uint64_t word;std::memcpy(&word,r+0x18,8);Write(r,0x18,word&0xffffffffffff003full);
    r[3]&=0xf7;
    Write(r,0x10,empty);
}
namespace {
template<class T> T Read(const void* p,uint64_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
// 2af4460 for `count` records of `stride`, kept at +118; null leaves +118 null.
uint8_t* Records(uint8_t* m,int32_t count,uint64_t stride,uint64_t alignment,uint32_t purpose,AssetManagerInitServices& s) {
    const uint64_t bytes=uint64_t(int64_t(count))*stride;
    auto* records=static_cast<uint8_t*>(s.AllocateAssetStorage(bytes,uint32_t(alignment),s.Text(purpose)));
    Write(m,0x118,records);
    return records;
}
bool Storage(uint8_t* m,uint64_t stride,int32_t count,uint16_t flags,AssetManagerInitServices& s) {
    return InitializeAssetStorage(m,Read<void*>(m,0x118),stride,count,flags,s);
}
}  // namespace
uint64_t HashMapBytes(int32_t count,uint64_t valueBytes) {
    const int64_t product=int64_t(int32_t(uint32_t(count)*4u))*int64_t(0x55555556);
    const int32_t high=int32_t(product>>32);
    const int32_t n=int32_t(uint32_t(high)+(uint32_t(high)>>31)+1u);
    const int64_t even=int64_t(n)&~int64_t(1);
    const int32_t slots=even>8?int32_t(even):8;
    return uint64_t(int64_t(slots))*(valueBytes+8);
}
bool InitializeHashMap(void* map,void* memory,uint64_t bytes,uint64_t valueBytes) {
    auto* m=static_cast<uint8_t*>(map);
    const uint32_t slots=uint32_t(bytes/(valueBytes+8))&0xfffffffeu;
    if(int32_t(slots)<8) {
        for(uint32_t at:{0x0u,0x8u,0x10u,0x30u})Write<uint64_t>(m,at,0);
        Write<uint32_t>(m,0x20,0);
        return false;
    }
    const int64_t count=int32_t(slots);
    Write(m,0,memory);
    Write<uint32_t>(m,0x20,uint32_t(valueBytes));
    auto* values=static_cast<uint8_t*>(memory)+uint64_t(count)*8;
    Write(m,8,values);
    std::memset(memory,0,uint64_t(count)*8);
    std::memset(values,0,uint64_t(count)*valueBytes);
    Write<uint32_t>(m,0x10,0);Write<uint64_t>(m,0x30,0);Write<uint64_t>(m,0x18,0);Write<uint32_t>(m,0x14,slots);
    return true;
}
uint64_t NextRuntimeAssetId(uint32_t& counter) {
    const uint32_t value=__atomic_fetch_add(&counter,1u,__ATOMIC_SEQ_CST);
    return 0xc000000000000000ull|value;
}
namespace {
void ResetMaterialTemplate(uint8_t* r) {  //2aeedc0 with no data: its leading clears, result 0
    for(uint32_t at:{0x40u,0x30u,0x38u,0x48u,0x50u,0x60u,0x58u})Write<uint64_t>(r,at,0);
    Write<uint32_t>(r,0xa0,0);Write<uint32_t>(r,0xa8,0);Write<uint32_t>(r,0xac,0xffff0000u);Write<uint16_t>(r,0xa4,0);
    Zero(r,0x80,0x18);Zero(r,0x68,0x18);r[0xa6]=0;Write<uint64_t>(r,0x98,0);Write<uint16_t>(r,0xb2,0);
}
void ResetAnimSetRecord(uint8_t* r,AssetManagerInitServices& s) {  //28f82b0
    ClearAssetName(r,s.Text(0x52fa863),s);std::memset(r,0,0x120);SetBorrowedAssetName(r,s.Text(0x5d24938),s);
}
void Reset9efdb60Record(uint8_t* r,AssetManagerInitServices& s) {  //29826e0
    if(Read<void*>(r,0x30))s.FreeHeap(Read<void*>(r,0x30),Read<void*>(r,0x40));
    for(uint32_t at:{0x30u,0x38u,0x40u,0x48u})Write<uint64_t>(r,at,0);
    Write<uint32_t>(r,0x50,0);Write<uint64_t>(r,0x68,0);Write<uint32_t>(r,0x70,0);
    for(uint32_t at:{0x100u,0x80u,0x88u,0x90u,0xa8u,0xb0u,0xb8u,0xc0u})Write<uint64_t>(r,at,0);
}
bool HashMapOver(uint8_t* map,int32_t count,uint32_t purpose,AssetManagerInitServices& s) {
    const uint64_t bytes=(HashMapBytes(count,8)+15)&~uint64_t(15);
    void* memory=s.AllocateAssetStorage(bytes,0,s.Text(purpose));
    if(!memory)return false;
    InitializeHashMap(map,memory,bytes,8);
    return true;
}
}  // namespace
bool InitializeAssetManager(uint32_t vf0,void* manager,int32_t capacity,AssetManagerInitServices& s) {
    auto* m=static_cast<uint8_t*>(manager);
    switch(vf0) {
    case 0x2a76610: {  // Level: 0xe8 records named 5d3aaf8 (2a76570)
        auto* records=Records(m,capacity,0xe8,0x80,0x5d3ae00,s);
        if(!records)return false;
        std::memset(records,0,uint64_t(int64_t(capacity))*0xe8);
        for(int32_t i=0;i<capacity;++i) {
            uint8_t* r=Read<uint8_t*>(m,0x118)+uint64_t(i)*0xe8;
            SetBorrowedAssetName(r,s.Text(0x5d3aaf8),s);
            for(uint32_t at:{0x30u,0x38u,0x40u})Write<uint64_t>(r,at,0);
            Write<uint32_t>(r,0x48,0);
            for(uint32_t at=0x54;at<=0xd8;at+=(at==0x54?0xc:8))Write<uint64_t>(r,at,0);
        }
        return Storage(m,0xe8,capacity,0,s);
    }
    case 0x2db6fa0: {  // UberModel: 0x180 records, loaded callback 2db70e0 at +b0
        auto* records=Records(m,capacity,0x180,0x80,0x82b7bf8,s);
        if(!records)return false;
        std::memset(records,0,uint64_t(int64_t(capacity))*0x180);
        if(!Storage(m,0x180,capacity,0,s))return false;
        Write(m,0xb0,s.Identity(0x2db70e0));
        return true;
    }
    case 0x2a086e0: {  // 9f0d110: 0xe8 records
        auto* records=Records(m,capacity,0xe8,0x80,0x5d31678,s);
        if(!records)return false;
        std::memset(records,0,uint64_t(int64_t(capacity))*0xe8);
        return Storage(m,0xe8,capacity,0,s);
    }
    case 0x2e35330: {  // ZoneCover: capacity at +120, 0x30 records (no clear; 2e35320 per record is a RET)
        Write<int32_t>(m,0x120,capacity);
        if(!Records(m,capacity,0x30,0,0x82bcbb0,s))return false;
        return Storage(m,0x30,capacity,0,s);
    }
    case 0x2d54560: {  // WwiseLookup: one 0x50 record, then Events.wwiselookup
        auto* records=Records(m,1,0x50,0x80,0x81320c8,s);
        if(!records)return false;
        std::memset(records,0,0x50);
        const bool ok=Storage(m,0x50,capacity<1?capacity:1,2,s);
        if(ok) {
            uint64_t id=0;
            msm2::assets::PathIdentity(&id,s.Text(0x81320a8));
            Write(m,0x118,s.Acquire(m,id,nullptr,nullptr,nullptr,nullptr,0));
        }
        return ok;
    }
    case 0x29b2dc0: {  // Cinematic2: default record bae3990 (298caf0), 0x180 records (298ef00), callback 29ab910 at +b0
        uint8_t* fallback=s.Global(0xbae3990,0x180);
        ClearAssetName(fallback,s.Text(0x52fa863),s);
        std::memset(fallback,0,0x180);
        SetBorrowedAssetName(fallback,s.Text(0x5d2c8c0),s);
        fallback[3]|=0x80;
        auto* records=Records(m,capacity,0x180,0x80,0x5d2d4b8,s);
        if(!records)return false;
        std::memset(records,0,uint64_t(int64_t(capacity))*0x180);
        for(int32_t i=0;i<capacity;++i) {
            uint8_t* r=Read<uint8_t*>(m,0x118)+uint64_t(i)*0x180;
            ClearAssetName(r,s.Text(0x52fa863),s);
            std::memset(r,0,0x180);
            SetBorrowedAssetName(r,s.Text(0x5d2c8c0),s);
        }
        if(!Storage(m,0x180,capacity,0,s))return false;
        Write(m,0xb0,s.Identity(0x29ab910));
        return true;
    }
    case 0x28f82f0: {  // AnimSet: default record ba9ecf0 (28f59e0), shared object ba9ee10 (28f5a30), 0x120 records
        uint8_t* fallback=s.Global(0xba9ecf0,0x120);
        ClearAssetName(fallback,s.Text(0x52fa863),s);std::memset(fallback,0,0x120);
        SetBorrowedAssetName(fallback,s.Text(0x5d24938),s);fallback[3]|=0x80;
        uint8_t* shared=s.Global(0xba9ee10,0x148);
        ClearAssetName(shared,s.Text(0x52fa863),s);std::memset(shared,0,0xd0);
        Write<uint64_t>(shared,0x142,0);Write<uint32_t>(shared,0x14a,0);Write<uint16_t>(shared,0x14e,0);
        Write<uint16_t>(shared,0xd0,0xffff);Zero(shared,0xd2,0x70);
        __atomic_fetch_add(reinterpret_cast<uint32_t*>(shared+4),1u,__ATOMIC_SEQ_CST);
        shared[3]&=0xfa;Write<uint16_t>(shared,0,0x104);
        SetBorrowedAssetName(shared,s.Text(0x5d24bd8),s);
        Write(shared,8,NextRuntimeAssetId(*reinterpret_cast<uint32_t*>(s.Global(0xa0160e4,4))));
        Write(shared,0x38,s.AllocateAssetStorage(0x600,8,s.Text(0x5d24bf0)));
        s.InitializeSection(shared+0x120,0x50);
        shared[3]|=0x80;
        auto* records=Records(m,capacity,0x120,0x80,0x5d24d80,s);
        if(!records)return false;
        std::memset(records,0,uint64_t(int64_t(capacity))*0x120);
        for(int32_t i=0;i<capacity;++i)ResetAnimSetRecord(Read<uint8_t*>(m,0x118)+uint64_t(i)*0x120,s);
        return Storage(m,0x120,capacity,0,s);
    }
    case 0x2bc1590: {  // NodeGraph: 0x180 records (not kept at +118), hash maps +118 and +150
        const uint64_t bytes=uint64_t(int64_t(capacity))*0x180;
        auto* records=static_cast<uint8_t*>(s.AllocateAssetStorage(bytes,8,s.Text(0x5d4c320)));
        if(!records)return false;
        std::memset(records,0,bytes);
        if(!InitializeAssetStorage(m,records,0x180,capacity,0,s))return false;
        if(!HashMapOver(m+0x118,capacity,0x5d4c338,s))return false;
        return HashMapOver(m+0x150,capacity,0x5d4c360,s);
    }
    case 0x2982fa0: {  // 9efdb60: 0x108 records (29826e0), default record at +120
        auto* records=Records(m,capacity,0x108,0x40,0x5d2bc88,s);
        if(!records)return false;
        std::memset(records,0,uint64_t(int64_t(capacity))*0x108);
        for(int32_t i=0;i<capacity;++i)Reset9efdb60Record(Read<uint8_t*>(m,0x118)+uint64_t(i)*0x108,s);
        Reset9efdb60Record(m+0x120,s);m[0x123]|=0x80;
        return Storage(m,0x108,capacity,0,s);
    }
    case 0x2aebd80: {  // MaterialTemplate: 0x100 records copied from the default bd51680, index array +130, list +120
        auto* records=Records(m,capacity,0x100,0x40,0x5d442d8,s);
        if(!records)return false;
        Write(m,0x130,s.AllocateAssetStorage(uint64_t(int64_t(capacity))*2,0x40,s.Text(0x5d442d8)));
        Write<uint16_t>(m,0x138,0);
        {  //2960c80
            const uint64_t bytes=uint64_t(int64_t(capacity))*8;
            void* list=s.AllocateAssetStorage(bytes,0x40,s.Text(0x5d29fb0));
            Write(m,0x120,list);
            if(!list)return false;
            std::memset(list,0,bytes);
            Write<uint32_t>(m,0x128,0);
        }
        uint8_t* fallback=s.Global(0xbd51680,0x100);
        SetBorrowedAssetName(fallback,s.Text(0x5d442f0),s);fallback[3]|=0x80;
        ResetMaterialTemplate(fallback);
        std::memset(Read<uint8_t*>(m,0x118),0,uint64_t(int64_t(capacity))<<8);
        for(int32_t i=0;i<capacity;++i) {
            uint8_t* r=Read<uint8_t*>(m,0x118)+uint64_t(i)*0x100;
            std::memcpy(r,fallback,0x100);r[3]&=0x7f;
        }
        return Storage(m,0x100,capacity,0,s);
    }
    default:
        throw std::logic_error("asset manager vf0 "+std::to_string(vf0)+" is not ported");
    }
}
}  // namespace msm2::actor
