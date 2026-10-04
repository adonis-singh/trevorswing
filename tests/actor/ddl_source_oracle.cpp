// Owned installed DDL versus intact CRT registration and query parents. Only
// pointer placement differs; the complete authored tables and callback IDs do not.
#include "msm2/component_source.h"
#include "msm2/ddl_source.h"
#include "msm2/installed_image.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T>T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T>void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
uint64_t checks=0,fields=0,strings=0,enumerations=0,masks=0,queries=0;
[[noreturn]] void Fail(const char* what,uint32_t rva=0) {
    std::fprintf(stderr,"FAIL installed DDL %s RVA%x\n",what,rva);std::abort();
}
void Bytes(const void* a,const void* b,size_t n) {++checks;if(std::memcmp(a,b,n))Fail("bytes");}
void String(const void* a,const void* b) {
    ++checks;++strings;
    if(bool(a)!=bool(b) || (a && std::strcmp(static_cast<const char*>(a),static_cast<const char*>(b))))Fail("string");
}
void Names(const void* a,const void* b,uint32_t count) {
    const auto* p=static_cast<const uint8_t*>(a);const auto* q=static_cast<const uint8_t*>(b);
    for(uint32_t i=0;i<count;++i)String(Read<const void*>(p+i*8),Read<const void*>(q+i*8));
}
void Descriptor(const uint8_t* actual,const uint8_t* original,uint8_t kind) {
    std::array<uint8_t,0x30> copy;std::memcpy(copy.data(),actual,copy.size());
    const uint32_t count=Read<uint32_t>(original+(kind==11?0xc:0));
    const uint32_t hashOffset=kind==11?0x20:0x28,nameOffset=kind==11?0x28:0x20;
    Bytes(Read<const void*>(actual+hashOffset),Read<const void*>(original+hashOffset),count*4);
    Write(copy.data()+hashOffset,Read<uint64_t>(original+hashOffset));
    if(Read<uint64_t>(original+nameOffset)) {
        Names(Read<const void*>(actual+nameOffset),Read<const void*>(original+nameOffset),count);
        Write(copy.data()+nameOffset,Read<uint64_t>(original+nameOffset));
    }
    if(kind==11) {
        ++enumerations;String(Read<const void*>(actual),Read<const void*>(original));Write(copy.data(),Read<uint64_t>(original));
        for(uint32_t i=0;i<count;++i)if(msm2::settings::FindSelectValue(actual,Read<uint32_t>(Read<const uint8_t*>(original+hashOffset)+i*4))!=int32_t(i))Fail("enum query");
    } else {
        ++masks;Bytes(Read<const void*>(actual+0x18),Read<const void*>(original+0x18),count*4);
        Write(copy.data()+0x18,Read<uint64_t>(original+0x18));
        for(uint32_t i=0;i<count;++i) {
            uint32_t value=0;
            if(!msm2::settings::FindBitMask(actual,Read<uint32_t>(Read<const uint8_t*>(original+hashOffset)+i*4),&value) ||
               value!=Read<uint32_t>(Read<const uint8_t*>(original+0x18)+i*4))Fail("mask query");
        }
    }
    Bytes(copy.data(),original,copy.size());
}
void Metadata(const void* owned,const uint8_t* original,uint32_t rva,const ts::PeImage& exe) {
    const auto* actual=static_cast<const uint8_t*>(owned);std::array<uint8_t,0x110> copy;
    std::memcpy(copy.data(),actual,copy.size());
    for(const uint32_t offset:{0u,0x30u,0x38u,0x40u}) {
        String(Read<const void*>(actual+offset),Read<const void*>(original+offset));Write(copy.data()+offset,Read<uint64_t>(original+offset));
    }
    const uint32_t count=Read<uint16_t>(original+0x18);
    for(const auto [offset,stride]:{std::pair<unsigned,unsigned>{0x50,8},{0x58,4},{0x60,8},{0x68,1},
                                   {0x70,1},{0x78,1},{0x80,4},{0x88,4},{0x90,4},{0x98,8}}) {
        const auto* a=Read<const uint8_t*>(actual+offset);const auto* b=Read<const uint8_t*>(original+offset);
        if(!count || !b)continue;
        if(offset==0x60 || offset==0x98)Names(a,b,count);
        else if(offset==0x50) {
            const auto* kinds=Read<const uint8_t*>(original+0x68);
            for(uint32_t i=0;i<count;++i) {
                const uint8_t kind=kinds[i];
                const auto* left=Read<const uint8_t*>(a+i*8);const auto* right=Read<const uint8_t*>(b+i*8);
                if(kind==11)Descriptor(Read<const uint8_t*>(left),Read<const uint8_t*>(right),kind);
                else if(kind==12)Descriptor(left,right,kind);
                else if(left!=right)Fail("opaque descriptor",rva);
            }
        } else Bytes(a,b,count*stride);
        Write(copy.data()+offset,Read<uint64_t>(original+offset));
    }
    Bytes(copy.data(),original,copy.size());
    auto fieldIndex=reinterpret_cast<int32_t(MSABI*)(const void*,uint32_t)>(exe.at(0x30bd000));
    auto fieldAddress=reinterpret_cast<void*(MSABI*)(const void*,uint32_t,void*)>(exe.at(0x30bcac0));
    for(uint32_t i=0;i<count;++i) {
        const uint32_t hash=Read<uint32_t>(Read<const uint8_t*>(original+0x58)+i*4);
        if(msm2::settings::FieldIndex(owned,hash)!=fieldIndex(original,hash) ||
           msm2::settings::FieldAddress(owned,i,reinterpret_cast<void*>(uintptr_t(0x100000)))!=
           fieldAddress(original,i,reinterpret_cast<void*>(uintptr_t(0x100000))))Fail("field query",rva);
        fields+=2;
    }
}
struct Env final:msm2::settings::MapEnv,msm2::components::StaticTypeServices {
    [[noreturn]] void Fatal(msm2::settings::Reader&,const char* text)override{Fail(text);}
    [[noreturn]] void DivisionFault(msm2::settings::Reader&)override{Fail("division");}
    void* Allocate(void*,uint64_t,const char*,uint32_t)override{Fail("unexpected allocation");}
    void Free(void*,void*)override{Fail("unexpected free");}
    void DuplicateClass(const char*)override{Fail("duplicate class");}
};
}
int main() {
    const std::string dir=std::string(std::getenv("HOME"))+"/Games/MSM2";
    auto exe=ts::PeImage::load(dir+"/Spider-Man2.exe");
    auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
    for(const char* name:{"memcpy","memset"})
        exe.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
    msm2::assets::InstalledImage installed(dir);msm2::assets::DdlSource ddl(installed);
    msm2::components::InstalledComponentTypes classes(installed);
    Env env;msm2::settings::Reader reader{};
    void* head=nullptr;void* dependencies=nullptr;int32_t count=0;uint16_t uid=0;
    msm2::components::TypeRegistrationState state{head,count,dependencies,1,&uid};classes.initialize(state,env);
    unsigned missing=0;
    for(const auto& type:classes.classes()) {
        const std::string name=std::string(type.name)+"Prius";
        missing+=ddl.load(msm2::settings::NameHash(name.c_str()))==nullptr;
    }
    // Authored SimpleEnterVolume has a real Prius even though no class producer
    // exists. Preserve that distinction; do not fabricate its component class.
    if(!ddl.load(msm2::settings::NameHash("SimpleEnterVolumePrius")))Fail("authored volume metadata");
    for(uint32_t rva:{0xa003090u,0x9ffca60u,0x9ffc910u,0x9ffbdc0u,0xa024ee0u,0xa025c30u,0xa025ae0u})
        if(!ddl.load(exe.ref<uint32_t>(rva+8)))Fail("settings metadata",rva);
    if(ddl.load(0xdeadbeef))Fail("missing declaration");
    for(const auto& type:ddl.types())Metadata(type.metadata,exe.at(type.metadataRva),type.metadataRva,exe);
    auto* nativeRegistry=reinterpret_cast<msm2::settings::TypeRegistry*>(exe.at(0xc14e4b0));
    auto* nativeStorage=exe.at(0xc14e4f0);
    std::memset(nativeRegistry,0,sizeof *nativeRegistry);std::memset(nativeStorage,0x93,0x4b000);
    msm2::settings::TypeRegistry registry{};std::vector<uint8_t> storage(0x4b000,0x93);
    for(unsigned repeat=0;repeat<3;++repeat) {
        for(const auto& type:ddl.types())reinterpret_cast<void(MSABI*)()>(exe.at(type.initializerRva))();
        ddl.registerLoaded(registry,storage.data(),reader,env);
        auto copy=storage;
        const uint32_t capacity=Read<uint32_t>(registry.b+0x24);
        const auto* keys=Read<const uint8_t*>(registry.b+0x10);
        const auto* rows=Read<const uint8_t*>(registry.b+0x18);
        for(uint32_t i=0;i<capacity;++i)if(Read<uint32_t>(keys+i*4)) {
            const void* metadata=Read<const void*>(rows+i*8);bool found=false;
            for(const auto& type:ddl.types())if(metadata==type.metadata) {
                Write(copy.data()+(rows-storage.data())+i*8,exe.at(type.metadataRva));found=true;break;
            }
            if(!found)Fail("registry row identity");
        }
        Bytes(copy.data(),nativeStorage,copy.size());
        auto header=registry;Write(header.b+0x10,Read<const void*>(nativeRegistry->b+0x10));
        Write(header.b+0x18,Read<const void*>(nativeRegistry->b+0x18));Bytes(&header,nativeRegistry,sizeof header);
        auto nativeLookup=reinterpret_cast<void*(MSABI*)(void*,uint32_t)>(exe.at(0x30bc390));
        for(const auto& type:ddl.types()) {
            const uint32_t hash=Read<uint32_t>(static_cast<const uint8_t*>(type.metadata)+8);
            if(nativeLookup(nullptr,hash)!=exe.at(type.metadataRva) ||
               msm2::settings::LookupStruct(&registry,hash,reader,env)!=type.metadata)Fail("registry lookup",type.metadataRva);
            ++queries;
        }
    }
    const uint32_t baseUid=msm2::settings::NameHash("Component");exe.ref<uint32_t>(0xbae48ac)=baseUid;
    for(const auto& type:classes.classes()) {
        std::array<uint8_t,0xe8> original,actual;std::memcpy(original.data(),type.record,original.size());actual=original;
        reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x29baad0))(original.data());
        msm2::components::InitializeType(actual.data(),{&registry,baseUid},reader,env);
        const auto* got=Read<const void*>(actual.data()+0xc8);bool found=!got;
        for(const auto& metadata:ddl.types())if(got==metadata.metadata) {
            Write(actual.data()+0xc8,exe.at(metadata.metadataRva));found=true;break;
        }
        if(!found)Fail("component Prius identity");Bytes(actual.data(),original.data(),actual.size());
    }
    if(!fields || !enumerations || !masks || !queries || !missing)Fail("coverage");
    std::printf("Installed DDL %zu BODY/settings closure types,%llu full-table/header checks0,%llu field queries,%llu strings,%llu enum/%llu mask,%llu registry queries;29 actual component metadata parents,missing schemas%u preserved\n",
        ddl.types().size(),(unsigned long long)checks,(unsigned long long)fields,(unsigned long long)strings,
        (unsigned long long)enumerations,(unsigned long long)masks,(unsigned long long)queries,missing);
}
