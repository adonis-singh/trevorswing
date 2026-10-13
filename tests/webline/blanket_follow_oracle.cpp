// Oracle test of WebBlanket's 0x16cbd70 (msm2::blanket::Follow): the original with the handle lookup 0x28a8970, the victim's point 0x39c130 and the
// models' joint / locator tests and matrices (0x2b16f20, 0x2b16f60, 0x2b15dc0, 0x2b15fe0) patched to stubs; Mat4_Mul, the inverses 0x3118560 and
// 0x3117860 and 0x16cda80 run for real. Random components: with and without an actor's object, a victim (gone, without an object, of another kind, with
// a centre joint, a centre locator, both or neither), a surface entity (none, gone, without an object, with a joint, a locator, both), the follow
// timer running, run out, negative and not a number, joints with tries 0 .. 3 and ideal places at the frame, 0 .. 16 hints as joints, locators, both
// or neither, given to joints or not, hints not a number. Compares the frame, the actor's matrix, the surface frame, the direction, the two timers,
// the flags, every query, every joint and every hint (the pointers between joints and hints as indices) bit for bit.
// Needs the game files. Usage: webline_blanket_follow_oracle <recordings> <test set> [cases]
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
  uint64_t s = 0x666f6c6c6f773031ull;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float wild() {
    static const float k[] = {NAN, INFINITY, -INFINITY, 0.0f, -0.0f, 1e-20f, 1e20f};
    return k[next() % 7];
  }
  Vec3 vec(float a) { return {uni(-a, a), uni(-a, a), uni(-a, a)}; }
  Mat4 mat(float reach) { return BasisFromDirPos(vec(reach), vec(1), vec(1)); }
};

template <class T> void Put(uint8_t* p, size_t off, T x) { std::memcpy(p + off, &x, sizeof x); }
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

constexpr uint32_t kVictim = 0x101, kSurface = 0x102, kCentreName = 0x1111, kSurfaceName = 0x2222, kHintName = 0x3000;
constexpr size_t kQueries = 0x1e8, kJointsAt = 0xe48, kHints = 0x2f00;
constexpr Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
alignas(32) uint8_t g_comp[0x3108], g_own[0x80], g_victim[0x80], g_surface[0x80];
void *g_ownSlot, *g_victimSlot, *g_surfaceSlot;
bool g_victimThere, g_surfaceThere;
Vec3 g_point;
int g_centreKind, g_surfaceKind;  // bit 0: a joint, bit 1: a locator
Mat4 g_centre[2], g_surfaceMatrix[2], g_hint[kMaxHints][2];  // [0] as a joint, [1] as a locator

void need(bool ok) {
  if (!ok) std::abort();
}
MSABI void** s_slotOf(const uint32_t* h) {
  if (*h == kVictim) return g_victimThere ? &g_victimSlot : nullptr;
  if (*h == kSurface) return g_surfaceThere ? &g_surfaceSlot : nullptr;
  std::abort();
}
MSABI const Vec3* s_point(void** slot, Vec3* out) {
  need(slot == &g_victimSlot);
  *out = g_point;
  return out;
}
MSABI bool s_hasJoint(const uint8_t* obj, uint32_t name) {
  if (obj == g_surface) return name == kSurfaceName && (g_surfaceKind & 1);
  need(obj == g_victim && name == kCentreName);
  return g_centreKind & 1;
}
MSABI bool s_hasLocator(const uint8_t* obj, uint32_t name) {
  if (obj == g_surface) return name == kSurfaceName && (g_surfaceKind & 2);
  need(obj == g_victim && name == kCentreName);
  return g_centreKind & 2;
}
template <int Locator> MSABI Mat4* s_matrix(const uint8_t* obj, Mat4* out, uint32_t name) {
  if (obj == g_surface) {
    need(name == kSurfaceName);
    *out = g_surfaceMatrix[Locator];
  } else {
    need(obj == g_victim);
    if (name == kCentreName) *out = g_centre[Locator];
    else {
      need(name >= kHintName && name < kHintName + kMaxHints);
      *out = g_hint[name - kHintName][Locator];
    }
  }
  return out;
}

std::span<const uint8_t> Bytes(const auto& v) { return {reinterpret_cast<const uint8_t*>(&v), sizeof v}; }
Vec3 Place(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"webline_blanket_follow_oracle"};
  Rng r;
  o.exe.patch_jump(0x28a8970, (const void*)&s_slotOf);
  o.exe.patch_jump(0x39c130, (const void*)&s_point);
  o.exe.patch_jump(0x2b16f20, (const void*)&s_hasJoint);
  o.exe.patch_jump(0x2b16f60, (const void*)&s_hasLocator);
  o.exe.patch_jump(0x2b15dc0, (const void*)&s_matrix<0>);
  o.exe.patch_jump(0x2b15fe0, (const void*)&s_matrix<1>);
  // .data 0xa019980, the identity matrix, is set by a dynamic initializer the oracle's image does not run.
  o.exe.ref<Mat4>(0xa019980) = kIdentity;
  auto o_follow = o.fn<MSABI void (*)(uint8_t*, float)>(0x16cbd70);

  uint64_t toVictim = 0, onSurface = 0, both = 0, given = 0, takenBack = 0;
  static Blanket mine;
  for (int i = 0; i < n; ++i) {
    const auto timer = [&](float most) { return r.chance(25) ? 0.0f : r.chance(4) ? r.wild() : r.uni(-0.02f, most); };
    for (size_t at = 0; at < sizeof g_comp; at += 8) Put<uint64_t>(g_comp, at, r.next());
    Put(g_comp, 0x10, static_cast<void*>(&g_ownSlot));
    std::memset(g_own, 0, sizeof g_own), std::memset(g_victim, 0, sizeof g_victim), std::memset(g_surface, 0, sizeof g_surface);
    const Vec3 middle = r.vec(20);
    const auto near = [&](float reach) { return Vec3{middle.x + r.uni(-reach, reach), middle.y + r.uni(-reach, reach), middle.z + r.uni(-reach, reach)}; };
    const auto matNear = [&](float reach) {
      Mat4 m = r.mat(1);
      const Vec3 p = near(reach);
      m.r[3] = {p.x, p.y, p.z, 1.0f};
      return m;
    };
    const Mat4 ownMatrix = matNear(1), victimMatrix = matNear(2), surfaceObject = matNear(3);
    Put(g_own, 0, ownMatrix), Put(g_victim, 0, victimMatrix), Put(g_surface, 0, surfaceObject);
    g_ownSlot = r.chance(8) ? nullptr : g_own;
    g_victimSlot = r.chance(8) ? nullptr : g_victim;
    g_surfaceSlot = r.chance(10) ? nullptr : g_surface;
    g_victim[0x5f] = r.chance(10) ? 1 : 0, g_surface[0x5f] = r.chance(15) ? 1 : 0;
    g_victimThere = !r.chance(12), g_surfaceThere = !r.chance(15);
    g_point = near(1);
    g_centreKind = int(r.next() % 4), g_surfaceKind = int(r.next() % 4);
    for (int v = 0; v < 2; ++v) g_centre[v] = r.mat(1), g_surfaceMatrix[v] = r.mat(2);
    Put<uint32_t>(g_comp, 0x58, kVictim);
    Put<uint32_t>(g_comp, 0x5c, r.chance(55) ? kSurface : 0);
    Put<uint32_t>(g_comp, 0x194, r.chance(75) ? kCentreName : 0);
    Put<uint32_t>(g_comp, 0x198, r.chance(70) ? kSurfaceName : 0);
    Put(g_comp, 0x64, matNear(2));
    Put(g_comp, 0x170, r.vec(1));
    Put(g_comp, 0x1bc, timer(0.175f)), Put(g_comp, 0x1b8, timer(0.25f));
    const float dt = r.chance(8) ? 0.0f : r.chance(3) ? r.wild() : r.uni(-0.004f, 0.05f);

    // The victim's model has hints only when he has an object of kind 0 (0x16cdc90 reads them from it).
    const bool victimObject = g_victimSlot && g_victim[0x5f] == 0;
    const int32_t hints = int32_t(r.next() % 17);
    Put<int32_t>(g_comp, 0x3100, hints);
    Vec3 hintPlace[kMaxHints];
    for (int h = 0; h < kMaxHints; ++h) {
      uint8_t* e = g_comp + kHints + 0x20 * h;
      const int kind = victimObject ? int(r.next() % 4) : 0;
      Put<uint32_t>(e, 0, kHintName + uint32_t(h));
      Put<uint64_t>(e, 8, 0), Put<uint64_t>(e, 0x10, 0);
      e[0x1c] = kind & 1, e[0x1d] = (kind & 2) != 0;
      for (int v = 0; v < 2; ++v) {
        g_hint[h][v] = r.mat(1);
        const Vec3 p = r.vec(1.5f);
        g_hint[h][v].r[3] = {r.chance(2) ? r.wild() : p.x, p.y, r.chance(2) ? r.wild() : p.z, 1.0f};
      }
      hintPlace[h] = Place(Mul(g_hint[h][(kind & 2) ? 1 : 0], victimMatrix));
    }
    for (int j = 0; j < kJoints; ++j) {
      uint8_t* e = g_comp + kJointsAt + 0xd8 * j;
      uint8_t* q = g_comp + kQueries + 0x58 * j;
      Put(e, 0x04, Norm(r.vec(1)));
      Put(e, 0x1c, r.vec(1.5f));
      Put(e, 0x28, r.chance(4) ? Vec3{} : r.vec(1.5f));
      Put<uint64_t>(e, 0x38, 0);
      q[0x4c] = uint8_t(r.next() % 4);
      // A hint this joint has, or (rarely) one that does not know of it.
      if (r.chance(20)) {
        uint8_t* hint = g_comp + kHints + 0x20 * (r.next() % kMaxHints);
        if (Get<uint64_t>(hint, 8) != 0) continue;
        if (!r.chance(5)) Put(hint, 8, static_cast<void*>(e)), Put(hint, 0x10, static_cast<void*>(q));
        Put(e, 0x38, static_cast<void*>(hint));
      }
    }

    // The port's component: the same values, the pointers its own.
    mine.surfaceFrame = Get<Mat4>(g_comp, 0x64), mine.frame = Get<Mat4>(g_comp, 0xa4), mine.actor = Get<Mat4>(g_comp, 0xe4);
    mine.direction = Get<Vec3>(g_comp, 0x164), mine.localDirection = Get<Vec3>(g_comp, 0x170);
    mine.follow = Get<float>(g_comp, 0x1b8), mine.retry = Get<float>(g_comp, 0x1bc);
    mine.flags = g_comp[0x2cc4], mine.flags2 = g_comp[0x2cc5];
    mine.hintCount = hints;
    std::memcpy(mine.queries, g_comp + kQueries, sizeof mine.queries);
    std::memcpy(mine.joints, g_comp + kJointsAt, sizeof mine.joints);
    std::memcpy(mine.hints, g_comp + kHints, sizeof mine.hints);
    const auto jointIndex = [&](const void* p) { return p ? int((static_cast<const uint8_t*>(p) - (g_comp + kJointsAt)) / 0xd8) : -1; };
    const auto hintIndex = [&](const void* p) { return p ? int((static_cast<const uint8_t*>(p) - (g_comp + kHints)) / 0x20) : -1; };
    for (Hint& h : mine.hints) {
      const int j = jointIndex(h.at);
      h.at = j < 0 ? nullptr : &mine.joints[j], h.query = j < 0 ? nullptr : &mine.queries[j];
    }
    for (Joint& j : mine.joints) j.hint = j.hint ? &mine.hints[hintIndex(j.hint)] : nullptr;

    FollowIn in;
    in.actor = g_ownSlot ? ownMatrix : kIdentity;
    Vec3 centre = g_point;
    if (victimObject && Get<uint32_t>(g_comp, 0x194) != 0 && g_centreKind != 0) centre = Place(Mul(g_centre[(g_centreKind & 1) ? 0 : 1], victimMatrix));
    in.victim = g_victimThere ? &centre : nullptr;
    Mat4 surface = kIdentity;
    if (g_surfaceSlot) {
      surface = surfaceObject;
      if (g_surface[0x5f] == 0 && Get<uint32_t>(g_comp, 0x198) != 0 && g_surfaceKind != 0) surface = Mul(g_surfaceMatrix[(g_surfaceKind & 1) ? 0 : 1], surfaceObject);
    }
    in.surface = Get<uint32_t>(g_comp, 0x5c) != 0 && g_surfaceThere ? &surface : nullptr;
    in.hints = hintPlace;
    int hinted = 0;
    for (const Joint& j : mine.joints) hinted += j.hint != nullptr;
    const float follow = mine.follow;
    Follow(mine, dt, in);
    o_follow(g_comp, dt);

    const uint64_t c = uint64_t(i);
    k.eq_bytes(Bytes(mine.surfaceFrame), {g_comp + 0x64, 64}, "0x16cbd70 surface frame +0x64", c);
    k.eq_bytes(Bytes(mine.frame), {g_comp + 0xa4, 64}, "0x16cbd70 frame +0xa4", c);
    k.eq_bytes(Bytes(mine.actor), {g_comp + 0xe4, 64}, "0x16cbd70 actor's matrix +0xe4", c);
    k.eq_bytes(Bytes(mine.direction), {g_comp + 0x164, 12}, "0x16cbd70 direction", c);
    k.eq_bytes(Bytes(mine.follow), {g_comp + 0x1b8, 4}, "0x16cbd70 follow timer", c);
    k.eq_bytes(Bytes(mine.retry), {g_comp + 0x1bc, 4}, "0x16cbd70 retry timer", c);
    k.eq_u32(mine.flags, g_comp[0x2cc4], "0x16cbd70 flags", c);
    k.eq_u32(mine.flags2, g_comp[0x2cc5], "0x16cbd70 flags +0x2cc5", c);
    k.eq_bytes(Bytes(mine.queries), {g_comp + kQueries, sizeof mine.queries}, "0x16cbd70 queries", c);
    for (int j = 0; j < kJoints; ++j) {
      Joint a = mine.joints[j], b = Get<Joint>(g_comp, kJointsAt + 0xd8 * size_t(j));
      const int ha = a.hint ? int(a.hint - mine.hints) : -1, hb = hintIndex(b.hint);
      a.hint = b.hint = nullptr;
      k.eq_bytes(Bytes(a), Bytes(b), "0x16cbd70 joint", c);
      k.eq_u32(uint32_t(ha), uint32_t(hb), "0x16cbd70 joint's hint", c);
    }
    for (int h = 0; h < kMaxHints; ++h) {
      Hint a = mine.hints[h], b = Get<Hint>(g_comp, kHints + 0x20 * size_t(h));
      const int ja = a.at ? int(a.at - mine.joints) : -1, qa = a.query ? int(a.query - mine.queries) : -1;
      const int jb = jointIndex(b.at), qb = b.query ? int((reinterpret_cast<const uint8_t*>(b.query) - (g_comp + kQueries)) / 0x58) : -1;
      a.at = b.at = nullptr, a.query = b.query = nullptr;
      k.eq_bytes(Bytes(a), Bytes(b), "0x16cbd70 hint", c);
      k.eq_u32(uint32_t(ja), uint32_t(jb), "0x16cbd70 hint's joint", c);
      k.eq_u32(uint32_t(qa), uint32_t(qb), "0x16cbd70 hint's query", c);
      given += ja >= 0;
    }
    const bool moved = in.victim && (follow > dt || !(dt >= 0.0f));
    toVictim += moved, onSurface += in.surface != nullptr, both += moved && in.surface;
    takenBack += moved ? uint64_t(hinted) : 0;
  }
  std::fprintf(stderr, "0x16cbd70: %d updates, %llu with the frame to the victim, %llu on a surface entity, %llu both, %llu hints on a joint afterwards, %llu hinted joints before a move\n",
               n, (unsigned long long)toVictim, (unsigned long long)onSurface, (unsigned long long)both, (unsigned long long)given, (unsigned long long)takenBack);
  return k.report();
}
