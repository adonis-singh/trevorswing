// HeroTraversalTracker second frame update 0xf348e0 (port/tracker/frame.cpp, spec tracker_frame.spec): every recorded
// call replayed from the 0x780-byte tracker dumped at entry and compared, all of it except the audio-only bytes
// +0x404..+0x407, +0x410 and +0x411, with the tracker at return. The effects 0xf36860 and the charge update 0xf34cb0
// are replayed from their recorded tracker dumps (the charge's entry dump is compared first). The state component
// reads, the procFlags tests, the IsA answers, the dive test (JumpLocal vf19, 0x12e9910 or 0x12d3290) and the camera
// row are the calls recorded inside it; the lock 0x2a adds and releases are compared with the recorded
// HeroAbilityLock calls returning into it, the timers' releases with those returning into 0xf35280.
#include <array>
#include <map>
#include <optional>

#include "../zip/zip_common.h"
#include "msm2/tracker_frame.h"

using namespace msm2;
using namespace msm2::tracker;

namespace {

constexpr uint32_t kTrackerSize = 0x780;
constexpr uint64_t kVtHeroStateAirDrag = 0x543e970, kVtHeroStateAirTrick2 = 0x5453038;

[[noreturn]] void fail(const char* what, uint64_t frame) {
  std::fflush(stdout);
  std::fprintf(stderr, "%s (frame %llu)\n", what, (unsigned long long)frame);
  std::abort();
}

bool audioOnly(uint32_t off) { return (off >= 0x404 && off < 0x408) || off == 0x410 || off == 0x411; }

struct RecHost final : FrameHost {
  uint64_t frame = 0;
  ts::Checker* chk = nullptr;
  uint8_t* trk = nullptr;
  std::span<const uint8_t> fxPost, chargePre, chargePost;
  uint32_t cls = 0;
  std::vector<std::pair<uint32_t, bool>> flags;  // mask, answer
  size_t iflag = 0;
  bool fallFound = false;
  float fallDive = 0.0f;
  bool fallOn = false;
  std::optional<bool> beam, wrIdle, jumpDive;
  bool wrNull = false;
  std::optional<Vec3> camZ;
  int nfx = 0, ncharge = 0, nwings = 0, nbeam = 0, nwr = 0, ncam = 0;

  void AudioEvent(uint32_t, float) override {}         // sound only: no tracker field
  void AudioUpdate(float, float, uint32_t) override {}
  void Effects(float) override {
    if (fxPost.size() != kTrackerSize) fail("0xf36860 not recorded", frame);
    std::memcpy(trk, fxPost.data(), kTrackerSize);
    nfx++;
  }
  void Charge(float) override {
    if (chargePre.size() != kTrackerSize || chargePost.size() != kTrackerSize) fail("0xf34cb0 not recorded", frame);
    char what[48];
    for (uint32_t off = 0; off < kTrackerSize; off++) {
      if (audioOnly(off)) continue;
      std::snprintf(what, sizeof what, "trk before charge +0x%x", off);
      chk->eq_u32(trk[off], chargePre[off], what, frame);
    }
    for (uint32_t off = 0; off < kTrackerSize; off++)
      if (chargePre[off] != chargePost[off]) trk[off] = chargePost[off];
    ncharge++;
  }
  void WingsMesh(bool) override { nwings++; }
  uint32_t StateClass() override { return cls; }
  bool StateFlag(uint32_t mask) override {
    if (iflag >= flags.size()) fail("0x119e2a0 not recorded", frame);
    chk->eq_u32(mask, flags[iflag].first, "procFlags mask", frame);
    return flags[iflag++].second;
  }
  bool FallLocal(float* diveTime, bool* dive) override {
    *diveTime = fallDive;
    *dive = fallOn;
    return fallFound;
  }
  bool TmStateIsBeamEnter() override {
    nbeam++;
    return beam.value_or(false);
  }
  bool JumpLocalDive() override {
    if (!jumpDive) fail("HeroStateJumpLocal vf19 not recorded", frame);
    return *jumpDive;
  }
  bool SwingStateIsWallRunIdle() override {
    nwr++;
    if (wrNull) return false;
    if (!wrIdle) fail("WallRunIdle IsA not recorded", frame);
    return *wrIdle;
  }
  Vec3 CameraZ() override {
    ncam++;
    if (!camZ) fail("BasisFromDirectionY not recorded", frame);
    return *camZ;
  }
};

struct RecLock final : TimersHost {
  uint64_t frame = 0;
  std::vector<bool> bits;
  size_t ibit = 0;
  std::vector<std::pair<bool, uint32_t>> calls;  // add, index
  bool Bit802_5() override {
    if (ibit >= bits.size()) fail("TM_Bit802_5 not recorded", frame);
    return bits[ibit++];
  }
  void LockAdd(uint32_t index) override { calls.emplace_back(true, index); }
  void LockRelease(uint32_t index) override { calls.emplace_back(false, index); }
};

struct NoTrackerHost final : TrackerHost {
  void FallModeTag(uint32_t) override {}
  void ReleaseEvent() override {}
  float BonusSum(uint32_t) override { __builtin_trap(); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"tracker_frame"};
  uint64_t ncalls = 0, nfallmode = 0, nlock = 0, nstick = 0, nwall = 0, ntrick = 0, ndive = 0, nexert = 0;
  std::map<uint64_t, std::array<uint64_t, 4>> stateFlags;  // state vtable: frames, procFlags 8 / 0x10 / 0x20 set
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("trk_frame") || !rec.hook_by_name("al_add") || !rec.hook_by_name("trk_tim_bit")) {
      std::printf("%s: skipped, recorded without tracker_frame.spec, ability_lock.spec and tracker_timers.spec\n",
                  dir.c_str());
      continue;
    }
    zt::SessionLines lines(dir, chk);
    auto fxs = rec.calls("trk_fr_fx"), charges = rec.calls("trk_fr_charge"), comps = rec.calls("trk_fr_comp"),
         comps2 = rec.calls("trk_fr_comp2"), flagCalls = rec.calls("trk_fr_flags"), isas = rec.calls("trk_fr_isa"),
         dives = rec.calls("trk_fr_dive"), dives2 = rec.calls("trk_fr_dive2"), bases = rec.calls("trk_fr_basis"), bits = rec.calls("trk_tim_bit"),
         adds = rec.calls("al_add"), rels = rec.calls("al_release");
    for (auto& c : rec.calls("trk_frame")) {
      if (!c.post) continue;
      auto pre = c.pre_dump("trk"), want = c.post_dump("trk");
      if (pre.size() != kTrackerSize || want.size() != kTrackerSize) fail("tracker dump", c.frame);
      std::vector<uint8_t> trk(pre.begin(), pre.end());
      auto dbg = c.pre_dump("dbg");
      if (dbg[1] != 1) fail("debug byte 0x99c9701 is not 1", c.frame);

      RecHost host;
      host.frame = c.frame;
      host.chk = &chk;
      host.trk = trk.data();
      auto fx = zt::inner_all(rec, fxs, c);
      if (fx.size() != 1 || !fx[0]->post) fail("one 0xf36860 per frame update", c.frame);
      host.fxPost = fx[0]->post_dump("trk");
      auto ch = zt::inner_all(rec, charges, c);
      if (ch.size() != 1 || !ch[0]->post) fail("one 0xf34cb0 per frame update", c.frame);
      host.chargePre = ch[0]->pre_dump("trk");
      host.chargePost = ch[0]->post_dump("trk");
      int nstate = 0;
      bool jumpComp = false;
      uint64_t stateVt = 0, jumpVt = 0;
      auto comp = [&](const ts::Call* k) {
        const uint64_t ret = zt::ret_rva(rec, *k);
        const uint64_t p = k->post_regs().rax;
        if (ret == 0xf3395e || ret == 0xf33969) {
          nstate++;
          if (!p) return;
          const uint64_t vt = ts::at<uint64_t>(zt::raw(rec, k->post, "vt")->data, 0) - rec.image_base;
          stateVt = vt;
          host.cls = vt == kVtHeroStateAirDrag ? kClassHeroStateAirDrag
                     : vt == kVtHeroStateAirTrick2 ? kClassHeroStateAirTrick2
                                                   : 1;
        } else if (ret == 0xf33d23 || ret == 0xf33d2e) {
          if (!p) return;
          auto fl = zt::raw(rec, k->post, "fl")->data;
          host.fallFound = true;
          host.fallDive = ts::at<float>(fl, 0);
          host.fallOn = fl[8] != 0;
        } else if (ret == 0xf34a13 || ret == 0xf34a1e) {
          jumpComp = p != 0;
          if (p) jumpVt = ts::at<uint64_t>(zt::raw(rec, k->post, "vt")->data, 0) - rec.image_base;
        } else {
          fail("component lookup from another caller", c.frame);
        }
      };
      for (auto* k : zt::inner_all(rec, comps, c)) comp(k);
      for (auto* k : zt::inner_all(rec, comps2, c)) comp(k);
      if (nstate != 1) fail("one HeroStateBase lookup per frame update", c.frame);
      for (auto* k : zt::inner_all(rec, flagCalls, c)) {
        host.flags.emplace_back((uint32_t)k->pre_regs().rdx, (k->post_regs().rax & 0xff) != 0);
        auto& t = stateFlags[stateVt];
        const uint32_t mask = (uint32_t)k->pre_regs().rdx;
        if (mask == 8) t[0]++;
        t[mask == 8 ? 1 : mask == 0x10 ? 2 : 3] += host.flags.back().second;
      }
      for (auto* k : zt::inner_all(rec, isas, c)) {
        const uint64_t ret = zt::ret_rva(rec, *k);
        const bool r = (k->post_regs().rax & 0xff) != 0;
        if (ret == 0xf349d3) host.beam = r;
        else if (ret == 0xf37881) host.wrIdle = r;
        else fail("IsA from another caller", c.frame);
      }
      host.wrNull = ts::at<uint64_t>(c.pre_dump("wrs"), 0) == 0;
      auto dv = zt::inner_all(rec, dives, c);
      for (auto* k : zt::inner_all(rec, dives2, c)) dv.push_back(k);
      if (dv.size() > 1) fail("two dive tests", c.frame);
      if (!jumpComp) host.jumpDive = false;
      if (dv.size() == 1) host.jumpDive = (dv[0]->post_regs().rax & 0xff) != 0;
      if (jumpComp != (dv.size() == 1)) {
        std::fprintf(stderr, "HeroStateJumpLocal component vtable 0x%llx\n", (unsigned long long)jumpVt);
        fail("dive test vf19 and the HeroStateJumpLocal lookup disagree", c.frame);
      }
      auto bs = zt::inner_all(rec, bases, c);
      if (bs.size() > 1) fail("two stick bases", c.frame);
      if (bs.size() == 1) host.camZ = zt::vec(bs[0]->pre_dump("camz"));

      RecLock lock;
      lock.frame = c.frame;
      for (auto* b : zt::inner_all(rec, bits, c)) lock.bits.push_back((b->post_regs().rax & 0xff) != 0);
      std::vector<std::pair<size_t, std::pair<bool, uint32_t>>> recorded;  // record index, (add, index)
      for (auto* a : zt::inner_all(rec, adds, c)) {
        const uint64_t ret = zt::ret_rva(rec, *a);
        if (ret < 0xf348e0 || ret >= 0xf34cae) continue;
        chk.eq_u32((uint32_t)a->pre_regs().r8, 2, "lock add set", c.frame);
        recorded.push_back({zt::idx(rec, a->pre), {true, (uint32_t)a->pre_regs().rdx}});
      }
      for (auto* r : zt::inner_all(rec, rels, c)) {
        const uint64_t ret = zt::ret_rva(rec, *r);
        if (!((ret >= 0xf348e0 && ret < 0xf34cae) || (ret >= 0xf35280 && ret < 0xf355cc))) continue;
        chk.eq_u32((uint32_t)r->pre_regs().r8, 2, "lock release set", c.frame);
        recorded.push_back({zt::idx(rec, r->pre), {false, (uint32_t)r->pre_regs().rdx}});
      }
      std::sort(recorded.begin(), recorded.end());

      FrameIn in{};
      in.dt = c.pre_regs().xmm_f(1);
      in.cacheA0 = ts::at<uint64_t>(c.pre_dump("ca0"), 0) != 0;
      auto tmd = c.pre_dump("tm");  // HTM +0x740
      std::vector<uint8_t> tm(0x808, 0);
      std::memcpy(tm.data() + 0x740, tmd.data(), tmd.size());
      in.tm = tm.data();
      in.mover6dc = ts::at<float>(c.pre_dump("m6dc"), 0);
      std::vector<uint8_t> swcfg(0x1010, 0);
      auto sw = c.pre_dump(c.pre_dump("swflag")[0] ? "sw1" : "sw0");
      std::memcpy(swcfg.data() + 0xfa8, sw.data(), sw.size());
      in.swingCfg = swcfg.data();
      const ts::Dump* c148 = zt::raw(rec, c.pre, "c148");
      in.webSwingMode3 = c148 && c148->data[0] == 3;
      const ts::Dump* c128 = zt::raw(rec, c.pre, "c128");
      in.cache128 = c128 && ts::at<uint32_t>(c128->data, 0) != 0;

      NoTrackerHost th;
      const int32_t mode0 = ts::at<int32_t>(pre, 0x130);
      Frame(trk.data(), host, th, lock, in);

      char what[48];
      for (uint32_t off = 0; off < kTrackerSize; off++) {
        if (audioOnly(off)) continue;
        std::snprintf(what, sizeof what, "trk +0x%x", off);
        chk.eq_u32(trk[off], want[off], what, c.frame);
      }
      chk.eq_u32((uint32_t)host.iflag, (uint32_t)host.flags.size(), "0x119e2a0 calls", c.frame);
      chk.eq_u32((uint32_t)host.ncharge, 1, "charge calls", c.frame);
      chk.eq_u32((uint32_t)(host.nwr && !host.wrNull), (uint32_t)host.wrIdle.has_value(), "WallRunIdle tests",
                 c.frame);
      chk.eq_u32((uint32_t)host.ncam, (uint32_t)host.camZ.has_value(), "stick bases", c.frame);
      chk.eq_u32((uint32_t)lock.ibit, (uint32_t)lock.bits.size(), "TM_Bit802_5 calls", c.frame);
      chk.eq_u32((uint32_t)lock.calls.size(), (uint32_t)recorded.size(), "lock calls", c.frame);
      for (size_t i = 0; i < std::min(lock.calls.size(), recorded.size()); i++) {
        chk.eq_u32(lock.calls[i].first, recorded[i].second.first, "lock add or release", c.frame);
        chk.eq_u32(lock.calls[i].second, recorded[i].second.second, "lock index", c.frame);
      }
      ncalls++;
      nfallmode += ts::at<int32_t>(want, 0x130) == 3 && mode0 != 3;
      for (auto& l : lock.calls) nlock += l.second == 0x2a;
      nstick += host.ncam;
      nwall += (want[0x76c] >> 4) & 1;
      ntrick += (want[0x770] >> 4) & 1;
      ndive += want[0x770] >> 7;
      nexert += (want[0x76f] >> 5) & 1;
    }
  }
  std::printf("tracker_frame: %llu calls, %llu fall mode 3, %llu lock 0x2a calls, %llu stick updates, %llu wall run, "
              "%llu air trick, %llu dive, %llu exert\n",
              (unsigned long long)ncalls, (unsigned long long)nfallmode, (unsigned long long)nlock,
              (unsigned long long)nstick, (unsigned long long)nwall, (unsigned long long)ntrick,
              (unsigned long long)ndive, (unsigned long long)nexert);
  for (auto& [vt, t] : stateFlags)
    std::printf("  state vtable 0x%llx: %llu frames, procFlags 8 %llu, 0x10 %llu, 0x20 %llu\n", (unsigned long long)vt,
                (unsigned long long)t[0], (unsigned long long)t[1], (unsigned long long)t[2], (unsigned long long)t[3]);
  return chk.report();
}
