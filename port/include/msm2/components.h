#pragma once
#include <array>
#include <cstdint>
#include "msm2/settings.h"

namespace msm2::components {
// 29ba280 +2d695d0: caller supplies its actual callable Component vtable;
// actor/owner and other retained bytes are not initialized by this constructor.
void Construct(void* component,const void* componentVtable);
// f017c0/ef68a0 share their writes; HeroBase347ccb0 uses Construct with its own vtable.
void ConstructHero(void* hero,const void* componentVtable,const void* heroVtable);
void ConstructPhysics(void* physics,const void* componentVtable,const void* physicsVtable);  // 2be3e80 +2bd6b80; retained Actor/flags untouched.
// 28cac10 +28f8670/307eba0: embedded graph headers and private RNG only;
// actual graph/Actor bindings, clocks and all other retained bytes remain caller-owned.
void ConstructAnimController(void* controller,const void* componentVtable,const void* controllerVtable);
// ComponentPriusList: borrowed source +0, owned allocation +8, u16 count/+0x10
// and allocation bytes/+0x12. Authored entries and allocated rows are 0x20 bytes.
// Init callers supply a nonnegative count and readable entry/payload extents.
struct Services {
  virtual ~Services() = default;
  virtual void* LookupType(uint32_t hash) = 0;  // 0x29bfbe0, actual registry.
  virtual void* Allocate(uint64_t bytes, const char* label, uint32_t alignment) = 0;  // 0x2af3e10.
  virtual void ReleaseReference(void* object) = 0;  // 0x29ba8f0.
  virtual void Free(void* allocation) = 0;  // 0x2af3ee0.
};
bool Init(void* list, const void* entries, int32_t count, const void* backing, Services&);  // 0x29bf5a0.
bool InitPointers(void* list, const void* entries, const void* const* payloads,
                  int32_t count, const void* backing, Services&);  // 0x29bf720.
void Destroy(void* list, Services&);  // 0x29bf510, held signed count, live allocation/free fields.
// 0x29bfbe0: actual BAE4948 map and live BAE4930 table; reuse the canonical
// 3093b20 map search. Reader/Errors supply its existing division-fault policy.
void* LookupType(const settings::HashMap&, void* const* const& table, uint32_t hash,
                 settings::Reader&, settings::Errors&);
struct ReferenceServices {
  virtual ~ReferenceServices() = default;
  virtual void DeleteObject(void* type, void* object) = 0;  // actual type vf10, +0x50.
  virtual void FreeReference(void* reference) = 0;  // 0x2af3ee0.
};
void ReleaseReference(void* reference, ReferenceServices&);  // 0x29ba8f0, plain u32 decrement.
struct RegistryState {
  void* const* const& types; const int32_t& count; uint8_t& initialized;  // BAE4930/38/BAE4928.
};
struct RegistryServices : settings::MapEnv {
  virtual bool BuildTypes() = 0;  // 0x29bfdf0, actual registered type graph.
  virtual void* AllocatePermanent(uint64_t bytes,uint32_t alignment,const char* label) = 0;  // 0x2af4460.
  virtual void DuplicateType(const char* previous,const char* current) = 0;  // 0x307e3b0.
};
bool InitializeRegistry(settings::HashMap&,const RegistryState&,settings::Reader&,RegistryServices&);  // 0x29bfcc0.
struct TypeBuildState {
  void*& types; const int32_t& count; void* const& dependencies; const int32_t& allocationLimit;
};  // BAE4930/38/40, C144C08: input types linked through +0x88, output ordered table.
struct TypeBuildServices {
  virtual ~TypeBuildServices() = default;
  virtual void BeginScratch() = 0;  // 0x2af35f0, actual allocation scope.
  virtual void EndScratch() = 0;  // 0x2af3660, called also on normal failure.
  virtual void* AllocatePermanent(uint64_t bytes,uint32_t alignment,const char* label) = 0;  // 0x2af4460.
  virtual void* AllocateScratch(uint64_t bytes,uint32_t alignment,uint32_t flags) = 0;  // 0x2af4490.
  virtual void InitializeType(void* type) = 0;  // 0x29baad0, actual Prius DDL metadata.
  virtual void ReducedCapacity(const char* name,uint32_t size,int32_t limit,uint32_t wanted,uint32_t allowed) = 0;
  [[noreturn]] virtual void DivisionFault() = 0;
};
// 0x29bfdf0: actual registered class graph; scratch holds 0x40-byte temporary
// nodes and dependency edges. Static inheritance DFS requires at most 10 levels.
bool BuildTypes(TypeBuildState&,TypeBuildServices&);
struct TypeMetadataState {
  const void* registry; const uint32_t& baseUid;  // actual C14E4B0 DDL registry and BAE48AC.
};
// 29baad0: className + "Prius", then first non-base ancestor schema if own schema is absent.
// Native names must be shorter than the 256-byte scratch buffer; the suffix truncates.
void InitializeType(void* type,const TypeMetadataState&,settings::Reader&,settings::Errors&);
struct TypeRegistrationState {
  void*& types; int32_t& count; void*& dependencies; const uint8_t& dependencyEnabled;
  uint16_t* propertySequence=nullptr;  // BAE4924, live wrapping counter used by 29ba870.
};  // actual BAE4930/38/40 and 9F017B8 startup gate.
void RegisterType(void* type,TypeRegistrationState&);  // identical 29bfb00/29bfb60.
void RegisterDependency(void* relation,TypeRegistrationState&);  // identical 29bfb30/29bfb90.
struct StaticTypeDefinition {
  const char* name;
  void *updateA,*updateB,*constructor,*parent;
  uint32_t size,capacityFlags; uint16_t parentFlags;
  std::array<void*,5> methods30{};  // Native class callbacks at +30..50; AnimController250380.
  uint64_t value58=0;  // 250380 writes 0x80 at +58; the five base/hero classes clear it.
  std::array<void*,4> methods08{};  // Additional +08/+10/+20/+28 slots in installed BODY classes.
  uint32_t propertyBytes=0;  // +d8, e.g. SkinManager's separate 0xb0-byte state.
  bool allocatePropertyId=false;  // Dialog/MapElement/SkinManager call 29ba870 for +e0.
};  // Actual class callbacks/parent; +d0 constructs an object, +50 teardown is separate.
struct StaticTypeServices {
  virtual ~StaticTypeServices() = default;
  virtual void DuplicateClass(const char* previousName) = 0;  // 307e3b0, native duplicate-constructor diagnostic.
};
// Shared record writes in Component25ce60/HeroLocal102e00/PhysicsComponent266820.
// Preserves +0x68,+0xc8,+0xdc and the tail; gate and name hash guard precede writes.
void InitializeStaticType(void* type,const StaticTypeDefinition&,TypeRegistrationState&,StaticTypeServices&);
}  // namespace msm2::components
