// Actual Actor resource manager over authored settings and runtime heap storage.
#pragma once
#include <memory>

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
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} //namespace tse
