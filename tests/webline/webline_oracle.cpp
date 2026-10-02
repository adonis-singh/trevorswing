// Oracle test of the web-line rope update 0xaafef0 (port/webline): the exe runs on a fake HeroRopeManager whose
// vtable is a copy of the Hero one (0x5395950, so the hand curve vf+0x88 0x10e9af0 and the strands vf+0x90
// 0x10ea3f0 are the original's) with the engine slots (+0x58 strand width, +0x98 render, +0xa8 release, +0xb0 slot
// refresh) stubbed; then the inputs are restored and the port runs on the same memory. Per case: random rope, config,
// manager, hero records, entities, sway blocks and dt (with NaNs); the rope (but +0xa14, stack garbage after a kill),
// the records, the manager and the call counts must match. Needs the game files.
//
//   webline_oracle [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/webline.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::webline;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) { s = next() ^ 0x632be59bd9b4e019ull; }
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  Vec3 vec(float a) { return {uni(-a, a), uni(-a, a), uni(-a, a)}; }
  Vec3 dir() {
    for (;;) {
      Vec3 v = vec(1);
      const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
      if (l > 0.1f && l <= 1.0f) return {v.x / l, v.y / l, v.z / l};
    }
  }
};

struct Counts {
  int refresh, splat, arrived, effects, release, velocity;
  bool operator==(const Counts&) const = default;
};
Counts g_n;

constexpr int kRecords = 4;
alignas(16) RopeManager g_m;
alignas(16) Rope g_r;
alignas(16) RopeConfig g_cfg;
alignas(16) HeroRope g_rec[kRecords];
alignas(16) SwayBlock g_swayCfg, g_swayGlobal;
alignas(16) uint8_t g_swayAsset[0x10];
alignas(16) uint8_t g_owner[0x80];
uint8_t* g_ownerPtr = g_owner;
void* g_vt[64];
// Entities: handle 0x101 a kind-1 entity, 0x102 a slot without an entity, 0x103 a kind-0 entity; others resolve to
// nothing. The world matrix 0x60df50 returns is at +0x100.
alignas(16) uint8_t g_ent[2][0x140];
void* g_slot[3] = {g_ent[0], nullptr, g_ent[1]};
const Vec3 kNoEntity{-1048576.0f, -1048576.0f, -1048576.0f};
alignas(16) uint8_t g_msg[0x200];
alignas(16) uint8_t g_velObj[0x10];
Vec3 g_vel, g_actorPos, g_splatEnd;
bool g_velOn, g_strandWidth, g_splatMoves;
uint8_t g_splatState;

uint8_t* entity_of(uint32_t h) { return h - 0x101 < 3 ? static_cast<uint8_t*>(g_slot[h - 0x101]) : nullptr; }

// ---- exe stubs
MSABI void s_refresh(RopeManager* m) {
  if (m != &g_m) std::abort();
  g_n.refresh++;
  m->stamp = ts::Oracle::get().exe.ref<uint32_t>(0xc10e6f4);
}
MSABI void s_splat(RopeManager* m, Rope* r, float) {
  if (m != &g_m || r != &g_r) std::abort();
  g_n.splat++;
  if (g_splatMoves) {
    r->far_end = g_splatEnd;
    r->splat_state = g_splatState;
  }
}
MSABI bool s_strandWidth(RopeManager* m) {
  if (m != &g_m) std::abort();
  return g_strandWidth;
}
MSABI void s_render(RopeManager* m, Rope* r) {
  if (m != &g_m || r != &g_r) std::abort();
  g_n.effects++;
}
MSABI void s_release(RopeManager* m, Rope* r) {
  if (m != &g_m || r != &g_r) std::abort();
  g_n.release++;
}
MSABI uint64_t s_zero() { return 0; }
MSABI void s_void() {}
alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_threadData[0x1000];
MSABI void* s_tlsGet(uint32_t) { return g_threadData; }
MSABI void s_handleFree(uint32_t* h) { *h = 0; }
MSABI void s_soundFree(void*, void*) {}
MSABI void** s_slotOf(const uint32_t* h) { return *h - 0x101 < 3 ? &g_slot[*h - 0x101] : nullptr; }
MSABI void s_world(const uint8_t* ent, Mat4* out) { std::memcpy(out, ent + 0x100, sizeof *out); }
MSABI const Vec3* s_pos(void** slot) { return *slot ? reinterpret_cast<const Vec3*>(static_cast<uint8_t*>(*slot) + 0x30) : &kNoEntity; }
MSABI void* s_instance(const uint32_t*) { return nullptr; }
MSABI void* s_velResolve(const uint32_t* h) {
  if (h != &g_m.vel_source) std::abort();
  return g_velOn ? g_velObj : nullptr;
}
MSABI Vec3* s_velGet(void* obj, Vec3* out) {
  if (obj != g_velObj) std::abort();
  g_n.velocity++;
  *out = g_vel;
  return out;
}
MSABI const Vec3* s_actorPos(const RopeManager* m) {
  if (m != &g_m) std::abort();
  return &g_actorPos;
}
MSABI uint32_t* s_actorId(const void*, uint32_t* out) {
  *out = 0x1234;
  return out;
}
MSABI void* s_sound(void*, uint32_t hash) {
  if (hash == 0xc4be68aa) g_n.arrived++;
  std::memset(g_msg, 0, sizeof g_msg);
  return g_msg;
}
MSABI void s_noop() {}
MSABI void* s_camera(void*, void* out) {
  std::memset(out, 0, 0x40);
  return out;
}
[[noreturn]] MSABI void s_unexpected() {
  std::fprintf(stderr, "unexpected engine call\n");
  std::abort();
}

// ---- port side
struct Calls final : RopeCalls {
  const RopeConfig& Config(uint64_t cfg) override { return *reinterpret_cast<const RopeConfig*>(cfg); }
  HeroRope& Record(const RopeManager& m, uint16_t index) override {
    return reinterpret_cast<HeroRope*>(m.records)[index];
  }
  uint32_t FrameClock() override { return ts::Oracle::get().exe.ref<uint32_t>(0xc10e6f4); }
  void RefreshSlots(RopeManager& m) override { s_refresh(&m); }
  uint8_t OwnerKind() override {
    const uint8_t* o = *reinterpret_cast<uint8_t**>(g_m.owner);
    return o ? o[0x5f] : 0;
  }
  bool Entity(uint32_t handle, EntityRef* e) override {
    if (handle - 0x101 >= 3) return false;
    const uint8_t* ent = entity_of(handle);
    e->present = ent != nullptr;
    e->kind = ent ? ent[0x5f] : 0;
    if (ent) {
      std::memcpy(&e->world, ent + 0x100, sizeof e->world);
      std::memcpy(&e->pos, ent + 0x30, sizeof e->pos);
    } else {
      e->world = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
      e->pos = kNoEntity;
    }
    return true;
  }
  void Splat(RopeManager& m, Rope& r, float dt) override { s_splat(&m, &r, dt); }
  bool Instance(uint32_t) override { return false; }
  void PlaceEffect(Rope&) override { std::abort(); }
  bool Velocity(Vec3* v) override {
    if (!g_velOn) return false;
    s_velGet(g_velObj, v);
    return true;
  }
  Vec3 ActorPosition() override { return g_actorPos; }
  bool SwayOn() override { return ts::Oracle::get().exe.ref<uint8_t>(0x9939db0) != 0; }
  const SwayBlock* SwayGlobal() override { return ts::Oracle::get().exe.ref<const SwayBlock*>(0xae8ae28); }
  const SwayBlock& SwayDefault() override { return ts::Oracle::get().exe.ref<const SwayBlock>(0xae8ae40); }
  bool SwayAssetType(const RopeConfig& c, uint32_t* type) override {
    if (c.sway_asset == 0) return false;
    std::memcpy(type, reinterpret_cast<const uint8_t*>(c.sway_asset) + 8, 4);
    return true;
  }
  const SwayBlock& SwayAsset(const RopeConfig& c) override { return *reinterpret_cast<const SwayBlock*>(c.sway); }
  bool StrandWidth() override { return g_strandWidth; }
  void Release(Rope& r, HeroRope&) override {
    for (uint32_t& h : r.inst) h = 0;
    r.splat = 0;
    r.f8e0 = 0;
    g_n.release++;
  }
  void Arrived(const Rope&) override { g_n.arrived++; }
  void Effects(Rope&) override { g_n.effects++; }
} g_calls;

float wild(Rng& r, float a, float b) {
  if (r.chance(1)) return r.chance(50) ? NAN : (r.chance(50) ? INFINITY : -INFINITY);
  if (r.chance(3)) return 0.0f;
  return r.uni(a, b);
}

void fill_floats(Rng& r, void* p, size_t n, float a) {
  for (size_t i = 0; i + 4 <= n; i += 4) {
    const float v = r.uni(-a, a);
    std::memcpy(static_cast<uint8_t*>(p) + i, &v, 4);
  }
}

void fill_block(Rng& r, SwayBlock& b) {
  fill_floats(r, &b, sizeof b, 1);
  for (float& f : b.f) f = wild(r, -2, 3);
}

void make_case(Rng& r, float* dt) {
  const ts::Oracle& o = ts::Oracle::get();
  // config
  fill_floats(r, &g_cfg, sizeof g_cfg, 2);
  RopeConfig& c = g_cfg;
  c.points = int16_t(r.chance(10) ? 129 + r.next() % 12 : 3 + r.next() % 126);
  c.shape = wild(r, -0.5f, 1.5f);
  c.width = r.uni(0.005f, 0.1f);
  c.wave1_amp = wild(r, 0, 1), c.wave1_len = wild(r, 0.5f, 5), c.wave1_phase = r.uni(-1, 1);
  c.age_wave1 = r.uni(0, 1), c.wave1_speed_early = r.uni(-5, 5), c.wave1_speed = r.uni(-5, 5);
  c.wave2_amp = wild(r, 0, 1), c.wave2_len = wild(r, 0.5f, 5), c.wave2_phase = r.uni(-1, 1);
  c.age_wave2 = r.uni(0, 1), c.wave2_speed_early = r.uni(-5, 5), c.wave2_speed = r.uni(-5, 5);
  c.stretch = r.uni(0.5f, 3), c.stretch_from = r.uni(0, 20);
  c.stretch_to = r.chance(5) ? c.stretch_from : c.stretch_from + r.uni(-1, 20);
  c.amp_len = r.chance(20) ? 0.0f : r.uni(0, 30);
  for (float& w : c.window) w = r.uni(-1.5f, 1.5f);
  c.travel_slow = r.uni(10, 100), c.travel_fast = r.uni(50, 300), c.travel_from = r.uni(0, 0.5f);
  c.travel_to = r.chance(5) ? c.travel_from : c.travel_from + r.uni(-0.1f, 0.5f);
  c.travel_exp = r.uni(-0.5f, 3);
  c.amp_start = r.uni(0, 1), c.amp_rise = r.chance(5) ? 0.0f : r.uni(0, 0.5f), c.amp_rise2 = r.uni(0, 1);
  c.amp_end = r.uni(0, 2), c.amp_decay = r.uni(0, 3);
  c.ripple_from = r.uni(0, 1), c.ripple_len = r.chance(20) ? 0.0f : r.uni(0, 1), c.ripple_freq = r.uni(0, 10);
  c.ripple_amp = r.uni(0, 1), c.ripple_k = r.uni(0, 5);
  c.release_time = r.uni(0, 2), c.gravity = r.uni(-20, 20), c.sag = r.uni(0, 2);
  c.release_amp_from = r.uni(0, 1), c.release_amp_to = r.uni(0, 1.5f);
  c.release_blend = r.chance(20) ? 0.0f : r.uni(0, 0.5f);
  c.release_wave_len = r.uni(0.5f, 5), c.release_wave_amp = r.uni(0, 1), c.release_wave_freq = r.uni(0, 10);
  fill_block(r, g_swayCfg);
  c.sway = reinterpret_cast<uint64_t>(&g_swayCfg);
  const uint32_t types[3] = {0xc5c00b23, 0xbe72fe4f, 0x12345678};
  const uint32_t type = types[r.chance(45) ? 0 : r.chance(80) ? 1 : 2];
  std::memcpy(g_swayAsset + 8, &type, 4);
  c.sway_asset = r.chance(10) ? 0 : reinterpret_cast<uint64_t>(g_swayAsset);
  c.f180 = uint8_t(r.chance(60));
  c.strand_width = r.uni(0, 2), c.strand_amp = r.uni(0, 2), c.strand_from = r.uni(0, 1), c.strand_to = r.uni(0, 1);
  c.strand_c0 = r.uni(0, 2), c.strand_c4 = r.uni(0, 2);

  // exe globals: the sway switch and blocks, the frame clock
  o.exe.ref<uint8_t>(0x9939db0) = uint8_t(r.chance(85));
  fill_block(r, g_swayGlobal);
  o.exe.ref<const SwayBlock*>(0xae8ae28) = r.chance(30) ? &g_swayGlobal : nullptr;
  fill_block(r, o.exe.ref<SwayBlock>(0xae8ae40));
  const uint32_t clock = uint32_t(r.next());
  o.exe.ref<uint32_t>(0xc10e6f4) = clock;

  // manager
  fill_floats(r, &g_m, sizeof g_m, 10);
  RopeManager& m = g_m;
  *reinterpret_cast<void**>(&m) = g_vt;
  std::memset(g_owner, 0, sizeof g_owner);
  g_owner[0x5f] = uint8_t(r.next() % 6);
  g_ownerPtr = r.chance(10) ? nullptr : g_owner;
  m.owner = reinterpret_cast<uint64_t>(&g_ownerPtr);
  m.ropes = 0;
  m.rope_count = 16;
  m.live = int32_t(r.next() % 16);
  for (int i = 0; i < 11; i++) {
    m.web_start[i] = r.vec(10);
    m.gun_attach[i] = r.chance(5) ? Vec3{0, 0, 0} : r.vec(10);
    m.web_attach[i] = r.vec(10);
    m.slot_vel[i] = r.chance(10) ? Vec3{0, 0, 0} : r.vec(30);
  }
  m.up = r.chance(70) ? Vec3{0, 1, 0} : r.dir();
  {
    const Vec3 a = r.dir();
    const float h = r.chance(50) ? 0.0f : r.uni(-0.2f, 0.2f);
    m.up_turn = {a.x * std::sin(h), a.y * std::sin(h), a.z * std::sin(h), std::cos(h)};
  }
  m.vel_source = uint32_t(r.next());
  m.stamp = clock - uint32_t(r.next() % 4);
  m.records = reinterpret_cast<uint64_t>(g_rec);

  // records
  for (HeroRope& h : g_rec) {
    fill_floats(r, &h, sizeof h, 10);
    h.slot2 = r.chance(50) ? -1 : int32_t(r.next() % 11);
    h.grab = r.uni(0, 1.2f);
    h.grab_rate = wild(r, 0, 10);
    h.strands_on = uint8_t(r.chance(70));
  }

  // entities
  for (int k = 0; k < 2; k++) {
    fill_floats(r, g_ent[k], sizeof g_ent[k], 5);
    g_ent[k][0x5f] = uint8_t(k == 0 ? 1 + r.next() % 3 : 0);
    const Vec3 f = r.dir();
    const Mat3 b = BasisFromDir(f, {0, 1, 0});
    Mat4 w;
    for (int i = 0; i < 3; i++) w.r[i] = {b.r[i].x, b.r[i].y, b.r[i].z, 0.0f};
    const Vec3 t = r.vec(20);
    w.r[3] = {t.x, t.y, t.z, 1.0f};
    std::memcpy(g_ent[k] + 0x100, &w, sizeof w);
  }
  const uint32_t handles[5] = {0, 0x101, 0x102, 0x103, 0x104};

  // rope
  fill_floats(r, &g_r, sizeof g_r, 10);
  Rope& R = g_r;
  for (uint32_t& h : R.inst) h = r.chance(60) ? 0 : uint32_t(r.next() | 1);
  R.cfg = reinterpret_cast<uint64_t>(&g_cfg);
  R.sound = r.chance(50) ? 0 : r.next() | 1;
  R.frame_dir = r.chance(10) ? Vec3{0, 0, 0} : r.dir();
  R.far_entity = handles[r.next() % 5];
  R.far_joint = 0;
  R.count = int32_t(r.next() % 129);
  R.fixed_count = r.chance(85) ? 0 : uint32_t(1 + r.next() % 20);
  R.age = r.chance(3) ? -r.uni(0, 1) : wild(r, 0, 3);
  R.released = r.uni(0, 2);
  R.travel = wild(r, 0, 1.2f);
  R.amp = r.uni(0, 1);
  R.wave_scale = r.uni(0, 2);
  R.amp_hold = r.chance(50) ? 0.0f : r.uni(0, 1);
  R.kind = r.chance(50) ? 2 : int32_t(3 + r.next() % 5);
  // The hand points push first up to 12; the exe writes strand[k][count - first] without a check.
  if (R.kind == 2 && c.points < 13) c.points = int16_t(13 + r.next() % 116);
  R.slot = r.chance(90) ? int32_t(r.next() % 11) : (r.chance(50) ? 11 : -1);
  R.index = uint16_t(r.next() % kRecords);
  uint8_t fl = r.chance(90) ? 1 : 0;
  if (r.chance(20)) fl |= 2;
  if (r.chance(20)) fl |= 4;
  if (r.chance(50)) fl |= 8;
  if (r.chance(10)) fl |= 0x10;
  if (r.chance(15)) fl |= 0x20;
  if (r.chance(30)) fl |= 0x40;
  if (r.chance(10) && !(g_ownerPtr && g_owner[0x5f] == 4)) fl |= 0x80;
  R.flags = fl;
  R.flags2 = uint8_t(r.next());
  R.user = uint32_t(r.next()) & ~0x10u;
  R.entity = handles[r.next() % 5];
  R.splat = 0;
  R.f8e0 = uint32_t(r.next());
  R.cap_joint = -1;
  R.captured = uint8_t(r.chance(50));
  R.splat_state = uint8_t(r.next() % 7);
  for (uint32_t& ray : R.rays) ray = uint32_t(r.next());
  R.timer_c = r.uni(-0.5f, 2), R.dur8 = r.uni(-0.5f, 2), R.timer8 = r.uni(-0.5f, 2);
  R.dur10 = r.uni(-0.5f, 2), R.timer10 = r.chance(10) ? 0.0f : r.uni(-0.5f, 2);
  R.effect_pin = uint8_t(r.chance(50));
  R.sway = r.vec(1), R.sway_vel = r.vec(3);
  R.prev_near = r.chance(10) ? Vec3{0, 0, 0} : r.vec(10);
  R.prev_far = r.chance(10) ? Vec3{0, 0, 0} : r.vec(10);
  R.sway_k = r.uni(-1, 2), R.sway_damp = r.uni(-1, 2);
  R.sway_far = uint8_t(r.chance(50));
  R.cb = uint32_t(r.next());
  R.fa10 = int32_t(r.next());
  if (r.chance(2)) R.pts[0].x = NAN;
  if (r.chance(2)) R.far_local.y = INFINITY;
  if (r.chance(2)) m.web_start[R.slot & 7].z = NAN;

  g_vel = r.chance(3) ? Vec3{NAN, 0, 0} : r.vec(20);
  g_velOn = r.chance(70);
  g_actorPos = r.vec(10);
  g_strandWidth = r.chance(50);
  g_splatMoves = r.chance(30);
  g_splatEnd = r.vec(20);
  g_splatState = uint8_t(r.next() % 7);
  *dt = r.chance(5) ? 0.0f : r.chance(2) ? -r.uni(0, 0.02f) : r.chance(1) ? NAN : r.uni(0, 0.05f);
}

void diff(const char* what, const void* a, const void* b, size_t n, int limit) {
  const uint8_t *x = static_cast<const uint8_t*>(a), *y = static_cast<const uint8_t*>(b);
  int shown = 0;
  for (size_t i = 0; i + 4 <= n && shown < limit; i += 4) {
    uint32_t u, v;
    std::memcpy(&u, x + i, 4);
    std::memcpy(&v, y + i, 4);
    if (u == v) continue;
    float fu, fv;
    std::memcpy(&fu, &u, 4);
    std::memcpy(&fv, &v, 4);
    std::printf("  %s +%zx exe %08x (%g) port %08x (%g)\n", what, i, u, fu, v, fv);
    shown++;
  }
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 && argv[1][0] != '/' ? std::atol(argv[1]) : 200000;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  // ucrtbase's powf error path (negative base, special values) traces on its msvcrt debug channel: channel off
  // (flags 0xff -> 0), and the imports it still reaches stubbed.
  for (uint8_t* q = o.ucrt.at(0); q + 8 < o.ucrt.at(o.ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  for (auto& [key, slot] : o.ucrt.iat) {
    const std::string name = key.substr(key.find('!') + 1);
    if (name == "IsBadStringPtrA" || name == "GetLastError" || name == "__wine_dbg_get_channel_flags")
      *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_zero);
    if (name == "SetLastError") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_void);
    if (name == "TlsGetValue") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_tlsGet);
  }
  // errno lives in the per-thread data reached through the TEB (gs:0x30 is its own address).
  const uint64_t teb = uint64_t(g_teb);
  std::memcpy(g_teb + 0x30, &teb, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, teb) != 0) std::abort();
  const uint64_t* hero_vt = reinterpret_cast<const uint64_t*>(o.exe.at(0x5395950));
  if (hero_vt[0x88 / 8] != o.exe.base + 0x10e9af0 || hero_vt[0x90 / 8] != o.exe.base + 0x10ea3f0) std::abort();
  std::memcpy(g_vt, hero_vt, sizeof g_vt);
  g_vt[0x58 / 8] = (void*)&s_strandWidth;
  g_vt[0x98 / 8] = (void*)&s_render;
  g_vt[0xa8 / 8] = (void*)&s_release;
  g_vt[0xb0 / 8] = (void*)&s_refresh;
  o.exe.patch_jump(0xab39a0, (const void*)&s_splat);
  o.exe.patch_jump(0x2cf4620, (const void*)&s_handleFree);
  o.exe.patch_jump(0x28a8820, (const void*)&s_handleFree);
  o.exe.patch_jump(0x29618e0, (const void*)&s_soundFree);
  o.exe.patch_jump(0x28a8970, (const void*)&s_slotOf);
  o.exe.patch_jump(0x60df50, (const void*)&s_world);
  o.exe.patch_jump(0x378800, (const void*)&s_pos);
  o.exe.patch_jump(0x2cf61a0, (const void*)&s_instance);
  o.exe.patch_jump(0x2cf6280, (const void*)&s_instance);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_velResolve);
  o.exe.patch_jump(0x3534250, (const void*)&s_velGet);
  o.exe.patch_jump(0x29ba760, (const void*)&s_actorPos);
  o.exe.patch_jump(0x29ba730, (const void*)&s_actorId);
  o.exe.patch_jump(0x2a3eea0, (const void*)&s_sound);
  o.exe.patch_jump(0x2a3f080, (const void*)&s_sound);
  o.exe.patch_jump(0x2ffd8d0, (const void*)&s_noop);
  o.exe.patch_jump(0x2985240, (const void*)&s_camera);
  for (uint64_t rva : {0x394bc0ull, 0x3108c00ull, 0x2b16f60ull, 0x2b16f20ull, 0x2b15fe0ull, 0x2b15dc0ull, 0x2cf5b80ull,
                       0x2cf47d0ull, 0x2cf66b0ull, 0x2cf6a30ull, 0x2b1aaa0ull, 0x2afb180ull, 0x2af35f0ull, 0x2af3660ull,
                       0x2af4490ull, 0x310b7f0ull, 0x310bcf0ull, 0x310c8d0ull, 0x310f440ull})
    o.exe.patch_jump(rva, (const void*)&s_unexpected);
  // The startup initialiser completing the 4x4 identity at 0xa019980 (the far end of a slot without an entity).
  o.fn<MSABI void (*)()>(0x294fa0)();
  const auto update = o.fn<void(MSABI*)(RopeManager*, Rope*, float)>(0xaafef0);

  const auto strands = o.fn<void(MSABI*)(RopeManager*, Rope*, int, const Vec3*, const Vec3*)>(0x10ea3f0);
  const auto handCurve = o.fn<void(MSABI*)(RopeManager*, Rope*, float, int*)>(0x10e9af0);
  const auto sway = o.fn<void(MSABI*)(RopeManager*, Rope*, float, const Vec3*, int, float)>(0xaaf1f0);

  long failed = 0, killed = 0, hand = 0, strandUpd = 0, swayed = 0, arrived = 0, fixed = 0, released = 0;
  long unitFailed[3] = {0, 0, 0};
  static Rope r0, rExe;
  static RopeManager m0, mExe;
  static HeroRope rec0[kRecords], recExe[kRecords];
  // Runs exe() and port() from the same inputs; true when the rope, manager, records and counts match.
  const auto check = [&](const char* what, long n, auto&& exe, auto&& port) {
    r0 = g_r, m0 = g_m;
    std::memcpy(rec0, g_rec, sizeof rec0);
    g_n = {};
    exe();
    const Counts nExe = g_n;
    rExe = g_r, mExe = g_m;
    std::memcpy(recExe, g_rec, sizeof recExe);
    g_r = r0, g_m = m0;
    std::memcpy(g_rec, rec0, sizeof rec0);
    g_n = {};
    port();
    rExe.fa14 = g_r.fa14;
    const bool same = nExe == g_n && std::memcmp(&rExe, &g_r, sizeof g_r) == 0 &&
                      std::memcmp(&mExe, &g_m, sizeof g_m) == 0 && std::memcmp(recExe, g_rec, sizeof recExe) == 0;
    if (!same) {
      std::printf("case %ld %s mismatch: kind %d flags %02x user %x slot %d fixed %u counts exe "
                  "%d/%d/%d/%d/%d/%d port %d/%d/%d/%d/%d/%d\n",
                  n, what, r0.kind, r0.flags, r0.user, r0.slot, r0.fixed_count, nExe.refresh, nExe.splat,
                  nExe.arrived, nExe.effects, nExe.release, nExe.velocity, g_n.refresh, g_n.splat, g_n.arrived,
                  g_n.effects, g_n.release, g_n.velocity);
      diff("rope", &rExe, &g_r, sizeof g_r, 12);
      diff("mgr", &mExe, &g_m, sizeof g_m, 4);
      diff("rec", recExe, g_rec, sizeof recExe, 8);
    }
    g_n = nExe;
    return same;
  };
  for (long n = 0; n < cases; n++) {
    Rng rng(uint64_t(n) + 1);
    float dt;
    make_case(rng, &dt);
    const int first = 1 + int(rng.next() % 4);
    const Vec3 up = rng.dir(), side = rng.dir(), near = rng.vec(10);
    const float amp = rng.uni(0, 1);
    const Rope start = g_r;
    const RopeManager mstart = g_m;
    static HeroRope recStart[kRecords];
    std::memcpy(recStart, g_rec, sizeof recStart);
    const auto reset = [&] {
      g_r = start, g_m = mstart;
      std::memcpy(g_rec, recStart, sizeof recStart);
    };
    if (g_r.count > first && unitFailed[0] < 4 &&
        !check("strands", n, [&] { strands(&g_m, &g_r, first, &up, &side); },
               [&] { Strands(g_m, g_r, first, up, side, g_calls); }))
      unitFailed[0]++;
    reset();
    int f1 = 2 + int(rng.next() % 2), f2 = f1;
    if (uint32_t(g_r.slot) > 10) {
    } else if (unitFailed[1] < 4 && !check("hand curve", n, [&] { handCurve(&g_m, &g_r, dt, &f1); },
                                    [&] { HandCurve(g_m, g_r, dt, &f2, g_calls); }))
      unitFailed[1]++;
    else if (f1 != f2 && unitFailed[1]++ < 4)
      std::printf("case %ld hand curve first exe %d port %d\n", n, f1, f2);
    reset();
    if (unitFailed[2] < 4 && !check("sway", n, [&] { sway(&g_m, &g_r, dt, &near, first, amp); },
                                    [&] { Sway(g_m, g_r, dt, near, first, g_calls); }))
      unitFailed[2]++;
    reset();

    if (!check("update", n, [&] { update(&g_m, &g_r, dt); }, [&] { UpdateRope(g_m, g_r, dt, g_calls); })) {
      if (++failed >= 8) break;
      continue;
    }
    killed += g_n.release > 0;
    released += (r0.flags & 0x22) != 0;
    arrived += g_n.arrived > 0;
    fixed += r0.fixed_count != 0 && g_n.release == 0;
    swayed += g_n.velocity > 0;
    hand += std::memcmp(r0.hand, g_r.hand, sizeof r0.hand) != 0;
    strandUpd += std::memcmp(&rec0[r0.index].strand, &g_rec[r0.index].strand, sizeof rec0[0].strand) != 0;
  }
  failed += unitFailed[0] + unitFailed[1] + unitFailed[2];
  std::printf("%ld cases, %ld failed; %ld killed, %ld released or retracting, %ld arrived, %ld fixed polylines, "
              "%ld sway motion, %ld hand curves, %ld strand updates\n",
              cases, failed, killed, released, arrived, fixed, swayed, hand, strandUpd);
  return failed ? 1 : 0;
}
