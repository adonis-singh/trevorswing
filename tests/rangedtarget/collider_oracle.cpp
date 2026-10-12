// Oracle test of port/rangedtarget/collider.cpp: the originals 0x10d4340 (HeroRangedTargetCollider::IssueDirectPath) and 0x10d6a70 (the test of a resolved direct check)
// from Spider-Man2.exe next to the port. One collider image (read only: the cached frame at +0x2b458 .. +0x2b54c, random per case), a random slot (0x568 bytes) and a
// random check record (0x20 bytes) per side. Coll_IssueSweep 0x2c00900, Coll_GetResult 0x2beea10, the hit's actor 0x2bf1720 and position 0x2bf1a40, the handle lookup
// 0x28a8970 and the actor position 0x378800 are logging stubs over the same fake answers. Compared: the check record, the slot (unchanged), the returned byte and the call
// logs (the sweep's manager, request, both points, radius, kind byte and name).
// 0x10d2f80 (the issue pass) for slots with request bits within 1 | 2 | 4 | 8 next to rt::IssueDirectPaths: two collider images kept identical, up to six slots of the frame per
// case (some with a handle that does not resolve, some actors without a transform), the hero's position and the rest of the cached frame random; the CollRequest's
// constructor 0x2bcdee0 writes its preset into the object so the sweep stub logs which request a sweep carries; 0x2bd6cd0 / 0x2bd6bc0 / 0x2bd6b90 (filter, actor, destructor)
// do nothing, 0x29bd7b0 answers the collider's own component and no second one; EngineAtan2 0x3126910 and 0x10d4340 run as the exe has them.
// Usage: rangedtarget_collider_oracle [cases] [seed]: a third of the cases each.
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

namespace {

constexpr uint32_t kSweepManagerGlobal = 0x9f57530, kSweepNameRva = 0x542d2c0;
enum Call : uint32_t { kSweep = 1, kResult, kHitActor, kHitPos, kActor, kPos };

alignas(32) uint8_t g_collider[0x2bbf0];
alignas(32) uint8_t g_pass[2][0x2bbf0];  // the issue pass's collider images
alignas(16) uint8_t g_component[0x800];
struct Side {
  alignas(16) uint8_t slot[0x568];
  alignas(16) uint8_t check[0x20];
  Log log;
} g_s[2];
struct World {
  uint64_t manager;
  uint32_t handleOut;       // the sweep's handle
  bool hasResult;
  int hitActor;             // -1 none, else an actor index
  int targetActor;          // -1: the slot's handle resolves to nothing
  alignas(16) uint8_t actor[3][0x40];
  alignas(16) float actorPos[3][4];
  alignas(16) float hitPos[4];
  alignas(16) uint8_t result[0x40];
  // the issue pass
  bool pass;                // the sweep's request is a CollRequest object (its preset is logged), handles go through actorOf
  int actorOf[16];          // handle -> actor index + 1 (0: does not resolve)
  bool hasTransform[3];
  alignas(32) uint8_t transform[3][0x40];
} g;

int ActorIndex(const void* a) {
  for (int i = 0; i < 3; ++i)
    if (a == g.actor[i]) return i;
  std::abort();
}

// ---- the original's callees (side 0)
MSABI uint32_t* s_sweep(uint64_t manager, uint32_t* out, uint64_t request, const float* from, const float* to, float radius, uint8_t kind, const char* name) {
  Log& l = g_s[0].log;
  if (g.pass) request = get<uint32_t>(reinterpret_cast<const uint8_t*>(request));
  l.put(uint32_t(kSweep)), l.put(manager), l.put(request), l.bytes(from, 12), l.bytes(to, 12), l.put(radius), l.put(kind);
  l.put(uint32_t(uint64_t(name) - ts::Oracle::get().exe.base));
  *out = g.handleOut;
  return out;
}
MSABI const uint8_t* s_result(const uint8_t* check) {
  if (check != g_s[0].check) std::abort();
  g_s[0].log.put(uint32_t(kResult)), g_s[0].log.put(get<uint32_t>(check));
  return g.hasResult ? g.result : nullptr;
}
MSABI const uint8_t* s_hitActor(const uint8_t* result, uint32_t hit) {
  if (result != g.result) std::abort();
  g_s[0].log.put(uint32_t(kHitActor)), g_s[0].log.put(hit);
  return g.hitActor < 0 ? nullptr : g.actor[g.hitActor];
}
MSABI const float* s_hitPos(const uint8_t* result, uint32_t hit) {
  if (result != g.result) std::abort();
  g_s[0].log.put(uint32_t(kHitPos)), g_s[0].log.put(hit);
  return g.hitPos;
}
MSABI const uint8_t* s_actor(const uint32_t* handle) {
  g_s[0].log.put(uint32_t(kActor)), g_s[0].log.put(*handle);
  if (g.pass) {
    const uint8_t* h = reinterpret_cast<const uint8_t*>(handle);
    if (h < g_pass[0] + 0x58 || h >= g_pass[0] + 0x2b458 || (h - g_pass[0] - 0x58) % 0x568 != 0xc) std::abort();
    const int i = g.actorOf[*handle & 15];
    return i ? g.actor[i - 1] : nullptr;
  }
  if (reinterpret_cast<const uint8_t*>(handle) != g_s[0].slot + 0xc) std::abort();
  return g.targetActor < 0 ? nullptr : g.actor[g.targetActor];
}
// The issue pass's engine objects.
MSABI uint8_t* s_component(const uint8_t* handle) { return handle == g_pass[0] + 0x50 ? g_component : nullptr; }
MSABI uint8_t* s_request(uint8_t* request, uint32_t preset) {
  put<uint32_t>(request, preset);
  return request;
}
MSABI void s_nothing() {}
MSABI const float* s_pos(const uint8_t* actor) {
  const int i = ActorIndex(actor);
  g_s[0].log.put(uint32_t(kPos)), g_s[0].log.put(uint32_t(i));
  return g.actorPos[i];
}

struct PortEngine : rt::Engine {
  Side& s = g_s[1];
  uint32_t IssueSweep(uint64_t request, const Vec3& from, const Vec3& to, float radius) override {
    s.log.put(uint32_t(kSweep)), s.log.put(g.manager), s.log.put(request), s.log.bytes(&from, 12), s.log.bytes(&to, 12), s.log.put(radius), s.log.put(uint8_t(2));
    s.log.put(kSweepNameRva);
    return g.handleOut;
  }
  uint64_t CollResult(const uint8_t* check) override {
    if (check != s.check) std::abort();
    s.log.put(uint32_t(kResult)), s.log.put(get<uint32_t>(check));
    return g.hasResult ? uint64_t(g.result) : 0;
  }
  uint64_t CollHitActor(uint64_t result, uint32_t hit) override {
    if (result != uint64_t(g.result)) std::abort();
    s.log.put(uint32_t(kHitActor)), s.log.put(hit);
    return g.hitActor < 0 ? 0 : uint64_t(g.actor[g.hitActor]);
  }
  Vec3 CollHitPosition(uint64_t result, uint32_t hit) override {
    if (result != uint64_t(g.result)) std::abort();
    s.log.put(uint32_t(kHitPos)), s.log.put(hit);
    return {g.hitPos[0], g.hitPos[1], g.hitPos[2]};
  }
  uint64_t ActorFromHandle(uint32_t handle) override {
    s.log.put(uint32_t(kActor)), s.log.put(handle);
    if (g.pass) {
      const int i = g.actorOf[handle & 15];
      return i ? uint64_t(g.actor[i - 1]) : 0;
    }
    return g.targetActor < 0 ? 0 : uint64_t(g.actor[g.targetActor]);
  }
  const uint8_t* ActorTransform(uint64_t actor) override { return get<const uint8_t*>(reinterpret_cast<const uint8_t*>(actor)); }
  const uint8_t* DefaultTransform() override { return reinterpret_cast<const uint8_t*>(ts::Oracle::get().exe.base + 0xa019980); }
  Vec3 ActorPosition(uint64_t actor) override {
    const int i = ActorIndex(reinterpret_cast<const void*>(actor));
    s.log.put(uint32_t(kPos)), s.log.put(uint32_t(i));
    return {g.actorPos[i][0], g.actorPos[i][1], g.actorPos[i][2]};
  }
};

template <class T> void Both(size_t off, T v) {
  put<T>(g_s[0].slot + off, v);
  put<T>(g_s[1].slot + off, v);
}
template <class T> void BothCheck(size_t off, T v) {
  put<T>(g_s[0].check + off, v);
  put<T>(g_s[1].check + off, v);
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x2c00900, (const void*)&s_sweep);
  o.exe.patch_jump(0x2beea10, (const void*)&s_result);
  o.exe.patch_jump(0x2bf1720, (const void*)&s_hitActor);
  o.exe.patch_jump(0x2bf1a40, (const void*)&s_hitPos);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x378800, (const void*)&s_pos);
  const auto issue = o.fn<MSABI void (*)(uint8_t*, uint64_t, uint8_t*, uint8_t*, uint32_t, float, float, float)>(0x10d4340);
  const auto resolve = o.fn<MSABI uint8_t (*)(uint8_t*, uint8_t*, uint8_t*)>(0x10d6a70);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_component);
  o.exe.patch_jump(0x2bcdee0, (const void*)&s_request);
  o.exe.patch_jump(0x2bd6cd0, (const void*)&s_nothing);
  o.exe.patch_jump(0x2bd6bc0, (const void*)&s_nothing);
  o.exe.patch_jump(0x2bd6b90, (const void*)&s_nothing);
  const auto pass = o.fn<MSABI void (*)(uint8_t*)>(0x10d2f80);
  for (size_t b = 0; b < sizeof g_pass[0]; b += 8) {
    const uint64_t v = r.next();
    put<uint64_t>(g_pass[0] + b, v), put<uint64_t>(g_pass[1] + b, v);
  }
  long passSlots = 0, passSweeps = 0, passCarried = 0;
  PortEngine engine;
  Tally t[3] = {{"IssueDirectPath 0x10d4340"}, {"direct check test 0x10d6a70"}, {"issue pass 0x10d2f80 (direct paths)"}};
  for (size_t b = 0; b < sizeof g_collider; b += 8) put<uint64_t>(g_collider + b, r.next());
  long leaned = 0, defaultRadius = 0, set = 0, beyond = 0, noResult = 0, onTarget = 0;
  for (long i = 0; i < n; ++i) {
    for (size_t b = 0; b < sizeof g_s[0].slot; b += 8) Both<uint64_t>(b, r.next());
    for (size_t b = 0; b < 0x20; b += 8) BothCheck<uint64_t>(b, r.next());
    g.manager = r.next();
    o.exe.ref<uint64_t>(kSweepManagerGlobal) = g.manager;
    g.handleOut = uint32_t(r.next());
    g_s[0].log.clear(), g_s[1].log.clear();
    const int which = int(i % 3);
    g.pass = which == 2;
    uint8_t want = 0, got = 0;
    if (which == 0) {
      // the cached frame: the swing collider's up axis and position, the camera's forward, the default radius and the flags
      for (size_t off : {0x2b4a8, 0x2b4ac, 0x2b4b0}) put<float>(g_collider + off, r.chance(80) ? r.f(-1.0f, 1.0f) : r.f(-50.0f, 50.0f, 20));
      for (size_t off : {0x2b4c8, 0x2b4cc, 0x2b4d0}) put<float>(g_collider + off, r.f(-200.0f, 200.0f));
      for (size_t off : {0x2b524, 0x2b528, 0x2b52c}) put<float>(g_collider + off, r.chance(85) ? r.f(-1.0f, 1.0f) : r.f(-1e-3f, 1e-3f, 30));
      put<float>(g_collider + 0x2b544, r.f(0.0f, 1.0f, 10));
      g_collider[0x2b548] = uint8_t(r.next());
      // the slot's target: near the hero's frame half of the time (the zero-length and short-path cases), else anywhere
      const bool close = r.chance(50);
      for (int k = 0; k < 3; ++k) {
        const float base = get<float>(g_collider + 0x2b4c8 + 4 * size_t(k));
        Both<float>(0x44 + 4 * size_t(k), r.chance(5) ? base : close ? base + r.f(-2.0f, 2.0f) : r.f(-200.0f, 200.0f));
      }
      Both<float>(0x54, r.chance(70) ? 1.0f : r.f(0.0f, 3.0f, 15));
      const float radius = r.chance(40) ? 0.0f : r.f(-0.5f, 1.5f, 10), startUp = r.chance(25) ? 0.0f : r.f(-1.0f, 3.0f, 10), endUp = r.chance(25) ? 0.0f : r.f(-1.0f, 3.0f, 10);
      const uint64_t request = r.next();
      const uint32_t flags = uint32_t(r.next());
      leaned += (g_collider[0x2b548] & 0x40) != 0;
      defaultRadius += !(radius > 0.0f);
      issue(g_collider, request, g_s[0].slot, g_s[0].check, flags, radius, startUp, endUp);
      rt::IssueDirectPath(g_collider, request, g_s[1].slot, g_s[1].check, radius, startUp, endUp, engine);
    } else if (which == 2) {
      const auto both = [&](size_t off, auto v) { put(g_pass[0] + off, v), put(g_pass[1] + off, v); };
      const uint32_t frame = uint32_t(r.next());
      both(0x2b54c, frame);
      for (size_t off = 0x2b458; off < 0x2b54c; off += 4) both(off, r.chance(90) ? r.f(-60.0f, 60.0f) : r.f(-1.0f, 1.0f, 40));
      for (size_t off : {0x2b4a8, 0x2b4ac, 0x2b4b0, 0x2b524, 0x2b528, 0x2b52c}) both(off, r.f(-1.0f, 1.0f));
      both(0x2b544, r.f(0.0f, 1.0f, 10));
      both(size_t(0x2b548), uint8_t(r.next()));
      for (int a = 0; a < 3; ++a) {
        g.hasTransform[a] = r.chance(85);
        for (int k = 0; k < 16; ++k) put<float>(g.transform[a] + 4 * k, r.f(-60.0f, 60.0f));
        // the target's position: level with the hero now and then (elevation 0), right above or below (no flat distance), else anywhere
        const int kind = int(r.u(8));
        for (int k = 0; k < 3; ++k) {
          const float hero = get<float>(g_pass[0] + 0x2b488 + 4 * size_t(k));
          if ((kind == 0 && k == 1) || (kind == 1 && k != 1) || kind == 2) put<float>(g.transform[a] + 0x30 + 4 * k, hero);
        }
        put64(g.actor[a], g.hasTransform[a] ? g.transform[a] : nullptr);
      }
      for (int& a : g.actorOf) a = r.chance(15) ? 0 : 1 + int(r.u(3));
      for (uint32_t k = 0; k < 0x80; ++k) both(0x58 + size_t(k) * 0x568, frame - 1 - r.u(4));  // no slot of this frame ..
      const int slots = int(r.u(7));
      for (int j = 0; j < slots; ++j) {  // .. but these
        const size_t slot = 0x58 + size_t(r.u(0x80)) * 0x568;
        both(slot, frame);
        both(slot + 4, uint32_t(r.u(16)));
        both(slot + 0xc, uint32_t(r.next()));
        both(slot + 0x54, r.chance(70) ? 1.0f : r.f(0.0f, 3.0f, 15));
      }
      pass(g_pass[0]);
      rt::IssueDirectPaths(g_pass[1], engine);
      long sweeps = 0;
      for (size_t at = 0; at + 4 <= g_s[0].log.v.size();) {  // the log's records: an actor lookup is 8 bytes, a sweep 4 + 8 + 8 + 12 + 12 + 4 + 1 + 4
        const bool sweep = get<uint32_t>(g_s[0].log.v.data() + at) == kSweep;
        sweeps += sweep;
        at += sweep ? 53 : 8;
      }
      passSlots += slots, passSweeps += sweeps, passCarried += slots > 1;
    } else {
      g.hasResult = r.chance(75);
      g.targetActor = r.chance(15) ? -1 : int(r.u(3));
      g.hitActor = r.chance(20) ? -1 : r.chance(40) && g.targetActor >= 0 ? g.targetActor : int(r.u(3));
      for (auto& a : g.actorPos)
        for (int k = 0; k < 3; ++k) a[k] = r.f(-100.0f, 100.0f);
      const int tgt = g.targetActor < 0 ? 0 : g.targetActor;
      const int kind = int(r.u(10));
      for (int k = 0; k < 3; ++k) {
        const float a = r.f(-100.0f, 100.0f), b = kind == 0 ? a : r.f(-100.0f, 100.0f);  // kind 0: a zero-length line
        BothCheck<float>(4 + 4 * size_t(k), a);
        BothCheck<float>(0x10 + 4 * size_t(k), b);
        g.hitPos[k] = kind == 1 ? g.actorPos[tgt][k] : r.f(-100.0f, 100.0f);  // kind 1: the hit at the target's position (a zero product)
      }
      if (kind == 2) {  // the hit off the target only across the line's zero components
        for (int k = 0; k < 3; ++k) {
          const bool flat = r.chance(60);
          if (flat) BothCheck<float>(0x10 + 4 * size_t(k), get<float>(g_s[0].check + 4 + 4 * size_t(k)));
          else g.hitPos[k] = g.actorPos[tgt][k];
        }
      }
      const uint8_t before = g_s[0].check[0x1d];
      want = resolve(g_collider, g_s[0].slot, g_s[0].check);
      got = uint8_t(rt::ResolveDirectCheck(g_s[1].slot, g_s[1].check, engine));
      noResult += !g.hasResult;
      onTarget += g.hasResult && g.hitActor == g.targetActor;
      beyond += want != 0;
      set += g_s[0].check[0x1d] == 1 && before != 1;
    }
    ++t[which].cases, t[which].checks += 4;
    const bool passBad = which == 2 && std::memcmp(g_pass[0], g_pass[1], sizeof g_pass[0]) != 0;
    const bool bad = std::memcmp(g_s[0].check, g_s[1].check, 0x20) != 0 || std::memcmp(g_s[0].slot, g_s[1].slot, sizeof g_s[0].slot) != 0 || want != got ||
                     g_s[0].log.v != g_s[1].log.v || passBad;
    if (bad) {
      ++t[which].bad;
      if (t[which].shown++ < 4) {
        std::fprintf(stderr, "%s case %ld: ret orig %u port %u, logs %zu / %zu bytes\n", t[which].name, i, want, got, g_s[0].log.v.size(), g_s[1].log.v.size());
        int budget = 6;
        DiffReport("check", g_s[0].check, g_s[1].check, 0x20, &budget);
        DiffReport("slot", g_s[0].slot, g_s[1].slot, sizeof g_s[0].slot, &budget);
        if (passBad) DiffReport("collider", g_pass[0], g_pass[1], sizeof g_pass[0], &budget);
        if (g_s[0].log.v.size() == g_s[1].log.v.size()) DiffReport("log", g_s[0].log.v.data(), g_s[1].log.v.data(), g_s[0].log.v.size(), &budget);
      }
      if (passBad) std::memcpy(g_pass[1], g_pass[0], sizeof g_pass[0]);
    }
  }
  t[0].report();
  t[1].report();
  t[2].report();
  std::printf("  issue pass: %ld slots of the frame, %ld sweeps, %ld cases with more than one slot\n", passSlots, passSweeps, passCarried);
  std::printf("  issue: %ld with the camera lean, %ld with the default radius; test: %ld without a result, %ld hits on the target, %ld beyond it, %ld result bytes set\n", leaned,
              defaultRadius, noResult, onTarget, beyond, set);
  return t[0].bad + t[1].bad + t[2].bad ? 1 : 0;
}
