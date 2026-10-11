// The WAM combat graph: MSM2's NodeGraph runtime (0x2bc....) as it runs the hero's WAM graph, and the WAM node
// handlers (docs/re/wam.md). The graph comes from gta/plugin/tools/wam_graph.py (TSWAM001: the node defs as MSM2
// loads them, in MSM2's layout). Runtime objects keep MSM2's layouts where handlers read them: the runtime node
// (+0x18 def, plug handle slots from +0x28), the WAM context (WAMGraphInstance +0xa8) and the candidate list (+0xb0).
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace msm2::finisher {
class TrackerEnv;
}

namespace msm2::wam {

// Insomniac's crc32 of a type or field name (msm2lib.core.crc32_name).
constexpr uint32_t Crc32Name(std::string_view s) {
  uint32_t v = 0xEDB88320u;
  for (char ch : s) {
    uint32_t x = (v ^ uint8_t(ch)) & 0xff;
    for (int k = 0; k < 8; ++k) x = (x & 1) ? (x >> 1) ^ 0xEDB88320u : x >> 1;
    v = (v >> 8) ^ x;
  }
  return v;
}

struct GraphPlug {
  uint32_t field;    // crc32 of the def member's name
  uint32_t defOff;   // the plug object's offset in the def
  uint64_t id;       // 0: a plug field the asset leaves out (a private signal, no connection)
  uint32_t type;     // the plug's reflect type hash
  uint8_t output;
  uint8_t element;   // an element of an array member ("Signals", "In", "AnimVariety", "Tags")
  uint16_t valueSize;  // its value object (+0x18): the plug type's size - 0x18
};

struct GraphNode {
  uint32_t cls;      // the NodeDef type hash
  uint8_t* def;      // the def image (MSM2 layout)
  uint64_t id;
  uint32_t firstPlug, plugCount;
};

// TSWAM001: the loaded graph (393 nodes, 502 connections in Peter's spiderman_default.wam.nodegraph).
class Graph {
 public:
  // id: the graph asset's id (MSM2's graph record +0x08; the context's graph lists hold it).
  Graph(std::vector<uint8_t> file, uint64_t id);
  uint64_t id;
  uint32_t typeHash = 0;
  std::vector<GraphNode> nodes;
  std::vector<GraphPlug> plugs;
  std::vector<std::pair<uint64_t, uint64_t>> conns;  // source plug id -> target plug id, asset order

 private:
  std::unique_ptr<uint8_t[]> blob_;
};

// The candidate list a graph run fills (0xfca810's out, 0x290 bytes): 16 entries of 0x20 at +0 (count +0x200), the
// named-insert stack +0x208 (count +0x248), +0x268..+0x290 (a perch the FindPerch node found), +0x291 (CollisionFeature
// ran).
struct Candidate {
  uint8_t* node;          // +0x00 the WAMActionNode runtime object
  uint32_t required;      // +0x08 its +0xc0 (NumRequiredTargets)
  uint32_t targets[2];    // +0x0c
  uint32_t targetCount;   // +0x14
  uint32_t pass;          // +0x18 the context's +0x20 when it was added
  uint32_t pad1c;
};
struct Candidates {
  Candidate entry[16];      // +0x000
  int32_t count;            // +0x200
  uint32_t pad204;
  uint8_t* inserts[8];      // +0x208 WAMCheckNamedInsertNode runtime objects
  int32_t insertCount;      // +0x248
  uint8_t pad24c[0x268 - 0x24c];
  uint8_t perch[0x28];      // +0x268
  uint8_t pad290;
  uint8_t collisionRan;     // +0x291 (0xfd78e0)
  uint8_t pad292[6];
};
static_assert(offsetof(Candidates, count) == 0x200 && offsetof(Candidates, insertCount) == 0x248 &&
              offsetof(Candidates, perch) == 0x268 && offsetof(Candidates, collisionRan) == 0x291 &&
              sizeof(Candidates) == 0x298);

// The WAM context a graph run reads (0xfc7b30's stack +0x6c8 .. 0x150 bytes, MSM2 layout; built by 0xfc9460 (user,
// +0x00), 0xfc97e0 (target, +0x70), 0xfc9600 (graph ids, +0xf0), 0xfca810 (+0xc8.. the multi-target lists)).
struct Context {
  uint8_t b[0x150];
  template <class T> T& at(size_t off) { return *reinterpret_cast<T*>(b + off); }
  template <class T> const T& at(size_t off) const { return *reinterpret_cast<const T*>(b + off); }
};

// What handlers read outside the graph and the context: actors (the context holds actor pointers, opaque here),
// moves. Implemented by the picker's host and the tests.
class World {
 public:
  virtual ~World() = default;
  virtual uint64_t ActorOf(uint32_t handle) = 0;                // 0x28a8970: 0 for no actor
  virtual uint32_t HandleOf(uint64_t actor) = 0;                // (actor +8 & 0x7ff) << 20 | actor +0xc & 0xfffff
  virtual bool ActorPosition(uint64_t actor, float out[3]) = 0;  // 0x378800
  virtual const uint8_t* Move(uint32_t handle) = 0;             // 0xfbe2c0: the move object, null for none
  // 0xfb5510(actor, x): the actor's WAMTarget near the ground within x (0xfdde70), else its MoverStandard +0x6e0 <=
  // [0x99c9b40], else true.
  virtual bool TargetNearGround(uint64_t actor, float x) = 0;
  // 0x1069280([cache+0x78]): the hero's character kind (HeroCharacterManager); -1 without that component.
  virtual int32_t CharacterKind() = 0;
  // The hero's inventory (0xf06f50, its +0xc8, 0x14b4290) vf+0x178(item, 1): owns the item config asset; false
  // without the inventory.
  virtual bool HasItem(int64_t item) = 0;
  // 0x3258070(actor, hash, 1): the actor's anim component (0xba9e3a0, +0x70) has the graph driver hash (0x28f8cb0 on
  // +0x88); false without the component.
  virtual bool DriverExists(uint64_t actor, uint32_t hash) = 0;
  // WAMCanDoFinisherOnTarget 0xfd7700 / WAMCanFinisherKillTarget 0xfd7770 (msm2/finisher.h NodeCanDo / NodeCanKill): the
  // environment that resolves the tracker handle of the target's WAMTarget (ctx +0x80, +0x6c) and answers the tracker's
  // reads. Null for a world without finishers: a graph that reaches those nodes then throws.
  virtual finisher::TrackerEnv* FinisherEnv() { return nullptr; }
};

class Instance;
using Handler = void (*)(Instance&, uint8_t* node);
struct HandlerInfo;
struct NodeClass;
// The node classes and handlers a graph instance binds (the type registry 0x2bc6240 and the (node type, plug field)
// handler registry 0x2bc6220): the WAM graph's (port/wam/nodes.cpp), or another graph's (the bot react graph,
// port/bot/react_graph.cpp).
struct Registry {
  const HandlerInfo* (*handler)(uint32_t cls, uint32_t field);
  const NodeClass* (*nodeClass)(uint32_t cls);
};
const Registry& WamRegistry();

// One graph instance (0x2bc3d90's 0x138-byte instance with its signals, entries and runtime nodes, and the
// WAMGraphInstance data object +0x118).
class Instance {
 public:
  Instance(const Graph& g, World& world, const Registry& registry = WamRegistry());
  ~Instance();
  Instance(const Instance&) = delete;
  Instance& operator=(const Instance&) = delete;

  // 0xfccf40 + 0xfccc50: one run of the graph on ctx, adding candidates to out.
  void Run(Context& ctx, Candidates& out);
  // 0x2bc5dd0 + 0x2bc4c30: the signal of entry `handle` queued, then the queue run (a run another graph's runner
  // drives: the bot react graph's start nodes, port/bot/react_graph.cpp).
  void RunSignal(uint32_t handle);
  // The other graph's runner data its handlers read (the bot react graph: msm2::bot::ReactRun).
  void* user = nullptr;

  // Handler services (the NodeGraph runtime functions they call).
  void Fire(uint32_t handle);                 // 0x2bc5ec0 + 0x2bc5dd0: queue the entry's signal
  const uint8_t* Pull(uint32_t handle);       // 0x2bc5ec0 + 0x2bc23d0 + 0x2bc2430: the value object of a data input
  uint64_t PlugOf(uint32_t handle) const;     // 0x2bc5ec0 + 0x2bc5e80: the entry's plug id
  uint8_t* ValueOf(uint32_t handle);          // the value object of the entry's signal (0x2bc2430)
  uint32_t HandleOfPlug(uint32_t plug) const; // the entry handle of a graph plug (the instance map +0x10)
  uint32_t HandleOfPlugId(uint64_t id) const; // the same by plug id (0x2bc5b30's map); 0 for id 0
  // The graph's connections from (asSource: its +0x108 map) or into (+0xe0) the entry's plug.
  bool Connected(uint32_t handle, bool asSource) const;
  void SetStart(uint32_t handle) { start_ = handle; }        // 0xfcc260
  void AddAction(uint8_t* node) { actions_.push_back(node); }  // the data object's +0x138 list
  Context& ctx() { return *ctx_; }
  Candidates& out() { return *out_; }
  World& world() { return world_; }
  const Graph& graph() const { return g_; }
  // The trace of handler entries run (0x2bc5cb0's entries: the owning node index, the handler's rva or 0), for
  // replays against recorded traces.
  struct Step { int32_t node; uint32_t fn; };
  std::vector<Step>* trace = nullptr;

  struct Entry;
  struct Signal;

 private:
  void RunQueue();  // 0x2bc4c30
  void Call(int32_t entry);
  const Graph& g_;
  World& world_;
  Context* ctx_ = nullptr;
  Candidates* out_ = nullptr;
  std::vector<Entry> entries_;
  std::vector<int32_t> plugEntry_;
  std::vector<Signal> signals_;
  std::vector<std::unique_ptr<uint8_t[]>> nodes_;  // runtime node objects (null for classes without one)
  std::vector<int32_t> queue_;                    // 0x2bc5dd0 / 0x2bc4c30 ring (FIFO: the graph's +0x178 is 0)
  size_t head_ = 0;
  uint32_t start_ = 0;                             // the WAMStartSelectionNode's StartSelection output (0xfcc260)
  std::vector<uint8_t*> actions_;                  // WAMGraphInstance +0x148: the action nodes (their bind's list)
  friend struct Binder;
};

}  // namespace msm2::wam
