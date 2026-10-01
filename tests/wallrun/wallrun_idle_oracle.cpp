// Oracle test of HeroStateWallRunIdleLocal and HeroStateWallRunIdle (port/wallrun/idle.cpp): the original
// functions from Spider-Man2.exe with their engine calls patched to stubs, and the port, on random states.
// Compares the whole driver (0x248 bytes) or processor (0x190 bytes), the outputs and the call logs.
//   0x1418f80 frame (0xf331d0 stubbed), 0x1418cf0 back to the wall frame
//   0x1413e00 hover (AngleBetween and tanf 0x506fca7 real; components and 0x107dd60 stubbed)
//   0x14189e0 pull
//   0x1419350 motion through the batch 0x1418790 (vf20 0x1414470, MoveTowards, memset 0x3133b60 real; the
//     components, contacts 0x351f060, entity 0x28a8970, 0x352f760, 0x1414020, the feet 0x350d190 / 0x350d2f0 /
//     0x350d030 and the message calls stubbed)
//   0x1417f90 OnEnter (base 0x1414180, 0x3678b70, vf19 0x14142d0 real; input, stick, ability lock, 0x34d2e50,
//     0xf55f30, 0xf1ec40, 0x10ba910 and 0x3505f00 stubbed; the camera manager's bytes compared)
//   0x14182d0 CheckTransitions (vf21 0x1414570, vf22 0x1414610 and its ctors real; the button cache, the
//     transition manager's slots, 0xf509c0 and the request calls stubbed)
//   0x14186a0 OnExit (base 0x1414280 real; 0x119f330, the ability calls, 0xf20c50, 0x29ba730, 0x2a3eea0 stubbed)
//   0x1418800 batch (0x1415710, vf19, 0x3678de0 and 0x3678d40 real; 0x3536d00 and the send 0x3678e20 stubbed)
// The processor:
//   0x1417a10 OnEnter (base 0x1413870 and vf20 0x1413920 real; 0x34d2e50, 0x119f190, 0x119e1c0, 0x3673ad0 stubbed)
//   0x14138d0 OnExit, 0x1417be0 receiver (0x3674ba0 real; the message gets and MoverStandard_Move stubbed)
//   0x1417c30 / 0x1417d00 batches (0x3673e50 stubbed)
// Needs the game files. Usage: wallrun_idle_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/wallrun_base.h"
#include "msm2/wallrun_idle.h"
#include "oracle.h"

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
};

// NaNs with random payloads and signs, so operand order shows in which one survives.
float nan(Rng& r) { return FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffffu)); }
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY};
  const uint64_t i = r.next() % 10;
  return i == 9 ? nan(r) : k[i];
}
Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }
Vec3 ext3(Rng& r, Vec3 v) {
  if (r.chance(3)) return {ext(r), ext(r), ext(r)};
  if (r.chance(2)) (&v.x)[r.next() % 3] = nan(r);
  return v;
}
float maybe(Rng& r, float v) { return r.chance(3) ? ext(r) : v; }
float near(Rng& r, float v) {
  switch (r.next() % 4) {
    case 0: return v;
    case 1: return std::nextafter(v, INFINITY);
    case 2: return std::nextafter(v, -INFINITY);
    default: return maybe(r, r.uni(0, 2 * v));
  }
}

Vec3 cross(const Vec3& a, const Vec3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Mat4 rot(Rng& r) {
  const Vec3 a = unit(r), t = unit(r);
  const Vec3 b = Norm(cross(t, a)), c = cross(a, b);
  return {{{a.x, a.y, a.z, 0}, {b.x, b.y, b.z, 0}, {c.x, c.y, c.z, 0},
           {r.uni(-200, 200), r.uni(-20, 100), r.uni(-200, 200), 1}}};
}
const Mat4 kIdent = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

enum Call : uint32_t {
  kTis, kStick, kLock, kUnlock, kResolve, kEntity, kProbeSet, kC2d8Enter, kC2d8Exit, kMgrUpdate, kWallInfo, kDesc,
  kAssist, kJumpBtn, kConsume, kPressed, kFallReact, kJump, k7a0, kLedge, kCrawl, kFall, kLaunch, kYank, kRequest,
  kBaseExit, kSound, kContacts, kPlatVel, kClear, kFeet1, kFeet2, kFeet3, kParam, kSend, kUpdInit, kUpdSend,
  kAttach, kFlagsSet, kFlagsClear, kDetach, kA8, kAnimReq, kNearEnd, kMove
};

struct Ctx {
  std::vector<uint8_t> log[2];
  const void* self = nullptr;
  const uint8_t* base = nullptr;
  alignas(16) uint8_t cache[0x300] = {}, actor[0x90] = {}, tm[0xb20] = {}, mover[0x460] = {}, mgr[0xd40] = {};
  alignas(16) uint8_t went[0x10] = {}, gent[0x90] = {}, cfg_comp[0x10] = {}, cfg[0x100] = {}, cvc[0x10] = {};
  alignas(16) uint8_t plat[0x10] = {}, list[0x10] = {}, mstd[0x10] = {};
  alignas(16) uint8_t cam[2][0xd00] = {}, ability[0x10] = {}, a0[0x60] = {}, input[0x10] = {}, entry[0x10] = {},
                      c2d8[0x10] = {}, desc[0x40] = {}, udesc[0x40] = {}, a8[0x10] = {};
  alignas(16) float xform[0x20] = {};
  alignas(16) Mat4 actor_m{};
  alignas(16) WallRunProbe probe{}, pcomp{};
  const void* tm_vt[0x120] = {};
  const void* drv_vt[0x20] = {};
  const void* proc_vt[0x20] = {};
  const void* ability_vt[0x20] = {};
  const void* a8_vt[0x20] = {};
  // Entities: the wall (went, with the transform at [+0]) and the ground (gent, an actor).
  uint32_t wall_h = 0, ground_h = 0, handle = 0, self_h = 0, btn_id = 0;
  bool has_went = false, has_xform = false, has_gent = false, has_plat = false;
  // Actor components and the hero config.
  bool has_cfg_comp = false, has_cfg = false, has_cvc = false, has_list = false, has_pcomp = false;
  bool has_actor_m = false, has_mgr = false;
  int32_t contacts = 0;
  Vec3 pvel{}, mgr_feet{}, ledge{}, stick{};
  float clear = 0, tis = 0, stick_mag = 0;
  uint64_t next = 0;
  bool has_input = false, has_entry = false, held = false, has_probe = false, has_2d8 = false, has_ability = false;
  bool has_a8 = false;
  // The action message fields 0xcb86ef8f / 0xb37847ee, the update's 0xe3c752bb.
  bool msg_has[3] = {};
  uint8_t msg_idx[3] = {};
  WallRunIdleMessage msg{};
  // Transition results.
  bool locked = false, jump_btn = false, r_fallreact = false, r_jump[2] = {}, r_7a0 = false, r_ledge = false;
  bool r_crawl = false, r_fall = false, r_launch = false, r_yank = false, r_req = false, r_pressed = false;
  bool r_near_end = false;
  int n_jump[2] = {};
  struct {
    Vec3 point, normal, vel;
    uint32_t handle;
  } pend{};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) { val(who, uint32_t(k)); }
template <class T>
std::span<const uint8_t> bytes(const T& v) {
  return {reinterpret_cast<const uint8_t*>(&v), sizeof v};
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
void put_ptr(uint8_t* at, const void* p) {
  const uint64_t v = uint64_t(p);
  std::memcpy(at, &v, 8);
}
void clear_logs() {
  for (auto& l : c.log) l.clear();
  c.n_jump[0] = c.n_jump[1] = 0;
}

void log_request(int who, const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& vel, float speed,
                 float min_speed, uint32_t anim, float f1f8, float timer, const uint8_t* b6x) {
  call(who, kRequest), val(who, point), val(who, normal), val(who, handle), val(who, vel), val(who, speed);
  val(who, min_speed), val(who, anim), val(who, f1f8), val(who, timer);
  put_bytes(who, b6x, 0x9);
}
uint64_t desc_of(const char* name) {
  uint64_t h = 0xcbf29ce484222325ull;
  for (const char* p = name; *p; ++p) h = (h ^ uint8_t(*p)) * 0x100000001b3ull;
  return h;
}
void log_param(int who, uint32_t idx, const void* p, uint32_t size) {
  call(who, kParam), val(who, idx), val(who, size), put_bytes(who, p, size);
}
uint32_t param_idx(int k) { return c.msg_has[k] ? c.msg_idx[k] : 0xffffffffu; }

bool entity_xform(uint32_t h, Mat4* m, Vec3* s) {
  if (h != c.wall_h || !c.has_went || !c.has_xform) return false;
  std::memcpy(m, c.xform, sizeof *m);
  std::memcpy(s, c.xform + 0x1c, sizeof *s);
  return true;
}

struct ProcPort final : WallRunIdleRemoteCalls {
  uint32_t ResolveHandle(uint64_t ref) override {
    call(0, kResolve), val(0, ref);
    return c.handle;
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    call(0, kEntity), val(0, handle);
    return entity_xform(handle, m, s);
  }
  void MoverWallAttach(uint32_t handle) override { call(0, kAttach), val(0, handle); }
  void MoverFlagsSet() override { call(0, kFlagsSet); }
  void MoverFlagsClear() override { call(0, kFlagsClear); }
  void MoverWallDetach() override { call(0, kDetach), val(0, uint8_t(1)); }
  void ExitA8() override {
    if (c.has_a8) call(0, kA8), val(0, 4u);
  }
  void AnimRequest(uint32_t anim) override { call(0, kAnimReq), val(0, anim), val(0, -1.0f); }
  bool AnimNearEnd(float t) override {
    call(0, kNearEnd), val(0, t), val(0, 0u);
    return c.r_near_end;
  }
  void Move(const Vec3& disp, const Vec3& facing) override { call(0, kMove), val(0, disp), val(0, facing); }
};

struct Port final : WallRunIdleLocalCalls {
  bool RequestWallRun(const WallRunReentry& q) override {
    // +0x68..+0x70 with the ctor's zeros at +0x6b, +0x6d and +0x70.
    const uint8_t b[9] = {q.anim_start, q.anim_keep_clip, q.f6a, 0, q.f6c, 0, q.f2f2, q.flatten, 0};
    log_request(0, q.point, q.normal, q.handle, q.vel_dir, q.speed, q.min_speed, q.anim_override, 1e30f, q.timer238,
                b);
    return c.r_req;
  }
  float TimeInState() override {
    call(0, kTis);
    return c.tis;
  }
  bool CacheActionHeld(uint32_t hash) override {
    need(hash == 0x74465ea1);
    return c.has_input && c.has_entry && c.held;
  }
  Vec3 StickWorld(float* mag, float* angle) override {
    call(0, kStick), val(0, *mag), val(0, uint8_t(angle != nullptr));
    *mag = c.stick_mag;
    return c.stick;
  }
  void AbilityLock() override { call(0, kLock), val(0, 1u), val(0, 3u), val(0, 0.0f); }
  void CameraEnterFlags() override {
    c.cam[0][0xd0] |= 0x80;
    const uint32_t one = 1, two = 2;
    std::memcpy(c.cam[0] + 0x80, &one, 4);
    std::memcpy(c.cam[0] + 0x84, &two, 4);
  }
  uint32_t ResolveHandle(uint64_t ref) override {
    call(0, kResolve), val(0, ref);
    return c.handle;
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    call(0, kEntity), val(0, handle);
    return entity_xform(handle, m, s);
  }
  void ProbeSetWall(const Vec3& point, const Vec3& normal, const Vec3& disp) override {
    if (c.has_probe) call(0, kProbeSet), val(0, point), val(0, normal), val(0, disp), val(0, uint8_t(0));
  }
  void Cache2d8Enter() override {
    if (c.has_2d8) call(0, kC2d8Enter);
  }
  bool ManagerFeet(Vec3* v) override {
    if (!c.has_mgr) return false;
    call(0, kMgrUpdate);
    *v = c.mgr_feet;
    return true;
  }
  void WallInfo(const Vec3& normal, const Vec3& vel_dir) override { call(0, kWallInfo), val(0, normal), val(0, vel_dir); }
  uint64_t MessageDesc(const char* name) override {
    call(0, kDesc), put_bytes(0, name, std::strlen(name));
    return desc_of(name);
  }
  bool AssistLocked() override {
    call(0, kAssist);
    return c.locked;
  }
  uint32_t Tm7d0() override { return get<uint32_t>(c.tm + 0x7d0); }
  bool JumpButton() override {
    call(0, kJumpBtn);
    return c.jump_btn;
  }
  void JumpButtonConsume() override { call(0, kConsume), val(0, c.btn_id), val(0, 0.0f); }
  bool JumpPressed(float window) override {
    call(0, kPressed), val(0, uint8_t(1)), val(0, window);
    return c.r_pressed;
  }
  bool TryFallReact(const Vec3& point, const Vec3& normal) override {
    call(0, kFallReact), val(0, point), val(0, normal);
    return c.r_fallreact;
  }
  bool TryJump(const Vec3& vel_dir, const Vec3& normal, bool a, bool b) override {
    call(0, kJump), val(0, vel_dir), val(0, normal), val(0, uint8_t(a)), val(0, uint8_t(b));
    return c.r_jump[c.n_jump[0]++ & 1];
  }
  bool Try7a0(const Vec3& v) override {
    call(0, k7a0), val(0, uint8_t(1)), val(0, v);
    return c.r_7a0;
  }
  bool LedgePoint(Vec3* p) override {
    call(0, kLedge);
    *p = c.ledge;
    return c.r_ledge;
  }
  bool TransitionWallCrawl(const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& vel_dir) override {
    call(0, kCrawl), val(0, point), val(0, normal), val(0, handle), val(0, vel_dir);
    return c.r_crawl;
  }
  bool Fall(const Vec3& vel) override {
    call(0, kFall), val(0, vel), val(0, uint8_t(1)), val(0, 0u);
    return c.r_fall;
  }
  bool TryPointLaunch() override {
    call(0, kLaunch), val(0, 0x4000u), val(0, 0u);
    return c.r_launch;
  }
  bool TryYankCollectible() override {
    call(0, kYank);
    return c.r_yank;
  }
  void BaseExit() override { call(0, kBaseExit), val(0, c.next); }
  void AbilityUnlock() override {
    if (c.has_ability) call(0, kUnlock), val(0, 1u), val(0, 3u);
  }
  void Cache2d8Exit() override {
    if (c.has_2d8) call(0, kC2d8Exit);
  }
  void TimedLock(float t) override {
    if (c.has_ability) call(0, kLock), val(0, 0x16u), val(0, 2u), val(0, t);
  }
  void ExitSound() override {
    call(0, kSound), val(0, 0xbb51c20ull), val(0, 0x9d2744efu), val(0, c.self_h), val(0, 0ull), val(0, 0u);
    val(0, uint8_t(0)), val(0, 0ull), val(0, 0u), val(0, uint8_t(1)), val(0, 0.0f), val(0, 0.0f), val(0, 0ull);
    val(0, 0ull);
  }
  bool MoverOnGround() override { return c.mover[0x45d]; }
  uint32_t MoverGroundEntity() override { return get<uint32_t>(c.mover + 0x400); }
  float MoverGroundDist() override { return get<float>(c.mover + 0x440); }
  int32_t ContactCount() override {
    if (!c.has_cvc) return 0;
    call(0, kContacts);
    return c.has_list ? c.contacts : 0;
  }
  const void* Platform(uint32_t handle) override {
    call(0, kEntity), val(0, handle);
    return handle == c.ground_h && c.has_gent && c.has_plat ? c.plat : nullptr;
  }
  Vec3 PlatformVelocity(const void* platform) override {
    need(platform == c.plat);
    call(0, kPlatVel);
    return c.pvel;
  }
  float Clearance() override {
    call(0, kClear);
    return c.clear;
  }
  void Feet(const Vec3& v) override {
    call(0, kFeet1), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1)), val(0, uint8_t(0));
    call(0, kFeet2), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1));
    call(0, kFeet3), val(0, v), val(0, uint8_t(1)), val(0, 0.0f), val(0, uint8_t(1));
  }
  bool HeroConfigB0(float* v) override {
    if (!c.has_cfg_comp || !c.has_cfg) return false;
    *v = get<float>(c.cfg + 0xb0);
    return true;
  }
  const WallRunProbe* ProbeComponent() override { return c.has_pcomp ? &c.pcomp : nullptr; }
  const Mat4* ActorMatrix() override { return c.has_actor_m ? &c.actor_m : nullptr; }
  void SendAction(const WallRunIdleMessage& m) override {
    log_param(0, param_idx(0), &m.disp, 12);
    log_param(0, param_idx(1), &m.facing, 12);
    call(0, kSend);
  }
  double Now() override { return ts::Oracle::get().exe.ref<double>(0xc10e6e0); }
  void SendUpdate(float since) override {
    call(0, kUpdInit);
    log_param(0, param_idx(2), &since, 4);
    call(0, kUpdSend);
  }
};

// Driver stubs.
MSABI float s_tis(const void* self) {
  need(self == c.self);
  call(1, kTis);
  return c.tis;
}
MSABI void* s_input_entry(void* obj, const uint8_t* key) {
  need(obj == c.input && get<uint32_t>(key + 0x14) == 0x74465ea1);
  return c.has_entry ? c.entry : nullptr;
}
MSABI bool s_analog_above(void* obj, void* entry, int z) {
  need(obj == c.input && entry == c.entry && z == 0);
  return c.held;
}
MSABI Vec3* s_stick(Vec3* out, void*, float* mag, float* angle) {
  call(1, kStick), val(1, *mag), val(1, uint8_t(angle != nullptr));
  *mag = c.stick_mag;
  *out = c.stick;
  return out;
}
MSABI void s_lock(void* o, uint32_t a, uint32_t b, float f) {
  need(o == c.ability);
  call(1, kLock), val(1, a), val(1, b), val(1, f);
}
MSABI void s_unlock(void* o, uint32_t a, uint32_t b) {
  need(o == c.ability);
  call(1, kUnlock), val(1, a), val(1, b);
}
MSABI uint32_t* s_resolve(const uint64_t* ref, uint32_t* out) {
  call(1, kResolve), val(1, *ref);
  *out = c.handle;
  return out;
}
MSABI void* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  if (*h == c.wall_h) return c.has_went ? c.went : nullptr;
  if (*h == c.ground_h) return c.has_gent ? c.gent : nullptr;
  return nullptr;
}
const uint8_t* comp_at(const uint8_t* a) { return a + (get<uint16_t>(a + 0x88) ? 0x80 : 0x58); }
MSABI const void* s_comp(const uint8_t* at, const uint8_t* cls) {
  if (at == comp_at(c.gent)) {
    need(cls == c.base + 0xc22cbe0);
    return c.has_plat ? c.plat : nullptr;
  }
  need(at == comp_at(c.actor));
  if (cls == c.base + 0xb220220) return c.has_cfg_comp ? c.cfg_comp : nullptr;
  if (cls == c.base + 0xc22b880) return c.has_cvc ? c.cvc : nullptr;
  if (cls == c.base + 0xb1f48c0) return c.has_pcomp ? &c.pcomp : nullptr;
  need(cls == c.base + 0xc22b320);
  return c.mstd;
}
MSABI const void* s_config(const void* comp) {
  need(comp == c.cfg_comp);
  return c.has_cfg ? c.cfg : nullptr;
}
MSABI void s_probe_set(void* W, const Vec3* p, const Vec3* n, const Vec3* d, uint8_t z) {
  need(W == &c.probe);
  call(1, kProbeSet), val(1, *p), val(1, *n), val(1, *d), val(1, z);
}
MSABI void s_2d8_enter(void* p) {
  need(p == c.c2d8);
  call(1, kC2d8Enter);
}
MSABI void s_2d8_exit(void* p) {
  need(p == c.c2d8);
  call(1, kC2d8Exit);
}
MSABI void s_mgr_update(uint8_t* m) {
  need(m == c.mgr);
  call(1, kMgrUpdate);
  std::memcpy(m + 0xd24, &c.mgr_feet, 12);
}
MSABI void s_wall_info(const void* actor, const Vec3* n, const Vec3* v, const void* z) {
  need(actor == c.actor && z == nullptr);
  call(1, kWallInfo), val(1, *n), val(1, *v);
}
MSABI uint64_t s_desc(const char* name) {
  call(1, kDesc), put_bytes(1, name, std::strlen(name));
  return desc_of(name);
}
MSABI bool s_assist(const void* tm) {
  need(tm == c.tm);
  call(1, kAssist);
  return c.locked;
}
MSABI bool s_jump_btn(const void* tm) {
  need(tm == c.tm);
  call(1, kJumpBtn);
  return c.jump_btn;
}
MSABI uint32_t s_btn_id() { return c.btn_id; }
MSABI void s_consume(const void* tm, uint32_t id, float f) {
  need(tm == c.tm);
  call(1, kConsume), val(1, id), val(1, f);
}
MSABI bool s_pressed(const void* tm, uint8_t a, float w) {
  need(tm == c.tm);
  call(1, kPressed), val(1, a), val(1, w);
  return c.r_pressed;
}
MSABI bool s_fallreact(const void* tm, const Vec3* p, const Vec3* n) {
  need(tm == c.tm);
  call(1, kFallReact), val(1, *p), val(1, *n);
  return c.r_fallreact;
}
MSABI bool s_jump(const void* tm, const Vec3* v, const Vec3* n, uint8_t a, uint8_t b) {
  need(tm == c.tm);
  call(1, kJump), val(1, *v), val(1, *n), val(1, a), val(1, b);
  return c.r_jump[c.n_jump[1]++ & 1];
}
MSABI bool s_7a0(const void* tm, uint8_t a, const Vec3* v) {
  need(tm == c.tm);
  call(1, k7a0), val(1, a), val(1, *v);
  return c.r_7a0;
}
MSABI bool s_ledge(const void* W, Vec3* p) {
  need(W == &c.probe);
  call(1, kLedge);
  *p = c.ledge;
  return c.r_ledge;
}
MSABI bool s_crawl(const void* tm, const Vec3* p, const Vec3* n, uint32_t h, const Vec3* v) {
  need(tm == c.tm);
  call(1, kCrawl), val(1, *p), val(1, *n), val(1, h), val(1, *v);
  return c.r_crawl;
}
MSABI bool s_fall(const void* tm, const Vec3* v, uint8_t a, uint32_t b) {
  need(tm == c.tm);
  call(1, kFall), val(1, *v), val(1, a), val(1, b);
  return c.r_fall;
}
MSABI bool s_launch(const void* tm, uint32_t a, uint32_t b) {
  need(tm == c.tm);
  call(1, kLaunch), val(1, a), val(1, b);
  return c.r_launch;
}
MSABI bool s_yank(const void* tm) {
  need(tm == c.tm);
  call(1, kYank);
  return c.r_yank;
}
MSABI void* s_setpn(void* q, const Vec3* p, const Vec3* n, uint32_t h) {
  c.pend.point = *p, c.pend.normal = *n, c.pend.handle = h;
  return q;
}
MSABI void s_setvel(void*, const Vec3* v) { c.pend.vel = *v; }
MSABI bool s_request(const void* self, const uint8_t* cls, const uint8_t* q) {
  need(self == c.self && cls == c.base + 0xb25edc0);
  log_request(1, c.pend.point, c.pend.normal, c.pend.handle, c.pend.vel, get<float>(q + 0x54), get<float>(q + 0x58),
              get<uint32_t>(q + 0x5c), get<float>(q + 0x60), get<float>(q + 0x64), q + 0x68);
  return c.r_req;
}
MSABI void s_base_exit(const void* self, uint64_t next) {
  need(self == c.self);
  call(1, kBaseExit), val(1, next);
}
MSABI uint32_t* s_self_handle(const void* self, uint32_t* out) {
  need(self == c.self);
  *out = c.self_h;
  return out;
}
MSABI void s_sound(const uint8_t* sys, uint32_t hash, uint32_t h, uint64_t a3, uint32_t a4, uint8_t a5, uint64_t a6,
                   uint32_t a7, uint8_t a8, float a9, float a10, uint64_t a11, uint64_t a12) {
  call(1, kSound), val(1, uint64_t(sys - c.base)), val(1, hash), val(1, h), val(1, a3), val(1, a4), val(1, a5);
  val(1, a6), val(1, a7), val(1, a8), val(1, a9), val(1, a10), val(1, a11), val(1, a12);
}
MSABI const void* s_contacts(const void* comp, int32_t* n) {
  need(comp == c.cvc);
  call(1, kContacts);
  *n = c.contacts;
  return c.has_list ? c.list : nullptr;
}
MSABI Vec3* s_plat_vel(const void* comp, Vec3* out) {
  need(comp == c.plat);
  call(1, kPlatVel);
  *out = c.pvel;
  return out;
}
MSABI float s_clear(const void* cache) {
  need(cache == c.cache);
  call(1, kClear);
  return c.clear;
}
MSABI void s_feet1(const void* m, const Vec3* v, uint8_t a, float f, uint8_t b, uint8_t d) {
  need(m == c.mgr);
  call(1, kFeet1), val(1, *v), val(1, a), val(1, f), val(1, b), val(1, d);
}
MSABI void s_feet2(const void* m, const Vec3* v, uint8_t a, float f, uint8_t b) {
  need(m == c.mgr);
  call(1, kFeet2), val(1, *v), val(1, a), val(1, f), val(1, b);
}
MSABI void s_feet3(const void* m, const Vec3* v, uint8_t a, float f, uint8_t b) {
  need(m == c.mgr);
  call(1, kFeet3), val(1, *v), val(1, a), val(1, f), val(1, b);
}
MSABI const uint8_t* s_msg_idx(const uint8_t* p, uint32_t hash) {
  int k = -1;
  if (p == c.desc + 0x10) k = hash == 0xcb86ef8f ? 0 : hash == 0xb37847ee ? 1 : -1;
  if (p == c.udesc + 0x10) k = hash == 0xe3c752bb ? 2 : -1;
  need(k >= 0);
  return c.msg_has[k] ? &c.msg_idx[k] : nullptr;
}
MSABI void s_msg_set(void*, uint32_t idx, const void* p, uint32_t size) { log_param(1, idx, p, size); }
MSABI void s_send(const void* self, const uint64_t* msg) {
  need(self == c.self && *msg == uint64_t(c.desc));
  call(1, kSend);
}
MSABI void s_upd_init(uint64_t* msg, const void* actor, uint32_t z) {
  need(actor == c.actor && z == 0 && *msg == uint64_t(c.udesc));
  call(1, kUpdInit);
}
// The engine's send stamps the driver's message clock.
MSABI void s_upd_send(uint8_t* self, const uint64_t* msg) {
  need(self == c.self && *msg == uint64_t(c.udesc));
  call(1, kUpdSend);
  const float now = float(ts::Oracle::get().exe.ref<double>(0xc10e6e0));
  std::memcpy(self + 0x108, &now, 4);
}
MSABI void* s_memset(void* p, int v, size_t n) { return std::memset(p, v, n); }

// Processor stubs.
MSABI uint32_t* s_wall_attach(const void* self, uint32_t* out, uint32_t handle) {
  need(self == c.self);
  call(1, kAttach), val(1, handle);
  *out = 0;
  return out;
}
MSABI void s_flags_set(const void* actor) {
  need(actor == c.actor);
  call(1, kFlagsSet);
}
MSABI void s_flags_clear(const void* actor) {
  need(actor == c.actor);
  call(1, kFlagsClear);
}
MSABI void s_detach(const void* self, uint8_t flag) {
  need(self == c.self);
  call(1, kDetach), val(1, flag);
}
MSABI void s_a8(const void* o, uint32_t v) {
  need(o == c.a8);
  call(1, kA8), val(1, v);
}
MSABI void s_anim_req(const void* self, uint32_t anim, float f) {
  need(self == c.self);
  call(1, kAnimReq), val(1, anim), val(1, f);
}
MSABI bool s_near_end(const void* self, float t, uint32_t z) {
  need(self == c.self);
  call(1, kNearEnd), val(1, t), val(1, z);
  return c.r_near_end;
}
MSABI bool s_msg_get(const uint64_t* msg, uint32_t idx, void* dst, uint32_t size) {
  need(*msg == uint64_t(c.desc) && size == 12);
  need(idx == c.msg_idx[0] || idx == c.msg_idx[1]);
  std::memcpy(dst, idx == c.msg_idx[0] ? &c.msg.disp : &c.msg.facing, 12);
  return true;
}
MSABI void s_move(const void* m, const Vec3* disp, const Vec3* facing, uint32_t a, uint8_t b) {
  need(m == c.mstd && a == 0 && b == 0);
  call(1, kMove), val(1, *disp), val(1, *facing);
}

// Engine objects of the base OnEnter / OnExit.
void random_engine(Rng& r) {
  c.has_input = r.chance(90), c.has_entry = r.chance(90), c.held = r.chance(50);
  put_ptr(c.a0 + 0x50, c.has_input ? c.input : nullptr);
  c.stick = ext3(r, unit(r));
  c.stick_mag = maybe(r, r.uni(0, 1));
  c.has_probe = r.chance(80), c.has_2d8 = r.chance(60), c.has_ability = r.chance(80);
  put_ptr(c.cache + 0x290, c.has_probe ? &c.probe : nullptr);
  put_ptr(c.cache + 0x2d8, c.has_2d8 ? c.c2d8 : nullptr);
  put_ptr(c.cache + 0x60, c.has_ability ? c.ability : nullptr);
  for (auto& b : c.cam[1]) b = uint8_t(r.next());
  std::memcpy(c.cam[0], c.cam[1], sizeof c.cam[0]);
}
void restore_cache() {
  put_ptr(c.cache + 0x290, &c.probe);
  put_ptr(c.cache + 0x60, c.ability);
}

// The wall entity (frame), the actor and its components, the mover and the probe component.
void random_world(Rng& r, const WallRunIdleLocal& d) {
  c.has_went = r.chance(85), c.has_xform = r.chance(90);
  const Mat4 m = rot(r);
  std::memcpy(c.xform, &m, sizeof m);
  for (int j = 0; j < 3; ++j) c.xform[0x1c + j] = r.chance(5) ? ext(r) : r.uni(0.2f, 3.0f);
  put_ptr(c.went, c.has_xform ? c.xform : nullptr);
  c.handle = r.chance(80) ? c.wall_h : uint32_t(r.next());

  const uint16_t sel = r.chance(50) ? 0 : uint16_t(r.next());
  std::memcpy(c.actor + 0x88, &sel, 2);
  const uint16_t gsel = r.chance(50) ? 0 : uint16_t(r.next());
  std::memcpy(c.gent + 0x88, &gsel, 2);
  c.has_actor_m = r.chance(90);
  c.actor_m = rot(r);
  c.actor_m.r[3] = {d.point.x + r.uni(-1, 1), d.point.y + r.uni(-1, 1), d.point.z + r.uni(-1, 1), 1};
  put_ptr(c.actor, c.has_actor_m ? &c.actor_m : nullptr);
  c.has_cfg_comp = r.chance(90), c.has_cfg = r.chance(90);
  const float rad = r.chance(30) ? 0.5f : maybe(r, r.uni(0.1f, 1.5f));
  std::memcpy(c.cfg + 0xb0, &rad, 4);

  c.mover[0x45d] = uint8_t(r.chance(40) ? 0 : r.next());
  const uint32_t gh = r.chance(80) ? c.ground_h : uint32_t(r.next());
  std::memcpy(c.mover + 0x400, &gh, 4);
  const float gd = r.chance(30) ? (r.chance(50) ? 1.0f : -1.0f) : maybe(r, r.uni(-2, 2));
  std::memcpy(c.mover + 0x440, &gd, 4);
  c.has_gent = r.chance(80), c.has_plat = r.chance(70);
  c.pvel = ext3(r, unit(r) * r.uni(0, 3));
  if (r.chance(15)) c.pvel.y = r.chance(50) ? 0.0f : -0.0f;
  c.has_cvc = r.chance(80), c.has_list = r.chance(70);
  static const int32_t kN[] = {-1, 0, 0, 1, 3};
  c.contacts = kN[r.next() % 5];
  c.clear = r.chance(5) ? nan(r) : maybe(r, r.uni(0, 1));
  c.tis = r.chance(5) ? nan(r) : r.chance(20) ? near(r, 0.05f) : r.uni(0, 0.5f);

  c.has_pcomp = r.chance(85);
  WallRunProbe& P = c.pcomp;
  P.f11fd = uint8_t(r.chance(40) ? 0 : r.next());
  P.f11fe = uint8_t(r.chance(40) ? 0 : r.next());
  for (int j = 1; j < 3; ++j)
    P.slot[j] = ext3(r, {d.point.x + r.uni(-1, 1), d.point.y + r.uni(-1, 1), d.point.z + r.uni(-1, 1)});
  c.has_mgr = true;
  put_ptr(c.cache + 0xf0, c.mgr);
}

void random_driver(Rng& r, WallRunIdleLocal& d) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof d]>(d)) b = uint8_t(r.next());
  put_ptr(reinterpret_cast<uint8_t*>(&d), c.drv_vt);
  d.actor = uint64_t(c.actor);
  d.tm = uint64_t(c.tm);
  d.cache = uint64_t(c.cache);
  d.msgdesc = uint64_t(c.desc);
  d.update_desc = uint64_t(c.udesc);
  d.wall_handle = r.chance(85) ? c.wall_h : uint32_t(r.next());
  d.to_world = r.chance(15) ? kIdent : rot(r);
  d.to_local = r.chance(80) ? Inverse(d.to_world) : rot(r);
  d.l_point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
  d.l_normal = ext3(r, unit(r));
  if (r.chance(5)) d.l_normal = {d.l_normal.x, near(r, 0.0001f), d.l_normal.z};
  if (r.chance(3)) d.l_normal = {0, 0, 0};
  d.l_vel_dir = ext3(r, unit(r));
  if (r.chance(10)) d.l_vel_dir.y = r.chance(50) ? near(r, 0.5f) : near(r, 0.7f);
  d.l_feet = r.chance(30) ? Vec3{0, 0, 0} : ext3(r, unit(r) * r.uni(0, 0.5f));
  if (r.chance(10)) d.l_feet = {0, r.chance(50) ? -0.0f : 0.0f, r.chance(50) ? 1e-30f : 0.0f};
  d.point = ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)});
  d.normal = ext3(r, unit(r));
  if (r.chance(5)) d.normal.y = near(r, 0.0001f);
  d.vel_dir = ext3(r, unit(r));
  d.feet = r.chance(30) ? Vec3{0, 0, 0} : ext3(r, unit(r) * r.uni(0, 0.5f));
  d.hover = r.chance(20) ? 1e30f : r.chance(3) ? nan(r) : maybe(r, r.uni(0, 1));
  d.lock_time = r.chance(10) ? near(r, 0.0001f) : maybe(r, r.uni(0, 1));
  d.stick_time = r.chance(10) ? near(r, 0.12f) : maybe(r, r.uni(0, 0.3f));
  d.base_stick_mag = r.chance(10) ? near(r, 0.95f) : r.chance(10) ? near(r, 0.05f) : maybe(r, r.uni(0, 1));
  d.base_held = uint8_t(r.chance(50) ? 0 : r.next());
  d.leave = uint8_t(r.chance(70) ? 0 : r.next());
  d.exit_event = uint8_t(r.chance(50) ? 0 : r.next());
  d.time_scale = r.chance(10) ? nan(r) : r.chance(50) ? 1.0f : maybe(r, r.uni(0, 2));
  static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};
  d.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
}

void random_messages(Rng& r) {
  for (int j = 0; j < 3; ++j) c.msg_has[j] = !r.chance(5), c.msg_idx[j] = uint8_t(r.next());
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_idle_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x3673d70, (const void*)&s_tis},        {0x29e1050, (const void*)&s_input_entry},
      {0x29df9b0, (const void*)&s_analog_above}, {0x144e060, (const void*)&s_stick},
      {0x34d2e50, (const void*)&s_resolve},    {0x28a8970, (const void*)&s_entity},
      {0x29bd860, (const void*)&s_comp},       {0x29bea20, (const void*)&s_comp},
      {0x107dd60, (const void*)&s_config},     {0xf55f30, (const void*)&s_probe_set},
      {0xf1ec40, (const void*)&s_2d8_enter},   {0xf20c50, (const void*)&s_2d8_exit},
      {0x10ba910, (const void*)&s_mgr_update}, {0xf331d0, (const void*)&s_wall_info},
      {0x3505f00, (const void*)&s_desc},       {0x1138980, (const void*)&s_assist},
      {0x1138710, (const void*)&s_jump_btn},   {0x1136bc0, (const void*)&s_btn_id},
      {0x11396c0, (const void*)&s_consume},    {0x11389d0, (const void*)&s_pressed},
      {0xf509c0, (const void*)&s_ledge},       {0x14140a0, (const void*)&s_setpn},
      {0x14206e0, (const void*)&s_setvel},     {0x119fac0, (const void*)&s_request},
      {0x119f330, (const void*)&s_base_exit},  {0x29ba730, (const void*)&s_self_handle},
      {0x2a3eea0, (const void*)&s_sound},      {0x351f060, (const void*)&s_contacts},
      {0x352f760, (const void*)&s_plat_vel},   {0x1414020, (const void*)&s_clear},
      {0x350d190, (const void*)&s_feet1},      {0x350d2f0, (const void*)&s_feet2},
      {0x350d030, (const void*)&s_feet3},      {0x3093b20, (const void*)&s_msg_idx},
      {0x3505730, (const void*)&s_msg_set},    {0x3678bf0, (const void*)&s_send},
      {0x3536d00, (const void*)&s_upd_init},   {0x3678e20, (const void*)&s_upd_send},
      {0x119f190, (const void*)&s_wall_attach}, {0x119e1c0, (const void*)&s_flags_set},
      {0x119e210, (const void*)&s_flags_clear}, {0x119e140, (const void*)&s_detach},
      {0x3673ad0, (const void*)&s_anim_req},   {0x3673e50, (const void*)&s_near_end},
      {0x35051c0, (const void*)&s_msg_get},    {0x35145b0, (const void*)&s_move},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  o.exe.set_import("vcruntime140.dll!memset", (const void*)&s_memset);
  // The identity 0x14a019980 is filled at game start.
  std::memcpy(&o.exe.ref<float>(0xa019980), &kIdent, sizeof kIdent);

  c.tm_vt[0xb0 / 8] = (const void*)&s_fall;
  c.tm_vt[0x250 / 8] = (const void*)&s_yank;
  c.tm_vt[0x2c0 / 8] = (const void*)&s_jump;
  c.tm_vt[0x400 / 8] = (const void*)&s_launch;
  c.tm_vt[0x520 / 8] = (const void*)&s_crawl;
  c.tm_vt[0x638 / 8] = (const void*)&s_fallreact;
  c.tm_vt[0x7a0 / 8] = (const void*)&s_7a0;
  put_ptr(c.tm, c.tm_vt);
  c.drv_vt[0x98 / 8] = c.base + 0x14142d0;
  c.drv_vt[0xa0 / 8] = c.base + 0x1414470;
  c.drv_vt[0xa8 / 8] = c.base + 0x1414570;
  c.drv_vt[0xb0 / 8] = c.base + 0x1414610;
  c.proc_vt[0x90 / 8] = c.base + 0xc10650;
  c.proc_vt[0xa0 / 8] = c.base + 0x1413920;
  c.ability_vt[0x50 / 8] = (const void*)&s_lock;
  c.ability_vt[0x58 / 8] = (const void*)&s_unlock;
  put_ptr(c.ability, c.ability_vt);
  c.a8_vt[0x58 / 8] = (const void*)&s_a8;
  put_ptr(c.a8, c.a8_vt);
  put_ptr(c.cache + 0x60, c.ability);
  put_ptr(c.cache + 0xa0, c.a0);
  put_ptr(c.cache + 0xf0, c.mgr);
  put_ptr(c.cache + 0xf8, c.mover);
  put_ptr(c.cache + 0x108, c.cam[1]);
  put_ptr(c.cache + 0x290, &c.probe);
  c.wall_h = 0x1234567, c.ground_h = 0x2345678;

  auto o_frame = o.fn<MSABI void (*)(void*)>(0x1418f80);
  auto o_tolocal = o.fn<MSABI void (*)(void*)>(0x1418cf0);
  auto o_hover = o.fn<MSABI float (*)(const void*, const Vec3*, const Vec3*, float)>(0x1413e00);
  auto o_pull = o.fn<MSABI Vec3* (*)(const void*, Vec3*, float)>(0x14189e0);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1417f90);
  auto o_ct = o.fn<MSABI bool (*)(void*)>(0x14182d0);
  auto o_exit = o.fn<MSABI void (*)(void*, uint64_t)>(0x14186a0);
  auto o_batch = o.fn<MSABI void (*)(void* const*, int, float)>(0x1418790);
  auto o_batch_b = o.fn<MSABI void (*)(void* const*, int, float)>(0x1418800);
  auto o_p_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1417a10);
  auto o_p_exit = o.fn<MSABI void (*)(void*, uint64_t)>(0x14138d0);
  auto o_p_recv = o.fn<MSABI void (*)(void*, const uint64_t*)>(0x1417be0);
  auto o_p_anim = o.fn<MSABI void (*)(void* const*, int, float)>(0x1417c30);
  auto o_p_frame = o.fn<MSABI void (*)(void* const*, int, float)>(0x1417d00);

  int n_still = 0, n_up = 0, n_ct = 0, n_req = 0, n_fall = 0, n_crawl = 0, n_sent = 0, n_upd = 0;
  int n_side = 0, n_next = 0;
  auto has_call = [](Call kc) {
    for (size_t j = 0; j + 4 <= c.log[1].size(); ++j)
      if (get<uint32_t>(&c.log[1][j]) == kc) return true;
    return false;
  };
  static Port port;
  static ProcPort pport;
  for (int i = 0; i < n; ++i) {
    alignas(16) WallRunIdleLocal d;
    random_driver(r, d);
    random_world(r, d);
    random_messages(r);
    o.exe.ref<double>(0xc10e6e0) = (r.chance(10) ? r.uni(0, 1e6f) : r.uni(0, 1000)) + double(r.uni(0, 1)) * 1e-4;

    // 0x1418f80 and 0x1418cf0.
    {
      WallRunIdleLocal a = d, b = d;
      clear_logs();
      c.self = &a;
      o_frame(&a);
      IdleFrame(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1418f80 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1418f80 calls", i);
      a = d, b = d;
      o_tolocal(&a);
      IdleToLocal(b);
      k.eq_bytes(bytes(b), bytes(a), "0x1418cf0 driver", i);
    }

    // 0x1413e00 with the motion's 0.65 or a random factor.
    {
      const float kf = r.chance(70) ? 0.65f : maybe(r, r.uni(0, 2));
      clear_logs();
      const float ha = o_hover(c.actor, &d.point, &d.normal, kf);
      const float hb = Hover(d.point, d.normal, kf, port);
      k.eq_bytes(bytes(hb), bytes(ha), "0x1413e00", i);
    }

    // 0x14189e0; sometimes with the actor exactly at the target.
    {
      const float dt = r.chance(5) ? ext(r) : r.uni(0, 0.1f);
      if (r.chance(5) && c.has_actor_m) {
        const sf h = Hover(d.point, d.normal, 0.65f, port);
        const float nx = d.normal.x, nz = d.normal.z;
        const sf m = fmax_sse(fmax_sse(fabs_bits(sf(nz)), sf(0.0f)), fabs_bits(sf(nx)));
        sf fx = nx, fz = nz;
        if (m > sf(0.0f)) {
          const sf s = sf(1.0f) / m, za = s * sf(nz), xb = s * sf(nx);
          const sf q = sf(1.0f) / sqrt_ss(za * za + xb * xb);
          fx = q * xb, fz = q * za;
        }
        c.actor_m.r[3] = {float(fx * h + sf(d.point.x)), d.point.y, float(fz * h + sf(d.point.z)), 1};
      }
      Vec3 oa{-7, -7, -7};
      clear_logs();
      c.self = &d;
      o_pull(&d, &oa, dt);
      const Vec3 ob = IdlePull(d, dt, port);
      k.eq_bytes(bytes(ob), bytes(oa), "0x14189e0", i);
      n_still += oa.y == 0 && oa.z == 0;
    }

    // 0x1418790 over three copies of the driver with their own flags and time scales, one driver per call.
    {
      WallRunIdleLocal a[3], b[3];
      void* ap[3];
      const float dt = r.chance(5) ? nan(r) : r.chance(3) ? ext(r) : r.uni(0, 0.1f);
      for (int j = 0; j < 3; ++j) {
        random_driver(r, a[j]);
        b[j] = a[j];
        ap[j] = &a[j];
      }
      c.held = r.chance(50), c.has_input = r.chance(90), c.has_entry = r.chance(90);
      put_ptr(c.a0 + 0x50, c.has_input ? c.input : nullptr);
      c.stick = ext3(r, unit(r));
      c.stick_mag = maybe(r, r.uni(0, 1));
      clear_logs();
      for (int j = 0; j < 3; ++j) {
        c.self = &a[j];
        o_batch(&ap[j], 1, dt);
        c.self = &b[j];
        IdleUpdate(b[j], dt, port);
      }
      for (int j = 0; j < 3; ++j) k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x1418790 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1418790 calls", i);
      n_sent += has_call(kSend);

      // 0x1418800 on the drivers the batch above left.
      for (int j = 0; j < 3; ++j) {
        switch (r.next() % 5) {
          case 0: a[j].msg_time = -1.0f; break;
          case 1: a[j].msg_time = std::nanf(""); break;
          case 2: a[j].msg_time = float(o.exe.ref<double>(0xc10e6e0) - r.uni(99.9f, 100.1f)); break;
          case 3: a[j].msg_time = float(o.exe.ref<double>(0xc10e6e0) - 0.25); break;
          default: a[j].msg_time = float(o.exe.ref<double>(0xc10e6e0) - r.uni(0, 0.5f));
        }
        b[j] = a[j];
      }
      c.tis = r.chance(10) ? near(r, 0.005f) : r.uni(0, 0.1f);
      clear_logs();
      for (int j = 0; j < 3; ++j) {
        c.self = &a[j];
        o_batch_b(&ap[j], 1, r.uni(0, 0.1f));
        c.self = &b[j];
        IdleRefresh(b[j], port);
      }
      for (int j = 0; j < 3; ++j) k.eq_bytes(bytes(b[j]), bytes(a[j]), "0x1418800 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1418800 calls", i);
      n_upd += has_call(kUpdSend);
    }

    // 0x1417f90.
    {
      random_engine(r);
      c.has_ability = true;
      put_ptr(c.cache + 0x60, c.ability);
      c.has_mgr = r.chance(85);
      put_ptr(c.cache + 0xf0, c.has_mgr ? c.mgr : nullptr);
      c.mgr_feet = r.chance(20) ? Vec3{0, 0, 0} : ext3(r, unit(r) * r.uni(0, 0.5f));
      alignas(8) WallRunIdleRequest q;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
      q.point = ext3(r, {r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)});
      q.normal = ext3(r, unit(r));
      q.vel_dir = ext3(r, unit(r));
      if (r.chance(10)) q.vel_dir.y = near(r, 0.7f);
      if (r.chance(5)) q.normal = {0, q.normal.y, 0};
      WallRunIdleLocal a = d, b = d;
      clear_logs();
      c.self = &a;
      o_enter(&a, &q);
      c.self = &b;
      IdleOnEnter(b, q, port);
      k.eq_bytes(bytes(b), bytes(a), "0x1417f90 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1417f90 calls", i);
      k.eq_bytes(c.cam[0], c.cam[1], "0x1417f90 camera", i);
      n_up += a.vel_dir.y == 1.0f;
      restore_cache();
      put_ptr(c.cache + 0xf0, c.mgr);
    }

    // 0x14182d0.
    {
      WallRunProbe& W = c.probe;
      W.valid = uint8_t(r.chance(80) ? 1 + r.next() % 255 : 0);
      W.wall_handle = uint32_t(r.next());
      W.normal = ext3(r, Norm({r.uni(-1, 1), r.uni(-0.3f, 0.3f), r.uni(-1, 1)}));
      W.point = ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)});
      W.has_top = uint8_t(r.chance(50) ? 0 : r.next());
      W.top_gap = r.chance(10) ? 2.3f : maybe(r, r.uni(0, 5));
      WallRunReentryTm tm;
      tm.dir = ext3(r, unit(r));
      tm.time = r.chance(40) ? r.uni(0, 1) : r.chance(50) ? 0.0f : maybe(r, -r.uni(0, 1));
      std::memcpy(c.tm + 0xb04, &tm.dir, 12);
      std::memcpy(c.tm + 0xb10, &tm.time, 4);
      const uint32_t f7d0 = uint32_t(r.next()) & (r.chance(50) ? ~0x100u : ~0u);
      std::memcpy(c.tm + 0x7d0, &f7d0, 4);
      c.locked = r.chance(30), c.jump_btn = r.chance(40);
      c.r_fallreact = r.chance(10), c.r_jump[0] = r.chance(15), c.r_jump[1] = r.chance(50), c.r_7a0 = r.chance(15);
      c.r_ledge = r.chance(50), c.r_crawl = r.chance(50), c.r_fall = r.chance(50), c.r_launch = r.chance(20);
      c.r_yank = r.chance(15), c.r_req = r.chance(60), c.r_pressed = r.chance(50);
      c.ledge = ext3(r, unit(r));
      c.btn_id = uint32_t(r.next());
      WallRunIdleLocal a = d, b = d;
      clear_logs();
      c.self = &a;
      const bool ra = o_ct(&a);
      c.self = &b;
      const bool rb = IdleCheckTransitions(b, W, tm, port);
      k.eq_u32(rb, ra, "0x14182d0 result", i);
      k.eq_bytes(bytes(b), bytes(a), "0x14182d0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x14182d0 calls", i);
      n_ct += ra;
      n_req += has_call(kRequest);
      n_fall += has_call(kFall);
      n_crawl += has_call(kCrawl);
    }

    // 0x14186a0.
    {
      random_engine(r);
      c.next = r.next();
      c.self_h = uint32_t(r.next());
      WallRunIdleLocal a = d;
      clear_logs();
      c.self = &a;
      o_exit(&a, c.next);
      IdleOnExit(d, port);
      k.eq_bytes(bytes(a), bytes(d), "0x14186a0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x14186a0 calls", i);
      k.eq_bytes(c.cam[0], c.cam[1], "0x14186a0 camera", i);
      restore_cache();
    }

    // The processor.
    {
      alignas(16) WallRunIdleRemote p;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof p]>(p)) b = uint8_t(r.next());
      put_ptr(reinterpret_cast<uint8_t*>(&p), c.proc_vt);
      p.actor = uint64_t(c.actor);
      p.cache = uint64_t(c.cache);
      p.time_scale = r.chance(50) ? 1.0f : r.uni(0, 2);
      static const uint8_t kFlags[] = {0, 1, 2, 3, 0x81, 0xfd};
      p.batch_flags = r.chance(80) ? 1 : kFlags[r.next() % 6];
      c.has_a8 = r.chance(70);
      put_ptr(c.cache + 0xa8, c.has_a8 ? c.a8 : nullptr);
      c.r_near_end = r.chance(60);

      alignas(8) WallRunIdleRequest q;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
      q.normal = ext3(r, unit(r));
      q.vel_dir = ext3(r, unit(r));
      if (r.chance(15)) q.vel_dir.y = near(r, 0.7f);
      if (r.chance(5)) q.normal = q.vel_dir;
      {
        WallRunIdleRemote a = p, b = p;
        clear_logs();
        c.self = &a;
        o_p_enter(&a, &q);
        c.self = &b;
        IdleProcEnter(b, q, pport);
        k.eq_bytes(bytes(b), bytes(a), "0x1417a10 processor", i);
        k.eq_bytes(c.log[0], c.log[1], "0x1417a10 calls", i);
        n_side += a.anim == 0x8675ac51;
        p = a;
      }
      {
        WallRunIdleRemote a = p;
        clear_logs();
        c.self = &a;
        o_p_exit(&a, r.next());
        IdleProcExit(pport);
        k.eq_bytes(bytes(a), bytes(p), "0x14138d0 processor", i);
        k.eq_bytes(c.log[0], c.log[1], "0x14138d0 calls", i);
      }
      {
        c.msg.disp = ext3(r, unit(r));
        c.msg.facing = ext3(r, unit(r));
        c.msg_idx[0] = 3, c.msg_idx[1] = 7, c.msg_has[0] = c.msg_has[1] = true;
        const uint64_t msg = uint64_t(c.desc);
        WallRunIdleRemote a = p;
        clear_logs();
        c.self = &a;
        o_p_recv(&a, &msg);
        IdleProcReceive(c.msg, pport);
        k.eq_bytes(bytes(a), bytes(p), "0x1417be0 processor", i);
        k.eq_bytes(c.log[0], c.log[1], "0x1417be0 calls", i);
      }
      {
        if (r.chance(30)) p.anim = p.next_anim;
        WallRunIdleRemote a = p, b = p;
        void* ap = &a;
        clear_logs();
        c.self = &a;
        o_p_anim(&ap, 1, r.uni(0, 0.1f));
        c.self = &b;
        IdleProcAnim(b, pport);
        k.eq_bytes(bytes(b), bytes(a), "0x1417c30 processor", i);
        k.eq_bytes(c.log[0], c.log[1], "0x1417c30 calls", i);
        n_next += has_call(kAnimReq);
        b = a;
        clear_logs();
        o_p_frame(&ap, 1, r.uni(0, 0.1f));
        c.self = &b;
        IdleProcFrame(b, pport);
        k.eq_bytes(bytes(b), bytes(a), "0x1417d00 processor", i);
        k.eq_bytes(c.log[0], c.log[1], "0x1417d00 calls", i);
      }
      put_ptr(c.cache + 0xa8, nullptr);
    }
  }
  std::fprintf(stderr,
               "%d cases: %d still pulls, %d action messages, %d update messages, %d up at enter, %d transitions "
               "(%d wall runs, %d falls, %d crawls), %d side anims, %d next anims\n",
               n, n_still, n_sent, n_upd, n_up, n_ct, n_req, n_fall, n_crawl, n_side, n_next);
  return k.report();
}
