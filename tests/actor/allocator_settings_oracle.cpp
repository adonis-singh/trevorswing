// Actor heap configuration defaults: original parents and string bodies remain intact; heap/context are required services.
#include "msm2/settings.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace msm2::settings;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t rng=0x4163746f72486561;
uint64_t Random() {rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n--)*b++=uint8_t(Random());}
EngineAllocatorSettings object;
std::array<uint8_t,64> contexts;
std::array<std::array<uint8_t,64>,64> allocations;
struct Call {uint8_t kind;void* context;void* allocation;uint64_t bytes;uint32_t align;std::string name;bool operator==(const Call&) const=default;};
std::vector<Call> calls;
unsigned mutation,allocated,freed,defaults;
struct Env final : AssetSettingsEnv {
    [[noreturn]] void Fatal(Reader&,const char*) override {std::abort();}
    [[noreturn]] void DivisionFault(Reader&) override {std::abort();}
    void* DefaultContext() override {
        ++defaults;calls.push_back({0,nullptr,nullptr,defaults,0,{}});
        if(mutation==1)Write<void*>(object.b+0x2d0,contexts.data()+16);
        if(mutation==2)Write<void*>(object.b+0x58,nullptr);
        return mutation==3 && defaults%2?nullptr:contexts.data();
    }
    void* Allocate(void* context,uint64_t bytes,const char* name,uint32_t align) override {
        if(bytes>64 || allocated>=allocations.size())std::abort();
        void* result=allocations[allocated++].data();calls.push_back({1,context,result,bytes,align,name});
        if(mutation==4)Write<void*>(object.b+0x2d0,nullptr);
        if(mutation==5)Write<void*>(object.b+0x58,contexts.data()+32);
        return result;
    }
    void Free(void* context,void* pointer) override {
        ++freed;calls.push_back({2,context,pointer,freed,0,{}});
        if(mutation==6)Write<void*>(object.b+0x2d0,nullptr);
        if(mutation==7)Write<void*>(object.b+0x58,nullptr);
        if(mutation==8 && freed==1)Write<void*>(object.b+0x60,allocations[48].data());
    }
} env;
AssetSettingsEnv* activeEnv=&env;
void* MSABI NativeDefault() {return activeEnv->DefaultContext();}
void* MSABI NativeAllocate(void* context,uint64_t bytes,const char* name,uint32_t align) {return activeEnv->Allocate(context,bytes,name,align);}
void MSABI NativeFree(void* context,void* p) {activeEnv->Free(context,p);}

struct alignas(8) MemoryFixture {
    SystemMemorySettings settings;
    AllocationLimit limit;
    std::array<uint8_t,32> guard;
    std::array<AllocationLimit,8> rows,alternate;
} memory;
struct MemoryEnv final : AssetSettingsEnv {
    unsigned mode=0,defaultCalls=0,freeCalls=0;
    [[noreturn]] void Fatal(Reader&,const char*) override {std::abort();}
    [[noreturn]] void DivisionFault(Reader&) override {std::abort();}
    void* Allocate(void*,uint64_t,const char*,uint32_t) override {std::abort();}
    void* DefaultContext() override {
        ++defaultCalls;calls.push_back({0,nullptr,nullptr,defaultCalls,0,{}});
        if(mode==1)Write<void*>(memory.settings.b+0x30,contexts.data()+16);
        if(mode==2)Write<uint32_t>(memory.settings.b+8,2);
        if(mode==3)Write<void*>(memory.limit.b+0x18,contexts.data()+32);
        return mode==4 && defaultCalls%2?nullptr:contexts.data();
    }
    void Free(void* context,void* pointer) override {
        ++freeCalls;calls.push_back({2,context,pointer,freeCalls,0,{}});
        if(mode==5 && freeCalls==1)Write<uint32_t>(memory.settings.b+8,6);
        if(mode==6 && freeCalls==1)Write<uint32_t>(memory.settings.b+8,0);
        if(mode==7 && freeCalls==1)Write<void*>(memory.settings.b,memory.alternate.data());
        if(mode==8)Write<void*>(memory.settings.b+0x30,nullptr);
        if(mode==9)Write<uint32_t>(memory.settings.b+0xc,7);
    }
} memoryEnv;
void MemoryChecks(ts::PeImage& exe) {
    auto rowCtor=reinterpret_cast<AllocationLimit*(MSABI*)(AllocationLimit*)>(exe.at(0x316aa60));
    auto rowReset=reinterpret_cast<bool(MSABI*)(AllocationLimit*)>(exe.at(0x316a5b0));
    auto rowInit=reinterpret_cast<void(MSABI*)(AllocationLimit*,void*)>(exe.at(0x316ac20));
    auto systemCtor=reinterpret_cast<SystemMemorySettings*(MSABI*)(SystemMemorySettings*)>(exe.at(0x316aa90));
    auto systemReset=reinterpret_cast<bool(MSABI*)(SystemMemorySettings*)>(exe.at(0x316d040));
    auto systemClear=reinterpret_cast<void(MSABI*)(SystemMemorySettings*)>(exe.at(0x316cab0));
    auto systemInit=reinterpret_cast<bool(MSABI*)(SystemMemorySettings*,void*)>(exe.at(0x316aca0));
    activeEnv=&memoryEnv;rng=0x53797374656d4d65;
    uint64_t checks=0,freeCount=0,defaultCount=0,borrowed=0;
    for(unsigned trial=0;trial<28000;++trial) {
        const unsigned family=trial%7;memoryEnv.mode=trial%10;Dirty(&memory,sizeof memory);
        auto initRow=[&](AllocationLimit& row,unsigned index) {
            Write<void*>(row.b,trial%4==0?nullptr:trial%4==1?reinterpret_cast<void*>(0x8000000000000020ull):allocations[40+index].data());
            Write<void*>(row.b+0x18,trial%3==0?nullptr:contexts.data()+16);
        };
        initRow(memory.limit,0);
        for(unsigned i=0;i<8;++i) {initRow(memory.rows[i],i);initRow(memory.alternate[i],i);}
        const bool loan=trial%4==0;
        if(loan) {const auto offset=uintptr_t(memory.rows.data())-uintptr_t(memory.settings.b);Write<uint64_t>(memory.settings.b,0x8000000000000000ull|uint32_t(offset));++borrowed;}
        else Write<void*>(memory.settings.b,memory.rows.data());
        Write<uint32_t>(memory.settings.b+8,trial%5);Write<uint32_t>(memory.settings.b+12,8);
        Write<void*>(memory.settings.b+0x30,trial%3==0?nullptr:contexts.data()+48);
        void* context=trial%7==0?nullptr:contexts.data()+32;
        const auto saved=memory;
        calls.clear();memoryEnv.defaultCalls=memoryEnv.freeCalls=0;bool expectedResult=true;void* expectedPointer=nullptr;
        if(family==0)expectedPointer=rowCtor(&memory.limit);
        else if(family==1)expectedResult=rowReset(&memory.limit);
        else if(family==2)rowInit(&memory.limit,context);
        else if(family==3)expectedPointer=systemCtor(&memory.settings);
        else if(family==4)expectedResult=systemReset(&memory.settings);
        else if(family==5)systemClear(&memory.settings);
        else expectedResult=systemInit(&memory.settings,context);
        const auto expected=memory;const auto expectedCalls=calls;
        const unsigned expectedDefaults=memoryEnv.defaultCalls,expectedFrees=memoryEnv.freeCalls;
        memory=saved;calls.clear();memoryEnv.defaultCalls=memoryEnv.freeCalls=0;bool result=true;void* pointer=nullptr;
        if(family==0)pointer=ConstructAllocationLimit(memory.limit);
        else if(family==1)result=ResetAllocationLimit(memory.limit,memoryEnv);
        else if(family==2)InitializeAllocationLimit(memory.limit,context,memoryEnv);
        else if(family==3)pointer=ConstructSystemMemorySettings(memory.settings);
        else if(family==4)result=ResetSystemMemorySettings(memory.settings,memoryEnv);
        else if(family==5)ClearSystemMemorySettings(memory.settings,memoryEnv);
        else result=InitializeSystemMemorySettings(memory.settings,context,memoryEnv);
        checks+=6;
        if(result!=expectedResult || pointer!=expectedPointer || std::memcmp(&memory,&expected,sizeof memory) ||
           calls!=expectedCalls || memoryEnv.defaultCalls!=expectedDefaults || memoryEnv.freeCalls!=expectedFrees) {
            std::printf("FAIL SystemMemory trial%u family%u mutation%u result%d/%d state%d calls%zu/%zu\n",trial,family,memoryEnv.mode,result,expectedResult,std::memcmp(&memory,&expected,sizeof memory)!=0,calls.size(),expectedCalls.size());
            const auto* actual=reinterpret_cast<const uint8_t*>(&memory);const auto* wanted=reinterpret_cast<const uint8_t*>(&expected);
            for(unsigned i=0;i<sizeof memory;++i)if(actual[i]!=wanted[i])std::printf("+%x %02x/%02x\n",i,actual[i],wanted[i]);
            std::exit(1);
        }
        freeCount+=memoryEnv.freeCalls;defaultCount+=memoryEnv.defaultCalls;
    }
    if(!freeCount || !defaultCount || !borrowed)std::abort();
    std::printf("SystemMemory:28000 original roots/%llu whole rows/guards/context/order checks0;free%llu defaults%llu borrowed%llu\n",(unsigned long long)checks,(unsigned long long)freeCount,(unsigned long long)defaultCount,(unsigned long long)borrowed);
}

struct alignas(8) StructArrayFixture {
    std::array<uint8_t,16> header;
    std::array<uint8_t,0x108> metadata;
    std::array<uint8_t,1024> rows,replacement;
    std::array<uint8_t,32> guard;
} arrayFixture;
void MSABI ArrayCtor(void*);
void MSABI ArrayCopy(void*,const void*);
void MSABI ArrayAlternateCopy(void*,const void*);
struct ArrayStorageEnv final : AssetSettingsEnv,StructArrayEnv {
    unsigned mode=0,constructed=0,copied=0;
    [[noreturn]] void Fatal(Reader&,const char*) override {std::abort();}
    [[noreturn]] void DivisionFault(Reader&) override {std::abort();}
    void* DefaultContext() override {std::abort();}
    void Free(void*,void*) override {std::abort();}
    void* Allocate(void* context,uint64_t bytes,const char* name,uint32_t align) override {
        if(bytes>arrayFixture.replacement.size())std::abort();
        calls.push_back({1,context,arrayFixture.replacement.data(),bytes,align,name});
        if(mode==1)Write<uint32_t>(arrayFixture.header.data()+8,1);
        if(mode==2)Write<uint32_t>(arrayFixture.header.data()+12,7);
        return arrayFixture.replacement.data();
    }
    void* Reallocate(void* context,uint64_t bytes,const char* name,uint32_t align,void* old) override {
        if(bytes>arrayFixture.replacement.size())std::abort();
        calls.push_back({3,context,old,bytes,align,name});
        std::memcpy(arrayFixture.replacement.data(),old,64);
        if(mode==1)Write<uint32_t>(arrayFixture.header.data()+8,1);
        if(mode==2)Write<uint32_t>(arrayFixture.header.data()+12,7);
        return arrayFixture.replacement.data();
    }
    void Construct(void* callback,void* object) override {
        calls.push_back({4,callback,object,++constructed,0,{}});std::memset(object,0x31,32);
        if(mode==3)Write<void*>(arrayFixture.metadata.data()+0xd0,reinterpret_cast<void*>(&ArrayAlternateCopy));
    }
    void Copy(void* callback,void* object,const void* source) override {
        calls.push_back({5,callback,object,++copied,0,{}});std::memcpy(object,source,32);
        if(callback==reinterpret_cast<void*>(&ArrayAlternateCopy))static_cast<uint8_t*>(object)[17]^=0x71;
        if(mode==4)Write<uint32_t>(arrayFixture.header.data()+8,1);
    }
} arrayStorage;
void MSABI ArrayCtor(void* object) {arrayStorage.Construct(reinterpret_cast<void*>(&ArrayCtor),object);}
void MSABI ArrayCopy(void* object,const void* source) {arrayStorage.Copy(reinterpret_cast<void*>(&ArrayCopy),object,source);}
void MSABI ArrayAlternateCopy(void* object,const void* source) {arrayStorage.Copy(reinterpret_cast<void*>(&ArrayAlternateCopy),object,source);}
void* MSABI ArrayReallocate(void* context,uint64_t bytes,const char* name,uint32_t align,void* old) {return arrayStorage.Reallocate(context,bytes,name,align,old);}
void StructArrayChecks(ts::PeImage& exe) {
    exe.patch_jump(0x312d1a0,reinterpret_cast<void*>(&ArrayReallocate));activeEnv=&arrayStorage;
    using Reserve=void(MSABI*)(void*,uint32_t,uint32_t*,uint32_t,uint32_t,void*,void*);
    using Append=uint32_t(MSABI*)(void*,uint32_t*,uint32_t*,uint32_t,void*,void*);
    auto reserve=reinterpret_cast<Reserve>(exe.at(0x30c1450));auto append=reinterpret_cast<Append>(exe.at(0x30c1280));
    rng=0x5374727563744172;uint64_t checks=0,reserves=0,reallocations=0,copies=0;
    for(unsigned trial=0;trial<20000;++trial) {
        Dirty(&arrayFixture,sizeof arrayFixture);arrayStorage.mode=trial%5;
        const bool loan=trial%2==0;const bool add=trial%3==0;
        auto* header=arrayFixture.header.data();auto* count=reinterpret_cast<uint32_t*>(header+8);auto* capacity=reinterpret_cast<uint32_t*>(header+12);
        *count=trial%4;*capacity=add && trial%4?*count:4;
        if(loan)Write<uint64_t>(header,0x8000000000000000ull|uint32_t(uintptr_t(arrayFixture.rows.data())-uintptr_t(header)));
        else Write<void*>(header,arrayFixture.rows.data());
        Write<void*>(arrayFixture.metadata.data()+0xc8,reinterpret_cast<void*>(&ArrayCtor));Write<void*>(arrayFixture.metadata.data()+0xd0,reinterpret_cast<void*>(&ArrayCopy));
        const uint32_t requested=trial%8;const auto saved=arrayFixture;
        calls.clear();arrayStorage.constructed=arrayStorage.copied=0;uint32_t expectedIndex=0;
        if(add)expectedIndex=append(header,count,capacity,32,arrayFixture.metadata.data(),contexts.data());
        else reserve(header,*count,capacity,32,requested,arrayFixture.metadata.data(),contexts.data());
        const auto expected=arrayFixture;const auto expectedCalls=calls;const auto expectedConstructed=arrayStorage.constructed,expectedCopied=arrayStorage.copied;
        arrayFixture=saved;calls.clear();arrayStorage.constructed=arrayStorage.copied=0;uint32_t index=0;
        if(add)index=AppendStructArray(header,count,capacity,32,arrayFixture.metadata.data(),contexts.data(),arrayStorage);
        else ReserveStructArray(header,*count,capacity,32,requested,arrayFixture.metadata.data(),contexts.data(),arrayStorage);
        checks+=5;
        if(index!=expectedIndex || std::memcmp(&arrayFixture,&expected,sizeof arrayFixture) || calls!=expectedCalls || arrayStorage.constructed!=expectedConstructed || arrayStorage.copied!=expectedCopied) {
            std::printf("FAIL struct array%u add%d loan%d mode%u index%u/%u state%d calls%zu/%zu\n",trial,add,loan,arrayStorage.mode,index,expectedIndex,std::memcmp(&arrayFixture,&expected,sizeof arrayFixture)!=0,calls.size(),expectedCalls.size());std::exit(1);
        }
        for(const auto& call:calls) {reserves+=call.kind==1;reallocations+=call.kind==3;copies+=call.kind==5;}
    }
    if(!reserves || !reallocations || !copies)std::abort();
    std::printf("Struct array:20000 intact parent roots/%llu state/storage/guards/order checks0;allocate%llu realloc%llu copies%llu;heap+DDL callbacks required\n",(unsigned long long)checks,(unsigned long long)reserves,(unsigned long long)reallocations,(unsigned long long)copies);
}
}
int main() {
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    for(const char* name:{"memcpy","memmove","memset"})
        exe.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
    exe.patch_jump(0x30a47d0,reinterpret_cast<void*>(&NativeDefault));
    exe.patch_jump(0x312bd60,reinterpret_cast<void*>(&NativeAllocate));
    exe.patch_jump(0x312c2f0,reinterpret_cast<void*>(&NativeFree));
    const auto heapCtor=reinterpret_cast<HeapTemplate*(MSABI*)(HeapTemplate*)>(exe.at(0x3169c50));
    const auto heapReset=reinterpret_cast<bool(MSABI*)(HeapTemplate*)>(exe.at(0x316a0b0));
    const auto heapInit=reinterpret_cast<bool(MSABI*)(HeapTemplate*,void*)>(exe.at(0x316a380));
    const auto allocatorCtor=reinterpret_cast<EngineAllocatorSettings*(MSABI*)(EngineAllocatorSettings*)>(exe.at(0x2fdb0c0));
    const auto allocatorReset=reinterpret_cast<bool(MSABI*)(EngineAllocatorSettings*)>(exe.at(0x2fdc6d0));
    const auto allocatorInit=reinterpret_cast<bool(MSABI*)(void*,EngineAllocatorSettings*,void*)>(exe.at(0x2fdbd80));
    uint64_t checks=0,totalAllocations=0,totalFrees=0,totalDefaults=0;
    for(unsigned trial=0;trial<42000;++trial) {
        const unsigned family=trial%6;mutation=trial%9;Dirty(object.b,sizeof object.b);Dirty(allocations.data(),sizeof allocations);
        for(unsigned i=0;i<7;++i) {
            Write<void*>(object.b+i*0x60,trial%5==0?nullptr:trial%5==1?reinterpret_cast<void*>(0x8000000000000020ull):allocations[40+i].data());
            Write<void*>(object.b+i*0x60+0x58,trial%3==0?nullptr:contexts.data()+16);
        }
        Write<void*>(object.b+0x2d0,trial%4==0?nullptr:contexts.data()+48);
        void* context=trial%7==0?nullptr:contexts.data()+32;
        const auto saved=object;const auto savedAllocations=allocations;
        calls.clear();allocated=freed=defaults=0;bool expectedResult=true;void* expectedPointer=nullptr;
        auto& heap=*reinterpret_cast<HeapTemplate*>(object.b);
        if(family==0)expectedPointer=heapCtor(&heap);
        else if(family==1)expectedResult=heapReset(&heap);
        else if(family==2)expectedResult=heapInit(&heap,context);
        else if(family==3)expectedPointer=allocatorCtor(&object);
        else if(family==4)expectedResult=allocatorReset(&object);
        else expectedResult=allocatorInit(nullptr,&object,context);
        const auto expected=object;const auto expectedAllocations=allocations;const auto expectedCalls=calls;
        const auto expectedAllocated=allocated,expectedFreed=freed,expectedDefaults=defaults;
        object=saved;allocations=savedAllocations;calls.clear();allocated=freed=defaults=0;bool result=true;void* pointer=nullptr;
        if(family==0)pointer=ConstructHeapTemplate(heap);
        else if(family==1)result=ResetHeapTemplate(heap,env);
        else if(family==2)result=InitializeHeapTemplate(heap,context,env);
        else if(family==3)pointer=ConstructEngineAllocatorSettings(object);
        else if(family==4)result=ResetEngineAllocatorSettings(object,env);
        else result=InitializeEngineAllocatorSettings(object,context,env);
        checks+=6;
        if(result!=expectedResult || pointer!=expectedPointer || std::memcmp(object.b,expected.b,sizeof object.b) ||
           allocations!=expectedAllocations || calls!=expectedCalls || allocated!=expectedAllocated || freed!=expectedFreed || defaults!=expectedDefaults) {
            std::printf("FAIL allocator settings trial%u family%u mutation%u result%d/%d state%d allocations%d calls%zu/%zu\n",
                trial,family,mutation,result,expectedResult,std::memcmp(object.b,expected.b,sizeof object.b)!=0,allocations!=expectedAllocations,calls.size(),expectedCalls.size());
            for(unsigned i=0;i<sizeof object.b;++i)if(object.b[i]!=expected.b[i])std::printf("+%x %02x/%02x\n",i,object.b[i],expected.b[i]);return 1;
        }
        totalAllocations+=allocated;totalFrees+=freed;totalDefaults+=defaults;
    }
    if(!totalAllocations||!totalFrees||!totalDefaults)return 1;
    std::printf("Actor allocator settings:42000 original roots/%llu whole-state/string/context/order checks0;alloc%llu free%llu defaults%llu; runtime context/heap remain required\n",
        (unsigned long long)checks,(unsigned long long)totalAllocations,(unsigned long long)totalFrees,(unsigned long long)totalDefaults);
    MemoryChecks(exe);
    StructArrayChecks(exe);
}
