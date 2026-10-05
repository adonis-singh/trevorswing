#include "msm2_settings.h"
#include "msm2_heap.h"
#include "msm2/assets.h"
#include <array>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <vector>

namespace tse {
namespace {
using namespace msm2::settings;
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Installed(msm2::assets::InstalledImage& image,uint32_t rva,T& object) {
    const auto bytes=image.bytes(rva,sizeof object);std::memcpy(&object,bytes.data(),bytes.size());
}
[[noreturn]] void Required(const char* name) {
    throw std::logic_error(std::string("MSM2 Actor settings requires ")+name);
}
template<class T> T& Module(Msm2SettingsServices& services,uint32_t rva) {
    return *reinterpret_cast<T*>(services.ModuleData(rva,sizeof(T)));
}
// The settings system's statics in the module image: container count c1c3d60 and list c1c3d68, table c1c3f70,
// profile count c1c3f78 and profiles c1c3f80 (Bootstrap adds four native, one module and two installed profiles).
struct SettingsTables {
    int32_t& containerCount;
    int32_t& profileCount;
    Container*& containers;
    ContainerEntry*& table;
    const ContainerEntry* parserTable=nullptr;
    std::array<uint32_t,7>& profiles;
    explicit SettingsTables(Msm2SettingsServices& services)
        :containerCount(Module<int32_t>(services,0xc1c3d60)),profileCount(Module<int32_t>(services,0xc1c3f78)),
         containers(Module<Container*>(services,0xc1c3d68)),table(Module<ContainerEntry*>(services,0xc1c3f70)),
         profiles(Module<std::array<uint32_t,7>>(services,0xc1c3f80)) {}
};
}
struct Msm2Settings::Impl final : SettingsTables,ParserEnv,ArrayEnv,AssetSettingsEnv,StructArrayEnv,ContextEnv,SystemEnv,BootstrapEnv {
    msm2::assets::InstalledImage& image;
    msm2::assets::SettingsSource source;
    Msm2Heap& dispatch;
    Msm2SettingsServices& services;
    std::vector<std::shared_ptr<msm2::assets::DdlSource>> retainedTypes;
    // Container objects and the system's statics, in the module image at their rvas.
    SceneSettings& scene;
    AssetManagerSettings& assetManager;
    EngineAllocatorSettings& allocator;
    SystemMemorySettings& memory;
    EngineSettings& engine;
    RenderSettings& render;
    EngineAmortizationSettings& amortization;
    EngineDebugSettings& debug;
    PhysicsSettings& physics;
    Heap& settingsHeap;  //c1b3870
    std::array<uint8_t,0x10000>& arena; //31543f0 borrows c1b3d60/65536.
    TypeRegistry& registry;  //c14e4b0
    std::array<uint8_t,0x4b000>& registryStorage; //30bc4c0 c14e4f0.
    Reader lookupReader;
    uint8_t& enabled;  //a022340
    uint8_t& initialized;  //c1b3d58
    uint8_t& complete;  //c1b10a4
    std::array<Container,9> nodes;
    std::array<std::string,9> names;
    bool heapInitialized=false;
    int32_t result=1;
    uint64_t warnings=0;
    std::string failure;

    Impl(msm2::assets::InstalledImage& installed,Msm2Heap& heap,Msm2SettingsServices& required)
        :SettingsTables(required),ParserEnv(containerCount,parserTable,profileCount,profiles.data()),image(installed),source(installed),
         dispatch(heap),services(required),
         scene(Object<SceneSettings>(0xa0031d8)),assetManager(Object<AssetManagerSettings>(0x9ffcba8)),
         allocator(Object<EngineAllocatorSettings>(0x9ffc078)),memory(Object<SystemMemorySettings>(0xa025f88)),
         engine(Object<EngineSettings>(0x9ffc058)),render(Object<RenderSettings>(0xa002608)),
         amortization(Object<EngineAmortizationSettings>(0x9ffba18)),debug(Object<EngineDebugSettings>(0x9ffc098)),
         physics(Object<PhysicsSettings>(0x9fff288)),
         settingsHeap(Module<Heap>(required,0xc1b3870)),arena(Module<std::array<uint8_t,0x10000>>(required,0xc1b3d60)),
         registry(Module<TypeRegistry>(required,0xc14e4b0)),registryStorage(Module<std::array<uint8_t,0x4b000>>(required,0xc14e4f0)),
         enabled(Module<uint8_t>(required,0xa022340)),initialized(Module<uint8_t>(required,0xc1b3d58)),
         complete(Module<uint8_t>(required,0xc1b10a4)) {
        if(initialized || complete || containerCount || profileCount || containers || table)
            Required("cold registered startup state");
        // Native static containers select these objects/metadata. Rebase only
        // their owned data pointers; no installed callback is executed.
        const std::array<uint32_t,9> records{0xa0031d8,0x9ffcba8,0x9ffc078,0xa025f88,0x9ffc058,0xa002608,0x9ffba18,0x9ffc098,0x9fff288};
        const std::array<uint32_t,9> types{0xa003090,0x9ffca60,0x9ffbdc0,0xa025c30,0x9ffbc70,0xa000690,0x9ffb8b0,0x9ffbf10,0x9ffeff0};
        const std::array<void*,9> objects{&scene,&assetManager,&allocator,&memory,&engine,&render,&amortization,&debug,&physics};
        const std::array<uint32_t,9> sizes{sizeof scene,sizeof assetManager,sizeof allocator,sizeof memory,sizeof engine,sizeof render,
            sizeof amortization,sizeof debug,sizeof physics};
        const std::array<const void*,9> metadata{source.sceneSelectorMetadata(),source.assetManagerSelectorMetadata(),
            source.engineAllocatorSelectorMetadata(),source.systemMemorySelectorMetadata(),source.engineSelectorMetadata(),source.renderSelectorMetadata(),
            source.engineAmortizationSelectorMetadata(),source.engineDebugSelectorMetadata(),source.physicsSelectorMetadata()};
        for(size_t i=0;i<nodes.size();++i) {
            const auto record=image.bytes(records[i],32);
            if(Read<uint64_t>(record.data()+0x10)!=image.imageBase()+types[i] || Read<uint64_t>(record.data()+0x18))
                Required("installed container descriptor");
            const auto name=image.bytes(image.rva(Read<uint64_t>(record.data())),128);
            const auto* end=static_cast<const uint8_t*>(std::memchr(name.data(),0,name.size()));
            if(!end)Required("terminated installed container name");
            names[i].assign(reinterpret_cast<const char*>(name.data()),size_t(end-name.data()));
            if(Read<uint64_t>(record.data()+8)!=uint64_t(uintptr_t(objects[i])))Required("installed container object address");
            nodes[i]={names[i].c_str(),objects[i],const_cast<void*>(metadata[i]),nullptr};
        }
        dispatch.construct(settingsHeap);
        ConstructSceneSettings(scene);ConstructAssetManagerSettings(assetManager);
        ConstructEngineAllocatorSettings(allocator);ConstructSystemMemorySettings(memory);
        ConstructEngineSettings(engine);
        ConstructRenderSettings(render);
        ConstructEngineAmortizationSettings(amortization);ConstructEngineDebugSettings(debug);ConstructPhysicsSettings(physics);
        for(const void* metadata:{source.sceneSelectorMetadata(),source.assetManagerSelectorMetadata(),source.assetTypeSelectorMetadata(),
            source.engineAllocatorSelectorMetadata(),source.heapTemplateSelectorMetadata(),source.systemMemorySelectorMetadata(),source.allocationLimitSelectorMetadata(),
            source.engineSelectorMetadata(),source.engineEventSelectorMetadata(),source.renderSelectorMetadata(),
            source.renderVector2SelectorMetadata(),source.renderVector3SelectorMetadata(),
            source.engineAmortizationSelectorMetadata(),source.engineDebugSelectorMetadata(),source.physicsSelectorMetadata()})
            RegisterStruct(registry,registryStorage.data(),const_cast<void*>(metadata),lookupReader,static_cast<AssetSettingsEnv&>(*this));
        for(auto& node:nodes)RegisterContainer(&node,enabled,initialized,containerCount,containers);
    }
    ~Impl() {
        if(heapInitialized) {
            ClearRenderSettings(render,*this);
            ClearEngineSettings(engine,*this);
            ClearSystemMemorySettings(memory,*this);
            for(unsigned i=0;i<7;++i)ClearHeapTemplate(*reinterpret_cast<HeapTemplate*>(allocator.b+i*0x60),*this);
            void* context=Read<void*>(assetManager.b+0x168);
            if(!context)context=DefaultContext();
            ClearScalarString(assetManager.b+0x148,context,static_cast<AssetSettingsEnv&>(*this));
            ClearScalarString(assetManager.b+0x158,context,static_cast<AssetSettingsEnv&>(*this));
            services.DestroyHeap(settingsHeap);
        }
    }
    template<class T> T& Object(uint32_t record) {
        const auto pointer=image.bytes(record+8,8);
        return Module<T>(services,image.rva(Read<uint64_t>(pointer.data())));
    }
    uint32_t callback(void* address) const {return image.rva(reinterpret_cast<uintptr_t>(address));}
    void ready() const {if(!complete || result)Required("successful authored startup before reading settings");}
    void* Allocate(void* context,uint64_t bytes,const char* name,uint32_t alignment) override {
        if(!context)Required("actual allocation context");
        auto state=dispatch.allocationState();
        return AllocateHeap(*static_cast<Heap*>(context),bytes,name,alignment,state,dispatch);
    }
    void Free(void* context,void* pointer) override {
        if(!context)Required("actual free context");
        FreeHeap(*static_cast<Heap*>(context),pointer,dispatch);
    }
    void* Reallocate(void* context,uint64_t bytes,const char* name,uint32_t alignment,void* old) override {
        if(!context)Required("actual reallocation context");
        auto state=dispatch.allocationState();
        return ReallocateHeap(*static_cast<Heap*>(context),bytes,name,alignment,old,state,dispatch);
    }
    uint32_t ThreadId() override {return dispatch.ThreadId();}
    void* DefaultContext() override {return msm2::settings::DefaultContext(services.Contexts(),*this);}
    void* StructContext(void* object,void* metadata) override {return msm2::settings::StructContext(object,metadata,services.Contexts(),*this);}
    void* StructType(uint32_t hash) override {return LookupStruct(&registry,hash,lookupReader,static_cast<AssetSettingsEnv&>(*this));}
    void Construct(void* address,void* object) override {
        switch(callback(address)) {
        case 0x316aa60:ConstructAllocationLimit(*static_cast<AllocationLimit*>(object));break;
        case 0x3169b60:ConstructHeapTemplate(*static_cast<HeapTemplate*>(object));break;
        default:Required("checked DDL constructor callback");
        }
    }
    void Initialize(void* address,void* object,void* context) override {
        switch(callback(address)) {
        case 0x2fdaf70:InitializeEngineSettings(*static_cast<EngineSettings*>(object),context,source.engineDefaults(),*this);break;
        case 0x2fedbe0:InitializeRenderSettings(*static_cast<RenderSettings*>(object),context,source.renderDefaults(),*this);break;
        case 0x2fdfe80:InitializeAssetManagerSettings(*static_cast<AssetManagerSettings*>(object),context,*this);break;
        case 0x2fdafa0:InitializeEngineAllocatorSettings(*static_cast<EngineAllocatorSettings*>(object),context,*this);break;
        case 0x3169bf0:InitializeHeapTemplate(*static_cast<HeapTemplate*>(object),context,*this);break;
        case 0x316aca0:InitializeSystemMemorySettings(*static_cast<SystemMemorySettings*>(object),context,*this);break;
        case 0x316ac20:InitializeAllocationLimit(*static_cast<AllocationLimit*>(object),context,*this);break;
        case 0x2fdafb0:InitializeEngineDebugSettings(*static_cast<EngineDebugSettings*>(object),context,*this);break;
        default:Required("checked DDL initialization callback");
        }
    }
    void Reset(void* address,void* object) override {
        switch(callback(address)) {
        case 0x2ff7460:ResetSceneSettings(*static_cast<SceneSettings*>(object));break;
        case 0x2fda660:ResetEngineAmortizationSettings(*static_cast<EngineAmortizationSettings*>(object));break;
        case 0x2fea5e0:ResetPhysicsSettings(*static_cast<PhysicsSettings*>(object));break;
        case 0x2fec560:ResetRenderSettings(*static_cast<RenderSettings*>(object),source.renderDefaults(),*this);break;
        default:Required("checked DDL reset callback");
        }
    }
    void Copy(void* address,void* object,const void* old) override {services.CopyStruct(address,object,old);}
    uint32_t Append(void* array,uint32_t* count,uint32_t* capacity,uint32_t stride,void* metadata,void* context) override {
        return AppendStructArray(array,count,capacity,stride,metadata,context,*this);
    }
    void String(void* field,const char* text,uint32_t length,uint32_t hash,void* context,bool raw) override {
        StringField(field,text,length,hash,context,raw);
    }
    void StringField(void* field,const char* text,uint32_t length,uint32_t hash,void* context,bool raw) override {
        SetString(field,text,length,hash,context,raw,static_cast<AssetSettingsEnv&>(*this));
    }
    void HeapInitialize(void* heap,void* storage,uint64_t bytes,const char* name,uint32_t flags,uint64_t alignment,void* parent,uint32_t mode) override {
        if(!msm2::settings::InitializeHeap(*static_cast<Heap*>(heap),storage,bytes,name,flags,alignment,parent,mode,dispatch.heapState(),dispatch))
            throw std::runtime_error("MSM2 settings heap initialization failed");
        heapInitialized=true;
    }
    void Sort(void* data,int64_t count,uint64_t,SortKey key) override {SortHashes(data,count,key);}
    void InitializeSystem() override {
        SystemState state{initialized,&settingsHeap,arena.data(),containerCount,containers,table,profileCount,profiles.data()};
        msm2::settings::InitializeSystem(state,*this);
        parserTable=table;
    }
    uint32_t ModuleFilename(void*,std::span<char,256> out) override {return services.ModuleFilename(out);}
    int32_t LowerCase(int32_t byte) override {return services.LowerCase(byte);}
    int32_t LoadBuffer(const char* text,uint64_t bytes,const char* name,void* map,void* heap,uint8_t mode,void* context) override {
        result=msm2::settings::LoadBuffer(text,bytes,name,map,heap,mode,context,*this);return result;
    }
    void* AllocateAlias(void* heap,uint64_t bytes,uint32_t align,uint32_t options) override {return services.AllocateAlias(heap,bytes,align,options);}
    void Array(Reader& reader,uint32_t operation) override {AssignArray(reader,operation,*this);}
    // These are required only if a registered container uses such fields. They
    // cannot silently supply empty assets or replacement array storage.
    uint64_t AssetHash(const char*) override {Required("native asset hash provider");}
    void AssetField(void*,const char*,uint32_t,uint64_t,void*) override {Required("native asset-reference field provider");}
    void ResetArray(uint8_t,void*,uint32_t*,void*) override {Required("native array reset provider");}
    void ClearStrings(void*,uint32_t,void*) override {Required("native string-array clear provider");}
    uint32_t AppendArray(uint8_t,void*,uint32_t*,uint32_t*,void*) override {Required("native scalar-array append provider");}
    void Warning(Reader&,const char*,uint32_t,const char*) override {++warnings;}
    void ArrayWarning(Reader&,const char*,uint64_t,uint64_t) override {++warnings;}
    [[noreturn]] void Fatal(Reader&,const char* message) override {failure=message;throw ParseFailure{};}
    [[noreturn]] void DivisionFault(Reader&) override {throw std::runtime_error("MSM2 settings native division fault");}
    [[noreturn]] void FatalName(Reader& reader,const char* message,uint32_t,const char*) override {Fatal(reader,message);}
    [[noreturn]] void ExpectedToken(Reader& reader,uint32_t) override {Fatal(reader,"Expected settings token");}
    [[noreturn]] void ArgumentError(Reader& reader,int32_t,const char*,int32_t) override {Fatal(reader,"Settings argument index outside range");}
    [[noreturn]] void StringArgumentError(Reader& reader,int32_t,int32_t) override {Fatal(reader,"Settings string argument index outside range");}
    [[noreturn]] void UnexpectedArrayToken(Reader& reader,uint32_t) override {Fatal(reader,"Unexpected settings array token");}
    [[noreturn]] void ArrayArgumentError(Reader& reader,int32_t,const char*,int32_t) override {Fatal(reader,"Settings array argument index outside range");}
    [[noreturn]] void ArrayRangeError(Reader& reader,uint64_t,uint8_t) override {Fatal(reader,"Settings array value outside range");}
    [[noreturn]] void ArrayLiteralError(Reader& reader,uint32_t) override {Fatal(reader,"Unexpected settings array literal");}
};
Msm2Settings::Msm2Settings(msm2::assets::InstalledImage& image,Msm2Heap& heap,Msm2SettingsServices& services)
    :impl_(std::make_unique<Impl>(image,heap,services)) {}
Msm2Settings::~Msm2Settings()=default;
bool Msm2Settings::initialize() {
    if(impl_->initialized)throw std::logic_error("MSM2 Actor settings startup already initialized");
    BootstrapState state{impl_->enabled,impl_->initialized,impl_->profileCount,impl_->profiles.data(),impl_->complete};
    impl_->source.bootstrap(state,*impl_);return impl_->result==0;
}
const msm2::settings::SceneSettings& Msm2Settings::scene() const {impl_->ready();return impl_->scene;}
const msm2::settings::AssetManagerSettings& Msm2Settings::assetManager() const {impl_->ready();return impl_->assetManager;}
msm2::settings::AssetManagerSettings& Msm2Settings::assetManager() {impl_->ready();return impl_->assetManager;}
const msm2::settings::EngineAllocatorSettings& Msm2Settings::allocator() const {impl_->ready();return impl_->allocator;}
const msm2::settings::SystemMemorySettings& Msm2Settings::memory() const {impl_->ready();return impl_->memory;}
const msm2::settings::SystemMemorySettings& Msm2Settings::memoryState() const {return impl_->memory;}
const msm2::settings::EngineSettings& Msm2Settings::engine() const {impl_->ready();return impl_->engine;}
const msm2::settings::RenderSettings& Msm2Settings::render() const {impl_->ready();return impl_->render;}
const msm2::settings::EngineAmortizationSettings& Msm2Settings::amortization() const {impl_->ready();return impl_->amortization;}
const msm2::settings::EngineDebugSettings& Msm2Settings::debug() const {impl_->ready();return impl_->debug;}
const msm2::settings::PhysicsSettings& Msm2Settings::physics() const {impl_->ready();return impl_->physics;}
uint8_t Msm2Settings::renderEnable() const {return impl_->source.renderEnable(render());}
int32_t Msm2Settings::modelSubsetGpuRegistrySize() const {return impl_->source.modelSubsetGpuRegistrySize(render());}
int32_t Msm2Settings::actorCapacity() const {return impl_->source.actorMax(scene());}
int32_t Msm2Settings::actorAssetCapacity() const {return impl_->source.actorAssetMax(assetManager());}
uint64_t Msm2Settings::budget(const char* name) const {return msm2::settings::MemoryBudget(memory().b,name);}
void* Msm2Settings::lookupType(uint32_t hash) {return impl_->StructType(hash);}
const msm2::settings::TypeRegistry& Msm2Settings::typeRegistry() const {return impl_->registry;}
void Msm2Settings::retainTypeSource(std::shared_ptr<msm2::assets::DdlSource> source) {
    if(!source)Required("owned registered DDL source");
    impl_->retainedTypes.push_back(std::move(source));
}
void Msm2Settings::registerType(void* metadata) {
    RegisterStruct(impl_->registry,impl_->registryStorage.data(),metadata,impl_->lookupReader,static_cast<AssetSettingsEnv&>(*impl_));
}
uint64_t Msm2Settings::warningCount() const {return impl_->warnings;}
const std::string& Msm2Settings::parseFailure() const {return impl_->failure;}
} // namespace tse
