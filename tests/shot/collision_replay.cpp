// Replay of BasicShotMotion::IssueCollision (port/shot/shot_collision.cpp) on the take data/recordings/dev/webshot-1 (re/specs/gadgets/shot.spec): for
// every flight frame of the web shot's motion, the motion image after that frame's HomingShotMotion vf53 (the batch 0x361c210 runs IssueCollision
// after it) goes through the port; the ray / sweep queries it issues must be the recorded ones (return addresses 0x361a2a6 / 0x361a342 of q_ray /
// q_sweep, in order) and the handle fields (+0x160, +0x164, +0x180, +0x184), the segment end (+0x1cc) and +0x235 must be the bytes of the motion image
// at the next frame's motion vf60 (before anything else of that frame touches them). Not recorded, so supplied from that next image: the handles the
// world returned (each query's answer, in issue order: +0x164 then +0x160) and the vf40 answer (+0x1cc); the shot's position (the "from" of the
// queries, in registers' pointers only) is not compared.
// Usage: shot_collision_replay <recordings dir> <test set file> [session, default dev/webshot-1]
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "msm2/shot_motion.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::shot;

namespace {
struct ReplayEnv final : CollisionEnv {
  ShotLook shot{};
  Vec3 travel{}, end{};
  uint32_t answers[2] = {0xffff, 0xffff};
  int next = 0;
  std::vector<char> kinds;
  const ShotLook& Shot() override { return shot; }
  Vec3 Travel() override { return travel; }
  void RequestInit() override {}
  uint64_t ShotOwner() override { return 0; }
  void RequestFilter(uint64_t) override {}
  Vec3 PredictEnd(const Vec3&, float) override { return end; }
  void Vf56(Vec3*, Vec3*) override {}
  void Vf57(Vec3*) override {}
  uint32_t IssueRay(const Vec3&, const Vec3&) override { return kinds.push_back('r'), answers[next++ & 1]; }
  uint32_t IssueSweep(const Vec3&, const Vec3&, float) override { return kinds.push_back('s'), answers[next++ & 1]; }
  void RequestCommit() override {}
  void ExclusionRelease() override {}
  void RequestRelease() override {}
  Vec3 ExtraOffset(float) override { return {}; }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/webshot-1");
  ts::Checker k{"shot_collision_replay"};
  const ts::Recording rec = ts::Recording::load(dir, {"homing_vf53", "motion_vf60", "q_ray", "q_sweep"});
  const auto vf60 = rec.calls("motion_vf60");
  const auto h53 = rec.calls("homing_vf53");
  std::set<uint64_t> motions;
  for (const auto& c : vf60) motions.insert(c.pre_regs().rcx);
  // The batch's queries by frame in issue order ('r' ray, 's' sweep): 0x361a2a6 / 0x361a342 return into IssueCollision's main pair.
  std::map<uint64_t, std::vector<std::pair<uint64_t, char>>> queries;
  for (const char* h : {"q_ray", "q_sweep"}) {
    for (const auto& c : rec.calls(h)) {
      const uint64_t ret = ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base;
      if (ret == 0x361a2a6 || ret == 0x361a342) queries[c.frame].push_back({c.pre->qpc, ret == 0x361a2a6 ? 'r' : 's'});
    }
  }
  for (auto& [f, v] : queries) std::sort(v.begin(), v.end());
  // The last HomingShotMotion vf53 of a frame, per motion; and the first vf60 image of the next frame.
  std::map<uint64_t, const ts::Call*> lastH53;
  for (const auto& c : h53)
    if (motions.count(c.pre_regs().rcx)) lastH53[c.frame] = &c;
  std::map<uint64_t, const ts::Call*> firstVf60;
  for (const auto& c : vf60) firstVf60.emplace(c.frame, &c);
  size_t frames = 0, skipped = 0, bytes = 0, withQueries = 0;
  for (const auto& [f, h] : lastH53) {
    const auto next = firstVf60.find(f + 1);
    const auto q = queries.find(f);
    if (next == firstVf60.end() || q == queries.end()) {
      ++skipped;  // the hit frame (the shot is gone the next frame) or a frame without batch queries
      continue;
    }
    const auto in = h->post_dump("this");
    const auto out = next->second->pre_dump("this");
    CollisionMotion m;
    std::memcpy(&m, in.data(), sizeof m);
    ReplayEnv env;
    env.answers[0] = ts::at<uint32_t>(out, 0x164);
    env.answers[1] = ts::at<uint32_t>(out, 0x160);
    env.end = ts::at<Vec3>(out, 0x1cc);
    const float a = ts::at<float>(in, 0x198), dx = ts::at<float>(in, 0x214), dy = ts::at<float>(in, 0x218), dz = ts::at<float>(in, 0x21c);
    env.travel = {float(-sf(a) * sf(dx)), float(-sf(a) * sf(dy)), float(-sf(a) * sf(dz))};  // vf45 0x361a060
    IssueCollision(m, 0.0167f, env);
    std::string want, got(env.kinds.begin(), env.kinds.end());
    for (auto& [t, c] : q->second) want += c;
    k.eq_u32(got == want, 1, "queries issued (ray, sweep order)", f);
    uint8_t mb[sizeof m];
    std::memcpy(mb, &m, sizeof m);
    for (uint32_t off : {0x160u, 0x164u, 0x180u, 0x184u, 0x1ccu, 0x1d0u, 0x1d4u, 0x235u}) {
      const size_t n = off == 0x235 ? 1 : 4;
      k.eq_bytes({mb + off, n}, {out.data() + off, n}, "motion bytes after the batch", f);
      bytes += n;
    }
    ++frames;
    withQueries += want.size();
  }
  std::fprintf(stderr, "%zu flight frames replayed (%zu queries; %zu bytes compared), %zu frames skipped (no batch queries or no next frame image)\n", frames,
               withQueries, bytes, skipped);
  return k.report();
}
