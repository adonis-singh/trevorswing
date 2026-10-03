// Oracle test of the HeroStateIdleLocal driver (port/state/idle_driver.cpp) on random object bytes and callee
// answers: vf10 0x1363310, vf11 0x1363450, vf12 0x1363590, vf13 0x13635d0, vf19 0x13636a0, vf20 0x1363bf0,
// vf21 0x1363f40 (0x1361c60, 0x1361c20, 0x1361ca0 real), vf22 0x1364060 (0x1361d70 real), vf23 0x13642f0, phase A
// 0x1364850, phase B 0x13649f0 (Cos 0x3126af0, Atan2 0x3126910, Rotate 0x31297d0 real), the stance events 0x1364650 /
// 0x1364690. Every other callee, the TM's slots and the driver's own virtuals are logging stubs. Compares the result,
// the call logs and the driver, processor and look bytes.
// Needs the game files. Usage: state_idle_driver_oracle <recordings dir> <test set file> [cases]
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_idle.h"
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

float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, -NAN, 1e-41f};
  return k[r.next() % 12];
}
float val(Rng& r, float a, float b) { return r.chance(5) ? ext(r) : r.uni(a, b); }

enum Call : uint32_t {
  kInitDriver, kMsgType, kSubscribe, kBaseEnter, kBaseExit, kLookTarget, kComp54, kVelocity, kGraphTag, kStick,
  kGraphFacing, kSet, kSend, kTm, kTmB030, kTmB8b0, kTmB4e0, kStrafeData, kToggle, kCharging, kCamX, kCamY,
  kLookUpdate, kLookYaw, kLookPitch, kTis, kGraphUpdate, kMoverTurn, kTsm, kUpdDir, kUpdTime1, kUpdTime2, kUpdSend,
  kVf19, kVf20, kVf21, kVf22, kVf23, kTip, kCount
};

constexpr uint32_t kHashes[] = {0xcb86ef8f, 0xb37847ee, 0x7a248ff0, 0xbed7d58d, 0x3cb31d7d, 0x3ecc7218};
constexpr int kNumHashes = sizeof kHashes / sizeof kHashes[0];
int hashSlot(uint32_t h) {
  for (int i = 0; i < kNumHashes; ++i)
    if (kHashes[i] == h) return i;
  return -1;
}
// The TM slots vf20 tries, in its order (0x113b8b0 between 0x728 and 0x78).
constexpr uint32_t kSlots[] = {0xb0,  0x3b0, 0x490, 0x728, 0x78,  0x1c0, 0xf8,  0x1f8, 0x688, 0x98,
                               0x270, 0x3e0, 0x6b0, 0x740, 0x170, 0x260, 0x4b0, 0x2a8, 0xc8,  0x720,
                               0x2a0, 0x298, 0x250, 0x6b8, 0x640, 0x68,  0x70,  0x88,  0x6f0};
constexpr int kNumSlots = sizeof kSlots / sizeof kSlots[0];
constexpr int kNoSlot = 0x7fff;

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  int took[0x800 / 8] = {};
  const uint8_t* base;
  // Answers.
  int taker, tisN, tipN;
  bool b030, b8b0, b4e0, stick, gok, charging, vf20, vf21, vf22, vf23, comp54Ok;
  bool present[2][kNumHashes];
  uint8_t idx[2][kNumHashes];
  uint32_t tag;
  float camX, camY, yaw, pitch, tis[2], tsm, tip[3];
  Vec3 vel, gdir;
  Quat q;
  int curType;  // the port's message: 0 move, 1 update
  const void* drvVt[0x20] = {};
  const void* tmVt[0xf0] = {};
  const void* moverVt[0x20] = {};
  const void* camVt[0x20] = {};
  const void* lookVt[0x20] = {};
  alignas(16) uint8_t drv[0x180] = {}, proc[0x170] = {}, data[0x40] = {}, actorObj[0x90] = {}, xform[0x80] = {},
                      tm[0x10] = {}, cache[0x330] = {}, graph[0x560] = {}, mover[0x690] = {}, look[0x1c0] = {},
                      cam[0x10] = {}, combat[0x880] = {}, alert[0x70] = {}, stance[0x60] = {}, button[0x180] = {},
                      o1a0[0x10] = {}, tracker[0x300] = {}, comp54[0x60] = {}, moveDef[0x20] = {}, updDef[0x20] = {},
                      msg[0x10] = {}, enumMgr[0x28] = {};
  uint32_t tags[0x100];
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) {
  val(who, uint32_t(k));
  if (who) c.cnt[k]++;
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint8_t* cacheAt(uint32_t off) { return get<uint8_t*>(c.cache + off); }
int typeOf(const void* def) { return def == c.moveDef ? 0 : (need(def == c.updDef), 1); }

bool tm(int who, uint32_t slot) {
  call(who, kTm), val(who, slot);
  const bool took = int(slot) == c.taker;
  if (who && took) c.took[slot / 8]++;
  return took;
}
void set(int who, int type, uint32_t idx, const void* v, uint32_t size) {
  call(who, kSet), val(who, uint8_t(type)), val(who, idx), val(who, size), put_bytes(who, v, size);
}

// ---- the original's callees ----
MSABI void s_initDriver(uint8_t* d) { need(d == c.drv), call(1, kInitDriver), d[0x20] ^= 0x5a; }
MSABI const void* s_msgType(const uint8_t* desc) {
  call(1, kMsgType), val(1, uint32_t(desc - c.base));
  return desc == c.base + 0x545f048 ? (const void*)c.moveDef : (need(desc == c.base + 0x545f060), c.updDef);
}
MSABI void s_subscribe(uint8_t* d, const uint8_t* q) {
  need(d == c.drv && get<uint64_t>(q + 8) == 0 && get<uint64_t>(q + 0x20) == 0);
  call(1, kSubscribe), val(1, uint32_t(get<const uint8_t*>(q) - c.base)), val(1, get<uint64_t>(q + 0x18));
  val(1, get<uint32_t>(q + 0x28));
}
MSABI void s_baseEnter(uint8_t* d, const uint8_t* data) { need(d == c.drv && data == c.data), call(1, kBaseEnter); }
MSABI void s_baseExit(uint8_t* d) { need(d == c.drv), call(1, kBaseExit); }
MSABI void s_lookTarget(uint8_t* l) { need(l == c.look), call(1, kLookTarget), l[0x1b4] ^= 0x41; }
MSABI void* s_compFind(uint8_t* at, uint32_t cls) {
  need(at == c.actorObj + 0x58 && cls == uint32_t(uintptr_t(c.base + 0xb223640)));
  return call(1, kComp54), c.comp54Ok ? c.comp54 : nullptr;
}
MSABI void s_velocity(uint8_t* m, Vec3* v, uint8_t one) {
  need(m == c.mover && one == 1);
  call(1, kVelocity), *v = c.vel;
}
MSABI uint32_t s_graphTag(void* g, uint32_t h) { return need(g == c.graph), call(1, kGraphTag), val(1, h), c.tag; }
MSABI bool s_stick(void* a, void* p1, void* p2, float x, float y) {
  need(a == c.actorObj && p1 && p2);
  return call(1, kStick), val(1, x), val(1, y), c.stick;
}
MSABI bool s_graphFacing(void* g, Vec3* dir, const uint8_t* q) {
  need(g == c.graph);
  call(1, kGraphFacing), put_bytes(1, dir, 12), put_bytes(1, q, 0x1b);
  if (c.gok) *dir = c.gdir;
  return c.gok;
}
MSABI const uint8_t* s_fieldIndex(const uint8_t* def, uint32_t h) {
  const int t = typeOf(def - 0x10), i = hashSlot(h);
  need(i >= 0);
  return c.present[t][i] ? &c.idx[t][i] : nullptr;
}
MSABI void s_fieldSet(const uint8_t* m, uint32_t idx, const void* v, uint32_t size) {
  set(1, typeOf(get<const void*>(m)), idx, v, size);
}
MSABI void s_send(uint8_t* d, const uint8_t* m) { need(d == c.drv), call(1, kSend), val(1, uint8_t(typeOf(get<const void*>(m)))); }
MSABI bool s_b030(void* t) { return need(t == c.tm), call(1, kTmB030), c.b030; }
MSABI bool s_b8b0(void* t, uint32_t z) { return need(t == c.tm && z == 0), call(1, kTmB8b0), c.b8b0; }
MSABI bool s_b4e0(void* t, uint32_t z) { return need(t == c.tm && z == 0), call(1, kTmB4e0), c.b4e0; }
MSABI void s_strafeData(uint8_t* q) {
  call(1, kStrafeData);
  for (int i = 0; i < 0x18; ++i) q[i] = uint8_t(0xa0 + i);
}
MSABI void s_toggleOn(void* o, uint8_t one) { need(o == c.o1a0 && one == 1), call(1, kToggle), val(1, uint8_t(1)); }
MSABI void s_toggleOff(void* o, uint8_t one) {
  need((o == c.o1a0 || o == c.comp54) && one == 1);
  call(1, kToggle), val(1, uint8_t(o == c.comp54 ? 2 : 0));
}
MSABI float s_camX(void* o) { return need(o == c.cam), call(1, kCamX), c.camX; }
MSABI float s_camY(void* o) { return need(o == c.cam), call(1, kCamY), c.camY; }
MSABI void s_lookUpdate(uint8_t* l, uint32_t z) { need(l == c.look && z == 0), call(1, kLookUpdate), l[0x1b4] ^= 0x82; }
MSABI float s_lookYaw(void* l) { return need(l == c.look), call(1, kLookYaw), c.yaw; }
MSABI float s_lookPitch(void* l) { return need(l == c.look), call(1, kLookPitch), c.pitch; }
MSABI float s_tis(void* d) { return need(d == c.drv), call(1, kTis), c.tis[c.tisN++ & 1]; }
MSABI void s_graphUpdate(uint8_t* g, uint8_t one) {
  need(g == c.graph && one == 1 && (get<uint32_t>(g + 0x48) & 2));
  call(1, kGraphUpdate);
}
MSABI void s_moverTurn(void* m, Quat* q) { need(m == c.mover), call(1, kMoverTurn), *q = c.q; }
MSABI float s_tsm(void* d) { return need(d == c.drv), call(1, kTsm), c.tsm; }
MSABI void s_updDir(const uint8_t* m, void* a, const Vec3* dir) {
  need(typeOf(get<const void*>(m)) == 1 && a == c.actorObj);
  call(1, kUpdDir), put_bytes(1, dir, 12);
}
MSABI void s_updTime1(void* d, const uint8_t* m, float t) {
  need(d == c.drv && typeOf(get<const void*>(m)) == 1);
  call(1, kUpdTime1), val(1, t);
}
MSABI void s_updTime2(void* d, const uint8_t* m) { need(d == c.drv && typeOf(get<const void*>(m)) == 1), call(1, kUpdTime2); }
MSABI void s_updSend(void* d, const uint8_t* m) { need(d == c.drv && typeOf(get<const void*>(m)) == 1), call(1, kUpdSend); }
MSABI void* s_proc(void* d) { return need(d == c.drv), c.proc; }
MSABI float s_tip(void* p, uint32_t z) {
  need(p == c.proc && z == 0 && c.tipN < 3);
  return call(1, kTip), c.tip[c.tipN++];
}

// The TM slots.
template <uint32_t S>
MSABI bool s_tmNone(void* t) {
  return need(t == c.tm), tm(1, S);
}
template <uint32_t S>
MSABI bool s_tmU1(void* t, uint32_t a) {
  return need(t == c.tm), val(1, a), tm(1, S);
}
template <uint32_t S>
MSABI bool s_tmU2(void* t, uint32_t a, uint32_t b) {
  return need(t == c.tm), val(1, a), val(1, b), tm(1, S);
}
template <uint32_t S>
MSABI bool s_tmU3(void* t, uint32_t a, uint32_t b, uint32_t d) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), tm(1, S);
}
MSABI bool s_tmb0(void* t, const Vec3* v, uint32_t a, uint32_t b) {
  return need(t == c.tm), put_bytes(1, v, 12), val(1, a), val(1, b), tm(1, 0xb0);
}
MSABI bool s_tm3b0(void* t, uint32_t a, uint32_t b, float f) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, f), tm(1, 0x3b0);
}
MSABI bool s_tm490(void* t, uint8_t a, uint32_t b, uint32_t d, uint8_t e, uint8_t f, uint8_t g) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), val(1, e), val(1, f), val(1, g), tm(1, 0x490);
}
MSABI bool s_tm170(void* t, float f) { return need(t == c.tm), val(1, f), tm(1, 0x170); }
MSABI bool s_tm2a8(void* t, uint8_t a, uint32_t b, uint64_t d, uint64_t e, float f) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), val(1, e), val(1, f), tm(1, 0x2a8);
}
MSABI bool s_tmc8(void* t, float f, uint32_t a, uint32_t b) { return need(t == c.tm), val(1, f), val(1, a), val(1, b), tm(1, 0xc8); }
MSABI bool s_tm68(void* t, uint8_t a, uint32_t b, uint32_t d, uint8_t bit, uint32_t anim, uint64_t q, float one,
                  uint8_t e, uint8_t f, uint8_t g, uint8_t h, float z, uint8_t i) {
  need(t == c.tm);
  val(1, a), val(1, b), val(1, d), val(1, bit), val(1, anim), val(1, q), val(1, one);
  val(1, e), val(1, f), val(1, g), val(1, h), val(1, z), val(1, i);
  return tm(1, 0x68);
}
MSABI bool s_tm70(void* t, uint32_t mode, uint32_t b, uint32_t d, uint8_t e, uint32_t h1, uint32_t h2, uint32_t h3,
                  float f1, uint8_t g, uint32_t h, float f2) {
  need(t == c.tm);
  val(1, mode), val(1, b), val(1, d), val(1, e), val(1, h1), val(1, h2), val(1, h3), val(1, f1), val(1, g);
  val(1, h), val(1, f2);
  return tm(1, 0x70);
}
MSABI bool s_tm88(void* t, uint32_t z, const Vec3* f) {
  need(t == c.tm);
  val(1, z), val(1, f != nullptr);
  if (f) need(f == reinterpret_cast<const Vec3*>(c.drv + 0x14c));
  return tm(1, 0x88);
}
MSABI bool s_tm6f0(void* t, const uint8_t* q) { return need(t == c.tm), put_bytes(1, q, 0x18), tm(1, 0x6f0); }
MSABI bool s_charging(void* t) { return need(t == c.tm), call(1, kCharging), c.charging; }

// The driver's own virtuals.
MSABI void s_vf19(uint8_t* d, const uint8_t* m, float dt) {
  need(d == c.drv && typeOf(get<const void*>(m)) == 0);
  call(1, kVf19), val(1, dt);
}
MSABI bool s_vf20(uint8_t* d) { return need(d == c.drv), call(1, kVf20), c.vf20; }
MSABI bool s_vf21(uint8_t* d) { return need(d == c.drv), call(1, kVf21), c.vf21; }
MSABI bool s_vf22(uint8_t* d) { return need(d == c.drv), call(1, kVf22), c.vf22; }
MSABI bool s_vf23(uint8_t* d) { return need(d == c.drv), call(1, kVf23), c.vf23; }

// ---- the port's env: the same calls and answers ----
struct Port final : IdleDriverEnv {
  void InitDriver() override { call(0, kInitDriver), c.drv[0x20] ^= 0x5a; }
  uint64_t MessageType(uint32_t desc) override {
    call(0, kMsgType), val(0, desc);
    return uint64_t(desc == 0x545f048 ? (const void*)c.moveDef : (const void*)c.updDef);
  }
  void Subscribe(uint32_t handler, uint32_t key) override {
    call(0, kSubscribe), val(0, handler), val(0, get<uint64_t>(c.base + key)), val(0, 0x10101u);
  }
  void BaseOnEnter() override { call(0, kBaseEnter); }
  void BaseOnExit() override { call(0, kBaseExit); }
  void Combat870(int32_t v) override {
    if (uint8_t* o = cacheAt(0xd8)) put(o + 0x870, v);
  }
  void GraphHold(bool on) override {
    if (uint8_t* g = cacheAt(0x50)) put(g + 0x48, (get<uint32_t>(g + 0x48) & ~2u) | (on ? 2u : 0u));
  }
  uint8_t* LookFlags() override {
    uint8_t* l = cacheAt(0x118);
    return l ? l + 0x1b4 : nullptr;
  }
  void LookRefreshTarget() override { call(0, kLookTarget), c.look[0x1b4] ^= 0x41; }
  uint32_t GlobalTag(int32_t i) override { return c.tags[0x80 + i]; }
  void Component54Release() override {
    call(0, kComp54);
    if (c.comp54Ok) call(0, kToggle), val(0, uint8_t(2));
  }
  Vec3 GraphRoot() override { return get<Vec3>(c.graph + 0x54c); }
  Vec3 ActorScale() override {
    const uint8_t* m = get<const uint8_t*>(c.actorObj);
    return m ? get<Vec3>(m + 0x70) : Vec3{1.0f, 1.0f, 1.0f};
  }
  Vec3 MoverVelocity() override { return call(0, kVelocity), c.vel; }
  uint32_t GraphTag(uint32_t h) override { return call(0, kGraphTag), val(0, h), c.tag; }
  bool DropEdge() override { return call(0, kStick), val(0, 1.0f), val(0, 0.5f), c.stick; }
  bool GraphFacing(const Vec3& facing, Vec3* dir) override {
    call(0, kGraphFacing), put_bytes(0, dir, 12);
    uint8_t q[0x1b] = {};
    put(q, facing), put(q + 0xc, 100000.0f), put(q + 0x10, 0.0f), put(q + 0x14, 1e30f);
    put<uint16_t>(q + 0x18, 0x100), q[0x1a] = 1;
    put_bytes(0, q, sizeof q);
    if (c.gok) *dir = c.gdir;
    return c.gok;
  }
  void MessageSet(uint32_t h, const void* v, uint32_t size) override {
    const int i = hashSlot(h);
    set(0, c.curType, c.present[c.curType][i] ? c.idx[c.curType][i] : 0xffffffffu, v, size);
  }
  void MessageBegin(uint64_t type) override { c.curType = typeOf((const void*)type); }
  void SendMessageA() override { call(0, kSend), val(0, uint8_t(c.curType)); }
  void Vf19(float dt) override { call(0, kVf19), val(0, dt); }
  bool Has1a0() override { return cacheAt(0x1a0); }
  bool TmCharging() override { return call(0, kCharging), c.charging; }
  void Toggle1a0(bool on) override { call(0, kToggle), val(0, uint8_t(on)); }
  bool HasTracker() override { return cacheAt(0x250); }
  float TrackerCharge() override { return get<float>(c.tracker + 0x2fc); }
  float CameraStickX() override { return call(0, kCamX), c.camX; }
  float CameraStickY() override { return call(0, kCamY), c.camY; }
  void LookUpdate() override { call(0, kLookUpdate), c.look[0x1b4] ^= 0x82; }
  float LookYaw() override { return call(0, kLookYaw), c.yaw; }
  float LookPitch() override { return call(0, kLookPitch), c.pitch; }
  float TimeInState() override { return call(0, kTis), c.tis[c.tisN++ & 1]; }
  void GraphUpdate() override {
    call(0, kGraphUpdate);
    put(c.graph + 0x48, get<uint32_t>(c.graph + 0x48) & ~2u);
  }
  Quat MoverTurn() override { return call(0, kMoverTurn), c.q; }
  float TimeSinceMessage() override { return call(0, kTsm), c.tsm; }
  Vec3 MoverFacing() override { return get<Vec3>(c.mover + 0x680); }
  const Mat4* ActorMatrix() override { return get<const Mat4*>(c.actorObj); }
  void UpdateDirection(const Vec3& dir) override { call(0, kUpdDir), put_bytes(0, &dir, 12); }
  void UpdateTime() override { call(0, kUpdTime1), val(0, 0.05f), call(0, kUpdTime2); }
  void SendUpdate() override { call(0, kUpdSend); }

  bool Tm(uint32_t vf) override {
    switch (vf) {
      case 0xb0: val(0, Vec3{0, 0, 0}), val(0, 0u), val(0, 0u); break;
      case 0x3b0: val(0, 0u), val(0, 0xffffffffu), val(0, 1.0f); break;
      case 0x490:
        val(0, uint8_t(1)), val(0, 0u), val(0, 0u), val(0, uint8_t(1)), val(0, uint8_t(0)), val(0, uint8_t(0));
        break;
      case 0xf8: case 0x6b8: val(0, 0u); break;
      case 0x688: val(0, 0u), val(0, 0u), val(0, 0u); break;
      case 0x3e0: val(0, 2u), val(0, 0u), val(0, 0u); break;
      case 0x170: val(0, 0.2f); break;
      case 0x260: val(0, 0u), val(0, 1u); break;
      case 0x2a8: val(0, uint8_t(3)), val(0, 0x22u), val(0, uint64_t(0)), val(0, uint64_t(0)), val(0, 0.2f); break;
      case 0xc8: val(0, 0.2f), val(0, 0u), val(0, 0u); break;
      case 0x2a0: val(0, 0x1622dd14u); break;
      case 0x298: val(0, 0x1622dd14u), val(0, 0u); break;
      default: break;
    }
    return tm(0, vf);
  }
  bool Tm113b030() override { return call(0, kTmB030), c.b030; }
  bool Tm113b8b0() override { return call(0, kTmB8b0), c.b8b0; }
  bool Tm113b4e0() override { return call(0, kTmB4e0), c.b4e0; }
  bool TmRun(uint32_t mode) override {
    val(0, mode), val(0, 0u), val(0, 0u), val(0, uint8_t(0)), val(0, 0xccf0abb4u), val(0, 0xbc424c14u);
    val(0, 0x6c5e4010u), val(0, 0.0f), val(0, uint8_t(0)), val(0, 0u), val(0, 0.0f);
    return tm(0, 0x70);
  }
  bool TmRunFacing(const Vec3* f) override { return val(0, 0u), val(0, f != nullptr), tm(0, 0x88); }
  bool TmIdle(uint32_t anim) override {
    val(0, uint8_t(1)), val(0, 0u), val(0, 0u), val(0, uint8_t(1)), val(0, anim), val(0, uint64_t(0)), val(0, 1.0f);
    val(0, uint8_t(0)), val(0, uint8_t(1)), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, 0.0f), val(0, uint8_t(0));
    return tm(0, 0x68);
  }
  bool TmStrafeStand(bool alerted) override {
    call(0, kStrafeData);
    uint8_t q[0x18];
    for (int i = 0; i < 0x18; ++i) q[i] = uint8_t(0xa0 + i);
    q[0] = 1, q[0x10] = alerted;
    return put_bytes(0, q, sizeof q), tm(0, 0x6f0);
  }
  bool Alerted() override {
    const uint8_t* a = cacheAt(0x128);
    return a && get<int32_t>(a + 0x68) != 0;
  }
  int32_t CombatStance() override { return get<int32_t>(c.stance + 0x50); }
  bool HoldButton() override { return get<uint32_t>(c.button + 0x174) >> 1 & 1; }
  float ProcTimeInPhase() override {
    need(c.tipN < 3);
    return call(0, kTip), c.tip[c.tipN++];
  }
  bool Vf20() override { return call(0, kVf20), c.vf20; }
  bool Vf21() override { return call(0, kVf21), c.vf21; }
  bool Vf22() override { return call(0, kVf22), c.vf22; }
  bool Vf23() override { return call(0, kVf23), c.vf23; }
};

// f: the function under test; the pointers it reads unchecked always exist.
void randomize(Rng& r, int f) {
  for (auto& b : c.drv) b = uint8_t(r.next());
  put64(c.drv, c.drvVt);
  put64(c.drv + 0x10, c.actorObj);
  put64(c.drv + 0x110, c.tm);
  put64(c.drv + 0x128, c.cache);
  put64(c.drv + 0xf0, c.updDef);
  put64(c.drv + 0xf8, c.moveDef);
  for (int i = 0; i < 3; ++i) {
    put(c.drv + 0x140 + 4 * i, val(r, -1, 1));
    put(c.drv + 0x14c + 4 * i, val(r, -1, 1));
  }
  put(c.drv + 0x160, r.chance(40) ? 1e30f : val(r, 0, 8));
  put(c.drv + 0x164, val(r, 0, 2));
  put(c.drv + 0x168, val(r, -0.1f, 0.6f));
  put(c.drv + 0x16c, r.chance(30) ? 0.0f : val(r, -1, 2));
  const uint32_t tags[] = {0xdbbbceaf, 0x4796a3f6, 0x248b72be, uint32_t(r.next())};
  put(c.drv + 0x174, tags[r.next() % 4]);
  put<int32_t>(c.drv + 0x178, int32_t(r.next() % 3));

  for (auto& b : c.proc) b = uint8_t(r.next());
  put64(c.proc + 0xf0, c.cache);
  put<int32_t>(c.proc + 0x110, r.chance(90) ? int32_t(r.next() % 4) : int32_t(r.next()));
  for (int o = 0x11c; o <= 0x128; o += 4) put(c.proc + o, r.chance(30) ? -1.0f : val(r, -0.5f, 2.0f));
  c.proc[0x166] = r.chance(50) ? 0 : 1;

  for (auto& b : c.data) b = uint8_t(r.next());
  c.data[0x33] = r.chance(30) ? 0xff : uint8_t(r.next() % 0x20);

  put64(c.cache + 0x50, c.graph);
  put64(c.cache + 0xd8, f != 3 || r.chance(80) ? c.combat : nullptr);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x108, c.cam);
  put64(c.cache + 0x118, f != 3 || r.chance(80) ? c.look : nullptr);
  put64(c.cache + 0x128, r.chance(80) ? c.alert : nullptr);
  put64(c.cache + 0x1a0, r.chance(70) ? c.o1a0 : nullptr);
  put64(c.cache + 0x250, r.chance(80) ? c.tracker : nullptr);
  put64(c.cache + 0x2a8, c.stance);
  put64(c.cache + 0x2c0, c.button);
  if (f == 3 && r.chance(20)) put64(c.cache + 0x50, nullptr);
  for (auto& b : c.graph) b = uint8_t(r.next());
  for (int i = 0; i < 3; ++i) put(c.graph + 0x54c + 4 * i, val(r, -0.2f, 0.2f));
  for (auto& b : c.mover) b = uint8_t(r.next());
  put64(c.mover, c.moverVt);
  for (int i = 0; i < 3; ++i) put(c.mover + 0x680 + 4 * i, r.chance(10) ? 0.0f : val(r, -1, 1));
  for (auto& b : c.look) b = uint8_t(r.next());
  put64(c.look, c.lookVt);
  for (auto& b : c.combat) b = uint8_t(r.next());
  put<int32_t>(c.alert + 0x68, r.chance(50) ? 0 : 1);
  put<int32_t>(c.stance + 0x50, r.chance(90) ? int32_t(r.next() % 3) : int32_t(r.next()));
  put<uint32_t>(c.button + 0x174, uint32_t(r.next()));
  put(c.tracker + 0x2fc, r.chance(50) ? 0.0f : val(r, -0.1f, 1));
  for (auto& b : c.xform) b = uint8_t(r.next());
  for (int i = 0; i < 16; ++i) put(c.xform + 4 * i, val(r, -1, 1));
  for (int i = 0; i < 3; ++i) put(c.xform + 0x70 + 4 * i, val(r, 0.5f, 2));
  put64(c.actorObj, r.chance(90) ? c.xform : nullptr);
  put<uint16_t>(c.actorObj + 0x88, 0);
  for (auto& t : c.tags) t = uint32_t(r.next());
  for (int t = 0; t < 2; ++t)
    for (int i = 0; i < kNumHashes; ++i) c.present[t][i] = r.chance(85), c.idx[t][i] = uint8_t(t * 8 + i);
  put64(c.msg, c.moveDef);

  c.taker = r.chance(25) ? kNoSlot : int(kSlots[r.next() % kNumSlots]);
  c.tisN = 0;
  c.b030 = r.chance(5), c.b8b0 = r.chance(5), c.b4e0 = r.chance(30), c.stick = r.chance(30), c.gok = r.chance(50);
  c.charging = r.chance(50), c.vf20 = r.chance(30), c.vf21 = r.chance(30), c.vf22 = r.chance(30);
  c.vf23 = r.chance(30), c.comp54Ok = r.chance(80);
  c.tag = tags[r.next() % 4];
  c.camX = r.chance(50) ? 0.0f : val(r, -1, 1), c.camY = r.chance(50) ? 0.0f : val(r, -1, 1);
  c.yaw = val(r, -2, 2), c.pitch = val(r, -1, 1);
  c.tis[0] = val(r, 0, 2), c.tis[1] = r.chance(70) ? c.tis[0] : val(r, 0, 2);
  c.tsm = val(r, 0, 0.3f);
  for (float& t : c.tip) t = val(r, -0.5f, 2.5f);
  c.vel = {val(r, -6, 6), val(r, -6, 6), val(r, -6, 6)};
  c.gdir = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
  c.q = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"state_idle_driver_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x119f2a0, (const void*)&s_initDriver},  {0x3505f00, (const void*)&s_msgType},
      {0x29b9ef0, (const void*)&s_subscribe},   {0x3678b70, (const void*)&s_baseEnter},
      {0x119f330, (const void*)&s_baseExit},    {0xf69f40, (const void*)&s_lookTarget},
      {0x29bea20, (const void*)&s_compFind},    {0x28cc260, (const void*)&s_graphTag},
      {0xf0c660, (const void*)&s_stick},        {0x28c8f30, (const void*)&s_graphFacing},
      {0x3093b20, (const void*)&s_fieldIndex},  {0x3505730, (const void*)&s_fieldSet},
      {0x3678bf0, (const void*)&s_send},        {0x113b030, (const void*)&s_b030},
      {0x113b8b0, (const void*)&s_b8b0},        {0x113b4e0, (const void*)&s_b4e0},
      {0x1134ec0, (const void*)&s_strafeData},  {0x10f8140, (const void*)&s_toggleOn},
      {0x10f7600, (const void*)&s_toggleOff},   {0xf68eb0, (const void*)&s_lookUpdate},
      {0x3673d70, (const void*)&s_tis},         {0x28ce350, (const void*)&s_graphUpdate},
      {0x35137d0, (const void*)&s_moverTurn},   {0x3678de0, (const void*)&s_tsm},
      {0x3536d00, (const void*)&s_updDir},      {0x3678d40, (const void*)&s_updTime1},
      {0x3678cb0, (const void*)&s_updTime2},    {0x3678e20, (const void*)&s_updSend},
      {0x119f3f0, (const void*)&s_proc},        {0x3673d20, (const void*)&s_tip},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  const std::pair<uint32_t, const void*> tms[] = {
      {0xb0, (const void*)&s_tmb0},           {0x3b0, (const void*)&s_tm3b0},
      {0x490, (const void*)&s_tm490},         {0x728, (const void*)&s_tmNone<0x728>},
      {0x78, (const void*)&s_tmNone<0x78>},   {0x1c0, (const void*)&s_tmNone<0x1c0>},
      {0xf8, (const void*)&s_tmU1<0xf8>},     {0x1f8, (const void*)&s_tmNone<0x1f8>},
      {0x688, (const void*)&s_tmU3<0x688>},   {0x98, (const void*)&s_tmNone<0x98>},
      {0x270, (const void*)&s_tmNone<0x270>}, {0x3e0, (const void*)&s_tmU3<0x3e0>},
      {0x6b0, (const void*)&s_tmNone<0x6b0>}, {0x740, (const void*)&s_tmNone<0x740>},
      {0x170, (const void*)&s_tm170},         {0x260, (const void*)&s_tmU2<0x260>},
      {0x4b0, (const void*)&s_tmNone<0x4b0>}, {0x2a8, (const void*)&s_tm2a8},
      {0xc8, (const void*)&s_tmc8},           {0x720, (const void*)&s_tmNone<0x720>},
      {0x2a0, (const void*)&s_tmU1<0x2a0>},   {0x298, (const void*)&s_tmU2<0x298>},
      {0x250, (const void*)&s_tmNone<0x250>}, {0x6b8, (const void*)&s_tmU1<0x6b8>},
      {0x640, (const void*)&s_tmNone<0x640>}, {0x68, (const void*)&s_tm68},
      {0x70, (const void*)&s_tm70},           {0x88, (const void*)&s_tm88},
      {0x6f0, (const void*)&s_tm6f0},         {0x6a8, (const void*)&s_charging},
  };
  for (auto [off, fn] : tms) c.tmVt[off / 8] = fn;
  put64(c.tm, c.tmVt);
  c.drvVt[0x98 / 8] = (const void*)&s_vf19;
  c.drvVt[0xa0 / 8] = (const void*)&s_vf20;
  c.drvVt[0xa8 / 8] = (const void*)&s_vf21;
  c.drvVt[0xb0 / 8] = (const void*)&s_vf22;
  c.drvVt[0xb8 / 8] = (const void*)&s_vf23;
  c.moverVt[0x80 / 8] = (const void*)&s_velocity;
  c.camVt[0x90 / 8] = (const void*)&s_camX;
  c.camVt[0x98 / 8] = (const void*)&s_camY;
  c.lookVt[0x58 / 8] = (const void*)&s_lookYaw;
  c.lookVt[0x50 / 8] = (const void*)&s_lookPitch;
  put64(c.cam, c.camVt);
  put64(c.enumMgr + 0x20, c.tags + 0x80);
  o.exe.ref<void*>(0x9e9ba70) = c.enumMgr;
  // The startup initialiser completing the identity at 0xa019980.
  o.exe.ref<Mat4>(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

  using P = uint8_t*;
  auto o_reset = o.fn<MSABI void (*)(P)>(0x1363310);
  auto o_enter = o.fn<MSABI void (*)(P, P)>(0x1363450);
  auto o_check = o.fn<MSABI bool (*)(P)>(0x1363590);
  auto o_exit = o.fn<MSABI void (*)(P)>(0x13635d0);
  auto o_motion = o.fn<MSABI void (*)(P, P, float)>(0x13636a0);
  auto o_trans = o.fn<MSABI bool (*)(P)>(0x1363bf0);
  auto o_run = o.fn<MSABI bool (*)(P)>(0x1363f40);
  auto o_stance = o.fn<MSABI bool (*)(P)>(0x1364060);
  auto o_strafe = o.fn<MSABI bool (*)(P)>(0x13642f0);
  auto o_phaseA = o.fn<MSABI void (*)(P, float)>(0x1364850);
  auto o_phaseB = o.fn<MSABI void (*)(P, float)>(0x13649f0);
  static Port port;
  const char* names[] = {"vf10", "vf11", "vf12", "vf13", "vf19", "vf20", "vf21", "vf22", "vf23", "phaseA", "phaseB"};
  constexpr int kFns = sizeof names / sizeof names[0];
  int n_true[kFns] = {};
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomize(r, f);
      const float dt = r.chance(10) ? ext(r) : r.uni(0.0f, 0.05f);
      alignas(16) uint8_t d0[sizeof c.drv], p0[sizeof c.proc], l0[sizeof c.look], g0[sizeof c.graph],
          cb0[sizeof c.combat];
      std::memcpy(d0, c.drv, sizeof d0);
      std::memcpy(p0, c.proc, sizeof p0);
      std::memcpy(l0, c.look, sizeof l0);
      std::memcpy(g0, c.graph, sizeof g0);
      std::memcpy(cb0, c.combat, sizeof cb0);
      for (auto& l : c.log) l.clear();
      c.tisN = c.tipN = 0;
      uint32_t want = 0, got = 0;
      switch (f) {
        case 0: o_reset(c.drv); break;
        case 1: o_enter(c.drv, c.data); break;
        case 2: want = o_check(c.drv); break;
        case 3: o_exit(c.drv); break;
        case 4: o_motion(c.drv, c.msg, dt); break;
        case 5: want = o_trans(c.drv); break;
        case 6: want = o_run(c.drv); break;
        case 7: want = o_stance(c.drv); break;
        case 8: want = o_strafe(c.drv); break;
        case 9: o_phaseA(c.drv, dt); break;
        case 10: o_phaseB(c.drv, dt); break;
      }
      alignas(16) uint8_t dW[sizeof c.drv], pW[sizeof c.proc], lW[sizeof c.look], gW[sizeof c.graph],
          cbW[sizeof c.combat];
      std::memcpy(dW, c.drv, sizeof dW);
      std::memcpy(pW, c.proc, sizeof pW);
      std::memcpy(lW, c.look, sizeof lW);
      std::memcpy(gW, c.graph, sizeof gW);
      std::memcpy(cbW, c.combat, sizeof cbW);
      std::memcpy(c.drv, d0, sizeof d0);
      std::memcpy(c.proc, p0, sizeof p0);
      std::memcpy(c.look, l0, sizeof l0);
      std::memcpy(c.graph, g0, sizeof g0);
      std::memcpy(c.combat, cb0, sizeof cb0);
      c.tisN = c.tipN = 0;
      c.curType = 0;
      auto& d = *reinterpret_cast<IdleDriver*>(c.drv);
      auto& p = *reinterpret_cast<IdleProc*>(c.proc);
      const auto& data = *reinterpret_cast<const IdleData*>(c.data);
      switch (f) {
        case 0: IdleDriverReset(d, port); break;
        case 1: IdleDriverOnEnter(d, data, port); break;
        case 2: got = IdleDriverCheck(port); break;
        case 3: IdleDriverOnExit(d, port); break;
        case 4: IdleDriverMotion(d, p, dt, port); break;
        case 5: got = IdleDriverTransitions(port); break;
        case 6: got = IdleDriverRunExit(d, p, port); break;
        case 7: got = IdleDriverStance(d, p, port); break;
        case 8: got = IdleDriverStrafeStand(port); break;
        case 9: IdleDriverPhaseA(d, dt, port); break;
        case 10: IdleDriverPhaseB(d, p, dt, port); break;
      }
      char what[64];
      std::snprintf(what, sizeof what, "%s result", names[f]);
      k.eq_u32(got, want, what, i);
      std::snprintf(what, sizeof what, "%s calls", names[f]);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      std::snprintf(what, sizeof what, "%s driver", names[f]);
      k.eq_bytes({c.drv, sizeof c.drv}, {dW, sizeof dW}, what, i);
      std::snprintf(what, sizeof what, "%s processor", names[f]);
      k.eq_bytes({c.proc, sizeof c.proc}, {pW, sizeof pW}, what, i);
      std::snprintf(what, sizeof what, "%s look", names[f]);
      k.eq_bytes({c.look, sizeof c.look}, {lW, sizeof lW}, what, i);
      std::snprintf(what, sizeof what, "%s graph", names[f]);
      k.eq_bytes({c.graph, sizeof c.graph}, {gW, sizeof gW}, what, i);
      std::snprintf(what, sizeof what, "%s combat", names[f]);
      k.eq_bytes({c.combat, sizeof c.combat}, {cbW, sizeof cbW}, what, i);
      n_true[f] += want;
    }
  }
  std::fprintf(stderr, "%d cases; true: vf12 %d, vf20 %d, vf21 %d, vf22 %d, vf23 %d; original's calls: %d sets, %d "
               "graph facings, %d updates, %d toggles\nTM slots taken:", n, n_true[2], n_true[5], n_true[6],
               n_true[7], n_true[8], c.cnt[kSet], c.cnt[kGraphFacing], c.cnt[kUpdSend], c.cnt[kToggle]);
  for (uint32_t s : kSlots) std::fprintf(stderr, " %x:%d", s, c.took[s / 8]);
  std::fprintf(stderr, "\n");
  return k.report();
}
