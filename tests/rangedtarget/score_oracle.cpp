// Oracle test of port/rangedtarget/score.cpp: the original score callbacks 0x10e0190 (general scorer), 0x10e0c40 (aim-mode
// wrapper) and 0x10dfbc0 (aim-view callback, which also rewrites the record's view line; both records are compared) from Spider-Man2.exe next to the port on random processor images, query records, pick records and native-layout
// configs (instance-type array in both pointer forms). No MSM2 call is stubbed: the engine's LinearStep, Atan2, AngleXZ and the
// Wine CRT powf run for real. Compared: the score bits and the flag byte. Usage: rangedtarget_score_oracle [cases] [seed]
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

namespace {

alignas(16) uint8_t g_proc[rt::kProcessorSize];
alignas(16) uint8_t g_rec[0x100];
alignas(16) uint8_t g_q[0x40];
alignas(16) uint8_t g_cfg[0x8c8];
alignas(16) uint8_t g_types[4][0x50];
alignas(16) uint8_t g_thresholds[0x10];

float Angle(Rng& r) { return r.f(-3.5f, 3.5f); }

void RandomState(Rng& r, bool near) {
  for (size_t b = 0; b < sizeof g_proc; b += 8) put<uint64_t>(g_proc + b, r.next());
  for (int k = 0; k < 8; ++k) {
    uint8_t* c = g_proc + rt::off::kCandidates + size_t(k) * rt::kCandidateStride;
    put<uint32_t>(c + 0x24, r.u(6));
    put<uint16_t>(c + 0x2e, uint16_t(r.chance(85) ? r.next() & ~8u : r.next()));
  }
  put<uint32_t>(g_proc + 0x9fa0, r.u(6));
  put<uint32_t>(g_proc + 0x9fa4, r.u(6));
  put64(g_proc + rt::off::kSelection, g_cfg);
  for (size_t o = 0x9ab0; o < 0x9ab0 + 0x80; o += 4) put<float>(g_proc + o, r.chance(60) ? 0.0f : r.f(0, 1.2f));
  for (int k = 0; k < 8; ++k)
    for (int t = 0; t < 13; ++t)
      for (int f = 0; f < 4; ++f) {
        float v = f == 0 ? r.f(-60, 10) : f == 1 ? r.f(-120, 20) : r.f(-1, 3);
        if (r.chance(25)) v = f < 2 ? 0.0f : 1.0f;
        put<float>(g_proc + 0x22b0 + size_t(k) * 0xd0 + size_t(t) * 0x10 + 4 * f, v);
      }
  for (int t = 0; t < 13; ++t) put<uint32_t>(g_proc + 0xffc0 + 4 * t, r.chance(50));
  for (size_t o = 0xcc00; o < 0xcc00 + 8 * 0x18; o += 4) put<float>(g_proc + o, r.f(-1, 3));
  for (size_t o = 0x10010; o <= 0x1003c; o += 4) put<float>(g_proc + o, r.chance(70) ? 1e30f * float(1 + ((o >> 2) & 15)) : r.f(-5, 5, 10));
  put<Vec3>(g_proc + 0xe54c, {r.f(-1, 1), r.f(-1, 1), r.f(-1, 1)});
  put<float>(g_proc + 0xe578, r.chance(70) ? r.f(120, 180) : r.f(0, 180, 6));
  put<float>(g_proc + 0xe588, r.chance(20) ? 0.0f : r.f(0, 90, 6));

  const float s = near ? 6.0f : 30.0f;
  put<uint32_t>(g_q, 0);
  g_q[0] = uint8_t(r.u(8));
  g_q[1] = uint8_t(r.u(8));
  put<int16_t>(g_q + 2, int16_t(r.chance(70) ? r.u(3) : r.next()));
  put<float>(g_q + 8, r.f(-s, s));
  put<float>(g_q + 0xc, r.f(-s / 2, s / 2));
  put<float>(g_q + 0x10, r.f(-s, s));
  put<float>(g_q + 0x20, r.f(-3, 3));
  put<float>(g_q + 0x28, r.chance(25) ? 0.0f : r.f(-1, 3));
  put<float>(g_q + 0x30, r.f(-2, 2));

  for (int b = 0; b < 0x100; ++b) g_rec[b] = uint8_t(r.next());
  put<uint32_t>(g_rec + 8, r.chance(90) ? 0 : r.u(6));
  put<int32_t>(g_rec + 0xc, r.chance(30) ? -1 : int32_t(r.u(3)));
  for (size_t o : {0x38, 0x3c, 0x40, 0x44, 0x48, 0x4c}) put<float>(g_rec + o, r.f(-s / 3, s / 3));
  for (size_t o : {0x50, 0x54, 0x58, 0x5c, 0x64}) put<float>(g_rec + o, r.f(-1, 1));
  put<float>(g_rec + 0x7c, Angle(r));
  put<float>(g_rec + 0x80, Angle(r) / 2);
  put<float>(g_rec + 0x84, r.f(0, 60));
  put<float>(g_rec + 0x88, r.chance(70) ? r.f(90, 200) : r.f(0, 90));
  put<float>(g_rec + 0x8c, r.chance(75) ? 0.0f : r.f(0, s / 2));
  for (size_t o : {0x98, 0xa0}) put<float>(g_rec + o, r.chance(75) ? 0.0f : r.f(0, s * s * 2));
  for (size_t o : {0x9c, 0xa4}) put<float>(g_rec + o, r.chance(75) ? 0.0f : r.f(0, s * 2));
  put<float>(g_rec + 0xb0, r.f(0, 4));
  put<float>(g_rec + 0xb8, r.f(0, 1));
  g_rec[0x7b] = uint8_t(r.chance(95) ? r.u(4) : r.u(256) & 3);
  g_rec[0xbd] = uint8_t(r.u(2));
  put<uint16_t>(g_rec + 0x78, uint16_t(r.u(13)));
  g_rec[0xd8] = uint8_t(r.next() & (r.chance(70) ? ~2u : ~0u));
  g_rec[0xd9] = uint8_t(r.next());
  put<uint64_t>(g_rec + 0x30, 0);
  if (r.chance(60)) {
    put<float>(g_thresholds + 8, r.f(0, 1));
    put<float>(g_thresholds + 0xc, r.chance(80) ? r.f(0.8f, 1.6f) : r.f(0, 1));
    put64(g_rec + 0x30, g_thresholds);
    if (r.chance(15)) {  // an amount exactly at a threshold
      const float occ = get<float>(g_proc + 0x9ab0 + (size_t(g_rec[0xbd]) + size_t(g_q[1]) * 2) * 4);
      put<float>(g_thresholds + (r.chance(50) ? 8 : 0xc), occ);
    }
  }
  if (r.chance(4)) {  // the aim point at the 0.01 m gate, on an axis
    float v = 0.01f;
    for (uint32_t k = r.u(5); k; --k) v = std::nextafter(v, r.chance(50) ? 0.0f : 1.0f);
    for (size_t o : {0x44, 0x48, 0x4c}) put<float>(g_rec + o, 0.0f);
    for (size_t o : {8, 0xc, 0x10}) put<float>(g_q + o, 0.0f);
    put<float>(g_q + 8 + 4 * r.u(3), r.chance(50) ? v : -v);
  }

  for (auto& e : g_types) {
    for (int b = 0; b < 0x50; ++b) e[b] = uint8_t(r.next());
    put<float>(e + 0x18, r.f(0, 5));
    put<float>(e + 0x1c, r.chance(10) ? get<float>(e + 0x18) : r.f(0, 10));
    put<float>(e + 0x20, r.f(0, 3));
    put<float>(e + 0x24, r.f(0, 10));
    put<float>(e + 0x28, r.chance(15) ? get<float>(e + 0x24) : r.f(0, 20));
    for (size_t o : {0x2c, 0x30}) put<float>(e + o, r.f(0, 3));
    put<float>(e + 0x34, r.f(0, 90));
    put<float>(e + 0x38, r.f(0, 2));
    put<float>(e + 0x3c, r.f(0, 2));
    put<float>(e + 0x40, r.chance(15) ? 1.0f : r.f(0.5f, 2.5f));
  }
  for (size_t b = 0; b < sizeof g_cfg; b += 8) put<uint64_t>(g_cfg + b, r.next());
  if (r.chance(50)) {
    put<uint64_t>(g_cfg + 0x4b8, uint64_t(g_types));
  } else {
    put<uint64_t>(g_cfg + 0x4b8, 0x8000000000000000ull | uint32_t(int32_t(uint64_t(g_types) - uint64_t(g_cfg + 0x4b8))));
  }
  for (size_t o : {0x104, 0x108}) put<float>(g_cfg + o, r.f(0, 3));
  put<float>(g_cfg + 0x10c, r.f(0, 5));
  put<float>(g_cfg + 0x154, r.f(0.5f, 2));
  put<float>(g_cfg + 0x158, r.f(0, 12));
  put<float>(g_cfg + 0x498, r.f(0, 3));
  put<float>(g_cfg + 0x49c, r.f(0, 6));
  put<float>(g_cfg + 0x4a0, r.f(0, 3));
  for (size_t o : {0x4b0, 0x4b4}) put<float>(g_cfg + o, r.f(0, 2));
  for (size_t o = 0x5b0; o <= 0x5d4; o += 4) put<float>(g_cfg + o, r.f(0, 3));
}

// Inputs of the aim-view callback 0x10dfbc0: the view frame its ViewLine call reads, the query's view point and screen position, the record's cone.
void AimViewState(Rng& r) {
  const float s = r.chance(70) ? 5.0f : 50.0f;
  for (size_t off : {0x9f30, 0x9f34, 0x9f38}) put<float>(g_proc + off, r.f(-s, s));
  for (size_t off : {0x9f00, 0x9f04, 0x9f08, 0x9f10, 0x9f14, 0x9f18, 0x9f20, 0x9f24, 0x9f28}) put<float>(g_proc + off, r.f(-1, 1));
  put<Quat>(g_proc + 0x9f40, {r.f(-1, 1), r.f(-1, 1), r.f(-1, 1), r.f(-1, 1)});
  for (size_t off : {0xa074, 0xa078, 0xa07c, 0xa08c, 0xa090, 0xa094}) put<float>(g_proc + off, r.f(-3, 3));
  put<float>(g_proc + 0xa098, r.f(0, 30));
  for (size_t off : {0x9f70, 0x9f74, 0x9f78}) put<float>(g_proc + off, r.f(-s, s));
  for (size_t off : {0x14, 0x18, 0x1c}) put<float>(g_q + off, r.f(-s, s));
  put<float>(g_q + 0x20, r.f(-1.5f, 1.5f));
  put<float>(g_q + 0x24, r.f(-1.5f, 1.5f));
  put<float>(g_rec + 0x68, r.f(-1, 0));
  put<float>(g_rec + 0x6c, r.f(-1, 0));
  put<float>(g_rec + 0x70, r.f(0, 1));
  put<float>(g_rec + 0x74, r.f(0, 1));
  if (r.chance(10)) put<float>(g_q + 0x20, get<float>(g_rec + (r.chance(50) ? 0x68 : 0x70)));  // exactly on the cone edge
  if (r.chance(10)) put<float>(g_q + 0x24, get<float>(g_rec + (r.chance(50) ? 0x6c : 0x74)));
  put<uint32_t>(g_rec + 0x10, r.chance(40) ? get<uint32_t>(g_proc + rt::off::kCandidates + size_t(g_q[1]) * rt::kCandidateStride + 0x24) : r.u(6));
  put<float>(g_rec + 0xb4, r.f(0, 2));
  put<float>(g_rec + 0x84, r.f(0, 60));
  put<float>(g_rec + 0x88, r.chance(70) ? r.f(90, 200) : r.f(0, 90));
  if (r.chance(8)) put<uint32_t>(g_q + 0x28, 0);
  for (size_t off : {0x4e8, 0x4ec, 0x4f0, 0x4f4}) put<float>(g_cfg + off, r.f(0, 120));
  g_rec[0xd8] = uint8_t(r.next());
  for (size_t o : {0x38, 0x3c, 0x40, 0x44, 0x48, 0x4c}) put<float>(g_rec + o, r.f(-s / 3, s / 3));  // overwritten by ViewLine when it passes
  if (r.chance(6)) {  // the query point exactly on an axis from the aim point, at a distance the record's limits equal (ties of the limit tests)
    const float d = std::ldexp(1.0f, int(r.u(5)) - 1);
    for (size_t off : {0x9f70, 0x9f74, 0x9f78}) put<float>(g_proc + off, 0.0f);
    for (size_t off : {0x14, 0x18, 0x1c}) put<float>(g_q + off, 0.0f);
    const int axis = int(r.u(3));
    put<float>(g_q + 0x14 + 4 * axis, d);
    const bool y = axis == 1;
    put<float>(g_rec + (r.chance(50) ? 0x98 : 0xa0), y ? 0.0f : d * d);
    put<float>(g_rec + (r.chance(50) ? 0x9c : 0xa4), y ? d * d : 0.0f);
    if (r.chance(50)) put<float>(g_rec + 0x8c, d);
    if (r.chance(30)) put<float>(g_rec + 0x98, d * d), put<float>(g_rec + 0x9c, d * d);
  }
  if (r.chance(4)) {  // the query point on the aim point (zero distance) or on the hero point (zero direction)
    const size_t from = r.chance(50) ? 0x9f70 : 0x9f30;
    for (int k = 0; k < 3; ++k) put<float>(g_q + 0x14 + 4 * k, get<float>(g_proc + from + 4 * k));
  }
  if (r.chance(25)) {  // the forced target is the candidate itself, at a (possibly negative) sub-location
    put<uint32_t>(g_rec + 8, get<uint32_t>(g_proc + rt::off::kCandidates + size_t(g_q[1]) * rt::kCandidateStride + 0x24));
    if (r.chance(60)) put<int32_t>(g_rec + 0xc, int32_t(get<int16_t>(g_q + 2)));
    if (r.chance(50)) put<int16_t>(g_q + 2, int16_t(-1 - int(r.u(3))));
    if (r.chance(50)) put<int32_t>(g_rec + 0xc, int32_t(get<int16_t>(g_q + 2)));
  }
  if (r.chance(6)) {  // two NaNs of different sign (and payload) among the view point, or beside an infinity: the operand order of the NaN results
    const int a = int(r.u(3)), b = int((a + 1 + r.u(2)) % 3);
    const size_t base = r.chance(50) ? 0x14 : 0;
    if (base) {
      put<uint32_t>(g_q + base + 4 * a, 0x7fc00000u);
      put<uint32_t>(g_q + base + 4 * b, r.chance(70) ? 0xffc00000u : 0x7fc01234u);
    } else {
      put<uint32_t>(g_proc + 0x9f30 + 4 * a, 0x7fc00000u);
      put<uint32_t>(g_proc + 0x9f30 + 4 * b, r.chance(70) ? 0xffc00000u : 0x7fc01234u);
    }
    if (r.chance(30)) put<float>(g_q + 0x14 + 4 * (3 - a - b), r.chance(50) ? INFINITY : -INFINITY);
  }
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  const auto general = o.fn<MSABI void (*)(uint8_t*, float*, const uint8_t*, const uint8_t*)>(0x10e0190);
  const auto aim = o.fn<MSABI void (*)(uint8_t*, float*, const uint8_t*, const uint8_t*)>(0x10e0c40);
  const auto aimView = o.fn<MSABI void (*)(uint8_t*, float*, const uint8_t*, uint8_t*)>(0x10dfbc0);
  uint8_t* const blendByte = reinterpret_cast<uint8_t*>(o.exe.base) + 0x99e7970;
  alignas(16) static uint8_t rec1[0x100];
  Tally t[3] = {{"score general 0x10e0190"}, {"score aim mode 0x10e0c40"}, {"score aim view 0x10dfbc0"}};
  long viewByConstant[16] = {}, viewScored = 0, rejected = 0, scored = 0, flagged = 0, nonfinite = 0, byConstant[16] = {};
  for (long i = 0; i < n; ++i) {
    RandomState(r, r.chance(70));
    const int which = r.chance(30) ? 1 : r.chance(40) ? 2 : 0;
    if (which == 2) {
      AimViewState(r);
      *blendByte = uint8_t(r.u(3) ? r.u(2) : r.next());
    }
    std::memcpy(rec1, g_rec, sizeof rec1);
    alignas(16) uint8_t want[8] = {}, got_[8] = {};
    put<uint32_t>(want, 0x7fc12345u);
    put<uint32_t>(got_, 0x7fc12345u);
    rt::ScoreOut s{get<float>(got_), got_[4]};
    if (which == 2) {
      aimView(g_proc, reinterpret_cast<float*>(want), g_q, g_rec);
      rt::ScoreAimView(g_proc, &s, g_q, rec1, *blendByte != 0);
    } else {
      (which ? aim : general)(g_proc, reinterpret_cast<float*>(want), g_q, g_rec);
      (which ? rt::ScoreAimMode : rt::ScoreGeneral)(g_proc, &s, g_q, g_rec);
    }
    ++t[which].cases, t[which].checks += 2;
    const uint32_t wb = get<uint32_t>(want), gb = __builtin_bit_cast(uint32_t, s.score);
    const bool bad = wb != gb || (want[4] & 1) != (s.flags & 1) || (which == 2 && std::memcmp(g_rec, rec1, sizeof rec1) != 0);
    if (which == 2)
      for (size_t o = 0x10010; o <= 0x1003c; o += 4)
        if (get<float>(want) == get<float>(g_proc + o)) {
          ++viewByConstant[(o - 0x10010) / 4];
          break;
        }
    if (which == 2) viewScored += !std::isnan(get<float>(want)) && get<float>(want) < 1e29f && get<float>(want) >= 0.0f;
    const float sc = get<float>(want);
    flagged += want[4] & 1;
    for (size_t o = 0x10010; o <= 0x1003c; o += 4)
      if (sc == get<float>(g_proc + o)) {
        ++rejected;
        ++byConstant[(o - 0x10010) / 4];
        break;
      }
    scored += sc >= 0.0f && sc < 1e29f;
    nonfinite += !std::isfinite(sc);
    if (bad) {
      ++t[which].bad;
      if (t[which].shown++ < 6) {
        for (size_t o = 0x10010; o <= 0x1003c; o += 4) {
          if (get<uint32_t>(g_proc + o) == wb) std::fprintf(stderr, "  orig returned constant +0x%zx\n", o);
          if (get<uint32_t>(g_proc + o) == gb) std::fprintf(stderr, "  port returned constant +0x%zx\n", o);
        }
      }
      if (t[which].shown <= 2) {
        const size_t idx = g_q[1];
        const uint8_t* tt = g_proc + 0x22b0 + idx * 0xd0 + size_t(get<uint16_t>(g_rec + 0x78)) * 0x10;
        std::fprintf(stderr, "  flags %02x %02x type %d idx %zu 22b0: %g %g %g %g occ %g thr %p %g %g\n", g_rec[0xd8], g_rec[0xd9],
                     get<uint16_t>(g_rec + 0x78), idx, get<float>(tt), get<float>(tt + 4), get<float>(tt + 8), get<float>(tt + 12),
                     get<float>(g_proc + 0x9ab0 + (g_rec[0xbd] + idx * 2) * 4), (void*)get<uint64_t>(g_rec + 0x30),
                     get<uint64_t>(g_rec + 0x30) ? get<float>(g_thresholds + 8) : 0.0f,
                     get<uint64_t>(g_rec + 0x30) ? get<float>(g_thresholds + 12) : 0.0f);
      }
      if (t[which].shown <= 6)
        std::fprintf(stderr, "%s case %ld: orig %08x flag %d port %08x flag %d\n", t[which].name, i, wb, want[4] & 1, gb,
                     s.flags & 1);
    }
  }
  t[0].report();
  t[1].report();
  t[2].report();
  std::printf("  aim view: %ld finite scores; returns by processor constant +0x10010..:", viewScored);
  for (int k = 0; k < 12; ++k) std::printf(" %ld", viewByConstant[k]);
  std::printf("\n");
  std::printf("  %ld rejected (a processor constant), %ld finite scores, %ld flagged, %ld non-finite\n", rejected, scored,
              flagged, nonfinite);
  std::printf("  returns by processor constant +0x10010..+0x1003c:");
  for (int k = 0; k < 12; ++k) std::printf(" %ld", byConstant[k]);
  std::printf("\n");
  return t[0].bad + t[1].bad + t[2].bad ? 1 : 0;
}
