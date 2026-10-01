// Differential test of the loader curve init 0x29e7c90 (0x3110b20, 0x2cf5bd0, 0x3116f10): every recorded call
// is rebuilt from the baked curve record (pre `src`) with InitFromBaked and compared with the curve transform
// and arrays after the call. Not compared: pointers, the pool's fields (+0x5c bits 5-31, +0x60, +0x64, +0x68,
// +0x7c) and +0x6c (a global clock, taken from the recording). Records whose curve does not fit the dumps
// (harness/hook/specs/testset/ledge.spec: 4 KB baked record, 32 points, 256 samples) are skipped and counted.
#include <cstdio>

#include "common.h"

using namespace ledgetest;

namespace {

void eq_floats(ts::Checker& ck, const void* got, std::span<const uint8_t> want, size_t count, const char* what,
               uint64_t frame) {
  if (want.size() < count * 4) {
    std::fprintf(stderr, "frame %llu: %s dump of %zu bytes, need %zu\n", (unsigned long long)frame, what, want.size(),
                 count * 4);
    std::abort();
  }
  ck.eq_bytes({static_cast<const uint8_t*>(got), count * 4}, want.first(count * 4), what, frame);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker ck{"ledge_build"};
  uint64_t calls = 0, empty = 0, straight = 0, spline = 0, skipped = 0, with_up = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    const auto rec = ts::Recording::load(dir, {"lp_curve"});
    for (auto& c : rec.calls("lp_curve")) {
      ++calls;
      auto src = c.pre_dump("src");
      auto Rw = c.post_dump("R");
      CurveXform want;
      std::memcpy(&want, Rw.data(), sizeof(want));
      if ((ts::at<uint32_t>(src, 0x7c) & 0x7fffffff) > src.size() || ts::at<uint16_t>(src, 0x9c) > 32 ||
          want.curve.nsamples > 256) {
        ++skipped;
        continue;
      }
      CurveObject o;
      o.x.f5c = want.f5c & ~0x1fu;
      InitFromBaked(o, src.data(), want.f6c);
      const CurveXform& got = o.x;
      ck.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 0x60}, Rw.first(0x60), "R +0x00..+0x5f", c.frame);
      ck.eq_u32(got.f5c, want.f5c, "R +0x5c", c.frame);
      ck.eq_bytes({reinterpret_cast<const uint8_t*>(&got.scale), 12}, Rw.subspan(0x70, 12), "R +0x70 scale", c.frame);
      const int n = ts::at<uint16_t>(src, 0x9c);
      if (n <= 1) {
        ++empty;
        continue;
      }
      const Curve& g = got.curve;
      const Curve& w = want.curve;
      ck.eq_u32(g.npts, w.npts, "npts", c.frame);
      ck.eq_u32(g.flags, w.flags, "flags", c.frame);
      ck.eq_u32(uint8_t(g.ctype), uint8_t(w.ctype), "ctype", c.frame);
      ck.eq_u32(g.k0, w.k0, "k0", c.frame);
      ck.eq_u32(g.nsamples, w.nsamples, "nsamples", c.frame);
      ck.eq_u32(g.up != nullptr, w.up != nullptr, "up pointer set", c.frame);
      eq_floats(ck, g.pts, c.post_dump("pts"), 3 * n, "pts", c.frame);
      if (g.up) {
        ++with_up;
        eq_floats(ck, g.up, c.post_dump("up"), 3 * n, "up", c.frame);
      }
      if (g.nsamples) eq_floats(ck, g.samples, c.post_dump("smp"), g.nsamples, "samples", c.frame);
      if (g.flags & 0x80) {
        ++straight;
        ck.eq_u32(g.f28, w.f28, "C +0x28", c.frame);
        ck.eq_f32(g.length, w.length, "length", c.frame);
        continue;
      }
      ++spline;
      Spline ws;
      std::memcpy(&ws, c.post_dump("spl").data(), sizeof(ws));
      const Spline& gs = *g.spline;
      ck.eq_u32(gs.n, ws.n, "spline n", c.frame);
      ck.eq_u32(gs.loop, ws.loop, "spline loop", c.frame);
      ck.eq_u32(gs.k0, ws.k0, "spline k0", c.frame);
      eq_floats(ck, gs.coef, c.post_dump("coef"), 12 * n, "coef", c.frame);
      eq_floats(ck, gs.seg, c.post_dump("seg"), o.seg.size(), "seg", c.frame);
      if (gs.up) eq_floats(ck, gs.up, c.post_dump("sup"), 3 * n, "spline up", c.frame);
    }
  }
  std::printf(
      "ledge_build: %llu calls (%llu with under 2 points, %llu straight, %llu spline, %llu with up vectors, %llu "
      "records over the dump sizes)\n",
      (unsigned long long)calls, (unsigned long long)empty, (unsigned long long)straight, (unsigned long long)spline,
      (unsigned long long)with_up, (unsigned long long)skipped);
  return ck.report();
}
