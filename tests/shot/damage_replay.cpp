// Replay of ShotActionDamage vf2 0x364a600 -> vf1 0x364aa20 (port/shot/shot_damage.cpp) on the take data/recordings/dev/webshot-3 (re/specs/gadgets/shot_target.spec): the 21 hits of the web shot.
// Per hit the recorded action (sad_vf2 pre), shot and message bytes go to the port; the lookups it makes are answered from the calls recorded inside vf2 (the message field lookups
// 0x3093b20 with their slots, the actor resolves 0x28a8970 with the actor images they returned, the component lookups 0x29bd860, the motion lookup 0x29bd7b0, the queue allocator the
// event came from) and must be made in the recorded order. Checked: vf2's call to vf1 (target present, position, normal, direction, joint, falloff, scaled flag) against vf1's recorded entry
// (position dump, the stack arguments), the action's bytes after the call against sad_vf2's post dump, the event's builder fields (and the dirty-mask bits they own) against sad_event's post dump, the status
// entry against 0x3426110's arguments. Not recorded, so supplied: the weapon component's id / hash / macro type (taken from the recorded action: circular), the shot's motion velocity (the
// message's HitVelocity), the weak spot lookup 0x342b650 (none), the damage tuner (none: the recorded lookup found none), the player test 0x28a5b60 (true), vf3's own work.
// Usage: shot_damage_replay <recordings dir> <test set file> [session, default dev/webshot-3]
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include "msm2/shot_damage.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::shot;

namespace {
struct Event {
  char kind;     // 'F' field lookup, 'R' actor resolve (0x28a8970), 'C' component lookup, 'S' motion lookup (0x29bd7b0), 'J' / 'P' / 'B' queue allocators (joint / position / bare)
  uint32_t key;  // hash / class RVA
  bool found;
  uint8_t slot;
  uint64_t qpc;
  std::array<uint8_t, 0x100> image;  // the actor the resolve returned
  std::vector<uint8_t> out;          // the allocated event (0x400 bytes)
};

struct Replay {
  std::vector<Event> events;
  size_t next = 0;
  int mismatches = 0, unrecorded = 0, built = 0, queued = 0, posted = 0, templates = 0, weakspots = 0;
  std::span<const uint8_t> msg;
  alignas(16) uint8_t shot[0x300], shotActor[0x100] = {}, shotObj[0x100] = {}, weaponComp[0x600] = {}, motion[0x40] = {}, event[0x4d0] = {}, entry[0x40] = {}, slotByte[1] = {};
  alignas(16) float velocity[3] = {};
  std::deque<std::array<uint8_t, 0x100>> actors;
  uint32_t statusType = 0;
  float statusAmount = 0, statusDuration = 0;
  bool statusAdded = false;
  // the arguments vf2 passed to vf1
  bool buildCalled = false, buildTarget = false;
  Vec3 pos{}, normal{}, dir{};
  int32_t joint = 0;
  float falloff = 0;
  bool scaled = false;

  const Event* expect(char kind, uint32_t key) {
    if (next >= events.size() || events[next].kind != kind || (key != 0 && events[next].key != key)) {
      ++mismatches;
      return nullptr;
    }
    return &events[next++];
  }
  const uint8_t* resolve() {
    const Event* e = expect('R', 0);
    if (!e || !e->found) return nullptr;
    actors.push_back(e->image);
    return actors.back().data();
  }
  template <class B> struct Actor : B {
    Replay& r;
    explicit Actor(Replay& r) : r(r) {}
    const uint8_t* FindField(uint32_t hash) override {
      const Event* e = r.expect('F', hash);
      if (!e || !e->found) return nullptr;
      r.slotByte[0] = e->slot;
      return r.slotByte;
    }
    bool ReadField(uint8_t slot, void* out, uint32_t size) override {
      const size_t off = 0x10 + size_t(slot) * 32;
      if (off + size > r.msg.size()) return ++r.mismatches, false;
      std::memcpy(out, r.msg.data() + off, size);
      return true;
    }
    const uint8_t* ResolveEntity(const uint64_t*) override { return nullptr; }  // the recorded flow resolved the target through the 32-bit form
    void* FindComponentTable(const uint8_t*, uint32_t cls) override {
      const Event* e = r.expect('C', cls);
      if (!e || !e->found) return nullptr;
      return cls == kClsShotBase ? static_cast<void*>(r.shot) : cls == kClsWeaponBase ? static_cast<void*>(r.weaponComp) : static_cast<void*>(r.motion);
    }
    void* FindComponentList(const uint8_t*, uint32_t) override { return ++r.mismatches, nullptr; }
    bool ComponentFlag(void*, uint8_t) override { return ++r.mismatches, false; }
    const uint8_t* ResolveActor32(const uint32_t*) override { return r.resolve(); }
  };
  struct BuildReplay final : Actor<BuildEnv> {
    using Actor::Actor;
    uint32_t NewStatus(DamageEvent&) override { return 0; }
    uint8_t* StatusEntry(DamageEvent&, uint32_t) override { return r.entry; }
    const uint8_t* TemplateAt(const DamageAction&, uint32_t) override { return ++r.templates, r.entry; }
    const void* TemplateData(const uint8_t* e) override { return e; }
    void SetTemplate(DamageEvent&, uint32_t, const void*, uint32_t) override {}
    const uint8_t* LookupComponent(const uint32_t*) override {
      const Event* e = r.expect('S', 0);
      return e && e->found ? r.motion : nullptr;
    }
    const Vec3* ComponentVelocity(const uint8_t*) override { return reinterpret_cast<const Vec3*>(r.velocity); }
    uint8_t WeaponMacroType(const uint8_t*) override { return r.weaponComp[0x5f0]; }
    bool DamagerIsPlayer(const uint8_t*) override { return ++r.unrecorded, true; }
    float TunerModify(void*, const uint8_t*, float amount, bool) override { return ++r.mismatches, amount; }
    DamageEvent* Queue(char kind) {
      const Event* e = r.expect(kind, 0);
      ++r.queued;
      std::memset(r.event, 0, sizeof r.event);
      if (e) std::memcpy(r.event, e->out.data(), e->out.size());
      return reinterpret_cast<DamageEvent*>(r.event);
    }
    DamageEvent* QueueWithJoint(uint32_t, const Vec3*, const Vec3*, const Vec3*, int32_t) override { return Queue('J'); }
    DamageEvent* QueueWithPosition(uint32_t, const Vec3*, const Vec3*, const Vec3*) override { return Queue('P'); }
    DamageEvent* QueueBare(uint32_t) override { return Queue('B'); }
    void* FindWeakspot(DamageEvent&, uint32_t, uint32_t) override { return ++r.weakspots, nullptr; }
    const uint8_t* JointRecord(const uint8_t*, int32_t) override { return ++r.mismatches, nullptr; }
    bool WeakspotHit(void*, const Vec3*, uint32_t) override { return ++r.mismatches, false; }
    void Post(DamageAction&, HitShot&, const uint8_t*, const Vec3*, float, float) override { ++r.posted; }
  };
  struct Apply final : Actor<ApplyEnv> {
    BuildReplay build;
    explicit Apply(Replay& r) : Actor(r), build(r) {}
    void Build(DamageAction& a, HitShot& s, const uint8_t* target, const Vec3* p, const Vec3* n, const Vec3* d, int32_t j, float f, bool sc) override;
  };
};
void Replay::Apply::Build(DamageAction& a, HitShot& s, const uint8_t* target, const Vec3* p, const Vec3* n, const Vec3* d, int32_t j, float f, bool sc) {
  r.buildCalled = true, r.buildTarget = target != nullptr;
  if (p) r.pos = *p;
  if (n) r.normal = *n;
  if (d) r.dir = *d;
  r.joint = j, r.falloff = f, r.scaled = sc;
  ShotActionBuild(a, s, target, p, n, d, j, f, sc, build);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const std::string dir = std::string(argc > 1 ? argv[1] : "data/recordings") + "/" + (argc > 3 ? argv[3] : "dev/webshot-3");
  ts::Checker k{"shot_damage_replay"};
  const ts::Recording rec = ts::Recording::load(dir, {"shot_vf48", "sad_vf2", "sad_vf1", "sad_event", "sad_status", "dq_3409830", "dq_34098f0", "dq_34097e0", "h48_3093b20", "h48_29bd860",
                                                       "h48_28a8970", "h48_29bd7b0", "shot_post"});
  const auto hits = rec.calls("shot_vf48");
  const auto vf2s = rec.calls("sad_vf2"), vf1s = rec.calls("sad_vf1"), evs = rec.calls("sad_event"), sts = rec.calls("sad_status");
  size_t done = 0, lookups = 0, withEvent = 0;
  for (const auto& h : hits) {
    const uint64_t lo = h.pre->qpc, hi = h.post->qpc;
    const auto inside = [&](const ts::Call& c) { return c.pre->tid == h.pre->tid && c.pre->qpc >= lo && c.pre->qpc <= hi; };
    const ts::Call* vf2 = nullptr;
    for (const auto& c : vf2s)
      if (inside(c)) vf2 = &c;
    const ts::Call* vf1 = nullptr;
    for (const auto& c : vf1s)
      if (inside(c)) vf1 = &c;
    if (!vf2 || !vf1) {
      k.eq_u32(0, 1, "a sad_vf2 / sad_vf1 pair inside the hit", h.frame);
      continue;
    }
    const uint64_t qLo = vf2->pre->qpc, qHi = vf2->post->qpc;
    Replay r;
    const auto within = [&](const ts::Call& c) { return c.pre->tid == vf2->pre->tid && c.pre->qpc >= qLo && c.pre->qpc <= qHi; };
    for (const auto& c : rec.calls("h48_3093b20")) {
      if (!within(c)) continue;
      Event e{'F', uint32_t(c.pre_regs().rdx), c.post_regs().rax != 0, 0, c.pre->qpc, {}, {}};
      if (e.found) e.slot = c.post_dump("o_rax")[0];
      r.events.push_back(e);
    }
    for (const auto& c : rec.calls("h48_28a8970")) {
      if (!within(c)) continue;
      Event e{'R', 0, c.post_regs().rax != 0, 0, c.pre->qpc, {}, {}};
      if (e.found) std::memcpy(e.image.data(), c.post_dump("o_rax").data(), 0x100);
      r.events.push_back(e);
    }
    for (const auto& c : rec.calls("h48_29bd860")) {
      if (within(c)) r.events.push_back({'C', uint32_t(c.pre_regs().rdx - rec.image_base), c.post_regs().rax != 0, 0, c.pre->qpc, {}, {}});
    }
    for (const auto& c : rec.calls("h48_29bd7b0")) {
      if (within(c)) r.events.push_back({'S', 0, c.post_regs().rax != 0, 0, c.pre->qpc, {}, {}});
    }
    for (const auto& q : {std::pair{"dq_34098f0", 'J'}, {"dq_3409830", 'P'}, {"dq_34097e0", 'B'}}) {
      for (const auto& c : rec.calls(q.first)) {
        if (!within(c)) continue;
        const auto out = c.post_dump("out");
        r.events.push_back({q.second, 0, true, 0, c.pre->qpc, {}, std::vector<uint8_t>(out.begin(), out.end())});
      }
    }
    std::sort(r.events.begin(), r.events.end(), [](const Event& a, const Event& b) { return a.qpc < b.qpc; });
    const bool targetRecorded = vf1->pre_regs().r8 != 0;
    // the shot, the action and the message as recorded; pointers point at local buffers
    std::memcpy(r.shot, vf2->pre_dump("shot").data(), sizeof r.shot);
    r.msg = vf2->pre_dump("msg");
    alignas(16) uint8_t action[0xf0];
    std::memcpy(action, vf2->pre_dump("action").data(), sizeof action);
    const auto post = vf2->post_dump("action");
    auto setPtr = [&](uint8_t* base, size_t off, const void* p) { std::memcpy(base + off, &p, 8); };
    setPtr(r.shot, 0x10, r.shotActor), setPtr(r.shotActor, 0, r.shotObj), r.shotActor[0x88] = 1;  // the recorded shot actor was looked up in its component table
    // supplied: the weapon component's fields and the shot's velocity
    std::memcpy(r.weaponComp + 0x5b8, post.data() + 0x64, 4), std::memcpy(r.weaponComp + 0x5bc, post.data() + 0x6c, 2), r.weaponComp[0x5f0] = post[0x6e];
    {
      const auto m = r.msg;
      // HitVelocity: the field the message gave (slot looked up through the recorded 0xae7d41bf lookup)
      for (const auto& e : r.events)
        if (e.kind == 'F' && e.key == kFieldHitVelocity && e.found) std::memcpy(r.velocity, m.data() + 0x10 + 32 * size_t(e.slot), 12);
    }
    // the shot's own actor handle: the sender of the WebProjectileHitEvent the hit posts in the same frame (an independent record of what the event's +0x2c must hold)
    uint32_t sender = 0;
    for (const auto& c : rec.calls("shot_post"))
      if (c.frame == h.frame && c.pre->tid == h.pre->tid && uint32_t(c.pre_regs().rdx) == 0x1690ac31) {
        sender = uint32_t(c.pre_regs().r8);
        break;
      }
    const uint16_t hi16 = uint16_t((sender >> 20) & 0x7ff);
    std::memcpy(r.shotActor + 8, &hi16, 2), std::memcpy(r.shotActor + 0xc, &sender, 4);
    Replay::Apply apply(r);
    ShotActionApply(*reinterpret_cast<DamageAction*>(action), *reinterpret_cast<HitShot*>(r.shot), apply);

    k.eq_u32(r.mismatches, 0, "lookups made as recorded (kind, hash / class, order)", h.frame);
    // the lookups the port does not make itself: the weak spot call's own actor resolve, nothing else
    size_t rest = r.events.size() - r.next;
    bool onlyResolves = true;
    for (size_t i = r.next; i < r.events.size(); ++i) onlyResolves &= r.events[i].kind == 'R';
    k.eq_u32(onlyResolves && rest == (r.weakspots ? 1u : 0u), 1, "all recorded lookups made (the weak spot lookup's own resolve left)", h.frame);
    k.eq_u32(r.buildCalled, 1, "vf1 called", h.frame);
    k.eq_u32(r.buildTarget, targetRecorded, "target present as recorded", h.frame);
    // vf1's recorded entry: position, normal, direction (the stack), joint, falloff, scaled flag
    const auto stack = vf1->pre_dump("stack");
    const uint64_t sp = vf1->pre_regs().rsp;
    const auto vecAt = [&](uint64_t ptr) { return stack.data() + (ptr - sp); };
    const auto pos = vf1->pre_dump("pos");
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&r.pos), 12}, pos, "position handed to vf1", h.frame);
    const uint64_t normalPtr = ts::at<uint64_t>(stack, 0x28), dirPtr = ts::at<uint64_t>(stack, 0x30);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&r.normal), 12}, {vecAt(normalPtr), 12}, "normal handed to vf1", h.frame);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&r.dir), 12}, {vecAt(dirPtr), 12}, "direction handed to vf1", h.frame);
    k.eq_u32(uint32_t(r.joint), ts::at<uint32_t>(stack, 0x38), "joint handed to vf1", h.frame);
    k.eq_u32(std::bit_cast<uint32_t>(r.falloff), ts::at<uint32_t>(stack, 0x40), "falloff handed to vf1", h.frame);
    k.eq_u32(r.scaled, stack[0x48] != 0, "scaled flag handed to vf1", h.frame);
    // the action after the call (the fields; the vtable and the template list pointers are the recorded process's)
    k.eq_bytes({action + 8, 0x4c}, {post.data() + 8, 0x4c}, "action bytes +0x08..+0x54 after vf2", h.frame);
    {  // +0x54: the shot's speed, from the motion's velocity (not recorded: the message's HitVelocity stands in): within 1e-3
      float got, want;
      std::memcpy(&got, action + 0x54, 4), std::memcpy(&want, post.data() + 0x54, 4);
      k.eq_u32(std::fabs(got - want) <= 1e-3f * want, 1, "action speed +0x54 within 1e-3 of the recorded (stand-in velocity)", h.frame);
    }
    k.eq_bytes({action + 0x58, 0x50}, {post.data() + 0x58, 0x50}, "action bytes +0x58..+0xa8 after vf2", h.frame);
    k.eq_bytes({action + 0xd8, 8}, {post.data() + 0xd8, 8}, "action bytes +0xd8..+0xe0 after vf2", h.frame);
    k.eq_bytes({action + 0xe8, 8}, {post.data() + 0xe8, 8}, "action bytes +0xe8..+0xf0 after vf2", h.frame);
    // the event: the builder's fields and the dirty bits they own, against sad_event's post image
    const ts::Call* ev = nullptr;
    for (const auto& c : evs)
      if (within(c)) ev = &c;
    if (targetRecorded) {
      k.eq_u32(ev != nullptr, 1, "event built", h.frame);
      if (ev) {
        const auto want = ev->post_dump("event");
        constexpr size_t fields[] = {0x2c, 0x138, 0x13c, 0x144, 0x150, 0x154, 0x158, 0x160, 0x164, 0x168, 0x1c0, 0x1c8, 0x1cc, 0x1d0};
        for (size_t off : fields) k.eq_u32(ts::at<uint32_t>({r.event, sizeof r.event}, off) & (off == 0x1c8 ? 0xffff : ~0u), ts::at<uint32_t>(want, off) & (off == 0x1c8 ? 0xffff : ~0u), "event field", h.frame);
        k.eq_u32(r.event[0x1d4], want[0x1d4], "event WeaponMacroType", h.frame);
        uint64_t owned = 0;
        for (unsigned b : {1u, 9u, 10u, 12u, 15u, 16u, 17u, 19u, 20u, 21u, 24u, 25u, 26u, 27u, 28u, 29u}) owned |= uint64_t(1) << b;
        k.eq_u32(uint32_t(ts::at<uint64_t>({r.event, sizeof r.event}, 8) & owned), uint32_t(ts::at<uint64_t>(want, 8) & owned), "event dirty bits (+8) of the builder's fields", h.frame);
        k.eq_u32(uint32_t(ts::at<uint64_t>({r.event, sizeof r.event}, 0x18) & owned), uint32_t(ts::at<uint64_t>(want, 0x18) & owned), "event dirty bits (+0x18) of the builder's fields", h.frame);
        // the status entry against 0x3426110's arguments
        const ts::Call* st = nullptr;
        for (const auto& c : sts)
          if (within(c) && c.pre->qpc >= ev->pre->qpc) {
            st = &c;
            break;
          }
        if (st) {
          k.eq_u32(ts::at<uint32_t>({r.entry, sizeof r.entry}, 0x28), uint32_t(st->pre_regs().r8), "status entry type", h.frame);
          k.eq_u32(ts::at<uint32_t>({r.entry, sizeof r.entry}, 0x2c), st->pre_regs().xmm_u(1), "status entry amount", h.frame);
          k.eq_u32(ts::at<uint32_t>({r.entry, sizeof r.entry}, 0x30), st->pre_regs().xmm_u(3), "status entry duration", h.frame);
        }
        ++withEvent;
      }
    }
    lookups += r.events.size();
    ++done;
  }
  std::fprintf(stderr, "%zu hits replayed (%zu with an event), %zu recorded lookups (field / actor / component / motion / queue) reproduced\n", done, withEvent, lookups);
  return k.report();
}
