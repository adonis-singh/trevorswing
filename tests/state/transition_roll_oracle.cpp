// HeroTransitionManager vf25 0x11048d0 (TransitionRoll) from the exe against the port: random TM fields, flags, press,
// volume targets, dodge types and slot answers; compares the result, the ordered call log and TM +0xb64. The roll
// request from 0x1086c10 on is one boundary (Roll), answered false.
#include <bit>
#include <cstdio>
#include <cstring>
#include <vector>

#include "msm2/state_transition_jump.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))

namespace {
uint64_t rng = 0x70110a7e5eedull;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
bool chance(int pct) { return int(next() % 100) < pct; }
uint32_t fb(float f) { return std::bit_cast<uint32_t>(f); }

alignas(16) uint8_t tmb[0xc00];
void* tmvt[0x120];
alignas(16) uint8_t cache[0x300];
uint8_t mgr, targeting, buttons;
struct Sm { void** vt; uint8_t pad[0xe40]; } sm;
void* smvt[0x20];
alignas(16) uint8_t targetObj[0x40];
alignas(16) uint8_t entry[0x100];
alignas(16) uint8_t pos[16];

struct Case {
  bool parry, pressed, queued, tm7a0, tm110, jumpOver[2], spline, jump, wall;
  uint64_t handle[2];
  bool live[2];
  int32_t type;
} k;
std::vector<uint32_t> calls[2];
int side, volumeCalls, resolveCalls;
bool inRoll;  // past 0x1086c10: the roll request's own lookups are the boundary's
void add(std::initializer_list<uint32_t> w) { calls[side].insert(calls[side].end(), w); }

// ---- exe side
MSABI bool n_parry(void* t) { if (t != tmb) std::abort(); add({1}); return k.parry; }
MSABI bool n_pressed(void* b, uint32_t id, float w, uint64_t a, uint64_t c) {
  if (b != &buttons || id != 0x5f911068 || (a & 0xff) || (c & 0xff)) std::abort();
  add({2, fb(w)}); return k.pressed;
}
MSABI bool n_queued(void* t) { if (t != tmb) std::abort(); add({3}); return k.queued; }
MSABI bool n_7a0(void* t, uint64_t a, const float* z) { if (t != tmb || (a & 0xff) || z[0] || z[1] || z[2]) std::abort(); add({4}); return k.tm7a0; }
MSABI bool n_110(void* t) { if (t != tmb) std::abort(); add({5}); return k.tm110; }
MSABI void* n_volume(void* tg, uint64_t* h, const float* z, uint64_t stick) {
  if (tg != &targeting || z[0] || z[1] || z[2]) std::abort();
  add({6, uint32_t(stick & 0xff)}); *h = k.handle[0]; return h;
}
MSABI void* n_volume2(void* tg, uint64_t* h, const float* z, uint64_t stick) {
  if (tg != &targeting || z[0] || z[1] || z[2]) std::abort();
  add({7, uint32_t(stick & 0xff)}); *h = k.handle[1]; return h;
}
MSABI void* n_resolve(const uint64_t* h) {
  if (inRoll) return nullptr;
  add({8, uint32_t(*h), uint32_t(*h >> 32)});
  const bool live = *h == k.handle[0] ? k.live[0] : *h == k.handle[1] ? k.live[1] : false;
  return live && *h ? targetObj : nullptr;
}
MSABI int32_t n_type(void* m, uint64_t kind, const void* data, float stick, uint64_t bit10) {
  if (m != &mgr || (kind & 0xff) || data || (bit10 & 0xff)) std::abort();
  add({9, fb(stick)}); return k.type;
}
MSABI bool n_over(void* t, const void* target, uint64_t over, uint32_t flags) {
  if (t != tmb || target != targetObj) std::abort(); add({10, uint32_t(over & 0xff), flags}); return k.jumpOver[over & 1];
}
MSABI bool n_spline(void* t, uint64_t a, uint64_t b, uint64_t c, uint64_t d, float m) {
  if (t != tmb || (a & 0xff) || b || (c & 0xffffffff) || d || m != -1.0f) std::abort(); add({11}); return k.spline;
}
MSABI bool n_jump(void* t, float w, const Vec3* dir, uint64_t kind, uint32_t flags, const void* data, const void* ent,
                  float minT, int32_t type) {
  if (t != tmb || (kind & 0xff) || data || ent || minT != -1.0f || type != -1) std::abort();
  add({12, fb(w), dir ? fb(dir->x) : 0xdead, flags}); return k.jump;
}
MSABI bool n_wall(void* t, uint32_t flags) { if (t != tmb) std::abort(); add({13, flags}); return k.wall; }
MSABI void* n_rollcfg(void* m) { if (m != &mgr) std::abort(); add({14}); inRoll = true; return entry; }
MSABI int32_t n_kind(void*, const void*, const void*) { return 0; }
MSABI void* n_entry(void*, int32_t) { return entry; }
MSABI float* n_hint(void*, float* out) { out[0] = out[1] = out[2] = 0.0f; return out; }
MSABI Vec3* n_dir(void*, Vec3* out, const Vec3* d) { *out = *d; return out; }
MSABI void* n_pos(void*) { return pos; }
MSABI void n_reqctor(void*) {}
MSABI void n_reqfill(void*, const void*, const void*) {}
MSABI bool n_request(void*, const void*, const void*) { return false; }

// ---- port side
struct Env final : TransitionRollEnv {
  bool Parry() override { add({1}); return k.parry; }
  bool Pressed(float w) override { add({2, fb(w)}); return k.pressed; }
  bool InputQueued() override { add({3}); return k.queued; }
  bool Tm7a0() override { add({4}); return k.tm7a0; }
  bool Tm110() override { add({5}); return k.tm110; }
  uint64_t VolumeTarget(bool stick) override { add({6, stick}); return k.handle[0]; }
  uint64_t VolumeTarget2(bool stick) override { add({7, stick}); return k.handle[1]; }
  const void* Resolve(uint64_t h) override {
    add({8, uint32_t(h), uint32_t(h >> 32)});
    const bool live = h == k.handle[0] ? k.live[0] : h == k.handle[1] ? k.live[1] : false;
    return live && h ? targetObj : nullptr;
  }
  int32_t DodgeType(float stick) override { add({9, fb(stick)}); return k.type; }
  bool JumpOver(const void*, bool over, uint32_t flags) override { add({10, over, flags}); return k.jumpOver[over]; }
  bool SplineDodge() override { add({11}); return k.spline; }
  bool TransitionJump(float w, const Vec3* dir, uint32_t flags) override {
    add({12, fb(w), dir ? fb(dir->x) : 0xdead, flags}); return k.jump;
  }
  bool DodgeToWall(uint32_t flags) override { add({13, flags}); return k.wall; }
  bool Roll(const void*, uint64_t, uint32_t) override { add({14}); return false; }
} env;
}  // namespace

int main() {
  ts::set_game_mxcsr();
  auto& o = ts::Oracle::get();
  o.exe.patch_jump(0x1056720, reinterpret_cast<const void*>(n_pressed));
  o.exe.patch_jump(0x11382a0, reinterpret_cast<const void*>(n_queued));
  o.exe.patch_jump(0xfaede0, reinterpret_cast<const void*>(n_volume));
  o.exe.patch_jump(0xfaf1c0, reinterpret_cast<const void*>(n_volume2));
  o.exe.patch_jump(0x28a8970, reinterpret_cast<const void*>(n_resolve));
  o.exe.patch_jump(0x1087060, reinterpret_cast<const void*>(n_type));
  o.exe.patch_jump(0x1086c10, reinterpret_cast<const void*>(n_rollcfg));
  o.exe.patch_jump(0x10865b0, reinterpret_cast<const void*>(n_kind));
  o.exe.patch_jump(0x1086f00, reinterpret_cast<const void*>(n_entry));
  o.exe.patch_jump(0x1087220, reinterpret_cast<const void*>(n_hint));
  o.exe.patch_jump(0x1085810, reinterpret_cast<const void*>(n_dir));
  o.exe.patch_jump(0x378800, reinterpret_cast<const void*>(n_pos));
  o.exe.patch_jump(0x12fb200, reinterpret_cast<const void*>(n_reqctor));
  o.exe.patch_jump(0x12fbb50, reinterpret_cast<const void*>(n_reqfill));
  tmvt[0xc0 / 8] = reinterpret_cast<void*>(n_parry);
  tmvt[0x7a0 / 8] = reinterpret_cast<void*>(n_7a0);
  tmvt[0x110 / 8] = reinterpret_cast<void*>(n_110);
  tmvt[0xf0 / 8] = reinterpret_cast<void*>(n_over);
  tmvt[0xe8 / 8] = reinterpret_cast<void*>(n_spline);
  tmvt[0xe0 / 8] = reinterpret_cast<void*>(n_jump);
  tmvt[0xd8 / 8] = reinterpret_cast<void*>(n_wall);
  smvt[0x50 / 8] = reinterpret_cast<void*>(n_request);
  sm.vt = smvt;
  using Roll = bool (MSABI *)(void*, float, const Vec3*, uint32_t);
  uint64_t checks = 0, fails = 0, taken = 0, jumps = 0, rolls = 0, walls = 0;
  for (uint32_t test = 0; test < 500000; ++test) {
    for (size_t i = 0; i < sizeof tmb; i += 8) { const uint64_t v = next(); std::memcpy(tmb + i, &v, 8); }
    void* p = tmvt; std::memcpy(tmb, &p, 8);
    p = &sm; std::memcpy(tmb + 0x50, &p, 8);
    p = &buttons; std::memcpy(tmb + 0x60, &p, 8);
    p = cache; std::memcpy(tmb + 0x658, &p, 8);
    p = &mgr; std::memcpy(cache + 0x168, &p, 8);
    p = &targeting; std::memcpy(cache + 0x1e8, &p, 8);
    p = cache; std::memcpy(cache + 0x100, &p, 8);
    tmb[0x85] = chance(20);
    tmb[0xb8c] = chance(10);
    const float stick = chance(30) ? 0.0f : chance(5) ? std::bit_cast<float>(0x7fc00000u) : float(next() % 1000) / 1000.0f;
    std::memcpy(tmb + 0x7d4, &stick, 4);
    uint32_t f7c0 = chance(80) ? uint32_t(next()) & ~0x400u : uint32_t(next());
    std::memcpy(tmb + 0x7c0, &f7c0, 4);
    const uint32_t flags = uint32_t(next()) & (chance(50) ? 0x3ffu : 0x381u);
    k.parry = chance(5); k.pressed = chance(60); k.queued = chance(20); k.tm7a0 = chance(5); k.tm110 = chance(5);
    k.jumpOver[0] = chance(30); k.jumpOver[1] = chance(30); k.spline = chance(30); k.jump = chance(50); k.wall = chance(20);
    for (int i = 0; i < 2; ++i) {
      k.handle[i] = chance(40) ? 0 : (next() & 0x3ffffffffull);
      k.live[i] = chance(60);
    }
    const int32_t types[] = {0x20, 0x24, 0x25, 0x26, 0x27, 0x2b, 0x22, 0x2d};
    k.type = types[next() % std::size(types)];
    const float window = chance(50) ? 0.2f : 0.0f;
    const Vec3 dirv{float(next() % 100) / 100.0f, 0, 0};
    const Vec3* dir = chance(50) ? &dirv : nullptr;
    const uint32_t frame = uint32_t(next());
    std::memcpy(o.exe.at(0xc10e708), &frame, 4);
    alignas(16) uint8_t start[sizeof tmb];
    std::memcpy(start, tmb, sizeof tmb);
    calls[0].clear(); calls[1].clear();
    side = 0;
    auto& ptm = *reinterpret_cast<TransitionManager*>(tmb);
    const bool pr = TransitionRoll(ptm, window, dir, flags, frame, env);
    uint32_t pb64; std::memcpy(&pb64, tmb + 0xb64, 4);
    std::memcpy(tmb, start, sizeof tmb);
    side = 1;
    inRoll = false;
    const bool nr = o.fn<Roll>(0x11048d0)(tmb, window, dir, flags);
    uint32_t nb64; std::memcpy(&nb64, tmb + 0xb64, 4);
    checks += 3;
    if (pr != nr && fails++ < 8) std::printf("FAIL result case%u port %d exe %d\n", test, pr, nr);
    if (calls[0] != calls[1] && fails++ < 8) {
      std::printf("FAIL calls case%u type %x flags %x\n", test, k.type, flags);
      for (int s = 0; s < 2; ++s) { for (uint32_t w : calls[s]) std::printf(" %x", w); std::printf("\n"); }
    }
    if (pb64 != nb64 && fails++ < 8) std::printf("FAIL b64 case%u\n", test);
    taken += nr;
    for (size_t i = 0; i < calls[1].size(); ++i) {
      jumps += calls[1][i] == 12;
      rolls += calls[1][i] == 14;
      walls += calls[1][i] == 13;
    }
  }
  std::printf("transition_roll_oracle: %llu checks, %llu mismatches; %llu taken, %llu TransitionJump, %llu rolls, %llu walls\n",
              (unsigned long long)checks, (unsigned long long)fails, (unsigned long long)taken,
              (unsigned long long)jumps, (unsigned long long)rolls, (unsigned long long)walls);
  return fails ? 1 : 0;
}
