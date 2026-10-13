// AnimRateWindowController against the exe: the update 0x3b6e00, the system's two passes 0x3b6d10 / 0x3b6bd0 over a
// list of controllers and the request 0x3b5da0. The component lookups, the instance registry, the graph's time and
// rate, the rate setter, the component list and the removal are stubs answering from one random context and logging
// in call order; 0x28a5370 (the sim step times the actor's time scale) runs as it is.
#include "msm2/anim_rate_window.h"
#include "msm2/math.h"
#include "oracle.h"
#include <bit>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace msm2;
using namespace msm2::anim;
#define MSABI __attribute__((ms_abi))
namespace {
struct Rng {
  uint64_t v = 0x6c1f93a7d20b5e41ull;
  uint64_t next() {
    v ^= v << 13;
    v ^= v >> 7;
    return v ^= v << 17;
  }
  // Times on a 1/120 s grid (so the thresholds are hit exactly), an offset of one float step now and then, specials.
  float time() {
    constexpr uint32_t special[] = {0, 0x80000000, 0x7f800000, 0xff800000, 0x7fc021ab, 0xf149f2ca, 0x7149f2ca, 0x38d1b717, 0xb8d1b717, 0x3d4ccccd};
    const uint64_t k = next() % 16;
    if (k == 0) return std::bit_cast<float>(special[next() % std::size(special)]);
    float x = float(int(next() % 200) - 20) * (1.0f / 120.0f);
    if (k == 1) x = std::nextafter(x, 10.0f);
    if (k == 2) x = std::nextafter(x, -10.0f);
    return x;
  }
  float rate() {
    constexpr float grid[] = {1.0f, 1.0f, 1.0f, 0.5f, 2.0f, 0.0f, -1.0f, 0.66f, 3.0f, 1.25f};
    return next() % 12 ? grid[next() % std::size(grid)] : time();
  }
};
struct Controller {
  uint8_t head[0x4c];
  RateWindows w;
};
static_assert(offsetof(Controller, w) + offsetof(RateWindows, hold) == 0x158);
struct Context {
  uint8_t actor[2][0xa0];
  uint8_t graph[2][0x100];
  uint8_t instance[2][0x408];
  Controller ctl[2];
  bool hasCtl[2], hasGraph[2], hasInstance[2], makes;
  float time[2], rateOf[2];
  int listed;
  bool paused;
  std::vector<uint32_t> log[2];
} c;
void val(int s, uint32_t v) { c.log[s].push_back(v); }
void valf(int s, float f) { c.log[s].push_back(std::bit_cast<uint32_t>(f)); }
int actorOf(const void* list) {
  for (int a = 0; a < 2; ++a)
    if (list == c.actor[a] + 0x58 || list == c.actor[a] + 0x80) return a;
  std::abort();
}
int graphOf(const void* g) {
  for (int a = 0; a < 2; ++a)
    if (g == c.graph[a]) return a;
  std::abort();
}
MSABI void* s_find(void* list, void* ci) {
  const int a = actorOf(list);
  switch (uint64_t(ci) - ts::Oracle::get().exe.base) {
    case 0xba9e3a0: return c.hasGraph[a] ? c.graph[a] : nullptr;
    case 0xad68900: return c.hasCtl[a] ? &c.ctl[a] : nullptr;
  }
  std::abort();
}
MSABI void* s_make(void* actor, void* ci, uint32_t z) {  // 0x28a42c0: the component made when the actor has none
  if (actor != c.actor[0] || uint64_t(ci) - ts::Oracle::get().exe.base != 0xad68900 || z) std::abort();
  val(1, 9);
  return c.makes ? &c.ctl[0] : nullptr;
}
MSABI uint32_t* s_handle(void* h, uint32_t* out, uint32_t z) {
  if (z) std::abort();
  for (int a = 0; a < 2; ++a)
    if (h == c.graph[a] + 0x70) return *out = uint32_t(a + 1), out;
  std::abort();
}
MSABI void* s_lookup(void* reg, uint32_t id) {
  if (uint64_t(reg) - ts::Oracle::get().exe.base != 0xba9da60 || id < 1 || id > 2) std::abort();
  return c.hasInstance[id - 1] ? c.instance[id - 1] : nullptr;
}
MSABI float s_time(void* g, uint32_t layer) {
  if (layer) std::abort();
  val(1, 3);
  return c.time[graphOf(g)];
}
MSABI float s_rateOf(void* g, uint32_t layer) {
  if (layer) std::abort();
  val(1, 4);
  return c.rateOf[graphOf(g)];
}
MSABI void s_setRate(void* g, float r, uint32_t layer) {
  if (layer) std::abort();
  val(1, 5);
  val(1, uint32_t(graphOf(g)));
  valf(1, r);
}
MSABI void s_remove(void* ctl, uint32_t z) {
  if (z) std::abort();
  val(1, 6);
  val(1, ctl == &c.ctl[0] ? 0u : ctl == &c.ctl[1] ? 1u : 9u);
}
MSABI bool s_paused() { return c.paused; }
struct ListEntry {
  uint64_t a, handle;
} list[2];
MSABI void s_list(void* reg, uint64_t* out, void* ci, uint32_t, uint32_t) {  // 0x2cf8190: the components of a class
  if (uint64_t(reg) - ts::Oracle::get().exe.base != 0xc0bd340 || uint64_t(ci) - ts::Oracle::get().exe.base != 0xad68900) std::abort();
  out[0] = uint64_t(list);
  out[1] = uint64_t(c.listed);
}
MSABI void* s_resolve(void* h) {  // 0x29bd7b0 of a list entry's handle
  for (int a = 0; a < 2; ++a)
    if (h == &list[a].handle) return &c.ctl[a];
  std::abort();
}
MSABI void s_listFree(void*) {}

struct Env final : RateWindowEnv {
  int a = 0;
  bool Instance(uint32_t* anim) override {
    if (!c.hasGraph[a] || !c.hasInstance[a]) return false;
    std::memcpy(anim, c.instance[a], 4);
    return true;
  }
  bool Frozen() override {
    uint32_t f;
    std::memcpy(&f, c.graph[a] + 0x48, 4);
    return (f >> 12) & 1;
  }
  float AnimTime() override {
    val(0, 3);
    return c.time[a];
  }
  float AnimRate() override {
    val(0, 4);
    return c.rateOf[a];
  }
  float ActorDt() override {
    float scale;
    std::memcpy(&scale, c.actor[a] + 0x90, 4);
    return float(sf(float(ts::Oracle::get().exe.ref<double>(0xc10e6e8))) * sf(scale));
  }
  void SetRate(float r) override {
    val(0, 5);
    val(0, uint32_t(a));
    valf(0, r);
  }
  void Remove() override {
    val(0, 6);
    val(0, uint32_t(a));
  }
};

void randomController(Rng& r, int a) {
  Controller& k = c.ctl[a];
  for (size_t i = 0; i < sizeof k; ++i) reinterpret_cast<uint8_t*>(&k)[i] = uint8_t(r.next());
  void* owner = c.actor[a];
  std::memcpy(k.head + 0x10, &owner, 8);
  k.w.anim = uint32_t(r.next() % 3);
  k.w.count = r.next() % 10 ? int32_t(r.next() % 9) : 0;
  for (RateWindow& w : k.w.window) {
    w.active = r.next() % 3 ? uint8_t(r.next() & 1) : uint8_t(r.next());
    w.from = r.time();
    w.to = r.next() % 4 ? std::bit_cast<float>(std::bit_cast<uint32_t>(w.from)) + float(r.next() % 60) * (1.0f / 120.0f) : r.time();
    w.duration = r.next() % 6 ? float(r.next() % 80) * (1.0f / 120.0f) : r.time();
    w.remaining = r.next() % 6 ? float(int(r.next() % 80) - 8) * (1.0f / 120.0f) : r.time();
    w.lastTime = r.time();
    w.rate = r.rate();
  }
  k.w.rate = r.rate();
  k.w.hold = r.next() % 3 ? uint8_t(r.next() & 1) : uint8_t(r.next());
}
void randomWorld(Rng& r) {
  ts::Oracle::get().exe.ref<double>(0xc10e6e8) = r.next() % 8 ? double(float(r.next() % 5) * (1.0f / 120.0f)) : double(r.time());
  for (int a = 0; a < 2; ++a) {
    for (uint8_t& b : c.actor[a]) b = uint8_t(r.next());
    const uint16_t lists = r.next() & 1;
    std::memcpy(c.actor[a] + 0x88, &lists, 2);
    const float scale = r.next() % 4 ? 1.0f : r.rate();
    std::memcpy(c.actor[a] + 0x90, &scale, 4);
    for (uint8_t& b : c.graph[a]) b = uint8_t(r.next());
    const uint32_t flags = r.next() % 4 ? uint32_t(r.next()) & ~0x1000u : uint32_t(r.next());
    std::memcpy(c.graph[a] + 0x48, &flags, 4);
    const uint32_t cls = uint32_t(r.next() % 3);
    std::memcpy(c.instance[a], &cls, 4);
    c.hasGraph[a] = r.next() % 12 != 0;
    c.hasInstance[a] = r.next() % 12 != 0;
    c.hasCtl[a] = true;
    c.time[a] = r.time();
    c.rateOf[a] = r.rate();
    randomController(r, a);
    // Most cases: the playing instance is the controller's anim and the clip stands in or next to a section.
    if (r.next() % 6) c.ctl[a].w.anim = cls;
    if (r.next() % 3 && c.ctl[a].w.count > 0) {
      const RateWindow& w = c.ctl[a].w.window[r.next() % size_t(c.ctl[a].w.count)];
      const uint64_t k = r.next() % 8;
      c.time[a] = k == 0 ? w.from : k == 1 ? w.to : k == 2 ? w.lastTime : k == 3 ? w.from - 0.5f * float(ts::Oracle::get().exe.ref<double>(0xc10e6e8)) * c.rateOf[a]
                                                                                 : w.from + float(r.next() % 40) * (1.0f / 120.0f);
    }
  }
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  auto& o = ts::Oracle::get();
  o.exe.patch_jump(0x29bd860, reinterpret_cast<const void*>(&s_find));
  o.exe.patch_jump(0x29bea20, reinterpret_cast<const void*>(&s_find));
  o.exe.patch_jump(0x28a42c0, reinterpret_cast<const void*>(&s_make));
  o.exe.patch_jump(0x28d2480, reinterpret_cast<const void*>(&s_handle));
  o.exe.patch_jump(0x28b6720, reinterpret_cast<const void*>(&s_lookup));
  o.exe.patch_jump(0x28cc750, reinterpret_cast<const void*>(&s_time));
  o.exe.patch_jump(0x28cc700, reinterpret_cast<const void*>(&s_rateOf));
  o.exe.patch_jump(0x28ce590, reinterpret_cast<const void*>(&s_setRate));
  o.exe.patch_jump(0x29ba570, reinterpret_cast<const void*>(&s_remove));
  o.exe.patch_jump(0x2dad160, reinterpret_cast<const void*>(&s_paused));
  o.exe.patch_jump(0x2cf8190, reinterpret_cast<const void*>(&s_list));
  o.exe.patch_jump(0x29bd7b0, reinterpret_cast<const void*>(&s_resolve));
  o.exe.patch_jump(0x29be240, reinterpret_cast<const void*>(&s_listFree));
  const auto update = o.fn<MSABI void (*)(void*, float)>(0x3b6e00);
  const auto systemUpdate = o.fn<MSABI void (*)()>(0x3b6d10);
  const auto systemApply = o.fn<MSABI void (*)()>(0x3b6bd0);
  const auto request = o.fn<MSABI void* (*)(void*, const uint8_t*)>(0x3b5da0);
  // After difftest's two arguments: one of update / system / request alone, and the cases of each.
  const std::string only = argc > 3 ? argv[3] : "";
  const uint64_t cases = argc > 4 ? std::strtoull(argv[4], nullptr, 10) : 1000000;
  ts::Checker check{"anim_rate_window_oracle"};
  Env e;
  const auto compare = [&](const Controller want[2], uint64_t i, const char* what) {
    check.eq_bytes({reinterpret_cast<const uint8_t*>(&c.ctl[0].w), 2 * sizeof(Controller) - offsetof(Controller, w)},
                   {reinterpret_cast<const uint8_t*>(&want[0].w), 2 * sizeof(Controller) - offsetof(Controller, w)}, what, i);
    check.eq_bytes({reinterpret_cast<const uint8_t*>(c.log[0].data()), c.log[0].size() * 4}, {reinterpret_cast<const uint8_t*>(c.log[1].data()), c.log[1].size() * 4}, "calls", i);
  };
  const auto begin = [&] {
    c.log[0].clear();
    c.log[1].clear();
  };
  if (only.empty() || only == "update") {
    Rng r;
    uint64_t rates = 0, removed = 0, inside = 0, entered = 0;
    for (uint64_t i = 0; i < cases && check.failed < 20; ++i) {
      randomWorld(r);
      c.hasGraph[0] = true;  // the update reads the component without a test
      const float dt = r.next() % 8 ? float(r.next() % 5) * (1.0f / 120.0f) : r.time();
      Controller before[2], want[2];
      std::memcpy(before, c.ctl, sizeof before);
      begin();
      update(&c.ctl[0], dt);
      std::memcpy(want, c.ctl, sizeof want);
      std::memcpy(c.ctl, before, sizeof before);
      e.a = 0;
      RateWindowUpdate(c.ctl[0].w, dt, e);
      compare(want, i, "update");
      removed += !c.log[0].empty() && c.log[0][0] == 6;
      for (int k = 0; k < c.ctl[0].w.count && k < 8; ++k) {
        inside += c.ctl[0].w.window[k].active == 1 && before[0].w.window[k].active != 0;
        entered += c.ctl[0].w.window[k].active == 1 && before[0].w.window[k].active == 0;
        rates += std::memcmp(&c.ctl[0].w.window[k].rate, &before[0].w.window[k].rate, 4) != 0;
      }
    }
    std::printf("update 0x3b6e00: %llu cases; removed %llu, sections entered %llu, continued %llu, rates written %llu\n", (unsigned long long)cases, (unsigned long long)removed,
                (unsigned long long)entered, (unsigned long long)inside, (unsigned long long)rates);
  }
  if (only.empty() || only == "system") {
    Rng r;
    r.v ^= 0x51d3;
    uint64_t sets = 0;
    for (uint64_t i = 0; i < cases && check.failed < 20; ++i) {
      randomWorld(r);
      c.listed = int(r.next() % 3);
      c.paused = r.next() % 10 == 0;
      const bool second = r.next() & 1;  // which pass
      if (!second) c.hasGraph[0] = c.hasGraph[1] = true;
      Controller before[2], want[2];
      std::memcpy(before, c.ctl, sizeof before);
      begin();
      (second ? systemApply : systemUpdate)();
      std::memcpy(want, c.ctl, sizeof want);
      std::memcpy(c.ctl, before, sizeof before);
      if (!c.paused)
        for (e.a = 0; e.a < c.listed; ++e.a) {
          if (second) RateWindowApply(c.ctl[e.a].w, e);
          else RateWindowUpdate(c.ctl[e.a].w, e.ActorDt(), e);
        }
      compare(want, i, second ? "second pass" : "system update");
      for (uint32_t v : c.log[0]) sets += v == 5;
    }
    std::printf("system 0x3b6d10 / 0x3b6bd0: %llu cases; rate setter calls about %llu\n", (unsigned long long)cases, (unsigned long long)sets);
  }
  if (only.empty() || only == "request") {
    Rng r;
    r.v ^= 0x7a2c;
    uint64_t made = 0, none = 0;
    for (uint64_t i = 0; i < cases && check.failed < 20; ++i) {
      randomWorld(r);
      c.hasCtl[0] = r.next() % 3 != 0;
      c.hasGraph[0] = true;
      c.makes = r.next() % 4 != 0;
      Controller reqSource;
      {
        Controller keep = c.ctl[1];
        randomController(r, 1);
        reqSource = c.ctl[1];
        c.ctl[1] = keep;
      }
      if (r.next() % 6) std::memcpy(&reqSource.w.anim, c.instance[0], 4);
      const bool null = r.next() % 20 == 0;
      Controller before[2], want[2];
      std::memcpy(before, c.ctl, sizeof before);
      begin();
      void* got = request(null ? nullptr : c.actor[0], reinterpret_cast<const uint8_t*>(&reqSource.w));
      std::memcpy(want, c.ctl, sizeof want);
      std::memcpy(c.ctl, before, sizeof before);
      void* mine = nullptr;
      if (!null) {
        if (!c.hasCtl[0]) val(0, 9);
        if (c.hasCtl[0] || c.makes) {
          e.a = 0;
          RateWindowSet(c.ctl[0].w, reinterpret_cast<const uint8_t*>(&reqSource.w), e);
          mine = &c.ctl[0];
        }
      }
      check.eq_u32(mine == got, 1, "request's controller", i);
      compare(want, i, "request");
      made += !null && !c.hasCtl[0] && c.makes;
      none += mine == nullptr;
    }
    std::printf("request 0x3b5da0: %llu cases; controller made %llu, none %llu\n", (unsigned long long)cases, (unsigned long long)made, (unsigned long long)none);
  }
  return check.report();
}
