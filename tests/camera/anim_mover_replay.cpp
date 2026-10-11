// Replay of the anim camera mover's ported functions on a take with the camera hooks of re/specs/enemyreact/finisher_feel.spec (dev/finisher-feel-3: five
// finishers with an anim camera, 1228 mover updates, 1111 pose steps). Per update the recorded pre image of the mover (0x600 bytes) goes through the port and the
// result is compared with what the exe left:
//  vf14  (BaseVf14 + Vf14 + RayDistance): +0xac, +0xb0, +0x1a8 .. +0x1e8, +0x228 .., +0x268 .. +0x27c of the mover (the mupd post image) and the camera actor's
//        matrix after (cc_vf14 post xf). REAL: the weight spring, the node pull, the aim pull, the ray fraction arithmetic. SUPPLIED from the recording: the ray
//        (hit, fraction: cc_ray / cc_rayfrac; normal: the image), the driver position (the ray's `from`), the hero matrix (nav_hero), dt (the frame's), the global
//        scale (ts_update), the two config bytes (searched: the pair that reproduces the take).
//  look  (LookDirection, run inside the update after vf14): +0x280 .. +0x28c of the mupd post image. SUPPLIED: the hero's up (0,1,0), the driver position, the
//        collided position and normal (the image), the hero's root velocity (searched: zero or not), the synced manager gate (true).
// Usage: anim_mover_replay <recordings dir> [session, default dev/finisher-feel-3]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "msm2/anim_mover.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::animcam;

namespace {

struct Move {
  uint64_t frame;
  uint32_t key;
  const char* name;
};
const char* NameOf(uint32_t key) {
  switch (key) {
    case 0x9f92d28e: return "Kill_Heavy_v1";
    case 0x57a919eb: return "Kill_v25";
    case 0x95e7ef1d: return "Kill_v13";
    case 0x44df56fe: return "Kill_Air_To_Ground_v1";
    case 0xbecabcde: return "Kill_v23";
    case 0x7be98e31: return "Kill_v11";
  }
  return "?";
}

template <class T> T At(std::span<const uint8_t> d, size_t off) { return ts::at<T>(d, off); }

struct RayRec {
  uint64_t qpc, qpcPost;
  float from[3], to[3];
  bool hit;
  float frac;
};

struct Env final : PoseEnv {
  float node[32] = {};
  bool hasHero = true;
  float heroMat[16] = {};
  bool cfg0 = true, cfg1 = true;
  float scale = 1.0f;
  double dt = 1.0 / 60;
  Vec3 driver{};
  const RayRec* ray = nullptr;
  Vec3 normal{};
  int rays = 0;
  const float* Node() override { return node; }
  void SetNodeMatrix(const Mat4& m) override { std::memcpy(node, &m, 64); }
  void SetNodePosition(const Vec3& p) override { node[12] = p.x, node[13] = p.y, node[14] = p.z; }
  void SetLens(float) override {}
  const float* CameraNodeMatrix() override { return nullptr; }
  Vec3 BaseDriverPosition() override { return driver; }
  bool HeroExists() override { return hasHero; }
  const float* HeroMatrix() override { return heroMat; }
  bool Ray(const Vec3&, const Vec3&, float, float* frac, Vec3* n) override {
    rays++;
    if (!ray || !ray->hit) return false;
    *frac = ray->frac;
    *n = normal;
    return true;
  }
  bool Cfg(int w) override { return w ? cfg1 : cfg0; }
  float GlobalScale() override { return scale; }
  double SimDt() override { return dt; }
};

struct LookEnv final : LookDirEnv {
  Vec3 driver{}, up{0, 1, 0};
  float vx = 0, vz = 0, scale = 1;
  double dt = 1.0 / 60;
  bool Enabled() override { return true; }
  bool HeroExists() override { return true; }
  Vec3 HeroUp() override { return up; }
  bool HasAnim() override { return true; }
  bool HasSync() override { return true; }
  bool SyncOk() override { return true; }
  Vec3 DriverPosition() override { return driver; }
  void AnimVelocity(float* x, float* z) override { *x = vx; *z = vz; }
  float GlobalScale() override { return scale; }
  double SimDt() override { return dt; }
};

struct LookCase {
  Mover img;
  uint8_t want[0x14], def[0x80];
  bool hasDef;
  Vec3 driver;
  float scale;
  double dt;
  std::string move;
  uint64_t frame;
};

struct Stat {
  size_t n = 0, exact = 0, near = 0;
  double worstPos = 0, worstRot = 0;
  void add(double pos, double rot, bool isExact) {
    n++;
    exact += isExact;
    near += pos < 0.01 && rot < 0.01;
    worstPos = std::max(worstPos, pos);
    worstRot = std::max(worstRot, rot);
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 2 ? argv[2] : "dev/finisher-feel-3");
  const ts::Recording rec = ts::Recording::load(dir, {"cc_mupd", "cc_vf14", "cc_ray", "cc_rayfrac", "cc_mover", "nav_hero", "ts_update"});
  std::map<uint64_t, double> dtOf;
  for (const ts::Frame& f : rec.frames) dtOf[f.index] = f.dt_f64();
  const auto mupd = rec.calls("cc_mupd");
  const auto vf14 = rec.calls("cc_vf14");
  const auto rays = rec.calls("cc_ray");
  const auto fracs = rec.calls("cc_rayfrac");
  const auto movers = rec.calls("cc_mover");
  const auto heroes = rec.calls("nav_hero");
  const auto tsu = rec.calls("ts_update");
  std::fprintf(stderr, "%zu mupd, %zu vf14, %zu rays, %zu rayfracs, %zu mover starts, %zu hero, %zu ts_update\n", mupd.size(), vf14.size(), rays.size(), fracs.size(), movers.size(), heroes.size(), tsu.size());

  bool hasDef128 = false;
  for (const auto& d : rec.hook_by_name("cc_mupd")->dumps) hasDef128 |= d.label == "def128";
  std::vector<Move> moves;
  for (const auto& c : movers)
    if (c.post_regs().rax & 0xff) moves.push_back({c.frame, uint32_t(c.pre_regs().rdx), NameOf(uint32_t(c.pre_regs().rdx))});
  auto moveOf = [&](uint64_t frame) {
    const Move* m = nullptr;
    for (const Move& mv : moves) if (mv.frame <= frame) m = &mv;
    return m;
  };
  // ts_update: the global scale after each resolve, by qpc
  std::vector<std::pair<uint64_t, float>> scales;
  for (const auto& c : tsu) scales.push_back({c.pre->qpc, At<float>(c.post_dump("glob"), 0)});
  auto scaleAt = [&](uint64_t qpc) {
    float s = 1.0f;
    for (const auto& p : scales) {
      if (p.first > qpc) break;
      s = p.second;
    }
    return s;
  };
  std::vector<std::pair<uint64_t, const ts::Call*>> heroAt;
  for (const auto& c : heroes) heroAt.push_back({c.pre->qpc, &c});

  std::map<std::string, Stat> statA[4];
  std::vector<LookCase> looks;
  std::map<std::string, size_t> perMove;
  size_t pairs = 0, noRay = 0;
  struct Case {
    const ts::Call *mu, *v14;
  };
  std::vector<Case> cases;
  for (const auto& mc : mupd) {
    for (const auto& vc : vf14)
      if (vc.pre->tid == mc.pre->tid && vc.pre->qpc > mc.pre->qpc && vc.post->qpc < mc.post->qpc) cases.push_back({&mc, &vc});
  }
  for (const Case& cs : cases) {
    const ts::Call& v14 = *cs.v14;
    const ts::Call& mu = *cs.mu;
    const Move* mv = moveOf(v14.frame);
    const std::string mname = mv ? NameOf(mv->key) : "?";
    perMove[mname]++;
    // the ray of the update's vf14: the one inside the call
    RayRec ray{};
    bool have = false;
    for (const auto& rc : rays) {
      if (rc.pre->tid != v14.pre->tid || rc.pre->qpc < v14.pre->qpc || rc.post->qpc > v14.post->qpc) continue;
      std::memcpy(ray.from, rc.pre_dump("from").data(), 12);
      std::memcpy(ray.to, rc.pre_dump("to").data(), 12);
      ray.hit = (rc.post_regs().rax != 0);
      ray.qpc = rc.pre->qpc;
      ray.qpcPost = rc.post->qpc;
      have = true;
      break;
    }
    if (!have) {
      noRay++;
      continue;
    }
    if (ray.hit) {
      for (const auto& fc : fracs)
        if (fc.pre->tid == v14.pre->tid && fc.pre->qpc >= ray.qpcPost && fc.post->qpc <= v14.post->qpc) {
          ray.frac = fc.post_regs().xmm_f(0);
          break;
        }
    }
    pairs++;
    const auto pre = v14.pre_dump("self");
    const auto preXf = v14.pre_dump("xf");
    const auto postXf = v14.post_dump("xf");
    const auto post = mu.post_dump("self");
    Env env;
    std::memcpy(env.node, preXf.data(), 64);
    env.node[0x1c] = env.node[0x1d] = env.node[0x1e] = 1.0f;
    const ts::Call* hero = nullptr;
    for (const auto& h : heroAt) if (h.second->frame == v14.frame + 1) hero = h.second;  // nav_hero is the pre of the hero update: the camera sees the state after this frame's update
    if (hero) std::memcpy(env.heroMat, hero->pre_dump("xf").data(), 64);
    env.hasHero = hero != nullptr;
    env.scale = scaleAt(v14.pre->qpc);
    env.dt = dtOf[v14.frame];
    env.driver = {ray.from[0], ray.from[1], ray.from[2]};
    env.ray = &ray;
    env.normal = {At<float>(post, 0x274), At<float>(post, 0x278), At<float>(post, 0x27c)};
    // the four combinations of the two config bytes are all run; each is reported
    for (int cfg = 0; cfg < 4; cfg++) {
      Mover m;
      std::memcpy(m.b, pre.data(), 0x600);
      Env e2 = env;
      e2.cfg0 = cfg & 1;
      e2.cfg1 = cfg & 2;
      Vf14(m, e2);
      // the weight and spring state, the collided position and normal, the matrices the call writes
      auto cmp = [&](size_t off, size_t len) { return std::memcmp(m.b + off, post.data() + off, len) == 0; };
      const bool imgExact = cmp(0xac, 8) && cmp(0x1a8, 0x40) && cmp(0x268, 0x14);
      double pos = 0, rot = 0;
      const float* got = e2.node;
      const float* want = reinterpret_cast<const float*>(postXf.data());
      for (int i = 0; i < 16; i++) (i >= 12 && i < 15 ? pos : rot) = std::max(i >= 12 && i < 15 ? pos : rot, double(std::fabs(got[i] - want[i])));
      statA[cfg][mname].add(pos, rot, imgExact && std::memcmp(got, want, 64) == 0);
      if (cfg == 1 && rot >= 0.01 && std::getenv("DBG"))
        std::fprintf(stderr, "vf14 %s frame %llu: rot err %.4g, weight pre %g post %g got %g, flags %02x, hero %d\n", mname.c_str(), (unsigned long long)v14.frame, rot, At<float>(pre, 0xac), At<float>(post, 0xac),
                     At<float>(std::span<const uint8_t>(m.b, 0x600), 0xac), pre[0x2b8], hero != nullptr);
    }
    // LookDirection on the update's post image with the outputs restored from the pre image (evaluated below against def candidates)
    {
      LookCase lc;
      std::memcpy(lc.img.b, post.data(), 0x600);
      std::memcpy(lc.img.b + 0x280, mu.pre_dump("self").data() + 0x280, 0x14);
      std::memcpy(lc.want, post.data() + 0x280, 0x14);
      std::memset(lc.def, 0, sizeof lc.def);
      if (hasDef128) std::memcpy(lc.def, mu.pre_dump("def128").data(), 0x80);
      lc.hasDef = hasDef128;
      lc.driver = env.driver;
      lc.scale = env.scale;
      lc.dt = env.dt;
      lc.move = mname;
      lc.frame = v14.frame;
      looks.push_back(lc);
    }
  }
  std::fprintf(stderr, "%zu updates with a pose step and a ray, %zu without a ray\n", pairs, noRay);
  int bestCfg = 0;
  size_t bestScore = 0;
  for (int cfg = 0; cfg < 4; cfg++) {
    size_t score = 0;
    for (auto& kv : statA[cfg]) score += kv.second.near;
    std::fprintf(stderr, "cfg bytes (0x9937338, 0x9937339) = (%d, %d): updates within 0.01 m / 0.01 of the take's node matrix: %zu\n", cfg & 1, (cfg >> 1) & 1, score);
    if (score > bestScore) bestScore = score, bestCfg = cfg;
  }
  ts::Checker k{"anim_mover_replay"};
  std::fprintf(stderr, "vf14 with cfg (%d, %d), per move: updates / bit-exact (image + node) / within 0.01 / worst position error m / worst matrix element error\n", bestCfg & 1, (bestCfg >> 1) & 1);
  for (auto& kv : statA[bestCfg]) {
    std::fprintf(stderr, "  %-24s %4zu %4zu %4zu  %.4g  %.4g\n", kv.first.c_str(), kv.second.n, kv.second.exact, kv.second.near, kv.second.worstPos, kv.second.worstRot);
    k.eq_u32(kv.second.near + 1 >= kv.second.n, 1, ("vf14 within 0.01 on all but at most one update (the first, whose hero matrix is an approximation) of " + kv.first).c_str(), kv.second.n);
  }
  // LookDirection: the def the mover points at (+0x128, not the pick's) is dumped by this spec's `def128` (the take has it only if the zeros below are not all zero)
  bool anyDef = false;
  for (const LookCase& lc : looks) for (int i = 0; i < 0x80; i++) anyDef |= lc.def[i] != 0;
  std::fprintf(stderr, "the take dumps the mover's def at +0x128: %s\n", anyDef ? "yes" : "no (cc_mupd had no def128 dump then): LookDirection is run on fitted def candidates");
  struct Cand { float d38, d3c, d40, d44, d48, d4c, d50; };
  std::vector<Cand> cands;
  if (anyDef) cands.push_back({});
  else
    for (float a : {0.5f, 1.0f, 2.0f}) for (float b : {1.0f, 2.0f, 5.0f}) for (float w : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) cands.push_back({a, b, 10.0f, 10.0f, 100.0f, 30.0f, w});
  size_t bestExact = 0;
  Cand best{};
  for (const Cand& c : cands) {
    size_t exact = 0;
    for (const LookCase& lc : looks) {
      uint8_t def[0x80];
      if (anyDef) std::memcpy(def, lc.def, 0x80);
      else {
        std::memset(def, 0, sizeof def);
        std::memcpy(def + 0x38, &c, 7 * 4);
      }
      LookEnv le;
      le.driver = lc.driver;
      le.scale = lc.scale;
      le.dt = lc.dt;
      le.vx = 2.0f;
      Mover mm = lc.img;
      LookDirection(mm, def, le);
      exact += std::memcmp(mm.b + 0x280, lc.want, 0x14) == 0;
    }
    if (exact > bestExact) bestExact = exact, best = c;
  }
  std::map<std::string, Stat> look;
  for (const LookCase& lc : looks) {
    uint8_t def[0x80];
    if (anyDef) std::memcpy(def, lc.def, 0x80);
    else {
      std::memset(def, 0, sizeof def);
      std::memcpy(def + 0x38, &best, 7 * 4);
    }
    LookEnv le;
    le.driver = lc.driver;
    le.scale = lc.scale;
    le.dt = lc.dt;
    le.vx = 2.0f;
    Mover mm = lc.img;
    LookDirection(mm, def, le);
    double d = 0;
    for (int i = 0; i < 5; i++) d = std::max(d, double(std::fabs(At<float>(std::span<const uint8_t>(mm.b + 0x280, 0x14), 4 * i) - At<float>(std::span<const uint8_t>(lc.want, 0x14), 4 * i))));
    look[lc.move].add(d, 0, std::memcmp(mm.b + 0x280, lc.want, 0x14) == 0);
    if (std::getenv("DBG") && d > 0.001) std::fprintf(stderr, "look %s frame %llu err %.4g\n", lc.move.c_str(), (unsigned long long)lc.frame, d);
  }
  if (!anyDef)
    std::fprintf(stderr, "best fit def (+0x38 .. +0x50): %g %g %g %g %g %g %g -> %zu of %zu updates bit-exact (a FIT, not the take's values)\n", best.d38, best.d3c, best.d40, best.d44, best.d48, best.d4c, best.d50,
                 bestExact, looks.size());
  std::fprintf(stderr, "LookDirection, per move: updates / bit-exact / within 0.01 / worst error of the 5 outputs\n");
  for (auto& kv : look) std::fprintf(stderr, "  %-24s %4zu %4zu %4zu  %.4g\n", kv.first.c_str(), kv.second.n, kv.second.exact, kv.second.near, kv.second.worstPos);
  return k.report();
}
