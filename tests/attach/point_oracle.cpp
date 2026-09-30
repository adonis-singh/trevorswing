// Oracle test for the attach point read 0xf475b0 (port/attach/point.cpp): the original machine code from
// Spider-Man2.exe (mapped at 0x140000000) and the port run on the same hunter states and hero positions.
// States: every recorded UpdateInputState result (sph_input post, S+0xf960..) of the test set sessions with a
// selected record, then mutated copies of each (random point, normal incl. near-horizontal faces, anchor mode,
// lift, stick, W, setting 0x5b, hero position). Pending line tests are cleared, so SelectBest is not reached.
// Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>

#include "../math/pe.h"
#include "msm2/attach_point.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::attach;

#define MSABI __attribute__((ms_abi))

namespace {

constexpr size_t kSt = 0xf960;
pe::Image g_exe;

alignas(16) uint8_t g_teb[0x2000];
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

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
  Vec3 unit() {
    for (;;) {
      Vec3 v{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
      float l = v.x * v.x + v.y * v.y + v.z * v.z;
      if (l > 0.01f && l <= 1.0f) {
        l = 1.0f / __builtin_sqrtf(l);
        return {v.x * l, v.y * l, v.z * l};
      }
    }
  }
};

struct NoLines final : LineTestService {
  uint32_t issue(const float*, const float*) override { std::abort(); }
  bool hit(uint32_t) const override { std::abort(); }
};

using Orig = MSABI bool (*)(Hunter*, const float*, float*, float*, float*, uint32_t*);

struct Stats {
  uint64_t cases = 0, taken = 0, flat = 0, stick = 0, anchored = 0;
};

void check(Hunter& h, const Vec3& H, ts::Checker& k, uint64_t frame, Stats& st) {
  static auto a = std::make_unique<Hunter>();
  *a = h;
  float op[3] = {}, oa[3] = {}, on[3] = {};
  uint32_t oid = 0;
  const float Hf[3] = {H.x, H.y, H.z};
  bool ro = ((Orig)g_exe.va(0xf475b0))(a.get(), Hf, op, oa, on, &oid);
  NoLines lines;
  AttachPoint p{};
  bool rp = get_attach_point(h, H, lines, &p);
  st.cases++;
  st.taken += rp;
  st.flat += std::fabs(h.selected.n[1]) > 0.85f;
  st.stick += h.stickMag > 0.0001f;
  st.anchored += h.selected.anchorMode != 0;
  k.eq_u32(rp, ro, "result", frame);
  if (!h.selected.clear) return;
  k.eq_bytes({(const uint8_t*)&p.point, 12}, {(const uint8_t*)op, 12}, "point", frame);
  k.eq_bytes({(const uint8_t*)&p.pivot, 12}, {(const uint8_t*)oa, 12}, "pivot", frame);
  k.eq_bytes({(const uint8_t*)&p.normal, 12}, {(const uint8_t*)on, 12}, "normal", frame);
  k.eq_u32(p.volId, oid, "volume id", frame);
  k.eq_bytes({(const uint8_t*)&h, sizeof(Hunter)}, {(const uint8_t*)a.get(), sizeof(Hunter)}, "hunter", frame);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings dir> <testset file>\n", argv[0]);
    return 2;
  }
  g_exe = pe::map(std::string(getenv("HOME")) + "/Games/MSM2/Spider-Man2.exe");
  pe::bind_imports(g_exe, [](const std::string&, const std::string&) -> uint64_t { return 0; });
  thread_setup();
  auto h = std::make_unique<Hunter>();
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::string s = dir.substr(dir.rfind('/') + 1);
    ts::Checker k{s + " oracle attach point"};
    Stats rs, ms;
    Rng rng(std::hash<std::string>{}(s));
    for (auto& c : rec.calls("sph_input")) {
      std::memset(h.get(), 0, sizeof(Hunter));
      auto d = c.post_dump("st");
      std::memcpy(reinterpret_cast<uint8_t*>(h.get()) + kSt, d.data(), d.size());
      h->pending = 0;
      const Vec3 H{h->hero[3][0], h->hero[3][1], h->hero[3][2]};
      if (h->selected.clear) check(*h, H, k, c.frame, rs);
      for (int v = 0; v < 8; v++) {
        std::memcpy(reinterpret_cast<uint8_t*>(h.get()) + kSt, d.data(), d.size());
        h->pending = 0;
        QueueRecord& q = h->selected;
        q.clear = rng.next() % 16 != 0;
        q.reject = rng.next() % 8 == 0;
        q.anchorMode = rng.next() & 1;
        Vec3 Hm{H.x + rng.uni(-40, 40), H.y + rng.uni(-20, 20), H.z + rng.uni(-40, 40)};
        if (v & 1) Hm = {q.p[0] + rng.uni(-0.01f, 0.01f), H.y, q.p[2] + rng.uni(-0.01f, 0.01f)};
        for (int i = 0; i < 3; i++) {
          q.p[i] = H.x * (i == 0) + H.y * (i == 1) + H.z * (i == 2) + rng.uni(-50, 50);
          q.anchor[i] = q.p[i] + rng.uni(-3, 3);
        }
        Vec3 n = rng.unit();
        if (v & 2) n = {n.x * 0.1f, n.y > 0 ? 0.99f : -0.99f, n.z * 0.1f};
        if (v == 6) n = {0, 1, 0};
        q.n[0] = n.x, q.n[1] = n.y, q.n[2] = n.z;
        q.lift = rng.uni(0, 2);
        q.volId = uint32_t(rng.next());
        if (v & 4) {
          h->stickMag = rng.uni(0, 1);
          Vec3 st = rng.unit();
          h->stick = {st.x, 0, st.z};
          if (v == 5) h->stick = h->velDirH;
        } else if (v == 0) {
          h->stickMag = 0.0f;
        }
        h->W = rng.uni(0, 1);
        h->setting5b = rng.uni(0, 1);
        if (v == 7) h->ideal = {0, 0, 0};
        check(*h, Hm, k, c.frame, ms);
      }
    }
    std::printf("%s oracle attach point: recorded %llu (%llu taken, %llu flat, %llu stick, %llu anchored), "
                "mutated %llu (%llu taken, %llu flat, %llu stick, %llu anchored)\n",
                s.c_str(), (unsigned long long)rs.cases, (unsigned long long)rs.taken, (unsigned long long)rs.flat,
                (unsigned long long)rs.stick, (unsigned long long)rs.anchored, (unsigned long long)ms.cases,
                (unsigned long long)ms.taken, (unsigned long long)ms.flat, (unsigned long long)ms.stick,
                (unsigned long long)ms.anchored);
    rc |= k.report();
  }
  return rc;
}
