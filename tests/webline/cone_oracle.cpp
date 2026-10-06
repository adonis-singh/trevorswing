// The exe's UpdateEndCone, frame helper, query filter, hit picker and leg scale against port/webline/cone.cpp, and the
// kind-7 rope tracking 0xaaea70 (its rope update 0xaafef0 stubbed) against TrackEventRope (port/webline/manager.cpp).
// Collision service and model publication are stubbed; original math/state and joint placement execute.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/webline_cone.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::webline;
#define MS __attribute__((ms_abi))

namespace {
const Mat4 identity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
struct Rng {
  uint64_t s = 0xabcdef12345678;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float f(float lo, float hi) { return lo + (hi - lo) * float((next() >> 40) * 0x1p-24); }
  Vec3 vec(float max) { return {f(-max, max), f(-max, max), f(-max, max)}; }
  Mat4 mat() { return BasisFromDirPos(vec(20), vec(1), {0, 1, 0}); }
};
alignas(32) RopeManager manager;
alignas(32) Rope rope;
alignas(32) RopeConfig config;
alignas(32) uint8_t model[0x200], resource[0x200], skeleton[0x80];
alignas(32) uint8_t entity[2][0x200], slots[3][0x100], entityResource[0x200], entitySkeleton[0x80];
alignas(32) Mat4 entityJoints[2][4], joints[7];
alignas(32) uint8_t jointDescriptors[7][16];
alignas(32) uint8_t message[0x200];
Vec3 far;
bool modelOn, ready;
uint32_t randomValue;
std::vector<uint32_t> events;
int issued;
int impacts;
uint64_t jointCalls = 0;
ConeQuery query;
bool excluded[3];

template<class T> void Put(uint8_t* p, size_t off, T x) { std::memcpy(p + off, &x, sizeof x); }
template<class T> T Get(const uint8_t* p, size_t off) { T v; std::memcpy(&v, p + off, sizeof v); return v; }
template<class T> void Words(const T& v) {
  const uint8_t* b = reinterpret_cast<const uint8_t*>(&v);
  for (size_t i = 0; i < sizeof v; i += 4) { uint32_t u; std::memcpy(&u, b + i, 4); events.push_back(u); }
}
Mat4& ModelFrame() { return *reinterpret_cast<Mat4*>(model); }
Vec3 Pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
uint8_t* Slot(uint32_t h) { return h >= 0x101 && h <= 0x103 ? slots[h - 0x101] : nullptr; }
uint8_t* Object(uint32_t h) { return Slot(h) ? Get<uint8_t*>(Slot(h), 0) : nullptr; }
int JointIndex(uint32_t h) {
  if (h == ConeBaseJoint) return 0;
  if (h == ConeTipJoint) return 1;
  if (h == 0x21b6095e) return 2;
  for (int i = 0; i < 4; i++) if (h == ConeLegJoints[i]) return i + 3;
  std::abort();
}
struct Result {
  int count = 0;
  bool present = false;
  uint8_t pad[5]{};
  uint16_t raw_count = 0;  // original non-mode-2 picker reads result +0xa
  ConeHit hits[5]{};  // [0] is the sentinel for the original's -1 normal read
};
static_assert(offsetof(Result, raw_count) == 0xa);
Result results[4];
Result* ResultOf(uint32_t h) { return h >= 0x800 && h < 0x804 ? &results[h - 0x800] : nullptr; }
const ConeHit& HitOf(uint64_t result, int index) { return reinterpret_cast<Result*>(result)->hits[index + 1]; }

void SetJoint(uint32_t hash, const Mat4& m) {
  events.push_back(1); events.push_back(hash);
  const int index = JointIndex(hash);
  EndConeJointFrame(joints + index, Get<uint16_t>(jointDescriptors[index], 4), ModelFrame(), m);
}
void Place(const Mat4& m) { events.push_back(2); Words(m); ModelFrame() = m; }
void Move(const Vec3& p) { events.push_back(3); Words(p); ModelFrame().r[3] = {p.x, p.y, p.z, 1}; }
void Submit() { events.push_back(4); }
void Freeze() { events.push_back(5); }
void Retain(uint32_t h) { events.push_back(6); events.push_back(h); }
void QueryEvent(bool sweep, const ConeQuery& q, const Vec3& a, const Vec3& b, float radius) {
  events.push_back(sweep ? 7 : 8);
  events.push_back(q.count); events.push_back(q.flag1); events.push_back(q.enabled); events.push_back(q.mask8);
  for (int i = 0; i < q.count; i++) events.push_back(q.entities[i]);
  Words(a); Words(b); if (sweep) Words(radius);
}

struct Calls final : ConeCalls {
  const RopeConfig& Config(uint64_t) override { return config; }
  Vec3 FarEnd(const Rope&) override { return far; }
  bool Model(uint32_t) override { return modelOn; }
  const Mat4& ModelFrame(uint32_t) override { return ::ModelFrame(); }
  uint32_t ModelFlags(uint32_t) override { return Get<uint32_t>(model, 0x5c); }
  Mat4 Joint(uint32_t, uint32_t h) override { return joints[JointIndex(h)]; }
  void JointFrame(uint32_t, uint32_t h, const Mat4& m) override { SetJoint(h, m); }
  void Place(uint32_t, const Mat4& m) override { ::Place(m); }
  void Move(uint32_t, const Vec3& p) override { ::Move(p); }
  void Freeze(uint32_t) override { ::Freeze(); }
  void Submit(uint32_t) override { ::Submit(); }
  uint32_t Owner(const RopeManager&) override { return 0x101; }
  bool Entity(uint32_t h) override { return Slot(h) != nullptr; }
  Mat4 EntityFrame(uint32_t h) override { return Object(h) ? Get<Mat4>(Object(h), 0) : identity; }
  Vec3 EntityForward(uint32_t h) override {
    const uint8_t* e = Object(h);
    if (!e) return {0, 0, 1};
    const sf s = Get<float>(e, 0x78), k = s > sf(0.0f) ? sf(1.0f) / s : sf(0.0f);
    return {float(k * Get<float>(e, 0x20)), float(k * Get<float>(e, 0x24)), float(k * Get<float>(e, 0x28))};
  }
  bool EntityJoint(uint32_t h, int joint, Mat4* m) override {
    const uint8_t* e = Object(h);
    if (!e || e[0x5f] || joint < 0 || joint >= 4) return false;
    *m = Mul(entityJoints[h - 0x101][joint], Get<Mat4>(e, 0));
    return true;
  }
  void Retain(RopeManager&, uint32_t h) override { ::Retain(h); }
  bool Ready(uint32_t) override { return ready; }
  uint64_t Result(uint32_t* h) override {
    ::Result* r = ResultOf(*h); *h = 0xffff;
    return r && r->present ? uint64_t(r) : 0;
  }
  int32_t HitCount(uint64_t p) override { return reinterpret_cast<::Result*>(p)->count; }
  ConeHit Hit(uint64_t p, int32_t i) override { return HitOf(p, i); }
  uint32_t Sweep(const ConeQuery& q, const Vec3& a, const Vec3& b, float radius) override {
    QueryEvent(true, q, a, b, radius); return 0x800 + issued++;
  }
  uint32_t Ray(const ConeQuery& q, const Vec3& a, const Vec3& b) override {
    QueryEvent(false, q, a, b, 0); return 0x800 + issued++;
  }
  uint32_t Random() override { return randomValue; }
  Mat4 HitJoint(uint32_t h, int32_t joint) override {
    events.push_back(11); events.push_back(h); events.push_back(uint32_t(joint));
    return entityJoints[h - 0x101][joint];
  }
  void Impact(const RopeManager&, const Rope& r, const Mat4& m) override {
    events.push_back(9); Words(m); Words(r.splat_rand); events.push_back(r.far_entity); events.push_back(r.f92c);
    if (Entity(r.far_entity)) events.push_back(10);
  }
} calls;

MS uint8_t* s_model(const uint32_t*) { return modelOn ? model : nullptr; }
MS Mat4* s_joint(uint8_t*, Mat4* out, uint32_t h) { *out = joints[JointIndex(h)]; return out; }
MS uint8_t* s_findJoint(uint8_t*, uint32_t h) {
  events.push_back(1); events.push_back(h);
  jointCalls++;
  return jointDescriptors[JointIndex(h)];
}
MS void* s_mutableJoints(void* p) { return p; }
MS void s_place(uint8_t*, const Mat4* m, const Vec3*) { Place(*m); }
MS void s_move(uint8_t*, const Vec3* p) { Move(*p); }
MS void s_freeze(uint8_t*) { Freeze(); }
MS void s_submit() { Submit(); }
MS void s_void() {}
MS uint64_t s_zero() { return 0; }
MS uint16_t s_count() { return 7; }
MS Vec3* s_far(Rope*, Vec3* out) { *out = far; return out; }
MS uint8_t* s_entity(const uint32_t* h) { return Slot(*h); }
MS Mat4* s_world(uint8_t* e, Mat4* out) { *out = Get<Mat4>(e, 0); return out; }
MS void s_retain(void*, const uint32_t* h, bool) { Retain(*h); }
MS bool s_ready(uint32_t*) { return ready; }
MS Result* s_result(uint32_t* h) { return reinterpret_cast<Result*>(calls.Result(h)); }
MS int32_t s_hitCount(Result* r) { return r->count; }
MS uint8_t* s_hitEntity(Result* p, int i) { return Slot(HitOf(uint64_t(p), i).entity); }
MS void* s_component(const uint8_t* p, const void*) {
  for (int i = 0; i < 3; i++)
    if (p == slots[i] + 0x58 || p == slots[i] + 0x80) return excluded[i] ? entityResource : nullptr;
  std::abort();
}
MS Vec3* s_point(Result* p, int i) { return &p->hits[i + 1].point; }
MS Vec3* s_normal(Result* p, int i) { return &p->hits[i + 1].normal; }
MS Vec3* s_local(Result* p, int i) { return &p->hits[i + 1].local; }
MS int32_t s_jointId(Result* p, int i) { return p->hits[i + 1].joint; }
MS uint32_t s_shape(Result* p, int i) { return p->hits[i + 1].shape; }
MS uint32_t* s_reference(Result* p, int i) { return &p->hits[i + 1].reference; }
MS uint32_t s_random() { return randomValue; }
MS uint8_t* s_message(void*, uint32_t hash, uint32_t, const uint32_t*) {
  if (hash == 0x480fa649) { events.push_back(10); return message; }
  if (hash != 0xae47a594) std::abort();
  std::memset(message, 0, sizeof message); impacts++;
  return message;
}
MS void s_messageFrame(void*, const Mat4* m, bool) {
  events.push_back(9); Words(*m); Words(rope.splat_rand); events.push_back(rope.far_entity); events.push_back(rope.f92c);
}
MS uint32_t* s_actor(RopeManager*, uint32_t* p) { *p = 0x101; return p; }

// The kind-7 tracking's other calls: the slot refresh (manager vf+0xb0), the frame clock 0xc10e6f4, the rope update
// 0xaafef0 (recorded), the far end on an entity 0xab2800 (0x28a8970 / 0x60df50 above, 0x378800 the position) and
// the hit entity's joint 0x2afca60 / 0x2b15e60.
uint32_t frameClock;
const Vec3 kNoEntity{-1048576.0f, -1048576.0f, -1048576.0f};
void Refresh(RopeManager& m) { events.push_back(12); events.push_back(m.stamp); m.stamp = frameClock; }
MS void s_refresh(RopeManager* m) { Refresh(*m); }
MS void s_updateRope(RopeManager*, Rope*, float dt) { events.push_back(13); Words(dt); }
MS const Vec3* s_position(uint8_t** slot) {
  return *slot ? reinterpret_cast<const Vec3*>(*slot + 0x30) : &kNoEntity;
}
MS uint32_t s_jointOf(void*, int32_t joint) { return uint32_t(joint); }
MS Mat4* s_jointModel(uint8_t* object, Mat4* out, uint32_t joint) {
  for (int i = 0; i < 2; i++)
    if (object == entity[i]) {
      events.push_back(11); events.push_back(0x101 + i); events.push_back(joint);
      *out = entityJoints[i][joint];
      return out;
    }
  std::abort();
}
void* vtable[0x20];
struct LineCalls final : RopeCalls {
  const RopeConfig& Config(uint64_t) override { return config; }
  uint32_t FrameClock() override { return frameClock; }
  void RefreshSlots(RopeManager& m) override { Refresh(m); }
  bool Entity(uint32_t h, EntityRef* e) override {
    if (!Slot(h)) return false;
    const uint8_t* o = Object(h);
    e->present = o != nullptr;
    e->kind = o ? o[0x5f] : 0;
    e->world = o ? Get<Mat4>(o, 0) : identity;
    e->pos = o ? Get<Vec3>(o, 0x30) : kNoEntity;
    return true;
  }
  HeroRope& Record(const RopeManager&, uint16_t) override { std::abort(); }
  uint8_t OwnerKind() override { std::abort(); }
  bool EntityJoint(uint32_t, uint32_t, Mat4*, Mat4*) override { std::abort(); }
  void Splat(RopeManager&, Rope&, float) override { std::abort(); }
  void EventRope(RopeManager&, Rope&) override { std::abort(); }
  bool Instance(uint32_t) override { std::abort(); }
  void PlaceEffect(Rope&) override { std::abort(); }
  bool Velocity(Vec3*) override { std::abort(); }
  Vec3 ActorPosition() override { std::abort(); }
  bool SwayOn() override { std::abort(); }
  const SwayBlock* SwayGlobal() override { std::abort(); }
  const SwayBlock& SwayDefault() override { std::abort(); }
  bool SwayAssetType(const RopeConfig&, uint32_t*) override { std::abort(); }
  const SwayBlock& SwayAsset(const RopeConfig&) override { std::abort(); }
  bool SuitFlag() override { std::abort(); }
  bool ForceStrands() override { std::abort(); }
  uint64_t KindConfig(int32_t) override { std::abort(); }
  uint32_t TubeInstance(const RopeManager&) override { std::abort(); }
  uint32_t CapInstance(const RopeManager&) override { std::abort(); }
  uint32_t SplatInstance(const RopeManager&, int64_t) override { std::abort(); }
  uint32_t SoundEntity(const RopeManager&) override { std::abort(); }
  uint32_t StrandInstance(const RopeManager&) override { std::abort(); }
  bool SplatJoint(uint32_t, Vec3*) override { std::abort(); }
  void Fade(uint32_t, float) override { std::abort(); }
  uint64_t DissolveSound(const RopeConfig&) override { std::abort(); }
  bool UpSource(Vec3*) override { std::abort(); }
  void Callback(RopeManager&, Rope&) override { std::abort(); }
  void Submit(RopeManager&) override { std::abort(); }
  void FreeInstances(Rope&, HeroRope&) override { std::abort(); }
  void Arrived(const Rope&) override { std::abort(); }
  void Effects(Rope&) override { std::abort(); }
} lineCalls;

// A kind-7 rope on top of Setup's: a hand slot (or one past the slots), the manager's slot points and refresh stamp,
// released or not, splat states 0..3; hits with a joint only on the kind-0 objects (the exe reads the object's
// resource without a test).
void SetupEventRope(Rng& rng) {
  rope.kind = 7;
  rope.slot = rng.chance(85) ? int32_t(rng.next() % 11) : (rng.chance(50) ? -1 : 11 + int32_t(rng.next() % 3));
  rope.splat_state = uint8_t(rng.next() % 4);
  rope.flags = uint8_t(rng.next());
  rope.f984 = rng.chance(80) ? 0 : rng.next() % 4;
  for (int i = 0; i < 11; i++) {
    manager.web_start[i] = rng.vec(40);
    manager.web_end[i] = rng.chance(5) ? manager.web_start[i] : rng.vec(40);
  }
  frameClock = 100 + uint32_t(rng.next() % 4);
  manager.stamp = frameClock - uint32_t(rng.next() % 4);
  const uint64_t vt = uint64_t(vtable);
  std::memcpy(&manager, &vt, 8);
  for (int i = 0; i < 2; i++) entity[i][0x5f] = 0;
  for (::Result& res : results)
    for (ConeHit& h : res.hits)
      if (!Object(h.entity)) h.joint = -1;
}

// Query helpers use a small semantic trace: the original EndConeQuery builds the query, our stubs retain its
// entity insertions, mode mask and byte flags. The collision stubs then compare the resulting query/endpoints.
MS uint8_t* s_queryInit(uint8_t* p, uint32_t mode) {
  if (mode != 13) std::abort();
  std::memset(p, 0, 0x40); p[8] = 1; query = {};
  return p;
}
MS void s_queryEntity(uint8_t*, uint8_t* slot) {
  for (int i = 0; i < 3; i++) if (slot == slots[i]) { query.entities[query.count++] = 0x101 + i; return; }
  std::abort();
}
MS void s_queryCollection(uint8_t*, void*) {}
MS void* s_collection(uint8_t*) { return nullptr; }
MS void s_queryMask(uint8_t*, uint32_t mask) { if (mask != 8) std::abort(); query.mask8 = true; }
ConeQuery ReadQuery(uint8_t* p) { query.flag1 = p[0x14] & 1; query.enabled = p[8]; return query; }
MS uint32_t* s_sweep(void*, uint32_t* out, uint8_t* q, const Vec3* a, const Vec3* b, float radius) {
  *out = calls.Sweep(ReadQuery(q), *a, *b, radius); return out;
}
MS uint32_t* s_ray(void*, uint32_t* out, uint8_t* q, const Vec3* a, const Vec3* b) {
  *out = calls.Ray(ReadQuery(q), *a, *b); return out;
}

struct Snapshot {
  Rope r;
  std::array<uint8_t, sizeof model> mod;
  std::array<Mat4, 7> joint;
  void Save() { r = rope; std::memcpy(mod.data(), model, sizeof model); std::copy(joints, joints + 7, joint.begin()); }
  void Load() const { rope = r; std::memcpy(model, mod.data(), sizeof model); std::copy(joint.begin(), joint.end(), joints); }
};

void Setup(Rng& rng) {
  manager = {}; rope = {}; config = {};
  std::memset(model, 0, sizeof model);
  std::memset(resource, 0, sizeof resource);
  std::memset(skeleton, 0, sizeof skeleton);
  ModelFrame() = rng.mat();
  Put(model, 0x5c, uint32_t(rng.next() & 0x1e0));
  Put(model, 0x80, resource); Put(resource, 0x138, skeleton); Put(skeleton, 0x28, skeleton + 0x40);
  Put(skeleton, 8, jointDescriptors); Put(model, 0xd8, joints);
  for (int i = 0; i < 7; i++) Put(jointDescriptors[i], 4, uint16_t(rng.next() % (7 - i)));
  for (int i = 0; i < 2; i++) {
    std::memset(entity[i], 0, sizeof entity[i]); std::memset(slots[i], 0, sizeof slots[i]);
    Put(entity[i], 0, rng.mat()); Put(entity[i], 0x78, rng.f(0.1f, 3));
    entity[i][0x5f] = rng.chance(20) ? 1 : 0;
    Put(entity[i], 0x80, entityResource); Put(entityResource, 0x138, entitySkeleton);
    Put(entitySkeleton, 2, uint16_t(4)); Put(entity[i], 0xd8, entityJoints[i]);
    Put(slots[i], 0, entity[i]); Put(slots[i], 8, uint16_t(0)); Put(slots[i], 0xc, uint32_t(0x101 + i));
    Put(slots[i], 0x88, uint16_t(rng.chance(50)));
    for (Mat4& m : entityJoints[i]) m = rng.mat();
  }
  std::memset(slots[2], 0, sizeof slots[2]); Put(slots[2], 0xc, uint32_t(0x103));
  for (bool& e : excluded) e = rng.chance(30);
  manager.owner = uint64_t(slots[0]); manager.up = rng.chance(70) ? Vec3{0, 1, 0} : Norm(rng.vec(1));
  far = rng.vec(40); modelOn = !rng.chance(5); ready = !rng.chance(10); randomValue = uint32_t(rng.next());
  rope.cfg = uint64_t(&config); rope.splat = 1; rope.splat_state = uint8_t(rng.next() % 7);
  rope.count = rng.chance(10) ? rng.next() % 2 : 2 + rng.next() % 20;
  for (int i = 0; i < rope.count; i++) rope.pts[i] = rng.vec(20);
  rope.flags = uint8_t(rng.next() & 0x18); rope.flags2 = rng.chance(10) ? 2 : 0;
  rope.user = uint32_t(rng.next() & 0x1cf); rope.f984 = rng.next() % 4;
  rope.kind = rng.chance(50) ? 3 : 2;
  rope.entity = rng.chance(40) ? 0 : 0x101 + rng.next() % 3;
  rope.far_entity = rng.chance(70) ? 0 : 0x101 + rng.next() % 3;
  rope.f834 = rng.chance(40) ? 0 : 0x101 + rng.next() % 3;
  rope.far_joint = rng.chance(25) ? 1 : 0; rope.f932 = rng.chance(30);
  rope.cap_normal = rng.chance(15) ? Vec3{} : Norm(rng.vec(1));
  rope.cap_world = rng.vec(40); rope.splat_rand = rng.f(0, 2);
  config.splat_min = rng.f(0, 1); config.splat_max = rng.f(1, 3); config.splat_leg_width = rng.f(0, 3);
  config.splat_length_min = rng.f(0, 1); config.splat_length_max = rng.f(1, 3);
  config.splat_follow = rng.chance(50); config.splat_entity_forward = rng.chance(20);
  for (int i = 0; i < 4; i++) {
    rope.rays[i] = 0x800 + i; rope.f944[i] = rng.chance(50) ? -1 : rng.next() % 8;
    rope.leg_local[i] = rng.vec(2);
    results[i] = {}; results[i].present = !rng.chance(20); results[i].count = rng.next() % 5;
    results[i].raw_count = results[i].count;
    for (ConeHit& h : results[i].hits) {
      h.point = rng.vec(40); h.normal = Norm(rng.vec(1)); h.local = rng.vec(2);
      h.entity = rng.chance(50) ? 0 : 0x101 + rng.next() % 3;
      h.joint = rng.chance(50) ? -1 : rng.next() % 4;
      h.reference = uint32_t(rng.next()); h.shape = uint32_t(rng.next());
      h.excluded = Slot(h.entity) && excluded[h.entity - 0x101];
    }
  }
  for (Mat4& m : joints) m = rng.mat();
  // Deliberate short/degenerate tails and coincident near/tip exercise both direction branches.
  if (rope.count >= 2 && rng.chance(10)) rope.pts[rope.count - 1] = rope.pts[rope.count - 2];
  if (rng.chance(5)) rope.pts[0] = Pos(Mul(joints[1], ModelFrame()));
  if (rng.chance(5)) rope.pts[0] = far;
  events.clear(); issued = 0; impacts = 0;
}

void ResetEvents() { events.clear(); issued = 0; impacts = 0; query = {}; }
void Compare(ts::Checker& ck, const Snapshot& expected, const std::vector<uint32_t>& trace, uint64_t n) {
  ck.eq_bytes({reinterpret_cast<const uint8_t*>(&rope), sizeof rope},
              {reinterpret_cast<const uint8_t*>(&expected.r), sizeof rope}, "rope", n);
  ck.eq_bytes({model, sizeof model}, expected.mod, "model", n);
  ck.eq_bytes({reinterpret_cast<const uint8_t*>(joints), sizeof joints},
              {reinterpret_cast<const uint8_t*>(expected.joint.data()), sizeof joints}, "joints", n);
  ck.eq_bytes({reinterpret_cast<const uint8_t*>(events.data()), events.size() * 4},
              {reinterpret_cast<const uint8_t*>(trace.data()), trace.size() * 4}, "calls", n);
}

}  // namespace

int main(int argc, char** argv) {
  const int cases = argc > 1 && argv[1][0] != '/' ? std::atoi(argv[1]) : 200000;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.fn<MS void(*)()>(0x294fa0)();
  const auto patch = [&](uint64_t rva, const void* f) { o.exe.patch_jump(rva, f); };
  patch(0x2cf61a0, (const void*)&s_model); patch(0x2b15dc0, (const void*)&s_joint);
  patch(0x2afca90, (const void*)&s_findJoint); patch(0x3098620, (const void*)&s_mutableJoints);
  patch(0x2cf66b0, (const void*)&s_place);
  patch(0x2cf6a30, (const void*)&s_move); patch(0x2cf5b80, (const void*)&s_freeze);
  patch(0x292c210, (const void*)&s_void); patch(0x2cf6450, (const void*)&s_submit);
  patch(0x2b15b30, (const void*)&s_count); patch(0x2b15b80, (const void*)&s_zero); patch(0x2af4760, (const void*)&s_zero);
  patch(0xaad4c0, (const void*)&s_far); patch(0x28a8970, (const void*)&s_entity);
  patch(0x60df50, (const void*)&s_world); patch(0x28a7af0, (const void*)&s_retain);
  patch(0x2beead0, (const void*)&s_ready); patch(0x2beea10, (const void*)&s_result);
  patch(0x2bf18b0, (const void*)&s_hitCount);
  patch(0x29bd860, (const void*)&s_component); patch(0x29bea20, (const void*)&s_component);
  patch(0x2bf1720, (const void*)&s_hitEntity); patch(0x2bf1a40, (const void*)&s_point);
  patch(0x2bf1960, (const void*)&s_normal); patch(0x2bf1ac0, (const void*)&s_local);
  patch(0x2bf18c0, (const void*)&s_jointId); patch(0x2bf1840, (const void*)&s_shape);
  patch(0x2bf1a00, (const void*)&s_reference); patch(0x307ec20, (const void*)&s_random);
  patch(0x2a3eea0, (const void*)&s_message); patch(0x2a3f080, (const void*)&s_message);
  patch(0x2ffd8d0, (const void*)&s_messageFrame); patch(0x29ba730, (const void*)&s_actor);
  patch(0x2bcdee0, (const void*)&s_queryInit); patch(0x2bd6bc0, (const void*)&s_queryEntity);
  patch(0x2bd6cd0, (const void*)&s_queryCollection); patch(0x2be4170, (const void*)&s_collection);
  patch(0x2bce250, (const void*)&s_queryMask); patch(0x2bd6b90, (const void*)&s_void);
  patch(0x2c00900, (const void*)&s_sweep); patch(0x2c006d0, (const void*)&s_ray);
  patch(0xaafef0, (const void*)&s_updateRope); patch(0x378800, (const void*)&s_position);
  patch(0x2afca60, (const void*)&s_jointOf); patch(0x2b15e60, (const void*)&s_jointModel);
  vtable[0xb0 / 8] = (void*)&s_refresh;
  using FrameFn = MS void(*)(RopeManager*, Rope*, uint8_t*);
  using UpdateFn = MS void(*)(RopeManager*, Rope*, float);
  using ScaleFn = MS Mat4*(*)(Mat4*, const Vec3*);
  ts::Checker frame{"webline end cone frame"}, state{"webline end cone state"}, scale{"webline end cone scale"},
      hit{"webline end cone hit"}, joint{"webline end cone joint placement"}, track{"webline kind-7 rope tracking"};
  Rng rng;
  uint64_t states[7]{}, captured = 0, onEntity = 0, onJoint = 0, cast = 0;
  for (int i = 0; i < cases; i++) {
    Setup(rng);
    for (Result& result : results) {
      Result* p = result.present ? &result : nullptr;
      const int32_t want = o.fn<MS int32_t(*)(RopeManager*, Rope*, Result*)>(0xaaddb0)(&manager, &rope, p);
      hit.eq_u32(EndConeHit(rope, uint64_t(p), calls), want, "hit", i);
    }
    Snapshot before, expected; before.Save();
    o.fn<FrameFn>(0xab3520)(&manager, &rope, model);
    expected.Save(); const auto frameTrace = events;
    before.Load(); ResetEvents(); EndConeFrame(manager, rope, calls); Compare(frame, expected, frameTrace, i);
    before.Load(); ResetEvents(); states[rope.splat_state]++;
    o.fn<UpdateFn>(0xab39a0)(&manager, &rope, 0.016f);
    expected.Save(); const auto trace = events;
    before.Load(); ResetEvents(); UpdateEndCone(manager, rope, calls); Compare(state, expected, trace, i);
    Mat4 input = rng.mat();
    for (int r = 0; r < 3; r++) if (rng.chance(15)) input.r[r] = {0, 0, 0, rng.f(-1, 1)};
    constexpr uint32_t special[] = {0x00000000, 0x80000000, 0x00000001, 0x007fffff,
                                    0x00800000, 0x7f7fffff, 0x7f800000, 0xff800000, 0x7fc12345, 0x7f812345};
    if (rng.chance(20)) {
      Vec4& row = input.r[rng.next() % 3];
      row.x = __builtin_bit_cast(float, special[rng.next() % std::size(special)]);
      row.y = __builtin_bit_cast(float, special[rng.next() % std::size(special)]);
      row.z = __builtin_bit_cast(float, special[rng.next() % std::size(special)]);
    }
    const Vec3 size = rng.vec(3);
    Mat4 want = input; o.fn<ScaleFn>(0x99edb0)(&want, &size);
    const Mat4 got = EndConeScale(input, size);
    scale.eq_bytes({reinterpret_cast<const uint8_t*>(&got), sizeof got},
                    {reinterpret_cast<const uint8_t*>(&want), sizeof want}, "scale", i);
    // The original setter also transforms every descendant. Include singular model/joint bases and
    // nonuniform scales, and compare the untouched matrices before/after the selected subtree too.
    ModelFrame() = EndConeScale(rng.mat(), rng.vec(3));
    for (Mat4& m : joints) m = EndConeScale(rng.mat(), rng.vec(3));
    if (rng.chance(10)) ModelFrame().r[0] = {};
    const uint32_t index = rng.next() % 7;
    if (rng.chance(10)) joints[index].r[1] = {};
    const uint32_t hash = index == 0 ? ConeBaseJoint : index == 1 ? ConeTipJoint :
        index == 2 ? 0x21b6095e : ConeLegJoints[index - 3];
    const Mat4 requested = rng.mat();
    before.Save(); ResetEvents();
    o.fn<MS void(*)(uint8_t*, uint32_t, const Mat4*)>(0x2b1aaa0)(model, hash, &requested);
    expected.Save(); const auto jointTrace = events;
    before.Load(); ResetEvents(); SetJoint(hash, requested); Compare(joint, expected, jointTrace, i);
    // The kind-7 tracking.
    Setup(rng);
    SetupEventRope(rng);
    o.exe.ref<uint32_t>(0xc10e6f4) = frameClock;
    {
      const float dt = rng.f(0, 0.05f);
      const RopeManager mBefore = manager;
      before.Save(); ResetEvents();
      o.fn<UpdateFn>(0xaaea70)(&manager, &rope, dt);
      expected.Save(); const auto trackTrace = events; const RopeManager mExpected = manager;
      captured += rope.splat_state == 3 && before.r.splat_state != 3;
      onEntity += rope.entity != 0 && rope.splat_state == 3 && before.r.splat_state != 3;
      onJoint += std::count(trackTrace.begin(), trackTrace.end(), 11u) > 0;
      cast += std::count(trackTrace.begin(), trackTrace.end(), 8u) > 0;
      before.Load(); manager = mBefore; ResetEvents();
      TrackEventRope(manager, rope, lineCalls, calls);
      s_updateRope(&manager, &rope, dt);
      Compare(track, expected, trackTrace, i);
      track.eq_bytes({reinterpret_cast<const uint8_t*>(&manager), sizeof manager},
                     {reinterpret_cast<const uint8_t*>(&mExpected), sizeof manager}, "manager", i);
    }
    if (frame.failed + state.failed + scale.failed + hit.failed + joint.failed + track.failed > 80) break;
  }
  std::printf("states 0..6:"); for (auto n : states) std::printf(" %llu", (unsigned long long)n); std::puts("");
  std::printf("original joint placements: %llu\n", (unsigned long long)jointCalls);
  std::printf("kind-7 tracking: %llu captures (%llu on an entity, %llu through a joint), %llu rays cast\n",
              (unsigned long long)captured, (unsigned long long)onEntity, (unsigned long long)onJoint,
              (unsigned long long)cast);
  return frame.report() | state.report() | scale.report() | hit.report() | joint.report() | track.report();
}
