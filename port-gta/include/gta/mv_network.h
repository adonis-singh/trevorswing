// MoVE network evaluator for onfoothuman.mrf (docs/re-gta/locomotion.md, Move network). The network comes from
// gta-re/mrf_export.py (CodeWalker XML -> .mvn line format). Update order, parameter lifetime and sync are checked
// against GTA through the network outputs the motion task reads (tests/gta/gta_mv_network.cpp).
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gta::mv {

enum class NodeType : uint8_t {
  State, StateMachine, InlinedStateMachine, Tail, Invalid, Clip, Blend, AddSubtract, Merge, BlendN, Filter,
  Expression, SubNetwork, Frame, Pose, Identity, Capture, Extrapolate
};

// A float/bool node input: a literal, a network parameter, or absent.
struct Value {
  enum Kind : uint8_t { None, Literal, Param } kind = None;
  float lit = 0;
  uint32_t param = 0;
};
// Clip, frame filter or expression: dictionary (clip set variable for clips) + name hashes, or a parameter.
struct Asset {
  enum Kind : uint8_t { None, Literal, Param } kind = None;
  uint32_t dict = 0, name = 0, param = 0;
};

enum class CondType : uint8_t { Flag, Trigger, Gt, Ge, Lt, Le, Inside, Outside, TimeGt, TimeLt, Event, BoolExists, BoolEq };
struct Condition {
  CondType type;
  int bit = 0;
  bool invert = false;
  uint32_t param = 0;
  float a = 0, b = 0;  // compare value / range
};

// Transition blend curve by raw value: 0 Linear, 1 SlowOut, 2 SlowIn, 3 (CodeWalker's None; its curve is not located,
// only ped.mrf's ragdoll exit uses it).
enum class Modifier : uint8_t { SlowInSlowOut, SlowOut, SlowIn, None };  // raw values 0..3 (0x1fce350)
enum class Sync : uint8_t { Phase, Tag, None };
enum class Influence : uint8_t { None, Zero, One };

struct Transition {
  int from, to;
  float duration;
  uint32_t duration_param;  // 0: none
  Modifier modifier;
  Sync sync;
  uint32_t tag_flags;
  Asset filter;
  bool detach;
  std::vector<Condition> conds;
};

struct RemapRange {
  float percent, min, length;
};
struct Operator {
  enum Kind : uint8_t { Push, Literal, Add, Mul, Remap } kind;
  uint32_t param = 0;
  float lit = 0, min = 0, max = 0;
  std::vector<RemapRange> ranges;
};
struct Operation {
  int node, pid, extra;
  std::vector<Operator> prog;
};
struct Binding {  // input: parameter -> node parameter; output: node parameter -> parameter
  uint32_t param;
  int node, pid, extra;
};
struct EventBinding {
  int node, event;
  uint32_t param;
};

struct Node {
  NodeType type;
  uint32_t name;
  int index;   // NodeIndex within the owning state
  int owner;   // owning State gid (-1 for the root)
  int parent = -1;
  int child = -1, child0 = -1, child1 = -1, fallback = -1;
  struct NChild {
    int node;
    Value weight;
    Asset filter;
  };
  std::vector<NChild> children;
  // state machines; transitions are those leaving this node as a state of its parent machine
  std::vector<int> states;
  int initial = -1;
  std::vector<Transition> transitions;
  uint32_t entry = 0, exit = 0;
  // State
  std::vector<Binding> inputs, outputs;
  std::vector<EventBinding> events;
  std::vector<Operation> ops;
  // Blend, AddSubtract, Merge, BlendN, Filter
  Value weight;
  Asset filter;
  Sync sync = Sync::None;
  uint32_t tag_flags = 0;
  Influence infl0 = Influence::None, infl1 = Influence::None;
  bool merge_blend = false, zero_destination = false;
  uint8_t immutable = 0;  // pair: bit i = the synchronizer does not move child i's clips
  // Clip
  Asset clip;
  bool clip_set = false;  // clip.dict is a named clip set, not a clip set variable (not ported: fatal when played)
  Value phase, rate, delta, looped;
  int flag10 = 0;
  // Expression, SubNetwork
  Asset expression;
  uint32_t subnet_param = 0;
  int tail_source = -1;  // Tail: fallback of the nearest enclosing inlined state machine
};

struct Network {
  std::vector<Node> nodes;
  int root = -1;
  std::unordered_map<uint32_t, int> flag_bit, trigger_bit;  // parameter hash -> bit
  static Network load(const std::string& path);
  int find(uint32_t name) const;  // gid of the node named `name`; fatal if absent or ambiguous
};

// Pose program of one update, run on a stack of poses: Clip pushes, Empty pushes nothing-animated, Blend/Add/Merge
// pop two (a below b) and push the result, Filter/Expression modify the top.
struct PoseOp {
  enum Kind : uint8_t { Clip, Empty, Blend, Add, Merge, Filter, Expression } kind = Empty;
  float weight = 0;  // Blend: a + (b - a) * w; Add: a + b * w; Expression: weight
  Asset asset;       // Clip: clip set variable + clip; Filter/Merge/Blend/Add: frame filter; Expression
  float time = 0;    // Clip: seconds
  float duration = 0;
  bool looped = false;
};

// A clip's MoveEvent tag or heel (`foot`): the network outputs bool `id` in an update whose phase interval meets
// [start, end].
struct ClipEvent {
  float start, end;
  uint32_t id;
  bool foot = false;
};
// A Foot tag with Heel=true: the keys of tag synchronizers with flags LeftFootHeel|RightFootHeel.
struct SyncTag {
  float phase;  // start
  int index;    // in the clip's tag list
  bool right;
};
struct ClipData {
  float duration;  // seconds
  std::vector<ClipEvent> events;
  bool tag_list = false;          // the clip has a tag list
  std::vector<float> tag_phases;  // start phase of every tag, in tag list order
  std::vector<SyncTag> sync_tags; // in tag list order
};
// `clip` in the clip set bound to variable `var` of the network; null when the set (with its fallbacks) has no such
// clip.
using ClipLookup = std::function<const ClipData*(uint32_t var, uint32_t clip)>;

class Instance {
 public:
  Instance(const Network& net, ClipLookup clips);
  ~Instance();
  // Inputs for the next update (the motion task's SetFloat/SetFlag/SendTrigger).
  void setFloat(uint32_t id, float v);
  void setFlag(uint32_t id, bool v);
  void trigger(uint32_t id);
  // ForceStateChange 0x16154b0: state machine `sm` enters `state` at the next update, without a transition.
  void forceState(uint32_t sm, uint32_t state);
  // Network parameter: a SubNetwork node reading `id` plays `sub` in place (from the update that receives it), with
  // sub's own parameters and clip set bindings. `sub` must outlive this instance and is updated only through it.
  void setNetwork(uint32_t id, Instance* sub);
  void update(float dt);
  // GTA's second update in a frame, after the tasks, with dt 0 (while aiming, at a jump landing's insert): it takes
  // the inputs, and its outputs stay readable through the next update.
  void settle();
  // Outputs of the last update (GetFlag 0x16156b0 / GetFloat 0x16157e0).
  bool getFlag(uint32_t id) const;
  float getFloat(uint32_t id) const;  // -1 when absent
  std::vector<PoseOp> pose() const;
  // Active state names from the root down, for diagnostics.
  std::vector<uint32_t> activeStates() const;
  // Clips of every active state and transition layer with their phases, for diagnostics.
  struct ClipPhase {
    uint32_t clip;
    float phase;
  };
  std::vector<ClipPhase> activeClips() const;

  struct Inst;

 private:
  const Network& net_;
  ClipLookup clips_;
  std::unordered_map<uint32_t, float> floats_;
  std::unordered_map<uint32_t, bool> bools_;
  uint32_t flags_ = 0, triggers_ = 0;
  std::unordered_map<uint32_t, uint32_t> forced_;  // state machine name -> state name
  std::unordered_map<uint32_t, Instance*> networks_;
  std::unordered_map<uint32_t, float> outFloats_;
  std::unordered_map<uint32_t, bool> outBools_, prevOutBools_;  // this update's / the previous update's
  std::unique_ptr<Inst> root_;
  uint64_t steppedIn_ = 0;  // a sub-network: the top-level update that last updated it

  void step(float dt, float w, bool leaving);
  friend struct Eval;
};

}  // namespace gta::mv
