// Actual Actor resource manager over authored settings and runtime heap storage.
#pragma once
#include <memory>
#include <cstdint>

namespace tse {
class Msm2SettingsHost;
class Msm2ActorHeaps;
class Msm2ActorResources {
public:
    // Borrowed settings/heaps outlive the manager, its records and its registry.
    Msm2ActorResources(Msm2SettingsHost&,Msm2ActorHeaps&);
    ~Msm2ActorResources();
    Msm2ActorResources(const Msm2ActorResources&)=delete;
    Msm2ActorResources& operator=(const Msm2ActorResources&)=delete;
    bool initialize();  //24ec80 then295dae0's selected Actor descriptor/vf0/policy step.
    void* manager();  //Actual initialized manager-backed record storage, not an AssetId.
    //295f800 creates a pending resource record. Placement/loading and Actor
    //activation remain separate native operations; this is not a ready Actor.
    void* create(uint64_t assetId,const char* description);
    void* record(uint64_t assetId);
    bool discard(uint64_t assetId);  //29619e0 then295fc40; actual retained record lifetime.
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} //namespace tse
