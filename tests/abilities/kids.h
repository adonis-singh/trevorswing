// Replay helper for the ability difftests: the direct hooked callees of one recorded call, restricted to the
// names the port models, consumed strictly in recorded order.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "../state/tree.h"
#include "msm2/math.h"

namespace ab {

struct Kids {
  std::vector<const st::Node*> list;
  size_t cur = 0;
  ts::Checker& chk;
  uint64_t frame;
  bool desync = false;
  Kids(const st::Node& c, const std::set<std::string>& names, ts::Checker& chk) : chk(chk), frame(c.frame) {
    for (auto* k : c.kids)
      if (names.count(k->name())) list.push_back(k);
  }
  const st::Node* take(const char* name) {
    if (desync) return nullptr;
    if (cur >= list.size() || list[cur]->name() != name) {
      std::string what = std::string("port calls ") + name + ", recording has " +
                         (cur < list.size() ? list[cur]->name() : std::string("no more calls"));
      chk.eq_u32(1, 0, what.c_str(), frame);
      desync = true;
      return nullptr;
    }
    return list[cur++];
  }
  void done() {
    if (!desync) chk.eq_u32((uint32_t)(list.size() - cur), 0, "unconsumed recorded calls", frame);
  }
  void f32(const st::Node* k, float got, float want, const char* what) {
    chk.eq_f32(got, want, (k->name() + " " + what).c_str(), frame);
  }
  void u32(const st::Node* k, uint32_t got, uint32_t want, const char* what) {
    chk.eq_u32(got, want, (k->name() + " " + what).c_str(), frame);
  }
  void v3(const st::Node* k, const msm2::Vec3& got, std::span<const uint8_t> want, const char* what) {
    chk.eq_bytes({(const uint8_t*)&got, 12}, want.subspan(0, 12), (k->name() + " " + what).c_str(), frame);
  }
  bool al(const char* name) {
    auto* c = take(name);
    return c && (c->post_regs().rax & 0xff);
  }
};

// Component lookup 0x29bd860 on a 16-slot window of the actor's 1024-slot table starting at the ClassInfo's
// home slot ((ClassInfo >> 4) & 1023).
inline bool component_in_window(std::span<const uint8_t> w, uint64_t classinfo) {
  for (uint32_t i = 0; i < 16; i++) {
    const uint64_t key = st::load<uint64_t>(w, i * 16u);
    if (key == classinfo) return st::load<uint64_t>(w, i * 16u + 8) != 0;
    if (key == 0) return false;
  }
  std::fprintf(stderr, "component probe ran past the dumped window\n");
  std::abort();
}

}  // namespace ab
