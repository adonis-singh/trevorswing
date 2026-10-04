#include "msm2/component_source.h"
#include "msm2/installed_image.h"
#include <array>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace msm2::components {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
[[noreturn]] void Schema(uint32_t rva) {
  throw std::runtime_error("MSM2 installed component: unsupported static writer at RVA "+std::to_string(rva));
}
// Native BODY class static writers, plus their Component/AnimListener/SkinManagerBase
// inheritance closure. Values come from the installed writer, not this list.
constexpr uint32_t Initializers[]{0x25ce60,0x280b70,0x11d1a0,0x25ee40,0x2c08c0,0xaa570,
  0x281e50,0x2ac10,0x250550,0x250680,0xc04f0,0x250380,0x25dda0,0x10a280,0xa9bb0,0xc7590,
  0x106e30,0xba860,0x2a6250,0x2b4b30,0x3038d0,0xa5750,0x2509b0,0x2df9d0,
  0x25d1f0,0xac270,0x2fd410,0x2fd2c0,0x266820};
struct Input {
  uint32_t root=0,recordRva=0,parentRva=0;
  std::string name;
  alignas(8) std::array<uint8_t,0xe8> record{};  // Native ClassInfo extent; adjacent globals are separate.
  StaticTypeDefinition definition{};
};
// A bounded metadata decoder for the straight-line initializer store schema.
// It extracts declaration values only; no guest instructions are executed.
Input Load(assets::InstalledImage& source,uint32_t root) {
  Input out;out.root=root;
  const auto code=source.bytes(root,0x200);
  auto match=[&](size_t at,std::initializer_list<uint8_t> bytes) {
    return at+bytes.size()<=code.size() && !std::memcmp(code.data()+at,bytes.begin(),bytes.size());
  };
  auto relative=[&](size_t at,size_t length,size_t displacement) {
    return uint32_t(int64_t(root)+at+length+Read<int32_t>(code.data()+at+displacement));
  };
  if(!match(0x1b,{0x48,0x8d,0x1d}) || !match(0x2a,{0x39,0x05}) ||
     !match(0x30,{0x75,0x1c}))Schema(root);
  const uint32_t nameRva=relative(0x1b,7,3);
  out.recordRva=relative(0x2a,6,2)-0x7c;
  const auto original=source.bytes(out.recordRva,out.record.size());
  std::memcpy(out.record.data(),original.data(),original.size());
  const auto name=source.bytes(nameRva,256);
  size_t length=0;while(length<name.size() && name[length])++length;
  if(length==name.size())Schema(root);
  out.name.assign(reinterpret_cast<const char*>(name.data()),length);
  std::array<uint8_t,0x100> values{};
  std::array<uint8_t,0x100> written{};
  // EAX initially holds native CRC, RBX holds the actual class name pointer.
  std::array<uint64_t,4> registers{settings::NameHash(out.name.c_str()),0,0,source.imageBase()+nameRva};
  std::array<bool,4> known{true,false,false,true};
  bool zero0=false,zero1=false,property=false,finished=false;
  size_t at=0x4e;
  auto store=[&](uint32_t target,size_t bytes,uint64_t value) {
    if(target<out.recordRva || uint64_t(target-out.recordRva)+bytes>values.size())Schema(root+uint32_t(at));
    const size_t offset=target-out.recordRva;
    std::memset(values.data()+offset,0,bytes);
    std::memcpy(values.data()+offset,&value,bytes<8?bytes:8);
    std::memset(written.data()+offset,1,bytes);
  };
  while(at<code.size()) {
    if(match(at,{0x48,0x8b,0x5c,0x24,0x20,0x48,0x83,0xc4,0x28,0xe9})) {
      if(relative(at+9,5,1)!=0x29bfb60)Schema(root+uint32_t(at));
      finished=true;break;
    }
    if(match(at,{0xc5,0xf8,0x77})) {at+=3;continue;}
    if(match(at,{0xc5,0xf9,0xef,0xc0})) {zero0=true;at+=4;continue;}
    if(match(at,{0xc5,0xf1,0xef,0xc9})) {zero1=true;at+=4;continue;}
    if(match(at,{0xe8})) {
      if(relative(at,5,1)!=0x29ba870 || property)Schema(root+uint32_t(at));
      property=true;registers[0]=0;known[0]=true;at+=5;continue;
    }
    if(match(at,{0x33}) && at+2<=code.size()) {
      const uint8_t modrm=code[at+1];
      const size_t reg=(modrm>>3)&7;
      if(reg>2 || modrm!=uint8_t(0xc0+reg*9))Schema(root+uint32_t(at));
      registers[reg]=0;known[reg]=true;at+=2;continue;
    }
    if(match(at,{0xb8})) {registers[0]=Read<uint32_t>(code.data()+at+1);known[0]=true;at+=5;continue;}
    if(match(at,{0x48,0x8d}) && (code[at+2]&0xc7)==5) {
      const size_t reg=(code[at+2]>>3)&7;
      if(reg>1)Schema(root+uint32_t(at));
      registers[reg]=source.imageBase()+relative(at,7,3);known[reg]=true;at+=7;continue;
    }
    if(match(at,{0xc5}) && (code[at+1]==0xfa || code[at+1]==0xfc) &&
       (code[at+2]==0x7f || code[at+2]==0x11) && (code[at+3]&0xc7)==5) {
      const size_t reg=(code[at+3]>>3)&7;
      if((reg==0&&!zero0) || (reg==1&&!zero1) || reg>1)Schema(root+uint32_t(at));
      store(relative(at,8,4),code[at+1]==0xfc?32:16,0);at+=8;continue;
    }
    const bool wide=code[at]==0x48,word=code[at]==0x66;
    const size_t prefix=wide||word?1:0;
    if((code[at+prefix]==0x89 || code[at+prefix]==0xc7) && (code[at+prefix+1]&0xc7)==5) {
      const bool immediate=code[at+prefix]==0xc7;
      const size_t bytes=wide?8:word?2:4;
      const size_t size=prefix+6+(immediate?(word?2:4):0);
      const uint32_t target=relative(at,size,prefix+2);
      uint64_t value=0;
      if(immediate) {
        if(code[at+prefix+1]!=5)Schema(root+uint32_t(at));
        value=word?Read<uint16_t>(code.data()+at+prefix+6):Read<uint32_t>(code.data()+at+prefix+6);
        if(wide)value=uint64_t(int64_t(int32_t(value)));
      } else {
        const size_t reg=(code[at+prefix+1]>>3)&7;
        if(reg>3 || !known[reg])Schema(root+uint32_t(at));
        value=registers[reg];
        if(property && word && reg==0 && target==out.recordRva+0xe0)out.definition.allocatePropertyId=true;
      }
      store(target,bytes,value);at+=size;continue;
    }
    Schema(root+uint32_t(at));
  }
  if(!finished || property!=out.definition.allocatePropertyId)Schema(root);
  // Require the declaration schema actually used by all audited BODY writers;
  // retained fields must not silently acquire new writes in a different build.
  for(size_t i=0;i<written.size();++i) {
    const bool expected=i<0x68 || (i>=0x70&&i<0xc8) || (i>=0xd0&&i<0xdc) || (i>=0xde&&i<0xe8);
    if(bool(written[i])!=expected)Schema(root+uint32_t(at));
  }
  if(Read<uint32_t>(values.data()+0x7c)!=settings::NameHash(out.name.c_str()) ||
     Read<uint64_t>(values.data()+0x60)!=source.imageBase()+nameRva ||
     Read<uint64_t>(values.data()+0x70)!=0 || Read<uint64_t>(values.data()+0xc0)!=0 ||
     Read<uint16_t>(values.data()+0xde)!=0xffff)Schema(root);
  auto pointer=[&](size_t offset) {return reinterpret_cast<void*>(uintptr_t(Read<uint64_t>(values.data()+offset)));};
  out.definition.updateA=pointer(0);out.definition.updateB=pointer(0x18);out.definition.constructor=pointer(0xd0);
  out.definition.size=Read<uint32_t>(values.data()+0x78);out.definition.capacityFlags=Read<uint32_t>(values.data()+0xe2);
  out.definition.parentFlags=Read<uint16_t>(values.data()+0xe6);out.definition.value58=Read<uint64_t>(values.data()+0x58);
  out.definition.propertyBytes=Read<uint32_t>(values.data()+0xd8);
  for(size_t i=0;i<5;++i)out.definition.methods30[i]=pointer(0x30+i*8);
  constexpr size_t slots[]{8,0x10,0x20,0x28};
  for(size_t i=0;i<4;++i)out.definition.methods08[i]=pointer(slots[i]);
  if(const uint64_t parent=Read<uint64_t>(values.data()+0x80))out.parentRva=source.rva(parent);
  for(size_t i=0x88;i<0xc0;++i)if(values[i])Schema(root);
  return out;
}
}
struct InstalledComponentTypes::Impl {
  std::vector<std::unique_ptr<Input>> inputs;
  std::vector<Class> classes;
  explicit Impl(assets::InstalledImage& source) {
    for(const auto root:Initializers)inputs.push_back(std::make_unique<Input>(Load(source,root)));
    for(const auto& entry:inputs) {
      entry->definition.name=entry->name.c_str();
      if(entry->parentRva) {
        for(const auto& parent:inputs)if(parent->recordRva==entry->parentRva)entry->definition.parent=parent->record.data();
        if(!entry->definition.parent)Schema(entry->root);
      }
      classes.push_back({entry->root,entry->recordRva,entry->parentRva,entry->name,entry->record.data()});
    }
  }
};
InstalledComponentTypes::InstalledComponentTypes(assets::InstalledImage& source):impl_(std::make_unique<Impl>(source)) {}
InstalledComponentTypes::~InstalledComponentTypes()=default;
std::span<const InstalledComponentTypes::Class> InstalledComponentTypes::classes() const {return impl_->classes;}
void InstalledComponentTypes::initialize(size_t index,TypeRegistrationState& state,StaticTypeServices& services) {
  auto& entry=*impl_->inputs.at(index);InitializeStaticType(entry.record.data(),entry.definition,state,services);
}
void InstalledComponentTypes::initialize(TypeRegistrationState& state,StaticTypeServices& services) {
  for(size_t i=0;i<impl_->inputs.size();++i)initialize(i,state,services);
}
void* InstalledComponentTypes::find(uint32_t hash) const {
  for(const auto& entry:impl_->inputs)if(Read<uint32_t>(entry->record.data()+0x7c)==hash)return entry->record.data();
  return nullptr;
}
}  // namespace msm2::components
