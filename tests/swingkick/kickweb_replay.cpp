// Replay of the GTA host's swing kick web line (gta/plugin/src/msm2host/kickweb.cpp, HostKickWeb: the hunter, the
// WebLineEventManager and its WebShooterLines as Ported drives them) on a session recorded with the skw_* hooks and
// claude-airmelee's webkick.spec (dev/swingkick-web2, data/scratch/claude-swingkick/take/). The recorded calls drive
// HostKickWeb in their recorded order:
//   skw_hunt_point / skw_hunt_reset    AimPoint (WAM's and TweakSync's, with their cone and time) / HuntReset
//   skw_hunt_res                       batch A (dt from the batch 0xf3d350's xmm2, the hero matrix dump)
//   skw_hunt_issue                     batch B (the hero matrix dump); the rays' answers are the results the next
//                                      batch A reads (skw_hunt_get / skw_hunt_hit)
//   skw_tws_web                        where the TweakSync takes the hunter's result (+0x570 1 -> 2): HuntResult
//   skw_setpoint                       SetPoint
//   wk_start / wk_stopev               the kick clip's StartWebLineEvent / StopWebLineEvent, built from the clip's
//                                      payload as Ported delivers it (HandType kRightHand, OverrideLocation
//                                      WebLineLocationOffset with a zero Offset, OverrideRopeType kSwing; the stop
//                                      without fields)
//   skw_mgr_reset                      the melee exit's manager reset (HeroStateMeleeBase vf13 -> vf3 0x1031fd0)
//   skw_line_batch                     the line batch (dt from 0x1033490's xmm2)
// Compared bit for bit: the hunter's state after every batch (+0x48 .. +0x108, what the batches own), the rays'
// from / to (skw_hunt_ray), the TweakSync's result, the manager before every StartWebLine (wk_start's pre dump:
// +0x54 .. +0x168), the rope calls the lines make: acquire (kind, slot, config, user, f984: wl_acquire), every far
// point (wl_target_pt), the release (wl_release of the line's rope), and the line after every batch update
// (skw_line_update's post dump, +0x4c .. +0xf0 without the component header).
// Usage: swingkick_kickweb_replay <recordings> <session>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <stdexcept>

#include "../common/recording.h"
#include "kickweb.h"

using namespace msm2;
using msm2host::HostKickWeb;
namespace wl = msm2::webline;

namespace {

template <class T> T load(std::span<const uint8_t> d) {
  if (d.size() < sizeof(T)) throw std::runtime_error("short dump");
  T v;
  std::memcpy(&v, d.data(), sizeof v);
  return v;
}

std::vector<const ts::Call*> inside(const std::vector<ts::Call>& v, const ts::Call& c) {
  std::vector<const ts::Call*> out;
  for (const ts::Call& x : v)
    if (x.pre > c.pre && x.pre < c.post && x.pre->tid == c.pre->tid) out.push_back(&x);
  return out;
}

struct Replay final : msm2host::KickWebWorld {
  bool EntityPos(uint32_t, Vec3*) override { throw std::logic_error("kickweb_replay: dev/swingkick-web2 kicks have no target"); }
  ts::Checker& chk;
  uint64_t frame = 0;
  // Ray answers for the next batch B's rays, in issue order (the next batch A's results).
  std::vector<std::pair<bool, Vec3>> answers;
  size_t answer = 0;
  // The rope calls recorded, in order, consumed as the host makes them.
  std::vector<const ts::Call*> acquires, points, releases;
  size_t acquire = 0, point = 0;
  std::set<uint32_t> live;  // rope handles acquired and not released
  wl::Rope rope{};          // what 0xab2790 resolves a live handle to (the lines read nothing of it on this path)
  long rays = 0, unread = 0, ropes = 0, farPoints = 0, released = 0;
  explicit Replay(ts::Checker& k) : chk(k) {}

  bool Ray(const Vec3&, const Vec3&, Vec3* hit) override {
    // Rays the next batch A does not read (its aim was reset first) have no recorded answer.
    if (answer >= answers.size()) {
      unread++;
      return false;
    }
    const auto a = answers[answer++];
    if (a.first) *hit = a.second;
    rays++;
    return a.first;
  }
  bool Acquire(uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user, uint32_t f984) override {
    if (acquire >= acquires.size()) throw std::runtime_error("kickweb replay: an acquire beyond the recorded ones");
    const ts::Call& c = *acquires[acquire++];
    const ts::Regs& r = c.pre_regs();
    const auto args = c.pre_dump("args");
    chk.eq_u32(uint32_t(kind), uint32_t(r.r8), "acquire kind", frame);
    chk.eq_u32(uint32_t(slot), uint32_t(r.r9), "acquire slot", frame);
    chk.eq_u32(uint32_t(cfg), ts::at<uint32_t>(args, 0), "acquire config lo", frame);
    chk.eq_u32(uint32_t(cfg >> 32), ts::at<uint32_t>(args, 4), "acquire config hi", frame);
    chk.eq_u32(user, ts::at<uint32_t>(args, 8), "acquire user", frame);
    chk.eq_u32(f984, ts::at<uint32_t>(args, 0x10), "acquire f984", frame);
    *handle = ts::at<uint32_t>(c.post_dump("handle"), 0);
    live.insert(*handle);
    ropes++;
    return (c.post_regs().rax & 0xff) != 0;
  }
  wl::Rope* Lookup(uint32_t handle) override { return live.count(handle) ? &rope : nullptr; }
  void FarPoint(uint32_t handle, const Vec3& p) override {
    if (point >= points.size()) throw std::runtime_error("kickweb replay: a far point beyond the recorded ones");
    const ts::Call& c = *points[point++];
    chk.eq_u32(handle, uint32_t(c.pre_regs().rdx), "far point handle", frame);
    chk.eq_bytes({(const uint8_t*)&p, 12}, c.pre_dump("pt"), "far point", frame);
    farPoints++;
  }
  void FarEntity(uint32_t, uint32_t, const Vec3&, bool) override {
    throw std::runtime_error("kickweb replay: a far entity (not on the kick's path)");
  }
  void FarJoint(uint32_t, uint32_t, uint32_t) override {
    throw std::runtime_error("kickweb replay: a far joint (not on the kick's path)");
  }
  void TakeDelayed(uint32_t*, uint32_t*) override { throw std::logic_error("kickweb replay: Hero 0x10ebfb0 (no kick reaches it)"); }
  void Release(uint32_t* handle, bool now, bool keep) override {
    // wl_release records every release of the hero's ropes; the line's is the one with its handle.
    const auto it = std::find_if(releases.begin(), releases.end(), [&](const ts::Call* c) {
      return ts::at<uint32_t>(c->pre_dump("handle"), 0) == *handle && c->frame == frame;
    });
    chk.eq_u32(it != releases.end(), 1, "release recorded this frame", frame);
    if (it != releases.end()) {
      const ts::Regs& r = (*it)->pre_regs();
      chk.eq_u32(now, uint32_t(r.r8 & 0xff), "release now", frame);
      chk.eq_u32(keep, uint32_t(r.r9 & 0xff), "release keep", frame);
      releases.erase(it);
    }
    // A release that keeps the handle leaves the rope resolvable while it dissolves (the lines' far points go on).
    if (!keep) {
      live.erase(*handle);
      *handle = 0;
    }
    released++;
  }
};

// The kick clip's events (aggro_melee_swingkick_far_spiderman: StartWebLineEvent at 0.1 s, StopWebLineEvent at 1.2 s)
// as the graph data carries them (anim/graph_data.py payload_fields, crc32_name of the names).
animgraph::ClipEvent startEvent() {
  animgraph::ClipEvent e;
  e.type = 0xc2b52c3b;
  e.fields = {{0xe20806ea, 0xcd169386},   // HandType kRightHand
              {0x5e33418d, 0}, {0x2934711b, 0}, {0xb03d20a1, 0},  // Obj.Offset X, Y, Z
              {0xbc4e9799, 0xe0f919f8},   // Type WebLineLocationOffset
              {0xfcddb18a, 0x0cd07a28}};  // OverrideRopeType kSwing
  return e;
}
animgraph::ClipEvent stopEvent() {
  animgraph::ClipEvent e;
  e.type = 0x430d2232;
  return e;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: swingkick_kickweb_replay <recordings> <session>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  ts::Checker chk{"swingkick_kickweb_replay"};
  const std::vector<std::string> driven{"skw_hunt_point", "skw_hunt_reset", "skw_hunt_res",   "skw_hunt_issue",
                                        "skw_tws_web",    "skw_setpoint",   "wk_start",       "wk_stopev",
                                        "skw_mgr_reset",  "skw_line_batch", "skw_hunt_a",
                                        "tws_update"};
  std::set<std::string> keep(driven.begin(), driven.end());
  for (const char* n : {"skw_hunt_ray", "skw_hunt_get", "skw_hunt_hit", "skw_line_update", "wl_acquire",
                        "wl_target_pt", "wl_release"})
    keep.insert(n);
  const auto rec = ts::Recording::load(std::string(argv[1]) + "/" + argv[2], keep);
  std::map<std::string, std::vector<ts::Call>> all;
  for (const std::string& n : keep) {
    if (!rec.hook_by_name(n)) throw std::runtime_error("session lacks hook " + n);
    all[n] = rec.calls(n);
  }
  // Every driven call in record order.
  std::vector<std::pair<const ts::Call*, std::string>> order;
  for (const std::string& n : driven)
    for (const ts::Call& c : all[n]) order.push_back({&c, n});
  std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first->pre < b.first->pre; });
  // A batch A (skw_hunt_a) precedes its result read (skw_hunt_res) inside it: dt from the batch, the rest from the read.
  float batchDt = 0.0f;

  Replay world(chk);
  for (const ts::Call& c : all["wl_acquire"]) world.acquires.push_back(&c);
  for (const ts::Call& c : all["wl_target_pt"]) world.points.push_back(&c);
  for (const ts::Call& c : all["wl_release"]) world.releases.push_back(&c);
  // Drop the far points and acquires no WebShooterLine made (the kick's lines are the only kind-2 ropes in the session).
  std::erase_if(world.acquires, [](const ts::Call* c) { return uint32_t(c->pre_regs().r8) != 2; });
  long lineUpdates = 0;

  HostKickWeb kw(world);
  long aims = 0, batchesA = 0, batchesB = 0, results = 0, starts = 0, stops = 0, resets = 0, lineBatches = 0;
  auto heroOf = [](const ts::Call& c) { return load<Mat4>(c.pre_dump("hero")); };
  // Answers: batch B's rays read by the next skw_hunt_res.
  std::map<const ts::Call*, std::vector<std::pair<bool, Vec3>>> answersFor;
  {
    const ts::Call* prev = nullptr;
    std::vector<std::pair<const ts::Call*, int>> seq;  // issue 0 / res 1 in record order
    for (const ts::Call& c : all["skw_hunt_issue"]) seq.push_back({&c, 0});
    for (const ts::Call& c : all["skw_hunt_res"]) seq.push_back({&c, 1});
    std::sort(seq.begin(), seq.end(), [](const auto& a, const auto& b) { return a.first->pre < b.first->pre; });
    for (auto [c, kind] : seq) {
      if (kind == 0) {
        prev = c;
        continue;
      }
      if (!prev) continue;
      auto gets = inside(all["skw_hunt_get"], *c);
      auto hits = inside(all["skw_hunt_hit"], *c);
      size_t h = 0;
      std::vector<std::pair<bool, Vec3>> a;
      for (const ts::Call* g : gets) {
        const bool hit = g->post_regs().rax != 0 && ts::at<uint16_t>(g->post_dump("res"), 10) != 0;
        a.push_back({hit, hit ? load<Vec3>(hits.at(h++)->post_dump("out")) : Vec3{}});
      }
      answersFor[prev] = a;
      prev = nullptr;
    }
  }

  for (auto [cp, name] : order) {
    const ts::Call& c = *cp;
    world.frame = c.frame;
    if (name == "skw_hunt_point") {
      const ts::Regs& r = c.pre_regs();
      kw.AimPoint(load<Vec3>(c.pre_dump("p")), r.xmm_f(2), r.xmm_f(3));
      aims++;
    } else if (name == "skw_hunt_reset") {
      kw.HuntReset();
    } else if (name == "skw_hunt_a") {
      batchDt = c.pre_regs().xmm_f(2);
    } else if (name == "skw_hunt_res") {
      kw.frame(heroOf(c), uint32_t(c.frame));
      kw.batchA(batchDt);
      const auto want = c.post_dump("comp");
      const uint8_t* got = reinterpret_cast<const uint8_t*>(&kw.hunter());
      // The ray handles are the host's own: compared where the read consumed them (0xffff).
      const bool consumed = ts::at<uint32_t>(want, 0xa0) == 0xffff;
      chk.eq_bytes({got + 0x48, 0x58}, want.subspan(0x48, 0x58), "hunter after batch A", c.frame);
      if (consumed) chk.eq_bytes({got + 0xa0, 0x60}, want.subspan(0xa0, 0x60), "hunter ray handles after batch A", c.frame);
      chk.eq_bytes({got + 0x100, 0x8}, want.subspan(0x100, 0x8), "hunter ray count after batch A", c.frame);
      batchesA++;
    } else if (name == "skw_hunt_issue") {
      kw.frame(heroOf(c), uint32_t(c.frame));
      const auto it = answersFor.find(&c);
      if (it == answersFor.end()) {
        // Only the session's last issue has no read after it.
        chk.eq_u32(&c == &all["skw_hunt_issue"].back(), 1, "an issue whose rays are read", c.frame);
        break;
      }
      world.answers = it->second;
      world.answer = 0;
      kw.batchB();
      chk.eq_u32(uint32_t(std::min(world.answer, world.answers.size())), uint32_t(world.answers.size()), "rays read", c.frame);
      const auto want = c.post_dump("comp");
      const uint8_t* got = reinterpret_cast<const uint8_t*>(&kw.hunter());
      // The ray handles are the host's own; the rest is the exe's.
      chk.eq_bytes({got + 0x48, 0x58}, want.subspan(0x48, 0x58), "hunter after batch B", c.frame);
      chk.eq_bytes({got + 0x100, 0x8}, want.subspan(0x100, 0x8), "hunter ray count", c.frame);
      batchesB++;
    } else if (name == "skw_tws_web") {
      const auto pre = c.pre_dump("this"), post = c.post_dump("this");
      if (ts::at<uint32_t>(pre, 0x570) == 1 && ts::at<uint32_t>(post, 0x570) == 2) {
        Vec3 p{};
        chk.eq_u32(kw.HuntResult(&p), 1, "hunter result for the web point", c.frame);
        chk.eq_bytes({(const uint8_t*)&p, 12}, post.subspan(0x530, 12), "web point", c.frame);
        results++;
      }
    } else if (name == "skw_setpoint") {
      kw.SetPoint(load<Vec3>(c.pre_dump("p")), int32_t(uint32_t(c.pre_regs().r8)));
    } else if (name == "wk_start") {
      const auto m = c.pre_dump("mgr");
      const uint8_t* got = reinterpret_cast<const uint8_t*>(&kw.manager());
      chk.eq_bytes({got + 0x54, 0x168 - 0x54}, m.subspan(0x54, 0x168 - 0x54), "manager at StartWebLine", c.frame);
      kw.clipEvent(startEvent());
      starts++;
    } else if (name == "wk_stopev") {
      kw.clipEvent(stopEvent());
      stops++;
    } else if (name == "tws_update") {
      kw.MeleeEnter();  // HostSwingKick::begin, before vf27
    } else if (name == "skw_mgr_reset") {
      kw.MeleeExit();
      resets++;
    } else if (name == "skw_line_batch") {
      kw.lineBatch(c.pre_regs().xmm_f(2));
      // Each recorded update of the batch against the host's line with the same rope (the component handles differ).
      // The batch's updates: this frame's 0x1034e00 calls with a dt (Attach's runs with 0).
      for (const ts::Call& uc : all["skw_line_update"]) {
        const ts::Call* u = &uc;
        if (u->frame != c.frame || u->pre_regs().xmm_f(1) == 0.0f) continue;
        const auto want = u->post_dump("line");
        const uint32_t rope = ts::at<uint32_t>(want, 0xb4);
        const wl::WebShooterLine* got = nullptr;
        for (const wl::WebShooterLine* l : kw.lineList())
          if (l->rope == rope) got = l;
        if (ts::at<uint8_t>(want, 0x25) & 2) {  // the line died in this update (Die 0x1033870); the host freed it
          chk.eq_u32(got == nullptr, 1, "line dead with the recorded one", c.frame);
          continue;
        }
        chk.eq_u32(got != nullptr, 1, "line with the recorded rope", c.frame);
        if (!got) continue;
        const uint8_t* g = reinterpret_cast<const uint8_t*>(got);
        chk.eq_bytes({g + 0x4c, 0x40}, want.subspan(0x4c, 0x40), "line location", c.frame);
        // +0xc5 is a pad byte the constructor leaves as the allocation had it.
        chk.eq_bytes({g + 0xb0, 0x15}, want.subspan(0xb0, 0x15), "line kind, rope, state, timer, hand, side", c.frame);
        chk.eq_bytes({g + 0xe8, 1}, want.subspan(0xe8, 1), "line flags", c.frame);
        lineUpdates++;
      }
      lineBatches++;
    }
  }
  chk.eq_u32(uint32_t(world.acquire), uint32_t(world.acquires.size()), "acquires", 0);
  chk.eq_u32(uint32_t(world.point), uint32_t(world.points.size()), "far points", 0);
  std::printf("aims %ld, batch A %ld, batch B %ld (%ld rays, %ld never read), web point results %ld, starts %ld, stops %ld, resets %ld, "
              "line batches %ld (%ld line updates), ropes %ld, far points %ld, releases %ld\n",
              aims, batchesA, batchesB, world.rays, world.unread, results, starts, stops, resets, lineBatches, lineUpdates, world.ropes,
              world.farPoints, world.released);
  return chk.report();
}
