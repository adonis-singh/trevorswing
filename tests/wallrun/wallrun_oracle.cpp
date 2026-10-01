// Oracle test of the wall run helpers: the original 0x1426cc0, 0x1426590, 0x14237c0, 0x1413b90 and 0x1414020
// from Spider-Man2.exe (tests/swing/oracle.h) and the port on the same random inputs, every output byte
// compared. Inputs mix rotations, arbitrary matrices, zeros, signed zeros, NaNs and huge values.
// Needs the game files. Usage: wallrun_oracle <recordings dir> <test set file> [cases per function]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/wallrun.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;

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
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  // Mostly ordinary values, sometimes the special ones.
  float any(float range) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return std::nanf("");
      case 3: return -std::nanf("0x123");
      case 4: return 1e30f;
      case 5: return 1e-41f;
      default: return uni(-range, range);
    }
  }
};

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

WallRunSpeedPair g_a, g_b;
WallRunConfig g_run;
WallRunAngleConfig g_angle;
MSABI const void* cfg_a(void*, uint8_t, uint8_t) { return &g_a; }
MSABI const void* cfg_b(void*, uint8_t, uint8_t) { return &g_b; }
MSABI const void* cfg_run(void*) { return &g_run; }
MSABI const void* cfg_angle(void*, uint8_t) { return &g_angle; }

// One random engine state, read by the original through patched callees and by the port through WallRunWorld.
struct OracleWorld final : WallRunWorld {
  float tis = 0, clock_34588b0 = 0;
  Vec3 pos{};
  bool has_matrix = true, locked = false, has_resolver = true, has_list = true, entity_live = false;
  alignas(16) Mat4 matrix{};
  int count = 0;
  alignas(16) uint8_t contacts[8 * 0x134] = {};
  alignas(16) WallRunSteeringAssistant assistant{};
  double entity_clock = 0;
  alignas(16) uint8_t actor[0x100] = {}, resolver[0x10] = {}, entity[0x10] = {};
  bool has_clip = false, has_req = false;
  alignas(16) uint8_t clip_cur[0x410] = {}, clip_req[0x410] = {}, vol[0x10] = {}, hchar[0x100] = {};
  uint32_t n_events = 0, vol_anim = 0, req_hash = 0, o_req_hash = 0;
  float events[4] = {}, range[4] = {};
  bool has_vol = false;
  float anim_time = 0, state_dt = 0;
  Vec3 root_motion{}, facing_set{};
  bool facing_ok = false, facing_writes = false;
  // Facing requests seen: [0] port, [1] original.
  int n_req[2] = {};
  uint8_t req[2][0x1b] = {};

  float TimeInState() override { return tis; }
  Vec3 Position() override { return pos; }
  const Mat4* ActorMatrix() override { return has_matrix ? &matrix : nullptr; }
  bool AssistLocked() override { return locked; }
  std::vector<float> ResolverContacts() override {
    std::vector<float> v;
    if (!has_resolver || !has_list) return v;
    for (int i = 0; i < count; ++i) {
      float f;
      std::memcpy(&f, contacts + 0x134 * i + 0x108, 4);
      v.push_back(f);
    }
    return v;
  }
  const WallRunSteeringAssistant& SteeringAssistant() override { return assistant; }
  float Clock34588b0() override { return clock_34588b0; }
  double Now() override { return ts::Oracle::get().exe.ref<double>(0xc10e6e0); }
  double Now6f8() override { return ts::Oracle::get().exe.ref<double>(0xc10e6f8); }
  bool EntityClock(uint32_t, double* t) override {
    if (!entity_live) return false;
    *t = entity_clock;
    return true;
  }
  bool CurrentClip(AnimClip* c) override {
    if (!has_clip) return false;
    std::memcpy(&c->hash, clip_cur, 4);
    std::memcpy(&c->length, clip_cur + 0x400, 4);
    std::memcpy(&c->phase, clip_cur + 0x3f4, 4);
    return true;
  }
  bool RequestClip(uint32_t hash, AnimClipInfo* c) override {
    req_hash = hash;
    if (!has_req) return false;
    std::memcpy(&c->length, clip_req + 0x400, 4);
    c->n_events = n_events;
    std::memcpy(c->events, events, sizeof events);
    std::memcpy(c->range, range, sizeof range);
    return true;
  }
  uint32_t VolumeAnim() override { return has_vol ? vol_anim : 0; }
  uint8_t HeroA0() override { return hchar[0xa0]; }
  uint8_t HeroA8() override { return hchar[0xa8]; }
  float AnimTime() override { return anim_time; }
  bool RequestFacing(Vec3* facing, const FacingRequest& r) override { return facing_request(0, facing, &r); }
  float StateDt() override { return state_dt; }
  Vec3 RootMotion() override { return root_motion; }

  bool facing_request(int who, Vec3* facing, const void* r) {
    ++n_req[who];
    std::memcpy(req[who], r, sizeof req[who]);
    if (facing_writes) *facing = facing_set;
    return facing_ok;
  }
};
OracleWorld g_w;

MSABI float s_anim_time(void*, int) { return g_w.anim_time; }
MSABI bool s_facing(void*, Vec3* facing, const void* r) { return g_w.facing_request(1, facing, r); }
MSABI float s_state_dt(void*) { return g_w.state_dt; }
MSABI void* s_root_motion(void*, uint8_t* buf) {
  std::memcpy(buf + 0x14, &g_w.root_motion, 12);
  return buf;
}

MSABI void* s_handle_get(void*, uint32_t* out, uint32_t) {
  *out = 1;
  return out;
}
MSABI void* s_handle_req(void*, uint32_t* out, uint32_t hash, uint32_t) {
  g_w.o_req_hash = hash;
  *out = 2;
  return out;
}
MSABI void* s_lookup(void*, uint32_t id) {
  if (id == 1) return g_w.has_clip ? g_w.clip_cur : nullptr;
  if (id == 2) return g_w.has_req ? g_w.clip_req : nullptr;
  std::abort();
}
MSABI uint32_t s_events(void*, void*, uint32_t hash, float* out, uint32_t max, uint32_t) {
  if (hash != 0x3bff28c9 || max != 4) std::abort();
  std::memcpy(out, g_w.events, 4 * g_w.n_events);
  return g_w.n_events;
}
MSABI float s_range(void*, void*, uint32_t hash) {
  switch (hash) {
    case 0x54638a5f: return g_w.range[0];
    case 0x3889fb34: return g_w.range[1];
    case 0x39f3330f: return g_w.range[2];
    case 0x4e54fa8f: return g_w.range[3];
  }
  std::abort();
}
MSABI void s_play(void*, uint32_t) {}
MSABI void* s_vol(const void*) { return g_w.has_vol ? g_w.vol : nullptr; }
MSABI uint32_t s_vol_anim(void*) { return g_w.vol_anim; }

MSABI float s_tis(void*) { return g_w.tis; }
MSABI const Vec3* s_pos(void*) { return &g_w.pos; }
MSABI bool s_locked(void*) { return g_w.locked; }
MSABI void* s_component(void*, uint64_t type) {
  if (type == 0x14b1f4dc0) return &g_w.assistant;
  if (type == 0x14c22b880) return g_w.has_resolver ? g_w.resolver : nullptr;
  std::fprintf(stderr, "component %llx\n", (unsigned long long)type);
  std::abort();
}
MSABI void* s_contacts(void*, int* count) {
  *count = g_w.count;
  return g_w.has_list ? g_w.contacts : nullptr;
}
MSABI float s_34588b0() { return g_w.clock_34588b0; }
MSABI void* s_entity(void*) { return g_w.entity_live ? g_w.entity : nullptr; }
MSABI double s_entity_clock(void*) { return g_w.entity_clock; }

void fill_frame(Rng& r, Mat4& m, bool rigid) {
  if (rigid) {
    Vec3 axis = Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)});
    Mat3 rot = AxisAngleToMat(axis, r.uni(-3.2f, 3.2f));
    for (int i = 0; i < 3; ++i) m.r[i] = {rot.r[i].x, rot.r[i].y, rot.r[i].z, 0.0f};
    m.r[3] = {r.uni(-3000, 3000), r.uni(-100, 600), r.uni(-3000, 3000), 1.0f};
  } else {
    for (auto& row : m.r) row = {r.any(2), r.any(2), r.any(2), r.any(2)};
  }
}

void fill_driver(Rng& r, WallRunMove& d) {
  auto* f = reinterpret_cast<float*>(&d);
  for (size_t i = 0; i < sizeof d / 4; ++i) f[i] = r.chance(5) ? r.any(1e4f) : r.uni(-200, 200);
  bool rigid = !r.chance(20);
  fill_frame(r, d.to_world, rigid);
  if (rigid) {
    const Vec4* w = d.to_world.r;
    d.to_local.r[0] = {w[0].x, w[1].x, w[2].x, 0.0f};
    d.to_local.r[1] = {w[0].y, w[1].y, w[2].y, 0.0f};
    d.to_local.r[2] = {w[0].z, w[1].z, w[2].z, 0.0f};
  } else
    fill_frame(r, d.to_local, false);
  if (r.chance(10)) d.normal = {r.chance(50) ? 0.0f : -0.0f, r.any(1), r.chance(50) ? 0.0f : -0.0f};
  if (r.chance(10)) d.l_normal = {0.0f, r.any(1), 0.0f};
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_oracle"};
  // The game's static initializer fills the identity matrix; the mapped image only has its first float.
  o.exe.ref<Mat4>(0xa019980) = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  Rng r(1);

  auto o_world = o.fn<MSABI void (*)(void*)>(0x1426cc0);
  auto o_local = o.fn<MSABI void (*)(void*)>(0x1426590);
  for (int i = 0; i < n; ++i) {
    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    b = a;
    o_world(&a);
    ToWorld(b);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1426cc0", i);
    fill_driver(r, a);
    b = a;
    o_local(&a);
    ToLocal(b);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1426590", i);
  }

  auto o_lerp = o.fn<MSABI void (*)(float*, const float*, const float*, float)>(0x14237c0);
  for (int i = 0; i < n; ++i) {
    float a[16], b[16], want[16], got[16];
    for (int j = 0; j < 16; ++j) a[j] = r.any(100), b[j] = r.any(100), want[j] = got[j] = r.any(1);
    float t = r.chance(10) ? r.any(2) : r.uni(0, 1);
    o_lerp(want, a, b, t);
    Lerp14(got, a, b, t);
    k.eq_bytes(span_of(got, 64), span_of(want, 64), "0x14237c0", i);
  }

  auto o_turn = o.fn<MSABI Vec3* (*)(Vec3*, const Vec3*, const Vec3*)>(0x1413b90);
  for (int i = 0; i < n; ++i) {
    Vec3 a = {r.any(2), r.any(2), r.any(2)}, b = {r.any(2), r.any(2), r.any(2)};
    if (r.chance(70)) a = Norm(a), b = Norm({b.x, r.chance(50) ? 0.0f : b.y, b.z});
    Vec3 want;
    o_turn(&want, &a, &b);
    Vec3 got = TurnAway(a, b);
    k.eq_bytes(span_of(&got, 12), span_of(&want, 12), "0x1413b90", i);
  }

  // 0x1414020(cache): cfg = [[cache+0x80]+0x48]+0x6c0.
  auto o_clear = o.fn<MSABI float (*)(void*)>(0x1414020);
  for (int i = 0; i < n; ++i) {
    alignas(16) uint8_t cache[0x300] = {}, holder[0x100] = {}, inner[0x700] = {}, cfg[0x100] = {}, mover[0x100] = {},
                        w[0x1d00] = {};
    float b0 = r.any(50), b4 = r.any(50), m78 = r.any(500), w84 = r.any(10);
    std::memcpy(cfg + 0xb0, &b0, 4);
    std::memcpy(cfg + 0xb4, &b4, 4);
    std::memcpy(mover + 0x78, &m78, 4);
    std::memcpy(w + 0x1c84, &w84, 4);
    uint64_t p;
    p = (uint64_t)holder, std::memcpy(cache + 0x80, &p, 8);
    p = (uint64_t)inner, std::memcpy(holder + 0x48, &p, 8);
    p = (uint64_t)cfg, std::memcpy(inner + 0x6c0, &p, 8);
    p = (uint64_t)mover, std::memcpy(cache + 0xf8, &p, 8);
    bool has_w = r.chance(50);
    p = has_w ? (uint64_t)w : 0, std::memcpy(cache + 0x290, &p, 8);
    float want = o_clear(cache);
    float got = Clearance(b0, b4, m78, has_w ? &w84 : nullptr);
    k.eq_bytes(span_of(&got, 4), span_of(&want, 4), "0x1414020", i);
  }

  // 0x1423940 / 0x14249a0 with the config getters answered by test blocks.
  o.exe.patch_jump(0x107c6f0, (const void*)&cfg_a);
  o.exe.patch_jump(0x107ce90, (const void*)&cfg_b);
  o.exe.patch_jump(0x107dd60, (const void*)&cfg_run);
  o.exe.patch_jump(0x107d060, (const void*)&cfg_angle);
  auto o_speed = o.fn<MSABI float (*)(void*, float)>(0x1423940);
  alignas(16) static uint8_t cache[0x100];
  for (int i = 0; i < n; ++i) {
    for (WallRunSpeedPair* p : {&g_a, &g_b})
      for (WallRunSpeedSetup* s : {&p->lo, &p->hi}) {
        auto* f = &s->total_min;
        for (int j = 0; j < 14; ++j) f[j] = r.chance(3) ? r.any(50) : r.uni(0, 30);
      }
    g_run.stick_lo = r.chance(10) ? r.any(1) : r.uni(0, 0.5f);
    g_run.stick_hi = r.chance(10) ? g_run.stick_lo : r.uni(0.5f, 1);
    g_angle.angle_min = r.chance(5) ? r.any(90) : r.uni(0, 45);
    g_angle.angle_max = r.chance(10) ? g_angle.angle_min : r.uni(45, 90);
    g_angle.target_scale = r.chance(5) ? r.any(2) : r.uni(0.5f, 1.5f);
    g_angle.rate_scale = r.chance(5) ? r.any(2) : r.uni(0.5f, 1.5f);
    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    a.cache = (uint64_t)cache;
    a.speed_init = r.chance(20) ? 0 : 1;
    a.speed = r.chance(5) ? r.any(50) : r.uni(0, 30);
    a.settle_hold = r.chance(50) ? 0.0f : r.chance(5) ? r.any(1) : r.uni(-0.1f, 0.5f);
    a.settle_time = r.chance(10) ? 0.0f : r.chance(5) ? r.any(1) : r.uni(0, 2);
    a.settle_ramp = r.chance(20) ? (r.chance(50) ? 0.0f : 1e-5f) : r.chance(5) ? r.any(1) : r.uni(0, 1);
    a.speed_angle = r.chance(5) ? r.any(4) : r.uni(-1.6f, 1.6f);
    a.vel_dir.y = r.chance(5) ? r.any(1) : r.uni(-1, 1);
    a.stick_mag = r.chance(5) ? r.any(1) : r.uni(0, 1);
    float dt = r.chance(10) ? 0.0f : r.chance(5) ? r.any(0.1f) : r.uni(0, 0.05f);
    if (r.chance(5)) a.settle_time = -dt;
    b = a;
    float want = o_speed(&a, dt);
    SpeedConfigs c{&g_a, &g_b, &g_run, &g_angle};
    float got = Speed(b, c, dt);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1423940 driver", i);
    k.eq_bytes(span_of(&got, 4), span_of(&want, 4), "0x1423940 return", i);
  }

  // 0x142a110 exit checks, 0x1429e50 assistant pull, 0x1427620 side step (with 0x3676910).
  o.exe.patch_jump(0x3673d70, (const void*)&s_tis);
  o.exe.patch_jump(0x29ba760, (const void*)&s_pos);
  o.exe.patch_jump(0x1138980, (const void*)&s_locked);
  o.exe.patch_jump(0x29bea20, (const void*)&s_component);
  o.exe.patch_jump(0x29bd860, (const void*)&s_component);
  o.exe.patch_jump(0x351f060, (const void*)&s_contacts);
  o.exe.patch_jump(0x34588b0, (const void*)&s_34588b0);
  o.exe.patch_jump(0x28a8970, (const void*)&s_entity);
  o.exe.patch_jump(0x28a5340, (const void*)&s_entity_clock);
  auto o_exit = o.fn<MSABI void (*)(void*, float, float)>(0x142a110);
  auto o_pull = o.fn<MSABI void (*)(void*)>(0x1429e50);
  auto o_side = o.fn<MSABI void (*)(void*, const Vec3*, float, float)>(0x1427620);
  alignas(16) static WallRunMover mover;
  alignas(16) static uint8_t mcache[0x100];
  for (int i = 0; i < n; ++i) {
    OracleWorld& w = g_w;
    w.tis = r.chance(5) ? r.any(2) : r.uni(0, 2);
    w.clock_34588b0 = r.uni(0, 1000);
    w.has_matrix = !r.chance(10);
    Mat3 rot = AxisAngleToMat(Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}), r.uni(-3.2f, 3.2f));
    for (int j = 0; j < 3; ++j) w.matrix.r[j] = {rot.r[j].x, rot.r[j].y, rot.r[j].z, 0.0f};
    w.locked = r.chance(30);
    w.has_resolver = !r.chance(30);
    w.has_list = !r.chance(20);
    w.count = int(r.next() % 9) - 1;
    for (int j = 0; j < 8; ++j) {
      float f = r.chance(5) ? r.any(1) : r.uni(-1, 1);
      std::memcpy(w.contacts + 0x134 * j + 0x108, &f, 4);
    }
    w.assistant.dir = {r.any(1), r.any(1), r.any(1)};
    w.assistant.f364 = r.chance(10) ? r.uni(-1e-4f, 1e-4f) : r.chance(5) ? r.any(4) : r.uni(-3, 3);
    w.assistant.f35c = r.chance(5) ? r.any(6) : r.uni(0, 6);
    w.assistant.f360 = r.chance(5) ? r.any(6) : r.uni(0, 5);
    w.entity_live = r.chance(50);
    w.entity_clock = r.uni(0, 1000);
    o.exe.ref<double>(0xc10e6e0) = r.uni(0, 1000);
    o.exe.ref<double>(0xc10e6f8) = r.uni(0, 1000);
    uint64_t mp = w.has_matrix ? (uint64_t)&w.matrix : 0;
    std::memcpy(w.actor, &mp, 8);
    uint16_t nc = r.chance(50);
    std::memcpy(w.actor + 0x88, &nc, 2);

    mover.grounded = r.chance(60);
    mover.ground_normal = r.chance(70) ? Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)})
                                       : Vec3{r.any(1), r.any(1), r.any(1)};
    uint64_t p = (uint64_t)&mover;
    std::memcpy(mcache + 0xf8, &p, 8);

    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    a.actor = (uint64_t)w.actor;
    a.cache = (uint64_t)mcache;
    a.vel_dir = r.chance(70) ? Norm({r.uni(-1, 1), r.uni(0.3f, 1), r.uni(-1, 1)})
                             : Vec3{r.any(1), r.any(1), r.any(1)};
    a.speed = r.chance(5) ? r.any(20) : r.uni(0, 20);
    a.side_active = r.chance(20);
    a.dist_check = r.chance(50);
    a.exit = r.chance(20);
    a.exit_contact = r.chance(20);
    a.anim.value = uint8_t(r.next() % 6);
    a.anim.flags = uint8_t(r.next());
    w.pos = {a.w3d4.x + r.uni(-3, 3), a.w3d4.y + r.uni(-3, 3), a.w3d4.z + r.uni(-3, 3)};
    float fa = r.chance(5) ? r.any(1) : r.uni(0, 1), fb = r.chance(5) ? r.any(10) : r.uni(0, 10);
    b = a;
    switch (i % 3) {
      case 0:
        o_exit(&a, fa, fb);
        ExitChecks(b, mover, w, fa, fb);
        break;
      case 1:
        o_pull(&a);
        AssistantPull(b, w);
        break;
      case 2: {
        Vec3 dir = {r.any(1), r.any(1), r.any(1)};
        float amount = r.chance(20) ? r.uni(-0.3f, 0.3f) : r.any(4), gap = r.chance(5) ? r.any(6) : r.uni(0, 6);
        o_side(&a, &dir, amount, gap);
        SideStep(b, dir, amount, gap, w);
        break;
      }
    }
    static const char* names[] = {"0x142a110", "0x1429e50", "0x1427620"};
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), names[i % 3], i);
  }

  // 0x1427ce0 animation stages with 0x1424b40, 0x1427500, 0x3676890.
  o.exe.patch_jump(0x28d2480, (const void*)&s_handle_get);
  o.exe.patch_jump(0x28ce180, (const void*)&s_handle_req);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x3256bd0, (const void*)&s_events);
  o.exe.patch_jump(0x3257000, (const void*)&s_range);
  o.exe.patch_jump(0x28cc150, (const void*)&s_play);
  o.exe.patch_jump(0x145e650, (const void*)&s_vol);
  o.exe.patch_jump(0x145eaf0, (const void*)&s_vol_anim);
  auto o_anim = o.fn<MSABI void (*)(void*)>(0x1427ce0);
  {
    uint64_t p = (uint64_t)g_w.hchar;
    std::memcpy(mcache + 0x50, &p, 8);
  }
  static const uint32_t hashes[] = {0xf5b6c18d, 0xf0be60c6, 0xfb9fcee, 0x3397cc6a, 0x12345678};
  for (int i = 0; i < n; ++i) {
    OracleWorld& w = g_w;
    w.clock_34588b0 = r.uni(0, 1000);
    w.entity_live = r.chance(50);
    w.entity_clock = r.uni(0, 1000);
    o.exe.ref<double>(0xc10e6e0) = r.uni(0, 1000);
    o.exe.ref<double>(0xc10e6f8) = r.uni(0, 1000);
    w.has_clip = r.chance(80);
    uint32_t ch = r.chance(30) ? 0 : hashes[r.next() % 5];
    float len = r.chance(5) ? r.any(3) : r.uni(0, 3), phase = r.chance(5) ? r.any(1) : r.uni(0, 1);
    std::memcpy(w.clip_cur, &ch, 4);
    std::memcpy(w.clip_cur + 0x400, &len, 4);
    std::memcpy(w.clip_cur + 0x3f4, &phase, 4);
    w.has_req = r.chance(80);
    float rlen = r.chance(5) ? r.any(3) : r.uni(0, 3);
    std::memcpy(w.clip_req + 0x400, &rlen, 4);
    w.n_events = uint32_t(r.next() % 5);
    for (float& e : w.events) e = r.chance(5) ? r.any(3) : r.uni(-1, 3);
    for (float& e : w.range) e = r.chance(5) ? r.any(3) : r.uni(-1, 3);
    w.has_vol = r.chance(50);
    w.vol_anim = r.chance(30) ? 0 : uint32_t(r.next());
    w.hchar[0xa0] = uint8_t(r.next());
    w.hchar[0xa8] = uint8_t(r.next());
    w.req_hash = w.o_req_hash = 0;

    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    a.actor = (uint64_t)w.actor;
    a.cache = (uint64_t)mcache;
    a.anim.value = uint8_t(r.next() % 7);
    a.anim.flags = uint8_t(r.next());
    a.anim.time = r.uni(0, 1000);
    if (r.chance(30)) a.anim.time = float(o.exe.ref<double>(0xc10e6e0)) - r.uni(0, 1);
    a.anim_start = r.chance(70);
    a.anim_keep_clip = r.chance(50);
    a.anim_override = r.chance(70) ? 0 : hashes[r.next() % 5];
    a.anim_hash = r.chance(50) ? ch : hashes[r.next() % 5];
    a.anim_event = r.chance(5) ? r.any(3) : r.uni(0, 3);
    a.f214 = r.chance(30);
    a.f1f8 = r.chance(40) ? 1e30f : r.any(10);
    a.f42c = r.chance(50);
    a.f428 = r.chance(5) ? r.any(1) : r.uni(0, 0.4f);
    float up = r.chance(40) ? r.uni(0.97f, 1.0f) : r.uni(-1, 1);
    a.vel_dir = r.chance(70) ? Vec3{r.uni(-1, 1), up, r.uni(-1, 1)} : Vec3{r.any(1), r.any(1), r.any(1)};
    a.normal = r.chance(70) ? Norm({r.uni(-1, 1), 0.0f, r.uni(-1, 1)}) : Vec3{r.any(1), r.any(1), r.any(1)};
    a.w2a4 = {r.uni(-40, 40), r.uni(-40, 40), r.uni(-40, 40)};
    b = a;
    o_anim(&a);
    Anim(b, w);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1427ce0", i);
    k.eq_bytes(span_of(&w.req_hash, 4), span_of(&w.o_req_hash, 4), "0x1427ce0 requested hash", i);
  }

  // 0x1424d10 facing and root-motion velocity.
  o.exe.patch_jump(0x28cc750, (const void*)&s_anim_time);
  o.exe.patch_jump(0x28c8f30, (const void*)&s_facing);
  o.exe.patch_jump(0x29ba820, (const void*)&s_state_dt);
  o.exe.patch_jump(0x425ee0, (const void*)&s_root_motion);
  auto o_facing = o.fn<MSABI void (*)(void*, Vec3*, Vec3*, uint8_t*, float)>(0x1424d10);
  for (int i = 0; i < n; ++i) {
    OracleWorld& w = g_w;
    w.has_matrix = !r.chance(10);
    if (r.chance(80)) {
      Mat3 rot = AxisAngleToMat(Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}), r.uni(-3.2f, 3.2f));
      for (int j = 0; j < 3; ++j) w.matrix.r[j] = {rot.r[j].x, rot.r[j].y, rot.r[j].z, 0.0f};
    } else {
      fill_frame(r, w.matrix, false);
    }
    uint64_t mp = w.has_matrix ? (uint64_t)&w.matrix : 0;
    std::memcpy(w.actor, &mp, 8);
    w.anim_time = r.chance(5) ? r.any(2) : r.uni(0, 2);
    w.state_dt = r.chance(5) ? r.any(0.1f) : r.uni(0, 0.05f);
    w.root_motion = r.chance(10) ? Vec3{r.any(1), r.any(1), r.any(1)}
                                 : Vec3{r.uni(-0.2f, 0.2f), r.uni(-0.2f, 0.2f), r.uni(-0.2f, 0.2f)};
    if (r.chance(5)) w.root_motion = {};
    w.facing_ok = r.chance(50);
    w.facing_writes = r.chance(30);
    w.facing_set = {r.any(1), r.any(1), r.any(1)};
    w.n_req[0] = w.n_req[1] = 0;
    std::memset(w.req, 0, sizeof w.req);

    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    a.actor = (uint64_t)w.actor;
    a.cache = (uint64_t)mcache;
    a.anim.value = uint8_t(r.chance(80) ? (r.chance(50) ? 1 : 4) : r.next() % 6);
    a.f214 = r.chance(30);
    a.anim_keep_clip = r.chance(50);
    a.anim_range0 = r.chance(5) ? r.any(2) : r.uni(0, 2);
    a.anim_range1 = r.chance(10) ? -1.0f : r.chance(5) ? r.any(2) : r.uni(0, 2);
    a.vel_dir = r.chance(70) ? Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}) : Vec3{r.any(1), r.any(1), r.any(1)};
    a.normal = r.chance(70) ? Norm({r.uni(-1, 1), 0.0f, r.uni(-1, 1)}) : Vec3{r.any(1), r.any(1), r.any(1)};
    b = a;
    Vec3 vel_a = {r.any(5), r.any(5), r.any(5)}, vel_b = vel_a;
    Vec3 fac_a = r.chance(80) ? Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}) : Vec3{r.any(1), r.any(1), r.any(1)};
    Vec3 fac_b = fac_a;
    uint8_t turned_a = 7, turned_b = 7;
    float dt = r.chance(10) ? 0.0f : r.chance(5) ? r.any(0.1f) : r.uni(0, 0.05f);
    o_facing(&a, &vel_a, &fac_a, &turned_a, dt);
    Facing(b, &vel_b, &fac_b, &turned_b, dt, w);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1424d10 driver", i);
    k.eq_bytes(span_of(&vel_b, 12), span_of(&vel_a, 12), "0x1424d10 vel", i);
    k.eq_bytes(span_of(&fac_b, 12), span_of(&fac_a, 12), "0x1424d10 facing", i);
    k.eq_bytes(span_of(&turned_b, 1), span_of(&turned_a, 1), "0x1424d10 turned", i);
    k.eq_bytes(span_of(&w.n_req[0], 4), span_of(&w.n_req[1], 4), "0x1424d10 requests", i);
    k.eq_bytes(span_of(w.req[0], sizeof w.req[0]), span_of(w.req[1], sizeof w.req[1]), "0x1424d10 request", i);
  }
  return k.report();
}
