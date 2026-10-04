#include "msm2/ddl_source.h"
#include "msm2/installed_image.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <stdexcept>
#include <vector>

namespace msm2::assets {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
[[noreturn]] void Schema() {throw std::runtime_error("MSM2 installed DDL: unsupported metadata schema");}
uint32_t Relative(uint32_t rva,const uint8_t* code,uint32_t length,uint32_t displacement) {
    const int64_t target=int64_t(rva)+length+Read<int32_t>(code+displacement);
    if(target<0 || target>UINT32_MAX)Schema();
    return uint32_t(target);
}
}
struct DdlMetadata::Impl {
    alignas(8) std::array<uint8_t,0x110> header;
    std::map<uint32_t,std::vector<uint8_t>> tables;
    std::map<uint64_t,std::vector<uint8_t>> strings;
    struct Enum {
        alignas(8) std::array<uint8_t,0x30> header;
        std::vector<uint8_t> hashes,names;
        void* pointer=nullptr;
    };
    struct Mask {
        alignas(8) std::array<uint8_t,0x30> header;
        std::vector<uint8_t> hashes,values,names;
    };
    std::vector<std::unique_ptr<Enum>> enums;
    std::vector<std::unique_ptr<Mask>> masks;

    void* string(InstalledImage& source,uint64_t address) {
        if(!address)return nullptr;
        auto [it,inserted]=strings.try_emplace(address);
        auto& value=it->second;
        if(inserted) {
            const uint32_t rva=source.rva(address);
            // Installed declaration strings are bounded input, never silently
            // truncated. No native string address escapes the owned table.
            for(uint32_t i=0;i<1u<<20;++i) {
                const auto byte=source.bytes(rva+i,1);value.push_back(byte[0]);
                if(!byte[0])return value.data();
            }
            Schema();
        }
        return value.data();
    }
    void names(InstalledImage& source,std::vector<uint8_t>& values) {
        for(size_t i=0;i<values.size();i+=8)Write(values.data()+i,string(source,Read<uint64_t>(values.data()+i)));
    }
    void table(InstalledImage& source,const uint8_t* original,uint32_t offset,uint32_t count,uint32_t stride,bool name=false) {
        const uint64_t address=Read<uint64_t>(original+offset);
        if(!address || !count)return;
        auto& values=tables[offset];values=source.bytes(source.rva(address),count*stride);
        if(name)names(source,values);
        Write(header.data()+offset,values.data());
    }
    explicit Impl(InstalledImage& source,uint32_t rva) {
        const auto original=source.bytes(rva,header.size());
        std::memcpy(header.data(),original.data(),header.size());
        const uint32_t count=Read<uint16_t>(header.data()+0x18);
        for(const uint32_t offset:{0u,0x30u,0x38u,0x40u})
            Write(header.data()+offset,string(source,Read<uint64_t>(original.data()+offset)));
        // Native selector3153360, field lookup30bd000/30bcac0 and generated DDL
        // callbacks share these parallel arrays; +78 contains map key kinds.
        table(source,original.data(),0x50,count,8);
        table(source,original.data(),0x58,count,4);
        table(source,original.data(),0x60,count,8,true);
        table(source,original.data(),0x68,count,1);
        table(source,original.data(),0x70,count,1);
        table(source,original.data(),0x78,count,1);
        table(source,original.data(),0x80,count,4);
        table(source,original.data(),0x88,count,4);
        table(source,original.data(),0x90,count,4);
        table(source,original.data(),0x98,count,8,true);
        if(count && (!tables.contains(0x58) || !tables.contains(0x68) ||
                     !tables.contains(0x70) || !tables.contains(0x88)))Schema();
        // +a0/+a8 annotation tables and +c0..108 callbacks remain exact
        // installed identities, not borrowed callable pointers or fabricated data.
        for(uint32_t i=0;i<count;++i) {
            const uint8_t kind=tables.at(0x68)[i];
            if(kind!=11 && kind!=12)continue;
            auto& descriptors=tables.at(0x50);
            const uint64_t descriptor=Read<uint64_t>(descriptors.data()+i*8);
            if(!descriptor)Schema();
            if(kind==12) {
                auto mask=std::make_unique<Mask>();
                const auto raw=source.bytes(source.rva(descriptor),mask->header.size());
                std::memcpy(mask->header.data(),raw.data(),raw.size());
                const uint32_t n=Read<uint32_t>(raw.data());if(n>65536)Schema();
                auto array=[&](uint32_t offset,uint32_t stride,std::vector<uint8_t>& values,bool name=false) {
                    if(!n || !Read<uint64_t>(raw.data()+offset))return;
                    values=source.bytes(source.rva(Read<uint64_t>(raw.data()+offset)),n*stride);
                    if(name)names(source,values);
                    Write(mask->header.data()+offset,values.data());
                };
                array(0x18,4,mask->values);array(0x20,8,mask->names,true);array(0x28,4,mask->hashes);
                Write(descriptors.data()+i*8,mask->header.data());masks.push_back(std::move(mask));
            } else {
                auto select=std::make_unique<Enum>();
                const auto pointer=source.bytes(source.rva(descriptor),8);
                const auto raw=source.bytes(source.rva(Read<uint64_t>(pointer.data())),select->header.size());
                std::memcpy(select->header.data(),raw.data(),raw.size());
                const int32_t n=Read<int32_t>(raw.data()+0xc);if(n<0 || n>65536)Schema();
                Write(select->header.data(),string(source,Read<uint64_t>(raw.data())));
                if(n) {
                    select->hashes=source.bytes(source.rva(Read<uint64_t>(raw.data()+0x20)),uint32_t(n)*4);
                    Write(select->header.data()+0x20,select->hashes.data());
                    if(const uint64_t address=Read<uint64_t>(raw.data()+0x28)) {
                        select->names=source.bytes(source.rva(address),uint32_t(n)*8);names(source,select->names);
                        Write(select->header.data()+0x28,select->names.data());
                    }
                }
                select->pointer=select->header.data();Write(descriptors.data()+i*8,&select->pointer);
                enums.push_back(std::move(select));
            }
        }
    }
};
DdlMetadata::DdlMetadata(InstalledImage& source,uint32_t rva):impl_(std::make_unique<Impl>(source,rva)) {}
DdlMetadata::~DdlMetadata()=default;
void* DdlMetadata::metadata() const {return impl_->header.data();}
int32_t DdlMetadata::field(const char* name,uint8_t kind) const {
    const int32_t index=settings::FieldIndex(metadata(),settings::NameHash(name));
    if(index<0 || impl_->tables.at(0x68)[uint32_t(index)]!=kind)Schema();
    return index;
}

struct DdlSource::Impl {
    InstalledImage& source;
    struct Entry {uint32_t root,rva,order;std::unique_ptr<DdlMetadata> owned;};
    std::map<uint32_t,Entry> entries;
    std::vector<Type> loaded;
    explicit Impl(InstalledImage& source):source(source) {
        // Installed CRT5067e45..58 selects the actual _initterm table. Only
        // exact LEA descriptor/LEA registry/tail-RegisterStruct leaves are decoded.
        const auto call=source.bytes(0x5067e45,19);
        constexpr uint8_t rdx[]{0x48,0x8d,0x15},rcx[]{0x48,0x8d,0x0d};
        if(std::memcmp(call.data(),rdx,3) || std::memcmp(call.data()+7,rcx,3) || call[14]!=0xe8 ||
           Relative(0x5067e53,call.data()+14,5,1)!=0x507014b)Schema();
        const uint32_t end=Relative(0x5067e45,call.data(),7,3);
        const uint32_t begin=Relative(0x5067e4c,call.data()+7,7,3);
        if(end<begin || (end-begin)%8 || end-begin>1u<<24)Schema();
        const auto table=source.bytes(begin,end-begin);
        for(uint32_t i=0;i<table.size()/8;++i) {
            const uint64_t pointer=Read<uint64_t>(table.data()+i*8);if(!pointer)continue;
            const uint32_t root=source.rva(pointer);const auto code=source.bytes(root,19);
            if(std::memcmp(code.data(),rdx,3) || std::memcmp(code.data()+7,rcx,3) || code[14]!=0xe9 ||
               Relative(root+7,code.data()+7,7,3)!=0xc14e4b0 ||
               Relative(root+14,code.data()+14,5,1)!=0x30bc4c0)continue;
            const uint32_t rva=Relative(root,code.data(),7,3);
            const auto identity=source.bytes(rva+8,4);
            entries.insert_or_assign(Read<uint32_t>(identity.data()),Entry{root,rva,i,{}});
        }
        if(entries.empty())Schema();
    }
    void* load(uint32_t hash) {
        const auto found=entries.find(hash);if(found==entries.end())return nullptr;
        auto& entry=found->second;if(entry.owned)return entry.owned->metadata();
        entry.owned=std::make_unique<DdlMetadata>(source,entry.rva);
        loaded.push_back({entry.root,entry.rva,entry.owned->metadata()});
        const auto* metadata=static_cast<const uint8_t*>(entry.owned->metadata());
        const uint32_t count=Read<uint16_t>(metadata+0x18);
        const auto* kinds=Read<const uint8_t*>(metadata+0x68);
        const auto* hashes=Read<const uint8_t*>(metadata+0x90);
        for(uint32_t i=0;i<count;++i)if(kinds[i]==13) {
            if(!hashes || !load(Read<uint32_t>(hashes+i*4)))Schema();
        }
        std::sort(loaded.begin(),loaded.end(),[&](const Type& a,const Type& b) {
            return entries.at(Read<uint32_t>(static_cast<const uint8_t*>(a.metadata)+8)).order<
                   entries.at(Read<uint32_t>(static_cast<const uint8_t*>(b.metadata)+8)).order;
        });
        return entry.owned->metadata();
    }
};
DdlSource::DdlSource(InstalledImage& source):impl_(std::make_unique<Impl>(source)) {}
DdlSource::~DdlSource()=default;
void* DdlSource::load(uint32_t hash) {return impl_->load(hash);}
std::span<const DdlSource::Type> DdlSource::types() const {return impl_->loaded;}
void DdlSource::registerLoaded(settings::TypeRegistry& registry,void* storage,settings::Reader& reader,settings::MapEnv& env) const {
    for(const auto& type:types())settings::RegisterStruct(registry,storage,type.metadata,reader,env);
}
}  // namespace msm2::assets
