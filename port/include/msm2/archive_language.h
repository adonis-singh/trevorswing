//30750c0/3075110 share A0160D0's tag;295dae0 reads live AssetManager128 then12c.
#pragma once
#include "msm2/archive_lookup.h"
#include "msm2/settings.h"
#include <memory>
#include <span>

namespace msm2::assets {
class InstalledImage;
struct ArchiveLanguageWrites {char* tag;int32_t& primary;int32_t& secondary;};
// table is the native16-byte pointer-pair layout; signed addressing is retained.
void SetSecondaryArchiveLanguage(int32_t index,const void* table,ArchiveLanguageWrites);
void SetPrimaryArchiveLanguage(int32_t index,const void* table,ArchiveLanguageWrites);
void InitializeArchiveLanguages(const settings::AssetManagerSettings&,const void* table,ArchiveLanguageWrites);

// Owned installed language table/strings and mutable cold globals. The normal
// manager startup supplies parsed settings; no locale is selected by this owner.
class ArchiveLanguages {
public:
    explicit ArchiveLanguages(InstalledImage&);
    ~ArchiveLanguages();
    ArchiveLanguages(const ArchiveLanguages&)=delete;
    ArchiveLanguages& operator=(const ArchiveLanguages&)=delete;
    void initialize(const settings::AssetManagerSettings&);
    ArchiveLanguageState state() const;
    std::span<const char,4> tag() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace msm2::assets
