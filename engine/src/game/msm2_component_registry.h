// Installed BODY class/Prius startup and placement over the real Actor heaps.
#pragma once
#include "msm2/components.h"
#include <memory>
#include <span>

namespace tse {
class Msm2SettingsHost;
class Msm2ActorHeaps;
struct Msm2ComponentScratch {
    virtual ~Msm2ComponentScratch()=default;
    // 2af35f0/3660/4490: the caller owns native scratch startup/TLS selection.
    virtual void BeginScratch()=0;
    virtual void EndScratch()=0;
    virtual void* AllocateScratch(uint64_t bytes,uint32_t alignment,uint32_t flags)=0;
};
class Msm2ComponentRegistry {
public:
    // Borrowed Settings, Actor heaps and actual scratch provider outlive this
    // owner. Destroy every placed list/Actor before the registry and its DDL.
    Msm2ComponentRegistry(Msm2SettingsHost&,Msm2ActorHeaps&,Msm2ComponentScratch&);
    ~Msm2ComponentRegistry();
    Msm2ComponentRegistry(const Msm2ComponentRegistry&)=delete;
    Msm2ComponentRegistry& operator=(const Msm2ComponentRegistry&)=delete;
    bool initialize();  // Installed static classes -> BuildTypes -> registry.
    void* lookup(uint32_t nameHash);  //29bfbe0, NULL for genuinely absent classes.
    std::span<void* const> types() const;
    bool place(void* list,const void* entries,int32_t count,const void* backing);  //29bf5a0.
    bool placePointers(void* list,const void* entries,const void* const* payloads,
                       int32_t count,const void* backing);  //29bf720.
    void destroy(void* list,msm2::components::ReferenceServices&);  //29bf510 ->29ba8f0.
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} //namespace tse
