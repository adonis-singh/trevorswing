// Actual Actor resource manager over authored settings and runtime heap storage.
#pragma once
#include <memory>
#include <cstdint>

namespace msm2::assets {class Archives;struct ArchiveLanguageState;}
namespace msm2::actor {struct AssetSubmissionServices;struct AssetPostState;struct AssetLoaderData;}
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
// What the asset frame 295e980 reads outside the asset managers and their statics: Scratch, the FileSystem's commit
// ring, read count, version labels and request/submit entry points, the graphics display block and the
// application phase.
struct Msm2AssetFrameHost : Msm2AssetStartupHost {
    virtual Msm2ActorScratch& actorScratch()=0;                 //2af35f0/2af3660/2af4490/2af4500/2af4760/3132ba0
    virtual double frequency()=0;                               //315b160
    virtual const uint8_t* displaySettings()=0;                 //3175ee0 vf32: graphics settings +7a8
    virtual uint32_t refreshRate(const uint8_t* settings)=0;    //31faa30
    virtual void requestLoads(const void* request)=0;           //2a42210
    virtual void submitReads()=0;                               //2a45990
    virtual msm2::actor::AssetPostState postState()=0;          //9f0d860 / bb8ee98
    virtual const int32_t& readsPending()=0;                    //bb8ef78
    virtual const void* const* versionLabels()=0;               //c149d60
    virtual const int32_t& applicationPhase()=0;                //application bd53ce0 +8b8
    virtual const uint64_t& mainHeap()=0;                       //c1b1790, the main heap's backend word
    virtual void flushJobQueue()=0;                             //2bfe080(bec7150)
    virtual void waitForRender()=0;                             //2c8dce0(0)
    virtual void waitIdle()=0;                                  //2a6ea90([bd24dd0])
};
struct Msm2MainHeap {
    virtual ~Msm2MainHeap()=default;
    virtual void* allocateMain(uint64_t bytes,const char* purpose)=0;  //3133fb0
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
    void acquireLocalization(Msm2AssetStartupHost&);  //2adce20 -> 2adc280 on 9f15810
    bool localizationPending();                       //2960f60 on 9f15810
    const uint8_t* localizationRecord();              //9f15810+118: the acquired record (or the default +130)
    void frame(uint8_t blocking,Msm2AssetFrameHost&); //295e980 over the registered managers and their statics
    msm2::actor::AssetLoaderData& loaderData();       //baa0c78
    // The FileSystem's load callback bd0efe8 = 295d5c0 on the Asset IO thread: the job's manager vf4/vf7 prepares
    // its buffers.
    uint8_t loadCallback(uint64_t callback,void* job,const void* header,void* context,Msm2MainHeap&);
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
