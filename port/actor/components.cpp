#include "msm2/components.h"
#include "msm2/anim_initanim.h"
#include "msm2/settings.h"
#include <bit>
#include <cstring>
#include <vector>

namespace msm2::components {
namespace {
template<class T> T Read(const void* p) { T v; std::memcpy(&v,p,sizeof v); return v; }
template<class T> void Write(void* p,T v) { std::memcpy(p,&v,sizeof v); }
void Empty(uint8_t* list) {
  Write<uint64_t>(list,0); Write<uint64_t>(list+8,0); Write<uint32_t>(list+0x10,0);
}
}
void Construct(void* object,const void* componentVtable) {
  auto* component=static_cast<uint8_t*>(object);
  Write<uint32_t>(component+0x1c,0);
  Write(component,componentVtable);
  Write<uint32_t>(component+0x20,0xffffffff);  // 2d695d0, only this word is written.
  Write<uint32_t>(component+0x44,0);
}
void ConstructHero(void* object,const void* componentVtable,const void* heroVtable) {
  Construct(object,componentVtable);
  auto* hero=static_cast<uint8_t*>(object);
  Write(hero,heroVtable);
  Write<uint32_t>(hero+0xf0,0);
  Write<uint64_t>(hero+0x110,0);
  Write<uint32_t>(hero+0x118,0);
  Write<uint32_t>(hero+0x124,0);
}
void ConstructPhysics(void* object,const void* componentVtable,const void* physicsVtable) {
  Construct(object,componentVtable);
  auto* physics=static_cast<uint8_t*>(object);
  Write(physics,physicsVtable);
  for(const uint32_t offset:{0x48u,0x50u,0x58u,0x60u,0x80u,0x88u,0x90u,0x98u,
      0xc0u,0xc8u,0xd0u,0xd8u,0xf8u,0x100u,0x108u,0x110u})Write<uint64_t>(physics+offset,0);
  for(const uint32_t offset:{0x39cu,0x3b0u,0x3b8u})Write<uint32_t>(physics+offset,0);
  Write<uint32_t>(physics+0x3bc,0xffffffff);  // 2bd6b80, complete invalid-handle leaf.
  Write<uint32_t>(physics+0x3c0,0);
}
void ConstructAnimController(void* object,const void* componentVtable,const void* controllerVtable) {
  Construct(object,componentVtable);
  auto* controller=static_cast<uint8_t*>(object);
  Write(controller,controllerVtable);
  Write<uint32_t>(controller+0x70,0);
  auto* graph=controller+0xf8;  // Complete 28f8670 header reset; +2/+16 and other fields are retained.
  for(const uint32_t offset:{0x28u,0x30u,0x4u,0xcu,0x50u,0x18u})Write<uint64_t>(graph+offset,0);
  Write<uint16_t>(graph,0);Write<uint16_t>(graph+0x14,0);
  anim::ResetXorshift128(controller+0x480);
  for(const uint32_t offset:{0xcb0u,0xcb8u,0xcc0u,0xcc8u,0xcd4u,0xcdcu,0xce4u,0xcecu,
      0xcf4u,0xcfcu,0xd04u,0xd0cu,0xd4cu,0xd7cu,0xdacu,0xddcu})Write<uint64_t>(controller+offset,0);
  Write<uint32_t>(controller+0xde8,0);
}
bool InitPointers(void* header,const void* entries,const void* const* payloads,
                  int32_t count,const void* backing,Services& services) {
  auto* list=static_cast<uint8_t*>(header);
  const auto* input=static_cast<const uint8_t*>(entries);
  Empty(list);
  std::vector<void*> types(static_cast<size_t>(count));
  uint64_t dataBytes=0;
  int32_t accepted=0;
  for(int32_t i=0;i<count;++i) {
    const auto* entry=input+int64_t(i)*0x20;
    types[i]=services.LookupType(Read<uint32_t>(entry+0xc));
    if(types[i]) {
      // 0x29bf7c7: read size after the registry callback, align the held sum.
      dataBytes=(dataBytes+Read<uint32_t>(entry+0x18)+15)&~uint64_t(15);
      ++accepted;
    }
  }
  if(!accepted)return true;
  uint64_t cursor=uint64_t(accepted)*0x20;
  const uint64_t bytes=cursor+dataBytes;
  auto* allocation=static_cast<uint8_t*>(services.Allocate(bytes,"ComponentPriusList Init",16));
  if(!allocation)return false;
  Write(list+8,allocation); Write<uint16_t>(list+0x10,0); Write(list+0x12,uint16_t(bytes));
  auto* row=allocation;
  for(int32_t i=0;i<count;++i) {
    if(!types[i])continue;
    const auto* entry=input+int64_t(i)*0x20;
    uint64_t offset=0;
    if(const uint32_t size=Read<uint32_t>(entry+0x18)) {
      offset=cursor;
      std::memcpy(allocation+cursor,payloads[i],size);
      cursor+=(uint64_t(Read<uint32_t>(entry+0x18))+15)&~uint64_t(15);
    }
    Write(row,Read<uint64_t>(entry)); Write(row+8,types[i]);
    Write(row+0x10,uint16_t(offset)); Write(row+0x12,Read<uint16_t>(entry+0x18));
    Write(row+0x14,Read<uint32_t>(entry+0x10)); Write<uint64_t>(row+0x18,0);
    row+=0x20;
    Write(list+0x10,uint16_t(Read<uint16_t>(list+0x10)+1));
  }
  Write(list,backing);
  return true;
}
bool Init(void* list,const void* entries,int32_t count,const void* backing,Services& services) {
  const auto* input=static_cast<const uint8_t*>(entries);
  std::vector<const void*> payloads(static_cast<size_t>(count),nullptr);
  for(int32_t i=0;i<count;++i) {
    const auto* entry=input+int64_t(i)*0x20;
    if(Read<uint32_t>(entry+0x18))
      payloads[i]=reinterpret_cast<const void*>(uintptr_t(backing)+Read<uint32_t>(entry+0x14));
  }
  return InitPointers(list,entries,payloads.data(),count,backing,services);
}
void Destroy(void* header,Services& services) {
  auto* list=static_cast<uint8_t*>(header);
  const int32_t count=Read<int16_t>(list+0x10);
  for(int32_t i=0;i<count;++i) {
    const auto* row=Read<const uint8_t*>(list+8)+int64_t(i)*0x20;
    if(void* object=Read<void*>(row+0x18))services.ReleaseReference(object);
  }
  if(Read<uint16_t>(list+0x12))services.Free(Read<void*>(list+8));
  Empty(list);
}
void* LookupType(const settings::HashMap& map,void* const* const& table,uint32_t hash,
                 settings::Reader& reader,settings::Errors& errors) {
  const void* slot=settings::FindMap(map,hash,reader,errors);
  return slot?table[Read<uint32_t>(slot)]:nullptr;
}
void ReleaseReference(void* reference,ReferenceServices& services) {
  auto* record=static_cast<uint8_t*>(reference);
  const uint32_t count=Read<uint32_t>(record+8)-1;
  Write(record+8,count);
  if(count)return;
  services.DeleteObject(Read<void*>(record),Read<void*>(record+0x10));
  Write<uint64_t>(record,0);Write<uint64_t>(record+0x10,0);
  services.FreeReference(reference);
}
bool InitializeRegistry(settings::HashMap& map,const RegistryState& state,
                        settings::Reader& reader,RegistryServices& services) {
  if(!state.count)return true;
  if(!services.BuildTypes())return false;
  const int32_t doubled=std::bit_cast<int32_t>(uint32_t(state.count)*2);
  const uint64_t bytes=uint64_t(doubled<8?8:doubled)*8;
  void* storage=services.AllocatePermanent(bytes,128,"ComponentRegistry");
  if(!storage)return false;
  settings::SetupMap(map,storage,bytes,4,reader,services);
  uint32_t index=0;
  while(std::bit_cast<int32_t>(index)<state.count) {
    const auto* type=static_cast<const uint8_t*>(state.types[index]);
    const uint32_t hash=settings::NameHash(Read<const char*>(type+0x60));
    if(const void* slot=settings::FindMap(map,hash,reader,services)) {
      const auto* current=static_cast<const uint8_t*>(state.types[index]);
      const auto* previous=static_cast<const uint8_t*>(state.types[Read<uint32_t>(slot)]);
      services.DuplicateType(Read<const char*>(previous+0x60),Read<const char*>(current+0x60));
    } else if(void* inserted=settings::InsertMap(map,hash,reader,services))Write(inserted,index);
    ++index;
  }
  state.initialized=1;
  return true;
}
}  // namespace msm2::components
