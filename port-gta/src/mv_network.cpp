#include "gta/mv_network.h"

#include <algorithm>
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
      {"Filter", NodeType::Filter}, {"Expression", NodeType::Expression}, {"SubNetwork", NodeType::SubNetwork}};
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
      else if (t[5] == "Linear") tr.modifier = Modifier::Linear;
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
      if ((t[2] == "None") != (p.clip.kind == Asset::Param) || (t[2] != "None" && t[2] != "VariableClipSet"))
        fail("clip container " + t[2]);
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

struct Instance::Inst {
  int node;
  Inst* tail = nullptr;  // Tail: the instance of the fallback it reads; state machines: the one their states inherit
  std::vector<std::unique_ptr<Inst>> kids;  // child/child0/child1 or BlendN children, in node order
  std::vector<Inst*> byIndex;               // State: instances of its context nodes by NodeIndex
  // node parameters (from literals, inputs and operations)
  float weight = 0;
  std::vector<float> childWeights;
  Asset filter, clip;
  bool looped = false;
  float rate = 1, delta = 0;
  // Clip
  float time = 0, duration = 0;
  bool phaseSet = false;
  float phase = 0;
  // state machines: layers[0] oldest; layer i > 0 blends in over its transition; the last is the active state
  struct Layer {
    std::unique_ptr<Inst> state;
    float time = 0;  // time in state
    float t = 0, duration = 0;
    Modifier modifier = Modifier::Linear;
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

struct Eval {
  Instance& I;
  const Network& net;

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
        break;
      case NodeType::BlendN:
        for (auto& c : n.children) {
          in->kids.push_back(make(c.node, state, inlined));
          in->childWeights.push_back(lit(c.weight, 0));
        }
        in->filter = n.filter;
        break;
      case NodeType::Filter:
        in->kids.push_back(make(n.child, state, inlined));
        in->filter = n.filter;
        break;
      case NodeType::Expression:
        in->kids.push_back(make(n.child, state, inlined));
        in->weight = lit(n.weight, 1);
        break;
      case NodeType::Clip:
        in->clip = n.clip;
        in->rate = lit(n.rate, 1);
        in->delta = lit(n.delta, 0);
        in->looped = lit(n.looped, 0) != 0;
        if (n.phase.kind == Value::Literal) in->phaseSet = true, in->phase = n.phase.lit;
        break;
      case NodeType::Invalid:
      case NodeType::SubNetwork:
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
    } else {
      sm.layers.clear();
    }
    sm.layers.push_back(std::move(l));
  }

  bool cond(const Condition& c, float time) {
    switch (c.type) {
      case CondType::Flag: return bool(I.flags_ >> c.bit & 1) != c.invert;
      case CondType::Trigger: return bool(I.triggers_ >> c.bit & 1) != c.invert;
      case CondType::TimeGt: return time > c.a;
      case CondType::TimeLt: return time < c.a;
      case CondType::Event: {
        auto it = I.outBools_.find(c.param);
        return (it != I.outBools_.end() && it->second) == (c.a != 0);
      }
      case CondType::BoolExists: return (I.bools_.count(c.param) != 0) == (c.a != 0);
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

  // `w`: the weight of this node in the pose (product of blend weights from the root); clip tags below
  // kTagWeight are not reported (0x1fc8080).
  static constexpr float kTagWeight = 0.01f;

  void update(Instance::Inst& in, float dt, float w) {
    const Node& n = net.nodes[in.node];
    switch (n.type) {
      case NodeType::State:
        applyState(in);
        update(*in.kids[0], dt, w);
        outputs(in);
        return;
      case NodeType::StateMachine:
      case NodeType::InlinedStateMachine: {
        if (in.fallback) update(*in.fallback, dt, w);
        auto& cur = in.layers.back();
        cur.time += dt;
        for (auto& tr : net.nodes[cur.state->node].transitions) {
          bool all = true;
          for (auto& c : tr.conds) all = all && cond(c, cur.time);
          if (!all) continue;
          if (std::find(n.states.begin(), n.states.end(), tr.to) == n.states.end())
            fail("transition to a state outside its machine");
          if (uint32_t x = net.nodes[cur.state->node].exit) I.outBools_[x] = true;
          enter(in, tr.to, &tr);
          break;
        }
        for (size_t i = 1; i < in.layers.size(); i++) {
          auto& l = in.layers[i];
          l.t = l.duration > 0 ? std::min(1.f, l.t + dt / l.duration) : 1.f;
        }
        for (size_t i = 0; i < in.layers.size(); i++) {
          float lw = w * (i > 0 ? curve(in.layers[i].modifier, in.layers[i].t) : 1.f);
          for (size_t j = i + 1; j < in.layers.size(); j++) lw *= 1 - curve(in.layers[j].modifier, in.layers[j].t);
          update(*in.layers[i].state, dt, lw);
        }
        for (size_t i = in.layers.size(); i-- > 1;)
          if (in.layers[i].t >= 1) {
            in.layers.erase(in.layers.begin(), in.layers.begin() + i);
            in.layers[0].t = 0;
            break;
          }
        return;
      }
      case NodeType::Clip: {
        if (in.clip.kind != Asset::Literal) return;
        const ClipData& cd = I.clips_(in.clip.dict, in.clip.name);
        in.duration = cd.duration;
        if (in.phaseSet) in.time = in.phase * in.duration, in.phaseSet = false;
        float p0 = in.time / in.duration;
        float t = in.time + dt * in.rate;
        bool wrapped = false;
        if (in.looped) {
          if (t >= in.duration) event(in, 0), t = std::fmod(t, in.duration), wrapped = true;
        } else if (t >= in.duration && in.time < in.duration) {
          event(in, 1);
          t = in.duration;
        }
        in.time = std::min(t, in.duration);
        float p1 = in.time / in.duration;
        if (w < kTagWeight) return;
        for (auto& e : cd.events) {
          bool hit = wrapped ? (e.end >= p0 || e.start <= p1) : (e.end >= p0 && e.start <= p1);
          if (hit) I.outBools_[e.id] = true;
        }
        return;
      }
      case NodeType::Blend:
        update(*in.kids[0], dt, w * (1 - in.weight));
        update(*in.kids[1], dt, w * in.weight);
        return;
      case NodeType::AddSubtract:
        update(*in.kids[0], dt, w);
        update(*in.kids[1], dt, w * in.weight);
        return;
      case NodeType::BlendN: {
        float sum = 0;
        for (float c : in.childWeights) sum += std::max(c, 0.f);
        for (size_t i = 0; i < in.kids.size(); i++)
          update(*in.kids[i], dt, sum > 0 ? w * std::max(in.childWeights[i], 0.f) / sum : 0.f);
        return;
      }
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

  static float curve(Modifier m, float t) {
    switch (m) {
      case Modifier::Linear: return t;
      case Modifier::SlowInSlowOut: return t * t * (3 - 2 * t);
      case Modifier::SlowIn: return t * t;
      case Modifier::SlowOut: return 1 - (1 - t) * (1 - t);
    }
    return t;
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
        out.push_back(op(PoseOp::SubNetwork));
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
    for (auto& k : in.kids) active(*k, out);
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

void Instance::update(float dt) {
  outFloats_.clear();
  outBools_.clear();
  Eval e{*this, net_};
  e.update(*root_, dt, 1.f);
  triggers_ = 0;
  floats_.clear();
  bools_.clear();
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

}  // namespace gta::mv
