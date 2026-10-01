// Hero animation graph runtime (port/animgraph) against recorded graph calls (spec:
// harness/hook/specs/testset/anim.spec). Every recorded call on the hero's graph that changes it (requests,
// variables, rates, Restart, instance flags, actor tags) is replayed into the port in call order, the port's graph
// advances by the frame dt at the start of every frame, and recorded layer queries (LayerTime, LayerDuration,
// LayerPhase, NearEnd) must return the recorded value bit-exactly.
//
// Requests are recorded only from some callers (the swing processor, the fall and air states), so another
// state's request can change a layer unseen. The verified scope is therefore the swing processor's own queries
// (return address 0x1329f00..0x132f400) while the layer's current instance is one the swing processor requested;
// all other queries on layers with a seen request are reported as "other".
// Queries on an instance whose duration depends on something not ported (phase sync to the previous animation,
// a random choice, a nested class) are counted apart ("approx").
// Root deltas (RootDelta 0x28cbdd0, anim_root) of hero classes are compared with Graph::RootMotion on a
// probe of the dumped instance's class and tags, within tolerances.
// Data: data/anim/graph/<hero>.tsag from anim/graph_data.py, hero from the session's session.json.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <set>
#include <string>

#include "msm2/animgraph.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::animgraph;

namespace {

constexpr uint64_t kApiLo = 0x1328000, kApiHi = 0x1330000;    // spec callers of the swing drivers
constexpr uint64_t kSwingLo = 0x1329f00, kSwingHi = 0x132f400;  // HeroStateSwing processor code

// Actor tags are not recorded (the fall mode comes from the traversal tracker). Before each request the test
// keeps the current fall mode if every clip group of the class resolves with it, else takes the first of these
// that does. Classes with a group whose clips differ in duration depend on the unrecorded tag or on a random
// variant, and their queries are counted as approx.
constexpr uint32_t kFallMode = 0xcf48f8a7, kIndex = 0x6db5aa73, kIndexOne = 0x0434dc07;
constexpr uint32_t kFallModes[] = {0xc2b934e1 /* AirPose */, 0x46a67755 /* FastFall */, 0x0e53ce1d /* Skydive */,
                                   0x2236b6d6 /* Fall */, 0xcc0ac10d /* ReverseFall */,
                                   0xc09e8794 /* ReverseSkydive */};

bool GroupsResolve(const Graph& g, const Data& d, const ClassDef& c) {
  for (uint32_t i = 0, off = 0; i < c.nodes(); ++i) {
    static const uint8_t kSize[] = {0, 104, 56, 56, 0, 60, 80, 56, 76, 52, 44, 44, 68};
    uint8_t t = c.blob[off + 4];
    if (t == 1) {
      uint32_t key;
      std::memcpy(&key, c.blob.data() + off + 0x2c, 4);
      auto it = d.clips.find(key);
      if (it != d.clips.end() && it->second.kind == ClipDef::Group && !g.Match(it->second, {})) return false;
    }
    off += kSize[t];
  }
  return true;
}

bool GroupDurationsDiffer(const Data& d, const ClassDef& c) {
  for (uint32_t i = 0, off = 0; i < c.nodes(); ++i) {
    static const uint8_t kSize[] = {0, 104, 56, 56, 0, 60, 80, 56, 76, 52, 44, 44, 68};
    uint8_t t = c.blob[off + 4];
    if (t == 1) {
      uint32_t key;
      std::memcpy(&key, c.blob.data() + off + 0x2c, 4);
      auto it = d.clips.find(key);
      if (it != d.clips.end() && it->second.kind == ClipDef::Group) {
        std::set<float> durs;
        for (auto& e : it->second.group)
          for (uint32_t v : e.variants) durs.insert(d.clips.at(v).duration);
        if (durs.size() > 1) return true;
      }
    }
    off += kSize[t];
  }
  return false;
}

void FitFallMode(Graph& g, const Data& d, const ClassDef& c) {
  if (GroupsResolve(g, d, c)) return;
  for (uint32_t m : kFallModes) {
    g.SetTag(kFallMode, m);
    if (GroupsResolve(g, d, c)) return;
  }
}

std::string SessionHero(const std::string& dir) {
  std::ifstream f(dir + "/session.json");
  std::string json((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::smatch m;
  if (!std::regex_search(json, m, std::regex("\"hero\": \"(\\w+)\""))) {
    std::fprintf(stderr, "%s: session.json has no hero\n", dir.c_str());
    std::abort();
  }
  return m[1];
}

const ts::Dump* dump(const ts::Recording& rec, const ts::CallRecord& r, const char* label) {
  const ts::HookDef& h = rec.hooks.at(r.hook);
  for (auto& def : h.dumps)
    if (def.label == label && def.phase == r.phase)
      for (auto& d : r.dumps)
        if (d.id == def.id) return d.ok ? &d : nullptr;
  return nullptr;
}

const ts::Regs* regs(const ts::Recording& rec, const ts::CallRecord& r) {
  const ts::HookDef& h = rec.hooks.at(r.hook);
  for (auto& def : h.dumps)
    if (def.kind == 1 && def.phase == r.phase)
      for (auto& d : r.dumps)
        if (d.id == def.id) return reinterpret_cast<const ts::Regs*>(d.data.data());
  return nullptr;
}

uint32_t u32(const ts::Dump* d) { return ts::at<uint32_t>(std::span<const uint8_t>(d->data), 0); }
uint64_t ret(const ts::Recording& rec, const ts::CallRecord& r) {
  const ts::Dump* d = dump(rec, r, "ret");
  return d ? ts::at<uint64_t>(std::span<const uint8_t>(d->data), 0) - rec.image_base : 0;
}

uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}
float fbits(uint32_t u) {
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

struct Count {
  uint64_t checked = 0, failed = 0;
  void add(const Count& o) {
    checked += o.checked;
    failed += o.failed;
  }
  std::string str() const {
    return std::to_string(checked - failed) + "/" + std::to_string(checked);
  }
};

struct Stats {
  Count swing, swingApprox, other, otherApprox;
  Count event, eventApprox;  // 0x3257000 first-event times
  Count root;                // 0x28cbdd0 root deltas of the hero's motion warp, within kRootTolT / kRootTolQ
  uint64_t unknown = 0, requests = 0, missingClass = 0, eventUnknown = 0, rootUnknown = 0;
  float rootMaxT = 0, rootMaxQ = 0;
};

// Graph::RootMotion composes the clips' extracted root tracks (anim/bake_root.py), not the engine's executor.
constexpr float kRootTolT = 1e-3f;  // m, per axis
constexpr float kRootTolQ = 1e-6f;  // per component, q or -q (the rotations are not unit: 0x31233f0 keeps |q|)

// The graph's tags replaced by an instance's tag set (instance +0x58: u16 flags, u16 count, at +0xc count x
// {u32 key, u32 value} sorted by key).
constexpr size_t kInstanceTags = 0x58;
void ApplyTags(Graph& g, std::span<const uint8_t> set) {
  uint16_t n = ts::at<uint16_t>(set, 2);
  std::map<uint32_t, uint32_t> want;
  for (uint16_t i = 0; i < n; ++i) want[ts::at<uint32_t>(set, 0xc + 8u * i)] = ts::at<uint32_t>(set, 0x10 + 8u * i);
  for (auto& [k, v] : g.Tags())
    if (!want.count(k)) g.SetTag(k, 0);
  for (auto& [k, v] : want) g.SetTag(k, v);
}

// The instance a RootDelta call evaluated: a probe of its class (+0) under its tag set (+0x58) and the variable
// values bound into its node blob, so that it resolves the clips the game's did, then the recorded blob and
// duration (+0x400).
Instance RecordedInstance(const std::shared_ptr<const Data>& data, std::span<const uint8_t> ent,
                          std::span<const uint8_t> blob) {
  Graph g(data, [](int) { return 0; });
  ApplyTags(g, ent.subspan(kInstanceTags));
  const ClassDef& c = data->classes.at(ts::at<uint32_t>(ent, 0));
  std::span<const uint8_t> table(c.blob);
  for (uint32_t i = 0; i < c.vars(); ++i) {
    const uint32_t e = c.varOff() + 12 * i;
    const uint8_t flags = table[e + 8];
    if (flags & 0x80) continue;
    const uint16_t target = flags & 1 ? ts::at<uint16_t>(table, ts::at<uint16_t>(table, e + 6) * 4u)
                                      : ts::at<uint16_t>(table, e + 6);
    g.SetVar(ts::at<uint32_t>(table, e), fbits(ts::at<uint32_t>(blob, target * 4u)));
  }
  Instance in = g.Probe(c.hash());
  std::copy_n(blob.begin(), in.blob.size(), in.blob.begin());
  in.duration = fbits(ts::at<uint32_t>(ent, 0x400));
  return in;
}

// Anim event handlers with their payload type (abilities_air_tricks.spec, fall_mode_event.spec).
const std::map<std::string, uint32_t> kHandlers = {
    {"at_evon", 0x2c38e1a9}, {"at_evoff", 0x52cc806a}, {"at_evfall", 0xf5731f11}, {"fme_event", 0xd7b720c7}};

// 0x3257000 callers that query a new instance (SwingProc_InitAnim and 0x1329a90); other callers query the
// instance their state requested.
bool ProbeCaller(uint64_t a) { return (a >= 0x132b040 && a < 0x132c017) || (a >= 0x1329a90 && a < 0x1329d6c); }

}  // namespace

int main(int, char** argv) {
  ts::set_game_mxcsr();
  std::vector<std::string> dirs;
  for (auto& d : ts::testset(argv[1], argv[2])) dirs.push_back(d);
  std::filesystem::path dev = std::filesystem::path(argv[1]) / "dev";
  if (std::filesystem::exists(dev))
    for (auto& e : std::filesystem::directory_iterator(dev))
      if (e.path().filename().string().rfind("anim", 0) == 0) dirs.push_back(e.path().string());
  std::filesystem::path graphDir = std::filesystem::path(argv[1]) / ".." / "anim" / "graph";
  std::map<std::string, std::shared_ptr<const Data>> data;
  std::map<std::string, RootTracks> roots;
  for (const char* hero : {"miles", "peter"}) {
    data[hero] = Data::Load((graphDir / (std::string(hero) + ".tsag")).string());
    roots.emplace(hero, RootTracks::Load((graphDir / (std::string(hero) + "_root.tsr")).string()));
  }

  const std::set<std::string> kGraphCalls = {"anim_request", "anim_setvar", "anim_setvari", "anim_setrate",
                                             "anim_restart", "anim_ltime",  "anim_ldur",    "anim_lphase",
                                             "anim_nearend", "at_anim",     "at_animvar"};
  const std::set<std::string> kUsed = {"anim_request", "anim_setvar",  "anim_setvari", "anim_varwrite",
                                       "anim_setrate", "anim_restart", "anim_iflag",   "anim_iflag2",  "anim_ltime",
                                       "anim_ldur",    "anim_lphase",  "anim_nearend", "fn_28f3b50",
                                       "fn_3257000",   "anim_root",    "at_anim",      "at_evon",
                                       "at_evoff",     "at_evfall",    "fme_event",    "anim_advance", "at_animvar"};
  Stats total;
  for (auto& dir : dirs) {
    if (!std::filesystem::exists(dir + "/rec.bin")) continue;
    ts::Recording rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("anim_request") || !rec.hook_by_name("anim_ltime")) continue;
    std::string hero = SessionHero(dir);
    const Data& d = *data[hero];
    const RootTracks& rt = roots.at(hero);
    std::map<uint64_t, std::pair<Instance, const ts::CallRecord*>> pendingRoot;  // seq -> (recorded instance, pre)
    std::map<uint64_t, float> dt;
    for (auto& f : rec.frames)
      if (f.dt.size() == 8) dt[f.index] = float(f.dt_f64());

    // The hero's graph: the one the swing processor queries.
    std::map<uint64_t, int> graphs;
    for (const ts::CallRecord& r : rec.records)
      if (r.phase == 0 && rec.hooks.at(r.hook).name == "anim_ltime") {
        uint64_t a = ret(rec, r);
        if (a >= kSwingLo && a < kSwingHi) ++graphs[regs(rec, r)->rcx];
      }
    if (graphs.empty()) {
      std::printf("%s: no swing processor queries with return addresses, skipped\n", dir.c_str());
      continue;
    }
    uint64_t graph = std::max_element(graphs.begin(), graphs.end(), [](auto& a, auto& b) { return a.second < b.second; })->first;

    Graph g(data[hero], [](int) { return 0; });
    g.SetTag(kFallMode, kFallModes[0]);
    g.SetTag(kIndex, kIndexOne);
    std::map<int, bool> bySwing;  // layer -> its last seen request came from the swing processor
    uint64_t frame = 0, swingFrame = 0;  // swingFrame: last frame with a swing processor call
    uint32_t newHandle = 0;  // the request made earlier in this frame (target of the next instance flags)
    std::map<uint64_t, std::pair<const ts::CallRecord*, uint64_t>> pending;  // seq -> (pre record, return rva)
    // Anim events per payload type and frame: recorded handler calls, and the port's Crossed over the instances
    // of every layer after the frame's Advance (all of them, and those with weight above 0.5).
    const bool handlers = rec.hook_by_name("at_evon") || rec.hook_by_name("fme_event");
    std::map<uint32_t, std::map<uint64_t, int>> recEv, portAll, portHalf;
    auto advance = [&](uint64_t f) {
      auto it = dt.find(f);
      if (it == dt.end()) {
        std::fprintf(stderr, "%s: frame %llu has no dt\n", dir.c_str(), (unsigned long long)f);
        std::exit(1);
      }
      g.Advance(it->second);
      if (handlers)
        for (int l = 0; l < 16; ++l)
          for (const Instance* in : g.Layer(l))
            for (const Graph::Event& e : g.Crossed(*in))
              for (auto& [h, type] : kHandlers)
                if (e.ev->type == type) {
                  ++portAll[type][f];
                  if (in->weight > 0.5f) ++portHalf[type][f];
                }
    };
    // With the anim_advance marker the graph advances where the game's does (0x28d4560 on the hero graph), after
    // the frame's state OnEnter calls; older recordings advance at the start of each frame.
    const bool marked = rec.hook_by_name("anim_advance") != nullptr;
    uint64_t advanced = 0;  // last frame the marker advanced
    Stats s;
    int printed = 0;
    for (const ts::CallRecord& r : rec.records) {
      const std::string& name = rec.hooks.at(r.hook).name;
      if (!kUsed.count(name)) continue;
      if (r.frame != frame) {
        if (frame != 0 && !marked)
          for (uint64_t f = frame + 1; f <= r.frame; ++f) advance(f);
        frame = r.frame;
        newHandle = 0;
      }
      if (name == "anim_advance") {
        if (dump(rec, r, "g")->addr == graph + 0x70 && advanced != r.frame) {
          advance(r.frame);
          advanced = r.frame;
        }
        continue;
      }
      if (auto hd = kHandlers.find(name); hd != kHandlers.end()) {
        if (r.phase == 0) ++recEv[hd->second][r.frame];
        continue;
      }
      if (name == "anim_root") {
        // The instance is probed from its dump (class +0, tag set +0x58) for its clips, then takes the recorded
        // node blob (bound variables, blend state) and duration (+0x400). Warps of pedestrians use classes outside
        // the hero's data; recordings without the blob dump are not compared.
        if (r.phase == 0) {
          const ts::Dump* e = dump(rec, r, "ent");
          if (!e) {
            ++s.rootUnknown;
            continue;
          }
          std::span<const uint8_t> ent(e->data);
          const uint32_t cls = ts::at<uint32_t>(ent, 0);
          if (!d.classes.count(cls) || !d.classes.at(cls).nodes()) continue;
          const ts::Dump* bl = dump(rec, r, "blob");
          if (!bl) {
            ++s.rootUnknown;
            continue;
          }
          pendingRoot.emplace(r.seq, std::make_pair(RecordedInstance(data[hero], ent, bl->data), &r));
          continue;
        }
        auto pr = pendingRoot.find(r.seq);
        if (pr == pendingRoot.end()) continue;
        const Instance in = std::move(pr->second.first);
        const ts::CallRecord& pre = *pr->second.second;
        pendingRoot.erase(pr);
        std::span<const uint8_t> out(dump(rec, r, "d")->data);
        const float t0 = regs(rec, pre)->xmm_f(3), t1 = ts::at<float>(std::span<const uint8_t>(dump(rec, pre, "stk")->data), 0x28);
        const Graph::RootPose p = g.RootMotion(in, t0, t1, [&](uint32_t key, float time) { return rt.At(d, key, time); });
        const Quat q = ts::at<Quat>(out, 4);
        const Vec3 t = ts::at<Vec3>(out, 0x14);
        const float et = std::max({std::fabs(p.t.x - t.x), std::fabs(p.t.y - t.y), std::fabs(p.t.z - t.z)});
        const float same = std::max({std::fabs(p.q.x - q.x), std::fabs(p.q.y - q.y), std::fabs(p.q.z - q.z), std::fabs(p.q.w - q.w)});
        const float flip = std::max({std::fabs(p.q.x + q.x), std::fabs(p.q.y + q.y), std::fabs(p.q.z + q.z), std::fabs(p.q.w + q.w)});
        const float eq = std::min(same, flip);
        ++s.root.checked;
        s.rootMaxT = std::max(s.rootMaxT, et), s.rootMaxQ = std::max(s.rootMaxQ, eq);
        if (et > kRootTolT || eq > kRootTolQ) {
          ++s.root.failed;
          if (printed++ < 8)
            std::fprintf(stderr,
                         "  %s frame %llu root delta class %08x t %g..%g (dur %g): port t (%g %g %g) q (%g %g %g %g), "
                         "recorded t (%g %g %g) q (%g %g %g %g)\n",
                         dir.c_str(), (unsigned long long)r.frame, in.cls->hash(), t0, t1, in.duration, p.t.x, p.t.y,
                         p.t.z, p.q.x, p.q.y, p.q.z, p.q.w, t.x, t.y, t.z, q.x, q.y, q.z, q.w);
        }
        continue;
      }
      const ts::Regs* R = regs(rec, r);
      if (r.phase == 0) {
        if (kGraphCalls.count(name) && R->rcx != graph) continue;
        if (name == "anim_varwrite" && R->rcx != graph + 0x70) continue;
        uint64_t a = ret(rec, r);
        if (a >= kSwingLo && a < kSwingHi) {
          // Swing (re)entered: states whose requests are not recorded may have changed the base layer.
          if (swingFrame + 1 < r.frame) bySwing.clear();
          swingFrame = r.frame;
        }
        if (name == "anim_request" || name == "at_anim") {
          uint32_t anim = uint32_t(R->r8);
          std::span<const uint8_t> stk(dump(rec, r, "stk")->data);  // anim_request: rsp+0x28, at_anim: rsp
          float blend = ts::at<float>(stk, name == "at_anim" ? 0x28 : 0);
          ++s.requests;
          auto it = d.classes.find(anim);
          if (it == d.classes.end()) {
            // Not in the hero's animset: its layer is unknown, assume the base layer.
            if (s.missingClass++ < 3)
              std::fprintf(stderr, "  %s frame %llu: class %08x not in the data\n", dir.c_str(),
                           (unsigned long long)r.frame, anim);
            bySwing.erase(0);
            continue;
          }
          bySwing[int(it->second.layer())] = a >= kSwingLo && a < kSwingHi;
          FitFallMode(g, d, it->second);
          newHandle = g.Request(anim, blend);
        } else if (name == "anim_setvar") {
          g.SetVar(uint32_t(R->rdx), R->xmm_f(2));
        } else if (name == "anim_setvari" || name == "at_animvar") {  // 0x28ce990: the graph's tag set (+0x158 via 0x28f3b50), sub-graph fan-out
          g.SetTag(uint32_t(R->rdx), uint32_t(R->r8));
        } else if (name == "anim_varwrite") {
          if (a >= kApiLo && a < kApiHi) {  // direct calls (SetVariable's own write is replayed as anim_setvar)
            uint32_t v = u32(dump(rec, r, "val"));
            uint8_t type = uint8_t(R->r9);
            if (type == 1) g.SetVar(uint32_t(R->r8), fbits(v));
            else if (type == 0) g.SetVarInt(uint32_t(R->r8), int32_t(v));
          }
        } else if (name == "anim_setrate") {
          g.SetRate(R->xmm_f(1), int(uint32_t(R->r8)));
        } else if (name == "anim_restart") {
          g.Restart(int(uint8_t(R->rdx)));
        } else if (name == "anim_iflag") {
          if (uint8_t(R->r8) != 1) continue;
          bool have = newHandle ? g.HandleInstance(newHandle) : g.LayerInstance(0);
          if (have) g.SetInstanceFlag(uint32_t(R->rdx));
        } else if (name == "anim_iflag2") {  // the callers' Handle_Get(graph+0x70, &h, 0): layer 0's newest
          bool have = newHandle ? g.HandleInstance(newHandle) : g.LayerInstance(0);
          if (have) g.PinTag(uint32_t(R->rdx), uint8_t(R->r8) != 0);
        } else if (name == "fn_28f3b50") {
          g.SetTag(uint32_t(R->rdx), uint32_t(R->r8));
        } else if (name == "fn_3257000") {
          if (dump(rec, r, "ent") && dump(rec, r, "ret")) pending[r.seq] = {&r, a};
        } else {
          pending[r.seq] = {&r, a};
        }
        continue;
      }
      auto pit = pending.find(r.seq);
      if (pit == pending.end()) continue;
      const ts::Regs* P = regs(rec, *pit->second.first);
      bool fromSwing = pit->second.second >= kSwingLo && pit->second.second < kSwingHi;
      if (name == "fn_3257000") {
        const ts::CallRecord& pre = *pit->second.first;
        uint64_t caller = pit->second.second;
        pending.erase(pit);
        std::span<const uint8_t> ent(dump(rec, pre, "ent")->data);
        uint32_t cls = ts::at<uint32_t>(ent, 0), iflags = ts::at<uint32_t>(ent, 4);
        uint32_t recDur = ts::at<uint32_t>(ent, 0x400), type = uint32_t(P->r8);
        auto it = d.classes.find(cls);
        const Instance* in = nullptr;
        if (it == d.classes.end() || (iflags & 0x10000000)) {
          // not in the data, or the instance takes the 0x3256d20 path
        } else if (ProbeCaller(caller)) {
          auto saved = g.Tags();
          ApplyTags(g, ent.subspan(kInstanceTags));
          in = &g.Probe(cls);
          for (auto& [k, v] : g.Tags()) g.SetTag(k, 0);
          for (auto& [k, v] : saved) g.SetTag(k, v);
        } else if (const Instance* cur = g.Current(int(it->second.layer())); cur && cur->cls->hash() == cls) {
          in = cur;
        }
        if (!in) {
          ++s.eventUnknown;
          continue;
        }
        auto ev = g.FirstEvent(*in, type);
        uint32_t got = ev ? bits(ev->time) : bits(-1.0f), want = R->xmm_u(0);
        bool approx = in->syncSkipped || in->picked || in->subClass || bits(in->duration) != recDur;
        Count& c = approx ? s.eventApprox : s.event;
        ++c.checked;
        if (got != want) {
          ++c.failed;
          if (!approx && printed++ < 8)
            std::fprintf(stderr, "  %s frame %llu event %08x class %08x (%s, dur %g): port %08x (%g), recorded %08x (%g)\n",
                         dir.c_str(), (unsigned long long)r.frame, type, cls, ProbeCaller(caller) ? "new" : "current",
                         in->duration, got, fbits(got), want, fbits(want));
        }
        continue;
      }
      pending.erase(pit);
      int layer = int(uint32_t(name == "anim_nearend" ? P->r8 : P->rdx));
      auto bs = bySwing.find(layer);
      if (bs == bySwing.end()) {
        ++s.unknown;
        continue;
      }
      uint32_t got, want;
      if (name == "anim_nearend") {
        got = g.NearEnd(P->xmm_f(1), layer);
        want = uint32_t(R->rax & 0xff) != 0;
      } else {
        float v = name == "anim_ltime" ? g.LayerTime(layer)
                  : name == "anim_ldur" ? g.LayerDuration(layer)
                                        : g.LayerPhase(layer);
        got = bits(v);
        want = R->xmm_u(0);
      }
      const Instance* cur = g.Current(layer);
      bool approx = cur && (cur->syncSkipped || cur->picked || cur->subClass || GroupDurationsDiffer(d, *cur->cls));
      bool swing = fromSwing && bs->second;
      Count& c = swing ? (approx ? s.swingApprox : s.swing) : (approx ? s.otherApprox : s.other);
      ++c.checked;
      if (got != want) {
        ++c.failed;
        if (swing && !approx && printed++ < 4)
          std::fprintf(stderr, "  %s frame %llu %s layer %d: port %08x (%g), recorded %08x (%g); class %08x upd %u dur %g\n",
                       dir.c_str(), (unsigned long long)r.frame, name.c_str() + 5, layer, got, fbits(got), want,
                       fbits(want), cur ? cur->cls->hash() : 0, cur ? cur->updates : 0, cur ? cur->duration : 0.0f);
      }
    }
    if (handlers)
      for (auto& [h, type] : kHandlers) {
        auto total = [](const std::map<uint64_t, int>& m) {
          uint64_t n = 0;
          for (auto& [f, k] : m) n += uint64_t(k);
          return n;
        };
        auto matched = [&](const std::map<uint64_t, int>& port, uint64_t lag) {
          uint64_t n = 0;
          for (auto& [f, k] : recEv[type])
            if (auto it = port.find(f - lag); it != port.end()) n += uint64_t(std::min(k, it->second));
          return n;
        };
        std::printf("%s %s: recorded %llu; port all instances %llu (same frame %llu, frame before %llu), weight > 0.5 "
                    "%llu (same frame %llu, frame before %llu)\n",
                    dir.c_str(), h.c_str(), (unsigned long long)total(recEv[type]),
                    (unsigned long long)total(portAll[type]), (unsigned long long)matched(portAll[type], 0),
                    (unsigned long long)matched(portAll[type], 1), (unsigned long long)total(portHalf[type]),
                    (unsigned long long)matched(portHalf[type], 0), (unsigned long long)matched(portHalf[type], 1));
      }
    std::printf("%s (%s): swing %s (approx %s), other %s (approx %s), %llu on unknown layers, %llu requests "
                "(%llu classes not in the data); events %s (approx %s, %llu on unknown instances); root deltas %s "
                "(max |dt| %g m, |dq| %g; %llu without instance and blob dumps)\n",
                dir.c_str(), hero.c_str(), s.swing.str().c_str(), s.swingApprox.str().c_str(), s.other.str().c_str(),
                s.otherApprox.str().c_str(), (unsigned long long)s.unknown, (unsigned long long)s.requests,
                (unsigned long long)s.missingClass, s.event.str().c_str(), s.eventApprox.str().c_str(),
                (unsigned long long)s.eventUnknown, s.root.str().c_str(), s.rootMaxT, s.rootMaxQ,
                (unsigned long long)s.rootUnknown);
    total.root.add(s.root);
    total.rootUnknown += s.rootUnknown;
    total.rootMaxT = std::max(total.rootMaxT, s.rootMaxT), total.rootMaxQ = std::max(total.rootMaxQ, s.rootMaxQ);
    total.swing.add(s.swing);
    total.swingApprox.add(s.swingApprox);
    total.other.add(s.other);
    total.otherApprox.add(s.otherApprox);
    total.event.add(s.event);
    total.eventApprox.add(s.eventApprox);
    total.eventUnknown += s.eventUnknown;
  }
  std::printf("animgraph: swing processor queries %s match (%llu failed); approx %s; other callers %s, approx %s\n",
              total.swing.str().c_str(), (unsigned long long)total.swing.failed, total.swingApprox.str().c_str(),
              total.other.str().c_str(), total.otherApprox.str().c_str());
  std::printf("animgraph: event times %s match (%llu failed); approx %s; %llu on unknown instances\n",
              total.event.str().c_str(), (unsigned long long)total.event.failed, total.eventApprox.str().c_str(),
              (unsigned long long)total.eventUnknown);
  std::printf("animgraph: root deltas of hero classes %s within tolerance (max |dt| %g m, |dq| %g); %llu "
              "without instance and blob dumps\n",
              total.root.str().c_str(), total.rootMaxT, total.rootMaxQ, (unsigned long long)total.rootUnknown);
  return total.swing.failed || total.event.failed || total.root.failed ? 1 : 0;
}
