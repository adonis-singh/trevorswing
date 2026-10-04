#include "msm2/archive_language.h"
#include "msm2/ddl_source.h"
#include "msm2/installed_image.h"
#include <cstring>
#include <map>
#include <stdexcept>
#include <vector>

namespace msm2::assets {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
void CopyTag(int32_t index,const void* table,char* tag) {
    const uintptr_t row=uintptr_t(table)+uint64_t(int64_t(index))*16;
    const char* source=Read<const char*>(reinterpret_cast<const void*>(row));
    tag[0]=source[0];tag[1]=source[1];tag[2]=source[2];tag[3]=0;
}
[[noreturn]] void Schema() {throw std::runtime_error("MSM2 installed archive language schema changed");}
}
void SetSecondaryArchiveLanguage(int32_t index,const void* table,ArchiveLanguageWrites state) {
    CopyTag(index,table,state.tag);state.secondary=index;
}
void SetPrimaryArchiveLanguage(int32_t index,const void* table,ArchiveLanguageWrites state) {
    CopyTag(index,table,state.tag);state.primary=index;
}
void InitializeArchiveLanguages(const settings::AssetManagerSettings& settings,const void* table,ArchiveLanguageWrites state) {
    SetSecondaryArchiveLanguage(Read<int32_t>(settings.b+0x128),table,state);
    SetPrimaryArchiveLanguage(Read<int32_t>(settings.b+0x12c),table,state);
}
struct ArchiveLanguages::Impl {
    struct Globals {char tag[4];int32_t secondary,primary;} globals;
    uint64_t localizedAsset;
    std::vector<uint8_t> table;
    std::map<uint64_t,std::vector<uint8_t>> strings;
    uint32_t count;
    bool initialized=false;

    explicit Impl(InstalledImage& image) {
        // Use the canonical owned enum reader, not a second registry/parser.
        DdlMetadata metadata(image,0x9ffca60);
        const auto* header=static_cast<const uint8_t*>(metadata.metadata());
        const auto* descriptors=Read<const uint8_t*>(header+0x50);
        const auto* offsets=Read<const uint8_t*>(header+0x88);
        const int32_t audio=metadata.field("AudioLanguage",11),text=metadata.field("TextLanguage",11);
        if(Read<uint32_t>(offsets+audio*4)!=0x128 || Read<uint32_t>(offsets+text*4)!=0x12c)Schema();
        auto enumCount=[&](int32_t field) {
            const void* pointer=Read<const void*>(descriptors+field*8);
            const auto* descriptor=Read<const uint8_t*>(pointer);
            return Read<int32_t>(descriptor+0xc);
        };
        const int32_t entries=enumCount(audio);
        if(entries<=0 || entries>65536 || entries!=enumCount(text))Schema();
        count=uint32_t(entries);table=image.bytes(0x8377a50,count*16);
        for(uint32_t i=0;i<count*2;++i) {
            const uint64_t address=Read<uint64_t>(table.data()+i*8);
            auto [entry,inserted]=strings.try_emplace(address);
            if(inserted) {
                const uint32_t rva=image.rva(address);
                // Even an empty tag is read for three bytes by the setters.
                auto& data=entry->second;data=image.bytes(rva,3);
                if(!std::memchr(data.data(),0,data.size())) {
                    for(uint32_t offset=3;;++offset) {
                        if(offset>=1u<<20)Schema();
                        const auto byte=image.bytes(rva+offset,1);data.push_back(byte[0]);
                        if(!byte[0])break;
                    }
                }
            }
            Write(table.data()+i*8,entry->second.data());
        }
        static_assert(sizeof globals==12);
        const auto cold=image.bytes(0xa0160d0,sizeof globals);
        std::memcpy(&globals,cold.data(),cold.size());
        const auto localized=image.bytes(0xbd0ef80,sizeof localizedAsset);
        localizedAsset=Read<uint64_t>(localized.data());
    }
    void ready() const {
        if(!initialized)throw std::logic_error("MSM2 archive language requires authored manager startup");
    }
};
ArchiveLanguages::ArchiveLanguages(InstalledImage& image):impl_(std::make_unique<Impl>(image)) {}
ArchiveLanguages::~ArchiveLanguages()=default;
void ArchiveLanguages::initialize(const settings::AssetManagerSettings& settings) {
    // An unsupported authored index must stop before an unowned table read.
    for(uint32_t offset:{0x128u,0x12cu}) {
        const int32_t index=Read<int32_t>(settings.b+offset);
        if(index<0 || uint32_t(index)>=impl_->count)Schema();
    }
    auto& globals=impl_->globals;
    InitializeArchiveLanguages(settings,impl_->table.data(),{globals.tag,globals.primary,globals.secondary});
    impl_->initialized=true;
}
ArchiveLanguageState ArchiveLanguages::state() const {
    impl_->ready();return {impl_->globals.primary,impl_->globals.secondary,impl_->localizedAsset};
}
std::span<const char,4> ArchiveLanguages::tag() const {
    impl_->ready();return impl_->globals.tag;
}
} // namespace msm2::assets
