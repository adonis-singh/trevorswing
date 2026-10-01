// Differential test of the landing predictor: every recorded PredictTrajectory 0x1455380 call from HeroStateJump
// batch A is replayed from its pre-state block. Collision results answer from the recorded Coll_GetResult calls and
// the hit accessors that follow them; the issued sweeps, rays and the probe permission must come in the recorded
// order with the recorded arguments. Compared: the result block after the call (processor +0x108).
#include <cstdio>
#include <cstring>

#include "../abilities/kids.h"
#include "msm2/landing_predictor.h"

using namespace msm2;
using namespace msm2::predict;
using ab::Kids;

namespace {

const std::set<std::string> kKids = {"sel_result", "sel_hitpos", "lp_hitflags", "pld_frac",   "lp_hitnormal",
                                     "sel_hit",    "lp_raynow",  "lp_allowed",  "pi_sweep",   "pi_ray"};
const std::set<std::string> kAccessors = {"sel_hitpos", "lp_hitflags", "pld_frac", "lp_hitnormal", "sel_hit"};

// Fields the game did not read stay at this NaN, so a port reading them mismatches.
constexpr uint32_t kUnread = 0x7fa5a5a5;

struct ReplayEnv final : PredictEnv {
  Kids& k;
  MoverClamp clamp;
  Hit hits[2];
  int slot = 0;
  uint64_t nResults = 0, nHits = 0, nRays = 0, nCasts = 0;
  ReplayEnv(Kids& k, std::span<const uint8_t> mover) : k(k) {
    clamp.f380 = st::load<float>(mover, 0x380);
    clamp.point = st::load<Vec3>(mover, 0x394);
    clamp.f45f = mover[0x45f];
    clamp.active = mover[0x460];
  }
  // The accessor calls right after a result or ray, all on that hit list.
  const Hit* Fill(uint64_t list) {
    if (!list) return nullptr;
    Hit& h = hits[slot ^= 1];
    const float unread = __builtin_bit_cast(float, kUnread);
    h = {unread, kUnread, {unread, unread, unread}, {unread, unread, unread}, kUnread};
    while (!k.desync && k.cur < k.list.size() && kAccessors.count(k.list[k.cur]->name())) {
      const st::Node* q = k.list[k.cur++];
      k.u32(q, (uint32_t)list, (uint32_t)q->pre_regs().rcx, "hit list");
      k.u32(q, 0, (uint32_t)q->pre_regs().rdx, "hit index");
      const std::string& n = q->name();
      if (n == "sel_hitpos") h.pos = st::load<Vec3>(q->post_dump("pos"));
      else if (n == "lp_hitflags") h.flags = (uint32_t)q->post_regs().rax;
      else if (n == "pld_frac") h.t = q->post_regs().xmm_f(0);
      else if (n == "lp_hitnormal") h.normal = st::load<Vec3>(q->post_dump("n"));
      else if (!q->post_regs().rax) h.key = 0;
      else {
        auto info = q->post_dump("info");
        h.key = (st::load<uint16_t>(info, 8) & 0x7ffu) << 20 | (st::load<uint32_t>(info, 0xc) & 0xfffff);
      }
    }
    return &h;
  }
  const MoverClamp* Clamp() override { return &clamp; }
  const Hit* Result(uint32_t handle) override {
    auto* q = k.take("sel_result");
    if (!q) return nullptr;
    k.u32(q, handle, st::load<uint32_t>(q->pre_dump("h")), "handle");
    nResults++;
    nHits += q->post_regs().rax != 0;
    return Fill(q->post_regs().rax);
  }
  const Hit* RayNow(const Vec3& from, const Vec3& to, uint32_t) override {
    auto* q = k.take("lp_raynow");
    if (!q) return nullptr;
    k.v3(q, from, q->pre_dump("from"), "from");
    k.v3(q, to, q->pre_dump("to"), "to");
    nRays++;
    return Fill(q->post_regs().rax);
  }
  bool CastsAllowed() override { return k.al("lp_allowed"); }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius, uint32_t) override {
    auto* q = k.take("pi_sweep");
    if (!q) return kNoHandle;
    k.v3(q, from, q->pre_dump("from"), "from");
    k.v3(q, to, q->pre_dump("to"), "to");
    k.f32(q, radius, st::load<float>(q->pre_dump("rad")), "radius");
    nCasts++;
    return st::load<uint32_t>(q->post_dump("h"));
  }
  uint32_t Ray(const Vec3& from, const Vec3& to, uint32_t) override {
    auto* q = k.take("pi_ray");
    if (!q) return kNoHandle;
    k.v3(q, from, q->pre_dump("from"), "from");
    k.v3(q, to, q->pre_dump("to"), "to");
    nCasts++;
    return st::load<uint32_t>(q->post_dump("h"));
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"predict_landing"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir, {"fn_1455380", "sel_result", "sel_hitpos", "lp_hitflags", "pld_frac",
                                         "lp_hitnormal", "sel_hit", "lp_raynow", "lp_allowed", "pi_sweep", "pi_ray"});
    if (!rec.hook_by_name("lp_allowed")) {
      std::printf("%s: no landing predictor hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    st::Tree tree(rec);
    ts::Checker chk{"predict_landing " + st::session_name(dir)};
    uint64_t nCalls = 0, nLand = 0, nResults = 0, nHits = 0, nRays = 0, nCasts = 0;
    for (auto* c : tree.calls("fn_1455380")) {
      auto stk = c->pre_dump("stk");
      if (st::load<uint64_t>(stk, 0x20)) {
        std::fprintf(stderr, "frame %llu: up vector argument not dumped\n", (unsigned long long)c->frame);
        std::abort();
      }
      PredictArgs a{};
      a.pos = st::load<Vec3>(c->pre_dump("p"));
      a.vel = st::load<Vec3>(c->pre_dump("v"));
      a.accel = st::load<float>(stk, 0x08);
      a.maxTime = st::load<float>(stk, 0x10);
      a.radius = st::load<float>(stk, 0x18);
      a.offset = st::load<float>(stk, 0x28);
      a.flags = st::load<uint32_t>(c->pre_dump("flags"));
      auto r = st::load<TrajectoryResult>(c->pre_dump("blk"));
      Kids k(*c, kKids, chk);
      ReplayEnv env(k, c->post_dump("mover"));
      PredictTrajectory(r, a, env);
      k.done();
      chk.eq_bytes({(const uint8_t*)&r, sizeof r}, c->post_dump("proc").subspan(0x108, sizeof r),
                   "PredictTrajectory result block", c->frame);
      nCalls++;
      nLand += r.hit;
      nResults += env.nResults, nHits += env.nHits, nRays += env.nRays, nCasts += env.nCasts;
    }
    std::printf("%s: %llu predictor calls (%llu landing hits, %llu results read, %llu with hits, %llu steep-hit rays, "
                "%llu casts issued)\n",
                st::session_name(dir).c_str(), (unsigned long long)nCalls, (unsigned long long)nLand,
                (unsigned long long)nResults, (unsigned long long)nHits, (unsigned long long)nRays,
                (unsigned long long)nCasts);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
