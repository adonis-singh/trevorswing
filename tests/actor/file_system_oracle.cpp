// Intact FileSystem startup 2a418d0 (2a42ae0, 2a40cd0, 2a42d20, vf5 2a42df0, vf0 2a43610, 2a40b50, 3134a60,
// 3131c90, 3082180, 30820f0, 30cf7b0, 30d0b20, 30cf520) against msm2::fs on the same exe .data inputs.
// Controlled: OS files/sections/conditions/events/threads, heap services, the IO system and archive opens.
#include "msm2/file_system.h"
#include "msm2/actor.h"
#include "msm2/assets.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T> void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t checks=0,rng=0x46696c6553797374ull;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Require(bool value,const char* reason){++checks;if(!value)throw std::runtime_error(reason);}
constexpr uint64_t kBase=0x140000000;
ts::PeImage* exe;

// One shared controlled world. Native and port runs start from the same snapshot and must leave the same.
struct Region {uint32_t rva,bytes;};
constexpr Region kData{0xbb8ee98,0xe8},kHeaps{0x9f0d860,0xf8},kStreaming{0xbd0ef80,0x120},kLabels{0xc149d60,0x88};
constexpr std::array<Region,4> kRegions{kData,kHeaps,kStreaming,kLabels};
alignas(64) std::array<uint8_t,1u<<27> arena;  // the installed TOC alone is ~51 MB  // controlled heap memory, same addresses on both sides
struct World {
    uint64_t front=0;
    std::vector<std::string> log;  // every boundary call, pointers normalized
    std::map<std::string,std::vector<uint8_t>> files;
    std::map<int64_t,std::pair<std::string,uint64_t>> open;  // handle -> name, position
    int64_t nextHandle=0x100;
    std::string module;
    uint32_t allocations=0;
    std::string failName;
    uint8_t sectionResult=1;
    uint64_t budget=0;
    uint32_t threads=0,events=0;
    std::array<const uint8_t*,4> native{},port{};  // kRegions images on each side
    std::map<std::string,uint32_t> libFiles;  // IO-system file ids by UTF-8 path
    uint32_t libOpens=0,failLibOpen=~0u;
} world;
std::string Pointer(const void* p) {
    const auto a=uintptr_t(p);
    if(a>=uintptr_t(arena.data())&&a<uintptr_t(arena.data()+arena.size()))return "arena+"+std::to_string(a-uintptr_t(arena.data()));
    for(size_t r=0;r<kRegions.size();++r)for(const uint8_t* base:{world.native[r],world.port[r]})
        if(base&&a>=uintptr_t(base)&&a<uintptr_t(base)+kRegions[r].bytes)return "rva+"+std::to_string(kRegions[r].rva+(a-uintptr_t(base)));
    if(!p)return "null";
    return "other";
}
void Log(std::string entry){world.log.push_back(std::move(entry));}
void* Allocate(uint64_t bytes,uint64_t alignment,const char* name) {
    const uint32_t index=world.allocations++;
    Log("alloc "+std::to_string(bytes)+" "+std::to_string(alignment)+" "+name);
    (void)index;
    if(!world.failName.empty()&&world.failName==name){world.failName.clear();return nullptr;}
    const uint64_t align=alignment<16?16:alignment;
    world.front=(world.front+align-1)/align*align;
    if(world.front+bytes>arena.size())throw std::runtime_error("controlled arena extent");
    void* out=arena.data()+world.front;world.front+=bytes;
    // Fresh pages as the original heaps return them: nonzero contents survive unwritten fields.
    if(bytes<=0x10000)for(uint64_t i=0;i<bytes;++i)static_cast<uint8_t*>(out)[i]=uint8_t(0xa5^i);
    else std::memset(out,0xa5,bytes);
    return out;
}
// Native boundary stubs.
MSABI uint8_t NativeInitHeap(void* heap,uint64_t reserve,uint64_t initial,uint64_t commit,uint64_t alignment,
                             const char* name,void* logs,int32_t logCount,uint8_t large) {
    Log("heap "+Pointer(heap)+" "+std::to_string(reserve)+" "+std::to_string(initial)+" "+std::to_string(commit)+" "+
        std::to_string(alignment)+" "+name+" "+Pointer(logs)+" "+std::to_string(logCount)+" "+std::to_string(large));
    std::memset(heap,0x3c,0x40);return 1;
}
MSABI void* NativeAllocHeap(void* heap,uint64_t bytes,uint64_t alignment,const char* name){Log("on "+Pointer(heap));return Allocate(bytes,alignment,name);}
MSABI void* NativeAllocMain(uint64_t bytes,const char* name){Log("main");return Allocate(bytes,16,name);}
MSABI uint64_t NativeBudget(const char* name){Log(std::string("budget ")+name);return world.budget;}
MSABI void NativeDiagnostic(const char* format,uint32_t value){Log(std::string("log ")+format+(std::strchr(format,'%')?std::to_string(value):""));}
MSABI uint8_t NativeSection(void* section,uint32_t spin){Log("cs "+Pointer(section)+" "+std::to_string(spin));return world.sectionResult;}
MSABI uint8_t NativeCondition(void* condition){Log("cv "+Pointer(condition));return 1;}
MSABI const char* NativeModule(){Log("module");return world.module.c_str();}
MSABI int64_t NativeOpen(const char* path){
    Log(std::string("open ")+path);
    auto it=world.files.find(path);
    if(it==world.files.end())return -1;
    world.open[world.nextHandle]={path,0};return world.nextHandle++;
}
MSABI int64_t NativeSize(int64_t file){Log("size "+std::to_string(file));return int64_t(world.files.at(world.open.at(file).first).size());}
MSABI uint32_t NativeRead(int64_t file,void* destination,uint32_t bytes){
    Log("read "+std::to_string(file)+" "+Pointer(destination)+" "+std::to_string(bytes));
    auto& [name,position]=world.open.at(file);const auto& data=world.files.at(name);
    if(position+bytes>data.size())throw std::runtime_error("controlled short read");
    std::memcpy(destination,data.data()+position,bytes);position+=bytes;return bytes;
}
MSABI int64_t NativeSeek(int64_t file,int64_t offset){Log("seek "+std::to_string(file)+" "+std::to_string(offset));world.open.at(file).second=uint64_t(offset);return offset;}
MSABI void NativeClose(int64_t file){Log("close "+std::to_string(file));world.open.erase(file);}
MSABI uint8_t NativeExists(const char* path){Log(std::string("exists ")+path);return world.files.contains(path);}
MSABI void* NativeSystem(){Log("system");return reinterpret_cast<void*>(0x5000);}
MSABI void NativeErrorCallback(void*,uint64_t callback,uint8_t enable,void* context){
    // 32266e0 forwards only callback/enable/context to 32264a0.
    Log("error callback "+std::to_string(callback-kBase)+" "+std::to_string(enable)+" "+Pointer(context));
}
MSABI void* NativeQueue(void* system,const uint32_t* description){
    Log("queue "+std::to_string(uintptr_t(system))+" "+std::to_string(description[0])+" "+std::to_string(description[1])+" "+
        Read<const char*>(description,8));
    return reinterpret_cast<void*>(0x5100+16*(world.log.size()%64));
}
MSABI void* NativePermanent(uint64_t bytes,uint32_t alignment,const char* name){Log("permanent");return Allocate(bytes,alignment,name);}
MSABI void* NativeObject(uint64_t bytes){Log("object");return Allocate(bytes,16,"object");}
MSABI uint32_t NativeLibOpen(void* system,const char* path){
    Log("lib open "+std::to_string(uintptr_t(system))+" "+path);
    if(world.libOpens++==world.failLibOpen)return 0;
    auto [it,inserted]=world.libFiles.try_emplace(path,uint32_t(world.libFiles.size()+1));
    return it->second+(inserted?0:0x100);
}
MSABI uint64_t NativeLibBytes(void* system,uint32_t file){Log("lib bytes "+std::to_string(uintptr_t(system))+" "+std::to_string(file));return file%5?file*0x1000:0;}
// 30d0940/2a45c00's UTF-8 <-> UTF-16 conversions, ASCII only (the controlled paths are ASCII).
MSABI int NativeToWide(uint32_t page,uint32_t flags,const char* in,int32_t count,uint16_t* out,int32_t room){
    if(page!=65001||flags||count!=-1)throw std::runtime_error("controlled MultiByteToWideChar arguments");
    int32_t n=0;do{if(n>=room)return 0;out[n]=uint8_t(in[n]);}while(in[n++]);return n;
}
MSABI int NativeToUtf8(uint32_t page,uint32_t flags,const uint16_t* in,int32_t count,char* out,int32_t room,const char*,int32_t*){
    if(page!=65001||flags||count!=-1)throw std::runtime_error("controlled WideCharToMultiByte arguments");
    int32_t n=0;do{if(n>=room)return 0;out[n]=char(in[n]);}while(in[n++]);return n;
}
MSABI uint64_t NativeThread(uint64_t procedure,void* worker,uint32_t stack,const char* name,uint32_t priority,int32_t affinity){
    Log("thread "+std::to_string(procedure-kBase)+" "+Pointer(worker)+" "+std::to_string(stack)+" "+name+" "+
        std::to_string(priority)+" "+std::to_string(affinity));
    return 0x7000+world.threads++;
}
MSABI void* NativeEvent(void* attributes,int32_t manual,int32_t initial,const void* name){
    Log("event "+Pointer(attributes)+" "+std::to_string(manual)+" "+std::to_string(initial)+" "+Pointer(name));
    return reinterpret_cast<void*>(uintptr_t(0x9000+world.events++));
}
// 3aa410 formats "RingAllocator %s" into 3134a60's 32-byte stack name, read only by the controlled
// section/condition initializers (whose name argument the OS ignores); its formatter needs a TEB.
MSABI int NativeRingName(char* out,const char*,const char*){out[0]=0;return 0;}
// 2af4760 reads this thread's current allocator from module TLS; 2a40cd0 uses it only for a compressed TOC.
MSABI void* NativeThreadAllocator(){return reinterpret_cast<void*>(0x4141);}

MSABI uint64_t NativeReadMemory(void* queue,void* destination,uint32_t file,uint32_t offset,uint32_t bytes,uint32_t* status,uint8_t compressed){
    Log("read memory "+std::to_string(uintptr_t(queue))+" "+std::to_string(uintptr_t(destination))+" "+std::to_string(file)+" "+
        std::to_string(offset)+" "+std::to_string(bytes)+" "+Pointer(status)+" "+std::to_string(compressed));
    return 0x77;
}
MSABI uint64_t NativeReadObject(void* queue,void* destination,uint32_t value,const uint8_t* descriptor,uint32_t file,uint32_t offset,
                                uint32_t bytes,uint32_t* status){
    std::string d=descriptor?Pointer(descriptor)+":"+std::to_string(Read<uint64_t>(descriptor))+","+std::to_string(Read<uint64_t>(descriptor,8))+
        ","+std::to_string(Read<uint64_t>(descriptor,16)):"null";
    Log("read object "+std::to_string(uintptr_t(queue))+" "+std::to_string(uintptr_t(destination))+" "+std::to_string(value)+" "+d+" "+
        std::to_string(file)+" "+std::to_string(offset)+" "+std::to_string(bytes)+" "+Pointer(status));
    return 0x78;
}
MSABI uint64_t NativeReadObjectPlain(void* queue,void* destination,uint32_t value,uint32_t file,uint32_t offset,uint32_t bytes,uint32_t* status){
    return NativeReadObject(queue,destination,value,nullptr,file,offset,bytes,status);
}
MSABI uint64_t NativeSignal(void* queue,void* event,void* destination,uint64_t value){
    Log("signal "+std::to_string(uintptr_t(queue))+" "+std::to_string(uintptr_t(event))+" "+Pointer(destination)+" "+std::to_string(value));
    return 0x79;
}
MSABI void NativeSubmit(void* queue){Log("submit "+std::to_string(uintptr_t(queue)));}
MSABI void NativeLock(void* section){Log("lock "+Pointer(section));}
MSABI void NativeUnlock(void* section){Log("unlock "+Pointer(section));}
uint32_t waitResult=0;
MSABI uint32_t NativeWaitMultiple(uint32_t count,void* const* events,int32_t all,uint32_t milliseconds){
    Log("wait "+std::to_string(count)+" "+Pointer(events)+" "+std::to_string(all)+" "+std::to_string(milliseconds));
    return waitResult;
}
struct PortServices final : msm2::fs::FileSystemServices {
    bool InitializeSection(void* s,uint32_t spin) override {return NativeSection(s,spin);}
    void InitializeCondition(void* c) override {NativeCondition(c);}
    const char* ModuleDirectory() override {return NativeModule();}
    int64_t OpenFile(const char* p) override {return NativeOpen(p);}
    int64_t FileSize(int64_t f) override {return NativeSize(f);}
    void ReadFile(int64_t f,void* d,uint32_t b) override {NativeRead(f,d,b);}
    void SeekFile(int64_t f,int64_t o) override {NativeSeek(f,o);}
    void CloseFile(int64_t f) override {NativeClose(f);}
    bool FileExists(const char* p) override {return NativeExists(p);}
    void InitializeHeap(msm2::settings::LinearHeap& h,uint64_t r,uint64_t i,uint64_t c,uint64_t a,const char* n,uint8_t l) override {
        NativeInitHeap(&h,r,i,c,a,n,nullptr,0,l);
    }
    void* AllocateHeap(msm2::settings::LinearHeap& h,uint64_t b,uint64_t a,const char* n) override {return NativeAllocHeap(&h,b,a,n);}
    void* AllocateMain(uint64_t b,const char* n) override {return NativeAllocMain(b,n);}
    uint64_t Budget(const char* n) override {return NativeBudget(n);}
    void RingSize(uint32_t b) override {NativeDiagnostic("FS command ring buffer size: %d bytes\n",b);}
    void* CreateSystem() override {return NativeSystem();}
    void SetErrorCallback(uint64_t c,uint8_t e,void* x) override {NativeErrorCallback(nullptr,c,e,x);}
    void* CreateQueue(void* system,const Queue& q) override {
        std::array<uint8_t,16> packed;Write(packed.data(),0,q.capacity);Write(packed.data(),4,q.stagingBytes);Write(packed.data(),8,q.name);
        return NativeQueue(system,reinterpret_cast<const uint32_t*>(packed.data()));
    }
    uint32_t OpenIoFile(void* system,const char* p) override {return NativeLibOpen(system,p);}
    uint64_t IoFileBytes(void* system,uint32_t f) override {return NativeLibBytes(system,f);}
    uint64_t ReadMemory(void* q,void* d,uint32_t f,uint32_t o,uint32_t b,uint32_t* s,uint8_t c) override {return NativeReadMemory(q,d,f,o,b,s,c);}
    uint64_t ReadObject(void* q,void* d,uint32_t v,const void* x,uint32_t f,uint32_t o,uint32_t b,uint32_t* s) override {
        return NativeReadObject(q,d,v,static_cast<const uint8_t*>(x),f,o,b,s);
    }
    uint64_t Signal(void* q,void* e,void* d,uint64_t v) override {return NativeSignal(q,e,d,v);}
    void Submit(void* q) override {NativeSubmit(q);}
    uint32_t WaitAny(void* const* e,uint32_t ms) override {return NativeWaitMultiple(4,e,0,ms);}
    void* AllocatePermanent(uint64_t b,uint32_t a,const char* n) override {return NativePermanent(b,a,n);}
    void* AllocateObject(uint64_t b) override {return NativeObject(b);}
    void Lock(void* s) override {NativeLock(s);}
    void Unlock(void* s) override {NativeUnlock(s);}
    void Wake(void*) override {throw std::runtime_error("unused");}
    void WakeAll(void*) override {throw std::runtime_error("unused");}
    void Sleep(void*,void*) override {throw std::runtime_error("unused");}
    int64_t Counter() override {throw std::runtime_error("unused");}
    void HandleAssetRequest(void*,uint8_t*) override {throw std::runtime_error("unused");}
    bool DispatchReads(void*,uint8_t,const void*,uint32_t) override {throw std::runtime_error("unused");}
    uint8_t LooseRead(void*,void*,uint32_t,uint64_t,uint32_t) override {throw std::runtime_error("unused");}
    void ExitThread() override {throw std::runtime_error("unused");}
    // 2a42eb0's boundaries, not reached here.
    uint32_t CurrentThreadId() override {throw std::runtime_error("unused");}
    bool ArchiveOpen(void*,int32_t) override {throw std::runtime_error("unused");}
    uint8_t LoadCallback(uint64_t,void*,const void*,void*) override {throw std::runtime_error("unused");}
    bool TryLock(void*) override {throw std::runtime_error("unused");}
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("unused");}
    void LabelFailure() override {NativeDiagnostic("[StreamingFileSystem] Could not allocate the completed version label.\n",0);}
    uint32_t CreateThread(uint32_t p,void* w,uint32_t s,const char* n) override {
        return uint32_t(NativeThread(kBase+p,w,s,n,3,exe->ref<int32_t>(0xc149e20)));
    }
    void* CreateEvent() override {return NativeEvent(nullptr,0,0,nullptr);}
};

MSABI int CrtIsAlpha(int c){return (c>='A'&&c<='Z')||(c>='a'&&c<='z')?0x102:0;}
// __stdio_common_vsnprintf_s for the %s/%d path formats 3085f70 receives; truncation returns -1 with a cleared buffer.
MSABI int CrtFormat(uint64_t,char* out,uint64_t count,uint64_t,const char* format,void*,__builtin_ms_va_list args){
    std::string text;
    for(const char* f=format;*f;++f){
        if(*f!='%'){text+=*f;continue;}
        ++f;
        if(*f=='s'){const char* v=__builtin_va_arg(args,const char*);text+=v?v:"(null)";}
        else if(*f=='d'){text+=std::to_string(__builtin_va_arg(args,int));}
        else if(*f=='%')text+='%';
        else throw std::runtime_error("controlled formatter: unsupported conversion");
    }
    if(text.size()>=count){if(count)out[0]=0;return -1;}
    std::memcpy(out,text.c_str(),text.size()+1);return int(text.size());
}
std::vector<uint8_t> ReadAll(const std::string& path){
    std::ifstream f(path,std::ios::binary);if(!f)throw std::runtime_error("missing "+path);
    return {std::istreambuf_iterator<char>(f),{}};
}
std::string RandomPath(unsigned n){static constexpr char a[]="ab/\\\\//cZ:._";std::string s;for(unsigned i=0;i<n;++i)s+=a[Random()%(sizeof a-1)];return s;}

void Leaves(){
    const auto normalize=reinterpret_cast<uint64_t(MSABI*)(char*)>(exe->at(0x30cf7b0));
    const auto parent=reinterpret_cast<void(MSABI*)(const char*,char*,uint64_t)>(exe->at(0x30d0b20));
    const auto concat=reinterpret_cast<uint64_t(MSABI*)(char*,uint64_t,const char*,const char*,const char*,const char*)>(exe->at(0x3082180));
    const auto append=reinterpret_cast<uint64_t(MSABI*)(char*,uint64_t,const char*)>(exe->at(0x30820f0));
    const auto absolute=reinterpret_cast<uint8_t(MSABI*)(const char*)>(exe->at(0x30cf520));
    const auto heapMemory=reinterpret_cast<uint8_t(MSABI*)(void*,void*,uint64_t,uint64_t,const char*,void*,int32_t)>(exe->at(0x3131c90));
    for(unsigned trial=0;trial<200000;++trial){
        std::string text=RandomPath(Random()%24);
        std::array<char,64> a{},b{};for(auto& c:a)c=char(Random());b=a;
        std::memcpy(a.data(),text.c_str(),text.size()+1);std::memcpy(b.data(),text.c_str(),text.size()+1);
        Require(normalize(a.data())==msm2::fs::NormalizePath(b.data())&&a==b,"30cf7b0 normalize");
        const uint64_t capacity=1+Random()%32;
        for(auto& c:a)c=char(Random());b=a;
        const char* source=trial%97?text.c_str():nullptr;
        parent(source,a.data(),capacity);msm2::fs::ParentPath(source,b.data(),capacity);
        Require(a==b,"30d0b20 parent");
        std::string p1=RandomPath(Random()%20),p2=RandomPath(Random()%20),p3=RandomPath(Random()%12);
        for(auto& c:a)c=char(Random());b=a;
        const char* first=trial%13?p1.c_str():nullptr;
        const char* second=trial%7?p2.c_str():nullptr;const char* third=second&&trial%3?p3.c_str():nullptr;
        const uint64_t room=1+Random()%40;
        const uint64_t r1=concat(a.data(),room,first,second,third,nullptr);
        const uint64_t r2=msm2::fs::ConcatenateBounded(b.data(),room,first,{second,third,nullptr});
        Require(r1==r2&&a==b,"3082180 concatenate");
        const uint64_t present=std::strlen(a.data());
        if(present<room){
            const uint64_t r3=append(a.data(),room,p3.c_str()),r4=msm2::fs::AppendBounded(b.data(),room,p3.c_str());
            Require(r3==r4&&a==b,"30820f0 append");
        }
        std::string t=RandomPath(Random()%4);
        if(trial%5==0&&t.size()>=2)t[1]=':';
        Require(bool(absolute(t.c_str()))==msm2::fs::IsAbsolutePath(t.c_str()),"30cf520 absolute");
        std::array<uint8_t,0x48> h1,h2;for(auto& c:h1)c=uint8_t(Random());h2=h1;
        const uint64_t alignment=trial%4==0?Random():Random()%300;
        const uint64_t bytes=Random();void* memory=reinterpret_cast<void*>(Random());void* log=reinterpret_cast<void*>(Random());
        const int32_t count=int32_t(Random());
        Require(heapMemory(h1.data(),memory,bytes,alignment,"FileSystemDebug",log,count)==1,"3131c90 result");
        msm2::fs::InitializeLinearHeapMemory(*reinterpret_cast<msm2::settings::LinearHeap*>(h2.data()),memory,bytes,alignment,"FileSystemDebug",log,count);
        Require(h1==h2,"3131c90 heap header");
    }
}

void Toc(const std::vector<uint8_t>& installed){
    const auto parse=reinterpret_cast<uint8_t(MSABI*)(void*,const void*)>(exe->at(0x2a40b50));
    std::vector<uint8_t> toc(installed.begin()+8,installed.end());
    msm2::actor::PrepareAssetData(toc.data());
    std::array<uint8_t,0x58> a,b;
    for(unsigned trial=0;trial<64;++trial){
        for(auto& c:a)c=uint8_t(Random());b=a;
        Require(parse(a.data(),toc.data())==1&&msm2::fs::ParseArchiveToc(b.data(),toc.data()),"2a40b50 result");
        Require(a==b,"2a40b50 archive TOC sections");
    }
    Require(Read<uint32_t>(a.data(),0x48)>0&&Read<uint32_t>(a.data(),0x4c)>0,"installed TOC archives/assets");
}

struct Snapshot {std::array<std::vector<uint8_t>,4> regions;std::vector<uint8_t> arena;uint64_t front;};
Snapshot Take(const std::array<uint8_t*,4>& images){
    Snapshot out{{},{arena.begin(),arena.begin()+world.front},world.front};
    for(size_t r=0;r<4;++r)out.regions[r].assign(images[r],images[r]+kRegions[r].bytes);
    return out;
}
void Startup(const std::vector<uint8_t>& installed){
    exe->patch_jump(0x2af4760,reinterpret_cast<void*>(NativeThreadAllocator));
    exe->patch_jump(0x3aa410,reinterpret_cast<void*>(NativeRingName));
    exe->patch_jump(0x3131ab0,reinterpret_cast<void*>(NativeInitHeap));
    exe->patch_jump(0x3131670,reinterpret_cast<void*>(NativeAllocHeap));
    exe->patch_jump(0x3133fb0,reinterpret_cast<void*>(NativeAllocMain));
    exe->patch_jump(0x30f7cc0,reinterpret_cast<void*>(NativeBudget));
    exe->patch_jump(0x307e3b0,reinterpret_cast<void*>(NativeDiagnostic));
    exe->patch_jump(0x3083310,reinterpret_cast<void*>(NativeSection));
    exe->patch_jump(0x30832f0,reinterpret_cast<void*>(NativeCondition));
    exe->patch_jump(0x30d3ef0,reinterpret_cast<void*>(NativeModule));
    exe->patch_jump(0x30d2b90,reinterpret_cast<void*>(NativeOpen));
    exe->patch_jump(0x30d36e0,reinterpret_cast<void*>(NativeSize));
    exe->patch_jump(0x30d3240,reinterpret_cast<void*>(NativeRead));
    exe->patch_jump(0x30d3510,reinterpret_cast<void*>(NativeSeek));
    exe->patch_jump(0x30d1290,reinterpret_cast<void*>(NativeClose));
    exe->patch_jump(0x30d2150,reinterpret_cast<void*>(NativeExists));
    exe->patch_jump(0x3226570,reinterpret_cast<void*>(NativeSystem));
    exe->patch_jump(0x32266e0,reinterpret_cast<void*>(NativeErrorCallback));
    exe->patch_jump(0x3226580,reinterpret_cast<void*>(NativeQueue));
    exe->patch_jump(0x3226630,reinterpret_cast<void*>(NativeLibOpen));
    exe->patch_jump(0x32265e0,reinterpret_cast<void*>(NativeLibBytes));
    exe->patch_jump(0x2af4460,reinterpret_cast<void*>(NativePermanent));
    exe->patch_jump(0x30f7460,reinterpret_cast<void*>(NativeObject));
    exe->patch_jump(0x3083550,reinterpret_cast<void*>(NativeThread));
    exe->set_import("kernel32.dll!CreateEventW",reinterpret_cast<void*>(NativeEvent));
    exe->set_import("kernel32.dll!MultiByteToWideChar",reinterpret_cast<void*>(NativeToWide));
    exe->set_import("kernel32.dll!WideCharToMultiByte",reinterpret_cast<void*>(NativeToUtf8));
    const auto native=reinterpret_cast<uint8_t(MSABI*)()>(exe->at(0x2a418d0));
    std::array<uint8_t*,4> images;for(size_t r=0;r<4;++r)images[r]=exe->at(kRegions[r].rva);
    uint8_t* heaps=images[1];
    uint8_t* engine=exe->at(0xc142b40);uint8_t* assets=exe->at(0xc143090);
    // The dx_scrnrdr identity from the original 2d2c030 itself.
    uint64_t dx=0;reinterpret_cast<void*(MSABI*)(void*)>(exe->at(0x2d2c030))(&dx);
    const msm2::fs::FileSystemInputs inputs{exe->at(0x9ffca60),*reinterpret_cast<msm2::settings::AssetManagerSettings*>(assets),
        *reinterpret_cast<msm2::settings::EngineSettings*>(engine),dx,kBase};
    PortServices services;
    std::array<std::string,4> overrides{"","C:\\Games\\MSM2\\toc","relative/toc","\\\\server\\share\\toc"};
    const std::string tocSetting="toc";
    uint64_t successes=0,failures=0,debugHeaps=0,directStorage=0,opens=0;
    for(unsigned trial=0;trial<400;++trial){
        world={};world.front=0;
        for(size_t r=0;r<4;++r)world.native[r]=images[r];
        world.module=trial%11?"Z:\\home\\player\\Games\\MSM2":"D:/Games/MSM2/";
        const std::string& override=overrides[trial%4];
        const std::string dir=override.empty()?world.module+"/"+tocSetting:override[1]==':'||override[0]=='\\'?override:world.module+"/"+override;
        // A missing or unreadable TOC faults the original in 2a40b50; only readable TOCs are roots.
        world.files[dir]=installed;
        world.budget=Random()%0x40000000;
        world.sectionResult=trial%31==3?0:1;
        // Inputs: settings, flags, capacities and the cold globals the original reads.
        for(size_t r=0;r<4;++r)for(uint32_t i=0;i<kRegions[r].bytes;++i)images[r][i]=uint8_t(Random());
        heaps[0]=0;Write<const char*>(heaps,8,override.empty()?nullptr:override.c_str());
        Write<const char*>(engine,0x58,tocSetting.c_str());
        engine[0x79]=uint8_t(trial%3?1+Random()%200:0);directStorage+=engine[0x79]!=0;
        assets[0x131]=uint8_t(trial%5==0);
        Write<int32_t>(assets,0x13c,int32_t(1+Random()%600));Write<int32_t>(assets,0x140,int32_t(1+Random()%2000));
        exe->ref<int32_t>(0xc149e20)=int32_t(Random());
        const bool dagstr=trial%2;
        static const std::array<const char*,4> checked{"File System Asset Command Buffer","File System File Command Buffer",
                                                       "File System Dispatched Reads Buffer","object"};
        const std::string failName=trial%17==5?checked[Random()%4]:"";
        std::string dagstrPath;
        {
            char parent[0x200]{};msm2::fs::ParentPath(dir.c_str(),parent,0x200);
            char dag[0x200],str[0x200];std::snprintf(dag,0x200,"%s\\dag",parent);std::snprintf(str,0x200,"%sstr",dag);
            msm2::fs::NormalizePath(str);dagstrPath=str;
            if(dagstr)world.files[dagstrPath]=std::vector<uint8_t>(1+Random()%4096,7);
        }
        const uint32_t failLib=trial%7?uint32_t(Random()%64):~0u;  // one IO-system open fails
        const Snapshot before=Take(images);
        const auto filesBefore=world.files;
        auto reset=[&](){world.log.clear();world.allocations=0;world.threads=world.events=0;world.open.clear();
                         world.nextHandle=0x100;world.failName=failName;world.files=filesBefore;world.libFiles.clear();
                         world.libOpens=0;world.failLibOpen=failLib;};
        reset();
        const uint8_t nativeResult=native();
        const Snapshot nativeAfter=Take(images);
        const auto nativeLog=world.log;
        // Port from the same inputs.
        for(size_t r=0;r<4;++r)std::memcpy(images[r],before.regions[r].data(),kRegions[r].bytes);
        world.front=before.front;reset();
        msm2::fs::FileSystemData portData;msm2::fs::FileSystemHeaps portHeaps;msm2::fs::StreamingData portStreaming;
        msm2::fs::VersionLabels portLabels;
        std::array<uint8_t*,4> port{portData.b,portHeaps.b,portStreaming.b,portLabels.b};
        for(size_t r=0;r<4;++r){std::memcpy(port[r],before.regions[r].data(),kRegions[r].bytes);world.port[r]=port[r];}
        msm2::fs::FileSystemState state{portData,portHeaps,portStreaming,portLabels};
        const bool portResult=msm2::fs::InitializeFileSystem(state,inputs,services);
        Require(uint8_t(portResult)==nativeResult,"2a418d0 result");
        Require(world.log==nativeLog,"boundary calls, order and arguments");
        opens+=std::count_if(nativeLog.begin(),nativeLog.end(),[](const std::string& l){return l.starts_with("lib open");});
        // Self-references: worker+0x268 holds the command ring's address (bb8ee98 natively).
        std::vector<uint8_t> portArena(arena.begin(),arena.begin()+world.front);
        if(void* worker=Read<void*>(portData.b,0xb8);uintptr_t(worker)>=uintptr_t(arena.data())&&uintptr_t(worker)<uintptr_t(arena.data())+world.front&&
           Read<void*>(worker,0x268)==portData.b){
            Write<uint64_t>(portArena.data(),uintptr_t(worker)-uintptr_t(arena.data())+0x268,kBase+kData.rva);
        }
        Require(world.front==nativeAfter.front&&portArena==nativeAfter.arena,"heap allocations: worker, TOC, rings, ids, labels");
        // The debug heap's name field holds a literal: the same text, at the owner's own address.
        if(Read<uint64_t>(nativeAfter.regions[1].data(),0xb0)!=Read<uint64_t>(before.regions[1].data(),0xb0)){
            Require(!std::strcmp(Read<const char*>(portHeaps.b,0xb0),Read<const char*>(nativeAfter.regions[1].data(),0xb0)),"debug heap name");
            Write(portHeaps.b,0xb0,Read<uint64_t>(nativeAfter.regions[1].data(),0xb0));
        }
        static constexpr std::array<const char*,4> names{"bb8ee98 FileSystem data","9f0d860 FileSystem heaps",
                                                         "bd0ef80 StreamingFileSystem","c149d60 version labels"};
        for(size_t r=0;r<4;++r)Require(!std::memcmp(port[r],nativeAfter.regions[r].data(),kRegions[r].bytes),names[r]);
        if(nativeResult)++successes;else ++failures;
        debugHeaps+=dagstr&&nativeResult;
        world.port={};
    }
    Require(successes>250&&failures>15&&debugHeaps>100&&directStorage>200&&opens>10000,"success/failure/debug heap/DirectStorage/open coverage");
    std::printf("startup: 400 roots %llu successes %llu failures %llu debug heaps %llu DirectStorage %llu IO-system opens\n",
        (unsigned long long)successes,(unsigned long long)failures,(unsigned long long)debugHeaps,(unsigned long long)directStorage,
        (unsigned long long)opens);
}
// 2a45e70 batches, 2a45990 submit, 2a46240 wait on random StreamingFileSystem state.
void Streaming(){
    exe->patch_jump(0x32265a0,reinterpret_cast<void*>(NativeReadMemory));
    exe->patch_jump(0x32265b0,reinterpret_cast<void*>(NativeReadObject));
    exe->patch_jump(0x32265c0,reinterpret_cast<void*>(NativeReadObjectPlain));
    exe->patch_jump(0x32265d0,reinterpret_cast<void*>(NativeSignal));
    exe->patch_jump(0x3226710,reinterpret_cast<void*>(NativeSubmit));
    exe->patch_jump(0x3083150,reinterpret_cast<void*>(NativeLock));
    exe->patch_jump(0x3083340,reinterpret_cast<void*>(NativeUnlock));
    exe->set_import("kernel32.dll!WaitForMultipleObjects",reinterpret_cast<void*>(NativeWaitMultiple));
    const auto enqueue=reinterpret_cast<uint64_t*(MSABI*)(uint64_t*,uint32_t,const void*,uint8_t*,uint8_t)>(exe->at(0x2a45e70));
    const auto submit=reinterpret_cast<void(MSABI*)()>(exe->at(0x2a45990));
    const auto wait=reinterpret_cast<uint32_t(MSABI*)(uint8_t*,uint64_t*,uint8_t*,uint32_t)>(exe->at(0x2a46240));
    uint8_t* stream=exe->at(kStreaming.rva);uint8_t* labels=exe->at(kLabels.rva);
    PortServices services;
    std::array<uint8_t,0x48*8> records;std::array<uint8_t,0x48> events;std::array<uint32_t,16> ids;
    std::array<uint64_t,4> labelObjects;
    uint64_t batches=0,rejected=0,signals=0,timeouts=0,waits=0;
    for(unsigned trial=0;trial<200000;++trial){
        world={};
        world.native[2]=stream;world.native[3]=labels;
        for(uint32_t i=0;i<kStreaming.bytes;++i)stream[i]=uint8_t(Random());
        for(uint32_t i=0;i<kLabels.bytes;++i)labels[i]=uint8_t(Random());
        const uint32_t files=uint32_t(Random()%16);Write(stream,0x118,files);
        for(auto& id:ids)id=uint32_t(Random());
        Write(stream,0x110,ids.data());
        for(uint64_t q=0;q<4;++q){
            Write<uint64_t>(stream,0xd0+q*8,trial%9==0&&q==1?0:0x6000+q);
            labelObjects[q]=(uint64_t(Random()%12)<<60)|(Random()&0x0fffffffffffffffull);
            Write(stream,0xf0+q*8,&labelObjects[q]);
            if(trial%5)Write(stream,0xb0+q*8,(uint64_t(q+3)<<60)|(trial%11==0?0x0fffffffffffffffull:Random()%1000));
        }
        for(auto& b:records)b=uint8_t(Random());
        const uint32_t count=uint32_t(Random()%7);
        for(uint32_t i=0;i<count;++i){
            uint8_t* r=records.data()+i*0x48;
            uint32_t file=uint32_t(Random()%(files+1));if(trial%13==0&&i==count-1)file=files+1+uint32_t(Random()%3);
            if(file==files)file=files?files-1:1+uint32_t(Random()%3);  // the one-past read is not a root
            Write<uint64_t>(r,0x28,(uint64_t(file)<<32)|uint32_t(Random()));
            Write<uint32_t>(r,0x40,uint32_t(Random()%(trial%17==0?6:4)));
        }
        for(auto& b:events)b=uint8_t(Random());
        uint8_t* eventBlock=trial%3?events.data():nullptr;
        const uint8_t priority=uint8_t(Random()%4);
        const auto before=std::vector<uint8_t>(stream,stream+kStreaming.bytes);
        const auto labelsBefore=std::vector<uint8_t>(labels,labels+kLabels.bytes);
        const auto eventsBefore=events;
        uint64_t nativeVersion=0x5151,portVersion=0x5151;
        world.log.clear();
        Require(enqueue(&nativeVersion,count,records.data(),eventBlock,priority)==&nativeVersion,"2a45e70 return");
        submit();
        const auto nativeLog=world.log;
        const auto nativeStream=std::vector<uint8_t>(stream,stream+kStreaming.bytes);
        const auto nativeEvents=events;
        std::memcpy(stream,before.data(),kStreaming.bytes);events=eventsBefore;
        msm2::fs::StreamingData portStream;msm2::fs::VersionLabels portLabels;
        std::memcpy(portStream.b,before.data(),kStreaming.bytes);std::memcpy(portLabels.b,labelsBefore.data(),kLabels.bytes);
        world.port[2]=portStream.b;world.port[3]=portLabels.b;world.log.clear();
        Require(msm2::fs::EnqueueReads(&portVersion,count,records.data(),eventBlock,priority,portStream,portLabels,services)==&portVersion,"port return");
        msm2::fs::SubmitReads(portStream,services);
        Require(world.log==nativeLog,"2a45e70/2a45990 IO-system calls, order and arguments");
        Require(portVersion==nativeVersion,"2a45e70 batch version");
        Require(!std::memcmp(portStream.b,nativeStream.data(),kStreaming.bytes),"bd0ef80 versions");
        Require(events==nativeEvents&&!std::memcmp(portLabels.b,labels,kLabels.bytes),"events/labels untouched");
        batches+=count>0;rejected+=nativeVersion==0x1000000000000000ull;
        signals+=std::count_if(nativeLog.begin(),nativeLog.end(),[](const std::string& l){return l.starts_with("signal");});
        // Wait: WaitForMultipleObjects result and the microsecond timeout.
        waitResult=std::array<uint32_t,7>{0,1,2,3,0x102,4,0xffffffff}[Random()%7];
        const uint32_t timeout=trial%4==0?0:uint32_t(Random()%(trial%8?5000:0xffffffff));
        uint64_t v1=Random(),v2=v1;uint8_t b1=uint8_t(Random()),b2=b1;
        world.log.clear();
        const uint32_t r1=wait(events.data(),&v1,&b1,timeout);
        const auto waitLog=world.log;world.log.clear();
        const uint32_t r2=msm2::fs::WaitReads(events.data(),&v2,&b2,timeout,services);
        Require(r1==r2&&v1==v2&&b1==b2&&world.log==waitLog,"2a46240 wait");
        timeouts+=r1==1;waits+=r1==0;
        world.port={};
    }
    Require(batches>150000&&rejected>5000&&signals>200000&&timeouts>20000&&waits>50000,"batch/rejection/signal/wait coverage");
    std::printf("streaming: 200000 roots %llu batches %llu rejected %llu signals %llu timeouts %llu completions\n",
        (unsigned long long)batches,(unsigned long long)rejected,(unsigned long long)signals,(unsigned long long)timeouts,(unsigned long long)waits);
}
}  // namespace
int main(){
    try{
        const std::string dir=std::string(std::getenv("HOME"))+"/Games/MSM2";
        auto image=ts::PeImage::load(dir+"/Spider-Man2.exe");exe=&image;
        auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        // Leaf memory routines come from the prefix's ucrtbase; its formatter needs a TEB, so the two CRT
        // calls 3085f70/30cf520 make get C-locale equivalents here.
        for(const char* name:{"memcpy","memmove","memset"})
            if(image.iat.contains(std::string("vcruntime140.dll!")+name))
                image.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
        image.set_import("api-ms-win-crt-string-l1-1-0.dll!isalpha",reinterpret_cast<void*>(CrtIsAlpha));
        image.set_import("api-ms-win-crt-stdio-l1-1-0.dll!__stdio_common_vsnprintf_s",reinterpret_cast<void*>(CrtFormat));
        const auto installed=ReadAll(dir+"/toc");
        Leaves();Toc(installed);Startup(installed);Streaming();
        std::printf("FileSystem startup: %llu checks0\n",(unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"file system: %s\n",e.what());return 1;}
}
