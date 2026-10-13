// Oracle test of WebBlanket's update 0x16ced50 (msm2::blanket::Update): the original with its own calls of 0x16cbd70 and 0x16cb860 (the timers, the frame
// following the surface, the issue of the queries: not part of Update), the pause test 0x2ceb980, the handle lookup 0x28a8970, the skeleton's joint lookup
// 0x2afca60 and matrix 0x2b15e60, the body lookup 0x3535590 (none), the touched-entity set 0x3093b20 and the dissolve's message (0x29ba730, 0x2a3eea0) patched
// to stubs; in half the cases with an object of its own, whose model has some of the 36 joints the table 0xb87acf0 names (the pose's array 0x3098620, the
// joint by name 0x2afca90, the joints' count 0x16cda60 and the bounds' update 0x30838d0 .. 0x292c210 as stubs): the pose write, msm2::blanket::Pose; Mat4_Mul, the inverses 0x3118560 and 0x3117860, MoveTowards 0x3113c10,
// SlerpDir 0x3129880 and BasisFromUpRef 0x311dec0 run for real. Random components: joints unset, collected and placed, on the world, on entities and on
// their joints (the victim's, another entity's, one that is gone, a joint the model lacks), queries with and without hits, near and far, tries 0 .. 3,
// the retry and reissue timers run out or not, hints, flying and arrived joints, the surface moved or not. Compares the joints, the queries, the centre, the
// flags, the dissolve timer and every pose matrix written (and that no other is) bit for bit.
// Needs the game files. Usage: webline_blanket_update_oracle <recordings> <test set> [cases] [mutant]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/web_blanket.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::blanket;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s = 0x626c616e6b657432ull;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  Vec3 vec(float a) { return {uni(-a, a), uni(-a, a), uni(-a, a)}; }
  Vec3 unit() { return Norm(vec(1)); }
  Mat4 mat(float a) { return BasisFromDirPos(vec(a), vec(1), vec(1)); }
};

template <class T> void Put(uint8_t* p, size_t off, T x) { std::memcpy(p + off, &x, sizeof x); }
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

// The entities: handle 0x101 the victim, 0x102 another, 0x103 one that is gone. Each has an object with a skeleton of joints 0 .. 2.
constexpr uint32_t kVictim = 0x101, kOther = 0x102, kGone = 0x103;
struct Entity {
  uint8_t* object;
  uint32_t high, id;  // +8, +0xc: the handle is (id & 0xfffff) | (high & 0x7ff) << 20
};
alignas(32) uint8_t g_comp[0x3108], g_object[2][0x100], g_skeleton[2][8], g_record[2][3][8];
Entity g_entity[2] = {{g_object[0], 0, kVictim}, {g_object[1], 0, kOther}};
void* g_ownObject = nullptr;
// The blanket's own object: +0x5f its kind, +0x80 its model, +0xd8 the pose's holder.
constexpr uint32_t kPoseName = 0x5000;
constexpr int kPoseSlots = 44;
alignas(32) uint8_t g_own[0x100], g_ownModel[0x140], g_poseRecord[kJoints][8];
Mat4 g_pose[kPoseSlots], *g_poseArray = g_pose;
bool g_poseNamed[kJoints];
int g_poseCount;
bool g_victimThere;
Mat4 g_joint[2][3];
uint32_t g_message;
Hint g_hints[4];

void need(bool ok) {
  if (!ok) std::abort();
}
MSABI Entity* s_entity(const uint32_t* h) {
  if (*h == kVictim) return g_victimThere ? &g_entity[0] : nullptr;
  if (*h == kOther) return &g_entity[1];
  need(*h == 0 || *h == kGone);
  return nullptr;
}
MSABI uint8_t* s_jointOf(const uint8_t* skeleton, int32_t index) {
  const int e = skeleton == g_skeleton[0] ? 0 : 1;
  need(skeleton == g_skeleton[e]);
  return index >= 0 && index < 3 ? g_record[e][index] : nullptr;
}
MSABI Mat4* s_jointMatrix(const uint8_t* object, Mat4* out, const uint8_t* record) {
  const int e = object == g_object[0] ? 0 : 1;
  need(object == g_object[e] && record >= g_record[e][0] && record <= g_record[e][2]);
  *out = g_joint[e][(record - g_record[e][0]) / 8];
  return out;
}
MSABI Mat4** s_poseArray(const uint8_t* holder) {
  need(holder == g_own + 0xd8);
  return &g_poseArray;
}
MSABI uint8_t* s_poseJoint(const uint8_t* model, uint32_t name) {
  need(model == g_ownModel && name >= kPoseName && name < kPoseName + kJoints);
  return g_poseNamed[name - kPoseName] ? g_poseRecord[name - kPoseName] : nullptr;
}
MSABI int s_poseCount(const uint8_t* model) {
  need(model == g_ownModel);
  return g_poseCount;
}
MSABI uint64_t s_zero() { return 0; }
MSABI uint64_t s_one() { return 1; }
MSABI void s_nothing() {}
MSABI uint32_t* s_messageTarget(uint8_t*, uint32_t* out) {
  *out = 0;
  return out;
}
MSABI void s_message() { ++g_message; }

Vec3 Rotated(const Vec3& p, const Mat4& m) {
  return {p.x * m.r[0].x + p.y * m.r[1].x + p.z * m.r[2].x, p.x * m.r[0].y + p.y * m.r[1].y + p.z * m.r[2].y, p.x * m.r[0].z + p.y * m.r[1].z + p.z * m.r[2].z};
}

std::span<const uint8_t> Bytes(const auto& v) { return {reinterpret_cast<const uint8_t*>(&v), sizeof v}; }

struct Stub : Env {
  bool entity(uint32_t id, Mat4* object) override {
    const int e = id == kVictim ? 0 : 1;
    if ((id != kVictim && id != kOther) || (e == 0 && !g_victimThere)) return false;
    *object = Get<Mat4>(g_object[e], 0);
    return true;
  }
  bool joint(uint32_t id, int32_t joint, Mat4* model) override {
    if (joint < 0 || joint >= 3) return false;
    *model = g_joint[id == kVictim ? 0 : 1][joint];
    return true;
  }
  uint32_t sweep(int, const Vec3&, const Vec3&, float) override { std::abort(); }
  std::span<const Hit> hits(int) override { std::abort(); }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  const int mutant = argc > 4 ? std::atoi(argv[4]) : 0;  // a hand mutant of the port's input (1 .. 3), which the run must catch
  ts::Checker k{"webline_blanket_update_oracle"};
  Rng r;
  o.exe.patch_jump(0x2ceb980, (const void*)&s_zero);
  o.exe.patch_jump(0x16cbd70, (const void*)&s_nothing);
  o.exe.patch_jump(0x16cb860, (const void*)&s_nothing);
  o.exe.patch_jump(0x28a8970, (const void*)&s_entity);
  o.exe.patch_jump(0x2afca60, (const void*)&s_jointOf);
  o.exe.patch_jump(0x2b15e60, (const void*)&s_jointMatrix);
  o.exe.patch_jump(0x3535590, (const void*)&s_zero);
  o.exe.patch_jump(0x3093b20, (const void*)&s_one);
  o.exe.patch_jump(0x29ba730, (const void*)&s_messageTarget);
  o.exe.patch_jump(0x2a3eea0, (const void*)&s_message);
  // .data 0xa019980, the identity matrix, is set by a dynamic initializer the oracle's image does not run; 0xb87ad90 is the count of the blankets' list, whose first blanket runs the limit 0x16cc990 at the update's end (blanket_crowd_oracle).
  o.exe.ref<Mat4>(0xa019980) = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  o.exe.ref<uint32_t>(0xb87ad90) = 0;
  // The pose write: the names' table 0xb87acf0 (0x16ca510 fills it at run time), the pose's array, the model's joints, the bounds.
  for (uint32_t t = 0; t < kJoints; ++t) o.exe.ref<uint32_t>(0xb87acf0 + 4 * t) = kPoseName + t;
  o.exe.patch_jump(0x3098620, (const void*)&s_poseArray);
  o.exe.patch_jump(0x2afca90, (const void*)&s_poseJoint);
  o.exe.patch_jump(0x16cda60, (const void*)&s_poseCount);
  for (uint32_t rva : {0x30838d0u, 0x2af4760u, 0x2a6c730u, 0x2b15b30u, 0x2b15b80u, 0x292c210u}) o.exe.patch_jump(rva, (const void*)&s_zero);
  auto o_update = o.fn<MSABI void (*)(uint8_t*, float)>(0x16ced50);
  for (int e = 0; e < 2; ++e) Put(g_object[e], 0x80, static_cast<void*>(g_skeleton[e]));

  uint64_t placedJoints = 0, lent = 0, retried = 0, taken = 0, dissolved = 0, arrived = 0, posed = 0;
  static Blanket mine;
  Stub env;
  for (int i = 0; i < n; ++i) {
    std::memset(g_comp, 0, sizeof g_comp);
    Put(g_comp, 0x10, static_cast<void*>(&g_ownObject));
    g_victimThere = !r.chance(15);
    // Its own object: none, of another kind, without a model, or with one that has each of the grid's names or not, at any index up to past its count.
    std::memset(g_own, 0, sizeof g_own);
    g_ownObject = r.chance(50) ? nullptr : g_own;
    g_own[0x5f] = r.chance(8) ? 1 : 0;
    Put(g_own, 0x80, static_cast<void*>(r.chance(8) ? nullptr : g_ownModel));
    g_poseCount = int(r.next() % kPoseSlots);
    int slot[kPoseSlots];
    for (int t = 0; t < kPoseSlots; ++t) slot[t] = t;
    for (int t = kPoseSlots - 1; t > 0; --t) std::swap(slot[t], slot[r.next() % uint64_t(t + 1)]);
    for (int t = 0; t < kJoints; ++t) {
      g_poseNamed[t] = !r.chance(10);
      Put<uint16_t>(g_poseRecord[t], 2, uint16_t(slot[t]));
    }
    const Mat4 untouched = r.mat(1);
    for (Mat4& m : g_pose) m = untouched;
    Put<uint32_t>(g_comp, 0x58, r.chance(90) ? kVictim : 0);
    const Vec3 middle = r.vec(20);
    for (int e = 0; e < 2; ++e) {
      Mat4 m = r.mat(1);
      m.r[3] = {middle.x + r.uni(-1, 1), middle.y + r.uni(-1, 1), middle.z + r.uni(-1, 1), 1.0f};
      Put(g_object[e], 0, m);
      for (Mat4& j : g_joint[e]) j = r.mat(1);
    }
    for (Hint& h : g_hints) h.nudge = r.uni(-0.1f, 0.2f);
    Mat4 frame = r.mat(1), actor = r.mat(1);
    frame.r[3] = {middle.x, middle.y, middle.z, 1.0f};
    actor.r[3] = {middle.x + r.uni(-1, 1), middle.y + r.uni(-1, 1), middle.z + r.uni(-1, 1), 1.0f};
    Put(g_comp, 0xa4, frame), Put(g_comp, 0xe4, actor);
    Put(g_comp, 0x140, r.chance(70) ? Vec3{1, 1, 1} : Vec3{r.uni(0.5f, 2), r.uni(0.5f, 2), r.uni(0.5f, 2)});
    Put(g_comp, 0x164, r.unit());
    Put(g_comp, 0x188, r.vec(20));
    Put<float>(g_comp, 0x1a4, r.uni(1, 4));
    Put<float>(g_comp, 0x1b4, r.chance(50) ? 0.0f : r.uni(0, 0.25f));
    Put<float>(g_comp, 0x1bc, r.chance(60) ? 0.0f : r.uni(0, 0.175f));
    Put<float>(g_comp, 0x1c4, r.uni(1, 3)), Put<float>(g_comp, 0x1c8, r.uni(1, 4));
    Put<float>(g_comp, 0x1d4, r.chance(80) ? -1.0f : r.uni(0, 0.5f)), Put<float>(g_comp, 0x1d8, 0.5f);
    g_comp[0x2cc4] = uint8_t((r.chance(75) ? 8 : 0) | (r.chance(15) ? 2 : 0) | (r.chance(15) ? 4 : 0) | (r.chance(50) ? 0x20 : 0));
    // A quiet blanket: every query answered, no joint on the victim, so that the update may start the dissolve.
    const bool quiet = r.chance(15);
    if (quiet) Put<float>(g_comp, 0x1b4, 0.0f), Put<float>(g_comp, 0x1d4, -1.0f), g_comp[0x2cc4] &= 0xf9;
    g_comp[0x2cc5] = uint8_t((r.chance(30) ? 1 : 0) | (r.chance(50) ? 8 : 0));
    const int emptyPct = r.chance(20) ? 70 : 10, nearPct = r.chance(50) ? 85 : 30, samePct = r.chance(30) ? 60 : 0;
    Vec3 shared = r.vec(1);
    for (int at = 0; at < kJoints; ++at) {
      Joint j{};
      Query q{};
      j.state = r.chance(emptyPct) ? 0 : r.chance(55) ? kCollectedState : kPlaced;
      j.ray = r.unit();
      j.ideal = {middle.x + r.uni(-2, 2), middle.y + r.uni(-2, 2), middle.z + r.uni(-2, 2)};
      if (r.chance(2)) j.ideal = middle;
      j.local = r.vec(2);
      j.hint = r.chance(20) ? &g_hints[r.next() % 4] : nullptr;
      j.nudge = r.uni(0, 0.1f), j.maxInitial = r.uni(0.3f, 3), j.maxStretch = r.uni(0.3f, 4), j.rim = r.uni(0, 1);
      const uint32_t ids[] = {0, kVictim, kOther, kGone};
      j.on = uint32_t(r.next() % 3), j.entity = ids[r.next() % 4], j.entityJoint = int32_t(r.next() % 5) - 1;
      if (j.on == kOnWorld && r.chance(90)) j.entity = 0;
      if (quiet && j.entity == kVictim) j.entity = kOther;
      const float reach = r.chance(nearPct) ? 0.5f : 4.0f;
      const auto about = [&] { return Vec3{j.ideal.x + r.uni(-reach, reach), j.ideal.y + r.uni(-reach, reach), j.ideal.z + r.uni(-reach, reach)}; };
      // A placed joint's point so that its target is about its ideal place.
      Vec3 world = about();
      if (r.chance(samePct)) world = {middle.x + shared.x, middle.y + shared.y, middle.z + shared.z};
      j.target = r.chance(samePct) ? Vec3{middle.x + shared.x, middle.y + shared.y, middle.z + shared.z} : about();
      Mat4 object, model;
      if (j.on == kOnWorld || !env.entity(j.entity, &object)) j.point = world;
      else if (j.on == kOnEntity || !env.joint(j.entity, j.entityJoint, &model)) j.point = Rotated(world - Vec3{object.r[3].x, object.r[3].y, object.r[3].z}, Inverse(object));
      else {
        const Mat4 inverse = Inverse(Mul(model, object)), full = Mul(model, object);
        j.point = Rotated(world - Vec3{full.r[3].x, full.r[3].y, full.r[3].z}, inverse);
      }
      j.pointNormal = r.unit(), j.normal = r.unit();
      j.from = r.mat(1);
      const Vec3 from = r.chance(30) ? j.target : about();
      j.from.r[3] = {from.x, from.y, from.z, 1.0f};
      j.byNeighbours = r.chance(40), j.arrived = r.chance(40);
      q.entity = ids[r.next() % 4], q.joint = int32_t(r.next() % 5) - 1;
      if (quiet && q.entity == kVictim) q.entity = kOther;
      q.point = about(), q.local = r.vec(0.5f), q.normal = r.unit();
      q.length = r.uni(0, 5), q.tries = uint8_t(r.next() % 4);
      q.flags = uint8_t((r.chance(60) ? kHit : 0) | (r.chance(10) ? kAsked : 0));
      Put(g_comp, 0x1e8 + 0x58 * at, q), Put(g_comp, 0xe48 + 0xd8 * at, j);
    }

    mine = {};
    mine.victim = Get<uint32_t>(g_comp, 0x58);
    mine.frame = frame, mine.actor = actor, mine.scale = Get<Vec3>(g_comp, 0x140), mine.direction = Get<Vec3>(g_comp, 0x164);
    mine.centre = Get<Vec3>(g_comp, 0x188), mine.idealLength = Get<float>(g_comp, 0x1a4), mine.reissue = Get<float>(g_comp, 0x1b4);
    mine.retry = Get<float>(g_comp, 0x1bc), mine.maxInitial = Get<float>(g_comp, 0x1c4), mine.maxStretch = Get<float>(g_comp, 0x1c8);
    mine.dissolve = Get<float>(g_comp, 0x1d4), mine.dissolveTime = Get<float>(g_comp, 0x1d8);
    mine.flags = g_comp[0x2cc4], mine.flags2 = g_comp[0x2cc5];
    std::memcpy(mine.queries, g_comp + 0x1e8, sizeof mine.queries), std::memcpy(mine.joints, g_comp + 0xe48, sizeof mine.joints);
    const float dt = r.chance(10) ? 0.0f : r.uni(0.004f, 0.05f);
    if (mutant == 1) mine.retry = 1.0f;                                                   // no second and third rays
    if (mutant == 2) for (Joint& j : mine.joints) std::swap(j.maxInitial, j.maxStretch);  // the two limits exchanged
    if (mutant == 3) for (Joint& j : mine.joints) j.arrived = 0;                          // every joint still flying
    g_message = 0;
    uint8_t triesBefore[kJoints], stateBefore[kJoints];
    for (int j = 0; j < kJoints; ++j) triesBefore[j] = mine.queries[j].tries, stateBefore[j] = uint8_t(mine.joints[j].state);
    const bool started = Update(mine, dt, env);
    o_update(g_comp, dt);

    const uint64_t at = uint64_t(i);
    k.eq_bytes(Bytes(mine.queries), {g_comp + 0x1e8, sizeof mine.queries}, "0x16ced50 queries", at);
    k.eq_bytes(Bytes(mine.joints), {g_comp + 0xe48, sizeof mine.joints}, "0x16ced50 joints", at);
    k.eq_bytes(Bytes(mine.centre), {g_comp + 0x188, 12}, "0x16ced50 centre", at);
    k.eq_u32(mine.flags, g_comp[0x2cc4], "0x16ced50 flags", at);
    k.eq_u32(mine.flags2, g_comp[0x2cc5], "0x16ced50 flags +0x2cc5", at);
    k.eq_bytes(Bytes(mine.dissolve), {g_comp + 0x1d4, 4}, "0x16ced50 dissolve timer", at);
    k.eq_u32(started, g_message, "0x16ced50 dissolve message", at);
    for (int j = 0; j < kJoints; ++j) {
      placedJoints += mine.joints[j].state == kPlaced;
      arrived += mine.joints[j].arrived;
      taken += stateBefore[j] == kCollectedState && mine.joints[j].state == kPlaced && (mine.queries[j].flags & kHit) != 0;
      lent += stateBefore[j] == kCollectedState && mine.joints[j].state == kPlaced && (mine.queries[j].flags & kHit) == 0;
      retried += mine.queries[j].tries != triesBefore[j];
    }
    dissolved += started;
    const bool poses = g_ownObject && g_own[0x5f] == 0 && Get<void*>(g_own, 0x80) != nullptr;
    Mat4 pose[kJoints], expected[kPoseSlots];
    Pose(mine, pose);
    for (Mat4& m : expected) m = untouched;
    for (int t = 0; poses && t < kJoints; ++t)
      if (g_poseNamed[t] && slot[t] < g_poseCount) expected[slot[t]] = pose[t], ++posed;
    k.eq_bytes(Bytes(expected), Bytes(g_pose), "0x16ced50 pose", at);
    k.eq_u32(poses ? 1 : 0, uint32_t(Get<uint64_t>(g_own, 0x88) >> 45) & 1, "0x16ced50 pose flag", at);
  }
  std::fprintf(stderr, "0x16ced50: %d updates, %llu placed joints (%llu by their own hit, %llu by a neighbour's), %llu second and third rays, %llu arrived, %llu dissolves started, %llu pose matrices\n",
               n, (unsigned long long)placedJoints, (unsigned long long)taken, (unsigned long long)lent, (unsigned long long)retried, (unsigned long long)arrived,
               (unsigned long long)dissolved, (unsigned long long)posed);
  return k.report();
}
