#pragma once
#include "msm2/settings.h"
#include <memory>
#include <span>

namespace msm2::assets {
class InstalledImage;
// Owned installed DDL tables. Native callback/annotation addresses are opaque
// identities: consumers must dispatch them to checked C++ services.
class DdlMetadata {
public:
    DdlMetadata(InstalledImage&,uint32_t rva);
    ~DdlMetadata();
    DdlMetadata(const DdlMetadata&)=delete;
    DdlMetadata& operator=(const DdlMetadata&)=delete;
    void* metadata() const;
    int32_t field(const char* name,uint8_t kind) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// The real CRT registration leaves select installed descriptors. Load only the
// requested types and their struct dependencies; actual registry storage and
// initialization remain caller-owned through canonical RegisterStruct.
class DdlSource {
public:
    struct Type {uint32_t initializerRva,metadataRva;void* metadata;};
    explicit DdlSource(InstalledImage&);
    ~DdlSource();
    DdlSource(const DdlSource&)=delete;
    DdlSource& operator=(const DdlSource&)=delete;
    void* load(uint32_t nameHash);  // NULL when no actual registration leaf exists
    std::span<const Type> types() const;  // native registration order; invalidated by load
    void registerLoaded(settings::TypeRegistry&,void* storage,settings::Reader&,settings::MapEnv&) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}  // namespace msm2::assets
