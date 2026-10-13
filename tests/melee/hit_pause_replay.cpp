// Replay of the HitPause component's words (port/melee/hit_pause.cpp) on a take recorded with re/specs/enemyreact/hit_pause.spec (dev/hitpause-1): every Apply
// 0x342a450 (duration xmm2, vector, freeze byte, the bytes 0xa17e880 / 0xc279cf1) and every Tick 0x342a220 (the component image before and after, dt xmm1) in call
// order, and with the take's synced manager (cc_solve, finisher_feel.spec) the freeze: on every frame whose Tick leaves the hero's pause running the hero's and the guest's clip
// times (manager +0x4c + 0x344 i + 0x330) stand still, and on the frame the Tick ends it they step again. The model is a component per actor (fresh at its first Apply, gone after its End destroyed it). An Apply's result is checked by the next Tick's pre
// image; a Tick's by its post image; the event posts 0x342a000 and the ends 0x342a070 in order, against what the port's Env raises.
// Usage: hit_pause_replay <recordings dir> <session>...
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "../common/recording.h"
#include "msm2/hit_pause.h"

using namespace msm2::hitpause;
using ts::at;

namespace {

struct ReplayEnv final : Env {
  bool disabled = false, now = true;
  std::vector<char>* events = nullptr;  // 'p' the event post, 'e' an End
  bool Disabled() override { return disabled; }
  bool ApplyNow() override { return now; }
  void ActorActivate() override {}
  void ActorDeactivate() override {}
  bool ActorActive() override { return true; }  // the take's pauses run on active actors (the apply set the flag)
  void FlagAnimController() override {}
  bool Shake(const float[3]) override { return false; }  // the take's vectors are 0: no shake
  void ResetShake() override { events->push_back('e'); }
  void Destroy() override {}
  void PostUpdate() override { events->push_back('p'); }
};

Component Image(std::span<const uint8_t> c) {
  Component k;
  k.vec[0] = at<float>(c, 0x4c), k.vec[1] = at<float>(c, 0x50), k.vec[2] = at<float>(c, 0x54);
  k.remaining = at<float>(c, 0x60);
  k.total = at<float>(c, 0x64);
  k.state = at<uint8_t>(c, 0x68);
  k.freeze = at<uint8_t>(c, 0x69) != 0;
  k.alive = true;
  return k;
}
bool Same(const Component& a, const Component& b) {
  return std::memcmp(a.vec, b.vec, 12) == 0 && std::memcmp(&a.remaining, &b.remaining, 4) == 0 && std::memcmp(&a.total, &b.total, 4) == 0 && a.state == b.state && a.freeze == b.freeze;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings dir> <session>...\n", argv[0]);
    return 2;
  }
  ts::set_game_mxcsr();
  ts::Checker ck{"hit_pause_replay"};
  for (int s = 2; s < argc; s++) {
    const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + argv[s], {"hp_apply", "hp_tick", "hp_end", "hp_post", "cc_solve"});
    struct Ev {
      const ts::CallRecord* pre;
      int kind;  // 0 apply, 1 tick, 2 end, 3 post, 4 manager solve
      const ts::Call* call;
    };
    std::vector<ts::Call> apply = rec.calls("hp_apply"), tick = rec.calls("hp_tick"), end = rec.calls("hp_end"), post = rec.calls("hp_post"), solve = rec.calls("cc_solve");
    std::vector<Ev> evs;
    for (const ts::Call& c : apply) evs.push_back({c.pre, 0, &c});
    for (const ts::Call& c : tick) evs.push_back({c.pre, 1, &c});
    for (const ts::Call& c : end) evs.push_back({c.pre, 2, &c});
    for (const ts::Call& c : post) evs.push_back({c.pre, 3, &c});
    for (const ts::Call& c : solve) evs.push_back({c.pre, 4, &c});
    std::sort(evs.begin(), evs.end(), [](const Ev& a, const Ev& b) { return a.pre < b.pre; });
    std::map<uint64_t, Component> model;
    std::vector<char> want, got;
    size_t applies = 0, ticks = 0, endTicks = 0, frozen = 0, heldChecked = 0, thawChecked = 0;
    uint64_t heroActor = 0, lastSolveFrame = ~0ull;
    float prevT[2] = {-1, -1};
    bool prevHeld = false;
    for (const Ev& e : evs) {
      const ts::Call& c = *e.call;
      if (e.kind == 4) {
        if (c.frame == lastSolveFrame) continue;  // one solve a frame
        lastSolveFrame = c.frame;
        const auto m = c.post_dump("mgr");
        const float t[2] = {at<float>(m, 0x4c + 0x330), at<float>(m, 0x4c + 0x344 + 0x330)};
        const auto h = model.find(heroActor);
        const bool held = heroActor && h != model.end() && IsPaused(h->second);
        if (held && (t[1] >= 0.0f)) {  // a synced pause: both participants stand still
          heldChecked++;
          if (std::getenv("HP_VERBOSE")) std::printf("  held frame %lu: hero %.4f (was %.4f) guest %.4f (was %.4f)\n", (unsigned long)c.frame, t[0], prevT[0], t[1], prevT[1]);
          ck.eq_f32(t[0], prevT[0], "frozen frame: the hero's clip time stands still", c.frame);
          if (prevT[1] >= 0.0f) ck.eq_f32(t[1], prevT[1], "frozen frame: the guest's clip time stands still", c.frame);
        }
        if (prevHeld && !held && prevT[1] >= 0.0f) {
          thawChecked++;
          if (std::getenv("HP_VERBOSE")) std::printf("  thaw frame %lu: hero %.4f (was %.4f)\n", (unsigned long)c.frame, t[0], prevT[0]);
          ck.eq_u32(t[0] > prevT[0], 1, "the frame the Tick ends the pause: the hero's clip time advances", c.frame);
        }
        prevHeld = held && t[1] >= 0.0f;
        prevT[0] = t[0], prevT[1] = t[1];
      } else if (e.kind == 2) got.push_back('e');
      else if (e.kind == 3) got.push_back('p');
      else if (e.kind == 0) {
        applies++;
        const uint64_t actor = c.pre_regs().rdx;
        ReplayEnv env;
        env.events = &want;
        env.now = at<uint8_t>(c.pre_dump("now"), 0) != 0;
        env.disabled = at<uint8_t>(c.pre_dump("off"), 0) != 0;
        const auto v = c.pre_dump("v");
        const float vec[3] = {at<float>(v, 0), at<float>(v, 4), at<float>(v, 8)};
        const bool freeze = at<uint8_t>(c.pre_dump("stack"), 0x28) != 0;  // the fifth argument: [rsp + 0x28] at the call
        // The hero's own pause is the one 0xaf64e0 applies (return address 0xaf663e); the target's share and the others come from other callers.
        if (at<uint64_t>(c.pre_dump("stack"), 0) == rec.image_base + 0xaf663e) heroActor = actor;
        Apply(model[actor], c.pre_regs().xmm_f(2), vec, freeze, env);
      } else {
        ticks++;
        const auto pre = c.pre_dump("c"), post = c.post_dump("c");
        const uint64_t actor = at<uint64_t>(pre, 0x10);
        auto it = model.find(actor);
        const Component recPre = Image(pre);
        if (it == model.end()) it = model.emplace(actor, recPre).first;  // a component whose Apply the take did not hook
        ck.eq_u32(Same(it->second, recPre), 1, "hp_tick: the model's component equals the image before the tick", c.frame);
        it->second = recPre;
        ReplayEnv env;
        env.events = &want;
        Tick(it->second, c.pre_regs().xmm_f(1), env);
        const bool ended = !it->second.alive;
        endTicks += ended;
        frozen += !ended && IsPaused(it->second);
        if (!ended) ck.eq_u32(Same(it->second, Image(post)), 1, "hp_tick: the component after the tick", c.frame);
        else {
          // End zeroed the vector and the remaining time, set the total to 1e-4 and the state to 0, then destroyed the component: its freed bytes are not compared but these.
          ck.eq_f32(at<float>(post, 0x60), 0.0f, "hp_tick ended: remaining 0", c.frame);
          ck.eq_f32(at<float>(post, 0x64), __builtin_bit_cast(float, 0x38d1b717u), "hp_tick ended: total 1e-4", c.frame);
          model.erase(it);
        }
      }
    }
    ck.eq_u32(want == got, 1, "the event posts and Ends in order", 0);
    std::printf("%s: %zu applies, %zu ticks (%zu ended the pause, %zu left it running), %zu event posts and Ends; freeze: %zu frozen frames and %zu thaw frames checked on the synced manager's clip times\n", argv[s], applies, ticks, endTicks, frozen, got.size(), heldChecked, thawChecked);
  }
  return ck.report();
}
