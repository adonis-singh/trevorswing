// GTA host HeroStateSprintMount / SprintMountToVault (gta/plugin/src/msm2host/sprintmount.{h,cpp}) on Linux.
// Runs: every 97th LS LedgePath (data/gta/ledgepaths/gta_ledgepaths.tslp) at t = 0.5, both sides, the hero 1 m out
// along the ledge side facing the wall, its feet `dy` below the ledge point, sprinting (graph entry clip 0xdfaef7c8,
// a running entry), with the stick released and held forward, and with stick and sprint released after the entry
// frame ("rest"). The request is HostMount's: TransitionLedgeGrab's
// mount (HostMount::mount(LedgeMountData)) on that ledge requests SprintMount; the same request as a vault (sprint
// clips 0xb687045a / 0x1f511a29, variant 0x22, animVars from the tuning snapshot) enters ToVault. Frames at 30 Hz:
// enter() on the first, then frame() (its graph advance through the host) until the state leaves or 6 s pass. The test's host takes
// every exit but Idle with the stick held. The hero moves by the step and turns to the facing. Collision: the ground
// 0.02 m below the hero's start and the roof at the ledge height past the edge (rays and sweeps hit where they cross
// either plane).
// Checked: every run leaves through an exit within 6 s with no host query throwing; the hero ends within 2 m of the
// ledge point; camera motion vf19 (request +0x66) aims the camera every run, within 10 m of the ledge point; a
// BeamIdle exit (TM +0x6d8) is requested on the mounted path. ToVault's exit runs HostVaultDismount
// (vaultdismount.h) with the requested clip over one floor 1 m below the roof until it leaves (within 6 s), on that
// floor (within 0.15 m) with the mover flags clear.
// Printed: the exits per kind, the run lengths, the camera targets, the vault variant counts (VaultVariants).
// Usage: sprint_mount_host <file.tslp> <ledgegrab.tslg> <freerun.tsfr> <buttons.tbc> <tuning.tst> <data/anim/graph>
#include <cstdlib>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <utility>
#include <string>
#include <vector>

#include "freerun.h"
#include "ledgegrab.h"
#include "ledgeworld.h"
#include "mount.h"
#include "msm2/dropoff.h"
#include "msm2/ledge.h"
#include "msm2/state.h"
#include "recording.h"
#include "sprintmount.h"
#include "swing_anim_graph.h"
#include "tminput.h"
#include "vaultdismount.h"

using namespace msm2;
namespace st = msm2::state;

namespace {

constexpr uint32_t kRunEntry = 0xdfaef7c8;

float len(Vec3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 mul(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// The animVars table of a tools/tuning.py snapshot (TSTUNE02), read as ported.cpp's loadTuning does.
void loadAnimVars(const char* path, uint32_t (&out)[64]) {
  std::ifstream f(path, std::ios::binary);
  const std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  size_t o = 0;
  auto skip = [&](size_t n) {
    if (o + n > b.size()) throw std::runtime_error(std::string("short tuning file ") + path);
    o += n;
  };
  auto count = [&] {
    uint32_t n;
    skip(4);
    std::memcpy(&n, b.data() + o - 4, 4);
    return n;
  };
  if (b.size() < 8 || std::memcmp(b.data(), "TSTUNE02", 8) != 0) throw std::runtime_error("bad tuning magic");
  skip(8 + 0x780 + 0x10a0 + 4 + 1 + 4);
  skip(count() * sizeof(st::SwingJumpRedirectZone));
  skip(count() * sizeof(st::SwingJumpRedirectZone));
  skip(count() * sizeof(st::SwingJumpWindow));
  skip(0x730 + 0x84 + 0x2f0 + 2 + 11 * 4);
  skip(sizeof out);
  std::memcpy(out, b.data() + o - sizeof out, sizeof out);
}

// The ground (y = groundY everywhere) and the roof (y = roofY where dot(x - edge, n) <= 0).
struct PlaneWorld final : msm2host::World {
  Vec3 edge, n;
  float roofY, groundY;
  bool cross(Vec3 a, Vec3 b, float y, bool roof, Vec3& at) const {
    if ((a.y - y) * (b.y - y) > 0.0f || a.y == b.y) return false;
    at = add(a, mul(sub(b, a), (a.y - y) / (a.y - b.y)));
    return !roof || dot(sub(at, edge), n) <= 0.0f;
  }
  bool hit(Vec3 a, Vec3 b, msm2host::RayHit& h) const {
    Vec3 r, g;
    const bool hr = cross(a, b, roofY, true, r), hg = cross(a, b, groundY, false, g);
    if (!hr && !hg) return false;
    const bool useRoof = hr && (!hg || dot(sub(r, a), sub(r, a)) <= dot(sub(g, a), sub(g, a)));
    h = {};
    h.pos = useRoof ? r : g;
    h.normal = {0.0f, a.y > b.y ? 1.0f : -1.0f, 0.0f};
    return true;
  }
  void gather(Vec3, float, std::vector<msm2host::Volume>&) override {}
  bool ray(Vec3 a, Vec3 b, msm2host::RayHit& h) override { return hit(a, b, h); }
  bool sweep(Vec3 a, Vec3 b, float, msm2host::RayHit& h) override { return hit(a, b, h); }
  bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
  void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
  Mat4 entityTransform(int) override { throw std::logic_error("no entities"); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

struct Requests final : msm2host::MountHost {
  int vaults = 0, mounts = 0;
  st::SprintMountRequest r{};
  bool requestVault(const st::VaultRequest&) override { vaults++; return true; }
  bool requestSprintMount(const st::SprintMountRequest& q) override { mounts++, r = q; return true; }
  int vaultVariants(uint32_t, uint8_t out[0x14]) override {
    std::memset(out, 0, 0x14);
    out[0] = 1;
    return 1;
  }
};

struct Inputs final : msm2host::TmInputHost {
  Mat3 cam{};
  Mat3 camera() override { return cam; }
  Vec3 up() override { return {0.0f, 1.0f, 0.0f}; }
  uint32_t macroFlags() override { return 0; }
  bool macroF82() override { return false; }
  void lockMask(uint32_t out[4]) override { std::memset(out, 0, 16); }
  void addLock(uint32_t, uint32_t, float) override {}
  bool localF134Clear() override { return true; }
  bool cacheF1c0() override { return false; }
  bool gate() override { return true; }
  bool wingsuitInputTest() override { return false; }
  bool abilityBusy(uint32_t) override { return false; }
  int32_t moverMode() override { return 0; }
  bool inAirTrick() override { return false; }
};

struct Camera final : msm2host::SprintMountCamera {
  Vec3 start{}, ledge{};
  int targets = 0;
  float far = 0.0f;  // largest camera target distance from the ledge point (NaN stays)
  Vec3 enter(bool) override { return start; }
  void blend(float) override {}
  void exit() override {}
  void move(const Vec3&) override { throw std::logic_error("SprintMount camera move"); }
  void collision(bool) override {}
  uint32_t handle() override { return 0; }
  void release() override {}
  void targetAt(const Vec3& p) override {
    targets++;
    const float d = len(sub(p, ledge));
    if (!(d <= far)) far = d;
  }
  bool facingUpdate(uint32_t, const Vec3&) override { return false; }
  uint32_t facingCreate(const Vec3&) override { return 1; }
};

// Takes every exit but Idle while the stick is held: TM +0x68 0x1103080 called with a = 0 fails when 0x1138320
// (TM +0x7d4 stick magnitude above 0.02 and 0x144ec00) holds.
struct Exits final : msm2host::SprintMountHost {
  msm2host::SwingAnim* anim = nullptr;
  float dt = 0.0f;
  void animAdvance() override { anim->frameStart(dt); }
  std::string taken;
  bool stick = false;
  bool idle(uint32_t) override {
    if (stick) return false;
    taken = "Idle";
    return true;
  }
  bool move(uint32_t, uint32_t) override { taken = "Run"; return true; }
  bool fall(const Vec3&, bool) override { taken = "Fall"; return true; }
  bool jump(uint8_t, uint32_t, const Vec3&, const st::SwingJumpData*) override { taken = "Jump"; return true; }
  bool jumpDown(const st::JumpDownParams&) override { taken = "JumpDown"; return true; }
  bool jumpLand(uint32_t, float, float) override { taken = "JumpLand"; return true; }
  uint32_t vaultAnim = 0;
  float vaultRadius = 0.0f;
  uint8_t vaultBits = 0;
  bool vaultDir = false;
  Vec3 vaultDirV{};
  bool vaultDismount(uint32_t anim, float radius, uint8_t bits, const Vec3* dir) override {
    vaultAnim = anim, vaultRadius = radius, vaultBits = bits, vaultDir = dir != nullptr;
    if (dir) vaultDirV = *dir;
    taken = "VaultDismount";
    return true;
  }
  msm2host::HostMount* mount = nullptr;
  int launches = 0;
  bool freeRunLaunch(bool a, bool b) override {
    launches++;
    if (!mount->freeRunLaunch(false, a, b, true, false)) return false;
    taken = "SprintMount";
    return true;
  }
  bool webZip(uint32_t) override { return false; }
  uint64_t beamLedge = 0;
  bool beamIdle(uint64_t ledge, float, uint32_t) override {
    beamLedge = ledge;
    taken = "BeamIdle";
    return true;
  }
};

struct DismountExits final : msm2host::VaultDismountHost {
  std::string taken;
  bool idle(uint32_t) override { taken = "Idle"; return true; }
  bool move(uint8_t, uint32_t) override { taken = "Run"; return true; }
  bool strafe(bool) override { return false; }
  bool fall() override { taken = "Fall"; return true; }
  bool landIdle(uint32_t, uint8_t) override { taken = "JumpLandIdle"; return true; }
  bool land(uint32_t, uint8_t) override { taken = "JumpLand"; return true; }
};

struct DismountCamera final : msm2host::VaultDismountCamera {
  Vec3 start{};
  int targets = 0;
  Vec3 target() override { return start; }
  void enter() override {}
  void targetAt(const Vec3&, bool) override { targets++; }
  uint32_t handle() override { return 0; }
  void release() override {}
  bool facingUpdate(uint32_t, const Vec3&) override { return false; }
  uint32_t facingCreate(const Vec3&) override { return 1; }
};

struct FallModeHost final : msm2::tracker::TrackerHost {
  void FallModeTag(uint32_t) override {}
  void ReleaseEvent() override { throw std::logic_error("tracker release event"); }
  float BonusSum(uint32_t) override { throw std::logic_error("tracker bonus sum"); }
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
  if (argc != 7) {
    std::fprintf(stderr, "usage: sprint_mount_host <file.tslp> <ledgegrab.tslg> <freerun.tsfr> <buttons.tbc> "
                 "<tuning.tst> <data/anim/graph>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  std::ifstream lf(argv[1], std::ios::binary);
  const std::vector<uint8_t> file((std::istreambuf_iterator<char>(lf)), std::istreambuf_iterator<char>());
  tslp::LedgeWorld ledges(file.data());
  const auto tuning = msm2host::loadLedgeGrabTuning(argv[2]);
  uint32_t animVars[64];
  loadAnimVars(argv[5], animVars);
  msm2host::GraphSwingAnim anim(argv[6], std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  msm2host::HostFreeRun freeRun(argv[3]);
  Requests requests;
  msm2host::HostMount mount(freeRun, requests);
  alignas(16) static st::TransitionManager tm;
  dropoff::DropoffHunter dropHunter;
  dropoff::init_dropoff(dropHunter);
  Inputs inputs;
  uint32_t rng[4] = {1, 2, 3, 4};
  const float dt = 1.0f / 30.0f;
  double now = 100.0;
  uint32_t frame = 1000;

  uint8_t sprintVariants[0x14], walkVariants[0x14];
  const int nSprint = msm2host::VaultVariants(anim.heroGraph(), animVars, 0xb687045a, sprintVariants);
  const int nWalk = msm2host::VaultVariants(anim.heroGraph(), animVars, 0x51afbda8, walkVariants);
  std::map<std::string, int> exits, dismountExits;
  int dismounts = 0, dismountFrames = 0;
  float landErr = 0.0f, minDrop = 1e30f;
  FallModeHost fallModeHost;
  int runs = 0, moverOn = 0, fails = 0, camTargets = 0, launches = 0, minFrames = 1 << 30, maxFrames = 0;
  float farthest = 0.0f, camFar = 0.0f;
  const uint32_t paths = ledges.view().header->path_count;
  for (uint32_t i = 0; i < paths; i += 97) {
    for (uint8_t flag : {0, 1}) {
      for (float dy : {0.6f, 1.2f, 2.0f}) {
        for (bool vault : {false, true}) {
          for (int hold : {0, 1, 2}) {
            const bool stick = hold == 1;
            ledge::Entry e{};
            ledge::SetRef(e, i + 1, 0.5f, flag, nullptr, ledges);
            Vec3 hero{e.point.x + e.side.x, e.point.y - dy, e.point.z + e.side.z};
            Vec3 facing{-e.side.x, 0.0f, -e.side.z};
            PlaneWorld pw;
            pw.edge = e.point;
            pw.n = {e.side.x, 0.0f, e.side.z};
            pw.roofY = e.point.y;
            pw.groundY = hero.y - 0.02f;
            msm2host::HostTmInput input(argv[4]);
            std::memset(static_cast<void*>(&tm), 0, sizeof tm);
            freeRun.reset();
            now += 10.0;
            const msm2host::RawPad pad{0, 0, 255, 0, int16_t(stick ? 32767 : 0), 0, 0};
            const msm2host::RawPad after = hold == 2 ? msm2host::RawPad{} : pad;
            input.frame(pad, now, dt);
            float a98 = 0.0f;
            msm2host::MountFrame mf{};
            mf.in.f7d4 = 1.0f;
            mf.in.g181c = 0.04f;
            mf.in.hunter = true;
            mf.input = &input;
            mf.rng = rng;
            mf.footL = {0.1f, 0.05f, 0.1f};
            mf.footR = {-0.1f, 0.05f, -0.1f};
            mf.dropoff = &dropHunter;
            mf.a98 = &a98;
            auto mountFrame = [&] {
              mf.in.pos = hero;
              mf.in.f700 = facing;
              mf.hero = Facing(hero, facing);
              mount.frame(mf, dt);
            };
            mountFrame();
            requests.mounts = requests.vaults = 0;
            const st::LedgeMountData md{i + 1, e.side, e.point, 0.5f, flag};
            if (!mount.mount(md) || requests.mounts != 1) {
              std::fprintf(stderr, "path %u flag %u: the ledge mount did not request SprintMount\n", i + 1, flag);
              fails++;
              continue;
            }
            anim.heroGraph().Request(kRunEntry, 0.0f);
            anim.frameStart(dt);

            msm2host::HostSprintMount host(*tuning, animVars, ledges, 1.8f, anim, freeRun);
            Camera cam;
            cam.start = {hero.x + e.side.x * 3.0f, hero.y + 1.5f, hero.z + e.side.z * 3.0f};
            cam.ledge = e.point;
            Exits out;
            out.anim = &anim;
            out.dt = dt;
            out.stick = stick;
            out.mount = &mount;
            alignas(16) uint8_t mover[0x800] = {};
            msm2host::SprintMountFrame f{};
            f.moverImage = mover;
            msm2::tracker::Tracker trk{};
            trk.target = 7;
            f.tracker = &trk;
            f.dt = dt;
            f.frameDt = dt;
            f.inputDt = dt;
            f.moverRadius = 0.35f;
            f.moverUp = {0.0f, 1.0f, 0.0f};
            f.dropoff = &dropHunter;
            f.tm = &tm;
            f.input = &input;
            f.inputHost = &inputs;
            f.world = &pw;
            Vec3 prev = hero;
            auto fill = [&] {
              f.now = now;
              f.frame = frame;
              f.hero = Facing(hero, facing);
              f.mover = {hero, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {}, prev, dt, 0};
              const Vec3 cf{-e.side.x, 0.0f, -e.side.z};
              f.camera.r[0] = {cf.z, 0.0f, -cf.x};
              f.camera.r[1] = {0.0f, 1.0f, 0.0f};
              f.camera.r[2] = cf;
              inputs.cam = f.camera;
            };
            runs++;
            int n = 0;
            try {
              fill();
              msm2host::HostScaledLedge::Motion m;
              if (vault) {
                st::VaultRequest v{};
                v.base = requests.r;
                v.animA = 0xb687045a, v.animB = 0x1f511a29;
                v.variant = 0x22;
                v.f98 = -1.0f;
                m = host.enter(v, f, out, cam);
              } else {
                m = host.enter(requests.r, f, out, cam);
              }
              moverOn += MoverFlags(mover) == std::pair<uint32_t, uint32_t>{1, 0xa0};
              if (trk.standTime != now || trk.target != 0) {
                std::fprintf(stderr, "path %u flag %u dy %.1f %s: OnEnter did not set the tracker's standing ledge "
                             "and clear its target\n", i + 1, flag, dy, vault ? "vault" : "mount");
                fails++;
              }
              for (n = 1; n <= 180; n++) {
                prev = hero;
                hero = add(hero, m.step);
                if (m.facing.x != 0.0f || m.facing.z != 0.0f) facing = m.facing;
                now += dt;
                frame++;
                input.frame(after, now, dt);
                mountFrame();
                fill();
                if (!host.frame(f, out, cam, &m)) break;
              }
            } catch (const std::exception& x) {
              std::fprintf(stderr, "path %u flag %u dy %.1f %s: %s\n", i + 1, flag, dy, vault ? "vault" : "mount",
                           x.what());
              fails++;
              continue;
            }
            const float d = len(sub(hero, e.point));
            farthest = std::max(farthest, d);
            camTargets += cam.targets;
            launches += out.launches;
            camFar = std::max(camFar, cam.far);
            minFrames = std::min(minFrames, n);
            maxFrames = std::max(maxFrames, n);
            exits[std::string(vault ? "vault" : "mount") + (stick ? " stick " : hold == 2 ? " rest " : " ") +
                  (out.taken.empty() ? "none" : out.taken)]++;
            if (MoverFlags(mover) != std::pair<uint32_t, uint32_t>{0, 0}) {
              std::fprintf(stderr, "path %u flag %u dy %.1f %s: mover +0x154/+0x77c flags still set after the exit\n",
                           i + 1, flag, dy, vault ? "vault" : "mount");
              fails++;
            }
            if (out.taken == "BeamIdle" && out.beamLedge != i + 1) {
              std::fprintf(stderr, "path %u flag %u dy %.1f %s: BeamIdle requested on path %llu\n", i + 1, flag, dy,
                           vault ? "vault" : "mount", (unsigned long long)out.beamLedge);
              fails++;
            }
            if (out.taken.empty() || !(d < 2.0f) || cam.targets == 0 || !(cam.far < 10.0f)) {
              std::fprintf(stderr, "path %u flag %u dy %.1f %s: exit %s after %d frames, hero %.2f m from the ledge, "
                           "%d camera targets up to %.2f m from it\n", i + 1, flag, dy, vault ? "vault" : "mount",
                           out.taken.empty() ? "none" : out.taken.c_str(), n, d, cam.targets, cam.far);
              fails++;
            }
            if (out.taken != "VaultDismount") continue;
            dismounts++;
            pw.roofY = pw.groundY = pw.roofY - 1.0f;
            msm2host::HostVaultDismount dismount(anim);
            DismountExits dout;
            DismountCamera dcam;
            dcam.start = cam.start;
            msm2host::VaultDismountFrame vf{};
            auto vfill = [&] {
              fill();
              vf = {now, dt, frame, f.hero, f.camera, 0, &tm, &pw, mover, &trk, &fallModeHost};
            };
            int k = 0;
            const Vec3 start = hero;
            try {
              vfill();
              dismount.enter(out.vaultAnim, out.vaultRadius, out.vaultBits, out.vaultDir ? &out.vaultDirV : nullptr,
                             vf, dcam);
              msm2host::HostScaledLedge::Motion m = dismount.motion(vf, dcam);
              for (k = 1; k <= 180; k++) {
                prev = hero;
                hero = add(hero, m.step);
                if (m.facing.x != 0.0f || m.facing.z != 0.0f) facing = m.facing;
                now += dt;
                frame++;
                input.frame(after, now, dt);
                vfill();
                if (dismount.check(vf, dout, dcam)) break;
                anim.frameStart(dt);
                m = dismount.motion(vf, dcam);
              }
            } catch (const std::exception& x) {
              std::fprintf(stderr, "path %u flag %u dy %.1f dismount: %s\n", i + 1, flag, dy, x.what());
              fails++;
              continue;
            }
            dismountFrames = std::max(dismountFrames, k);
            dismountExits[dout.taken.empty() ? "none" : dout.taken]++;
            const float err = std::fabs(hero.y - pw.roofY);
            if (!(err <= landErr)) landErr = err;
            minDrop = std::min(minDrop, start.y - hero.y);
            if (dout.taken.empty() || !(err < 0.15f) || dcam.targets == 0 ||
                MoverFlags(mover) != std::pair<uint32_t, uint32_t>{0, 0}) {
              std::fprintf(stderr, "path %u flag %u dy %.1f dismount: exit %s after %d frames, %.3f m from the floor, "
                           "%d camera targets, mover flags %u/%x\n", i + 1, flag, dy,
                           dout.taken.empty() ? "none" : dout.taken.c_str(), k, err, dcam.targets,
                           MoverFlags(mover).first, MoverFlags(mover).second);
              fails++;
            }
          }
        }
      }
    }
  }
  std::string line;
  for (auto& [k, c] : exits) line += " " + k + " " + std::to_string(c) + ";";
  std::fprintf(stderr, "runs: %d, %d..%d frames; exits:%s hero at most %.2f m from the ledge point\n", runs, minFrames,
               maxFrames, line.c_str(), farthest);
  std::fprintf(stderr, "camera motion: %d targets, at most %.2f m from the ledge point; chained mount tries %d\n",
               camTargets, camFar, launches);
  std::fprintf(stderr, "mover flags: set after %d of %d OnEnters (a lead-in clip clears them), clear after every exit\n",
               moverOn, runs);
  line.clear();
  for (auto& [k, c] : dismountExits) line += " " + k + " " + std::to_string(c) + ";";
  std::fprintf(stderr, "vault dismount: %d runs, up to %d frames; exits:%s drop at least %.3f m, at most %.3f m from "
               "the floor\n", dismounts, dismountFrames, line.c_str(), minDrop, landErr);
  std::fprintf(stderr, "vault variants: sprint 0xb687045a %d, walk 0x51afbda8 %d\n", nSprint, nWalk);
  std::fprintf(stderr, "%s: %d failures\n", fails ? "FAIL" : "PASS", fails);
  return fails ? 1 : 0;
}
