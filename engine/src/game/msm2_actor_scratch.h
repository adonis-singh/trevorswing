// Normal InitAllocator-backed Scratch stage used by component type construction.
#pragma once
#include "msm2_component_registry.h"
#include "msm2/scratch.h"
#include <memory>

namespace tse {
class Msm2SettingsHost;
class Msm2ActorHeaps;
class Msm2ActorScratch final : public Msm2ComponentScratch {
public:
    // Borrowed settings/module TLS and InitAllocator outlive this owner. Main
    //registration is an explicit native startup operation on SettingsHost.
    Msm2ActorScratch(Msm2SettingsHost&,Msm2ActorHeaps&);
    ~Msm2ActorScratch();
    Msm2ActorScratch(const Msm2ActorScratch&)=delete;
    Msm2ActorScratch& operator=(const Msm2ActorScratch&)=delete;
    bool initialize(); //2af41ca..4356, authored Engine.ScratchSize/DebugScratch.
    void BeginScratch() override;
    void EndScratch() override;
    void* AllocateScratch(uint64_t,uint32_t alignment,uint32_t flags) override;
    void BeginScratch(msm2::scratch::Scope&); //Actual caller-owned2af35f0 scope.
    void EndScratch(msm2::scratch::Scope&); //Actual caller-owned2af3660 scope.
    const msm2::scratch::Header& header() const;
    msm2::scratch::Header& header();  //Live main-thread scratch (2af4760 on the main thread).
    const msm2::scratch::Header& persistentHeader() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} //namespace tse
