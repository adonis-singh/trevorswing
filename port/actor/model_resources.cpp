#include "msm2/model_resources.h"
#include "msm2/bitmap.h"
#include <array>
#include <atomic>
#include <bit>
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
uint64_t Signed(int32_t value) {return uint64_t(int64_t(value));}
}
int32_t ConstructModelAssetManager(void* manager,const ActorAssetManagerStatic& source,
                                  std::span<const uint8_t,16> constants,ActorAssetManagerStaticServices& services) {
    auto* out=static_cast<uint8_t*>(manager);
    ConstructUidMap(out+8);
    Write<uint64_t>(out+0x68,0);Write<uint32_t>(out+0x70,UINT32_MAX);Write<uint32_t>(out+0x74,0);
    std::memset(out+0x50,0,16);Write<uint64_t>(out+0x60,0);Write<uint16_t>(out+0x78,0);
    Write(out+0x108,source.immediate);Write(out+0x110,source.initializerSlot);Write(out,source.vtable);
    std::memset(out+0x130,0,24);  //2c88ee0, complete three-pointer GPU registry constructor
    std::memcpy(out+0x160,constants.data(),16);
    Write<uint64_t>(out+0x148,0);std::memset(out+0x150,0,16);Write<uint32_t>(out+0x1a0,0);
    return services.RegisterDestructor(source.destructor,manager);
}
void InitializeModelRecord(void* record,const void* actualDefaultRecord) {
    auto* out=static_cast<uint8_t*>(record);
    const auto* source=static_cast<const uint8_t*>(actualDefaultRecord);
    //2b044b0 loads/stores each16-byte block in order, including aliased records.
    for(size_t offset=0;offset<0x1c0;offset+=16) {
        std::array<uint8_t,16> block;
        std::memcpy(block.data(),source+offset,block.size());
        std::memcpy(out+offset,block.data(),block.size());
    }
    out[3]&=0x7f;
}
bool InitializeModelAssetManager(void* manager,int32_t capacity,const ModelGpuSettings& settings,
                                 const void* actualDefaultRecord,ModelAssetManagerServices& services) {
    auto* out=static_cast<uint8_t*>(manager);
    const uint64_t recordBytes=Signed(capacity)*0x1c0,pointerBytes=Signed(capacity)*8;
    out[0x1a4]=1;
    void* records=services.AllocateAssetStorage(recordBytes,0x40,"ModelManager");
    Write(out+0x118,records);
    if(!records)return false;
    Write(out+0x120,reinterpret_cast<void*>(uintptr_t(records)+recordBytes));
    void* pointers=services.AllocateAssetStorage(pointerBytes,0x40,"ModelManager");
    Write(out+0x128,pointers);
    if(!pointers)return false;
    if(settings.enabled) {
        const int32_t budget=settings.budget,prefix=settings.prefix;
        const int32_t remaining=std::bit_cast<int32_t>(uint32_t(0x40000)-uint32_t(prefix));
        const int32_t count=budget<remaining?budget:remaining;
        const int32_t total=std::bit_cast<int32_t>(uint32_t(count)+uint32_t(prefix));
        if(!services.InitializeGpuRegistry(out+0x130,0x40,total,
                "GpuRegistry/Model Subset Gpu Registry",nullptr,nullptr))return false;
        const uint64_t p=Signed(prefix);
        const uint64_t top=((p+0x3ffff)>>15)&0x1fffffffffff8;
        const uint64_t middle=((p+0xfff)>>9)&0x7ffffffffffff8;
        const uint64_t leaves=((p+0x3f)>>3)&0x1ffffffffffffff8;
        void* backing=services.AllocateAssetStorage(top+middle+leaves,8,"Model Subset Gpu Registry");
        std::atomic_ref<uint32_t>(*reinterpret_cast<uint32_t*>(out+0x1a0)).exchange(0,std::memory_order_seq_cst);  //3083330
        bitmap::Init(out+0x148,prefix,backing);
        Write(out+0x170,prefix);Write<int32_t>(out+0x178,count);Write<uint32_t>(out+0x174,0);
        void* entries=services.AllocateAssetStorage(0x8000,0x40,"Model Subset Gpu Registry");
        Write<uint32_t>(out+0x188,0);Write(out+0x180,entries);
        const uint64_t indexBytes=Signed(total)*16;
        void* indices=services.AllocateAssetStorage(indexBytes,0x40,"Model Subset Gpu Registry");
        Write(out+0x190,indices);std::memset(indices,0,size_t(indexBytes));
        const uint64_t lookupBytes=Signed(total)*4;
        void* lookup=services.AllocateAssetStorage(lookupBytes,8,"Model Subset Gpu Registry");
        Write(out+0x198,lookup);
        //3133b60 fills full qwords, rounding even a four-byte last entry up to8.
        const int64_t words=std::bit_cast<int64_t>(lookupBytes+7)>>3;
        auto* word=static_cast<uint8_t*>(lookup);
        for(int64_t i=0;i<words;++i)Write<uint64_t>(word+uint64_t(i)*8,UINT64_MAX);
        bitmap::Set(out+0x148,0);
    }
    if(!InitializeAssetStorage(out,Read<void*>(out+0x118),0x1c0,capacity,0x82,services))return false;
    services.BuildDefaultModels();
    std::memset(Read<void*>(out+0x118),0,size_t(recordBytes));
    auto* record=Read<uint8_t*>(out+0x118);
    for(int64_t i=0;i<capacity;++i,record+=0x1c0)InitializeModelRecord(record,actualDefaultRecord);
    std::memset(Read<void*>(out+0x128),0,size_t(pointerBytes));
    return true;
}
}  // namespace msm2::actor
