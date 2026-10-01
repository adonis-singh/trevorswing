// Differential test of the charged jump build-up: HeroTraversalTracker charge update 0xf34cb0 (every frame) and
// IsChargeReady 0xf30f00. Recorded calls are replayed from their pre-state; hooked callees answer from the
// recording in the recorded order; timers, flag bytes and the controller input byte must end bit-identical.
#include <cstdio>

#include "kids.h"
#include "msm2/abilities_charge_jump.h"

using namespace msm2;
using namespace msm2::abilities;
using ab::Kids;

namespace {

constexpr uint64_t kStateClass[6] = {0xb2503d0, 0xb248790, 0xb248220, 0xb237140, 0xb24a1f0, 0xb24ba40};

struct Env final : ChargeJumpEnv {
  Kids& k;
  uint64_t img;
  bool a0;
  uint64_t ci = 0;
  std::span<const uint8_t> ciBytes;
  PerkModifier perk{};
  std::vector<uint32_t> events;
  int hud = 0;
  Env(Kids& k, uint64_t img, bool a0) : k(k), img(img), a0(a0) {}
  bool HasA0() override { return a0; }
  void AltBinding(bool* down) override {
    if (auto* c = k.take("cj_alt")) *down = st::load<uint8_t>(c->post_dump("down")) != 0;
  }
  bool HasState() override {
    auto* c = k.take("cj_state");
    if (!c) return false;
    ci = c->post_regs().rax;
    if (ci) ciBytes = *c->dump(1, "ci");
    return ci != 0;
  }
  // IsA 0x29ba530: the class itself or one of the ancestors listed at +0x80 (count +0xe6).
  bool StateIs(ChargeJumpState s) override {
    const uint64_t target = img + kStateClass[int(s)];
    if (ci == target) return true;
    const uint8_t n = st::load<uint8_t>(ciBytes, 0xe6);
    for (uint8_t i = 0; i < n; i++)
      if (st::load<uint64_t>(ciBytes, 0x80 + 8 * i) == target) return true;
    return false;
  }
  const PerkModifier* FastChargePerk() override {
    if (k.cur >= k.list.size() || k.list[k.cur]->name() != "perk_mod") return nullptr;
    auto* c = k.take("perk_mod");
    perk = st::load<PerkModifier>(c->pre_dump("data"));
    k.f32(c, PerkModify(c->pre_regs().xmm_f(0), perk), c->post_regs().xmm_f(0), "result");
    return &perk;
  }
  void Event(uint32_t hash) override { events.push_back(hash); }
  bool GroundProbe() override { return k.al("cj_probe"); }
  void HudShow(bool) override { hud++; }
  void HudHide() override { hud++; }
};

const std::set<std::string> kKids = {"cj_alt", "cj_state", "perk_mod", "cj_probe"};
const std::set<std::string> kHooks = {"cj_charge", "cj_alt",    "cj_state",  "perk_mod",
                                      "cj_probe",  "cj_ready",  "cj_launch", "cj_dbgbind"};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"abilities_charge_jump"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("cj_state")) {
      std::printf("%s: no charge jump hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    st::Tree tree(rec, kHooks);
    ts::Checker chk{"abilities_charge_jump " + st::session_name(dir)};
    int nUpd = 0, nCharging = 0, nFull = 0, nEvents = 0, nPerk = 0, nReady = 0, nReadyTrue = 0;

    for (auto* c : tree.calls("cj_charge")) {
      auto t = st::load<ChargeJumpTimers>(c->pre_dump("timers"));
      auto flags = c->pre_dump("flags");
      uint8_t hud = flags[0], ready = flags[1];
      uint8_t input = st::load<uint8_t>(c->pre_dump("input"));
      const auto tm = st::load<ChargeJumpTmBits>(c->pre_dump("tm"));
      const auto std_ = st::load<ChargeJumpSetupHead>(c->pre_dump("cjstd"));
      const auto in_ = st::load<ChargeJumpSetupHead>(c->pre_dump("cjin"));
      Kids k(*c, kKids, chk);
      Env env(k, rec.image_base, st::load<uint64_t>(c->pre_dump("a0")) != 0);
      ChargeJumpUpdate(t, ready, hud, input, tm, std_, in_, c->pre_regs().xmm_f(1), env);
      k.done();
      const auto want = st::load<ChargeJumpTimers>(c->post_dump("timers"));
      chk.eq_bytes({(const uint8_t*)&t, sizeof t}, {(const uint8_t*)&want, sizeof want}, "charge and timers", c->frame);
      auto wf = c->post_dump("flags");
      chk.eq_u32(hud, wf[0], "tracker +0x76d", c->frame);
      chk.eq_u32(ready, wf[1], "tracker +0x76e", c->frame);
      chk.eq_u32(input, st::load<uint8_t>(c->post_dump("input")), "input +0x254e", c->frame);
      nUpd++;
      nCharging += t.charge > 0.0f;
      nFull += t.charge == 1.0f;
      nEvents += (int)env.events.size();
      nPerk += env.perk.op != 0 || env.perk.value != 0.0f;
    }

    for (auto* c : tree.calls("cj_ready")) {
      const bool r = ChargeJumpReady(st::load<float>(c->pre_dump("timers")), st::load<ChargeJumpTmBits>(c->pre_dump("tm")),
                                     st::load<ChargeJumpSetupHead>(c->pre_dump("cjstd")),
                                     st::load<ChargeJumpSetupHead>(c->pre_dump("cjin")));
      chk.eq_u32(r, c->post_regs().rax & 0xff, "IsChargeReady", c->frame);
      nReady++;
      nReadyTrue += r;
    }
    std::printf("%s: %d charge updates (%d charging, %d full, %d events, %d with the fast charge perk), "
                "%d IsChargeReady (%d true)\n",
                st::session_name(dir).c_str(), nUpd, nCharging, nFull, nEvents, nPerk, nReady, nReadyTrue);

    if (rec.hook_by_name("cj_launch")) {
      int nLaunch = 0, nApplied = 0, nBoost = 0;
      for (auto* c : tree.calls("cj_launch")) {
        struct Env final : ChargeJumpLaunchEnv {
          Kids& k;
          const st::Node& c;
          uint64_t img;
          bool boost = false;
          Env(Kids& k, const st::Node& c, uint64_t img) : k(k), c(c), img(img) {}
          bool DebugFullCharge() override {
            auto* q = k.take("cj_dbgbind");
            if (q && (uint32_t)q->post_regs().rax != 0) {
              std::fprintf(stderr, "debug charge binding is bound: record 0x1056910 for it\n");
              std::abort();
            }
            return false;
          }
          bool BoostPerk() override {
            if (st::load<uint16_t>(c.pre_dump("ncomp")) != 1024) {
              std::fprintf(stderr, "component table size differs from the dumped probe window\n");
              std::abort();
            }
            return boost = ab::component_in_window(c.pre_dump("boost"), img + 0xb6b8510);
          }
        };
        Kids k(*c, {"cj_dbgbind"}, chk);
        Env env(k, *c, rec.image_base);
        auto d = st::load<state::SwingJumpData>(c->pre_dump("data"));
        auto setups = c->pre_dump("setups");
        const bool r = ChargeJumpLaunch(d, st::load<float>(c->pre_dump("charge")), st::load<float>(c->pre_dump("blend")),
                                        c->pre_regs().xmm_f(2), st::load<ChargeJumpTmBits>(c->pre_dump("tmbits")),
                                        st::load<ChargeJumpSetup>(setups), st::load<ChargeJumpSetup>(setups, 0xa0), env);
        k.done();
        chk.eq_u32(r, c->post_regs().rax & 0xff, "launch result", c->frame);
        auto want = c->post_dump("data");
        chk.eq_bytes({(const uint8_t*)&d, sizeof d}, want.subspan(0, sizeof d), "launch SwingJumpData", c->frame);
        nLaunch++;
        nApplied += r;
        nBoost += env.boost;
      }
      std::printf("%s: %d charged-jump launches (%d applied, %d with the boost perk)\n", st::session_name(dir).c_str(),
                  nLaunch, nApplied, nBoost);
    }
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
