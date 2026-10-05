// GTA host wall crawl perch jumps through the whole traversal (msm2host::makePorted, as the plugin and tse_game run
// it), over a box world far from LS: the floor and a 30 m face at z = 0 (normal -z). The hero falls 3 m short of the
// face with the stick held toward it, lands, and the ground wall engage 0x112b6c0 takes the face; it climbs, lets the
// stick go 2 s into the crawl; after 8 s of crawl Idle, Idle's TM +0x570 / +0x590 enter HeroStateWallCrawlPerch (graph
// class WallPerch_Idle). 1 s into the
// perch a button: A takes TM +0x2d8 (TransitionPerchJump 0x1112620), B TM +0x2e0 (TransitionPerchDrop 0x1112830); both
// request HeroStateJump of type 0x19, which the air host runs on its kind 0x19 snapshot (AirTuning::crawlPerchJump).
// Checked: one HeroStateJumpLocal OnEnter request (answers log) on the jump state's first frame, of type 0x19 with the
// transition's anim and +0x58..+0x67: A as MSM2's at testset.1004-0159/swing_hang frame 2124 (stick neutral there
// too: WallPerch_Jump 0x2b589664, vy 5, speed 6, gravities 12.5), B 0xeceab7e2, 2/3, 2, 20/9 and the hero gravity; the
// hero lands off the face (A more than 2 m out) upright on the floor in a hosted ground state and is handed back.
// Frames at 30 Hz. Usage: crawl_perch_host <data/gta/tuning/high_swings.tst> <data/anim/graph>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../common/box_queries.h"
#include "answers.h"
#include "ported.h"
#include "recording.h"
#include "swing_anim_graph.h"
#include "traversal.h"

using namespace msm2host;

namespace {

// Far from every LS ledge path, perch and zip point (groundexit_host's region 8000 + 1600).
constexpr Vec3 kOrigin{9600.0f, 0.0f, 8000.0f};
constexpr uint32_t kWallPerchIdle = 0x50cf2567;

using Box = boxq::Box;

// groundexit_host's box world.
class BoxWorld final : public World {
public:
  std::vector<Box> boxes;
  void gather(Vec3, float, std::vector<Volume>&) override {}
  bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return boxq::cast(boxes.data(), boxes.data() + boxes.size(), a, b, 0.0f, hit); }
  bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override {
    return boxq::cast(boxes.data(), boxes.data() + boxes.size(), a, b, r, hit);
  }
  bool capsuleCast(Vec3 a, Vec3 b, float r, Vec3 move, RayHit& hit) override {
    std::vector<RayHit> h;
    capsuleCasts(a, b, r, move, 1, 0, h);
    if (h.empty()) return false;
    hit = h[0];
    return true;
  }
  void rays(Vec3 a, Vec3 b, uint16_t n, uint16_t mask, std::vector<RayHit>& out) override {
    boxq::nearest(boxes, n, mask, out, [&](const Box& x, RayHit& h) { return boxq::cast(&x, &x + 1, a, b, 0.0f, h); });
  }
  void sweeps(Vec3 a, Vec3 b, float r, uint16_t n, uint16_t mask, std::vector<RayHit>& out) override {
    boxq::nearest(boxes, n, mask, out, [&](const Box& x, RayHit& h) { return boxq::cast(&x, &x + 1, a, b, r, h); });
  }
  void capsuleCasts(Vec3 a, Vec3 b, float r, Vec3 move, uint16_t n, uint16_t mask,
                    std::vector<RayHit>& out) override {
    boxq::nearest(boxes, n, mask, out, [&](const Box& x, RayHit& h) { return boxq::capsule(x, a, b, r, move, h); });
  }
  void convexCasts(const std::vector<Vec3>& pts, float r, Vec3 move, uint16_t n, uint16_t mask,
                   std::vector<RayHit>& out) override {
    boxq::nearest(boxes, n, mask, out, [&](const Box& x, RayHit& h) { return boxq::convex(x, pts, r, move, h); });
  }
  void overlap(Vec3 c, float r, std::vector<RayHit>& out) override {
    out.clear();
    for (const Box& x : boxes) {
      RayHit h{};
      if (boxq::touch(x, c, r, h)) out.push_back(h);
    }
  }
  Mat4 entityTransform(int) override { std::abort(); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

Vec3 at(float x, float y, float z) { return {kOrigin.x + x, kOrigin.y + y, kOrigin.z + z}; }

[[noreturn]] void fail(const char* scenario, int frame, const std::string& msg) {
  std::fprintf(stderr, "%s frame %d: %s\n", scenario, frame, msg.c_str());
  std::abort();
}

struct Expect {
  const char* name;
  uint16_t button;
  uint32_t anim;  // the request's +0x2c
  float vy, speed, gravity;  // +0x58, +0x5c, +0x60
  float minOut;   // least distance off the face at the landing
};

void scenario(const Expect& e, const char* tuning, const char* graph) {
  BoxWorld w;
  w.boxes.push_back({at(-60, -1, -60), at(60, 0, 60)});
  w.boxes.push_back({at(-20, 0, 0), at(20, 30, 12)});
  GraphSwingAnim anim(graph, std::string(std::getenv("HOME")) + "/Games/MSM2", "peter");
  auto traversal = makePorted(tuning, anim);
  const Mat4 camera = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {kOrigin.x, 4.0f, kOrigin.z - 9.0f, 1}}};
  Seed seed{at(0, 2.0f + kPedOrigin, -3.0f), {0, 6, 5}, {0, 0, 1}, camera, 0.0f, 0.0f};
  const std::string log = std::string("crawl_perch_") + e.name + ".answers";
  answers::open(log);
  traversal->enter(seed, w);
  Observed observed{seed.pos, seed.vel};
  int crawl = -1, perch = -1, press = -1, jump = -1, ground = -1, back = -1;
  std::string sequence, last;
  float jumpZ = 0.0f, landZ = 0.0f;
  Output out{};
  for (int f = 0; f < 900 && back < 0; ++f) {
    answers::frame(uint32_t(f));
    Pad pad;
    if (crawl < 0 || f < crawl + 60) pad.ly = 1.0f;  // toward the face until 2 s into the crawl
    if (perch >= 0 && f == perch + 30) pad.buttons = e.button, press = f;
    out = traversal->step(1.0f / 30.0f, 1.0 / 30.0, pad, observed, w);
    observed = {out.pos, out.vel};
    if (last != out.state) {
      last = out.state;
      sequence += (sequence.empty() ? "" : " ") + last + "@" + std::to_string(f);
    }
    if (out.cancelled) fail(e.name, f, "cancelled");
    if (crawl < 0 && last == "wall_crawl") crawl = f;
    if (perch < 0 && last == "wall_crawl" && anim.heroGraph().Current(0)->cls->hash() == kWallPerchIdle) perch = f;
    if (jump < 0 && last == "jump") jump = f, jumpZ = out.pos.z - kOrigin.z;
    if (jump >= 0 && ground < 0 && out.anim.move == Move::Ground) {
      ground = f, landZ = out.pos.z - kOrigin.z;
      if (!(out.up.y > 0.999f && std::fabs(out.pos.y - kPedOrigin - kOrigin.y) < 0.2f))
        fail(e.name, f, "landing not upright on the floor: " + sequence);
    }
    if (out.grounded && jump < 0) fail(e.name, f, "handed back before the perch jump: " + sequence);
    if (out.grounded) back = f;
  }
  answers::close();
  if (perch < 0 || press < 0) fail(e.name, -1, "no perch: " + sequence);
  if (jump < 0 || jump < press) fail(e.name, -1, "no jump after the press: " + sequence);
  if (ground < 0 || back < 0) fail(e.name, -1, "no landing and hand-back: " + sequence);
  int requests = 0;
  uint8_t type = 0;
  uint32_t anim2c = 0;
  float vy = 0, hs = 0, g = 0, jg = 0;
  for (const answers::Record& r : answers::read(log)) {
    if (r.kind != answers::Kind::JumpEnter || r.frame < uint32_t(press) || r.frame > uint32_t(jump)) continue;
    if (r.frame != uint32_t(jump)) fail(e.name, int(r.frame), "jump request not on the jump frame " + std::to_string(jump) + ": " + sequence);
    requests++;
    type = r.data[0x91];
    std::memcpy(&anim2c, r.data.data() + 0x2c, 4);
    std::memcpy(&vy, r.data.data() + 0x58, 4);
    std::memcpy(&hs, r.data.data() + 0x5c, 4);
    std::memcpy(&g, r.data.data() + 0x60, 4);
    std::memcpy(&jg, r.data.data() + 0x64, 4);
  }
  std::printf("%s: %s; perch %d, press %d, jump %d (request type %#x anim %08x vy %.4f speed %.4f gravity %.4f jump "
              "gravity %.4f, z %.2f), ground %d at z %.2f, hand-back %d\n",
              e.name, sequence.c_str(), perch, press, jump, type, anim2c, vy, hs, g, jg, jumpZ, ground, landZ, back);
  if (requests != 1 || type != 0x19 || anim2c != e.anim || vy != e.vy || hs != e.speed || g != e.gravity)
    fail(e.name, jump, "jump request");
  if (e.button == Pad::A && jg != 12.5f) fail(e.name, jump, "jump gravity");
  if (!(jumpZ < 0.0f && landZ < jumpZ - e.minOut)) fail(e.name, ground, "the jump does not leave the face");
  std::fflush(stdout);
  std::remove(log.c_str());
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: crawl_perch_host <tuning.tst> <data/anim/graph>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  scenario({"jump", Pad::A, 0x2b589664, 5.0f, 6.0f, 12.5f, 2.0f}, argv[1], argv[2]);
  scenario({"drop", Pad::B, 0xeceab7e2, __builtin_bit_cast(float, 0x3f2aaaaau), 2.0f,
            __builtin_bit_cast(float, 0x400e38e3u), 0.0f},
           argv[1], argv[2]);
  return 0;
}
