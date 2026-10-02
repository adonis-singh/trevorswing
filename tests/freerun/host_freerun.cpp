// GTA host free-run targeting (gta/plugin/src/msm2host/freerun.{h,cpp}) on Linux over the LS LedgePaths
// (data/gta/ledgepaths/gta_ledgepaths.tslp) with the tuning snapshots data/gta/tuning/freerun.tsfr
// (gta/plugin/tools/freerun_tuning.py) and perch.tpt (HostPerch runs the LedgePathHunter that fills list 8).
//
// For every 5th roof-edge path (perch type 3), on both sides of its middle point p: the hero sprinting at p
// (velocity 7 m/s, stick full along it) from `dist` m out and `drop` m below it, the camera 3 m behind and 1.5 m
// above the hero; six frames from reset. Collision: a roof plane at p's height on the far side of the edge (rays and
// sweeps that cross it hit at the crossing) and the ground plane 0.02 below the hero's feet.
// Checked: no host query throws; every target a getter returns names a LedgePath (entity = path handle) and lies
// within 0.5 m of it; two runs give the same targeting bytes. Printed: per scenario kind, how often each getter
// returns a target and how often it is the aimed path.
// Then the mount (gta/plugin/src/msm2host/mount.{h,cpp}) with the jump held from frame 3 and RT held
// (buttons.tbc): TransitionFreeRun as air.cpp's Tm308 calls it requests SprintMount on the step-up target or
// nothing; the mount with b = 0 on the step-up target requests at most one state, a vault with a variant in range;
// TransitionLedgeGrab's mount on that target always requests SprintMount with its entity, t and side; the forced
// free-run launch 0x1114e70 (1, 0, 0, 0, null, 0) requests SprintMount on the first listed target exactly when
// there is one, with a point launch clip (0xf57f8c6e / 0xdb318ed2), scaleRate 1 and TM +0xa98 raised to 0.1. The
// requests are part of the determinism bytes.
// Usage: freerun_host <file.tslp> <perch.tpt> <freerun.tsfr> <buttons.tbc>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

#include "freerun.h"
#include "ledgeworld.h"
#include "mount.h"
#include "perch.h"
#include "recording.h"
#include "tminput.h"

using msm2::Vec3;
namespace fr = msm2::freerun;
namespace st = msm2::state;

namespace {

Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 mul(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 norm(Vec3 a) { return mul(a, 1.0f / std::sqrt(dot(a, a))); }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 pos(const tslp::Point& p) { return {p.pos[0], p.pos[1], p.pos[2]}; }

// Two half-planes: the roof (y = roofY where dot(x - edge, n) <= 0) and the ground (y = groundY everywhere).
struct PlaneWorld final : msm2host::World {
  Vec3 edge, n;
  float roofY, groundY;
  bool cross(Vec3 a, Vec3 b, float y, bool roof, Vec3& at) const {
    if ((a.y - y) * (b.y - y) > 0.0f || a.y == b.y) return false;
    const float t = (a.y - y) / (a.y - b.y);
    at = add(a, mul(sub(b, a), t));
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
  msm2::Mat4 entityTransform(int) override { throw std::logic_error("no entities"); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

void put(msm2::launch::TargetingView& v, size_t off, Vec3 a, float w) {
  const float f[4] = {a.x, a.y, a.z, w};
  std::memcpy(reinterpret_cast<uint8_t*>(&v) + off, f, sizeof f);
}

struct Kind {
  const char* name;
  float dist, drop;
};
constexpr Kind kKinds[] = {{"step-up 1.5 m out, 1.2 m up", 1.5f, 1.2f},
                           {"step-up 2 m out, 2.5 m up", 2.0f, 2.5f},
                           {"launch 5 m out, level", 5.0f, 0.0f},
                           {"launch 7 m out, 2 m up", 7.0f, 2.0f}};

struct Stats {
  uint64_t scenarios = 0, first = 0, step = 0, stepUp = 0, launch = 0, aimed = 0;
  uint64_t freeRun = 0, vault = 0, ledge = 0, freeRunLaunch = 0;
};

[[noreturn]] void fail(const char* what) {
  std::fprintf(stderr, "freerun_host: %s -> FAIL\n", what);
  std::abort();
}

struct TestMountHost final : msm2host::MountHost {
  int vaults = 0, mounts = 0;
  st::VaultRequest v{};
  st::SprintMountRequest r{};
  bool requestVault(const st::VaultRequest& q) override { vaults++, v = q; return true; }
  bool requestSprintMount(const st::SprintMountRequest& q) override { mounts++, r = q; return true; }
  int vaultVariants(uint32_t anim, uint8_t out[0x14]) override {
    if (anim != 0xb687045a && anim != 0x51afbda8) fail("variant list of another anim");
    std::memset(out, 0, 0x14);
    out[0] = out[1] = out[2] = 1;
    return 3;
  }
  void clear() { vaults = mounts = 0; }
};

template <class T>
void append(std::vector<uint8_t>& out, const T& v) {
  const auto* b = reinterpret_cast<const uint8_t*>(&v);
  out.insert(out.end(), b, b + sizeof v);
}

// After a scenario's frames, with the jump just pressed: TransitionFreeRun as air.cpp's Tm308 calls it, the mount
// on the step-up target with b = 0 (the vault path) and TransitionLedgeGrab's mount on the same target.
void mountChecks(msm2host::HostFreeRun& run, msm2host::HostMount& mount, TestMountHost& host, Vec3 fwd,
                 float& a98, Stats& st, std::vector<uint8_t>& out) {
  const fr::FitTarget* first = run.firstTarget(false, true);
  host.clear();
  a98 = 0.0f;
  const bool fl = mount.freeRunLaunch(true, false, false, false, false);
  if (fl != (first != nullptr) || fl != (host.mounts == 1) || host.vaults) fail("free-run launch result vs requests");
  if (fl) {
    if (host.r.entity != first->entity || host.r.t != first->t || host.r.flag != first->reversed ||
        (host.r.anim != 0xf57f8c6e && host.r.anim != 0xdb318ed2) || host.r.scaleRate != 1 || host.r.a ||
        a98 != 0.1f)
      fail("free-run launch request");
    st.freeRunLaunch++;
    append(out, host.r);
  }
  const fr::FitTarget* p = run.stepUpTarget();
  host.clear();
  const bool a = mount.transitionFreeRun(false, &fwd, 0.785398f, true, true);
  if (a != (host.mounts == 1) || host.vaults) fail("TransitionFreeRun result vs requests");
  if (a) {
    if (!p || host.r.entity != p->entity || host.r.t != p->t) fail("TransitionFreeRun request is not the step-up target");
    st.freeRun++;
    append(out, host.r);
  }
  if (!p) return;
  st::MountTarget t;
  std::memcpy(&t, p, sizeof t);
  host.clear();
  const bool m = mount.mount(t, false, false, true);
  if (m != (host.mounts + host.vaults == 1)) fail("mount result vs requests");
  if (host.vaults) {
    if (host.v.variant < 0x22 || host.v.variant >= 0x25 || host.v.base.entity != t.entity) fail("vault request");
    st.vault++;
    append(out, host.v);
  }
  host.clear();
  const st::LedgeMountData d{t.entity, t.normal, t.point, t.t, t.flag};
  const bool l = mount.mount(d);
  if (!l || host.mounts != 1 || host.vaults) fail("ledge mount did not request SprintMount");
  if (host.r.entity != d.id || host.r.t != d.t || host.r.flag != d.flag) fail("ledge mount request fields");
  st.ledge++;
  append(out, host.r);
}

void check(const fr::FitTarget* t, const tslp::View& v, uint32_t aimed, uint64_t& count, Stats& st) {
  if (!t) return;
  count++;
  if (t->entity == 0 || t->entity > v.header->path_count) {
    std::fprintf(stderr, "target entity %u is not a LedgePath\n", t->entity);
    std::abort();
  }
  const float tp[3] = {t->point.x, t->point.y, t->point.z};
  const tslp::Closest c = v.closest(t->entity - 1, tp);
  if (!(c.dist2 < 0.25f)) {
    std::fprintf(stderr, "target %.2f %.2f %.2f is %.2f m off path %u\n", tp[0], tp[1], tp[2], std::sqrt(c.dist2), t->entity);
    std::abort();
  }
  if (t->entity == aimed) st.aimed++;
}

void run(const char* perchTuning, const char* tuning, const char* buttons, tslp::LedgeWorld& world,
         std::vector<Stats>& stats, std::vector<uint8_t>& out) {
  const tslp::View& v = world.view();
  msm2host::HostPerch perch(perchTuning, world);
  msm2host::HostFreeRun run(tuning);
  TestMountHost host;
  msm2host::HostMount mount(run, host);
  msm2::dropoff::DropoffHunter dropHunter;
  msm2::dropoff::init_dropoff(dropHunter);
  float a98 = 0.0f;
  uint32_t rng[4] = {1, 2, 3, 4};
  double inputNow = 100.0;
  msm2host::TslpFreeRunPaths paths(world, perch.components());
  stats.assign(std::size(kKinds), {});
  uint32_t frame = 1000;
  for (uint32_t i = 0; i < v.header->path_count; i += 5) {
    const tslp::Path& path = v.paths[i];
    if (path.perch_type != 3 || path.point_count < 2) continue;
    const uint32_t k = path.point_count / 2;
    const Vec3 p = pos(v.points[path.first_point + k]);
    const Vec3 q = pos(v.points[path.first_point + (k == path.point_count - 1 ? k - 1 : k + 1)]);
    const Vec3 t = sub(q, p);
    const Vec3 n = norm({t.z, 0.0f, -t.x});
    for (size_t kind = 0; kind < std::size(kKinds); kind++) {
      for (float side : {1.0f, -1.0f}) {
        const Kind& K = kKinds[kind];
        const Vec3 fwd = mul(n, -side);
        const Vec3 up{0.0f, 1.0f, 0.0f};
        const Vec3 right = cross(up, fwd);
        Vec3 hero = add(sub(p, mul(fwd, K.dist)), {0.0f, -K.drop, 0.0f});
        PlaneWorld pw;
        pw.edge = p;
        pw.n = mul(fwd, -1.0f);
        pw.roofY = p.y;
        pw.groundY = hero.y - 0.02f;
        msm2::launch::TargetingView view{};
        perch.reset();
        run.reset();
        msm2host::HostTmInput input(buttons);
        for (int f = 0; f < 6; f++) {
          const Vec3 cam = add(sub(hero, mul(fwd, 3.0f)), {0.0f, 1.5f, 0.0f});
          const Vec3 cf = norm(sub(p, cam));
          const Vec3 cs = norm(cross(up, cf));
          const Vec3 cu = cross(cf, cs);
          put(view, 0x00, right, 0.0f);
          put(view, 0x10, up, 0.0f);
          put(view, 0x20, fwd, 0.0f);
          put(view, 0x30, hero, 1.0f);
          view.Origin = add(hero, {0.0f, 1.1f, 0.0f});
          view.Forward = fwd;
          view.OverrideAngle = 62.0f;
          view.MinHeight = -1e30f;
          msm2host::PerchFrame pf{&view, hero, mul(fwd, 7.0f), {1.0f, 1.0f, 1.0f}, 0.5f, 1.0f / 30.0f, frame};
          perch.update(pf, pw);
          const msm2::ledge::Hunter& h = perch.hunter();
          msm2host::FreeRunFrame ff{};
          ff.hero.r[0] = {right.x, right.y, right.z, 0.0f};
          ff.hero.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
          ff.hero.r[2] = {fwd.x, fwd.y, fwd.z, 0.0f};
          ff.hero.r[3] = {hero.x, hero.y, hero.z, 1.0f};
          ff.camera.r[0] = cs;
          ff.camera.r[1] = cu;
          ff.camera.r[2] = cf;
          ff.vel = mul(fwd, 7.0f);
          ff.stick = fwd;
          ff.stickMag = 1.0f;
          ff.paths = {h.lists[8], size_t(h.count[8])};
          ff.frame = frame++;
          run.frame(ff, paths, pw);
          perch.issue(pf, pw);
          inputNow += 1.0 / 30.0;
          input.frame(msm2host::RawPad{uint16_t(f >= 3 ? 0x1000 : 0), 0, 255, 0, 0, 0, 0}, inputNow, 1.0 / 30.0);
          msm2host::MountFrame mf{};
          mf.in.pos = hero;
          mf.in.f7d4 = 1.0f;
          mf.in.g181c = 0.04f;
          mf.in.hunter = true;
          mf.input = &input;
          mf.rng = rng;
          mf.in.f700 = fwd;
          mf.hero = ff.hero;
          mf.footL = {0.1f, 0.05f, 0.1f};
          mf.footR = {-0.1f, 0.05f, -0.1f};
          mf.dropoff = &dropHunter;
          mf.a98 = &a98;
          mount.frame(mf, 1.0 / 30.0);
          hero = add(hero, mul(fwd, 7.0f / 30.0f));
          pw.groundY = hero.y - 0.02f;
        }
        Stats& st = stats[kind];
        st.scenarios++;
        check(run.firstTarget(false, false), v, i + 1, st.first, st);
        check(run.firstStepTarget(false), v, i + 1, st.step, st);
        check(run.stepUpTarget(), v, i + 1, st.stepUp, st);
        check(run.runLaunchTarget(), v, i + 1, st.launch, st);
        mountChecks(run, mount, host, fwd, a98, st, out);
        const auto* bytes = reinterpret_cast<const uint8_t*>(&run.state());
        out.insert(out.end(), bytes, bytes + sizeof(fr::FreeRunTargeting));
      }
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 5) {
    std::fprintf(stderr, "usage: freerun_host <file.tslp> <perch.tpt> <freerun.tsfr> <buttons.tbc>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  std::ifstream file(argv[1], std::ios::binary);
  const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  tslp::LedgeWorld world(bytes.data());
  std::vector<Stats> a, b;
  std::vector<uint8_t> ra, rb;
  run(argv[2], argv[3], argv[4], world, a, ra);
  run(argv[2], argv[3], argv[4], world, b, rb);
  if (ra != rb) {
    std::fprintf(stderr, "freerun_host: two runs differ -> FAIL\n");
    return 1;
  }
  uint64_t total = 0, found = 0;
  for (size_t k = 0; k < a.size(); k++) {
    const Stats& s = a[k];
    std::printf("%-28s %6llu scenarios: first %llu, first step %llu, step-up %llu, run launch %llu; aimed %llu\n",
                kKinds[k].name, (unsigned long long)s.scenarios, (unsigned long long)s.first,
                (unsigned long long)s.step, (unsigned long long)s.stepUp, (unsigned long long)s.launch,
                (unsigned long long)s.aimed);
    std::printf("%-28s mount: TransitionFreeRun %llu, vault %llu, ledge mount %llu, free-run launch %llu\n", "",
                (unsigned long long)s.freeRun, (unsigned long long)s.vault, (unsigned long long)s.ledge,
                (unsigned long long)s.freeRunLaunch);
    total += s.scenarios;
    found += s.first + s.step + s.stepUp + s.launch;
  }
  if (total == 0 || found == 0) {
    std::printf("freerun_host: %llu scenarios, no targets -> FAIL\n", (unsigned long long)total);
    return 1;
  }
  std::printf("freerun_host: %llu scenarios, deterministic -> PASS\n", (unsigned long long)total);
  return 0;
}
