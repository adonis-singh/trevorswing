//2d54730/2adc1e0 queue identity getters and lazy2adc210 localization path.
#pragma once
#include <cstdint>
#include <memory>
#include <span>

namespace msm2::assets {
class InstalledImage;
struct AssetQueueIdentityPaths {
    const char* eventBank;
    const char* localizationDirectory;
    const char* separator;
    const char* localizationFilename;
};
struct LocalizationPathState {
    std::span<char,512> path; //bd50bf0; native3082180 receives capacity511.
    uint8_t& initialized;   //bd50df0; every nonzero value preserves the buffer.
};
void* PathIdentity(void* output,const char* path);  //3075160 over a literal asset path
void* EventBankIdentity(void* output,const AssetQueueIdentityPaths&);
const char* LocalizationAssetPath(LocalizationPathState,const AssetQueueIdentityPaths&);
void* LocalizationIdentity(void* output,LocalizationPathState,const AssetQueueIdentityPaths&);

// Installed data and mutable path lifetime are owned independently of load jobs.
class AssetQueueIdentities {
public:
    explicit AssetQueueIdentities(InstalledImage&);
    ~AssetQueueIdentities();
    AssetQueueIdentities(const AssetQueueIdentities&)=delete;
    AssetQueueIdentities& operator=(const AssetQueueIdentities&)=delete;
    void* eventBankIdentity(void* output) const;
    void* localizationIdentity(void* output);
    const char* localizationPath();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace msm2::assets
