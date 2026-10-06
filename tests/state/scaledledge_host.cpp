// GTA host HeroStateScaledAnimToLedge (gta/plugin/src/msm2host/scaledledge.{h,cpp}) on Linux.
// 1. Clip reads: every recorded processor OnEnter (harness/hook/specs/testset/scaled_ledge.spec) against the host
//    hero graph (GraphSwingAnim(data/anim/graph)): the clip exists, its length, the five config events (0x430d2232,
//    0x4ca735f3, 0x3425fd39, 0x2bb08463, 0xafea2dde: event time, -1 without), the sync bone 0xbc899af4 at the
//    sample times (translation; the replay plays no clip, so the host samples the resident frames, as MSM2 did on
//    every recorded sample of a clip with a bulk part: its record's +0xb0 was null, sal_proc_clipcmd) and the whole
//    root translation 0x28cbd40. Checked for the TransitionLedgeGrab
//    clips the host serves; the other requesters' clips (free-run mount 0x8c, SprintMount 0xa0) are printed. Their
//    vault clips blend on Vault_Distance 0x76830dab, which SprintMount sets after these reads and which stays on the
//    graph: the recorded SetVars (sprint_mount.spec smp_var, smd_var) are replayed in record order, 0 at each session
//    start.
// 2. Runs: every 97th LS LedgePath (data/gta/ledgepaths/gta_ledgepaths.tslp) at t = 0.5, both flags, the hero
//    0.5 m out along the ledge normal facing the wall, at the height difference each TransitionLedgeGrab clip is
//    picked for, the request built by LedgeGrabRequestData with the tuning snapshot's type id. Frames at 30 Hz:
//    enter() and motion() on the first, then graph frameStart, check(), motion() (the hero moves by the step and
//    turns to the facing). No collision
//    (every sweep is clear). A LedgeVault exit runs HostLedgeVault on the request: enter() and motion(), then
//    frameStart, check(), motion(); the driver's GroundJump and Run decline, Idle takes the exit. The ScaledLedgeExits
//    (wall run, free-run launch, jump down) decline and are counted.
// Checked: the clip reads (lengths and events exact, bone and root within 1 mm); every run leaves within 6 s with no
// host query throwing; on clips with a sample time (SyncedAnimConnectEvent 0x2bb08463) the sync bone is within
// 0.15 m of the ledge point on the first frame at or past it, sampled with the bulk parts the OnEnter had (the
// processor maps that bone onto the ledge); every
// camera position vf19 sets (on a camera curve for the path5 picks, request +0x65) is within 10 m of the ledge point;
// every LedgeVault leaves within 6 s with the hero within 1 mm of the vault height (the request's vault point, or
// the ledge point's when that is zero).
// Printed: entries, runs, the exits.
// Usage: scaledledge_host <recordings> <test set> <file.tslp> <ledgegrab.tslg> <data/anim/graph>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <unordered_set>
#include <stdexcept>
#include <utility>

#include "ledgegrab.h"
#include "ledgevault.h"
#include "ledgeworld.h"
#include "msm2/animgraph.h"
#include "msm2/ledge.h"
#include "scaledledge.h"
#include "swing_anim_graph.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;
namespace ag = msm2::animgraph;

namespace {

constexpr uint32_t kSyncBone = 0xbc899af4;
constexpr uint32_t kSampleEvent = 0x2bb08463;  // SyncedAnimConnectEvent
constexpr uint32_t kVaultDistance = 0x76830dab;

float len(Vec3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

// TransitionLedgeGrab's clips (port/state/ledge_grab.cpp) and the height difference each is picked at.
struct Pick {
  uint32_t anim, second;
  bool jump, scale, path5;
  float dy;
};
constexpr Pick kPicks[] = {{0x8753d1dc, 0x733000ca, true, false, false, 4.0f},
                           {0x96c2951a, 0x2ac33e5c, false, true, true, 3.0f},
                           {0x95da7c6d, 0x2ac33e5c, false, true, false, 3.0f},
                           {0x8fd9a45b, 0x2f0fd49d, false, true, true, 1.6f},
                           {0x8cc14d2c, 0x2f0fd49d, false, true, false, 1.6f},
                           {0xb6fab778, 0xdf4d0c3b, false, false, false, 0.8f}};

bool Served(uint32_t cls) {
  for (const Pick& p : kPicks)
    if (p.anim == cls) return true;
  return false;
}

struct ClipReads {
  int entries = 0, noClip = 0, missing = 0, lengthBad = 0, configs = 0, configBad = 0, samples = 0, roots = 0;
  int bulkRecorded = 0, bulkIn = 0;  // samples with their clip record (sal_proc_clipcmd), of those with +0xb0 set
  float boneErr = 0.0f, rootErr = 0.0f;
  int failures() const { return missing + lengthBad + configBad + (boneErr > 1e-3f) + (rootErr > 1e-3f); }
  void print(const char* what) const {
    std::fprintf(stderr, "%s: %d processor OnEnters (%d without a clip), %d missing classes, %d length mismatches, "
                 "%d/%d events mismatched, bone %d samples max %.2g m (%d with the clip record, bulk part in on %d), "
                 "root %d max %.2g m\n", what, entries, noClip, missing, lengthBad, configBad, configs, samples, boneErr,
                 bulkRecorded, bulkIn, roots, rootErr);
  }
};

void flatten(const st::Node& n, std::vector<const st::Node*>& out) {
  for (const st::Node* k : n.kids) {
    if (k->name() == "sal_pclip")
      flatten(*k, out);
    else
      out.push_back(k);
  }
}

void clipReads(const st::Node& on, msm2host::GraphSwingAnim& anim, ClipReads& served, ClipReads& other) {
  std::vector<const st::Node*> seq;
  flatten(on, seq);
  ag::Graph& g = anim.heroGraph();
  const ag::Instance* in = nullptr;
  uint32_t cls = 0;
  ClipReads* rp = &other;
  for (const st::Node* k : seq)
    if (k->name() == "sal_proc_cliph" && Served(uint32_t(k->pre_regs().r8))) rp = &served;
  ClipReads& r = *rp;
  r.entries++;
  for (const st::Node* k : seq) {
    const std::string n = k->name();
    if (n == "sal_proc_cliph") {
      cls = uint32_t(k->pre_regs().r8);
      in = g.data().classes.count(cls) ? &g.Probe(cls) : nullptr;
    } else if (n == "sal_proc_lookup") {
      if (!k->post_regs().rax) {
        r.noClip++;
        if (in) {
          std::fprintf(stderr, "frame %llu: class %08x has no clip in MSM2\n", (unsigned long long)on.frame, cls);
          r.missing++;
        }
        in = nullptr;
        continue;
      }
      if (!in) {
        std::fprintf(stderr, "frame %llu: class %08x not in the hero graph\n", (unsigned long long)on.frame, cls);
        r.missing++;
        continue;
      }
      const float want = st::load<float>(k->post_dump("inst"), 0x10);
      if (in->duration != want) {
        std::fprintf(stderr, "frame %llu: clip %08x length %g, recorded %g\n", (unsigned long long)on.frame,
                     in->cls->hash(), in->duration, want);
        r.lengthBad++;
      }
    } else if (!in) {
      continue;
    } else if (n == "sal_proc_config") {
      const uint32_t hash = uint32_t(k->pre_regs().rdx);
      const auto e = g.FirstEvent(*in, hash);
      const float got = e ? e->time : -1.0f, want = k->post_regs().xmm_f(0);
      r.configs++;
      if (std::fabs(got - want) > 1e-5f) {
        std::fprintf(stderr, "frame %llu: clip %08x event %08x at %g, recorded %g\n", (unsigned long long)on.frame,
                     in->cls->hash(), hash, got, want);
        r.configBad++;
      }
    } else if (n == "sal_proc_sample") {
      // The host samples a clip it has not played with the resident frames (GraphSwingAnim::jointPosition); this
      // replay plays none. The recorded clip record says whether MSM2's bulk part was in.
      for (const st::Node* c : k->kids)
        if (c->name() == "sal_proc_clipcmd") {
          r.bulkRecorded++;
          r.bulkIn += st::load<uint64_t>(c->pre_dump("rec"), 0xb0) != 0;
        }
      ag::Instance at = *in;
      at.phase = at.prevPhase = k->pre_regs().xmm_f(3) / at.duration;
      const Vec3 got = anim.jointPosition(at, kSyncBone);
      const Mat4 want = st::load<Mat4>(k->post_dump("out"));
      const float err = len(sub(got, {want.r[3].x, want.r[3].y, want.r[3].z}));
      if (err > 1e-3f)
        std::fprintf(stderr, "frame %llu: clip %08x bone at %g (%.3f %.3f %.3f), recorded (%.3f %.3f %.3f)\n",
                     (unsigned long long)on.frame, cls, k->pre_regs().xmm_f(3), got.x, got.y, got.z, want.r[3].x,
                     want.r[3].y, want.r[3].z);
      r.boneErr = std::max(r.boneErr, err);
      r.samples++;
    } else if (n == "sal_proc_rootm") {
      const Vec3 got = anim.rootMotion(*in, 0.0f, 1e6f).t;
      const Vec3 want = st::load<Vec3>(k->post_dump("out"), 0x14);
      const float err = len(sub(got, want));
      if (err > 1e-3f)
        std::fprintf(stderr, "frame %llu: clip %08x root (%.3f %.3f %.3f), recorded (%.3f %.3f %.3f)\n",
                     (unsigned long long)on.frame, cls, got.x, got.y, got.z, want.x, want.y, want.z);
      r.rootErr = std::max(r.rootErr, err);
      r.roots++;
    }
  }
}

struct ClearWorld final : msm2host::World {
  void gather(Vec3, float, std::vector<msm2host::Volume>&) override {}
  bool ray(Vec3, Vec3, msm2host::RayHit&) override { return false; }
  bool sweep(Vec3, Vec3, float, msm2host::RayHit&) override { return false; }
  bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
  void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
  Mat4 entityTransform(int) override { throw std::logic_error("no entities"); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

struct Camera final : msm2host::ScaledLedgeCamera {
  Vec3 start{}, ledge{};
  int moves = 0;
  float far = 0.0f;  // largest camera distance from the ledge point (NaN stays)
  Vec3 enter(bool) override { return start; }
  void blend(float) override {}
  void exit() override {}
  void move(const Vec3& p) override {
    moves++;
    const float d = len(sub(p, ledge));
    if (!(d <= far)) far = d;
  }
};

const char* ExitName(msm2host::ScaledLedgeExit e) {
  switch (e) {
    case msm2host::ScaledLedgeExit::None: return "none";
    case msm2host::ScaledLedgeExit::BeamIdle: return "BeamIdle";
    case msm2host::ScaledLedgeExit::LedgeVault: return "LedgeVault";
    case msm2host::ScaledLedgeExit::OverLedge: return "OverLedge";
    case msm2host::ScaledLedgeExit::ScaledLedge: return "ScaledLedge";
    case msm2host::ScaledLedgeExit::Fall: return "Fall";
  }
  return "?";
}

struct LedgeExits final : msm2host::ScaledLedgeExits {
  int wallRuns = 0, sprintMounts = 0, jumpDowns = 0;
  bool wallRun() override { return ++wallRuns, false; }
  bool sprintMount() override { return ++sprintMounts, false; }
  bool jumpDown(const JumpDownParams&) override { return ++jumpDowns, false; }
};

struct VaultExits final : msm2host::LedgeVaultExits {
  const char* taken = nullptr;
  bool groundJump() override { return false; }
  bool run() override { return false; }
  bool idle() override { return taken = "idle", true; }
};

struct VaultCamera final : msm2host::LedgeVaultCamera {
  void enter() override {}
  void exit() override {}
};

// MoverStandard +0x154 bit 0 and +0x77c bits 0xa0.
std::pair<uint32_t, uint32_t> MoverFlags(const uint8_t* mover) {
  uint32_t a, b;
  std::memcpy(&a, mover + 0x154, 4);
  std::memcpy(&b, mover + 0x77c, 4);
  return {a & 1u, b & 0xa0u};
}

Mat4 Facing(Vec3 p, Vec3 f) {
  const float k = 1.0f / std::sqrt(f.x * f.x + f.z * f.z);
  f = {f.x * k, 0.0f, f.z * k};
  return {{{f.z, 0, -f.x, 0}, {0, 1, 0, 0}, {f.x, 0, f.z, 0}, {p.x, p.y, p.z, 1}}};
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 6) return 2;
  ts::set_game_mxcsr();
  msm2host::GraphSwingAnim anim(argv[5], std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  int fails = 0;

  ClipReads served, other;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::set<std::string> keep = {"sal_penter", "sal_pclip", "smp_var", "smd_var"};
    for (auto& [id, h] : rec.hooks)
      if (h.name.starts_with("sal_proc_")) keep.insert(h.name);
    st::Tree tree(rec, keep);
    std::vector<const st::Node*> seq = tree.calls("sal_penter");
    for (const char* var : {"smp_var", "smd_var"})
      for (const st::Node* v : tree.calls(var))
        if (uint32_t(v->pre_regs().rdx) == kVaultDistance) seq.push_back(v);
    std::sort(seq.begin(), seq.end());  // Tree::nodes is in record order
    anim.heroGraph().SetVar(kVaultDistance, 0.0f);
    for (const st::Node* n : seq) {
      if (n->name() != "sal_penter")
        anim.heroGraph().SetVar(kVaultDistance, n->pre_regs().xmm_f(2));
      else
        clipReads(*n, anim, served, other);
    }
    anim.heroGraph().Advance(0.0f, nullptr);
  }
  served.print("TransitionLedgeGrab clips");
  other.print("other clips (free-run mount, SprintMount)");
  fails += served.failures() + (served.entries == 0);

  std::ifstream f(argv[3], std::ios::binary);
  const std::vector<uint8_t> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  tslp::LedgeWorld ledges(file.data());
  const auto tuning = msm2host::loadLedgeGrabTuning(argv[4]);
  ClearWorld world;
  LedgeExits ledgeExits;
  alignas(16) static TransitionManager tm;
  std::map<std::string, int> exits;
  int runs = 0, moverRuns = 0, standRuns = 0, sampled = 0, camMoves = 0, curveRuns = 0, lineRuns = 0, vaults = 0, vaultFrames = 0;
  float vaultWorst = 0.0f, vaultRise = 0.0f;
  float camFar = 0.0f;
  float worst = 0.0f;
  const uint32_t paths = ledges.view().header->path_count;
  for (uint32_t i = 0; i < paths; i += 97) {
    for (uint8_t flag : {0, 1}) {
      for (const Pick& pk : kPicks) {
        if (!anim.heroGraph().data().classes.count(pk.anim)) continue;
        msm2host::HostScaledLedge host(*tuning, 0x1234, 22.0f, ledges, 1.8f, anim);
        ledge::Entry e{};
        ledge::SetRef(e, i + 1, 0.5f, flag, nullptr, ledges);
        LedgeGrabRequest q{};
        q.jump = pk.jump, q.anim = pk.anim, q.second = pk.second, q.scale = pk.scale, q.path5 = pk.path5;
        q.entity = i + 1, q.t = 0.5f, q.flag = flag;
        uint8_t handle[8] = {};
        std::memcpy(handle, &q.entity, 4);
        const ScaledLedgeJumpData req = LedgeGrabRequestData(q, tuning->typeId, handle);
        Vec3 hero{e.point.x + e.side.x * 0.5f, e.point.y - pk.dy, e.point.z + e.side.z * 0.5f};
        Vec3 facing{-e.side.x, 0.0f, -e.side.z};
        Camera cam;
        cam.start = {hero.x + e.side.x * 3.0f, hero.y + 1.5f, hero.z + e.side.z * 3.0f};
        cam.ledge = e.point;
        std::memset(static_cast<void*>(&tm), 0, sizeof tm);
        const float dt = 1.0f / 30.0f;
        alignas(16) uint8_t mover[0x800] = {};
        msm2::tracker::Tracker trk{};
        const auto targeting = std::make_unique<msm2::freerun::FreeRunTargeting>();
        msm2host::ScaledLedgeFrame fr{dt, 1, Facing(hero, facing), 0.35f, &tm, false, &world, mover, &trk, 1.5,
                                      targeting.get()};
        float overrideErr = 0.0f;
        // The clips whose bulk part was in at the OnEnter's sample (the clips earlier runs played).
        const std::unordered_set<uint32_t> attached = anim.playedClips();
        msm2host::ScaledLedgeExit exit = msm2host::ScaledLedgeExit::None;
        const Vec3 ledgePoint = e.point;
        float boneErr = -1.0f;
        runs++;
        try {
          host.enter(req, pk.jump, fr, cam);
          const bool moverOn = MoverFlags(mover) == std::pair<uint32_t, uint32_t>{1, 0xa0};
          const float standErr = len(sub(trk.standLedge.point, e.point));
          if (trk.standTime != 1.5 || !(standErr < 1e-3f)) {
            std::fprintf(stderr, "path %u flag %u clip %08x: tracker standing ledge %.3f m from the grabbed ledge, time %g\n",
                         i + 1, flag, pk.anim, standErr, trk.standTime);
            fails++;
          }
          standRuns++;
          for (int n = 0; n < 180; n++) {
            if (n) {
              anim.frameStart(dt);
              fr.frame++;
              fr.hero = Facing(hero, facing);
              exit = host.check(fr, cam, ledgeExits);
              if (exit != msm2host::ScaledLedgeExit::None) break;
            }
            const auto m = host.motion(fr, cam);
            overrideErr = std::max(overrideErr, len(sub(targeting->pointOverride, ledgePoint)));
            hero = {hero.x + m.step.x, hero.y + m.step.y, hero.z + m.step.z};
            if (m.facing.x != 0.0f || m.facing.z != 0.0f) facing = m.facing;
            const ag::Instance* c = anim.heroGraph().Current(0);
            if (boneErr >= 0.0f || !c || c->cls->hash() != pk.anim) continue;
            const auto e = anim.heroGraph().FirstEvent(*c, kSampleEvent);
            if (!e || c->Time() < e->time) continue;
            const Mat4 jm = anim.hero().InstancePose(*c, c->duration * c->phase, anim.clips(), anim.nativeRig(), &attached)
                                .Joint(kSyncBone);
            const Vec3 j{jm.r[3].x, jm.r[3].y, jm.r[3].z};
            const Mat4 h = Facing(hero, facing);
            const Vec3 w{j.x * h.r[0].x + j.y * h.r[1].x + j.z * h.r[2].x + h.r[3].x,
                         j.x * h.r[0].y + j.y * h.r[1].y + j.z * h.r[2].y + h.r[3].y,
                         j.x * h.r[0].z + j.y * h.r[1].z + j.z * h.r[2].z + h.r[3].z};
            boneErr = len(sub(w, ledgePoint));
          }
          if (!moverOn || (exit != msm2host::ScaledLedgeExit::None && MoverFlags(mover) != std::pair<uint32_t, uint32_t>{0, 0})) {
            std::fprintf(stderr, "path %u flag %u clip %08x: mover +0x154/+0x77c flags %s\n", i + 1, flag, pk.anim,
                         moverOn ? "still set after the exit" : "not set by the OnEnter");
            fails++;
          }
          const Vec3& po = targeting->pointOverride;
          const bool overrideClear = po.x == 0.0f && po.y == 0.0f && po.z == 0.0f;
          if (!(overrideErr < 1e-3f) || (exit != msm2host::ScaledLedgeExit::None && !overrideClear)) {
            std::fprintf(stderr, "path %u flag %u clip %08x: free-run pointOverride %.3f m from the ledge, %s\n", i + 1,
                         flag, pk.anim, overrideErr, overrideClear ? "cleared" : "not cleared by the OnExit");
            fails++;
          }
          moverRuns += exit != msm2host::ScaledLedgeExit::None;
          if (exit == msm2host::ScaledLedgeExit::LedgeVault) {
            const LedgeVaultData& vd = host.ledgeVault();
            const bool zero = vd.vault.x == 0.0f && vd.vault.y == 0.0f && vd.vault.z == 0.0f;
            const float target = zero ? ledgePoint.y : vd.vault.y;
            vaultRise = std::max(vaultRise, target - hero.y);
            msm2host::HostLedgeVault vault(ledges, anim);
            VaultExits vx;
            VaultCamera vc;
            vault.enter(vd, vc, trk, 2.5);
            if (trk.standTime != 2.5) {
              std::fprintf(stderr, "path %u flag %u clip %08x: LedgeVault OnEnter did not set the tracker's ledge\n", i + 1,
                           flag, pk.anim);
              fails++;
            }
            int n = 0;
            for (; n < 180; n++) {
              if (n) {
                anim.frameStart(dt);
                if (vault.check(vx, vc)) break;
              }
              const auto m = vault.motion(dt, Facing(hero, facing), mover);
              hero = {hero.x + m.step.x, hero.y + m.step.y, hero.z + m.step.z};
              if (m.facing.x != 0.0f || m.facing.z != 0.0f) facing = m.facing;
            }
            vaults++;
            vaultFrames = std::max(vaultFrames, n);
            vaultWorst = std::max(vaultWorst, std::fabs(hero.y - target));
            if (!vx.taken || std::fabs(hero.y - target) > 1e-3f) {
              std::fprintf(stderr, "path %u flag %u clip %08x: LedgeVault %s after %d frames, hero %.3f m from the vault "
                           "height\n", i + 1, flag, pk.anim, vx.taken ? "left" : "did not leave", n, hero.y - target);
              fails++;
            }
          }
        } catch (const std::exception& x) {
          std::fprintf(stderr, "path %u flag %u clip %08x: %s\n", i + 1, flag, pk.anim, x.what());
          fails++;
          continue;
        }
        exits[std::string(ExitName(exit)) + " " + (pk.jump ? "jump" : "local")]++;
        if (boneErr >= 0.0f) {
          sampled++;
          worst = std::max(worst, boneErr);
        }
        camMoves += cam.moves;
        (pk.path5 ? curveRuns : lineRuns) += cam.moves > 0;
        camFar = std::max(camFar, cam.far);
        if (exit == msm2host::ScaledLedgeExit::None || boneErr > 0.15f || !(cam.far < 10.0f)) {
          std::fprintf(stderr, "path %u flag %u clip %08x: exit %s, sync bone %.2f m, camera up to %.2f m from the ledge point\n",
                       i + 1, flag, pk.anim, ExitName(exit), boneErr, cam.far);
          fails++;
        }
      }
    }
  }
  std::string line;
  for (auto& [k, n] : exits) line += " " + k + " " + std::to_string(n) + ";";
  std::fprintf(stderr, "runs: %d; %d with a sample time, sync bone at most %.3f m from the ledge point there; exits:%s\n",
               runs, sampled, worst, line.c_str());
  std::fprintf(stderr, "camera motion vf19: %d moves, %d runs on a camera curve, %d on the straight line, camera at most %.2f m from the ledge point\n",
               camMoves, curveRuns, lineRuns, camFar);
  std::fprintf(stderr, "declined exits: TransitionWallRun %d, free-run launch %d, TransitionJumpDownFromLedge %d\n",
               ledgeExits.wallRuns, ledgeExits.sprintMounts, ledgeExits.jumpDowns);
  std::fprintf(stderr, "mover flags: set by every OnEnter, clear after all %d exits\n", moverRuns);
  std::fprintf(stderr, "free-run pointOverride: the ledge point on every processor tick, clear after all %d exits\n",
               moverRuns);
  std::fprintf(stderr, "tracker standing ledge: set to the grabbed ledge by all %d OnEnters\n", standRuns);
  std::fprintf(stderr, "LedgeVault: %d runs from up to %.2f m below the vault height, all left by frame %d, hero at "
               "most %.3f m from the vault height there\n", vaults, vaultRise, vaultFrames, vaultWorst);
  std::fprintf(stderr, "%s: %d failures\n", fails ? "FAIL" : "PASS", fails);
  return fails ? 1 : 0;
}
