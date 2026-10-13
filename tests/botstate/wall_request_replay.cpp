// Replay of BehaviorBotReactGraph's wall stick request 0x4bd5f0 (port/botstate/wall_request.cpp) on the takes data/recordings/dev/webshot-5 and webshot-4: the hook
// wallstuck_request has the behavior (0x500 bytes) and the finder's feature before the call, the hook wallstuck_enter of the same frame the request as BotStateWallStuck
// received it. The port runs on the recorded behavior and feature and its queued request is compared with the recorded one (every byte the
// builder or the constructor writes: the two bytes after the joint, the three after the flags and the flags' bits 5 .. 7 are never written).
// What the request shows of the port's own work: the point, the normal, the up vector (the bot's up projected onto the wall plane, by bits), the joint, the kind, the
// feature's +0x28, the damager and the damage hash from the behavior, the constructor's words (size, probe length 1.5, flags bit 0).
// Not recorded, so supplied: the bot's object (upright, unscaled: up (0, 1, 0), forward (0, 0, 1)); the wall is the static world (the feature's entity handle is 0 in
// both takes) and its handle bytes are the recorded ones; and answered back from the recorded request, so these are not checks: the base's bytes (+0 .. +0x24) and
// the class id, whether the bot has the webbed status component (+0x60 == 2), the reaction's parameter 0x73874e82 (+0x74), the +0x68 component's bit (+0x78 bit 3).
// Usage: botstate_wall_request_replay <recordings dir> <test set file> [session ...; default dev/webshot-5 dev/webshot-4]
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "msm2/wall_hit.h"
#include "recording.h"

using namespace msm2;

namespace {
struct Replay final : botstate::WallStickEnv {
  const uint8_t* want = nullptr;  // the recorded request
  alignas(16) uint8_t bot[0x100] = {}, object[0x100] = {}, cls[0x20] = {}, component[0x200] = {}, queued[0x7c] = {};
  int requests = 0, unexpected = 0;
  explicit Replay(const uint8_t* recorded) : want(recorded) {
    const float up[3] = {0.0f, 1.0f, 0.0f}, forward[3] = {0.0f, 0.0f, 1.0f}, one = 1.0f;
    std::memcpy(object + 0x10, up, 12), std::memcpy(object + 0x20, forward, 12), std::memcpy(object + 0x74, &one, 4), std::memcpy(object + 0x78, &one, 4);
    const void* p = object;
    std::memcpy(bot, &p, 8);
    std::memcpy(cls + 0xc, want, 4);
    component[0x168] = (want[0x78] & 8) ? 4 : 0;
  }
  const uint8_t* BotActor() override { return bot; }
  const uint8_t* FindComponent(const uint8_t*, uint32_t classRva) override { return classRva == 0xb87a000 && ts::at<uint32_t>({want, 0x7c}, 0x60) == 2 ? component : nullptr; }
  void TrackerEffectStuck(const uint8_t*) override { ++unexpected; }
  void InitBase(uint8_t* request) override { std::memcpy(request, want, 0x24), std::memset(request + 0x24, 0xcd, 0x58); }
  void HandleInit(uint8_t*) override {}
  const uint8_t* StateClass() override { return cls; }
  const uint8_t* EntityActor(const uint8_t* handle) override { return ts::at<uint32_t>({handle, 4}, 0) ? (++unexpected, nullptr) : nullptr; }
  void HandleFromEntity(uint8_t* handle, const uint8_t*) override { std::memcpy(handle, want + 0x24, 8); }
  bool HandleSet(const uint8_t*) override { return false; }
  const uint8_t* MovingSurface(const uint8_t*) override { return ++unexpected, nullptr; }
  Vec3 CarryDir(const uint8_t*, const Vec3&, const Vec3& dir) override { return ++unexpected, dir; }
  Vec3 CarryPoint(const uint8_t*, const Vec3& point) override { return ++unexpected, point; }
  bool Parameter(uint8_t* out, const uint8_t*) override {
    const uint32_t mode = ts::at<uint32_t>({want, 0x7c}, 0x74);
    *out = mode == 2;
    return mode != 0;
  }
  const uint8_t* ComponentFromHandle(const uint8_t*) override { return component; }
  bool Component6cTest(const uint8_t*) override { return false; }
  void MarkActor(const uint8_t*, uint32_t, uint32_t) override {}
  bool SerialUpdate() override { return true; }
  bool DeferOpen() override { return false; }
  void DeferState(const uint8_t*, uint32_t) override { ++unexpected; }
  void RequestState(const uint8_t*, const uint8_t* request) override { std::memcpy(queued, request, sizeof queued), ++requests; }
  void ReactionStarted(uint32_t, uint32_t, uint32_t) override {}
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"botstate_wall_request_replay"};
  size_t calls = 0;
  std::vector<std::string> sessions;
  for (int a = 3; a < argc; ++a) sessions.push_back(argv[a]);
  if (sessions.empty()) sessions = {"dev/webshot-5", "dev/webshot-4"};
  for (const std::string& name : sessions) {
    const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + name, {"wallstuck_request", "wallstuck_enter"});
    std::map<uint64_t, std::vector<uint8_t>> entered;  // frame -> the request BotStateWallStuck's OnEnter got
    for (const auto& c : rec.calls("wallstuck_enter")) {
      const auto request = c.pre_dump("request");
      entered[c.frame].assign(request.begin(), request.begin() + 0x7c);
    }
    for (const auto& c : rec.calls("wallstuck_request")) {
      const auto it = entered.find(c.frame);
      if (it == entered.end()) {
        std::fprintf(stderr, "%s frame %llu: no OnEnter in the request's frame\n", name.c_str(), (unsigned long long)c.frame);
        continue;
      }
      const auto behavior = c.pre_dump("this");
      const auto feature = c.pre_dump("req");
      alignas(16) uint8_t b[0x500], owner[0x100] = {};
      std::memcpy(b, behavior.data(), sizeof b);
      const void* p = owner;
      std::memcpy(b + 8, &p, 8);
      Replay env(it->second.data());
      const bool ret = botstate::WallStickRequest(b, feature.data(), env);
      k.eq_u32(uint32_t(ret), 1, "returns true", c.frame);
      k.eq_u32(uint32_t(env.requests), 1, "one request queued", c.frame);
      k.eq_u32(uint32_t(env.unexpected), 0, "no call the take cannot answer", c.frame);
      const uint8_t* want = it->second.data();
      k.eq_bytes({env.queued, 0x5e}, {want, 0x5e}, "the request to the joint (+0 .. +0x5e)", c.frame);
      k.eq_bytes({env.queued + 0x60, 0x18}, {want + 0x60, 0x18}, "the request from the second joint (+0x60 .. +0x78)", c.frame);
      k.eq_u32(env.queued[0x78] & 0x1fu, want[0x78] & 0x1fu, "the flags' written bits (+0x78)", c.frame);
      const float* f = reinterpret_cast<const float*>(env.queued);
      std::fprintf(stderr, "%s frame %llu: kind %u, point (%.3f, %.3f, %.3f), normal (%.4f, %.4f, %.4f), up (%.4f, %.4f, %.4f), probe %.2f, second joint %d, attach %u, flags %#x\n", name.c_str(),
                   (unsigned long long)c.frame, ts::at<uint32_t>({env.queued, 0x7c}, 0x64), f[14], f[15], f[16], f[17], f[18], f[19], f[20], f[21], f[22], f[27], ts::at<int32_t>({env.queued, 0x7c}, 0x60),
                   ts::at<uint32_t>({env.queued, 0x7c}, 0x74), env.queued[0x78] & 0x1f);
      ++calls;
    }
  }
  std::fprintf(stderr, "%zu requests replayed\n", calls);
  if (!calls) return std::fprintf(stderr, "no request in the takes\n"), 1;
  return k.report();
}
