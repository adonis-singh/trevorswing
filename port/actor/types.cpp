#include "msm2/components.h"
#include "msm2/strings.h"
#include <array>
#include <bit>
#include <cstring>
#include <stdexcept>

namespace msm2::components {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
void Increment(void* p) {Write(p,Read<uint32_t>(p)+1);}
void Decrement(void* p) {Write(p,Read<uint32_t>(p)-1);}
uint8_t* Node(const void* type) {return Read<uint8_t*>(static_cast<const uint8_t*>(type)+0x68);}
uint8_t* TypeAt(const void* array,int64_t index) {return Read<uint8_t*>(static_cast<const uint8_t*>(array)+index*8);}
bool Build(TypeBuildState& state,TypeBuildServices& services) {
  auto* head=static_cast<uint8_t*>(state.types);
  const uint64_t pointerBytes=uint64_t(int64_t(state.count))*8;
  state.types=services.AllocatePermanent(pointerBytes,8,"ComponentRegistry");
  if(!state.types)return false;
  auto* input=static_cast<uint8_t*>(services.AllocateScratch(pointerBytes,8,0));
  const int32_t nodeBytes=std::bit_cast<int32_t>(uint32_t(state.count)<<6);
  auto* nodes=static_cast<uint8_t*>(services.AllocateScratch(uint64_t(int64_t(nodeBytes)),8,0));
  std::memset(nodes,0,size_t(uint64_t(int64_t(nodeBytes))));
  uint32_t count=0;
  for(auto* type=head;type;type=Read<uint8_t*>(type+0x88)) {
    auto* node=nodes+uint64_t(count)*0x40;
    Write(node+0x38,count);Write(node,type);Write(type+0x68,node);
    Write(input+uint64_t(count)*8,type);++count;
  }
  const int64_t heldCount=std::bit_cast<int32_t>(count);
  for(int64_t i=0;i<heldCount;++i) {
    auto* type=TypeAt(input,i);
    auto* parent=Read<uint8_t*>(type+0x80);
    std::memset(type+0x80,0,0x48);type[0xe6]=0;
    if(!parent)continue;
    Increment(Node(parent)+0x10);
    while(parent && type[0xe6]<9) {
      Write(type+0xe4,uint16_t(Read<uint16_t>(type+0xe4)|(Read<uint16_t>(parent+0xe4)&0x2000)));
      Write(parent+0xe4,uint16_t(Read<uint16_t>(parent+0xe4)|0x40));
      Increment(Node(parent)+0x18);
      Write(type+0x80+uint64_t(type[0xe6])*8,parent);++type[0xe6];
      parent=Read<uint8_t*>(parent+0x80);
    }
  }
  auto* children=static_cast<uint8_t*>(services.AllocateScratch(pointerBytes,8,0));
  uint32_t childrenUsed=0,edgeCount=0;
  for(int64_t i=0;i<heldCount;++i) {
    auto* parent=Read<uint8_t*>(TypeAt(input,i)+0x80);
    if(!parent)continue;
    auto* node=Node(parent);auto* own=nodes+i*0x40;
    Increment(own+0x28);++edgeCount;
    auto* slots=Read<uint8_t*>(node+8);
    if(!slots) {
      slots=children+int64_t(std::bit_cast<int32_t>(childrenUsed))*8;
      Write(node+8,slots);childrenUsed+=Read<uint32_t>(node+0x10);
    }
    Write(slots+int64_t(Read<int32_t>(node+0x14))*8,own);Increment(node+0x14);
  }
  for(auto* relation=static_cast<uint8_t*>(state.dependencies);relation;relation=Read<uint8_t*>(relation)) {
    auto* source=Node(Read<void*>(relation+8));auto* target=Node(Read<void*>(relation+0x10));
    const uint32_t edges=Read<uint32_t>(source+0x18)+1;
    Write(target+0x28,Read<uint32_t>(target+0x28)+edges);edgeCount+=edges;
  }
  auto* edges=static_cast<uint8_t*>(services.AllocateScratch(uint32_t(edgeCount*8),8,0));
  uint32_t used=0;
  for(int64_t i=0;i<heldCount;++i) {
    auto* node=nodes+i*0x40;const uint32_t size=Read<uint32_t>(node+0x28);
    if(size) {Write(node+0x20,edges+int64_t(std::bit_cast<int32_t>(used))*8);used+=size;}
  }
  uint32_t outstanding=0;
  for(int64_t i=0;i<heldCount;++i) {
    auto* parent=Read<uint8_t*>(TypeAt(input,i)+0x80);
    if(!parent)continue;
    auto* parentNode=Node(parent);auto* node=nodes+i*0x40;
    Write(Read<uint8_t*>(node+0x20)+int64_t(Read<int32_t>(node+0x2c))*8,parentNode);
    Increment(node+0x2c);Increment(parentNode+0x30);++outstanding;
  }
  for(auto* relation=static_cast<uint8_t*>(state.dependencies);relation;relation=Read<uint8_t*>(relation)) {
    auto* source=Node(Read<void*>(relation+8));auto* target=Node(Read<void*>(relation+0x10));
    auto append=[&](uint8_t* dependency) {
      Write(Read<uint8_t*>(target+0x20)+int64_t(Read<int32_t>(target+0x2c))*8,dependency);
      Increment(target+0x2c);Increment(dependency+0x30);++outstanding;
    };
    append(source);
    if(!Read<uint32_t>(source+0x18))continue;
    // 29c0120: fixed native scratch DFS over registered inheritance children.
    std::array<uint8_t*,10> stack;std::array<int32_t,10> next;
    stack[0]=source;next[0]=0;int32_t level=0;
    while(level>=0) {
      auto* node=stack[size_t(level)];
      while(next[size_t(level)]<Read<int32_t>(node+0x10)) {
        const int32_t childIndex=next[size_t(level)]++;
        auto* child=TypeAt(Read<void*>(node+8),childIndex);
        append(child);Increment(child+0x34);
        if(Read<uint32_t>(child+0x14)) {
          ++level;stack[size_t(level)]=child;next[size_t(level)]=0;node=child;
        }
      }
      --level;
    }
  }
  auto* ready=static_cast<uint8_t*>(services.AllocateScratch(pointerBytes,8,0));
  uint32_t readyCount=0;
  for(int64_t i=0;i<heldCount;++i)if(!Read<uint32_t>(nodes+i*0x40+0x30)) {
    Write(ready+uint64_t(readyCount)*8,nodes+i*0x40);++readyCount;
  }
  uint32_t visited=0;
  auto* ordered=static_cast<uint8_t*>(state.types);
  int32_t index=std::bit_cast<int32_t>(uint32_t(state.count)-1);
  while(readyCount) {
    auto* node=TypeAt(ready,int64_t(--readyCount));auto* type=Read<uint8_t*>(node);
    Write(type+0xde,uint16_t(index));Write(ordered+int64_t(index)*8,type);
    index=std::bit_cast<int32_t>(uint32_t(index)-1);++visited;
    for(int32_t j=0;j<Read<int32_t>(node+0x28);++j) {
      auto* dependency=TypeAt(Read<void*>(node+0x20),j);
      Decrement(dependency+0x30);--outstanding;
      if(!Read<uint32_t>(dependency+0x30)) {Write(ready+uint64_t(readyCount)*8,dependency);++readyCount;}
    }
  }
  if(outstanding || index>-1 || visited!=uint32_t(state.count))return false;
  for(int64_t i=0;i<heldCount;++i)Write<uint64_t>(Read<uint8_t*>(nodes+i*0x40)+0x68,0);
  for(int32_t i=0;i<state.count;++i)Write(TypeAt(state.types,i)+0xdc,uint16_t(i));
  for(int64_t i=0;i<heldCount;++i) {
    auto* type=Read<uint8_t*>(nodes+i*0x40);services.InitializeType(type);
    const uint32_t size=Read<uint32_t>(type+0x78);const int32_t limit=state.allocationLimit;
    if(!size)services.DivisionFault();
    const uint64_t quotient=uint64_t(int64_t(limit))/size;
    const int32_t requested=std::bit_cast<int64_t>(quotient)>1?std::bit_cast<int32_t>(uint32_t(quotient)):1;
    int32_t selected=requested<65535?requested:65535;
    const uint16_t wanted=Read<uint16_t>(type+0xe2);
    const uint32_t minimum=wanted>1?wanted:1;
    if(int64_t(minimum)<int64_t(selected))selected=int32_t(minimum);
    const uint16_t allowed=uint16_t(selected);
    if(allowed<wanted)services.ReducedCapacity(Read<const char*>(type+0x60),size,limit,wanted,allowed);
    Write(type+0xe2,allowed);
  }
  return true;
}
}
bool BuildTypes(TypeBuildState& state,TypeBuildServices& services) {
  services.BeginScratch();
  const bool success=Build(state,services);
  services.EndScratch();
  return success;
}
void InitializeType(void* object,const TypeMetadataState& state,settings::Reader& reader,settings::Errors& errors) {
  auto* type=static_cast<uint8_t*>(object);
  Write<uint64_t>(type+0xc8,0);
  std::array<char,256> name;
  auto hashName=[&](uint8_t* entry) {
    const uint64_t length=BoundedLength(Read<const char*>(entry+0x60),256);
    CopyBounded(name.data(),256,Read<const char*>(entry+0x60));
    CopyBounded(name.data()+length,256-length,"Prius");
    return settings::NameHash(name.data());
  };
  Write(type+0xc8,settings::LookupStruct(state.registry,hashName(type),reader,errors));
  const uint32_t baseUid=state.baseUid;
  void* fallback=nullptr;
  for(uint32_t i=0;i<type[0xe6] && !fallback;++i) {
    auto* parent=Read<uint8_t*>(type+0x80+i*8);
    const uint32_t hash=hashName(parent);
    if(Read<uint32_t>(parent+0x7c)!=baseUid)
      fallback=settings::LookupStruct(state.registry,hash,reader,errors);
  }
  if(!Read<void*>(type+0xc8))Write(type+0xc8,fallback);
}
void RegisterType(void* type,TypeRegistrationState& state) {
  if(state.types)Write(static_cast<uint8_t*>(type)+0x88,state.types);
  state.count=std::bit_cast<int32_t>(uint32_t(state.count)+1);
  state.types=type;
}
void RegisterDependency(void* relation,TypeRegistrationState& state) {
  if(!state.dependencyEnabled)return;
  if(state.dependencies)Write(relation,state.dependencies);
  state.dependencies=relation;
}
void InitializeStaticType(void* object,const StaticTypeDefinition& definition,
                          TypeRegistrationState& state,StaticTypeServices& services) {
  if(!state.dependencyEnabled)return;
  auto* type=static_cast<uint8_t*>(object);
  const uint32_t hash=settings::NameHash(definition.name);
  if(Read<uint32_t>(type+0x7c)==hash) {
    services.DuplicateClass(Read<const char*>(type+0x60));
    return;
  }
  Write(type+0x7c,hash);
  Write(type+8,definition.methods08[0]);
  Write(type+0xd0,definition.constructor);
  Write(type,definition.updateA);
  Write<uint64_t>(type+0xc0,0);
  std::memset(type+0x80,0,0x20);
  Write(type+0x18,definition.updateB);
  Write(type+0x80,definition.parent);
  Write(type+0x10,definition.methods08[1]);
  std::memset(type+0x20,0,0x40);
  Write(type+0x20,definition.methods08[2]);Write(type+0x28,definition.methods08[3]);
  for(size_t i=0;i<definition.methods30.size();++i)Write(type+0x30+i*8,definition.methods30[i]);
  Write(type+0x58,definition.value58);
  Write(type+0x60,definition.name);
  Write<uint64_t>(type+0x70,0);
  Write(type+0x78,definition.size);
  Write<uint32_t>(type+0xde,0xffffffff);
  Write(type+0xe2,definition.capacityFlags);
  if(definition.allocatePropertyId) {
    if(!state.propertySequence)throw std::runtime_error("MSM2 component static type: property sequence provider required");
    const uint16_t id=*state.propertySequence;
    *state.propertySequence=uint16_t(id+1);
    Write(type+0xe0,id);
  }
  Write(type+0xd8,definition.propertyBytes);
  Write(type+0xe6,definition.parentFlags);
  std::memset(type+0xa0,0,0x20);
  RegisterType(type,state);
}
}  // namespace msm2::components
