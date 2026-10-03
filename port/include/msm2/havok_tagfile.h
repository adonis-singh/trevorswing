// Havok tagfile (TAG0, SDK 2020.2 as MSM2 ships it) loaded in place: the DATA chunk is the objects in their x64
// memory layout; every pointer slot named by PTCH holds an ITEM index and becomes the item's address. Chunk layout:
// TAG0 {SDKV, DATA, TYPE {TPTR, TST1 type names, TNA1 types, FST1 field names, TBDY bodies, THSH, TPAD}, INDX {ITEM,
// PTCH}}; chunk header u32 big-endian size | flags << 30, then the 4-char tag.
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace msm2::havok {

struct Field {
  std::string name;
  uint32_t flags, offset, type;
};

struct Type {
  std::string name;
  std::vector<std::pair<std::string, uint32_t>> templ;  // "tT" type arguments (type index) and "vN" values
  uint32_t parent = 0, format = 0, subtype = 0, version = 0, size = 0, align = 0, flags = 0;
  std::vector<Field> fields;
};

struct Item {
  uint32_t type, flags, offset, count;  // flags 0x10: one object, 0x20: array of count elements
};

// MSM2's primary vtable RVA of a Havok class (Spider-Man2.exe, image base 0x140000000); fails on an unknown class.
uint64_t VtableRva(std::string_view type);
// The cloth reflection types' post-load callbacks: ignored shape/operator/constraint discriminants.
uint64_t ClothFinishRva(std::string_view type);  // zero when the type has no cloth callback
void ClothFinishLoaded(std::string_view type, void* object);

class Tagfile {
 public:
  explicit Tagfile(std::span<const uint8_t> file);
  Tagfile(const Tagfile&) = delete;
  ~Tagfile();

  const std::vector<Type>& types() const { return types_; }
  const std::vector<Item>& items() const { return items_; }
  std::string typeName(uint32_t type) const;  // with template arguments, e.g. hkArray<hclOperator*, ...>
  bool derives(uint32_t type, std::string_view base) const;

  uint8_t* data() { return data_; }
  uint8_t* item(uint32_t index) { return data_ + items_[index].offset; }
  // The first object item of the named type.
  uint8_t* object(std::string_view type);
  // Writes vtable(type name) at +0 of every object item whose type derives from hkReferencedObject.
  template <class F>
  void setVtables(F vtable) {
    for (const Item& it : items_)
      if (it.flags == 0x10 && derives(it.type, "hkReferencedObject"))
        *reinterpret_cast<uint64_t*>(data_ + it.offset) = vtable(types_[it.type].name);
  }
  // Runs base callbacks before derived ones, after relocation. Callbacks only change ignored runtime fields.
  template <class F>
  void finishLoaded(F finish) {
    auto chain = [&](auto&& self, uint32_t type, void* object) -> void {
      if (types_[type].parent) self(self, types_[type].parent, object);
      finish(types_[type].name, object);
    };
    for (const Item& it : items_)
      if (it.flags == 0x10 && derives(it.type, "hkReferencedObject"))
        chain(chain, it.type, data_ + it.offset);
  }

 private:
  uint8_t* data_ = nullptr;
  std::vector<Type> types_;
  std::vector<Item> items_;
};

}  // namespace msm2::havok
