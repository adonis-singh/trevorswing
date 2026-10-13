// Oracle test of WebBlanket::AsyncIssueCollision 0x16cb860 (msm2::blanket::IssueCollision): the original with the handle lookup 0x28a8970 (no attacker, so
// the filter's attacker and victim entries are not set), the filter's constructor, mask and destructor (0x2bcdee0, 0x2bce250, 0x2bd6b90) and the two issue
// calls 0x2c006d0 (a ray) and 0x2c00900 (a sphere's sweep) patched to stubs that record the sweep. Random components: new and set up, the reissue timer
// running or run out, timed and asked queries, tries 0 .. 2, hinted joints, radius 0 and more. Compares the sweeps (query, from, to, radius, in order),
// the queries, the timer, the flags and the centre query's handle bit for bit.
// Needs the game files. Usage: webline_blanket_issue_oracle <recordings> <test set> [cases] [mutant]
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
  uint64_t s = 0x626c616e6b657433ull;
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

struct Sweep {
  Vec3 from, to;
  float radius;
  uint32_t handle;
};
alignas(32) uint8_t g_comp[0x3108];
std::vector<Sweep> g_theirs, g_mine;
uint32_t g_handle;
Hint g_hint;

MSABI void* s_noEntity(const uint32_t*) { return nullptr; }
MSABI void s_nothing() {}
MSABI uint32_t* s_ray(void*, uint32_t* out, void*, const Vec3* from, const Vec3* to) {
  g_theirs.push_back({*from, *to, 0.0f, *out = ++g_handle});
  return out;
}
MSABI uint32_t* s_sweep(void*, uint32_t* out, void*, const Vec3* from, const Vec3* to, float radius) {
  g_theirs.push_back({*from, *to, radius, *out = ++g_handle});
  return out;
}

std::span<const uint8_t> Bytes(const auto& v) { return {reinterpret_cast<const uint8_t*>(&v), sizeof v}; }

struct Stub : Env {
  uint32_t handle = 0;
  bool entity(uint32_t, Mat4*) override { std::abort(); }
  bool joint(uint32_t, int32_t, Mat4*) override { std::abort(); }
  uint32_t sweep(int, const Vec3& from, const Vec3& to, float radius) override {
    g_mine.push_back({from, to, radius, ++handle});
    return handle;
  }
  std::span<const Hit> hits(int) override { std::abort(); }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  const int mutant = argc > 4 ? std::atoi(argv[4]) : 0;  // a hand mutant of the port's input (1 .. 3), which the run must catch
  ts::Checker k{"webline_blanket_issue_oracle"};
  Rng r;
  o.exe.patch_jump(0x28a8970, (const void*)&s_noEntity);
  o.exe.patch_jump(0x2bcdee0, (const void*)&s_nothing);
  o.exe.patch_jump(0x2bce250, (const void*)&s_nothing);
  o.exe.patch_jump(0x2bd6b90, (const void*)&s_nothing);
  o.exe.patch_jump(0x2c006d0, (const void*)&s_ray);
  o.exe.patch_jump(0x2c00900, (const void*)&s_sweep);
  auto o_issue = o.fn<MSABI void (*)(uint8_t*, float)>(0x16cb860);

  uint64_t sweeps = 0, everything = 0, timed = 0;
  static Blanket mine;
  for (int i = 0; i < n; ++i) {
    std::memset(g_comp, 0, sizeof g_comp);
    Put(g_comp, 0xa4 + 0x30, r.vec(20));
    Put(g_comp, 0x164, Norm(r.vec(1)));
    Put<float>(g_comp, 0x1b4, r.chance(50) ? 0.0f : r.uni(0, 0.25f));
    Put<float>(g_comp, 0x1c0, r.uni(1, 6));
    Put<float>(g_comp, 0x1cc, r.chance(30) ? 0.0f : r.uni(0, 0.4f));
    Put<float>(g_comp, 0x1d0, r.chance(20) ? 0.0f : r.chance(50) ? 1.0f : 0.15f);
    g_comp[0x2cc4] = uint8_t((r.chance(10) ? 1 : 0) | (r.chance(50) ? 2 : 0) | (r.chance(20) ? 4 : 0) | (r.chance(30) ? 0x10 : 0) | (r.chance(50) ? 0x28 : 0));
    for (int at = 0; at < kJoints; ++at) {
      Joint j{};
      Query q{};
      j.ray = Norm(r.vec(1)), j.ideal = r.vec(20), j.hint = r.chance(25) ? &g_hint : nullptr;
      q.length = r.uni(0, 6), q.tries = uint8_t(r.next() % 3), q.timer = r.chance(30) ? r.uni(-0.05f, 0.2f) : 0.0f;
      q.flags = uint8_t((r.chance(30) ? kIssued : 0) | (r.chance(40) ? kAsked : 0) | (r.chance(40) ? kHit : 0));
      q.handle = uint32_t(r.next());
      Put(g_comp, 0x1e8 + 0x58 * at, q), Put(g_comp, 0xe48 + 0xd8 * at, j);
    }
    Put<uint32_t>(g_comp, 0x2ca8, uint32_t(r.next()));

    mine = {};
    mine.frame.r[3] = {Get<float>(g_comp, 0xd4), Get<float>(g_comp, 0xd8), Get<float>(g_comp, 0xdc), 0.0f};
    mine.direction = Get<Vec3>(g_comp, 0x164), mine.reissue = Get<float>(g_comp, 0x1b4), mine.maxLineCheck = Get<float>(g_comp, 0x1c0);
    mine.radius = Get<float>(g_comp, 0x1cc), mine.lead = Get<float>(g_comp, 0x1d0), mine.flags = g_comp[0x2cc4];
    mine.centreQuery = Get<uint32_t>(g_comp, 0x2ca8);
    std::memcpy(mine.queries, g_comp + 0x1e8, sizeof mine.queries), std::memcpy(mine.joints, g_comp + 0xe48, sizeof mine.joints);
    const float dt = r.chance(10) ? 0.0f : r.uni(0.004f, 0.05f);
    if (mutant == 1) mine.lead = float(sf(mine.lead) * 0.5f);                            // every first ray starts at half the lead
    if (mutant == 2) for (Query& q : mine.queries) q.tries = 0;                          // no later ray starts at its ideal place
    if (mutant == 3) mine.reissue = mine.reissue > 0.0f ? 0.0f : mine.reissue;           // the reissue timer run out
    g_theirs.clear(), g_mine.clear(), g_handle = 0;
    Stub env;
    IssueCollision(mine, dt, env);
    o_issue(g_comp, dt);

    const uint64_t at = uint64_t(i);
    k.eq_u32(uint32_t(g_mine.size()), uint32_t(g_theirs.size()), "0x16cb860 sweeps", at);
    if (g_mine.size() == g_theirs.size() && !g_mine.empty())
      k.eq_bytes({reinterpret_cast<const uint8_t*>(g_mine.data()), g_mine.size() * sizeof(Sweep)}, {reinterpret_cast<const uint8_t*>(g_theirs.data()), g_theirs.size() * sizeof(Sweep)},
                 "0x16cb860 sweep ends and radii", at);
    k.eq_bytes(Bytes(mine.queries), {g_comp + 0x1e8, sizeof mine.queries}, "0x16cb860 queries", at);
    k.eq_bytes(Bytes(mine.reissue), {g_comp + 0x1b4, 4}, "0x16cb860 reissue timer", at);
    k.eq_u32(mine.flags, g_comp[0x2cc4], "0x16cb860 flags", at);
    k.eq_u32(mine.centreQuery, Get<uint32_t>(g_comp, 0x2ca8), "0x16cb860 centre query", at);
    sweeps += g_theirs.size(), everything += g_theirs.size() == kJoints + 1;
    for (const Query& q : mine.queries) timed += q.timer > 0.0f;
  }
  std::fprintf(stderr, "0x16cb860: %d issues, %llu sweeps, %llu of every joint and the centre, %llu timers left running\n", n, (unsigned long long)sweeps,
               (unsigned long long)everything, (unsigned long long)timed);
  return k.report();
}
