#include "msm2/settings.h"
#include <algorithm>
#include <bit>
#include <cstring>

namespace msm2::settings {
namespace {
template<class T> T Read(const void* p) { T v; std::memcpy(&v,p,sizeof v); return v; }
template<class T> void Write(void* p,T v) { std::memcpy(p,&v,sizeof v); }
const uint8_t* Bytes(const void* p) { return static_cast<const uint8_t*>(p); }
}

int32_t FieldIndex(const void* metadata,uint32_t hash) {
    const uint16_t count=Read<uint16_t>(Bytes(metadata)+0x18);
    if(count) {
        const auto* hashes=Read<const uint8_t*>(Bytes(metadata)+0x58);
        for(uint32_t i=0;i<count;++i) if(Read<uint32_t>(hashes+uint64_t(i)*4)==hash) return int32_t(i);
    }
    return -1;
}
void* FieldAddress(const void* metadata,uint32_t index,void* object) {
    const auto* offsets=Read<const uint8_t*>(Bytes(metadata)+0x88);
    const uint32_t offset=Read<uint32_t>(offsets+uint64_t(index)*4);
    return reinterpret_cast<void*>(uintptr_t(object)+offset);
}

void* LookupStruct(const void* registry,uint32_t hash,Reader& reader,Errors& errors) {
    const auto* bytes=Bytes(registry);
    if(!bytes[2]) return nullptr;
    if(!hash) return nullptr;
    const auto* keys=Read<const uint8_t*>(bytes+0x10);
    if(!keys) return nullptr;
    const uint32_t capacity=Read<uint32_t>(bytes+0x24);
    const uint64_t product=uint64_t(hash)*0x9e3779b1;
    const uint32_t mixed=uint32_t(product)^uint32_t(product>>32);
    if(!capacity) errors.DivisionFault(reader);
    uint32_t index=mixed%capacity;
    for(;;) {
        const uint32_t key=Read<uint32_t>(keys+int64_t(std::bit_cast<int32_t>(index))*4);
        if(key==hash) break;
        if(!key) return nullptr;
        const uint32_t next=index+1;
        index=std::bit_cast<int32_t>(next)<std::bit_cast<int32_t>(capacity)?next:next-capacity;
    }
    if(std::bit_cast<int32_t>(index)<0) return nullptr;
    const uint32_t offset=index*Read<uint32_t>(bytes+0x2c);
    const auto* rows=Read<const uint8_t*>(bytes+0x18);
    return Read<void*>(rows+offset);
}

//3153360 writes only selected fields on hits, zeroes unknown children and retains name-path offsets.
void Select(Reader& reader,const char* name,uint32_t length,const int32_t& containerCount,
            const ContainerEntry* const& table,SelectorEnv& env) {
    const int32_t depth=Read<int32_t>(reader.b+0x144);
    if(depth==64) env.Fatal(reader,"Too many nested selectors in scope");
    const uint32_t hash=NameHash(name,length);
    const int64_t slot=int64_t(depth)*32;
    auto* child=reader.b+slot+0x148;
    if(depth<=0) {
        Binding binding;
        FindContainer(&binding,hash,containerCount,table);
        Write<uint16_t>(child,13);
        Write<uint32_t>(child+8,0);
        Write(child+0x10,Read<uint64_t>(binding.b));
        Write(child+0x18,Read<uint64_t>(binding.b+8));
        const int32_t copied=std::min(std::bit_cast<int32_t>(length),1023);
        std::memcpy(reader.b+0x948,name,size_t(int64_t(copied)));
        reader.b[0x948+int64_t(copied)]=0;
        if(!Read<void*>(child+0x10) && !reader.b[0x140])
            env.Warning(reader,"No such container: \"%.*s\"",length,name);
    } else {
        const auto* parent=reader.b+slot+0x128;
        if(!Read<void*>(parent+0x10)) std::memset(child,0,32);
        else {
            if(parent[1]!=0 || parent[0]!=13)
                env.FatalName(reader,"Parent is not a structure while trying to look up field '%.*s'",length,name);
            const int32_t previous=int32_t(std::strlen(reinterpret_cast<const char*>(reader.b+0x948)));
            Write<int32_t>(child+8,previous);
            if(previous<1023) reader.b[0x948+int64_t(previous)]='.';
            const int32_t copied=std::min(std::bit_cast<int32_t>(length),1022-previous);
            std::memcpy(reader.b+0x949+int64_t(previous),name,size_t(int64_t(copied)));
            const int32_t end=std::min<int32_t>(std::bit_cast<int32_t>(uint32_t(previous)+length+1),1023);
            reader.b[0x948+int64_t(end)]=0;
            const int32_t index=FieldIndex(Read<void*>(parent+0x18),hash);
            if(index==-1) {
                env.Warning(reader,"No such field: \"%.*s\"",length,name);
                const uint32_t offset=Read<uint32_t>(child+8);
                std::memset(child,0,32);
                Write(child+8,offset);
            } else {
                Write(child+0x10,FieldAddress(Read<void*>(parent+0x18),uint32_t(index),Read<void*>(parent+0x10)));
                const auto* metadata=Read<const uint8_t*>(parent+0x18);
                const uint8_t kind=Read<const uint8_t*>(metadata+0x68)[index];
                child[0]=kind;
                child[1]=Read<const uint8_t*>(metadata+0x70)[index];
                if(kind==13) {
                    const auto* typeHashes=Read<const uint8_t*>(metadata+0x90);
                    void* type=env.StructType(Read<uint32_t>(typeHashes+uint64_t(index)*4));
                    Write(child+0x18,type);
                    if(!type) env.FatalName(reader,"Field has unknown struct type: %.*s - did it register correctly in g_DDLRegistry?",length,name);
                } else if(kind==11 || kind==12) {
                    const auto* descriptors=Read<const uint8_t*>(metadata+0x50);
                    const auto* descriptor=Read<const uint8_t*>(descriptors+uint64_t(index)*8);
                    Write(child+0x18,kind==11?Read<const uint8_t*>(descriptor):descriptor);
                }
                const uint8_t group=child[1];
                if(group==1) {
                    const auto* counts=Read<const uint8_t*>(metadata+0x80);
                    Write(child+4,Read<uint32_t>(counts+uint64_t(index)*4));
                } else if(group==2) Write<uint32_t>(child+4,UINT32_MAX);
                else if(group==3) child[4]=Read<const uint8_t*>(metadata+0x78)[index];
            }
        }
    }
    Write<uint32_t>(reader.b+0x144,uint32_t(depth)+1);
}
}  //namespace msm2::settings
