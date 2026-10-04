// ArchiveFileSystem2a43bb0/TOC2a40e10; loaded tables and language state stay caller-owned.
#pragma once
#include <cstdint>
namespace msm2::assets {
struct ArchiveLookupServices {
    virtual ~ArchiveLookupServices()=default;
    [[noreturn]] virtual void DivisionFault()=0;
};
struct ArchiveLookupTable {
    const void* spans;         //{u32 start,count}, indexed by language*8+flags.
    const uint64_t* ids;       //Sorted within each authored span.
    const void* entries;      //16-byte authored TOC rows.
};
struct ArchiveLanguageState {
    const int32_t& primary;    //3074cb0 readsA0160D8.
    const int32_t& secondary;  //3074690 readsA0160D4.
    const uint64_t& localizedAsset; //BD0EF80, read only for flags3.
};
const void* FindArchiveAsset(const ArchiveLookupTable&,uint64_t id,int32_t language,int32_t flags,
                             ArchiveLookupServices&); //2a40e10,canonical308dd70 search.
bool CanLoadArchiveAsset(const ArchiveLookupTable&,uint64_t id,int32_t flags,
                          const ArchiveLanguageState&,ArchiveLookupServices&); //2a43bb0.
}
