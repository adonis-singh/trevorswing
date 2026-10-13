#include "defaults_run.h"

namespace rtest {
namespace {
alignas(64) uint8_t g_buf[0x2000];
alignas(16) uint8_t g_alloc[0x100];
MSABI void* s_allocator() { return g_alloc; }
MSABI void s_clearName(void* record, void*) { std::memset(record, 0, 16); }
MSABI void s_setName(void* record, ...) { std::memset(record, 0, 16); }

int Width(rcfg::Kind k) { return k == rcfg::kBool ? 1 : 4; }
bool IsScalar(rcfg::Kind k) { return k == rcfg::kFloat || k == rcfg::kBool || k == rcfg::kU32 || k == rcfg::kFlags; }

// Writes every nested struct's vtable (the constructors do this) so the defaults function can call its children.
void SetVtables(int t, size_t base) {
  const rcfg::StructDesc& s = rcfg::kSelectionStructs[t];
  for (int i = s.first; i < s.last; ++i) {
    const rcfg::FieldDesc& f = rcfg::kSelectionFields[i];
    if (f.kind != rcfg::kStruct || f.count == 0) continue;
    const rcfg::StructDesc& sub = rcfg::kSelectionStructs[f.sub];
    for (int k = 0; k < std::max<int>(f.count, 1); ++k) {
      const size_t at = base + f.offset + size_t(k) * sub.size;
      put<uint64_t>(g_buf + at, ts::Oracle::get().exe.base + kTypeRvas[f.sub].vtable);
      SetVtables(f.sub, at);
    }
  }
}
void Leaves(int t, size_t base, std::vector<rcfg::DefaultWord>* out) {
  const rcfg::StructDesc& s = rcfg::kSelectionStructs[t];
  for (int i = s.first; i < s.last; ++i) {
    const rcfg::FieldDesc& f = rcfg::kSelectionFields[i];
    if (IsScalar(f.kind)) {
      for (int k = 0; k < std::max<int>(f.count, 1); ++k) {
        const size_t at = base + f.offset + size_t(k) * Width(f.kind);
        uint32_t v = 0;
        std::memcpy(&v, g_buf + at, Width(f.kind));
        out->push_back({uint8_t(t), uint8_t(Width(f.kind)), uint16_t(at), v});
      }
    } else if (f.kind == rcfg::kStruct && f.count != 0) {
      const rcfg::StructDesc& sub = rcfg::kSelectionStructs[f.sub];
      for (int k = 0; k < f.count; ++k) Leaves(f.sub, base + f.offset + size_t(k) * sub.size, out);
    }
  }
}
}  // namespace

DefaultsRunner::DefaultsRunner() {
  ts::set_game_mxcsr();
  auto& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  o.exe.patch_jump(0x30a47d0, (const void*)&s_allocator);
  o.exe.patch_jump(0x30c9170, (const void*)&s_clearName);
  o.exe.patch_jump(0x30c9440, (const void*)&s_setName);
}

std::vector<rcfg::DefaultWord> DefaultsRunner::Defaults(int t) {
  auto& o = ts::Oracle::get();
  std::memset(g_buf, 0, sizeof g_buf);
  put<uint64_t>(g_buf, o.exe.base + kTypeRvas[t].vtable);
  SetVtables(t, 0);
  o.fn<MSABI void (*)(void*)>(kTypeRvas[t].defaults)(g_buf);
  std::vector<rcfg::DefaultWord> out;
  Leaves(t, 0, &out);
  return out;
}
}  // namespace rtest
