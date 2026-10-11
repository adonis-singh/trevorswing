// The host layer of SyncedAnimManagerGame against a take recorded for it (dev/syncanim-host-1: re/specs/enemyreact/syncanim_host.spec with
// syncanim_env.spec): the root pose 0x28d79e0 the host derives from a graph, the start path (begin) and the update with live guests, each
// compared with the recorded values. Usage: syncanim_host_take_test <recordings> <anim graph dir> <MSM2 install> <session>
#include <unordered_set>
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
// Clip group variant picks (0x28f7d90, VariantHistory::observe), by where they happen: in the Request of a class (the caller's graph) or inside a host
// operation (begin, update, Start, the queries): the host must never draw.
struct Picks {
  uint64_t request = 0, hostOp = 0, hostCommit = 0;
} gPicks;
uint64_t* gBucket = &gPicks.request;
struct HostOp {
  HostOp() { gBucket = &gPicks.hostOp; }
  ~HostOp() { gBucket = &gPicks.request; }
};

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
    {
      HostOp scope;
      host.SamplePose(ow, t, out);
    }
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
  Slot& s = cache.get(i == 0 ? 0 : 1, cls, At<uint32_t>(before, o), TagsOf(before, i), false);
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



// 0x28da300 inside the starts (hs_joint): the engine's joint matrix of a participant's instance at the window time. The owner record's class, duration and
// identity (+0x3c8, the hash of the clips its evaluation visited) pick the participant; the host answers JointMatrix through the actor, whose clips are not
// played yet (a start samples the resident frames of a clip with a bulk part).
void JointCheck(ts::Recording& rec, SlotCache& cache) {
  if (rec.hook_by_name("hs_joint") == nullptr) {
    std::printf("0x28da300 in the starts: this take has no hs_joint hook\n");
    return;
  }
  const auto starts = rec.calls("sam_start2");
  int n = 0, unmatched = 0, residentMatters = 0;
  for (const ts::Call& c : rec.calls("hs_joint")) {
    const ts::Call* st = nullptr;
    for (const ts::Call& s : starts)
      if (s.pre <= c.pre && c.pre < s.post) st = &s;
    if (st == nullptr) continue;
    const auto before = Bytes(st->pre_dump("mgr"));
    const auto owner = Bytes(c.pre_dump("owner"));
    const auto want = Bytes(c.post_dump("out"));
    const float dur = At<float>(owner, 0x400), t = c.pre_regs().xmm_f(3);
    const uint32_t identity = At<uint32_t>(owner, 0x3c8);
    int pick = -1;
    std::vector<msm2host::HostSyncedAnim::Member> members;
    for (int i = 0; i < 2; ++i) {
      const uint32_t cls = At<uint32_t>(before, 0x4c + 0x344 * size_t(i) + 0x3c);
      if (cls == 0) continue;
      Slot& s = cache.get(i, cls, uint32_t(i + 1), TagsOf(before, i), false);
      members.push_back({s.actor.get(), cls});
      const ag::Instance* in = s.g->Current(0);
      if (in != nullptr && pick < 0 && std::fabs(in->duration - dur) < 1e-4f && in->identity == identity) pick = int(members.size()) - 1;
    }
    if (pick < 0) {
      ++unmatched;
      continue;
    }
    msm2host::HostSyncedAnim host;
    host.adopt(std::vector<uint8_t>(0xcb0, 0), members);
    uint32_t handle = uint32_t(pick + 1);
    void* comp = host.Resolve(&handle);
    const uint8_t* ow = host.LookupOwner(host.GraphHandle(comp, 0));
    HostOp scope;
    const msm2::Mat4 got = host.JointMatrix(ow, nullptr, t, pick == 0 ? msm2::syncanim::kSyncJoint[1] : msm2::syncanim::kSyncJoint[pick]);
    Compare("0x28da300 sync joint matrix at start", reinterpret_cast<const float*>(&got), reinterpret_cast<const float*>(want.data()), std::array<float, 16>{}.data(), 16);
    // the same sample from the bulk frames: the difference the resident model removes
    msm2host::GraphActor* a = static_cast<msm2host::GraphActor*>(members[size_t(pick)].actor);
    const ag::Instance* in = a->graph().Current(0);
    const msm2::Mat4 bulk = a->graph().InstancePose(*in, t, *cache.hero.clips, *cache.hero.rig, nullptr).Joint(msm2::syncanim::kSyncJoint[1]);
    if (std::fabs(bulk.r[3].z - got.r[3].z) > 1e-4f) ++residentMatters;
    ++n;
  }
  std::printf("0x28da300 in the starts: %d engine joint matrices compared, %d without an instance of the recorded duration and clips; %d differ between the resident and the bulk frames\n", n,
              unmatched, residentMatters);
}

// The starts in which the engine called ReleaseGraph (0x28d3e60: a participant's graph was not synced yet), by the call's frame.
std::map<uint64_t, bool> ReleasedStarts(ts::Recording& rec) {
  std::map<uint64_t, bool> released;
  for (const samreplay::Parent& p : samreplay::CollectParents(rec, "sam_start2", "es_", {})) {
    bool any = false;
    for (const samreplay::EnvCall& e : p.calls) any |= e.rva == 0x28d3e60;
    released[p.pre->frame] = any;
  }
  return released;
}

void StartCheck(ts::Recording& rec, SlotCache& cache) {
  const std::map<uint64_t, bool> released = ReleasedStarts(rec);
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
        static_cast<msm2host::GraphActor*>(members.back().actor)->setGraphSynced(i == 0 || !released.at(c.pre->frame));
      }
      msm2host::HostSyncedAnim host;
      host.adopt(before, members);
      {
        HostOp scope;
        Start(host.manager(), id, host);
      }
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

// ---- the recorded component / entity answers of one update -------------------------------------------------------------------------------
// The hs_comp / hs_ent calls by record position, to find the ones inside an update.
struct HsRec {
  const ts::CallRecord* at;
  ts::Call call;
  bool comp;
};
std::vector<HsRec> CollectHs(ts::Recording& rec) {
  std::vector<HsRec> hs;
  for (const ts::Call& c : rec.calls("hs_comp")) hs.push_back({c.pre, c, true});
  for (const ts::Call& c : rec.calls("hs_ent")) hs.push_back({c.pre, c, false});
  std::sort(hs.begin(), hs.end(), [](const HsRec& a, const HsRec& b) { return a.at < b.at; });
  return hs;
}

// Each participant's first component and entity answer of the update `c` (through the pointer to its handle / id inside the manager).
struct UpdateRecs {
  std::array<const HsRec*, 3> comp{}, ent{};
};
UpdateRecs RecsOf(const std::vector<HsRec>& hs, const ts::Call& c) {
  UpdateRecs r;
  const uint64_t mgr = c.pre_regs().rcx;
  for (auto it = std::lower_bound(hs.begin(), hs.end(), c.pre, [](const HsRec& h, const ts::CallRecord* x) { return h.at < x; }); it != hs.end() && it->at < c.post; ++it) {
    const int64_t off = int64_t(it->call.pre_regs().rcx) - int64_t(mgr) - 0x4c;
    if (off < 0 || off % 0x344 != 0 && off % 0x344 != 4 || off / 0x344 > 2) continue;
    const size_t i = size_t(off / 0x344);
    if (it->comp && off % 0x344 == 4 && r.comp[i] == nullptr) r.comp[i] = &*it;
    if (!it->comp && off % 0x344 == 0 && r.ent[i] == nullptr) r.ent[i] = &*it;
  }
  return r;
}

// Participant i of an update as the generic actor sees it: its graph at the recorded clip time, the post image's actor matrix and the recorded entity,
// object and component answers. played: the actor has played its clip (a move under way).
msm2host::HostSyncedAnim::Member FeedGeneric(SlotCache& cache, int i, const std::vector<uint8_t>& before, const std::vector<uint8_t>& want, const UpdateRecs& r, bool played,
                                             bool countMissing = true) {
  const size_t o = 0x4c + 0x344 * size_t(i);
  const uint32_t cls = At<uint32_t>(before, o + 0x3c);
  const float t = At<float>(want, o + 0x330);
  Slot& s = cache.get(i == 0 ? 0 : 1, cls, At<uint32_t>(before, o), TagsOf(before, i), played);
  if (s.g->Current(0) != nullptr) s.g->SetLayerTime(0, t > 0 ? t : 0.0f);
  s.actor->setActorMatrix(At<Mat4>(want, o + 0x150));
  const HsRec* ent = r.ent[size_t(i)];
  bool alive = ent != nullptr && ent->call.post_regs().rax != 0;
  if (ent == nullptr && i == 0) alive = true;
  s.actor->setPresent(alive);
  if (alive && ent != nullptr) {
    const auto obj = Bytes(ent->call.post_dump("obj"));
    s.actor->setObject(At<Mat4>(obj, 0), At<Vec3>(obj, 0x70));
  } else {
    s.actor->setObject(At<Mat4>(want, o + 0x150), {1, 1, 1});
  }
  if (r.comp[size_t(i)] != nullptr) {
    const auto cb = Bytes(r.comp[size_t(i)]->call.post_dump("comp"));
    s.actor->setComponentFlags(At<uint32_t>(cb, 0x48));
    s.actor->setRoots({At<Quat>(cb, 0x538 + 4), At<Vec3>(cb, 0x538 + 0x14)}, {At<Quat>(cb, 0x5b0 + 4), At<Vec3>(cb, 0x5b0 + 0x14)});
  } else if (countMissing) {
    ++gThrows["update: no component dump for a participant"];
  }
  return {s.actor.get(), cls};
}

// ---- C: the update with live guests, the component bytes and actor objects as recorded -----------------------------------------------------
// viaHero: the hero side is built through msm2host::HeroActor over a GraphSwingAnim (the class the plugin uses) instead of a GraphActor.
void UpdateCheck(ts::Recording& rec, SlotCache& cache, const char* tag, msm2host::GraphSwingAnim* swing) {
  const std::vector<HsRec> hs = CollectHs(rec);
  int n = 0, skipped = 0;
  uint64_t whole = 0;
  for (const ts::Call& c : rec.calls("sam_update")) {
    const auto before = Bytes(c.pre_dump("mgr")), want = Bytes(c.post_dump("mgr"));
    const int32_t count = At<int32_t>(before, 0xa18);
    if (count < 1 || count > 2) {
      ++skipped;
      continue;
    }
    const UpdateRecs recs = RecsOf(hs, c);
    const auto& comp = recs.comp;
    const auto& ent = recs.ent;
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
          // an update: the move's clips have played (the test's GraphSwingAnim never emits, so its played set is empty)
          heroes.push_back(std::make_unique<msm2host::HeroActor>(At<uint32_t>(before, o), *swing, msm2host::HeroActor::BlockFn{},
                                                                 [swing](const ag::Instance& in, float t) { return swing->instancePose(in, t); }));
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
        members.push_back(FeedGeneric(cache, i, before, want, recs, true, swing == nullptr));
      }
      msm2host::HostSyncedAnim host;
      host.adopt(before, members);
      {
        HostOp scope;
        host.update(c.pre_regs().xmm_f(1));
      }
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

// ---- D: begin() + update() + join(): a hero Start, the updates until the guest's Start, and the guest's Join + Start on one running host -----------------
// The engine joins the guest frames after the hero's Start (HeroStateMeleeSynced when the guest's clip is ready), with the manager's updates between. Two
// chains replay that order (SyncedSetup::joinGuests false, each recorded update fed from the hs_comp / hs_ent answers, then join), no image adopted after the first:
//  "begin":  begin() builds the manager from a zeroed image; the engine's manager is a pool object whose bytes the Start does not write keep the last move's
//            (the anchor, the transforms, the pending change, the event padding), so only the rows the Starts decide are compared.
//  "chain":  the same chain from the recorded image before the hero's Start (adopt + Start), the whole image compared after the guest's Start.
void BeginCheck(ts::Recording& rec, SlotCache& cache) {
  const std::map<uint64_t, bool> released = ReleasedStarts(rec);
  const std::vector<HsRec> hs = CollectHs(rec);
  const auto starts = rec.calls("sam_start2");
  const auto updates = rec.calls("sam_update");
  const auto motions = rec.calls("sam_motion2");
  int n = 0, ran = 0;
  for (size_t g = 0; g < starts.size(); ++g) {
    const uint32_t gid = uint32_t(starts[g].pre_regs().rdx);
    const auto gpre = Bytes(starts[g].pre_dump("mgr"));
    if (gid == At<uint32_t>(gpre, 0x4c)) continue;  // the hero's own Start
    const ts::Call* h = nullptr;                    // the hero Start before it
    for (size_t q = 0; q < g; ++q)
      if (uint32_t(starts[q].pre_regs().rdx) == At<uint32_t>(gpre, 0x4c)) h = &starts[q];
    if (h == nullptr) continue;
    ++n;
    const auto before = Bytes(h->pre_dump("mgr")), hwant = Bytes(h->post_dump("mgr")), want = Bytes(starts[g].post_dump("mgr"));
    try {
      for (int chain = 0; chain < 2; ++chain) {
        std::vector<msm2host::HostSyncedAnim::Member> members;
        std::vector<msm2host::HostSyncedAnim::Tag> tags;
        for (int i = 0; i < 2; ++i) {
          members.push_back(Member(cache, i, before, hwant));
          static_cast<msm2host::GraphActor*>(members.back().actor)->setPresent(true);
          static_cast<msm2host::GraphActor*>(members.back().actor)->clearPlayed();  // each chain starts from clips not played yet
          static_cast<msm2host::GraphActor*>(members.back().actor)->setGraphSynced(i == 0 || !(released.at(h->pre->frame) || released.at(starts[g].pre->frame)));
        }
        for (int32_t q = 0; q < At<int32_t>(before, 0xba0); ++q) tags.push_back({At<uint32_t>(before, 0xae0 + 12 * size_t(q)), At<uint32_t>(before, 0xae0 + 12 * size_t(q) + 4), before[0xae0 + 12 * size_t(q) + 8]});
        msm2host::SyncedSetup setup;
        setup.anchorKind = At<int32_t>(before, 0xbb4), setup.anchorMode = At<int32_t>(before, 0xbb8), setup.project = At<int32_t>(before, 0xbbc);
        setup.hostIndex = At<int32_t>(before, 0xc48), setup.queryTag = At<uint32_t>(before, 0xc4c);
        setup.joinGuests = false;
        msm2host::HostSyncedAnim host;
        std::vector<uint8_t> got(sizeof(SyncedAnimManager));
        {
          HostOp scope;
          if (chain == 0) {
            host.begin(members, tags, setup);
          } else {
            host.adopt(before, members);
            Start(host.manager(), uint32_t(h->pre_regs().rdx), host);
          }
        }
        std::memcpy(got.data(), &host.manager(), got.size());
        CompareImages(got, hwant, before, 2, chain == 0 ? "begin (hero Start): " : "chain (hero Start): ");
        // the hero's clip plays from the next frame on; the guest's does not before its Join + Start (its joint samples read the resident frames until then)
        if (members[0].actor->graph().Current(0) != nullptr) static_cast<msm2host::GraphActor*>(members[0].actor)->markPlayed(*members[0].actor->graph().Current(0));
        // the updates and the hero state's motion calls (0x369f210: the participants' blend rates) between the two Starts, in the engine's order
        std::vector<std::pair<const ts::Call*, bool>> events;
        for (const ts::Call& u : updates)
          if (!(u.pre < h->post || u.post > starts[g].pre)) events.push_back({&u, true});
        for (const ts::Call& mo : motions)
          if (!(mo.pre < h->post || mo.post > starts[g].pre)) events.push_back({&mo, false});
        std::sort(events.begin(), events.end(), [](const auto& a, const auto& b) { return a.first->pre < b.first->pre; });
        std::vector<msm2host::HostSyncedAnim::Member> ms;
        for (const auto& [call, isUpdate] : events) {
          if (isUpdate) {
            const ts::Call& u = *call;
            const auto ub = Bytes(u.pre_dump("mgr")), uw = Bytes(u.post_dump("mgr"));
            const UpdateRecs recs = RecsOf(hs, u);
            ms.clear();
            for (int i = 0; i < 2; ++i) ms.push_back(FeedGeneric(cache, i, ub, uw, recs, false, false));
            const std::vector<uint8_t> image(host.manager().raw, host.manager().raw + sizeof host.manager().raw);
            host.adopt(image, ms);  // the same image: the actors' fields are refreshed, the pointers re-set
            {
              HostOp scope;
              host.update(u.pre_regs().xmm_f(1));
            }
            if (chain == 1) {
              std::vector<uint8_t> after(sizeof(SyncedAnimManager));
              std::memcpy(after.data(), &host.manager(), after.size());
              CompareImages(after, uw, ub, 2, "chain (updates): ");
            }
          } else {
            Vec3 a3{}, b3{}, c3{};
            HostOp scope;
            host.motion(uint32_t(call->pre_regs().rdx), &a3, &b3, &c3);
          }
        }
        // the image just before the guest's Start, against the engine's
        if (chain == 1) {
          std::vector<uint8_t> mid(sizeof(SyncedAnimManager));
          std::memcpy(mid.data(), &host.manager(), mid.size());
          CompareImages(mid, gpre, before, 2, "chain (before guest Start): ");
        }
        // the guest's Start
        for (int i = 0; i < 2; ++i) Member(cache, i, gpre, want);
        {
          HostOp scope;
          host.join(1);
        }
        std::memcpy(got.data(), &host.manager(), got.size());
        CompareImages(got, want, gpre, 2, chain == 0 ? "begin (guest Start): " : "chain (guest Start): ");
      }
      ++ran;
    } catch (const std::exception& e) {
      ++gThrows[std::string("begin: ") + e.what()];
    }
  }
  std::printf("begin() chain: %d of %d recorded hero + guest starts ran\n", ran, n);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 5) {
    std::fprintf(stderr, "usage: %s <recordings> <anim graph dir> <MSM2 install> <session>\n", argv[0]);
    return 2;
  }
  Game game(argv[2], argv[3]);
  game.history->observe = [](uint32_t, uint32_t, const ag::GroupEntry&, uint8_t&, const uint32_t*, bool noCommit) {
    ++*gBucket;
    if (gBucket == &gPicks.hostOp && !noCommit) ++gPicks.hostCommit;
  };
  const std::string dir = std::string(argv[1]) + "/" + argv[4];
  ts::Recording rec = ts::Recording::load(dir, {"sam_start2", "sam_update", "hs_pose", "hs_comp", "hs_ent", "hs_events", "hs_cfg", "hs_joint", "sam_motion2", "es_28a8970", "es_28d3e60"});
  SlotCache cache(game, ts::session_hero(dir));
  PoseCheck(rec, cache);
  JointCheck(rec, cache);
  StartCheck(rec, cache);
  BeginCheck(rec, cache);
  UpdateCheck(rec, cache, "update: ", nullptr);
  msm2host::GraphSwingAnim swing(argv[2], argv[3], ts::session_hero(dir));
  UpdateCheck(rec, cache, "hero actor: ", &swing);
  std::printf("%-46s %6s %6s %6s | %6s %6s %6s | %9s\n", "field", "frames", "exact", "1e-4", "moved", "m.exct", "m.1e-4", "max diff");
  for (const auto& [name, s] : gStats)
    std::printf("%-46s %6llu %6llu %6llu | %6llu %6llu %6llu | %9.3g\n", name.c_str(), (unsigned long long)s.frames, (unsigned long long)s.exact,
                (unsigned long long)s.within, (unsigned long long)s.changed, (unsigned long long)s.changedExact, (unsigned long long)s.changedWithin, s.maxDiff);
  // the gate: every row the ported code decides is exact (the pooled-garbage and guest-variant rows named in docs/log/claude-syncanim.md are not gated)
  const auto exactAll = [](const std::string& row, uint64_t frames) {
    const Stat& st = gStats[row];
    return st.frames == frames && st.exact == frames;
  };
  const uint64_t starts = rec.calls("sam_start2").size();
  bool ok = gStats["SamplePose pair 1 (0..t)"].exact >= 13 && gStats["SamplePose pair 2 (whole clip)"].exact >= 13;
  if (rec.hook_by_name("hs_joint") != nullptr) ok = ok && gStats["0x28da300 sync joint matrix at start"].frames > 0 && exactAll("0x28da300 sync joint matrix at start", gStats["0x28da300 sync joint matrix at start"].frames);
  for (const char* f : {"anchor +0xc08", "p0 window times +0x48", "p0 flags +0x340", "p0 locator0 +0xd0", "p0 locator1 +0x110", "p0 root samples +0x60 (4 pairs)", "p0 xformCopy +0x1e8", "p1 flags +0x340", "p1 window times +0x48"})
    ok = ok && exactAll(std::string("start: ") + f, starts);
  const uint64_t chains = gStats["chain (guest Start): anchor +0xc08"].frames;
  ok = ok && chains > 0;
  for (const char* f : {"anchor +0xc08", "pending change +0xc58..0xc90", "p0 window times +0x48", "p1 window times +0x48", "p0 locator0 +0xd0", "p0 locator1 +0x110", "p1 locator0 +0xd0", "p1 locator1 +0x110",
                        "p0 xform +0x1a8", "p1 xform +0x1a8", "p0 xformCopy +0x1e8", "p1 xformCopy +0x1e8", "p0 clip time / limit / rates +0x330", "p1 flags +0x340", "p0 root samples +0x60 (4 pairs)"})
    ok = ok && exactAll(std::string("chain (guest Start): ") + f, chains);
  const uint64_t updatesRun = gStats["update: anchor +0xc08"].frames;
  ok = ok && updatesRun > 300;
  for (const char* tag : {"update: ", "hero actor: "})
    for (const char* f : {"p0 locator0 +0xd0", "p0 locator1 +0x110", "p1 locator0 +0xd0", "p1 locator1 +0x110", "p0 clip time / limit / rates +0x330", "p1 clip time / limit / rates +0x330", "anchor +0xc08", "p0 xformCopy +0x1e8"}) {
      const Stat& st = gStats[std::string(tag) + f];
      if (st.frames != updatesRun || st.within != st.frames) ok = false;
    }
  ok = ok && gPicks.hostOp == 0;
  std::printf("variant picks: %llu at Request (the caller's graph), %llu inside host operations (%llu committing)\n", (unsigned long long)gPicks.request, (unsigned long long)gPicks.hostOp, (unsigned long long)gPicks.hostCommit);
  for (const auto& [what, n] : gThrows) std::printf("%llu x %s\n", (unsigned long long)n, what.c_str());
  std::printf("syncanim_host_take_test: %s\n", ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}
