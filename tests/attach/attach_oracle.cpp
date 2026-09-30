// Oracle test: runs the original GatherVolumes (0xf423e0) and GenerateCandidates (0xf43170) from
// Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's ucrtbase.dll from the msm2 prefix)
// and the port on the same Hunter, and compares every output byte. Inputs are the recorded frames and
// mutated copies of them that reach branches the recordings may not (bottom faces, interior volumes,
// Z-face-only, custom anchors, degenerate extents, flipped axes, dive and reversed-stick flags).
// Needs the game files. Sessions: the test set, or ATTACH_SESSIONS=a,b.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <array>
#include <cstring>
#include <map>
#include <memory>

#include "../math/pe.h"
#include "msm2/attach.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::attach;

#define MSABI __attribute__((ms_abi))

namespace {

const char* EXE = "/Games/MSM2/Spider-Man2.exe";
const char* UCRT = "/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll";
constexpr size_t kSt = 0xf960;

pe::Image g_exe, g_ucrt;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

MSABI uint64_t stub_zero() { return 0; }
MSABI void stub_void() {}
thread_local uint8_t t_thread_data[4096];
MSABI void* stub_tlsget(uint32_t) { return t_thread_data; }
MSABI void* w_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* w_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }

// Sphere query result handed to the original GatherVolumes through the patched call at 0xf4249b.
std::vector<const SwingVolume*> g_found;
MSABI int stub_query(void*, const float*, const SwingVolume** out, int cap) {
  int n = int(g_found.size()) < cap ? int(g_found.size()) : cap;
  for (int i = 0; i < n; i++) out[i] = g_found[i];
  return n;
}

// Redirects the call rel32 at `site` to `target` through a trampoline in a page below the image.
void patch_call(uint64_t site, void* target) {
  static uint8_t* page = nullptr;
  static int used = 0;
  if (!page) {
    page = (uint8_t*)mmap((void*)(g_exe.base - 0x10000), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC,
                          MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (page != (uint8_t*)(g_exe.base - 0x10000)) {
      std::perror("trampoline mmap");
      std::abort();
    }
  }
  uint8_t* t = page + used;
  used += 16;
  t[0] = 0x48, t[1] = 0xb8;  // movabs rax, target
  std::memcpy(t + 2, &target, 8);
  t[10] = 0xff, t[11] = 0xe0;  // jmp rax
  uint8_t* s = (uint8_t*)RVA(site);
  if (s[0] != 0xe8) {
    std::fprintf(stderr, "no call at %llx\n", (unsigned long long)site);
    std::abort();
  }
  int32_t rel = int32_t((uint64_t)t - (uint64_t)(s + 5));
  std::memcpy(s + 1, &rel, 4);
}

void load_images() {
  std::string home = getenv("HOME");
  g_ucrt = pe::map(home + UCRT);
  pe::bind_imports(g_ucrt, [](const std::string&, const std::string& n) -> uint64_t {
    if (n == "GetLastError" || n == "__wine_dbg_get_channel_flags" || n == "IsBadStringPtrA")
      return (uint64_t)&stub_zero;
    if (n == "SetLastError") return (uint64_t)&stub_void;
    if (n == "TlsGetValue") return (uint64_t)&stub_tlsget;
    return 0;
  });
  for (uint8_t* q = (uint8_t*)g_ucrt.base; q + 8 < (uint8_t*)(g_ucrt.base + g_ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  g_exe = pe::map(home + EXE);
  pe::bind_imports(g_exe, [](const std::string& dll, const std::string& n) -> uint64_t {
    if (dll == "vcruntime140.dll") {
      if (n == "memset") return (uint64_t)&w_memset;
      if (n == "memcpy" || n == "memmove") return (uint64_t)&w_memmove;
      return 0;
    }
    if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
      auto it = g_ucrt.exports.find(n);
      return it == g_ucrt.exports.end() ? 0 : it->second;
    }
    return 0;
  });
  *(int*)RVA(0xaabb8b0) = 6;  // __isa_available as computed by the game's CRT startup on this machine
  // GatherVolumes: profiler scope enter/leave (0x30838d0 returns false, then 0x2a6e590 / 0x2a6e5e0)
  // and the sphere database query.
  patch_call(0xf4243a, (void*)&stub_zero);
  patch_call(0xf4244a, (void*)&stub_zero);
  patch_call(0xf4249b, (void*)&stub_query);
  patch_call(0xf43039, (void*)&stub_zero);
  patch_call(0xf4307d, (void*)&stub_void);
}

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
};

std::vector<std::string> sessions(const std::string& rec_dir, const std::string& testset_file) {
  const char* env = std::getenv("ATTACH_SESSIONS");
  if (!env) return ts::testset(rec_dir, testset_file);
  std::vector<std::string> out;
  std::string s = env;
  for (size_t p = 0; p <= s.size();) {
    size_t q = s.find(',', p);
    if (q == std::string::npos) q = s.size();
    if (q > p) out.push_back(rec_dir + "/" + s.substr(p, q - p));
    p = q + 1;
  }
  return out;
}

uint8_t* bytes(Hunter& h) { return reinterpret_cast<uint8_t*>(&h); }
std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }
void put(Hunter& h, size_t off, std::span<const uint8_t> d) { std::memcpy(bytes(h) + off, d.data(), d.size()); }

bool inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
}

void compare_gather(ts::Checker& k, Hunter& a, Hunter& b, uint64_t frame, const char* what) {
  std::string w = what;
  k.eq_u32(b.volCount, a.volCount, (w + " volCount").c_str(), frame);
  k.eq_u32(b.noNearVolume, a.noNearVolume, (w + " fbc4").c_str(), frame);
  for (uint32_t i = 0; i < a.volCount && i < 128; i++)
    k.eq_bytes(span_of(&b.vol[i], sizeof(VolumeRecord)), span_of(&a.vol[i], sizeof(VolumeRecord)),
               (w + " vol").c_str(), frame);
  k.eq_bytes(span_of(b.gridCount, 0x58), span_of(a.gridCount, 0x58), (w + " gridCount+planes").c_str(), frame);
  for (int cell = 0; cell < 16; cell++)
    for (uint32_t i = 0; i < a.gridCount[cell] && i < b.gridCount[cell]; i++)
      k.eq_u32(uint32_t(b.grid[cell][i] - b.vol), uint32_t(a.grid[cell][i] - a.vol), (w + " grid").c_str(), frame);
}

void compare_generate(ts::Checker& k, Hunter& a, Hunter& b, uint64_t frame, const char* what) {
  std::string w = what;
  k.eq_u32(b.logCount, a.logCount, (w + " logCount").c_str(), frame);
  for (int i = 0; i < 128; i++)
    k.eq_bytes(span_of(&b.log[i], sizeof(LogRecord)), span_of(&a.log[i], sizeof(LogRecord)), (w + " log").c_str(),
               frame);
  k.eq_bytes(span_of(bytes(b) + kSt, sizeof(Hunter) - kSt), span_of(bytes(a) + kSt, sizeof(Hunter) - kSt),
             (w + " state").c_str(), frame);
}

using Fn = MSABI void (*)(Hunter*);

// Copies a hunter, rebasing grid pointers to the destination's volume records.
void copy_hunter(Hunter& dst, const Hunter& src) {
  dst = src;
  for (int cell = 0; cell < 16; cell++)
    for (uint32_t i = 0; i < dst.gridCount[cell]; i++) dst.grid[cell][i] = dst.vol + (src.grid[cell][i] - src.vol);
}

// Mutations of the recorded sphere query result (applied to copies of the volumes).
void mutate_volumes(std::vector<SwingVolume>& v, int variant, Rng& r) {
  for (size_t i = 0; i < v.size(); i++) {
    SwingVolume& s = v[i];
    s.flags = uint32_t(r.next() & 0x1f);
    s.anchor[0] = r.uni(-1.0f, 1.0f) * s.half[0];
    s.anchor[1] = r.uni(-1.0f, 1.0f) * s.half[1];
    s.anchor[2] = r.uni(-1.0f, 1.0f) * s.half[2];
    s.id = uint32_t(r.next());
    if (variant == 2) {
      switch (r.next() % 6) {
        case 0: s.half[0] = r.uni(0.0f, 0.004f); break;
        case 1: s.half[2] = r.uni(0.0f, 0.004f); break;
        case 2: s.half[1] = r.uni(0.0f, 0.002f); break;
        case 3:
          for (int k = 0; k < 4; k++) s.m[1][k] = -s.m[1][k];
          break;
        case 4:
          for (int k = 0; k < 4; k++) s.m[1][k] *= r.uni(0.5f, 2.0f);
          break;
        default: break;
      }
    }
  }
}

// Mutations of a gathered hunter before GenerateCandidates.
void mutate_hunter(Hunter& h, int variant, Rng& r) {
  for (uint32_t i = 0; i < h.volCount; i++) {
    VolumeRecord& v = h.vol[i];
    const int mode = variant == 6 ? int(r.next() % 5) + 1 : variant;
    switch (mode) {
      case 1: v.onlyFace1 = 0, v.bottomFace = 1; break;
      case 2: v.onlyFace1 = 0, v.bottomFace = 1, v.sixFaces = 1; break;
      case 3: v.onlyFace1 = 1, v.bottomFace = 0, v.sixFaces = 0; break;
      case 4:
        v.anchorMode = 1;
        for (int k = 0; k < 3; k++)
          v.anchor[k] = v.m[3][k] + v.m[1][k] * v.half[1] * r.uni(-1.2f, 1.2f) + v.m[0][k] * v.half[0] * r.uni(-1, 1);
        break;
      default: break;
    }
  }
  if (variant == 5 || variant == 6) {
    h.dive = r.next() & 1;
    h.stickReversed = r.next() & 1;
    h.flagC6 = r.next() & 1;
    h.fastFall = r.next() & 1;
  }
  if (variant == 6) {
    h.hero[3][1] += r.uni(-8.0f, 8.0f);
    h.vel.y = r.uni(-60.0f, 30.0f);
    h.heightAboveFloor = r.uni(0.0f, 40.0f);
    h.floorY = h.hero[3][1] - h.heightAboveFloor;
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings dir> <testset file>\n", argv[0]);
    return 2;
  }
  load_images();
  thread_setup();
  const Fn orig_gather = (Fn)RVA(0xf423e0), orig_generate = (Fn)RVA(0xf43170);
  auto a = std::make_unique<Hunter>(), b = std::make_unique<Hunter>(), base = std::make_unique<Hunter>(),
       gathered = std::make_unique<Hunter>();
  int rc = 0;
  for (auto& dir : sessions(argv[1], argv[2])) {
    ts::Recording rec = ts::Recording::load(dir);
    std::string s = dir.substr(dir.rfind('/') + 1);
    ts::Checker gk{s + " oracle gather"}, ck{s + " oracle generate"};
    std::map<std::string, std::array<uint64_t, 5>> stats;
    auto gathers = rec.calls("sph_gather");
    auto queries = rec.calls("sph_query");
    auto gens = rec.calls("sph_generate");
    size_t qi = 0, gi = 0;
    SwingPointParameters cfg;
    for (auto& g : gathers) {
      // Recorded query result and the globals block GenerateCandidates reads.
      while (qi < queries.size() && queries[qi].pre < g.pre) qi++;
      while (gi < gens.size() && gens[gi].pre < g.post) gi++;
      if (qi == queries.size() || !inside(queries[qi], g) || gi == gens.size()) continue;
      const ts::Call& qc = queries[qi];
      const int count = int(int32_t(qc.pre_regs().rax));
      if (count > 640) continue;
      std::memcpy((void*)RVA(0x99c9760), gens[gi].pre_dump("g").data(), 0x40);
      std::vector<SwingVolume> vols(count);
      std::vector<bool> present(count);
      for (int i = 0; i < count; i++) {
        present[i] = ts::at<uint64_t>(qc.pre_dump("ptr"), i * 8) != 0;
        if (!present[i]) continue;
        char label[8];
        std::snprintf(label, sizeof label, "v%03d", i);
        std::memcpy(&vols[i], qc.pre_dump(label).data(), sizeof(SwingVolume));
      }
      std::memcpy(&cfg, g.pre_dump("cfg").data(), sizeof cfg);
      Rng r(g.frame * 131 + 7);

      for (int gv = 0; gv < 3; gv++) {
        std::vector<SwingVolume> vv = vols;
        if (gv) mutate_volumes(vv, gv, r);
        g_found.clear();
        for (int i = 0; i < count; i++) g_found.push_back(present[i] ? &vv[i] : nullptr);
        *base = Hunter{};
        put(*base, kSt, g.pre_dump("st"));
        base->cfg = &cfg;
        if (gv == 2) base->minDy = r.uni(-40.0f, 5.0f);
        *a = *base, *b = *base;
        orig_gather(a.get());
        gather_volumes(*b, g_found.data(), int(g_found.size()));
        static const char* gnames[3] = {"recorded", "flags+anchor", "extents+axes"};
        compare_gather(gk, *a, *b, g.frame, gnames[gv]);
        if (a->disabled) continue;

        // GenerateCandidates on the original's gather output.
        copy_hunter(*gathered, *a);
        for (int cv = 0; cv < (gv == 0 ? 7 : 1); cv++) {
          copy_hunter(*base, *gathered);
          if (cv) mutate_hunter(*base, cv, r);
          copy_hunter(*a, *base);
          copy_hunter(*b, *base);
          orig_generate(a.get());
          generate_candidates(*b);
          static const char* cnames[7] = {"recorded", "bottom",       "interior", "z-face-only",
                                          "anchor",   "dive/reverse", "mixed"};
          std::string what = std::string(gnames[gv]) + "/" + (gv == 0 ? cnames[cv] : "recorded");
          compare_generate(ck, *a, *b, g.frame, what.c_str());
          auto& st = stats[what];
          st[0]++;
          st[1] += a->logCount;
          st[2] += a->queueCount;
          for (uint32_t i = 0; i <= a->logCount && i < 128; i++) st[3] += a->log[i].blocked;
          for (uint32_t i = 0; i < a->queueCount; i++) st[4] += a->queue[i].anchorMode;
        }
      }
    }
    for (auto& [what, st] : stats)
      std::printf("%s oracle %-28s %6llu frames, %7llu log records, %6llu blocked, %6llu queued (%llu anchored)\n",
                  s.c_str(), what.c_str(), (unsigned long long)st[0], (unsigned long long)st[1],
                  (unsigned long long)st[3], (unsigned long long)st[2], (unsigned long long)st[4]);
    rc |= gk.report() | ck.report();
  }
  return rc;
}
