#pragma once
#include <cstdint>

namespace msm2::settings { struct HashMap; struct Reader; struct Errors; }
namespace msm2::components {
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
}  // namespace msm2::components
