// Oracle test of WebBlanket's collection 0x16ce770 (msm2::blanket::CollectResults): the original with the handle lookup 0x28a8970, the query's result
// 0x2beea10, the centre result's first hit (0x2bf1720, 0x2bf18c0, 0x2bf1a40, 0x2bf1ac0), the result's iterator (0x2bf1620, 0x2bf19d0, 0x2bf1980, 0x2bf1780,
// 0x2bf1a60, 0x2bf18e0, 0x2bf1ae0, 0x2bf1d80) and the entities' component lookups (0x29bea20, 0x29bd860) patched to stubs. Random components: new and set
// up, with and without pending queries, issued and not, 0 .. 4 hits each: invalid ones, the world, the victim, characters, weapons, plain entities.
// Compares the queries, the joints' states and the flags bit for bit.
// Needs the game files. Usage: webline_blanket_collect_oracle <recordings> <test set> [cases] [mutant]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/web_blanket.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::blanket;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s = 0x626c616e6b657434ull;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  Vec3 vec(float a) { return {uni(-a, a), uni(-a, a), uni(-a, a)}; }
};

template <class T> void Put(uint8_t* p, size_t off, T x) { std::memcpy(p + off, &x, sizeof x); }
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

// Six entities: handle 0x101 + e; each has some of the four components the collection asks for, in the table at +88 or the one at +128 by its word +136.
constexpr int kEntities = 6;
alignas(16) uint8_t g_entity[kEntities][0x100];
bool g_has[kEntities][4];
const void* g_class[4];
alignas(32) uint8_t g_comp[0x3108];
uint8_t g_result[kJoints][16], g_centreResult[16];
alignas(32) Mat4 g_object[kEntities];
bool g_centreThere;
Hit g_centre;
std::vector<Hit> g_hits[kJoints];
int g_victim;  // the victim's entity, -1 when it is gone

void need(bool ok) {
  if (!ok) std::abort();
}
struct It {
  uint8_t* result;
  int32_t index;
};
const Hit& At(const It* it) {
  const size_t q = size_t(it->result - g_result[0]) / 16;
  need(q < kJoints && it->index >= 0 && size_t(it->index) < g_hits[q].size());
  return g_hits[q][size_t(it->index)];
}
MSABI uint8_t* s_entity(const uint32_t* h) {
  need(*h == 0x200);
  return g_victim < 0 ? nullptr : g_entity[g_victim];
}
MSABI uint8_t* s_result(const uint8_t* handle) {
  if (handle == g_comp + 0x2ca8) return g_centreThere ? g_centreResult : nullptr;
  const size_t q = size_t(handle - (g_comp + 0x1e8)) / 0x58;
  need(q < kJoints && handle == g_comp + 0x1e8 + 0x58 * q);
  return g_result[q];
}
MSABI void s_first(It* it, uint8_t* result) { it->result = result, it->index = 0; }
MSABI void s_next(It* it) { ++it->index; }
MSABI bool s_valid(const It* it) { return At(it).valid; }
MSABI const Vec3* s_normal(const It* it) { return &At(it).normal; }
MSABI const Vec3* s_point(const It* it) { return &At(it).point; }
MSABI const Vec3* s_local(const It* it) { return &At(it).local; }
MSABI int32_t s_joint(const It* it) { return At(it).joint; }
MSABI uint8_t* s_hitEntity(const It* it) { return At(it).entity ? g_entity[At(it).entity - 0x101] : nullptr; }
// The centre's result: its first hit (index 0).
MSABI uint8_t* s_centreEntity(const uint8_t* result, int index) {
  need(result == g_centreResult && index == 0);
  return g_centre.entity ? g_entity[g_centre.entity - 0x101] : nullptr;
}
MSABI int32_t s_centreJoint(const uint8_t* result, int index) {
  need(result == g_centreResult && index == 0);
  return g_centre.joint;
}
MSABI const Vec3* s_centrePoint(const uint8_t* result, int index) {
  need(result == g_centreResult && index == 0);
  return &g_centre.point;
}
MSABI const Vec3* s_centreLocal(const uint8_t* result, int index) {
  need(result == g_centreResult && index == 0);
  return &g_centre.local;
}
uint64_t Component(const uint8_t* table, const void* cls, int offset) {
  const size_t e = size_t(table - offset - g_entity[0]) / sizeof g_entity[0];
  need(e < kEntities && table == g_entity[e] + offset && (g_entity[e][136] != 0) == (offset == 128));
  for (int c = 0; c < 4; ++c)
    if (cls == g_class[c]) return g_has[e][c];
  std::abort();
}
MSABI uint64_t s_component88(const uint8_t* table, const void* cls) { return Component(table, cls, 88); }
MSABI uint64_t s_component128(const uint8_t* table, const void* cls) { return Component(table, cls, 128); }

std::span<const uint8_t> Bytes(const auto& v) { return {reinterpret_cast<const uint8_t*>(&v), sizeof v}; }

struct Stub : Env {
  bool joint(uint32_t, int32_t, Mat4*) override { std::abort(); }
  uint32_t sweep(int, const Vec3&, const Vec3&, float) override { std::abort(); }
  bool entity(uint32_t id, Mat4* object) override {
    const uint8_t* e = g_entity[(id & 0xfffff) - 0x101];
    void* at;
    std::memcpy(&at, e, sizeof at);
    if (!at) return false;  // an entity without an object: the identity
    std::memcpy(object, at, sizeof *object);
    return true;
  }
  std::span<const Hit> hits(int index) override { return g_hits[index]; }
  bool centre(Hit* first) override {
    if (g_centreThere) *first = g_centre;
    return g_centreThere;
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  const int mutant = argc > 4 ? std::atoi(argv[4]) : 0;  // a hand mutant of the port's input (1 .. 3), which the run must catch
  ts::Checker k{"webline_blanket_collect_oracle"};
  Rng r;
  o.exe.patch_jump(0x28a8970, (const void*)&s_entity);
  o.exe.patch_jump(0x2beea10, (const void*)&s_result);
  o.exe.patch_jump(0x2bf1620, (const void*)&s_first);
  o.exe.patch_jump(0x2bf1d80, (const void*)&s_next);
  o.exe.patch_jump(0x2bf19d0, (const void*)&s_valid);
  o.exe.patch_jump(0x2bf1980, (const void*)&s_normal);
  o.exe.patch_jump(0x2bf1a60, (const void*)&s_point);
  o.exe.patch_jump(0x2bf1ae0, (const void*)&s_local);
  o.exe.patch_jump(0x2bf18e0, (const void*)&s_joint);
  o.exe.patch_jump(0x2bf1780, (const void*)&s_hitEntity);
  o.exe.patch_jump(0x2bf1720, (const void*)&s_centreEntity);
  o.exe.patch_jump(0x2bf18c0, (const void*)&s_centreJoint);
  o.exe.patch_jump(0x2bf1a40, (const void*)&s_centrePoint);
  o.exe.patch_jump(0x2bf1ac0, (const void*)&s_centreLocal);
  // .data 0xa019980, the identity matrix, is set by a dynamic initializer the oracle's image does not run.
  o.exe.ref<Mat4>(0xa019980) = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  o.exe.patch_jump(0x29bea20, (const void*)&s_component88);
  o.exe.patch_jump(0x29bd860, (const void*)&s_component128);
  // The four classes the collection asks an entity for: 0xad6ec60 and HeroCharacter 0xb1e7120 (a character), WeaponBase 0xc25c5e0 and BotWeapon 0xae07bf0.
  const uint32_t classes[4] = {0xad6ec60, 0xb1e7120, 0xc25c5e0, 0xae07bf0};
  for (int c = 0; c < 4; ++c) g_class[c] = &o.exe.ref<uint64_t>(classes[c]);
  auto o_collect = o.fn<MSABI void (*)(uint8_t*)>(0x16ce770);

  uint64_t world = 0, victims = 0, others = 0, none = 0;
  static Blanket mine;
  Stub env;
  for (int i = 0; i < n; ++i) {
    std::memset(g_comp, 0, sizeof g_comp);
    Put<uint32_t>(g_comp, 0x58, 0x200);
    g_victim = r.chance(85) ? int(r.next() % kEntities) : -1;
    for (int e = 0; e < kEntities; ++e) {
      std::memset(g_entity[e], 0, sizeof g_entity[e]);
      Put<uint16_t>(g_entity[e], 8, uint16_t(r.next() & 0x7ff)), Put<uint32_t>(g_entity[e], 12, uint32_t(0x101 + e));
      Put<uint16_t>(g_entity[e], 136, r.chance(50) ? 1 : 0);
      for (bool& has : g_has[e]) has = r.chance(20);
      g_object[e] = BasisFromDirPos(r.vec(20), r.vec(1), r.vec(1));
      Put(g_entity[e], 0, r.chance(85) ? static_cast<void*>(&g_object[e]) : nullptr);
    }
    // The centre's sweep: answered or not; the world, or an entity with or without a joint.
    g_centreThere = r.chance(75);
    g_centre = {};
    g_centre.point = r.vec(20), g_centre.local = r.vec(1), g_centre.joint = int32_t(r.next() % 7) - 3;
    const int met = r.chance(30) ? -1 : int(r.next() % kEntities);
    g_centre.entity = met < 0 ? 0 : 0x101u + uint32_t(met);
    Put<uint32_t>(g_comp, 0x60, uint32_t(r.next())), Put<int32_t>(g_comp, 0x19c, int32_t(r.next())), Put(g_comp, 0x17c, r.vec(5));
    g_comp[0x2cc4] = uint8_t((r.chance(8) ? 1 : 0) | (r.chance(50) ? 2 : 0) | (r.chance(85) ? 4 : 0) | (r.chance(30) ? 0x18 : 0));
    g_comp[0x2cc5] = uint8_t(r.next() & 0xfd);
    for (int at = 0; at < kJoints; ++at) {
      Joint j{};
      Query q{};
      j.state = uint32_t(r.next() % 3), j.ray = Norm(r.vec(1));
      q.entity = uint32_t(r.next()), q.point = r.vec(20), q.local = r.vec(1), q.normal = r.vec(1), q.joint = int32_t(r.next() % 7) - 1;
      q.flags = uint8_t((r.chance(70) ? kIssued : 0) | (r.chance(30) ? kAsked : 0) | (r.chance(40) ? kHit : 0));
      Put(g_comp, 0x1e8 + 0x58 * at, q), Put(g_comp, 0xe48 + 0xd8 * at, j);
      g_hits[at].clear();
      for (int h = int(r.next() % 5); h > 0; --h) {
        Hit hit;
        hit.valid = !r.chance(20), hit.normal = Norm(r.vec(1)), hit.point = r.vec(20), hit.local = r.vec(1), hit.joint = int32_t(r.next() % 7) - 1;
        const int e = r.chance(30) ? -1 : int(r.next() % kEntities);
        hit.entity = e < 0 ? 0 : (0x101u + uint32_t(e)) | uint32_t(0);
        if (e >= 0) hit.character = g_has[e][0] || g_has[e][1], hit.excluded = g_has[e][2] || g_has[e][3];
        g_hits[at].push_back(hit);
      }
      Put<uint16_t>(g_result[at], 10, uint16_t(g_hits[at].size()));
    }

    mine = {};
    // The port's handles are the entities' as the original composes them: the id's low 20 bits and the word +8's low 11 above them.
    const auto handleOf = [&](int e) { return (0x101u + uint32_t(e)) | uint32_t(g_entity[e][8] | (g_entity[e][9] & 7) << 8) << 20; };
    mine.victim = g_victim < 0 ? 0 : handleOf(g_victim);
    mine.flags = g_comp[0x2cc4], mine.flags2 = g_comp[0x2cc5];
    std::memcpy(&mine.centreEntity, g_comp + 0x60, 4), std::memcpy(&mine.surfaceJoint, g_comp + 0x19c, 4), std::memcpy(&mine.surfacePoint, g_comp + 0x17c, 12);
    std::memcpy(mine.queries, g_comp + 0x1e8, sizeof mine.queries), std::memcpy(mine.joints, g_comp + 0xe48, sizeof mine.joints);
    std::vector<Hit> theirs[kJoints];
    for (int at = 0; at < kJoints; ++at) {
      theirs[at] = g_hits[at];
      for (Hit& h : g_hits[at])
        if (h.entity) h.entity = handleOf(int(h.entity - 0x101));
      if (mutant == 1) for (Hit& h : g_hits[at]) h.character = false;                 // any character's body counts
      if (mutant == 2) for (Hit& h : g_hits[at]) h.excluded = false;                  // a weapon counts
      if (mutant == 3) for (Hit& h : g_hits[at]) h.valid = true;                       // invalid hits taken
    }
    const Hit centre = g_centre;
    if (g_centre.entity) g_centre.entity = handleOf(int(g_centre.entity - 0x101));
    CollectResults(mine, env);
    g_centre = centre;
    for (int at = 0; at < kJoints; ++at) g_hits[at] = theirs[at];
    o_collect(g_comp);

    const uint64_t at = uint64_t(i);
    k.eq_bytes(Bytes(mine.queries), {g_comp + 0x1e8, sizeof mine.queries}, "0x16ce770 queries", at);
    k.eq_bytes(Bytes(mine.joints), {g_comp + 0xe48, sizeof mine.joints}, "0x16ce770 joints", at);
    k.eq_u32(mine.flags, g_comp[0x2cc4], "0x16ce770 flags", at);
    k.eq_u32(mine.flags2, g_comp[0x2cc5], "0x16ce770 flags +0x2cc5", at);
    k.eq_u32(mine.centreEntity, Get<uint32_t>(g_comp, 0x60), "0x16ce770 centre entity", at);
    k.eq_u32(uint32_t(mine.surfaceJoint), Get<uint32_t>(g_comp, 0x19c), "0x16ce770 surface joint", at);
    k.eq_bytes(Bytes(mine.surfacePoint), {g_comp + 0x17c, 12}, "0x16ce770 surface point", at);
    for (int j = 0; j < kJoints; ++j) {
      const Query& q = mine.queries[j];
      const bool was = (g_comp[0x1e8 + 0x58 * j + 0x54] & kIssued) == 0 && mine.joints[j].state == kCollectedState;
      if (q.flags & kHit) (q.entity == 0 ? world : q.entity == mine.victim ? victims : others)++;
      else none += was;
    }
  }
  std::fprintf(stderr, "0x16ce770: %d collections, %llu hits on the world, %llu on the victim, %llu on other entities, %llu collected queries without one\n", n,
               (unsigned long long)world, (unsigned long long)victims, (unsigned long long)others, (unsigned long long)none);
  return k.report();
}
