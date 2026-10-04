// Installed Render defaults and complete authored text with actual Render/vector selectors.
#include "msm2/settings.h"
#include "msm2/settings_source.h"
#include "msm2/installed_image.h"
#include "pe.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
using namespace msm2::settings;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T>T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T>void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
RenderSettings object;
alignas(64) std::array<uint8_t,1<<20> arena;
std::array<uint8_t,64> contexts;
std::array<uint8_t,32> locale;
size_t used;
bool parseMode;
unsigned mutation,defaultCalls,freeCalls,allocateCalls;
struct Call {unsigned kind;void* heap;void* pointer;uint64_t bytes;uint32_t align;std::string name;RenderSettings state;bool operator==(const Call& other)const{
    return kind==other.kind&&heap==other.heap&&pointer==other.pointer&&bytes==other.bytes&&align==other.align&&name==other.name&&
        !std::memcmp(&state,&other.state,sizeof state);}};
struct Notice {std::string format,name;uint64_t a,b;bool operator==(const Notice&)const=default;};
std::vector<Call> calls;
std::vector<Notice> notices;
int32_t *containerCount,*profileCount;
const ContainerEntry** containerTable;
uint32_t* profileHashes;
TypeRegistry* registry;
Reader lookup;
struct Env final : ParserEnv,ArrayEnv,AssetSettingsEnv,ContextEnv {
    Env():ParserEnv(*containerCount,*containerTable,*profileCount,profileHashes){}
    [[noreturn]] static void Unsupported(){std::fputs("Render fixture unbound provider\n",stderr);std::abort();}
    [[noreturn]] void Fatal(Reader&,const char* name)override{std::fprintf(stderr,"Render parse fatal: %s\n",name);std::abort();}
    [[noreturn]] void DivisionFault(Reader&)override{Unsupported();}
    [[noreturn]] void FatalName(Reader& r,const char* name,uint32_t,const char*)override{Fatal(r,name);}
    [[noreturn]] void ExpectedToken(Reader& r,uint32_t)override{Fatal(r,"expected token");}
    [[noreturn]] void ArgumentError(Reader& r,int32_t,const char*,int32_t)override{Fatal(r,"argument");}
    [[noreturn]] void StringArgumentError(Reader& r,int32_t,int32_t)override{Fatal(r,"string argument");}
    [[noreturn]] void UnexpectedArrayToken(Reader& r,uint32_t)override{Fatal(r,"array token");}
    [[noreturn]] void ArrayArgumentError(Reader& r,int32_t,const char*,int32_t)override{Fatal(r,"array argument");}
    [[noreturn]] void ArrayRangeError(Reader& r,uint64_t,uint8_t)override{Fatal(r,"array range");}
    [[noreturn]] void ArrayLiteralError(Reader& r,uint32_t)override{Fatal(r,"array literal");}
    void ArrayWarning(Reader&,const char* format,uint64_t a,uint64_t b)override{notices.push_back({format,"",a,b});}
    void Warning(Reader&,const char* format,uint32_t bytes,const char* name)override{
        notices.push_back({format,std::strstr(format,"%.*s")?std::string(name,bytes):"",bytes,std::strstr(format,"%.*s")?0:uintptr_t(name)});
    }
    void* Allocate(void* heap,uint64_t bytes,const char* name,uint32_t align)override{
        calls.push_back({0,heap,nullptr,bytes,align,name,object});++allocateCalls;
        used=(used+63)&~size_t(63);if(bytes>arena.size()-used)Unsupported();
        auto* result=arena.data()+used;used+=size_t(bytes);
        if(!parseMode&&mutation==4)Write<void*>(object.b+0x2d0,nullptr);
        return result;
    }
    void Free(void* heap,void* pointer)override{
        calls.push_back({1,heap,pointer,0,0,"",object});++freeCalls;
        if(!parseMode){
            if(mutation==1)Write<void*>(object.b+0x2d0,nullptr);
            if(mutation==2)Write<void*>(object.b+0x2d0,contexts.data()+16);
            if(mutation==3&&freeCalls==1)Write<void*>(object.b+0x180,arena.data()+0x90000);
        }
    }
    void* DefaultContext()override{
        calls.push_back({2,nullptr,nullptr,0,0,"",object});++defaultCalls;
        if(!parseMode&&mutation==1)Write<void*>(object.b+0x2d0,contexts.data()+16);
        if(!parseMode&&mutation==2)Write<void*>(object.b+0x2d0,nullptr);
        return contexts.data();
    }
    uint32_t ThreadId()override{return 17;} // controlled required selector identity, not a runtime seed
    void* StructType(uint32_t hash)override{return LookupStruct(registry,hash,lookup,static_cast<AssetSettingsEnv&>(*this));}
    void* StructContext(void* p,void* metadata)override{
        const uint8_t* entries=nullptr;const uint64_t* ids=nullptr;const int32_t count=0;void* const fallback=contexts.data();
        return msm2::settings::StructContext(p,metadata,{entries,ids,count,fallback},*this);
    }
    uint32_t Append(void*,uint32_t*,uint32_t*,uint32_t,void*,void*)override{Unsupported();}
    void Construct(void*,void*)override{Unsupported();}
    void Initialize(void*,void*,void*)override{Unsupported();}
    void* AllocateAlias(void*,uint64_t,uint32_t,uint32_t)override{Unsupported();}
    void StringField(void* field,const char* text,uint32_t bytes,uint32_t hash,void* context,bool raw)override{
        SetString(field,text,bytes,hash,context,raw,static_cast<AssetSettingsEnv&>(*this));
    }
    uint64_t AssetHash(const char*)override{Unsupported();}
    void AssetField(void*,const char*,uint32_t,uint64_t,void*)override{Unsupported();}
    void Array(Reader& reader,uint32_t operation)override{AssignArray(reader,operation,*this);}
    void ResetArray(uint8_t,void*,uint32_t*,void*)override{Unsupported();}
    void ClearStrings(void*,uint32_t,void*)override{Unsupported();}
    uint32_t AppendArray(uint8_t,void*,uint32_t*,uint32_t*,void*)override{Unsupported();}
}*env;
void* MSABI NativeDefault(){return env->DefaultContext();}
void* MSABI NativeAllocate(void* h,uint64_t n,const char* name,uint32_t a){return env->Allocate(h,n,name,a);}
void MSABI NativeFree(void* h,void* p){env->Free(h,p);}
void* MSABI NativeLocale(){return locale.data();}
[[noreturn]] void MSABI NativeFatal(Reader* r,const char* name,uint32_t,const char*){env->Fatal(*r,name);}
void MSABI NativeWarning(Reader* r,const char* format,uint64_t a,void* b){env->Warning(*r,format,uint32_t(a),static_cast<const char*>(b));}
void Reset(){used=0;arena.fill(0x9b);calls.clear();notices.clear();defaultCalls=freeCalls=allocateCalls=0;}
uint64_t rng=0x456e67696e65;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Dirty(void* p,size_t n){auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
}
int main(){
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    auto ntdll=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ntdll.dll");
    Write(locale.data(),reinterpret_cast<const uint16_t*>(crt.export_va("_wctype"))+1);Write<uint32_t>(locale.data()+8,1);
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
    exe.patch_jump(0x312c2f0,reinterpret_cast<void*>(&NativeFree));exe.patch_jump(0x3151b60,reinterpret_cast<void*>(&NativeFatal));
    exe.patch_jump(0x314fc00,reinterpret_cast<void*>(&NativeWarning));
    msm2::assets::InstalledImage installed(home+"/Games/MSM2");msm2::assets::SettingsSource source(installed);
    const auto defaults=source.renderDefaults();
    auto construct=reinterpret_cast<void*(MSABI*)(RenderSettings*)>(exe.at(0x2fece80));
    auto clear=reinterpret_cast<void(MSABI*)(RenderSettings*)>(exe.at(0x2fed0f0));
    auto reset=reinterpret_cast<bool(MSABI*)(RenderSettings*)>(exe.at(0x2fec560));
    auto values=reinterpret_cast<void(MSABI*)(RenderSettings*)>(exe.at(0x2fedb10));
    auto initialize=reinterpret_cast<bool(MSABI*)(RenderSettings*,void*)>(exe.at(0x2fedbe0));
    const std::pair<uint32_t,uint32_t> roots[]={{0x2fece80,0x53},{0x2fec560,5},{0x2fedb10,5},{0x2fedbe0,0x49},
        {0x2fed0f0,0x2e},{0x2ff2370,0x9f5},{0x2ff3760,0x9cf},{0x3046fb0,0x32},{0x3047930,0x41},
        {0x3154060,0x68},{0x30bc4c0,0x78},{0x30c9170,0x1d},{0x30c9440,0x88}};
    std::vector<std::vector<uint8_t>> bodies;for(auto [rva,bytes]:roots)bodies.emplace_back(exe.at(rva),exe.at(rva)+bytes);
    uint64_t checks=0,defaultTotal=0,freeTotal=0,allocateTotal=0;
    for(unsigned trial=0;trial<30000;++trial){
        parseMode=false;mutation=(trial/5)%5;Dirty(&object,sizeof object);Write<void*>(object.b+0x2d0,trial%3?contexts.data()+32:nullptr);
        for(auto off:{0x158})Write<uint64_t>(object.b+off,trial%4==0?0:trial%4==1?0x8000000000123456ull:uintptr_t(arena.data()+0x90000+off));
        const auto before=object;Reset();const auto beforeArena=arena;void* context=trial%7?contexts.data()+48:nullptr;
        const auto family=trial%5;bool expectedResult=true;void* expectedPointer=nullptr;
        if(family==0)expectedPointer=construct(&object);
        if(family==1)clear(&object);
        if(family==2)expectedResult=reset(&object);
        if(family==3)values(&object);
        if(family==4)expectedResult=initialize(&object,context);
        const auto expected=object;const auto expectedArena=arena;const auto expectedCalls=calls;const auto expectedUsed=used;
        const auto expectedDefaults=defaultCalls,expectedFrees=freeCalls,expectedAllocations=allocateCalls;
        object=before;arena=beforeArena;used=0;calls.clear();defaultCalls=freeCalls=allocateCalls=0;
        bool result=true;void* pointer=nullptr;
        if(family==0)pointer=ConstructRenderSettings(object);
        if(family==1)ClearRenderSettings(object,services);
        if(family==2)result=ResetRenderSettings(object,defaults,services);
        if(family==3)DefaultRenderSettings(object,defaults,services);
        if(family==4)result=InitializeRenderSettings(object,context,defaults,services);
        checks+=7;
        if(result!=expectedResult||pointer!=expectedPointer||std::memcmp(&object,&expected,sizeof object)||arena!=expectedArena||calls!=expectedCalls||used!=expectedUsed||
            defaultCalls!=expectedDefaults||freeCalls!=expectedFrees||allocateCalls!=expectedAllocations){
            std::printf("FAIL Render trial%u family%u state%d calls%zu/%zu heap%d defaults%u/%u\n",trial,family,std::memcmp(&object,&expected,sizeof object)!=0,calls.size(),expectedCalls.size(),arena!=expectedArena,defaultCalls,expectedDefaults);
            for(unsigned i=0;i<sizeof object;++i)if(object.b[i]!=expected.b[i])std::printf("+%x %02x/%02x\n",i,object.b[i],expected.b[i]);return 1;
        }
        defaultTotal+=defaultCalls;freeTotal+=freeCalls;allocateTotal+=allocateCalls;
    }
    std::printf("Render defaults30000 roots/%llu state/heap/order/result checks0 defaults%llu frees%llu allocations%llu\n",
        (unsigned long long)checks,(unsigned long long)defaultTotal,(unsigned long long)freeTotal,(unsigned long long)allocateTotal);
    const std::pair<const void*,uint32_t> types[]={{source.renderSelectorMetadata(),0xa000690},{source.renderVector2SelectorMetadata(),0xa00ba90},{source.renderVector3SelectorMetadata(),0xa00bd30}};
    for(auto [owned,rva]:types){
        auto* original=exe.at(rva);auto* copy=static_cast<const uint8_t*>(owned);const auto fields=Read<uint16_t>(original+0x18);
        for(auto [offset,bytes]:{std::pair<unsigned,unsigned>{8,0x18},{0x48,8},{0xc0,0x48}}){++checks;if(std::memcmp(copy+offset,original+offset,bytes))return 1;}
        for(auto [offset,stride]:{std::pair<unsigned,unsigned>{0x58,4},{0x68,1},{0x70,1},{0x80,4},{0x88,4},{0x90,4}}){++checks;
            if(std::memcmp(Read<const void*>(copy+offset),Read<const void*>(original+offset),fields*stride))return 1;}
        for(unsigned i=0;i<fields;++i){++checks;if(std::strcmp(Read<const char*const*>(copy+0x60)[i],Read<const char*const*>(original+0x60)[i]))return 1;}
    }
    Container container{"Render",&object,exe.at(0xa000690),nullptr};ContainerEntry entry{NameHash(container.name),0,&container};
    *containerCount=1;*containerTable=&entry;
    auto nativeRegister=reinterpret_cast<void(MSABI*)(void*,void*)>(exe.at(0x30bc4c0));
    auto nativeLoad=reinterpret_cast<int32_t(MSABI*)(const char*,uint64_t,const char*,void*,void*,uint8_t,void*)>(exe.at(0x3154060));
    const char* profiles[]={"windows","final","nixxes","prod","spider-man2","game",source.projectProfile().c_str()};
    uint64_t parsed=0,noticeCount=0;
    for(unsigned trial=0;trial<16;++trial){
        parseMode=true;std::vector<uint32_t> hashes;
        for(unsigned i=0;i<std::size(profiles);++i)if(trial%8!=i+1)hashes.push_back(ProfileHash(profiles[i],std::strlen(profiles[i])));
        std::sort(hashes.begin(),hashes.end());*profileCount=hashes.size();std::memcpy(profileHashes,hashes.data(),hashes.size()*4);
        Reset();object={};construct(&object);initialize(&object,contexts.data());
        std::memset(registry,0,sizeof *registry);for(auto [metadata,rva]:types){(void)metadata;nativeRegister(nullptr,exe.at(rva));}
        container.metadata=exe.at(0xa000690);
        const auto expectedResult=nativeLoad(reinterpret_cast<const char*>(source.text().data()),source.text().size(),"embedded",nullptr,nullptr,trial/8,nullptr);
        const auto expected=object;const auto expectedArena=arena;const auto expectedCalls=calls;const auto expectedNotices=notices;const auto expectedUsed=used;
        Reset();object={};ConstructRenderSettings(object);InitializeRenderSettings(object,contexts.data(),defaults,services);
        std::memset(registry,0,sizeof *registry);for(auto [metadata,rva]:types){(void)rva;RegisterStruct(*registry,registryStorage,const_cast<void*>(metadata),lookup,static_cast<AssetSettingsEnv&>(services));}
        container.metadata=const_cast<void*>(source.renderSelectorMetadata());
        const auto result=LoadBuffer(reinterpret_cast<const char*>(source.text().data()),source.text().size(),"embedded",nullptr,nullptr,trial/8,nullptr,services);
        checks+=6;
        if(result!=expectedResult||std::memcmp(&object,&expected,sizeof object)||arena!=expectedArena||calls!=expectedCalls||notices!=expectedNotices||used!=expectedUsed){
            std::printf("FAIL authoredRender parse%u result%d/%d state%d heap%d calls%zu/%zu notices%zu/%zu\n",trial,result,expectedResult,std::memcmp(&object,&expected,sizeof object)!=0,arena!=expectedArena,calls.size(),expectedCalls.size(),notices.size(),expectedNotices.size());return 1;}
        checks+=2;if(source.renderEnable(object)!=expected.b[0]||source.modelSubsetGpuRegistrySize(object)!=Read<int32_t>(expected.b+0x20))return 1;
        noticeCount+=notices.size();++parsed;
        std::printf("authoredRender parse%u enabled%u subsets%d notices%zu\n",trial,unsigned(source.renderEnable(object)),source.modelSubsetGpuRegistrySize(object),notices.size());
    }
    for(unsigned i=0;i<std::size(roots);++i){++checks;if(std::memcmp(exe.at(roots[i].first),bodies[i].data(),bodies[i].size()))return 1;}
    if(!defaultTotal||!freeTotal||!allocateTotal)return 1;
    std::printf("Render original checks%llu mismatches0 full91265B parses%llu notices%llu; runtime sixth container/ModelManager remain lead-owned\n",(unsigned long long)checks,(unsigned long long)parsed,(unsigned long long)noticeCount);
}
