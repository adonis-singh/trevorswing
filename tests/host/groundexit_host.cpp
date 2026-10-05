// GTA host ground exits through the whole traversal (msm2host::makePorted, as the plugin and tse_game run it, Phase 1:
// no Seed::ground), over box worlds far from LS, each in its own region with the ledge paths of
// tests/host/gen_groundexit_world.py: each traversal state that reaches the ground enters the ground state its
// CheckTransitions requested (HostGround: TransitionRun / TransitionIdle, or RequestTransition into JumpLand /
// JumpLandIdle / Run with the state's data) and hands back to GTA once that state is Idle or Run, with the state's
// velocity. Frames at 30 Hz, RT held unless said otherwise.
//   wall_topmount: falls at a 7 m block, stick forward: the wall run, TryTopMount's HeroStateWallRunTopMount, whose
//                  exit at its clip's end is TransitionRun on the roof.
//   wall_tryrun:   falls at a 30 m face 0.1 m over the floor, stick right and forward: WallRunMove under 0.2 m (mover
//                  +0x6e0), not running up, after 0.1 s: TryRun.
//   wall_tryidle:  the same with the stick released from frame 2: TryRun declines without the stick, TryIdle.
//   mount_run:     falls at a 1.5 m block's roof edge, stick forward: SprintMount, then TransitionRun (timer 0.01, the
//                  packed forward).
//   mount_idle:    the same with the stick released from frame 6: TransitionIdle.
//   perch_walkoff: perched on a 0.6 m beam, no RT, the stick to the beam's side from frame 30: the walk-off's Run.
//   wings_land:    Y in a fall from 30 m over the floor: the glide's JumpLand (packed direction, 0.35 s Run timer),
//                  then its Run.
// Checked per scenario: no host query throws; the expected traversal state runs first; the first ground state is the
// requested one and plays its graph class on a baked clip; from it on the actor is upright within 0.2 m of the surface
// and stays in the ground states; the hand-back comes from the expected Idle or Run with that state's velocity (Run:
// over the scenario's least planar speed, Idle: at most 0.5 m/s; level).
// Usage: groundexit_host <the fixture's tuning/high_swings.tst> <data/anim/graph>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "ported.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "traversal.h"

using namespace msm2host;

namespace {

// Far from every LS ledge path, perch and zip point.
constexpr Vec3 kOrigin{8000.0f, 0.0f, 8000.0f};

struct Box {
  Vec3 lo, hi;
};

// Boxes as wallcrawl_host's: rays and sweeps against the Minkowski boxes, the capsule as 5 spheres
// (CollisionWorld::capsule's rule: a box the capsule starts overlapping does not hit).
class BoxWorld final : public World {
public:
  std::vector<Box> boxes;
  void gather(Vec3, float, std::vector<Volume>&) override {}
  bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return cast(boxes.data(), boxes.data() + boxes.size(), a, b, 0.0f, hit); }
  bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override {
    return cast(boxes.data(), boxes.data() + boxes.size(), a, b, r, hit);
  }
  bool capsuleCast(Vec3 a, Vec3 b, float r, Vec3 move, RayHit& hit) override {
    bool found = false;
    for (const Box& x : boxes) {
      RayHit best{};
      bool any = false, inside = false;
      for (int i = 0; i <= 4 && !inside; i++) {
        const float t = i * 0.25f;
        const Vec3 p = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
        RayHit h{};
        if (touch(x, p, r, h))
          inside = true;
        else if (cast(&x, &x + 1, p, {p.x + move.x, p.y + move.y, p.z + move.z}, r, h) && (!any || h.dist < best.dist))
          best = h, any = true;
      }
      if (inside || !any) continue;
      if (!found || best.dist < hit.dist) hit = best, found = true;
    }
    return found;
  }
  void overlap(Vec3 c, float r, std::vector<RayHit>& out) override {
    out.clear();
    for (const Box& x : boxes) {
      RayHit h{};
      if (touch(x, c, r, h)) out.push_back(h);
    }
  }
  Mat4 entityTransform(int) override { std::abort(); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}

private:
  static bool touch(const Box& x, const Vec3& c, float r, RayHit& h) {
    const Vec3 q = {std::fmin(std::fmax(c.x, x.lo.x), x.hi.x), std::fmin(std::fmax(c.y, x.lo.y), x.hi.y),
                    std::fmin(std::fmax(c.z, x.lo.z), x.hi.z)};
    const Vec3 d = {c.x - q.x, c.y - q.y, c.z - q.z};
    const float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (!(l < r)) return false;
    h = {};
    if (l > 0.0f) {
      h.pos = q, h.normal = {d.x / l, d.y / l, d.z / l}, h.dist = l;
      return true;
    }
    const float lo[3] = {c.x - x.lo.x, c.y - x.lo.y, c.z - x.lo.z}, hi[3] = {x.hi.x - c.x, x.hi.y - c.y, x.hi.z - c.z};
    int k = 0;
    float best = lo[0], sign = -1.0f;
    for (int i = 0; i < 3; i++) {
      if (lo[i] < best) best = lo[i], k = i, sign = -1.0f;
      if (hi[i] < best) best = hi[i], k = i, sign = 1.0f;
    }
    float n[3] = {}, p[3] = {c.x, c.y, c.z};
    n[k] = sign;
    p[k] += sign * best;
    h.pos = {p[0], p[1], p[2]}, h.normal = {n[0], n[1], n[2]}, h.dist = 0.0f;
    return true;
  }
  static bool cast(const Box* first, const Box* last, const Vec3& a, const Vec3& b, float r, RayHit& hit) {
    const float d[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, o[3] = {a.x, a.y, a.z};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    bool found = false;
    float best = 2.0f;
    for (const Box* bx = first; bx != last; ++bx) {
      const Box& x = *bx;
      const float lo[3] = {x.lo.x - r, x.lo.y - r, x.lo.z - r}, hi[3] = {x.hi.x + r, x.hi.y + r, x.hi.z + r};
      float t0 = 0.0f, t1 = 1.0f;
      int axis = -1;
      float sign = 0.0f;
      bool miss = false;
      for (int k = 0; k < 3 && !miss; k++) {
        if (std::fabs(d[k]) < 1e-9f) {
          miss = o[k] < lo[k] || o[k] > hi[k];
          continue;
        }
        float ta = (lo[k] - o[k]) / d[k], tb = (hi[k] - o[k]) / d[k];
        float s = -1.0f;
        if (ta > tb) std::swap(ta, tb), s = 1.0f;
        if (ta > t0) t0 = ta, axis = k, sign = s;
        t1 = std::fmin(t1, tb);
        miss = t0 > t1;
      }
      if (miss || axis < 0 || t0 >= best) continue;
      found = true;
      best = t0;
      float nv[3] = {};
      nv[axis] = sign;
      const Vec3 n = {nv[0], nv[1], nv[2]};
      const Vec3 c = {o[0] + d[0] * t0, o[1] + d[1] * t0, o[2] + d[2] * t0};
      hit = {};
      hit.normal = n;
      hit.pos = {c.x - n.x * r, c.y - n.y * r, c.z - n.z * r};
      hit.dist = t0 * len;
    }
    return found;
  }
};

Vec3 at(float x, float y, float z) { return {kOrigin.x + x, kOrigin.y + y, kOrigin.z + z}; }

// The floor (top y = 0) and a block whose face is z = 0 (normal -z), x -width..width, its roof at `height`, around x
// = region (a separate area per ledge layout: the ledge paths of every region are in one file, gen_groundexit_world.py).
BoxWorld blockWorld(float region, float height, float width) {
  BoxWorld w;
  w.boxes.push_back({at(region - 60, -1, -60), at(region + 60, 0, 60)});
  w.boxes.push_back({at(region - width, 0, 0), at(region + width, height, 12)});
  return w;
}

// The floor alone around x = region.
BoxWorld floorWorld(float region) {
  BoxWorld w;
  w.boxes.push_back({at(region - 60, -1, -60), at(region + 60, 0, 60)});
  return w;
}

// The floor and a beam 0.3 m wide along x (x region-5..region+5, z -0.15..0.15), its top at `height`; its perch path
// runs along the top's centre.
BoxWorld beamWorld(float region, float height) {
  BoxWorld w;
  w.boxes.push_back({at(region - 60, -1, -60), at(region + 60, 0, 60)});
  w.boxes.push_back({at(region - 5, 0, -0.15f), at(region + 5, height, 0.15f)});
  return w;
}

// Behind the hero looking along +z.
Mat4 cameraAt(const Vec3& p) { return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {p.x, p.y, p.z, 1}}}; }

[[noreturn]] void fail(const char* scenario, int frame, const char* msg) {
  std::fprintf(stderr, "%s frame %d: %s\n", scenario, frame, msg);
  std::abort();
}

struct Expect {
  const char* name;
  const char* via;     // the traversal state that must run before the ground state
  const char* ground;  // the first hosted ground state
  const char* back;    // the state handed back from: run or idle
  float groundY;       // height of the surface it lands on, from kOrigin
  float minSpeed;      // least planar hand-back speed from run (idle: at most 0.5 m/s)
};

using PadFn = std::function<Pad(int frame)>;

void scenario(const Expect& e, const char* tuning, const char* graph, BoxWorld& world, Seed seed, const PadFn& padAt) {
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  traversal->enter(seed, world);
  Observed observed{seed.pos, seed.vel};
  int via = -1, grounded = -1, back = -1;
  std::string sequence, last, groundClip;
  uint32_t groundClass = 0;
  Output out{};
  for (int f = 0; f < 600 && back < 0; ++f) {
    out = traversal->step(1.0f / 30.0f, padAt(f), observed, world);
    observed = {out.pos, out.vel};
    if (last != out.state) {
      last = out.state;
      sequence += (sequence.empty() ? "" : " ") + last + "@" + std::to_string(f);
    }
    if (via < 0 && last == e.via) via = f;
    if (out.cancelled) fail(e.name, f, "cancelled");
    if (grounded < 0 && out.anim.move == Move::Ground) {
      grounded = f;
      if (via < 0) fail(e.name, f, ("ground state before " + std::string(e.via) + ": " + sequence).c_str());
      if (last != e.ground) fail(e.name, f, ("first ground state is not the requested one: " + sequence).c_str());
      const ClipPlay clip = anim.current();  // throws on a class without a baked clip
      if (clip.clips[0].empty()) fail(e.name, f, "ground state shows no playable clip");
      groundClass = anim.heroGraph().Current(0)->cls->hash();
      groundClip = clip.clips[0];
    }
    if (grounded >= 0) {
      if (out.anim.move != Move::Ground) fail(e.name, f, ("left the ground states: " + sequence).c_str());
      // Within TryRun's 0.2 m (mover +0x6e0) of the surface: a ground state starts where the old state left the hero.
      if (!(out.up.y > 0.999f && std::fabs(out.pos.y - kPedOrigin - kOrigin.y - e.groundY) < 0.2f))
        fail(e.name, f, "ground state not upright on the ground");
    }
    if (out.grounded) {
      if (grounded < 0) fail(e.name, f, ("handed back before a hosted ground state: " + sequence).c_str());
      back = f;
    }
  }
  if (back < 0) fail(e.name, -1, ("no hand-back within 20 s: " + sequence).c_str());
  const float speed = std::hypot(out.vel.x, out.vel.z);
  const bool run = std::strcmp(e.back, "run") == 0;
  if (last != e.back || (run ? !(speed > e.minSpeed) : speed > 0.5f) || std::fabs(out.vel.y) > 0.5f)
    fail(e.name, back, ("hand-back state or carried velocity: " + sequence).c_str());
  std::printf("%s: %s; ground %d class %08x clip %s, hand-back %d in %s at %.2f m/s\n", e.name, sequence.c_str(),
              grounded, groundClass, groundClip.c_str(), back, last.c_str(), speed);
  std::fflush(stdout);
}

// RT held and the stick at (lx, ly) from frame `from` to frame `to` (exclusive), released otherwise.
PadFn hold(float lx, float ly, int from = 0, int to = 1 << 30) {
  return [=](int f) {
    Pad p;
    p.rt = 1.0f;
    if (f >= from && f < to) p.lx = lx, p.ly = ly;
    return p;
  };
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: groundexit_host <tuning.tst> <data/anim/graph>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  const Mat4 camera = cameraAt(at(0, 4, -9)), low = cameraAt(at(200, 2, -7));
  {
    // TopMount's exit at its clip's end: TransitionRun(1, ...) on the roof.
    BoxWorld w = blockWorld(0.0f, 7.0f, 10.0f);
    Seed seed{at(0, 3.0f + kPedOrigin, -3.0f), {0, 2, 8}, {0, 0, 1}, camera, 0.0f, 0.0f};
    scenario({"wall_topmount", "wall_run", "run", "run", 7.0f, 1.0f}, argv[1], argv[2], w, seed, hold(0, 1));
  }
  {
    // WallRunMove's CheckTransitions under 0.2 m of the floor, not running up: TryRun with the stick held.
    BoxWorld w = blockWorld(200.0f, 30.0f, 50.0f);
    Seed seed{at(200, 0.1f + kPedOrigin, -0.7f), {2, 0.5f, 6}, {0, 0, 1}, low, 0.0f, 0.0f};
    scenario({"wall_tryrun", "wall_run", "run", "run", 0.0f, 1.0f}, argv[1], argv[2], w, seed, hold(1.0f, 0.5f));
  }
  {
    // The same with the stick released once on the wall: TryRun declines (no stick), TryIdle takes it.
    BoxWorld w = blockWorld(200.0f, 30.0f, 50.0f);
    Seed seed{at(200, 0.1f + kPedOrigin, -0.7f), {2, 0.5f, 6}, {0, 0, 1}, low, 0.0f, 0.0f};
    scenario({"wall_tryidle", "wall_run", "idle", "idle", 0.0f, 0.0f}, argv[1], argv[2], w, seed, hold(1.0f, 0.5f, 0, 2));
  }
  {
    // SprintMount from the fall onto the 1.5 m block's roof edge; at its exit TM +0x70 TransitionRun(type, 0, 1, ...,
    // 0.01) with the packed forward (ForcedDir).
    BoxWorld w = blockWorld(400.0f, 1.5f, 10.0f);
    Seed seed{at(400, 0.5f + kPedOrigin, -2.5f), {0, 3, 7}, {0, 0, 1}, cameraAt(at(400, 2.5f, -8.5f)), 0.0f, 0.0f};
    scenario({"mount_run", "sprint_mount", "run", "run", 1.5f, 1.0f}, argv[1], argv[2], w, seed, hold(0, 1));
  }
  {
    // The same with the stick released on the roof edge: TM +0x68 TransitionIdle(0, 0, 0, anim != 0, anim, ...).
    BoxWorld w = blockWorld(400.0f, 1.5f, 10.0f);
    Seed seed{at(400, 0.5f + kPedOrigin, -2.5f), {0, 3, 7}, {0, 0, 1}, cameraAt(at(400, 2.5f, -8.5f)), 0.0f, 0.0f};
    scenario({"mount_idle", "sprint_mount", "idle", "idle", 1.5f, 0.0f}, argv[1], argv[2], w, seed, hold(0, 1, 0, 6));
  }
  {
    // Perched on a 0.6 m beam (Seed::perch), the stick to the side from frame 30: BeamIdle's walk-off 0x1204a40 asks
    // HeroStateRun with its own data (+0x43 the packed stick); the hand-back is the Run's first step, on the beam.
    BoxWorld w = beamWorld(800.0f, 0.6f);
    Seed seed{at(800, 0.6f + kPedOrigin, 0), {}, {1, 0, 0}, cameraAt(at(800, 2.6f, -6)), 0.0f, 0.0f};
    seed.perch = true;
    scenario({"perch_walkoff", "beam_idle", "run", "run", 0.6f, 0.5f}, argv[1], argv[2], w, seed,
             [](int f) {
               Pad p;
               if (f >= 30) p.ly = -1.0f;
               return p;
             });
  }
  {
    // Y in the fall from 30 m (peter_zip_wings' glide input, the stick as its pad): the glide's landing 0x143d9d0
    // requests HeroStateJumpLand with the packed velocity direction and a 0.35 s Run timer.
    BoxWorld w = floorWorld(1000.0f);
    Seed seed{at(1000, 30 + kPedOrigin, -40), {0, 0, 12}, {0, 0, 1}, cameraAt(at(1000, 32, -46)), 0.0f, 0.0f};
    scenario({"wings_land", "glide", "jump_land", "run", 0.0f, 1.0f}, argv[1], argv[2], w, seed,
             [](int f) {
               Pad p;
               p.lx = 12000.0f / 32767.0f, p.ly = 1.0f;
               if (f >= 5 && f < 13) p.buttons = Pad::Y;
               return p;
             });
  }
  return 0;
}
