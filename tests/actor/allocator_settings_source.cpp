// Actual installed allocator/SystemMemory stream: intact native parser/defaults/array parents; only heap/context services are controlled.
#include "msm2/settings.h"
#include "msm2/settings_source.h"
#include "msm2/installed_image.h"
#include "msm2/strings.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using namespace msm2::settings;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T>T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T>void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
struct Call {unsigned kind;void* context;void* pointer;uint64_t bytes;uint32_t align;std::string name;bool operator==(const Call&)const=default;};
struct Notice {std::string format,name;uint64_t first,second;bool operator==(const Notice&)const=default;};
alignas(64) std::array<uint8_t,1<<20> heapStorage;
std::array<uint8_t,32> contextIdentity,localeInfo;
std::vector<Call> calls;
std::vector<Notice> notices;
std::map<void*,uint64_t> sizes;
size_t allocated;
uint64_t imageBase;
TypeRegistry* registry;
Reader lookupReader;
int32_t* containerCount;const ContainerEntry** containerTable;
int32_t* profileCount;uint32_t* profileHashes;
struct Env final :ParserEnv,ArrayEnv,AssetSettingsEnv,StructArrayEnv,ContextEnv {
    Env():ParserEnv(*containerCount,*containerTable,*profileCount,profileHashes){}
    [[noreturn]] static void Unsupported(){std::fputs("FAIL authored allocator parse reached unbound storage service\n",stderr);std::abort();}
    [[noreturn]] void Fatal(Reader&,const char* text) override {std::fprintf(stderr,"FAIL authored allocator parse: %s\n",text);std::abort();}
    [[noreturn]] void DivisionFault(Reader&)override {Unsupported();}
    [[noreturn]] void FatalName(Reader& r,const char* text,uint32_t,const char*)override {Fatal(r,text);}
    void Warning(Reader&,const char* format,uint32_t length,const char* name)override {notices.push_back({format,std::strstr(format,"%.*s")?std::string(name,length):"",length,std::strstr(format,"%.*s")?0:uintptr_t(name)});}
    void ArrayWarning(Reader&,const char* format,uint64_t first,uint64_t second)override {notices.push_back({format,"",first,second});}
    [[noreturn]] void ExpectedToken(Reader& r,uint32_t)override {Fatal(r,"expected token");}
    [[noreturn]] void ArgumentError(Reader& r,int32_t,const char*,int32_t)override {Fatal(r,"argument");}
    [[noreturn]] void StringArgumentError(Reader& r,int32_t,int32_t)override {Fatal(r,"string argument");}
    [[noreturn]] void UnexpectedArrayToken(Reader& r,uint32_t)override {Fatal(r,"array token");}
    [[noreturn]] void ArrayArgumentError(Reader& r,int32_t,const char*,int32_t)override {Fatal(r,"array argument");}
    [[noreturn]] void ArrayRangeError(Reader& r,uint64_t,uint8_t)override {Fatal(r,"array range");}
    [[noreturn]] void ArrayLiteralError(Reader& r,uint32_t)override {Fatal(r,"array literal");}
    void* StructType(uint32_t hash)override {return LookupStruct(registry,hash,lookupReader,static_cast<AssetSettingsEnv&>(*this));}
    void* Allocate(void* context,uint64_t bytes,const char* name,uint32_t align)override {
        const size_t start=(allocated+63)&~size_t(63);if(bytes>heapStorage.size()-start)Unsupported();
        void* result=heapStorage.data()+start;allocated=start+size_t(bytes);sizes[result]=bytes;
        calls.push_back({0,context,result,bytes,align,name});return result;
    }
    void Free(void* context,void* pointer)override {calls.push_back({1,context,pointer,0,0,{}});}
    void* Reallocate(void* context,uint64_t bytes,const char* name,uint32_t alignment,void* old)override {
        const uint64_t oldSize=old?sizes.at(old):0;
        const size_t start=(allocated+63)&~size_t(63);if(bytes>heapStorage.size()-start)Unsupported();
        void* result=heapStorage.data()+start;allocated=start+size_t(bytes);sizes[result]=bytes;
        if(oldSize)std::memcpy(result,old,size_t(std::min(oldSize,bytes)));
        calls.push_back({2,context,old,bytes,alignment,name});return result;
    }
    void* DefaultContext()override {calls.push_back({3,nullptr,nullptr,0,0,{}});return contextIdentity.data();}
    uint32_t ThreadId()override {return 17;}  //required controlled identity; all actual initialized fields select their explicit context
    void* StructContext(void* object,void* metadata)override {
        const uint8_t* entries=nullptr;const uint64_t* ids=nullptr;const int32_t count=0;void* const fallback=contextIdentity.data();
        return msm2::settings::StructContext(object,metadata,{entries,ids,count,fallback},*this);
    }
    uint32_t Append(void* array,uint32_t* count,uint32_t* capacity,uint32_t stride,void* metadata,void* context)override {
        return AppendStructArray(array,count,capacity,stride,metadata,context,*this);
    }
    void Construct(void* callback,void* object)override {
        switch(uintptr_t(callback)-imageBase) {
            case 0x316aa60:ConstructAllocationLimit(*static_cast<AllocationLimit*>(object));break;
            case 0x3169b60:ConstructHeapTemplate(*static_cast<HeapTemplate*>(object));break;
            case 0x2fdadf0:ConstructEngineAllocatorSettings(*static_cast<EngineAllocatorSettings*>(object));break;
            case 0x316aa90:ConstructSystemMemorySettings(*static_cast<SystemMemorySettings*>(object));break;
            default:Unsupported();
        }
    }
    void Initialize(void* callback,void* object,void* context)override {
        switch(uintptr_t(callback)-imageBase) {
            case 0x316ac20:InitializeAllocationLimit(*static_cast<AllocationLimit*>(object),context,*this);break;
            case 0x3169bf0:InitializeHeapTemplate(*static_cast<HeapTemplate*>(object),context,*this);break;
            case 0x2fdafa0:InitializeEngineAllocatorSettings(*static_cast<EngineAllocatorSettings*>(object),context,*this);break;
            case 0x316aca0:InitializeSystemMemorySettings(*static_cast<SystemMemorySettings*>(object),context,*this);break;
            default:Unsupported();
        }
    }
    void Copy(void*,void*,const void*)override {Unsupported();}  //authored mutable array starts owned; borrowed DDL copy remains required
    void* AllocateAlias(void*,uint64_t,uint32_t,uint32_t)override {Unsupported();}
    void String(void* field,const char* text,uint32_t length,uint32_t hash,void* context,bool raw)override {StringField(field,text,length,hash,context,raw);}
    void StringField(void* field,const char* text,uint32_t length,uint32_t hash,void* context,bool raw)override {SetString(field,text,length,hash,context,raw,static_cast<AssetSettingsEnv&>(*this));}
    uint64_t AssetHash(const char*)override {Unsupported();}
    void AssetField(void*,const char*,uint32_t,uint64_t,void*)override {Unsupported();}
    void Array(Reader& reader,uint32_t operation)override {AssignArray(reader,operation,*this);}
    void ResetArray(uint8_t,void*,uint32_t*,void*)override {Unsupported();}
    void ClearStrings(void*,uint32_t,void*)override {Unsupported();}
    uint32_t AppendArray(uint8_t,void*,uint32_t*,uint32_t*,void*)override {Unsupported();}
}*env;
void* MSABI NativeLocale(){return localeInfo.data();}
void* MSABI NativeDefault(){return env->DefaultContext();}
void* MSABI NativeAllocate(void* context,uint64_t bytes,const char* name,uint32_t align){return env->Allocate(context,bytes,name,align);}
void MSABI NativeFree(void* context,void* p){env->Free(context,p);}
void* MSABI NativeReallocate(void* context,uint64_t bytes,const char* name,uint32_t align,void* old){return env->Reallocate(context,bytes,name,align,old);}
[[noreturn]] void MSABI NativeFatal(Reader* reader,const char* text,uint32_t,const char*){env->Fatal(*reader,text);}
void MSABI NativeWarning(Reader* reader,const char* text,uint64_t first,void* second){
    if(std::strstr(text,"%.*s"))env->Warning(*reader,text,uint32_t(first),static_cast<const char*>(second));
    else env->ArrayWarning(*reader,text,first,uintptr_t(second));
}
void ResetHeap(){allocated=0;sizes.clear();calls.clear();notices.clear();heapStorage.fill(0x9b);}
void CheckMetadata(const ts::PeImage& exe,const void* owned,uint32_t rva) {
    auto* original=exe.at(rva);auto* copy=static_cast<const uint8_t*>(owned);
    for(const auto [offset,bytes]:{std::pair<unsigned,unsigned>{8,0x18},{0x48,8},{0xc0,0x48}})
        if(std::memcmp(copy+offset,original+offset,bytes))Env::Unsupported();
    const uint16_t fields=Read<uint16_t>(original+0x18);
    for(const auto [offset,stride]:{std::pair<unsigned,unsigned>{0x58,4},{0x68,1},{0x70,1},{0x80,4},{0x88,4},{0x90,4}})
        if(std::memcmp(Read<const void*>(copy+offset),Read<const void*>(original+offset),fields*stride))Env::Unsupported();
}
}
int main(){
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");imageBase=exe.base;
    auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    auto ntdll=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ntdll.dll");
    Write(localeInfo.data(),reinterpret_cast<const uint16_t*>(crt.export_va("_wctype"))+1);Write<uint32_t>(localeInfo.data()+8,1);
    crt.patch_jump(0x59660,reinterpret_cast<void*>(&NativeLocale));
    for(const char* name:{"isspace","isdigit"})exe.set_import(std::string("api-ms-win-crt-string-l1-1-0.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
    for(const char* name:{"memcmp","memcpy","memmove","memchr","memset"})exe.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
    exe.set_import("vcruntime140.dll!__intrinsic_setjmp",reinterpret_cast<void*>(ntdll.export_va("_setjmp")));
    exe.set_import("vcruntime140.dll!longjmp",reinterpret_cast<void*>(ntdll.export_va("longjmp")));
    containerCount=&exe.ref<int32_t>(0xc1c3d60);containerTable=&exe.ref<const ContainerEntry*>(0xc1c3f70);
    profileCount=&exe.ref<int32_t>(0xc1c3f78);profileHashes=reinterpret_cast<uint32_t*>(exe.at(0xc1c3f80));
    registry=reinterpret_cast<TypeRegistry*>(exe.at(0xc14e4b0));auto* registryStorage=exe.at(0xc14e4f0);
    Env services;env=&services;
    exe.patch_jump(0x30a47d0,reinterpret_cast<void*>(&NativeDefault));exe.patch_jump(0x312bd60,reinterpret_cast<void*>(&NativeAllocate));
    exe.patch_jump(0x312c2f0,reinterpret_cast<void*>(&NativeFree));exe.patch_jump(0x312d1a0,reinterpret_cast<void*>(&NativeReallocate));
    exe.patch_jump(0x3151b60,reinterpret_cast<void*>(&NativeFatal));exe.patch_jump(0x314fc00,reinterpret_cast<void*>(&NativeWarning));
    msm2::assets::InstalledImage installed(home+"/Games/MSM2");msm2::assets::SettingsSource source(installed);
    const std::array<std::pair<const void*,uint32_t>,4> types{{{source.engineAllocatorSelectorMetadata(),0x9ffbdc0},{source.heapTemplateSelectorMetadata(),0xa024ee0},{source.systemMemorySelectorMetadata(),0xa025c30},{source.allocationLimitSelectorMetadata(),0xa025ae0}}};
    for(const auto& [metadata,rva]:types)CheckMetadata(exe,metadata,rva);
    EngineAllocatorSettings allocator;SystemMemorySettings memory;
    Container containers[]={{"EngineAllocator",&allocator,exe.at(0x9ffbdc0),nullptr},{"SystemMemory",&memory,exe.at(0xa025c30),nullptr}};
    ContainerEntry entries[]={{NameHash(containers[0].name),0,containers},{NameHash(containers[1].name),0,containers+1}};
    std::sort(std::begin(entries),std::end(entries),[](const auto& a,const auto& b){return a.hash<b.hash;});*containerCount=2;*containerTable=entries;
    auto nativeRegister=reinterpret_cast<void(MSABI*)(void*,void*)>(exe.at(0x30bc4c0));
    auto nativeAllocatorCtor=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x2fdb0c0));auto nativeAllocatorInit=reinterpret_cast<bool(MSABI*)(void*,void*,void*)>(exe.at(0x2fdbd80));
    auto nativeMemoryCtor=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x316aa90));auto nativeMemoryInit=reinterpret_cast<bool(MSABI*)(void*,void*)>(exe.at(0x316aca0));
    auto nativeLoad=reinterpret_cast<int32_t(MSABI*)(const char*,uint64_t,const char*,void*,void*,uint8_t,void*)>(exe.at(0x3154060));
    const char* profiles[]={"windows","final","nixxes","prod","spider-man2","game",source.projectProfile().c_str()};
    uint64_t parseCount=0,noticeCount=0,rowCount=0,checks=0,budgetCount=0;
    for(unsigned trial=0;trial<16;++trial){
        std::vector<uint32_t> hashes;for(unsigned p=0;p<std::size(profiles);++p)if(trial%8!=p+1)hashes.push_back(ProfileHash(profiles[p],std::strlen(profiles[p])));
        std::sort(hashes.begin(),hashes.end());*profileCount=hashes.size();std::memcpy(profileHashes,hashes.data(),hashes.size()*4);
        allocator={};memory={};ResetHeap();nativeAllocatorCtor(&allocator);nativeAllocatorInit(nullptr,&allocator,contextIdentity.data());nativeMemoryCtor(&memory);nativeMemoryInit(&memory,contextIdentity.data());
        std::memset(registry,0,sizeof *registry);for(const auto& [metadata,rva]:types){(void)metadata;nativeRegister(nullptr,exe.at(rva));}
        containers[0].metadata=exe.at(0x9ffbdc0);containers[1].metadata=exe.at(0xa025c30);
        const int32_t expected=nativeLoad(reinterpret_cast<const char*>(source.text().data()),source.text().size(),"embedded",nullptr,nullptr,trial/8,nullptr);
        const auto expectedAllocator=allocator;const auto expectedMemory=memory;const auto expectedHeap=heapStorage;const auto expectedCalls=calls;const auto expectedNotices=notices;const auto expectedAllocated=allocated;
        const uint32_t expectedRows=Read<uint32_t>(memory.b+8);
        auto nativeBudget=reinterpret_cast<uint64_t(MSABI*)(const char*)>(exe.at(0x30f7cc0));
        std::array<uint64_t,7> budgets{};auto savedMemory=exe.ref<SystemMemorySettings>(0xc1c4858);exe.ref<SystemMemorySettings>(0xc1c4858)=memory;
        for(unsigned i=0;i<7;++i){const auto* heap=static_cast<const uint8_t*>(source.allocatorHeapTemplate(allocator,i==0?"DynamicHeapTemplate":i==1?"DDLHeapTemplate":i==2?"AssetHeapTemplate":i==3?"PhysicsHeapTemplate":i==4?"ComponentHeapTemplate":i==5?"SoundBanksHeapTemplate":"SoundHeapTemplate"));budgets[i]=nativeBudget(static_cast<const char*>(msm2::RelativeData(heap)));}
        exe.ref<SystemMemorySettings>(0xc1c4858)=savedMemory;
        allocator={};memory={};ResetHeap();ConstructEngineAllocatorSettings(allocator);InitializeEngineAllocatorSettings(allocator,contextIdentity.data(),services);ConstructSystemMemorySettings(memory);InitializeSystemMemorySettings(memory,contextIdentity.data(),services);
        std::memset(registry,0,sizeof *registry);for(const auto& [metadata,rva]:types){(void)rva;RegisterStruct(*registry,registryStorage,const_cast<void*>(metadata),lookupReader,static_cast<AssetSettingsEnv&>(services));}
        containers[0].metadata=const_cast<void*>(source.engineAllocatorSelectorMetadata());containers[1].metadata=const_cast<void*>(source.systemMemorySelectorMetadata());
        const int32_t actual=LoadBuffer(reinterpret_cast<const char*>(source.text().data()),source.text().size(),"embedded",nullptr,nullptr,trial/8,nullptr,services);
        checks+=6;
        if(expected!=actual || std::memcmp(&allocator,&expectedAllocator,sizeof allocator) || std::memcmp(&memory,&expectedMemory,sizeof memory) || heapStorage!=expectedHeap || calls!=expectedCalls || notices!=expectedNotices || allocated!=expectedAllocated){
            std::printf("FAIL installed allocator parse%u result%d/%d allocator%d memory%d heap%d calls%zu/%zu notices%zu/%zu bytes%zu/%zu\n",trial,actual,expected,std::memcmp(&allocator,&expectedAllocator,sizeof allocator)!=0,std::memcmp(&memory,&expectedMemory,sizeof memory)!=0,heapStorage!=expectedHeap,calls.size(),expectedCalls.size(),notices.size(),expectedNotices.size(),allocated,expectedAllocated);return 1;
        }
        for(unsigned i=0;i<7;++i){const auto* heap=static_cast<const uint8_t*>(allocator.b+i*0x60);const uint64_t budget=MemoryBudget(memory.b,static_cast<const char*>(msm2::RelativeData(heap)));if(budget!=budgets[i]){std::printf("FAIL actual budget%u/%u\n",trial,i);return 1;}++checks;budgetCount+=budget!=0;}
        ++parseCount;noticeCount+=notices.size();rowCount+=expectedRows;
        std::printf("installed allocator parse%u rows%u notices%zu bytes%zu\n",trial,expectedRows,notices.size(),allocated);
    }
    if(!rowCount||!budgetCount)Env::Unsupported();
    std::printf("Installed allocator settings:%llu full91265B original/owned parses/%llu state/order/budget checks0,rows%llu notices%llu nonzero-budgets%llu; actual runtime heap/context still required\n",(unsigned long long)parseCount,(unsigned long long)checks,(unsigned long long)rowCount,(unsigned long long)noticeCount,(unsigned long long)budgetCount);
}
