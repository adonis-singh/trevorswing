// SwingProc_InitAnim 0x132b040 (port/anim/swing_initanim.cpp) against recordings with anim.spec's fn_132b040
// inputs. Each recorded call runs on the pre processor with the recorded inputs; its engine queries (chase,
// indoor, input axis, character, graph instances, clip events, class lookups) must come in the recorded order
// with the recorded arguments and get the recorded answers. The processor, the selection globals (call counter,
// last-pick frames) and the RNG state after the call must match. The kick payload floats (+0x238/+0x23c) are
// taken from the post processor when the event exists. The SwingAnimList (items and rule objects) the port
// runs on comes from the dumps; the host's table (anim/swing_anim_list.py ->
// <recordings>/../anim/graph/swinganims.tsal) is compared with it. anim_initanim_graph runs each call again with
// the host's env (msm2/animgraph_initanim.h over <recordings>/../anim/graph/<hero>.tsag) and compares the
// processor, kick payload floats included. Calls that depend on what the port does not have (a random variant
// pick, a probe without a recorded tag set, a bound variable with no recorded write, a nested class)
// are only counted.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <vector>

#include "../state/tree.h"
#include "msm2/anim_initanim.h"
#include "msm2/animgraph_initanim.h"

using namespace msm2;
using namespace msm2::anim;

namespace {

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
// Instance tag set: instance +0x58 {u16 flags, u16 count, at +0xc count x {u32 key, u32 value} sorted by key}.
constexpr size_t kInstanceTags = 0x58;

const std::set<std::string> kKeep = {"fn_132b040",   "anim_ia_chase", "anim_ia_indoor", "anim_ia_axis",
                                     "anim_ia_char", "anim_ia_inst",  "anim_instance",  "fn_3257000",
                                     "anim_ia_wing", "anim_ia_hascls"};

struct Replay final : SwingInitAnimEnv {
  const st::Node& n;
  const SwingAnimProc& post;
  size_t i = 0;
  std::string err;
  Replay(const st::Node& n, const SwingAnimProc& post) : n(n), post(post) {}

  const st::Node* take(const char* name) {
    if (!err.empty()) return nullptr;
    if (i >= n.kids.size()) {
      err = std::string("missing call ") + name;
      return nullptr;
    }
    const st::Node* k = n.kids[i];
    if (k->name() != name) {
      err = std::string("expected ") + name + ", recorded " + k->name();
      return nullptr;
    }
    i++;
    return k;
  }
  void arg(uint64_t got, uint64_t want, const char* what) {
    if (err.empty() && got != want) {
      char b[96];
      std::snprintf(b, sizeof b, "%s: port %llx, recorded %llx", what, (unsigned long long)got,
                    (unsigned long long)want);
      err = b;
    }
  }

  bool Chase() override {
    auto k = take("anim_ia_chase");
    return k && (k->post_regs().rax & 0xff);
  }
  bool Indoors() override {
    auto k = take("anim_ia_indoor");
    return k && (k->post_regs().rax & 0xff);
  }
  float InputAxis() override {
    auto k = take("anim_ia_axis");
    return k ? k->post_regs().xmm_f(0) : 0.0f;
  }
  uint32_t Character() override {
    auto k = take("anim_ia_char");
    return k ? uint32_t(k->post_regs().rax) : 0;
  }
  bool Instance(uint32_t cls, float* duration) override {
    auto k = take("anim_ia_inst");
    if (!k) return false;
    arg(cls, k->pre_regs().r8 & 0xffffffff, "instance class");
    auto l = take("anim_instance");
    if (!l || !l->dump(1, "inst")) return false;
    for (size_t j = i; j < n.kids.size(); j++)
      if (n.kids[j]->name() == "fn_3257000") {
        *duration = st::load<float>(n.kids[j]->pre_dump("ent"), 0x400);
        return true;
      }
    err = "instance without a Range query";
    return false;
  }
  float EventTime(uint32_t cls, uint32_t hash) override {
    auto k = take("fn_3257000");
    if (!k) return -1.0f;
    arg(hash, k->pre_regs().r8 & 0xffffffff, "Range hash");
    arg(cls, st::load<uint32_t>(k->pre_dump("ent")), "Range instance class");
    return k->post_regs().xmm_f(0);
  }
  const st::Node* wing(uint32_t cls, uint32_t hash) {
    auto k = take("anim_ia_wing");
    if (!k) return nullptr;
    arg(hash, k->pre_regs().r8 & 0xffffffff, "FindWingsuit hash");
    arg(cls, st::load<uint32_t>(k->pre_dump("icls")), "FindWingsuit instance class");
    return k->post_regs().rax ? k : nullptr;
  }
  bool KickEvent(uint32_t cls, float* time, float* f138, float* f13c) override {
    auto k = wing(cls, 0x875e46a8);
    if (!k) return false;
    *time = st::load<float>(k->post_dump("ev"), 8);
    *f138 = post.rateArc;
    *f13c = post.rateTime;
    return true;
  }
  bool LoopEvent(uint32_t cls, float* time, uint32_t* loopClass) override {
    auto k = wing(cls, 0xa5e6644e);
    if (!k) return false;
    *time = st::load<float>(k->post_dump("ev"), 8);
    *loopClass = i < n.kids.size() && n.kids[i]->name() == "anim_ia_hascls"
                     ? uint32_t(n.kids[i]->pre_regs().rdx) : 0;
    return true;
  }
  bool HasClass(uint32_t cls) override {
    auto k = take("anim_ia_hascls");
    if (!k) return false;
    arg(cls, k->pre_regs().rdx & 0xffffffff, "HasClass class");
    return k->post_regs().rax & 0xff;
  }
};

// A clip group with more than one entry: which clips play depends on the instance tags.
bool TagDependent(const animgraph::Data& d, const animgraph::ClassDef& c) {
  static const uint8_t kSize[] = {0, 104, 56, 56, 0, 60, 80, 56, 76, 52, 44, 44, 68};
  for (uint32_t i = 0, off = 0; i < c.nodes(); ++i) {
    if (c.blob[off + 4] == 1) {
      uint32_t key;
      std::memcpy(&key, c.blob.data() + off + 0x2c, 4);
      auto it = d.clips.find(key);
      if (it != d.clips.end() && it->second.kind == animgraph::ClipDef::Group && it->second.group.size() > 1)
        return true;
    }
    off += kSize[c.blob[off + 4]];
  }
  return false;
}

// Xorshift steps from RNG state `from` to `to` (the game's RNG 0xc149df8 is shared with every thread).
int RngSteps(const uint32_t from[4], const uint32_t to[4]) {
  uint32_t s[4];
  std::memcpy(s, from, sizeof s);
  for (int k = 0; k <= 64; ++k, Xorshift128(s))
    if (std::memcmp(s, to, sizeof s) == 0) return k;
  std::fprintf(stderr, "anim_initanim: RNG state not within 64 steps\n");
  std::abort();
}

using RecordedVars = std::map<uint32_t, std::pair<bool, uint32_t>>;  // hash -> (float, bits)

bool HasSnapshot(const st::Node& n) {
  return std::any_of(n.hook->dumps.begin(), n.hook->dumps.end(),
                     [](const ts::DumpDef& d) { return d.phase == 0 && d.label == "ia_vhdr"; });
}

// VarWrite 0x28d4340: graph+0x70 owns +0x20 -> 16-byte entries, u16 count +0x28;
// each entry has hash +0, type +4 (0 integer, 1 float), and value +8.
bool Snapshot(const st::Node& n, RecordedVars& vars, animgraph::Graph& graph) {
  const auto header = n.dump(0, "ia_vhdr"), table = n.dump(0, "ia_vtab"), tags = n.dump(0, "ia_tags");
  if (!header || !table || !tags || header->size() < 0x2a || tags->size() < 0xc) return false;
  const uint16_t count = st::load<uint16_t>(*header, 0x28), ntags = st::load<uint16_t>(*tags, 2);
  if (count > table->size() / 16 || ntags > (tags->size() - 0xc) / 8 ||
      st::load<uint64_t>(*header, 0x20) != n.dump_addr(0, "ia_vtab"))
    return false;
  vars.clear();
  for (uint16_t i = 0; i < count; ++i) {
    const size_t off = 16u * i;
    const uint8_t type = (*table)[off + 4];
    if (type <= 1)
      vars.emplace(st::load<uint32_t>(*table, off), std::pair{type == 1, st::load<uint32_t>(*table, off + 8)});
  }
  for (uint16_t i = 0; i < ntags; ++i)
    graph.SetTag(st::load<uint32_t>(*tags, 0xc + 8u * i), st::load<uint32_t>(*tags, 0x10 + 8u * i));
  return true;
}

// A class binding a variable that has no recorded write yet: its value comes from before the recording (Twist on
// peter_fall_rt170's first swing is the last swing's), so the instance's blend weights and event times are unknown.
bool UnknownVar(const animgraph::ClassDef& c, const RecordedVars& known) {
  for (uint32_t i = 0; i < c.vars(); ++i) {
    const uint32_t e = c.varOff() + 12 * i;
    uint32_t hash;
    std::memcpy(&hash, c.blob.data() + e, 4);
    if (!(c.blob[e + 8] & 0x80) && !known.count(hash)) return true;
  }
  return false;
}

// Graph variable writes from the swing drivers (anim.spec: SetVariable 0x28cebc0, direct variable-table writes
// 0x28d4340 at graph +0x70) with their index in rec.records (hook seqs are per hook). New instances bind the
// graph's variables, and a blend's weights decide which child's events count (e.g. Web_Swing_Kick_RH_A's
// SwingTroughEvent is on the Twist blend's middle child). anim_setvari (0x28ce990) sets tags, which come from the
// recorded tag set.
struct GraphVarWrite {
  size_t index;
  uint64_t graph;
  uint32_t hash;
  bool isFloat;
  uint32_t bits;
};
std::vector<GraphVarWrite> GraphVarWrites(const ts::Recording& rec) {
  constexpr uint64_t kApiLo = 0x1328000, kApiHi = 0x1330000;
  auto dump = [&](const ts::CallRecord& r, const char* label) -> std::span<const uint8_t> {
    for (auto& def : rec.hooks.at(r.hook).dumps)
      if (def.phase == r.phase && def.label == label)
        for (auto& d : r.dumps)
          if (d.id == def.id) return d.data;
    std::fprintf(stderr, "%s: no dump %s\n", rec.hooks.at(r.hook).name.c_str(), label);
    std::abort();
  };
  std::vector<GraphVarWrite> out;
  for (size_t i = 0; i < rec.records.size(); ++i) {
    const ts::CallRecord& r = rec.records[i];
    if (r.phase != 0) continue;
    const std::string& name = rec.hooks.at(r.hook).name;
    if (name != "anim_setvar" && name != "anim_varwrite") continue;
    const ts::Regs& R = *reinterpret_cast<const ts::Regs*>(dump(r, "regs").data());
    if (name == "anim_setvar") {
      out.push_back({i, R.rcx, uint32_t(R.rdx), true, R.xmm_u(2)});
    } else {
      uint64_t a = st::load<uint64_t>(dump(r, "ret"), 0) - rec.image_base;
      uint8_t type = uint8_t(R.r9);
      if (a < kApiLo || a >= kApiHi || type > 1) continue;  // SetVariable's own write is anim_setvar
      out.push_back({i, R.rcx - 0x70, uint32_t(R.r8), type == 1, st::load<uint32_t>(dump(r, "val"), 0)});
    }
  }
  return out;
}

// The host's env: graph instances, events and payloads from the hero's .tsag; the hero answers recorded. New
// instances copy the actor's tags, so every probe of a call runs under the first instance tag set recorded in it
// (fn_3257000 ent, anim_ia_wing itags; dev/anim-blend-ia2: one set per call in all 19 calls). Without one, a probe
// of a tag-dependent class makes the call approximate, as does any random pick.
struct GraphEnv final : animgraph::GraphInitAnimEnv {
  const st::Node& n;
  const RecordedVars& known;
  bool tagged = false;
  bool approx = false;
  GraphEnv(animgraph::Graph& g, const st::Node& n, const RecordedVars& known, bool snapshot)
      : GraphInitAnimEnv(g), n(n), known(known) {
    if (snapshot) {
      tagged = true;
      return;
    }
    std::optional<std::span<const uint8_t>> tags;
    for (const st::Node* k : n.kids) {
      if (k->name() == "fn_3257000") tags = k->dump(0, "ent")->subspan(kInstanceTags);
      if (k->name() == "anim_ia_wing")
        for (auto& def : k->hook->dumps)
          if (def.phase == 0 && def.label == "itags" && def.expr == "rdx+0x58") tags = k->dump(0, "itags");
      if (tags) break;
    }
    if (!tags) return;
    uint16_t count = st::load<uint16_t>(*tags, 2);
    for (uint16_t i = 0; i < count; ++i)
      g.SetTag(st::load<uint32_t>(*tags, 0xc + 8u * i), st::load<uint32_t>(*tags, 0x10 + 8u * i));
    tagged = true;
  }

  const st::Node* first(const char* name) const {
    for (const st::Node* k : n.kids)
      if (k->name() == name) return k;
    std::fprintf(stderr, "InitAnim graph pass: no recorded %s\n", name);
    std::abort();
  }
  bool Chase() override { return first("anim_ia_chase")->post_regs().rax & 0xff; }
  bool Indoors() override { return first("anim_ia_indoor")->post_regs().rax & 0xff; }
  float InputAxis() override { return first("anim_ia_axis")->post_regs().xmm_f(0); }
  uint32_t Character() override { return uint32_t(first("anim_ia_char")->post_regs().rax); }
  bool Instance(uint32_t cls, float* duration) override {
    if (auto it = g_.data().classes.find(cls); it != g_.data().classes.end() &&
                                               ((!tagged && TagDependent(g_.data(), it->second)) ||
                                                UnknownVar(it->second, known)))
      approx = true;
    bool ok = GraphInitAnimEnv::Instance(cls, duration);
    if (ok) {
      const animgraph::Instance& in = *made_.at(cls);
      approx |= in.picked || in.subClass;
    }
    return ok;
  }
};

// The recorded SwingAnimList with rule types from the host table (the dumps hold vtables, not types).
std::vector<SwingAnimEntry> RecordedList(const st::Node& c, const std::vector<SwingAnimEntry>& table,
                                         ts::Checker& tck) {
  const uint32_t count = st::load<uint32_t>(c.pre_dump("sal"), 0x38);
  tck.eq_u32(count, uint32_t(table.size()), "list count", c.frame);
  std::vector<SwingAnimEntry> list(table.size());
  auto items = c.pre_dump("sai");
  for (size_t i = 0; i < list.size(); i++) {
    SwingAnimEntry& e = list[i];
    const SwingAnimEntry& t = table[i];
    e.item = st::load<SwingAnimItem>(items, i * sizeof(SwingAnimItem));
    const SwingAnimItem& a = e.item;
    const SwingAnimItem& b = t.item;
    const SwingAnimHand* ha[2] = {&a.right, &a.left};
    const SwingAnimHand* hb[2] = {&b.right, &b.left};
    for (int h = 0; h < 2; h++) {
      tck.eq_u32(ha[h]->main.hash, hb[h]->main.hash, "item main", c.frame);
      tck.eq_u32(ha[h]->intro.hash, hb[h]->intro.hash, "item intro", c.frame);
      tck.eq_u32(ha[h]->kick.hash, hb[h]->kick.hash, "item kick", c.frame);
      tck.eq_u32(ha[h]->flop.hash, hb[h]->flop.hash, "item flop", c.frame);
    }
    tck.eq_bytes({&a.twoHanded, 9}, {&b.twoHanded, 9}, "item bools", c.frame);
    tck.eq_u32(a.conditionCount, b.conditionCount, "item conditions", c.frame);
    tck.eq_u32(a.modifierCount, b.modifierCount, "item modifiers", c.frame);
    tck.eq_u32(a.lockCount, b.lockCount, "item lock count", c.frame);
    tck.eq_f32(a.weightBase, b.weightBase, "item weight", c.frame);
    for (int k = 0; k < 2; k++) {
      const auto& tr = k ? t.modifiers : t.conditions;
      auto& er = k ? e.modifiers : e.conditions;
      er = tr;
      for (size_t j = 0; j < tr.size(); j++) {
        char label[16];
        std::snprintf(label, sizeof label, "s%c%zu_%zu", k ? 'm' : 'c', i, j);
        auto d = c.pre_dump(label);
        std::memcpy(er[j].obj, d.data(), sizeof er[j].obj);
        tck.eq_bytes({er[j].obj + 8, tr[j].size - 8}, {tr[j].obj + 8, tr[j].size - 8}, "rule fields", c.frame);
      }
    }
  }
  return list;
}

void diff(const SwingAnimProc& got, const SwingAnimProc& want, uint64_t frame) {
  auto g = reinterpret_cast<const uint8_t*>(&got);
  auto w = reinterpret_cast<const uint8_t*>(&want);
  for (size_t o = 0; o < sizeof got; o += 4)
    if (std::memcmp(g + o, w + o, 4) != 0) {
      uint32_t a, b;
      std::memcpy(&a, g + o, 4);
      std::memcpy(&b, w + o, 4);
      std::printf("  frame %llu proc +0x%zx: port %08x, recorded %08x\n", (unsigned long long)frame, o, a, b);
    }
}

}  // namespace

int main(int, char** argv) {
  ts::set_game_mxcsr();
  const std::string tablePath = std::string(argv[1]) + "/../anim/graph/swinganims.tsal";
  const std::vector<SwingAnimEntry> table = LoadSwingAnimList(tablePath.c_str());
  std::vector<std::string> dirs = ts::testset(argv[1], argv[2]);

  st::SessionChecks all{"anim_initanim"}, tables{"anim_initanim_table"};
  st::SessionChecks graphs{"anim_initanim_graph"};
  st::SessionChecks graphInputs{"anim_initanim_graph_inputs"};
  uint64_t snapshotCalls = 0, legacyCalls = 0;
  uint64_t approxCalls = 0, approxAgree = 0;  // graph env calls GraphEnv marks approximate
  uint64_t racedCalls = 0;
  const std::string graphDir = std::string(argv[1]) + "/../anim/graph/";
  auto milesData = animgraph::Data::Load(graphDir + "miles.tsag");
  auto peterData = animgraph::Data::Load(graphDir + "peter.tsag");
  for (auto& dir : dirs) {
    if (!std::filesystem::exists(dir + "/rec.bin")) continue;
    ts::Recording rec = ts::Recording::load(dir);
    const ts::HookDef* h = rec.hook_by_name("fn_132b040");
    bool inputs = false;
    if (h)
      for (auto& d : h->dumps) inputs |= d.label == "sai";
    if (!inputs) {
      std::printf("anim_initanim %s: no InitAnim input dumps, skipped\n", st::session_name(dir).c_str());
      continue;
    }
    const auto& heroData = SessionHero(dir) == "peter" ? peterData : milesData;
    st::Tree tree(rec, kKeep);
    const std::vector<GraphVarWrite> writes = GraphVarWrites(rec);
    std::map<uint64_t, RecordedVars> vars;  // per graph
    size_t nextWrite = 0;
    ts::Checker ck{"anim_initanim"}, tck{"anim_initanim_table"};
    ts::Checker gck{"anim_initanim_graph"};
    ts::Checker ick{"anim_initanim_graph_inputs"};
    int shown = 0, gshown = 0;
    for (const st::Node* c : tree.calls("fn_132b040")) {
      SwingAnimProc p = st::load<SwingAnimProc>(c->pre_dump("proc"));
      const SwingAnimProc want = st::load<SwingAnimProc>(c->post_dump("proc"));
      Mat4 xf = st::load<Mat4>(c->pre_dump("xform"));
      SwingAnimIn ain{};
      ain.actorXf = &xf;
      std::memcpy(&ain.clock, c->pre_dump("actor").data() + 0x90, sizeof ain.clock);
      ain.gameTime = st::load<double>(c->pre_dump("time"));
      ain.gameTime2 = st::load<double>(c->pre_dump("time2"));
      uint32_t gen = (p.phaseActorHandle >> 20) & 0x7ff;
      ain.phaseActor = gen != 0 && st::load<uint16_t>(c->pre_dump("actor"), 8) == gen;
      auto cache = c->pre_dump("cache");
      std::vector<SwingAnimEntry> list = RecordedList(*c, table, tck);
      SwingInitAnimIn in{};
      in.anim = &ain;
      in.trackerState = st::load<uint32_t>(c->pre_dump("trk130"));
      in.tracker700 = st::load<uint8_t>(c->pre_dump("trk700"));
      in.character = st::load<uint64_t>(cache, 0) != 0;
      in.input = st::load<uint64_t>(cache, 0x28) != 0;
      in.component = st::load<uint64_t>(cache, 0x40) != 0;
      in.g631 = st::load<uint8_t>(c->pre_dump("g631"));
      in.list = &list;
      SwingAnimSelectState g;
      auto gs = c->pre_dump("gsel");
      g.frame = st::load<uint32_t>(gs, 0);
      std::memcpy(g.lastPick, gs.data() + 8, sizeof g.lastPick);
      std::memcpy(g.rng, c->pre_dump("rng").data(), sizeof g.rng);

      {
        SwingAnimProc gp = p;
        SwingAnimSelectState gg = g;
        animgraph::Graph graph(heroData, std::make_shared<animgraph::VariantHistory>());
        for (; nextWrite < writes.size() && writes[nextWrite].index < size_t(c->pre - rec.records.data()); ++nextWrite) {
          const GraphVarWrite& w = writes[nextWrite];
          vars[w.graph][w.hash] = {w.isFloat, w.bits};
        }
        uint64_t graphAddr = 0;
        for (const st::Node* k : c->kids)
          if (k->name() == "anim_ia_inst") {
            graphAddr = k->pre_regs().rcx;
            break;
          }
        RecordedVars known = vars[graphAddr];
        const bool snapshot = HasSnapshot(*c);
        const bool inputsOk = !snapshot || Snapshot(*c, known, graph);
        if (snapshot) {
          ++snapshotCalls;
          ick.eq_u32(inputsOk, 1, "readable graph inputs", c->frame);
        } else {
          ++legacyCalls;
        }
        for (auto& [h, v] : known) {
          if (v.first) {
            float f;
            std::memcpy(&f, &v.second, 4);
            graph.SetVar(h, f);
          } else {
            graph.SetVarInt(h, int32_t(v.second));
          }
        }
        GraphEnv genv(graph, *c, known, snapshot);
        if (inputsOk) SwingInitAnim(gp, in, gg, genv);
        bool gok = std::memcmp(&gp, &want, sizeof gp) == 0;
        if (inputsOk) {
          if (genv.approx) {
            ++approxCalls;
            approxAgree += gok;
          } else {
            gck.eq_bytes({reinterpret_cast<const uint8_t*>(&gp), sizeof gp},
                         {reinterpret_cast<const uint8_t*>(&want), sizeof want}, "processor", c->frame);
          }
        }
        if (inputsOk && !gok && !genv.approx && gshown++ < 6) {
          std::printf("  graph env, frame %llu\n", (unsigned long long)c->frame);
          diff(gp, want, c->frame);
        }
      }

      // Runs the call with the RNG `skip` draws past the recorded pre state.
      const SwingAnimProc p0 = p;
      const SwingAnimSelectState pre = g;
      auto replay = [&](int skip, SwingAnimProc& rp, SwingAnimSelectState& rg) {
        rp = p0, rg = pre;
        for (int k = 0; k < skip; ++k) Xorshift128(rg.rng);
        Replay env(*c, want);
        SwingInitAnim(rp, in, rg, env);
        if (env.err.empty() && env.i != c->kids.size()) env.err = "recorded call " + c->kids[env.i]->name() + " not made";
        return env.err;
      };
      auto gw = c->post_dump("gsel");
      uint32_t recordedRng[4];
      std::memcpy(recordedRng, c->post_dump("rng").data(), sizeof recordedRng);
      const int steps = RngSteps(g.rng, recordedRng);
      std::string err = replay(0, p, g);
      // The RNG moved more steps than the call draws: other threads drew from it during the call. The call counts as
      // raced when the recorded result comes out with the call's draws that many steps later.
      bool raced = false;
      for (int skip = 1, draws = RngSteps(pre.rng, g.rng); skip <= steps - draws && !raced; ++skip) {
        SwingAnimProc sp;
        SwingAnimSelectState sg;
        raced = replay(skip, sp, sg).empty() && std::memcmp(&sp, &want, sizeof sp) == 0 &&
                sg.frame == st::load<uint32_t>(gw, 0) &&
                std::memcmp(sg.lastPick, gw.data() + 8, sizeof sg.lastPick) == 0;
      }
      if (raced) {
        ++racedCalls;
        continue;
      }
      bool ok = ck.eq_u32(err.empty(), 1, "engine queries", c->frame);
      ok &= ck.eq_bytes({reinterpret_cast<const uint8_t*>(&p), sizeof p},
                        {reinterpret_cast<const uint8_t*>(&want), sizeof want}, "processor", c->frame);
      ok &= ck.eq_u32(g.frame, st::load<uint32_t>(gw, 0), "call counter", c->frame);
      ok &= ck.eq_bytes({reinterpret_cast<const uint8_t*>(g.lastPick), sizeof g.lastPick},
                        gw.subspan(8, sizeof g.lastPick), "last picks", c->frame);
      ok &= ck.eq_bytes({reinterpret_cast<const uint8_t*>(g.rng), sizeof g.rng}, c->post_dump("rng"), "rng",
                        c->frame);
      if (!ok && shown++ < 4) {
        if (!err.empty()) std::printf("  frame %llu: %s\n", (unsigned long long)c->frame, err.c_str());
        diff(p, want, c->frame);
      }
    }
    all.add(ck, st::session_name(dir));
    tables.add(tck, st::session_name(dir));
    graphs.add(gck, st::session_name(dir));
    graphInputs.add(ick, st::session_name(dir));
  }
  std::printf("anim_initanim graph env approximate calls (not compared): %llu, %llu equal\n",
              (unsigned long long)approxCalls, (unsigned long long)approxAgree);
  std::printf("anim_initanim raced calls (RNG drawn by another thread during the call, not compared): %llu\n",
              (unsigned long long)racedCalls);
  std::printf("anim_initanim graph inputs: %llu snapshots, %llu legacy setter histories\n",
              (unsigned long long)snapshotCalls, (unsigned long long)legacyCalls);
  int r = tables.report() | graphs.report();
  if (snapshotCalls) r |= graphInputs.report();
  return all.report() | r;
}
