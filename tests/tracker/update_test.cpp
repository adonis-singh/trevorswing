// HeroTraversalTracker frame update 0xf2f120 (port/tracker/update.cpp, spec tracker_update.spec): every recorded
// call replayed from the 0x780-byte tracker dumped at entry and compared, all of it, with the tracker at return.
// Inputs come from the call's own dumps (HeroSwingConfig and its momentum arrays, the swing setups and their drag
// items, HeroTraversalConfig, MoverStandard, HTM +0x740..+0x807 and +0xae0). The bonus component reads (trk_bonus,
// tracker.spec), the 0x11392d0 result and the updraft volume lookup are the calls recorded inside it; the events
// 0xf35640 sends are compared with the recorded 0x2a3eea0 calls. SetMomentum 0xf33650 (trk_setmom) the same way.
// +0x104..+0x127 are written only by the ctor and 0xf331d0, which the wall-run processors (HeroStateWallRunJump vf20,
// HeroStateWallRunToLedge vf11, ...) call on their own job thread; where MSM2's post-state differs from its pre-state
// there, another thread wrote it during the call, and those words are counted, not compared.
#include <optional>

#include "update_in.h"

using namespace msm2;
using namespace msm2::tracker;
using tracker_rec::fail;

namespace {

bool concurrentWrite(std::span<const uint8_t> pre, std::span<const uint8_t> post, uint32_t off) {
  return off >= 0x104 && off < 0x128 && ts::at<uint32_t>(pre, off) != ts::at<uint32_t>(post, off);
}

struct RecHost final : UpdateHost {
  uint64_t frame = 0;
  // Component values read by 0xf2fe00 (+8) and 0xf30000 (+0xc); each run reads n of them.
  std::vector<std::optional<float>> v8, vc;
  size_t n8 = 0, nc = 0, i8 = 0, ic = 0;
  std::vector<int> feat;
  size_t ifeat = 0;
  std::optional<bool> updraft;
  uint32_t updraftId = 0;
  std::vector<uint32_t> events;
  float BonusSum(uint32_t off) override {
    auto& v = off == 8 ? v8 : vc;
    size_t& i = off == 8 ? i8 : ic;
    const size_t n = off == 8 ? n8 : nc;
    if (i + n > v.size()) fail("more bonus helper runs than recorded", frame);
    sf sum = 0.0f;
    for (size_t k = i; k < i + n; k++)
      if (v[k]) sum = sum + *v[k];
    i += n;
    return float(sum);
  }
  bool Feature5a() override {
    if (ifeat >= feat.size()) fail("0x11392d0 not recorded", frame);
    return feat[ifeat++] != 0;
  }
  bool UpdraftVolume(uint32_t* id) override {
    if (!updraft) fail("0x1024da0 not recorded", frame);
    *id = updraftId;
    return *updraft;
  }
  void Event(uint32_t hash) override { events.push_back(hash); }
};

// SetMomentum's FallMomentum: 0xf2fe00 twice (limit below +0xc08), or 0xf2fe00 once and 0xf30000 twice.
struct RecTrackerHost final : TrackerHost {
  uint64_t frame = 0;
  std::vector<std::optional<float>> v8, vc;
  size_t n8 = 0, nc = 0, i8 = 0, ic = 0;
  void FallModeTag(uint32_t) override { fail("SetMomentum tags a fall mode", frame); }
  void ReleaseEvent() override { fail("SetMomentum sends the release event", frame); }
  float BonusSum(uint32_t off) override {
    auto& v = off == 8 ? v8 : vc;
    size_t& i = off == 8 ? i8 : ic;
    const size_t n = off == 8 ? n8 : nc;
    if (i + n > v.size()) fail("more bonus helper runs than recorded", frame);
    sf sum = 0.0f;
    for (size_t k = i; k < i + n; k++)
      if (v[k]) sum = sum + *v[k];
    i += n;
    return float(sum);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"tracker_update"};
  uint64_t ncalls = 0, nblend = 0, nfixed = 0, ntracker = 0, ndecay = 0, nevents = 0, nset = 0, nsetfall = 0,
           nconcurrent = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("trk_update")) {
      std::printf("%s: skipped, recorded without tracker_update.spec\n", dir.c_str());
      continue;
    }
    zt::SessionLines lines(dir, chk);
    auto bonus = rec.calls("trk_bonus"), feats = rec.calls("trk_feat5a"), upd = rec.calls("trk_updraft"),
         evs = rec.calls("trk_upd_event");
    for (auto& c : rec.calls("trk_update")) {
      if (!c.post) continue;
      std::vector<uint8_t> trk(c.pre_dump("trk").begin(), c.pre_dump("trk").end());
      auto want = c.post_dump("trk");
      if (trk.size() != kTrackerSize || want.size() != kTrackerSize) fail("tracker dump", c.frame);

      RecHost host;
      host.frame = c.frame;
      for (auto* b : zt::inner_all(rec, bonus, c)) {
        const uint64_t ret = zt::ret_rva(rec, *b);
        const ts::Dump* d = zt::raw(rec, b->post, "comp");
        if (ret >= 0xf2fe00 && ret < 0xf2feda) host.v8.push_back(d ? std::optional(ts::at<float>(d->data, 0)) : std::nullopt);
        else if (ret >= 0xf30000 && ret < 0xf300da) host.vc.push_back(d ? std::optional(ts::at<float>(d->data, 4)) : std::nullopt);
        else fail("bonus component read from another caller", c.frame);
      }
      host.n8 = host.v8.size();
      host.nc = host.vc.size() / 3;
      for (auto* f : zt::inner_all(rec, feats, c)) host.feat.push_back(int(f->post_regs().rax & 0xff));
      auto ups = zt::inner_all(rec, upd, c);
      if (ups.size() != 1) fail("one updraft lookup per update", c.frame);
      host.updraft = ups[0]->post_regs().rax != 0;
      host.updraftId = ts::at<uint32_t>(want, 0x768);

      const UpdateIn in = tracker_rec::updateIn(rec, c);

      Update(trk.data(), host, in);

      char what[48];
      for (uint32_t off = 0; off < kTrackerSize; off += 4) {
        if (concurrentWrite(c.pre_dump("trk"), want, off)) {
          nconcurrent++;
          continue;
        }
        std::snprintf(what, sizeof what, "trk +0x%x", off);
        chk.eq_u32(ts::at<uint32_t>(trk, off), ts::at<uint32_t>(want, off), what, c.frame);
      }
      chk.eq_u32((uint32_t)(host.i8 | host.ic << 16), (uint32_t)(host.v8.size() | host.vc.size() << 16),
                 "bonus components read", c.frame);
      chk.eq_u32((uint32_t)host.ifeat, (uint32_t)host.feat.size(), "0x11392d0 calls", c.frame);
      auto rev = zt::inner_all(rec, evs, c);
      chk.eq_u32((uint32_t)host.events.size(), (uint32_t)rev.size(), "updraft events", c.frame);
      for (size_t i = 0; i < std::min(host.events.size(), rev.size()); i++)
        chk.eq_u32(host.events[i], (uint32_t)rev[i]->pre_regs().rdx, "updraft event hash", c.frame);
      ncalls++;
      const bool viaTracker = in.trackerSetup.bytes && !in.dataOverride;
      ntracker += viaTracker;
      nfixed += !viaTracker && in.tmFixedSetup;
      nblend += !viaTracker && !in.tmFixedSetup;
      ndecay += ts::at<float>(want, 0x338) < ts::at<float>(c.pre_dump("trk"), 0x338);
      nevents += rev.size();
    }

    for (auto& c : rec.calls("trk_setmom")) {
      if (!c.post) continue;
      auto pre = c.pre_dump("trk"), want = c.post_dump("trk");
      if (pre.size() != kTrackerSize || want.size() != kTrackerSize) fail("tracker dump", c.frame);
      Tracker t;
      std::memcpy(&t, pre.data(), kTrackerSize);
      RecTrackerHost host;
      host.frame = c.frame;
      for (auto* b : zt::inner_all(rec, bonus, c)) {
        const uint64_t ret = zt::ret_rva(rec, *b);
        const ts::Dump* d = zt::raw(rec, b->post, "comp");
        if (ret >= 0xf2fe00 && ret < 0xf2feda) host.v8.push_back(d ? std::optional(ts::at<float>(d->data, 0)) : std::nullopt);
        else if (ret >= 0xf30000 && ret < 0xf300da) host.vc.push_back(d ? std::optional(ts::at<float>(d->data, 4)) : std::nullopt);
        else fail("bonus component read from another caller", c.frame);
      }
      host.n8 = host.vc.empty() ? host.v8.size() / 2 : host.v8.size();
      host.nc = host.vc.size() / 2;
      const auto cfg = zt::load<MomentumConfig>(c.pre_dump(c.pre_dump("swflag")[0] ? "mcfg1" : "mcfg0"));
      const auto& r = c.pre_regs();
      SetMomentum(t, host, cfg, r.xmm_f(1), r.xmm_f(2), r.xmm_f(3), ts::at<float>(c.pre_dump("stk"), 0));
      const uint8_t* got = reinterpret_cast<const uint8_t*>(&t);
      char what[48];
      for (uint32_t off = 0; off < kTrackerSize; off += 4) {
        if (concurrentWrite(pre, want, off)) {
          nconcurrent++;
          continue;
        }
        std::snprintf(what, sizeof what, "SetMomentum trk +0x%x", off);
        chk.eq_u32(tracker_rec::rd<uint32_t>(got, off), ts::at<uint32_t>(want, off), what, c.frame);
      }
      chk.eq_u32((uint32_t)(host.i8 | host.ic << 16), (uint32_t)(host.v8.size() | host.vc.size() << 16),
                 "SetMomentum bonus components read", c.frame);
      nset++;
      nsetfall += !host.v8.empty();
    }
  }
  std::printf("tracker_setmomentum: %llu calls, %llu with FallMomentum\n", (unsigned long long)nset,
              (unsigned long long)nsetfall);
  std::printf("tracker_update: %llu calls (%llu blended, %llu fixed setup, %llu tracker setup), %llu with decay, "
              "%llu events\n",
              (unsigned long long)ncalls, (unsigned long long)nblend, (unsigned long long)nfixed,
              (unsigned long long)ntracker, (unsigned long long)ndecay, (unsigned long long)nevents);
  std::printf("tracker +0x104..+0x127 written by another thread during the call (not compared): %llu words\n",
              (unsigned long long)nconcurrent);
  return chk.report();
}
