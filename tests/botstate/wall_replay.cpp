// Replay of BotStateWallStuck's plane code (port/botstate/wall_stuck.cpp) on the takes data/recordings/dev/webshot-5 and webshot-4 (re/specs/gadgets/shot_target3.spec, shot_target2.spec).
// wall_probe_a / wall_probe_b record 0x8970c0 / 0x8971c0 (the joint matrix and the plane) with the state before and after (0x1e0 bytes): the port runs on the recorded state and must write the recorded bytes.
// wallstuck_update records the update vf10 0x897b80 with the state before it (0x300 bytes): the world point and the two world axes of every later frame must be what the plane code makes from that same state's
// request fields and matrix (the update runs the plane code first, the next call's state shows its result). Not recorded, so supplied: the entity behind the target handle (the recorded matrix is the object's matrix).
// Usage: botstate_wall_replay <recordings dir> <test set file> [session ...; default dev/webshot-5 dev/webshot-4]
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>

#include "msm2/wall_stuck.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::botstate;

namespace {
struct ReplayTarget final : WallTargetEnv {
  alignas(16) uint8_t actor[0x100] = {}, object[0x100] = {};
  bool present = false;
  const uint8_t* ResolveEntity(const uint64_t*) override { return present ? actor : nullptr; }
  const uint8_t* ResolveActor32(const uint32_t*) override { return present ? actor : nullptr; }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"botstate_wall_replay"};
  size_t probes = 0, planes = 0, updates = 0, firstFrames = 0;
  for (int a = 3; a < argc || a == 3; ++a) {
    const std::string session = a < argc ? argv[a] : "";
    for (const std::string& name : session.empty() ? std::vector<std::string>{"dev/webshot-5", "dev/webshot-4"} : std::vector<std::string>{session}) {
      const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + name;
      std::set<std::string> keep;  // the takes differ in the hooks their spec had (webshot-4 has only the update)
      {
        std::ifstream spec(dir + "/union.spec");
        std::stringstream text;
        text << spec.rdbuf();
        for (const char* h : {"wall_probe_a", "wall_probe_b", "wallstuck_update"})
          if (text.str().find(std::string("hook ") + h + " ") != std::string::npos) keep.insert(h);
      }
      const ts::Recording rec = ts::Recording::load(dir, keep);
      const auto calls = [&](const char* hook) { return keep.count(hook) ? rec.calls(hook) : std::vector<ts::Call>{}; };
      for (const auto& c : calls("wall_probe_a")) {
        WallStuck s;
        std::memcpy(s.b, c.pre_dump("self").data(), sizeof s.b);
        const auto post = c.post_dump("self");
        ReplayTarget target;
        // the object matrix the recorded call copied (the joint is -1 in the takes: the object's own matrix); the entity answers when the matrix changed or stayed the object's
        target.present = true;
        std::memcpy(target.object, post.data() + WallStuck::kMatrix, 64);
        std::memcpy(target.actor, &(const uint8_t* const&)target.object, 8);
        UpdateJointMatrix(s, target);
        k.eq_bytes({s.b, sizeof s.b}, post, "0x8970c0 state after", c.frame);
        ++probes;
      }
      for (const auto& c : calls("wall_probe_b")) {
        WallStuck s;
        std::memcpy(s.b, c.pre_dump("self").data(), sizeof s.b);
        TransformPlane(s);
        k.eq_bytes({s.b, sizeof s.b}, c.post_dump("self"), "0x8971c0 state after", c.frame);
        ++planes;
      }
      bool first = true;
      for (const auto& c : calls("wallstuck_update")) {
        WallStuck s;
        const auto pre = c.pre_dump("self");
        std::memcpy(s.b, pre.data(), sizeof s.b);
        if (first) {  // the first call has no plane yet
          first = false;
          ++firstFrames;
          continue;
        }
        TransformPlane(s);
        k.eq_bytes({s.b + WallStuck::kWorldPoint, 36}, {pre.data() + WallStuck::kWorldPoint, 36}, "the world point and axes held by the update's pre state", c.frame);
        ++updates;
      }
    }
  }
  std::fprintf(stderr, "%zu joint matrix calls, %zu plane calls, %zu update states checked (first calls skipped: %zu)\n", probes, planes, updates, firstFrames);
  return k.report();
}
