// Oracle test of the hero's air combat helper (port/state/air_combat_helper.cpp): Spider-Man2.exe's 0x1052b40 (the builder), 0x1052f30 (the pick),
// 0x1053210, 0x10533b0 (a hit), 0x1053560 / 0x10536a0 (the processor's enter calls), 0x10537b0 (the exit), 0x1053150, 0x1053990, 0x1053dd0 beside the
// ports, each on a random helper image, a random config (entries, count entries, the override list) and random engine answers.
//  - The config is built twice from one case: as the port's structs and as the exe's memory (0x90-byte entries, 0x38-byte count entries, nodes with a
//    vtable whose vf1 answers the case's type hash). The engine callees are stubs answering from the case, the same answers for both sides, and logging
//    their calls: 0x107d240, 0xfe1060, 0x29bd7b0 (by the handle slot's place in the helper), 0x29ba570, 0x28a42c0, 0x28a8970, 0x29bd860 / 0x29bea20
//    (by the class), 0xfbe2c0, 0xfbd800, 0xf2fd50, 0xfaa600, 0xfaac80, 0xfaaca0. The curve and ramp readers 0xfaaa00 / 0xfaa960 and 0x1ee2fc0 run in
//    the exe.
//  - Compared: the helper image, the logs, the params handed to 0x28a42c0 (all but the padding the exe leaves to its stack: 0x2a, 0x2b, 0x4e, 0x4f,
//    0x72, 0x73, 0x7d .. 0x7f, 0x85 .. 0x87), the picks' indices and entries, the step, the flag.
//  - Values at every threshold are drawn often: the hit count against each entry's two counts and each count entry's MaxHitCount (the value and one
//    either side), the entry's fall speed against -(the hero's) and its two float neighbours, flags of every bit, counts that bring the hit count to
//    0 and 1 and wrap, the mover's 0x6dc at 0, -0 and NaN.
//  - Not covered: 0x1053a10, 0x1053100 (not reached in the take), the exe's own 0xfbd800 / 0xfbe2c0 / the handle tables (stubs).
// Needs the game files. Usage: state_air_combat_helper_oracle [cases] [seed]
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/air_combat_helper.h"
#include "oracle.h"

using namespace msm2;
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
  bool chance(int pct) { return int(next() % 100) < pct; }
  float range(float lo, float hi) { return lo + (hi - lo) * (float(next() >> 40) * (1.0f / 16777216.0f)); }
  int32_t pick(int32_t lo, int32_t hi) { return lo + int32_t(next() % uint64_t(hi - lo + 1)); }
};
const float kNone = 1e30f;
template <class T> void Put(uint8_t* p, T v) { std::memcpy(p, &v, sizeof v); }
template <class T> T Get(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
uint32_t Bits(float v) { return Get<uint32_t>(reinterpret_cast<const uint8_t*>(&v)); }
float Near(Rng& r, float v) { return std::nextafter(v, r.chance(50) ? INFINITY : -INFINITY); }
float Grid(Rng& r) { return 0.25f * float(int(r.next() % 33) - 16); }
float Value(Rng& r) {
  const int k = int(r.next() % 100);
  if (k < 55) return r.range(-8.0f, 8.0f);
  if (k < 75) return Grid(r);
  if (k < 82) return 0.0f;
  if (k < 88) return kNone;
  if (k < 91) return std::nanf("");
  if (k < 94) return -0.0f;
  if (k < 97) return r.range(-1000.0f, 1000.0f);
  return INFINITY;
}

constexpr uint32_t kCurveTypes[] = {0x7c95d2b7, 0xafaab1f0, 0xafb071d8, kAirCombatMotionBase};
constexpr uint32_t kRampTypes[] = {0xd47b6d68, 0x52e7b3dd, kAirCombatCushionBase};

// The exe's picture of the case: nodes with a vtable (vf1 reads the type at +0x30), 0x90-byte entries.
struct Node {
  alignas(16) uint8_t b[0x90];
};
MSABI uint32_t s_nodeType(const uint8_t* node) { return Get<uint32_t>(node + 0x30); }  // a config node's vf1
const void* g_vtable[2] = {nullptr, (const void*)&s_nodeType};

struct Case {
  // what both sides are given
  AirCombatConfig cfg;
  std::vector<AirCombatMoveEntry> over;
  bool hasConfig = true, hasOverride = false, compExists = false, recordExists = false, targetExists = false, hasChar = false, hasFlags = false,
       hasTargetMotion = false;
  AirCombatRecord rec{};
  uint32_t recordHandle = 0, newHandle = 0, f108 = 0, f10c = 0;
  float heroFall = 0, compStep = 0, mover6dc = 0;
  bool wam[256] = {};
  // the exe's picture
  alignas(16) uint8_t root[0x68];
  std::array<std::array<uint8_t, 0x90>, 8> exeMoves, exeOver;
  std::array<std::array<uint8_t, 0x38>, 8> exeCounts;
  std::array<Node, 160> pool;
  size_t used = 0;
  alignas(16) uint8_t heroComp[0x100], targetComp[0x100], newComp[0x100], ovrObj[0x40], targetObj[0x100], flagsComp[0x120], charComp[0x40],
      recBuf[0x100], recExt[0x500], owner[0x100], mover[0x700], actor[0x10];
  const uint8_t* cur = nullptr;  // the helper the exe runs on
  // logs and captures
  char log[2][96];
  int n[2] = {0, 0};
  uint8_t params[2][0x90];
  bool added[2] = {false, false};
  void note(int who, char what) {
    if (n[who] < 95) log[who][n[who]++] = what;
  }
  Node* alloc() {
    Node* p = &pool[used++];
    std::memset(p->b, 0, sizeof p->b);
    const void* vt = g_vtable;
    std::memcpy(p->b, &vt, 8);
    return p;
  }
} c;

uint8_t* CurveNode(const std::optional<AirCombatCurveNode>& n) {
  if (!n) return nullptr;
  Node* p = c.alloc();
  p->b[8] = n->enabled;
  Put(p->b + 0x10, n->f10), Put(p->b + 0x14, n->f14), Put(p->b + 0x18, n->f18), Put(p->b + 0x1c, n->f1c), Put(p->b + 0x20, n->f20);
  Put(p->b + 0x30, n->type);
  return p->b;
}
uint8_t* RampNode(const std::optional<AirCombatRampNode>& n) {
  if (!n) return nullptr;
  Node* p = c.alloc();
  Put(p->b + 8, n->f8), Put(p->b + 0xc, n->fc), Put(p->b + 0x30, n->type);
  return p->b;
}
void Mirror(const AirCombatMoveEntry& e, uint8_t* out, int id) {
  std::memset(out, 0xcd, 0x90);
  out[0x18] = e.enabled, out[0x19] = e.applyMoveCount;
  Put(out + 0x1c, e.count1c), Put(out + 0x20, e.count20);
  out[0x24] = e.ignoreVsFlyers;
  Put(out + 0x28, e.moveCount), Put(out + 0x2c, e.maxFallSpeed);
  out[0x38] = e.fallOverride;
  Put(out + 0x3c, e.fallHold), Put(out + 0x40, e.fallBlend);
  uint8_t* move = nullptr;
  if (e.move) {
    Node* p = c.alloc();
    Put(p->b + 8, e.move->key), Put(p->b + 0x30, e.move->type), Put(p->b + 0x80, id);
    move = p->b;
  }
  Put(out + 0x48, move);
  Put(out + 0x58, CurveNode(e.moveMotion)), Put(out + 0x68, CurveNode(e.impactMotion)), Put(out + 0x78, RampNode(e.cushion));
  uint8_t* typeinfo = nullptr;
  if (e.cushionType) {
    typeinfo = c.alloc()->b;
    Put(typeinfo + 8, e.cushionType);
  }
  Put(out + 0x80, typeinfo);
}

MSABI uint8_t* s_config() { return c.note(1, 'G'), c.hasConfig ? c.root : nullptr; }  // 0x107d240
MSABI uint8_t* s_overrides(const uint8_t*, uint64_t* out) {                                                   // 0xfe1060
  out[0] = reinterpret_cast<uint64_t>(c.exeOver.data()), out[1] = c.over.size();
  return reinterpret_cast<uint8_t*>(out);
}
MSABI uint8_t* s_handle(const uint8_t* slot) {  // 0x29bd7b0: the helper's +0x50 (the component) or +0x58 (the override object)
  const ptrdiff_t off = slot - c.cur;
  if (off == 0x50) return c.note(1, 'c'), c.compExists ? c.heroComp : nullptr;
  if (off == 0x58) return c.note(1, 'o'), c.hasOverride ? c.ovrObj : nullptr;
  std::fprintf(stderr, "0x29bd7b0 of an unknown slot\n"), std::abort();
}
MSABI void s_remove(uint8_t* comp, uint32_t zero) {  // 0x29ba570
  if (comp != c.heroComp || zero) std::fprintf(stderr, "0x29ba570 of something else\n"), std::abort();
  c.note(1, 'R');
}
MSABI uint8_t* s_add(const uint8_t* actor, const uint8_t* cls, const uint8_t* params) {  // 0x28a42c0
  if (actor != c.actor) std::fprintf(stderr, "0x28a42c0 on another actor\n"), std::abort();
  if (cls != ts::Oracle::get().exe.at(0xb215ce0)) std::fprintf(stderr, "0x28a42c0 of another class\n"), std::abort();
  c.note(1, 'C');
  std::memcpy(c.params[1], params, 0x90);
  c.added[1] = true;
  std::memset(c.newComp, 0, sizeof c.newComp);
  Put(c.newComp + 0x1c, c.newHandle);
  return c.newComp;
}
MSABI uint8_t* s_target(const uint8_t* slot) {  // 0x28a8970
  c.note(1, 't');
  const uint32_t h = Get<uint32_t>(slot);
  return h != 0 && c.targetExists ? c.targetObj : nullptr;
}
MSABI uint8_t* s_findComponent(const uint8_t*, const uint8_t* cls) {  // 0x29bd860 / 0x29bea20
  const auto& exe = ts::Oracle::get().exe;
  c.note(1, 'k');
  if (cls == exe.at(0xad6ec60)) return c.note(1, 'a'), c.hasChar ? c.charComp : nullptr;
  if (cls == exe.at(0xb2173d0)) return c.note(1, 'f'), c.hasFlags ? c.flagsComp : nullptr;
  if (cls == exe.at(0xb215ce0)) return c.note(1, 'm'), c.hasTargetMotion ? c.targetComp : nullptr;
  std::fprintf(stderr, "a component of an unknown class\n"), std::abort();
}
MSABI uint8_t* s_record(const uint8_t* slot) {  // 0xfbe2c0
  c.note(1, 'r');
  return c.recordExists && Get<uint32_t>(slot) == c.recordHandle ? c.recBuf : nullptr;
}
MSABI uint8_t s_wam(const uint8_t* rec, const uint8_t* selector) {  // 0xfbd800
  if (rec != c.recBuf) std::fprintf(stderr, "0xfbd800 of another record\n"), std::abort();
  const int id = Get<int>(selector - 8 + 0x80);
  c.note(1, 'W'), c.note(1, char('A' + id % 60));
  return c.wam[id];
}
MSABI float s_fall(const uint8_t*) { return c.note(1, 'S'), c.heroFall; }  // 0xf2fd50
MSABI void s_copy(const uint8_t*, const uint8_t* target, uint32_t flags) {  // 0xfaa600
  if (target != c.targetObj || flags != 1) std::fprintf(stderr, "0xfaa600 with other arguments\n"), std::abort();
  c.note(1, 'Y');
}
MSABI void s_end(uint8_t* comp) { c.note(1, comp == c.heroComp ? 'E' : '?'); }                  // 0xfaac80
MSABI void s_release(uint8_t* comp) { c.note(1, comp == c.heroComp ? 'b' : comp == c.targetComp ? 'B' : '?'); }  // 0xfaaca0

struct Port final : AirCombatHelperEnv {
  int IdOf(const AirCombatMoveEntry& e) {
    if (!c.cfg.moves.empty() && &e >= c.cfg.moves.data() && &e < c.cfg.moves.data() + c.cfg.moves.size()) return int(&e - c.cfg.moves.data());
    return 100 + int(&e - c.over.data());
  }
  const AirCombatConfig* Config() override { return c.note(0, 'G'), c.hasConfig ? &c.cfg : nullptr; }
  const std::vector<AirCombatMoveEntry>* Overrides(uint32_t) override { return c.note(0, 'o'), c.hasOverride ? &c.over : nullptr; }
  const AirCombatRecord* Record(uint32_t h) override { return c.note(0, 'r'), c.recordExists && h == c.recordHandle ? &c.rec : nullptr; }
  bool WamMatches(const AirCombatRecord&, const AirCombatMoveEntry& e) override {
    const int id = IdOf(e);
    return c.note(0, 'W'), c.note(0, char('A' + id % 60)), c.wam[id];
  }
  float HeroFallSpeed() override { return c.note(0, 'S'), c.heroFall; }
  void RemoveComponent(uint32_t) override {
    c.note(0, 'c');
    if (c.compExists) c.note(0, 'R');
  }
  uint32_t AddComponent(const uint8_t* params) override {
    c.note(0, 'C');
    std::memcpy(c.params[0], params, 0x90);
    c.added[0] = true;
    return c.newHandle;
  }
  bool TargetHasCharacter(uint32_t t) override {
    c.note(0, 't');
    if (!t || !c.targetExists) return false;
    c.note(0, 'k'), c.note(0, 'a');
    return c.hasChar;
  }
  void CopyToTarget(uint32_t) override { c.note(0, 't'), c.note(0, 'Y'); }
  bool TargetFlags(uint32_t t, uint32_t* f108, uint32_t* f10c) override {
    c.note(0, 't');
    if (!t || !c.targetExists) return false;
    c.note(0, 'k'), c.note(0, 'f');
    if (!c.hasFlags) return false;
    *f108 = c.f108, *f10c = c.f10c;
    return true;
  }
  bool ComponentStep(uint32_t, float* step) override {
    c.note(0, 'c');
    if (!c.compExists) return false;
    *step = c.compStep;
    return true;
  }
  void EndComponent(uint32_t) override {
    c.note(0, 'c');
    if (c.compExists) c.note(0, 'E');
  }
  void ReleaseCurveB(uint32_t) override {
    c.note(0, 'c');
    if (c.compExists) c.note(0, 'b');
  }
  void ReleaseTargetCurveB(uint32_t t) override {
    c.note(0, 't');
    if (!t || !c.targetExists) return;
    c.note(0, 'k'), c.note(0, 'm');
    if (c.hasTargetMotion) c.note(0, 'B');
  }
  float MoverField6dc() override { return c.mover6dc; }
};

AirCombatCurveNode RandomCurve(Rng& r) {
  AirCombatCurveNode n{};
  n.type = r.chance(92) ? kCurveTypes[r.next() % 4] : uint32_t(r.next());
  n.enabled = r.chance(85);
  n.f10 = Value(r), n.f14 = r.chance(70) ? std::fabs(Value(r)) : Value(r), n.f18 = Value(r), n.f1c = Bits(Value(r)), n.f20 = Value(r);
  return n;
}
AirCombatRampNode RandomRamp(Rng& r) {
  AirCombatRampNode n{};
  n.type = r.chance(92) ? kRampTypes[r.next() % 3] : uint32_t(r.next());
  n.f8 = Bits(Value(r)), n.fc = Bits(Value(r));
  return n;
}
int32_t Around(Rng& r, int32_t hc) {  // a count at the hit count or one either side, or none (-1), or anywhere
  const int k = int(r.next() % 100);
  if (k < 22) return -1;
  if (k < 70) return hc + r.pick(-1, 1);
  if (k < 80) return r.pick(-3, 12);
  return int32_t(r.next());
}
AirCombatMoveEntry RandomEntry(Rng& r, int32_t hc, float hero) {
  AirCombatMoveEntry e;
  e.enabled = r.chance(88), e.applyMoveCount = r.chance(70);
  e.count1c = Around(r, hc), e.count20 = Around(r, hc);
  e.ignoreVsFlyers = r.chance(25);
  e.moveCount = r.chance(70) ? r.pick(-1, 3) : int32_t(r.next());
  const int k = int(r.next() % 100);
  e.maxFallSpeed = k < 25 ? -hero : k < 35 ? Near(r, -hero) : k < 45 ? std::nextafter(-hero, r.chance(50) ? 1e9f : -1e9f) : k < 55 ? -1000.0f : Value(r);
  e.fallOverride = r.chance(70);
  e.fallHold = Value(r), e.fallBlend = Value(r);
  if (r.chance(92)) e.move = AirCombatMoveNode{r.chance(80) ? kAirCombatMoveWAM : r.chance(60) ? kAirCombatMoveNamed : uint32_t(r.next()), uint32_t(r.next()), 0};
  if (r.chance(85)) e.moveMotion = RandomCurve(r);
  if (r.chance(85)) e.impactMotion = RandomCurve(r);
  e.cushionType = r.chance(40) ? kAirCombatCushionBase : r.chance(30) ? 0 : kRampTypes[r.next() % 3];
  if (r.chance(75)) e.cushion = RandomRamp(r);
  return e;
}

// Sets a random case up: the config in both pictures, the engine's answers, the helper image.
void MakeCase(Rng& r, uint8_t* helper) {
  c.used = 0;
  for (size_t i = 0; i < sizeof c.heroComp; ++i) c.heroComp[i] = c.targetComp[i] = c.flagsComp[i % 0x100] = uint8_t(r.next());
  std::memset(c.recBuf, 0, sizeof c.recBuf), std::memset(c.recExt, 0, sizeof c.recExt), std::memset(c.owner, 0, sizeof c.owner);
  std::memset(c.mover, 0, sizeof c.mover), std::memset(c.targetObj, 0, sizeof c.targetObj);
  for (size_t i = 0; i < 0x90; i += 8) Put(helper + i, r.next());
  // the hit count: small, or at the edges of a 32-bit count
  const int k = int(r.next() % 100);
  const int32_t hc = k < 70 ? r.pick(-2, 20) : k < 78 ? 0 : k < 84 ? 1 : k < 90 ? INT32_MAX : k < 95 ? INT32_MIN : int32_t(r.next());
  Put(helper + 0x68, hc);
  Put(helper + 0x6c, r.chance(60) ? r.pick(-2, 20) : int32_t(r.next()));
  Put(helper + 0x78, r.chance(85) ? r.pick(1, 3) : r.chance(50) ? 0 : r.pick(-3, -1));
  Put(helper + 0x10, c.actor);
  Put(helper + 0x48, c.owner);
  Put(c.owner + 0xf8, c.mover);
  helper[0x84] = uint8_t(r.next());
  c.heroFall = r.chance(50) ? 55.0f : r.chance(60) ? std::fabs(Value(r)) : Value(r);
  c.hasConfig = true;
  c.hasOverride = r.chance(18);
  c.compExists = r.chance(60), c.targetExists = r.chance(70), c.hasChar = r.chance(70), c.hasFlags = r.chance(75), c.hasTargetMotion = r.chance(60);
  c.recordExists = r.chance(90);
  c.recordHandle = uint32_t(r.next()) | 1;
  if (r.chance(85)) Put(helper + 0x5c, c.recordHandle);  // the held hit's record (0x1053560 reads it from the helper)
  c.newHandle = uint32_t(r.next());
  c.f108 = r.chance(40) ? 0 : uint32_t(r.next()), c.f10c = r.chance(40) ? 0 : uint32_t(r.next());
  if (r.chance(30)) c.f108 = 1u << 29;
  if (r.chance(30)) c.f10c = 1u << 29;
  Put(c.flagsComp + 0x108, c.f108), Put(c.flagsComp + 0x10c, c.f10c);
  c.compStep = Value(r);
  Put(c.heroComp + 0xd8, c.compStep);
  c.mover6dc = r.chance(30) ? Value(r) : r.chance(25) ? 0.0f : r.chance(30) ? -0.0f : r.chance(35) ? Near(r, 0.0f) : r.range(-3.0f, 3.0f);
  Put(c.mover + 0x6dc, c.mover6dc);
  c.rec.count = r.chance(50) ? r.pick(0, 3) : r.pick(-2, 1);
  c.rec.target = uint32_t(r.next()) * uint32_t(r.chance(85));
  c.rec.flags = uint32_t(r.next());
  c.rec.noEnter = r.chance(20) ? uint8_t(r.next()) : 0;
  c.rec.noTarget = r.chance(30) ? uint8_t(r.next()) : 0;
  Put(c.recBuf + 0x60, c.rec.target), Put(c.recBuf + 0x68, c.rec.count), Put(c.recBuf + 0xd0, c.rec.flags);
  Put(c.recBuf + 0x90, c.recExt);
  c.recExt[0x1f2] = c.rec.noEnter, c.recExt[0x451] = c.rec.noTarget;
  Put(c.targetObj + 0x88, uint16_t(r.chance(50) ? 0 : 1));
  for (bool& w : c.wam) w = r.chance(30);
  // the config
  c.cfg = AirCombatConfig{};
  c.cfg.resetMoveCountForFlyers = r.chance(50);
  c.cfg.noMeleeResetTime = r.chance(70) ? 2.0f : Value(r);
  const int nMoves = r.chance(15) ? 0 : r.pick(1, 7), nCounts = r.chance(12) ? 0 : r.pick(1, 5), nOver = c.hasOverride ? r.pick(0, 3) : 0;
  c.over.clear();
  for (int i = 0; i < nMoves; ++i) c.cfg.moves.push_back(RandomEntry(r, hc, c.heroFall));
  for (int i = 0; i < nOver; ++i) c.over.push_back(RandomEntry(r, hc, c.heroFall));
  for (int i = 0; i < nCounts; ++i) {
    AirCombatCountEntry e;
    const int j = int(r.next() % 100);
    e.maxHitCount = j < 55 ? hc + r.pick(-1, 1) : r.pick(-2, 20);
    if (r.chance(85)) e.moveMotion = RandomCurve(r);
    c.cfg.counts.push_back(e);
  }
  if (r.chance(60)) c.cfg.defaultCushion = RandomRamp(r);
  // the exe's picture
  std::memset(c.root, 0, sizeof c.root);
  c.root[0x30] = c.cfg.resetMoveCountForFlyers;
  Put(c.root + 0x34, c.cfg.noMeleeResetTime);
  for (int i = 0; i < nMoves; ++i) Mirror(c.cfg.moves[size_t(i)], c.exeMoves[size_t(i)].data(), i);
  for (int i = 0; i < nOver; ++i) Mirror(c.over[size_t(i)], c.exeOver[size_t(i)].data(), 100 + i);
  Put(c.root + 0x38, c.exeMoves.data()), Put(c.root + 0x40, uint32_t(nMoves));
  for (int i = 0; i < nCounts; ++i) {
    uint8_t* out = c.exeCounts[size_t(i)].data();
    std::memset(out, 0xcd, 0x38);
    Put(out + 0x18, c.cfg.counts[size_t(i)].maxHitCount), Put(out + 0x20, CurveNode(c.cfg.counts[size_t(i)].moveMotion));
  }
  Put(c.root + 0x48, c.exeCounts.data()), Put(c.root + 0x50, uint32_t(nCounts));
  Put(c.root + 0x58, RampNode(c.cfg.defaultCushion));
}

const bool kPad[0x90] = {
    [0x2a] = true, [0x2b] = true, [0x4e] = true, [0x4f] = true, [0x72] = true, [0x73] = true, [0x7d] = true, [0x7e] = true,
    [0x7f] = true, [0x85] = true, [0x86] = true, [0x87] = true};
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 83);
  ts::Oracle& o = ts::Oracle::get();
  ts::Checker k{"state_air_combat_helper_oracle"};
  o.exe.patch_jump(0x107d240, (const void*)&s_config);
  o.exe.patch_jump(0xfe1060, (const void*)&s_overrides);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_handle);
  o.exe.patch_jump(0x29ba570, (const void*)&s_remove);
  o.exe.patch_jump(0x28a42c0, (const void*)&s_add);
  o.exe.patch_jump(0x28a8970, (const void*)&s_target);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findComponent);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findComponent);
  o.exe.patch_jump(0xfbe2c0, (const void*)&s_record);
  o.exe.patch_jump(0xfbd800, (const void*)&s_wam);
  o.exe.patch_jump(0xf2fd50, (const void*)&s_fall);
  o.exe.patch_jump(0xfaa600, (const void*)&s_copy);
  o.exe.patch_jump(0xfaac80, (const void*)&s_end);
  o.exe.patch_jump(0xfaaca0, (const void*)&s_release);
  auto o_set = o.fn<MSABI void (*)(uint8_t*, const uint8_t*, const uint8_t*, uint32_t, uint32_t, uint32_t)>(0x1052b40);
  auto o_pick = o.fn<MSABI const uint8_t* (*)(uint8_t*, const void*, uint8_t*)>(0x1052f30);
  auto o_flag = o.fn<MSABI uint8_t (*)(uint8_t*, uint32_t)>(0x1053210);
  auto o_hit = o.fn<MSABI void (*)(uint8_t*, uint32_t, uint32_t, uint32_t, uint8_t)>(0x10533b0);
  auto o_enterA = o.fn<MSABI void (*)(uint8_t*, uint32_t, uint8_t)>(0x1053560);
  auto o_enterB = o.fn<MSABI void (*)(uint8_t*, uint32_t)>(0x10536a0);
  auto o_exit = o.fn<MSABI void (*)(uint8_t*)>(0x10537b0);
  auto o_step = o.fn<MSABI void (*)(uint8_t*, float*)>(0x1053150);
  auto o_release = o.fn<MSABI void (*)(uint8_t*)>(0x1053990);
  auto o_addMoves = o.fn<MSABI void (*)(uint8_t*, int32_t)>(0x1053dd0);
  Port port;
  long picked = 0, pickedOver = 0, pickNone = 0, countsFound = 0, built = 0, builtEntry = 0, copied = 0, flagged = 0, held = 0, exitZeroed = 0, withB = 0, withA = 0,
       withC = 0, withEnd = 0, withRamp = 0, atCount = 0, wraps = 0;
  for (long i = 0; i < n; ++i) {
    alignas(16) uint8_t h0[0x90], hO[0x90], hP[0x90];
    MakeCase(r, h0);
    const auto begin = [&](const char*) {
      std::memcpy(hO, h0, 0x90), std::memcpy(hP, h0, 0x90);
      c.cur = hO;
      c.n[0] = c.n[1] = 0;
      c.added[0] = c.added[1] = false;
      std::memset(c.params, 0xab, sizeof c.params);
    };
    const auto same = [&](const char* what) {
      k.eq_bytes({hP, 0x90}, {hO, 0x90}, what, uint64_t(i));
      k.eq_bytes({reinterpret_cast<const uint8_t*>(c.log[0]), size_t(c.n[0])}, {reinterpret_cast<const uint8_t*>(c.log[1]), size_t(c.n[1])}, what, uint64_t(i));
      k.eq_u32(c.added[0], c.added[1], what, uint64_t(i));
      if (c.added[0] && c.added[1]) {
        uint8_t a[0x90], b[0x90];
        std::memcpy(a, c.params[0], 0x90), std::memcpy(b, c.params[1], 0x90);
        for (int j = 0; j < 0x90; ++j)
          if (kPad[j]) a[j] = b[j] = 0;
        k.eq_bytes({a, 0x90}, {b, 0x90}, what, uint64_t(i));
      }
    };
    const uint32_t owner = uint32_t(r.next()), target = r.chance(80) ? uint32_t(r.next()) | 1 : 0;
    const auto entryAt = [&](int pickIdx, bool& isNull) -> std::pair<const AirCombatMoveEntry*, const uint8_t*> {
      isNull = pickIdx < 0;
      if (pickIdx < 0) return {nullptr, nullptr};
      if (pickIdx < 100) return {&c.cfg.moves[size_t(pickIdx)], c.exeMoves[size_t(pickIdx)].data()};
      return {&c.over[size_t(pickIdx - 100)], c.exeOver[size_t(pickIdx - 100)].data()};
    };

    // 0x1052b40 on an entry of either list, or none, and a count entry or none, with any flags
    {
      int ei = -1, ci = -1;
      const size_t total = c.cfg.moves.size() + c.over.size();
      if (total && r.chance(88)) {
        const int j = int(r.next() % total);
        ei = size_t(j) < c.cfg.moves.size() ? j : 100 + int(size_t(j) - c.cfg.moves.size());
      }
      if (!c.cfg.counts.empty() && r.chance(80)) ci = int(r.next() % c.cfg.counts.size());
      bool nul;
      const auto e = entryAt(ei, nul);
      const AirCombatCountEntry* e2 = ci >= 0 ? &c.cfg.counts[size_t(ci)] : nullptr;
      const uint8_t* e2x = ci >= 0 ? c.exeCounts[size_t(ci)].data() : nullptr;
      const uint32_t flags = r.chance(60) ? uint32_t(r.next() % 0x20) : uint32_t(r.next());
      begin("set");
      o_set(hO, e.second, e2x, target, owner, flags);
      AirCombatSet(hP, e.first, e2, target, owner, flags, port);
      same("0x1052b40 the builder");
      built += c.added[1];
      builtEntry += c.added[1] && e.first;
      copied += c.added[1] && c.log[1][c.n[1] - 1] == 'Y';
      if (c.added[1]) {
        const uint8_t* p = c.params[1];
        withB += p[0x4c], withA += p[0x28], withC += p[0x70], withEnd += p[0x84], withRamp += p[0x7c];
      }
    }
    // 0x1052f30 with a record matcher (and, now and then, with no config: it returns at once)
    {
      begin("pick");
      c.hasConfig = !r.chance(6);
      struct Closure {
        const void* fn;
        const void* ctx;
      };
      const uint8_t* recPtr = c.recBuf;
      Closure closure{o.exe.at(0x1052a90), &recPtr};
      uint32_t idxO = 0x5a5a5a5a, idxP = 0x5a5a5a5a;
      const uint8_t* eO = o_pick(hO, &closure, reinterpret_cast<uint8_t*>(&idxO));
      AirCombatRecordMatcher matcher(c.rec, port);
      const AirCombatMoveEntry* eP = AirCombatPick(hP, reinterpret_cast<uint8_t*>(&idxP), matcher, port);
      same("0x1052f30 the pick");
      k.eq_u32(idxP, idxO, "0x1052f30 the index", uint64_t(i));
      k.eq_u32(eP == nullptr, eO == nullptr, "0x1052f30 none", uint64_t(i));
      const bool inOver = eO && eO >= c.exeOver[0].data() && eO < c.exeOver[0].data() + 0x90 * 8;
      if (eO && eP) {
        const AirCombatMoveEntry* want = inOver ? &c.over[size_t(eO - c.exeOver[0].data()) / 0x90] : &c.cfg.moves[size_t(eO - c.exeMoves[0].data()) / 0x90];
        k.eq_u32(eP == want, 1, "0x1052f30 the entry", uint64_t(i));
        k.eq_u32(idxO, uint32_t(size_t(eO - (inOver ? c.exeOver[0].data() : c.exeMoves[0].data())) / 0x90), "0x1052f30 the index is the entry's", uint64_t(i));
      }
      picked += eO != nullptr, pickedOver += inOver, pickNone += eO == nullptr;
      begin("pick-noslot");
      eO = o_pick(hO, &closure, nullptr);
      eP = AirCombatPick(hP, nullptr, matcher, port);
      same("0x1052f30 without a slot");
      k.eq_u32(eP == nullptr, eO == nullptr, "0x1052f30 none (no slot)", uint64_t(i));
      c.hasConfig = true;
    }
    // 0x1053210
    {
      begin("flag");
      const uint8_t a = o_flag(hO, target), b = AirCombatTargetFlag(target, port);
      k.eq_u32(b, a & 1, "0x1053210", uint64_t(i)), same("0x1053210");
      flagged += a & 1;
    }
    // 0x10533b0 the hit (the record's handle mostly the right one)
    {
      const uint32_t rh = r.chance(90) ? c.recordHandle : c.recordHandle + 2;
      const uint8_t arg = r.chance(40) ? uint8_t(r.next()) : 0;
      begin("hit");
      o_hit(hO, rh, target, owner, arg);
      AirCombatHit(hP, rh, target, owner, arg, port);
      same("0x10533b0 the hit");
      k.eq_u32(Get<uint32_t>(hP + 0x74), Get<uint32_t>(hO + 0x74), "0x10533b0 the count entry", uint64_t(i));
      countsFound += int32_t(Get<uint32_t>(hO + 0x74)) >= 0;
      atCount += c.hasConfig && !c.cfg.counts.empty() && c.cfg.counts[0].maxHitCount == int32_t(Get<uint32_t>(h0 + 0x68));
    }
    // 0x1053560, 0x10536a0
    {
      const uint8_t arg = r.chance(50) ? uint8_t(r.next()) : uint8_t(r.next() % 2);
      begin("enterA");
      o_enterA(hO, owner, arg);
      AirCombatEnterA(hP, owner, arg, port);
      same("0x1053560");
      const uint32_t rh = r.chance(90) ? c.recordHandle : c.recordHandle + 2;
      begin("enterB");
      if (c.hasConfig) {
        o_enterB(hO, rh);
        AirCombatEnterB(hP, rh, port);
        same("0x10536a0");
      }
      held += (hO[0x84] & 1) != 0;
    }
    // 0x1053dd0
    {
      const int32_t hc = Get<int32_t>(h0 + 0x68), mc = Get<int32_t>(h0 + 0x6c);
      const int j = int(r.next() % 100);
      const int32_t add = j < 25 ? -hc : j < 35 ? 1 - hc : j < 45 ? -hc - 1 : j < 55 ? -mc : j < 60 ? 1 - mc : j < 70 ? INT32_MAX : j < 78 ? INT32_MIN : r.pick(-3, 5);
      begin("addmoves");
      if (c.hasConfig) {
        o_addMoves(hO, add);
        AirCombatAddMoves(hP, add, port);
        same("0x1053dd0");
        wraps += (int64_t(hc) + add != int32_t(hc + uint32_t(add)));
      }
    }
    // 0x10537b0, 0x1053150, 0x1053990
    {
      begin("exit");
      o_exit(hO);
      AirCombatExit(hP, port);
      same("0x10537b0");
      exitZeroed += Get<uint64_t>(hO + 0x68) == 0 && Get<uint64_t>(h0 + 0x68) != 0;
      begin("step");
      float fO = 12345.0f;
      o_step(hO, &fO);
      const float fP = AirCombatStep(hP, port);
      k.eq_u32(Bits(fP), Bits(fO), "0x1053150", uint64_t(i)), same("0x1053150");
      begin("release");
      o_release(hO);
      AirCombatReleaseB(hP, port);
      same("0x1053990");
    }
  }
  std::fprintf(stderr,
               "%ld cases. builder: ran %ld (with an entry %ld, copied to a target %ld; curve B %ld, A %ld, C %ld in use; end phase %ld, ramp %ld). pick: found %ld (in the "
               "override list %ld), none %ld. hit: count entry found %ld, first MaxHitCount at the hit count %ld. flag set %ld. held after enter %ld. add moves wrapping %ld. exit "
               "zeroed the counts %ld\n",
               n, built, builtEntry, copied, withB, withA, withC, withEnd, withRamp, picked, pickedOver, pickNone, countsFound, atCount, flagged, held, wraps, exitZeroed);
  return k.report();
}
