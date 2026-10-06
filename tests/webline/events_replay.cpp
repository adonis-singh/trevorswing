// Replay of the swing kick's web line (msm2/web_line_events.h) on a recorded session (dev/swingkick-web: specs
// data/scratch/claude-swingkick/take/skweb.spec, data/scratch/claude-airmelee/take/webkick.spec and the webline test
// set spec). Each recorded call runs through the port from its pre dump with an engine that answers what the
// recording implies, and the port's state and rope calls are compared with the recording bit for bit:
// - StartWebLineEvent 0x1032d90 (wk_start: manager, event, OverrideLocation): the line at Attach's entry against
//   wk_attach pre, after Attach against wk_attach post, the acquire against wl_acquire (kind, slot, config, user,
//   f984; the returned handle is the recorded one) and SetFarPoint against wl_target_pt.
// - Update 0x1034e00 (wk_update, dt in xmm1): the post line and SetFarPoint / the release at Die (wl_release).
// - Stop 0x1034720 (wk_stop): the release and the line against its next recorded dump.
// - Die 0x1033870 (skw_line_die): the two releases (Die's and vf3 0x1033340's).
// - SetPoint 0x10330e0 (skw_setpoint): the point mask and points against the next manager dump.
// Engine answers the kick's recording implies (each checked where the recording shows it): the event is enabled
// (a spawn follows), the location index's entity is the attached line's location entity (0: no entity, the far end
// is the manager's slot point set by SetPoint), no component on the hero but SyncedAnimManagerGame and RopeManager, the rope manager
// at the line's +0x48 with +0x500 != 1 (acquire user without 0xe2), the line's rope is live while its handle is
// not 0. The OverrideLocation offset (loc +0x50) is past the 0x50-byte dump: the clip's Offset (0, 0, 0) is used.
// Usage: webline_events_replay <recordings> <session>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "msm2/web_line_events.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::webline;

namespace {

ts::Checker k{"webline_events_replay"};

// A recorded rope call (wl_acquire / wl_target_pt / wl_release) in qpc order.
struct RopeCall {
  uint64_t qpc, frame;
  int kind;  // 0 acquire, 1 far point, 2 release handle
  const ts::Call* c;
};
std::vector<RopeCall> g_rope;

// The recorded rope calls in [from, to).
std::vector<const RopeCall*> Window(uint64_t from, uint64_t to) {
  std::vector<const RopeCall*> v;
  for (const RopeCall& r : g_rope)
    if (r.qpc >= from && r.qpc < to) v.push_back(&r);
  return v;
}

const char* const kKinds[] = {"acquire 0xaac7a0", "SetFarPoint 0xab51d0", "release 0xab25e0"};

struct ReplayEngine final : LineEngine {
  std::vector<const RopeCall*> expect;
  size_t next = 0;
  uint64_t frame = 0;
  uint32_t rope_manager = 0;
  uint32_t synced_entity = 0;
  WebShooterLine* created = nullptr;
  const uint8_t* at_fire = nullptr;  // wk_attach pre: the line at Attach's entry
  bool fired = false;
  WebShooterLine snapshot{};
  Rope live{};

  const RopeCall* Next(int kind) {
    if (next >= expect.size() || expect[next]->kind != kind) {
      k.eq_u32(next < expect.size() ? uint32_t(expect[next]->kind) : 99u, uint32_t(kind), "rope call order", frame);
      return nullptr;
    }
    return expect[next++];
  }
  [[noreturn]] static void Unhosted(const char* what) {
    throw std::logic_error(std::string("webline_events_replay: the recording implies no answer for ") + what);
  }

  bool EventEnabled(const WebLineEvent&) override { return true; }
  uint32_t FrameClock() override { return 0; }  // manager +0xc4, not compared
  WebShooterLine* CreateLine() override {
    if (!created) Unhosted("CreateLine without a wk_attach");
    return created;
  }
  void DestroyLine(WebShooterLine& l) override {  // 0x29ba570(line, 0): vf3, then the destroyed flag
    OnDestroy(l, *this);
    l.flags = uint8_t((l.flags & 0xfe) | 2);
  }
  void ComponentReset(void*) override {}
  WebShooterLine* Line(uint32_t h) override { return created && h == created->handle ? created : nullptr; }
  std::vector<WebShooterLine*> Lines() override { Unhosted("the hero's WebShooterLine list"); }
  uint64_t ActorId() override { return 1; }
  uint32_t ActorHandle() override { return 0x1000001; }  // FireEvent's target, not recorded
  Vec3 ActorPosition() override { return {0, 0, 0}; }  // the facing of a (0, 0, 0) offset
  bool ActorObject(Mat4*, float*) override { return false; }
  bool Entity(uint32_t h, LineEntity*) override {
    if (h != 0) Unhosted("an entity record (the recorded locations have none)");
    return false;
  }
  uint64_t Component(uint64_t entity, uint32_t cls) override {
    if (entity != 1) Unhosted("a component of an entity other than the hero");
    return cls == kSyncedAnimClass ? 2 : cls == kRopeManagerClass ? 3 : 0;
  }
  uint64_t EntityRef(uint32_t h) override {
    if (h != 0) Unhosted("an entity reference");
    return 0;
  }
  bool RefLive(uint64_t) override { Unhosted("0x34d2c40"); }
  uint32_t RefHandle(uint64_t) override { Unhosted("0x34d2e50"); }
  bool Reattach() override { return false; }
  uint32_t SyncedEntity(uint64_t, int32_t) override { return synced_entity; }
  uint8_t AttachPointCount(uint64_t) override { Unhosted("TargetData"); }
  bool AttachPointAt(uint64_t, uint8_t, AttachPoint*) override { Unhosted("TargetData"); }
  uint32_t HitReactEntities(uint64_t, uint32_t (&)[2]) override { Unhosted("HitReactGame"); }
  bool BotWeaponReady(uint64_t) override { Unhosted("BotWeapon"); }
  uint32_t Random() override { Unhosted("Xorshift128"); }
  bool HasJoint(uint64_t, uint32_t) override { Unhosted("joints"); }
  bool HasLocator(uint64_t, uint32_t) override { Unhosted("joints"); }
  Mat4 JointMatrix(uint64_t, uint32_t) override { Unhosted("joints"); }
  Mat4 LocatorMatrix(uint64_t, uint32_t) override { Unhosted("joints"); }
  void FireEvent(uint32_t, uint32_t fire, bool right, bool locate, const char* locator) override {
    k.eq_u32(fire, 0x1d974ef7, "fire type kWebSwing", frame);
    k.eq_u32(right, 1, "fire right hand", frame);
    k.eq_u32(locate && locator && !std::strcmp(locator, "igLoc_webShooter_R"), 1, "fire locator", frame);
    if (at_fire && created) {
      fired = true;
      k.eq_bytes({reinterpret_cast<const uint8_t*>(created), sizeof(WebShooterLine)}, {at_fire, sizeof(WebShooterLine)},
                 "line at Attach (wk_attach pre)", frame);
    }
  }
  uint32_t IronArmsEntity(uint64_t) override { Unhosted("HeroIronArmsManager"); }
  const char* IronArmLocator(uint64_t, int32_t) override { Unhosted("HeroIronArmsManager"); }
  bool RageActive(uint64_t) override { Unhosted("HeroRageModeManager"); }
  uint64_t RopeManagerAt(uint32_t h) override { return h == rope_manager ? 3 : 0; }
  int32_t RopeManagerMode(uint64_t) override { return 0; }
  bool Acquire(uint64_t, uint32_t* h, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user, uint32_t f984) override {
    const RopeCall* r = Next(0);
    if (!r) return false;
    const ts::Regs& g = r->c->pre_regs();
    const auto args = r->c->pre_dump("args");
    k.eq_u32(uint32_t(kind), uint32_t(g.r8), "acquire kind", frame);
    k.eq_u32(uint32_t(slot), uint32_t(g.r9), "acquire slot", frame);
    k.eq_u32(uint32_t(cfg), ts::at<uint32_t>(args, 0), "acquire config lo", frame);
    k.eq_u32(uint32_t(cfg >> 32), ts::at<uint32_t>(args, 4), "acquire config hi", frame);
    k.eq_u32(user, ts::at<uint32_t>(args, 8), "acquire user", frame);
    k.eq_u32(f984, ts::at<uint32_t>(args, 0x10), "acquire f984", frame);
    k.eq_u32(*h, ts::at<uint32_t>(r->c->pre_dump("handle"), 0), "acquire handle in", frame);
    *h = ts::at<uint32_t>(r->c->post_dump("handle"), 0);
    return true;
  }
  Rope* RopeAt(uint64_t, uint32_t h) override { return h ? &live : nullptr; }
  void FarPoint(uint64_t, uint32_t h, const Vec3& p) override {
    const RopeCall* r = Next(1);
    if (!r) return;
    k.eq_u32(h, uint32_t(r->c->pre_regs().rdx), "SetFarPoint handle", frame);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&p), 12}, r->c->pre_dump("pt").first(12), "SetFarPoint point", frame);
  }
  void FarEntity(uint64_t, uint32_t, uint32_t, const Vec3&, bool) override { Unhosted("SetFarEntity"); }
  void FarJoint(uint64_t, uint32_t, uint32_t, uint32_t) override { Unhosted("SetFarJoint"); }
  void ReleaseHandle(uint64_t, uint32_t* h, bool now, bool keep) override {
    const RopeCall* r = Next(2);
    if (r) {
      const ts::Regs& g = r->c->pre_regs();
      k.eq_u32(*h, ts::at<uint32_t>(r->c->pre_dump("handle"), 0), "release handle", frame);
      k.eq_u32(now, uint32_t(g.r8 & 0xff), "release now", frame);
      k.eq_u32(keep, uint32_t(g.r9 & 0xff), "release keep", frame);
    }
    if (!keep) *h = 0;
  }
  bool SpawnTentacle(uint64_t, int32_t, uint32_t*) override { Unhosted("HeroTentacle"); }
  uint64_t TentacleAt(uint32_t h) override {
    if (h) Unhosted("HeroTentacle");
    return 0;
  }
  bool TentacleTarget(uint64_t, Vec3*) override { Unhosted("HeroTentacle"); }
  void TentacleShoot(uint64_t, float) override { Unhosted("HeroTentacle"); }
  void TentacleRetract(uint64_t, float) override { Unhosted("HeroTentacle"); }
  void TentacleAimPoint(uint64_t, const Vec3&) override { Unhosted("HeroTentacle"); }
  void TentacleAimEntity(uint64_t, uint64_t, const Vec3&) override { Unhosted("HeroTentacle"); }
  void TentacleAimJoint(uint64_t, uint64_t, uint32_t) override { Unhosted("HeroTentacle"); }

  void Begin(uint64_t f, std::vector<const RopeCall*> e) {
    frame = f;
    expect = std::move(e);
    next = 0;
  }
  void End(const char* what) {
    k.eq_u32(uint32_t(next), uint32_t(expect.size()), what, frame);
  }
};

template <class T>
T Load(std::span<const uint8_t> d) {
  T v;
  if (d.size() < sizeof v) throw std::logic_error("webline_events_replay: dump smaller than the struct");
  std::memcpy(&v, d.data(), sizeof v);
  return v;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: webline_events_replay <recordings> <session>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  const std::string dir = std::string(argv[1]) + "/" + argv[2];
  const ts::Recording rec =
      ts::Recording::load(dir, {"wk_start", "wk_attach", "wk_update", "wk_stop", "skw_line_die", "skw_setpoint",
                                "wl_acquire", "wl_target_pt", "wl_release"});
  const auto starts = rec.calls("wk_start"), attaches = rec.calls("wk_attach"), updates = rec.calls("wk_update"),
             stops = rec.calls("wk_stop"), dies = rec.calls("skw_line_die"), points = rec.calls("skw_setpoint"),
             acquires = rec.calls("wl_acquire"), farpts = rec.calls("wl_target_pt"), releases = rec.calls("wl_release");
  for (const auto& c : acquires) g_rope.push_back({c.pre->qpc, c.frame, 0, &c});
  for (const auto& c : farpts) g_rope.push_back({c.pre->qpc, c.frame, 1, &c});
  for (const auto& c : releases) g_rope.push_back({c.pre->qpc, c.frame, 2, &c});
  std::sort(g_rope.begin(), g_rope.end(), [](const RopeCall& a, const RopeCall& b) { return a.qpc < b.qpc; });
  // The next recorded line / manager call after qpc (the end of a call recorded without a post record).
  std::vector<uint64_t> tops;
  for (const auto* v : {&starts, &attaches, &updates, &stops, &dies, &points})
    for (const auto& c : *v) {
      tops.push_back(c.pre->qpc);
      if (c.post) tops.push_back(c.post->qpc);
    }
  std::sort(tops.begin(), tops.end());
  auto next_top = [&](uint64_t q) {
    auto it = std::upper_bound(tops.begin(), tops.end(), q);
    return it == tops.end() ? ~0ull : *it;
  };

  ReplayEngine e;
  int n_start = 0, n_update = 0, n_stop = 0, n_die = 0, n_point = 0, n_far = 0;
  // StartWebLineEvent
  for (const auto& s : starts) {
    const auto* a = std::find_if(attaches.data(), attaches.data() + attaches.size(), [&](const ts::Call& c) {
      return c.frame == s.frame && c.pre->qpc > s.pre->qpc;
    });
    if (a == attaches.data() + attaches.size()) throw std::logic_error("wk_start without its wk_attach");
    WebLineEventManager m = Load<WebLineEventManager>(s.pre_dump("mgr"));
    const auto ev = s.pre_dump("ev"), loc = s.pre_dump("loc"), type = s.pre_dump("loctype");
    WebLineEvent we{};
    we.asset = ts::at<uint32_t>(ev, 0x3c);
    we.hand = ts::at<uint32_t>(ev, 0x138);
    we.location_type = ts::at<uint64_t>(ev, 0x148) ? ts::at<uint32_t>(type, 8) : 0;
    we.rope_type = ts::at<int32_t>(ev, 0x150);
    we.index = ts::at<int32_t>(loc, 0x28);
    we.joint = ts::at<uint32_t>(loc, 0x3c);
    we.attached = ts::at<int32_t>(loc, 0x40);
    we.offset = loc.size() >= 0x5c ? ts::at<Vec3>(loc, 0x50) : Vec3{0, 0, 0};  // the clip's Offset (0, 0, 0)
    const auto pre_line = a->pre_dump("line"), post_line = a->post_dump("line");
    // The created line: the attached line's engine-owned fields; Spawn writes the location and the kind.
    WebShooterLine created = Load<WebShooterLine>(pre_line);
    std::memset(&created.location, 0xcd, sizeof created.location);
    created.kind = -1;
    e.created = &created;
    e.at_fire = pre_line.data();
    e.fired = false;
    e.rope_manager = created.rope_manager;
    e.synced_entity = Load<WebShooterLine>(pre_line).location.entity;
    e.Begin(s.frame, Window(s.pre->qpc, a->post->qpc));
    StartWebLine(m, we, e);
    e.End("start rope calls");
    k.eq_u32(e.fired, 1, "start reached Attach", s.frame);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&created), sizeof created}, post_line.first(sizeof created),
               "line after Attach (wk_attach post)", s.frame);
    k.eq_u32(m.ring[0][0], created.handle, "ring side 0 holds the line", s.frame);
    e.created = nullptr;
    e.at_fire = nullptr;
    n_start++;
  }
  // Update
  for (const auto& u : updates) {
    WebShooterLine l = Load<WebShooterLine>(u.pre_dump("line"));
    e.rope_manager = l.rope_manager;
    e.created = &l;
    e.Begin(u.frame, Window(u.pre->qpc, u.post->qpc));
    for (const RopeCall* r : e.expect) n_far += r->kind == 1;
    Update(l, u.pre_regs().xmm_f(1), e);
    e.End("update rope calls");
    // A Die destroys the component (0x29ba570): the engine's header bookkeeping (+0x00 .. +0x48) is not the port's;
    // its destroyed flag is.
    const auto post = u.post_dump("line");
    const size_t from = (l.flags & 2) ? 0x48 : 0;
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&l) + from, sizeof l - from}, post.subspan(from, sizeof l - from),
               "Update post line", u.frame);
    if (l.flags & 2) k.eq_u32(l.flags, post[0x25], "Update post line flags", u.frame);
    e.created = nullptr;
    n_update++;
  }
  // Stop, against the line's next recorded dump (the timer only when that is an Update in the same frame).
  for (const auto& s : stops) {
    WebShooterLine l = Load<WebShooterLine>(s.pre_dump("line"));
    e.created = &l;
    e.Begin(s.frame, Window(s.pre->qpc, next_top(s.pre->qpc)));
    Stop(l, e);
    e.End("stop rope calls");
    const ts::Call* nx = nullptr;
    bool same_frame_update = false;
    for (const auto* v : {&updates, &stops, &dies})
      for (const auto& c : *v)
        if (c.pre->qpc > s.pre->qpc && (!nx || c.pre->qpc < nx->pre->qpc) &&
            ts::at<uint32_t>(c.pre_dump("line"), 0x1c) == l.handle) {
          nx = &c;
          same_frame_update = v == &updates && c.frame == s.frame;
        }
    if (nx) {
      WebShooterLine want = Load<WebShooterLine>(nx->pre_dump("line"));
      if (!same_frame_update) want.timer = l.timer;
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&l), sizeof l}, {reinterpret_cast<const uint8_t*>(&want), sizeof want},
                 "line after Stop (next dump)", s.frame);
    }
    e.created = nullptr;
    n_stop++;
  }
  // Die
  for (const auto& d : dies) {
    WebShooterLine l = Load<WebShooterLine>(d.pre_dump("line"));
    e.created = &l;
    e.Begin(d.frame, Window(d.pre->qpc, next_top(d.pre->qpc)));
    Die(l, e);
    e.End("die rope calls");
    k.eq_u32(l.flags & 3, 2, "line destroyed", d.frame);
    e.created = nullptr;
    n_die++;
  }
  // SetPoint, against the next manager dump (wk_start or skw_setpoint pre).
  for (const auto& p : points) {
    WebLineEventManager m = Load<WebLineEventManager>(p.pre_dump("mgr"));
    SetPoint(m, ts::at<Vec3>(p.pre_dump("p"), 0), int32_t(uint32_t(p.pre_regs().r8)));
    const ts::Call* nx = nullptr;
    for (const auto* v : {&starts, &points})
      for (const auto& c : *v)
        if (c.pre->qpc > p.pre->qpc && (!nx || c.pre->qpc < nx->pre->qpc)) nx = &c;
    if (!nx) continue;
    const WebLineEventManager want = Load<WebLineEventManager>(nx->pre_dump("mgr"));
    if (want.point_mask == 0) {  // the manager's init 0x1031e60 ran in between (it clears +0xc8)
      std::printf("SetPoint at frame %llu: the next manager dump (frame %llu) is re-initialized\n",
                  (unsigned long long)p.frame, (unsigned long long)nx->frame);
      continue;
    }
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&m.point_mask), 8 + sizeof m.points},
               {reinterpret_cast<const uint8_t*>(&want.point_mask), 8 + sizeof want.points}, "SetPoint mask and points",
               p.frame);
    n_point++;
  }
  std::printf("%s: %d starts, %d updates (%d SetFarPoint), %d stops, %d dies, %d SetPoint\n", argv[2], n_start,
              n_update, n_far, n_stop, n_die, n_point);
  return k.report();
}
