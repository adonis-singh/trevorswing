//Original295f800 with unpatched owned/borrowed name setters and basename; actual storage/allocator/catalogue services controlled.
#include "msm2/actor.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace msm2::actor;
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint64_t randomState=0x4173736574437274;
uint64_t Random() {randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
alignas(8) std::array<uint8_t,512> manager,savedManager,expectedManager;
alignas(8) std::array<uint8_t,4096> storage,savedStorage,expectedStorage;
std::array<char,4096> nameBuffer,savedName,expectedName;
const char* catalogue;
int32_t slot;
unsigned mutation,copyCalls;
bool copyFails,insertFails,immediate;
bool nativeSupport=false;
AssetCatalogue* catalogueState;
void* nameHeap;
void** createdCallback;
uint8_t* output;
struct Event {
    unsigned kind;uint64_t first,second;std::string text,purpose;
    std::array<uint8_t,512> manager;std::array<uint8_t,4096> storage;
    bool operator==(const Event&) const=default;
};
std::vector<Event> events;
struct Services final : AssetCreateServices,AssetNameAllocationServices,UidInsertServices {
    [[noreturn]] void DivisionFault() override {std::abort();}
    void Log(unsigned kind,uint64_t first=0,uint64_t second=0,const char* text=nullptr,const char* purpose=nullptr) {
        events.push_back({kind,first,second,text?text:"<null>",purpose?purpose:"<null>",manager,storage});
    }
    void DeleteName(void* pointer) override {
        Log(0,reinterpret_cast<uintptr_t>(pointer));
        if(mutation&1)storage[3]^=0x90;
        if(mutation&2)Write<uint64_t>(storage.data()+0x18,Random());
    }
    const char* Name(uint64_t id) override {
        if(nativeSupport)return CatalogueAssetName(*catalogueState,id,*this);
        Log(1,id);return catalogue;
    }
    int32_t FreeSlot(void* pool) override {
        Log(2,reinterpret_cast<uintptr_t>(pool));
        if(mutation&1)Write(manager.data()+0x40,storage.data()+128);
        if(mutation&2)Write<uint32_t>(manager.data()+0x6c,0xfffffff7);
        return slot;
    }
    char* CopyName(const char* text,const char* purpose) override {
        if(nativeSupport)return CopyAssetName(text,purpose,nameHeap,*this);
        Log(3,copyCalls++,0,text,purpose);
        if(copyFails)return nullptr;
        const size_t bytes=std::strlen(text)+1;
        if(bytes>nameBuffer.size())std::abort();
        std::memmove(nameBuffer.data(),text,bytes);return nameBuffer.data();
    }
    void* AllocateName(void* heap,uint64_t bytes,const char* purpose,uint32_t alignment) override {
        Log(8,bytes,alignment,nullptr,purpose);++copyCalls;
        if(heap!=nameHeap || bytes>2048)std::abort();
        return copyFails?nullptr:nameBuffer.data()+2048;
    }
    void FreeName(void* heap,void* allocation) override {
        Log(9,uintptr_t(heap),uintptr_t(allocation));
        if(heap!=nameHeap)std::abort();
    }
    void* AllocateUid(void*,uint64_t,const char*,uint32_t) override {std::abort();}
    void FreeUid(void*,void*) override {std::abort();}
    void FormatId(std::span<char,64> out,uint64_t id) override {
        Log(4,id);std::snprintf(out.data(),out.size(),"asset-%016llx",(unsigned long long)id);
    }
    bool Immediate(void* callback,void* context,void* record) override {
        Log(5,reinterpret_cast<uintptr_t>(context),reinterpret_cast<uintptr_t>(record));
        if(callback!=Read<void*>(manager.data()+0x108))std::abort();
        if(mutation&4) {Write(manager.data()+8+8,storage.data()+2048);*createdCallback=nullptr;}
        return immediate;
    }
    void* Insert(void* map,uint64_t id) override {
        if(nativeSupport)return InsertUidMap(map,id,*this);
        Log(6,id,reinterpret_cast<uintptr_t>(map));
        if(mutation&8)Write(manager.data()+0x48,uint64_t(64));
        return insertFails?nullptr:storage.data()+3072;
    }
    void Created(void* callback,void* record) override {
        Log(7,reinterpret_cast<uintptr_t>(callback),reinterpret_cast<uintptr_t>(record));
        if(mutation&1)Write<uint32_t>(static_cast<uint8_t*>(record)+4,7);
        if(mutation&2)output[8]^=0x55;
    }
} services;
void MSABI DeleteName(void* p) {services.DeleteName(p);}
const char* MSABI Name(uint64_t id) {return services.Name(id);}
int32_t MSABI FreeSlot(void* p) {return services.FreeSlot(p);}
char* MSABI CopyName(const char* text,const char* purpose) {return services.CopyName(text,purpose);}
int32_t MSABI FormatId(char* out,uint64_t bytes,const char*,uint64_t id) {
    if(bytes!=64)std::abort();services.FormatId(std::span<char,64>(out,64),id);return int32_t(std::strlen(out));
}
bool MSABI Immediate(void* context,void* record) {return services.Immediate(Read<void*>(manager.data()+0x108),context,record);}
void* MSABI Insert(void* map,uint64_t id) {return services.Insert(map,id);}
void MSABI Created(void* record) {services.Created(*createdCallback,record);}
void* MSABI AllocateName(void* heap,uint64_t bytes,const char* purpose,uint32_t alignment) {return services.AllocateName(heap,bytes,purpose,alignment);}
}
int main() {
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto create=reinterpret_cast<AssetResult*(MSABI*)(void*,AssetResult*,uint64_t,const char*,void*,void*,int32_t)>(exe.at(0x295f800));
    const auto owned=reinterpret_cast<void(MSABI*)(void*,char*)>(exe.at(0x295bd70));
    const auto borrowed=reinterpret_cast<void(MSABI*)(void*,const char*)>(exe.at(0x295bdf0));
    std::array<uint8_t,12> originalName,originalCopy,originalInsert;
    std::memcpy(originalName.data(),exe.at(0x29673b0),12);std::memcpy(originalCopy.data(),exe.at(0x2af3e60),12);
    std::memcpy(originalInsert.data(),exe.at(0x3093650),12);
    nameHeap=exe.at(0xbd523b0);
    AssetCatalogue nameState{exe.ref<uint32_t>(0xbadd160),exe.ref<const void*>(0xbadd168),
        exe.ref<const uint32_t*>(0xbadd190),exe.ref<const char*>(0xbadd198)};
    catalogueState=&nameState;
    uint64_t catalogueKey;uint32_t catalogueOffset=0;
    const auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    exe.set_import("vcruntime140.dll!memset",reinterpret_cast<void*>(crt.export_va("memset")));
    exe.set_import("vcruntime140.dll!memcpy",reinterpret_cast<void*>(crt.export_va("memcpy")));
    createdCallback=&exe.ref<void*>(0xbaa0ed8);
    exe.patch_jump(0x2af3ee0,reinterpret_cast<void*>(&DeleteName));exe.patch_jump(0x29673b0,reinterpret_cast<void*>(&Name));
    exe.patch_jump(0x312af80,reinterpret_cast<void*>(&FreeSlot));exe.patch_jump(0x2af3e60,reinterpret_cast<void*>(&CopyName));
    exe.patch_jump(0x3085f70,reinterpret_cast<void*>(&FormatId));exe.patch_jump(0x3093650,reinterpret_cast<void*>(&Insert));
    constexpr const char* paths[]={nullptr,"","a","a/b/c","///","a/b///","C:\\path\\file.actor","\\a\\b/","//a//b//c","a.b/c.d"};
    AssetResult result,savedResult,expectedResult;
    uint64_t checks=0,aliases=0,creates=0,rejections=0,notifications=0,clears=0;
    for(unsigned c=0;c<200000;++c) {
        if(c==100000) {
            nativeSupport=true;
            std::memcpy(exe.at(0x29673b0),originalName.data(),12);std::memcpy(exe.at(0x2af3e60),originalCopy.data(),12);
            std::memcpy(exe.at(0x3093650),originalInsert.data(),12);
            exe.patch_jump(0x312bd60,reinterpret_cast<void*>(&AllocateName));
        }
        const unsigned family=c%3;
        Dirty(manager.data(),manager.size());Dirty(storage.data(),storage.size());Dirty(nameBuffer.data(),nameBuffer.size());Dirty(result.b,sizeof result.b);
        const char* path=paths[(c/3)%std::size(paths)];
        std::fill(nameBuffer.begin(),nameBuffer.end(),'q');
        const size_t length=c%17==0?2047:c%19==0?1024:37;
        nameBuffer[length]=0;if(length>100)nameBuffer[length-19]='/';
        catalogue=c%4==0?nullptr:c%7==0?nameBuffer.data():path;
        slot=c%11==0?-1:int32_t(c%20);mutation=c%16;copyCalls=0;
        copyFails=c%13==0;insertFails=c%7==0;immediate=c%5==0;
        Write(manager.data()+0x40,storage.data());Write<uint64_t>(manager.data()+0x48,128);
        Write<int32_t>(manager.data()+0x6c,c%9==0?-1:int32_t(c%65539));
        Write(manager.data()+0x108,reinterpret_cast<void*>(&Immediate));Write<uint64_t>(manager.data()+0x110,0x123400+c);
        *createdCallback=c%7==0?nullptr:reinterpret_cast<void*>(&Created);
        output=result.b;
        if(family==0&&c%23==0)output=manager.data()+0x180;
        if(family==0&&c%29==0)output=storage.data()+256;
        aliases+=output!=result.b;
        auto& out=*reinterpret_cast<AssetResult*>(output);
        const uint64_t id=c%19==0?Random()&0x7fffffffffffffff:Random()|0x8000000000000000;
        catalogueKey=id;
        exe.ref<uint32_t>(0xbadd160)=catalogue?1:0;exe.ref<const void*>(0xbadd168)=&catalogueKey;
        exe.ref<const uint32_t*>(0xbadd190)=&catalogueOffset;exe.ref<const char*>(0xbadd198)=catalogue;
        if(nativeSupport)InitializeUidMap(manager.data()+8,storage.data()+3072,32*(8+4),4,services);
        void* parent=c%5==0?nullptr:storage.data()+3840;void* origin=reinterpret_cast<void*>(uintptr_t(0x432100+c));
        savedManager=manager;savedStorage=storage;savedName=nameBuffer;savedResult=result;
        void* savedCallback=*createdCallback;const uint64_t savedRandom=randomState;events.clear();
        AssetResult* expected=&out;
        if(family==0)expected=create(manager.data(),&out,id,path,parent,origin,int32_t(c));
        else if(family==1)owned(storage.data(),const_cast<char*>(catalogue));
        else borrowed(storage.data(),catalogue);
        expectedManager=manager;expectedStorage=storage;expectedName=nameBuffer;expectedResult=result;
        void* expectedCallback=*createdCallback;const unsigned expectedCopies=copyCalls;const auto expectedEvents=events;
        const uint64_t expectedRandom=randomState;
        manager=savedManager;storage=savedStorage;nameBuffer=savedName;result=savedResult;*createdCallback=savedCallback;copyCalls=0;randomState=savedRandom;events.clear();
        AssetResult* actual=&out;
        if(family==0)actual=CreateAssetRecord(manager.data(),out,id,path,parent,origin,*createdCallback,services);
        else if(family==1)SetOwnedAssetName(storage.data(),const_cast<char*>(catalogue),services);
        else SetBorrowedAssetName(storage.data(),catalogue,services);
        checks+=9;
        if(actual!=expected||manager!=expectedManager||storage!=expectedStorage||nameBuffer!=expectedName||std::memcmp(result.b,expectedResult.b,sizeof result.b)||
           *createdCallback!=expectedCallback||copyCalls!=expectedCopies||randomState!=expectedRandom||events!=expectedEvents) {
            std::printf("FAIL asset create%u family%u result%d manager%d storage%d names%d callback%d copies%u/%u events%zu/%zu\n",
                c,family,actual!=expected,manager!=expectedManager,storage!=expectedStorage,nameBuffer!=expectedName,*createdCallback!=expectedCallback,copyCalls,expectedCopies,events.size(),expectedEvents.size());return 1;
        }
        creates+=family==0;rejections+=family==0&&!Read<void*>(out.b);
        for(const auto& event:events) {notifications+=event.kind==7;clears+=event.kind==0;}
    }
    if(!aliases||!rejections||!notifications||!clears)return 1;
    std::printf("actor create original: %llu producer +owned/borrowed roots(total200000,100000 composed catalogue/name-copy/UID)/%llu full-state-result-service-order checks0;aliases%llu rejected%llu notifications%llu deletes%llu\n",
        (unsigned long long)creates,(unsigned long long)checks,(unsigned long long)aliases,(unsigned long long)rejections,(unsigned long long)notifications,(unsigned long long)clears);
}
