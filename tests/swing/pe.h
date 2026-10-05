// Maps Windows PE images (Spider-Man2.exe, Wine's builtin ucrtbase.dll) into this Linux process at their
// preferred base so their machine code can be called through ms_abi function pointers. Test-only: this is
// the oracle for per-function differential tests (docs/AGENT_BRIEF.md, "Pure leaf functions ...").
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <string>

namespace ts {

struct PeImage {
  std::string path;
  uint64_t base = 0, size = 0;
  std::map<std::string, uint64_t> exports;             // name -> VA
  std::map<std::string, uint64_t> iat;                 // "dll!name" -> VA of the IAT slot

  // Maps every section at the preferred ImageBase (RWX, no relocations), fills every IAT slot with a
  // trap that aborts naming the import. Aborts on failure.
  static PeImage load(const std::string& path);

  uint8_t* at(uint64_t rva) const { return reinterpret_cast<uint8_t*>(base + rva); }
  template <class T> T& ref(uint64_t rva) const { return *reinterpret_cast<T*>(base + rva); }
  // Overwrites the entry of the function at rva with `movabs rax, fn; jmp rax`.
  void patch_jump(uint64_t rva, const void* fn) const;
  // Points an import slot (by "dll!name", dll lower case) at fn.
  void set_import(const std::string& dll_name, const void* fn) const;
  uint64_t export_va(const std::string& name) const;
};

// The same bytes as another load of the module would hold them: every 8-byte-aligned value inside
// [from, from + bytes) moved to the same offset from `to` (a pointer into the exe image here, into a relocated
// module image there). For comparing exe-run state with a host whose module is loaded at another base.
inline void Rebase(void* data, size_t count, uint64_t from, uint64_t to, uint64_t bytes) {
  auto* p = static_cast<uint8_t*>(data);
  for (size_t i = 0; i + 8 <= count; i += 8) {
    uint64_t v;
    std::memcpy(&v, p + i, 8);
    if (v >= from && v - from < bytes) {
      v = v - from + to;
      std::memcpy(p + i, &v, 8);
    }
  }
}

}  // namespace ts
