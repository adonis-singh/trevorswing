// The GTA host's swing kick (gta/plugin/src/msm2host/swingkick.cpp) closed loop over every recorded no-target kick.
// HeroStateMeleeTweakSync also plays other motion-warped attacks (testset/air_tricks: Miles'
// aggro_wall_attack_5m_torpedo, and Miles' own swing kick clip with the kick's move, warp window 0.297..0.604 s); a
// move is the kick when the move vf27 resolves (0xfbe2c0, +0xd0) and the warp window the OnEnter set (+0x578 end,
// +0x57c start) are the snapshot's (Peter's clip), and the others are counted, not hosted.
// The stick at the start is HTM +0x760 / +0x7d4 after the last input update 0x113d250 (ti_update) before vf27. The
// live dev/swingkick-3/4 have no input update hook; there the stick is the direction MSM2 requested the kick with
// (TransitionData +0x23 at the OnEnter, tws_enter) at full length.
// one HostSwingKick carries its state from kick to kick (the first from the snapshot's template) and answers the
// anim from the snapshot's clip tracks, the hero, mover and clock from each call's recorded dumps, and the sweeps
// from the recorded sweep results (the k-th sweep of a call gets the result MSM2 read for its k-th sweep). The
// recorded writes between calls, made by code outside the port, are applied to the host state before each call (see
// kOutside). After
// vf27, every vf30 and vf13 the state fields the port writes must equal the recorded state (floats within 1 mm or
// 1e-4 relative, the rest exact), and so must each step's displacement, direction, flag, mover flags and vertical
// limit. Not compared: the handles (move, root component, warp, sweeps), the base melee state (+0x0..+0x13b,
// +0x150..+0x453), the warp before the kick sets it up (leftovers), and the target right after vf27 (the root pose
// STAND-IN; the first step recomputes it). Also:
// The displacement and direction of the two steps where phase 1 ends (the first with the clip past the end time, and
// the next) are measured, not checked: MSM2's RootMotion there still carries the root frame alignment, the host's is
// the bare clip delta (STAND-IN).
//
//   swingkick_host <recordings> <session list> <.tssk>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>

#include "../zip/zip_common.h"
#include "swingkick.h"

using namespace msm2;
using namespace msm2::swingkick;

namespace {

// The snapshot's clip tracks as the host's KickClip (linear between the root track's frames).
struct TuningClip final : msm2host::KickClip {
  const msm2host::KickTuning& t;
  explicit TuningClip(const msm2host::KickTuning& k) : t(k) {}
  float frameAt(float x, size_t* i) const {
    const size_t n = t.root.size();
    const float f = std::fmin(std::fmax(x * t.fps, 0.0f), float(n - 1));
    *i = std::min(size_t(f), n - 2);
    return f - float(*i);
  }
  static Vec3 lerp(const Vec3& a, const Vec3& b, float k) {
    return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k};
  }
  static Quat lerp(const Quat& a, const Quat& b, float k) {
    return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k, a.w + (b.w - a.w) * k};
  }
  Vec3 rootAt(float x) const {
    size_t i;
    const float k = frameAt(x, &i);
    return lerp(t.root[i], t.root[i + 1], k);
  }
  Quat rotAt(float x) const {
    size_t i;
    const float k = frameAt(x, &i);
    return lerp(t.rootRot[i], t.rootRot[i + 1], k);
  }
  float duration() override { return t.duration; }
  msm2::launch::RootDelta delta(float t0, float t1) override {
    const Quat c = rotAt(t0), d = rotAt(t1);
    const Quat a{-c.x, -c.y, -c.z, c.w};
    const Quat q{a.w * d.x + a.x * d.w + a.y * d.z - a.z * d.y, a.w * d.y - a.x * d.z + a.y * d.w + a.z * d.x,
                 a.w * d.z + a.x * d.y - a.y * d.x + a.z * d.w, a.w * d.w - a.x * d.x - a.y * d.y - a.z * d.z};
    const Vec3 r0 = rootAt(t0), r1 = rootAt(t1);
    return {q, {r1.x - r0.x, r1.y - r0.y, r1.z - r0.z}};
  }
  Vec3 rootTotal() override { return t.root.back(); }
  Vec3 sync(float x) override {
    size_t i;
    const float k = frameAt(x, &i);
    return lerp(t.sync[i], t.sync[i + 1], k);
  }
  void window(float* start, float* end) override {
    std::memcpy(start, t.state + 0x57c, 4);
    std::memcpy(end, t.state + 0x578, 4);
  }
  uint32_t tag(uint32_t) override { return t.tag; }
  float windupDamp() override { return t.windupDamp; }
  bool rateLocked() override { return t.rateLocked; }
};

// Peter's SwingKick move +0xd0 (spiderman_default.wam.nodegraph: kSwingKick 0x800 | 0x20000).
constexpr uint32_t kSwingKickMove = 0x20800;

const char* kKeep[] = {"tws_update", "tws_motion", "tws_exit", "sk_sweep", "sk_sweephit", "sk_hitpos", "sk_movervel",
                        "sk_move", "ti_update", "tws_enter"};

struct Err {
  double max = 0;
  uint64_t n = 0, exact = 0;
};
std::map<std::string, Err> g_err;
std::map<std::string, uint64_t> g_fail;  // failed checks by what

bool eq(ts::Checker& chk, uint32_t got, uint32_t want, const char* what, uint64_t frame) {
  if (got != want && ++g_fail[what] <= 3)
    std::printf("  first %s frame %llu: got %08x want %08x\n", what, (unsigned long long)frame, got, want);
  return chk.eq_u32(got, want, what, frame);
}

void near(ts::Checker& chk, float got, float want, const char* group, const char* what, uint64_t frame) {
  Err& e = g_err[group];
  const double d = std::fabs(double(got) - double(want));
  e.n++;
  e.exact += __builtin_bit_cast(uint32_t, got) == __builtin_bit_cast(uint32_t, want);
  if (std::isfinite(d)) e.max = std::fmax(e.max, d);
  const bool ok = d <= 1e-3 || d <= 1e-4 * std::fabs(double(want)) || (std::isnan(got) && std::isnan(want));
  if (!ok && ++g_fail[what] <= 3)
    std::printf("  first %s frame %llu: got %.6g want %.6g\n", what, (unsigned long long)frame, got, want);
  chk.eq_f32(ok ? want : got, want, what, frame);
}
void near_vec(ts::Checker& chk, const Vec3& got, const Vec3& want, const char* group, const char* what, uint64_t f) {
  near(chk, got.x, want.x, group, what, f);
  near(chk, got.y, want.y, group, what, f);
  near(chk, got.z, want.z, group, what, f);
}

// State byte ranges written between calls by code outside the port: the base melee heading, +0x454, vf35 0x1257890's
// platform follow of target, dir and start, the hunter's anchor (+0x530) and +0x570 (0x125af80), and the locator from
// a KickLocator outside the step.
const std::pair<size_t, size_t> kOutside[] = {{0x144, 0x150}, {0x454, 0x455}, {0x50c, 0x53c}, {0x554, 0x560},
                                              {0x570, 0x574}};

void measure(const char* group, const Vec3& got, const Vec3& want) {
  Err& e = g_err[group];
  for (int i = 0; i < 3; ++i) {
    const float g = (&got.x)[i], w = (&want.x)[i];
    e.n++;
    e.exact += __builtin_bit_cast(uint32_t, g) == __builtin_bit_cast(uint32_t, w);
    e.max = std::fmax(e.max, std::fabs(double(g) - double(w)));
  }
}

// Byte offsets of the state compared exactly (the rest of the compared range is floats).
bool exact_word(size_t o) {
  static const std::set<size_t> words = {0x13c, 0x56c, 0x570, 0x574, 0x594, 0x5c0};
  return words.count(o) != 0;
}
bool skipped(size_t o, bool begin, bool warped) {
  if (o < 0x13c || o == 0x140 || (o >= 0x150 && o < 0x454) || o == 0x458) return true;  // base state, handles
  if (o >= 0x45c && o < 0x468) return true;                                                // warp handles
  if (!warped && o >= 0x468 && o < 0x4fc) return true;  // the previous kick's (or another session's) warp
  if (o >= 0x4fc && o < 0x50c) return true;                                                // sweep handles
  if (o == 0x5bc) return true;                                                             // pad
  if (begin && o >= 0x50c && o < 0x518) return true;                                       // target (STAND-IN)
  return false;
}

void eq_state(ts::Checker& chk, const TweakSync& got, std::span<const uint8_t> want, uint64_t frame, bool begin,
              bool warped) {
  const std::span<const uint8_t> g{(const uint8_t*)&got, sizeof got};
  for (size_t o = 0; o < sizeof got; o += 4) {
    if (skipped(o, begin, warped)) continue;
    char what[32];
    std::snprintf(what, sizeof what, "state +0x%03zx", o);
    if (o == 0x454) {
      eq(chk, g[o] & 0xa0, want[o] & 0xa0, what, frame);  // bits 5 (warp end) and 7 (base exit)
    } else if (o == 0x560 || o == 0x5c4) {
      eq(chk, ts::at<uint32_t>(g, o) & 0xffffff, ts::at<uint32_t>(want, o) & 0xffffff, what, frame);
    } else if (o == 0x45c + 0x9c) {
      eq(chk, ts::at<uint32_t>(g, o), ts::at<uint32_t>(want, o), what, frame);
    } else if (exact_word(o)) {
      eq(chk, ts::at<uint32_t>(g, o), ts::at<uint32_t>(want, o), what, frame);
    } else {
      near(chk, ts::at<float>(g, o), ts::at<float>(want, o), o >= 0x45c && o < 0x4fc ? "warp" : "state", what, frame);
    }
  }
}

// A recorded sweep and the result MSM2 read for its handle on a later frame.
struct Sweep {
  Vec3 from, to;
  float radius;
  bool hit;
  Vec3 pos;
};

struct RecWorld final : msm2host::World {
  ts::Checker& chk;
  std::vector<const Sweep*> q;
  size_t at = 0;
  uint64_t frame = 0;
  explicit RecWorld(ts::Checker& c) : chk(c) {}
  void gather(Vec3, float, std::vector<msm2host::Volume>&) override { std::abort(); }
  bool ray(Vec3, Vec3, msm2host::RayHit&) override { std::abort(); }
  Mat4 entityTransform(int) override { std::abort(); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override { std::abort(); }
  bool sweep(Vec3 a, Vec3 b, float r, msm2host::RayHit& h) override {
    if (at >= q.size()) {
      eq(chk, 1, 0, "host sweep without a recorded one", frame);
      return false;
    }
    const Sweep& s = *q[at++];
    near_vec(chk, a, s.from, "sweep", "sweep from", frame);
    near_vec(chk, b, s.to, "sweep", "sweep to", frame);
    near(chk, r, s.radius, "sweep", "sweep radius", frame);
    h.pos = s.pos;
    return s.hit;
  }
  bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
  void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
};

}  // namespace

// The kick's hunter and web line manager calls: the replay compares the TweakSync alone (the hunter and the web line
// have their own replays, swingkick_hunter_replay and webline_events_replay); the hunter's writes to the state come from
// the recording (kOutside).
struct NoWeb final : msm2host::KickWebCalls {
  void AimPoint(const Vec3&, float, float) override {}
  void AimTarget(uint32_t, float, float) override { throw std::logic_error("swingkick_host: no target kicks here"); }
  void HuntReset() override {}
  bool HuntResult(Vec3*) override { throw std::logic_error("swingkick_host: the web point is not replayed here"); }
  void SetPoint(const Vec3&, int32_t) override { throw std::logic_error("swingkick_host: the web point is not replayed here"); }
  void MeleeExit() override {}
  void MeleeEnter() override {}
};

int main(int argc, char** argv) {
  NoWeb web;
  if (argc != 4) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"swingkick_host"};
  std::set<std::string> keep(std::begin(kKeep), std::end(kKeep));
  uint64_t kicks = 0, steps = 0, exits = 0, full = 0, aligns = 0, totalOthers = 0, damages = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir, keep);
    if (!rec.hook_by_name("sk_sweephit")) {
      std::printf("%s: skipped, recorded without the swing kick replay hooks\n", dir.c_str());
      continue;
    }
    msm2host::HostSwingKick host;
    const std::unique_ptr<msm2host::KickTuning> tuning = msm2host::loadKickTuning(argv[3]);
    TuningClip clip(*tuning);
    const auto moveCalls = rec.calls("sk_move");
    const auto sweepCalls = rec.calls("sk_sweep"), hitCalls = rec.calls("sk_sweephit"), posCalls = rec.calls("sk_hitpos");
    const auto velCalls = rec.calls("sk_movervel");
    const bool inputHook = rec.hook_by_name("ti_update") != nullptr;
    const auto stickCalls = rec.calls(inputHook ? "ti_update" : "tws_enter");
    // Each sweep's result: the first sweephit on its handle after it (and the hit position read right after).
    std::map<const ts::Call*, Sweep> sweeps;
    {
      size_t pi = 0;
      std::vector<std::pair<const ts::Call*, std::pair<bool, Vec3>>> hits;
      for (auto& c : hitCalls) {
        const bool hit = c.post_regs().rax != 0;
        Vec3 p{};
        if (hit) {
          while (pi < posCalls.size() && zt::idx(rec, posCalls[pi].pre) < zt::idx(rec, c.post)) pi++;
          if (pi < posCalls.size()) p = zt::vec(posCalls[pi].post_dump("p"));
        }
        hits.push_back({&c, {hit, p}});
      }
      for (auto& c : sweepCalls) {
        Sweep s{zt::vec(c.pre_dump("from")), zt::vec(c.pre_dump("to")), ts::at<float>(c.pre_dump("stk"), 0x30), false, {}};
        const uint32_t h = ts::at<uint32_t>(c.post_dump("h"), 0);
        for (auto& [hc, r] : hits)
          if (zt::idx(rec, hc->pre) > zt::idx(rec, c.post) && ts::at<uint32_t>(hc->pre_dump("h"), 0) == h) {
            s.hit = r.first;
            s.pos = r.second;
            break;
          }
        sweeps[&c] = s;
      }
    }
    struct Outer {
      int kind;  // 0 begin, 1 step, 2 exit
      const ts::Call* c;
    };
    std::vector<Outer> outers;
    const auto ups = rec.calls("tws_update"), mos = rec.calls("tws_motion"), exs = rec.calls("tws_exit");
    for (auto& c : ups) outers.push_back({0, &c});
    for (auto& c : mos) outers.push_back({1, &c});
    for (auto& c : exs) outers.push_back({2, &c});
    std::sort(outers.begin(), outers.end(),
              [&](const Outer& a, const Outer& b) { return zt::idx(rec, a.c->pre) < zt::idx(rec, b.c->pre); });
    RecWorld world(chk);
    std::span<const uint8_t> prevPost;
    bool warped = false;  // the host's kick has set up its warp
    bool hosted = false;  // the current TweakSync move is the snapshot's kick
    size_t others = 0;
    const msm2host::KickTuning& tun = *tuning;
    for (const Outer& o : outers) {
      const ts::Call& c = *o.c;
      if (o.kind == 0) {
        const auto moves = zt::inner_all(rec, moveCalls, c);
        const uint32_t move = moves.empty() ? 0 : ts::at<uint32_t>(moves[0]->post_dump("m"), 0);
        const auto entry = c.pre_dump("this");
        const float end = ts::at<float>(entry, 0x578), start = ts::at<float>(entry, 0x57c);
        const float kickEnd = ts::at<float>(tun.state, 0x578), kickStart = ts::at<float>(tun.state, 0x57c);
        hosted = move == kSwingKickMove && end == kickEnd && start == kickStart;
        if (!hosted) {
          std::printf("  frame %llu: move %08x window %.4g..%.4g, not the kick's %08x %.4g..%.4g\n",
                      (unsigned long long)c.frame, move, start, end, kSwingKickMove, kickStart, kickEnd);
          others++;
        }
      }
      if (!hosted) continue;
      if (o.kind != 0 && !prevPost.empty()) {
        const auto pre = c.pre_dump("this");
        uint8_t* st = (uint8_t*)&host.state();
        for (auto [a, b] : kOutside)
          for (size_t i = a; i < b; ++i)
            if (pre[i] != prevPost[i]) st[i] = pre[i];
      }
      prevPost = c.post_dump("this");
      world.frame = c.frame;
      world.q.clear();
      world.at = 0;
      for (const ts::Call* s : zt::inner_all(rec, sweepCalls, c)) world.q.push_back(&sweeps.at(s));
      msm2host::KickFrame f{};
      f.web = &web;
      f.clip = &clip;
      f.deliverDamage = [&] { damages++; };
      f.endMove = [] {};
      const auto clock = c.pre_dump("clock");
      f.now = ts::at<double>(clock, 0);
      if (o.kind != 2) {
        f.hero = zt::load<Mat4>(c.pre_dump("xf"));
        const auto mv = c.pre_dump("mv");
        f.mover = {zt::vec(mv, 0x2bc), ts::at<float>(mv, 0x450), zt::vec(mv, 0x2ec), ts::at<float>(mv, 0x6dc)};
        const auto vel = zt::inner_all(rec, velCalls, c);
        f.moverVel = vel.empty() ? Vec3{NAN, NAN, NAN} : zt::vec(vel[0]->post_dump("v"));
      }
      if (o.kind == 0) {
        const ts::Call* in = nullptr;
        for (auto& s : stickCalls)
          if (zt::idx(rec, s.pre) < zt::idx(rec, c.pre)) in = &s;
        if (!in) throw std::runtime_error("no input update or OnEnter before the kick");
        if (inputHook) {
          const auto tm = in->post_dump("tm");
          f.stick = zt::vec(tm, 0x760);
          f.stickMag = ts::at<float>(tm, 0x7d4);
        } else {
          f.stick = zt::vec(in->pre_dump("td"), 0x23);
          f.stickMag = 1.0f;
        }
        host.beginRecorded(f, world, c.post_dump("this"), kSwingKickMove);  // the OnEnter: swingkick_replay
        warped = host.state().phase != 0;
        kicks++;
      } else if (o.kind == 1) {
        f.dt = ts::at<float>(c.pre_dump("stk"), 0x28);
        const bool warping = host.state().phase == 1, ending = warping && (host.state().flags & 4);
        const msm2host::KickMotion m = host.step(f, world);
        warped = warped || host.state().phase != 0;
        eq_state(chk, host.state(), c.post_dump("this"), c.frame, false, warped);
        if (ending || (warping && (host.state().flags & 4))) {
          measure("align", m.disp, zt::vec(c.post_dump("disp")));
          measure("align", m.dir, zt::vec(c.post_dump("dir")));
          aligns++;
        } else {
          near_vec(chk, m.disp, zt::vec(c.post_dump("disp")), "motion", "displacement", c.frame);
          near_vec(chk, m.dir, zt::vec(c.post_dump("dir")), "motion", "direction", c.frame);
        }
        eq(chk, m.flag, ts::at<uint8_t>(c.post_dump("flag"), 0) != 0, "flag", c.frame);
        eq(chk, ts::at<uint32_t>(c.pre_dump("mv"), 0x77c) & m.moverKeep, ts::at<uint32_t>(c.post_dump("mv"), 0x77c),
                   "mover flags", c.frame);
        if (m.vyLimitSet) near(chk, m.vyLimit, ts::at<float>(c.post_dump("mv"), 0x718), "motion", "vertical limit", c.frame);
        steps++;
      } else {
        if (host.clipTime() >= 1.7f) full++;
        host.exit(f, world);
        eq_state(chk, host.state(), c.post_dump("this"), c.frame, false, warped);
        exits++;
      }
      eq(chk, uint32_t(world.at), uint32_t(world.q.size()), "sweeps issued", c.frame);
    }
    std::printf("%s: %zu TweakSync moves (%zu other than the kick, not hosted), %zu steps, %zu exits\n", dir.c_str(),
                ups.size(), others, mos.size(), exs.size());
    totalOthers += others;
  }
  std::printf("swingkick_host: %llu kicks, %llu steps (%llu at the end of phase 1), %llu exits (%llu full length); "
              "%llu other TweakSync moves not hosted; %llu damage deliveries\n",
              (unsigned long long)kicks, (unsigned long long)steps, (unsigned long long)aligns,
              (unsigned long long)exits, (unsigned long long)full, (unsigned long long)totalOthers,
              (unsigned long long)damages);
  for (auto& [g, e] : g_err)
    std::printf("  %-7s %llu floats, %llu bit-exact, max |error| %.3g\n", g.c_str(), (unsigned long long)e.n,
                (unsigned long long)e.exact, e.max);
  for (auto& [w, n] : g_fail) std::printf("  failed %-45s %llu\n", w.c_str(), (unsigned long long)n);
  return chk.report();
}
