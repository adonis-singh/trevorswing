// Maps Windows PE images (Spider-Man2.exe, Wine's builtin ucrtbase.dll) into this Linux process at their
// preferred base so their machine code can be called through ms_abi function pointers. Test-only: this is
// the oracle for per-function differential tests (docs/AGENT_BRIEF.md, "Pure leaf functions ...").
#pragma once
#include <cstdint>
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

}  // namespace ts
