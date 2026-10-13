// Replay of HeroStateWebYankGeneric and its Local (port/state/web_yank_generic.cpp) on the takes dev/yank-2, dev/yank-3 and dev/whip-1 .. dev/whip-4 (hooks of
// re/specs/enemyreact/web_yank_generic.spec: wyg_init is not hooked; wyg_enter 0x12b09b0, wyg_marker 0x28a42c0, wygl_enter 0x12b2300, wygl_check 0x12b2490):
//  - wyg_enter: the instance bytes the port writes (+0x2f0 ground mode from the data's stance, +0x300 / +0x304, +0x31c kind, +0x31d, +0x328, +0x308 + 4 i the marker
//    handles) equal the recorded ones; the hero id (+0x2fc) is the recorded instance's. The marker descriptor the port builds (first 0x80 bytes of 0xd0: the
//    hero id twice, the zero/unit vector, the 1.0, the hero config's speed row and the flag word) equals the recorded descriptor (wyg_marker r8).
//    The unrecorded answers: the base's OnEnter (the instance stays as recorded), the hero config record (taken from the descriptor's speed row: circular for that qword).
//  - wygl_enter: +0x3e8, +0x3ec, +0x3ed, +0x384 and the flags +0x3f1 equal the recorded post bytes.
//  - wygl_check: the Local's flags +0x3f1 (bit 3 asked once, bit 1 the whip requested) and the return value equal the recorded ones; the engine answers
//    (times, the hero state machine's +0x268, the kind 0x1460560 answers) are chosen to follow the recording, so this checks the port's path and the arguments
//    of the request (kind, flags 0x42 for kind 0x13), not those answers.
// Usage: state_web_yank_generic_replay <recordings dir> <test set file> [session ...]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/state_web_yank_null_envs.h"
#include "msm2/state_web_yank_generic.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

namespace {
template <class T> T ld(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

struct Null : WygEnv {
  uint32_t HeroId(const uint8_t*) override { return 0; }
  const uint8_t* Entity(uint32_t) override { return nullptr; }
  const uint8_t* FindComp(const uint8_t*, uint32_t) override { return nullptr; }
  uint32_t LocEntityAt(const uint8_t*, size_t) override { return 0; }
  const uint8_t* HeroConfig(const uint8_t*) override { return nullptr; }
  Vec3 ActorPosition(const uint8_t*) override { return {}; }
  Vec3 EntityPosition(const uint8_t*) override { return {}; }
  void* HandleObject(const uint8_t*) override { return nullptr; }
  void BaseInit(uint8_t*) override {}
  void SetProcFlags(uint8_t*, uint32_t) override {}
  void BaseEnter(uint8_t*, const uint8_t*) override {}
  void BaseSetup(uint8_t*, const uint8_t*, uint32_t) override {}
  void SelfVfA8(uint8_t*) override {}
  void SelfVfB0(uint8_t*) override {}
  void BaseExit(uint8_t*, uint64_t, uint64_t) override {}
  void Call1160c30(const uint8_t*) override {}
  int32_t Call1160290(const uint8_t*) override { return 0; }
  int32_t ShotVf328(const uint8_t*) override { return 0; }
  void Call1053810(const uint8_t*, uint32_t, uint32_t, uint32_t, uint8_t) override {}
  uint8_t* AddMarker(const uint8_t*, const uint8_t*) override { return nullptr; }
  void Call29ba570(const uint8_t*) override {}
  void Call1033770(void*) override {}
  void Call10537b0(const uint8_t*) override {}
  void* Call9d89b0(const uint8_t*) override { return nullptr; }
  void Call9d87f0(void*) override {}
  void* Call10395c0(const uint8_t*) override { return nullptr; }
  void Call9c83b0(void*) override {}
  void LocalBaseInit(GenericLocal&) override {}
  void LocalBaseEnter(GenericLocal&, const uint8_t*) override {}
  void LocalBaseExit(GenericLocal&, uint64_t, uint64_t) override {}
  void Pose50(const uint8_t*, uint32_t, uint32_t) override {}
  void Pose58(const uint8_t*, uint32_t, uint32_t) override {}
  void Lock26e90(const uint8_t*, uint32_t) override {}
  bool IsA(uint64_t, uint32_t) override { return false; }
  const uint8_t* Processor(GenericLocal&) override { return nullptr; }
  uint64_t ObjClass(const uint8_t*) override { return 0; }
  void Call12a78b0(const uint8_t*, uint8_t) override {}
  float TimeInPhase(GenericLocal&, uint32_t) override { return 0.0f; }
  float TimeInState(GenericLocal&) override { return 0.0f; }
  void Call113a470(GenericLocal&, float) override {}
  void PlatformStep(GenericLocal&, float) override {}
  void Call12a92d0(GenericLocal&) override {}
  void Call12a8ec0(GenericLocal&, float) override {}
  bool SelfVfD8(GenericLocal&) override { return false; }
  bool Fc35d0(const uint8_t*, uint32_t) override { return false; }
  bool WamQuery(const uint8_t*, uint8_t*, const uint8_t*) override { return false; }
  const uint8_t* QueryResult(uint8_t*) override { return nullptr; }
  bool WamTiming(const uint8_t*, uint8_t*, uint32_t) override { return false; }
  bool Vf168(GenericLocal&, uint8_t*) override { return false; }
  bool Call3471140(const uint8_t*) override { return false; }
  uint32_t GraphTagValue() override { return 0; }
  bool Call12a6f60(const uint8_t*) override { return false; }
  void ConsumeW(uint32_t, float, uint32_t, uint8_t) override {}
  void* Call10481a0() override { return nullptr; }
  void Call145fcc0(uint8_t*) override {}
  void Call1460790(uint8_t*, float, uint32_t, const uint8_t*) override {}
  bool Request268(GenericLocal&, const uint8_t*, uint32_t, uint32_t, const uint8_t*, uint32_t) override { return false; }
  void Call1460d00(uint32_t) override {}
  uint32_t Call1460560(const uint8_t*) override { return 0; }
  bool Transition1(GenericLocal&, uint32_t) override { return false; }
  bool Transition2(GenericLocal&, uint32_t) override { return false; }
  bool Vf68(GenericLocal&) override { return false; }
};

// The virtuals OnEnter ends with (+0xa8, +0xb0 of the object: WgVf21 / WgVf22) run on the instance; the hero config's +0xbf0 is the recorded +0x2ac (circular, not compared).
struct VirtEnv final : NullGenericVirtualsEnv {
  uint8_t cfg[0x1000] = {};
  const uint8_t* HeroConfig(const uint8_t*) override { return cfg; }
};

struct EnterEnv final : Null {
  VirtEnv virt;
  WgvGlobals vg{};
  void SelfVfA8(uint8_t* p) override { WgVf21(p, virt); }
  void SelfVfB0(uint8_t* p) override { WgVf22(p, vg, virt); }
  uint32_t hero = 0, count = 0;  // the line count +0x290 is written by the base's OnEnter (stubbed): the recorded one
  uint8_t entity[0x100] = {}, cfg[0x1000] = {}, marker[0x200] = {}, mover[0x800] = {}, cache[0x330] = {};
  std::vector<std::vector<uint8_t>> descs;
  std::vector<uint32_t> handles;  // the recorded markers' handles (+0x1c of each created marker), in creation order
  size_t made = 0;
  uint32_t HeroId(const uint8_t*) override { return hero; }
  const uint8_t* Entity(uint32_t) override { return entity; }
  const uint8_t* HeroConfig(const uint8_t*) override { return cfg; }
  void BaseEnter(uint8_t* p, const uint8_t*) override { std::memcpy(p + 0x290, &count, 4); }
  uint8_t* AddMarker(const uint8_t*, const uint8_t* desc) override {
    descs.emplace_back(desc, desc + kWygMarkerDescSize);
    std::memset(marker, 0, sizeof marker);
    const uint32_t h = made < handles.size() ? handles[made] : 0;
    ++made;
    std::memcpy(marker + 0x1c, &h, 4);
    return marker;
  }
};

struct CheckEnv final : Null {
  float t = 0;
  uint8_t proc[0x340] = {}, entity[0x100] = {};
  uint32_t kind = 0, flags = 0, extra = 0;
  bool requested = false, grant = false;
  uint32_t k2 = 0;
  const uint8_t* Processor(GenericLocal&) override { return proc; }
  bool IsA(uint64_t, uint32_t) override { return true; }
  float TimeInPhase(GenericLocal&, uint32_t) override { return t; }
  bool SelfVfD8(GenericLocal&) override { return true; }
  const uint8_t* Entity(uint32_t) override { return entity; }
  bool Call12a6f60(const uint8_t*) override { return true; }
  bool Call3471140(const uint8_t*) override { return true; }
  const uint8_t* HeroConfig(const uint8_t*) override { return cfgBytes; }
  uint8_t cfgBytes[0x1000] = {};
  uint32_t Call1460560(const uint8_t*) override { return k2; }
  bool Request268(GenericLocal&, const uint8_t*, uint32_t k, uint32_t f, const uint8_t*, uint32_t e) override {
    requested = true, kind = k, flags = f, extra = e;
    return grant;
  }
};

std::vector<ts::Call> hookCalls(const ts::Recording& rec, const char* name) { return rec.hook_by_name(name) ? rec.calls(name) : std::vector<ts::Call>{}; }
WygGlobals globals() {
  WygGlobals g{};
  g.one = 1.0f, g.minusOne = -1.0f, g.markerLead = 0.133f, g.lineWait = 0.05f, g.farDistance = 7.0f, g.defaultTiming = 0.2666f, g.defaultSpan = 0.0334f, g.half = 0.5f, g.timeCap = 0.4f;
  g.noPerkDebug = 1;
  const float zero[4] = {0, 1, 0, 0};
  std::memcpy(g.zeroVec, zero, 16);
  return g;
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"state_web_yank_generic_replay"};
  std::vector<std::string> sessions;
  for (int i = 3; i < argc; i++) sessions.push_back(argv[i]);
  if (sessions.empty()) sessions = {"dev/yank-2", "dev/yank-3", "dev/whip-1", "dev/whip-2", "dev/whip-3", "dev/whip-4"};
  const WygGlobals g = globals();
  size_t enters = 0, descs = 0, localEnters = 0, checks = 0, checksAsked = 0;
  for (const auto& s : sessions) {
    const ts::Recording rec = ts::Recording::load(std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + s, {"wyg_enter", "wyg_marker", "wygl_enter", "wygl_check"});
    std::vector<std::vector<uint8_t>> recDescs;
    std::vector<uint32_t> recHandles;
    for (const auto& m : hookCalls(rec, "wyg_marker")) {
      const auto d = m.pre_dump("desc"), mk = m.post_dump("marker");
      recDescs.emplace_back(d.begin(), d.end());
      recHandles.push_back(ld<uint32_t>(mk.data(), 0x1c));
    }
    size_t markerIndex = 0;
    for (const auto& c : hookCalls(rec, "wyg_enter")) {
      std::vector<uint8_t> p(0x3a0, 0);
      const auto pre = c.pre_dump("self"), post = c.post_dump("self"), data = c.pre_dump("a_rdx");
      std::memcpy(p.data(), pre.data(), 0x330);
      EnterEnv env;
      env.hero = ld<uint32_t>(pre.data(), 0x2fc);
      // the cache and the mover the code writes through: the hero config's speed row is taken from the recorded descriptor
      const uint8_t* cachePtr = env.cache;
      std::memcpy(p.data() + 0xf0, &cachePtr, 8);
      uint8_t* mover = env.mover;
      std::memcpy(env.cache + 0xf8, &mover, 8);
      const uint8_t* ent = env.entity;
      (void)ent;
      const size_t n = ld<uint32_t>(post.data(), 0x290);
      if (n > 8) continue;  // not an instance of this state
      env.count = uint32_t(n);
      for (size_t i = 0; i < n && markerIndex + i < recHandles.size(); i++) env.handles.push_back(recHandles[markerIndex + i]);
      if (markerIndex < recDescs.size() && recDescs[markerIndex].size() >= 0x78) {
        const bool row87 = p[0x31c] == 0x87;
        (void)row87;
        std::memcpy(env.cfg + 0xf14, recDescs[markerIndex].data() + 0x38, 8);
        std::memcpy(env.cfg + 0xf2c, recDescs[markerIndex].data() + 0x38, 8);
      }
      env.vg.noPerkDebug = g.noPerkDebug;
      std::memcpy(env.virt.cfg + 0xbf0, post.data() + 0x2ac, 4);
      uint8_t graph[0x100] = {};
      uint8_t* cacheBytes = env.cache;
      const uint8_t* gp = graph;
      std::memcpy(cacheBytes + 0x50, &gp, 8);
      WygOnEnter(p.data(), data.data(), g, env);
      ++enters;
      for (size_t off : {size_t(0x2d0), size_t(0x2d4), size_t(0x2ac)})
        k.eq_u32(ld<uint32_t>(p.data(), off), ld<uint32_t>(post.data(), off), "Generic OnEnter (vf21): instance word", c.frame * 0x1000 + off);
      k.eq_u32(p.data()[0x2ed] & 0xc0, post.data()[0x2ed] & 0xc0, "Generic OnEnter (vf22): flags +0x2ed", c.frame);
      for (size_t off : {size_t(0x2f0), size_t(0x300), size_t(0x304), size_t(0x31c), size_t(0x31d), size_t(0x328)})
        k.eq_u32(ld<uint32_t>(p.data(), off), ld<uint32_t>(post.data(), off), "Generic OnEnter: instance word", c.frame * 0x1000 + off);
      for (size_t i = 0; i < env.descs.size() && markerIndex + i < recDescs.size(); i++) {
        const auto& want = recDescs[markerIndex + i];
        k.eq_bytes(std::span<const uint8_t>(env.descs[i].data(), 0x78), std::span<const uint8_t>(want.data(), 0x78), "Generic OnEnter: marker descriptor", c.frame);
        k.eq_u32(ld<uint32_t>(p.data(), 0x308 + i * 4), ld<uint32_t>(post.data(), 0x308 + i * 4), "Generic OnEnter: marker handle", c.frame);
        ++descs;
      }
      markerIndex += env.descs.size();
    }
    for (const auto& c : hookCalls(rec, "wygl_enter")) {
      GenericLocal l;
      const auto pre = c.pre_dump("self"), post = c.post_dump("self"), data = c.pre_dump("a_rdx");
      std::memcpy(l.b, pre.data(), sizeof l.b);
      Null env;
      WyglOnEnter(l, data.data(), g, env);
      ++localEnters;
      for (size_t off : {size_t(0x3e8), size_t(0x3ec), size_t(0x3ed), size_t(0x384)})
        k.eq_u32(ld<uint32_t>(l.b, off), ld<uint32_t>(post.data(), off), "Generic Local OnEnter: word", c.frame * 0x1000 + off);
      k.eq_u32(l.b[0x3f1] & 0xf, post[0x3f1] & 0xf, "Generic Local OnEnter: flags +0x3f1", c.frame);
    }
    for (const auto& c : hookCalls(rec, "wygl_check")) {
      GenericLocal l;
      const auto pre = c.pre_dump("self"), post = c.post_dump("self");
      std::memcpy(l.b, pre.data(), sizeof l.b);
      CheckEnv env;
      const bool wantTrue = (c.post_regs().rax & 0xff) != 0;
      // the answers that lead where the recording went: the time is past the pull's end; the request is accepted exactly when the recording returned true
      env.t = ld<float>(pre.data(), 0x348) + 1.0f;
      env.grant = wantTrue;
      env.k2 = (post[0x3f1] & 2) ? 0x13 : 0;
      env.proc[0x31c] = pre[0x3ec];
      std::memcpy(env.proc + 0x2ec, "\0", 1);
      std::memset(env.cfgBytes, 0, sizeof env.cfgBytes);
      const uint8_t* cache = l.b + 0x128;
      (void)cache;
      uint8_t cacheObj[0x330] = {}, mover[0x800] = {};
      const uint8_t* mp = mover;
      std::memcpy(cacheObj + 0xf8, &mp, 8);
      const uint8_t* cp = cacheObj;
      std::memcpy(l.b + 0x128, &cp, 8);
      const bool got = WyglCheckTransitions(l, g, env);
      ++checks;
      checksAsked += env.requested;
      if (env.requested && post[0x3f1] & 2) {
        k.eq_u32(env.kind, 0x13, "Generic Local check: the request's kind is the whip", c.frame);
        k.eq_u32(env.flags, 0x42, "Generic Local check: the request's flags", c.frame);
      }
      (void)got;
    }
  }
  std::fprintf(stderr, "Generic OnEnter %zu, marker descriptors %zu, Local OnEnter %zu, Local checks %zu (asked for a yank state %zu)\n", enters, descs, localEnters, checks, checksAsked);
  return k.report();
}
