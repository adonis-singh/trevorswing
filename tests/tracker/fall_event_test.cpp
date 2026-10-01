// HeroSetFallModeEvent handler 0xf30d10 and the held-event apply 0xf32640 (port/tracker/fall_mode.cpp, spec
// harness/hook/specs/testset/fall_mode_event.spec): every recorded call replayed from the 0x780-byte tracker dumped
// at entry, compared byte for byte with the tracker at return. The entity gate 0x32582c0 comes from its recorded
// return; the anim tag hashes SetFallMode sends are checked by tests/tracker/tracker_test.cpp.
#include <cstring>

#include "../zip/zip_common.h"
#include "msm2/tracker.h"

using namespace msm2;
using namespace msm2::tracker;

namespace {

[[noreturn]] void fail(const char* what, uint64_t frame) {
  std::fflush(stdout);
  std::fprintf(stderr, "%s (frame %llu)\n", what, (unsigned long long)frame);
  std::abort();
}

struct NoHost final : TrackerHost {
  void FallModeTag(uint32_t) override {}
  void ReleaseEvent() override { fail("release event from a fall mode event", 0); }
  float BonusSum(uint32_t) override { fail("bonus sum from a fall mode event", 0); }
};

Tracker load(std::span<const uint8_t> d) {
  if (d.size() != sizeof(Tracker)) fail("tracker dump size", 0);
  Tracker t;
  std::memcpy(&t, d.data(), sizeof t);
  return t;
}

void compare(ts::Checker& chk, const Tracker& t, std::span<const uint8_t> want, uint64_t frame) {
  const auto* got = reinterpret_cast<const uint8_t*>(&t);
  for (size_t i = 0; i < sizeof t; i += 4) {
    uint32_t a, b;
    std::memcpy(&a, got + i, 4);
    std::memcpy(&b, want.data() + i, 4);
    char what[32];
    std::snprintf(what, sizeof what, "tracker +0x%zx", i);
    chk.eq_u32(a, b, what, frame);
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker ev{"tracker_fall_event"}, pe{"tracker_fall_pending"};
  uint64_t nev = 0, nsupp = 0, ndef = 0, nset = 0, npend = 0, napplied = 0;
  uint64_t modes[8] = {};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("fme_event")) {
      std::printf("%s: skipped, recorded without fall_mode_event.spec\n", dir.c_str());
      continue;
    }
    zt::SessionLines lines(dir, ev, pe);
    auto gates = rec.calls("fme_gate");
    for (auto& c : rec.calls("fme_event")) {
      const ts::Call* g = zt::inner(rec, gates, c);
      if (!g) fail("fall mode event without its gate call", c.frame);
      auto d = c.pre_dump("ev");
      SetFallModeEvent e{};
      e.suppressed = (g->post_regs().rax & 0xff) != 0;
      e.mode = ts::at<int32_t>(d, 0);
      e.arg = ts::at<int32_t>(d, 4);
      e.flip = d[8];
      e.deferred = d[9];
      Tracker t = load(c.pre_dump("trk"));
      NoHost h;
      OnSetFallModeEvent(t, h, e);
      compare(ev, t, c.post_dump("trk"), c.frame);
      nev++;
      nsupp += e.suppressed;
      ndef += !e.suppressed && e.deferred;
      if (!e.suppressed && !e.deferred) {
        nset++;
        modes[e.mode & 7]++;
      }
    }
    for (auto& c : rec.calls("fme_pending")) {
      Tracker t = load(c.pre_dump("trk"));
      napplied += t.pending != 0 && t.pendingMode != -1;
      NoHost h;
      ApplyPendingFallMode(t, h);
      compare(pe, t, c.post_dump("trk"), c.frame);
      npend++;
    }
  }
  std::printf("fall mode events %llu (%llu suppressed, %llu held, %llu applied: modes", (unsigned long long)nev,
              (unsigned long long)nsupp, (unsigned long long)ndef, (unsigned long long)nset);
  for (int m = 0; m < 8; m++)
    if (modes[m]) std::printf(" %d:%llu", m, (unsigned long long)modes[m]);
  std::printf("), held-event applies %llu (%llu with an event)\n", (unsigned long long)npend, (unsigned long long)napplied);
  return ev.report() | pe.report();
}
