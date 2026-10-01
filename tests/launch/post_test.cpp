// Differential test of the perch post filter 0x10c1fe0 with the default ranking 0x10c2440 (0x10c45c0,
// 0x10c4db0, 0x10c47d0). Each recorded call is replayed from targeting +0x68..+0xdcc (current target,
// ranked pointers, records, count), the builder flag, the view, the standing ledge and the hero transform
// at entry. Its world queries (ledge snap 0x1457b40 with the LedgeRef it leaves, standing ledge test
// 0xfa9840, sphere test 0x1464c50) come from the hooks at its call sites in call order; the port must ask them for the same records with the
// same arguments. The records and count are compared after the call, except the bytes the record copy
// 0x10be9d0 leaves as stack contents in a moved record.
#include <cstdio>
#include <cstring>
#include <vector>

#include "msm2/launch_gather.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

namespace {

[[noreturn]] void fail(uint64_t frame, const char* what) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

const ts::Dump& raw(const ts::Call& c, int phase, const char* label) {
  for (auto& d : c.hook->dumps)
    if (d.phase == phase && d.label == label)
      for (auto& x : (phase ? c.post : c.pre)->dumps)
        if (x.id == d.id) return x;
  fail(c.frame, "dump not in spec");
}

const ts::CallRecord* g_base;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return c.post - g_base; }

std::vector<const ts::Call*> inside(const std::vector<ts::Call>& v, const ts::Call& outer) {
  std::vector<const ts::Call*> r;
  for (auto& c : v)
    if (c.pre->tid == outer.pre->tid && pre_ix(c) > pre_ix(outer) && pre_ix(c) < post_ix(outer)) r.push_back(&c);
  return r;
}

constexpr size_t kRecOff = offsetof(PerchTargeting, Target);
constexpr size_t kRecBytes = offsetof(PerchTargeting, Count) + 4 - kRecOff;  // 0xd64

// Record bytes the record copy 0x10be9d0 does not write (see InsertRanked).
bool copyGap(size_t o) {
  return (o >= 0x59 && o < 0x80) || (o >= 0x99 && o < 0x9c) || (o >= 0xb9 && o < 0xbc) || o >= 0x12a;
}

void eq64(ts::Checker& chk, uint64_t got, uint64_t want, const char* what, uint64_t f) {
  chk.eq_u32(uint32_t(got), uint32_t(want), what, f);
  chk.eq_u32(uint32_t(got >> 32), uint32_t(want >> 32), what, f);
}

struct Replay final : PostQueries {
  uint64_t frame, recs;  // recs: game address of targeting +0x1e8
  ts::Checker* chk;
  const PerchRecord* base;
  std::vector<const ts::Call*> snap, on, sph;
  size_t nSnap = 0, nOn = 0, nSph = 0;
  ledge::Entry stand{};
  bool standOk = false;
  bool heroOk = false;
  Vec3 heroScale{};
  float heroRadius = 0.0f;
  bool exitOk = false;
  float exitSphere = 0.0f;
  size_t nRace = 0;

  uint64_t ledgeAddr(const PerchRecord& r) const {
    return recs + uint64_t(&r - base) * sizeof(PerchRecord) + offsetof(PerchRecord, LedgeData);
  }
  const ts::Call* pop(std::vector<const ts::Call*>& v, size_t& n, const char* what) {
    if (n == v.size()) fail(frame, what);
    return v[n++];
  }
  bool LedgeSnap(PerchRecord& r) override {
    const ts::Call* c = pop(snap, nSnap, "ledge snap not recorded");
    eq64(*chk, c->pre_regs().rcx, ledgeAddr(r), "ledge snap record", frame);
    chk->eq_f32(c->pre_regs().xmm_f(1), FloatFromBits(0x3f28f5c3), "ledge snap distance", frame);
    auto e = c->post_dump("e");
    std::memcpy(reinterpret_cast<uint8_t*>(&r) + offsetof(PerchRecord, LedgeData), e.data(), sizeof(ledge::Entry));
    return (c->post_regs().rax & 0xff) != 0;
  }
  ledge::Entry StandingLedge() override {
    if (!standOk) fail(frame, "standing ledge unreadable");
    return stand;
  }
  bool OnLedge(const PerchRecord& r, uint64_t handle) override {
    const ts::Call* c = pop(on, nOn, "standing ledge test not recorded");
    eq64(*chk, c->pre_regs().rcx, ledgeAddr(r), "standing ledge test record", frame);
    eq64(*chk, c->pre_regs().r8, handle, "standing ledge test handle", frame);
    eq64(*chk, ts::at<uint64_t>(c->pre_dump("m"), 0), 0x81, "standing ledge test mask", frame);
    chk->eq_f32(c->pre_regs().xmm_f(3), 4.0f, "standing ledge test range", frame);
    return (c->post_regs().rax & 0xff) != 0;
  }
  bool HeroBounds(Vec3* scale, float* radius) override {
    *scale = heroScale, *radius = heroRadius;
    return heroOk;
  }
  bool SphereOk(const Vec3& p, float r) override {
    const ts::Call* c = pop(sph, nSph, "sphere test not recorded");
    auto s = c->pre_dump("s");
    chk->eq_f32(ts::at<float>(s, 0), p.x, "sphere x", frame);
    chk->eq_f32(ts::at<float>(s, 4), p.y, "sphere y", frame);
    chk->eq_f32(ts::at<float>(s, 8), p.z, "sphere z", frame);
    // The game re-reads the hero bound for every record while another thread may rewrite it: a radius from
    // the bound at exit instead of at entry is that race.
    const uint32_t want = ts::at<uint32_t>(s, 12);
    if (exitOk && want != __builtin_bit_cast(uint32_t, r) && want == __builtin_bit_cast(uint32_t, exitSphere))
      nRace++;
    else chk->eq_f32(ts::at<float>(s, 12), r, "sphere radius", frame);
    return (c->post_regs().rax & 0xff) != 0;
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("pf_post")) {
      std::printf("%s: no post filter hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_post " + dir};
    auto snaps = rec.calls("pf_snap"), ons = rec.calls("pf_on"), sphs = rec.calls("pf_sph");
    bool exitHero = false;
    for (auto& d : rec.hook_by_name("pf_post")->dumps) exitHero |= d.phase == 1 && d.label == "hero";
    size_t nCall = 0, nEmpty = 0, nAlt = 0, nGround = 0, nSnapped = 0, nOnLedge = 0, nBlocked = 0, nMoved = 0;
    size_t nRecords = 0, nRace = 0;
    for (auto& c : rec.calls("pf_post")) {
      const ts::Dump& pre = raw(c, 0, "rec");
      if (!pre.ok || pre.data.size() != kRecBytes) fail(c.frame, "targeting dump");
      const uint64_t tAddr = pre.addr - kRecOff;
      PerchTargeting t;
      std::memset(&t, 0, sizeof t);
      std::memcpy((uint8_t*)&t + kRecOff, pre.data.data(), kRecBytes);
      t.AltBuilder = ts::at<uint8_t>(c.pre_dump("alt"), 0);
      const uint64_t recs = tAddr + offsetof(PerchTargeting, Records);
      PerchRecord* gameRanked[10];
      std::memcpy(gameRanked, t.Ranked, sizeof gameRanked);
      if (t.Count > 10) fail(c.frame, "count");
      if (t.AltBuilder)
        for (uint32_t i = 0; i < t.Count; i++) {
          uint64_t p = uint64_t(t.Ranked[i]);
          if (p < recs || (p - recs) % sizeof(PerchRecord) || (p - recs) / sizeof(PerchRecord) >= t.Count)
            fail(c.frame, "ranked pointer outside the records");
          t.Ranked[i] = &t.Records[(p - recs) / sizeof(PerchRecord)];
        }
      TargetingView v;
      std::memcpy(&v, c.pre_dump("view").data(), sizeof v);

      Replay q;
      q.frame = c.frame, q.recs = recs, q.chk = &chk, q.base = t.Records;
      q.snap = inside(snaps, c), q.on = inside(ons, c), q.sph = inside(sphs, c);
      const ts::Dump& st = raw(c, 0, "stand");
      if (st.ok) std::memcpy(&q.stand, st.data.data(), sizeof q.stand), q.standOk = true;
      const ts::Dump& hero = raw(c, 0, "hero");
      if (hero.ok) {
        q.heroOk = true;
        q.heroRadius = ts::at<float>(hero.data, 0x4c);
        q.heroScale = {ts::at<float>(hero.data, 0x70), ts::at<float>(hero.data, 0x74), ts::at<float>(hero.data, 0x78)};
      }
      if (exitHero) {
        const ts::Dump& h = raw(c, 1, "hero");
        if (h.ok) {
          q.exitOk = true;
          q.exitSphere = fmax_sse(fmax_sse(fabs_bits(ts::at<float>(h.data, 0x78)), fabs_bits(ts::at<float>(h.data, 0x74))),
                                  fabs_bits(ts::at<float>(h.data, 0x70))) * ts::at<float>(h.data, 0x4c);
        }
      }
      uint32_t ids[10];
      for (uint32_t i = 0; i < 10; i++) ids[i] = t.Records[i].Id;

      PostFilter(t, v, q);
      if (q.nSnap != q.snap.size() || q.nOn != q.on.size() || q.nSph != q.sph.size())
        fail(c.frame, "recorded post filter queries left over");

      std::memcpy(t.Ranked, gameRanked, sizeof gameRanked);
      auto want = c.post_dump("rec");
      if (want.size() != kRecBytes) fail(c.frame, "short post dump");
      const uint8_t* got = (const uint8_t*)&t + kRecOff;
      for (size_t o = 0; o < kRecBytes; o++) {
        const size_t a = o + kRecOff;
        const bool inRecords = a >= offsetof(PerchTargeting, Records) && a < offsetof(PerchTargeting, Count);
        if (inRecords && copyGap((a - offsetof(PerchTargeting, Records)) % sizeof(PerchRecord))) continue;
        char what[48];
        std::snprintf(what, sizeof what, "targeting +0x%zx", a);
        chk.eq_u32(got[o], want[o], what, c.frame);
      }
      for (uint32_t i = 0; i < t.Count; i++) nMoved += ids[i] != t.Records[i].Id;
      nCall++, nEmpty += t.Count == 0, nAlt += t.Count && t.AltBuilder, nGround += t.Count && v.Ground1e6;
      nRecords += t.Count;
      for (auto* s : q.snap) nSnapped += (s->post_regs().rax & 0xff) != 0;
      for (auto* s : q.on) nOnLedge += (s->post_regs().rax & 0xff) != 0;
      for (auto* s : q.sph) nBlocked += (s->post_regs().rax & 0xff) == 0;
      nRace += q.nRace;
    }
    std::printf("%s: %zu post filter calls (%zu empty, %zu alternate builder, %zu on the ground), %zu records, %zu "
                "moved slots; %zu ledge snaps, %zu on the standing ledge, %zu sphere blocked, %zu sphere radii from the "
                "bound at exit (%s)\n",
                dir.c_str(), nCall, nEmpty, nAlt, nGround, nRecords, nMoved, nSnapped, nOnLedge, nBlocked, nRace,
                exitHero ? "dumped" : "not in the spec");
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_post: no post filter calls in the test set\n");
    return 1;
  }
  return rc;
}
