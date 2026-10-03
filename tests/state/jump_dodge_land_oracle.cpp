// Every JumpDodgeLand override versus the executable, including ordered
// callbacks, full state images and motion.
#include "msm2/state_jump_dodge_land.h"
#include "oracle.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))
namespace {
struct Rng {
  uint64_t v = 0x492fa984dcc22415ull;
  uint64_t next() {
    uint64_t z = (v += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  template <class T> void bytes(T &out) {
    auto *p = reinterpret_cast<uint8_t *>(&out);
    for (size_t i = 0; i < sizeof out; ++i)
      p[i] = uint8_t(next());
  }
  float number() {
    constexpr uint32_t special[] = {0,          0x80000000, 0x7f800000,
                                    0xff800000, 0x7fc05121, 0xffc01134,
                                    1,          0x80000001, 0x3f800347};
    return next() % 5
               ? float(next() >> 40) * 0x1p-20f - 8
               : std::bit_cast<float>(special[next() % std::size(special)]);
  }
};
enum Call : uint32_t {
  kPEnter,
  kPExit,
  kDEnter,
  kDExit,
  kHandle,
  kAnim,
  kActorAnim,
  kSetMacro,
  kClearMacro,
  kLimits,
  kCurrent,
  kLookup,
  kSelf,
  kEntity,
  kTargetStart,
  kFocus,
  kContinue,
  kTargetComponent,
  kTargetHandle,
  kTargetMode,
  kUnfocus,
  kEndTarget,
  kEntry,
  kResolve,
  kAim,
  kTime,
  kBeam,
  kTransition,
  kEnd208,
  kReleaseAim,
  kReleaseFlags,
  kClamp,
  kBlocked,
  kField,
  kMessage,
  kMinTime,
  kFillWindow,
  kActorValue,
  kLength,
  kPhaseA,
  kPhaseB,
  kCount
};
struct Effects {
  uint32_t macro, traversal, targetFlags;
  uint8_t mark;
};
struct Context {
  JumpDodgeLandProc p;
  JumpDodgeLandDriver d;
  JumpDodgeLandRequest data;
  DodgeJumpEntry entry;
  Mat4 actor;
  RootMotion root;
  uint8_t cache[0x330]{}, graph[0x600]{}, actorRef[8]{}, entity[0x90]{},
      target[0x118]{}, targetMode[8]{}, control[8]{}, traversal[0x244]{},
      mover[8]{}, dodge[8]{}, aim[8]{}, cache208[8]{}, mark[0x10010]{},
      flags[0x10]{}, msg[8]{}, descriptor[0x20]{}, slot[2]{}, selfImage[4]{};
  std::array<const void *, 0x30> pvt{}, fvt{};
  std::array<const void *, 0xe0> tmvt{};
  uint8_t tm[8]{};
  bool hasTraversal, hasMacro, hasDodge, hasControl, hasEntity, resolveEntity,
      hasTarget, hasClip, has208, hasAim, hasMark, hasActor, startTarget, beam,
      transition, blocked;
  uint32_t handle, self, anim, classHash;
  int32_t slots[2], modeXor;
  float time, dt, minTime, landValue, length;
  TransitionWindow fillWindow;
  std::vector<uint8_t> log[2];
  uint64_t counts[kCount]{};
} c;
void need(bool b) {
  if (!b)
    std::abort();
}
template <class T> T get(const void *p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(void *p, const T &v) {
  std::memcpy(p, &v, sizeof v);
}
// Raw object arrays in pointer fields decay to their address, never copy their
// full image into the field.
template <size_t N> void put(void *p, const uint8_t (&v)[N]) {
  const void *address = v;
  std::memcpy(p, &address, sizeof address);
}
template <class T> void val(int side, const T &v) {
  const auto *b = reinterpret_cast<const uint8_t *>(&v);
  c.log[side].insert(c.log[side].end(), b, b + sizeof v);
}
void call(int side, Call k) {
  val(side, uint32_t(k));
  if (side)
    ++c.counts[k];
}
void pEnter(int s) {
  call(s, kPEnter);
  val(s, c.data);
  c.p.idle.mode ^= c.modeXor;
  c.p.idle.fidgets ^= 0x25;
}
void pExit(int s) {
  call(s, kPExit);
  c.p.idle.played ^= 1;
}
void dEnter(int s) {
  call(s, kDEnter);
  val(s, c.data);
  c.d.idle.flags ^= 0x28;
}
void dExit(int s) {
  call(s, kDExit);
  c.d.idle.flags2 ^= 0x40;
}
uint64_t entity(int s, uint32_t h) {
  call(s, kEntity);
  val(s, h);
  return c.hasEntity ? uint64_t(c.entity) : 0;
}
const DodgeJumpEntry &entry(int s, uint8_t type) {
  call(s, kEntry);
  val(s, type);
  return c.entry;
}
void macro(int s, bool set, uint32_t bit) {
  call(s, set ? kSetMacro : kClearMacro);
  val(s, bit);
  uint32_t v = get<uint32_t>(c.flags + 8);
  put(c.flags + 8, set ? v | bit : v & ~bit);
}
void message(int s, int32_t index, const Vec3 &v) {
  call(s, kMessage);
  val(s, index);
  val(s, v);
}
int32_t field(int s, uint32_t hash) {
  call(s, kField);
  val(s, hash);
  return c.slots[hash == 0xb37847ee ? 0 : 1];
}
Effects effects() {
  return {get<uint32_t>(c.flags + 8), get<uint32_t>(c.traversal + 0x240),
          get<uint32_t>(c.target + 0x108), c.mark[0x1000c]};
}
void effects(const Effects &v) {
  put(c.flags + 8, v.macro);
  put(c.traversal + 0x240, v.traversal);
  put(c.target + 0x108, v.targetFlags);
  c.mark[0x1000c] = v.mark;
}

MSABI void s_pEnter(void *p, const void *data) {
  need(p == &c.p && data == &c.data);
  pEnter(1);
}
MSABI void s_pExit(void *p) {
  need(p == &c.p);
  pExit(1);
}
MSABI void s_dEnter(void *d, const void *data) {
  need(d == &c.d && data == &c.data);
  dEnter(1);
}
MSABI void s_dExit(void *d) {
  need(d == &c.d);
  dExit(1);
}
MSABI uint32_t *s_handle(const void *h, uint32_t *out) {
  need(h == c.data.handle40);
  call(1, kHandle);
  *out = c.handle;
  return out;
}
MSABI uint32_t s_anim(void *p, int32_t mode) {
  need(p == &c.p);
  call(1, kAnim);
  val(1, mode);
  return c.anim;
}
MSABI void s_actorAnim(void *a, uint32_t anim) {
  need(a == c.actorRef);
  call(1, kActorAnim);
  val(1, anim);
}
MSABI void s_setMacro(void *f, uint32_t bit) {
  need(f == c.flags);
  macro(1, true, bit);
}
MSABI void s_clearMacro(void *f, uint32_t bit) {
  need(f == c.flags);
  macro(1, false, bit);
}
MSABI void s_limits(void *m, float a, float b, float d) {
  need(m == c.mover);
  call(1, kLimits);
  val(1, a);
  val(1, b);
  val(1, d);
}
MSABI uint32_t *s_current(void *g, uint32_t *out, uint64_t zero) {
  need(g == c.graph + 0x70 && !zero);
  call(1, kCurrent);
  *out = 91;
  return out;
}
MSABI void *s_lookup(void *, uint32_t h) {
  need(h == 91);
  call(1, kLookup);
  return c.hasClip ? c.selfImage : nullptr;
}
MSABI uint32_t *s_self(void *p, uint32_t *out) {
  need(p == &c.p);
  call(1, kSelf);
  *out = c.self;
  return out;
}
MSABI void *s_entity(uint32_t *h) {
  need(h == &c.p.target);
  return reinterpret_cast<void *>(entity(1, *h));
}
MSABI bool s_targetStart(void *ctrl, void *e, uint32_t self, uint32_t anim,
                         uint32_t a, uint32_t b, uint8_t d, uint8_t f) {
  need(ctrl == (c.hasControl ? c.control : nullptr) && !a && !b && !d && !f);
  call(1, kTargetStart);
  val(1, uint64_t(e));
  val(1, self);
  val(1, anim);
  return c.startTarget;
}
MSABI void s_focus(void *ctrl, uint32_t h) {
  need(ctrl == (c.hasControl ? c.control : nullptr));
  call(1, kFocus);
  val(1, h);
}
MSABI void s_continue(void *m) {
  need(m == c.dodge);
  call(1, kContinue);
}
MSABI void *s_targetComponent(void *a, void *) {
  need(a == c.entity + 0x80 || a == c.entity + 0x58);
  call(1, kTargetComponent);
  return c.hasTarget ? c.target : nullptr;
}
MSABI void *s_targetHandle(void *h) {
  need(h == c.target + 0x68);
  call(1, kTargetHandle);
  return c.targetMode;
}
MSABI void s_targetMode(void *t, uint32_t m) {
  need(t == c.targetMode);
  call(1, kTargetMode);
  val(1, m);
}
MSABI void s_unfocus(void *t) {
  need(t == c.control);
  call(1, kUnfocus);
}
MSABI void s_endTarget(void *t, uint32_t a, uint32_t b, float f) {
  need(t == c.control && !a && !b && f == -1);
  call(1, kEndTarget);
}
MSABI const void *s_entry(void *m, uint8_t type) {
  need(m == c.dodge);
  return &entry(1, type);
}
MSABI void *s_resolve(void *h) {
  need(h == c.data.handle40);
  call(1, kResolve);
  return c.resolveEntity ? c.entity : nullptr;
}
MSABI void s_aim(void *a, void *e, uint32_t bits, float t, float t2,
                 uint32_t type) {
  need(a == (c.hasAim ? c.aim : nullptr) && bits == 0x10000 && t == -1 &&
       t2 == -1 && type == 8);
  call(1, kAim);
  val(1, uint64_t(e));
}
MSABI float s_time(void *g, uint32_t z) {
  need(g == c.graph && !z);
  call(1, kTime);
  return c.time;
}
MSABI bool s_beam(void *tm, uint8_t a) {
  need(tm == c.tm && a == 1);
  call(1, kBeam);
  return c.beam;
}
MSABI bool s_transition(void *d, void *w, uint32_t mask, void *arg) {
  need(d == &c.d && w == &c.d.window && !arg);
  call(1, kTransition);
  val(1, mask);
  val(1, c.d.window);
  return c.transition;
}
MSABI void s_end208(void *p) {
  need(p == c.cache208);
  call(1, kEnd208);
}
MSABI void s_releaseAim(void *p, uint32_t z) {
  need(p == c.aim && !z);
  call(1, kReleaseAim);
}
MSABI void s_releaseFlags(void *p, uint32_t flags) {
  need(p == c.aim && flags == 8);
  call(1, kReleaseFlags);
}
MSABI void s_clamp(void *p, const Vec3 *v) {
  need(p == c.mover);
  call(1, kClamp);
  val(1, *v);
}
MSABI bool s_blocked(void *actor, float a, float b) {
  need(actor == c.actorRef && a == -1 && b == -1);
  call(1, kBlocked);
  return c.blocked;
}
MSABI uint8_t *s_field(void *desc, uint32_t hash) {
  need(desc == c.descriptor + 0x10);
  const int32_t i = field(1, hash);
  if (i < 0)
    return nullptr;
  const int k = hash == 0xb37847ee ? 0 : 1;
  c.slot[k] = uint8_t(i);
  return &c.slot[k];
}
MSABI void s_message(void *msg, int32_t index, const Vec3 *v, uint32_t size) {
  need(msg == c.msg && size == 12);
  message(1, index, *v);
}

void minTime(int side, float t) {
  call(side, kMinTime);
  val(side, t);
}
void fillWindow(int side, TransitionWindow &w) {
  call(side, kFillWindow);
  val(side, w);
  w = c.fillWindow;
}
float actorValue(int side, uint32_t hash) {
  call(side, kActorValue);
  val(side, hash);
  val(side, c.d.landEnd); // observes the preceding native window write
  return c.landValue;
}
float layerLength(int side) {
  call(side, kLength);
  val(side, c.d.landEnd);
  return c.length;
}
void phase(int side, Call which, float dt) {
  call(side, which);
  val(side, dt);
  val(side, c.d.alignOn);
  val(side, c.d.landEnd);
  c.d.idle.flags ^= which == kPhaseA ? 0x40 : 0x80;
}
MSABI void s_minTime(void *tm, float t) {
  need(tm == c.tm);
  minTime(1, t);
}
MSABI bool s_fillWindow(void *actor, TransitionWindow *w, uint32_t zero) {
  need(actor == c.actorRef && w == &c.d.window && zero == 0);
  fillWindow(1, *w);
  return true;
}
MSABI float s_actorValue(void *actor, uint32_t hash, uint32_t zero) {
  need(actor == c.actorRef && zero == 0);
  return actorValue(1, hash);
}
MSABI float s_length(void *g, uint32_t zero) {
  need(g == c.graph && zero == 0);
  return layerLength(1);
}
MSABI void s_phaseA(void *d, float dt) {
  need(d == &c.d);
  phase(1, kPhaseA, dt);
}
MSABI void s_phaseB(void *d, float dt) {
  need(d == &c.d);
  phase(1, kPhaseB, dt);
}
struct Frame final : JumpDodgeLandFrameEnv {
  void SetMinTime(float t) override { minTime(0, t); }
  void FillWindow(TransitionWindow &w) override { fillWindow(0, w); }
  float ActorValue(uint32_t hash) override { return actorValue(0, hash); }
  float LayerLength() override { return layerLength(0); }
  void IdlePhaseA(float dt) override { phase(0, kPhaseA, dt); }
  void IdlePhaseB(float dt) override { phase(0, kPhaseB, dt); }
};

struct Proc final : JumpDodgeLandProcEnv {
  void IdleOnEnter(const JumpDodgeLandRequest &) override { pEnter(0); }
  void IdleOnExit() override { pExit(0); }
  uint32_t HandleValue(const uint8_t *) override {
    call(0, kHandle);
    return c.handle;
  }
  uint8_t *Traversal2d8() override {
    return c.hasTraversal ? c.traversal : nullptr;
  }
  uint32_t Anim(int32_t mode) override {
    call(0, kAnim);
    val(0, mode);
    return c.anim;
  }
  void ActorAnim(uint32_t a) override {
    call(0, kActorAnim);
    val(0, a);
  }
  void SetMacro(uint32_t b) override { macro(0, true, b); }
  void ClearMacro(uint32_t b) override {
    if (c.hasMacro)
      macro(0, false, b);
  }
  void MoverLimits(float a, float b, float d) override {
    call(0, kLimits);
    val(0, a);
    val(0, b);
    val(0, d);
  }
  uint32_t Layer0Class() override {
    call(0, kCurrent);
    call(0, kLookup);
    return c.hasClip ? c.classHash : 0;
  }
  uint32_t ComponentHandle() override {
    call(0, kSelf);
    return c.self;
  }
  uint64_t Entity(uint32_t h) override { return entity(0, h); }
  bool TargetStart(uint64_t e, uint32_t self, uint32_t anim) override {
    call(0, kTargetStart);
    val(0, e);
    val(0, self);
    val(0, anim);
    return c.startTarget;
  }
  void TargetFocus(uint32_t h) override {
    call(0, kFocus);
    val(0, h);
  }
  void DodgeContinue() override {
    if (c.hasDodge)
      call(0, kContinue);
  }
  uint8_t *TargetComponent(uint64_t) override {
    call(0, kTargetComponent);
    return c.hasTarget ? c.target : nullptr;
  }
  void TargetMode(uint8_t *, uint32_t m) override {
    call(0, kTargetHandle);
    call(0, kTargetMode);
    val(0, m);
  }
  bool HasTargetControl() override { return c.hasControl; }
  void TargetUnfocus() override { call(0, kUnfocus); }
  void TargetEnd() override { call(0, kEndTarget); }
  const DodgeJumpEntry &Entry(uint8_t t) override { return entry(0, t); }
};
struct Driver final : JumpDodgeLandDriverEnv {
  void IdleOnEnter(const JumpDodgeLandRequest &) override { dEnter(0); }
  void IdleOnExit() override { dExit(0); }
  const DodgeJumpEntry &Entry(uint8_t t) override { return entry(0, t); }
  uint64_t ResolveEntity(const uint8_t *) override {
    call(0, kResolve);
    return c.resolveEntity ? uint64_t(c.entity) : 0;
  }
  void AimTarget(uint64_t e) override {
    call(0, kAim);
    val(0, e);
  }
  float GraphTime() override {
    call(0, kTime);
    return c.time;
  }
  bool BeamMove() override {
    call(0, kBeam);
    return c.beam;
  }
  bool AnimTransition(const TransitionWindow &w, uint32_t mask) override {
    call(0, kTransition);
    val(0, mask);
    val(0, w);
    return c.transition;
  }
  void EndCache208() override {
    if (c.has208)
      call(0, kEnd208);
  }
  void ReleaseAim() override {
    if (c.hasAim) {
      call(0, kReleaseAim);
      call(0, kReleaseFlags);
    }
  }
  uint8_t *Mark138() override { return c.hasMark ? c.mark : nullptr; }
  const Mat4 *ActorMatrix() override { return c.hasActor ? &c.actor : nullptr; }
  RootMotion FrameRoot() override { return c.root; }
  void RequestDirection(const Vec3 &v) override {
    call(0, kClamp);
    val(0, v);
  }
  bool MotionBlocked() override {
    call(0, kBlocked);
    return c.blocked;
  }
  int32_t MessageField(uint32_t h) override { return field(0, h); }
  void MessageSet(int32_t i, const Vec3 &v) override { message(0, i, v); }
};

void randomize(Rng &r, int f) {
  r.bytes(c.p);
  r.bytes(c.d);
  r.bytes(c.data);
  r.bytes(c.entry);
  r.bytes(c.actor);
  r.bytes(c.root);
  r.bytes(c.fillWindow);
  c.hasTraversal = r.next() & 1;
  c.hasMacro = f == 0 || r.next() & 1;
  c.hasDodge = f == 2 || f == 3 || r.next() & 1;
  c.hasControl = r.next() & 1;
  c.hasEntity = r.next() & 1;
  c.resolveEntity = r.next() & 1;
  c.hasTarget = r.next() & 1;
  c.hasClip = r.next() & 1;
  c.has208 = r.next() & 1;
  c.hasAim = r.next() & 1;
  c.hasMark = r.next() & 1;
  c.hasActor = r.next() & 1;
  c.startTarget = r.next() & 1;
  c.beam = r.next() & 1;
  c.transition = r.next() & 1;
  c.blocked = r.next() & 1;
  c.handle = uint32_t(r.next());
  c.self = uint32_t(r.next());
  c.anim = uint32_t(r.next());
  c.classHash = uint32_t(r.next());
  put(c.selfImage, c.classHash);
  c.modeXor = int32_t(r.next());
  c.time = r.number();
  c.dt = r.number();
  c.minTime = r.number();
  c.landValue = r.number();
  c.length = r.number();
  put(c.d.idle.base + 0x18, r.number());
  c.d.idle.base[0x25] = uint8_t(r.next());
  c.d.f1cc = uint8_t(r.next() % 2);
  c.d.landEnd = r.number();
  c.slots[0] = r.next() % 3 ? int(r.next() % 256) : -1;
  c.slots[1] = r.next() % 3 ? int(r.next() % 256) : -1;
  c.p.anim = r.next() % 2 ? 0 : uint32_t(r.next());
  c.p.type = r.next() % 3 ? uint8_t(r.next()) : 0x21;
  c.data.f69[0] = r.next() % 3 ? 0 : uint8_t(r.next());
  c.data.f69[1] = r.next() % 3 ? 0 : uint8_t(r.next());
  c.p.activeTarget = uint8_t(r.next() % 2);
  c.p.focusTarget = uint8_t(r.next() % 2);
  c.d.hold = uint8_t(r.next() % 2);
  c.d.alignOn = uint8_t(r.next() % 2);
  c.d.align = {r.number(), r.number(), r.number(), r.number()};
  if (r.next() % 3 == 0)
    c.d.align = {0, 0, 0, 1};
  for (auto &row : c.actor.r)
    row = {r.number(), r.number(), r.number(), r.number()};
  c.root.rot = {r.number(), r.number(), r.number(), r.number()};
  c.root.disp = {r.number(), r.number(), r.number()};
  put(c.p.idle.base, c.pvt.data());
  put(c.p.idle.base + 0xf0, c.cache);
  put(c.p.idle.base + 0x10, c.actorRef);
  put(c.d.idle.base + 0x10, c.actorRef);
  put(c.d.idle.pad100 + 0x10, c.tm);
  put(c.d.idle.pad100 + 0x28, c.cache);
  put(c.cache + 0x50, c.graph);
  put(c.cache + 0xa8, c.hasMacro ? c.flags : nullptr);
  put(c.cache + 0xf8, c.mover);
  put(c.cache + 0x110, c.hasControl ? c.control : nullptr);
  put(c.cache + 0x168, c.hasDodge ? c.dodge : nullptr);
  put(c.cache + 0x2d8, c.hasTraversal ? c.traversal : nullptr);
  put(c.cache + 0x1a8, c.hasAim ? c.aim : nullptr);
  put(c.cache + 0x208, c.has208 ? c.cache208 : nullptr);
  put(c.cache + 0x138, c.hasMark ? c.mark : nullptr);
  put(c.cache + 0xe8, c.mover);
  put(c.actorRef, c.hasActor ? &c.actor : nullptr);
  put(c.graph + 0x53c, c.root.rot);
  put(c.graph + 0x54c, c.root.disp);
  put(c.entity + 0x88, uint16_t(r.next() % 2));
  effects({uint32_t(r.next()), uint32_t(r.next()), uint32_t(r.next()),
           uint8_t(r.next())});
  for (auto &l : c.log)
    l.clear();
}
} // namespace

int main(int argc, char **argv) {
  ts::set_game_mxcsr();
  const int cases = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Oracle &o = ts::Oracle::get();
  o.fn<MSABI void (*)()>(
      0x294fa0)(); // a019980 fallback identity; image starts zeroed
  for (auto [rva, fn] :
       {std::pair<uint32_t, const void *>{0x1360320, (const void *)&s_pEnter},
        {0x1360860, (const void *)&s_pExit},
        {0x1363450, (const void *)&s_dEnter},
        {0x13635d0, (const void *)&s_dExit},
        {0x34d2e50, (const void *)&s_handle},
        {0x3b5ec0, (const void *)&s_actorAnim},
        {0x3514e50, (const void *)&s_limits},
        {0x28d2480, (const void *)&s_current},
        {0x28b6720, (const void *)&s_lookup},
        {0x29ba730, (const void *)&s_self},
        {0x28a8970, (const void *)&s_entity},
        {0x103bb90, (const void *)&s_targetStart},
        {0x103a7f0, (const void *)&s_focus},
        {0x1089220, (const void *)&s_continue},
        {0x29bd860, (const void *)&s_targetComponent},
        {0x29bea20, (const void *)&s_targetComponent},
        {0x29bd7b0, (const void *)&s_targetHandle},
        {0xfc36d0, (const void *)&s_targetMode},
        {0x103a800, (const void *)&s_unfocus},
        {0x103c310, (const void *)&s_endTarget},
        {0x1086810, (const void *)&s_entry},
        {0x34d2d20, (const void *)&s_resolve},
        {0xf272a0, (const void *)&s_aim},
        {0x28cc750, (const void *)&s_time},
        {0x11a0420, (const void *)&s_transition},
        {0xfc5da0, (const void *)&s_end208},
        {0xf26f10, (const void *)&s_releaseAim},
        {0xf26f00, (const void *)&s_releaseFlags},
        {0xf0cb30, (const void *)&s_clamp},
        {0x1458ce0, (const void *)&s_blocked},
        {0x3093b20, (const void *)&s_field},
        {0x3505730, (const void *)&s_message},
        {0x113a470, (const void *)&s_minTime},
        {0x14563e0, (const void *)&s_fillWindow},
        {0x3256ed0, (const void *)&s_actorValue},
        {0x28cc330, (const void *)&s_length},
        {0x1364850, (const void *)&s_phaseA},
        {0x13649f0, (const void *)&s_phaseB}})
    o.exe.patch_jump(rva, fn);
  c.pvt[0xc8 / 8] = (const void *)&s_anim;
  c.fvt[0x50 / 8] = (const void *)&s_setMacro;
  c.fvt[0x58 / 8] = (const void *)&s_clearMacro;
  c.tmvt[0x6d0 / 8] = (const void *)&s_beam;
  put(c.flags, c.fvt.data());
  put(c.tm, c.tmvt.data());
  put(c.msg, c.descriptor);
  auto pEnterFn = o.fn<MSABI void (*)(void *, const void *)>(0x12e11e0);
  auto pExitFn = o.fn<MSABI void (*)(void *)>(0x12e13a0);
  auto pAnimFn = o.fn<MSABI uint32_t (*)(void *)>(0x12e14a0);
  auto dEnterFn = o.fn<MSABI void (*)(void *, const void *)>(0x12e1670);
  auto dCheckFn = o.fn<MSABI bool (*)(void *)>(0x12e1750);
  auto dExitFn = o.fn<MSABI void (*)(void *)>(0x12e17f0);
  auto dMotionFn = o.fn<MSABI void (*)(void *, void *)>(0x12e1870);
  auto loadWindowFn = o.fn<MSABI void (*)(void *)>(0x12e1e80);
  auto phaseAFn = o.fn<MSABI void (*)(void *, float)>(0x12e1f00);
  auto initWindowFn = o.fn<MSABI void *(*)(void *)>(0x1456350);
  auto batchAFn = o.fn<MSABI void (*)(void **, int, float)>(0x12e1c90);
  auto batchBFn = o.fn<MSABI void (*)(void **, int, float)>(0x12e1dc0);
  void *list[2] = {&c.d, &c.d}; // includes the prefetched next pointer
  Frame frame;
  Proc proc;
  Driver driver;
  Rng rng;
  ts::Checker check{"state_jump_dodge_land_oracle"};
  for (int i = 0; i < cases; ++i)
    for (int f = 0; f < 13; ++f) {
      randomize(rng, f);
      put(reinterpret_cast<void *>(o.exe.base + 0x99e7ab4), c.minTime);
      const auto p = c.p;
      const auto d = c.d;
      const auto eff = effects();
      uint32_t want = 0, got = 0;
      switch (f) {
      case 0:
        pEnterFn(&c.p, &c.data);
        break;
      case 1:
        pExitFn(&c.p);
        break;
      case 2:
        want = pAnimFn(&c.p);
        break;
      case 3:
        dEnterFn(&c.d, &c.data);
        break;
      case 4:
        want = dCheckFn(&c.d);
        break;
      case 5:
        dExitFn(&c.d);
        break;
      case 6:
        dMotionFn(&c.d, c.msg);
        break;
      case 7:
        loadWindowFn(&c.d);
        break;
      case 8:
        phaseAFn(&c.d, c.dt);
        break;
      case 9:
        initWindowFn(&c.d.window);
        break;
      case 10:
        batchAFn(list, 1, c.dt);
        break;
      case 11:
        batchBFn(list, 1, c.dt);
        break;
      case 12:
        phaseAFn(&c.d, c.dt);
        want = dCheckFn(&c.d);
        break;
      }
      const auto wantP = c.p;
      const auto wantD = c.d;
      const auto wantEff = effects();
      c.p = p;
      c.d = d;
      effects(eff);
      switch (f) {
      case 0:
        JumpDodgeLandProcOnEnter(c.p, c.data, proc);
        break;
      case 1:
        JumpDodgeLandProcOnExit(c.p, proc);
        break;
      case 2:
        got = JumpDodgeLandProcAnim(c.p, proc);
        break;
      case 3:
        JumpDodgeLandDriverOnEnter(c.d, c.data, driver);
        break;
      case 4:
        got = JumpDodgeLandDriverCheck(c.d, driver);
        break;
      case 5:
        JumpDodgeLandDriverOnExit(driver);
        break;
      case 6:
        JumpDodgeLandDriverMotion(c.d, driver);
        break;
      case 7:
        JumpDodgeLandLoadWindow(c.d, frame);
        break;
      case 8:
        JumpDodgeLandPhaseA(c.d, c.dt, c.minTime, frame);
        break;
      case 9:
        JumpDodgeLandInitWindow(c.d);
        break;
      case 10:
        JumpDodgeLandBatchA(c.d, c.dt, c.minTime, frame);
        break;
      case 11:
        JumpDodgeLandBatchB(c.d, c.dt, frame);
        break;
      case 12:
        JumpDodgeLandPhaseA(c.d, c.dt, c.minTime, frame);
        got = JumpDodgeLandDriverCheck(c.d, driver);
        break;
      }
      check.eq_u32(got, want, "result", 13 * i + f);
      check.eq_bytes({reinterpret_cast<const uint8_t *>(&c.p), sizeof c.p},
                     {reinterpret_cast<const uint8_t *>(&wantP), sizeof wantP},
                     "processor", 13 * i + f);
      check.eq_bytes({reinterpret_cast<const uint8_t *>(&c.d), sizeof c.d},
                     {reinterpret_cast<const uint8_t *>(&wantD), sizeof wantD},
                     "driver", 13 * i + f);
      const auto gotEff = effects();
      check.eq_u32(gotEff.macro, wantEff.macro, "macro", 13 * i + f);
      check.eq_u32(gotEff.traversal, wantEff.traversal, "traversal",
                   13 * i + f);
      check.eq_u32(gotEff.targetFlags, wantEff.targetFlags, "target",
                   13 * i + f);
      check.eq_u32(gotEff.mark, wantEff.mark, "mark", 13 * i + f);
      if (f == 6 && c.log[0] != c.log[1] && check.failed == 0) {
        const auto dump = [](const char *name, const void *p, size_t n) {
          std::fprintf(stderr, "%s", name);
          for (size_t j = 0; j < n; ++j)
            std::fprintf(
                stderr, " %08x",
                get<uint32_t>(static_cast<const uint8_t *>(p) + 4 * j));
          std::fprintf(stderr, "\n");
        };
        const Vec3 forward =
            c.hasActor ? Vec3{c.actor.r[2].x, c.actor.r[2].y, c.actor.r[2].z}
                       : Vec3{0, 0, 1};
        Vec3 native;
        o.fn<MSABI void (*)(Vec3 *, const Vec3 *, const Quat *)>(0x31297d0)(
            &native, &forward, &c.root.rot);
        const auto port = Rotate(forward, c.root.rot);
        dump("forward", &forward, 3);
        dump("root q", &c.root.rot, 4);
        dump("align q", &c.d.align, 4);
        dump("native Rotate", &native, 3);
        dump("ported Rotate", &port, 3);
        Mat3 nmat;
        o.fn<MSABI void (*)(Mat3 *, const Quat *)>(0x311e450)(&nmat,
                                                              &c.root.rot);
        const auto pmat = QuatToMat(c.root.rot);
        dump("native matrix", &nmat, 9);
        dump("ported matrix", &pmat, 9);
        dump("native log", c.log[1].data(), c.log[1].size() / 4);
        dump("ported log", c.log[0].data(), c.log[0].size() / 4);
      }
      check.eq_bytes(c.log[0], c.log[1], "ordered calls/message bits",
                     13 * i + f);
      if (check.failed >= 20)
        return check.report();
    }
  std::printf("%d cases x13 overrides/frame paths; calls: targetStart%llu, "
              "entries%llu, "
              "motion fields%llu, transition masks%llu; phasesA%llu/B%llu, "
              "windows%llu, lengths%llu\n",
              cases, (unsigned long long)c.counts[kTargetStart],
              (unsigned long long)c.counts[kEntry],
              (unsigned long long)c.counts[kField],
              (unsigned long long)c.counts[kTransition],
              (unsigned long long)c.counts[kPhaseA],
              (unsigned long long)c.counts[kPhaseB],
              (unsigned long long)c.counts[kFillWindow],
              (unsigned long long)c.counts[kLength]);
  return check.report();
}
