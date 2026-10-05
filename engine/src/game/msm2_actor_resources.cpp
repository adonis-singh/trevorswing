#include "msm2_actor_resources.h"
#include "msm2_actor_heaps.h"
#include "msm2_actor_scratch.h"
#include "msm2_permanent.h"
#include "msm2_heap.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2/actor.h"
#include "msm2/asset_queue.h"
#include "msm2/asset_frame.h"
#include "msm2/asset_io.h"
#include "msm2/asset_queue_identity.h"
#include "msm2/asset_startup.h"
#include "msm2/assets.h"
#include "msm2/bitmap.h"
#include "msm2/installed_image.h"
#include "tse/platform_sync.h"
#include <cstdio>
#include <array>
#include <bit>
#include <cstring>
#include <new>
#include <stdexcept>
#include <string>
#include <vector>

namespace tse {
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
template<class T> T Installed(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,sizeof(T));return Read<T>(bytes.data());
}
std::string InstalledName(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,256);
    const auto* end=static_cast<const uint8_t*>(std::memchr(bytes.data(),0,bytes.size()));
    if(!end)throw std::runtime_error("MSM2 Actor resource default name is unterminated");
    return {reinterpret_cast<const char*>(bytes.data()),size_t(end-bytes.data())};
}
[[noreturn]] void Required(const char* service) {throw std::logic_error(std::string("MSM2 Actor resource requires ")+service);}
struct RuntimeProfiles {
    std::string defaultName,defaultPurpose;
    const char *name,*purpose;
    explicit RuntimeProfiles(msm2::assets::InstalledImage& image) {
        //Installed PE TLS directory8ce1380 supplies the module's real initial
        //thread data. 3134290/2b0 read+c8/+c0; no zero/default TLS answers.
        const auto directory=Installed<std::array<uint64_t,5>>(image,0x8ce1380);
        if(directory[1]<directory[0]||directory[1]-directory[0]<0xd0)
            Required("installed module TLS profile extent");
        const auto fields=Installed<std::array<uint64_t,2>>(image,image.rva(directory[0])+0xc0);
        defaultName=InstalledName(image,image.rva(fields[1]));
        defaultPurpose=InstalledName(image,image.rva(fields[0]));
        if(defaultName!=InstalledName(image,0x5d470f4)||defaultPurpose!=InstalledName(image,0x52fa863))
            Required("native TLS profile null-substitution strings");
        name=defaultName.c_str();purpose=defaultPurpose.c_str();
    }
    void set(const char* nextName,const char* nextPurpose) {
        //31342d0 replaces each null independently with its installed string.
        name=nextName?nextName:defaultName.c_str();
        purpose=nextPurpose?nextPurpose:defaultPurpose.c_str();
    }
};
RuntimeProfiles& Profiles(msm2::assets::InstalledImage& image) {
    //One module profile state per actual host thread, as the PE TLS loader
    //provides; the installed default strings outlive individual resource owners.
    thread_local std::unique_ptr<RuntimeProfiles> profiles;
    if(!profiles)profiles=std::make_unique<RuntimeProfiles>(image);
    return *profiles;
}
}
template<class T> T& Module(Msm2SettingsHost& host,uint32_t rva) {return *reinterpret_cast<T*>(host.moduleData(rva,sizeof(T)));}
struct Msm2ActorResources::Impl final : msm2::actor::ActorAssetManagerServices,
                                      msm2::actor::LocalizationServices,
                                      msm2::actor::AssetStartupServices,
                                      msm2::actor::ActorAssetManagerStaticServices,
                                      msm2::actor::AssetManagerLifecycleServices,
                                      msm2::actor::AssetCreateServices,
                                      msm2::actor::AssetNameAllocationServices,
                                      msm2::actor::AssetRecordLifecycleServices {
    Msm2SettingsHost& host;
    Msm2ActorHeaps& heaps;
    msm2::assets::AssetQueueIdentities identities;
    // Every object below is the module's own static at its rva in the module image (Msm2SettingsHost::moduleData);
    // vtables are the image's .rdata objects.
    std::array<uint8_t,0x140>& owner;  //Actor manager 9efbfa0
    std::array<uint8_t,0x90>& defaultRecord;  //ba9c820
    std::array<uint8_t,25*32>& entries;  //descriptors 9efd0a0
    std::array<uint8_t,25*12>& descriptions;  //5d28df0
    std::array<void*,25>& registered;  //baa0dd0
    std::array<uint8_t,0xd8>& vtable;  //5d20f70
    // LocalizationAssetManager .data 9f15810 and its vtable 5d42ef0 (same AssetManagerBase slots but vf0/1/22/24).
    std::array<uint8_t,msm2::actor::kLocalizationBytes>& localization;
    std::array<uint8_t,0xd8>& localizationVtable;
    // 295dae0's loader globals; the completion list baa0f00 is 0x3c030 bytes of .bss.
    msm2::actor::AssetLoaderData& loader;
    msm2::actor::AssetCompletions& completions;
    uint32_t& loaderStarted;  //baa0ea0
    uint64_t& configHandle;  //baa0ea8
    bool staticsConstructed=false;
    // The Zone manager (static 283b00) and the file-handle map (static 2600c0): the frame reads both before 295dae0
    // registers the Zone. Nothing calls the Zone's vtable 82bcc08 before then.
    std::array<uint8_t,msm2::actor::kZoneManagerBytes>& zone;
    std::array<uint8_t,0xd8>& zoneVtable;
    std::array<uint8_t,msm2::actor::kFileHandleMapBytes>& fileHandles;
    // 295e980's own statics: priority table 9efcfc8, budget fraction baa0ea4, completion window baa0ec0/baa0dc0/
    // baa0dc8, deferred job baa0e98.
    std::array<uint8_t,0xd8>& priorities;
    float& budgetFraction;
    float& completionBudget;
    int64_t& completionStart;
    double& completionFrequency;
    void*& deferredJob;
    // Other subsystems' statics the frame reads (renderer frame-time history c0b46f0/c0b4710 and fixed frame time
    // c0b2a68, frame counter c10e6f4, debug reference counts c1b108c, name catalogue badd160 and chain base c0bd738,
    // job queue count bec7150+8008) are the module's own static storage (Msm2SettingsHost::moduleData), which those
    // subsystems own when they land.
    // 29606f0's diagnostics (5d29cb0..5d29f48).
    std::array<std::string,12> completionText;
    // The load buffers' purposes: AssetManagerBase vf4 295faf0 (554298c) and vf7 295fbd0 (5d29c20).
    std::string assetBufferName,mainBufferName;

    std::string defaultName;
    uint64_t initializerSlot=0;
    uint32_t actorMask=0;
    // The name catalogue badd160 in the module's static storage.
    const uint32_t& catalogueCount;
    const void* const& catalogueKeys;
    const uint32_t* const& catalogueOffsets;
    const char* const& catalogueStrings;
    void*& createdCallback;  //baa0ed8
    void*& acquireFilter;  //baa0ec8
    uint32_t& acquireSequence;  //baa0ed0
    uint8_t& loadAdmission;  //baa0ee4
    bool attempted=false,ready=false;
    struct Registration {void* callback;void* manager;};
    std::vector<Registration> destructors;

    Impl(Msm2SettingsHost& settings,Msm2ActorHeaps& allocation)
        :host(settings),heaps(allocation),identities(settings.image()),
         owner(Module<std::array<uint8_t,0x140>>(settings,0x9efbfa0)),
         defaultRecord(Module<std::array<uint8_t,0x90>>(settings,0xba9c820)),
         entries(Module<std::array<uint8_t,25*32>>(settings,0x9efd0a0)),
         descriptions(Module<std::array<uint8_t,25*12>>(settings,0x5d28df0)),
         registered(Module<std::array<void*,25>>(settings,0xbaa0dd0)),
         vtable(Module<std::array<uint8_t,0xd8>>(settings,0x5d20f70)),
         localization(Module<std::array<uint8_t,msm2::actor::kLocalizationBytes>>(settings,0x9f15810)),
         localizationVtable(Module<std::array<uint8_t,0xd8>>(settings,0x5d42ef0)),
         loader(Module<msm2::actor::AssetLoaderData>(settings,msm2::actor::kAssetLoaderRva)),
         completions(Module<msm2::actor::AssetCompletions>(settings,0xbaa0f00)),
         loaderStarted(Module<uint32_t>(settings,0xbaa0ea0)),
         configHandle(Module<uint64_t>(settings,0xbaa0ea8)),
         zone(Module<std::array<uint8_t,msm2::actor::kZoneManagerBytes>>(settings,msm2::actor::kZoneManagerRva)),
         zoneVtable(Module<std::array<uint8_t,0xd8>>(settings,0x82bcc08)),
         fileHandles(Module<std::array<uint8_t,msm2::actor::kFileHandleMapBytes>>(settings,msm2::actor::kFileHandleMapRva)),
         priorities(Module<std::array<uint8_t,0xd8>>(settings,0x9efcfc8)),
         budgetFraction(Module<float>(settings,0xbaa0ea4)),completionBudget(Module<float>(settings,0xbaa0ec0)),
         completionStart(Module<int64_t>(settings,0xbaa0dc0)),completionFrequency(Module<double>(settings,0xbaa0dc8)),
         deferredJob(Module<void*>(settings,0xbaa0e98)),
         defaultName(InstalledName(host.image(),0x5d20f50)),
         catalogueCount(*reinterpret_cast<const uint32_t*>(host.moduleData(0xbadd160,4))),
         catalogueKeys(*reinterpret_cast<const void* const*>(host.moduleData(0xbadd168,8))),
         catalogueOffsets(*reinterpret_cast<const uint32_t* const*>(host.moduleData(0xbadd190,8))),
         catalogueStrings(*reinterpret_cast<const char* const*>(host.moduleData(0xbadd198,8))),
         createdCallback(Module<void*>(settings,0xbaa0ed8)),
         acquireFilter(Module<void*>(settings,0xbaa0ec8)),
         acquireSequence(Module<uint32_t>(settings,0xbaa0ed0)),
         loadAdmission(Module<uint8_t>(settings,0xbaa0ee4)) {
        auto& image=host.image();
        constexpr uint32_t text[12]{0x5d29cb0,0x5d29cd0,0x5d29d10,0x5d29d60,0x5d29d98,0x5d29dc8,
                                    0x5d29e38,0x5d29ec0,0x5d29e48,0x5d29e80,0x5d29f20,0x5d29f48};
        for(int k=0;k<12;++k)completionText[size_t(k)]=InstalledName(image,text[k]);
        assetBufferName=InstalledName(image,0x554298c);mainBufferName=InstalledName(image,0x5d29c20);
        host.settings().assetManager(); //Parsed native storage must already exist.
        for(auto* manager:registered)if(manager)Required("live existing resource manager producer");
        //Every descriptor's capacity points into the live AssetManager settings. The Actor and Localization
        //managers are hosted; any other descriptor keeps its installed manager address as an identity, and
        //registering it requires that manager's own port.
        unsigned found=0;
        for(size_t i=0;i<25;++i) {
            auto* entry=entries.data()+i*32;
            const int8_t kind=Read<int8_t>(entry);
            if(kind<0||kind>=25)Required("installed descriptor kinds 0..24");
            const uint32_t configRva=host.image().rva(Read<uint64_t>(entry+0x10));
            if(configRva<0xc143090||uint64_t(configRva-0xc143090)+8>sizeof(msm2::settings::AssetManagerSettings))
                Required("installed descriptor capacities inside AssetManager settings");
            const auto* config=host.settings().assetManager().b+(configRva-0xc143090);
            if(Read<const uint8_t*>(entry+0x10)!=config)Required("the descriptor's capacity in the live AssetManager settings");
            const uint64_t manager=Read<uint64_t>(entry+8);
            if(manager!=host.image().imageBase()+0x9efbfa0)continue;
            if(Read<int32_t>(config)!=host.settings().actorAssetCapacity())Required("authored Actor descriptor capacity");
            actorMask=uint32_t(1)<<uint8_t(kind);++found;
        }
        if(found!=1)Required("one installed Actor resource descriptor");
    }
    ~Impl() {
        if(attempted)msm2::actor::ShutdownActorAssetManager(owner.data(),*this);
        //528f9f0 / 52901b0: each static manager's atexit entry is 295f230 on that manager.
        for(auto i=destructors.rbegin();i!=destructors.rend();++i) {
            const uint64_t base=host.image().imageBase();
            const bool actor=i->callback==reinterpret_cast<void*>(base+0x528f9f0)&&i->manager==owner.data();
            const bool local=i->callback==reinterpret_cast<void*>(base+0x52901b0)&&i->manager==localization.data();
            const bool zoned=i->callback==reinterpret_cast<void*>(base+0x5291230)&&i->manager==zone.data();
            const bool handles=i->callback==reinterpret_cast<void*>(base+0x528ff80)&&i->manager==fileHandles.data();
            if(!actor&&!local&&!zoned&&!handles)std::terminate();
            if(handles)continue;  //528ff80 -> 3093340, a complete RET
            if(zoned)msm2::actor::DestroyZoneManager(i->manager,reinterpret_cast<void*>(base+0x5d21080));
            else msm2::actor::DestroyAssetManagerBase(i->manager,reinterpret_cast<void*>(base+0x5d21080));
        }
    }
    int32_t RegisterDestructor(void* callback,void* manager) override {
        //An actual owned runtime registration, executed at this manager's end of
        //life. The installed callback is an identity routed to checked C++ code.
        try {destructors.push_back({callback,manager});return 0;}
        catch(const std::bad_alloc&) {return -1;}
    }
    bool Initialize(void* callback,void* manager,int32_t capacity) override {
        if(callback==reinterpret_cast<void*>(host.image().imageBase()+0x2adbf50)&&manager==localization.data())
            return msm2::actor::InitializeLocalizationManager(manager,capacity,*this,
                static_cast<msm2::actor::ActorAssetManagerServices&>(*this),static_cast<msm2::actor::ActorAssetManagerServices&>(*this));
        if(callback!=reinterpret_cast<void*>(host.image().imageBase()+0x28a7220)||manager!=owner.data()) {
            char rva[16];std::snprintf(rva,sizeof rva,"%llx",(unsigned long long)(reinterpret_cast<uintptr_t>(callback)-host.image().imageBase()));
            Required((std::string("asset manager vf0 ")+rva+", the next registered manager's port").c_str());
        }
        //28a7220 never reads physicsComponent; placement later needs its actual
        //registered/rebased component metadata, not this opaque installed ID.
        const msm2::actor::ActorAssetConstants constants{defaultName.c_str(),reinterpret_cast<void*>(host.image().imageBase()+0xbae5410)};
        return msm2::actor::InitializeActorAssetManager(manager,capacity,defaultRecord.data(),constants,*this);
    }
    void* AllocatePermanent(uint64_t bytes,uint64_t alignment,const char* name) override {
        return heaps.permanent().Allocate(bytes,alignment,name);
    }
    const char* LocalizationPath() override {return identities.localizationPath();}
    //295dae0's services: sections/conditions of the loader rings, its language/callback/scratch hosts.
    PlatformSync& sync=host.sync();
    Msm2AssetStartupHost* startHost=nullptr;
    void ApplyLanguages(const uint8_t* assetManager) override {startHost->applyLanguages(assetManager);}
    void RegistrationFailed(int32_t kind) override {
        Required((std::string("asset manager registration, kind ")+std::to_string(kind)+" failed").c_str());
    }
    uint64_t CurrentThreadId() override {return PlatformSync::threadId();}
    void SetLoadCallback(uint64_t callback,void* context) override {startHost->setLoadCallback(callback,context);}
    uint64_t PageSize() override {return Installed<uint64_t>(host.image(),0x837c948);}
    void* WorkerScratchProbe(msm2::scratch::Header& h) override {return startHost->workerScratchProbe(h);}
    bool InitializeSection(void* section,uint32_t spin) override {return !sync.initialize(section,spin);}
    void InitializeCondition(void* condition) override {std::memset(condition,0,8);}
    void Lock(void* section) override {sync.lock(section);}
    void Unlock(void* section) override {sync.unlock(section);}
    void Wake(void* condition) override {sync.wake(condition);}
    void WakeAll(void* condition) override {sync.wakeAll(condition);}
    void Sleep(void* condition,void* section) override {sync.sleep(condition,section,0xffffffff);}
    int64_t Counter() override {return startHost->counter();}
    void* Acquire(void* manager,const char* path,void* consumer,void* parent,const char* origin,int32_t policy) override {
        if(!startHost)Required("the startup host for a startup Acquire");
        AcquireServices services(*this,startHost->archives(),startHost->languages());
        msm2::actor::AssetAcquireState state{acquireFilter,acquireSequence,host.settings().assetManager().b[0xc1431c1-0xc143090]};
        uint64_t id;
        return msm2::actor::AcquireAssetByPath(manager,path,consumer,parent,origin,policy,id,state,services);
    }
    void* AllocateAssetStorage(uint64_t bytes,uint32_t alignment,const char* purpose) override {
        return heaps.permanent().Allocate(bytes,alignment,purpose);
    }
    void* AllocateReplacement(uint64_t bytes,const char* purpose,uint32_t alignment) override {return heaps.allocate(bytes,purpose,alignment);}
    void DeleteName(void* allocation) override {heaps.release(allocation);}
    const char* Name(uint64_t id) override {
        //The installed cold catalogue legitimately has no entries. A loaded
        //catalogue must come from its real producer, not dereferenced PE VAs.
        if(catalogueCount)Required("live name catalogue producer29673b0");
        const msm2::actor::AssetCatalogue catalogue{catalogueCount,catalogueKeys,catalogueOffsets,catalogueStrings};
        return msm2::actor::CatalogueAssetName(catalogue,id,static_cast<msm2::actor::UidInsertServices&>(*this));
    }
    int32_t FreeSlot(void* bitmap) override {return std::bit_cast<int32_t>(msm2::bitmap::Allocate(bitmap));}
    char* CopyName(const char* name,const char* purpose) override {
        return msm2::actor::CopyAssetName(name,purpose,&heaps.dynamic(),*this);
    }
    void FormatId(std::span<char,64>,uint64_t) override {Required("native AssetId formatter3085f70 after name allocation failure");}
    bool Immediate(void* callback,void*,void*) override {
        if(callback!=reinterpret_cast<void*>(host.image().imageBase()+0x28a74a0))Required("actual Actor immediate callback");
        return msm2::actor::ActorAssetImmediate();
    }
    void* Insert(void* map,uint64_t id) override {return msm2::actor::InsertUidMap(map,id,*this);}
    void Created(void*,void*) override {Required("live asset-created callback");}
    void* AllocateName(void* heap,uint64_t bytes,const char* purpose,uint32_t alignment) override {
        if(heap!=&heaps.dynamic())Required("actual owned asset-name heap");
        return heaps.allocate(bytes,purpose,alignment);
    }
    void FreeName(void* heap,void* allocation) override {
        if(heap!=&heaps.dynamic())Required("actual owned asset-name heap");
        heaps.release(allocation);
    }
    void* AllocateUid(void* heap,uint64_t bytes,const char* purpose,uint32_t alignment) override {
        if(heap!=&heaps.dynamic())Required("actual owned UID heap");
        return heaps.allocate(bytes,purpose,alignment);
    }
    void FreeUid(void* heap,void* allocation) override {
        if(heap!=&heaps.dynamic())Required("actual owned UID heap");
        heaps.release(allocation);
    }
    [[noreturn]] void DivisionFault() override {Required("valid native Actor resource map division");}
    void Cancel(void* manager,void* record,uint8_t) override {msm2::actor::CancelAssetRecord(manager,record,*this);}
    void Remove(void* manager,void* record,uint8_t) override {msm2::actor::RemoveAssetRecord(manager,record,*this);}
    void FinishRelease(void*,void*) override {Required("loaded record deferred release295f610");}
    void CancelVirtual(void* callback,void*,void*) override {
        if(callback!=reinterpret_cast<void*>(host.image().imageBase()+0x295fe00))
            Required("Actor resource cancel vf25");
        //295fe00 is a complete RET0; Actor's vf25 does no record work.
    }
    void RemoveVirtual(void*,void*,void*,uint32_t) override {Required("loaded Actor resource vf24/unload");}
    void FreeBaseVirtual(void* callback,void*,uint64_t allocation) override {
        if(callback!=reinterpret_cast<void*>(host.image().imageBase()+0x2960070))
            Required("Actor resource vf6 allocation release");
        //2960070→2af3820 delegates selection to the actual owned asset heaps.
        //Its null path requires no initialized backing, preserving pending teardown.
        heaps.releaseAsset(reinterpret_cast<void*>(allocation));
    }
    const char* ProfileName() override {return Profiles(host.image()).name;}
    const char* ProfilePurpose() override {return Profiles(host.image()).purpose;}
    void SetProfile(const char* name,const char* purpose) override {Profiles(host.image()).set(name,purpose);}
    struct AcquireServices final : msm2::actor::AssetAcquireServices,msm2::assets::ArchiveLookupServices {
        Impl& resources;
        const msm2::assets::Archives& archives;
        const msm2::assets::ArchiveLanguageState& languages;
        AcquireServices(Impl& owner,const msm2::assets::Archives& files,const msm2::assets::ArchiveLanguageState& locale)
            :resources(owner),archives(files),languages(locale) {}
        [[noreturn]] void DivisionFault() override {resources.DivisionFault();}
        bool Filter(void*,uint64_t) override {Required("live asset filter callback");}
        void* Manager(uint8_t kind) override {
            if(kind>=resources.registered.size())Required("valid registered parent resource class");
            return resources.registered[kind];
        }
        void Activate(void* manager,void*,uint8_t) override {
            //Actual Actor/Localization vf23(+b8)29616e0 is a complete RET0.
            const auto* table=Read<const uint8_t*>(manager);
            if((manager!=resources.owner.data()&&manager!=resources.localization.data()) || Read<void*>(table+0xb8)!=
               reinterpret_cast<void*>(resources.host.image().imageBase()+0x29616e0))
                Required("actual Actor activation callback");
        }
        void* Create(void* manager,uint64_t id,const char* description,void* parent,void* origin,int32_t) override {
            msm2::actor::AssetResult result;
            msm2::actor::CreateAssetRecord(manager,result,id,description,parent,origin,resources.createdCallback,resources);
            return Read<void*>(result.b);
        }
        bool CanLoad(uint64_t id,uint32_t flags) override {
            return archives.CanLoad(id,std::bit_cast<int32_t>(flags),languages,*this);
        }
        void Missing(uint64_t,const char*,const char*) override {Required("actual missing-asset diagnostic307e3b0");}
        void LoadFailure(void*,void*,uint32_t,uint32_t) override {Required("actual asset failure2960500 provider");}
        void QueueLoad(void* manager,void* record) override {msm2::actor::QueueAssetRecord(manager,record,*this);}
    };
    struct UpdateServices final : msm2::actor::AssetUpdateServices {
        Impl& resources;
        Msm2ActorScratch& scratch;
        msm2::actor::AssetSubmissionServices& loader;
        UpdateServices(Impl& owner,Msm2ActorScratch& temporary,msm2::actor::AssetSubmissionServices& consumer)
            :resources(owner),scratch(temporary),loader(consumer) {}
        void* EventBankIdentity(void* output) override {return resources.identities.eventBankIdentity(output);}
        void* LocalizationIdentity(void* output) override {return resources.identities.localizationIdentity(output);}
        void BeginScratch(msm2::scratch::Scope& scope) override {scratch.BeginScratch(scope);}
        void EndScratch(msm2::scratch::Scope& scope) override {scratch.EndScratch(scope);}
        void* AllocateScratch(uint64_t bytes,uint32_t alignment,uint32_t flags) override {
            return scratch.AllocateScratch(bytes,alignment,flags);
        }
        void SubmitLoads(const void* request) override {loader.SubmitLoads(request);}
    };

    // 295e980's view of the Game. Manager callbacks dispatch by their installed identity to the ported function;
    // a callback without a port stops naming its rva.
    struct FrameServices final : msm2::actor::AssetFrameServices,msm2::actor::AssetFailQueueServices,
                                 msm2::actor::AssetLoadServices {
        Impl& r;
        Msm2AssetFrameHost& game;
        Msm2ActorScratch& scratch;
        FrameServices(Impl& owner,Msm2AssetFrameHost& host):r(owner),game(host),scratch(host.actorScratch()) {}
        bool Is(void* callback,uint32_t rva) const {return callback==reinterpret_cast<void*>(r.host.image().imageBase()+rva);}
        [[noreturn]] void Unported(const char* slot,void* callback) const {
            char text[96];
            std::snprintf(text,sizeof text,"%s %llx",slot,
                          (unsigned long long)(reinterpret_cast<uintptr_t>(callback)-r.host.image().imageBase()));
            Required(text);
        }
        msm2::actor::UidMapServices& Maps() {return static_cast<msm2::actor::AssetFlushServices&>(*this);}
        static void* Slot(void* manager,uint32_t offset) {return Read<void*>(Read<const uint8_t*>(manager)+offset);}
        // UidMapServices / scratch / rings.
        [[noreturn]] void DivisionFault() override {r.DivisionFault();}
        void BeginScratch(msm2::scratch::Scope& s) override {scratch.BeginScratch(s);}
        void EndScratch(msm2::scratch::Scope& s) override {scratch.EndScratch(s);}
        void* AllocateScratch(uint64_t bytes,uint64_t alignment,uint64_t) override {return scratch.allocateTransient(bytes,alignment);}
        void* AllocateCurrent(uint64_t bytes,uint64_t alignment,uint64_t flags) override {
            return scratch.AllocateScratch(bytes,uint32_t(alignment),uint32_t(flags));
        }
        msm2::scratch::Header* ThreadScratch() override {return &scratch.threadScratch();}
        void* AllocateFrom(msm2::scratch::Header* h,uint64_t bytes,uint64_t alignment) override {return scratch.allocateFrom(*h,bytes,alignment);}
        bool InitializeSection(void* section,uint32_t spin) override {return r.InitializeSection(section,spin);}
        void InitializeCondition(void* condition) override {r.InitializeCondition(condition);}
        void Lock(void* section) override {r.Lock(section);}
        void Unlock(void* section) override {r.Unlock(section);}
        void Wake(void* condition) override {r.Wake(condition);}
        void WakeAll(void* condition) override {r.WakeAll(condition);}
        void Sleep(void* condition,void* section) override {r.Sleep(condition,section);}
        int64_t Counter() override {return game.counter();}
        double Frequency() override {return game.frequency();}
        // Record lifetime (as the startup host answers them).
        void DeleteName(void* allocation) override {r.DeleteName(allocation);}
        void FinishRelease(void* manager,void* record) override {msm2::actor::DeferAssetRelease(manager,record,Maps());}
        void CancelVirtual(void* callback,void* manager,void* record) override {r.CancelVirtual(callback,manager,record);}
        void RemoveVirtual(void* callback,void*,void*,uint32_t) override {Unported("asset manager vf24",callback);}
        void FreeBaseVirtual(void* callback,void* manager,uint64_t allocation) override {r.FreeBaseVirtual(callback,manager,allocation);}
        const char* ProfileName() override {return r.ProfileName();}
        const char* ProfilePurpose() override {return r.ProfilePurpose();}
        void SetProfile(const char* name,const char* purpose) override {r.SetProfile(name,purpose);}
        void LastOwner(void* manager,void*) override {
            void* callback=Slot(manager,0xd0);
            if(!Is(callback,0x29618d0))Unported("asset manager vf26",callback);  //29618d0: RET
        }
        // Manager virtuals the frame calls.
        void Begin(void* callback,void*) override {if(!Is(callback,0x29618c0))Unported("asset manager vf2",callback);}  //RET
        void End(void* callback,void*) override {if(!Is(callback,0x29616f0))Unported("asset manager vf3",callback);}    //RET
        uint8_t Reloadable(void* callback,void* manager) override {
            if(!Is(callback,0x28a7420))Unported("asset manager vf14",callback);
            return msm2::actor::AssetManagerReloadable(manager);
        }
        void Settle(void* callback,void* manager) override {
            if(!Is(callback,0x2962270))Unported("asset manager vf9",callback);
            msm2::actor::SettleAssetManager(manager);
        }
        uint8_t Status(void* callback,void*,void*) override {
            if(!Is(callback,0x2960120))Unported("asset manager vf18",callback);
            return 4;  //2960120: mov al,4
        }
        void FailRecord(void* callback,void* manager,void* record,uint32_t index) override {
            if(!Is(callback,0x2960290))Unported("asset manager vf17",callback);
            msm2::actor::FailQueuedAssetRecord(manager,record,index,*this);
        }
        void FailBuild(void* callback,void*,void*) override {Unported("asset manager vf29",callback);}
        uint8_t Accepts(void* callback,void* manager,void* record) override {
            if(!Is(callback,0x295f690))Unported("asset manager vf11",callback);
            (void)record;
            return Reloadable(Slot(manager,0x70),manager);  //295f690 tail-calls vf14
        }
        uint8_t Busy(void* callback,void*,void*) override {
            if(!Is(callback,0x2961d90))Unported("asset manager vf10",callback);
            return 0;  //2961d90: xor al,al
        }
        uint8_t Requeue(void* callback,void* manager,void* record) override {
            if(!Is(callback,0x2961970))Unported("asset manager vf12",callback);
            return msm2::actor::RequeueAssetRecord(manager,record,Maps());
        }
        void Activate(void* callback,void*,void*,uint8_t) override {if(!Is(callback,0x29616e0))Unported("asset manager vf23",callback);}
        void* Create(void* manager,uint64_t id) override {
            msm2::actor::AssetResult result;
            msm2::actor::CreateAssetRecord(manager,result,id,nullptr,nullptr,nullptr,r.createdCallback,r);
            return Read<void*>(result.b);
        }
        uint8_t Pending(void* callback,void* manager) override {
            if(!Is(callback,0x2960f60))Unported("asset manager vf15",callback);
            return msm2::actor::AssetManagerPending(manager);
        }
        msm2::actor::LocalizationServices& Localization() override {return r;}
        // 29606f0 and what it reaches.
        void BeginFailure(void* callback,void* manager,void* record,uint32_t index) override {FailRecord(callback,manager,record,index);}
        void BuildFailure(void* callback,void*,void*) override {Unported("asset manager vf29",callback);}
        void LoadFailure(void* callback,void*,void*) override {Unported("asset manager vf28",callback);}
        void ReportFailure(void*,void*,uint32_t,const char*,const char* name,uint64_t) override {
            Required((std::string("the asset failure report 2961da0 for ")+(name?name:"?")).c_str());
        }
        void LogFailure(const char* format,const char*,uint64_t) override {Required((std::string("the 307e3b0 diagnostic: ")+format).c_str());}
        void LogOrigin(const char* format,const char*) override {Required((std::string("the 307e3b0 diagnostic: ")+format).c_str());}
        void SpecialLoad(void* callback,void*,void*) override {Unported("asset manager vf8/vf19",callback);}
        void ReleaseLoadJob(void* callback,void*,void*) override {Unported("asset manager vf5",callback);}
        void RemoveForReload(void* callback,void*,void*,uint8_t) override {Unported("asset manager vf24",callback);}
        bool RetainReloadRecord(void* callback,void*) override {Unported("asset manager vf32",callback);}
        void ReleaseLoadBacking(void* callback,void* manager,uint64_t allocation) override {r.FreeBaseVirtual(callback,manager,allocation);}
        uint8_t PlaceLoadJob(void* callback,void* manager,void* record,void* job) override {
            if(!Is(callback,0x295f9e0))Unported("asset manager vf21",callback);
            return msm2::actor::LoadAssetRecord(manager,record,job,*this);
        }
        uint8_t PlaceLoaded(void* callback,void*,void* record,void* data) override {
            if(!Is(callback,0x2adc0f0))Unported("asset manager vf22",callback);
            return msm2::actor::PlaceLocalizationAsset(record,data);  //2adc0f0 -> 2adbb50
        }
        void ActivateLoaded(void* callback,void*,void*,uint32_t) override {
            if(!Is(callback,0x29616e0))Unported("asset manager vf23",callback);
        }
        void LoadedNotify(void* callback,void*) override {Unported("the manager+b0 loaded callback",callback);}
        uint8_t HandleLoad(void* manager,void* job,uint8_t forceReload,uint8_t reloadingEnabled) override {
            const auto& debug=r.host.settings().debug();
            const msm2::actor::AssetCompletionState state{debug.b[9],{debug.b[0xa],r.host.settings().assetManager().b[0x131]}};
            const auto& t=r.completionText;
            const msm2::actor::AssetCompletionConstants constants{t[0].c_str(),t[1].c_str(),t[2].c_str(),t[3].c_str(),t[4].c_str(),
                t[5].c_str(),{t[6].c_str(),t[7].c_str(),t[8].c_str(),t[9].c_str(),t[10].c_str(),t[11].c_str()}};
            return msm2::actor::HandleAssetLoad(manager,job,forceReload,reloadingEnabled,state,constants,*this);
        }
        // Display, FileSystem.
        const uint8_t* DisplaySettings() override {return game.displaySettings();}
        uint32_t RefreshRate(const uint8_t* settings) override {return game.refreshRate(settings);}
        void UpdateLoads() override {
            struct Submit final : msm2::actor::AssetSubmissionServices {
                Msm2AssetFrameHost& game;
                explicit Submit(Msm2AssetFrameHost& host):game(host) {}
                void SubmitLoads(const void* request) override {game.requestLoads(request);}
            } submit(game);
            UpdateServices services(r,scratch,submit);
            msm2::actor::UpdateAssetManagers(r.registered,{r.loadAdmission,r.acquireSequence},services);
        }
        void SubmitReads() override {game.submitReads();}
        void FlushJobQueue() override {game.flushJobQueue();}
        void WaitForRender() override {game.waitForRender();}
        void WaitIdle() override {game.waitIdle();}
        void ModelLoaded(void*,void*) override {Required("the Model manager's deferred completion 2b21cd0");}
        void RenderModelLoaded(void*,void*) override {Required("the renderer's deferred Model completion 2cf2290");}
        void ModelAssetLoaded(void*,uint64_t) override {Required("9f16c90's deferred Model completion 2b645c0");}
        void MaterialLoaded(void*,void*) override {Required("the Material manager's deferred completion 2aed8a0");}
        void RenderLoaded9f0d110(void*,void*) override {Required("the renderer's deferred 9f0d110 completion 2cf2150");}
    };
};
Msm2ActorResources::Msm2ActorResources(Msm2SettingsHost& host,Msm2ActorHeaps& heaps)
    :impl_(std::make_unique<Impl>(host,heaps)) {}
Msm2ActorResources::~Msm2ActorResources()=default;
bool Msm2ActorResources::initialize() {
    if(impl_->attempted)throw std::logic_error("MSM2 Actor resource startup already attempted");
    const auto base=impl_->host.image().imageBase();
    const msm2::actor::ActorAssetManagerStatic source{impl_->vtable.data(),reinterpret_cast<void*>(base+0x28a74a0),
        reinterpret_cast<void*>(base+0x528f9f0),&impl_->initializerSlot};
    if(msm2::actor::ConstructActorAssetManager(impl_->owner.data(),source,*impl_)!=0)
        throw std::runtime_error("MSM2 Actor resource destructor registration failed");
    impl_->attempted=true;impl_->staticsConstructed=true;
    const int32_t failed=msm2::actor::InitializeAssetManagerEntries(impl_->entries.data(),impl_->registered.data(),
        impl_->descriptions.data(),impl_->actorMask,*impl_);
    if(failed!=-1)return false;
    msm2::actor::ApplyAssetManagerKeepLoaded(impl_->entries.data(),impl_->registered.data(),impl_->actorMask);
    impl_->ready=true;return true;
}
void Msm2ActorResources::constructStatics() {
    Impl& i=*impl_;
    if(i.staticsConstructed)return;
    const auto base=i.host.image().imageBase();
    //Static initializers in CRT order: 24ec80 (Actor), 2600c0 (file-handle map), 264c80 (Localization), 283b00 (Zone).
    const msm2::actor::ActorAssetManagerStatic actor{i.vtable.data(),reinterpret_cast<void*>(base+0x28a74a0),
        reinterpret_cast<void*>(base+0x528f9f0),&i.initializerSlot};
    if(msm2::actor::ConstructActorAssetManager(i.owner.data(),actor,i)!=0)
        throw std::runtime_error("MSM2 Actor resource destructor registration failed");
    msm2::actor::ConstructFileHandleMap(i.fileHandles.data());  //2600c0, then atexit(528ff80)
    if(i.RegisterDestructor(reinterpret_cast<void*>(base+0x528ff80),i.fileHandles.data())!=0)
        throw std::runtime_error("MSM2 file-handle map destructor registration failed");
    const msm2::actor::ActorAssetManagerStatic localization{i.localizationVtable.data(),reinterpret_cast<void*>(base+0x28a74a0),
        reinterpret_cast<void*>(base+0x52901b0),&i.initializerSlot};
    if(msm2::actor::ConstructLocalizationManager(i.localization.data(),localization,i)!=0)
        throw std::runtime_error("MSM2 Localization manager destructor registration failed");
    const msm2::actor::ActorAssetManagerStatic zone{i.zoneVtable.data(),reinterpret_cast<void*>(base+0x28a74a0),
        reinterpret_cast<void*>(base+0x5291230),&i.initializerSlot};
    if(msm2::actor::ConstructZoneManager(i.zone.data(),zone,i)!=0)
        throw std::runtime_error("MSM2 Zone manager destructor registration failed");
    i.staticsConstructed=true;
    i.attempted=true;
}
bool Msm2ActorResources::start(uint32_t mask,Msm2AssetStartupHost& startupHost) {
    Impl& i=*impl_;
    constructStatics();
    i.startHost=&startupHost;
    msm2::actor::AssetStartupState state{i.entries.data(),i.registered.data(),i.descriptions.data(),i.loader,i.completions,
        i.loaderStarted,i.configHandle,i.host.settings().assetManager().b,startupHost.renderEnable(),startupHost.scratch()};
    const bool started=msm2::actor::StartAssetManagers(mask,state,i,i.host.image().imageBase());
    i.startHost=nullptr;
    if(started&&(mask&i.actorMask))i.ready=true;
    return started;
}
void* Msm2ActorResources::localizationManager() {return impl_->localization.data();}
void Msm2ActorResources::acquireLocalization(Msm2AssetStartupHost& startupHost) {
    Impl& i=*impl_;
    i.startHost=&startupHost;
    msm2::actor::AcquireLocalizationAsset(i.localization.data(),i);
    i.startHost=nullptr;
}
msm2::actor::AssetLoaderData& Msm2ActorResources::loaderData() {return impl_->loader;}
uint8_t Msm2ActorResources::loadCallback(uint64_t callback,void* job,const void* header,void*,Msm2MainHeap& main) {
    Impl& i=*impl_;
    const uint64_t base=i.host.image().imageBase();
    if(callback!=base+0x295d5c0)Required("the FileSystem load callback 295d5c0 (bd0efe8)");
    struct Buffers final : msm2::actor::AssetLoadCallbackServices,msm2::actor::AssetBufferServices {
        Impl& r;Msm2MainHeap& heap;uint64_t base;
        Buffers(Impl& owner,Msm2MainHeap& mainHeap,uint64_t imageBase):r(owner),heap(mainHeap),base(imageBase) {}
        uint8_t Prepare(void* callback,void*,void* job,const void* header) override {
            if(callback==reinterpret_cast<void*>(base+0x295faf0))return msm2::actor::PrepareAssetBuffer(job,header,r.assetBufferName.c_str(),*this);
            if(callback==reinterpret_cast<void*>(base+0x295fbd0))return msm2::actor::PrepareMainBuffer(job,header,r.mainBufferName.c_str(),*this);
            char text[64];
            std::snprintf(text,sizeof text,"asset manager vf4/vf7 %llx",(unsigned long long)(reinterpret_cast<uintptr_t>(callback)-base));
            Required(text);
        }
        void* AllocateAsset(uint64_t bytes,const char* purpose,uint64_t alignment) override {return r.heaps.allocateAsset(bytes,purpose,alignment);}
        void* AllocateMain(uint64_t bytes,const char* purpose) override {return heap.allocateMain(bytes,purpose);}
    } services(i,main,base);
    return msm2::actor::DispatchAssetLoad(job,header,i.registered.data(),services);
}
const uint8_t* Msm2ActorResources::localizationRecord() {return Read<const uint8_t*>(impl_->localization.data()+0x118);}
bool Msm2ActorResources::localizationPending() {return msm2::actor::AssetManagerPending(impl_->localization.data());}
void Msm2ActorResources::frame(uint8_t blocking,Msm2AssetFrameHost& host) {
    Impl& i=*impl_;
    if(!i.staticsConstructed)throw std::logic_error("MSM2 asset frame before the asset manager statics");
    auto& image=i.host.image();
    auto installed=[&](uint32_t rva) {return Installed<float>(image,rva);};
    auto module=[&](uint32_t rva,uint32_t bytes) {return i.host.moduleData(rva,bytes);};
    const msm2::actor::AssetFrameConstants constants{installed(0x5367be0),installed(0x5308774),installed(0x52f5cb8),
        installed(0x5d29b8c),installed(0x52f9954),installed(0x54278ec),installed(0x530cc60),
        {installed(0x53b8f54),installed(0x52fb460)}};
    msm2::actor::AssetFrameState state{i.registered.data(),i.priorities.data(),i.budgetFraction,i.completionBudget,
        i.completionStart,i.completionFrequency,i.deferredJob,i.loaderStarted,i.configHandle,i.acquireSequence,i.loader,
        i.completions,i.host.settings().amortization().b,
        *reinterpret_cast<const float*>(i.host.settings().engine().b+0x10c),host.applicationPhase(),
        {reinterpret_cast<const float*>(module(0xc0b46f0,0x20)),*reinterpret_cast<const int32_t*>(module(0xc0b4710,4)),
         *reinterpret_cast<const float*>(module(0xc0b2a68,4))},i.localization.data(),i.zone.data(),i.fileHandles.data(),
        *reinterpret_cast<const uint32_t*>(module(0xc10e6f4,4)),*reinterpret_cast<const uint32_t*>(module(0xc1b108c,4)),
        host.mainHeap(),module(0xbadd160,0x30),*reinterpret_cast<const int32_t*>(module(0xc0bd738,4)),host.versionLabels(),
        host.postState(),host.readsPending(),module(0x9f16630,0x50),module(0x9f16170,0x50),module(0x9f0d110,0x50),
        module(0xc0bd340,8),module(0x9f16c90,8)};
    i.startHost=&host;
    Impl::FrameServices services(i,host);
    msm2::actor::UpdateAssetFrame(blocking,state,constants,services);
    i.startHost=nullptr;
}
void* Msm2ActorResources::manager() {
    if(!impl_->ready)throw std::logic_error("MSM2 Actor resource manager is not initialized");
    return impl_->owner.data();
}
void* Msm2ActorResources::create(uint64_t id,const char* description) {
    msm2::actor::AssetResult result;
    msm2::actor::CreateAssetRecord(manager(),result,id,description,nullptr,nullptr,impl_->createdCallback,*impl_);
    return Read<void*>(result.b);
}
void* Msm2ActorResources::acquire(uint64_t id,const char* description,const msm2::assets::Archives& archives,
                                const msm2::assets::ArchiveLanguageState& languages) {
    Impl::AcquireServices services(*impl_,archives,languages);
    //Native2961000 reads the live parsed warning flag, not installed cold data.
    msm2::actor::AssetAcquireState state{impl_->acquireFilter,impl_->acquireSequence,
        impl_->host.settings().assetManager().b[0xc1431c1-0xc143090]};
    return msm2::actor::AcquireAssetRecord(manager(),id,nullptr,description,nullptr,nullptr,0,state,services);
}
void* Msm2ActorResources::record(uint64_t id) {
    return msm2::actor::LookupAssetRecord(manager(),id,static_cast<msm2::actor::UidInsertServices&>(*impl_));
}
bool Msm2ActorResources::discard(uint64_t id) {
    auto* resource=record(id);
    if(!resource)return false;
    impl_->Cancel(manager(),resource,1);impl_->Remove(manager(),resource,1);
    return true;
}
void Msm2ActorResources::update(Msm2ActorScratch& scratch,msm2::actor::AssetSubmissionServices& loader) {
    manager(); //Normal successful registration is required before frame updates.
    Impl::UpdateServices services(*impl_,scratch,loader);
    msm2::actor::UpdateAssetManagers(impl_->registered,{impl_->loadAdmission,impl_->acquireSequence},services);
}
} //namespace tse
