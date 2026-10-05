// MSM2's FileSystem in the Game: native .data images, the "FileSystem" heaps and the ArchiveFileSystem worker over
// the user's install. 2a418d0 runs once; the IO system, threads and archive opens are its platform services.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

namespace msm2::assets {struct ArchiveLanguageState;}
namespace msm2::actor {struct AssetPostState;struct AssetLoaderData;}
namespace tse {
class Msm2ActorScratch;
class Msm2SettingsHost;
class Msm2ActorHeaps;
class Msm2Threads;
// The asset loader the Asset IO thread claims load jobs in (295dae0's Ready Queue) and its load callback (2a42130's
// bd0efe8, called with the job, its asset header and bd0eff0).
struct Msm2AssetLoaderHost {
    virtual ~Msm2AssetLoaderHost()=default;
    virtual msm2::actor::AssetLoaderData& loader()=0;  //baa0c78
    virtual const msm2::assets::ArchiveLanguageState& languages()=0;
    virtual uint8_t loadCallback(uint64_t callback,void* job,const void* header,void* context)=0;
};
class Msm2FileSystem {
public:
    // Settings and heaps outlive this owner; moduleDirectory is the directory of the user's Spider-Man2.exe.
    // threadAffinity: c149e20 in the job system's affinity image (2a6ded0 writes it), read by 3083550 at thread creation.
    Msm2FileSystem(Msm2SettingsHost&,Msm2ActorHeaps&,Msm2Threads&,const int32_t& threadAffinity,std::string moduleDirectory);
    ~Msm2FileSystem();
    Msm2FileSystem(const Msm2FileSystem&)=delete;
    Msm2FileSystem& operator=(const Msm2FileSystem&)=delete;
    bool initialize();  //2a418d0
    void* worker();     //bb8ef50, the initialized ArchiveFileSystem
    bool openLanguageArchive(uint32_t language);  //2a41c80 -> ArchiveFileSystem vf17
    void setLoadCallback(uint64_t callback,void* context);  //2a42130: bd0efe8/bd0eff0
    void* scratchProbe();
    const uint64_t& streamingIdentity() const;  //bd0ef80  //2a41f30 -> ArchiveFileSystem vf6 2a44500 (xor eax,eax; ret)
    // 2a42210 on the main thread (295e1e0's submission): the 0x38-byte request is borrowed until it returns.
    uint8_t requestLoads(const void* request,Msm2ActorScratch&,const msm2::assets::ArchiveLanguageState&);
    void submitReads();  //2a45990
    msm2::actor::AssetPostState postState();  //9f0d860 worker bucket, bb8ee98 commit ring
    const int32_t& readsPending() const;      //bb8ef78: Asset IO requests being handled
    const void* const* versionLabels() const; //c149d60
    const uint64_t& mainHeap() const;          //c1b1790's backend word (3133fb0's first test)
    void* allocateMain(uint64_t bytes,const char* purpose);  //3133fb0
    void setAssetLoader(Msm2AssetLoaderHost&);  // before the first asset request reaches the Asset IO thread
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}  // namespace tse
