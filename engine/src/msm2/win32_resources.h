// PE resources as Wine's ntdll finds them (dlls/ntdll/resource.c): the program's image and GE-Proton's builtin DLL
// files (their resources: message tables, cursors, icons).
#pragma once
#include "win32.h"
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>

namespace tse {
// Bytes at an RVA and the resource directory's RVA (0: none).
struct ResourceImage {
    std::function<const uint8_t*(uint32_t)> at;
    uint32_t root=0;
};
constexpr uint32_t kStatusResourceDataNotFound=0xC0000089,kStatusResourceTypeNotFound=0xC000008A,
    kStatusResourceNameNotFound=0xC000008B,kStatusResourceLangNotFound=0xC0000204,kStatusMessageNotFound=0xC0000109;
// RtlNtStatusToDosError for the statuses above.
uint32_t ResourceDosError(uint32_t status);
template<class T> T ResourceAt(const ResourceImage& r,uint32_t rva) {T v;std::memcpy(&v,r.at(rva),sizeof v);return v;}
// LdrFindResource_U(level 3) by type and name ids with Wine's language list for `lang` (this user: thread locale
// 0x809, user 0x809, user neutral 0x9, system 0x809): the IMAGE_RESOURCE_DATA_ENTRY's RVA, or the failing status.
uint32_t FindResourceEntry(const ResourceImage&,uint16_t type,uint16_t name,uint16_t lang,uint32_t& dataEntry);
// The same with a string name (upper case, as FindResourceW passes it).
uint32_t FindResourceEntry(const ResourceImage&,uint16_t type,const std::u16string& name,uint16_t lang,uint32_t& dataEntry);
// GE-Proton's builtin DLL file (TSE_WINE_DLL_DIR/<dll>), read once.
const ResourceImage& WineDllResources(const std::string& dll);
// The program's mapped image.
ResourceImage ProgramResources(Win32Call&);
}  // namespace tse
