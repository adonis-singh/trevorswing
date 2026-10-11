// Replay of ShotWebShooter vf48 0x1692700 (port/shot/shot_hit.cpp) on the take data/recordings/dev/webshot-2 (re/specs/gadgets/shot.spec): the eight hits.
// Per hit the shot's recorded bytes (the flags, the attack delay, the handles) and the message's recorded fields (a, 0x300 bytes: slot s of the message at
// 0x10 + 32 s) go to the port; the lookups it makes are answered from the calls recorded inside vf48 at its own depth (the stack pointer of the call
// is the entry's minus 0xe0; deeper ones belong to the callees): 0x3093b20 (field hash -> slot byte), 0x29bd860 (component class -> found or not),
// 0x28a8970 (the owner's handle) and 0x29bd7b0 (the weapon). The port must make exactly the recorded lookups in the recorded order, read the recorded
// slots, leave the shot's bytes as recorded after the call, call the action once and register the hit with the message's HitNormal. Not recorded, so supplied:
// the objects behind the handles (empty buffers), the shot's action, the entity resolve 0x34d2d20 (the target exists: later lookups on it are recorded).
// Usage: shot_hit_replay <recordings dir> <test set file> [session, default dev/webshot-2]
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/shot_hit.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::shot;

namespace {
struct Event {
  char kind;       // 'F' field lookup, 'C' component, 'R' actor lookup (owner), 'S' weapon lookup
  uint32_t key;    // hash / class RVA
  bool found;
  uint8_t slot;    // the field's slot byte
  uint64_t qpc;
};

struct ReplayEnv final : HitEnv {
  std::vector<Event> events;
  size_t next = 0;
  std::span<const uint8_t> msg;
  alignas(16) uint8_t target[0x100] = {}, owner[0x100] = {}, weapon[0x600] = {}, comp[0x500] = {}, slotByte[1] = {};
  int mismatches = 0, applied = 0, registered = 0, unrecorded = 0;
  Vec3 hitDir{};
  uint32_t rva(const void* cls) const { return uint32_t(reinterpret_cast<uint64_t>(cls)); }

  const Event* expect(char kind, uint32_t key) {
    if (next >= events.size() || events[next].kind != kind || events[next].key != key) {
      ++mismatches;
      return nullptr;
    }
    return &events[next++];
  }
  const uint8_t* FindField(uint32_t hash) override {
    const Event* e = expect('F', hash);
    if (!e || !e->found) return nullptr;
    slotByte[0] = e->slot;
    return slotByte;
  }
  bool ReadField(uint8_t slot, void* out, uint32_t size) override {
    const size_t off = 0x10 + size_t(slot) * 32;
    if (off + size > msg.size()) return ++mismatches, false;
    std::memcpy(out, msg.data() + off, size);
    if (size == 12 && slot == 3) std::memcpy(&hitDir, out, 12);
    return true;
  }
  const uint8_t* ResolveEntity(const uint64_t*) override { return target; }
  void* FindComponentTable(const uint8_t*, uint32_t cls) override {
    const Event* e = expect('C', cls);
    return e && e->found ? comp : nullptr;
  }
  void* FindComponentList(const uint8_t*, uint32_t) override { return ++mismatches, nullptr; }  // every recorded lookup used the table form (0x29bd860)
  bool ComponentFlag(void*, uint8_t) override { return ++unrecorded, false; }
  const uint8_t* JointRecord(const uint8_t*, int32_t) override { return ++unrecorded, nullptr; }
  uint8_t HitZoneIndex(void*, uint32_t) override { return ++unrecorded, 0; }
  const uint8_t* HitZone(void*, uint8_t, bool) override { return ++unrecorded, nullptr; }
  void SetTemplateField(HitShot&, uint32_t, const void*, uint32_t) override { ++unrecorded; }
  const uint8_t* ResolveActor32(const uint32_t*) override {
    const Event* e = expect('R', 0);
    return e && e->found ? owner : nullptr;
  }
  const uint8_t* ShotLookup(const uint32_t*) override {
    const Event* e = expect('S', 0);
    return e && e->found ? weapon : nullptr;
  }
  uint32_t ShooterWeaponKind(const uint8_t*) override { return ++unrecorded, 0; }
  float BlackboardGet(void*, uint32_t) override { return ++unrecorded, 0.0f; }
  void BlackboardSet(void*, const BlackboardFloat*) override { ++unrecorded; }
  uint32_t PassiveQuery(void*) override { return ++unrecorded, 1; }
  uint32_t WeaponType(const uint8_t*) override { return 0xd3d7fd29; }  // the recorded flow goes on to the hit register: the weapon answered "WebShooter"
  const Vec3* ShotPosition(HitShot&) override { static const Vec3 p{}; return &p; }
  void RegisterHit(void* c, uint32_t, uint32_t, const Vec3*, const Vec3* dir, uint16_t) override {
    ++registered;
    if (c != comp || std::memcmp(dir, &hitDir, 12) != 0) ++mismatches;
  }
  void Apply(DamageAction*, HitShot&, void*) override { ++applied; }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/webshot-2");
  ts::Checker k{"shot_hit_replay"};
  const ts::Recording rec = ts::Recording::load(dir, {"shot_vf48", "h48_3093b20", "h48_29bd860", "h48_28a8970", "h48_29bd7b0", "h48_29bea20"});
  const auto hits = rec.calls("shot_vf48");
  size_t lookups = 0, hitsDone = 0;
  for (const auto& h : hits) {
    const uint64_t entrySp = h.pre_regs().rsp, qLo = h.pre->qpc, qHi = h.post->qpc;
    ReplayEnv env;
    for (const auto& s : {std::pair{"h48_3093b20", 'F'}, {"h48_29bd860", 'C'}, {"h48_29bea20", 'L'}, {"h48_28a8970", 'R'}, {"h48_29bd7b0", 'S'}}) {
      for (const auto& c : rec.calls(s.first)) {
        if (c.pre->tid != h.pre->tid || c.pre->qpc < qLo || c.pre->qpc > qHi || c.pre_regs().rsp != entrySp - 0xe0) continue;
        Event e{s.second, 0, c.post_regs().rax != 0, 0, c.pre->qpc};
        if (s.second == 'F') {
          e.key = uint32_t(c.pre_regs().rdx);
          if (e.found) e.slot = c.post_dump("o_rax")[0];
        } else if (s.second == 'C' || s.second == 'L') {
          e.key = uint32_t(c.pre_regs().rdx - rec.image_base);
        }
        env.events.push_back(e);
      }
    }
    std::sort(env.events.begin(), env.events.end(), [](const Event& a, const Event& b) { return a.qpc < b.qpc; });
    // The shot: the recorded bytes with the pointer fields pointing at local buffers.
    alignas(16) uint8_t shot[0x300], action[0xf0] = {}, actor[0x100] = {}, body[0x100] = {};
    const auto pre = h.pre_dump("this"), post = h.post_dump("this");
    std::memcpy(shot, pre.data(), sizeof shot);
    const uint64_t recAction2 = ts::at<uint64_t>(pre, 0x180);
    uint8_t action2[0xf0] = {};
    auto setPtr = [&](size_t off, const void* p) { std::memcpy(shot + off, &p, 8); };
    setPtr(0x10, actor), setPtr(0x170, action), setPtr(0x180, recAction2 ? action2 : nullptr);
    std::memcpy(actor, &body, 8);  // [actor] = the physics object
    env.msg = h.pre_dump("a");
    env.target[0x88] = env.owner[0x88] = 1;
    ShotWebShooterHit(*reinterpret_cast<HitShot*>(shot), const_cast<uint8_t*>(env.msg.data()), env);
    k.eq_u32(env.mismatches, 0, "lookups made as recorded (kind, hash / class, order)", h.frame);
    k.eq_u32(env.next, env.events.size(), "all recorded lookups made", h.frame);
    k.eq_u32(env.applied, 1, "action applied once", h.frame);
    k.eq_u32(env.registered, 1, "hit registered once with the message's HitNormal", h.frame);
    // the bytes after the call, but the pointer fields
    for (size_t off : {size_t(0x10), size_t(0x170), size_t(0x180)}) std::memcpy(shot + off, post.data() + off, 8);
    k.eq_bytes({shot, sizeof shot}, post, "shot bytes after vf48", h.frame);
    lookups += env.events.size();
    ++hitsDone;
  }
  std::fprintf(stderr, "%zu hits replayed, %zu recorded lookups (field / component / actor / weapon) reproduced\n", hitsDone, lookups);
  return k.report();
}
