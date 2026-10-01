// Minimal PE32+ loader for oracle tests: maps an image at its preferred base on Linux so its code can be
// called through __attribute__((ms_abi)) function pointers.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>

namespace pe {

struct Image {
  std::string path;
  uint64_t base = 0, size = 0;
  std::map<std::string, uint64_t> exports;  // name -> VA
  uint64_t va(uint64_t rva) const { return base + rva; }
  uint64_t export_va(const std::string& name) const;  // aborts if missing
};

// Maps sections at base (MAP_FIXED_NOREPLACE, RWX; 0 = the preferred ImageBase), applying the base relocations
// when it differs. Aborts on failure.
Image map(const std::string& path, uint64_t base = 0);

// Fills the import address table. resolve(dll_lowercase, name) returns a VA or 0; unresolved imports get
// a stub that, when called, passes "dll!name" to on_unresolved if it is set (which must not return), otherwise
// prints the import name and aborts.
void bind_imports(Image& img, const std::function<uint64_t(const std::string&, const std::string&)>& resolve);
extern void (*on_unresolved)(const char* import);

}  // namespace pe
