// Oracle test of Run's exits and phase B (port/state/run.cpp): RunCheckTransitions vf 0xe0 0x1304730, RunSendUpdate
// 0x1307c20, RunPhaseB 0x130a1d0, RunGroundTransitions vf 0xd8 0x1304320 and RunTransitions vf12 0x1302b90, from
// Spider-Man2.exe. vf 0xd8's transition manager slots, 0x113b030, 0x113b8b0, 0x1137960, the graph time 0x28cc750,
// 0x115e000 and driver vf45 are stubs too; 0x1134e30, 0x1307bd0 and driver vf37 run as they are. The transition manager's slots (0x330, 0x5c8, 0x6e8, 0x6f0,
// 0x2a0, 0x88, 0x68) and 0x113b4e0, State_TimeInPhase / TimeInState, the actor transform 0x3967b0, the look
// ([cache+0x118] vf 0x58 / 0x50, 0xf68eb0), the event time 0x3256ed0, the graph update 0x28ce350,
// TimeSinceMessage 0x3678de0 and the message calls (0x3536d00, 0x3678d40, 0x3678cb0, members 0x3093b20 / 0x3505730,
// sends 0x3678e20 / 0x3678bf0) are stubs; 0x1135fd0, 0x1134ec0, 0x115ca20, driver vf 0xf0 / 0xf8 / 0x108 / 0x118 /
// 0x130 / 0x138 and 0x3133b60 run as they are.
// Compares the driver, the result and the stub calls.
// Needs the game files. Usage: state_run_transition_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

#include "msm2/state_run.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;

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

float val(Rng& r, float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, INFINITY, -INFINITY, NAN, -NAN};
  return r.chance(6) ? k[r.next() % std::size(k)] : r.uni(a, b);
}

enum Ev : uint8_t { eTm330 = 1, eWallRun, eStrafe, eStrafeStand, eAim, eTm113, eBlockedStop, eIdle, eTip, eTis, eXf, eLookYaw,
                    eLookPitch, eSend, eNull, eRefresh, eLook, eGraph, eEvent, eTsm, eGround, eFallVel, eGraphTime, eReady };

// vf 0xd8's requests in call order.
enum Ground { kBusy, kDeath, kSwim, kDrag, kFall, kCaptured, kRun, kPickup, kTm113b8b0, kPlace, kPerch, kTm1c0, kParry,
              kTm1f8, kBot, kTm170, kTm688, kYank, kZip, kLineFire, kJump, kRoll, kTm98, kTm720, kBeam, kWallEngage,
              kYankCollectible, kGroundCount };

constexpr uint32_t kKeys[5] = {0x3cb31d7d, 0x3ecc7218, 0x8011f4c8, 0xc9a08f92, 0xbcb74ebf};
constexpr uint32_t kSizes[5] = {4, 4, 1, 4, 4};

struct Ctx {
  std::vector<uint8_t> log;
  bool tm330 = false, wallRun = false, strafe = false, strafeStand = false, aim = false, tm113 = false, blockedStop = false,
       idle = false;
  float tip = 0, tis = 0, lookYaw = 0, lookPitch = 0, event = 0, tsm = 0, graphTime = 0;
  bool take[kGroundCount]{};
  bool ready = false;
  Vec3 fallVel{};
  Mat4 xf{};
  bool msgInit = false, msgBase1 = false, msgBase2 = false;
  bool msgHasDir = false;
  Vec3 msgDir{};
  uint8_t msg[5][4]{};
  bool msgSet[5]{};
  void add(Ev e, uint32_t v = 0) {
    log.push_back(e);
    const auto* q = reinterpret_cast<const uint8_t*>(&v);
    log.insert(log.end(), q, q + 4);
  }
  void addf(Ev e, float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    add(e, v);
  }
  void addDir(Ev e, const Vec3* p) {
    if (!p) return add(eNull);
    addf(e, p->x), addf(e, p->y), addf(e, p->z);
  }
  void sendLog(const Vec3* dir, const RunUpdate& u) {
    add(eSend);
    addDir(eSend, dir);
    addf(eSend, u.yaw), addf(eSend, u.pitch), add(eSend, u.gait), add(eSend, u.hasF1e8);
    if (u.hasF1e8) add(eSend, uint32_t(u.f1e8));
    add(eSend, uint32_t(u.direction));
  }
} c;

alignas(16) uint8_t g_actor[0x40], g_cache[0x300], g_tm[0xb00], g_mover[0x700], g_alert[0xca00], g_stance[0x60],
    g_look[0x200], g_graph[0x60], g_combat[0x900];
uint8_t* g_driver = nullptr;

bool ground(Ground s, uint32_t arg = 0) {
  c.add(eGround, s), c.add(eGround, arg);
  return c.take[s];
}
template <Ground S>
MSABI bool s_ground(void* tm) {
  if (tm != g_tm) std::abort();
  return ground(S);
}
MSABI bool s_death(void* tm, uint32_t hash, uint64_t z) {
  if (tm != g_tm || hash != 0x85a6f299 || z != 0) std::abort();
  return ground(kDeath);
}
template <Ground S>
MSABI bool s_ground000(void* tm, uint64_t a, uint64_t b, uint64_t z) {
  if (tm != g_tm || a != 0 || b != 0 || z != 0) std::abort();
  return ground(S);
}
MSABI bool s_drag(void* tm, uint8_t a, uint64_t b, uint64_t z, uint8_t d, uint8_t e, uint8_t f) {
  if (tm != g_tm || a != 1 || b != 0 || z != 0 || d != 1 || e != 0 || f != 0) std::abort();
  return ground(kDrag);
}
MSABI Vec3* s_fallVel(const void* mv, Vec3* out, uint64_t z, uint8_t one) {
  if (mv != g_mover + 0x2bc || z != 0 || one != 1) std::abort();
  c.add(eFallVel);
  return *out = c.fallVel, out;
}
MSABI bool s_fall(void* tm, const Vec3* vel, uint8_t force, const uint8_t* req) {
  if (tm != g_tm) std::abort();
  c.addDir(eGround, vel), c.add(eGround, force), c.add(eGround, req[0x98]);
  return ground(kFall);
}
MSABI bool s_captured(void* tm, uint8_t allow, uint32_t anim, float blend) {
  if (tm != g_tm) std::abort();
  c.add(eGround, allow), c.addf(eGround, blend);
  return ground(kCaptured, anim);
}
MSABI bool s_tm113b8b0(void* tm, uint32_t anim) {
  if (tm != g_tm) std::abort();
  return ground(kTm113b8b0, anim);
}
MSABI bool s_parry(void* tm, uint8_t z) {
  if (tm != g_tm || z != 0) std::abort();
  return ground(kParry);
}
MSABI bool s_tm170(void* tm, float t) {
  if (tm != g_tm) std::abort();
  c.addf(eGround, t);
  return ground(kTm170);
}
MSABI bool s_zip(void* tm, uint32_t mode, uint64_t a, uint64_t z) {
  if (tm != g_tm || a != 0 || z != 0) std::abort();
  return ground(kZip, mode);
}
MSABI bool s_lineFire(void* tm, uint8_t z, uint8_t one) {
  if (tm != g_tm || z != 0 || one != 1) std::abort();
  return ground(kLineFire);
}
MSABI bool s_jump(void* drv) {
  if (drv != g_driver) std::abort();
  return ground(kJump);
}
MSABI bool s_roll(void* tm, float t, uint64_t a, uint64_t z) {
  if (tm != g_tm || a != 0 || z != 0) std::abort();
  c.addf(eGround, t);
  return ground(kRoll);
}
MSABI bool s_beam(void* tm, uint8_t one) {
  if (tm != g_tm || one != 1) std::abort();
  return ground(kBeam);
}
MSABI float s_graphTime(const void* g, uint32_t z) {
  if (g != g_graph || z != 0) std::abort();
  return c.add(eGraphTime), c.graphTime;
}
MSABI bool s_ready(const void* cm) {
  if (cm != g_combat) std::abort();
  return c.add(eReady), c.ready;
}
MSABI bool s_tm330(void* tm, uint64_t z) {
  if (tm != g_tm || z != 0) std::abort();
  return c.add(eTm330), c.tm330;
}
MSABI bool s_wallRun(void* tm, uint64_t kind, uint64_t z1, uint64_t z2, float f) {
  if (tm != g_tm || kind != 8 || z1 != 0 || z2 != 0 || f != 0.0f || std::signbit(f)) std::abort();
  return c.add(eWallRun), c.wallRun;
}
MSABI bool s_strafe(void* tm, uint64_t one, uint64_t anim, uint64_t z, uint8_t b1, uint8_t b2) {
  if (tm != g_tm || one != 1 || anim != 0xc4a88e8a || z != 0 || b1 != 0 || b2 != 0) std::abort();
  return c.add(eStrafe), c.strafe;
}
MSABI bool s_strafeStand(void* tm, const uint8_t* data) {
  if (tm != g_tm) std::abort();
  static const uint8_t want[0x16] = {1, 0, 0, 0, 0x8a, 0x8e, 0xa8, 0xc4};
  for (int i = 0; i < 0x16; ++i)  // 0x1134ec0 leaves +2 and +0xa unwritten
    if (i != 0x10 && i != 2 && i != 3 && i != 0xa && i != 0xb && data[i] != want[i]) std::abort();
  return c.add(eStrafeStand, data[0x10]), c.strafeStand;
}
MSABI bool s_aim(void* tm, uint32_t anim) {
  if (tm != g_tm) std::abort();
  return c.add(eAim, anim), c.aim;
}
MSABI bool s_tm113(void* tm, uint8_t one) {
  if (tm != g_tm || one != 1) std::abort();
  return c.add(eTm113), c.tm113;
}
MSABI bool s_blockedStop(void* tm, uint8_t one, uint64_t z) {
  if (tm != g_tm || one != 1 || z != 0) std::abort();
  return c.add(eBlockedStop), c.blockedStop;
}
void idleLog(uint8_t flag, uint32_t anim, const Vec3* dir, float blend) {
  c.add(eIdle, flag), c.add(eIdle, anim), c.addDir(eIdle, dir), c.addf(eIdle, blend);
}
MSABI bool s_idle(void* tm, uint64_t z0, uint64_t z1, uint64_t z2, uint8_t flag, uint32_t anim, const Vec3* dir,
                  float blend, uint8_t b0, uint8_t b1, uint8_t b2, uint8_t b3, float f, uint8_t b4) {
  if (tm != g_tm || z0 || z1 || z2 || b0 || b1 || b2 || b3 || b4 || f != 0.0f || std::signbit(f)) std::abort();
  idleLog(flag, anim, dir, blend);
  return c.idle;
}
MSABI float s_tip(void* drv, uint64_t z) {
  if (drv != g_driver || z != 0) std::abort();
  return c.add(eTip), c.tip;
}
MSABI float s_tis(void* drv) {
  if (drv != g_driver) std::abort();
  return c.add(eTis), c.tis;
}
MSABI Mat4* s_xform(void* a, Mat4* out) {
  if (a != g_actor) std::abort();
  return c.add(eXf), *out = c.xf, out;
}
MSABI float s_lookYaw(void* l) {
  if (l != g_look) std::abort();
  return c.add(eLookYaw), c.lookYaw;
}
MSABI float s_lookPitch(void* l) {
  if (l != g_look) std::abort();
  return c.add(eLookPitch), c.lookPitch;
}
MSABI void s_refresh(void* l, uint8_t z) {
  if (l != g_look || z != 0) std::abort();
  c.add(eRefresh, g_look[0x1b4] >> 7);
}
MSABI float s_event(void* a, uint32_t hash, uint64_t z) {
  if (a != g_actor || z != 0) std::abort();
  return c.add(eEvent, hash), c.event;
}
MSABI void s_graph(void* g, uint8_t one) {
  if (g != g_graph || one != 1 || !(g_graph[0x48] & 2)) std::abort();
  c.add(eGraph);
}
MSABI float s_tsm(void* drv) {
  if (drv != g_driver) std::abort();
  return c.add(eTsm), c.tsm;
}
MSABI void s_msgInit(void*, void* actor, const Vec3* dir) {
  if (actor != g_actor || c.msgInit) std::abort();
  c.msgInit = true;
  c.msgHasDir = dir != nullptr;
  if (dir) {
    if (dir != reinterpret_cast<const Vec3*>(g_driver + 0x1dc)) std::abort();
    c.msgDir = *dir;
  }
}
MSABI void s_msgBase1(void* drv, void*, float t) {
  if (drv != g_driver || t != 0.05f || !c.msgInit || c.msgBase1) std::abort();
  c.msgBase1 = true;
}
MSABI void s_msgBase2(void* drv, void*) {
  if (drv != g_driver || !c.msgBase1 || c.msgBase2) std::abort();
  c.msgBase2 = true;
}
uint8_t g_keyIdx[5] = {0, 1, 2, 3, 4};
MSABI void s_sendLook(void* drv, void*) {
  if (drv != g_driver || !c.msgSet[0] || !c.msgSet[1] || c.msgSet[2] || c.msgSet[3] || c.msgSet[4]) std::abort();
  float yaw, pitch;
  std::memcpy(&yaw, c.msg[0], 4), std::memcpy(&pitch, c.msg[1], 4);
  c.addf(eLook, yaw), c.addf(eLook, pitch);
  c.msgSet[0] = c.msgSet[1] = false;
}
MSABI const uint8_t* s_member(const void*, uint32_t key) {
  for (int i = 0; i < 5; ++i)
    if (kKeys[i] == key) return &g_keyIdx[i];
  std::abort();
}
MSABI void s_write(void*, uint64_t idx, const void* src, uint32_t size) {
  if (idx >= 5 || size != kSizes[idx] || c.msgSet[idx]) std::abort();
  std::memcpy(c.msg[idx], src, size);
  c.msgSet[idx] = true;
}
MSABI void s_send(void* drv, void*) {
  if (drv != g_driver || !c.msgBase2) std::abort();
  for (int i : {0, 1, 2, 4})
    if (!c.msgSet[i]) std::abort();
  RunUpdate u{};
  std::memcpy(&u.yaw, c.msg[0], 4), std::memcpy(&u.pitch, c.msg[1], 4), u.gait = c.msg[2][0];
  u.hasF1e8 = c.msgSet[3];
  std::memcpy(&u.f1e8, c.msg[3], 4), std::memcpy(&u.direction, c.msg[4], 4);
  c.sendLog(c.msgHasDir ? &c.msgDir : nullptr, u);
}

struct Env : RunPhaseBEnv, RunTransitionsEnv {
  double clock = 0;
  Vec3 MoverVelocity() override { std::abort(); }
  float TimeInState() override { return c.add(eTis), c.tis; }
  float TimeInPhase() override { return c.add(eTip), c.tip; }
  Mat4 ActorXform() override { return c.add(eXf), c.xf; }
  float PhaseTimerAge() override { std::abort(); }
  bool FreeRunLaunch() override { return c.add(eTm330), c.tm330; }
  bool TmTimePassed() override {
    double t;
    std::memcpy(&t, g_tm + 0xa80, 8);
    return clock >= t;
  }
  bool WallRun() override { return c.add(eWallRun), c.wallRun; }
  bool Strafe() override { return c.add(eStrafe), c.strafe; }
  bool StrafeStand(bool alerted) override { return c.add(eStrafeStand, alerted), c.strafeStand; }
  bool AimPreFire(uint32_t anim) override { return c.add(eAim, anim), c.aim; }
  bool Tm113b4e0() override { return c.add(eTm113), c.tm113; }
  bool PathBlockedStop() override { return c.add(eBlockedStop), c.blockedStop; }
  bool TransitionIdle(uint8_t flag, uint32_t anim, const Vec3* dir, float blend) override {
    idleLog(flag, anim, dir, blend);
    return c.idle;
  }
  bool Alerted() override {
    void* p;
    std::memcpy(&p, g_cache + 0x128, 8);
    return p && reinterpret_cast<const int32_t*>(g_alert)[0x68 / 4] != 0;
  }
  bool CombatStance() override {
    void* p;
    std::memcpy(&p, g_cache + 0x2a8, 8);
    return p && reinterpret_cast<const int32_t*>(g_stance)[0x50 / 4] == 2;
  }
  Vec3 MoverFacing() override {
    Vec3 v;
    std::memcpy(&v, g_mover + 0x680, 12);
    return v;
  }
  float LookYaw() override { return c.add(eLookYaw), c.lookYaw; }
  float LookPitch() override { return c.add(eLookPitch), c.lookPitch; }
  void LookRefresh(bool bit7) override {
    g_look[0x1b4] = uint8_t((g_look[0x1b4] & 0x7f) | (bit7 ? 0x80 : 0));
    c.add(eRefresh, bit7);
  }
  void SendUpdate(const RunUpdate& u) override { c.sendLog(u.startDir, u); }
  void SendLook(float yaw, float pitch) override { c.addf(eLook, yaw), c.addf(eLook, pitch); }
  void GraphUpdate() override {
    g_graph[0x48] &= uint8_t(~2);
    c.add(eGraph);
  }
  float EventTime(uint32_t hash) override { return c.add(eEvent, hash), c.event; }
  void SetCombatMode(uint8_t mode) override { g_combat[0x888] = mode; }
  void SetTurning(bool on) override { g_alert[0xc9a6] = on; }
  float TimeSinceMessage() override { return c.add(eTsm), c.tsm; }
  bool TmBusy() override { return ground(kBusy); }
  bool Death() override { return ground(kDeath); }
  bool Swim() override { return ground(kSwim); }
  bool Drag() override { return ground(kDrag); }
  Vec3 FallVelocity() override { return c.add(eFallVel), c.fallVel; }
  bool Fall(const Vec3& vel, bool force, bool sprint) override {
    c.addDir(eGround, &vel), c.add(eGround, force), c.add(eGround, sprint ? 0xa : 2);
    return ground(kFall);
  }
  bool Captured(bool allowIdle, uint32_t anim, float blend) override {
    c.add(eGround, allowIdle), c.addf(eGround, blend);
    return ground(kCaptured, anim);
  }
  bool Run() override { return ground(kRun); }
  bool ProximityPickup() override { return ground(kPickup); }
  bool Tm113b8b0(uint32_t anim) override { return ground(kTm113b8b0, anim); }
  bool PlaceCarryable() override { return ground(kPlace); }
  bool PerchEnter() override { return ground(kPerch); }
  bool Tm1c0() override { return ground(kTm1c0); }
  bool Parry() override { return ground(kParry); }
  bool Tm1f8() override { return ground(kTm1f8); }
  bool BotStruggle() override { return ground(kBot); }
  bool Tm170(float t) override { return c.addf(eGround, t), ground(kTm170); }
  bool Tm688() override { return ground(kTm688); }
  bool WebYank() override { return ground(kYank); }
  bool WebZip(uint32_t mode) override { return ground(kZip, mode); }
  bool WebLineFire() override { return ground(kLineFire); }
  bool RunJump() override { return ground(kJump); }
  bool Roll(float t) override { return c.addf(eGround, t), ground(kRoll); }
  bool Tm98() override { return ground(kTm98); }
  bool Tm720() override { return ground(kTm720); }
  bool BeamMove() override { return ground(kBeam); }
  bool GroundWallEngage() override { return ground(kWallEngage); }
  bool YankCollectible() override { return ground(kYankCollectible); }
  float GraphTime() override { return c.add(eGraphTime), c.graphTime; }
  bool Ready() override { return c.add(eReady), c.ready; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_transition_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x113b4e0, (const void*)&s_tm113);
  o.exe.patch_jump(0x3673d20, (const void*)&s_tip);
  o.exe.patch_jump(0x3673d70, (const void*)&s_tis);
  o.exe.patch_jump(0x3967b0, (const void*)&s_xform);
  o.exe.patch_jump(0x3536d00, (const void*)&s_msgInit);
  o.exe.patch_jump(0x3678d40, (const void*)&s_msgBase1);
  o.exe.patch_jump(0x3678cb0, (const void*)&s_msgBase2);
  o.exe.patch_jump(0x3093b20, (const void*)&s_member);
  o.exe.patch_jump(0x3505730, (const void*)&s_write);
  o.exe.patch_jump(0x3678e20, (const void*)&s_send);
  o.exe.patch_jump(0x3678bf0, (const void*)&s_sendLook);
  o.exe.patch_jump(0xf68eb0, (const void*)&s_refresh);
  o.exe.patch_jump(0x3256ed0, (const void*)&s_event);
  o.exe.patch_jump(0x28ce350, (const void*)&s_graph);
  o.exe.patch_jump(0x3678de0, (const void*)&s_tsm);
  o.exe.patch_jump(0x113b030, (const void*)&s_ground<kBusy>);
  o.exe.patch_jump(0x113b8b0, (const void*)&s_tm113b8b0);
  o.exe.patch_jump(0x1137960, (const void*)&s_fallVel);
  o.exe.patch_jump(0x28cc750, (const void*)&s_graphTime);
  o.exe.patch_jump(0x115e000, (const void*)&s_ready);
  auto o_ground = o.fn<MSABI bool (*)(void*)>(0x1304320);
  auto o_transitions = o.fn<MSABI bool (*)(void*)>(0x1302b90);
  float& interval = o.exe.ref<float>(0x99e8170);
  double& clock = o.exe.ref<double>(0xc10e6e0);
  auto o_check = o.fn<MSABI bool (*)(void*)>(0x1304730);
  auto o_update = o.fn<MSABI void (*)(void*)>(0x1307c20);
  auto o_phaseB = o.fn<MSABI void (*)(void*, float)>(0x130a1d0);

  static void* drvVt[0x60];
  for (auto& p : drvVt) p = (void*)&std::abort;
  drvVt[0xf0 / 8] = (void*)(o.exe.base + 0x1304ae0);
  drvVt[0xf8 / 8] = (void*)(o.exe.base + 0x1250280);
  drvVt[0x108 / 8] = (void*)(o.exe.base + 0x1304ba0);
  drvVt[0x118 / 8] = (void*)(o.exe.base + 0x13053c0);
  drvVt[0x130 / 8] = (void*)(o.exe.base + 0x1305550);
  drvVt[0x138 / 8] = (void*)(o.exe.base + 0x1305560);
  drvVt[0xd8 / 8] = (void*)(o.exe.base + 0x1304320);
  drvVt[0xe0 / 8] = (void*)(o.exe.base + 0x1304730);
  drvVt[0x128 / 8] = (void*)(o.exe.base + 0x13054f0);
  drvVt[0x168 / 8] = (void*)&s_jump;
  static void* tmVt[0x100];
  for (auto& p : tmVt) p = (void*)&std::abort;
  tmVt[0x330 / 8] = (void*)&s_tm330;
  tmVt[0x5c8 / 8] = (void*)&s_wallRun;
  tmVt[0x6e8 / 8] = (void*)&s_strafe;
  tmVt[0x6f0 / 8] = (void*)&s_strafeStand;
  tmVt[0x2a0 / 8] = (void*)&s_aim;
  tmVt[0x88 / 8] = (void*)&s_blockedStop;
  tmVt[0x68 / 8] = (void*)&s_idle;
  tmVt[0x6f8 / 8] = (void*)&s_death;
  tmVt[0x700 / 8] = (void*)&s_ground000<kSwim>;
  tmVt[0x490 / 8] = (void*)&s_drag;
  tmVt[0xb0 / 8] = (void*)&s_fall;
  tmVt[0x3b0 / 8] = (void*)&s_captured;
  tmVt[0x78 / 8] = (void*)&s_ground<kRun>;
  tmVt[0x728 / 8] = (void*)&s_ground<kPickup>;
  tmVt[0x740 / 8] = (void*)&s_ground<kPlace>;
  tmVt[0x6b0 / 8] = (void*)&s_ground<kPerch>;
  tmVt[0x1c0 / 8] = (void*)&s_ground<kTm1c0>;
  tmVt[0xf8 / 8] = (void*)&s_parry;
  tmVt[0x1f8 / 8] = (void*)&s_ground<kTm1f8>;
  tmVt[0x4b0 / 8] = (void*)&s_ground<kBot>;
  tmVt[0x170 / 8] = (void*)&s_tm170;
  tmVt[0x688 / 8] = (void*)&s_ground000<kTm688>;
  tmVt[0x270 / 8] = (void*)&s_ground<kYank>;
  tmVt[0x3e0 / 8] = (void*)&s_zip;
  tmVt[0x260 / 8] = (void*)&s_lineFire;
  tmVt[0xc8 / 8] = (void*)&s_roll;
  tmVt[0x98 / 8] = (void*)&s_ground<kTm98>;
  tmVt[0x720 / 8] = (void*)&s_ground<kTm720>;
  tmVt[0x6b8 / 8] = (void*)&s_beam;
  tmVt[0x640 / 8] = (void*)&s_ground<kWallEngage>;
  tmVt[0x250 / 8] = (void*)&s_ground<kYankCollectible>;
  static void* lookVt[0x10];
  for (auto& p : lookVt) p = (void*)&std::abort;
  lookVt[0x58 / 8] = (void*)&s_lookYaw;
  lookVt[0x50 / 8] = (void*)&s_lookPitch;
  auto put = [](uint8_t* b, size_t off, const void* p) { std::memcpy(b + off, &p, 8); };
  put(g_tm, 0, tmVt);
  put(g_look, 0, lookVt);
  put(g_cache, 0xf8, g_mover);
  put(g_cache, 0x118, g_look);
  put(g_cache, 0x50, g_graph);
  put(g_cache, 0xd8, g_combat);

  const float facing[] = {0.0f, 0.5f, 0.7071f, 1.0f};
  int counts[5]{}, trues = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) RunDriver d;
    for (size_t j = 0; j < sizeof d; ++j) reinterpret_cast<uint8_t*>(&d)[j] = uint8_t(r.next());
    auto* db = reinterpret_cast<uint8_t*>(&d);
    put(db, 0, drvVt);
    put(db, 0x10, g_actor);
    put(db, 0x110, g_tm);
    put(db, 0x128, g_cache);
    d.phase = r.chance(60) ? uint8_t(2 + r.next() % 2) : uint8_t(r.next() % 10);
    d.gait = r.chance(90) ? int32_t(0x17 + r.next() % 3) : int32_t(r.next());
    d.runHeld = r.chance(50) ? 0 : uint8_t(r.next());
    d.timer28c = r.chance(50) ? (r.chance(50) ? 0.0f : -0.0f) : val(r, -1, 1);
    d.f204 = val(r, -0.2f, 1.5f);
    d.forcedTime = r.chance(50) ? (r.chance(50) ? 0.0f : -0.0f) : val(r, -1, 1);
    d.allowIdleValue = r.chance(50) ? 0 : int32_t(r.next());
    d.startFade = r.chance(15) ? 0.04f : r.chance(15) ? std::nextafter(0.04f, 1.0f) : val(r, 0, 0.12f);
    d.f220 = val(r, 0, 0.75f);
    d.f1ec = r.chance(50) ? d.f1e8 : int32_t(r.next());
    if (r.chance(30)) d.f1e8 = 0;
    d.f154 = r.chance(50) ? 0 : uint8_t(r.next());

    c.tm330 = r.chance(10), c.wallRun = r.chance(40), c.strafe = r.chance(30), c.strafeStand = r.chance(30);
    c.aim = r.chance(20), c.tm113 = r.chance(30), c.blockedStop = r.chance(30), c.idle = r.chance(50);
    c.tip = r.chance(15) ? d.f204 : val(r, -0.2f, 1.5f);
    c.tis = r.chance(15) ? 0.25f : val(r, 0, 0.5f);
    c.lookYaw = val(r, -4, 4), c.lookPitch = val(r, -2, 2);
    for (int row = 0; row < 4; ++row) c.xf.r[row] = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
    if (r.chance(10)) c.xf.r[2] = {0.0f, val(r, -1, 1), 0.0f, 0.0f};
    const float a = r.uni(-3.2f, 3.2f), e = r.chance(50) ? 0.0f : r.uni(-0.3f, 0.3f);
    Vec3 fwd{std::sin(a) * std::cos(e), std::sin(e), std::cos(a) * std::cos(e)};
    if (r.chance(5)) fwd = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
    std::memcpy(g_mover + 0x680, &fwd, 12);
    const float off = r.chance(50) ? 0.0f : facing[r.next() % std::size(facing)] * r.uni(-3.2f, 3.2f);
    const float b = a + (r.chance(30) ? std::acos(0.5f) * (r.chance(50) ? 1.0f : -1.0f) : off);
    d.prevDir = r.chance(5) ? Vec3{val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)}
                            : Vec3{std::sin(b) * std::cos(e), std::sin(e), std::cos(b) * std::cos(e)};
    if (r.chance(10)) {
      d.prevDir.x = std::nextafter(d.prevDir.x, r.chance(50) ? 2.0f : -2.0f);
    }

    put(g_cache, 0x128, r.chance(20) ? nullptr : g_alert);
    const int32_t alert = r.chance(50) ? 0 : int32_t(r.next());
    std::memcpy(g_alert + 0x68, &alert, 4);
    put(g_cache, 0x2a8, r.chance(20) ? nullptr : g_stance);
    const int32_t stance = r.chance(60) ? 2 : int32_t(r.next() % 4);
    std::memcpy(g_stance + 0x50, &stance, 4);
    const double now = double(r.uni(0, 100)) + 1e-9 * double(r.next() % 4000);
    const double tmT = r.chance(15) ? now : r.chance(50) ? now - 1.0 : now + 1.0;
    clock = now;
    std::memcpy(g_tm + 0xa80, &tmT, 8);

    const int fn = r.chance(40) ? 0 : r.chance(20) ? 1 : r.chance(30) ? 2 : r.chance(60) ? 3 : 4;
    for (bool& t : c.take) t = r.chance(8);
    c.take[kBusy] = r.chance(3), c.ready = r.chance(80);
    c.fallVel = {val(r, -6, 6), 0.0f, val(r, -6, 6)};
    d.platformTime = r.chance(20) ? 0.2f : val(r, 0, 0.5f);
    d.sprint = uint8_t(r.next());
    if (fn == 2) put(g_cache, 0x128, g_alert);
    d.lookUntil = r.chance(20) ? val(r, -1, 0) : r.chance(15) ? float(now) : float(now) + val(r, -2, 2);
    d.f20c = r.chance(30) ? val(r, -1, 0) : val(r, 0, 2);
    c.graphTime = r.chance(15) ? d.f20c : val(r, -0.5f, 2);
    d.phaseAtStep = r.chance(50) ? d.phase : uint8_t(r.next());
    if (r.chance(5)) d.phase = uint8_t(0x80 | r.next()), d.phaseAtStep = d.phase;
    d.reverseTime = r.chance(30) ? (r.chance(50) ? 0.0f : -0.0f) : val(r, -0.1f, 0.3f);
    c.event = val(r, -1, 2), c.tsm = r.chance(15) ? 0.1f : val(r, 0, 0.3f);
    interval = r.chance(80) ? 0.1f : val(r, 0, 0.3f);
    const RunPhaseBIn in{now, interval};
    g_look[0x1b4] = uint8_t(r.next()), g_graph[0x48] = uint8_t(r.next()), g_combat[0x888] = uint8_t(r.next());
    g_alert[0xc9a6] = uint8_t(r.next());
    const uint8_t look0 = g_look[0x1b4], graph0 = g_graph[0x48], combat0 = g_combat[0x888], turn0 = g_alert[0xc9a6];
    alignas(16) RunDriver ex = d;
    g_driver = reinterpret_cast<uint8_t*>(&ex);
    bool exeRes = false, portRes = false;
    const auto resetMsg = [] {
      c.msgInit = c.msgBase1 = c.msgBase2 = false;
      for (bool& s : c.msgSet) s = false;
    };
    resetMsg();
    c.log.clear();
    if (fn == 0)
      exeRes = o_check(&ex);
    else if (fn == 1)
      o_update(&ex);
    else if (fn == 2)
      o_phaseB(&ex, 0.0333f);
    else if (fn == 3)
      exeRes = o_ground(&ex);
    else
      exeRes = o_transitions(&ex);
    const std::vector<uint8_t> exeLog = c.log;
    const uint8_t exeBytes[4] = {g_look[0x1b4], g_graph[0x48], g_combat[0x888], g_alert[0xc9a6]};
    g_look[0x1b4] = look0, g_graph[0x48] = graph0, g_combat[0x888] = combat0, g_alert[0xc9a6] = turn0;

    resetMsg();
    c.log.clear();
    g_driver = reinterpret_cast<uint8_t*>(&d);
    Env env;
    env.clock = now;
    if (fn == 0)
      portRes = RunCheckTransitions(d, env);
    else if (fn == 1)
      RunSendUpdate(d, env);
    else if (fn == 2)
      RunPhaseB(d, in, env);
    else if (fn == 3)
      portRes = RunGroundTransitions(d, env);
    else
      portRes = RunTransitions(d, env);
    const uint8_t portBytes[4] = {g_look[0x1b4], g_graph[0x48], g_combat[0x888], g_alert[0xc9a6]};
    k.eq_bytes({portBytes, 4}, {exeBytes, 4}, "look / graph / combat / turning bytes", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {reinterpret_cast<const uint8_t*>(&ex), sizeof ex},
               "driver", i);
    k.eq_u32(portRes, exeRes, "result", i);
    k.eq_bytes({c.log.data(), c.log.size()}, {exeLog.data(), exeLog.size()}, "call log", i);
    ++counts[fn], trues += exeRes;
  }
  std::fprintf(stderr, "check %d, update %d, phase B %d, ground %d, vf12 %d, true %d\n", counts[0], counts[1], counts[2],
               counts[3], counts[4], trues);
  return k.report();
}
