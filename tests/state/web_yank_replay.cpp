// Replay of HTM +0x268 0x110d4b0 (port/state/web_yank_tm.cpp) on the take data/recordings/dev/yank-1
// (re/specs/enemyreact/synced_throw.spec, harness/hook/specs/testset/state.spec): the five recorded calls. Per call the
// recorded TM bytes (+0x7c4, the throw direction at +0x784), the target actor (+8 / +0xc, the id the location is
// built on), the kind (r8) and flags (r9) go to the port. Not recorded, so supplied: the target's reaction data (the take
// has no hook on the reaction manager, so the answers are the ones that lead where the take went: kind 0x5c has no
// throw descriptor, kind 0x26 has the synced-throw descriptor whose fields are read back from the recorded request data
// (the descriptor-derived fields of that comparison are therefore circular)), the hero's id, the stack arguments.
// Checks: the TM is unchanged by the call in the recording (the port takes it const); the requested state is the one the
// hero entered at that frame (state_enter: HeroStateWebYankGeneric 0x5451248 four times, HeroStateSyncedThrow 0x544d648
// once); the synced throw's data matches the recorded OnEnter data where the TM wrote it (id, size, throw direction +0x2c,
// kind +0x3c, the constructor's +0x44 and +0x4c).
// Usage: state_web_yank_replay <recordings dir> <test set file> [session, default dev/yank-1]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "msm2/state_web_yank.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::state;

namespace {

struct ReplayEnv final : WebYankEnv {
  uint32_t kind = 0;
  uint8_t desc[0x100] = {};
  uint64_t handle = 0;
  uint32_t requested = 0;
  std::vector<uint8_t> data;
  uint32_t Stance() override { return 0; }
  uint32_t ButtonHash(uint32_t) override { return 0; }
  uint64_t FindComponent(const uint8_t*, uint32_t cls) override { return cls == 0xadf08f0 ? 1 : 0; }  // a HitReactGame, no Health
  uint32_t ResolveKind(uint64_t, bool, uint32_t* slot) override { return *slot = kind; }
  bool PacketAccepts(uint64_t, uint32_t, uint32_t) override { return true; }
  bool KindOk(uint64_t, uint32_t, uint32_t) override { return true; }
  bool HealthDown(uint64_t) override { return false; }
  uint8_t HealthFlags(uint64_t) override { return 0; }
  void LocNew(uint32_t) override {}
  void LocSetAttached(uint32_t) override {}
  void LocCopy(uint8_t dst[0x40], bool) override { std::memset(dst, 0, 0x40); }
  void InfoNew() override {}
  bool InfoFill(uint64_t, uint32_t k, uint32_t, WebYankInfo* info) override {
    if (k != 0x26) return false;
    info->desc2c8 = desc;
    return true;
  }
  void InfoDone() override {}
  bool DescHas(const uint8_t* d, uint32_t hash) override { return d == desc && hash == 0xd684e308; }
  bool HasHeld() override { return false; }
  Vec3 MoverVec() override { return {}; }
  uint64_t EntityHandle(const uint8_t*) override { return handle; }
  bool Request(uint32_t cls, const uint8_t* d) override {
    requested = cls;
    data.assign(d, d + d[4]);
    return true;
  }
  bool MachineLocked() override { return false; }
  void Consume(uint32_t) override {}
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/yank-1");
  ts::Checker k{"state_web_yank_replay"};
  const ts::Recording rec = ts::Recording::load(dir, {"st_tm268", "st_data", "st_enter", "state_enter"});
  const auto calls = rec.calls("st_tm268");
  const auto datas = rec.calls("st_data");
  const auto enters = rec.calls("st_enter");
  const auto states = rec.calls("state_enter");
  k.eq_u32(calls.size(), 5, "recorded HTM +0x268 calls", 0);
  const uint64_t kVtGeneric = 0x5451248, kVtSynced = 0x544d648;
  for (const auto& c : calls) {
    const auto tm = c.pre_dump("tm");
    k.eq_bytes(c.post_dump("tm"), tm, "TM unchanged by the call", c.frame);
    const auto target = c.pre_dump("a_rdx");
    ReplayEnv env;
    env.kind = uint32_t(c.pre_regs().r8);
    const uint32_t flags = uint32_t(c.pre_regs().r9);
    // the hero state entered at this frame
    uint64_t vt = 0;
    for (const auto& s : states)
      if (s.frame == c.frame) {
        const uint64_t v = ts::at<uint64_t>(s.pre_dump("vt"), 0) - rec.image_base;
        if (v == kVtGeneric || v == kVtSynced) vt = v;
      }
    const ts::Call* enter = nullptr;
    const ts::Call* dataCall = nullptr;
    for (const auto& e : enters)
      if (e.frame == c.frame) enter = &e;
    for (const auto& d : datas)
      if (d.frame == c.frame) dataCall = &d;
    WebYankGlobals g{};
    g.idSyncedThrow = dataCall ? ts::at<uint32_t>(dataCall->post_dump("data"), 0) : 0;
    std::span<const uint8_t> rdata;
    if (enter) {
      rdata = enter->pre_dump("a_rdx");
      env.handle = ts::at<uint64_t>(rdata, 0x24);
      std::memcpy(env.desc + 0xe0, rdata.data() + 0x40, 4);
      std::memcpy(env.desc + 0xe4, rdata.data() + 0x48, 4);
      std::memcpy(env.desc + 0xdc, rdata.data() + 0x38, 4);
    }
    WebYankTm t{ts::at<uint32_t>(tm, 0x7c4), {ts::at<uint32_t>(tm, 0x784), ts::at<uint32_t>(tm, 0x788), ts::at<uint32_t>(tm, 0x78c)}};
    uint8_t owner[0x20] = {};
    const WebYankArgs a{int32_t(env.kind), flags, false, 0};
    const bool got = TransitionWebYank(t, owner, target.data(), a, g, env);
    k.eq_u32(got, uint32_t(c.post_regs().rax & 1), "result as recorded", c.frame);
    k.eq_u32(env.requested, vt == kVtSynced ? kClsSyncedThrow : kClsWebYankGeneric, "state requested", c.frame);
    k.eq_u32(vt != 0, 1, "hero entered the state at that frame", c.frame);
    if (enter) {
      k.eq_u32(env.data.size(), 0x50, "synced throw data size", c.frame);
      for (size_t off : {size_t(0), size_t(4), size_t(0x2c), size_t(0x30), size_t(0x34), size_t(0x38), size_t(0x3c), size_t(0x40), size_t(0x44), size_t(0x48), size_t(0x4c)})
        k.eq_u32(ts::at<uint32_t>(env.data, off) & (off == 4 ? 0xff : off == 0x4c ? 1 : ~0u), ts::at<uint32_t>(rdata, off) & (off == 4 ? 0xff : off == 0x4c ? 1 : ~0u), "synced throw data field", c.frame);
    }
  }
  std::fprintf(stderr, "%zu recorded HTM +0x268 calls replayed\n", calls.size());
  return k.report();
}
