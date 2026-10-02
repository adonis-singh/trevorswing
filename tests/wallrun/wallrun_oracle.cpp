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
struct OracleWorld : WallRunWorld {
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
  bool EntityClock(const uint32_t*, double* t) override {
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
  float RefreshPeriod() override { return ts::Oracle::get().exe.ref<float>(0x99e8388); }
  void SendRefresh(float since, uint8_t f21c) override {
    refresh_param(0, 0, &since, 4);
    refresh_param(0, 1, &f21c, 1);
    refresh_log[0].push_back(0xee);
  }

  // Batch refresh message: params by key (0 = 0xe3c752bb, 1 = 0x7786b7be), the send as 0xee. [0] port, [1] original.
  std::vector<uint8_t> refresh_log[2];
  bool refresh_has[2] = {};
  uint8_t refresh_idx[2] = {};
  void refresh_param(int who, int key, const void* p, uint32_t size) {
    const uint32_t idx = refresh_has[key] ? refresh_idx[key] : 0xffffffffu;
    auto* b = static_cast<const uint8_t*>(p);
    auto* i = reinterpret_cast<const uint8_t*>(&idx);
    refresh_log[who].insert(refresh_log[who].end(), i, i + 4);
    refresh_log[who].push_back(uint8_t(size));
    refresh_log[who].insert(refresh_log[who].end(), b, b + size);
  }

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

// CheckTransitions 0x1422150. Both sides append every engine call with its arguments to ct.log[who] ([0] port,
// [1] original); answers come from per-case tables by call kind and occurrence.
enum CtCall : uint32_t {
  kLocked, kTip, kCollect, kPos, kTis, kVol, kVolUp, kMoverVel, kSwim, kWrJump, kLane, kLaneDodge, kLeap,
  kPointLaunch, kVent, kJump, kVault, kSling, kRun, kIdle, k7a0, kTopMount, kToLedge, kAnimToWr, kFallReact,
  kTunnel, kLedgeCheck, kJumpButton, kJumpConsume, kAssistSel, kYank, kWrMove, kRequest, kPortal, k1148a40,
  kCtCalls
};
struct CtCtx {
  const uint8_t* drv[2] = {};
  std::vector<uint8_t> log[2];
  std::vector<uint32_t> ids[2];
  int occ[2][kCtCalls] = {};
  uint64_t ans[kCtCalls][4] = {};
  int pct[kCtCalls] = {};
  float tis[4] = {}, tip = 0, vol_up = 0, f6e0 = 0;
  Vec3 pos[4] = {};
  bool vol_ok = false;
  int n_collect[2] = {};
  alignas(16) WallRunProbe probe[2], post[2];
  uint32_t tm7c0 = 0, tm7d0 = 0;
  bool comp_ok = false, p_ok = false;
  alignas(16) uint8_t comp[0x15050] = {}, pobj[0x10] = {}, actor[0x100] = {}, cache[0x300] = {}, tm[0x800] = {},
                      mover[0x700] = {};
  const void* tm_vtable[0x100] = {};
  const void* mover_vtable[0x20] = {};
} ct;

void ct_put(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  ct.log[who].insert(ct.log[who].end(), b, b + n);
}
template <class T>
void ct_val(int who, T v) {
  ct_put(who, &v, sizeof v);
}
uint64_t ct_call(int who, CtCall c) {
  ct.ids[who].push_back(c);
  ct_val(who, uint32_t(c));
  return ct.ans[c][ct.occ[who][c]++ & 3];
}
bool ct_yes(int who, CtCall c) { return int(ct_call(who, c) % 100) < ct.pct[c]; }
// Driver pointers as offsets, others by value.
void ct_ptr(int who, const void* p, size_t n) {
  auto* q = static_cast<const uint8_t*>(p);
  if (q >= ct.drv[who] && q < ct.drv[who] + sizeof(WallRunMove)) {
    ct_val(who, uint8_t('D'));
    ct_val(who, uint32_t(q - ct.drv[who]));
  } else {
    ct_val(who, uint8_t('V'));
    ct_put(who, p, n);
  }
}
const Vec3* ct_pos(int who) {
  int i = ct.occ[who][kPos] & 3;
  ct_call(who, kPos);
  return &ct.pos[i];
}
float ct_tis(int who) {
  int i = ct.occ[who][kTis] & 3;
  ct_call(who, kTis);
  return ct.tis[i];
}
void ct_collect(int who) {
  ct_call(who, kCollect);
  if (ct.n_collect[who] == 2) std::abort();
  ct.probe[who] = ct.post[ct.n_collect[who]++];
}
bool ct_portal(int who, uint64_t type) {
  ct_call(who, kPortal);
  ct_val(who, type);
  return ct.comp_ok;
}
const uint8_t kSwimArgs[0x1b] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0};
void ct_request(int who, uint32_t type, const void* fields, size_t n) {
  ct_call(who, kRequest);
  ct_val(who, type);
  ct_put(who, fields, n);
}

// The port's side.
struct CtWorld final : OracleWorld {
  bool AssistLocked() override { return ct_yes(0, kLocked); }
  float TimeInPhase() override {
    ct_call(0, kTip);
    ct_val(0, uint32_t(0));
    return ct.tip;
  }
  Vec3 Position() override { return *ct_pos(0); }
  float TimeInState() override { return ct_tis(0); }
  bool HasVolume() override {
    ct_pos(0);
    return ct_yes(0, kVol);
  }
  bool VolumeUpSpeed(float* v) override {
    ct_call(0, kVolUp);
    ct_val(0, *v);
    *v = ct.vol_up;
    return ct.vol_ok;
  }
  uint8_t AssistSelector() override { return ct_yes(0, kAssistSel); }
};
struct CtExits final : WallRunExits {
  bool TrySwim() override {
    bool y = ct_yes(0, kSwim);
    ct_val(0, uint32_t(0x7855324c)), ct_val(0, uint32_t(0)), ct_put(0, kSwimArgs, sizeof kSwimArgs);
    return y;
  }
  bool TryWallRunJump(const Vec3& n, const Vec3& v, float s) override {
    bool y = ct_yes(0, kWrJump);
    ct_ptr(0, &n, 12), ct_ptr(0, &v, 12), ct_val(0, s);
    return y;
  }
  bool TryWallRunLeap() override { return ct_yes(0, kLeap); }
  bool TryPointLaunch() override {
    bool y = ct_yes(0, kPointLaunch);
    ct_val(0, uint32_t(0x4000)), ct_val(0, uint32_t(0));
    return y;
  }
  bool TryVent(const Vec3& d) override {
    bool y = ct_yes(0, kVent);
    ct_val(0, uint32_t(0x4000)), ct_ptr(0, &d, 12);
    return y;
  }
  bool TryJump(const Vec3& v, const Vec3& n, bool a, bool b) override {
    bool y = ct_yes(0, kJump);
    ct_ptr(0, &v, 12), ct_ptr(0, &n, 12), ct_val(0, uint8_t(a)), ct_val(0, uint8_t(b));
    return y;
  }
  bool TryAnimToVaultable(const Vec3& p, const Vec3& n, const uint32_t& h, const Vec3& v) override {
    bool y = ct_yes(0, kVault);
    ct_ptr(0, &p, 12), ct_ptr(0, &n, 12), ct_ptr(0, &h, 4), ct_ptr(0, &v, 12);
    return y;
  }
  bool TryCornerSling(const Vec3& v, const Vec3& d, Vec3& w3bc) override {
    bool y = ct_yes(0, kSling);
    ct_ptr(0, &v, 12), ct_ptr(0, &d, 12), ct_ptr(0, &w3bc, 12), ct_val(0, uint8_t(0));
    return y;
  }
  bool TryRun() override {
    bool y = ct_yes(0, kRun);
    for (uint32_t a : {1u, 0u, 0u, 0u, 0xccf0abb4u, 0xbc424c14u, 0x6c5e4010u, 0u, 0u, 0u, 0u}) ct_val(0, a);
    return y;
  }
  bool TryIdle() override {
    bool y = ct_yes(0, kIdle);
    for (uint32_t a : {0u, 0u, 0u, 0u, 0xffffffffu, 0u, 0x3f800000u, 0u, 0u, 0u, 0u, 0u, 0u}) ct_val(0, a);
    return y;
  }
  bool Try7a0(const Vec3& v) override {
    bool y = ct_yes(0, k7a0);
    ct_val(0, uint8_t(1)), ct_ptr(0, &v, 12);
    return y;
  }
  bool TryTopMount(const Vec3& n, const Vec3& v, float s, bool low) override {
    bool y = ct_yes(0, kTopMount);
    ct_ptr(0, &n, 12), ct_ptr(0, &v, 12), ct_val(0, s), ct_val(0, uint8_t(low));
    return y;
  }
  bool TryToLedge(const Vec3& n, const Vec3& v) override {
    bool y = ct_yes(0, kToLedge);
    ct_ptr(0, &n, 12), ct_ptr(0, &v, 12);
    return y;
  }
  bool TryAnimToWallRun(const Vec3& n, const Vec3& v, uint32_t h, float s, float t) override {
    bool y = ct_yes(0, kAnimToWr);
    ct_ptr(0, &n, 12), ct_ptr(0, &v, 12), ct_val(0, h), ct_val(0, s), ct_val(0, t);
    return y;
  }
  bool TryFallReact(const Vec3& p, const Vec3& n) override {
    bool y = ct_yes(0, kFallReact);
    ct_ptr(0, &p, 12), ct_ptr(0, &n, 12);
    return y;
  }
  bool TryTunnel() override {
    bool y = ct_yes(0, kTunnel);
    ct_val(0, uint8_t(1)), ct_val(0, uint32_t(0)), ct_val(0, uint32_t(0));
    return y;
  }
  bool TryYankCollectible() override { return ct_yes(0, kYank); }
  bool TryWallRunMove(const Vec3& n, const Vec3& v, float rd) override {
    bool y = ct_yes(0, kWrMove);
    ct_ptr(0, &n, 12), ct_ptr(0, &v, 12), ct_val(0, rd);
    return y;
  }
  uint32_t Tm7c0() override { return ct.tm7c0; }
  uint32_t Tm7d0() override { return ct.tm7d0; }
  bool JumpButton() override { return ct_yes(0, kJumpButton); }
  void JumpButtonConsume() override {
    ct_call(0, kJumpConsume);
    ct_val(0, uint32_t(0x5f911068)), ct_val(0, 0.0f);
  }
  void ProbeCollect() override { ct_collect(0); }
  void MoverVelocityWithPlatform() override {
    ct_call(0, kMoverVel);
    ct_val(0, uint8_t(0));
  }
  float MoverF6e0() override { return ct.f6e0; }
  bool LaneJump() override { return lane(kLane); }
  bool LaneJumpDodge() override { return lane(kLaneDodge); }
  bool lane(CtCall c) {
    bool y = ct_yes(0, c);
    for (uint32_t off : {0x3f8u, 0x32cu, 0x35cu}) ct_ptr(0, ct.drv[0] + off, 12);
    return y;
  }
  bool LedgeCheck() override { return ct_yes(0, kLedgeCheck); }
  bool RequestCornerHook(const WallRunCornerHookRequest& q) override {
    uint8_t f[0x34];
    std::memcpy(f, &q.point, 12), std::memcpy(f + 0xc, &q.dir, 12), std::memcpy(f + 0x18, &q.vel_dir, 12);
    std::memcpy(f + 0x24, &q.cam_dir, 12), std::memcpy(f + 0x30, &q.f54, 4);
    ct_request(0, 0xb25d9a0, f, sizeof f);
    return ct_yes(0, kRequest);
  }
  bool RequestIdle(uint32_t h, const Vec3& p, const Vec3& n, const Vec3& v) override {
    uint8_t f[0x2c] = {};
    std::memcpy(f, &h, 4), std::memcpy(f + 8, &p, 12), std::memcpy(f + 0x14, &n, 12), std::memcpy(f + 0x20, &v, 12);
    ct_request(0, 0xb25df00, f, sizeof f);
    return ct_yes(0, kRequest);
  }
  bool PortalTarget(Vec3* from, Vec3* to) override {
    if (!ct_portal(0, 0x14b223dd0) || !ct.comp[0x15040]) return false;
    ct_call(0, k1148a40);
    if (!ct.p_ok) return false;
    std::memcpy(from, ct.comp + 0x15024, 12);
    std::memcpy(to, ct.pobj + 4, 12);
    return true;
  }
  bool RequestPortal(const Vec3& from, const Vec3& to) override {
    uint8_t f[0x18];
    std::memcpy(f, &from, 12), std::memcpy(f + 12, &to, 12);
    ct_request(0, 0xb232b60, f, sizeof f);
    return ct_yes(0, kRequest);
  }
};

// The original's side.
void ct_this(const void* p) {
  if (p != ct.drv[1]) std::abort();
}
void ct_tm(const void* p) {
  if (p != ct.tm) std::abort();
}
MSABI bool s_ct_locked(void* t) { return ct_tm(t), ct_yes(1, kLocked); }
MSABI float s_ct_tip(void* t, uint32_t phase) {
  ct_this(t);
  ct_call(1, kTip);
  ct_val(1, phase);
  return ct.tip;
}
MSABI void s_ct_collect(void* W) {
  if (W != &ct.probe[1]) std::abort();
  ct_collect(1);
}
MSABI const Vec3* s_ct_pos(void* t) { return ct_this(t), ct_pos(1); }
MSABI float s_ct_tis(void* t) { return ct_this(t), ct_tis(1); }
alignas(16) uint8_t g_ct_vol[0x10];
MSABI void* s_ct_vol(const Vec3* p) {
  if (p < ct.pos || p >= ct.pos + 4) std::abort();
  return ct_yes(1, kVol) ? g_ct_vol : nullptr;
}
MSABI bool s_ct_vol_up(void* vol, float* v) {
  if (vol != g_ct_vol) std::abort();
  ct_call(1, kVolUp);
  ct_val(1, *v);
  *v = ct.vol_up;
  return ct.vol_ok;
}
MSABI Vec3* s_ct_mover_vel(void* m, Vec3* out, uint8_t flag) {
  if (m != ct.mover) std::abort();
  ct_call(1, kMoverVel);
  ct_val(1, flag);
  *out = {1, 2, 3};
  return out;
}
MSABI bool s_ct_swim(void* t, uint32_t hash, uint32_t b, const uint8_t* args) {
  ct_tm(t);
  bool y = ct_yes(1, kSwim);
  ct_val(1, hash), ct_val(1, b), ct_put(1, args, sizeof kSwimArgs);
  return y;
}
MSABI bool s_ct_wrjump(void* t, const Vec3* n, const Vec3* v, float s) {
  ct_tm(t);
  bool y = ct_yes(1, kWrJump);
  ct_ptr(1, n, 12), ct_ptr(1, v, 12), ct_val(1, s);
  return y;
}
MSABI bool s_ct_lane_(CtCall c, void* t, const Vec3* s, const Vec3* p, const Vec3* n) {
  ct_this(t);
  bool y = ct_yes(1, c);
  ct_ptr(1, s, 12), ct_ptr(1, p, 12), ct_ptr(1, n, 12);
  return y;
}
MSABI bool s_ct_lane(void* t, const Vec3* s, const Vec3* p, const Vec3* n) { return s_ct_lane_(kLane, t, s, p, n); }
MSABI bool s_ct_lane_dodge(void* t, const Vec3* s, const Vec3* p, const Vec3* n) {
  return s_ct_lane_(kLaneDodge, t, s, p, n);
}
MSABI bool s_ct_leap(void* t) { return ct_tm(t), ct_yes(1, kLeap); }
MSABI bool s_ct_point(void* t, uint32_t f, uint32_t b) {
  ct_tm(t);
  bool y = ct_yes(1, kPointLaunch);
  ct_val(1, f), ct_val(1, b);
  return y;
}
MSABI bool s_ct_vent(void* t, uint32_t f, const Vec3* d) {
  ct_tm(t);
  bool y = ct_yes(1, kVent);
  ct_val(1, f), ct_ptr(1, d, 12);
  return y;
}
MSABI bool s_ct_jump(void* t, const Vec3* v, const Vec3* n, uint8_t a, uint8_t b) {
  ct_tm(t);
  bool y = ct_yes(1, kJump);
  ct_ptr(1, v, 12), ct_ptr(1, n, 12), ct_val(1, a), ct_val(1, b);
  return y;
}
MSABI bool s_ct_vault(void* t, const Vec3* p, const Vec3* n, const uint32_t* h, const Vec3* v) {
  ct_tm(t);
  bool y = ct_yes(1, kVault);
  ct_ptr(1, p, 12), ct_ptr(1, n, 12), ct_ptr(1, h, 4), ct_ptr(1, v, 12);
  return y;
}
MSABI bool s_ct_sling(void* t, const Vec3* v, const Vec3* d, Vec3* w3bc, uint8_t b) {
  ct_tm(t);
  bool y = ct_yes(1, kSling);
  ct_ptr(1, v, 12), ct_ptr(1, d, 12), ct_ptr(1, w3bc, 12), ct_val(1, b);
  return y;
}
MSABI bool s_ct_run(void* t, uint32_t a, uint32_t b, uint32_t c, uint8_t d, uint32_t e, uint32_t f, uint32_t g,
                    float h, uint8_t i, uint32_t j, float l) {
  ct_tm(t);
  bool y = ct_yes(1, kRun);
  for (uint32_t v : {a, b, c, uint32_t(d), e, f, g, __builtin_bit_cast(uint32_t, h), uint32_t(i), j,
                     __builtin_bit_cast(uint32_t, l)})
    ct_val(1, v);
  return y;
}
MSABI bool s_ct_idle(void* t, uint32_t a, uint32_t b, uint32_t c, uint8_t d, uint32_t e, uint64_t f, float g,
                     uint8_t h, uint8_t i, uint8_t j, uint8_t l, float m, uint8_t n) {
  ct_tm(t);
  bool y = ct_yes(1, kIdle);
  if (f != 0) std::abort();
  for (uint32_t v : {a, b, c, uint32_t(d), e, uint32_t(f), __builtin_bit_cast(uint32_t, g), uint32_t(h), uint32_t(i),
                     uint32_t(j), uint32_t(l), __builtin_bit_cast(uint32_t, m), uint32_t(n)})
    ct_val(1, v);
  return y;
}
MSABI bool s_ct_7a0(void* t, uint8_t a, const Vec3* v) {
  ct_tm(t);
  bool y = ct_yes(1, k7a0);
  ct_val(1, a), ct_ptr(1, v, 12);
  return y;
}
MSABI bool s_ct_top(void* t, const Vec3* n, const Vec3* v, float s, uint8_t low) {
  ct_tm(t);
  bool y = ct_yes(1, kTopMount);
  ct_ptr(1, n, 12), ct_ptr(1, v, 12), ct_val(1, s), ct_val(1, low);
  return y;
}
MSABI bool s_ct_toledge(void* t, const Vec3* n, const Vec3* v) {
  ct_tm(t);
  bool y = ct_yes(1, kToLedge);
  ct_ptr(1, n, 12), ct_ptr(1, v, 12);
  return y;
}
MSABI bool s_ct_animwr(void* t, const Vec3* n, const Vec3* v, uint32_t h, float s, float tt) {
  ct_tm(t);
  bool y = ct_yes(1, kAnimToWr);
  ct_ptr(1, n, 12), ct_ptr(1, v, 12), ct_val(1, h), ct_val(1, s), ct_val(1, tt);
  return y;
}
MSABI bool s_ct_fall(void* t, const Vec3* p, const Vec3* n) {
  ct_tm(t);
  bool y = ct_yes(1, kFallReact);
  ct_ptr(1, p, 12), ct_ptr(1, n, 12);
  return y;
}
MSABI bool s_ct_tunnel(void* t, uint8_t a, uint32_t b, uint32_t c) {
  ct_tm(t);
  bool y = ct_yes(1, kTunnel);
  ct_val(1, a), ct_val(1, b), ct_val(1, c);
  return y;
}
MSABI bool s_ct_yank(void* t) { return ct_tm(t), ct_yes(1, kYank); }
MSABI bool s_ct_wrmove(void* t, const Vec3* n, const Vec3* v, float rd) {
  ct_tm(t);
  bool y = ct_yes(1, kWrMove);
  ct_ptr(1, n, 12), ct_ptr(1, v, 12), ct_val(1, rd);
  return y;
}
MSABI bool s_ct_ledge(void* t) { return ct_this(t), ct_yes(1, kLedgeCheck); }
MSABI bool s_ct_jbutton(void* t) { return ct_tm(t), ct_yes(1, kJumpButton); }
MSABI void s_ct_jconsume(void* t, uint32_t hash, float f) {
  ct_tm(t);
  ct_call(1, kJumpConsume);
  ct_val(1, hash), ct_val(1, f);
}
MSABI uint8_t s_ct_assist_sel(void* t) { return ct_tm(t), ct_yes(1, kAssistSel); }
MSABI void s_ct_ctor(void*) {}
MSABI void s_ct_idle_set(uint8_t* q, const Vec3* p, const Vec3* n, uint32_t h) {
  std::memcpy(q + 0x24, &h, 4);
  std::memset(q + 0x28, 0, 4);
  std::memcpy(q + 0x2c, p, 12);
  std::memcpy(q + 0x38, n, 12);
}
MSABI void s_ct_idle_dir(uint8_t* q, const Vec3* v) { std::memcpy(q + 0x44, v, 12); }
int g_ct_req[3];
MSABI bool s_ct_request(void* t, const uint8_t* type, const uint8_t* q) {
  ct_this(t);
  const uint32_t rva = uint32_t(uint64_t(type) - uint64_t(ts::Oracle::get().exe.base));
  size_t n = rva == 0xb25d9a0 ? 0x34 : rva == 0xb25df00 ? 0x2c : rva == 0xb232b60 ? 0x18 : 0;
  if (!n) std::abort();
  ++g_ct_req[rva == 0xb25d9a0 ? 0 : rva == 0xb25df00 ? 1 : 2];
  ct_request(1, rva, q + 0x24, n);
  return ct_yes(1, kRequest);
}
MSABI void* s_ct_find_a(const uint8_t* p, uint64_t type) {
  if (p != ct.actor + 0x58) std::abort();
  return ct_portal(1, type) ? ct.comp : nullptr;
}
MSABI void* s_ct_find_b(const uint8_t* p, uint64_t type) {
  if (p != ct.actor + 0x80) std::abort();
  return ct_portal(1, type) ? ct.comp : nullptr;
}
MSABI void* s_ct_1148a40(void* x) {
  if (x != ct.pobj) std::abort();
  ct_call(1, k1148a40);
  return ct.p_ok ? ct.pobj : nullptr;
}

// OnExit 0x1422f60. Both sides log the engine calls into ex.log[who]; field writes go to per-side copies of the
// cache objects. has[] says which cache slots are set.
enum ExCall : uint32_t { kXBase, kXUnlock, kX2d8, kXMgr, kXCam, kXJumpBlend, kXRelease, kX3d0, kX3d8, kXHandle, kXSound };
enum ExSlot { kSLock, kS2d8, kSD8, kSMover, kSMgr, kSCam, kSTrk, kSlots };
struct ExCtx {
  std::vector<uint8_t> log[2];
  uint64_t next = 0;
  uint32_t handle = 0;
  bool has[kSlots] = {};
  alignas(16) uint8_t cache[0x300] = {}, lock[0x10] = {}, c2d8[0x10] = {}, mgr[0x10] = {}, trk[0x10] = {};
  alignas(16) uint8_t d8[2][0x880] = {}, mover[2][0x160] = {}, cam[2][0xe70] = {};
  const void* lock_vtable[0x10] = {};
  const void* mgr_vtable[0x10] = {};
} ex;
template <class T>
void ex_val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  ex.log[who].insert(ex.log[who].end(), b, b + sizeof v);
}
void ex_check(const void* p, const void* want) {
  if (p != want) std::abort();
}
MSABI void s_ex_base(void*, uint64_t next) { ex_val(1, kXBase), ex_val(1, next); }
MSABI void s_ex_unlock(void* l, uint32_t a, uint32_t b) { ex_check(l, ex.lock), ex_val(1, kXUnlock), ex_val(1, a), ex_val(1, b); }
MSABI void s_ex_2d8(void* c) { ex_check(c, ex.c2d8), ex_val(1, kX2d8); }
MSABI void s_ex_mgr(void* m, float t) { ex_check(m, ex.mgr), ex_val(1, kXMgr), ex_val(1, t); }
MSABI void s_ex_cam(void* c, const Vec3* v) { ex_check(c, ex.cam[1]), ex_val(1, kXCam), ex_val(1, *v); }
MSABI void s_ex_jump_blend(void* t, float a, float b) { ex_check(t, ex.trk), ex_val(1, kXJumpBlend), ex_val(1, a), ex_val(1, b); }
MSABI void s_ex_release(void* t, float a, float b) { ex_check(t, ex.trk), ex_val(1, kXRelease), ex_val(1, a), ex_val(1, b); }
MSABI void s_ex_3d0(void* t, float a) { ex_check(t, ex.trk), ex_val(1, kX3d0), ex_val(1, a); }
MSABI void s_ex_3d8(void* t, float a) { ex_check(t, ex.trk), ex_val(1, kX3d8), ex_val(1, a); }
MSABI uint32_t* s_ex_handle(void*, uint32_t* out) {
  ex_val(1, kXHandle);
  *out = ex.handle;
  return out;
}
MSABI void s_ex_sound(const uint8_t* list, uint32_t hash, uint32_t h, uint64_t a4, uint32_t a5, uint8_t a6, uint64_t a7,
                      uint32_t a8, uint8_t a9, float a10, float a11, uint64_t a12, uint64_t a13) {
  ex_val(1, kXSound), ex_val(1, uint64_t(list - ts::Oracle::get().exe.base)), ex_val(1, hash), ex_val(1, h);
  ex_val(1, a4), ex_val(1, a5), ex_val(1, a6), ex_val(1, a7), ex_val(1, a8), ex_val(1, a9), ex_val(1, a10);
  ex_val(1, a11), ex_val(1, a12), ex_val(1, a13);
}
struct ExPort final : WallRunExitCalls {
  void BaseExit() override { ex_val(0, kXBase), ex_val(0, ex.next); }
  void AbilityUnlock() override {
    if (ex.has[kSLock]) ex_val(0, kXUnlock), ex_val(0, 1u), ex_val(0, 3u);
  }
  void Cache2d8Exit() override {
    if (ex.has[kS2d8]) ex_val(0, kX2d8);
  }
  void ClearD8870() override {
    if (ex.has[kSD8]) std::memset(ex.d8[0] + 0x870, 0, 4);
  }
  void MoverSetFlag(uint32_t bit) override {
    if (ex.has[kSMover]) *reinterpret_cast<uint32_t*>(ex.mover[0] + 0x154) |= bit;
  }
  void MoverClearFlag(uint32_t bit) override {
    if (ex.has[kSMover]) *reinterpret_cast<uint32_t*>(ex.mover[0] + 0x154) &= ~bit;
  }
  void ManagerExit(float t) override {
    if (ex.has[kSMgr]) ex_val(0, kXMgr), ex_val(0, t);
  }
  void CameraExit() override {
    if (!ex.has[kSCam]) return;
    ex.cam[0][0xd0] &= 0x5f;
    std::memset(ex.cam[0] + 0x13c, 0, 8);
    std::memset(ex.cam[0] + 0x144, 0, 4);
    ex_val(0, kXCam), ex_val(0, Vec3{0.0f, 0.0f, 0.0f});
  }
  void CameraClearE64() override {
    if (ex.has[kSCam]) ex.cam[0][0xe64] = 0;
  }
  void TrackerJumpBlend(float t) override {
    if (ex.has[kSTrk]) ex_val(0, kXJumpBlend), ex_val(0, t), ex_val(0, t);
  }
  void TrackerJumpExit() override {
    if (!ex.has[kSTrk]) return;
    ex_val(0, kXRelease), ex_val(0, 1.0f), ex_val(0, 1.0f);
    ex_val(0, kX3d0), ex_val(0, 1.0f);
    ex_val(0, kX3d8), ex_val(0, 1.0f);
  }
  void ExitSound() override {
    ex_val(0, kXHandle);
    ex_val(0, kXSound), ex_val(0, uint64_t(0xbb51c20)), ex_val(0, 0x9d2744efu), ex_val(0, ex.handle);
    ex_val(0, uint64_t(0)), ex_val(0, 0u), ex_val(0, uint8_t(0)), ex_val(0, uint64_t(0)), ex_val(0, 0u);
    ex_val(0, uint8_t(1)), ex_val(0, 0.0f), ex_val(0, 0.0f), ex_val(0, uint64_t(0)), ex_val(0, uint64_t(0));
  }
};

// Batch 0x1423230: the refresh message calls of the original, logged as OracleWorld::refresh_param does.
MSABI float s_bt_tis(void*) { return g_w.tis; }
MSABI void s_bt_init(void*, void*, uint32_t) {}
MSABI const uint8_t* s_bt_idx(const uint8_t*, uint32_t hash) {
  if (hash != 0xe3c752bb && hash != 0x7786b7be) std::abort();
  const int key = hash == 0x7786b7be;
  return g_w.refresh_has[key] ? &g_w.refresh_idx[key] : nullptr;
}
MSABI void s_bt_set(void*, uint32_t idx, const uint8_t* p, uint32_t size) {
  std::vector<uint8_t>& l = g_w.refresh_log[1];
  auto* i = reinterpret_cast<const uint8_t*>(&idx);
  l.insert(l.end(), i, i + 4);
  l.push_back(uint8_t(size));
  l.insert(l.end(), p, p + size);
}
// The engine's send stamps the driver's message clock.
MSABI void s_bt_send(uint8_t* t, void*) {
  g_w.refresh_log[1].push_back(0xee);
  const float now = float(ts::Oracle::get().exe.ref<double>(0xc10e6e0));
  std::memcpy(t + 0x108, &now, 4);
}

}  // namespace

// Activation 0x1420fe0: the hero cache GetHeroPointerCache returns, its mover and the actor handle.
struct {
  uint32_t handle = 0;
  alignas(16) uint8_t cache[0x300] = {}, mover[0x160] = {};
} act;
MSABI uint64_t s_act_msg(const char* name) { return 0xabc00000ull + uint8_t(name[std::strlen(name) - 1]); }
MSABI void* s_act_cache(void* actor) {
  if (actor != g_w.actor) std::abort();
  return act.cache;
}
MSABI uint32_t* s_act_handle(void*, uint32_t* out) {
  *out = act.handle;
  return out;
}

// Processor activation 0x141faa0: the graph [cache+0x50], its current instance's first dword and int 0xbcb74ebf.
struct {
  bool has_clip = false, has_side = false;
  uint32_t clip = 0, side = 0;
  alignas(16) uint8_t graph[0x100] = {}, macro[0x10] = {};
  const void* macro_vt[0x20] = {};
} rm;
void rm_need(bool ok) {
  if (!ok) std::abort();
}
MSABI void s_rm_handler(void*, void*) {}
MSABI void s_rm_macro(void* m, int bit) { rm_need(m == rm.macro && bit == 4); }
MSABI void s_rm_comp(void* actor, uint32_t bit) { rm_need(actor == g_w.actor && bit == 1); }
MSABI uint32_t* s_rm_handle_get(const uint8_t* p, uint32_t* out) {
  rm_need(p == rm.graph + 0x70);
  *out = 0x1234;
  return out;
}
MSABI const uint32_t* s_rm_lookup(void*, uint32_t h) { return rm_need(h == 0x1234), rm.has_clip ? &rm.clip : nullptr; }
MSABI bool s_rm_var(const uint8_t* p, uint32_t* out, uint32_t hash, uint32_t mode) {
  rm_need(p == rm.graph + 0x70 && hash == 0xbcb74ebf && mode == 0);
  if (rm.has_side) *out = rm.side;
  return rm.has_side;
}
MSABI void s_rm_f12750(void* actor, uint32_t, float a, float b) { rm_need(actor == g_w.actor && a == 1.0f && b == -1.0f); }
MSABI void s_rm_mover(void* m) { rm_need(m == act.mover); }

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
    a.tm = (uint64_t)w.resolver;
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
    a.tm = (uint64_t)w.resolver;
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
    a.tm = (uint64_t)w.resolver;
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

  // 0x1422150 CheckTransitions; HeadOn 0x14245e0 and 0x1136bc0 run as they are.
  {
    const std::pair<uint32_t, const void*> patches[] = {
        {0x1138980, (const void*)&s_ct_locked},     {0x3673d20, (const void*)&s_ct_tip},
        {0xf4fd90, (const void*)&s_ct_collect},     {0x29ba760, (const void*)&s_ct_pos},
        {0x3673d70, (const void*)&s_ct_tis},        {0x145e650, (const void*)&s_ct_vol},
        {0x145f0e0, (const void*)&s_ct_vol_up},     {0x1414990, (const void*)&s_ct_lane},
        {0x1414cb0, (const void*)&s_ct_lane_dodge}, {0x1427930, (const void*)&s_ct_ledge},
        {0x1138710, (const void*)&s_ct_jbutton},    {0x11396c0, (const void*)&s_ct_jconsume},
        {0x11389b0, (const void*)&s_ct_assist_sel}, {0x1415c90, (const void*)&s_ct_ctor},
        {0x1417d70, (const void*)&s_ct_ctor},       {0x11d3400, (const void*)&s_ct_ctor},
        {0x14140a0, (const void*)&s_ct_idle_set},   {0x1417eb0, (const void*)&s_ct_idle_dir},
        {0x119fac0, (const void*)&s_ct_request},    {0x29bea20, (const void*)&s_ct_find_a},
        {0x29bd860, (const void*)&s_ct_find_b},     {0x1148a40, (const void*)&s_ct_1148a40},
    };
    for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
    const std::pair<uint32_t, const void*> slots[] = {
        {0x700, (const void*)&s_ct_swim},   {0x5e8, (const void*)&s_ct_wrjump},  {0x5d0, (const void*)&s_ct_leap},
        {0x400, (const void*)&s_ct_point},  {0x3f8, (const void*)&s_ct_vent},    {0x2c0, (const void*)&s_ct_jump},
        {0x618, (const void*)&s_ct_vault},  {0x5d8, (const void*)&s_ct_sling},   {0x70, (const void*)&s_ct_run},
        {0x68, (const void*)&s_ct_idle},    {0x7a0, (const void*)&s_ct_7a0},     {0x5f0, (const void*)&s_ct_top},
        {0x5f8, (const void*)&s_ct_toledge}, {0x630, (const void*)&s_ct_animwr}, {0x638, (const void*)&s_ct_fall},
        {0x450, (const void*)&s_ct_tunnel}, {0x250, (const void*)&s_ct_yank},    {0x5e0, (const void*)&s_ct_wrmove},
    };
    for (auto [off, fn] : slots) ct.tm_vtable[off / 8] = fn;
    ct.mover_vtable[0x80 / 8] = (const void*)&s_ct_mover_vel;
    auto put64 = [](uint8_t* at, const void* p) {
      uint64_t v = (uint64_t)p;
      std::memcpy(at, &v, 8);
    };
    put64(ct.tm, ct.tm_vtable);
    put64(ct.mover, ct.mover_vtable);
    put64(ct.cache + 0x290, &ct.probe[1]);
    put64(ct.cache + 0xf8, ct.mover);
    put64(ct.cache + 0x258, ct.pobj);
  }
  auto o_check = o.fn<MSABI bool (*)(void*)>(0x1422150);
  // Values at and around the thresholds CheckTransitions compares against.
  auto near = [&](float t, float range) {
    switch (r.next() % 8) {
      case 0: return t;
      case 1: return std::nextafter(t, 1e30f);
      case 2: return std::nextafter(t, -1e30f);
      case 3: return r.any(range);
      default: return r.uni(-range * 0.1f, range);
    }
  };
  auto flag = [&](int pct) { return r.chance(pct) ? uint8_t(r.chance(80) ? 1 : r.next() | 1) : uint8_t(0); };
  int n_true = 0, n_jump3 = 0;
  for (int i = 0; i < n; ++i) {
    static const int kPct[] = {0, 2, 6, 20};
    const int pct = kPct[r.next() % 4];
    for (int c = 0; c < int(kCtCalls); ++c) {
      ct.pct[c] = pct;
      for (auto& a : ct.ans[c]) a = r.next();
    }
    ct.pct[kLocked] = 30, ct.pct[kVol] = 40, ct.pct[kJumpButton] = 40, ct.pct[kAssistSel] = 50;
    ct.pct[kRequest] = r.chance(50) ? 100 : 30;
    for (auto& t : ct.tis) t = r.chance(50) ? near(0.4f, 1) : r.chance(50) ? near(0.5f, 1) : near(0.1f, 1);
    ct.tip = r.uni(0, 1);
    ct.vol_ok = r.chance(50);
    ct.vol_up = r.chance(30) ? (r.chance(50) ? 0.0f : -0.0f) : r.any(5);
    ct.f6e0 = near(0.2f, 1);
    ct.tm7c0 = uint32_t(r.next()), ct.tm7d0 = uint32_t(r.next());
    ct.comp_ok = r.chance(30), ct.p_ok = r.chance(70);
    ct.comp[0x15040] = flag(60);
    for (int j = 0; j < 12; ++j) ct.comp[0x15024 + j] = uint8_t(r.next()), ct.pobj[4 + j] = uint8_t(r.next());
    *reinterpret_cast<uint16_t*>(ct.actor + 0x88) = r.chance(50) ? 0 : uint16_t(r.next());

    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    std::memcpy(&a, &drv_vtable, 8);
    a.actor = (uint64_t)ct.actor;
    a.tm = (uint64_t)ct.tm;
    a.cache = (uint64_t)ct.cache;
    a.f2f2 = flag(30);
    a.anim.value = uint8_t(r.next() % 6);
    a.side_active = flag(20);
    a.released = flag(60);
    a.f42c = flag(30);
    a.f22a = flag(50);
    a.dist_check = flag(50);
    a.exit = flag(20);
    a.action_latch = flag(30);
    a.f2f0 = flag(30);
    Vec3 vd = Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)});
    static const float kVy[] = {0.5f, 0.71f, 0.8f, -0.0001f};
    if (r.chance(50)) {
      float y = near(kVy[r.next() % 4], 1);
      float s = std::sqrt(std::fmax(0.0f, 1 - y * y));
      float ang = r.uni(-3.2f, 3.2f);
      vd = {s * std::cos(ang), y, s * std::sin(ang)};
    }
    a.vel_dir = vd;
    a.timer220 = near(0.0001f, 0.3f), a.timer224 = near(0.0001f, 0.3f), a.timer238 = near(0.0001f, 0.3f);
    a.release_time = near(0.0001f, 0.3f), a.reverse_time = r.chance(60) ? 0.0f : near(0.0001f, 2);
    a.nostick_time = near(0.15f, 0.3f);
    a.stick_mag = near(0.7f, 1);
    a.speed = near(10.0f, 20);
    a.f234 = near(0.2f, 0.4f);
    a.anim_range3 = r.chance(20) ? ct.tip : r.uni(0, 1);
    // The wall and the probe's ledge near it.
    Vec3 nw = Norm({r.uni(-1, 1), r.uni(-0.3f, 0.3f), r.uni(-1, 1)});
    a.normal = r.chance(90) ? nw : Vec3{r.any(1), r.any(1), r.any(1)};
    a.point = {r.uni(-1000, 1000), r.uni(-50, 300), r.uni(-1000, 1000)};
    for (int j = 0; j < 4; ++j) ct.pos[j] = a.point + nw * r.uni(-1, 3) + Vec3{r.uni(-1, 1), r.uni(-3, 3), r.uni(-1, 1)};
    for (WallRunProbe* p : {&ct.probe[0], &ct.post[0], &ct.post[1]}) {
      for (auto& byte : reinterpret_cast<uint8_t(&)[sizeof *p]>(*p)) byte = uint8_t(r.next());
      p->has_top = flag(60);
      p->top_y = a.point.y + near(2.5f, 8);
      p->valid = flag(80), p->f11fd = flag(85), p->f11fe = flag(85);
      p->flags = uint8_t(r.next()) | (r.chance(80) ? 0x80 : 0);
      p->point = a.point - nw * near(1.25f, 2) + Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)} * 0.1f;
      p->normal = Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)});
      for (Vec3& s : p->slot) s = a.point - nw * near(2.0f, 3);
      if (r.chance(10)) p->top_y = ct.pos[r.next() % 4].y + 2.5f;
    }
    ct.probe[1] = ct.probe[0];
    switch (r.next() % 10) {
      case 0: a.enter_cam.r[2].x = a.enter_cam.r[2].z = 0.0f; break;
      case 1: a.enter_cam.r[2].x = std::nanf(""); break;
      default: {
        Vec3 f = r.chance(70) ? Norm(-nw + Vec3{r.uni(-0.3f, 0.3f), 0, r.uni(-0.3f, 0.3f)}) : Norm({r.uni(-1, 1), 0, r.uni(-1, 1)});
        a.enter_cam.r[2] = {f.x * r.uni(0.5f, 2), r.uni(-1, 1), f.z * r.uni(0.5f, 2), 0};
      }
    }
    a.w2a4 = r.chance(70) ? -nw * r.uni(5, 25) : Vec3{r.uni(-20, 20), r.uni(-20, 20), r.uni(-20, 20)};
    a.l398 = r.chance(70) ? nw : Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)});
    a.l3a4 = r.chance(70) ? a.l398 : Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)});
    o.exe.ref<double>(0xc10e6e8) = r.chance(5) ? double(r.any(0.1f)) : r.uni(0, 0.05f);
    if (r.chance(10)) {
      // Over the top: nothing else taken, the second probe collection has a ledge near the wall plane.
      for (int c = int(kSwim); c <= int(kWrMove); ++c) ct.pct[c] = 0;
      ct.pct[kLocked] = ct.pct[kVol] = 0, ct.pct[kRequest] = 100;
      for (auto& t : ct.tis) t = 1.0f;
      a.f42c = a.side_active = a.exit = 0, a.f22a = 1;
      a.timer220 = a.timer224 = a.timer238 = a.reverse_time = 0.0f;
      a.nostick_time = 1.0f, ct.tm7d0 &= ~0x100u;
      a.normal = nw;
      WallRunProbe& p = ct.post[1];
      p.valid = 1, p.f11fd = flag(90), p.f11fe = flag(90), p.flags |= 0x80;
      p.point = a.point - nw * near(1.25f, 1.5f);
      for (Vec3& s : p.slot) s = a.point - nw * (r.chance(90) ? r.uni(-2, 2) : near(2.0f, 3));
    }
    *reinterpret_cast<uint32_t*>(ct.tm + 0x7c0) = ct.tm7c0;
    *reinterpret_cast<uint32_t*>(ct.tm + 0x7d0) = ct.tm7d0;
    std::memcpy(ct.mover + 0x6e0, &ct.f6e0, 4);
    b = a;

    for (int who = 0; who < 2; ++who) {
      ct.log[who].clear();
      ct.ids[who].clear();
      std::memset(ct.occ[who], 0, sizeof ct.occ[who]);
      ct.n_collect[who] = 0;
    }
    ct.drv[0] = reinterpret_cast<const uint8_t*>(&b);
    ct.drv[1] = reinterpret_cast<const uint8_t*>(&a);
    const bool ra = o_check(&a);
    static CtWorld cw;
    static CtExits cx;
    const bool rb = CheckTransitions(b, ct.probe[0], cx, cw);
    n_true += ra;
    n_jump3 += ct.occ[1][kJump] == 3;
    k.eq_u32(rb, ra, "0x1422150 result", i);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1422150", i);
    if (ct.log[0] != ct.log[1] && std::getenv("CT_DUMP")) {
      for (int who = 0; who < 2; ++who) {
        std::fprintf(stderr, "%s:", who ? "orig" : "port");
        for (uint32_t c : ct.ids[who]) std::fprintf(stderr, " %u", c);
        std::fprintf(stderr, "\n");
      }
    }
    k.eq_bytes(ct.log[0], ct.log[1], "0x1422150 calls", i);
    k.eq_bytes(span_of(&ct.probe[0], sizeof ct.probe[0]), span_of(&ct.probe[1], sizeof ct.probe[1]), "0x1422150 probe", i);
  }
  std::fprintf(stderr, "0x1422150: %d of %d leave; requests corner hook %d, idle %d, portal %d; third jump tried %d\n",
               n_true, n, g_ct_req[0], g_ct_req[1], g_ct_req[2], n_jump3);

  // 0x1422f60 OnExit with its base 0x1414280; 0x14156a0 runs as it is.
  {
    const std::pair<uint32_t, const void*> patches[] = {
        {0x119f330, (const void*)&s_ex_base},       {0xf20c50, (const void*)&s_ex_2d8},
        {0x1060790, (const void*)&s_ex_cam},        {0xf33280, (const void*)&s_ex_jump_blend},
        {0xf33110, (const void*)&s_ex_release},     {0xf332d0, (const void*)&s_ex_3d0},
        {0xf32890, (const void*)&s_ex_3d8},         {0x29ba730, (const void*)&s_ex_handle},
        {0x2a3eea0, (const void*)&s_ex_sound},
    };
    for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
    ex.lock_vtable[0x58 / 8] = (const void*)&s_ex_unlock;
    ex.mgr_vtable[0x70 / 8] = (const void*)&s_ex_mgr;
    const uint64_t lv = (uint64_t)ex.lock_vtable, mv = (uint64_t)ex.mgr_vtable;
    std::memcpy(ex.lock, &lv, 8);
    std::memcpy(ex.mgr, &mv, 8);
  }
  auto o_onexit = o.fn<MSABI void (*)(void*, uint64_t)>(0x1422f60);
  int n_sounds = 0, n_blend = 0;
  for (int i = 0; i < n; ++i) {
    for (bool& h : ex.has) h = !r.chance(15);
    const std::pair<ExSlot, std::pair<uint32_t, const void*>> slots[] = {
        {kSLock, {0x60, ex.lock}},   {kS2d8, {0x2d8, ex.c2d8}},     {kSD8, {0xd8, ex.d8[1]}},  {kSMover, {0xf8, ex.mover[1]}},
        {kSMgr, {0xf0, ex.mgr}},     {kSCam, {0x108, ex.cam[1]}},   {kSTrk, {0x250, ex.trk}},
    };
    for (auto [s, at] : slots) {
      const uint64_t p = ex.has[s] ? (uint64_t)at.second : 0;
      std::memcpy(ex.cache + at.first, &p, 8);
    }
    for (auto* m : {ex.d8[0], ex.mover[0], ex.cam[0]}) {
      const size_t sz = m == ex.d8[0] ? sizeof ex.d8[0] : m == ex.mover[0] ? sizeof ex.mover[0] : sizeof ex.cam[0];
      for (size_t j = 0; j < sz; ++j) m[j] = uint8_t(r.next());
    }
    std::memcpy(ex.d8[1], ex.d8[0], sizeof ex.d8[0]);
    std::memcpy(ex.mover[1], ex.mover[0], sizeof ex.mover[0]);
    std::memcpy(ex.cam[1], ex.cam[0], sizeof ex.cam[0]);
    ex.next = r.chance(30) ? 0 : r.next();
    ex.handle = uint32_t(r.next());

    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    std::memcpy(&a, &drv_vtable, 8);
    a.cache = (uint64_t)ex.cache;
    a.mover_f18 = r.chance(50) ? uint8_t(r.next()) : 0;
    a.f300 = r.chance(50) ? uint8_t(r.next()) : 0;
    a.jump_exit = r.chance(50) ? uint8_t(r.next()) : 0;
    a.exit_contact = r.chance(50) ? uint8_t(r.next()) : 0;
    switch (r.next() % 6) {
      case 0: a.exit_blend = 0.0001f; break;
      case 1: a.exit_blend = std::nextafter(0.0001f, 1.0f); break;
      case 2: a.exit_blend = std::nanf(""); break;
      case 3: a.exit_blend = r.chance(50) ? 0.0f : -0.0f; break;
      default: a.exit_blend = r.any(1);
    }
    b = a;
    ex.log[0].clear(), ex.log[1].clear();
    o_onexit(&a, ex.next);
    static ExPort xp;
    OnExit(b, ex.next != 0, xp);
    n_sounds += a.exit_contact && ex.next;
    n_blend += ex.has[kSTrk] && a.exit_blend > 0.0001f;
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1422f60", i);
    k.eq_bytes(ex.log[0], ex.log[1], "0x1422f60 calls", i);
    k.eq_bytes(span_of(ex.d8[0], sizeof ex.d8[0]), span_of(ex.d8[1], sizeof ex.d8[1]), "0x1422f60 cache+0xd8", i);
    k.eq_bytes(span_of(ex.mover[0], sizeof ex.mover[0]), span_of(ex.mover[1], sizeof ex.mover[1]), "0x1422f60 mover", i);
    k.eq_bytes(span_of(ex.cam[0], sizeof ex.cam[0]), span_of(ex.cam[1], sizeof ex.cam[1]), "0x1422f60 camera", i);
  }
  std::fprintf(stderr, "0x1422f60: %d of %d exit sounds, %d jump blends\n", n_sounds, n, n_blend);

  // 0x1423230 batch for one driver; vf19 0x1423160 (0x14142d0, 0x1426cc0), 0x3678de0 and 0x3678d40 run as they are.
  {
    const std::pair<uint32_t, const void*> patches[] = {
        {0x3673d70, (const void*)&s_bt_tis}, {0x3536d00, (const void*)&s_bt_init}, {0x3093b20, (const void*)&s_bt_idx},
        {0x3505730, (const void*)&s_bt_set}, {0x3678e20, (const void*)&s_bt_send},
    };
    for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  }
  auto o_batch = o.fn<MSABI void (*)(WallRunMove* const*, uint32_t, float)>(0x1423230);
  int n_active = 0, n_refresh = 0;
  for (int i = 0; i < n; ++i) {
    OracleWorld& w = g_w;
    const double now = (r.chance(10) ? r.uni(0, 1e6f) : r.uni(0, 1000)) + double(r.uni(0, 1)) * 1e-4;
    o.exe.ref<double>(0xc10e6e0) = now;
    const float period = r.chance(70) ? 0.1f : r.uni(0, 0.3f);
    o.exe.ref<float>(0x99e8388) = period;
    switch (r.next() % 5) {
      case 0: w.tis = 0.005f; break;
      case 1: w.tis = std::nextafter(0.005f, 1.0f); break;
      case 2: w.tis = std::nanf(""); break;
      default: w.tis = r.uni(0, 0.02f);
    }
    w.entity_live = r.chance(85);
    w.wall_has_xf = r.chance(90);
    alignas(16) Mat4 wm;
    fill_frame(r, wm, !r.chance(10));
    Vec3 sc = r.chance(80) ? Vec3{1, 1, 1} : Vec3{r.chance(20) ? 0.0f : r.uni(-0.5f, 3), r.uni(0.5f, 2), r.uni(0.5f, 2)};
    std::memcpy(w.wall_xf, &wm, 64);
    std::memcpy(w.wall_xf + 0x70, &sc, 12);
    const uint64_t xp = w.wall_has_xf ? (uint64_t)w.wall_xf : 0;
    std::memcpy(w.entity, &xp, 8);
    for (int key = 0; key < 2; ++key) w.refresh_has[key] = r.chance(80), w.refresh_idx[key] = uint8_t(r.next());

    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    std::memcpy(&a, &drv_vtable, 8);
    a.batch_flags = r.chance(70) ? 1 : uint8_t(r.next());
    switch (r.next() % 6) {
      case 0: a.msg_time = -1.0f; break;
      case 1: a.msg_time = std::nanf(""); break;
      case 2: a.msg_time = float(now - (r.chance(50) ? 100.0 : r.uni(99.9f, 100.1f))); break;
      case 3: a.msg_time = float(now - period); break;
      default: a.msg_time = float(now - r.uni(0, 0.3f));
    }
    b = a;
    w.refresh_log[0].clear(), w.refresh_log[1].clear();
    WallRunMove* const drivers[1] = {&a};
    o_batch(drivers, 1, r.uni(0, 0.05f));
    Batch(b, w);
    n_active += (a.batch_flags & 3) == 1;
    n_refresh += !w.refresh_log[1].empty();
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1423230", i);
    k.eq_bytes(w.refresh_log[0], w.refresh_log[1], "0x1423230 message", i);
  }
  std::fprintf(stderr, "0x1423230: %d of %d active, %d refresh messages\n", n_active, n, n_refresh);

  // 0x1420fe0 activation; the message ids (0x3505f00), hero cache (0xf230a0) and actor handle (0x29ba730) stubbed,
  // 0x3676910 on the entity clock stubs above. The port leaves the ids and cache pointers (+0xf0..+0x100,
  // +0x110..+0x138) alone.
  {
    const std::pair<uint32_t, const void*> patches[] = {
        {0x3505f00, (const void*)&s_act_msg}, {0xf230a0, (const void*)&s_act_cache},
        {0x29ba730, (const void*)&s_act_handle},
    };
    for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  }
  auto o_activate = o.fn<MSABI void (*)(void*)>(0x1420fe0);
  int n_f18 = 0;
  for (int i = 0; i < n; ++i) {
    OracleWorld& w = g_w;
    w.entity_live = r.chance(50);
    w.entity_clock = r.uni(0, 1000);
    o.exe.ref<double>(0xc10e6e0) = r.uni(0, 1000);
    act.handle = uint32_t(r.next());
    const uint32_t flags = uint32_t(r.next());
    std::memcpy(act.mover + 0x154, &flags, 4);
    const uint64_t mp = (uint64_t)act.mover;
    std::memcpy(act.cache + 0xf8, &mp, 8);

    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    a.actor = (uint64_t)w.actor;
    a.anim.value = uint8_t(r.next() % 6);
    a.anim.flags = uint8_t(r.next());
    b = a;
    o_activate(&a);
    uint32_t got_flags = flags;
    Activate(b, act.handle, got_flags, w);
    auto* pa = reinterpret_cast<const uint8_t*>(&a);
    auto* pb = reinterpret_cast<uint8_t*>(&b);
    std::memcpy(pb + 0xf0, pa + 0xf0, 0x10);
    std::memcpy(pb + 0x110, pa + 0x110, 0x28);
    n_f18 += a.mover_f18;
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1420fe0", i);
    k.eq_bytes(span_of(&got_flags, 4), span_of(act.mover + 0x154, 4), "0x1420fe0 mover +0x154", i);
  }
  std::fprintf(stderr, "0x1420fe0: %d of %d with mover bit 18\n", n_f18, n);

  // 0x141faa0 processor activation; 0x119deb0 and State_Activate run, with the hero cache above and the message
  // handler registration 0x29b9ef0 stubbed.
  {
    const std::pair<uint32_t, const void*> patches[] = {
        {0x29b9ef0, (const void*)&s_rm_handler},    {0x35206b0, (const void*)&s_rm_comp},
        {0x28d2480, (const void*)&s_rm_handle_get}, {0x28b6720, (const void*)&s_rm_lookup},
        {0x28d2a10, (const void*)&s_rm_var},        {0xf12750, (const void*)&s_rm_f12750},
        {0x3512ef0, (const void*)&s_rm_mover},
    };
    for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  }
  rm.macro_vt[0x50 / 8] = (const void*)&s_rm_macro;
  {
    const uint64_t vt = (uint64_t)rm.macro_vt, m = (uint64_t)rm.macro, g = (uint64_t)rm.graph;
    std::memcpy(rm.macro, &vt, 8);
    std::memcpy(act.cache + 0xa8, &m, 8);
    std::memcpy(act.cache + 0x50, &g, 8);
  }
  auto o_activate_remote = o.fn<MSABI void (*)(void*)>(0x141faa0);
  int n_clip = 0, n_rside = 0;
  for (int i = 0; i < n; ++i) {
    rm.has_clip = r.chance(70), rm.has_side = r.chance(70);
    rm.clip = uint32_t(r.next()), rm.side = uint32_t(r.next());
    const uint64_t mp = r.chance(80) ? (uint64_t)act.mover : 0;
    std::memcpy(act.cache + 0xf8, &mp, 8);
    alignas(16) WallRunRemote a, b;
    for (auto& v : reinterpret_cast<uint8_t(&)[sizeof a]>(a)) v = uint8_t(r.next());
    a.actor = (uint64_t)g_w.actor;
    a.cache = (uint64_t)act.cache;
    b = a;
    o_activate_remote(&a);
    ActivateRemote(b, rm.has_clip ? rm.clip : 0, rm.has_side ? rm.side : 0);
    n_clip += rm.has_clip, n_rside += rm.has_side;
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x141faa0", i);
  }
  std::fprintf(stderr, "0x141faa0: %d of %d with a clip, %d with the side variable\n", n_clip, n, n_rside);
  return k.report();
}
