// Actual Actor resource manager over authored settings and runtime heap storage.
#pragma once
#include <memory>
#include <cstdint>

namespace msm2::assets {class Archives;struct ArchiveLanguageState;}
namespace msm2::actor {struct AssetSubmissionServices;}
namespace msm2::scratch {struct Header;}
namespace tse {
class Msm2SettingsHost;
class Msm2ActorHeaps;
class Msm2ActorScratch;
// What 295dae0 needs from the rest of the Game: archive languages, the FileSystem's load callback/scratch probe,
// this thread's scratch, the counter, render enable and the archives/locale an Acquire reads.
struct Msm2AssetStartupHost {
    virtual ~Msm2AssetStartupHost()=default;
    virtual void applyLanguages(const uint8_t* assetManager)=0;  //30750c0/3075110
    virtual void setLoadCallback(uint64_t callback,void* context)=0;  //2a42130
    virtual void* workerScratchProbe(msm2::scratch::Header&)=0;  //2a41f30
    virtual msm2::scratch::Header& scratch()=0;
    virtual int64_t counter()=0;
    virtual const uint8_t& renderEnable()=0;
    virtual const msm2::assets::Archives& archives()=0;
    virtual const msm2::assets::ArchiveLanguageState& languages()=0;
};
class Msm2ActorResources {
public:
    // Borrowed settings/heaps outlive the manager, its records and its registry.
    Msm2ActorResources(Msm2SettingsHost&,Msm2ActorHeaps&);
    ~Msm2ActorResources();
    Msm2ActorResources(const Msm2ActorResources&)=delete;
    Msm2ActorResources& operator=(const Msm2ActorResources&)=delete;
    bool initialize();  //24ec80 then295dae0's selected Actor descriptor/vf0/policy step.
    // The static managers (24ec80, 264c80), then 295dae0 for `mask`: MSM2 starts 0x8000 (Localization) in
    // pre-init and 0x1ff7fff in engine init.
    void constructStatics();
    bool start(uint32_t mask,Msm2AssetStartupHost&);
    void* localizationManager();
    void* manager();  //Actual initialized manager-backed record storage, not an AssetId.
    //295f800 creates a pending resource record. Placement/loading and Actor
    //activation remain separate native operations; this is not a ready Actor.
    void* create(uint64_t assetId,const char* description);
    //2961000 performs native availability/priority/refcount and queue writes.
    //The caller supplies its actual FileSystem/locale state; this queues a
    //pending record and does not claim that data has been loaded or placed.
    void* acquire(uint64_t assetId,const char* description,const msm2::assets::Archives&,
                  const msm2::assets::ArchiveLanguageState&);
    void* record(uint64_t assetId);
    bool discard(uint64_t assetId);  //29619e0 then295fc40; actual retained record lifetime.
    //295e1e0 submits the real registered pending queues through owned identity
    //getters and live admission/sequence. Caller supplies the actual loader.
    void update(Msm2ActorScratch&,msm2::actor::AssetSubmissionServices&);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} //namespace tse
