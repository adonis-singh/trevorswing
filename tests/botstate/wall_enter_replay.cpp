// Replay of BotStateWallStuck::OnEnter 0x896610 (port/botstate/wall_stuck.cpp) on the takes data/recordings/dev/webshot-5 and webshot-4 (hook wallstuck_enter: the state before and after, 0x300 bytes, and the request, 0x100).
// The port runs on the recorded request and the state before; what the recorded state after fixes is compared: the request copy (+0x78 .. +0xf4), the state bits (+0xf6) and the bot's own handle (+0xfc), the end flag, the clips, the end clip's
// slot, the matrix and the world point and axes (+0x154 .. +0x1b8), the phase set by the warp start (+0xf4), the speed (+0x1d4). Not recorded, so supplied (the recorded value is answered back, so these fields are not checks): the bot's actor
// (a fake with the recorded handle and an identity matrix), the target entity (none: identity matrix), the graph's direction tag (+0x1bc), the offset event (+0x1d8), the config float (+0x110), the mover position (+0x148).
// Usage: botstate_wall_enter_replay <recordings dir> <test set file> [session ...; default dev/webshot-5 dev/webshot-4]
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/wall_stuck.h"
#include "null_env.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::botstate;

namespace {
struct EnterReplay final : botstate_test::NullEnv {
  const uint8_t* post = nullptr;
  alignas(16) uint8_t target[0x100] = {};
  const uint8_t* ResolveEntity(const uint64_t*) override { return target; }
  const uint8_t* ResolveActor32(const uint32_t*) override { return target; }
  uint32_t GraphTag(const uint8_t*, uint32_t) override { return ts::at<uint32_t>({post, 0x1e0}, 0x1bc); }
  float OffsetEvent(const uint8_t*) override { return ts::at<float>({post, 0x1e0}, 0x1d8); }
  float ConfigFloat(const uint8_t*, uint32_t, uint32_t) override { return ts::at<float>({post, 0x1e0}, 0x110); }
  const Vec3* MoverPosition(uint8_t*, Vec3* buffer, uint8_t) override { return std::memcpy(buffer, post + 0x148, 12), buffer; }
  float WarpTime(void*, uint32_t) override { return 0.0f; }
  void AnimGraphBlend(void*, float, uint32_t) override {}
  bool ReleaseClip(uint32_t, uint32_t, float) override { return true; }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"botstate_wall_enter_replay"};
  size_t calls = 0;
  std::vector<std::string> sessions;
  for (int a = 3; a < argc; ++a) sessions.push_back(argv[a]);
  if (sessions.empty()) sessions = {"dev/webshot-5", "dev/webshot-4"};
  for (const std::string& name : sessions) {
    const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + name, {"wallstuck_enter"});
    for (const auto& c : rec.calls("wallstuck_enter")) {
      alignas(16) uint8_t state[0x300];
      std::memcpy(state, c.pre_dump("self").data(), sizeof state);
      const auto post = c.post_dump("self");
      const auto request = c.pre_dump("request");
      EnterReplay env;
      env.post = post.data();
      // the bot's actor: a fake carrying the recorded handle, with an identity object matrix; the owner with a body
      alignas(16) uint8_t actor[0x100] = {}, object[0x100] = {}, owner[0x200] = {}, body[0x800] = {};
      const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
      std::memcpy(object, identity, sizeof identity);
      const void* objectPtr = object;
      std::memcpy(actor, &objectPtr, 8);
      const uint32_t handle = ts::at<uint32_t>(post, WallStuck::kOwnHandle);
      const uint16_t hi = uint16_t((handle >> 20) & 0x7ff);
      const uint32_t lo = handle & 0xfffff;
      std::memcpy(actor + 8, &hi, 2), std::memcpy(actor + 0xc, &lo, 4);
      const void* bodyPtr = body;
      std::memcpy(owner + 0xf8, &bodyPtr, 8);
      const void* actorPtr = actor;
      const void* ownerPtr = owner;
      std::memcpy(state + WallStuck::kActor, &actorPtr, 8), std::memcpy(state + WallStuck::kOwner, &ownerPtr, 8);
      WallStuck s;
      std::memcpy(s.b, state, sizeof s.b);
      OnEnter(s, env, request.data());
      const auto range = [&](size_t from, size_t to, const char* what) { k.eq_bytes({s.b + from, to - from}, {post.data() + from, to - from}, what, c.frame); };
      range(0x78, 0xf4, "request copy and flags (+0x78 .. +0xf4)");
      range(0xf4, 0xf5, "phase after the warp start");
      range(0xf6, 0xf7, "state bits");
      range(0xfc, 0x100, "own handle");
      range(0x114, 0x116, "first contact, +0x115");
      range(0x154, 0x1b8, "matrix, world point and axes");
      range(0x1b8, 0x1b9, "ended flag");
      range(0x1c0, 0x1d0, "clips and the joint record");
      range(0x1d4, 0x1d5 + 3, "warp speed");
      range(0x1dc, 0x1dd, "peel requested");
      k.eq_u32(uint32_t(s.at<uint8_t>(WallStuck::kHitCount)), uint32_t(post[WallStuck::kHitCount]), "hit actor count", c.frame);
      ++calls;
    }
  }
  std::fprintf(stderr, "%zu OnEnter calls replayed\n", calls);
  return k.report();
}
