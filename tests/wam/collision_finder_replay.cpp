// Replay of the WAMCollisionFinder's BehindTarget read 0xfbed60 (port/wam/collision_finder.cpp BehindTargetRead) on takes recorded with
// re/specs/enemyreact/melee_into_collision.spec: the record before the call, every answer the original took inside it in its order (the target's position,
// Coll_GetResult and the first hits' fraction, position, normal, body and material, what the target stands on and the matrix inverted for it), and the record
// after. The target resolves when the call asked anything; its mover component exists when 0x35135e0 was asked. Also printed from the issues 0xfbfc60: the
// range the original added to MaxWallCollisionRange (the targets' body radius). Not replayed: the issue itself (the target's mover and the hero's transform
// are not in the take).
// Usage: wam_collision_finder_replay <recordings dir> [session ...]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "msm2/wam_collision_finder.h"
#include "recording.h"

using namespace msm2;

namespace {
[[noreturn]] void Die(const char* what, uint64_t frame) {
  std::fprintf(stderr, "wam_collision_finder_replay: frame %llu: %s\n", (unsigned long long)frame, what);
  std::exit(2);
}
Vec3 V(std::span<const uint8_t> b) {
  Vec3 v;
  std::memcpy(&v, b.data(), 12);
  return v;
}
struct Answer {
  std::string hook;
  const ts::Call* call;
};
struct Env final : wam::CollisionFinderEngine {
  std::vector<Answer> answers;
  size_t at = 0;
  uint64_t frame = 0;
  uint8_t mover[8] = {}, ground[0x10] = {}, body[0x10] = {};
  Mat4 groundMatrix{};
  std::vector<std::vector<uint8_t>> results;  // the HitList headers Coll_GetResult returned
  const ts::Call& Next(const char* hook) {
    if (at >= answers.size() || answers[at].hook != hook) Die((std::string("the port asks ") + hook + " where the original asked " + (at < answers.size() ? answers[at].hook : "nothing")).c_str(), frame);
    return *answers[at++].call;
  }
  uint64_t Actor(uint32_t) override { return answers.empty() ? 0 : 1; }
  uint64_t HeroActor() override { Die("HeroActor", frame); }
  Vec3 HeroPosition() override { Die("HeroPosition", frame); }
  const uint8_t* ActorTransform(uint64_t) override { Die("ActorTransform", frame); }
  Vec3 ActorPosition(uint64_t) override { return V(Next("cf_pos").post_dump("pos")); }
  const uint8_t* Mover(uint64_t) override { return at < answers.size() && answers[at].hook == "cf_ground" ? mover : nullptr; }
  bool BodyRadius(uint64_t, float*) override { Die("BodyRadius", frame); }
  const uint8_t* MoverGround(const uint8_t*) override {
    const ts::Call& c = Next("cf_ground");
    if (!c.post_regs().rax) return nullptr;
    std::memcpy(ground, c.post_dump("g").data(), sizeof ground);
    std::memcpy(&groundMatrix, Next("cf_inverse").pre_dump("m").data(), sizeof groundMatrix);  // the object's transform, or the identity it stood in for
    const Mat4* m = &groundMatrix;
    std::memcpy(ground, &m, 8);
    return ground;
  }
  uint64_t Request(uint64_t) override { Die("Request", frame); }
  void ReleaseRequest(uint64_t) override {}
  uint32_t IssueSweep(uint64_t, const Vec3&, const Vec3&, float) override { Die("IssueSweep", frame); }
  uint64_t CollResult(uint8_t* handle) override {
    const ts::Call& c = Next("cf_result");
    if (std::memcmp(handle, c.pre_dump("handle").data(), 4)) Die("Coll_GetResult asked for another handle", frame);
    const uint32_t none = 0xffff;
    std::memcpy(handle, &none, 4);
    if (!c.post_regs().rax) return 0;
    const auto b = c.post_dump("res");
    results.emplace_back(b.begin(), b.end());
    return results.size();
  }
  uint16_t CollHitCount(uint64_t r) override {
    uint16_t n;
    std::memcpy(&n, results[r - 1].data() + 0xa, 2);
    return n;
  }
  float CollHitFraction(uint64_t) override { return Next("cf_fraction").post_regs().xmm_f(0); }
  Vec3 CollHitPosition(uint64_t) override { return V(Next("cf_hitpos").post_dump("pos")); }
  Vec3 CollHitNormal(uint64_t) override { return V(Next("cf_normal").post_dump("n")); }
  const uint8_t* CollHitBody(uint64_t) override {
    const ts::Call& c = Next("cf_body");
    if (!c.post_regs().rax) return nullptr;
    std::memcpy(body, c.post_dump("body").data(), sizeof body);
    return body;
  }
  uint32_t CollHitMaterial(uint64_t) override { return uint32_t(Next("cf_material").post_regs().rax); }
  const uint8_t* MeleeConfig() override { return nullptr; }
  void ClearSpaceIssue(uint8_t*) override {}
  void ClearSpaceRead(uint8_t*) override {}
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wam_collision_finder_replay"};
  std::vector<std::string> sessions;
  for (int i = 2; i < argc; i++) sessions.push_back(argv[i]);
  if (sessions.empty()) sessions = {"dev/intocollision-1"};
  const char* const inner[] = {"cf_pos", "cf_result", "cf_fraction", "cf_hitpos", "cf_normal", "cf_body", "cf_material", "cf_ground", "cf_inverse"};
  size_t reads = 0, gone = 0, types[4] = {}, onObject = 0;
  std::map<int, size_t> radius;  // the issue's added range in mm -> count
  for (const auto& s : sessions) {
    std::set<std::string> hooks = {"cf_read", "cf_issue"};
    hooks.insert(std::begin(inner), std::end(inner));
    const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + s, hooks);
    std::vector<std::vector<ts::Call>> held;
    std::vector<std::pair<const ts::CallRecord*, Answer>> all;  // by the place of their entry in the recording (sequence numbers are per hook)
    for (const char* h : inner) {
      held.push_back(rec.calls(h));
      for (const ts::Call& c : held.back()) all.push_back({c.pre, {h, &c}});
    }
    std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    const std::vector<ts::Call> readCalls = rec.calls("cf_read");
    for (size_t i = 0; i < readCalls.size(); ++i) {
      const ts::Call& c = readCalls[i];
      if (!c.post) continue;
      Env env;
      env.frame = c.frame;
      // the answers of this call: the helpers' calls on its thread between its entry and its return
      const auto first = std::lower_bound(all.begin(), all.end(), c.pre, [](const auto& a, const ts::CallRecord* at) { return a.first < at; });
      for (auto it = first; it != all.end() && it->first < c.post; ++it)
        if (it->second.call->post && it->first->tid == c.pre->tid) env.answers.push_back(it->second);
      std::vector<uint8_t> fin(c.pre_dump("fin").begin(), c.pre_dump("fin").end()), r(c.pre_dump("rec").begin(), c.pre_dump("rec").end());
      wam::BehindTargetRead(fin.data(), r.data(), env);
      if (env.at != env.answers.size()) Die("the original asked more than the port", c.frame);
      const auto post = c.post_dump("rec");
      k.eq_bytes({r.data(), r.size()}, post, "the record after 0xfbed60", c.frame);
      ++reads;
      uint32_t type;
      std::memcpy(&type, post.data() + 0xa0, 4);
      if (env.answers.empty()) ++gone;
      else if (type < 4) ++types[type];
      for (const Answer& a : env.answers) onObject += a.hook == "cf_inverse";
    }
    for (const ts::Call& c : rec.calls("cf_issue")) {
      if (!c.post) continue;
      const auto fin = c.pre_dump("fin"), pre = c.pre_dump("rec"), post = c.post_dump("rec");
      const float base = pre[0x1ac] & 2 ? ts::at<float>(pre, 0x1a4) : ts::at<float>(fin, 0xdd0);
      ++radius[int(std::lround((ts::at<float>(post, 0x9c) - base) * 1000.0f))];
    }
  }
  std::fprintf(stderr, "%zu reads replayed: type 0 %zu, 1 (wall) %zu, 2 (drop) %zu, 3 (low) %zu, target gone %zu, on an object %zu; the issues' added range (mm x count):", reads, types[0],
               types[1], types[2], types[3], gone, onObject);
  for (const auto& [mm, n] : radius) std::fprintf(stderr, " %d x %zu", mm, n);
  std::fprintf(stderr, "\n");
  return k.report();
}
