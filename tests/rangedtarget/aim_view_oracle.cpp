// Oracle test of port/rangedtarget/aim_view.cpp: the originals 0x10e34c0 (aim view line) and 0x10e1f90 (aim-view pick setup) from
// Spider-Man2.exe next to the port on random processor images (hero frame, view plane, quaternion), query points and pick
// records; the four view-cone globals (0x99e78f0 ..) are set in the exe image and passed to the port. Nothing is stubbed (RotateVector
// runs for real). Compared: the pick record bytes and the return value. Usage: rangedtarget_aim_view_oracle [cases per function] [seed]
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  const auto view = o.fn<MSABI uint8_t (*)(uint8_t*, const uint8_t*, uint8_t*, uint8_t)>(0x10e34c0);
  const auto setup = o.fn<MSABI uint8_t (*)(uint8_t*, uint8_t*, uint16_t)>(0x10e1f90);
  alignas(16) static uint8_t p0[rt::kProcessorSize], p1[rt::kProcessorSize], q[0x40], r0[0x100], r1[0x100];
  Tally t[2] = {{"aim view line 0x10e34c0"}, {"aim view setup 0x10e1f90"}};
  long hits = 0;
  for (long i = 0; i < n; ++i) {
    for (size_t b = 0; b < sizeof p0; b += 8) put<uint64_t>(p0 + b, r.next());
    const float s = r.chance(70) ? 5.0f : 50.0f;
    for (size_t off : {0x9f30, 0x9f34, 0x9f38}) put<float>(p0 + off, r.f(-s, s));
    for (size_t off : {0x9f00, 0x9f04, 0x9f08, 0x9f10, 0x9f14, 0x9f18, 0x9f20, 0x9f24, 0x9f28}) put<float>(p0 + off, r.f(-1, 1));
    const float qa = r.f(-1, 1), qb = r.f(-1, 1), qc = r.f(-1, 1), qd = r.f(-1, 1);
    put<Quat>(p0 + 0x9f40, {qa, qb, qc, qd});
    for (size_t off : {0xa074, 0xa078, 0xa07c, 0xa08c, 0xa090, 0xa094}) put<float>(p0 + off, r.f(-3, 3));
    put<float>(p0 + 0xa098, r.f(0, 30));
    put<float>(p0 + 0xa070, r.chance(10) ? __builtin_bit_cast(float, 0x3e4ccccdu) : r.f(0, 0.5f));
    for (size_t off : {0x9f70, 0x9f74, 0x9f78}) put<float>(p0 + off, r.f(-s, s));
    for (int t2 = 0; t2 < 13; ++t2) {
      put<float>(p0 + 0xa0f8 + 8 * t2, r.chance(25) ? 0.0f : r.f(-1, 20, 6));
      put<float>(p0 + 0xa0fc + 8 * t2, r.chance(25) ? 0.0f : r.f(-1, 20, 6));
      put<float>(p0 + 0xa160 + 4 * t2, r.f(0, 4));
    }
    std::memcpy(p1, p0, sizeof p0);
    for (int b = 0; b < 0x40; ++b) q[b] = uint8_t(r.next());
    for (size_t off : {0x14, 0x18, 0x1c}) put<float>(q + off, r.f(-s, s));
    for (int b = 0; b < 0x100; ++b) r0[b] = r1[b] = uint8_t(r.next());
    const bool force = r.chance(40);
    if (r.chance(50)) {
      const uint8_t want = view(p0, q, r0, force);
      const bool got = rt::ViewLine(p1, q, r1, force);
      ++t[0].cases, t[0].checks += 2;
      hits += want & 1;
      if ((want & 1) != got || std::memcmp(r0, r1, 0x100) || std::memcmp(p0, p1, sizeof p0)) {
        ++t[0].bad;
        if (t[0].shown++ < 4) {
          std::fprintf(stderr, "view case %ld force %d: orig %d port %d\n", i, force, want & 1, got);
          int budget = 5;
          DiffReport("rec", r0, r1, 0x100, &budget);
        }
      }
    } else {
      rt::ViewConeGlobals g;
      for (int k = 0; k < 4; ++k) {
        g.f[k] = r.f(-1, 1);
        put<float>(reinterpret_cast<uint8_t*>(o.exe.base) + 0x99e78f0 + 4 * k, g.f[k]);
      }
      const uint16_t type = uint16_t(r.u(13));
      const uint8_t want = setup(p0, r0, type);
      const bool got = rt::SetupAimView(p1, r1, type, g, o.exe.base + 0x10dfbc0);
      ++t[1].cases, t[1].checks += 2;
      if ((want & 1) != got || std::memcmp(r0, r1, 0x100)) {
        ++t[1].bad;
        if (t[1].shown++ < 4) {
          std::fprintf(stderr, "setup case %ld: orig %d port %d\n", i, want & 1, got);
          int budget = 5;
          DiffReport("rec", r0, r1, 0x100, &budget);
        }
      }
    }
  }
  t[0].report();
  t[1].report();
  std::printf("  %ld view lines returned true\n", hits);
  return t[0].bad + t[1].bad ? 1 : 0;
}
