#include "msm2/archive_lookup.h"
#include "msm2/actor.h"
#include <cstring>

namespace msm2::assets {
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
struct SearchServices final : actor::UidMapServices {
    ArchiveLookupServices& services;
    explicit SearchServices(ArchiveLookupServices& boundary):services(boundary) {}
    [[noreturn]] void DivisionFault() override {services.DivisionFault();}
};
}
const void* FindArchiveAsset(const ArchiveLookupTable& table,uint64_t id,int32_t language,int32_t flags,
                             ArchiveLookupServices& services) {
    const uint64_t spanIndex=uint64_t(int64_t(flags))+uint64_t(int64_t(language))*8;
    const uintptr_t span=uintptr_t(table.spans)+spanIndex*8;
    const uint32_t start=Read<uint32_t>(reinterpret_cast<const void*>(span));
    const uint32_t count=Read<uint32_t>(reinterpret_cast<const void*>(span+4));
    const void* keys=reinterpret_cast<const void*>(uintptr_t(table.ids)+uint64_t(start)*8);
    SearchServices boundary(services);
    const uint64_t index=actor::AssetNameIndex(keys,8,count,id,boundary);
    if(index==UINT64_MAX)return nullptr;
    return reinterpret_cast<const void*>(uintptr_t(table.entries)+(index+start)*16);
}
bool CanLoadArchiveAsset(const ArchiveLookupTable& table,uint64_t id,int32_t flags,
                          const ArchiveLanguageState& state,ArchiveLookupServices& services) {
    const int32_t primary=state.primary;
    int32_t secondary=state.secondary;
    if(flags==3) {
        if(id==state.localizedAsset)secondary=primary;
        if(FindArchiveAsset(table,id,secondary,flags,services))return true;
    }
    if(FindArchiveAsset(table,id,primary,flags,services))return true;
    if(FindArchiveAsset(table,id,secondary,flags,services))return true;
    return FindArchiveAsset(table,id,0,flags,services)!=nullptr;
}
}
