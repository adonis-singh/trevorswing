// Oracle test of the tracker's swing carry and stick assist setters (port/tracker momentum.cpp SwingCarry 0xf30120,
// MomentumFromFall 0xf32690, MomentumPenalty 0xf2ed10, SetStickAssist 0xf33090, DefaultStickAssist 0xf330b0,
// StickAssistOn 0xf310d0;
// timers.cpp SetF3dc 0xf33500): the originals from Spider-Man2.exe on random trackers against the port. 0xf2ed10's
// momentum update 0xf359b0 (tracker_update's) is a stub that records its dt. HeroSwingConfig (0x107dd00) is a random buffer;
// the bonus caps 0xf2fe00 / 0xf30000 run as they are, over a fake component list (iterator 0x29be8a0 / 0x29be600,
// data 0x15969b0) whose floats +8 / +0xc the port's BonusSum adds the same way. The tracker's lock object
// ([[trk+0x48]+0x60]) records its add calls (vf10). Compares the tracker (0x780 bytes) byte for byte, the outputs
// and the adds (index, set) in order. Needs the game files.
// Usage: tracker_carry_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/tracker.h"
#include "msm2/tracker_timers.h"
#include "oracle.h"

using namespace msm2;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float value() {
    switch (next() % 7) {
      case 0: return 0.0f;
      case 1: return 1e-4f;
      case 2: return float(next() % 1000) * 1e-3f;
      case 3: return -float(next() % 4000) * 1e-3f;
      case 4: return std::nanf("");
      case 5: return float(next() % 2000) * 1e-2f;
      default: return float(next() % 100000) * 1e-3f;
    }
  }
};

constexpr int kMaxComps = 4;
struct Comps {
  alignas(16) uint8_t header[0x20];  // +0x18 u16 count
  alignas(16) float data[kMaxComps][4];
  int n = 0;
} g_comps;

struct Iter {
  const uint8_t* list;  // +0x00
  uint64_t pad;
  const float* cur;     // +0x10
  uint16_t idx;         // +0x18
};

MSABI void s_begin(void*, Iter* it, const void*) {
  it->list = g_comps.header;
  it->idx = 0;
  it->cur = g_comps.n ? g_comps.data[0] : nullptr;
}
MSABI void s_next(Iter* it) {
  it->idx++;
  it->cur = it->idx < g_comps.n ? g_comps.data[it->idx] : nullptr;
}
MSABI const void* s_data(const void* comp) { return comp; }

alignas(16) uint8_t g_cfg[0x1100];
MSABI const void* s_config(const void*) { return g_cfg; }

std::vector<uint32_t> g_exeAdds;
MSABI void s_add(void*, uint32_t index, uint32_t set, float) { g_exeAdds.push_back(index << 8 | set); }
MSABI void s_other(void*) { std::abort(); }

std::vector<float> g_updates;
MSABI void s_update(void*, float dt) { g_updates.push_back(dt); }

struct Host : tracker::TrackerHost, tracker::TimersHost {
  std::vector<uint32_t> adds;
  void FallModeTag(uint32_t) override { std::abort(); }
  void ReleaseEvent() override { std::abort(); }
  float BonusSum(uint32_t off) override {
    float s = 0.0f;
    for (int i = 0; i < g_comps.n; ++i) s += g_comps.data[i][off / 4];
    return s;
  }
  bool Bit802_5() override { std::abort(); }
  void LockAdd(uint32_t index) override { adds.push_back(index << 8 | 2); }
  void LockRelease(uint32_t) override { std::abort(); }
};

tracker::MomentumConfig Config() {
  tracker::MomentumConfig c;
  std::memcpy(&c, g_cfg + 0xc00, sizeof c);
  return c;
}
float CfgF(uint32_t off) {
  float v;
  std::memcpy(&v, g_cfg + off, 4);
  return v;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int cases = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"tracker_carry_oracle"};
  Rng r(1);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29be8a0, (const void*)&s_begin}, {0x29be600, (const void*)&s_next},
      {0x15969b0, (const void*)&s_data},  {0x107dd00, (const void*)&s_config},
      {0xf359b0, (const void*)&s_update},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  auto o_carry = o.fn<MSABI void (*)(void*, float*, float*, float*, bool)>(0xf30120);
  auto o_fromFall = o.fn<MSABI void (*)(void*)>(0xf32690);
  auto o_f3dc = o.fn<MSABI void (*)(void*, float)>(0xf33500);
  auto o_assist = o.fn<MSABI void (*)(void*, float, float)>(0xf33090);
  auto o_defaultAssist = o.fn<MSABI void (*)(void*)>(0xf330b0);
  auto o_penalty = o.fn<MSABI void (*)(void*, float, float, float, bool)>(0xf2ed10);
  auto o_assistOn = o.fn<MSABI bool (*)(const void*, bool)>(0xf310d0);

  void* vtable[16];
  for (void*& v : vtable) v = (void*)&s_other;
  vtable[0x50 / 8] = (void*)&s_add;
  void* lockObj[2] = {vtable, nullptr};
  alignas(16) uint8_t cache[0x100]{};
  const uint64_t lockAddr = reinterpret_cast<uint64_t>(lockObj);
  std::memcpy(cache + 0x60, &lockAddr, 8);
  const uint64_t cfgOwner = reinterpret_cast<uint64_t>(g_cfg);
  std::memcpy(cache + 0x80, &cfgOwner, 8);
  const uint64_t cacheAddr = reinterpret_cast<uint64_t>(cache);

  alignas(16) uint8_t orig[0x780];
  alignas(16) uint8_t port[0x780];
  int added = 0, raised = 0;
  for (int i = 0; i < cases; ++i) {
    for (size_t j = 0; j < sizeof orig; j += 8) {
      const uint64_t v = r.next();
      std::memcpy(orig + j, &v, 8);
    }
    std::memcpy(orig + 0x48, &cacheAddr, 8);
    for (uint32_t off : {0x310u, 0x314u, 0x318u, 0x334u, 0x338u, 0x33cu, 0x3dcu}) {
      const float v = r.value();
      std::memcpy(orig + off, &v, 4);
    }
    for (uint32_t off : {0xc00u, 0xc04u, 0xc08u, 0xc0cu, 0xf88u, 0xf8cu, 0x1098u}) {
      const float v = r.value();
      std::memcpy(g_cfg + off, &v, 4);
    }
    g_comps.n = int(r.next() % (kMaxComps + 1));
    const uint16_t n = uint16_t(g_comps.n);
    std::memcpy(g_comps.header + 0x18, &n, 2);
    for (auto& c : g_comps.data)
      for (float& v : c) v = r.chance(80) ? float(r.next() % 1000) * 1e-3f : r.value();
    std::memcpy(port, orig, sizeof orig);
    auto& t = *reinterpret_cast<tracker::Tracker*>(port);
    const tracker::MomentumConfig c = Config();
    Host h;
    g_exeAdds.clear();
    g_updates.clear();

    switch (i % 7) {
      case 0: {
        const bool full = r.chance(50);
        float a = 0, b = 0, rate = 0;
        o_carry(orig, &a, &b, &rate, full);
        const tracker::Carry p = tracker::SwingCarry(t, h, c, full);
        k.eq_f32(p.momentum, a, "SwingCarry momentum", i);
        k.eq_f32(p.fallMomentum, b, "SwingCarry fall momentum", i);
        k.eq_f32(p.rate, rate, "SwingCarry rate", i);
        break;
      }
      case 1: {
        const float before = t.momentum;
        o_fromFall(orig);
        tracker::MomentumFromFall(t, h, c, CfgF(0xf88), CfgF(0xf8c));
        raised += std::memcmp(&before, &t.momentum, 4) != 0;
        break;
      }
      case 2: {
        const float x = r.value();
        o_f3dc(orig, x);
        tracker::SetF3dc(port, h, x);
        break;
      }
      case 3: {
        const float a = r.value(), b = r.value();
        o_assist(orig, a, b);
        tracker::SetStickAssist(t, a, b);
        break;
      }
      case 5: {
        const float scale = r.value(), max = r.value(), min = r.value();
        const bool update = r.chance(50);
        o_penalty(orig, scale, max, min, update);
        tracker::MomentumPenalty(t, scale, max, min);
        k.eq_u32(uint32_t(g_updates.size()), update, "0xf359b0 calls", i);
        if (!g_updates.empty()) k.eq_f32(g_updates[0], 0.0f, "0xf359b0 dt", i);
        break;
      }
      case 6: {
        const bool second = r.chance(50);
        if (r.chance(70)) orig[0x770] &= ~0x18;
        port[0x770] = orig[0x770];
        k.eq_u32(tracker::StickAssistOn(t, second), o_assistOn(orig, second), "StickAssistOn", i);
        break;
      }
      default:
        o_defaultAssist(orig);
        tracker::DefaultStickAssist(t, CfgF(0x1098));
        break;
    }
    added += !h.adds.empty();
    k.eq_bytes({port, sizeof port}, {orig, sizeof orig}, "tracker", i);
    k.eq_u32(uint32_t(h.adds.size()), uint32_t(g_exeAdds.size()), "lock add count", i);
    for (size_t j = 0; j < h.adds.size() && j < g_exeAdds.size(); ++j)
      k.eq_u32(h.adds[j], g_exeAdds[j], "lock add (index << 8 | set)", i);
  }
  std::fprintf(stderr, "%d cases, %d with lock adds, %d MomentumFromFall raised the momentum\n", cases, added, raised);
  return k.report();
}
