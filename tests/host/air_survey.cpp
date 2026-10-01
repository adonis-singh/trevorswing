// Survey of the engine answers MSM2 gives the air motion vf41 0x12eb300 on the test set, per driver class and
// jump type: for every engine callee (the ported driver virtuals are walked through), the distinct result
// signatures (rax, xmm0, post dumps) and their counts. Picks the host's answers (gta/plugin msm2host airmotion).
#include <cmath>
#include <cstdio>
#include <tuple>
#include <map>
#include <set>
#include <string>

#include "../state/tree.h"

namespace {

const std::map<uint32_t, const char*> kClasses = {{0x5446e00, "Jump"},        {0x5454e08, "Fall"},
                                                  {0x5462ca8, "SwingJump"},   {0x5455e50, "JumpDismount"},
                                                  {0x5457808, "JumpOverLedge"}, {0x546db90, "WallRunTopCrest"}};
const std::set<std::string> kDriverFns = {
    "JumpLocal_vf49", "FallLocal_vf49", "JumpLocal_vf40", "JumpLocal_vf24", "JumpLocal_vf22", "JumpLocal_vf46",
    "JumpLocal_vf52", "JumpLocal_vf53", "JumpLocal_vf56", "FallLocal_vf56", "FallLocal_vf70", "JumpLocal_vf57",
    "JumpLocal_vf58", "JumpLocal_vf48", "JumpLocal_vf60", "FallLocal_vf60", "JumpLocal_vf61", "JumpLocal_vf62",
    "fn_12efda0"};

std::string hex(std::span<const uint8_t> d, size_t n) {
  std::string s;
  char b[4];
  for (size_t i = 0; i < d.size() && i < n; i++) {
    std::snprintf(b, sizeof b, "%02x", d[i]);
    s += b;
  }
  return s;
}

std::string signature(const st::Node* k) {
  std::string s;
  if (!k->post) return "(no post)";
  for (auto& def : k->hook->dumps) {
    if (def.phase != 1) continue;
    auto d = k->dump(1, def.label);
    if (def.kind == 1) {
      const ts::Regs& r = k->post_regs();
      char b[64];
      std::snprintf(b, sizeof b, "rax=%llx x0=%g ", (unsigned long long)(r.rax & 0xffffffff), r.xmm_f(0));
      s += b;
    } else {
      s += def.label + "=" + (d ? hex(*d, 24) : "?") + " ";
    }
  }
  return s;
}

using Stats = std::map<std::string, std::map<std::string, int>>;

// In/out vectors: (callee, pre label, post label). Changed count and largest component change.
const std::tuple<const char*, const char*, const char*> kInOut[] = {
    {"fn_f31190", "dir", "dir"}, {"fn_f31190", "mag", "mag"}, {"fn_f31e30", "fac", "fac"},
    {"fn_f14c70", "res", "res"}, {"swing_platvel", "v", "out"}, {"swing_platdisp", "d", "out"},
    {"swing_stickovr", "dir", "dir"}};
struct Delta {
  int n = 0, changed = 0;
  float maxd = 0;
};
using Deltas = std::map<std::string, Delta>;

void walk(const st::Node* n, Stats& out, Deltas& dl) {
  for (const st::Node* k : n->kids) {
    if (kDriverFns.count(k->name())) {
      walk(k, out, dl);
      continue;
    }
    out[k->name()][signature(k)]++;
    if (k->name() == "swing_platvel" && k->post) {
      Delta& d = dl["swing_platvel out != 0"];
      d.n++;
      auto y = k->post_dump("out");
      bool nz = false;
      for (size_t i = 0; i < 12; i += 4) {
        float v = st::load<float>(y, i);
        nz |= v != 0.0f;
        d.maxd = std::max(d.maxd, std::fabs(v));
      }
      d.changed += nz;
    }
    for (auto& [fn, a, b] : kInOut) {
      if (k->name() != fn || !k->post) continue;
      auto x = k->dump(0, a);
      auto y = k->dump(1, b);
      if (!x || !y) continue;
      Delta& d = dl[std::string(fn) + " " + a];
      d.n++;
      bool ch = false;
      for (size_t i = 0; i + 4 <= x->size() && i + 4 <= y->size() && i < 12; i += 4) {
        float u = st::load<float>(*x, i), v = st::load<float>(*y, i);
        if (std::memcmp(x->data() + i, y->data() + i, 4)) ch = true;
        d.maxd = std::max(d.maxd, std::fabs(u - v));
      }
      d.changed += ch;
    }
  }
}

}  // namespace

// air_survey <recordings> <testset> [hook]: default hook JumpLocal_vf41; any hook whose pre dump "drv" is a
// HeroStateJumpLocal-family driver works (HeroStateJumpLocal_Motion, _Update, _OnEnter, FallLocal_BatchA, ...).
int main(int argc, char** argv) {
  if (argc != 3 && argc != 4) return 2;
  const std::string hook = argc == 4 ? argv[3] : "JumpLocal_vf41";
  std::map<std::string, Stats> per;
  std::map<std::string, Deltas> deltas;
  std::map<std::string, int> count;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    st::Tree tree(rec);
    for (const st::Node* c : tree.calls(hook)) {
      auto drv = c->pre_dump("drv");
      uint32_t vt = (uint32_t)(st::load<uint64_t>(drv) - rec.image_base);
      auto it = kClasses.find(vt);
      char key[64];
      std::snprintf(key, sizeof key, "%s type %#x", it == kClasses.end() ? "?" : it->second, st::load<uint32_t>(drv, 0x354));
      count[key]++;
      walk(c, per[key], deltas[key]);
    }
  }
  for (auto& [cls, stats] : per) {
    std::printf("== %s: %d %s calls\n", cls.c_str(), count[cls], hook.c_str());
    for (auto& [fn, d] : deltas[cls])
      std::printf("  in/out %-22s %6d calls, %6d changed, max component change %g\n", fn.c_str(), d.n, d.changed, d.maxd);
    for (auto& [fn, sigs] : stats) {
      int total = 0;
      for (auto& [s, n] : sigs) total += n;
      std::printf("  %-24s %6d calls, %zu distinct\n", fn.c_str(), total, sigs.size());
      std::multimap<int, std::string, std::greater<int>> top;
      for (auto& [s, n] : sigs) top.insert({n, s});
      int shown = 0;
      for (auto& [n, s] : top) {
        if (shown++ == 3) break;
        std::printf("      %6d  %s\n", n, s.substr(0, 160).c_str());
      }
    }
  }
}
