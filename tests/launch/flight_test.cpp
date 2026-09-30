// Differential tests of the point launch processor zip flight:
// - ZipSpeedSetup 0x139f910: processor +0x424 speed, +0x428 drag, +0x430 floor after the call, and +0x434
//   with the 0x139e910 result replayed (sessions recorded with the pl_intercept hook).
// - Flight 0x13a4b10: processor +0x424 after the call and the Move 0x119e880 displacement and facing.
//   TargetSlow (+0x42c) is replayed from the post-state (its moving-target update reads the target's mover
//   velocity, which is not recorded).
#include <cstdio>
#include <cstring>

#include "msm2/launch.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::launch;

namespace {

template <class T>
T load(std::span<const uint8_t> d) {
  if (d.size() < sizeof(T)) {
    std::fprintf(stderr, "dump of %zu bytes, need %zu\n", d.size(), sizeof(T));
    std::abort();
  }
  T v;
  std::memcpy(&v, d.data(), sizeof(T));
  return v;
}

const ts::CallRecord* g_base;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return c.post - g_base; }

const ts::Call* first_inside(const std::vector<ts::Call>& cs, const ts::Call& outer) {
  for (auto& c : cs)
    if (pre_ix(c) > pre_ix(outer) && pre_ix(c) < post_ix(outer)) return &c;
  return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("pl_flight")) {
      std::printf("%s: no launch hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_flight " + dir};

    // HeroPointLaunchConfig is static data; its dump comes with the first launch of the session.
    auto obst = rec.calls("pl_obstacle");
    size_t nSetup = 0, nAlt = 0;
    if (obst.empty()) {
      std::printf("%s: no launch, ZipSpeedSetup not checked (no HeroPointLaunchConfig dump)\n", dir.c_str());
    } else {
      auto P = load<HeroPointLaunchConfig>(obst[0].pre_dump("plcfg"));
      bool hasIntercept = rec.hook_by_name("pl_intercept") != nullptr;
      std::vector<ts::Call> intercepts;
      if (hasIntercept) intercepts = rec.calls("pl_intercept");
      bool hasZipVel = rec.hook_by_name("pl_zipvel") != nullptr;
      std::vector<ts::Call> zipVels;
      if (hasZipVel) zipVels = rec.calls("pl_zipvel");
      for (auto& c : rec.calls("pl_speedsetup")) {
        auto pre = c.pre_dump("proc");
        auto p0 = load<ZipToPointLaunch>(pre);
        auto p1 = load<ZipToPointLaunch>(c.post_dump("proc"));
        uint8_t done = ts::at<uint8_t>(pre, 0x4e8);
        ZipToPointLaunch p = p0;
        const ts::Call* ic = hasIntercept ? first_inside(intercepts, c) : nullptr;
        if (!done && p0.AltSetup) {
          if (!hasZipVel) {
            std::fprintf(stderr, "frame %llu: ZipSpeedSetup with +0x4fc, recording has no pl_zipvel hook\n",
                         (unsigned long long)c.frame);
            std::abort();
          }
          const ts::Call* vc = first_inside(zipVels, c);
          if (!vc) {
            std::fprintf(stderr, "frame %llu: no GetVelocity call in ZipSpeedSetup\n", (unsigned long long)c.frame);
            std::abort();
          }
          auto xf = c.pre_dump("xform");
          auto v = vc->post_dump("v");
          ZipSpeedSetupAlt(p, {ts::at<float>(xf, 0x30), ts::at<float>(xf, 0x34), ts::at<float>(xf, 0x38)},
                           {ts::at<float>(v, 0), ts::at<float>(v, 4), ts::at<float>(v, 8)});
          chk.eq_f32(p.EntryVel.x, p1.EntryVel.x, "alt setup +0x404", c.frame);
          chk.eq_f32(p.EntryVel.y, p1.EntryVel.y, "alt setup +0x408", c.frame);
          chk.eq_f32(p.EntryVel.z, p1.EntryVel.z, "alt setup +0x40c", c.frame);
          nAlt++;
        } else if (!done) {
          auto xf = c.pre_dump("xform");
          ZipSpeedSetup(p, P, {ts::at<float>(xf, 0x30), ts::at<float>(xf, 0x34), ts::at<float>(xf, 0x38)},
                        ic ? ic->post_regs().xmm_f(0) : p1.Intercept);
        }
        if (ic) chk.eq_f32(p.Intercept, p1.Intercept, "setup +0x434 intercept", c.frame);
        chk.eq_f32(p.Speed, p1.Speed, "setup +0x424 speed", c.frame);
        chk.eq_f32(p.Drag, p1.Drag, "setup +0x428 drag", c.frame);
        chk.eq_f32(p.SpeedFloor, p1.SpeedFloor, "setup +0x430 floor", c.frame);
        nSetup++;
      }
    }

    auto moves = rec.calls("hero_state_move");
    auto flights = rec.calls("pl_flight");
    for (auto& c : flights) {
      auto p0 = load<ZipToPointLaunch>(c.pre_dump("proc"));
      auto p1 = load<ZipToPointLaunch>(c.post_dump("proc"));
      const ts::Call* mv = first_inside(moves, c);
      if (!mv) {
        std::fprintf(stderr, "frame %llu: flight without Move\n", (unsigned long long)c.frame);
        std::abort();
      }
      float H[4][4];
      auto xf = c.pre_dump("xform");
      std::memcpy(H, xf.data(), sizeof(H));
      ZipToPointLaunch p = p0;
      p.TargetSlow = p1.TargetSlow;
      FlightStep s = FlightUpdate(p, H, c.pre_regs().xmm_f(1));
      auto disp = mv->pre_dump("disp"), fac = mv->pre_dump("facing");
      uint64_t f = c.frame;
      chk.eq_f32(p.Speed, p1.Speed, "flight +0x424 speed", f);
      chk.eq_f32(s.Disp.x, ts::at<float>(disp, 0), "disp.x", f);
      chk.eq_f32(s.Disp.y, ts::at<float>(disp, 4), "disp.y", f);
      chk.eq_f32(s.Disp.z, ts::at<float>(disp, 8), "disp.z", f);
      chk.eq_f32(s.Facing.x, ts::at<float>(fac, 0), "facing.x", f);
      chk.eq_f32(s.Facing.y, ts::at<float>(fac, 4), "facing.y", f);
      chk.eq_f32(s.Facing.z, ts::at<float>(fac, 8), "facing.z", f);
    }
    std::printf("%s: %zu ZipSpeedSetup calls (%zu +0x4fc), %zu flight steps\n", dir.c_str(), nSetup, nAlt, flights.size());
    if (nSetup == 0 && flights.empty()) continue;
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_flight: no zip flights in the test set\n");
    return 1;
  }
  return rc;
}
