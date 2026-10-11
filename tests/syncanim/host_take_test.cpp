// The host layer of SyncedAnimManagerGame against a take recorded for it (dev/syncanim-host-1: re/specs/enemyreact/syncanim_host.spec with
// syncanim_env.spec): the root pose 0x28d79e0 the host derives from a graph, the start path (begin) and the update with live guests, each
// compared with the recorded values. Usage: syncanim_host_take_test <recordings> <anim graph dir> <MSM2 install> <session>
#include <algorithm>
#include <array>
#include <cstdio>

#include "host_common.h"
#include "sam_recorded.h"
#include "swing_anim_graph.h"

using namespace hosttest;
using samreplay::EnvCall;
using namespace msm2::syncanim;

namespace {
std::vector<uint8_t> Bytes(std::span<const uint8_t> d) { return {d.begin(), d.end()}; }

// ---- A: SamplePose against the recorded outputs of 0x28d79e0 -----------------------------------------------------------------------
void PoseCheck(ts::Recording& rec, SlotCache& cache) {
  const auto starts = rec.calls("sam_start2");
  const auto fn = [&](uint64_t frame) -> const ts::Call* {
    const ts::Call* best = nullptr;
    for (const ts::Call& c : starts)
      if (c.pre->frame <= frame) best = &c;
    return best;
  };
  int n = 0, unmatched = 0;
  for (const ts::Call& c : rec.calls("hs_pose")) {
    const ts::Call* st = fn(c.pre->frame);
    if (st == nullptr) continue;
    const auto before = Bytes(st->pre_dump("mgr"));
    const auto owner = Bytes(c.pre_dump("owner"));
    const float dur = At<float>(owner, 0x400), t = c.pre_regs().xmm_f(3);
    const auto want = Bytes(c.post_dump("out"));
    // which participant's instance: the one whose class has the recorded duration
    msm2host::HostSyncedAnim host;
    std::vector<msm2host::HostSyncedAnim::Member> members;
    int pick = -1;
    for (int i = 0; i < 2; ++i) {
      const uint32_t cls = At<uint32_t>(before, 0x4c + 0x344 * size_t(i) + 0x3c);
      if (cls == 0) continue;
      Slot& s = cache.get(i, cls, uint32_t(i + 1), TagsOf(before, i));
      members.push_back({s.actor.get(), cls});
      const ag::Instance* in = s.g->Current(0);
      if (in != nullptr && std::fabs(in->duration - dur) < 1e-4f && pick < 0) pick = int(members.size()) - 1;
    }
    if (pick < 0) {
      ++unmatched;
      continue;
    }
    host.adopt(std::vector<uint8_t>(0xcb0, 0), members);
    uint32_t handle = uint32_t(pick + 1);
    void* comp = host.Resolve(&handle);
    const uint8_t* ow = host.LookupOwner(host.GraphHandle(comp, 0));
    alignas(16) uint8_t out[0x40] = {};
    host.SamplePose(ow, t, out);
    const std::vector<uint8_t> got(out, out + 0x40);
    const float* g = reinterpret_cast<const float*>(got.data());
    const float* w = reinterpret_cast<const float*>(want.data());
    float pair1[7], pair2[7], wp1[7], wp2[7];
    for (int q = 0; q < 7; ++q) pair1[q] = g[1 + q + (q >= 4 ? 0 : 0)], wp1[q] = w[1 + q];
    for (int q = 0; q < 7; ++q) pair2[q] = g[9 + q], wp2[q] = w[9 + q];
    // layout: q at +4 (floats 1..4), point at +0x14 (floats 5..7); q at +0x24 (9..12), point at +0x34 (13..15)
    const float zero[7] = {};
    Compare("SamplePose pair 1 (0..t)", pair1, wp1, zero, 7);
    Compare("SamplePose pair 2 (whole clip)", pair2, wp2, zero, 7);
    ++n;
  }
  std::printf("SamplePose: %d recorded outputs compared, %d without an instance of the recorded duration (the guest class's variant differs)\n", n, unmatched);
}

// ---- B: each recorded Start call through the host --------------------------------------------------------------------------------------
std::map<std::string, uint64_t> gThrows;

// The inputs a participant has at one recorded manager call: its class, the post image's actor matrix and root blocks (the host cannot know them
// before the first update), a scale of 1.
msm2host::HostSyncedAnim::Member Member(SlotCache& cache, int i, const std::vector<uint8_t>& before, const std::vector<uint8_t>& after) {
  const size_t o = 0x4c + 0x344 * size_t(i);
  const uint32_t cls = At<uint32_t>(before, o + 0x3c);
  Slot& s = cache.get(i == 0 ? 0 : 1, cls, At<uint32_t>(before, o), TagsOf(before, i));
  if (s.g->Current(0) != nullptr) s.g->SetLayerTime(0, std::max(At<float>(after, o + 0x330), 0.0f));  // the exe's LayerTime answer (post image)
  const Mat4 actor = At<Mat4>(after, o + 0x150);
  s.actor->setActorMatrix(actor);
  s.actor->setObject(actor, {1, 1, 1});
  s.actor->setRoots({At<Quat>(after, o + 0x22c), At<Vec3>(after, o + 0x23c)}, {At<Quat>(after, o + 0x2a4), At<Vec3>(after, o + 0x2b4)});
  s.actor->setPresent(true);
  return {s.actor.get(), cls};
}

void CompareImages(const std::vector<uint8_t>& got, const std::vector<uint8_t>& want, const std::vector<uint8_t>& pre, int count, const char* tag) {
  const auto f = [&](const std::vector<uint8_t>& v, size_t off) { return reinterpret_cast<const float*>(v.data() + off); };
  const auto cmp = [&](const std::string& name, size_t off, int n) { Compare((std::string(tag) + name).c_str(), f(got, off), f(want, off), f(pre, off), n); };
  cmp("anchor +0xc08", 0xc08, 16);
  cmp("clip events +0xa1c (16 x 12 bytes)", 0xa1c, 48);
  cmp("event count +0xadc", 0xadc, 1);
  cmp("anchor settings +0xba4..0xbbc", 0xba4, 7);
  cmp("pending change +0xc58..0xc90", 0xc58, 14);
  for (int i = 0; i < count; ++i) {
    const size_t o = 0x4c + 0x344 * size_t(i);
    const std::string p = "p" + std::to_string(i) + " ";
    cmp(p + "flags +0x340", o + 0x340, 1);
    cmp(p + "window times +0x48", o + 0x48, 6);
    cmp(p + "impact / start offset +0x40", o + 0x40, 2);
    cmp(p + "root samples +0x60 (4 pairs)", o + 0x60, 28);
    cmp(p + "sample frame +0x7c..0xd0", o + 0x7c, 21);
    cmp(p + "locator0 +0xd0", o + 0xd0, 16);
    cmp(p + "locator1 +0x110", o + 0x110, 16);
    cmp(p + "xform +0x1a8", o + 0x1a8, 16);
    cmp(p + "xformCopy +0x1e8", o + 0x1e8, 16);
    cmp(p + "clip time / limit / rates +0x330", o + 0x330, 4);
  }
}

void StartCheck(ts::Recording& rec, SlotCache& cache) {
  int n = 0;
  // whether each participant's entity existed: the recorded Entity answers of the start (rcx = &record id inside the manager)
  std::map<uint64_t, std::array<int, 3>> present;  // by call frame: -1 unknown, 0 gone, 1 there
  for (const samreplay::Parent& p : samreplay::CollectParents(rec, "sam_start2", "es_", {})) {
    std::array<int, 3> pr = {-1, -1, -1};
    const uint64_t mgr = samreplay::EnvCall{0, &rec, p.pre, p.post}.preRegs().rcx;
    for (const samreplay::EnvCall& e : p.calls)
      if (e.rva == 0x28a8970) {
        const int64_t off = int64_t(e.preRegs().rcx) - int64_t(mgr) - 0x4c;
        if (off >= 0 && off % 0x344 == 0 && off / 0x344 < 3 && pr[size_t(off / 0x344)] < 0) pr[size_t(off / 0x344)] = e.postRegs().rax != 0;
      }
    present[p.pre->frame] = pr;
  }
  for (const ts::Call& c : rec.calls("sam_start2")) {
    const auto before = Bytes(c.pre_dump("mgr")), want = Bytes(c.post_dump("mgr"));
    const uint32_t id = uint32_t(c.pre_regs().rdx);
    const int32_t count = At<int32_t>(before, 0xa18);
    try {
      std::vector<msm2host::HostSyncedAnim::Member> members;
      for (int i = 0; i < count && i < 2; ++i) {
        members.push_back(Member(cache, i, before, want));
        static_cast<msm2host::GraphActor*>(members.back().actor)->setPresent(present[c.pre->frame][size_t(i)] != 0);
      }
      msm2host::HostSyncedAnim host;
      host.adopt(before, members);
      Start(host.manager(), id, host);
      std::vector<uint8_t> got(sizeof(SyncedAnimManager));
      std::memcpy(got.data(), &host.manager(), got.size());
      CompareImages(got, want, before, count, "start: ");
      ++n;
    } catch (const std::exception& e) {
      ++gThrows[std::string("start: ") + e.what()];
    }
  }
  std::printf("Start through the host: %d of %zu recorded Start calls ran\n", n, rec.calls("sam_start2").size());
}

// ---- C: the update with live guests, the component bytes and actor objects as recorded -----------------------------------------------------
// viaHero: the hero side is built through msm2host::HeroActor over a GraphSwingAnim (the class the plugin uses) instead of a GraphActor.
void UpdateCheck(ts::Recording& rec, SlotCache& cache, const char* tag, msm2host::GraphSwingAnim* swing) {
  // the hs_comp / hs_ent calls by record position, to find the ones inside an update
  struct Rec {
    const ts::CallRecord* at;
    ts::Call call;
    bool comp;
  };
  std::vector<Rec> hs;
  for (const ts::Call& c : rec.calls("hs_comp")) hs.push_back({c.pre, c, true});
  for (const ts::Call& c : rec.calls("hs_ent")) hs.push_back({c.pre, c, false});
  std::sort(hs.begin(), hs.end(), [](const Rec& a, const Rec& b) { return a.at < b.at; });
  int n = 0, skipped = 0;
  uint64_t whole = 0;
  for (const ts::Call& c : rec.calls("sam_update")) {
    const auto before = Bytes(c.pre_dump("mgr")), want = Bytes(c.post_dump("mgr"));
    const int32_t count = At<int32_t>(before, 0xa18);
    if (count < 1 || count > 2) {
      ++skipped;
      continue;
    }
    const uint64_t mgr = c.pre_regs().rcx;
    // each participant's first component and entity answer of the update (through the pointer to its handle / id inside the manager)
    std::array<const Rec*, 3> comp{}, ent{};
    for (auto it = std::lower_bound(hs.begin(), hs.end(), c.pre, [](const Rec& r, const ts::CallRecord* x) { return r.at < x; }); it != hs.end() && it->at < c.post; ++it) {
      const int64_t off = int64_t(it->call.pre_regs().rcx) - int64_t(mgr) - 0x4c;
      if (off < 0 || off % 0x344 != 0 && off % 0x344 != 4 || off / 0x344 > 2) continue;
      const size_t i = size_t(off / 0x344);
      if (it->comp && off % 0x344 == 4 && comp[i] == nullptr) comp[i] = &*it;
      if (!it->comp && off % 0x344 == 0 && ent[i] == nullptr) ent[i] = &*it;
    }
    try {
      std::vector<msm2host::HostSyncedAnim::Member> members;
      std::vector<std::unique_ptr<msm2host::HeroActor>> heroes;
      for (int i = 0; i < count; ++i) {
        const size_t o = 0x4c + 0x344 * size_t(i);
        const uint32_t cls = At<uint32_t>(before, o + 0x3c);
        const float t = At<float>(want, o + 0x330);
        if (swing != nullptr && i == 0) {
          // the hero's graph is the SwingAnim's: a new graph for each class / tag set, requested like the generic one
          static uint64_t sig = 0;
          uint64_t now = cls;
          for (const auto& [h, v] : TagsOf(before, 0)) now = (now ^ h) * 1099511628211ull, now = (now ^ v) * 1099511628211ull;
          ag::Graph& g = swing->heroGraph();
          if (now != sig) {
            swing->reset();
            for (const auto& [h, v] : TagsOf(before, 0)) swing->heroGraph().SetTag(h, v);
            swing->heroGraph().SetTime(0.0);
            swing->heroGraph().Request(cls, 0.0f);
            sig = now;
          }
          if (g.Current(0) != nullptr) swing->heroGraph().SetLayerTime(0, t > 0 ? t : 0.0f);
          heroes.push_back(std::make_unique<msm2host::HeroActor>(At<uint32_t>(before, o), *swing));
          msm2host::HeroActor& ha = *heroes.back();
          ha.setActorMatrix(At<Mat4>(want, o + 0x150));
          bool alive = true;
          if (ent[0] != nullptr) alive = ent[0]->call.post_regs().rax != 0;
          ha.setPresent(alive);
          if (comp[0] != nullptr) {
            const auto cb = Bytes(comp[0]->call.post_dump("comp"));
            ha.setComponentFlags(At<uint32_t>(cb, 0x48));
            ha.setRoots({At<Quat>(cb, 0x538 + 4), At<Vec3>(cb, 0x538 + 0x14)}, {At<Quat>(cb, 0x5b0 + 4), At<Vec3>(cb, 0x5b0 + 0x14)});
          }
          if (alive && ent[0] != nullptr) {
            const auto obj = Bytes(ent[0]->call.post_dump("obj"));
            ha.setObject(At<Mat4>(obj, 0), At<Vec3>(obj, 0x70));
          }
          members.push_back({&ha, cls});
          continue;
        }
        Slot& s = cache.get(i == 0 ? 0 : 1, cls, At<uint32_t>(before, o), TagsOf(before, i));
        if (s.g->Current(0) != nullptr) s.g->SetLayerTime(0, t > 0 ? t : 0.0f);
        s.actor->setActorMatrix(At<Mat4>(want, o + 0x150));
        bool alive = ent[size_t(i)] != nullptr && ent[size_t(i)]->call.post_regs().rax != 0;
        if (ent[size_t(i)] == nullptr && i == 0) alive = true;
        s.actor->setPresent(alive);
        if (alive && ent[size_t(i)] != nullptr) {
          const auto obj = Bytes(ent[size_t(i)]->call.post_dump("obj"));
          s.actor->setObject(At<Mat4>(obj, 0), At<Vec3>(obj, 0x70));
        } else {
          s.actor->setObject(At<Mat4>(want, o + 0x150), {1, 1, 1});
        }
        if (comp[size_t(i)] != nullptr) {
          const auto cb = Bytes(comp[size_t(i)]->call.post_dump("comp"));
          s.actor->setComponentFlags(At<uint32_t>(cb, 0x48));
          s.actor->setRoots({At<Quat>(cb, 0x538 + 4), At<Vec3>(cb, 0x538 + 0x14)}, {At<Quat>(cb, 0x5b0 + 4), At<Vec3>(cb, 0x5b0 + 0x14)});
        } else {
          if (swing == nullptr) ++gThrows["update: no component dump for a participant"];
        }
        members.push_back({s.actor.get(), cls});
      }
      msm2host::HostSyncedAnim host;
      host.adopt(before, members);
      host.update(c.pre_regs().xmm_f(1));
      std::vector<uint8_t> got(sizeof(SyncedAnimManager));
      std::memcpy(got.data(), &host.manager(), got.size());
      CompareImages(got, want, before, count, tag);
      ++n;
      std::vector<uint8_t> a2 = got, b2 = want;
      for (std::vector<uint8_t>* v : {&a2, &b2}) {
        std::memset(v->data() + 0x10, 0, 8);
        for (int i = 0; i < count; ++i) {
          std::memset(v->data() + 0x4c + 0x344 * size_t(i) + 4, 0, 4);
          std::memset(v->data() + 0x4c + 0x344 * size_t(i) + 0x228, 0, 0x78 * 2);
        }
      }
      whole += a2 == b2;
    } catch (const std::exception& e) {
      ++gThrows[std::string(tag) + e.what()];
    }
  }
  std::printf("%s through the host: %d updates ran (%d skipped), %llu with the whole image equal (but the pointers and root blocks)\n", tag, n, skipped, (unsigned long long)whole);
}

// ---- D: begin(): the hero's Start and the guest's Join + Start in one call, against the guest's recorded Start --------------------------------
// The recorded hero Start and the guest's Start are frames apart (the hero state joins the guest when its clip reaches the impact), with updates in
// between: only what the starts decide (flags, window times, impact / start offsets, the root samples and sample frames, the clip events) is compared.
void BeginCheck(ts::Recording& rec, SlotCache& cache) {
  const auto starts = rec.calls("sam_start2");
  int n = 0;
  for (size_t g = 0; g < starts.size(); ++g) {
    const uint32_t gid = uint32_t(starts[g].pre_regs().rdx);
    const auto gpre = Bytes(starts[g].pre_dump("mgr"));
    if (gid == At<uint32_t>(gpre, 0x4c)) continue;  // the hero's own Start
    // the hero Start before it
    const ts::Call* h = nullptr;
    for (size_t q = 0; q < g; ++q)
      if (uint32_t(starts[q].pre_regs().rdx) == At<uint32_t>(gpre, 0x4c)) h = &starts[q];
    if (h == nullptr) continue;
    const auto before = Bytes(h->pre_dump("mgr")), hwant = Bytes(h->post_dump("mgr")), want = Bytes(starts[g].post_dump("mgr"));
    try {
      std::vector<msm2host::HostSyncedAnim::Member> members;
      std::vector<msm2host::HostSyncedAnim::Tag> tags;
      for (int i = 0; i < 2; ++i) {
        members.push_back(Member(cache, i, gpre, want));
        static_cast<msm2host::GraphActor*>(members.back().actor)->setPresent(true);
      }
      for (int32_t q = 0; q < At<int32_t>(before, 0xba0); ++q) tags.push_back({At<uint32_t>(before, 0xae0 + 12 * size_t(q)), At<uint32_t>(before, 0xae0 + 12 * size_t(q) + 4), before[0xae0 + 12 * size_t(q) + 8]});
      msm2host::SyncedSetup setup;
      setup.anchorKind = At<int32_t>(before, 0xbb4), setup.anchorMode = At<int32_t>(before, 0xbb8), setup.project = At<int32_t>(before, 0xbbc);
      setup.hostIndex = At<int32_t>(before, 0xc48), setup.queryTag = At<uint32_t>(before, 0xc4c);
      msm2host::HostSyncedAnim host;
      host.begin(members, tags, setup);
      std::vector<uint8_t> got(sizeof(SyncedAnimManager));
      std::memcpy(got.data(), &host.manager(), got.size());
      const auto f = [&](const std::vector<uint8_t>& v, size_t off) { return reinterpret_cast<const float*>(v.data() + off); };
      const auto cmp = [&](const std::string& name, size_t off, int cnt) { Compare(("begin: " + name).c_str(), f(got, off), f(want, off), f(before, off), cnt); };
      cmp("clip events +0xa1c", 0xa1c, 48);
      cmp("event count +0xadc", 0xadc, 1);
      for (int i = 0; i < 2; ++i) {
        const size_t o = 0x4c + 0x344 * size_t(i);
        const std::string p = "p" + std::to_string(i) + " ";
        cmp(p + "flags +0x340", o + 0x340, 1);
        cmp(p + "window times +0x48", o + 0x48, 6);
        cmp(p + "impact / start offset +0x40", o + 0x40, 2);
        cmp(p + "root samples + frame +0x60..0xd0", o + 0x60, 28 + 21);
      }
      ++n;
    } catch (const std::exception& e) {
      ++gThrows[std::string("begin: ") + e.what()];
    }
  }
  std::printf("begin(): %d hero + guest starts ran\n", n);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 5) {
    std::fprintf(stderr, "usage: %s <recordings> <anim graph dir> <MSM2 install> <session>\n", argv[0]);
    return 2;
  }
  Game game(argv[2], argv[3]);
  const std::string dir = std::string(argv[1]) + "/" + argv[4];
  ts::Recording rec = ts::Recording::load(dir, {"sam_start2", "sam_update", "hs_pose", "hs_comp", "hs_ent", "hs_events", "hs_cfg", "es_28a8970"});
  SlotCache cache(game, ts::session_hero(dir));
  PoseCheck(rec, cache);
  StartCheck(rec, cache);
  BeginCheck(rec, cache);
  UpdateCheck(rec, cache, "update: ", nullptr);
  msm2host::GraphSwingAnim swing(argv[2], argv[3], ts::session_hero(dir));
  UpdateCheck(rec, cache, "hero actor: ", &swing);
  std::printf("%-46s %6s %6s %6s | %6s %6s %6s | %9s\n", "field", "frames", "exact", "1e-4", "moved", "m.exct", "m.1e-4", "max diff");
  for (const auto& [name, s] : gStats)
    std::printf("%-46s %6llu %6llu %6llu | %6llu %6llu %6llu | %9.3g\n", name.c_str(), (unsigned long long)s.frames, (unsigned long long)s.exact,
                (unsigned long long)s.within, (unsigned long long)s.changed, (unsigned long long)s.changedExact, (unsigned long long)s.changedWithin, s.maxDiff);
  bool ok = gStats["SamplePose pair 1 (0..t)"].exact >= 13 && gStats["SamplePose pair 2 (whole clip)"].exact >= 13 && gStats["start: anchor +0xc08"].frames == 12 && gStats["start: p0 window times +0x48"].exact == 12 && gStats["begin: p0 window times +0x48"].exact == 2;
  for (const char* tag : {"update: ", "hero actor: "})
    for (const char* f : {"p0 locator0 +0xd0", "p0 locator1 +0x110", "p1 locator0 +0xd0", "p1 locator1 +0x110", "p0 clip time / limit / rates +0x330", "p1 clip time / limit / rates +0x330", "anchor +0xc08", "p0 xformCopy +0x1e8"}) {
      const Stat& st = gStats[std::string(tag) + f];
      if (st.frames != 372 || st.within != st.frames) ok = false;
    }
  for (const auto& [what, n] : gThrows) std::printf("%llu x %s\n", (unsigned long long)n, what.c_str());
  std::printf("syncanim_host_take_test: %s\n", ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}
