// Oracle test of the WAM graph's node handlers and binds (port/wam/nodes.cpp) against Spider-Man2.exe. Each ported
// handler and bind (vf1) runs from the exe and from the port on the same runtime node objects (the port's), with the
// exe's NodeGraph runtime (0x2bc....) seeing an MSM2-layout model of the port's instance: the handle table (0x9f47170:
// entries 0x28 bytes, the handle is the port's entry index + 1), signals (+0 value type, +4 flags, +8 primary entry,
// +0x48 the port's value object), owners (+0 def, +8 runtime node, +0x18 instance), the instance (+0 graph record,
// +0x10 plug id -> handle map 0x3093c70, +0xc8 queue ring, +0x118 the WAMGraphInstance data object: +0xa8 ctx, +0xb0
// out, +0xd8 start list, +0x148 action list), the graph record (+8 id, +0xe0 / +0x108 connections by target / source
// plug id, 0x3091c80). The exe's own 0x2bc5ec0, 0x2bc5dd0, 0x2bc23d0, 0x2bc2430, 0x2bbed00, 0x2bc5e80, 0x3093c70,
// 0x3091c80, 0x28a8970 (actor table 0xc0bec50), 0x378800, 0xfbe2c0 (move table 0x99c9bb0), EngineCos 0x3126af0 and the
// array accessors run; patched to host stubs: the queue lock (IAT 0x529a6c8 / 0x529a6c0), the type registry lookup
// 0x30bc390 (its +0xf8 IsA: the value type or a base of it by the reflect descriptors' +0x10), the producers a pull
// reaches (the signal's primary entry: logged, then the original handler) and the WAMAnimVarietyPlug assignment
// 0x435eb30 (its fields as the original copies them; the two strings by reference, as the port keeps them).
// Graphs: Peter's spiderman_default.wam.nodegraph (data/gta/tuning/wam_peter.twam) and random well-formed graphs built
// from its nodes (def images copied, new plug ids, some left out (id 0), regenerated element arrays, random
// connections between plugs of one value type, random def fields). Per graph: every node's bind on zeroed and random
// runtime nodes; every tested handler node on random contexts, candidate lists, plug values, slot handles, actors,
// moves and def fields (edge floats, 0 handles, empty / full lists, the multi-target pass). Compared: the runtime node,
// signals fired (in order), producers pulled (in order), the plug values, the candidate list (+0x290 bytes and slack
// before / after), the context, the action / start lists. Needs the game files.
// Usage: wam_nodes_oracle <graph .twam> <reflect.tsv> [random graphs] [handler cases per node] [seed]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "msm2/wam_graph.h"
#include "oracle.h"
#include "wam_nodes.h"

#define MSABI __attribute__((ms_abi))

namespace msm2::wam {
// The port instance's private state the oracle compares against (wam_graph.h names Binder a friend).
struct Binder {
  static std::vector<std::unique_ptr<uint8_t[]>>& nodes(Instance& i) { return i.nodes_; }
  static std::vector<int32_t>& plugEntry(Instance& i) { return i.plugEntry_; }
  static std::vector<int32_t>& queue(Instance& i) { return i.queue_; }
  static size_t& head(Instance& i) { return i.head_; }
  static uint32_t& start(Instance& i) { return i.start_; }
  static std::vector<uint8_t*>& actions(Instance& i) { return i.actions_; }
  static Context*& ctx(Instance& i) { return i.ctx_; }
  static Candidates*& out(Instance& i) { return i.out_; }
};
}  // namespace msm2::wam

using namespace msm2::wam;

namespace {

constexpr uint64_t kPeterGraph = 0x8e4a3f4bea4223ddull;

template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) { s = next(); }
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t u(uint32_t n) { return uint32_t(next() % n); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
  float f(float scale) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, uint32_t(next() & 0x807fffff));  // denormal
      case 3: return float(int(next() % 7) - 3);
      case 4: return __builtin_bit_cast(float, 0x7fc00000u);
      case 5: return __builtin_bit_cast(float, uint32_t(0xffc00000u | (next() & 0x3fffff)));
      case 6: return chance(50) ? INFINITY : -INFINITY;
      case 7: return __builtin_bit_cast(float, uint32_t(next()));
      default: return uni(-scale, scale);
    }
  }
  int32_t pickEnum(int32_t n) {  // 0..n, -1, 0xffffffff, random
    switch (next() % 12) {
      case 0: return -1;
      case 1: return int32_t(next());
      case 2: return n + 1;
      default: return int32_t(next() % uint32_t(n + 1));
    }
  }
};

// ---- reflect types ---------------------------------------------------------------------------------------------
struct Member {
  std::string name;
  uint32_t off, type, count;
  std::string code;
};
struct TypeInfo {
  std::string name;
  uint32_t size = 0, desc = 0;
  std::vector<Member> members;
};
std::unordered_map<uint32_t, TypeInfo> g_types;

void LoadReflect(const std::string& path) {
  std::ifstream in(path);
  if (!in) throw std::runtime_error("cannot read " + path);
  for (std::string l; std::getline(in, l);) {
    if (l.empty() || l[0] == '#') continue;
    std::vector<std::string> f;
    std::stringstream ss(l);
    for (std::string x; std::getline(ss, x, '\t');) f.push_back(x);
    if (f.size() < 9) continue;
    TypeInfo& t = g_types[uint32_t(std::stoul(f[1], nullptr, 16))];
    t.name = f[0];
    t.size = uint32_t(std::stoul(f[2], nullptr, 16));
    t.desc = uint32_t(std::stoul(f[3], nullptr, 16));
    t.members.push_back({f[4], uint32_t(std::stoul(f[5], nullptr, 16)), uint32_t(std::stoul(f[8], nullptr, 16)),
                         uint32_t(std::stoul(f[7])), f[6]});
  }
}
const TypeInfo& Type(uint32_t h) {
  auto it = g_types.find(h);
  if (it == g_types.end()) throw std::runtime_error("reflect: no type " + std::to_string(h));
  return it->second;
}
// A plug type's value object type (its "Value" member).
uint32_t ValueType(uint32_t plugType) {
  for (const Member& m : Type(plugType).members)
    if (m.name == "Value") return m.type;
  throw std::runtime_error("reflect: plug type without Value: " + Type(plugType).name);
}
// The type object's IsA (+0xf8): the type itself or a base (descriptor +0x10) of it.
bool IsA(uint32_t t, uint32_t q) {
  for (int depth = 0; t && depth < 16; ++depth) {
    if (t == q) return true;
    auto it = g_types.find(t);
    if (it == g_types.end() || !it->second.desc) return false;
    const uint32_t base = ts::Oracle::get().exe.ref<uint32_t>(it->second.desc + 0x10);
    if (base == t) return false;
    t = base;
  }
  return false;
}

// ---- TSWAM001 graphs (gta/plugin/tools/wam_graph.py) -----------------------------------------------------------
struct RawNode {
  uint32_t cls, at;
  uint64_t id;
  uint32_t plugCount, firstPlug;
};
struct RawGraph {
  uint32_t typeHash = 0;
  std::vector<RawNode> nodes;
  std::vector<GraphPlug> plugs;
  std::vector<std::pair<uint64_t, uint64_t>> conns;
  std::vector<uint8_t> blob;     // before the fixups: pointers are blob offsets
  std::vector<uint32_t> relocs;  // blob offsets of the pointers
};

RawGraph Parse(const std::vector<uint8_t>& f) {
  RawGraph g;
  g.typeHash = Get<uint32_t>(f.data(), 8);
  const uint32_t nn = Get<uint32_t>(f.data(), 12), nc = Get<uint32_t>(f.data(), 16), bs = Get<uint32_t>(f.data(), 20),
                 nr = Get<uint32_t>(f.data(), 24);
  size_t o = 28, total = 0;
  for (uint32_t i = 0; i < nn; ++i, o += 24) {
    RawNode n{Get<uint32_t>(f.data(), o), Get<uint32_t>(f.data(), o + 4), Get<uint64_t>(f.data(), o + 8),
              Get<uint32_t>(f.data(), o + 16), Get<uint32_t>(f.data(), o + 20)};
    total += n.plugCount;
    g.nodes.push_back(n);
  }
  for (size_t i = 0; i < total; ++i, o += 24)
    g.plugs.push_back({Get<uint32_t>(f.data(), o), Get<uint32_t>(f.data(), o + 4), Get<uint64_t>(f.data(), o + 8),
                       Get<uint32_t>(f.data(), o + 16), f[o + 20], f[o + 21], Get<uint16_t>(f.data(), o + 22)});
  for (uint32_t i = 0; i < nc; ++i, o += 16) g.conns.emplace_back(Get<uint64_t>(f.data(), o), Get<uint64_t>(f.data(), o + 8));
  g.blob.assign(f.begin() + o, f.begin() + o + bs);
  o += bs;
  for (uint32_t i = 0; i < nr; ++i, o += 4) g.relocs.push_back(Get<uint32_t>(f.data(), o));
  return g;
}

std::vector<uint8_t> Serialize(const RawGraph& g) {
  std::vector<uint8_t> f(28);
  std::memcpy(f.data(), "TSWAM001", 8);
  Put<uint32_t>(f.data(), 8, g.typeHash);
  Put<uint32_t>(f.data(), 12, uint32_t(g.nodes.size()));
  Put<uint32_t>(f.data(), 16, uint32_t(g.conns.size()));
  Put<uint32_t>(f.data(), 20, uint32_t(g.blob.size()));
  Put<uint32_t>(f.data(), 24, uint32_t(g.relocs.size()));
  auto put = [&](const void* p, size_t n) { f.insert(f.end(), (const uint8_t*)p, (const uint8_t*)p + n); };
  for (const RawNode& n : g.nodes) {
    put(&n.cls, 4), put(&n.at, 4), put(&n.id, 8), put(&n.plugCount, 4), put(&n.firstPlug, 4);
  }
  for (const GraphPlug& p : g.plugs) {
    put(&p.field, 4), put(&p.defOff, 4), put(&p.id, 8), put(&p.type, 4), put(&p.output, 1), put(&p.element, 1),
        put(&p.valueSize, 2);
  }
  for (const auto& [s, d] : g.conns) put(&s, 8), put(&d, 8);
  put(g.blob.data(), g.blob.size());
  put(g.relocs.data(), 4 * g.relocs.size());
  return f;
}

// ---- value types and classes -------------------------------------------------------------------------------------
constexpr uint32_t kSignal = 0x4091a32c, kTiming = 0x624678cf, kVariety = 0x1066e15b, kActor = 0x184107ab,
                   kTag = 0x809a8c2d, kBool = 0xfdeb598d, kFloat = 0x7593242a, kString = 0x6a64840f;

constexpr uint32_t C(const char* s) { return Crc32Name(s); }

// The original vf1 (bind) of every class whose port bind is tested (data/scratch/claude-wam/bind.txt).
const std::map<uint32_t, uint32_t> kBinds = {
    {C("WAMActionNodeDef"), 0xfce830},           {C("WAMAnimVarietyOutputNodeDef"), 0xfcda70},
    {C("WAMComboTagOutNodeDef"), 0xfd0610},      {C("OrSignalNodeDef"), 0x3fdab0},
    {C("WAMHasComboTagNodeDef"), 0xfd46c0},      {C("WAMTargetNodeDef"), 0xfd0fd0},
    {C("WAMAttackTimingNodeDef"), 0x3fdab0},     {C("WAMTargetLocationTypeNodeDef"), 0xfd3a40},
    {C("WAMSelfNodeDef"), 0xfd0be0},             {C("WAMTargetStateNodeDef"), 0xfd3cf0},
    {C("WAMHeroLocationTypeNodeDef"), 0xfd3720}, {C("CompareFloatsNodeDef"), 0x3575680},
    {C("WAMButtonTypeNodeDef"), 0xfd2ac0},       {C("WAMCanFinisherKillTargetNodeDef"), 0xfcf8f0},
    {C("WAMHeroHasUpgradeNodeDef"), 0xfcec20},   {C("WAMComboDepthNodeDef"), 0xfcd650},
    {C("WAMTargetDistanceXZNodeDef"), 0xfd19b0}, {C("WAMIsBehindTargetNodeDef"), 0xfcf710},
    {C("WAMCheckNamedInsertNodeDef"), 0xfce330}, {C("WAMCollisionFeatureNodeDef"), 0xfd4170},
    {C("WAMIsTargetStealthableNodeDef"), 0xfcf530}, {C("WAMCanDoFinisherOnTargetNodeDef"), 0xfcfad0},
    {C("WAMTargetHeightAboveGroundNodeDef"), 0xfd2670}, {C("WAMParryPowerSetTypeNodeDef"), 0xfce4d0},
    {C("WAMStartSelectionNodeDef"), 0xfd0460},   {C("WAMHeroMacroAttackTypeNodeDef"), 0xfd32d0},
    {C("WAMStickInputNodeDef"), 0xfd2e40},       {C("WAMAttackDescentHeightNodeDef"), 0xfd27e0},
    {C("WAMHeightAboveGroundNodeDef"), 0xfd2500},   {C("WAMDoesDriverExistNodeDef"), 0xfcfcb0},
};

// The tested handlers (the ported ones).
const std::set<uint32_t> kTestedHandlers = {0xfd8170, 0xfd7670, 0xfd80f0, 0x35745b0, 0x3573f80, 0xfd6f40, 0xfd89b0,
                                            0xfd9010, 0xfd91e0, 0xfd7dd0, 0xfd77d0, 0x3578480, 0xfd6980, 0xfd6ec0,
                                            0xfd6e70, 0xfd6e10, 0xfd78e0, 0xfd79f0, 0xfd8ba0, 0xfd8390, 0xfd88f0, 0xfd8450,
                                            0xfd8050, 0xfd7ab0};
const char* HandlerName(uint32_t rva) {
  switch (rva) {
    case 0xfd8170: return "MacroAttackType 0xfd8170";
    case 0xfd7670: return "ButtonType 0xfd7670";
    case 0xfd80f0: return "HeroLocationType 0xfd80f0";
    case 0x35745b0: return "OrSignal 0x35745b0";
    case 0x3573f80: return "CheckBool 0x3573f80";
    case 0xfd6f40: return "Action 0xfd6f40";
    case 0xfd89b0: return "TargetLocationType 0xfd89b0";
    case 0xfd8450: return "IsTargetStealthable 0xfd8450";
    case 0xfd8050: return "HeroHasUpgrade 0xfd8050";
    case 0xfd7ab0: return "DoesDriverExist 0xfd7ab0";
    case 0xfd9010: return "Self 0xfd9010";
    case 0xfd91e0: return "Target 0xfd91e0";
    case 0xfd7dd0: return "HasComboTag 0xfd7dd0";
    case 0xfd77d0: return "CheckNamedInsert 0xfd77d0";
    case 0x3578480: return "CompareFloats 0x3578480";
    case 0xfd6980: return "TargetDistanceXZ 0xfd6980";
    case 0xfd6ec0: return "TargetHeightAboveGround 0xfd6ec0";
    case 0xfd6e70: return "HeightAboveGround 0xfd6e70";
    case 0xfd6e10: return "AttackDescentHeight 0xfd6e10";
    case 0xfd78e0: return "CollisionFeature 0xfd78e0";
    case 0xfd79f0: return "ComboDepth 0xfd79f0";
    case 0xfd8ba0: return "TargetState 0xfd8ba0";
    case 0xfd8390: return "IsBehindTarget 0xfd8390";
    case 0xfd88f0: return "StickInput 0xfd88f0";
  }
  return "?";
}

// ---- random graphs -----------------------------------------------------------------------------------------------
struct ArrayMember {
  uint32_t off, plugType, field, elemSize;
};
std::vector<ArrayMember> ArrayMembers(uint32_t cls) {
  std::vector<ArrayMember> v;
  for (const Member& m : Type(cls).members) {
    if (m.code != "d" || m.count != 0) continue;
    auto it = g_types.find(m.type);
    if (it == g_types.end()) continue;
    bool plug = false;
    for (const Member& x : it->second.members) plug |= x.name == "Value";
    if (plug) v.push_back({m.off, m.type, Crc32Name(m.name), it->second.size});
  }
  return v;
}

struct Templates {
  const RawGraph* g;
  std::map<uint32_t, std::vector<int32_t>> byClass;
  std::map<uint32_t, uint8_t> output;                // plug type -> output
  std::map<uint32_t, std::vector<uint8_t>> element;  // plug type -> an element object
};

Templates MakeTemplates(const RawGraph& g) {
  Templates t{&g, {}, {}, {}};
  for (size_t i = 0; i < g.nodes.size(); ++i) t.byClass[g.nodes[i].cls].push_back(int32_t(i));
  std::set<uint32_t> relocSet(g.relocs.begin(), g.relocs.end());
  for (size_t i = 0; i < g.nodes.size(); ++i) {
    const RawNode& n = g.nodes[i];
    for (uint32_t k = 0; k < n.plugCount; ++k) t.output[g.plugs[n.firstPlug + k].type] = g.plugs[n.firstPlug + k].output;
    for (const ArrayMember& a : ArrayMembers(n.cls)) {
      const uint32_t count = Get<uint32_t>(g.blob.data(), n.at + a.off + 8);
      if (!count || !relocSet.count(n.at + a.off) || t.element.count(a.plugType)) continue;
      const uint64_t arr = Get<uint64_t>(g.blob.data(), n.at + a.off);
      t.element[a.plugType].assign(g.blob.begin() + arr, g.blob.begin() + arr + a.elemSize);
    }
  }
  return t;
}

uint32_t MaxElements(uint32_t cls, uint32_t off, Rng& r) {
  if (cls == C("WAMActionNodeDef") && off == 0x60) return r.chance(10) ? 34 + r.u(8) : r.u(6);
  if (cls == C("WAMHasComboTagNodeDef")) return r.chance(10) ? 15 + r.u(6) : r.u(6);
  if (cls == C("WAMComboDepthNodeDef")) return r.chance(10) ? 15 + r.u(6) : r.u(6);
  if (cls == C("OrSignalNodeDef")) return 1 + r.u(4);
  return r.u(4);
}

// May the plug be left out of the asset (id 0)? As in Peter's graph: signal / attack timing plugs, array elements and
// a combo depth's Name; everything else a handler pulls or writes has an id there.
bool MayLeaveOut(uint32_t cls, const GraphPlug& p) {
  const uint32_t v = ValueType(p.type);
  return p.element || v == kSignal || v == kTiming || (cls == C("WAMComboDepthNodeDef") && p.defOff == 0x58);
}

std::vector<uint8_t> RandomGraph(const Templates& t, Rng& r, uint64_t* graphId) {
  const RawGraph& T = *t.g;
  RawGraph g;
  g.typeHash = T.typeHash;
  g.blob = T.blob;
  g.relocs = T.relocs;
  std::set<uint64_t> used;
  auto newId = [&] {
    uint64_t v;
    do v = r.next();
    while (!v || used.count(v));
    used.insert(v);
    return v;
  };
  auto align = [&] {
    while (g.blob.size() % 16) g.blob.push_back(0);
  };
  // Composition: one start, the tested classes, the producers they pull, the rest of Peter's classes now and then.
  std::vector<uint32_t> classes;
  auto add = [&](const char* name, uint32_t lo, uint32_t hi) {
    const uint32_t n = lo + r.u(hi - lo + 1);
    for (uint32_t i = 0; i < n; ++i) classes.push_back(C(name));
  };
  add("WAMStartSelectionNodeDef", 1, 1);
  add("WAMActionNodeDef", 2, 6);
  add("WAMHeroMacroAttackTypeNodeDef", 1, 2);
  add("WAMButtonTypeNodeDef", 1, 2);
  add("WAMHeroLocationTypeNodeDef", 1, 2);
  add("OrSignalNodeDef", 1, 3);
  add("CheckBoolNodeDef", 1, 2);
  add("WAMTargetLocationTypeNodeDef", 1, 2);
  add("WAMSelfNodeDef", 1, 2);
  add("WAMTargetNodeDef", 1, 2);
  add("WAMHasComboTagNodeDef", 1, 3);
  add("WAMCheckNamedInsertNodeDef", 1, 2);
  add("CompareFloatsNodeDef", 1, 3);
  add("WAMTargetDistanceXZNodeDef", 1, 2);
  add("WAMTargetHeightAboveGroundNodeDef", 1, 1);
  add("WAMHeightAboveGroundNodeDef", 1, 1);
  add("WAMAttackDescentHeightNodeDef", 1, 1);
  add("WAMCollisionFeatureNodeDef", 1, 2);
  add("WAMComboDepthNodeDef", 1, 2);
  add("WAMTargetStateNodeDef", 1, 2);
  add("WAMIsBehindTargetNodeDef", 1, 1);
  add("WAMStickInputNodeDef", 1, 1);
  add("WAMComboTagOutNodeDef", 2, 6);
  add("WAMAnimVarietyOutputNodeDef", 1, 4);
  add("FloatOutNodeDef", 1, 3);
  add("StringOutNodeDef", 1, 3);
  add("BooleanOutNodeDef", 1, 2);
  for (const auto& [cls, list] : t.byClass)
    if (r.chance(30)) classes.push_back(cls);
  for (size_t i = classes.size(); i > 1; --i) std::swap(classes[i - 1], classes[r.u(uint32_t(i))]);

  for (const uint32_t cls : classes) {
    const std::vector<int32_t>& list = t.byClass.at(cls);
    const RawNode& tn = T.nodes[list[r.u(uint32_t(list.size()))]];
    const uint32_t size = Type(cls).size;
    align();
    const uint32_t at = uint32_t(g.blob.size());
    g.blob.insert(g.blob.end(), T.blob.begin() + tn.at, T.blob.begin() + tn.at + size);
    for (uint32_t rl : T.relocs)
      if (rl >= tn.at && rl < tn.at + size) g.relocs.push_back(at + (rl - tn.at));
    RawNode n{cls, at, newId(), 0, uint32_t(g.plugs.size())};
    Put<uint64_t>(g.blob.data(), at + 8, n.id);
    auto dropReloc = [&](uint32_t pos) { g.relocs.erase(std::remove(g.relocs.begin(), g.relocs.end(), pos), g.relocs.end()); };
    const std::vector<ArrayMember> arrays = ArrayMembers(cls);
    // The template's plugs without its array elements, then each array regenerated, all in def offset order.
    std::vector<GraphPlug> plugs;
    for (uint32_t k = 0; k < tn.plugCount; ++k) {
      const GraphPlug& p = T.plugs[tn.firstPlug + k];
      if (p.element) continue;
      GraphPlug q = p;
      q.id = MayLeaveOut(cls, q) && r.chance(10) ? 0 : newId();
      Put<uint64_t>(g.blob.data(), at + q.defOff + 8, q.id);
      plugs.push_back(q);
    }
    for (const ArrayMember& a : arrays) {
      const uint32_t count = MaxElements(cls, a.off, r);
      dropReloc(at + a.off);
      Put<uint64_t>(g.blob.data(), at + a.off, 0);
      Put<uint32_t>(g.blob.data(), at + a.off + 8, count);
      if (!count) continue;
      align();
      const uint32_t arr = uint32_t(g.blob.size());
      auto it = t.element.find(a.plugType);
      for (uint32_t i = 0; i < count; ++i) {
        if (it != t.element.end())
          g.blob.insert(g.blob.end(), it->second.begin(), it->second.end());
        else
          g.blob.insert(g.blob.end(), a.elemSize, 0);
        GraphPlug q{a.field, a.off, 0, a.plugType, t.output.at(a.plugType), 1, uint16_t(a.elemSize - 0x18)};
        q.id = r.chance(10) ? 0 : newId();
        Put<uint64_t>(g.blob.data(), arr + i * a.elemSize + 8, q.id);
        plugs.push_back(q);
      }
      // (relocated: the array pointer is a blob offset in the file)
      Put<uint64_t>(g.blob.data(), at + a.off, arr);
      g.relocs.push_back(at + a.off);
    }
    std::stable_sort(plugs.begin(), plugs.end(), [](const GraphPlug& x, const GraphPlug& y) { return x.defOff < y.defOff; });
    n.plugCount = uint32_t(plugs.size());
    g.plugs.insert(g.plugs.end(), plugs.begin(), plugs.end());
    // Def fields the binds and handlers read.
    uint8_t* d = g.blob.data() + at;
    if (cls == C("WAMActionNodeDef")) {
      if (r.chance(50)) d[0x451] = uint8_t(r.chance(50) ? r.u(2) : r.next());
      if (r.chance(50)) Put<uint32_t>(d, 0x454, r.chance(70) ? r.u(4) : uint32_t(r.next()));
      if (r.chance(50)) Put<uint32_t>(d, 0x1d4, uint32_t(r.next()));
      if (r.chance(60)) {
        const uint32_t count = r.u(9);
        dropReloc(at + 0x220);
        Put<uint64_t>(g.blob.data(), at + 0x220, 0);
        Put<uint32_t>(g.blob.data(), at + 0x228, count);
        if (count) {
          align();
          const uint32_t arr = uint32_t(g.blob.size());
          for (uint32_t i = 0; i < count; ++i) {
            const int32_t tag = r.chance(20) ? -1 - int32_t(r.u(1000)) : int32_t(r.u(64));
            g.blob.insert(g.blob.end(), (const uint8_t*)&tag, (const uint8_t*)&tag + 4);
          }
          Put<uint64_t>(g.blob.data(), at + 0x220, arr);
          g.relocs.push_back(at + 0x220);
        }
      }
    } else if (cls == C("WAMTargetStateNodeDef")) {
      if (r.chance(50)) Put<uint32_t>(d, 0x48, uint32_t(r.next()));
    } else if (cls == C("WAMComboTagOutNodeDef")) {
      if (r.chance(30)) d[0x19] = uint8_t(r.chance(50) ? 1 : r.next());
      if (r.chance(50)) Put<int32_t>(d, 0x48, r.chance(80) ? int32_t(r.u(0x200)) - 2 : int32_t(r.next()));
    } else if (cls == C("WAMAnimVarietyOutputNodeDef")) {
      if (r.chance(30)) d[0x19] = uint8_t(r.chance(50) ? 1 : r.next());
      if (r.chance(50)) {
        for (uint32_t k = 0x68; k < 0x98; ++k) d[k] = uint8_t(r.next());
        if (r.chance(30)) {
          dropReloc(at + 0x48);
          Put<uint64_t>(d, 0x48, 0);
        }
      }
    }
    g.nodes.push_back(n);
  }
  // Connections: each input from an output of its value type (no input has two sources), some dead ones.
  std::map<uint32_t, std::vector<uint64_t>> outs;
  for (const GraphPlug& p : g.plugs)
    if (p.output && p.id) outs[ValueType(p.type)].push_back(p.id);
  for (const GraphPlug& p : g.plugs) {
    if (p.output || !p.id) continue;
    auto it = outs.find(ValueType(p.type));
    if (it != outs.end() && r.chance(75))
      g.conns.emplace_back(it->second[r.u(uint32_t(it->second.size()))], p.id);
    else if (r.chance(5))
      g.conns.emplace_back(r.next() | 1, p.id);
  }
  for (int i = 0; i < 3; ++i)
    if (r.chance(30) && !outs[kSignal].empty()) g.conns.emplace_back(outs[kSignal][r.u(uint32_t(outs[kSignal].size()))], r.next() | 1);
  *graphId = r.next();
  return Serialize(g);
}

// ---- fake game state the exe reads -------------------------------------------------------------------------------
constexpr uint32_t kActors = 12;
alignas(16) uint8_t g_actors[kActors][0xc0];  // the actor table (0xc0bec50 / count 0xc0bec6c)
alignas(16) uint8_t g_xforms[kActors][0x40];
constexpr uint32_t kMoves = 6;
alignas(16) uint8_t g_moves[kMoves][0x100];
uint32_t g_moveHandles[kMoves];
alignas(16) uint8_t g_user[0x200], g_cfg[0x800];
const float kNoEntity[3] = {-1048576.0f, -1048576.0f, -1048576.0f};

uint32_t ActorHandle(uint32_t i) { return (Get<uint16_t>(g_actors[i], 8) & 0x7ffu) << 20 | (Get<uint32_t>(g_actors[i], 0xc) & 0xfffffu); }

// 0xfb5510(actor, x) stubbed in the original: the answer is chosen per case; the calls are logged.
bool g_nearAnswer = false;
std::vector<std::pair<uint64_t, uint32_t>> g_nearCalls;
MSABI bool s_near(uint64_t actor, float x) {
  g_nearCalls.emplace_back(actor, __builtin_bit_cast(uint32_t, x));
  return g_nearAnswer;
}

// The port's World over the same tables (the exe functions it stands for, per msm2/wam_graph.h).
std::vector<std::pair<uint64_t, uint32_t>> g_portNearCalls;
// The hero cache [ctx+0x08] the handlers read: +0x78 HeroCharacterManager (null or g_charMgr), +0xd0, +0x170 null.
alignas(16) uint8_t g_cache[0x400], g_charMgr[0x100];
int32_t g_kind = 0;
uint64_t g_kindArg = 0;
MSABI int32_t s_kind(uint64_t mgr) {
  g_kindArg = mgr;
  return g_kind;
}
// The hero's inventory for 0xfd8050: 0xf06f50's object (+0xc8 its inventory owner), 0x14b4290's inventory and its
// vf+0x178(item, 1).
alignas(16) uint8_t g_player[0x100], g_inv[0x10];
void* g_vtInv[0x40];
bool g_hasPlayer, g_hasInv, g_itemAnswer;
std::vector<std::pair<uint64_t, uint32_t>> g_itemCalls, g_portItemCalls;
MSABI void* s_player() { return g_hasPlayer ? g_player : nullptr; }
MSABI void* s_inventory() { return g_hasInv ? g_inv : nullptr; }
MSABI uint8_t s_hasItem(void*, int64_t item, uint32_t n) {
  g_itemCalls.emplace_back(uint64_t(item), n);
  return g_itemAnswer;
}
// The actors' anim drivers for 0xfd7ab0 (0x3258070, stubbed).
bool g_driverAnswer;
std::vector<std::pair<uint64_t, uint32_t>> g_driverCalls, g_portDriverCalls;
MSABI uint8_t s_driver(void* actor, uint32_t hash, uint8_t one) {
  if (one != 1) throw std::logic_error("0x3258070: its third argument is not 1");
  g_driverCalls.emplace_back(uint64_t(actor), hash);
  return g_driverAnswer;
}
struct OracleWorld final : World {
  bool DriverExists(uint64_t a, uint32_t hash) override {
    g_portDriverCalls.emplace_back(a, hash);
    return g_driverAnswer;
  }
  bool HasItem(int64_t item) override {
    if (!g_hasPlayer || !Get<uint64_t>(g_player, 0xc8) || !g_hasInv) return false;
    g_portItemCalls.emplace_back(uint64_t(item), 1u);
    return g_itemAnswer;
  }
  int32_t CharacterKind() override { return Get<const uint8_t*>(g_cache, 0x78) ? g_kind : -1; }
  bool TargetNearGround(uint64_t a, float x) override {
    g_portNearCalls.emplace_back(a, __builtin_bit_cast(uint32_t, x));
    return g_nearAnswer;
  }
  uint64_t ActorOf(uint32_t h) override {  // 0x28a8970
    const uint32_t gen = h >> 20 & 0x7ff, idx = h & 0xfffff;
    const ts::PeImage& e = ts::Oracle::get().exe;
    if (!gen || idx >= e.ref<uint32_t>(0xc0bec6c)) return 0;
    const uint64_t rec = e.ref<uint64_t>(0xc0bec50) + uint64_t(idx) * 0xc0;
    return Get<uint16_t>(reinterpret_cast<const uint8_t*>(rec), 8) == gen ? rec : 0;
  }
  uint32_t HandleOf(uint64_t a) override {
    const auto* p = reinterpret_cast<const uint8_t*>(a);
    return (Get<uint16_t>(p, 8) & 0x7ffu) << 20 | (Get<uint32_t>(p, 0xc) & 0xfffffu);
  }
  bool ActorPosition(uint64_t a, float out[3]) override {  // 0x378800
    if (!a) return false;
    const uint8_t* x = Get<const uint8_t*>(reinterpret_cast<const uint8_t*>(a), 0);
    std::memcpy(out, x ? x + 0x30 : reinterpret_cast<const uint8_t*>(kNoEntity), 12);
    return true;
  }
  const uint8_t* Move(uint32_t h) override {  // 0xfbe2c0
    const ts::PeImage& e = ts::Oracle::get().exe;
    if (!h || (h >> 8) != e.ref<uint32_t>(0x99c9bb8 + (h & 0xff) * 0x10)) return nullptr;
    return reinterpret_cast<const uint8_t*>(e.ref<uint64_t>(0x99c9bb0 + (h & 0xff) * 0x10));
  }
};

void RandomWorld(Rng& r) {
  ts::PeImage& e = const_cast<ts::PeImage&>(ts::Oracle::get().exe);
  for (uint32_t i = 0; i < kActors; ++i) {
    for (auto& b : g_actors[i]) b = uint8_t(r.next());
    Put<uint16_t>(g_actors[i], 8, uint16_t(1 + r.u(0x7ff)));
    Put<uint32_t>(g_actors[i], 0xc, r.chance(90) ? i : uint32_t(r.next()));
    for (int k = 0; k < 3; ++k) Put<float>(g_xforms[i], 0x30 + 4 * k, r.chance(90) ? r.uni(-40.0f, 40.0f) : r.f(1e4f));
    Put<const uint8_t*>(g_actors[i], 0, r.chance(10) ? nullptr : g_xforms[i]);
  }
  e.ref<uint64_t>(0xc0bec50) = reinterpret_cast<uint64_t>(g_actors);
  e.ref<uint32_t>(0xc0bec6c) = kActors - 2;  // the last two are past the table's count
  for (uint32_t i = 0; i < 256; ++i) e.ref<uint64_t>(0x99c9bb0 + i * 0x10) = 0, e.ref<uint32_t>(0x99c9bb8 + i * 0x10) = 0;
  for (uint32_t i = 0; i < kMoves; ++i) {
    for (auto& b : g_moves[i]) b = uint8_t(r.next());
    Put<int32_t>(g_moves[i], 0xd8, r.chance(80) ? int32_t(r.u(20)) - 2 : int32_t(r.next()));
    Put<uint32_t>(g_moves[i], 0xdc, r.chance(50) ? 0xabc0u + r.u(3) : uint32_t(r.next()));
    const uint32_t idx = 1 + i * 37, key = 1 + r.u(0xffffff);
    e.ref<uint64_t>(0x99c9bb0 + idx * 0x10) = reinterpret_cast<uint64_t>(g_moves[i]);
    e.ref<uint32_t>(0x99c9bb8 + idx * 0x10) = key;
    g_moveHandles[i] = key << 8 | idx;
  }
}

// ---- the MSM2 model of the port's instance -----------------------------------------------------------------------
constexpr size_t kEntry = 0x28, kSig = 0x50, kOwner = 0x20;

struct Mirror {
  const Graph* g = nullptr;
  Instance* in = nullptr;
  std::vector<uint8_t> entries, sigs, owners;
  std::vector<uint64_t> mapKeys;
  std::vector<uint32_t> mapValues;
  std::vector<uint8_t> chunksSrc, chunksDst;
  alignas(16) uint8_t I[0x140] = {}, G[0x130] = {}, D[0x170] = {};
  std::vector<uint64_t> ring, startList, actionList;
  // The port's facts per plug / signal.
  std::vector<int32_t> plugSig, plugNode;
  std::vector<uint32_t> sigType, sigSize;
  std::vector<uint8_t*> sigValue;
  std::vector<uint8_t> sigPrivate, sigElementPrivate;
  std::vector<int32_t> sigPrimaryPlug;
  std::unordered_map<uint64_t, int32_t> plugById;
  uint32_t handle(int32_t plug) const { return in->HandleOfPlug(uint32_t(plug)); }
  int32_t sigOfHandle(uint32_t h) const { return h ? Get<int32_t>(entries.data() + h * kEntry, 4) : -1; }
};
Mirror* g_mirror;

void BuildMultimap(std::vector<uint8_t>& chunks, uint8_t* map, const std::vector<std::pair<uint64_t, uint64_t>>& kv) {
  constexpr uint32_t bits = 6, buckets = 1u << bits;
  std::vector<std::array<uint8_t, 0x100>> c(buckets);
  for (auto& x : c) x.fill(0), Put<int32_t>(x.data(), 0xf0, -1);
  for (const auto& [k, v] : kv) {
    uint32_t i = uint32_t(k & (buckets - 1));
    while (Get<uint32_t>(c[i].data(), 0xf8) == 15) {
      if (Get<int32_t>(c[i].data(), 0xf0) == -1) {
        c.emplace_back();
        c.back().fill(0);
        Put<int32_t>(c.back().data(), 0xf0, -1);
        Put<int32_t>(c[i].data(), 0xf0, int32_t(c.size() - 1));
      }
      i = uint32_t(Get<int32_t>(c[i].data(), 0xf0));
    }
    const uint32_t n = Get<uint32_t>(c[i].data(), 0xf8);
    Put<uint64_t>(c[i].data(), 0x10 * n, k);
    Put<uint64_t>(c[i].data(), 0x10 * n + 8, v);
    Put<uint32_t>(c[i].data(), 0xf8, n + 1);
  }
  chunks.resize(c.size() * 0x100);
  for (size_t i = 0; i < c.size(); ++i) std::memcpy(chunks.data() + i * 0x100, c[i].data(), 0x100);
  Put<uint32_t>(map, 0x10, bits);
  Put<uint8_t*>(map, 0x20, chunks.data());
}

MSABI void s_pull(uint8_t* node, uint64_t plug);
const void* g_pullTable[2] = {nullptr, reinterpret_cast<const void*>(&s_pull)};

std::unique_ptr<Mirror> BuildMirror(const Graph& g, Instance& in) {
  auto m = std::make_unique<Mirror>();
  m->g = &g;
  m->in = &in;
  const size_t np = g.plugs.size();
  // The port's signal numbering (graph.cpp: pass 1 outputs, pass 2 inputs: a connected source or a private signal).
  m->plugSig.assign(np, -1);
  m->plugNode.assign(np, -1);
  std::unordered_map<uint64_t, int32_t> sourceOf;
  int32_t nsig = 0;
  for (size_t i = 0; i < g.nodes.size(); ++i)
    for (uint32_t k = 0; k < g.nodes[i].plugCount; ++k) {
      const int32_t p = int32_t(g.nodes[i].firstPlug + k);
      m->plugNode[p] = int32_t(i);
      if (!g.plugs[p].output) continue;
      m->plugSig[p] = nsig++;
      m->sigPrimaryPlug.push_back(p);
      m->sigPrivate.push_back(0);
      m->sigElementPrivate.push_back(0);
      if (g.plugs[p].id)
        for (const auto& [src, dst] : g.conns)
          if (src == g.plugs[p].id) sourceOf[dst] = m->plugSig[p];
    }
  for (size_t i = 0; i < g.nodes.size(); ++i)
    for (uint32_t k = 0; k < g.nodes[i].plugCount; ++k) {
      const int32_t p = int32_t(g.nodes[i].firstPlug + k);
      if (g.plugs[p].output) continue;
      auto it = g.plugs[p].id ? sourceOf.find(g.plugs[p].id) : sourceOf.end();
      if (it != sourceOf.end()) {
        m->plugSig[p] = it->second;
      } else {
        m->plugSig[p] = nsig++;
        m->sigPrimaryPlug.push_back(-1);
        m->sigPrivate.push_back(1);
        m->sigElementPrivate.push_back(g.plugs[p].element);
      }
    }
  m->sigType.assign(nsig, 0);
  m->sigSize.assign(nsig, 0);
  m->sigValue.assign(nsig, nullptr);
  for (size_t p = 0; p < np; ++p) {
    const int32_t s = m->plugSig[p];
    uint8_t* v = in.ValueOf(m->handle(int32_t(p)));
    if (m->sigValue[s] && m->sigValue[s] != v) throw std::logic_error("oracle: the port's signals are not numbered as modelled");
    m->sigValue[s] = v;
    if (g.plugs[p].output || m->sigPrivate[s]) m->sigType[s] = ValueType(g.plugs[p].type);
    m->sigSize[s] = std::max<uint32_t>(m->sigSize[s], g.plugs[p].valueSize);
    if (g.plugs[p].id) m->plugById[g.plugs[p].id] = int32_t(p);
  }
  // (The private signals of one array's unconnected elements share the def's value object, graph.cpp.)
  for (int32_t a = 0; a < nsig; ++a)
    for (int32_t b = a + 1; b < nsig && b < a + 64; ++b)
      if (m->sigValue[a] == m->sigValue[b] && !(m->sigElementPrivate[a] && m->sigElementPrivate[b])) throw std::logic_error("oracle: two port signals share a value");
  // Graph record, instance, data object.
  Put<uint64_t>(m->G, 8, g.id);
  std::vector<std::pair<uint64_t, uint64_t>> bySrc, byDst;
  for (const auto& [s, d] : g.conns) bySrc.emplace_back(s, d), byDst.emplace_back(d, s);
  BuildMultimap(m->chunksSrc, m->G + 0x108, bySrc);
  BuildMultimap(m->chunksDst, m->G + 0xe0, byDst);
  Put<uint8_t*>(m->I, 0, m->G);
  const uint32_t cap = uint32_t(2 * np + 7);
  m->mapKeys.assign(cap, 0);
  m->mapValues.assign(cap, 0);
  for (size_t p = 0; p < np; ++p) {
    const uint64_t key = g.plugs[p].id;
    if (!key) continue;
    const uint64_t h = key * 0x9e3779b1ull;
    uint32_t i = (uint32_t(h >> 32) ^ uint32_t(h)) % cap;
    while (m->mapKeys[i]) i = (i + 1) % cap;
    m->mapKeys[i] = key;
    m->mapValues[i] = m->handle(int32_t(p));
  }
  Put<uint64_t*>(m->I, 0x10, m->mapKeys.data());
  Put<uint32_t*>(m->I, 0x18, m->mapValues.data());
  Put<uint32_t>(m->I, 0x24, cap);
  Put<uint32_t>(m->I, 0x30, 4);
  m->ring.assign(1024, 0);
  Put<uint64_t*>(m->I, 0xc8, m->ring.data());
  Put<uint32_t>(m->I, 0xd0, 8);
  Put<uint32_t>(m->I, 0xd4, 1024);
  Put<uint8_t*>(m->I, 0x118, m->D);
  m->startList.assign(4096, 0);
  m->actionList.assign(4096, 0);
  Put<uint64_t*>(m->D, 0xd8, m->startList.data());
  Put<int32_t>(m->D, 0xe8, 4096 * 2);  // 4-byte handles
  Put<uint64_t*>(m->D, 0x148, m->actionList.data());
  Put<int32_t>(m->D, 0x158, 4096);
  // Owners, signals, entries.
  auto& nodes = Binder::nodes(in);
  m->owners.assign(g.nodes.size() * kOwner, 0);
  for (size_t i = 0; i < g.nodes.size(); ++i) {
    uint8_t* o = m->owners.data() + i * kOwner;
    Put<uint8_t*>(o, 0, g.nodes[i].def);
    Put<uint8_t*>(o, 8, nodes[i].get());
    Put<uint8_t*>(o, 0x18, m->I);
    if (nodes[i]) Put<uint8_t*>(nodes[i].get(), 8, m->I);  // the port does not read its runtime nodes' +8
  }
  m->entries.assign((np + 1) * kEntry, 0);
  Put<uint32_t>(m->entries.data(), 0, 0xfff00000u);  // handle 0: no entry
  m->sigs.assign(size_t(nsig) * kSig, 0);
  for (int32_t s = 0; s < nsig; ++s) {
    uint8_t* sg = m->sigs.data() + size_t(s) * kSig;
    Put<uint32_t>(sg, 0, m->sigType[s]);
    Put<uint32_t>(sg, 4, m->sigPrivate[s] ? 0xau : 0u);
    if (m->sigPrimaryPlug[s] >= 0) Put<uint8_t*>(sg, 8, m->entries.data() + m->handle(m->sigPrimaryPlug[s]) * kEntry);
    Put<uint8_t*>(sg, 0x48, m->sigValue[s]);
  }
  for (size_t p = 0; p < np; ++p) {
    const uint32_t h = m->handle(int32_t(p));
    if (h == 0 || h > np) throw std::logic_error("oracle: a port handle out of range");
    uint8_t* e = m->entries.data() + h * kEntry;
    Put<uint32_t>(e, 0, h);
    Put<int32_t>(e, 4, m->plugSig[p]);  // (+4 unused by the runtime: the port signal, for decoding)
    Put<uint8_t*>(e, 8, m->owners.data() + m->plugNode[p] * kOwner);
    Put<uint8_t*>(e, 0x10, m->sigs.data() + size_t(m->plugSig[p]) * kSig);
    Put<const void*>(e, 0x18, g_pullTable);
    Put<uint64_t>(e, 0x20, g.plugs[p].id);
  }
  ts::PeImage& e = const_cast<ts::PeImage&>(ts::Oracle::get().exe);
  e.ref<uint64_t>(0x9f47170 + 0x40) = reinterpret_cast<uint64_t>(m->entries.data());
  e.ref<uint32_t>(0x9f47170 + 0x50) = uint32_t(np + 1);
  return m;
}

// ---- stubs -------------------------------------------------------------------------------------------------------
int g_locks, g_lockErrors;
MSABI void s_lockEnter(uint8_t* cs) {
  if (cs != g_mirror->I + 0xe8) g_lockErrors++;
  g_locks++;
}
MSABI void s_lockLeave(uint8_t* cs) {
  if (cs != g_mirror->I + 0xe8) g_lockErrors++;
  g_locks--;
}
uint32_t g_lastType;
MSABI bool s_isA(uint32_t q) { return IsA(g_lastType, q); }
alignas(16) uint8_t g_typeObj[0x100];
MSABI uint8_t* s_typeLookup(void*, uint32_t hash) {
  g_lastType = hash;
  return g_typeObj;
}
// 0x435eb30 WAMAnimVarietyPlug::operator=: AnimName / ReactAnimName assigned when the source has them (the
// string's 0x10 bytes: by reference here), Category, RandomWeight, RequireReactAnimExists, the exclusion flags,
// RequiredSpace, +0x50.
MSABI uint8_t* s_animCopy(uint8_t* dst, const uint8_t* src) {
  auto resolve = [](const uint8_t* field) {
    int64_t v = Get<int64_t>(field, 0);
    return v < 0 ? int64_t(int32_t(v)) + int64_t(reinterpret_cast<uintptr_t>(field)) : v;
  };
  if (resolve(src + 8)) std::memcpy(dst + 8, src + 8, 0x10);
  if (resolve(src + 0x18)) std::memcpy(dst + 0x18, src + 0x18, 0x10);
  std::memcpy(dst + 0x28, src + 0x28, 9);
  std::memcpy(dst + 0x40, src + 0x40, 9);
  std::memcpy(dst + 0x4c, src + 0x4c, 5);
  return dst;
}
// Producers pulled (2bc23d0 -> the signal's primary entry): logged, then the original handler of that entry.
std::vector<std::pair<int32_t, uint32_t>> g_pulls;
int g_pullErrors;
MSABI void s_pull(uint8_t* node, uint64_t plug) {
  Mirror& m = *g_mirror;
  auto it = plug ? m.plugById.find(plug) : m.plugById.end();
  if (it == m.plugById.end()) {
    g_pullErrors++;
    return;
  }
  const int32_t p = it->second, ni = m.plugNode[p];
  const HandlerInfo* hi = FindHandler(m.g->nodes[ni].cls, m.g->plugs[p].field);
  g_pulls.emplace_back(ni, hi ? hi->rva : 0u);
  if (!hi) return;
  if (hi->f1) {
    ts::Oracle::get().fn<MSABI void (*)(uint8_t*, uint64_t)>(hi->rva)(node, plug);
  } else {
    ts::Oracle::get().fn<MSABI void (*)(const uint8_t*, uint8_t*, uint64_t)>(hi->rva)(m.g->nodes[ni].def, m.I, plug);
  }
}

void Install() {
  ts::PeImage& e = const_cast<ts::PeImage&>(ts::Oracle::get().exe);
  e.ref<const void*>(0x529a6c8) = reinterpret_cast<const void*>(&s_lockEnter);  // 0x3083150's import
  e.ref<const void*>(0x529a6c0) = reinterpret_cast<const void*>(&s_lockLeave);  // 0x3083340's import
  e.patch_jump(0x30bc390, reinterpret_cast<const void*>(&s_typeLookup));
  Put<const void*>(g_typeObj, 0xf8, reinterpret_cast<const void*>(&s_isA));
  e.patch_jump(0x435eb30, reinterpret_cast<const void*>(&s_animCopy));
  e.patch_jump(0xfb5510, reinterpret_cast<const void*>(&s_near));
  e.patch_jump(0x1069280, reinterpret_cast<const void*>(&s_kind));
  e.patch_jump(0xf06f50, reinterpret_cast<const void*>(&s_player));
  e.patch_jump(0x3258070, reinterpret_cast<const void*>(&s_driver));
  e.patch_jump(0x14b4290, reinterpret_cast<const void*>(&s_inventory));
  g_vtInv[0x178 / 8] = reinterpret_cast<void*>(&s_hasItem);
  Put<void*>(g_inv, 0, g_vtInv);
  std::memcpy(&e.ref<float>(0xac3cc60), kNoEntity, 12);  // 0x378800's static, its guard passed (thread_setup)
}

// gs: the TEB whose TLS slot +0x160 (thread epoch of the static guards) is past every guard.
alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
void ThreadSetup() {
  const uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  *(int32_t*)(g_tls + 0x160) = 0x7fffffff;
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

// ---- cases -------------------------------------------------------------------------------------------------------
struct Stats {
  uint64_t cases = 0, bad = 0, fires = 0, pulls = 0, thrown = 0, outChanged = 0, valuesChanged = 0;
  uint64_t pass1Targets = 0, pass1Cleared = 0;  // Action: the multi-target pass added a target / cleared an entry's
};
std::map<std::string, Stats> g_stats;
uint64_t g_totalBad = 0;

bool g_show;  // details of this mismatch are printed (the first 3 of each function, 100 in all)
void Report(const std::string& what, const std::string& why, uint64_t gi, size_t node, uint64_t bad) {
  g_show = ++g_totalBad <= 100 && bad <= 3;
  if (g_show) std::fprintf(stderr, "graph %llu node %zu %s:%s\n", (unsigned long long)gi, node, what.c_str(), why.c_str());
}

void DumpDiff(const char* what, const uint8_t* a, const uint8_t* b, size_t n) {
  if (!g_show) return;
  int shown = 0;
  for (size_t k = 0; k + 4 <= n && shown < 12; k += 4)
    if (std::memcmp(a + k, b + k, 4)) {
      std::fprintf(stderr, "  %s +0x%03zx orig %08x port %08x\n", what, k, Get<uint32_t>(a, k), Get<uint32_t>(b, k));
      shown++;
    }
}

// Handles by the value type of their signal (connected or a non-element private input; for pulls), and all handles.
struct HandlePool {
  std::map<uint32_t, std::vector<uint32_t>> byType;  // pullable: no primary, or a primary with an id
  std::vector<uint32_t> all;
  std::vector<int32_t> actionNodes;
};
HandlePool MakePool(const Mirror& m) {
  HandlePool hp;
  for (size_t p = 0; p < m.g->plugs.size(); ++p) {
    const int32_t s = m.plugSig[p];
    hp.all.push_back(m.handle(int32_t(p)));
    if (m.sigElementPrivate[s]) continue;
    if (m.sigPrimaryPlug[s] >= 0 && !m.g->plugs[m.sigPrimaryPlug[s]].id) continue;  // no producer to pull
    hp.byType[m.sigType[s]].push_back(m.handle(int32_t(p)));
  }
  for (size_t i = 0; i < m.g->nodes.size(); ++i)
    if (m.g->nodes[i].cls == C("WAMActionNodeDef")) hp.actionNodes.push_back(int32_t(i));
  return hp;
}

// A fired slot: any handle or 0. A pulled slot: a handle of that value type (a producer that has an id).
uint32_t PickFire(Rng& r, const HandlePool& hp) { return r.chance(10) ? 0u : hp.all[r.u(uint32_t(hp.all.size()))]; }
uint32_t PickPull(Rng& r, const HandlePool& hp, uint32_t type) {
  const std::vector<uint32_t>& v = hp.byType.at(type);
  return v[r.u(uint32_t(v.size()))];
}

uint32_t RandomActorHandle(Rng& r, bool validOnly) {
  if (!validOnly && r.chance(15)) return r.chance(50) ? 0u : uint32_t(r.next());
  const uint32_t i = r.u(kActors - 2);
  const uint32_t h = (Get<uint16_t>(g_actors[i], 8) & 0x7ffu) << 20 | i;  // (the table slot's handle)
  if (!validOnly && r.chance(10)) return h ^ 0x100000u;                   // a stale generation
  return h;
}

void RandomValue(Rng& r, uint8_t* v, uint32_t type, uint32_t size, const Context& ctx) {
  switch (type) {
    case kActor: {
      const uint32_t c = r.u(5);
      uint32_t h = c == 0 ? ActorHandle(0) : c == 1 && ctx.at<uint64_t>(0x78) ? ActorHandle(1) : RandomActorHandle(r, false);
      Put<uint32_t>(v, 8, h);
      break;
    }
    case kFloat: Put<float>(v, 8, r.f(50.0f)); break;
    case kTag: Put<int32_t>(v, 8, r.chance(85) ? int32_t(r.u(0x400)) - 3 : (r.chance(50) ? -1 : int32_t(0x80000000u | r.next()))); break;
    case kString: Put<uint32_t>(v, 0x14, r.chance(30) ? 0u : r.chance(60) ? 0xabc0u + r.u(3) : uint32_t(r.next())); break;
    case kBool: v[8] = uint8_t(r.chance(80) ? r.u(2) : r.next()); break;
    default:
      for (uint32_t k = 8; k < size + 0x0 && k < 0x60; ++k) v[k] = uint8_t(r.next());
      break;
  }
}

constexpr size_t kOutFront = 0x40, kOutSize = sizeof(Candidates) + 0x80;
struct OutBuf {
  alignas(16) uint8_t b[kOutFront + kOutSize];
  uint8_t* out() { return b + kOutFront; }
};

void RandomContext(Rng& r, Context& ctx, Mirror& m, bool pass1Safe) {
  for (auto& b : ctx.b) b = uint8_t(r.next());
  ctx.at<uint64_t>(0x00) = reinterpret_cast<uint64_t>(g_actors[0]);
  ctx.at<uint8_t*>(0x08) = g_cache;
  ctx.at<uint8_t*>(0x10) = g_user;
  ctx.at<uint8_t*>(0x18) = g_cfg;
  const uint32_t pass = r.u(10);
  ctx.at<int32_t>(0x20) = pass < 5 ? 0 : pass < 9 ? 1 : (r.chance(50) ? 2 : int32_t(r.next()));
  ctx.at<int32_t>(0x24) = r.pickEnum(7);
  ctx.at<int32_t>(0x34) = r.pickEnum(9);
  ctx.at<uint32_t>(0x3c) = r.chance(70) ? g_moveHandles[r.u(kMoves)] : r.chance(50) ? 0u : uint32_t(r.next());
  ctx.at<float>(0x58) = r.f(20.0f);
  for (size_t o = 0x5c; o <= 0x68; o += 4) ctx.at<float>(o) = r.chance(20) ? 0.0f : r.f(1.5f);
  if (r.chance(10)) ctx.at<float>(0x5c) = ctx.at<float>(0x60) = ctx.at<float>(0x64) = 0.0f;
  const bool target = r.chance(60);
  ctx.at<uint64_t>(0x78) = target ? reinterpret_cast<uint64_t>(g_actors[1]) : 0;
  ctx.at<uint32_t>(0x70) = ctx.at<int32_t>(0x20) == 1 || pass1Safe ? (r.chance(15) ? 0u : RandomActorHandle(r, true))
                                                                     : RandomActorHandle(r, false);
  ctx.at<int32_t>(0x98) = r.pickEnum(4);
  for (size_t o = 0xa0; o <= 0xb8; o += 4) ctx.at<float>(o) = r.f(o == 0xb4 ? 360.0f : 2.0f);
  ctx.at<uint32_t>(0xbc) = r.chance(20) ? 0u : uint32_t(r.next());
  for (size_t l : {0xcc, 0xd8, 0xe4}) {
    for (int k = 0; k < 2; ++k)
      ctx.at<uint32_t>(l + 4 * k) = r.chance(50) ? ctx.at<uint32_t>(0x70) : RandomActorHandle(r, true);
    ctx.at<int32_t>(l + 8) = r.chance(90) ? int32_t(r.u(4)) : -1;
  }
  for (int k = 0; k < 4; ++k) ctx.at<uint64_t>(0xf8 + 8 * k) = r.chance(40) ? m.g->id : r.next();
  ctx.at<int32_t>(0x118) = r.chance(90) ? int32_t(r.u(5)) : -1;
  ctx.at<int32_t>(0x13c) = 0;
}

void RandomOut(Rng& r, uint8_t* buf, size_t n, const HandlePool& hp, Mirror& m, uint8_t* self, bool pass1) {
  for (size_t k = 0; k < n; ++k) buf[k] = uint8_t(r.next());
  uint8_t* out = buf + kOutFront;
  auto& nodes = Binder::nodes(*m.in);
  const uint32_t cc = r.u(20);
  const int32_t count = cc < 5 ? 16 : cc == 5 ? -1 : cc == 6 ? 17 : int32_t(r.u(16));
  Put<int32_t>(out, 0x200, count);
  for (int i = 0; i < 17; ++i) {
    uint8_t* e = out + 0x20 * i;
    const uint32_t k = r.u(10);
    uint8_t* node = k < 3 ? self : k < 7 && !hp.actionNodes.empty() ? nodes[hp.actionNodes[r.u(uint32_t(hp.actionNodes.size()))]].get()
                                 : k < 8 ? nullptr : reinterpret_cast<uint8_t*>(r.next());
    if (i < 16) Put<uint8_t*>(e, 0, node);
    if (i < 16) Put<uint32_t>(e, 8, r.u(4));
    const int32_t have = r.chance(95) ? int32_t(r.u(3)) : (pass1 ? int32_t(r.u(3)) : (r.chance(50) ? -1 : 3));
    if (i < 16) Put<int32_t>(e, 0x14, have);
    for (int t = 0; t < 2 && i < 16; ++t) Put<uint32_t>(e, 0xc + 4 * t, pass1 ? RandomActorHandle(r, true) : RandomActorHandle(r, false));
  }
  Put<int32_t>(out, 0x248, r.chance(90) ? int32_t(r.u(9)) : r.chance(50) ? -1 : 9);
  out[0x291] = uint8_t(r.u(2));
}

struct Side {
  std::vector<int32_t> fires;
  std::vector<std::pair<int32_t, uint32_t>> pulls;
  std::vector<uint8_t> node, values;
  OutBuf out;
  Context ctx;
  bool threw = false;
  std::string what;
};

// Signals whose values a handler may touch: the node's plugs and its slot handles.
std::vector<int32_t> RelevantSignals(const Mirror& m, int32_t ni, const uint8_t* node, size_t size) {
  std::set<int32_t> s;
  const GraphNode& g = m.g->nodes[ni];
  for (uint32_t k = 0; k < g.plugCount; ++k) s.insert(m.plugSig[g.firstPlug + k]);
  for (size_t o = 0x28; node && o + 4 <= size; o += 4) {
    const uint32_t h = Get<uint32_t>(node, o);
    if (h && h <= m.g->plugs.size()) s.insert(m.sigOfHandle(h));
  }
  s.erase(-1);
  std::vector<int32_t> v;
  for (int32_t x : s)
    if (!m.sigElementPrivate[x]) v.push_back(x);
  return v;
}
void SaveValues(const Mirror& m, const std::vector<int32_t>& sigs, std::vector<uint8_t>& to) {
  to.clear();
  for (int32_t s : sigs) to.insert(to.end(), m.sigValue[s], m.sigValue[s] + m.sigSize[s]);
}
void LoadValues(const Mirror& m, const std::vector<int32_t>& sigs, const std::vector<uint8_t>& from) {
  size_t o = 0;
  for (int32_t s : sigs) std::memcpy(m.sigValue[s], from.data() + o, m.sigSize[s]), o += m.sigSize[s];
}

// The node's slots the handler reads, by class: (offset, kind) with kind 0 a fired signal, else the pulled value type.
struct Slot {
  uint32_t off, kind;
};
std::vector<Slot> Slots(uint32_t cls) {
  auto fires = [](uint32_t from, uint32_t n) {
    std::vector<Slot> v;
    for (uint32_t i = 0; i < n; ++i) v.push_back({from + 4 * i, 0});
    return v;
  };
  if (cls == C("WAMHeroMacroAttackTypeNodeDef")) return fires(0x28, 8);
  if (cls == C("WAMButtonTypeNodeDef")) return fires(0x28, 6);
  if (cls == C("WAMHeroLocationTypeNodeDef")) return fires(0x28, 5);
  if (cls == C("WAMTargetLocationTypeNodeDef") || cls == C("WAMCollisionFeatureNodeDef")) return fires(0x28, 4);
  if (cls == C("WAMTargetStateNodeDef")) return fires(0x28, 3);
  if (cls == C("WAMIsBehindTargetNodeDef") || cls == C("WAMStickInputNodeDef")) return fires(0x28, 2);
  if (cls == C("CompareFloatsNodeDef")) return {{0x28, kFloat}, {0x2c, kFloat}, {0x30, 0}, {0x34, 0}, {0x38, 0}};
  if (cls == C("WAMHasComboTagNodeDef")) return {{0x6c, kActor}, {0x70, 0}, {0x74, 0}, {0x78, 0}};
  if (cls == C("WAMComboDepthNodeDef")) return {{0x6c, kString}};
  if (cls == C("WAMCheckNamedInsertNodeDef")) return {{0x28, kString}, {0x2c, 0}};
  if (cls == C("WAMSelfNodeDef") || cls == C("WAMTargetNodeDef")) return {{0x28, kActor}};
  if (cls == C("WAMTargetDistanceXZNodeDef") || cls == C("WAMTargetHeightAboveGroundNodeDef") ||
      cls == C("WAMHeightAboveGroundNodeDef") || cls == C("WAMAttackDescentHeightNodeDef"))
    return {{0x28, kFloat}};
  return {};
}

void RandomSlots(Rng& r, uint8_t* node, uint32_t cls, const HandlePool& hp) {
  const bool producer = cls == C("WAMSelfNodeDef") || cls == C("WAMTargetNodeDef") || cls == C("WAMTargetDistanceXZNodeDef") ||
                        cls == C("WAMTargetHeightAboveGroundNodeDef") || cls == C("WAMHeightAboveGroundNodeDef") ||
                        cls == C("WAMAttackDescentHeightNodeDef");
  for (const Slot& s : Slots(cls)) {
    if (s.kind == 0) {
      if (r.chance(40)) Put<uint32_t>(node, s.off, PickFire(r, hp));
    } else if (producer) {
      // The producer writes its own output: keep it, or another output of its type.
      if (r.chance(20)) Put<uint32_t>(node, s.off, PickPull(r, hp, s.kind));
    } else if (r.chance(40)) {
      Put<uint32_t>(node, s.off, PickPull(r, hp, s.kind));
    }
  }
  if (cls == C("WAMHasComboTagNodeDef") && r.chance(40)) {
    const uint32_t n = r.chance(20) ? 16 : r.u(17);
    Put<uint32_t>(node, 0x68, n);
    for (uint32_t i = 0; i < n; ++i) Put<uint32_t>(node, 0x28 + 4 * i, PickPull(r, hp, kTag));
  }
  if (cls == C("WAMComboDepthNodeDef") && r.chance(40)) {
    const uint32_t n = r.chance(20) ? 16 : r.u(17);
    Put<uint32_t>(node, 0x68, n);
    for (uint32_t i = 0; i < n; ++i) Put<uint32_t>(node, 0x28 + 4 * i, PickFire(r, hp));
  }
  if (cls == C("WAMComboDepthNodeDef") && r.chance(10)) {
    for (uint32_t i = 0; i < 16; ++i) Put<uint32_t>(node, 0x28 + 4 * i, PickFire(r, hp));
  }
}

// One handler case on node ni: random state, the original, then the port on the same state.
void HandlerCase(Rng& r, Mirror& m, const HandlePool& hp, int32_t ni, const HandlerInfo* hi, uint64_t plug, uint64_t gi) {
  Instance& in = *m.in;
  const GraphNode& gn = m.g->nodes[ni];
  uint8_t* node = Binder::nodes(in)[ni].get();
  const NodeClass* nc = FindClass(gn.cls);
  const size_t nsize = node ? nc->size : 0;
  Stats& st = g_stats[HandlerName(hi->rva)];
  // State.
  for (auto& b : g_user) b = uint8_t(r.next());
  Put<uint32_t>(g_user, 0xec, r.chance(30) ? (1u << r.u(14)) : uint32_t(r.next()) & (r.chance(50) ? 0x1e0eu : ~0u));
  Put<float>(g_user, 0x104, r.f(30.0f));
  Put<float>(g_cfg, 0x708, r.chance(80) ? r.uni(0.0f, 180.0f) : r.f(400.0f));
  Put<float>(g_cfg, 0x70c, r.chance(80) ? r.uni(0.0f, 180.0f) : r.f(400.0f));
  const bool isAction = hi->rva == 0xfd6f40;
  static Context ctx0;
  RandomContext(r, ctx0, m, isAction);
  const bool pass1 = ctx0.at<int32_t>(0x20) == 1;
  if (isAction && pass1)  // the targets' positions for the multi-target distances (edge floats, no entity)
    for (uint32_t i = 0; i < kActors; ++i) {
      for (int k = 0; k < 3; ++k) Put<float>(g_xforms[i], 0x30 + 4 * k, r.chance(85) ? r.uni(-40.0f, 40.0f) : r.f(1e4f));
      Put<const uint8_t*>(g_actors[i], 0, r.chance(10) ? nullptr : g_xforms[i]);
    }
  if (hi->rva == 0xfd8450) {  // the hero cache's character manager and its kind
    std::memset(g_cache, 0, sizeof g_cache);
    if (r.chance(80)) Put<const uint8_t*>(g_cache, 0x78, g_charMgr);
    g_kind = r.chance(40) ? 4 : r.chance(50) ? 1 : int32_t(r.next());
    if (r.chance(70)) ctx0.at<uint32_t>(0x54) &= ~0x2000u;
  }
  if (hi->rva == 0xfd7ab0) g_driverAnswer = r.chance(50);
  if (hi->rva == 0xfd8050) {  // the inventory and its answer
    g_hasPlayer = r.chance(85);
    Put<uint64_t>(g_player, 0xc8, r.chance(85) ? 1 : 0);
    g_hasInv = r.chance(85);
    g_itemAnswer = r.chance(50);
  }
  if (hi->rva == 0xfd89b0) {  // the target branch: WAMTarget flags and hero flags biased to the tested bits
    if (r.chance(30)) ctx0.at<uint64_t>(0x78) = 0;
    if (r.chance(70)) ctx0.at<uint32_t>(0xbc) &= 0x24007844u | uint32_t(r.next());
    if (r.chance(50)) ctx0.at<uint32_t>(0x54) = uint32_t(r.u(8));
    g_nearAnswer = r.chance(50);
  }
  std::vector<uint8_t> node0(node, node + nsize);
  // Def fields read by the handler: a scratch copy of the def.
  alignas(16) static uint8_t def[0x480];
  alignas(16) static uint8_t shape[0x40], shapeType[0x10];
  const uint8_t* realDef = node ? Get<uint8_t*>(node, 0x18) : nullptr;
  if (isAction || hi->rva == 0xfd8ba0) {
    std::memcpy(def, realDef, Type(gn.cls).size);
    if (isAction) {
      for (auto& b : shape) b = uint8_t(r.next());
      Put<float>(shape, 0x28, r.chance(70) ? r.uni(-2.0f, 30.0f) : r.f(100.0f));
      Put<float>(shape, 0x2c, r.chance(70) ? r.uni(-2.0f, 60.0f) : r.f(100.0f));
      Put<const uint8_t*>(def, 0x458, shape);
      const uint32_t k = r.u(4);
      Put<uint32_t>(shapeType, 8, k == 0 ? 0x28328ab0u : k == 1 ? 0x854215d0u : uint32_t(r.next()));
      Put<const uint8_t*>(def, 0x460, k == 3 ? nullptr : shapeType);
      Put<uint32_t>(node, 0xc0, r.chance(80) ? r.u(4) : uint32_t(r.next()));
      node[0xe0] = uint8_t(r.next());
    } else {
      Put<uint32_t>(def, 0x48, r.chance(30) ? 0u : uint32_t(r.next()));
    }
    Put<const uint8_t*>(node, 0x18, def);
  }
  if (node) RandomSlots(r, node, gn.cls, hp);
  OutBuf out0;
  RandomOut(r, out0.b, sizeof out0.b, hp, m, node, pass1);
  const std::vector<int32_t> sigs = RelevantSignals(m, ni, node, nsize);
  for (int32_t s : sigs)
    if (!m.sigPrivate[s] || r.chance(50)) RandomValue(r, m.sigValue[s], m.sigType[s], m.sigSize[s], ctx0);
  // Ties: CompareFloats inputs within / at / past 0.0001 (values and the producers' context fields), the behind angle
  // at its bounds, the stick exactly at the cone (cos 0 = 1 against a unit dot product).
  if (hi->rva == 0x3578480 && r.chance(40)) {
    const float x = r.chance(80) ? r.uni(-50.0f, 50.0f) : r.f(50.0f);
    const float deltas[] = {0.0f, 5e-5f, -5e-5f, 1e-4f, -1e-4f, 2e-4f, -2e-4f, 1e-3f, -1e-3f};
    auto near = [&] { return x + deltas[r.u(9)]; };
    ctx0.at<float>(0x58) = near(), ctx0.at<float>(0xac) = near(), ctx0.at<float>(0xb8) = near();
    Put<float>(g_user, 0x104, near());
    for (uint32_t off : {0x28u, 0x2cu}) {
      const int32_t sg = m.sigOfHandle(Get<uint32_t>(node, off));
      if (sg >= 0 && m.sigType[sg] == kFloat) Put<float>(m.sigValue[sg], 8, near());
    }
  }
  if (hi->rva == 0xfd8390 && r.chance(30)) {
    const float b = Get<float>(g_cfg, 0x70c);
    ctx0.at<float>(0xb4) = r.chance(50) ? 180.0f - b : b - 180.0f;
  }
  if (hi->rva == 0xfd88f0 && r.chance(25)) {
    Put<float>(g_cfg, 0x708, 0.0f);
    const uint32_t axis = r.u(3);
    const float sign = r.chance(50) ? 1.0f : -1.0f;
    for (uint32_t k = 0; k < 3; ++k) ctx0.at<float>(0x5c + 4 * k) = ctx0.at<float>(0xa0 + 4 * k) = k == axis ? sign : 0.0f;
    ctx0.at<float>(0x68) = 1.0f;
  }
  std::vector<uint8_t> nodeIn(node, node + nsize), vals0;
  SaveValues(m, sigs, vals0);

  // The original.
  Side o, p;
  OracleWorld world;
  g_nearCalls.clear();
  g_itemCalls.clear();
  g_portItemCalls.clear();
  g_driverCalls.clear();
  g_portDriverCalls.clear();
  // A combo depth with an unbound Name and a move: MSM2 binds every def plug (a plug the asset leaves out gets a
  // private signal with the def's default value, dev/wam-combo-1 in wam_graph_replay), so its Name is never unbound;
  // the port reads the def's plug there. Not comparable here (the original reads address 0x14).
  if (hi->rva == 0xfd79f0 && !Get<uint32_t>(node, 0x6c) && world.Move(ctx0.at<uint32_t>(0x3c))) return;
  // The same for the driver test's two inputs (the original reads address 8 / 0x14; the port the def's plugs).
  if (hi->rva == 0xfd7ab0 && (!Get<uint32_t>(node, 0x28) || !Get<uint32_t>(node, 0x34))) return;
  const bool expectThrow = hi->rva == 0xfd8450 && ((ctx0.at<uint32_t>(0x54) & 0x2000) ||
                                                   (world.CharacterKind() == 4 && (ctx0.at<uint8_t>(0xc0) & 1)));
  if (!expectThrow) {
    o.ctx = ctx0;
    o.out = out0;
    Put<Context*>(m.D, 0xa8, &o.ctx);
    Put<uint8_t*>(m.D, 0xb0, o.out.out());
    Put<uint32_t>(m.I, 0xd8, 0), Put<uint32_t>(m.I, 0xdc, 0), Put<uint32_t>(m.I, 0xe0, 0);
    g_pulls.clear();
    g_locks = g_lockErrors = g_pullErrors = 0;
    if (hi->f1)
      ts::Oracle::get().fn<MSABI void (*)(uint8_t*)>(hi->rva)(node);
    else
      ts::Oracle::get().fn<MSABI void (*)(const uint8_t*, uint8_t*, uint64_t)>(hi->rva)(gn.def, m.I, plug);
    const uint32_t n = Get<uint32_t>(m.I, 0xe0);
    for (uint32_t i = 0; i < n; ++i) o.fires.push_back(int32_t((m.ring[i] - reinterpret_cast<uint64_t>(m.sigs.data())) / kSig));
    o.pulls = g_pulls;
    o.node.assign(node, node + nsize);
    SaveValues(m, sigs, o.values);
    // Restore for the port.
    std::memcpy(node, nodeIn.data(), nsize);
    LoadValues(m, sigs, vals0);
  }
  // The port.
  p.ctx = ctx0;
  p.out = out0;
  Binder::ctx(in) = &p.ctx;
  Binder::out(in) = reinterpret_cast<Candidates*>(p.out.out());
  Binder::queue(in).clear();
  Binder::head(in) = 0;
  std::vector<Instance::Step> steps;
  in.trace = &steps;
  g_portNearCalls.clear();
  try {
    if (hi->f1)
      hi->f1(in, node);
    else
      hi->f0(in, gn, plug);
  } catch (const std::exception& e) {
    p.threw = true;
    p.what = e.what();
  }
  in.trace = nullptr;
  p.fires.assign(Binder::queue(in).begin(), Binder::queue(in).end());
  for (const Instance::Step& s : steps) p.pulls.emplace_back(s.node, s.fn);
  p.node.assign(node, node + nsize);
  SaveValues(m, sigs, p.values);
  // Leave the node and values as they were (the graph is reused), the def pointer restored.
  std::memcpy(node, node0.data(), nsize);
  LoadValues(m, sigs, vals0);

  st.cases++;
  std::string why;
  if (expectThrow) {
    if (!p.threw) why += " no-throw";
    else st.thrown++;
  } else {
    if (p.threw) why += std::string(" port threw: ") + p.what;
    if (o.fires != p.fires) why += " fires";
    if (o.pulls != p.pulls) why += " pulls";
    if (o.node != p.node) why += " node";
    if (o.values != p.values) why += " values";
    if (std::memcmp(o.out.b, p.out.b, sizeof o.out.b)) why += " out";
    if (std::memcmp(o.ctx.b, p.ctx.b, sizeof o.ctx.b)) why += " ctx";
    if (g_locks || g_lockErrors) why += " locks";
    if (g_pullErrors) why += " pull of an unknown plug";
    if (g_nearCalls != g_portNearCalls) why += " 0xfb5510 calls";
    if (g_itemCalls != g_portItemCalls) why += " inventory calls";
    if (g_driverCalls != g_portDriverCalls) why += " driver calls";
    st.fires += o.fires.size();
    st.pulls += o.pulls.size();
    st.outChanged += std::memcmp(o.out.b, out0.b, sizeof out0.b) != 0;
    st.valuesChanged += o.values != vals0;
    if (isAction && pass1)
      for (int i = 0; i < 16; ++i) {
        const int32_t was = Get<int32_t>(out0.out(), 0x20 * i + 0x14), now = Get<int32_t>(o.out.out(), 0x20 * i + 0x14);
        st.pass1Targets += now == was + 1;
        st.pass1Cleared += was > 0 && now == 0;
      }
  }
  if (!why.empty()) {
    st.bad++;
    Report(HandlerName(hi->rva), why, gi, size_t(ni), st.bad);
    if (g_show) {
      for (size_t k = 0; k < std::max(o.fires.size(), p.fires.size()); ++k)
        std::fprintf(stderr, "  fire[%zu] orig %d port %d\n", k, k < o.fires.size() ? o.fires[k] : -9, k < p.fires.size() ? p.fires[k] : -9);
      for (size_t k = 0; k < std::max(o.pulls.size(), p.pulls.size()); ++k)
        std::fprintf(stderr, "  pull[%zu] orig %d/%x port %d/%x\n", k, k < o.pulls.size() ? o.pulls[k].first : -9,
                     k < o.pulls.size() ? o.pulls[k].second : 0, k < p.pulls.size() ? p.pulls[k].first : -9,
                     k < p.pulls.size() ? p.pulls[k].second : 0);
      if (o.node.size() == p.node.size()) DumpDiff("node", o.node.data(), p.node.data(), o.node.size());
      if (o.values.size() == p.values.size()) DumpDiff("values", o.values.data(), p.values.data(), o.values.size());
      DumpDiff("out(-0x40)", o.out.b, p.out.b, sizeof o.out.b);
      std::fprintf(stderr, "  ctx pass %d target %08x actor %llx\n", ctx0.at<int32_t>(0x20), ctx0.at<uint32_t>(0x70),
                   (unsigned long long)ctx0.at<uint64_t>(0x78));
    }
  }
}

// One bind case on node ni: the original vf1 and the port's bind on fresh runtime nodes with the same bytes.
void BindCase(Rng& r, Mirror& m, int32_t ni, uint32_t rva, bool zero, uint64_t gi) {
  Instance& in = *m.in;
  const GraphNode& gn = m.g->nodes[ni];
  const NodeClass* nc = FindClass(gn.cls);
  Stats& st = g_stats[std::string("bind ") + Type(gn.cls).name.substr(0, Type(gn.cls).name.size() - 7) + " " +
                      [&] { char b[16]; std::snprintf(b, sizeof b, "0x%x", rva); return std::string(b); }()];
  const size_t size = nc ? nc->size : 0x28;
  std::vector<uint8_t> init(size + 0x80, 0);  // (+0x80: a write past the port's object size shows as a node mismatch)
  if (!zero) {
    for (auto& b : init) b = uint8_t(r.next());
    if (r.chance(60)) Put<uint32_t>(init.data(), 0x68, r.u(20));
    if (size >= 0xb8 && r.chance(60)) Put<uint32_t>(init.data(), 0xb4, r.u(40));
  }
  Put<uint8_t*>(init.data(), 8, m.I);
  Put<int32_t>(init.data(), 0x10, ni);
  Put<const uint8_t*>(init.data(), 0x18, gn.def);
  std::vector<uint8_t> bo = init, bp = init;
  const std::vector<int32_t> sigs = RelevantSignals(m, ni, nullptr, 0);
  std::vector<uint8_t> pristine, vals0, vo, vp;
  SaveValues(m, sigs, pristine);
  for (int32_t s : sigs)
    if (!zero) RandomValue(r, m.sigValue[s], m.sigType[s], m.sigSize[s], Context{});
  SaveValues(m, sigs, vals0);
  const int32_t actions0 = Get<int32_t>(m.D, 0x150), starts0 = Get<int32_t>(m.D, 0xe0);
  ts::Oracle::get().fn<MSABI void (*)(uint8_t*)>(rva)(bo.data());
  SaveValues(m, sigs, vo);
  LoadValues(m, sigs, vals0);
  const int32_t actions1 = Get<int32_t>(m.D, 0x150), starts1 = Get<int32_t>(m.D, 0xe0);
  auto& acts = Binder::actions(in);
  const size_t pacts0 = acts.size();
  const uint32_t start0 = Binder::start(in);
  std::string why;
  try {
    if (nc && nc->bind) nc->bind(in, bp.data(), ni, Binder::plugEntry(in));
  } catch (const std::exception& e) {
    why += std::string(" port threw: ") + e.what();
  }
  SaveValues(m, sigs, vp);
  LoadValues(m, sigs, pristine);
  st.cases++;
  if (bo != bp) why += " node";
  if (vo != vp) why += " values";
  // The action list (+0x148): the node appended, as the port's action list.
  const bool oAdded = actions1 == actions0 + 1 && m.actionList[actions0] == reinterpret_cast<uint64_t>(bo.data());
  const bool pAdded = acts.size() == pacts0 + 1 && acts.back() == bp.data();
  if (oAdded != pAdded || (actions1 != actions0) != (acts.size() != pacts0)) why += " action list";
  // The start list (+0xd8): the handle appended; the port's start signal.
  if (starts1 != starts0) {
    const uint32_t h = Get<uint32_t>(reinterpret_cast<uint8_t*>(m.startList.data()), 4 * size_t(starts0));
    if (Binder::start(in) != h) why += " start";
  } else if (Binder::start(in) != start0) {
    why += " start";
  }
  if (zero && Binder::nodes(in)[ni] && std::memcmp(bo.data(), Binder::nodes(in)[ni].get(), size)) why += " constructed node";
  Put<int32_t>(m.D, 0x150, actions0);
  Put<int32_t>(m.D, 0xe0, starts0);
  acts.resize(pacts0);
  Binder::start(in) = start0;
  if (!why.empty()) {
    st.bad++;
    Report("bind " + Type(gn.cls).name, why, gi, size_t(ni), st.bad);
    DumpDiff("node", bo.data(), bp.data(), bo.size());
    if (vo.size() == vp.size()) DumpDiff("values", vo.data(), vp.data(), vo.size());
  }
}

std::vector<uint8_t> ReadFile(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) throw std::runtime_error("cannot read " + p);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: wam_nodes_oracle <graph .twam> <reflect.tsv> [random graphs] [cases per node] [seed]\n");
    return 2;
  }
  const int graphs = argc > 3 ? std::atoi(argv[3]) : 300;
  const int reps = argc > 4 ? std::atoi(argv[4]) : 400;
  Rng r(argc > 5 ? std::strtoull(argv[5], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle::get();
  ThreadSetup();
  Install();
  LoadReflect(argv[2]);
  const std::vector<uint8_t> peter = ReadFile(argv[1]);
  const RawGraph raw = Parse(peter);
  const Templates tpl = MakeTemplates(raw);
  for (uint32_t t : {kSignal, kTiming, kVariety, kActor, kTag, kBool, kFloat, kString})
    for (uint32_t q : {kSignal, kTiming, kVariety, kActor, kTag, kBool, kFloat, kString})
      if (t != q && IsA(t, q)) std::printf("value type %08x is a %08x\n", t, q);
  RandomWorld(r);
  uint64_t bindCases = 0;
  for (int gi = 0; gi <= graphs; ++gi) {
    uint64_t id = kPeterGraph;
    const std::vector<uint8_t> file = gi == 0 ? peter : RandomGraph(tpl, r, &id);
    const Graph g(file, id);
    OracleWorld world;
    std::unique_ptr<Instance> in;
    try {
      in = std::make_unique<Instance>(g, world);
    } catch (const std::exception& e) {
      Report("instance", std::string(" port threw: ") + e.what(), uint64_t(gi), 0, 1);
      continue;
    }
    std::unique_ptr<Mirror> m = BuildMirror(g, *in);
    g_mirror = m.get();
    const HandlePool hp = MakePool(*m);
    if (gi % 8 == 0) RandomWorld(r);
    // Binds: every node of a tested class, zeroed and random runtime nodes.
    for (size_t i = 0; i < g.nodes.size(); ++i) {
      auto it = kBinds.find(g.nodes[i].cls);
      if (it == kBinds.end()) continue;
      for (int k = 0; k < 12; ++k, ++bindCases) BindCase(r, *m, int32_t(i), it->second, k < 2, uint64_t(gi));
    }
    // Handlers.
    for (size_t i = 0; i < g.nodes.size(); ++i) {
      const GraphNode& n = g.nodes[i];
      const HandlerInfo* hi = nullptr;
      uint64_t plug = 0;
      for (uint32_t k = 0; k < n.plugCount && !hi; ++k)
        if ((hi = FindHandler(n.cls, g.plugs[n.firstPlug + k].field))) plug = g.plugs[n.firstPlug + k].id;
      if (!hi || !kTestedHandlers.count(hi->rva)) continue;
      const int caseCount = gi == 0 ? reps * 4 : reps;
      for (int k = 0; k < caseCount; ++k) HandlerCase(r, *m, hp, int32_t(i), hi, plug, uint64_t(gi));
    }
    g_mirror = nullptr;
  }
  uint64_t cases = 0;
  for (const auto& [name, s] : g_stats) {
    std::printf("  %-44s %9llu cases %llu mismatches", name.c_str(), (unsigned long long)s.cases, (unsigned long long)s.bad);
    if (s.fires || s.pulls || s.thrown || s.outChanged || s.valuesChanged)
      std::printf("  (%llu fires, %llu pulls, %llu wrote the candidate list, %llu wrote values, %llu port throws checked)",
                  (unsigned long long)s.fires, (unsigned long long)s.pulls, (unsigned long long)s.outChanged,
                  (unsigned long long)s.valuesChanged, (unsigned long long)s.thrown);
    if (s.pass1Targets || s.pass1Cleared)
      std::printf(" (multi-target pass: %llu targets added, %llu entries cleared)", (unsigned long long)s.pass1Targets,
                  (unsigned long long)s.pass1Cleared);
    std::printf("\n");
    cases += s.cases;
  }
  std::printf("wam_nodes_oracle: %d graphs (Peter's + %d random), %llu cases (%llu bind), %llu mismatches\n", graphs + 1,
              graphs, (unsigned long long)cases, (unsigned long long)bindCases, (unsigned long long)g_totalBad);
  return g_totalBad ? 1 : 0;
}
