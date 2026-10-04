#include "msm2/settings.h"
#include "msm2/strings.h"
#include <algorithm>
#include <cstring>

namespace msm2::settings {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
void* Context(const uint8_t* bytes,uint32_t offset,AssetSettingsEnv& env) {
    void* context=Read<void*>(bytes+offset);return context?context:env.DefaultContext();
}
//316a2b0 selects context before hashing/copying; native string allocation remains required.
void Name(HeapTemplate& heap,const char* name,AssetSettingsEnv& env) {
    void* context=Context(heap.b,0x58,env);
    if(name)SetString(heap.b,name,uint32_t(std::strlen(name)),NameHash(name),context,false,env);
}
//2fdd7b0/660/330/e80/510 +2fde110/190: clear, reread outer context, then full template initialization.
void Child(EngineAllocatorSettings& settings,unsigned index,AssetSettingsEnv& env) {
    auto& heap=*reinterpret_cast<HeapTemplate*>(settings.b+index*0x60);
    ClearHeapTemplate(heap,env);
    void* context=Context(settings.b,0x2d0,env);
    InitializeHeapTemplate(heap,context,env);
    constexpr uint64_t alignment[]{8,4,16,16,8,16,16};
    constexpr uint32_t flags[]{0x420,0xc0,0x4660,0x4e0,0x80,0x40,0x40};
    constexpr const char* names[]{"DynamicHeap","DDLHeap","AssetHeap","PhysicsHeap","ComponentHeap","SoundBankAlloc","SoundAlloc"};
    Write(heap.b+0x18,alignment[index]);Write(heap.b+0x14,flags[index]);
    if(index==0 || index==4)Write<uint32_t>(heap.b+0x50,0x6978);
    if(index==2)Write<uint32_t>(heap.b+0x50,0x4000);
    Name(heap,names[index],env);
    if(index==2)Write<uint64_t>(heap.b+0x20,64);
    constexpr uint16_t dynamic[]{8,16,24,32,48,64,96,128,160,192,256,384,672,816};
    constexpr uint16_t component[]{96,128,192,256,400,512,672,816,1024};
    if(index==0) {
        Write<uint32_t>(heap.b+0x2c,0x3e19999a);
        for(unsigned i=0;i<std::size(dynamic);++i)Write(heap.b+0x30+i*2,dynamic[i]);
    } else if(index==3) {
        Write<uint32_t>(heap.b+0x2c,0x3ba3d70a);Write<uint16_t>(heap.b+0x30,48);
    } else if(index==4) {
        Write<uint32_t>(heap.b+0x2c,0x3e4ccccd);
        for(unsigned i=0;i<std::size(component);++i)Write(heap.b+0x30+i*2,component[i]);
    }
    Write<uint32_t>(heap.b+0x10,index==0 || index==6?1:0);
}
}
void ReserveStructArray(void* array,uint32_t count,uint32_t* capacity,uint32_t stride,uint32_t requested,
                        void* metadata,void* context,StructArrayEnv& env) {
    if(requested<=*capacity)return;
    auto* header=static_cast<uint8_t*>(array);
    void* old=const_cast<void*>(msm2::RelativeData(array));
    const uint32_t bytes=stride*requested;
    if(Read<uint64_t>(array)>>63) {
        void* memory=env.Allocate(context,bytes,"Dynamic Array Struct Reserve",0);
        for(uint32_t i=0;i<count;++i) {
            const uint32_t offset=i*stride;
            void* destination=static_cast<uint8_t*>(memory)+offset;
            env.Construct(Read<void*>(static_cast<uint8_t*>(metadata)+0xc8),destination);
            env.Copy(Read<void*>(static_cast<uint8_t*>(metadata)+0xd0),destination,static_cast<uint8_t*>(old)+offset);
        }
        Write(header,memory);
        const uint32_t oldBytes=count*stride;
        if(oldBytes)std::memset(old,0xfe,oldBytes);
    } else Write(header,env.Reallocate(context,bytes,"Dynamic Array Struct Reserve",0,old));
    *capacity=requested;
}
uint32_t AppendStructArray(void* array,uint32_t* count,uint32_t* capacity,uint32_t stride,
                           void* metadata,void* context,StructArrayEnv& env) {
    const uint32_t current=*count,available=*capacity;
    if(current==available)ReserveStructArray(array,current,capacity,stride,available+std::max(available,4u),metadata,context,env);
    auto* rows=static_cast<uint8_t*>(const_cast<void*>(msm2::RelativeData(array)));
    const uint32_t offset=stride*(*count);
    if(stride)std::memset(rows+offset,0,stride);
    const uint32_t index=*count;*count=index+1;return index;
}
HeapTemplate* ConstructHeapTemplate(HeapTemplate& heap) {
    Write<uint64_t>(heap.b,0);Write<uint64_t>(heap.b+8,0);
    std::memset(heap.b+0x30,0,0x20);Write<uint64_t>(heap.b+0x58,0);return &heap;
}
void ClearHeapTemplate(HeapTemplate& heap,AssetSettingsEnv& env) {
    ClearScalarString(heap.b,Context(heap.b,0x58,env),env);
}
bool ResetHeapTemplate(HeapTemplate& heap,AssetSettingsEnv& env) {
    if(!Read<void*>(heap.b+0x58))Write(heap.b+0x58,env.DefaultContext());
    Write<uint64_t>(heap.b,0);Write<uint64_t>(heap.b+8,0);std::memset(heap.b+0x30,0,0x20);
    SetString(heap.b,"",0,0,Context(heap.b,0x58,env),false,env);
    Write<uint64_t>(heap.b+0x10,0);Write<uint64_t>(heap.b+0x18,8);Write<uint64_t>(heap.b+0x20,8);
    Write<uint32_t>(heap.b+0x28,0x1000);Write<uint32_t>(heap.b+0x2c,0);
    std::memset(heap.b+0x30,0,0x20);Write<uint32_t>(heap.b+0x50,0);return true;
}
bool InitializeHeapTemplate(HeapTemplate& heap,void* context,AssetSettingsEnv& env) {
    ClearHeapTemplate(heap,env);Write(heap.b+0x58,context);return ResetHeapTemplate(heap,env);
}
EngineAllocatorSettings* ConstructEngineAllocatorSettings(EngineAllocatorSettings& settings) {
    for(unsigned i=0;i<7;++i)ConstructHeapTemplate(*reinterpret_cast<HeapTemplate*>(settings.b+i*0x60));
    Write<uint64_t>(settings.b+0x2d0,0);return &settings;
}
bool ResetEngineAllocatorSettings(EngineAllocatorSettings& settings,AssetSettingsEnv& env) {
    if(!Read<void*>(settings.b+0x2d0))Write(settings.b+0x2d0,env.DefaultContext());
    for(unsigned i=0;i<7;++i)Child(settings,i,env);
    constexpr uint32_t fractions[]{0x3f400000,0x3f666666,0x3f400000,0x3f6b851f,0x3f59999a,0x3f733333};
    for(unsigned i=0;i<std::size(fractions);++i)Write(settings.b+0x2b8+i*4,fractions[i]);
    Write<uint32_t>(settings.b+0x2a0,28);Write<uint32_t>(settings.b+0x2a4,0x400);
    Write<uint32_t>(settings.b+0x2a8,36);Write<uint32_t>(settings.b+0x2ac,0x8000);
    Write<uint16_t>(settings.b+0x2b0,0x100);Write<uint32_t>(settings.b+0x2b4,0);return true;
}
bool InitializeEngineAllocatorSettings(EngineAllocatorSettings& settings,void* context,AssetSettingsEnv& env) {
    for(unsigned i=0;i<7;++i)ClearHeapTemplate(*reinterpret_cast<HeapTemplate*>(settings.b+i*0x60),env);
    Write(settings.b+0x2d0,context);return ResetEngineAllocatorSettings(settings,env);
}
AllocationLimit* ConstructAllocationLimit(AllocationLimit& limit) {
    Write<uint64_t>(limit.b,0);Write<uint64_t>(limit.b+8,0);Write<uint64_t>(limit.b+0x18,0);return &limit;
}
bool ResetAllocationLimit(AllocationLimit& limit,AssetSettingsEnv& env) {
    void* context=Read<void*>(limit.b+0x18);
    if(!context) {context=env.DefaultContext();Write(limit.b+0x18,context);}
    Write<uint64_t>(limit.b,0);Write<uint64_t>(limit.b+8,0);
    if(!context)context=env.DefaultContext();
    ClearScalarString(limit.b,context,env);
    Write<uint64_t>(limit.b,0);Write<uint64_t>(limit.b+8,0);Write<uint64_t>(limit.b+0x10,0);return true;
}
void InitializeAllocationLimit(AllocationLimit& limit,void* context,AssetSettingsEnv& env) {
    ClearScalarString(limit.b,Context(limit.b,0x18,env),env);
    Write(limit.b+0x18,context);ResetAllocationLimit(limit,env);
}
SystemMemorySettings* ConstructSystemMemorySettings(SystemMemorySettings& settings) {
    Write<uint64_t>(settings.b+0x30,0);std::memset(settings.b,0,16);Write<uint64_t>(settings.b+0x30,0);return &settings;
}
namespace {
//316cab0/316de60 retain the first resolved row pointer while callbacks can change the live count.
void ClearLimitNames(SystemMemorySettings& settings,AssetSettingsEnv& env) {
    auto* rows=static_cast<uint8_t*>(const_cast<void*>(msm2::RelativeData(settings.b)));
    uint32_t index=0;
    while(index<Read<uint32_t>(settings.b+8)) {
        auto* row=rows+uint64_t(index)*32;
        ClearScalarString(row,Context(row,0x18,env),env);++index;
    }
}
void MemoryScalars(SystemMemorySettings& settings) {
    for(unsigned offset:{0x10u,0x18u,0x20u})Write<uint64_t>(settings.b+offset,0);
    Write<uint16_t>(settings.b+0x28,0);settings.b[0x2a]=0;Write<uint32_t>(settings.b+0x2c,0x3f7d2f1b);
}
}
void ClearSystemMemorySettings(SystemMemorySettings& settings,AssetSettingsEnv& env) {
    ClearLimitNames(settings,env);
    void* context=Read<void*>(settings.b+0x30);Write<uint32_t>(settings.b+8,0);
    if(!context)context=env.DefaultContext();
    //30c1310 frees only positive absolute storage; relative borrowed arrays preserve pointer/capacity.
    const uint64_t pointer=Read<uint64_t>(settings.b);
    if(pointer && !(pointer>>63)) {
        auto* rows=const_cast<void*>(msm2::RelativeData(settings.b));
        const uint32_t bytes=Read<uint32_t>(settings.b+8)*32;
        if(bytes)std::memset(rows,0,bytes);
        Write<uint32_t>(settings.b+8,0);ClearString(settings.b,context,env);
        Write<uint32_t>(settings.b+8,0);Write<uint32_t>(settings.b+0xc,0);
    }
}
bool ResetSystemMemorySettings(SystemMemorySettings& settings,AssetSettingsEnv& env) {
    if(!Read<void*>(settings.b+0x30))Write(settings.b+0x30,env.DefaultContext());
    std::memset(settings.b,0,16);
    //316de60 sees the freshly initialized, empty array before the scalar writes.
    MemoryScalars(settings);return true;
}
bool InitializeSystemMemorySettings(SystemMemorySettings& settings,void* context,AssetSettingsEnv& env) {
    ClearSystemMemorySettings(settings,env);Write(settings.b+0x30,context);return ResetSystemMemorySettings(settings,env);
}
}  //namespace msm2::settings
