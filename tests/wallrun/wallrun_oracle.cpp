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
WallRunAngleConfig g_lane_angle;
alignas(16) uint8_t g_lane_holder[0x10];
MSABI const void* cfg_angle(void* holder, uint8_t) { return holder == g_lane_holder ? &g_lane_angle : &g_angle; }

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
  bool has_vol = false, vol_limits = false;
  float vol_angle = 0, time_in_phase = 0;
  alignas(16) Mat4 cam{};
  bool has_markup_comp = false, has_markup = false, has_record = false;
  alignas(16) uint8_t markup_comp[0x10] = {}, markup[0x20] = {}, record[0x10] = {};
  Vec3 forward{};
  bool has_input = false, entry_run = false, entry_act = false, held_run = false, held_act = false;
  bool assist_active = false, assist_held = false, cache_markup = false;
  alignas(16) uint8_t input_obj[0x10] = {}, entries[2][0x10] = {}, owner[0x100] = {}, cmarkup[0x10] = {};
  Vec3 stick{};
  float stick_mag = 0, stick_angle = 0, input_query = 0, vol_floor = 0;
  alignas(16) Mat4 camera{};
  float anim_time = 0, state_dt = 0;
  Vec3 root_motion{}, facing_set{};
  bool facing_ok = false, facing_writes = false;
  // Facing requests seen: [0] port, [1] original.
  int n_req[2] = {};
  uint8_t req[2][0x1b] = {};
  // 0xf331d0 calls seen: [0] port, [1] original.
  int n_info[2] = {};
  Vec3 info[2][3] = {};
  // Motion: side record (+0 handle, f4, f8, fc) and the slot 0x28a8970 returns for it.
  bool has_side = false, side_has_matrix = false, vol_up_ok = false;
  alignas(16) uint8_t side_rec[0x10] = {};
  alignas(16) Mat4 side_matrix{};
  uint64_t side_slot = 0;
  float vol_up = 0;
  // [0] port, [1] original.
  alignas(16) WallRunMover mover[2]{};
  alignas(16) uint8_t cam_mgr[2][0x1000] = {};
  alignas(16) uint8_t mover_mgr[0xd40] = {};
  int n_feet[2] = {};
  Vec3 feet[2][3] = {};
  static constexpr uint32_t kMsgHash[9] = {0xcb86ef8f, 0x7786b7be, 0x3b88625d, 0x8c21510c, 0xbcb74ebf,
                                           0xfaf1bd0,  0x557ddd2b, 0xc6d5613e, 0xb37847ee};
  bool msg_has[9] = {};
  uint8_t msg_idx[9] = {};
  struct Param {
    uint32_t idx, size;
    uint8_t bytes[12];
  };
  int n_param[2] = {}, n_sent[2] = {};
  Param params[2][9] = {};
  // OnEnter. [0] port, [1] original.
  bool has_input_a0 = false, wall_has_xf = false, has_probe = true, has_2d8 = false, has_mm = true, cam_busy = false;
  alignas(16) uint8_t cache_a0[0x60] = {}, wall_xf[0x80] = {}, c2d8[2][0x250] = {}, wcomp[2][0x400] = {};
  uint32_t handle_id = 0;
  uint8_t assist_sel = 0;
  Vec3 mover_vel{};
  alignas(16) Mat4 enter_cam{};
  uint64_t ref_seen[2] = {};
  int n_anim[2] = {}, n_wall[2] = {}, n_2d8[2] = {}, n_mm[2] = {}, n_sound[2] = {}, n_camdir[2] = {};
  Vec3 wall_args[2][2][3] = {}, cam_dir[2] = {};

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
  bool HasVolume() override { return has_vol; }
  uint32_t VolumeAnim() override { return vol_anim; }
  bool VolumeLimitsAngle() override { return vol_limits; }
  float VolumeAngle() override { return vol_angle; }
  float TimeInPhase() override { return time_in_phase; }
  const WallRunAngleConfig& AngleConfig(uint8_t) override { return g_angle; }
  const WallRunAngleConfig& LaneAngleConfig(uint8_t) override { return g_lane_angle; }
  Mat4 LaneCamera() override { return cam; }
  LaneMarkup Markup() override {
    LaneMarkup m{};
    if (!has_markup_comp || !has_markup) return m;
    m.markup = true;
    m.record = has_record;
    std::memcpy(&m.angle, record + 8, 4);
    return m;
  }
  Vec3 ActorForward() override { return forward; }
  bool ActionHeld(uint32_t hash) override {
    if (!has_input) return false;
    if (hash == 0x74465ea1) return entry_run && held_run;
    if (hash == 0x5f911068) return entry_act && held_act;
    std::abort();
  }
  bool AssistActive() override { return assist_active; }
  bool AssistHeld() override { return assist_held; }
  Vec3 StickWorld(float* mag, float* angle) override {
    *mag = stick_mag;
    if (angle) *angle = stick_angle;
    return stick;
  }
  float InputQuery() override { return input_query; }
  float VolumeStickFloor() override { return vol_floor; }
  Mat4 CameraMatrix() override { return camera; }
  CacheMarkup BackOffMarkup() override {
    CacheMarkup m{};
    m.found = cache_markup && has_markup;
    m.back_off = record[0xe];
    return m;
  }
  uint8_t HeroA0() override { return hchar[0xa0]; }
  uint8_t HeroA8() override { return hchar[0xa8]; }
  float AnimTime() override { return anim_time; }
  bool RequestFacing(Vec3* facing, const FacingRequest& r) override { return facing_request(0, facing, &r); }
  float StateDt() override { return state_dt; }
  Vec3 RootMotion() override { return root_motion; }
  void WallInfo(const Vec3& normal, const Vec3& vel_dir, const Vec3& dir) override {
    wall_info(0, &normal, &vel_dir, &dir);
  }
  double GameDt() override { return ts::Oracle::get().exe.ref<double>(0xc10e6e8); }
  bool ReadSideRecord(SideRecord* s) override {
    if (!has_side) return false;
    std::memcpy(s, side_rec + 4, 12);
    return true;
  }
  Vec3 SideAxis() override {
    if (!side_has_matrix) return {1.0f, 0.0f, 0.0f};
    return {side_matrix.r[0].x, side_matrix.r[0].y, side_matrix.r[0].z};
  }
  bool VolumeUpSpeed(float* v) override {
    *v = vol_up;
    return vol_up_ok;
  }
  void MoverClearFlag() override { mover[0].flags154 &= ~1u; }
  void MoverFeet(const Vec3& v) override {
    for (Vec3& f : feet[0]) f = v;
    n_feet[0] += 3;
  }
  void CameraPush(const Vec3& v) override {
    std::memcpy(cam_mgr[0] + 0x13c, &v, 12);
    std::memset(cam_mgr[0] + 0x148, 0, 2);
  }
  void CameraClearE64() override { cam_mgr[0][0xe64] = 0; }
  void SendMotion(const WallRunMessage& m) override {
    param(0, 0xcb86ef8f, &m.disp, 12);
    param(0, 0x7786b7be, &m.f21c, 1);
    param(0, 0x3b88625d, &m.normal, 12);
    param(0, 0x8c21510c, &m.vel_dir, 12);
    param(0, 0xbcb74ebf, &m.side_left, 4);
    param(0, 0xfaf1bd0, &m.anim_hash, 4);
    param(0, 0x557ddd2b, &m.f1f6, 1);
    param(0, 0xc6d5613e, &m.f1f0, 4);
    if (m.turned) param(0, 0xb37847ee, &m.facing, 12);
    ++n_sent[0];
  }
  bool CacheActionHeld(uint32_t hash) override {
    if (!has_input_a0) return false;
    if (hash == 0x74465ea1) return entry_run && held_run;
    std::abort();
  }
  void AbilityLock() override { ++n_anim[0]; }
  void CameraEnterFlags() override {
    cam_mgr[0][0xd0] |= 0x80;
    uint32_t one = 1, two = 2;
    std::memcpy(cam_mgr[0] + 0x80, &one, 4);
    std::memcpy(cam_mgr[0] + 0x84, &two, 4);
  }
  uint32_t ResolveHandle(uint64_t ref) override {
    ref_seen[0] = ref;
    return handle_id;
  }
  bool WallTransform(uint32_t, Mat4* m, Vec3* s) override {
    if (!entity_live || !wall_has_xf) return false;
    std::memcpy(m, wall_xf, 64);
    std::memcpy(s, wall_xf + 0x70, 12);
    return true;
  }
  void ProbeSetWall(const Vec3& p, const Vec3& n, const Vec3& d) override {
    if (has_probe) probe_set(0, &p, &n, &d);
  }
  void Cache2d8Enter() override { n_2d8[0] += has_2d8; }
  bool ManagerVelocity(Vec3* v) override {
    if (!has_mm) return false;
    ++n_mm[0];
    std::memcpy(v, mover_mgr + 0xd24, 12);
    return true;
  }
  uint8_t AssistSelector() override { return assist_sel; }
  Vec3 MoverVelocity() override { return mover_vel; }
  float WallInfoF128() override {
    float f;
    std::memcpy(&f, wcomp[0] + 0x128, 4);
    return f;
  }
  void ImpactSound() override { ++n_sound[0]; }
  void Cache2d8Mode() override {
    uint32_t two = 2;
    if (has_2d8) std::memcpy(c2d8[0] + 0x240, &two, 4);
  }
  Mat4 CameraEnter(const Vec3& v) override {
    if (!cam_busy) cam_dir[0] = v, ++n_camdir[0];
    return enter_cam;
  }
  void CameraSetE64() override { cam_mgr[0][0xe64] = 1; }
  float EnterWallInfo(const Vec3& n, const Vec3& v) override {
    std::memcpy(wcomp[0] + 0x104, &n, 12);
    std::memcpy(wcomp[0] + 0x110, &v, 12);
    float f;
    std::memcpy(&f, wcomp[0] + 0x3bc, 4);
    return f;
  }
  SpeedConfigs Configs(uint8_t, uint8_t) override { return {&g_a, &g_b, &g_run, &g_angle}; }

  void probe_set(int who, const Vec3* p, const Vec3* n, const Vec3* d) {
    if (n_wall[who] == 2) std::abort();
    Vec3* a = wall_args[who][n_wall[who]++];
    a[0] = *p, a[1] = *n, a[2] = *d;
  }

  const uint8_t* msg_index(uint32_t hash) {
    for (int i = 0; i < 9; ++i)
      if (kMsgHash[i] == hash) return msg_has[i] ? &msg_idx[i] : nullptr;
    std::abort();
  }
  void param(int who, uint32_t hash, const void* p, uint32_t size) {
    const uint8_t* ix = msg_index(hash);
    record_param(who, ix ? *ix : 0xffffffffu, p, size);
  }
  void record_param(int who, uint32_t idx, const void* p, uint32_t size) {
    if (n_param[who] == 9 || size > 12) std::abort();
    Param& q = params[who][n_param[who]++];
    q.idx = idx, q.size = size;
    std::memcpy(q.bytes, p, size);
  }

  void wall_info(int who, const Vec3* n, const Vec3* v, const Vec3* d) {
    ++n_info[who];
    info[who][0] = *n, info[who][1] = *v, info[who][2] = *d;
  }
  bool facing_request(int who, Vec3* facing, const void* r) {
    ++n_req[who];
    std::memcpy(req[who], r, sizeof req[who]);
    if (facing_writes) *facing = facing_set;
    return facing_ok;
  }
};
OracleWorld g_w;

MSABI void s_wall_info(void* actor, const Vec3* n, const Vec3* v, const Vec3* d) {
  if (actor != g_w.actor) std::abort();
  g_w.wall_info(1, n, v, d);
}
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
MSABI bool s_vol_limits(void*) { return g_w.vol_limits; }
MSABI float s_vol_angle(void*) { return g_w.vol_angle; }
MSABI float s_time_in_phase(void*, int) { return g_w.time_in_phase; }
MSABI void s_cam_vf80(void*, Mat4* m) { *m = g_w.cam; }
const void* g_cam_vtable[0x20] = {};
struct CamObject {
  const void* const* vtable = g_cam_vtable;
} g_cam_object;
MSABI void* s_markup(void*, uint64_t type) {
  if (type != 0x14b262da0) std::abort();
  return g_w.has_markup ? g_w.markup : nullptr;
}
MSABI void* s_record(void*) { return g_w.has_record ? g_w.record : nullptr; }
MSABI void* s_input_entry(void* obj, const uint8_t* key) {
  if (obj != g_w.input_obj) std::abort();
  uint32_t hash;
  std::memcpy(&hash, key + 0x14, 4);
  if (hash == 0x74465ea1) return g_w.entry_run ? g_w.entries[0] : nullptr;
  if (hash == 0x5f911068) return g_w.entry_act ? g_w.entries[1] : nullptr;
  std::abort();
}
MSABI bool s_analog_above(void*, void* entry, int) {
  if (entry == g_w.entries[0]) return g_w.held_run;
  if (entry == g_w.entries[1]) return g_w.held_act;
  std::abort();
}
MSABI bool s_assist_active(void*) { return g_w.assist_active; }
MSABI bool s_assist_held(void*) { return g_w.assist_held; }
MSABI Vec3* s_stick_world(Vec3* out, void*, float* mag, float* angle) {
  *mag = g_w.stick_mag;
  if (angle) *angle = g_w.stick_angle;
  *out = g_w.stick;
  return out;
}
MSABI float s_input_query(void*, float, uint32_t, uint32_t, uint32_t) { return g_w.input_query; }
MSABI float s_vol_floor(void*) { return g_w.vol_floor; }
MSABI void* s_camera(void*, Mat4* m, int, int, uint8_t) {
  *m = g_w.camera;
  return m;
}
MSABI void* s_3967b0(void*, uint8_t* buf) {
  std::memcpy(buf + 0x20, &g_w.forward, 12);
  return buf;
}

MSABI float s_tis(void*) { return g_w.tis; }
MSABI const Vec3* s_pos(void*) { return &g_w.pos; }
MSABI bool s_locked(void*) { return g_w.locked; }
MSABI void* s_component(void*, uint64_t type) {
  if (type == 0x14b1f4dc0) return &g_w.assistant;
  if (type == 0x14c22b880) return g_w.has_resolver ? g_w.resolver : nullptr;
  if (type == 0x14b220220) return g_lane_holder;
  if (type == 0x14b21fd70) return &g_cam_object;
  if (type == 0x14c20f1e0) return g_w.has_markup_comp ? g_w.markup_comp : nullptr;
  std::fprintf(stderr, "component %llx\n", (unsigned long long)type);
  std::abort();
}
MSABI void* s_contacts(void*, int* count) {
  *count = g_w.count;
  return g_w.has_list ? g_w.contacts : nullptr;
}
MSABI float s_34588b0() { return g_w.clock_34588b0; }
MSABI void* s_entity(void* p) {
  if (p == g_w.side_rec) return &g_w.side_slot;
  return g_w.entity_live ? g_w.entity : nullptr;
}
MSABI void* s_side_record(void* comp) {
  if (comp != &g_w.assistant) std::abort();
  return g_w.has_side ? g_w.side_rec : nullptr;
}
MSABI bool s_vol_up(void* vol, float* out) {
  if (vol != g_w.vol) std::abort();
  *out = g_w.vol_up;
  return g_w.vol_up_ok;
}
void feet(int k, void* mm, const Vec3* v, uint8_t a, float b, uint8_t c) {
  if (mm != g_w.mover_mgr || a != 1 || __builtin_bit_cast(uint32_t, b) != 0 || c != 1) std::abort();
  g_w.feet[1][k] = *v;
  ++g_w.n_feet[1];
}
MSABI void s_feet0(void* mm, const Vec3* v, uint8_t a, float b, uint8_t c, uint8_t e) {
  if (e != 0) std::abort();
  feet(0, mm, v, a, b, c);
}
MSABI void s_feet1(void* mm, const Vec3* v, uint8_t a, float b, uint8_t c) { feet(1, mm, v, a, b, c); }
MSABI void s_feet2(void* mm, const Vec3* v, uint8_t a, float b, uint8_t c) { feet(2, mm, v, a, b, c); }
MSABI const uint8_t* s_msg_index(void*, uint32_t hash) { return g_w.msg_index(hash); }
MSABI void s_msg_set(void*, uint32_t idx, const void* p, uint32_t size) { g_w.record_param(1, idx, p, size); }
MSABI void s_send(void*, void*) { ++g_w.n_sent[1]; }
MSABI double s_entity_clock(void*) { return g_w.entity_clock; }
// OnEnter.
MSABI void s_anim_reset(void*, int a, int b, float c) {
  if (a != 1 || b != 3 || __builtin_bit_cast(uint32_t, c) != 0) std::abort();
  ++g_w.n_anim[1];
}
const void* g_anim_vtable[0x20] = {};
struct AnimObject {
  const void* const* vtable = g_anim_vtable;
} g_anim_object;
MSABI uint32_t* s_resolve(const uint8_t* ref, uint32_t* out) {
  std::memcpy(&g_w.ref_seen[1], ref, 8);
  *out = g_w.handle_id;
  return out;
}
MSABI void s_probe_set(void* W, const Vec3* p, const Vec3* n, const Vec3* d, uint8_t z) {
  if (!g_w.has_probe || z != 0) std::abort();
  (void)W;
  g_w.probe_set(1, p, n, d);
}
MSABI void s_f1ec40(void* c) {
  if (c != g_w.c2d8[1]) std::abort();
  ++g_w.n_2d8[1];
}
MSABI void s_10ba910(void* m) {
  if (m != g_w.mover_mgr) std::abort();
  ++g_w.n_mm[1];
}
MSABI uint8_t s_assist_sel(void*) { return g_w.assist_sel; }
MSABI Vec3* s_mover_vf80(void* m, Vec3* out, uint8_t one) {
  if (m != &g_w.mover[1] || one != 1) std::abort();
  *out = g_w.mover_vel;
  return out;
}
const void* g_mover_vtable[0x20] = {};
MSABI uint32_t* s_29ba730(void*, uint32_t* out) {
  *out = 0x5a5a1234;
  return out;
}
MSABI void s_sound(void*, uint32_t hash, uint32_t h, const uint32_t* ph) {
  if (hash != 0x70e48e0e || h != 0x5a5a1234 || *ph != h) std::abort();
  ++g_w.n_sound[1];
}
MSABI bool s_105e290(void* c) {
  if (c != g_w.cam_mgr[1]) std::abort();
  return g_w.cam_busy;
}
MSABI void s_1060790(void* c, const Vec3* v) {
  if (c != g_w.cam_mgr[1]) std::abort();
  g_w.cam_dir[1] = *v;
  ++g_w.n_camdir[1];
}
MSABI Mat4* s_cammgr_vf80(void*, Mat4* out) {
  *out = g_w.enter_cam;
  return out;
}
const void* g_cammgr_vtable[0x20] = {};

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
  alignas(16) static uint8_t mcache[0x300];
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

  // 0x1423c00 lane direction, 0x1429b30 volume angle limit, 0x14233c0 steering.
  g_cam_vtable[0x80 / 8] = (const void*)&s_cam_vf80;
  o.exe.patch_jump(0x145e600, (const void*)&s_vol_limits);
  o.exe.patch_jump(0x145e3e0, (const void*)&s_vol_angle);
  o.exe.patch_jump(0x3673d20, (const void*)&s_time_in_phase);
  o.exe.patch_jump(0x33ddbe0, (const void*)&s_markup);
  o.exe.patch_jump(0x146b7c0, (const void*)&s_record);
  o.exe.patch_jump(0x3967b0, (const void*)&s_3967b0);
  auto o_lane = o.fn<MSABI Vec3* (*)(Vec3*, void*, const Vec3*, float, uint8_t, uint8_t)>(0x1423c00);
  auto o_volangle = o.fn<MSABI void (*)(void*)>(0x1429b30);
  auto o_steer = o.fn<MSABI void (*)(void*, float)>(0x14233c0);
  alignas(16) static WallRunProbe probe;
  {
    uint64_t p = (uint64_t)&probe;
    std::memcpy(mcache + 0x290, &p, 8);
  }
  auto cross = [](const Vec3& u, const Vec3& v) {
    return Vec3{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
  };
  auto unit = [&](float ylo, float yhi) { return Norm({r.uni(-1, 1), r.uni(ylo, yhi), r.uni(-1, 1)}); };
  auto dir = [&](float ylo, float yhi) { return r.chance(85) ? unit(ylo, yhi) : Vec3{r.any(1), r.any(1), r.any(1)}; };
  for (int i = 0; i < n; ++i) {
    OracleWorld& w = g_w;
    {
      Vec3 fwd = r.chance(20) ? Norm({r.uni(-0.1f, 0.1f), r.chance(50) ? 1.0f : -1.0f, r.uni(-0.1f, 0.1f)}) : unit(-1, 1);
      Vec3 side = Norm(cross({0, 1, 0}, fwd));
      if (r.chance(5)) side = {0, 0, 0};
      Vec3 up = cross(fwd, side);
      w.cam.r[0] = {side.x, side.y, side.z, 0};
      w.cam.r[1] = {up.x, up.y, up.z, 0};
      w.cam.r[2] = {fwd.x, fwd.y, fwd.z, 0};
      w.cam.r[3] = {r.uni(-100, 100), r.uni(-100, 100), r.uni(-100, 100), 1};
      if (r.chance(5)) fill_frame(r, w.cam, false);
    }
    g_lane_angle.max_down_pitch = r.chance(5) ? r.any(90) : r.chance(10) ? 0.0f : r.uni(0, 90);
    for (WallRunAngleConfig* a : {&g_angle}) {
      a->turn_c1_lo = r.uni(0.5f, 20), a->turn_c1_hi = r.uni(0.5f, 20);
      a->turn_c2_lo = r.uni(0.5f, 20), a->turn_c2_hi = r.uni(0.5f, 20);
      a->turn_rate_lo = r.uni(30, 720), a->turn_rate_hi = r.uni(30, 720);
      a->turn_speed_lo = r.uni(0, 10), a->turn_speed_hi = r.chance(10) ? a->turn_speed_lo : r.uni(10, 20);
      a->max_down_pitch = r.chance(5) ? r.any(90) : r.uni(0, 90);
      a->steer_ramp_lo = r.uni(0, 0.2f), a->steer_ramp_hi = r.chance(10) ? a->steer_ramp_lo : r.uni(0.2f, 0.6f);
    }
    w.has_markup_comp = r.chance(60);
    w.has_markup = r.chance(70);
    w.has_record = r.chance(70);
    float mk_angle = r.chance(30) ? r.uni(89, 91) : r.chance(5) ? r.any(200) : r.uni(0, 120);
    std::memcpy(w.record + 8, &mk_angle, 4);
    w.forward = dir(-1, 1);
    w.has_vol = r.chance(50);
    w.vol_limits = r.chance(60);
    w.vol_angle = r.chance(20) ? 0.0f : r.chance(5) ? r.any(2) : r.uni(0, 1.6f);
    w.time_in_phase = r.chance(5) ? r.any(2) : r.uni(0, 2);
    w.assistant.f36c = r.chance(5) ? r.any(5) : r.uni(0, 5);
    w.assistant.f370 = r.chance(5) ? r.any(2) : r.uni(0, 2);
    probe.f1164 = r.chance(50);
    probe.f1160 = r.chance(5) ? r.any(10) : r.uni(0, 10);
    w.has_matrix = !r.chance(10);
    uint64_t mp = w.has_matrix ? (uint64_t)&w.matrix : 0;
    std::memcpy(w.actor, &mp, 8);
    uint16_t nc = r.chance(50);
    std::memcpy(w.actor + 0x88, &nc, 2);

    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    a.actor = (uint64_t)w.actor;
    a.cache = (uint64_t)mcache;
    a.normal = r.chance(85) ? Norm({r.uni(-1, 1), 0.0f, r.uni(-1, 1)}) : Vec3{r.any(1), r.any(1), r.any(1)};
    a.vel_dir = dir(-1, 1);
    a.stick_angle = r.chance(5) ? r.any(4) : r.uni(-3.5f, 3.5f);
    a.stick_mag = r.chance(10) ? r.uni(0, 0.02f) : r.uni(0, 1);
    a.stick_dir = dir(-1, 1);
    a.f42c = r.chance(10);
    a.timer238 = r.chance(70) ? 0.0f : r.chance(50) ? r.uni(0, 0.0002f) : r.any(1);
    a.reverse_time = r.chance(70) ? 0.0f : r.chance(50) ? r.uni(0, 0.0002f) : r.any(1);
    a.anim.value = uint8_t(r.chance(50) ? (r.chance(50) ? 1 : 4) : r.next() % 6);
    a.anim_range2 = r.chance(5) ? r.any(2) : r.uni(0, 2);
    a.steer_time = r.chance(10) ? 0.0f : r.chance(5) ? r.any(1) : r.uni(0, 1);
    a.speed = r.chance(5) ? r.any(20) : r.uni(0, 20);
    a.speed_angle = r.chance(5) ? r.any(4) : r.uni(-3, 3);
    a.steer_blocked = r.chance(50);
    uint8_t sel = uint8_t(r.next());
    a.cfg_sel0 = sel;
    b = a;
    // dt stays finite: SpringStep's expf overflow path needs CRT imports the oracle does not provide.
    float dt = r.chance(10) ? 0.0f : r.chance(3) ? 1e-41f : r.uni(0, 0.05f);
    switch (i % 3) {
      case 0: {
        Vec3 want;
        o_lane(&want, w.actor, &a.normal, a.stick_angle, sel, 0);
        Vec3 got = Lane(b.normal, b.stick_angle, sel, w);
        k.eq_bytes(span_of(&got, 12), span_of(&want, 12), "0x1423c00", i);
        break;
      }
      case 1:
        o_volangle(&a);
        VolAngle(b, w);
        break;
      case 2:
        o_steer(&a, dt);
        Steer(b, probe, dt, w);
        break;
    }
    static const char* names[] = {"0x1423c00 driver", "0x1429b30", "0x14233c0"};
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), names[i % 3], i);
  }

  // 0x1429030 input.
  o.exe.patch_jump(0x29e1050, (const void*)&s_input_entry);
  o.exe.patch_jump(0x29df9b0, (const void*)&s_analog_above);
  o.exe.patch_jump(0x1138d30, (const void*)&s_assist_active);
  o.exe.patch_jump(0x1138df0, (const void*)&s_assist_held);
  o.exe.patch_jump(0x144e060, (const void*)&s_stick_world);
  o.exe.patch_jump(0x144da50, (const void*)&s_input_query);
  o.exe.patch_jump(0x145e9b0, (const void*)&s_vol_floor);
  o.exe.patch_jump(0x2985240, (const void*)&s_camera);
  auto o_input = o.fn<MSABI void (*)(void*, float)>(0x1429030);
  for (int i = 0; i < n; ++i) {
    OracleWorld& w = g_w;
    w.has_input = r.chance(90);
    uint64_t ip = w.has_input ? (uint64_t)w.input_obj : 0;
    std::memcpy(w.owner + 0x50, &ip, 8);
    w.entry_run = r.chance(90), w.entry_act = r.chance(90);
    w.held_run = r.chance(60), w.held_act = r.chance(60);
    w.assist_active = r.chance(15), w.assist_held = r.chance(50);
    w.stick = dir(-1, 1);
    w.stick_mag = r.chance(10) ? 0.0f : r.chance(10) ? r.uni(0, 0.002f) : r.chance(5) ? r.any(1) : r.uni(0, 1);
    w.stick_angle = r.chance(5) ? r.any(4) : r.uni(-3.2f, 3.2f);
    w.input_query = r.chance(50) ? 0.0f : r.chance(5) ? r.any(1) : r.uni(0, 1);
    w.has_vol = r.chance(50);
    w.vol_limits = r.chance(60);
    w.vol_floor = r.chance(5) ? r.any(2) : r.uni(-0.2f, 1.2f);
    {
      Vec3 fwd = unit(-1, 1);
      Vec3 side = Norm(cross({0, 1, 0}, fwd));
      Vec3 up = cross(fwd, side);
      w.camera.r[0] = {side.x, side.y, side.z, 0};
      w.camera.r[1] = {up.x, up.y, up.z, 0};
      w.camera.r[2] = {fwd.x, fwd.y, fwd.z, 0};
      w.camera.r[3] = {r.uni(-100, 100), r.uni(-100, 100), r.uni(-100, 100), 1};
      if (r.chance(5)) fill_frame(r, w.camera, false);
    }
    w.cache_markup = r.chance(30);
    uint64_t cm = w.cache_markup ? (uint64_t)w.cmarkup : 0;
    std::memcpy(mcache + 0x2f8, &cm, 8);
    w.has_markup = r.chance(70);
    w.has_record = true;
    w.record[0xe] = r.chance(50);
    w.has_clip = r.chance(50);
    w.has_req = r.chance(80);
    w.n_events = uint32_t(r.next() % 5);
    for (float& e : w.events) e = r.uni(-1, 3);
    for (float& e : w.range) e = r.chance(30) ? -1.0f : r.uni(0, 3);
    w.req_hash = w.o_req_hash = 0;
    w.clock_34588b0 = r.uni(0, 1000);
    w.entity_live = r.chance(50);
    w.entity_clock = r.uni(0, 1000);

    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    a.actor = (uint64_t)w.actor;
    a.cache = (uint64_t)mcache;
    a.owner = (uint64_t)w.owner;
    a.assist = (uint64_t)w.resolver;
    a.action_latch = r.chance(50);
    a.release_time = r.chance(10) ? 0.0f : r.uni(0, 0.05f);
    a.timer238 = r.chance(60) ? 0.0f : r.chance(50) ? r.uni(0, 0.0002f) : r.any(1);
    a.nostick_time = r.uni(0, 1);
    a.anim.value = uint8_t(r.chance(15) ? 4 : r.next() % 6);
    a.anim.flags = uint8_t(r.next());
    a.f42c = r.chance(10);
    a.backoff_ramp = r.chance(5) ? r.any(1) : r.uni(0, 0.7f);
    a.backoff_time = r.chance(5) ? r.any(1) : r.uni(0, 0.15f);
    a.reverse = r.chance(50);
    a.reverse_time = r.chance(5) ? r.any(1) : r.uni(0, 0.5f);
    a.steer_blocked = r.chance(30);
    a.vel_dir = r.chance(30) ? unit(0.8f, 1) : dir(-1, 0.8f);
    a.normal = r.chance(85) ? Norm({r.uni(-1, 1), 0.0f, r.uni(-1, 1)}) : Vec3{r.any(1), r.any(1), r.any(1)};
    b = a;
    float dt = r.chance(10) ? 0.0f : r.chance(3) ? 1e-41f : r.uni(0, 0.05f);
    o_input(&a, dt);
    Input(b, dt, w);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1429030", i);
    k.eq_bytes(span_of(&w.req_hash, 4), span_of(&w.o_req_hash, 4), "0x1429030 requested hash", i);
  }

  auto o_blend = o.fn<MSABI Vec3* (*)(Vec3*, const Vec3*, const Vec3*, float, float)>(0x3113950);
  for (int i = 0; i < n; ++i) {
    Vec3 a = dir(-1, 1), b = r.chance(10) ? a : dir(-1, 1);
    // c*dt stays below expf's overflow (its error path needs CRT imports the oracle does not provide).
    float c = r.chance(10) ? r.uni(-20, 20) : r.uni(-20, 0);
    float dt = r.chance(10) ? 0.0f : r.chance(3) ? 1e-41f : r.uni(0, 0.05f);
    Vec3 want;
    o_blend(&want, &a, &b, c, dt);
    Vec3 got = BlendDir(a, b, c, dt);
    k.eq_bytes(span_of(&got, 12), span_of(&want, 12), "0x3113950", i);
  }

  // 0x1425510 wall following.
  o.exe.patch_jump(0xf331d0, (const void*)&s_wall_info);
  auto o_follow = o.fn<MSABI void (*)(void*, float)>(0x1425510);
  for (int i = 0; i < n; ++i) {
    OracleWorld& w = g_w;
    w.tis = r.chance(5) ? (r.chance(50) ? 0.0f : 1e-5f) : r.uni(0.001f, 3);
    g_run.fb0 = r.chance(5) ? r.any(1) : r.uni(0, 1);
    g_run.pull_start = r.chance(5) ? r.any(3) : r.uni(0.5f, 2);
    g_run.lost_dist = r.chance(5) ? r.any(5) : r.uni(2, 5);
    g_run.pull_stop = r.chance(5) ? r.any(1) : r.uni(0, 0.5f);
    g_run.pull_speed_lo = r.uni(0, 10), g_run.pull_speed_hi = r.chance(10) ? g_run.pull_speed_lo : r.uni(10, 30);
    g_run.pull_rate_lo = r.chance(30) ? r.uni(-5, 0) : r.uni(0, 5);
    g_run.pull_rate_hi = r.chance(30) ? r.uni(-5, 0) : r.uni(0, 10);
    g_run.pull_accel_lo = r.chance(20) ? 0.0f : r.uni(-5, 20);
    g_run.pull_accel_hi = r.chance(20) ? g_run.pull_accel_lo : r.chance(5) ? r.any(20) : r.uni(-5, 20);

    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    a.actor = (uint64_t)w.actor;
    a.cache = (uint64_t)mcache;
    Vec3 pn = r.chance(85) ? unit(-0.6f, 0.6f) : dir(-1, 1);
    probe.normal = pn;
    probe.point = {r.uni(-1000, 1000), r.uni(-50, 300), r.uni(-1000, 1000)};
    probe.valid = r.chance(95);
    probe.flags = uint8_t(r.chance(95) ? 0x80 | r.next() : r.next() & 0x7f);
    probe.f11ec = uint8_t(r.next());
    probe.f11fd = r.chance(50), probe.f11fe = r.chance(50);
    probe.range = r.chance(5) ? r.any(3) : r.uni(0, 2.5f);
    Vec3 hn = Norm({pn.x, 0.0f, pn.z});
    a.normal = r.chance(85) ? Norm({hn.x + r.uni(-0.3f, 0.3f), 0.0f, hn.z + r.uni(-0.3f, 0.3f)}) : dir(-1, 1);
    float gap = r.chance(5) ? r.any(10) : r.uni(-1, 6);
    a.point = probe.point + a.normal * (g_run.fb0 + gap) + Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    a.disp = {r.uni(-0.3f, 0.3f), r.uni(-0.3f, 0.3f), r.uni(-0.3f, 0.3f)};
    float cur = r.chance(5) ? r.any(5) : r.uni(-0.5f, 2);
    w.pos = probe.point + a.disp + hn * cur + Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)} * (r.chance(50) ? 0.0f : 1.0f);
    for (WallRunProbeRecord& rec : probe.rec) {
      rec.hit = r.chance(95);
      rec.flags = uint8_t(r.chance(95) ? 0x80 | r.next() : r.next() & 0x7f);
      rec.normal = r.chance(85) ? Norm(pn + Vec3{r.uni(-0.4f, 0.4f), r.uni(-0.4f, 0.4f), r.uni(-0.4f, 0.4f)}) : dir(-1, 1);
      rec.dist = r.chance(5) ? r.any(10) : r.chance(10) ? r.uni(-8, 2) : -cur + r.uni(-0.2f, 0.6f);
    }
    a.l380 = dir(-1, 1), a.l38c = dir(-1, 1), a.l368 = dir(-1, 1), a.l_normal = dir(-1, 1);
    a.w374 = r.chance(50) ? Norm(pn + Vec3{r.uni(-0.3f, 0.3f), r.uni(-0.3f, 0.3f), r.uni(-0.3f, 0.3f)}) : dir(-1, 1);
    a.vel_dir = dir(-1, 1);
    a.speed = r.chance(5) ? r.any(50) : r.uni(0, 45);
    a.nostick_time = r.chance(50) ? 0.0f : r.uni(0, 0.06f);
    a.released = r.chance(30);
    a.pull_speed = r.chance(30) ? 0.0f : r.chance(5) ? r.any(10) : r.uni(r.chance(20) ? -10 : 0, 10);
    a.f42c = r.chance(40);
    a.dist_vel = r.chance(5) ? r.any(10) : r.uni(-5, 5);
    a.f300 = r.chance(50);
    float dt = r.chance(10) ? 0.0f : r.chance(3) ? 1e-41f : r.uni(0, 0.05f);
    if (r.chance(2)) {
      // Pull with a zero discriminant: v = +-2, acc/2 = 1, dist = -1.
      probe.point = {0, 0, 0}, probe.normal = {1, 0, 0}, probe.valid = 1, probe.flags = 0x80;
      a.normal = {1, 0, 0}, a.point = {-1, 0, 0}, a.f42c = 1;
      g_run.fb0 = 0, g_run.pull_start = 0, g_run.pull_stop = -2;
      g_run.pull_accel_lo = g_run.pull_accel_hi = 2;
      g_run.pull_rate_lo = g_run.pull_rate_hi = -3;
      a.pull_speed = r.chance(50) ? 2.0f : -2.0f;
      dt = 0;
    }
    b = a;
    w.n_info[0] = w.n_info[1] = 0;
    std::memset(w.info, 0, sizeof w.info);
    o_follow(&a, dt);
    Follow(b, probe, g_run, dt, w);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1425510", i);
    k.eq_bytes(span_of(w.info[0], sizeof w.info[0]), span_of(w.info[1], sizeof w.info[1]), "0x1425510 wall info", i);
    k.eq_bytes(span_of(&w.n_info[0], 4), span_of(&w.n_info[1], 4), "0x1425510 wall info calls", i);
  }

  // 0x1428000 motion: all of the above in one frame.
  o.exe.patch_jump(0xf65510, (const void*)&s_side_record);
  o.exe.patch_jump(0x145f0e0, (const void*)&s_vol_up);
  o.exe.patch_jump(0x350d190, (const void*)&s_feet0);
  o.exe.patch_jump(0x350d2f0, (const void*)&s_feet1);
  o.exe.patch_jump(0x350d030, (const void*)&s_feet2);
  o.exe.patch_jump(0x3093b20, (const void*)&s_msg_index);
  o.exe.patch_jump(0x3505730, (const void*)&s_msg_set);
  o.exe.patch_jump(0x3678bf0, (const void*)&s_send);
  auto o_motion = o.fn<MSABI void (*)(void*, float)>(0x1428000);
  {
    uint64_t p = (uint64_t)g_w.mover_mgr;
    std::memcpy(mcache + 0xf0, &p, 8);
    p = (uint64_t)g_w.cam_mgr[1];
    std::memcpy(mcache + 0x108, &p, 8);
    p = (uint64_t)&g_w.mover[1];
    std::memcpy(mcache + 0xf8, &p, 8);
  }
  int n_ran = 0, n_side = 0;
  for (int i = 0; i < n; ++i) {
    OracleWorld& w = g_w;
    o.exe.ref<double>(0xc10e6e0) = r.uni(0, 1000);
    o.exe.ref<double>(0xc10e6e8) = r.chance(10) ? 0.0 : r.chance(5) ? double(r.any(0.1f)) : r.uni(0, 0.05f);
    o.exe.ref<double>(0xc10e6f8) = r.uni(0, 1000);
    w.tis = r.chance(10) ? (r.chance(50) ? 0.0f : 1e-5f) : r.uni(0.001f, 3);
    w.clock_34588b0 = r.uni(0, 1000);
    w.entity_live = r.chance(50);
    w.entity_clock = r.uni(0, 1000);
    // Actor.
    w.has_matrix = !r.chance(5);
    fill_frame(r, w.matrix, !r.chance(10));
    uint64_t mp = w.has_matrix ? (uint64_t)&w.matrix : 0;
    std::memcpy(w.actor, &mp, 8);
    uint16_t nc = r.chance(50);
    std::memcpy(w.actor + 0x88, &nc, 2);
    // Exit checks: contacts and the mover.
    w.locked = r.chance(10);
    w.has_resolver = !r.chance(30);
    w.has_list = !r.chance(20);
    w.count = r.chance(85) ? 0 : int(r.next() % 9) - 1;
    for (int j = 0; j < 8; ++j) {
      float f = r.chance(5) ? r.any(1) : r.uni(-1, 1);
      std::memcpy(w.contacts + 0x134 * j + 0x108, &f, 4);
    }
    w.mover[1].grounded = r.chance(10);
    w.mover[1].ground_normal = dir(-1, 1);
    w.mover[1].f78 = r.chance(5) ? r.any(500) : r.uni(0, 2);
    w.mover[1].flags154 = uint32_t(r.next());
    w.mover[0] = w.mover[1];
    // Steering assistant and its side record.
    w.assistant.dir = dir(-1, 1);
    w.assistant.f364 = r.chance(30) ? r.uni(-1e-4f, 1e-4f) : r.chance(5) ? r.any(4) : r.uni(-3, 3);
    w.assistant.f35c = r.chance(5) ? r.any(6) : r.uni(0, 6);
    w.assistant.f360 = r.chance(5) ? r.any(6) : r.uni(0, 5);
    w.assistant.f36c = r.chance(5) ? r.any(5) : r.uni(0, 5);
    w.assistant.f370 = r.chance(5) ? r.any(2) : r.uni(0, 2);
    w.has_side = r.chance(60);
    {
      float f4 = r.chance(5) ? r.any(3) : r.uni(0, 2);
      float f8 = r.chance(5) ? r.any(3) : (r.chance(50) ? 1.0f : -1.0f) * (f4 + r.uni(-0.6f, 0.6f));
      float fc = r.chance(5) ? r.any(6) : r.uni(0, 5);
      std::memcpy(w.side_rec + 4, &f4, 4);
      std::memcpy(w.side_rec + 8, &f8, 4);
      std::memcpy(w.side_rec + 0xc, &fc, 4);
    }
    w.side_has_matrix = r.chance(80);
    fill_frame(r, w.side_matrix, !r.chance(10));
    w.side_slot = w.side_has_matrix ? (uint64_t)&w.side_matrix : 0;
    // Input.
    w.has_input = r.chance(90);
    uint64_t ip = w.has_input ? (uint64_t)w.input_obj : 0;
    std::memcpy(w.owner + 0x50, &ip, 8);
    w.entry_run = r.chance(90), w.entry_act = r.chance(90);
    w.held_run = r.chance(60), w.held_act = r.chance(60);
    w.assist_active = r.chance(15), w.assist_held = r.chance(50);
    w.stick = dir(-1, 1);
    w.stick_mag = r.chance(10) ? 0.0f : r.chance(5) ? r.any(1) : r.uni(0, 1);
    w.stick_angle = r.chance(5) ? r.any(4) : r.uni(-3.2f, 3.2f);
    w.input_query = r.chance(50) ? 0.0f : r.uni(0, 1);
    w.vol_floor = r.chance(5) ? r.any(2) : r.uni(-0.2f, 1.2f);
    {
      Vec3 fwd = unit(-1, 1);
      Vec3 side = Norm(cross({0, 1, 0}, fwd));
      Vec3 up = cross(fwd, side);
      w.camera.r[0] = {side.x, side.y, side.z, 0};
      w.camera.r[1] = {up.x, up.y, up.z, 0};
      w.camera.r[2] = {fwd.x, fwd.y, fwd.z, 0};
      w.camera.r[3] = {r.uni(-100, 100), r.uni(-100, 100), r.uni(-100, 100), 1};
      w.cam = w.camera;
    }
    w.cache_markup = r.chance(30);
    uint64_t cm = w.cache_markup ? (uint64_t)w.cmarkup : 0;
    std::memcpy(mcache + 0x2f8, &cm, 8);
    w.has_markup_comp = r.chance(60);
    w.has_markup = r.chance(70);
    // Input reads the record without a null check.
    w.has_record = w.cache_markup || r.chance(70);
    float mk_angle = r.chance(30) ? r.uni(89, 91) : r.uni(0, 120);
    std::memcpy(w.record + 8, &mk_angle, 4);
    w.record[0xe] = r.chance(50);
    w.forward = dir(-1, 1);
    // Animation.
    static const uint32_t hashes[] = {0xf5b6c18d, 0xf0be60c6, 0xfb9fcee, 0x3397cc6a, 0x12345678};
    w.has_clip = r.chance(80);
    uint32_t ch = r.chance(30) ? 0 : hashes[r.next() % 5];
    float len = r.uni(0, 3), phase = r.uni(0, 1);
    std::memcpy(w.clip_cur, &ch, 4);
    std::memcpy(w.clip_cur + 0x400, &len, 4);
    std::memcpy(w.clip_cur + 0x3f4, &phase, 4);
    w.has_req = r.chance(80);
    float rlen = r.uni(0, 3);
    std::memcpy(w.clip_req + 0x400, &rlen, 4);
    w.n_events = uint32_t(r.next() % 5);
    for (float& e : w.events) e = r.uni(-1, 3);
    for (float& e : w.range) e = r.chance(30) ? -1.0f : r.uni(0, 3);
    w.req_hash = w.o_req_hash = 0;
    w.hchar[0xa0] = uint8_t(r.next());
    w.hchar[0xa8] = uint8_t(r.next());
    // Volume.
    w.has_vol = r.chance(40);
    w.vol_anim = r.chance(50) ? 0 : uint32_t(r.next());
    w.vol_limits = r.chance(60);
    w.vol_angle = r.chance(20) ? 0.0f : r.uni(0, 1.6f);
    w.vol_up_ok = r.chance(50);
    w.vol_up = r.chance(5) ? r.any(10) : r.uni(-5, 10);
    w.time_in_phase = r.uni(0, 2);
    // Facing.
    w.anim_time = r.uni(0, 2);
    w.state_dt = r.chance(5) ? r.any(0.1f) : r.uni(0, 0.05f);
    w.root_motion = r.chance(10) ? Vec3{} : Vec3{r.uni(-0.2f, 0.2f), r.uni(-0.2f, 0.2f), r.uni(-0.2f, 0.2f)};
    w.facing_ok = r.chance(50);
    w.facing_writes = r.chance(30);
    w.facing_set = dir(-1, 1);
    // Configs.
    for (WallRunSpeedPair* p : {&g_a, &g_b})
      for (WallRunSpeedSetup* s : {&p->lo, &p->hi}) {
        auto* f = &s->total_min;
        for (int j = 0; j < 14; ++j) f[j] = r.uni(0, 30);
      }
    g_run.stick_lo = r.uni(0, 0.5f), g_run.stick_hi = r.uni(0.5f, 1);
    g_run.fb0 = r.uni(0, 1), g_run.fb4 = r.chance(5) ? r.any(50) : r.uni(0, 2);
    g_run.pull_start = r.uni(0.5f, 2), g_run.lost_dist = r.uni(2, 5), g_run.pull_stop = r.uni(0, 0.5f);
    g_run.pull_speed_lo = r.uni(0, 10), g_run.pull_speed_hi = r.uni(10, 30);
    g_run.pull_rate_lo = r.uni(-5, 5), g_run.pull_rate_hi = r.uni(-5, 10);
    g_run.pull_accel_lo = r.uni(-5, 20), g_run.pull_accel_hi = r.uni(-5, 20);
    g_angle.angle_min = r.uni(0, 45), g_angle.angle_max = r.uni(45, 90);
    g_angle.target_scale = r.uni(0.5f, 1.5f), g_angle.rate_scale = r.uni(0.5f, 1.5f);
    for (WallRunAngleConfig* a : {&g_angle, &g_lane_angle}) {
      a->turn_c1_lo = r.uni(0.5f, 20), a->turn_c1_hi = r.uni(0.5f, 20);
      a->turn_c2_lo = r.uni(0.5f, 20), a->turn_c2_hi = r.uni(0.5f, 20);
      a->turn_rate_lo = r.uni(30, 720), a->turn_rate_hi = r.uni(30, 720);
      a->turn_speed_lo = r.uni(0, 10), a->turn_speed_hi = r.uni(10, 20);
      a->max_down_pitch = r.uni(0, 90);
      a->steer_ramp_lo = r.uni(0, 0.2f), a->steer_ramp_hi = r.uni(0.2f, 0.6f);
    }
    // Probe.
    Vec3 pn = r.chance(85) ? unit(-0.6f, 0.6f) : dir(-1, 1);
    probe.normal = pn;
    probe.point = {r.uni(-1000, 1000), r.uni(-50, 300), r.uni(-1000, 1000)};
    probe.valid = r.chance(95);
    probe.flags = uint8_t(r.chance(95) ? 0x80 | r.next() : r.next() & 0x7f);
    probe.f11ec = uint8_t(r.next());
    probe.f11fd = r.chance(50), probe.f11fe = r.chance(50);
    probe.range = r.uni(0, 2.5f);
    probe.f1164 = r.chance(50);
    probe.f1160 = r.uni(0, 10);
    probe.clearance = r.chance(5) ? r.any(10) : r.uni(0, 3);
    float cur = r.uni(-0.5f, 2);
    for (WallRunProbeRecord& rec : probe.rec) {
      rec.hit = r.chance(95);
      rec.flags = uint8_t(r.chance(95) ? 0x80 | r.next() : r.next() & 0x7f);
      rec.normal = Norm(pn + Vec3{r.uni(-0.4f, 0.4f), r.uni(-0.4f, 0.4f), r.uni(-0.4f, 0.4f)});
      rec.dist = -cur + r.uni(-0.2f, 0.6f);
    }

    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    a.actor = (uint64_t)w.actor;
    a.cache = (uint64_t)mcache;
    a.owner = (uint64_t)w.owner;
    a.assist = (uint64_t)w.resolver;
    Vec3 hn = Norm({pn.x, 0.0f, pn.z});
    a.normal = r.chance(85) ? Norm({hn.x + r.uni(-0.3f, 0.3f), 0.0f, hn.z + r.uni(-0.3f, 0.3f)}) : dir(-1, 1);
    a.point = probe.point + a.normal * (g_run.fb0 + r.uni(-1, 6)) + Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    a.disp = {r.uni(-0.3f, 0.3f), r.uni(-0.3f, 0.3f), r.uni(-0.3f, 0.3f)};
    w.pos = probe.point + a.disp + hn * cur;
    a.w3d4 = w.pos + Vec3{r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3)} * (r.chance(70) ? 0.1f : 1.0f);
    a.vel_dir = r.chance(30) ? unit(0.5f, 1) : dir(-1, 1);
    a.l380 = dir(-1, 1), a.l38c = dir(-1, 1);
    a.w374 = dir(-1, 1);
    a.speed = r.chance(5) ? r.any(50) : r.uni(0, 30);
    a.speed_init = r.chance(20) ? 0 : 1;
    a.settle_hold = r.chance(50) ? 0.0f : r.uni(-0.1f, 0.5f);
    a.settle_time = r.uni(0, 2), a.settle_ramp = r.uni(0, 1);
    a.speed_angle = r.uni(-1.6f, 1.6f);
    a.stick_mag = r.uni(0, 1), a.stick_angle = r.uni(-3.5f, 3.5f), a.stick_dir = dir(-1, 1);
    a.timer220 = r.chance(30) ? 0.0f : r.uni(-0.1f, 0.2f);
    a.timer224 = r.chance(30) ? 0.0f : r.uni(-0.1f, 0.2f);
    a.timer238 = r.chance(60) ? 0.0f : r.uni(0, 0.2f);
    a.side_active = r.chance(30);
    a.side_time = r.chance(30) ? r.uni(0, 0.0002f) : r.uni(0, 0.5f);
    a.side_dir = dir(-1, 1);
    a.side_speed = r.uni(-5, 10);
    a.pull_valid = r.chance(40);
    a.pull_dir = dir(-1, 1);
    a.pull_rate = r.uni(-5, 10);
    a.dist_check = r.chance(20);
    a.exit = 0;
    a.exit_contact = r.chance(10);
    a.anim.value = uint8_t(r.chance(80) ? (r.chance(50) ? 1 : 4) : r.next() % 6);
    a.anim.flags = uint8_t(r.next());
    a.anim.time = r.uni(0, 1000);
    a.anim_start = r.chance(70);
    a.anim_keep_clip = r.chance(50);
    a.anim_override = r.chance(70) ? 0 : hashes[r.next() % 5];
    a.anim_hash = r.chance(50) ? ch : hashes[r.next() % 5];
    a.anim_event = r.uni(0, 3);
    a.anim_range0 = r.uni(0, 2), a.anim_range1 = r.chance(10) ? -1.0f : r.uni(0, 2), a.anim_range2 = r.uni(0, 2);
    a.f214 = r.chance(30);
    a.f1f8 = r.chance(40) ? 1e30f : r.any(10);
    a.f42c = r.chance(30);
    a.f428 = r.uni(0, 0.4f);
    a.action_latch = r.chance(50);
    a.release_time = r.chance(10) ? 0.0f : r.uni(0, 0.05f);
    a.nostick_time = r.chance(50) ? 0.0f : r.uni(0, 0.06f);
    a.released = r.chance(30);
    a.backoff_ramp = r.uni(0, 0.7f), a.backoff_time = r.uni(0, 0.15f);
    a.reverse = r.chance(30);
    a.reverse_time = r.chance(70) ? 0.0f : r.uni(0, 0.5f);
    a.steer_time = r.uni(0, 1);
    a.steer_blocked = r.chance(30);
    a.cfg_sel0 = uint8_t(r.next());
    a.pull_speed = r.chance(30) ? 0.0f : r.uni(-10, 10);
    a.dist_vel = r.uni(-5, 5);
    a.vel = r.chance(20) ? Vec3{r.chance(50) ? 0.0f : -0.0f, 0.0f, 0.0f} : Vec3{r.any(5), r.any(5), r.any(5)};
    a.clear_smooth = r.chance(30) ? 1e30f : r.chance(5) ? r.any(5) : r.uni(0, 3);
    a.w3ec = r.chance(80) ? dir(-1, 1) : Vec3{r.any(2), r.any(2), r.any(2)};
    a.f300 = r.chance(50);
    a.f2fc = r.chance(30) ? r.uni(0, 0.0002f) : r.uni(0, 0.5f);
    {
      // Motion starts with ToWorld: the world-space setup above goes in through the local fields.
      const Mat4& m = a.to_world;
      auto ld = [&](Vec3 v) {
        return Vec3{v.x * m.r[0].x + v.y * m.r[0].y + v.z * m.r[0].z, v.x * m.r[1].x + v.y * m.r[1].y + v.z * m.r[1].z,
                    v.x * m.r[2].x + v.y * m.r[2].y + v.z * m.r[2].z};
      };
      auto lp = [&](Vec3 p) { return ld(p - Vec3{m.r[3].x, m.r[3].y, m.r[3].z}); };
      a.l_point = lp(a.point), a.l3c8 = lp(a.w3d4);
      a.l_normal = ld(a.normal), a.l368 = ld(a.w374), a.l3e0 = ld(a.w3ec), a.l_vel_dir = ld(a.vel_dir);
      a.l_disp = ld(a.disp), a.l_vel = ld(a.vel);
    }
    for (int j = 0; j < 9; ++j) w.msg_has[j] = !r.chance(5), w.msg_idx[j] = uint8_t(r.next());
    float dt = r.chance(10) ? 0.0f : r.chance(3) ? 1e-41f : r.uni(0, 0.05f);
    // Exact boundaries and partial NaNs the ranges above do not reach.
    switch (r.next() % 40) {
      case 0: {
        float fc = 4.0f;
        std::memcpy(w.side_rec + 0xc, &fc, 4);
        break;
      }
      case 1:
        w.has_matrix = true, w.has_vol = true, w.vol_up_ok = true;
        w.matrix.r[1] = {1e-9f, 0.0f, 0.0f, 0.0f};
        mp = (uint64_t)&w.matrix;
        std::memcpy(w.actor, &mp, 8);
        break;
      case 2: a.clear_smooth = r.chance(50) ? INFINITY : 2e30f; break;
      case 3: a.f300 = 1, a.f2fc = 0.0001f, dt = 0.0f; break;
      case 4:
        // vel = (NaN, 0, 0) with a short time in state.
        a.to_world.r[0] = {std::nanf(""), 0.0f, 0.0f, 0.0f};
        a.l_vel = {1.0f, 0.0f, 0.0f};
        w.tis = r.uni(0, 0.1f);
        break;
      case 5:
        // disp = (0, NaN, z), no motion.
        a.to_world.r[1] = {0.0f, std::nanf(""), 0.0f, 0.0f};
        a.to_world.r[2] = {0.0f, 0.0f, 1.0f, 0.0f};
        a.l_disp = {0.0f, 1.0f, 0.1f};
        a.speed = 0.0f, a.side_active = 0, a.pull_valid = 0, dt = 0.0f;
        break;
    }
    b = a;
    std::memset(w.cam_mgr, 0, sizeof w.cam_mgr);
    w.cam_mgr[0][0xe64] = w.cam_mgr[1][0xe64] = 1;
    w.n_feet[0] = w.n_feet[1] = 0;
    std::memset(w.feet, 0, sizeof w.feet);
    w.n_param[0] = w.n_param[1] = w.n_sent[0] = w.n_sent[1] = 0;
    std::memset(w.params, 0, sizeof w.params);
    w.n_info[0] = w.n_info[1] = 0;
    std::memset(w.info, 0, sizeof w.info);
    w.n_req[0] = w.n_req[1] = 0;
    std::memset(w.req, 0, sizeof w.req);
    o_motion(&a, dt);
    SpeedConfigs c{&g_a, &g_b, &g_run, &g_angle};
    Motion(b, probe, w.mover[0], c, dt, w);
    n_ran += w.n_sent[1] > 0;
    n_side += w.n_sent[1] > 0 && b.side_active;
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1428000", i);
    k.eq_bytes(span_of(&w.mover[0], sizeof w.mover[0]), span_of(&w.mover[1], sizeof w.mover[1]), "0x1428000 mover", i);
    k.eq_bytes(span_of(w.cam_mgr[0], sizeof w.cam_mgr[0]), span_of(w.cam_mgr[1], sizeof w.cam_mgr[1]), "0x1428000 camera", i);
    k.eq_bytes(span_of(w.feet[0], sizeof w.feet[0]), span_of(w.feet[1], sizeof w.feet[1]), "0x1428000 feet", i);
    k.eq_bytes(span_of(&w.n_feet[0], 4), span_of(&w.n_feet[1], 4), "0x1428000 feet calls", i);
    k.eq_bytes(span_of(w.params[0], sizeof w.params[0]), span_of(w.params[1], sizeof w.params[1]), "0x1428000 message", i);
    k.eq_bytes(span_of(&w.n_param[0], 4), span_of(&w.n_param[1], 4), "0x1428000 message params", i);
    k.eq_bytes(span_of(&w.n_sent[0], 4), span_of(&w.n_sent[1], 4), "0x1428000 sends", i);
    k.eq_bytes(span_of(w.info[0], sizeof w.info[0]), span_of(w.info[1], sizeof w.info[1]), "0x1428000 wall info", i);
    k.eq_bytes(span_of(w.req[0], sizeof w.req[0]), span_of(w.req[1], sizeof w.req[1]), "0x1428000 facing request", i);
    k.eq_bytes(span_of(&w.req_hash, 4), span_of(&w.o_req_hash, 4), "0x1428000 requested hash", i);
  }
  std::fprintf(stderr, "0x1428000: %d of %d frames past the exit checks, %d side-stepping\n", n_ran, n, n_side);

  // 0x14211e0 OnEnter with the base 0x1414180 (vf20 0x1414470, vf19 0x1423160 through the driver vtable).
  o.exe.patch_jump(0x34d2e50, (const void*)&s_resolve);
  o.exe.patch_jump(0xf55f30, (const void*)&s_probe_set);
  o.exe.patch_jump(0xf1ec40, (const void*)&s_f1ec40);
  o.exe.patch_jump(0x10ba910, (const void*)&s_10ba910);
  o.exe.patch_jump(0x11389b0, (const void*)&s_assist_sel);
  o.exe.patch_jump(0x29ba730, (const void*)&s_29ba730);
  o.exe.patch_jump(0x2a3eea0, (const void*)&s_sound);
  o.exe.patch_jump(0x105e290, (const void*)&s_105e290);
  o.exe.patch_jump(0x1060790, (const void*)&s_1060790);
  g_anim_vtable[0x50 / 8] = (const void*)&s_anim_reset;
  g_mover_vtable[0x80 / 8] = (const void*)&s_mover_vf80;
  g_cammgr_vtable[0x80 / 8] = (const void*)&s_cammgr_vf80;
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x14211e0);
  {
    uint64_t p = (uint64_t)&g_anim_object;
    std::memcpy(mcache + 0x60, &p, 8);
    p = (uint64_t)g_w.cache_a0;
    std::memcpy(mcache + 0xa0, &p, 8);
    p = (uint64_t)g_w.wcomp[1];
    std::memcpy(mcache + 0x250, &p, 8);
    p = (uint64_t)&g_w.mover[1];
    std::memcpy(mcache + 0xf8, &p, 8);
    p = (uint64_t)g_w.cam_mgr[1];
    std::memcpy(mcache + 0x108, &p, 8);
  }
  const uint64_t drv_vtable = (uint64_t)(o.exe.base + 0x546d1b8);
  int n_head_on = 0, n_sound = 0;
  for (int i = 0; i < n; ++i) {
    OracleWorld& w = g_w;
    o.exe.ref<double>(0xc10e6e0) = r.uni(0, 1000);
    o.exe.ref<double>(0xc10e6e8) = r.uni(0, 0.05f);
    w.tis = r.uni(0, 0.1f);
    w.entity_live = r.chance(85);
    // Wall frame: the entity matrix, rows divided by the scale.
    w.wall_has_xf = r.chance(90);
    alignas(16) Mat4 wm;
    fill_frame(r, wm, !r.chance(10));
    Vec3 sc = r.chance(80) ? Vec3{1, 1, 1}
                           : Vec3{r.chance(20) ? 0.0f : r.uni(-0.5f, 3), r.uni(0.5f, 2), r.chance(5) ? r.any(4) : r.uni(0.5f, 2)};
    std::memcpy(w.wall_xf, &wm, 64);
    std::memcpy(w.wall_xf + 0x70, &sc, 12);
    uint64_t xp = w.wall_has_xf ? (uint64_t)w.wall_xf : 0;
    std::memcpy(w.entity, &xp, 8);
    const bool frame = w.entity_live && w.wall_has_xf;
    auto ld = [&](Vec3 v) {
      if (!frame) return v;
      return Vec3{v.x * wm.r[0].x + v.y * wm.r[0].y + v.z * wm.r[0].z, v.x * wm.r[1].x + v.y * wm.r[1].y + v.z * wm.r[1].z,
                  v.x * wm.r[2].x + v.y * wm.r[2].y + v.z * wm.r[2].z};
    };
    auto lp = [&](Vec3 p) { return frame ? ld(p - Vec3{wm.r[3].x, wm.r[3].y, wm.r[3].z}) : p; };
    // Actor and input.
    w.has_matrix = !r.chance(5);
    fill_frame(r, w.matrix, !r.chance(10));
    uint64_t mp = w.has_matrix ? (uint64_t)&w.matrix : 0;
    std::memcpy(w.actor, &mp, 8);
    w.has_input = r.chance(90);
    uint64_t ip = w.has_input ? (uint64_t)w.input_obj : 0;
    std::memcpy(w.owner + 0x50, &ip, 8);
    w.has_input_a0 = r.chance(90);
    ip = w.has_input_a0 ? (uint64_t)w.input_obj : 0;
    std::memcpy(w.cache_a0 + 0x50, &ip, 8);
    w.entry_run = r.chance(90), w.entry_act = r.chance(90);
    w.held_run = r.chance(60), w.held_act = r.chance(60);
    w.assist_active = r.chance(15), w.assist_held = r.chance(50);
    w.stick = dir(-1, 1);
    w.stick_mag = r.chance(10) ? 0.0f : r.uni(0, 1);
    w.stick_angle = r.uni(-3.2f, 3.2f);
    w.input_query = r.chance(50) ? 0.0f : r.uni(0, 1);
    w.cache_markup = r.chance(30);
    uint64_t cm = w.cache_markup ? (uint64_t)w.cmarkup : 0;
    std::memcpy(mcache + 0x2f8, &cm, 8);
    w.has_markup = r.chance(70);
    w.has_record = w.cache_markup || r.chance(70);
    w.has_vol = r.chance(40);
    w.has_req = r.chance(80);
    w.req_hash = w.o_req_hash = 0;
    // Engine objects OnEnter touches.
    w.handle_id = uint32_t(r.next());
    w.has_probe = r.chance(80);
    uint64_t pp = w.has_probe ? (uint64_t)&probe : 0;
    std::memcpy(mcache + 0x290, &pp, 8);
    w.has_2d8 = r.chance(60);
    std::memset(w.c2d8, 0, sizeof w.c2d8);
    uint64_t cp = w.has_2d8 ? (uint64_t)w.c2d8[1] : 0;
    std::memcpy(mcache + 0x2d8, &cp, 8);
    w.has_mm = r.chance(80);
    uint64_t mmp = w.has_mm ? (uint64_t)w.mover_mgr : 0;
    std::memcpy(mcache + 0xf0, &mmp, 8);
    w.assist_sel = uint8_t(r.next());
    w.cam_busy = r.chance(30);
    std::memset(w.cam_mgr, 0, sizeof w.cam_mgr);
    for (auto& cmg : w.cam_mgr) {
      uint64_t vt = (uint64_t)g_cammgr_vtable;
      std::memcpy(cmg, &vt, 8);
      cmg[0xd0] = uint8_t(r.next());
      cmg[0xe64] = uint8_t(r.next() & 1);
    }
    std::memcpy(w.cam_mgr[1], w.cam_mgr[0], sizeof w.cam_mgr[0]);
    {
      uint64_t vt = (uint64_t)g_mover_vtable;
      std::memcpy(&w.mover[1], &vt, 8);
      w.mover[0] = w.mover[1];
    }
    for (auto& b : w.wcomp[1]) b = uint8_t(r.next());
    float f128 = r.chance(50) ? 0.0f : r.chance(5) ? r.any(1) : r.uni(0, 0.1f);
    float f3bc = r.chance(5) ? r.any(1) : r.uni(0, 0.4f);
    std::memcpy(w.wcomp[1] + 0x128, &f128, 4);
    std::memcpy(w.wcomp[1] + 0x3bc, &f3bc, 4);
    std::memcpy(w.wcomp[0], w.wcomp[1], sizeof w.wcomp[0]);
    // Configs.
    for (WallRunSpeedPair* p : {&g_a, &g_b})
      for (WallRunSpeedSetup* s : {&p->lo, &p->hi}) {
        auto* f = &s->total_min;
        for (int j = 0; j < 14; ++j) f[j] = r.uni(0, 30);
      }
    g_run.stick_lo = r.uni(0, 0.5f), g_run.stick_hi = r.uni(0.5f, 1);
    g_run.fb0 = r.chance(5) ? r.any(2) : r.uni(0, 1);
    g_run.enter_into_scale = r.uni(0, 1.5f), g_run.enter_side_blend = r.uni(0, 1);
    g_run.enter_angle_lo = r.uni(0, 45), g_run.enter_angle_hi = r.chance(5) ? g_run.enter_angle_lo : r.uni(45, 120);
    g_run.enter_keep_lo = r.uni(0, 1), g_run.enter_keep_hi = r.uni(0, 1);

    // The wall (world space) and the request in the wall frame.
    Vec3 nw = r.chance(85) ? unit(-0.3f, 0.3f) : dir(-1, 1);
    Vec3 pw = {r.uni(-1000, 1000), r.uni(-50, 300), r.uni(-1000, 1000)};
    Vec3 vdw = r.chance(30) ? unit(0.5f, 1) : dir(-1, 1);
    alignas(16) WallRunEnterRequest q;
    for (auto& b : reinterpret_cast<uint8_t(&)[sizeof q]>(q)) b = uint8_t(r.next());
    q.point = lp(pw), q.normal = ld(nw), q.vel_dir = ld(vdw);
    q.time = r.uni(0, 1);
    q.speed = r.chance(60) ? 0.0f : r.chance(5) ? r.any(20) : r.uni(-5, 20);
    q.min_speed = r.chance(5) ? r.any(20) : r.uni(0, 10);
    q.f1f8 = r.chance(40) ? 1e30f : r.uni(0, 2);
    q.timer238 = r.uni(0, 0.3f);
    q.flatten = r.chance(50) ? 0 : uint8_t(r.next());
    q.reverse = r.chance(70) ? 0 : uint8_t(r.next());
    q.f2f0 = r.chance(70) ? 0 : uint8_t(r.next());
    w.mover_vel = r.chance(60) ? nw * -r.uni(0, 25) + Vec3{r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)}
                : r.chance(90) ? dir(-1, 1) * r.uni(0, 30) : Vec3{r.any(30), r.any(30), r.any(30)};
    Vec3 mgr_vel = dir(-1, 1) * r.uni(0, 20);
    std::memcpy(w.mover_mgr + 0xd24, &mgr_vel, 12);
    {
      Vec3 fwd = r.chance(60) ? Norm(-nw + Vec3{r.uni(-0.5f, 0.5f), r.uni(-0.5f, 0.5f), r.uni(-0.5f, 0.5f)}) : unit(-1, 1);
      Vec3 side = Norm(cross({0, 1, 0}, fwd));
      Vec3 up = cross(fwd, side);
      w.enter_cam.r[0] = {side.x, side.y, side.z, 0};
      w.enter_cam.r[1] = {up.x, up.y, up.z, 0};
      w.enter_cam.r[2] = {fwd.x, fwd.y, fwd.z, 0};
      w.enter_cam.r[3] = {r.uni(-100, 100), r.uni(-100, 100), r.uni(-100, 100), 1};
      if (r.chance(3)) w.enter_cam.r[2] = {r.any(1), r.any(1), r.any(1), 0};
      w.camera = w.enter_cam;
    }
    w.pos = pw + nw * r.uni(-1, 3) + Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};

    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    std::memcpy(&a, &drv_vtable, 8);
    a.actor = (uint64_t)w.actor;
    a.cache = (uint64_t)mcache;
    a.owner = (uint64_t)w.owner;
    a.assist = (uint64_t)w.resolver;
    a.anim.value = uint8_t(r.next() % 6);
    a.anim_start = r.chance(70);
    switch (r.next() % 20) {
      case 0: q.normal = {std::nanf(""), 0.0f, 0.0f}; break;
      case 1: q.normal = {0.0f, 1.0f, 0.0f}, w.entity_live = false; break;
      case 2: w.mover_vel = {0.0f, 0.0f, 0.0f}; break;
      case 3: q.speed = 0.0f, w.mover_vel = vdw * r.uni(0, 0.1f); break;
      case 4: {
        // NaN in the frame's x column: w374.x is NaN, w374.z is not.
        Mat4 m = {{{std::nanf(""), 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {r.uni(-9, 9), r.uni(-9, 9), r.uni(-9, 9), 1}}};
        Vec3 one = {1, 1, 1};
        std::memcpy(w.wall_xf, &m, 64);
        std::memcpy(w.wall_xf + 0x70, &one, 12);
        w.entity_live = w.wall_has_xf = true;
        xp = (uint64_t)w.wall_xf;
        std::memcpy(w.entity, &xp, 8);
        q.normal = {r.uni(-1, 1), 0.0f, r.uni(-1, 1)};
        break;
      }
      case 5:
      case 6: {
        // One speed setup everywhere with f2c - total_max at or below 1e-4, entered at total_max or NaN.
        float tm = r.uni(0, 20);
        WallRunSpeedSetup s = g_a.lo;
        s.total_max = tm, s.f2c = r.chance(50) ? tm : tm + 5e-5f;
        g_a.lo = g_a.hi = g_b.lo = g_b.hi = s;
        q.min_speed = 0.0f;
        if (r.chance(50)) {
          q.speed = tm;
        } else {
          q.speed = 0.0f;
          q.vel_dir = ld(unit(0.6f, 1));
          w.mover_vel = {std::nanf(""), r.uni(-5, 5), r.uni(-5, 5)};
        }
        break;
      }
    }
    b = a;
    w.n_anim[0] = w.n_anim[1] = w.n_wall[0] = w.n_wall[1] = w.n_2d8[0] = w.n_2d8[1] = 0;
    w.n_mm[0] = w.n_mm[1] = w.n_sound[0] = w.n_sound[1] = w.n_camdir[0] = w.n_camdir[1] = 0;
    std::memset(w.wall_args, 0, sizeof w.wall_args);
    std::memset(w.cam_dir, 0, sizeof w.cam_dir);
    w.ref_seen[0] = w.ref_seen[1] = 0;
    o_enter(&a, &q);
    OnEnter(b, q, w);
    n_head_on += a.f300 && a.f2fc == __builtin_bit_cast(float, 0x3f19999au);
    n_sound += w.n_sound[1];
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x14211e0", i);
    k.eq_bytes(span_of(w.cam_mgr[0], sizeof w.cam_mgr[0]), span_of(w.cam_mgr[1], sizeof w.cam_mgr[1]), "0x14211e0 camera", i);
    k.eq_bytes(span_of(w.wcomp[0], sizeof w.wcomp[0]), span_of(w.wcomp[1], sizeof w.wcomp[1]), "0x14211e0 wall info", i);
    k.eq_bytes(span_of(w.c2d8[0], sizeof w.c2d8[0]), span_of(w.c2d8[1], sizeof w.c2d8[1]), "0x14211e0 cache+0x2d8", i);
    k.eq_bytes(span_of(w.wall_args[0], sizeof w.wall_args[0]), span_of(w.wall_args[1], sizeof w.wall_args[1]), "0x14211e0 probe", i);
    k.eq_bytes(span_of(w.cam_dir, 12), span_of(w.cam_dir + 1, 12), "0x14211e0 camera dir", i);
    k.eq_bytes(span_of(w.ref_seen, 8), span_of(w.ref_seen + 1, 8), "0x14211e0 wall ref", i);
    for (int* c : {w.n_anim, w.n_wall, w.n_2d8, w.n_mm, w.n_sound, w.n_camdir})
      k.eq_bytes(span_of(c, 4), span_of(c + 1, 4), "0x14211e0 calls", i);
    k.eq_bytes(span_of(&w.req_hash, 4), span_of(&w.o_req_hash, 4), "0x14211e0 requested hash", i);
  }
  std::fprintf(stderr, "0x14211e0: %d of %d head-on entries, %d impact sounds\n", n_head_on, n, n_sound);
  return k.report();
}
