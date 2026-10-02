#include "gta/mv_network.h"

#include <algorithm>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace gta::mv {

[[noreturn]] static void fail(const std::string& m) {
  std::fprintf(stderr, "mv_network: %s\n", m.c_str());
  std::abort();
}

static uint32_t hex(const std::string& s) { return uint32_t(std::stoul(s, nullptr, 16)); }

static Value value(const std::string& s) {
  Value v;
  if (s == "-") return v;
  if (s[0] == '$') {
    v.kind = Value::Param;
    v.param = hex(s.substr(1));
  } else {
    v.kind = Value::Literal;
    v.lit = std::stof(s);
  }
  return v;
}

static Asset asset(const std::string& s) {
  Asset a;
  if (s == "-") return a;
  if (s[0] == '$') {
    a.kind = Asset::Param;
    a.param = hex(s.substr(1));
    return a;
  }
  auto c = s.find(':');
  if (c == std::string::npos) fail("bad asset " + s);
  a.kind = Asset::Literal;
  a.dict = hex(s.substr(0, c));
  a.name = hex(s.substr(c + 1));
  return a;
}

static Sync sync(const std::string& s) {
  if (s == "None") return Sync::None;
  if (s == "Tag") return Sync::Tag;
  if (s == "Phase") return Sync::Phase;
  fail("sync " + s);
}

static Influence influence(const std::string& s) {
  if (s == "None") return Influence::None;
  if (s == "Zero") return Influence::Zero;
  if (s == "One") return Influence::One;
  fail("influence " + s);
}

static NodeType nodeType(const std::string& s) {
  static const std::pair<const char*, NodeType> k[] = {
      {"State", NodeType::State}, {"StateMachine", NodeType::StateMachine},
      {"InlinedStateMachine", NodeType::InlinedStateMachine}, {"Tail", NodeType::Tail},
      {"Invalid", NodeType::Invalid}, {"Clip", NodeType::Clip}, {"Blend", NodeType::Blend},
      {"AddSubtract", NodeType::AddSubtract}, {"Merge", NodeType::Merge}, {"BlendN", NodeType::BlendN},
      {"Filter", NodeType::Filter}, {"Expression", NodeType::Expression}, {"SubNetwork", NodeType::SubNetwork},
      {"Frame", NodeType::Frame}, {"Pose", NodeType::Pose}, {"Identity", NodeType::Identity},
      {"Capture", NodeType::Capture}, {"Extrapolate", NodeType::Extrapolate}};
  for (auto& [n, t] : k)
    if (s == n) return t;
  fail("node type " + s);
}

Network Network::load(const std::string& path) {
  std::ifstream f(path);
  if (!f) fail("cannot open " + path);
  Network n;
  std::string line;
  std::getline(f, line);
  if (line != "mvn 1") fail(path + ": not an mvn 1 file");
  Transition* lastTrans = nullptr;
  auto node = [&](const std::string& s) -> Node& { return n.nodes.at(std::stoi(s)); };
  while (std::getline(f, line)) {
    std::istringstream ss(line);
    std::vector<std::string> t;
    for (std::string w; ss >> w;) t.push_back(w);
    const std::string& k = t[0];
    if (k == "flag") {
      n.flag_bit[hex(t[2])] = std::stoi(t[1]);
    } else if (k == "trigger") {
      n.trigger_bit[hex(t[2])] = std::stoi(t[1]);
    } else if (k == "root") {
      n.root = std::stoi(t[1]);
    } else if (k == "node") {
      if (std::stoul(t[1]) != n.nodes.size()) fail("node order");
      Node nd{};
      nd.type = nodeType(t[2]);
      nd.name = t[3] == "-" ? 0 : hex(t[3]);
      nd.index = std::stoi(t[4]);
      nd.owner = std::stoi(t[5]);
      n.nodes.push_back(nd);
    } else if (k == "child") {
      Node& p = node(t[1]);
      int c = std::stoi(t[3]);
      if (t[2] == "c") p.child = c;
      else if (t[2] == "c0") p.child0 = c;
      else if (t[2] == "c1") p.child1 = c;
      else if (t[2] == "fb") p.fallback = c;
      else fail("slot " + t[2]);
      n.nodes.at(c).parent = std::stoi(t[1]);
    } else if (k == "nchild") {
      int c = std::stoi(t[2]);
      node(t[1]).children.push_back({c, value(t[3]), asset(t[4])});
      n.nodes.at(c).parent = std::stoi(t[1]);
    } else if (k == "state") {
      int s = std::stoi(t[2]);
      node(t[1]).states.push_back(s);
      n.nodes.at(s).parent = std::stoi(t[1]);
    } else if (k == "initial") {
      node(t[1]).initial = std::stoi(t[2]);
    } else if (k == "entry") {
      node(t[1]).entry = hex(t[2]);
    } else if (k == "exit") {
      node(t[1]).exit = hex(t[2]);
    } else if (k == "trans") {
      Transition tr;
      tr.from = std::stoi(t[1]);
      tr.to = std::stoi(t[2]);
      tr.duration = std::stof(t[3]);
      tr.duration_param = t[4] == "-" ? 0 : hex(t[4]);
      if (t[5] == "SlowInSlowOut") tr.modifier = Modifier::SlowInSlowOut;
      else if (t[5] == "SlowIn") tr.modifier = Modifier::SlowIn;
      else if (t[5] == "SlowOut") tr.modifier = Modifier::SlowOut;
      else if (t[5] == "None") tr.modifier = Modifier::None;
      else fail("modifier " + t[5]);
      tr.sync = sync(t[6]);
      tr.tag_flags = std::stoul(t[7]);
      tr.filter = asset(t[8]);
      tr.detach = t[9] == "1";
      auto& v = n.nodes.at(tr.from).transitions;
      v.push_back(tr);
      lastTrans = &v.back();
    } else if (k == "cond") {
      Condition c{};
      const std::string& ty = t[1];
      if (ty == "flag" || ty == "trigger") {
        c.type = ty == "flag" ? CondType::Flag : CondType::Trigger;
        c.bit = std::stoi(t[2]);
        c.invert = t[3] == "1";
      } else if (ty == "timegt" || ty == "timelt") {
        c.type = ty == "timegt" ? CondType::TimeGt : CondType::TimeLt;
        c.a = std::stof(t[2]);
      } else if (ty == "inside" || ty == "outside") {
        c.type = ty == "inside" ? CondType::Inside : CondType::Outside;
        c.param = hex(t[2]);
        c.a = std::stof(t[3]);
        c.b = std::stof(t[4]);
      } else {
        static const std::pair<const char*, CondType> cmp[] = {{"gt", CondType::Gt},     {"ge", CondType::Ge},
                                                               {"lt", CondType::Lt},     {"le", CondType::Le},
                                                               {"event", CondType::Event}, {"boolexists", CondType::BoolExists},
                                                               {"booleq", CondType::BoolEq}};
        bool found = false;
        for (auto& [nm, ct] : cmp)
          if (ty == nm) c.type = ct, found = true;
        if (!found) fail("condition " + ty);
        c.param = hex(t[2]);
        c.a = std::stof(t[3]);
      }
      lastTrans->conds.push_back(c);
    } else if (k == "pair") {
      Node& p = node(t[1]);
      p.weight = value(t[2]);
      p.filter = asset(t[3]);
      p.sync = sync(t[4]);
      p.tag_flags = std::stoul(t[5]);
      p.infl0 = influence(t[6]);
      p.infl1 = influence(t[7]);
      p.merge_blend = t[8] == "1";
      p.immutable = uint8_t(std::stoi(t[9]));
    } else if (k == "blendn") {
      Node& p = node(t[1]);
      p.filter = asset(t[2]);
      p.sync = sync(t[3]);
      p.tag_flags = std::stoul(t[4]);
      p.zero_destination = t[5] == "1";
    } else if (k == "filter") {
      node(t[1]).filter = asset(t[2]);
    } else if (k == "clip") {
      Node& p = node(t[1]);
      p.clip = asset(t[3]);
      if ((t[2] == "None") != (p.clip.kind == Asset::Param) ||
          (t[2] != "None" && t[2] != "VariableClipSet" && t[2] != "ClipSet"))
        fail("clip container " + t[2]);
      p.clip_set = t[2] == "ClipSet";
      p.phase = value(t[4]);
      p.rate = value(t[5]);
      p.delta = value(t[6]);
      p.looped = value(t[7]);
      p.flag10 = std::stoi(t[8]);
    } else if (k == "expr") {
      node(t[1]).expression = asset(t[2]);
      node(t[1]).weight = value(t[3]);
    } else if (k == "subnet") {
      node(t[1]).subnet_param = hex(t[2]);
    } else if (k == "input" || k == "output") {
      Binding b{hex(t[2]), std::stoi(t[3]), std::stoi(t[4]), std::stoi(t[5])};
      (k == "input" ? node(t[1]).inputs : node(t[1]).outputs).push_back(b);
    } else if (k == "event") {
      node(t[1]).events.push_back({std::stoi(t[2]), std::stoi(t[3]), hex(t[4])});
    } else if (k == "op") {
      Operation op{std::stoi(t[2]), std::stoi(t[3]), std::stoi(t[4]), {}};
      for (size_t i = 5; i < t.size();) {
        Operator o{};
        const std::string& w = t[i++];
        if (w == "push") {
          o.kind = Operator::Push;
          o.param = hex(t[i++]);
        } else if (w == "lit") {
          o.kind = Operator::Literal;
          o.lit = std::stof(t[i++]);
        } else if (w == "add") {
          o.kind = Operator::Add;
        } else if (w == "mul") {
          o.kind = Operator::Mul;
        } else if (w == "remap") {
          o.kind = Operator::Remap;
          o.min = std::stof(t[i++]);
          o.max = std::stof(t[i++]);
          int nr = std::stoi(t[i++]);
          for (int r = 0; r < nr; r++, i += 3)
            o.ranges.push_back({std::stof(t[i]), std::stof(t[i + 1]), std::stof(t[i + 2])});
        } else {
          fail("operator " + w);
        }
        op.prog.push_back(std::move(o));
      }
      node(t[1]).ops.push_back(std::move(op));
    } else {
      fail("record " + k);
    }
  }
  // Tail: the fallback of the nearest inlined state machine entered through one of its states.
  for (size_t i = 0; i < n.nodes.size(); i++) {
    if (n.nodes[i].type != NodeType::Tail) continue;
    int c = int(i), p = n.nodes[i].parent;
    while (p >= 0 && !(n.nodes[p].type == NodeType::InlinedStateMachine && n.nodes[p].fallback != c)) c = p, p = n.nodes[p].parent;
    if (p < 0) fail("Tail without inlined state machine");
    n.nodes[i].tail_source = n.nodes[p].fallback;
  }
  return n;
}

int Network::find(uint32_t name) const {
  int r = -1;
  for (size_t i = 0; i < nodes.size(); i++)
    if (nodes[i].name == name) {
      if (r >= 0) fail("ambiguous node name");
      r = int(i);
    }
  if (r < 0) fail("no node named " + std::to_string(name));
  return r;
}

// ---------------------------------------------------------------------------------------------------------------
// Tag synchronizer (rage crmt tag synchronizer 0x22cf520/0x22cfc30): a blend node or transition with Tag sync keeps
// the clips below it in step by their heel tags. It runs once per update after its children (message 0x10004):
// collect the clips with their weights (slot 6), then 0x22d0490: when the target set changed, rebuild each clip's
// map between its phase and a shared tag position (0x22d0510), then move every clip to the weighted average tag
// position (0x22d1e10).

struct SyncTarget {
  Instance::Inst* clip;
  uint64_t serial;       // of the clip instance
  uint64_t since;        // g_message when it started observing the clip
  float weight = 0;      // +0x30
  bool isNew;            // +0x36: joined after the first synchronize; follows, does not lead
  bool fresh = true;     // +0x38: not synchronized yet
  bool setStart;         // +0x39: a move also restarts the clip's tag range
  bool immutable;        // +0x3a: never moved
  bool seen = true;
  std::vector<std::pair<float, float>> map;  // (phase, tag position)
  float min = 0, max = 1;                     // tag position range
};

struct Synchronizer {
  enum Kind : uint8_t { Merge, AddSubtract, Blend, BlendN } kind;  // collect variant
  bool split;              // +0x65 (transitions): child 1 joins as new and restarts its tag range
  bool periodic;           // +0x5c: periodic candidates for non-looped clips
  uint32_t mask;           // bit i: child i is immutable
  bool firstSync = true;   // +0x2d
  bool synced = false;     // +0x64
  std::vector<SyncTarget> targets;  // newest first
  struct SigItem {
    uint32_t clip;
    bool looped;
    bool operator==(const SigItem&) const = default;
  };
  std::vector<SigItem> sig;  // empty: never synchronized (0x22d0490 compares a hash with 0)
};

struct Instance::Inst {
  int node;
  Inst* tail = nullptr;  // Tail: the instance of the fallback it reads; state machines: the one their states inherit
  std::vector<std::unique_ptr<Inst>> kids;  // child/child0/child1 or BlendN children, in node order
  std::vector<Inst*> byIndex;               // State: instances of its context nodes by NodeIndex
  // node parameters (from literals, inputs and operations)
  float weight = 0;
  std::vector<float> childWeights;
  // The weights the tag gate reads: the node's weights as of its previous update, 0 before its first.
  float gateWeight = 0;
  std::vector<float> gateWeights;
  Asset filter, clip;
  bool looped = false;
  float rate = 1, delta = 0;
  // Clip (player 0x1c687a0)
  uint64_t serial = 0;
  const ClipData* data = nullptr;  // resolved at its last update, through its own network's bindings
  Instance* sub = nullptr;         // SubNetwork
  float time = 0, duration = 0;
  float advance = 0;   // +0x38: seconds moved this update
  float tagStart = 0;  // +0x34: tags are reported from here to `time`
  uint64_t ended = 0;  // g_message of its last end without looping (0x22e18b0 sends 0xf000a to its observers)
  bool phaseSet = false;
  float phase = 0;
  std::unique_ptr<Synchronizer> sync;  // Blend, AddSubtract, Merge, BlendN with Tag sync
  // state machines: layers[0] oldest; layer i > 0 blends in over its transition; the last is the active state
  struct Layer {
    std::unique_ptr<Inst> state;
    float time = 0;  // time in state
    float t = 0, duration = 0;
    float tPrev = 0;  // t before this update's advance
    Modifier modifier = Modifier::None;
    std::unique_ptr<Synchronizer> sync;  // transition with Tag sync
  };
  std::vector<Layer> layers;
  std::unique_ptr<Inst> fallback;
};

static PoseOp op(PoseOp::Kind k, float w = 0) {
  PoseOp p;
  p.kind = k;
  p.weight = w;
  return p;
}

static float lit(const Value& v, float def) { return v.kind == Value::Literal ? v.lit : def; }

// Clip serials identify synchronizer targets, which can come from a network and its sub-networks.
static uint64_t g_serial = 0;
static uint64_t g_update = 0;  // top-level updates
// Orders a clip's end message against the synchronizer targets observing it: a target created after the message
// never gets it.
static uint64_t g_message = 0;
static bool g_settled = false;  // the last top-level update was settle(): the next one keeps its outputs
struct Eval {
  Instance& I;
  const Network& net;
  // Updating a state that a transition is leaving: its parameter inputs are not applied. It holds into sub-networks
  // (onfootaiming in pedmotion's 09a5b381 starts no e292ccf1 -> 9b3c998d at sync_strafe_armed 5332).
  bool leaving = false;

  std::unique_ptr<Instance::Inst> make(int gid, Instance::Inst* state, Instance::Inst* inlined) {
    const Node& n = net.nodes[gid];
    auto in = std::make_unique<Instance::Inst>();
    in->node = gid;
    if (n.type == NodeType::State) {
      state = in.get();
    } else if (state && n.type != NodeType::Tail) {
      if (state->byIndex.size() <= size_t(n.index)) state->byIndex.resize(n.index + 1);
      state->byIndex[n.index] = in.get();
    }
    switch (n.type) {
      case NodeType::State:
        in->kids.push_back(make(n.child, state, inlined));
        break;
      case NodeType::StateMachine:
      case NodeType::InlinedStateMachine:
        in->tail = inlined;
        if (n.fallback >= 0) in->fallback = make(n.fallback, state, inlined);
        enter(*in, n.initial, nullptr);
        break;
      case NodeType::Tail:
        in->tail = inlined;
        break;
      case NodeType::Blend:
      case NodeType::AddSubtract:
      case NodeType::Merge:
        in->kids.push_back(make(n.child0, state, inlined));
        in->kids.push_back(make(n.child1, state, inlined));
        in->weight = lit(n.weight, 0);
        in->filter = n.filter;
        in->sync = makeSync(n.type == NodeType::Blend         ? Synchronizer::Blend
                            : n.type == NodeType::AddSubtract ? Synchronizer::AddSubtract
                                                              : Synchronizer::Merge,
                            n.sync, n.tag_flags, n.immutable, false);
        break;
      case NodeType::BlendN:
        for (auto& c : n.children) {
          in->kids.push_back(make(c.node, state, inlined));
          in->childWeights.push_back(lit(c.weight, 0));
          in->gateWeights.push_back(0);
        }
        in->filter = n.filter;
        in->sync = makeSync(Synchronizer::BlendN, n.sync, n.tag_flags, 0, false);
        break;
      case NodeType::Filter:
        in->kids.push_back(make(n.child, state, inlined));
        in->filter = n.filter;
        break;
      case NodeType::Capture:
      case NodeType::Extrapolate:
        in->kids.push_back(make(n.child, state, inlined));
        break;
      case NodeType::Expression:
        in->kids.push_back(make(n.child, state, inlined));
        in->weight = lit(n.weight, 1);
        break;
      case NodeType::Clip:
        in->serial = ++g_serial;
        in->clip = n.clip;
        in->rate = lit(n.rate, 1);
        in->delta = lit(n.delta, 0);
        in->looped = lit(n.looped, 0) != 0;
        if (n.phase.kind == Value::Literal) in->phaseSet = true, in->phase = n.phase.lit;
        break;
      case NodeType::Invalid:
      case NodeType::SubNetwork:
      case NodeType::Frame:
      case NodeType::Pose:
      case NodeType::Identity:
        break;
    }
    return in;
  }

  // Enter state `gid` of machine `sm` (no blend when `tr` is null).
  void enter(Instance::Inst& sm, int gid, const Transition* tr) {
    Instance::Inst::Layer l;
    l.state = make(gid, nullptr, net.nodes[sm.node].type == NodeType::InlinedStateMachine ? sm.fallback.get() : sm.tail);
    if (uint32_t e = net.nodes[gid].entry) I.outBools_[e] = true;
    if (tr) {
      l.duration = tr->duration;
      if (tr->duration_param) {
        auto it = I.floats_.find(tr->duration_param);
        if (it != I.floats_.end()) l.duration = it->second;
      }
      l.modifier = tr->modifier;
      // A transition of 0 s blends nothing and has no synchronizer step (gate_jump 662: ped.mrf's Tag-synced MOTION
      // change with duration 03ff540d = 0 is absent from GTA's sync calls).
      if (l.duration > 0) l.sync = makeSync(Synchronizer::Blend, tr->sync, tr->tag_flags, 0, true);
      if (getenv("MV_DEBUG"))
        std::fprintf(stderr, "enter %08x -> %08x dur=%.3f sync=%d flags=%d\n", net.nodes[sm.layers.back().state->node].name,
                     net.nodes[gid].name, l.duration, int(tr->sync), int(tr->tag_flags));
    } else {
      drop(sm, sm.layers.size());
    }
    sm.layers.push_back(std::move(l));
  }

  // A state sets its exit parameter when its layer is removed, not when the transition out of it starts
  // (sync_stick_sweep 3210: start's layer ends with moving's 0.4 s transition, 9 frames into moving -> stop).
  void drop(Instance::Inst& sm, size_t n) {
    for (size_t i = 0; i < n; i++)
      if (uint32_t x = net.nodes[sm.layers[i].state->node].exit) I.outBools_[x] = true;
    sm.layers.erase(sm.layers.begin(), sm.layers.begin() + n);
  }

  bool cond(const Condition& c, float time) {
    switch (c.type) {
      case CondType::Flag: return bool(I.flags_ >> c.bit & 1) != c.invert;
      case CondType::Trigger: return bool(I.triggers_ >> c.bit & 1) != c.invert;
      case CondType::TimeGt: return time > c.a;
      case CondType::TimeLt: return time < c.a;
      case CondType::Event: {  // the previous update's outputs; c.a: invert
        auto it = I.prevOutBools_.find(c.param);
        return (it != I.prevOutBools_.end() && it->second) != (c.a != 0);
      }
      case CondType::BoolExists: return (I.bools_.count(c.param) != 0) != (c.a != 0);  // c.a: invert
      case CondType::BoolEq: {
        auto it = I.bools_.find(c.param);
        return it != I.bools_.end() && it->second == (c.a != 0);
      }
      default: break;
    }
    auto it = I.floats_.find(c.param);
    if (it == I.floats_.end()) return false;
    float v = it->second;
    switch (c.type) {
      case CondType::Gt: return v > c.a;
      case CondType::Ge: return v >= c.a;
      case CondType::Lt: return v < c.a;
      case CondType::Le: return v <= c.a;
      case CondType::Inside: return v >= c.a && v <= c.b;
      case CondType::Outside: return v < c.a || v > c.b;
      default: fail("condition");
    }
  }

  void setParam(Instance::Inst& in, int pid, int extra, float v) {
    const Node& n = net.nodes[in.node];
    switch (n.type) {
      case NodeType::Blend:
      case NodeType::AddSubtract:
        if (pid != 1) fail("pair parameter");
        in.weight = v;
        return;
      case NodeType::BlendN:
        if (pid != 2) fail("BlendN parameter");
        in.childWeights.at(extra) = v;
        return;
      case NodeType::Clip:
        if (pid == 1) in.phaseSet = true, in.phase = v;
        else if (pid == 2) in.rate = v;
        else if (pid == 4) in.looped = v != 0;
        else fail("clip parameter");
        return;
      default: fail("node parameter");
    }
  }

  void applyState(Instance::Inst& st) {
    const Node& n = net.nodes[st.node];
    for (auto& b : n.inputs) {
      Instance::Inst& tgt = *st.byIndex.at(net.nodes[b.node].index);
      if (b.pid == 0 && (net.nodes[tgt.node].type == NodeType::Clip || net.nodes[tgt.node].type == NodeType::Filter))
        continue;  // clip / filter objects come from code-side setters that are not modelled
      if (auto it = I.floats_.find(b.param); it != I.floats_.end()) setParam(tgt, b.pid, b.extra, it->second);
      else if (auto jt = I.bools_.find(b.param); jt != I.bools_.end()) setParam(tgt, b.pid, b.extra, jt->second);
    }
    for (auto& op : n.ops) {
      std::vector<float> st2;
      bool ok = true;
      for (auto& o : op.prog) {
        switch (o.kind) {
          case Operator::Push: {
            auto it = I.floats_.find(o.param);
            if (it == I.floats_.end()) ok = false;
            else st2.push_back(it->second);
            break;
          }
          case Operator::Literal: st2.push_back(o.lit); break;
          case Operator::Add: { float b = st2.back(); st2.pop_back(); st2.back() += b; break; }
          case Operator::Mul: { float b = st2.back(); st2.pop_back(); st2.back() *= b; break; }
          case Operator::Remap: {
            float t = std::clamp((st2.back() - o.min) / (o.max - o.min), 0.f, 1.f);
            const RemapRange* r = nullptr;
            for (auto& x : o.ranges)
              if (t <= x.percent) { r = &x; break; }
            if (!r) fail("remap out of ranges");
            st2.back() = r->min + r->length * t;
            break;
          }
        }
        if (!ok) break;
      }
      if (ok) setParam(*st.byIndex.at(net.nodes[op.node].index), op.pid, op.extra, st2.back());
    }
  }

  // `w`: the weight of this node for tag reporting, the product of blend and transition weights up to the nearest
  // enclosing state machine. A state machine restarts it at 1, whatever its own weight; an inlined machine passes
  // its weight through (heels in ts_run_stop, sync_sprint_stop and sync_terrain 5830). All are the previous
  // update's: Blend and BlendN weights (gateWeight/gateWeights; a MoveEvent at sync_terrain 6482 and sync_turns 7453,
  // and a new walk state's walk_down at phase 0 in ts_stick_sweep 3597, ts_terrain 6524, sync_terrain 6498, are
  // silent in GTA) and a timed layer's t (tPrev: run_down's 70abe2b4 at sync_run_stop 1315 is silent at BlendN
  // 0.0182 times t 0.480, not 0.558), which counts as in transitionSync (a9696a25 twice: gate_terrain 3395 reports
  // at 2 * 0.0062). So a timed layer reports nothing on its first update, down to the state machines below it
  // (sync_terrain 5842: a92d8deb's new layer; 5863: a5d0de6f's new layer reports from its inner machines); a 0 s
  // layer weighs 1 at once. Clip tags below kTagWeight are not reported (0x1fc8080).
  static constexpr float kTagWeight = 0.01f;

  void update(Instance::Inst& in, float dt, float w) {
    const Node& n = net.nodes[in.node];
    switch (n.type) {
      case NodeType::State:
        if (!leaving) applyState(in);
        update(*in.kids[0], dt, w);
        outputs(in);
        return;
      case NodeType::StateMachine:
      case NodeType::InlinedStateMachine: {
        if (in.fallback) update(*in.fallback, dt, w);
        auto& cur = in.layers.back();
        cur.time += dt;
        // 0x1fccd60: the transitions first (0x1fccf00); a forced state applies only when none started and it is not
        // the current state. A machine inside a state being left changes state no more (GTA's mv_state: none of
        // a5d0de6f -> f4d7ce02 in the moving layer left for stop at sync_terrain 6733, sync_turns 7917, sync_jump 893).
        if (!leaving) {
          const int curNode = cur.state->node;
          bool started = false;
          for (auto& tr : net.nodes[curNode].transitions) {
            bool all = true;
            for (auto& c : tr.conds) all = all && cond(c, cur.time);
            if (!all) continue;
            if (std::find(n.states.begin(), n.states.end(), tr.to) == n.states.end())
              fail("transition to a state outside its machine");
            enter(in, tr.to, &tr);
            started = true;
            break;
          }
          if (auto f = I.forced_.find(n.name); !started && f != I.forced_.end() && f->second != net.nodes[curNode].name) {
            auto s = std::find_if(n.states.begin(), n.states.end(), [&](int g) { return net.nodes[g].name == f->second; });
            if (s == n.states.end()) fail("forced state outside its machine");
            enter(in, *s, nullptr);
          }
        }
        for (size_t i = 1; i < in.layers.size(); i++) {
          auto& l = in.layers[i];
          l.tPrev = l.t;
          l.t = l.duration > 0 ? std::min(1.f, l.t + dt / l.duration) : 1.f;
        }
        for (size_t i = 0; i < in.layers.size(); i++) {
          const float base = n.type == NodeType::StateMachine ? 1.f : w;
          const float lw = base * (i > 0 && in.layers[i].duration > 0
                                       ? (1 + inlinedChain(*in.layers[i].state)) * in.layers[i].tPrev : 1.f);
          const bool was = leaving;
          leaving = was || i + 1 < in.layers.size();
          update(*in.layers[i].state, dt, lw);
          leaving = was;
          if (in.layers[i].sync) transitionSync(in, i);
        }
        for (size_t i = in.layers.size(); i-- > 1;)
          if (in.layers[i].t >= 1) {
            drop(in, i);
            in.layers[0].t = 0;
            in.layers[0].sync.reset();
            break;
          }
        return;
      }
      case NodeType::Clip: {
        if (in.clip.kind != Asset::Literal) return;
        if (n.clip_set) fail("clip from a named clip set");
        in.data = I.clips_(in.clip.dict, in.clip.name);
        if (!in.data) return;
        const ClipData& cd = *in.data;
        const float D = cd.duration;
        in.duration = D;
        if (in.phaseSet) in.time = in.phase * D, in.tagStart = in.time, in.phaseSet = false;
        float adv = in.rate * dt;
        float t = in.time + adv;
        bool wrapped = false;
        if (D > t) {
          in.advance = adv;
        } else {
          float over = t - D;
          float m = adv < over ? adv : over;
          if (in.looped) {
            if (!(D >= m)) m = std::fmod(m, D);
            t = 0.f + m;
            in.advance = adv;
            wrapped = true;
            event(in, 0);
          } else {
            if (in.time < D) event(in, 1), in.ended = ++g_message;
            t = D;
            float a = adv - m;
            in.advance = a > 0 ? a : 0.f;
          }
        }
        in.time = t;
        const float inv = 1.f / D;
        auto phase = [&](float s) {
          float x = s * inv;
          return x < 0 ? 0.f : 1.f < x ? 1.f : x;
        };
        float p0 = phase(in.tagStart), p1 = phase(in.time);
        in.tagStart = in.time;
        // A state being left reports no tags (each heel from a leaving layer alone in the sync set is absent in GTA:
        // sync_stick_sweep 3808, sync_terrain 6163/6525/6633, sync_sprint_stop 2115, sync_jump 739).
        if (!(p1 > p0) && !(in.looped && wrapped)) return;
        bool wrap = !(p1 > p0);
        for (auto& e : cd.events) {
          bool hit = wrap ? (e.end >= p0 || e.start <= p1) : (e.end >= p0 && e.start <= p1);
          if (!hit) continue;
          if (getenv("MV_DEBUG"))
            std::fprintf(stderr, "tag %08x clip %08x node %d %.5f..%.5f w=%.4f%s\n", e.id, in.clip.name, in.node, p0, p1,
                         w, leaving ? " leaving" : "");
          if (!leaving && w >= kTagWeight) I.outBools_[e.id] = true;
        }
        return;
      }
      case NodeType::Blend:
        update(*in.kids[0], dt, w * (1 - in.gateWeight));
        update(*in.kids[1], dt, w * in.gateWeight);
        in.gateWeight = in.weight;
        if (in.sync) pairSync(in);
        return;
      case NodeType::AddSubtract:
        update(*in.kids[0], dt, w);
        update(*in.kids[1], dt, w * in.weight);
        if (in.sync) pairSync(in);
        return;
      case NodeType::Merge:
        update(*in.kids[0], dt, w);
        update(*in.kids[1], dt, w);
        if (in.sync) pairSync(in);
        return;
      case NodeType::BlendN: {
        float sum = 0;
        for (float c : in.gateWeights) sum += std::max(c, 0.f);
        for (size_t i = 0; i < in.kids.size(); i++)
          update(*in.kids[i], dt, sum > 0 ? w * std::max(in.gateWeights[i], 0.f) / sum : 0.f);
        in.gateWeights = in.childWeights;
        if (in.sync) pairSync(in);
        return;
      }
      case NodeType::SubNetwork:
        if (auto it = I.networks_.find(n.subnet_param); !leaving && it != I.networks_.end()) in.sub = it->second;
        if (in.sub) {
          if (in.sub->steppedIn_ == g_update) {
            char m[64];
            std::snprintf(m, sizeof m, "sub-network %08x updated twice in one update", n.subnet_param);
            fail(m);
          }
          in.sub->steppedIn_ = g_update;
          in.sub->step(dt, w, leaving);
        }
        return;
      default:
        for (auto& k : in.kids) update(*k, dt, w);
        return;
    }
  }

  // Event `ev` of clip instance `in`: its state's event bindings write the parameter.
  void event(Instance::Inst& in, int ev) {
    const Node& n = net.nodes[in.node];
    const Node& st = net.nodes[n.owner];
    for (auto& e : st.events)
      if (e.node == in.node && e.event == ev) I.outBools_[e.param] = true;
  }

  void outputs(Instance::Inst& st) {
    for (auto& b : net.nodes[st.node].outputs) {
      Instance::Inst& src = *st.byIndex.at(net.nodes[b.node].index);
      const Node& sn = net.nodes[src.node];
      if (sn.type == NodeType::Clip && b.pid == 1) I.outFloats_[b.param] = src.duration > 0 ? src.time / src.duration : 0;
      else if (sn.type == NodeType::BlendN && b.pid == 2) I.outFloats_[b.param] = src.childWeights.at(b.extra);
    }
  }

  // 0x1d3dab0, the modifier object 0x1fce350 makes for a transition blend (none for None). It eases the blend's
  // weight in the pose only; synchronizers and tag weights take the linear weight (GTA's synchronizer weights go in
  // equal steps for SlowInSlowOut and SlowOut transitions: a 0.4 s walk start, onfootaiming 9b3c998d -> f7191549 at
  // sync_strafe_armed 5145).
  static float curve(Modifier m, float t) {
    constexpr float pi = 3.14159265f;
    if (t <= 0 || t >= 1) return t;
    switch (m) {
      case Modifier::SlowInSlowOut: return (1 - std::cos(t * pi)) * 0.5f;
      case Modifier::SlowIn: return 1 - std::cos(t * pi * 0.5f);
      case Modifier::SlowOut: return std::sin(t * pi * 0.5f);
      case Modifier::None: return t;
    }
    return t;
  }

  // ---- tag synchronizer

  static std::unique_ptr<Synchronizer> makeSync(Synchronizer::Kind k, Sync sync, uint32_t tagFlags, uint32_t mask,
                                                bool transition) {
    if (sync != Sync::Tag) return nullptr;
    if (tagFlags != 0x60) fail("tag sync flags other than LeftFootHeel|RightFootHeel");
    auto s = std::make_unique<Synchronizer>();
    s->kind = k;
    s->split = transition;
    s->periodic = transition;
    s->mask = mask;
    return s;
  }

  struct CollectFlags {
    bool isNew, contributes, immutable, setStart;
  };

  static float influence(Influence o, float w) { return o == Influence::One ? 1.f : o == Influence::Zero ? 0.f : w; }

  // crmt node child weight (vtable +0x90): Blend 0x22e5b70, AddSubtract 0x22e5bf0, Merge 0x22e6260, N 0x22e5da0.
  float childWeight(const Instance::Inst& in, size_t i) const {
    const Node& n = net.nodes[in.node];
    Influence o = i == 0 ? n.infl0 : n.infl1;
    switch (n.type) {
      case NodeType::Blend: return influence(o, i == 0 ? 1.f - in.weight : in.weight);
      case NodeType::AddSubtract: return influence(o, i == 0 ? 1.f : std::fabs(in.weight));
      case NodeType::Merge: return o == Influence::Zero ? 0.f : 1.f;
      case NodeType::BlendN: return i == 0 && n.zero_destination ? 1.f : in.childWeights[i];
      default: return 1.f;
    }
  }

  // Weight walk 0x1fd0610: depth first, left to right, weight multiplied down by each node's child weight.
  void collect(Synchronizer& s, Instance::Inst& in, float w, CollectFlags f) {
    const Node& n = net.nodes[in.node];
    switch (n.type) {
      case NodeType::Clip:
        addTarget(s, in, f.contributes ? w : 0.f, f);
        return;
      case NodeType::Tail:
        collect(s, *in.tail, w, f);
        return;
      case NodeType::SubNetwork:
        if (in.sub) Eval{*in.sub, in.sub->net_}.collect(s, *in.sub->root_, w, f);
        return;
      case NodeType::StateMachine:
      case NodeType::InlinedStateMachine: {
        size_t L = in.layers.size();
        for (size_t i = 0; i < L; i++) {
          float lw = w;
          for (size_t j = L - 1; j > i; j--) lw = (1.f - in.layers[j].t) * lw;
          if (i > 0) lw = in.layers[i].t * lw;
          collect(s, *in.layers[i].state, lw, f);
        }
        return;
      }
      default:
        for (size_t i = 0; i < in.kids.size(); i++) collect(s, *in.kids[i], childWeight(in, i) * w, f);
        return;
    }
  }

  // Slot 4 0x22cfd50: an existing target adds the weight, a new one goes to the head of the list.
  static void addTarget(Synchronizer& s, Instance::Inst& clip, float w, CollectFlags f) {
    for (auto& t : s.targets)
      if (t.serial == clip.serial) {
        t.weight = w + t.weight;
        t.seen = true;
        return;
      }
    SyncTarget t;
    t.clip = &clip;
    t.serial = clip.serial;
    t.since = ++g_message;
    t.weight = w;
    t.isNew = f.isNew;
    t.setStart = f.setStart;
    t.immutable = f.immutable;
    s.targets.insert(s.targets.begin(), std::move(t));
  }

  void beginCollect(Synchronizer& s) {
    for (auto& t : s.targets) t.weight = 0, t.seen = false;
  }
  void endCollect(Synchronizer& s) {
    std::erase_if(s.targets, [](const SyncTarget& t) { return !t.seen; });
    synchronize(s);
    s.synced = true;
  }

  // Collect variants 0x1fc4030 (Merge), 0x1fc3cb0 (AddSubtract), 0x1fc3f20 (Blend), 0x1fc4120 (BlendN).
  void pairSync(Instance::Inst& in) {
    Synchronizer& s = *in.sync;
    beginCollect(s);
    for (size_t i = 0; i < in.kids.size(); i++) {
      CollectFlags f{s.synced, true, bool(s.mask >> i & 1), false};
      if (i == 1 && s.kind == Synchronizer::AddSubtract) f.contributes = false;
      collect(s, *in.kids[i], childWeight(in, i), f);
    }
    endCollect(s);
  }

  // The inlined state machines from a state's root node down its fallbacks.
  int inlinedChain(const Instance::Inst& state) const {
    const Node& st = net.nodes[state.node];
    if (st.type != NodeType::State) return 0;
    int k = 0;
    for (int c = st.child; c >= 0 && net.nodes[c].type == NodeType::InlinedStateMachine; c = net.nodes[c].fallback) k++;
    return k;
  }

  // Transition blend k: child 0 is the blend of layers 0..k-1, child 1 the state of layer k (0x1fc3a10 sets split).
  // A direct child that is a state counts once more for each inlined machine from its root down the fallbacks (GTA's
  // weights: twice for walk a9696a25 as the old side at sync_terrain 5812 and sync_turns 7555, as the new side at
  // sync_terrain 5934, and both sides of 279eb820->2ff5e9c0 at sync_sprint_stop 2094, each an inlined root over a
  // BlendN; three times for pedmotion's 09a5b381, inlined 12f70601 over inlined 93c04fb5, at sync_strafe_armed 5326).
  // Inside child 0 of k > 1 it counts once (a9696a25 at sync_terrain 5944). An inner layer whose transition has
  // finished leaves the layers below it out, and child 0 then counts as direct (walk 83504c9c twice and runtowalk
  // absent at gate_terrain 3291). The crmt cause is not located.
  void transitionSync(Instance::Inst& sm, size_t k) {
    Synchronizer& s = *sm.layers[k].sync;
    float ck = sm.layers[k].tPrev;
    beginCollect(s);
    auto dbl = [&](size_t i) { return float(1 + inlinedChain(*sm.layers[i].state)); };
    size_t first = 0;
    for (size_t j = k - 1; j > 0; j--)
      if (sm.layers[j].t >= 1.f) {
        first = j;
        break;
      }
    for (size_t i = first; i < k; i++) {
      float lw = (k - first == 1 ? dbl(i) : 1.f) * (1.f - ck);
      for (size_t j = k - 1; j > i; j--) lw = (1.f - sm.layers[j].t) * lw;
      if (i > 0) lw = sm.layers[i].t * lw;
      collect(s, *sm.layers[i].state, lw, {s.synced, true, false, false});
    }
    collect(s, *sm.layers[k].state, dbl(k) * ck, {s.synced || s.split, true, false, s.split});
    endCollect(s);
  }

  // +0x35: no clip, or its clip ended while observed (0x22cff90 on message 0xf000a).
  static bool skip(const SyncTarget& t) {
    return t.clip->clip.kind != Asset::Literal || !t.clip->data || t.clip->ended > t.since;
  }
  static const ClipData& clipData(const Instance::Inst& c) { return *c.data; }

  // 0x22d0490
  void synchronize(Synchronizer& s) {
    std::vector<Synchronizer::SigItem> sig;
    for (auto& t : s.targets)
      if (!skip(t)) sig.push_back({t.clip->clip.name, t.clip->looped});
    bool firstEver = s.sig.empty();
    if (sig != s.sig) {
      rebuild(s);
      s.sig = std::move(sig);
    }
    perFrame(s, firstEver);
    s.firstSync = false;
  }

  struct Record {
    SyncTarget* t;
    const ClipData* cd;
    std::vector<const SyncTag*> tags;  // at most 32
    bool looped;
  };
  struct Cand {  // the first `len` tags of a record's clip
    const Record* rec;
    int len;
    bool flag;  // periodic
  };
  struct Entry {  // a record tag `b` aligned with candidate tag `a` in candidate cycle `k`; a == null: no match
    const SyncTag* a;
    const SyncTag* b;
    int k;
  };
  struct Points {
    std::pair<float, float> p[8];
    int n = 0;
    void push(float ph, float pos) {
      if (n <= 7) p[n++] = {ph, pos};
    }
  };

  // 0x22d2750: candidates ordered by length; a periodic one goes after a non-periodic one of the same length.
  static bool insert(std::vector<Cand>& cs, Cand c) {
    size_t at = cs.size();
    for (size_t i = 0; i < cs.size(); i++) {
      const Cand& o = cs[i];
      int pre = 0;
      if (c.len > 0) {
        int m = std::max(o.len, 0);
        while (pre < m && pre < c.len && o.rec->tags[pre]->right == c.rec->tags[pre]->right) pre++;
      }
      if (pre == c.len && o.len == c.len && o.flag == c.flag) return false;
      if (o.len > c.len || (o.len == c.len && !c.flag && o.flag)) {
        at = i;
        break;
      }
    }
    cs.insert(cs.begin() + at, c);
    return true;
  }

  // 0x22d28d0
  static std::vector<Cand> candidates(const Synchronizer& s, const std::vector<Record>& recs) {
    std::vector<Cand> cs;
    for (auto& r : recs) {
      int n = int(r.tags.size());
      if (n <= 0) continue;
      insert(cs, {&r, n, r.looped});
      if (n > 1 && (s.periodic || r.looped))
        for (int p = 1; p <= n / 2; p++) {
          if (n % p) continue;
          bool rep = true;
          for (int q = p; q < n && rep; q++) rep = r.tags[q]->right == r.tags[q % p]->right;
          if (rep && insert(cs, {&r, p, true})) break;
        }
    }
    return cs;
  }

  // 0x22d2a90: walk the record's tags against the candidate's from the given start phases.
  static int align(const Cand& c, const Record& r, float candStart, float recStart, std::vector<Entry>& out) {
    const int L = c.len;
    int ci = 0;
    if (candStart > 0 && L != 0) {
      ci = L;
      for (int i = 0; i < L; i++)
        if (!(candStart > c.rec->tags[i]->phase)) {
          ci = i;
          break;
        }
    }
    std::vector<const SyncTag*> list;
    if (recStart > 0) {
      const auto& ph = r.cd->tag_phases;
      int s0 = 0;
      for (size_t i = 0; i < ph.size(); i++)
        if (ph[i] >= recStart) {
          s0 = int(i);
          break;
        }
      for (auto& g : r.cd->sync_tags)
        if (g.index >= s0 && list.size() < 32) list.push_back(&g);
      for (auto& g : r.cd->sync_tags)
        if (g.index < s0 && list.size() < 32) list.push_back(&g);
    } else {
      list = r.tags;
    }
    const int n = int(list.size());
    out.assign(n, Entry{nullptr, nullptr, 0});
    int mism = 0, k = 0, r13 = 0;
    if (ci < L && n != 0) {
      for (r13 = 1;; r13++) {
        const SyncTag* a = c.rec->tags[ci];
        const SyncTag* b = list[r13 - 1];
        if (a->right == b->right) out[r13 - 1] = {a, b, k}, ci++;
        else out[r13 - 1] = {nullptr, nullptr, k}, mism++;
        if (r13 >= n) break;
        if (c.flag && ci == L) ci = 0, k++;
        if (ci >= L) break;
      }
    }
    int total = mism;
    if (n > r13) {
      for (int i = r13; i < n; i++) out[i] = {nullptr, nullptr, k};
      total = mism + (n - r13);
    }
    if (ci >= L) return -total;
    return -(std::max(n, r13) + mism + (L - ci - 1) - r13 + 1);
  }

  // 0x22d2dc0
  static int score(const Cand& c, const Record& r, std::vector<Entry>& out) {
    float cs = 0, rs = 0;
    const int L = c.len, n = int(r.tags.size());
    if ((r.looped || c.flag) && L > 0 && n > 0) {
      int i = 0, j = 0;
      for (;;) {
        if (r.tags[i]->right == c.rec->tags[j]->right) {
          if (r.looped) rs = r.tags[i]->phase;
          else if (c.flag) cs = c.rec->tags[j]->phase;
          break;
        }
        if (L <= j + !r.looped || n <= i + r.looped) break;
        i += r.looped;
        j += !r.looped;
      }
    }
    return align(c, r, cs, rs, out);
  }

  // 0x22d2ec0: tag positions of phases 0 (start) and 1 (end) of a non-looped clip whose aligned entries start at
  // `f`; with `periodic`, by walking the candidate's cycle backwards and forwards (points in back/fwd).
  static bool extrapolate(const std::vector<Entry>& E, int f, bool periodic, float& start, float& end, Points& back,
                          Points& fwd) {
    const int n = int(E.size());
    if (n < 2) return false;
    auto at = [&](int x) -> const Entry& {
      int i = x % n;
      if (i < 0) fail("negative extrapolation index");
      return E[i];
    };
    const Entry& F = at(f);
    int lastOff = -1;
    for (int o = 1; o < n; o++)
      if (at(f + o).a) lastOff = o;
    if (lastOff < 0) return false;
    const Entry& last = at(f + lastOff);
    float span = std::fabs((float(last.k) + last.a->phase) - F.a->phase);
    if (!(span > 0.001f)) return false;
    float x1 = F.b->phase;
    if (!(last.b->phase - x1 > 0.001f)) return false;
    if (periodic && 1e-6f + span >= 1.f && lastOff > 0) {
      int fwdOff = -1, backOff = -1;
      for (int o = 1; o <= lastOff; o++)
        if (at(f + o).a == F.a && at(f + o).k == F.k + 1) {
          fwdOff = o;
          break;
        }
      for (int o = lastOff - 1; o >= 0; o--)
        if (at(f + o).a == last.a && at(f + o).k == last.k - 1) {
          backOff = o;
          break;
        }
      if (fwdOff >= 0 && backOff >= 0) {
        int iterB = 20, cyc = 0, cur = f;
        float ph = x1;
        for (;;) {
          bool wrap = cur == f;  // RAGE compares an offset with f
          int r10 = wrap ? fwdOff : cur;
          cyc += wrap ? -1 : 0;
          int b = r10 - 1;
          while (!at(f + b).a) b--;
          const Entry& pe = at(f + b);
          const Entry& ce = at(r10 + f);
          float d = ce.b->phase - pe.b->phase;
          if (d < 0) d += 1.f;
          ph -= d;
          if (0 > ph) {
            float old = d + ph;
            float t = ph == old ? 1.f : (0 - ph) / (old - ph);
            float pc = (float(ce.k) + ce.a->phase) + float(cyc);
            float pp = (float(pe.k) + pe.a->phase) + float(cyc);
            start = (pc - pp) * t + pp;
            break;
          }
          back.push(ph, float(pe.k + cyc) + pe.a->phase);
          if (iterB > 1) {
            iterB--;
            cur = b;
          } else {
            iterB = 0;
            break;
          }
        }
        float ph3 = last.b->phase;
        int cyc2 = 0, iterF = 20, cur2 = lastOff;
        for (;;) {
          bool wrap = cur2 == lastOff;
          int r12 = wrap ? backOff : cur2;
          cyc2 += wrap;
          int nx = r12 + 1;
          while (!at(f + nx).a) nx++;
          const Entry& ne = at(f + nx);
          const Entry& ce = at(r12 + f);
          float d = ne.b->phase - ce.b->phase;
          if (d < 0) d += 1.f;
          ph3 += d;
          if (ph3 > 1.f) {
            float old = ph3 - d;
            float t = old == ph3 ? 1.f : (1.f - old) / (ph3 - old);
            float pn = (float(ne.k) + ne.a->phase) + float(cyc2);
            float pc = (float(ce.k) + ce.a->phase) + float(cyc2);
            end = (pn - pc) * t + pc;
            if (iterB > 0 && iterF > 0) return true;
            break;
          }
          fwd.push(ph, float(ne.k + cyc2) + ne.a->phase);  // RAGE stores the backward walk's phase here
          if (iterF > 1) {
            iterF--;
            cur2 = nx;
          } else {
            break;
          }
        }
        back.n = fwd.n = 0;
      }
    }
    float fp = F.b->phase, lp = last.b->phase;
    float t0 = 1.f, t1 = 1.f;
    if (fp != lp) t0 = (0 - fp) / (lp - fp), t1 = (1.f - fp) / (lp - fp);
    float A0 = F.a->phase;
    start = ((span + A0) - A0) * t0 + A0;
    end = ((span + A0) - A0) * t1 + A0;
    return true;
  }

  // 0x22d0510: pick the candidate that aligns best with all clips, then build each clip's phase -> tag map.
  void rebuild(Synchronizer& s) {
    std::vector<Record> recs;
    for (auto& t : s.targets) {
      if (skip(t)) continue;
      const ClipData& cd = clipData(*t.clip);
      if (!cd.tag_list) continue;
      Record r{&t, &cd, {}, t.clip->looped};
      for (auto& g : cd.sync_tags)
        if (r.tags.size() < 32) r.tags.push_back(&g);
      recs.push_back(std::move(r));
    }
    std::vector<Cand> cands = candidates(s, recs);
    if (cands.empty()) {
      for (auto& t : s.targets) t.map.clear(), t.min = 0, t.max = 1;
      return;
    }
    if (recs.empty()) return;
    std::vector<std::vector<Entry>> best(recs.size()), cur(recs.size());
    int bestScore = INT_MIN;
    const Cand* bc = nullptr;
    for (auto& c : cands) {
      int sc = 0;
      for (size_t r = 0; r < recs.size(); r++) sc += score(c, recs[r], cur[r]);
      if (sc > bestScore) bestScore = sc, bc = &c, std::swap(best, cur);
    }
    for (size_t r = 0; r < recs.size(); r++) {
      SyncTarget& T = *recs[r].t;
      T.map.clear();
      T.min = 0, T.max = 1;
      const int n = int(recs[r].tags.size());
      if (n <= 0) continue;
      const auto& E = best[r];
      if (int(E.size()) != n) fail("aligned list size");
      int valid = 0, minIdx = 0, maxk = 0;
      float minB = FLT_MAX, maxB = -FLT_MAX, minKA = FLT_MAX, maxKA = -FLT_MAX;
      for (int i = 0; i < n; i++) {
        const Entry& e = E[i];
        if (!e.a) continue;
        valid++;
        float b = e.b->phase;
        if (minB > b) minIdx = i;
        minB = b < minB ? b : minB;
        if (maxk <= e.k) maxk = e.k;
        float ka = float(e.k) + e.a->phase;
        maxB = b > maxB ? b : maxB;
        minKA = ka < minKA ? ka : minKA;
        maxKA = ka > maxKA ? ka : maxKA;
      }
      if (valid <= 0) continue;
      const bool looped = recs[r].looped;
      const bool periodicFlag = looped && bc->flag;
      float mn = 0, mx = float(maxk + 1);
      int shift = 0;
      bool succ = false;
      Points back, fwd;
      if (!looped) {
        float start = 0, end = 0;
        succ = extrapolate(E, minIdx, bc->flag, start, end, back, fwd);
        if (succ) {
          if (!bc->flag) {
            start = start > mn ? start : mn;
            end = end < mx ? end : mx;
          }
          float lo, hi;
          if (minB > 0) {
            shift = 0 <= start ? 0 : int(-std::floor(start));
            lo = start;
          } else {
            lo = minKA;
          }
          hi = maxB < 1 ? end : maxKA;
          mn = lo + float(shift);
          mx = hi + float(shift);
        }
        if (minB > 0) {
          if (succ) T.map.push_back({0.f, mn});
          for (int i = back.n; i-- > 0;) T.map.push_back({back.p[i].first, back.p[i].second + float(shift)});
        }
      }
      T.min = mn, T.max = mx;
      for (int j = 0; j < n; j++) {
        const Entry& e = E[(j + minIdx) % n];
        if (e.a) T.map.push_back({e.b->phase, float(e.k + shift) + e.a->phase});
      }
      if (looped) {
        T.map.push_back(T.map[0]);
      } else if (maxB < 1 && (succ || periodicFlag)) {
        for (int i = 0; i < fwd.n; i++) T.map.push_back({fwd.p[i].first, fwd.p[i].second + float(shift)});
        T.map.push_back({1.f, mx});
      }
    }
  }

  static float lerpWrap(float p0, float p1, float t, float mx) {
    if (p0 > p1) {
      float r = ((p1 + mx) - p0) * t + p0;
      return r > mx ? r - mx : r;
    }
    return (p1 - p0) * t + p0;
  }

  // 0x22d0060: clip phase -> tag position; -1 outside the map.
  static float phaseToTag(const SyncTarget& T, float x) {
    const auto& m = T.map;
    if (m.size() < 2) return -1;
    for (size_t i = 0; i + 1 < m.size(); i++) {
      float a = m[i].first, b = m[i + 1].first, t;
      if (a > b) {
        if (x <= 1 && x >= a) {
          float b1 = b + 1.f;
          t = a == b1 ? 1.f : (x - a) / (b1 - a);
        } else if (x >= 0 && x <= b) {
          float a1 = a + -1.f;
          t = a1 == b ? 1.f : (x - a1) / (b - a1);
        } else {
          continue;
        }
      } else {
        if (!(x >= a && b >= x)) continue;
        t = a == b ? 1.f : (x - a) / (b - a);
      }
      return lerpWrap(m[i].second, m[i + 1].second, t, T.max);
    }
    return -1;
  }

  // 0x22d0200: tag position -> clip phase; -1 outside the map.
  static float tagToPhase(const SyncTarget& T, float y) {
    const auto& m = T.map;
    if (m.size() < 2) return -1;
    const float mx = T.max;
    auto wrapPhase = [](float q0, float q1, float t) {
      float r = ((q1 + 1.f) - q0) * t + q0;
      return 1.f < r ? -1.f + r : r;
    };
    for (size_t i = 0; i + 1 < m.size(); i++) {
      float a = m[i].second, b = m[i + 1].second;
      float q0 = m[i].first, q1 = m[i + 1].first;
      if (a > b) {
        if (y >= a && mx >= y) {
          float b1 = b + mx;
          float t = a == b1 ? 1.f : (y - a) / (b1 - a);
          if (q0 > q1) return wrapPhase(q0, q1, t);
          float r = (q1 - q0) * t + q0;
          return r < 1.f ? r : 1.f;
        }
        if (y >= 0 && b >= y) {
          float a1 = a - mx;
          float t = a1 == b ? 1.f : (y - a1) / (b - a1);
          if (q0 > q1) return wrapPhase(q0, q1, t);
          float r = (q1 - q0) * t + q0;
          return r > 0.f ? r : 0.f;
        }
        continue;
      }
      if (!(y >= a && b >= y)) continue;
      float t = a == b ? 1.f : (y - a) / (b - a);
      if (q0 > q1) return wrapPhase(q0, q1, t);
      return (q1 - q0) * t + q0;
    }
    return -1;
  }

  // 0x22cf020: move the clip to phase P; its advance becomes the phase step it made this update.
  static void apply(SyncTarget& T, float P) {
    if (T.immutable) return;
    Instance::Inst& c = *T.clip;
    const float D = c.duration;
    const bool first = T.isNew || T.fresh;
    float d;
    if (first) {
      d = c.advance / D;
      if (!c.looped) d = P < d ? P : d;
    } else {
      d = P - (c.time - c.advance) / D;
      if (c.looped) {
        if (-0.5f >= d) d += 1.f;
        else if (d >= 0.5f) d += -1.f;
      }
    }
    float t = P * D;
    c.time = t < 0 ? 0.f : D < t ? D : t;  // SetTime 0x1c692b0
    if (first && T.setStart) c.tagStart = c.time;
    c.advance = d * D;
  }

  // 0x22d1e10: weighted average tag position of the leading clips; every other clip moves there.
  void perFrame(Synchronizer& s, bool firstEver) {
    const size_t N = s.targets.size();
    std::vector<float> frac(N, -1.f), whole(N, 0.f), wt(N, 0.f);
    std::vector<bool> has(N, false);  // a tag position; the wrap below can make frac negative
    int count = 0;
    for (size_t i = 0; i < N; i++) {
      SyncTarget& T = s.targets[i];
      if (skip(T)) continue;
      float D = T.clip->duration;
      float x = phaseToTag(T, D > 0 ? T.clip->time / D : 0.f);
      wt[i] = T.weight;
      if (T.isNew) continue;
      if (x >= 1) whole[i] = std::floor(x), frac[i] = x - whole[i];
      else if (x >= 0) frac[i] = x;
      has[i] = x >= 0;
      if (wt[i] > 0) count++;
    }
    std::vector<size_t> order(N);
    for (size_t i = 0; i < N; i++) order[i] = i;
    if (count > 0)
      for (size_t b = 0; b < size_t(count); b++) {
        if (b + 1 >= N) break;
        bool swapped = false;
        for (size_t a = N - 1; a > b; a--) {
          const SyncTarget& ta = s.targets[order[a]];
          if (wt[order[a]] > wt[order[a - 1]] && !ta.isNew && !skip(ta)) std::swap(order[a], order[a - 1]), swapped = true;
        }
        if (!swapped) break;
      }
    float sum = 0, total = 0;
    for (size_t i : order) {
      if (!has[i]) continue;
      const SyncTarget& T = s.targets[i];
      bool looped = T.clip->looped;
      if (total > 0) {
        float avg = sum / total;
        if (avg - frac[i] > 0.5f && (looped || whole[i] > T.min)) frac[i] += 1.f, whole[i] = -1.f + whole[i];
        else if (frac[i] - avg > 0.5f && (looped || (T.max + -1.f) > whole[i])) frac[i] += -1.f, whole[i] = 1.f + whole[i];
      }
      if (wt[i] > 0 && !T.isNew && (total == 0 || !firstEver)) sum += frac[i] * wt[i], total += wt[i];
    }
    if (getenv("MV_DEBUG")) {
      std::fprintf(stderr, "sync %p first=%d total=%g avg=%g\n", (void*)&s, firstEver, total, total > 0 ? sum / total : 0);
      for (size_t i = 0; i < N; i++) {
        auto& T = s.targets[i];
        std::fprintf(stderr, "  %08x ph=%.7f adv=%.7f w=%.5f new=%d fresh=%d imm=%d frac=%g whole=%g min=%g max=%g node=%d dur=%.4f map",
                     T.clip->clip.name, T.clip->time / T.clip->duration, T.clip->advance, wt[i], T.isNew, T.fresh, T.immutable,
                     frac[i], whole[i], T.min, T.max, T.clip->node, T.clip->duration);
        for (auto& [a, b] : T.map) std::fprintf(stderr, " %.3f:%.3f", a, b);
        std::fprintf(stderr, "\n");
      }
    }
    if (total > 0) {
      const float avg = sum / total;
      for (size_t i = 0; i < N; i++) {
        SyncTarget& T = s.targets[i];
        if (!has[i] && !(T.isNew && !skip(T))) continue;
        bool looped = T.clip->looped;
        float pos = whole[i] + avg;
        if (T.fresh && !looped && (wt[i] == 0 || !s.firstSync) && T.min > pos && T.max > pos + 1.f) pos = pos + 1.f;
        float y = pos > T.max ? (looped ? pos - T.max : T.max) : T.min > pos ? (looped ? pos + T.max : T.min) : pos;
        float ph = tagToPhase(T, y);
        if (ph >= 0) apply(T, ph);
      }
    }
    for (auto& T : s.targets) T.isNew = false, T.fresh = false;
  }

  void pose(const Instance::Inst& in, std::vector<PoseOp>& out) const {
    const Node& n = net.nodes[in.node];
    switch (n.type) {
      case NodeType::State:
        pose(*in.kids[0], out);
        return;
      case NodeType::StateMachine:
      case NodeType::InlinedStateMachine:
        for (size_t i = 0; i < in.layers.size(); i++) {
          pose(*in.layers[i].state, out);
          if (i > 0) out.push_back(op(PoseOp::Blend, curve(in.layers[i].modifier, in.layers[i].t)));
        }
        return;
      case NodeType::Tail:
        pose(*in.tail, out);
        return;
      case NodeType::Invalid:
        out.push_back(op(PoseOp::Empty));
        return;
      case NodeType::SubNetwork:
        if (in.sub) Eval{*in.sub, in.sub->net_}.pose(*in.sub->root_, out);
        else out.push_back(op(PoseOp::Empty));
        return;
      case NodeType::Frame:
      case NodeType::Pose:
      case NodeType::Identity:
      case NodeType::Extrapolate:
        fail("pose of a Frame, Pose, Identity or Extrapolate node");
      case NodeType::Capture:
        pose(*in.kids[0], out);
        return;
      case NodeType::Clip: {
        PoseOp p = op(PoseOp::Clip);
        p.asset = in.clip;
        p.time = in.time;
        p.duration = in.duration;
        p.looped = in.looped;
        out.push_back(p);
        return;
      }
      case NodeType::Blend:
      case NodeType::AddSubtract:
      case NodeType::Merge: {
        pose(*in.kids[0], out);
        pose(*in.kids[1], out);
        PoseOp p = op(n.type == NodeType::Blend ? PoseOp::Blend : n.type == NodeType::Merge ? PoseOp::Merge : PoseOp::Add);
        p.weight = in.weight;
        p.asset = in.filter;
        out.push_back(p);
        return;
      }
      case NodeType::BlendN: {
        float acc = 0;
        for (size_t i = 0; i < in.kids.size(); i++) {
          float w = in.childWeights[i];
          if (w <= 0) continue;
          pose(*in.kids[i], out);
          if (acc > 0) out.push_back(op(PoseOp::Blend, w / (acc + w)));
          acc += w;
        }
        if (acc == 0) out.push_back(op(PoseOp::Empty));
        return;
      }
      case NodeType::Filter:
      case NodeType::Expression: {
        pose(*in.kids[0], out);
        PoseOp p = op(n.type == NodeType::Filter ? PoseOp::Filter : PoseOp::Expression);
        p.weight = in.weight;
        p.asset = n.type == NodeType::Filter ? in.filter : n.expression;
        out.push_back(p);
        return;
      }
    }
  }

  void active(const Instance::Inst& in, std::vector<uint32_t>& out) const {
    const Node& n = net.nodes[in.node];
    if (n.type == NodeType::StateMachine || n.type == NodeType::InlinedStateMachine) {
      const auto& cur = *in.layers.back().state;
      out.push_back(net.nodes[cur.node].name);
      active(cur, out);
      if (in.fallback) active(*in.fallback, out);
      return;
    }
    if (n.type == NodeType::SubNetwork && in.sub) Eval{*in.sub, in.sub->net_}.active(*in.sub->root_, out);
    for (auto& k : in.kids) active(*k, out);
  }
  void clips(const Instance::Inst& in, std::vector<Instance::ClipPhase>& out) const {
    const Node& n = net.nodes[in.node];
    if (n.type == NodeType::Clip && in.duration > 0) out.push_back({in.clip.name, in.time / in.duration});
    for (auto& l : in.layers) clips(*l.state, out);
    if (in.fallback) clips(*in.fallback, out);
    if (n.type == NodeType::SubNetwork && in.sub) Eval{*in.sub, in.sub->net_}.clips(*in.sub->root_, out);
    for (auto& k : in.kids) clips(*k, out);
  }
};

Instance::Instance(const Network& net, ClipLookup clips) : net_(net), clips_(std::move(clips)) {
  Eval e{*this, net_};
  root_ = e.make(net_.root, nullptr, nullptr);
}

Instance::~Instance() = default;

void Instance::setFloat(uint32_t id, float v) { floats_[id] = v; }

void Instance::setFlag(uint32_t id, bool v) {
  if (auto it = net_.flag_bit.find(id); it != net_.flag_bit.end()) {
    flags_ = v ? flags_ | 1u << it->second : flags_ & ~(1u << it->second);
    return;
  }
  bools_[id] = v;
}

void Instance::trigger(uint32_t id) {
  if (auto it = net_.trigger_bit.find(id); it != net_.trigger_bit.end()) triggers_ |= 1u << it->second;
}

void Instance::forceState(uint32_t sm, uint32_t state) { forced_[sm] = state; }

void Instance::setNetwork(uint32_t id, Instance* sub) { networks_[id] = sub; }

void Instance::update(float dt) {
  ++g_update;
  step(dt, 1.f, false);
  g_settled = false;
}

void Instance::settle() {
  ++g_update;
  step(0.f, 1.f, false);
  g_settled = true;
}

void Instance::step(float dt, float w, bool leaving) {
  prevOutBools_ = outBools_;
  if (!g_settled) outFloats_.clear(), outBools_.clear();
  Eval e{*this, net_, leaving};
  e.update(*root_, dt, w);
  triggers_ = 0;
  forced_.clear();
  floats_.clear();
  bools_.clear();
  networks_.clear();
}

bool Instance::getFlag(uint32_t id) const {
  auto it = outBools_.find(id);
  return it != outBools_.end() && it->second;
}

float Instance::getFloat(uint32_t id) const {
  auto it = outFloats_.find(id);
  return it == outFloats_.end() ? -1.f : it->second;
}

std::vector<PoseOp> Instance::pose() const {
  std::vector<PoseOp> out;
  Eval{const_cast<Instance&>(*this), net_}.pose(*root_, out);
  return out;
}

std::vector<uint32_t> Instance::activeStates() const {
  std::vector<uint32_t> out;
  Eval{const_cast<Instance&>(*this), net_}.active(*root_, out);
  return out;
}

std::vector<Instance::ClipPhase> Instance::activeClips() const {
  std::vector<ClipPhase> out;
  Eval{const_cast<Instance&>(*this), net_}.clips(*root_, out);
  return out;
}

}  // namespace gta::mv
