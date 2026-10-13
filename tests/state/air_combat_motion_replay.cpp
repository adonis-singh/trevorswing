// Replay of AirCombatMotion (port/state/air_combat_motion.cpp) on takes recorded with re/specs/enemyreact/air_combat_motion.spec (the acm_* hooks).
//  - acm_update (0xfaacb0): the component's 0xf0 bytes before, dt (xmm1), the component after, bit for bit. The character component's answer is
//    the take's (acm_nodown, the 0x3eeea0 call inside that update; none: no such component). The owner's handle and the actor's pause are not in
//    the take: the update is run with a live owner and no pause first; a frame that only matches with the actor paused (the frames after
//    a hit: the hit pause) or with the owner gone (and then the engine's header must say removed) is counted apart and printed. The mover's height is not in the take: an update that asks for it stops the test (no take has the rate ramp on).
//  - acm_init (vf0 0xfaa1b0): the params in, the component's +0x48 .. +0xe8 after.
//  - acm_copy (0xfaa600): the hero's component (his acm_init before it in the frame) and the flags (r8d) against the params of the target's
//    acm_init that follows. (The take cannot tell whether flag 1 clears the rate ramp: the hero's ramp is "none" at every hit. Read only.)
//  - acm_curve / acm_ramp (0xfaaa00 / 0xfaa960): the node's bytes in, the curve / ramp out. The node's type is its vf1's answer, which is not in
//    the take: the type is the one of the three (two) whose output matches, and one vtable must always give the same type.
//  - acm_blend (0xfaa7b0): the component, gravity (xmm2), speed (xmm3), dt (the fifth argument), the result (al) and the step. Without a mover
//    first. A falling hero below 2 m blends faster by his mover's height, which is not in the take: such a call is explained by the height
//    in 1.5 .. 2 m that gives the take's step bit for bit, and each height found must be the last one less the last step, to a millimetre.
//  - acm_end_begin (0xfaac60): the component before and after.
// Usage: state_air_combat_motion_replay <recordings dir> [session ...]
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "msm2/air_combat_motion.h"
#include "recording.h"

using namespace msm2;

namespace {
[[noreturn]] void Die(const char* what) {
  std::fprintf(stderr, "state_air_combat_motion_replay: %s\n", what);
  std::exit(2);
}
struct Env final : AirCombatMotionEnv {
  bool owner = true, paused = false, noDown = false, mover = false;
  int removed = 0, askedNoDown = 0;
  bool OwnerAlive() override { return owner; }
  bool ActorPaused() override { return paused; }
  bool NoDown() override { return ++askedNoDown, noDown; }
  bool HasMover() override { return mover; }
  float height = -1.0f;  // below 0: not known
  float MoverHeight() override {
    if (height < 0.0f) Die("the mover's height is asked for (not in the take)");
    return height;
  }
  void Remove() override { ++removed; }
};
// A call's number counts its own hook's calls: two hooks' calls are ordered by their records' clock.
bool Before(const ts::Call& a, const ts::Call& b) { return a.pre->qpc < b.pre->qpc; }
}  // namespace

int main(int argc, char** argv) {
  ts::Checker k{"state_air_combat_motion_replay"};
  std::vector<std::string> sessions;
  for (int i = 2; i < argc; i++) sessions.push_back(argv[i]);
  if (sessions.empty()) sessions = {"dev/aircombat-1"};
  size_t updates = 0, ran = 0, endPhase = 0, noDownAsked = 0, noDownYes = 0, pausedOnly = 0, goneOnly = 0, removedByTimer = 0, inits = 0, copies = 0, curves = 0,
         curvesOff = 0, ramps = 0, blends = 0, blendsHold = 0, blendsBlend = 0, blendsNone = 0, blendsByHeight = 0, endBegins = 0;
  float lastHeight = -1.0f, lastStep = 0.0f;
  uint64_t lastHeightFrame = 0;
  std::map<uint64_t, uint32_t> curveTypes, rampTypes;
  std::string pausedFrames, goneFrames;
  for (const auto& name : sessions) {
    const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + name,
                                                  {"acm_update", "acm_nodown", "acm_init", "acm_copy", "acm_curve", "acm_ramp", "acm_blend", "acm_end_begin"});
    const auto ups = rec.calls("acm_update"), nds = rec.calls("acm_nodown"), ins = rec.calls("acm_init"), cps = rec.calls("acm_copy"),
               cvs = rec.calls("acm_curve"), rps = rec.calls("acm_ramp"), bls = rec.calls("acm_blend"), ebs = rec.calls("acm_end_begin");
    size_t ni = 0;
    for (size_t ui = 0; ui < ups.size(); ++ui) {
      const ts::Call& u = ups[ui];
      if (!u.post) Die("an update without its post record");
      const auto pre = u.pre_dump("comp"), post = u.post_dump("comp");
      if (pre.size() != 0xf0) Die("the component's dump is not 0xf0 bytes");
      const float dt = u.pre_regs().xmm_f(1);
      // the 0x3eeea0 call inside this update, if any: between its two records
      while (ni < nds.size() && Before(nds[ni], u)) ++ni;
      const bool inside = ni < nds.size() && nds[ni].post && nds[ni].pre->qpc < u.post->qpc;
      const auto run = [&](bool owner, bool paused, uint8_t* out) {
        Env e;
        e.owner = owner, e.paused = paused, e.noDown = inside && (nds[ni].post_regs().rax & 0xff);
        std::memcpy(out, pre.data(), 0xf0);
        AirCombatMotionUpdate(out, dt, e);
        return e;
      };
      uint8_t c[0xf0];
      const Env e = run(true, false, c);
      ++updates;
      if (std::memcmp(c, post.data(), 0xf0) != 0 && !inside) {
        // the two answers the take does not hold
        uint8_t g[0xf0], p[0xf0];
        run(false, false, g), run(true, true, p);
        if (!std::memcmp(p, post.data(), 0xf0)) {
          ++pausedOnly, pausedFrames += " " + std::to_string(u.frame);
          continue;
        }
        // (a removed component's header is the engine's: 0x29ba570 clears a bit of its +0x25)
        if (!std::memcmp(g + 0x48, post.data() + 0x48, 0xa8) && post[0x25] != pre[0x25]) {
          ++goneOnly, goneFrames += " " + std::to_string(u.frame);
          continue;
        }
      }
      // a removed component's header is the engine's (0x29ba570 clears its +0x25 bit): its own bytes only
      if (e.removed) k.eq_bytes({c + 0x48, 0xa8}, post.subspan(0x48), "the removed component after 0xfaacb0", u.frame);
      else k.eq_bytes({c, sizeof c}, post, "the component after 0xfaacb0", u.frame);
      if (inside) k.eq_u32(uint32_t(e.askedNoDown), 1, "0x3eeea0 asked for once inside the update", u.frame);
      if (e.removed) {
        ++removedByTimer;
        continue;
      }
      float timer;
      std::memcpy(&timer, pre.data() + 0xe0, 4);
      ++ran, endPhase += timer >= 0.0f, noDownAsked += inside, noDownYes += e.noDown;
    }
    // vf0 and the copy to the target
    for (const ts::Call& in : ins) {
      if (!in.post) Die("an init without its post record");
      const auto params = in.pre_dump("params"), post = in.post_dump("comp");
      uint8_t c[0xf0];
      std::memcpy(c, post.data(), 0xf0);
      std::memset(c + 0x48, 0xcd, 0x9e);  // +0xe6 / +0xe7 are padding
      AirCombatMotionInit(c, params.data(), ts::at<uint32_t>(post, 0xe8), ts::at<uint32_t>(post, 0xec));
      k.eq_bytes({c, sizeof c}, post, "the component after vf0 0xfaa1b0", in.frame);
      ++inits;
    }
    for (const ts::Call& cp : cps) {
      const ts::Call* hero = nullptr;
      const ts::Call* target = nullptr;
      for (const ts::Call& in : ins) {
        if (in.frame != cp.frame) continue;
        if (Before(in, cp)) hero = &in;
        else if (!target) target = &in;
      }
      if (!hero || !target) Die("a copy without the hero's init before it and the target's after it");
      uint8_t params[0x90];
      AirCombatMotionParamsForTarget(params, hero->post_dump("comp").data(), uint32_t(cp.pre_regs().r8));
      k.eq_bytes({params, sizeof params}, target->pre_dump("params"), "the target's params (0xfaa600)", cp.frame);
      ++copies;
    }
    // the config readers: the type by the output, one type a vtable
    for (const ts::Call& cv : cvs) {
      if (!cv.post) Die("a curve read without its post record");
      const auto node = cv.pre_dump("node"), out = cv.post_dump("out");
      AirCombatCurveNode n{};
      n.enabled = node[8];
      n.f10 = ts::at<float>(node, 0x10), n.f14 = ts::at<float>(node, 0x14), n.f18 = ts::at<float>(node, 0x18);
      n.f1c = ts::at<uint32_t>(node, 0x1c), n.f20 = ts::at<float>(node, 0x20);
      ++curves;
      if (!n.enabled) {
        k.eq_u32(out[0x20], 0, "a disabled node's curve is not in use", cv.frame), ++curvesOff;
        continue;
      }
      uint32_t found = 0;
      for (const uint32_t type : {0x7c95d2b7u, 0xafaab1f0u, 0xafb071d8u}) {
        uint8_t c[0x24];
        std::memcpy(c, out.data(), 0x24);
        std::memset(c, 0xcd, 0x21);
        n.type = type;
        AirCombatCurveFromNode(c, &n);
        if (!std::memcmp(c, out.data(), 0x24)) found = found ? 0xffffffff : type;
      }
      const uint64_t vt = ts::at<uint64_t>(node, 0) - rec.image_base;
      k.eq_u32(found != 0 && found != 0xffffffff, 1, "the curve is one type's output", cv.frame);
      if (!curveTypes.count(vt)) curveTypes[vt] = found;
      k.eq_u32(found, curveTypes[vt], "one vtable, one curve type", cv.frame);
    }
    for (const ts::Call& rp : rps) {
      if (!rp.post) Die("a ramp read without its post record");
      const auto node = rp.pre_dump("node"), out = rp.post_dump("out");
      AirCombatRampNode n{};
      n.f8 = ts::at<uint32_t>(node, 8), n.fc = ts::at<uint32_t>(node, 0xc);
      uint32_t found = 0;
      for (const uint32_t type : {0xd47b6d68u, 0x52e7b3ddu}) {
        uint8_t c[0xc];
        std::memcpy(c, out.data(), 0xc);
        std::memset(c, 0xcd, 9);
        n.type = type;
        AirCombatRampFromNode(c, &n);
        if (!std::memcmp(c, out.data(), 0xc)) found = found ? 0xffffffff : type;
      }
      const uint64_t vt = ts::at<uint64_t>(node, 0) - rec.image_base;
      k.eq_u32(found != 0 && found != 0xffffffff, 1, "the ramp is one type's output", rp.frame);
      if (!rampTypes.count(vt)) rampTypes[vt] = found;
      k.eq_u32(found, rampTypes[vt], "one vtable, one ramp type", rp.frame);
      ++ramps;
    }
    // the end phase
    for (const ts::Call& bl : bls) {
      if (!bl.post) Die("an end step without its post record");
      const auto comp = bl.pre_dump("comp");
      Env e;
      float out = ts::at<float>(bl.post_dump("out"), 0);
      const float want = out;
      const bool want_ok = bl.post_regs().rax & 0xff;
      if (!want_ok) out = 0.0f;
      float got = out;
      const float gravity = bl.pre_regs().xmm_f(2), speed = bl.pre_regs().xmm_f(3), dt = ts::at<float>(bl.pre_dump("stk"), 0);
      const bool ok = AirCombatMotionEndStep(comp.data(), &got, gravity, speed, dt, e);
      k.eq_u32(ok, want_ok, "0xfaa7b0's result", bl.frame);
      if (ok && want_ok && got != want && speed < 0.0f) {
        // A falling hero below 2 m blends faster by his mover's height, which is not in the take: the height in 1.5 .. 2 m that gives the take's
        // step bit for bit explains the call; the heights found must fall from call to call.
        e.mover = true;
        const auto at = [&](float h) {
          float v = got;
          e.height = h;
          AirCombatMotionEndStep(comp.data(), &v, gravity, speed, dt, e);
          return v;
        };
        float lo = 1.5f, hi = 2.0f;
        const bool rising = at(hi) > at(lo);
        for (int i = 0; i < 40 && at(lo) != want && at(hi) != want; ++i) {
          const float mid = 0.5f * (lo + hi);
          ((at(mid) < want) == rising ? lo : hi) = mid;
        }
        const float h = at(lo) == want ? lo : hi;
        k.eq_f32(at(h), want, "0xfaa7b0's step with a mover's height in 1.5 .. 2 m", bl.frame);
        // (the hero falls by the step of the frame before: the height found must be the last one less that step, to a millimetre)
        if (lastHeight > 0.0f && bl.frame == lastHeightFrame + 1)
          k.eq_u32(std::fabs((lastHeight + lastStep) - h) < 1e-3f, 1, "the mover's height found is the last one less the last step", bl.frame);
        std::fprintf(stderr, "frame %llu: the end step matches with the mover %.4f m above the ground\n", (unsigned long long)bl.frame, h);
        lastHeight = h, lastStep = want, lastHeightFrame = bl.frame, ++blendsByHeight;
      } else if (ok && want_ok) {
        k.eq_f32(got, want, "0xfaa7b0's step (without a mover)", bl.frame);
      }
      ++blends;
      !ok ? ++blendsNone : ts::at<float>(comp, 0xe0) > ts::at<float>(comp, 0xd0) ? ++blendsBlend : ++blendsHold;
    }
    for (const ts::Call& eb : ebs) {
      if (!eb.post) Die("an end phase's start without its post record");
      uint8_t c[0xf0];
      std::memcpy(c, eb.pre_dump("comp").data(), 0xf0);
      AirCombatMotionEndBegin(c, uint32_t(eb.pre_regs().rdx));
      k.eq_bytes({c, sizeof c}, eb.post_dump("comp"), "the component after 0xfaac60", eb.frame);
      ++endBegins;
    }
  }
  std::fprintf(stderr,
               "%zu updates: ran %zu (in the end phase %zu; 0x3eeea0 asked %zu, yes %zu), removed by its timer or its end %zu, matching only with the actor paused %zu, only with the owner gone (and the engine's header changed) %zu. "
               "%zu inits, %zu copies, %zu curve reads (%zu disabled), %zu ramp reads, %zu end steps (none %zu, hold %zu, blend %zu; with a mover's height found %zu), %zu end phase starts\n",
               updates, ran, endPhase, noDownAsked, noDownYes, removedByTimer, pausedOnly, goneOnly, inits, copies, curves, curvesOff, ramps, blends, blendsNone,
               blendsHold, blendsBlend, blendsByHeight, endBegins);
  std::fprintf(stderr, "paused frames:%s\nowner gone frames:%s\n", pausedFrames.c_str(), goneFrames.c_str());
  for (const auto& [vt, type] : curveTypes) std::fprintf(stderr, "curve node vtable 0x%llx: type 0x%08x\n", (unsigned long long)vt, type);
  for (const auto& [vt, type] : rampTypes) std::fprintf(stderr, "ramp node vtable 0x%llx: type 0x%08x\n", (unsigned long long)vt, type);
  if (!ran || !inits) Die("no update in the takes");
  return k.report();
}
