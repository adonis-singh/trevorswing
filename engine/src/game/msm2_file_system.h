// MSM2's FileSystem in the Game: native .data images, the "FileSystem" heaps and the ArchiveFileSystem worker over
// the user's install. 2a418d0 runs once; the IO system, threads and archive opens are its platform services.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

namespace tse {
class Msm2SettingsHost;
class Msm2ActorHeaps;
class Msm2Threads;
class Msm2FileSystem {
public:
    // Settings and heaps outlive this owner; moduleDirectory is the directory of the user's Spider-Man2.exe.
    Msm2FileSystem(Msm2SettingsHost&,Msm2ActorHeaps&,Msm2Threads&,std::string moduleDirectory);
    ~Msm2FileSystem();
    Msm2FileSystem(const Msm2FileSystem&)=delete;
    Msm2FileSystem& operator=(const Msm2FileSystem&)=delete;
    bool initialize();  //2a418d0
    void* worker();     //bb8ef50, the initialized ArchiveFileSystem
    bool openLanguageArchive(uint32_t language);  //2a41c80 -> ArchiveFileSystem vf17
    void setLoadCallback(uint64_t callback,void* context);  //2a42130: bd0efe8/bd0eff0
    void* scratchProbe();
    const uint64_t& streamingIdentity() const;  //bd0ef80  //2a41f30 -> ArchiveFileSystem vf6 2a44500 (xor eax,eax; ret)
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}  // namespace tse
