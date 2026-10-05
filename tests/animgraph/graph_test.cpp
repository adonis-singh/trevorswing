// Hero animation graph runtime (port/animgraph) against recorded graph calls (spec:
// harness/hook/specs/testset/anim.spec). Every recorded call on the hero's graph that changes it (requests,
// variables, rates, Restart, instance flags, tag pins, actor tags, the fall's layer time sets 0x28ce660 and removes
// 0x28cae60) is replayed into the port in call order, the
// port's graph advances at every captured node-clock call (including dt=0), using xmm1 and emit flag 8;
// phase-only command shifts (flags 4 without 1) shift the resident command buffer (Graph::AdvanceRetained), whose
// pose and events are then evaluated as an emitted buffer's. Legacy specs use frame dt. Recorded layer queries
// (LayerTime, LayerDuration, LayerPhase, NearEnd) must return the recorded value bit-exactly.
//
// Requests are recorded only from some callers (the swing processor, the fall and air states), so another
// state's request can change a layer unseen. The verified scope is therefore the swing processor's own queries
// (return address 0x1329f00..0x132f400) while the layer's current instance is one the swing processor requested;
// all other queries on layers with a seen request are reported as "other".
// Queries on an instance whose duration depends on something not ported (a random choice, a nested class) are
// counted apart ("approx").
// Root deltas (RootDelta 0x28cbdd0, anim_root) of hero classes are compared with Graph::RootMotion on the
// dumped instance (class, tags, node blob), 28 bytes bit-exact; the dumped instance's sync window (+0x3d0) is
// compared with the port's live instance of that class on its layer.
// Anim events: the native command executor's outputs against the handler calls of the next frame. The trick
// processor's (at_evon/at_evoff/at_evfall, in its at_check frames) are keyed by type, generation frame (event
// +0x28), class (+0x38) and time (+0x40); the tracker's fme_event dumps only the payload and is compared by count
// per frame.
// The swing processor's joint reads, 64 bytes bit-exact: anim_joint_a / _b (0x2b15dc0 joint, 0x2b15fe0 locator)
// against the pose VM run on the graph's commands of an advance (Graph::Advance with emit), anim_joint_anim
// (0x28da620) against Graph::InstancePose of layer 0's current instance at the recorded time.
// The fall's 0x28cc1a0 lookups (found or not) are compared with Graph::CurrentOf on layers with a seen request. Its
// tag writes to a new 0x28ce180 instance (0x28f3b50 then 0x28d7b40) must target that instance's own tag set and are
// replayed with Graph::SetInstanceTag; the event times 0x3257000 then reads from that instance must match.
// The graph's generator (runtime +0x410) is taken from the first recorded state (anim_advance rng, else anim_emit's
// runtime dump) and checked at every later one; anim_variant's picks give each group entry's history byte the first
// time the port picks it and are checked after. With anim.spec's anim_hero_* hooks the hero graph's inputs come from
// every caller and the caller-filtered hooks at the same entries are ignored.
// Data: data/anim/graph/<hero>.tsag from anim/graph_data.py, the hero's rig and clips from the install in
// ~/Games/MSM2; hero from the session's session.json.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <string>
#include <tuple>

#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/math.h"
#include "msm2/pose.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::animgraph;

namespace {

constexpr uint64_t kApiLo = 0x1328000, kApiHi = 0x1330000;    // spec callers of the swing drivers
constexpr uint64_t kSwingLo = 0x1329f00, kSwingHi = 0x132f400;  // HeroStateSwing processor code

// Actor tags before the session's first recorded write (the tracker's fall mode 0xf32ac4, the jump states'
// index) are not known: the replay starts from AirPose and index one. Classes with a group whose clips differ
// in duration may depend on them or on a random variant, and their queries are counted as approx.
constexpr uint32_t kFallMode = 0xcf48f8a7, kAirPose = 0xc2b934e1, kIndex = 0x6db5aa73, kIndexOne = 0x0434dc07;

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
  Count rejectedRequests;  // 28d0580's missing-class output; keeps the current layer intact
  Count swing, swingApprox, other, otherApprox;
  Count event, eventApprox;  // 0x3257000 first-event times
  // Root delta instances' sync window (+0x3d0): phase, and when it is >= 0 the floats 0x28b9c30 and the states read;
  // approx when the port instance's duration or bound variables differ from the recorded ones.
  Count window, windowApprox;
  Count trick;               // trick handler events, each recorded or port event once
  Count fallMode;            // fall mode events, counted per generation frame
  Count root;                // 0x28cbdd0 root deltas of the hero's motion warp, bit-exact
  Count findLayer;           // 0x28cc1a0 found / not found, on layers with a seen request
  Count instanceTag;         // 0x28f3b50 targets and 0x3257000 times on the retagged 0x28ce180 instance
  uint64_t unknown = 0, requests = 0, missingClass = 0, eventUnknown = 0, rootUnknown = 0, findLayerUnknown = 0;
  uint64_t windowUnknown = 0;  // no single port instance of the class on its layer
  float rootMaxT = 0, rootMaxQ = 0;
  Count jointAnim;  // 0x28da620's 64-byte locator matrix against InstancePose, bit-exact
  // 0x2b15dc0 / 0x2b15fe0 (entity joint, locator) against the pose of the graph's commands (0x28d4b80) of the
  // advance before the latest one, bit-exact
  Count jointEntity;
  Count rng;  // the graph's generator (runtime +0x410) at 0x28d4560 (anim_advance rng) and 0x28d4b80 (anim_emit)
  Count picks;  // clip group variant picks (anim_variant): record, history byte and generator; each pick once
  uint64_t releaseUnknown = 0;  // 0x28cadb0 on a handle no recorded request returned
  uint64_t rngSyncs = 0, rngFirst = 0;
  uint64_t jointUnknown = 0;
  uint64_t advanceCaptured = 0, advanceLegacy = 0, advanceDifferent = 0, advanceRetained = 0;
  uint64_t retainedBeforeRecording = 0;  // flags 4 on the buffer the native emitted before the recording started
};


// The graph's tags replaced by an instance's tag set (instance +0x58: u16 flags, u16 count, at +0xc count x
// {u32 key, u32 value} sorted by key).
constexpr size_t kInstanceTags = 0x58;
constexpr size_t kInstanceGraph = 0x48;  // graph + 0xf8 (AnimInstance_Init 0x28d8ef0's 4th argument)
void ApplyTags(Graph& g, std::span<const uint8_t> set) {
  uint16_t n = ts::at<uint16_t>(set, 2);
  std::map<uint32_t, uint32_t> want;
  for (uint16_t i = 0; i < n; ++i) want[ts::at<uint32_t>(set, 0xc + 8u * i)] = ts::at<uint32_t>(set, 0x10 + 8u * i);
  for (auto& [k, v] : g.Tags())
    if (!want.count(k)) g.SetTag(k, 0);
  for (auto& [k, v] : want) g.SetTag(k, v);
}

// Whether the instance's bound variables hold the values of a recorded node blob.
bool SameBoundVars(const Instance& in, std::span<const uint8_t> blob) {
  const ClassDef& c = *in.cls;
  std::span<const uint8_t> table(c.blob);
  for (uint32_t i = 0; i < c.vars(); ++i) {
    const uint32_t e = c.varOff() + 12 * i;
    const uint8_t flags = table[e + 8];
    if (flags & 0x80) continue;
    const uint16_t target = flags & 1 ? ts::at<uint16_t>(table, ts::at<uint16_t>(table, e + 6) * 4u)
                                      : ts::at<uint16_t>(table, e + 6);
    if (ts::at<uint32_t>(std::span<const uint8_t>(in.blob), target * 4u) != ts::at<uint32_t>(blob, target * 4u))
      return false;
  }
  return true;
}

// The instance a RootDelta call evaluated: a probe of its class (+0) under its tag set (+0x58) and the variable
// values bound into its node blob, so that it resolves the clips the game's did, then the recorded blob and
// duration (+0x400).
Instance RecordedInstance(const std::shared_ptr<const Data>& data, std::span<const uint8_t> ent,
                          std::span<const uint8_t> blob) {
  Graph g(data, std::make_shared<VariantHistory>());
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

// The trick processor's anim event handlers with their payload type (abilities_air_tricks.spec); it receives
// events only in the frames it runs its check (at_check). The tracker's fall mode event handler (fme_event,
// fall_mode_event.spec) receives them in every frame.
const std::map<std::string, uint32_t> kTrickHandlers = {
    {"at_evon", 0x2c38e1a9}, {"at_evoff", 0x52cc806a}, {"at_evfall", 0xf5731f11}};
constexpr uint32_t kFallModeEvent = 0xd7b720c7;
using EventKey = std::tuple<uint32_t, uint64_t, uint32_t, uint32_t>;  // type, generation frame, class, time bits

// 0x3257000 callers that query a new instance (SwingProc_InitAnim and 0x1329a90); other callers query the
// instance their state requested.
bool ProbeCaller(uint64_t a) { return (a >= 0x132b040 && a < 0x132c017) || (a >= 0x1329a90 && a < 0x1329d6c); }

}  // namespace

int main(int, char** argv) {
  ts::set_game_mxcsr();
  std::vector<std::string> dirs;
  for (auto& d : ts::testset(argv[1], argv[2])) dirs.push_back(d);
  std::filesystem::path graphDir = std::filesystem::path(argv[1]) / ".." / "anim" / "graph";
  std::map<std::string, std::shared_ptr<const Data>> data;
  const assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  std::map<std::string, std::unique_ptr<pose::Rig>> rigs;
  std::map<std::string, std::unique_ptr<Clips>> clips;
  for (const char* hero : {"miles", "peter"}) {
    rigs.emplace(hero, std::make_unique<pose::Rig>(archives.Extract(HeroModel(hero))));
    const std::vector<std::string> stack = Animsets(archives, hero);
    clips.emplace(hero, std::make_unique<Clips>(archives, stack, *rigs.at(hero)));
    data[hero] = Data::Load((graphDir / (std::string(hero) + ".tsag")).string());
  }

  const std::set<std::string> kGraphCalls = {"anim_request", "anim_setvar", "anim_setvari", "anim_setrate",
                                             "anim_restart", "anim_ltime",  "anim_ldur",    "anim_lphase",
                                             "anim_nearend", "at_anim",     "at_animvar",   "fn_28ce660",
                                             "fn_28cae60",   "fn_28cc1a0",  "fn_28ce180",  "anim_setvarint",
                                             "anim_release"};
  const std::set<std::string> kUsed = {"anim_request", "anim_setvar",  "anim_setvari", "anim_varwrite",
                                       "anim_setrate", "anim_restart", "anim_iflag",   "anim_iflag2",  "anim_ltime",
                                       "anim_ldur",    "anim_lphase",  "anim_nearend",
                                       "fn_3257000",   "anim_root",    "at_anim",      "at_evon",
                                       "at_evoff",     "at_evfall",    "fme_event",    "anim_advance", "at_animvar",  "at_check",
                                       "anim_joint_a", "anim_joint_b", "anim_joint_anim", "fn_28ce660", "fn_28cae60",
                                       "fn_28cc1a0",   "fn_28ce180",   "fn_28f3b50",   "fn_28d7b40", "anim_emit",
                                       "bc_update", "anim_setvarint", "anim_release", "anim_variant",
                                       "anim_hero_setvar", "anim_hero_tag", "anim_hero_varint", "anim_hero_rate",
                                       "anim_hero_restart", "anim_hero_layertime", "anim_hero_release",
                                       "anim_hero_releasecls", "anim_hero_varwrite", "anim_hero_iflag", "anim_hero_pin"};
  // anim.spec's anim_hero_* hooks record the hero graph's inputs from every caller; with them the caller-filtered
  // hooks at the same entries only duplicate calls.
  const std::map<uint64_t, std::string> kComplete = {
      {0x28cebc0, "anim_setvar"},   {0x28ce990, "anim_setvari"},  {0x28ceaf0, "anim_setvarint"},
      {0x28ce590, "anim_setrate"},  {0x28cb150, "anim_restart"},  {0x28ce660, "fn_28ce660"},
      {0x28cadb0, "anim_release"},  {0x28cae60, "fn_28cae60"},    {0x28d4340, "anim_varwrite"},
      {0x28db0d0, "anim_iflag"},    {0x28daca0, "anim_iflag2"}};
  Stats total;
  for (auto& dir : dirs) {
    if (!std::filesystem::exists(dir + "/rec.bin")) continue;
    // Retain all aliases of the native setters while skipping unrelated hook payloads.
    const ts::Recording metadata = ts::Recording::load(dir, {"__metadata_only__"});
    auto keep = kUsed;
    for (const auto& [id, hook] : metadata.hooks)
      if (hook.rva == 0x28cebc0 || hook.rva == 0x28ce990 || hook.rva == 0x28ce590 || hook.rva == 0x28cb150)
        keep.insert(hook.name);
    ts::Recording rec = ts::Recording::load(dir, keep);
    if (!rec.hook_by_name("anim_request") || !rec.hook_by_name("anim_ltime")) continue;
    std::string hero = SessionHero(dir);
    const Data& d = *data[hero];
    const pose::Rig& rig = *rigs.at(hero);
    const Clips& heroClips = *clips.at(hero);
    std::map<uint64_t, std::pair<Instance, const ts::CallRecord*>> pendingRoot;  // seq -> (recorded instance, pre)
    std::map<uint64_t, float> dt;
    std::map<uint64_t, uint32_t> requestResults;
    for (const auto& r : rec.records)
      if (r.phase == 1 && rec.hooks.at(r.hook).name == "anim_request")
        if (const auto* out = dump(rec, r, "out"); out && out->data.size() == 4)
          requestResults[r.seq] = u32(out);
    for (auto& f : rec.frames)
      if (f.dt.size() == 8) dt[f.index] = float(f.dt_f64());
    // The game clock 0xc10e6e0 each frame (bc_update): the hero actor's time (0x28a5340, unscaled), which the
    // requests and the binding refresh blend by.
    std::map<uint64_t, double> clock;
    for (const auto& r : rec.records)
      if (r.phase == 0 && rec.hooks.at(r.hook).name == "bc_update")
        if (const ts::Dump* c = dump(rec, r, "clock"); c && !clock.count(r.frame))
          clock[r.frame] = ts::at<double>(std::span<const uint8_t>(c->data), 0);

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
    // Each hero advance's 0x28d4b80 call with its runtime dump (anim_emit pre, same thread, before the thread's next
    // advance), by the advance's record index.
    std::map<size_t, const ts::Dump*> emitRuntime;
    {
      std::map<uint32_t, size_t> lastAdvance;
      for (size_t i = 0; i < rec.records.size(); ++i) {
        const ts::CallRecord& r = rec.records[i];
        if (r.phase != 0) continue;
        const std::string& n = rec.hooks.at(r.hook).name;
        if (n == "anim_advance" && regs(rec, r) && regs(rec, r)->rcx == graph + 0x70) lastAdvance[r.tid] = i;
        if (n == "anim_emit" && regs(rec, r) && regs(rec, r)->rcx == graph + 0x70 && lastAdvance.count(r.tid))
          if (const ts::Dump* d = dump(rec, r, "runtime")) emitRuntime.emplace(lastAdvance[r.tid], d);
      }
    }

    auto history = std::make_shared<VariantHistory>();
    Graph g(data[hero], history);
    bool rngKnown = false;
    g.SetTag(kFallMode, kAirPose);
    g.SetTag(kIndex, kIndexOne);
    std::map<int, bool> bySwing;  // layer -> its last seen request came from the swing processor
    uint64_t frame = 0, swingFrame = 0;  // swingFrame: last frame with a swing processor call
    uint32_t newHandle = 0;  // the request made earlier in this frame (target of the next instance flags)
    std::map<uint64_t, std::pair<const ts::CallRecord*, uint64_t>> pending;  // seq -> (pre record, return rva)
    // Anim events (with the anim_advance marker only): emitted commands run through2938e10, against the
    // handler calls of the next frame. The recording does not capture the initial native scratch contents.
    std::multiset<EventKey> recTrick, portTrick;
    std::map<uint64_t, int> recFme, portFme;  // generation frame -> count
    std::set<uint64_t> trickFrames;            // frames the trick processor checks (receives events)
    std::vector<uint8_t> eventScratch(1u << 20);  // owned initial workspace; retained unchanged between calls
    // The entity's pose (entity+0xd8) is the one of the advance before the latest; nextPose the latest.
    std::optional<pose::Pose> nextPose, prevPose;
    std::vector<uint64_t> jointFailFrames;
    // The newest 0x28ce180 instance and, once 0x28d7b40 re-evaluated it after a tag write, its engine address.
    const Instance* probe = nullptr;
    uint64_t probeAddr = 0;
    std::tuple<uint64_t, uint32_t, uint32_t> tagWrite{};  // 0x28f3b50: set, key, value
    std::map<uint64_t, uint32_t> findLayer;  // 0x28cc1a0 pre seq -> class
    std::map<uint64_t, uint32_t> probeEvent; // 0x3257000 on the retagged instance: pre seq -> payload type
    Stats s;
    int printed = 0;
    // The graph's resident command buffer (graph +0x408): rebuilt by an emitting advance (flags 1|8), shifted in
    // place by a retained one (flags 4, 0x28d463b..0x28d4826). Null until the replay's first emitting advance.
    std::unique_ptr<pose::Commands> resident;
    auto evaluate = [&](uint64_t f, const pose::Commands& cmds) {
      if (cmds.Nodes() == 0) return;  // 0x28b3fc0 runs no evaluation job on an empty buffer: the entity keeps its pose
      pose::Matrix identity{};
      for (int i = 0; i < 4; ++i) identity.m[i][i] = 1.0f;
      prevPose = std::move(nextPose);
      nextPose = pose::Run(cmds, rig, identity);
      for (const auto& e : pose::Events(cmds, rig, eventScratch)) {
        uint32_t payloadType;
        std::memcpy(&payloadType, reinterpret_cast<const uint8_t*>(e.payload & ~uint64_t(1)) + 4, 4);
        if (payloadType == kFallModeEvent) ++portFme[f];
        for (auto& [h, type] : kTrickHandlers)
          if (payloadType == type) portTrick.insert({type, f, e.metadata[2], bits(e.time)});
      }
    };
    // The recorded generator at 0x28d4b80's entry: checked once the port's is known, else adopted.
    auto generatorIs = [&](const uint8_t* state, uint64_t f) {
      std::array<uint32_t, 4> want;
      std::memcpy(want.data(), state, 16);
      if (rngKnown) {
        ++s.rng.checked;
        if (want != g.Rng()) {
          ++s.rng.failed;
          if (printed++ < 8)
            std::fprintf(stderr, "  %s frame %llu generator: port %08x %08x %08x %08x, recorded %08x %08x %08x %08x\n",
                         dir.c_str(), (unsigned long long)f, g.Rng()[0], g.Rng()[1], g.Rng()[2], g.Rng()[3], want[0],
                         want[1], want[2], want[3]);
        }
      }
      if (!rngKnown || want != g.Rng()) {
        if (!rngKnown) s.rngFirst = f;
        g.Rng() = want;
        ++s.rngSyncs;
      }
      rngKnown = true;
    };
    // anim_emit's runtime dump (0x28d4b80's entry, after the binding refresh and 0x28d5050).
    auto generator = [&](size_t index, uint64_t f) {
      if (const auto e = emitRuntime.find(index); e != emitRuntime.end()) generatorIs(e->second->data.data() + 0x410, f);
    };
    // anim_variant: each recorded 0x28f7d90 with the hero generator, in record order: the port's picks take them
    // frame by frame. A history byte the replay has not seen yet is taken from the recording, later ones compared.
    struct RecordedPick {
      uint64_t frame;
      uint8_t flags, noCommit;
      uint32_t count, last;
      uint16_t sum;
      std::array<uint32_t, 4> rng;
    };
    std::vector<RecordedPick> recordedPicks;
    for (const auto& r : rec.records)
      if (r.phase == 0 && rec.hooks.at(r.hook).name == "anim_variant") {
        const ts::Regs* R = regs(rec, r);
        std::span<const uint8_t> stk(dump(rec, r, "stk")->data);
        RecordedPick p{r.frame, uint8_t(R->rcx), ts::at<uint8_t>(stk, 0x18), uint32_t(R->r9), ts::at<uint32_t>(stk, 8),
                       ts::at<uint16_t>(stk, 0), {}};
        std::memcpy(p.rng.data(), dump(rec, r, "rng")->data.data(), 16);
        recordedPicks.push_back(p);
      }
    size_t nextPick = 0;
    std::set<uint64_t> historyKnown;
    auto pickFailed = [&](const char* what, uint32_t group, uint32_t entry) {
      ++s.picks.failed;
      if (printed++ < 8)
        std::fprintf(stderr, "  %s frame %llu variant pick %08x entry %u: %s\n", dir.c_str(), (unsigned long long)frame,
                     group, entry, what);
    };
    history->observe = [&](uint32_t group, uint32_t entry, const GroupEntry& e, uint8_t& last, const uint32_t* rng,
                           bool noCommit) {
      if (recordedPicks.empty() || rng != g.Rng().data()) return;  // a set without anim_variant; a probe's copy
      while (nextPick < recordedPicks.size() && recordedPicks[nextPick].frame < frame) {
        ++s.picks.checked;
        pickFailed("recorded pick the port did not make", 0, 0);
        ++nextPick;
      }
      ++s.picks.checked;
      if (nextPick == recordedPicks.size() || recordedPicks[nextPick].frame != frame) {
        pickFailed("port pick not in the recording", group, entry);
        return;
      }
      const RecordedPick& p = recordedPicks[nextPick++];
      if (p.flags != e.flags || p.count != e.variants.size() || p.sum != e.weightSum || bool(p.noCommit) != noCommit) {
        pickFailed("record differs", group, entry);
        return;
      }
      if (!std::equal(p.rng.begin(), p.rng.end(), rng)) pickFailed("generator differs", group, entry);
      const uint64_t key = uint64_t(group) << 32 | entry;
      if (historyKnown.insert(key).second) last = uint8_t(p.last);
      else if (last != p.last) pickFailed("history byte differs", group, entry);
    };
    auto advance = [&](uint64_t f, bool emitPose, size_t index) {
      probe = nullptr, probeAddr = 0;
      auto it = dt.find(f);
      if (it == dt.end()) {
        std::fprintf(stderr, "%s: frame %llu has no dt\n", dir.c_str(), (unsigned long long)f);
        std::exit(1);
      }
      if (index != ~size_t(0))
        if (const ts::Dump* d = dump(rec, rec.records[index], "rng")) generatorIs(d->data.data(), f);  // 0x28d4560 entry
      g.AdvanceBlends(it->second);
      generator(index, f);
      if (!emitPose) {
        g.AdvanceClocks(it->second, nullptr);
        return;
      }
      auto cmds = std::make_unique<pose::Commands>(0x4000, 0x32, 0);
      const Graph::Emit emit{*cmds, heroClips};
      g.AdvanceClocks(it->second, &emit);
      cmds->Finish();
      evaluate(f, *cmds);
      resident = std::move(cmds);
    };
    // 0x28d4560 flags 4 without 1 (0x28cb1f0's 0x3c): phases and the resident buffer's subtrees shift by dt * rate,
    // then 0x28d38b0 finishes it and 0x28cb1f0 runs its events (0x10, 0x2938e10) and pose (0x20, 0x28b3fc0).
    auto advanceRetained = [&](uint64_t f, float step) {
      probe = nullptr, probeAddr = 0;
      if (!resident) {
        // The native buffer was emitted before the recording started: its subtrees, pose and events are unknown.
        pose::Commands none(0x4000, 0x32, 0);
        g.AdvanceRetained(step, none);
        prevPose = std::move(nextPose);
        nextPose.reset();
        ++s.retainedBeforeRecording;
        return;
      }
      g.AdvanceRetained(step, *resident);
      resident->Finish();
      evaluate(f, *resident);
    };
    // With the anim_advance marker the graph advances where the game's does (0x28d4560 on the hero graph), after
    // the frame's state OnEnter calls; older recordings advance at the start of each frame.
    const bool marked = rec.hook_by_name("anim_advance") != nullptr;
    const bool advanceHasRegs = marked && std::any_of(rec.hook_by_name("anim_advance")->dumps.begin(),
        rec.hook_by_name("anim_advance")->dumps.end(), [](const ts::DumpDef& def) {
          return def.phase == 0 && def.kind == 1;
        });
    uint64_t advanced = 0;  // last frame the marker advanced
    const bool complete = rec.hook_by_name("anim_hero_tag") != nullptr;
    std::map<uint32_t, uint32_t> portHandle;  // the native request's handle -> the port's
    for (const ts::CallRecord& r : rec.records) {
      // State specs name the same graph setters differently (e.g. AirDodge ad_rate).
      // Dispatch by native entry so captured predecessor-state writes are not lost.
      const auto& hook = rec.hooks.at(r.hook);
      std::string name = hook.name;
      if (const auto c = kComplete.find(hook.rva); complete && c != kComplete.end()) {
        if (!name.starts_with("anim_hero_")) continue;
        name = c->second;
      } else {
        switch (hook.rva) {
          case 0x28cebc0: name = "anim_setvar"; break;
          case 0x28ce990: name = "anim_setvari"; break;
          case 0x28ce590: name = "anim_setrate"; break;
          case 0x28cb150: name = "anim_restart"; break;
        }
      }
      if (!kUsed.count(name)) continue;
      if (r.frame != frame) {
        if (frame != 0 && !marked)
          for (uint64_t f = frame + 1; f <= r.frame; ++f) advance(f, true, ~size_t(0));
        frame = r.frame;
        newHandle = 0;
        if (const auto c = clock.find(frame); c != clock.end()) g.SetTime(c->second);
      }
      if (name == "anim_advance") {
        if (dump(rec, r, "g")->addr == graph + 0x70 && (advanceHasRegs || advanced != r.frame)) {
          bool emitPose = true;
          if (advanceHasRegs) {
            const auto* input = dump(rec, r, "regs");
            if (!input || input->data.size() != sizeof(ts::Regs)) {
              std::fprintf(stderr, "%s: frame %llu missing native advance registers\n", dir.c_str(),
                           (unsigned long long)r.frame);
              return 1;
            }
            ts::Regs native;
            std::memcpy(&native, input->data.data(), sizeof native);
            if (native.rcx != graph + 0x70) {
              std::fprintf(stderr, "%s: frame %llu advance register/dump object differs\n", dir.c_str(),
                           (unsigned long long)r.frame);
              return 1;
            }
            const float step = native.xmm_f(1);  //28d4560: xmm1 saved in xmm6 before child updates.
            auto prior = dt.find(r.frame);
            s.advanceDifferent += prior == dt.end() || bits(prior->second) != bits(step);
            ++s.advanceCaptured;
            // 28d4560 flags 1 clocks the nodes (blends with 1 or 2); flags 8 builds a fresh pose tree. Native
            // AirDodge uses a dt>0 clock before its writes, then a dt=0 pose clock. Neither may be dropped. Flags 4
            // without 1 shift the resident tree.
            const uint16_t flags = uint16_t(native.r8);
            if ((flags & 7) == 4) {
              ++s.advanceRetained;
              advanceRetained(r.frame, step);
              continue;
            }
            if (!(flags & 1) || (flags & 4)) {
              std::fprintf(stderr, "%s: frame %llu graph advance flags %#x not ported\n", dir.c_str(),
                           (unsigned long long)r.frame, flags);
              return 1;
            }
            emitPose = flags & 8;
            dt[r.frame] = step;
          } else {
            ++s.advanceLegacy;
          }
          advance(r.frame, emitPose, size_t(&r - rec.records.data()));
          advanced = r.frame;
        }
        continue;
      }
      if (name == "anim_emit" || name == "bc_update") continue;
      if (name == "at_check") {
        if (r.phase == 0) trickFrames.insert(r.frame);
        continue;
      }
      if (name == "fme_event") {
        if (r.phase == 0) ++recFme[r.frame - 1];
        continue;
      }
      if (auto hd = kTrickHandlers.find(name); hd != kTrickHandlers.end()) {
        if (r.phase == 0) {
          std::span<const uint8_t> ev(dump(rec, r, "ev")->data);
          const uint32_t cls = ts::at<uint32_t>(ev, 0x38);
          if (cls != 0)  // class 0, time -1: the processor's direct calls
            recTrick.insert({hd->second, ts::at<uint32_t>(ev, 0x28), cls, ts::at<uint32_t>(ev, 0x40)});
        }
        continue;
      }
      if (name == "anim_root") {
        // The instance is probed from its dump (class +0, tag set +0x58) for its clips, then takes the recorded
        // node blob (bound variables, blend state) and duration (+0x400). Warps of pedestrians and enemies run on
        // their own graphs, some with classes of the hero's names (Move); recordings without the blob dump are not
        // compared.
        if (r.phase == 0) {
          const ts::Dump* e = dump(rec, r, "ent");
          if (!e) {
            ++s.rootUnknown;
            continue;
          }
          std::span<const uint8_t> ent(e->data);
          const uint32_t cls = ts::at<uint32_t>(ent, 0);
          if (ts::at<uint64_t>(ent, kInstanceGraph) != graph + 0xf8) continue;
          if (!d.classes.count(cls) || !d.classes.at(cls).nodes()) continue;
          const ts::Dump* bl = dump(rec, r, "blob");
          if (!bl) {
            ++s.rootUnknown;
            continue;
          }
          const Instance* live = nullptr;
          int same = 0;
          for (const Instance* x : g.Layer(int(d.classes.at(cls).layer())))
            if (x->cls->hash() == cls) live = x, ++same;
          if (same != 1) {
            ++s.windowUnknown;
          } else {
            const SyncRecord rw = ts::at<SyncRecord>(ent, 0x3d0);
            const bool approx = live->picked || live->subClass ||
                                bits(live->duration) != ts::at<uint32_t>(ent, 0x400) ||
                                !SameBoundVars(*live, bl->data);
            Count& w = approx ? s.windowApprox : s.window;
            ++w.checked;
            if (rw.phase < 0 ? !(live->window.phase < 0) : std::memcmp(&rw, &live->window, 16) != 0) {
              ++w.failed;
              if (!approx && w.failed <= 8)
                std::fprintf(stderr,
                             "  %s frame %llu window class %08x: port %g %g %g %g %u %u (update %u), recorded %g %g "
                             "%g %g %u %u (update %u)\n",
                             dir.c_str(), (unsigned long long)r.frame, cls, live->window.phase, live->window.lo,
                             live->window.hi, live->window.frac, live->window.i, live->window.j, live->updates,
                             rw.phase, rw.lo, rw.hi, rw.frac, rw.i, rw.j, ts::at<uint32_t>(ent, 0x3e4));
            }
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
        const Graph::RootPose p = g.RootMotion(in, t0, t1, heroClips);
        const Quat q = ts::at<Quat>(out, 4);
        const Vec3 t = ts::at<Vec3>(out, 0x14);
        const float et = std::max({std::fabs(p.t.x - t.x), std::fabs(p.t.y - t.y), std::fabs(p.t.z - t.z)});
        const float eq = std::max({std::fabs(p.q.x - q.x), std::fabs(p.q.y - q.y), std::fabs(p.q.z - q.z), std::fabs(p.q.w - q.w)});
        ++s.root.checked;
        s.rootMaxT = std::max(s.rootMaxT, et), s.rootMaxQ = std::max(s.rootMaxQ, eq);
        if (std::memcmp(&p.q, out.data() + 4, 16) != 0 || std::memcmp(&p.t, out.data() + 0x14, 12) != 0) {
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
            if (const auto out = requestResults.find(r.seq);
                out != requestResults.end() && out->second == kMissingClassHandle) {
              ++s.rejectedRequests.checked;
              s.rejectedRequests.failed += g.Request(anim, blend) != out->second;
              // The native rejected before slot/blend writes; do not invalidate the known base layer.
              continue;
            }
            // Not in the hero's animset: its layer is unknown, assume the base layer.
            if (s.missingClass++ < 3)
              std::fprintf(stderr, "  %s frame %llu: class %08x not in the data\n", dir.c_str(),
                           (unsigned long long)r.frame, anim);
            bySwing.erase(0);
            continue;
          }
          bySwing[int(it->second.layer())] = a >= kSwingLo && a < kSwingHi;
          newHandle = g.Request(anim, blend);
          if (const auto out = requestResults.find(r.seq); out != requestResults.end()) portHandle[out->second] = newHandle;
        } else if (name == "anim_setvar") {
          g.SetVar(uint32_t(R->rdx), R->xmm_f(2));
        } else if (name == "anim_setvari" || name == "at_animvar") {  // 0x28ce990: the graph's tag set (+0x158 via 0x28f3b50), sub-graph fan-out
          g.SetTag(uint32_t(R->rdx), uint32_t(R->r8));
        } else if (name == "anim_varwrite") {
          // Direct calls: SetVariable's and SetVariableInt's own writes (returning to 0x28cec1b, 0x28ceb41) are
          // replayed as those calls; the caller-filtered hook keeps only the drivers' range.
          if (complete ? a != 0x28cec1b && a != 0x28ceb41 : a >= kApiLo && a < kApiHi) {
            uint32_t v = u32(dump(rec, r, "val"));
            uint8_t type = uint8_t(R->r9);
            if (type == 1) g.SetVar(uint32_t(R->r8), fbits(v));
            else if (type == 0) g.SetVarInt(uint32_t(R->r8), int32_t(v));
            else if (complete) {
              std::fprintf(stderr, "%s: frame %llu variable %08x of type %u (8 bytes) not ported\n", dir.c_str(),
                           (unsigned long long)r.frame, uint32_t(R->r8), type);
              return 1;
            }
          }
        } else if (name == "anim_setvarint") {
          g.SetVarInt(uint32_t(R->rdx), int32_t(uint32_t(R->r8)));
        } else if (name == "anim_release") {
          if (const auto h = portHandle.find(uint32_t(R->rdx)); h != portHandle.end()) g.Release(h->second);
          else ++s.releaseUnknown;
        } else if (name == "anim_setrate") {
          g.SetRate(R->xmm_f(1), int(uint32_t(R->r8)));
        } else if (name == "anim_restart") {
          g.Restart(int(uint8_t(R->rdx)));
        } else if (name == "anim_iflag") {
          bool have = newHandle ? g.HandleInstance(newHandle) : g.LayerInstance(0);
          if (have) g.SetInstanceFlag(uint32_t(R->rdx), uint8_t(R->r8) != 0);
        } else if (name == "anim_iflag2") {  // the callers' Handle_Get(graph+0x70, &h, 0): layer 0's newest
          bool have = newHandle ? g.HandleInstance(newHandle) : g.LayerInstance(0);
          if (have) g.PinTag(uint32_t(R->rdx), uint8_t(R->r8) != 0);
        } else if (name == "fn_28ce660") {
          g.SetLayerTime(int(uint32_t(R->r8)), R->xmm_f(1));
        } else if (name == "fn_28cae60") {
          g.Remove(uint32_t(R->rdx));
        } else if (name == "fn_28cc1a0") {
          findLayer[r.seq] = uint32_t(R->rdx);
        } else if (name == "fn_28ce180") {
          probe = d.classes.count(uint32_t(R->r8)) ? &g.Probe(uint32_t(R->r8)) : nullptr;
          probeAddr = 0;
        } else if (name == "fn_28f3b50") {
          tagWrite = {R->rcx, uint32_t(R->rdx), uint32_t(R->r8)};
        } else if (name == "fn_28d7b40") {
          // The fall's write to a new instance's tag set: the probe's own copy, after its 0x470 bytes and its blob.
          const auto [set, key, value] = tagWrite;
          tagWrite = {};
          probeAddr = R->rcx;
          ++s.instanceTag.checked;
          if (!probe || set != probeAddr + 0x470 + probe->blob.size()) {
            ++s.instanceTag.failed;
            if (printed++ < 8)
              std::fprintf(stderr, "  %s frame %llu tag %08x = %08x on %llx, instance %llx, %s\n", dir.c_str(),
                           (unsigned long long)r.frame, key, value, (unsigned long long)set,
                           (unsigned long long)probeAddr, probe ? "probe" : "no probe");
            probeAddr = 0;
            continue;
          }
          g.SetInstanceTag(*probe, key, value);
        } else if (name == "fn_3257000") {
          if (probe && probeAddr && R->rdx == probeAddr) probeEvent[r.seq] = uint32_t(R->r8);
          else if (dump(rec, r, "ent") && dump(rec, r, "ret")) pending[r.seq] = {&r, a};
        } else {
          pending[r.seq] = {&r, a};
        }
        continue;
      }
      if (auto fl = findLayer.find(r.seq); fl != findLayer.end()) {
        const uint32_t cls = fl->second;
        findLayer.erase(fl);
        auto it = d.classes.find(cls);
        if (it == d.classes.end() || !bySwing.count(int(it->second.layer()))) {
          ++s.findLayerUnknown;
          continue;
        }
        const Instance* in = g.CurrentOf(cls);
        ++s.findLayer.checked;
        if ((in != nullptr) != (R->rax != 0)) {
          ++s.findLayer.failed;
          if (printed++ < 8)
            std::fprintf(stderr, "  %s frame %llu current of class %08x: port %s, recorded %s\n", dir.c_str(),
                         (unsigned long long)r.frame, cls, in ? "found" : "none", R->rax ? "found" : "none");
        }
        continue;
      }
      if (auto pe = probeEvent.find(r.seq); pe != probeEvent.end()) {
        const uint32_t type = pe->second;
        probeEvent.erase(pe);
        const auto ev = g.InstanceEvents(*probe, type, heroClips, rig, eventScratch, 1);
        const uint32_t got = ev.empty() ? bits(-1.0f) : bits(ev.front().time), want = R->xmm_u(0);
        ++s.instanceTag.checked;
        if (got != want) {
          ++s.instanceTag.failed;
          if (printed++ < 8)
            std::fprintf(stderr, "  %s frame %llu retagged class %08x event %08x: port %08x (%g), recorded %08x (%g)\n",
                         dir.c_str(), (unsigned long long)r.frame, probe->cls->hash(), type, got, fbits(got), want,
                         fbits(want));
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
        const auto ev = g.InstanceEvents(*in, type, heroClips, rig, eventScratch, 1);
        uint32_t got = ev.empty() ? bits(-1.0f) : bits(ev.front().time), want = R->xmm_u(0);
        bool approx = in->picked || in->subClass || bits(in->duration) != recDur;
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
      if (name.starts_with("anim_joint")) {
        const ts::CallRecord& pre = *pit->second.first;
        pending.erase(pit);
        auto bs = bySwing.find(0);
        if (!fromSwing || bs == bySwing.end() || !bs->second || !g.Current(0)) continue;
        const uint32_t hash = name == "anim_joint_anim"
                                  ? ts::at<uint32_t>(std::span<const uint8_t>(dump(rec, pre, "stk")->data), 0)
                                  : uint32_t(P->r8);
        const std::span<const uint8_t> want(dump(rec, r, "m")->data);
        auto check = [&](const Mat4& got, Count& c, const char* what) {
          ++c.checked;
          if (!std::memcmp(&got, want.data(), 64)) return;
          ++c.failed;
          const float* gf = &got.r[0].x;
          int worst = 0;
          float diff = 0;
          for (int i = 0; i < 16; ++i)
            if (std::fabs(gf[i] - ts::at<float>(want, 4u * i)) >= diff)
              worst = i, diff = std::fabs(gf[i] - ts::at<float>(want, 4u * i));
          if (printed++ < 8)
            std::fprintf(stderr, "  %s frame %llu %s %08x (%s) class %08x: element %d port %a recorded %a\n", dir.c_str(),
                         (unsigned long long)r.frame, name.c_str(), hash, what, g.Current(0)->cls->hash(), worst,
                         gf[worst], ts::at<float>(want, 4u * worst));
        };
        if (name == "anim_joint_anim") {
          check(g.InstancePose(*g.Current(0), P->xmm_f(3), heroClips, rig).Locator(rig, hash), s.jointAnim, "instance");
        } else if (prevPose) {
          const uint64_t failed = s.jointEntity.failed;
          check(name == "anim_joint_a" ? prevPose->Joint(hash) : prevPose->Locator(rig, hash), s.jointEntity, "entity");
          if (s.jointEntity.failed != failed) jointFailFrames.push_back(r.frame);
        } else {
          ++s.jointUnknown;  // no evaluated pose before the latest advance in this replay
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
      bool approx = cur && (cur->picked || cur->subClass || GroupDurationsDiffer(d, *cur->cls));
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
    for (; nextPick < recordedPicks.size(); ++nextPick) {
      ++s.picks.checked;
      pickFailed("recorded pick the port did not make", 0, 0);
    }
    if (marked && rec.hook_by_name("at_evon") && rec.hook_by_name("at_check")) {
      std::multiset<EventKey> port;
      for (const EventKey& k : portTrick)
        if (trickFrames.count(std::get<1>(k) + 1)) port.insert(k);
      std::vector<EventKey> recOnly, portOnly;
      std::set_difference(recTrick.begin(), recTrick.end(), port.begin(), port.end(), std::back_inserter(recOnly));
      std::set_difference(port.begin(), port.end(), recTrick.begin(), recTrick.end(), std::back_inserter(portOnly));
      s.trick.checked += recTrick.size() + portOnly.size();
      s.trick.failed += recOnly.size() + portOnly.size();
      for (auto* v : {&recOnly, &portOnly})
        for (size_t i = 0; i < v->size() && i < 4; ++i) {
          auto [type, f, cls, t] = (*v)[i];
          std::fprintf(stderr, "  %s event %08x generated frame %llu class %08x time %g: %s only\n", dir.c_str(), type,
                       (unsigned long long)f, cls, fbits(t), v == &recOnly ? "recorded" : "port");
        }
    }
    if (marked && rec.hook_by_name("fme_event")) {
      std::set<uint64_t> frames;
      for (auto& [f, n] : recFme) frames.insert(f);
      for (auto& [f, n] : portFme) frames.insert(f);
      for (uint64_t f : frames) {
        const int a = recFme[f], b = portFme[f];
        s.fallMode.checked += uint64_t(std::max(a, b));
        s.fallMode.failed += uint64_t(std::abs(a - b));
        if (a != b && printed++ < 8)
          std::fprintf(stderr, "  %s fall mode events generated frame %llu: port %d, recorded %d\n", dir.c_str(),
                       (unsigned long long)f, b, a);
      }
    }
    std::printf("%s (%s): swing %s (approx %s), other %s (approx %s), %llu on unknown layers, %llu requests "
                "(%llu classes not in the data); events %s (approx %s, %llu on unknown instances); delivered trick "
                "events %s, fall mode events %s; root deltas %s (max |dt| %g m, |dq| %g; %llu without instance and "
                "blob dumps)\n",
                dir.c_str(), hero.c_str(), s.swing.str().c_str(), s.swingApprox.str().c_str(), s.other.str().c_str(),
                s.otherApprox.str().c_str(), (unsigned long long)s.unknown, (unsigned long long)s.requests,
                (unsigned long long)s.missingClass, s.event.str().c_str(), s.eventApprox.str().c_str(),
                (unsigned long long)s.eventUnknown, s.trick.str().c_str(), s.fallMode.str().c_str(),
                s.root.str().c_str(), s.rootMaxT, s.rootMaxQ,
                (unsigned long long)s.rootUnknown);
    if (!jointFailFrames.empty()) {
      std::string ranges;
      for (size_t i = 0; i < jointFailFrames.size();) {
        size_t j = i;
        while (j + 1 < jointFailFrames.size() && jointFailFrames[j + 1] <= jointFailFrames[j] + 1) ++j;
        ranges += " " + std::to_string(jointFailFrames[i]) + "-" + std::to_string(jointFailFrames[j]);
        i = j + 1;
      }
      std::printf("%s: entity joints %s, failing frames%s\n", dir.c_str(), s.jointEntity.str().c_str(), ranges.c_str());
    }
    std::printf("%s: graph generator at emission %s (%llu syncs, first at frame %llu); variant picks %s; %llu "
                "releases of unknown handles%s\n", dir.c_str(), s.rng.str().c_str(), (unsigned long long)s.rngSyncs,
                (unsigned long long)s.rngFirst, s.picks.str().c_str(), (unsigned long long)s.releaseUnknown,
                complete ? "; inputs from every caller" : "");
    std::printf("%s: current of class %s (%llu on unknown layers); retagged instance %s\n", dir.c_str(),
                s.findLayer.str().c_str(), (unsigned long long)s.findLayerUnknown, s.instanceTag.str().c_str());
    total.findLayer.add(s.findLayer);
    total.findLayerUnknown += s.findLayerUnknown;
    total.instanceTag.add(s.instanceTag);
    total.root.add(s.root);
    total.rootUnknown += s.rootUnknown;
    total.rootMaxT = std::max(total.rootMaxT, s.rootMaxT), total.rootMaxQ = std::max(total.rootMaxQ, s.rootMaxQ);
    total.swing.add(s.swing);
    total.rejectedRequests.add(s.rejectedRequests);
    total.swingApprox.add(s.swingApprox);
    total.other.add(s.other);
    total.otherApprox.add(s.otherApprox);
    total.event.add(s.event);
    total.eventApprox.add(s.eventApprox);
    total.eventUnknown += s.eventUnknown;
    total.window.add(s.window);
    total.windowApprox.add(s.windowApprox);
    total.windowUnknown += s.windowUnknown;
    total.trick.add(s.trick);
    total.fallMode.add(s.fallMode);
    total.jointAnim.add(s.jointAnim);
    total.jointEntity.add(s.jointEntity);
    total.jointUnknown += s.jointUnknown;
    total.rng.add(s.rng);
    total.picks.add(s.picks);
    total.rngSyncs += s.rngSyncs;
    total.advanceCaptured += s.advanceCaptured;
    total.advanceLegacy += s.advanceLegacy;
    total.advanceDifferent += s.advanceDifferent;
    total.advanceRetained += s.advanceRetained;
    total.retainedBeforeRecording += s.retainedBeforeRecording;
  }
  std::printf("animgraph: swing processor queries %s match (%llu failed); approx %s; other callers %s, approx %s\n",
              total.swing.str().c_str(), (unsigned long long)total.swing.failed, total.swingApprox.str().c_str(),
              total.other.str().c_str(), total.otherApprox.str().c_str());
  std::printf("animgraph: event times %s match (%llu failed); approx %s; %llu on unknown instances\n",
              total.event.str().c_str(), (unsigned long long)total.event.failed, total.eventApprox.str().c_str(),
              (unsigned long long)total.eventUnknown);
  std::printf("animgraph: sync windows of root delta instances %s match (%llu failed); approx %s; %llu without one "
              "port instance\n",
              total.window.str().c_str(), (unsigned long long)total.window.failed, total.windowApprox.str().c_str(),
              (unsigned long long)total.windowUnknown);
  std::printf("animgraph: delivered trick events %s match (%llu failed); fall mode events %s (%llu failed)\n",
              total.trick.str().c_str(), (unsigned long long)total.trick.failed, total.fallMode.str().c_str(),
              (unsigned long long)total.fallMode.failed);
  std::printf("animgraph: root deltas of hero classes %s bit-exact (max |dt| %g m, |dq| %g); %llu "
              "without instance and blob dumps\n",
              total.root.str().c_str(), total.rootMaxT, total.rootMaxQ, (unsigned long long)total.rootUnknown);
  std::printf("animgraph: 0x28da620 locator matrices from InstancePose %s bit-exact (%llu failed)\n",
              total.jointAnim.str().c_str(), (unsigned long long)total.jointAnim.failed);
  std::printf("animgraph: entity joints (0x2b15dc0, 0x2b15fe0) from the graph's commands %s bit-exact (%llu failed); "
              "%llu reads without an evaluated pose\n",
              total.jointEntity.str().c_str(), (unsigned long long)total.jointEntity.failed,
              (unsigned long long)total.jointUnknown);
  std::printf("animgraph: advance dt %llu native inputs (%llu differ from frame dt), %llu legacy frame inputs\n",
              (unsigned long long)total.advanceCaptured, (unsigned long long)total.advanceDifferent,
              (unsigned long long)total.advanceLegacy);
  std::printf("animgraph: graph generator at emission (runtime +0x410) %s match (%llu failed); %llu adopted from the "
              "recording (the first per session: the state before it is not recorded)\n",
              total.rng.str().c_str(), (unsigned long long)total.rng.failed, (unsigned long long)total.rngSyncs);
  std::printf("animgraph: clip group variant picks (anim_variant) %s match (%llu failed)\n", total.picks.str().c_str(),
              (unsigned long long)total.picks.failed);
  std::printf("animgraph: %llu retained native updates without node clocks (%llu on the buffer emitted before the "
              "recording: pose and events unknown)\n",
              (unsigned long long)total.advanceRetained, (unsigned long long)total.retainedBeforeRecording);
  std::printf("animgraph: missing-class request rejections %s (%llu failed)\n",
              total.rejectedRequests.str().c_str(), (unsigned long long)total.rejectedRequests.failed);
  std::printf("animgraph: native command event selection uses retained owned scratch; initial recorded workspace unavailable\n");
  std::printf("animgraph: current of class (0x28cc1a0) %s match (%llu failed, %llu on unknown layers); retagged "
              "instance (0x28f3b50 + 0x28d7b40) %s (%llu failed)\n",
              total.findLayer.str().c_str(), (unsigned long long)total.findLayer.failed,
              (unsigned long long)total.findLayerUnknown, total.instanceTag.str().c_str(),
              (unsigned long long)total.instanceTag.failed);
  return total.swing.failed || total.event.failed || total.window.failed || total.trick.failed ||
                 total.fallMode.failed || total.root.failed || total.findLayer.failed || total.instanceTag.failed ||
                 total.jointAnim.failed || total.jointEntity.failed || total.rng.failed || total.picks.failed ||
                 total.rejectedRequests.failed
             ? 1
             : 0;
}
