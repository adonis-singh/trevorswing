// The hero's animation graph runtime (engine code): animset classes, per-layer instances, crossfades, the
// per-frame clock and the node-tree durations the traversal states read back through msm2::anim::AnimGraph.
// RVAs and derivations: docs/log/anim-blend.md. Data: anim/graph_data.py (the hero's MSM2 animset).
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "msm2/anim.h"
#include "msm2/assets.h"
#include "msm2/pose.h"

namespace msm2::animgraph {

// ---- animset data ---------------------------------------------------------------------------------------

// Class record (animset section 0x66CA6C6F, file layout) and its node blob (section 0x73CEE17F).
struct ClassDef {
  uint32_t w[20];
  std::vector<uint8_t> blob;
  uint32_t hash() const { return w[0]; }
  uint32_t flags() const { return w[2]; }   // instance +0x04 bits: 4 loop, 0x200 no phase sync
  uint32_t root() const { return w[4]; }    // root node byte offset
  uint32_t nodes() const { return w[5]; }
  uint32_t vars() const { return w[6]; }    // variable bindings, 12 bytes: {u32 hash, u16, u16 target, u8 flags}
  uint32_t varOff() const { return w[7]; }
  uint32_t tags() const { return w[8]; }    // tag bindings, 16 bytes
  uint32_t tagOff() const { return w[9]; }
  uint32_t transitions() const { return w[10]; }  // sorted {u32 class hash, f32 seconds}
  uint32_t transOff() const { return w[11]; }
  uint32_t layer() const { return w[12]; }
  float word(int i) const;  // words 14..17 as floats (instance +0x41c..+0x428)
};

// A clip group entry as 0x28f5880 loads it (16-byte record): its data holds the tags, a {-1, -1} terminator, the
// variant keys and one weight byte per variant.
struct GroupEntry {
  std::vector<std::pair<uint32_t, uint32_t>> tags;  // sorted by key; value kTagAny matches anything
  std::vector<uint32_t> variants;                   // clip lookup keys (0x28f7d90 picks one)
  std::vector<uint8_t> weights;                     // per variant
  uint8_t flags = 0;                                // record +8: bit 0 uniform pick, else weighted
  uint16_t weightSum = 0;                           // record +0xe
};

// A clip event queried by native traversal processors (anim/graph_data.py EVENT_TYPES).
struct ClipEvent {
  uint32_t type = 0;   // payload class hash
  uint32_t group = 0;
  uint16_t time = 0;   // clip fraction x 65535
  uint16_t kind = 0;
  std::vector<std::pair<uint32_t, uint32_t>> fields;  // payload {name hash, f32 bits / integer / string hash}
  const uint32_t* Field(uint32_t name) const;          // nullptr if the payload does not set it
  std::optional<assets::AnimEvent> authored;  // native audio names/ids/enums; empty in numeric TSAG metadata
  uint32_t nativeIndex = 0xffffffff;  // owning installed clip's original event-table index; not in TSAG
};

// One animset's clip lookup entry for a key a clip node (+0x2c) or a group variant names.
struct ClipDef {
  enum Kind : uint32_t { Clip = 0, Group = 1, Missing = 3 } kind;  // TSAG kind 2 is not written
  uint32_t id = 0;       // Data::clips key: the lookup key, or an alias for a later animset's record of the same key
  uint32_t key = 0;      // the clip lookup key (runtime clip +0x38)
  uint32_t animset = 0;  // index in the actor's AnimSets: a group's own, a clip's first one with this asset
  uint64_t asset = 0;    // a clip's asset id (runtime clip +8)
  uint32_t next = 0;     // a group: the id of the key's record in the next animset that has it (0x28f87c0), 0 none
  uint32_t flags = 0;           // built header word 2 (0x40 additive)
  float fps = 0, duration = 0;  // runtime clip +0x40, +0x44
  uint32_t segments = 1;        // runtime clip +0x48 byte
  uint32_t frames = 0;          // runtime clip +0x34
  uint32_t motionFrames = 0;    // motion section u16 +0x44 (0 without one)
  std::vector<int8_t> sync;     // native scalar read extent, including the phase==1 endpoint; raw DAT1 i8
  std::vector<ClipEvent> events;  // sorted by time
  uint32_t defaultEntry = 0xffff;
  std::vector<GroupEntry> group;
};

// The hero's clips as the pose commands sample them: a resolved clip's .animclip (ClipDef::asset, the asset its
// animset's lookup section 0xB79CF1D7 gives the key: 24-byte {u32 key, u32 kind, i32 -1, u64 asset id, u32 0}, sorted
// by key) is decoded from the install on first use.
struct Data;
class Clips {
 public:
  Clips(const assets::Archives& archives, std::span<const std::string> animsets, const pose::Rig& rig);
  // The clip's record sampling its bulk frames (bulk) or its resident ones (assets::AnimClip::Frames).
  const pose::Clip& Get(const ClipDef& clip, bool bulk) const;
  // The clip's animset's modifier (nullptr: none); fails on an animset the stack does not have.
  const pose::Modifier* Modifier(const ClipDef& clip) const;
  // Adds native audio payloads to traversal metadata in the install's original table order.
  // Verifies every existing event against that table; never sorts equal-time events by type.
  std::span<const ClipEvent> Events(const ClipDef& clip) const;
  // Native32B event identity: actual owned payload pointer and original hash/group. Null for payload types
  // outside the traversal/audio reader's scope; never maps a foreign pointer or guesses a source instance.
  const ClipEvent* FindEvent(const Data& data, const pose::CommandEvent& event) const;

 private:
  struct Loaded {
    std::unique_ptr<assets::AnimClip> clip, resident;  // resident: only for a clip with a bulk part
    std::unique_ptr<pose::Clip> record, residentRecord;
  };
  const assets::Archives& archives_;
  std::vector<std::unique_ptr<pose::Modifier>> modifiers_;  // per animset of the stack
  mutable std::unordered_map<uint32_t, Loaded> loaded_;     // by ClipDef::id
  mutable std::unordered_map<uint32_t, std::vector<ClipEvent>> events_;
};
// Installed body actor and its configured AnimSets in native lookup order (28f8cb0/28f9460).
std::string HeroActor(std::string_view hero);
std::vector<std::string> Animsets(const assets::Archives& archives, std::string_view hero);
// A hero's default worn model, whose skeleton (pose::Rig) the hero's clips pose.
std::string HeroModel(std::string_view hero);

constexpr uint32_t kTagAny = 0xfe3ea8d6;
constexpr uint32_t kMissingClassHandle = 0x80000004;  // 28d05c9: failed class lookup; graph is unchanged

struct Data {
  std::unordered_map<uint32_t, ClassDef> classes;
  std::unordered_map<uint32_t, ClipDef> clips;  // by ClipDef::id
  std::unordered_set<uint32_t> eventTypes;      // the payload types the clips' events hold (graph_data.py EVENT_TYPES)
  // Every other payload type on the written clips; true: known not carried (read from the install at run time, or
  // graph_data.py ASKED_NOT_CARRIED).
  std::unordered_map<uint32_t, bool> droppedEventTypes;
  static std::shared_ptr<const Data> Load(const std::string& path);  // "TSAG0006"; aborts on a bad file
  // Whether a query for a payload type can be answered from the clips' events. False: no clip has such an event, or
  // the type is known not carried. Throws for a type the clips have and the data silently dropped: its reader
  // would get "no event" where MSM2 gets one.
  bool CarriesEvent(uint32_t type) const;
  const ClassDef& Class(uint32_t hash) const;  // aborts if absent
};

// ---- runtime ----------------------------------------------------------------------------------------------

// The last variant each clip group entry picked (record +0xb, 0xff after 0x28f5880 loads the animset). It lives
// in the loaded animset, so every graph playing the animset shares it.
struct VariantHistory {
  std::unordered_map<uint64_t, uint8_t> last;  // (group key << 32 | entry) -> last pick
  uint8_t& At(uint32_t group, uint32_t entry) { return last.try_emplace(uint64_t(group) << 32 | entry, 0xff).first->second; }
  // Before each 0x28f7d90 (every clip group variant pick, one-variant entries included): the record, its history
  // byte and the generator it draws from. A replay compares them with, or takes them from, the recorded picks.
  std::function<void(uint32_t group, uint32_t entry, const GroupEntry& record, uint8_t& last, const uint32_t* rng,
                     bool noCommit)> observe;
};

// 0x307ebd0 / 0x307ec20 xorshift128 step on a state the caller owns; returns the new last word.
uint32_t RandomStep(uint32_t rng[4]);
// 0x28f80b0: a draw mapped to [lo, hi] (either order) with the native 64-bit multiply.
int32_t RandomRange(uint32_t rng[4], int32_t lo, int32_t hi);
// 0x28f7d90: a variant index from count weights (stride bytes apart) or uniformly (flags bit 0); a known last
// pick (not 0xff) is avoided unless noCommit. One variant draws nothing.
uint32_t PickVariant(uint8_t flags, const uint8_t* weights, uint32_t stride, uint32_t count, uint16_t weightSum,
                     uint8_t last, uint32_t rng[4], bool noCommit);
// 0x28dd0a0's choice for a random select node (type 7) at node byte offset off: its child list word (+0x2c),
// count (+0x2a) and optional u16 weights (+0x2e, 0xffff none).
uint16_t PickRandomChild(const std::vector<uint8_t>& blob, uint32_t off, uint32_t rng[4]);

// Native tag set (graph +0x158, instance +0x58, a probe's own set after its blob; 0x314 bytes): u16 flags (bit 0
// fingerprinted, bit 1 empty or "any" mode), u16 count, u32 fingerprint (28f3a60), u32 merge source fingerprint
// (28f3970), 96 {u32 key, u32 value} sorted by key, then a {-1, -1} terminator.
struct TagSet {
  alignas(8) std::array<uint8_t, 0x314> bytes{};
  TagSet();  // empty, terminated
  uint16_t Flags() const;
  uint16_t Count() const;
  uint32_t Print() const;  // fingerprint
  std::pair<uint32_t, uint32_t> Entry(uint32_t i) const;
};
// 28f3b50: kTagAny sets (value != 0) or clears the any mode; another key's value 0 removes it, else it is set
// (sorted insert; false when 96 are set). Clears the fingerprinted and any bits.
bool SetNativeTag(void* tags, uint32_t key, uint32_t value);
// 28f3ac0: the key's value, 0 when unset.
uint32_t NativeTagValue(const void* tags, uint32_t key);
// 28daca0 on an instance's pins (+0x36c count, +0x370 sorted {key, value}, at most 8, terminated): pin copies the
// key's value from tags (nothing without tags); unpin moves the later pins down one place without lowering the
// count (native). True when the key was pinned or got pinned. A new pin clears merged +8 (re-merge).
bool PinNativeTag(uint8_t& count, std::array<uint8_t, 0x48>& pins, const void* tags, void* merged, uint32_t key,
                  bool pin);

// 0x28f70b0 for one animset's lookup entry under a tag set: status 0 resolved (clip, entry: 0xffff for a plain clip or
// a random entry), 1 failed, 2 the matched group entry is prevEntry (the node keeps its clip). A group draws from rng
// and, unless noCommit, records its pick in history.
struct ResolvedClip {
  uint32_t status;
  const ClipDef* clip;
  uint16_t entry;
  bool drew;      // a draw was made
};
ResolvedClip ResolveEntry(const Data& data, VariantHistory& history, const ClipDef& entry, const TagSet& tags,
                          uint16_t prevEntry, uint32_t rng[4], bool noCommit);
// 0x28f87c0 for a clip node's key: the animsets of the stack that have the key, in stack order (ClipDef::next); the
// first whose entry does not fail answers. Every animset is taken as enabled (stack +4 bit set).
ResolvedClip ResolveClip(const Data& data, VariantHistory& history, uint32_t key, const TagSet& tags,
                         uint16_t prevEntry, uint32_t rng[4], bool noCommit);
// 0x28f7245: the entry of a clip group a non-empty tag set (not in any mode) matches: the first of the highest
// scoring entries whose every position is equal or a wildcard, the last all-wildcard entry while nothing scored,
// else the default entry; -1 without one (the node resolves no clip).
int64_t MatchGroupEntry(const ClipDef& group, const TagSet& tags);
// Byte offsets of the nodes a class's root reaches (through every child of its blends and selects).
std::vector<uint32_t> ReachableNodes(const ClassDef& cls);
// Instance flag bits (+0x04).
enum : uint32_t {
  kAdditive = 0x2,  // an additive layer entry (0x28d5050 entry +8 bit 0)
  kLoop = 0x4,
  kAllEvents = 0x100,  // its layer crossfade keeps both sides' events (0x28d4f3b, AnimCmd_EmitBlend +4 bit 3)
  kNoSync = 0x200,
  kPushed = 0x20000,  // its last clock pushed a pose node (0x28db140)
  kActive = 0x80000,
  kBlendIn = 0x100000,
  kBlendOut = 0x200000,
  kWeightHeld = 0x400000,
  kWrapped = 0x800000,
  kEnded = 0x1000000,  // 28dbb30: non-looping phase outside [0,1), or duration <= 1e-5
  kFrozen = 0x2000000,    // Restart: bindings and tags no longer update
  kAutoOut = 0x8000000,   // blends out by itself word 16 seconds before the end
};

// A phase sync record (node +0x14, instance +0x3d0): the clip phase t / duration (negative: the clip has no sync
// track), the track's values at the frames i, j around t (0x28b9760) and the fraction between them.
using SyncRecord = pose::SyncRecord;

// Native28b8830/28b9c30 clip phase records and directional sync search; sync includes the native endpoint read.
void ClipPhaseRecord(SyncRecord& out, const ClipDef& clip, float time);
bool FindSyncTime(float& out, const ClipDef& clip, const SyncRecord* source, bool wrap, float phase);

// 28f3a60: actual inline native tag set, including dirty/empty flags and terminator.
// Caller supplies the header plus count*8 entries and one writable terminator (offset +0xc).
void FingerprintTags(void* tags);
//28f3970: sorted inherited tag set plus terminated pin overrides, native 96-entry output limit.
void MergeNativePinnedTags(void* out, const void* inherited, const void* pins);
//28dae90: copy the native phase/cache fields in instruction order, retaining aliasing and +8 dirty bit.
void CopyNativeClock(void* out, const void* source);
//9efc4c0: native node-type strides shared by construction, binding clones and the graph reader.
inline constexpr std::array<uint8_t, 13> NodeSizes{0, 104, 56, 56, 0, 60, 80, 56, 76, 52, 44, 44, 68};
//28dab40/28daba0: common crossfade arithmetic for owned and native-layout instances.
struct BlendState {
  uint32_t flags;
  float elapsed, weight, seconds, inverse;
};
void StartBlendIn(BlendState& state, float seconds);
void StartBlendOut(BlendState& state, float seconds, bool restart);
void AdvanceBlend(BlendState& state, float delta); //28db420, native unordered comparisons and operand order

// 28d2b60: native retained graph binding lifecycle. Caller owns runtime (0x470 bytes), linked layer slots,
// current-handle table and registry/pool. Services are required; allocation may return null.
// Graph's owned-instance adapter does not yet host this stage.
struct BindingEnv {
  virtual ~BindingEnv() = default;
  virtual void* Lookup(uint32_t handle) = 0;                       //28b6720
  virtual uint32_t Ready(void* instance, bool resolve) = 0;         //28d7b40
  virtual void* Allocate(size_t size) = 0;                         //28b3cd0
  virtual void RetainClip(void* clip) = 0;                        //28bff50, actual clip registry owner
  virtual void Clone(void* out, void* blob, void* source);        //28d9290, portable default
  virtual void CopyClock(void* out, void* source);                 //28dae90, portable default
  virtual void Insert(void* runtime, uint32_t* result, void* instance, float blend,
                      std::span<const uint8_t, 0x28> options) = 0; //28cff60
  virtual void BlendOut(void* instance, float seconds, bool restart); //28daba0, portable default
  virtual void BlendIn(void* instance, float seconds);             //28dab40, portable default
  virtual void FreezePins(void* instance);                        //28dae00, portable default
};
//28b6720: borrowed graph-instance registry (+2a0 points to 16384 native 16-byte slots).
//Zero/negative handles reject; low14 selects the slot and bits14..29 match its generation at+a.
void* LookupNativeInstance(const void* registry, uint32_t handle);
//28d9290: distinct allocated 0x470-byte header and blob; source pins have a trailing entry.
//Node bytes are copied in 16-byte blocks only; registry retains remain required through env.
bool CloneNativeInstance(void* out, void* blob, const void* source, BindingEnv& env);
void RefreshNativeBindings(void* runtime, BindingEnv& env);
//28d9be0: native variable entry targets the owned blob (+20) or real ramp workspace (+38).
//kind0/1 writes four bytes, kind2 writes eight; disabled/frozen bindings preserve their bytes.
bool WriteNativeVariable(void* instance, const void* entry, const void* value, uint8_t kind);

//28cff60 services. Actor time is read from the actual actor or native fallback clock,
//not inferred from a clip phase or frame delta. Pool/registration and initial-clock calls remain required.
struct InsertionEnv {
  virtual ~InsertionEnv() = default;
  virtual void* Actor(void* runtime) = 0;                         //28a8970
  virtual double Time(void* actor);                              //28a5340, portable default
  virtual double FallbackTime() = 0;                             //c10e6e0
  virtual void UpdateBlends(void* runtime, float seconds) = 0;    //28d5050, selector/output zero
  virtual bool Admit(void* runtime, void* instance);             //28d1060, portable default
  virtual void ReturnSlot(void* runtime, void* slot);             //28d20a0, portable default
  virtual const void* Transition(void* predecessor, uint32_t cls); //28d7da0, portable default
  virtual uint32_t Register(void* instance) = 0;                 //28b3700, ba9da60 registry, flags zero
  virtual void Prepare(void* runtime, void* instance);            //28d4ac0, portable default
  virtual void Clock(void* instance, const SyncRecord* source, uint8_t noSync) = 0; //28db140, output/modifier/dt zero
  //28d1d20: true only when at least one active instance exists and all loop.
  virtual bool AllActiveLooping(void* runtime, BindingEnv& binding);
};
//28cff60: options may be null, otherwise the native 0x28-byte request record.
//Return is whether a new slot was allocated; result/instance+42c carry the actual registry/error handle.
bool InsertNativeInstance(void* runtime, uint32_t* result, void* instance, float blend,
                          const void* options, BindingEnv& binding, InsertionEnv& env);

// One requested class (0x470-byte engine instance). Comments give the engine offsets.
struct Instance {
  const ClassDef* cls;
  std::vector<uint8_t> blob;           // +0x20 node blob copy: bound variables and per-node runtime fields
  // per node word: the clip a clip node resolved (node +0x40). The blob keeps the node's own fields: the tag
  // fingerprint it resolved with (+0x30) and its group entry (+0x64, 0xffff none).
  std::vector<const ClipDef*> clipOf;
  // per node word: the root pass (RootNode) in which 0x28dc900 last reached the clip node. A 1-D blend or a select
  // reaches only its current children, so a clip node outside them keeps the clip of the tags of its last visit.
  std::vector<uint32_t> reachedIn;
  uint32_t pass = 0;
  bool Reached(size_t word) const { return pass != 0 && reachedIn[word] == pass; }
  uint8_t pinCount = 0;                // +0x36c
  std::array<uint8_t, 0x48> pins{};    // +0x370 (PinNativeTag)
  // +0x50: the graph's tag set, or a probe's own: 0x28d3aa0 copies the actor set (graph +0x158) after the node blob
  // (the fall's 0x28f3b50 writes e + 0x470 + blob size). Copies of an instance share it.
  TagSet* tags = nullptr;
  std::shared_ptr<TagSet> ownTags;
  TagSet merged;                       // +0x58: the tags at init, then tags with the pins over them (28f3970)
  // +0x3b8: the generator its random choices draw from: the graph's (runtime +0x410) for requested instances, a
  // probe's own copy of it (0x28d3aa0). Copies of an instance draw from the same one.
  uint32_t* rng = nullptr;
  std::shared_ptr<std::array<uint32_t, 4>> ownRng;
  uint32_t identity = 0;               // +0x3c8: FNV of the clips its last evaluation visited (0x28de27a)
  uint32_t handle;
  uint32_t flags;       // +0x04
  int layer;            // +0x1e
  uint32_t updates = 0; // +0x3e4
  float step = 0;       // +0x3e8 dt * rate of the last advance
  float stepPhase = 0;  // +0x3ec
  float prevPhase = 0;  // +0x3f0
  float phase = 0;      // +0x3f4 normalised time
  uint16_t loops = 0;   // +0x3fc
  uint16_t prevLoops = 0;  // +0x3fe the loops at the previous phase
  float duration = 0;   // +0x400
  float rate = 1;       // +0x404
  float blendRate = 1;  // +0x408
  float blendElapsed = 0, weight = 0, blendSecs = 0, blendInv = 0;  // +0x40c..+0x418
  std::array<float, 4> words;  // +0x41c..+0x428 class words 14..17
  SyncRecord window;    // +0x3d0 the root node's record after the last clock (0x28db140)
  uint16_t commandOffset = 0xffff;  // +0x3cc, subtree in the last emitted command buffer (28d4f19)
  const uint8_t* commandBuffer = nullptr;  // borrowed; retained updates require the same living Commands
  bool synced = false;  // +0x8 bit 1: a clip node phase-synced in the last clock (0x28dc900)
  bool picked = false;    // a random choice drew from its generator

  float Time() const { return phase * duration; }
};

// 0x28dbb30: update phase/loops/ended flag from the already evaluated node duration. dt=0 or NaN keeps them.
void AdvancePhase(Instance& in, float dt, float duration);

struct LayerCompletion {
  uint64_t ended = 0;    // graph runtime+38 (public graph+a8): any active non-looping ended instance
  uint64_t settled = 0;  // runtime+40 (public graph+b0): such an instance without blend-in/out
};

// The hero graph. Advance() once at the start of every frame (before the hero states), then the states call the
// AnimGraph interface.
class Graph final : public anim::AnimGraph {
 public:
  // The caller retains Clips, Rig and recycled native workspace for this graph's lifetime. Bound instance
  // queries use 28d7820; numerical replay graphs without those actual assets use TSAG metadata.
  void BindEvents(const Clips& clips, const pose::Rig& rig, std::span<uint8_t> scratch) {
    eventSource_ = &clips;
    eventRig_ = &rig;
    eventScratch_ = scratch;
  }
  // A new hero graph: AnimController 0x28cac10's generator reset (0x307eba0), empty tags, the animset's variant
  // history (shared by every graph of the animset).
  Graph(std::shared_ptr<const Data> data, std::shared_ptr<VariantHistory> history);
  // Runtime +0x410: the generator requested instances draw from.
  std::array<uint32_t, 4>& Rng() { return *rng_; }
  // The actor time (0x28a5340: the game clock 0xc10e6e0 for an unscaled actor) of the calls that follow: requests
  // and the binding refresh blend by the actor time since the last blend update (runtime +0x420).
  void SetTime(double actorTime) { time_ = actorTime; }

  // Per frame: 0x28d5050 (crossfade weights, finished instances removed, layer currents), then 0x28d4b80 clocks
  // the instances in slot order (layers ascending, each layer's in slot order) with 0x28db140 (bindings, tags,
  // durations, phase). Each clock's sync source is the record the clock before returned (the first: its layer
  // slot's +0x1c when that has a phase); an instance phase-syncs to it when it follows an instance of its own
  // layer that synced, or (flags 0x400 / 0x800) when the previous layer's / the first layer's current synced;
  // never with class flag 0x200 or a source without a phase. Each returned record goes to its layer slot +0x1c.
  // With emit (0x28d4560 flags 8), the clocks emit the graph's pose commands (0x28d4b80): per instance its nodes,
  // each after the first blended onto the ones before at its entry weight (0x28d5050: 1, the crossfade weight, or
  // +0x410 with kWeightHeld; non-additive ones divided by the layer's running sum), a new layer at its slot's
  // min(sum, 1); a single additive instance onto an empty pose.
  struct Emit {
    pose::Commands& cmds;
    const Clips& clips;
    // The clips whose bulk part is in (AnimClip record +0xb0, Clips::Get); the others' resident frames are sampled.
    // Null: every clip's.
    const std::unordered_set<uint32_t>* attached = nullptr;
    std::unordered_set<uint32_t>* played = nullptr;  // gets the id of every clip this emission plays
  };
  // Starts with 0x28d2b60: when the graph's tags changed since the last advance (their fingerprint), every active
  // instance that is not blending out and has been clocked whose clips the new tags change (0x28d7b40 against
  // +0x3c8) is cloned (frozen, inserted at blend 1 without a clock) and crossfades into itself over its word 17.
  void Advance(float dt, const Emit* emit);
  // Advance's halves: 0x28d4560 up to 0x28d4b80 (binding refresh, 0x28d5050) and 0x28d4b80 (the clocks).
  void AdvanceBlends(float dt);
  void AdvanceClocks(float dt, const Emit* emit);
  // 28d4560 bit4 without bit1/2: advance active phases and shift their retained command subtrees.
  // No bindings, blend update, node evaluation or update-count increment. Keep the last emitted Commands
  // alive; Finish again before pose evaluation. This does not evaluate the pose or retained-command events.
  void AdvanceRetained(float dt, pose::Commands& commands);
  // Actor tags (kFallMode etc.) read by tag bindings and clip groups; value 0 removes the tag (0x28f3b50).
  void SetTag(uint32_t key, uint32_t value);
  std::vector<std::pair<uint32_t, uint32_t>> Tags() const;
  uint32_t Tag(uint32_t key) const { return NativeTagValue(tags_->bytes.data(), key); }  // 0 if unset
  // 0x28daca0 (PinNativeTag) on the instance of the last LayerInstance / HandleInstance: pin keeps the tag's
  // current value for that instance (its tag bindings stop updating, its clip groups match the pinned value).
  void PinTag(uint32_t key, bool pin);
  void SetVarInt(uint32_t hash, int32_t v);  // 0x28ceaf0 (0x28ce990 is the graph's SetTag)
  float Var(uint32_t hash) const;             // a float variable's value; 0 if never set
  int32_t VarInt(uint32_t hash) const;        // an int variable's value; 0 if never set
  struct Variable {
    uint32_t hash;
    uint8_t type;  // 0 int, 1 float; bits preserve the actual stored value
    uint32_t bits;
  };
  std::vector<Variable> Variables() const;  // diagnostic snapshot, sorted by hash
  // 0x28d8c00 (0x28d8b10 mode 1): the bits an instance's nodes hold for a variable, at its binding's first target
  // (bit 15 cleared), last written by Bind (frozen once SetInstanceFlag or Restart stops the binding); nothing when
  // the class has no such binding (the engine leaves the caller's value).
  std::optional<uint32_t> InstanceParam(const Instance& in, uint32_t hash) const;
  // InstanceParam where the caller needs the binding: fails when the class has none.
  uint32_t BoundBits(const Instance& in, uint32_t hash) const;

  // 0x28ce660: the layer's current instance jumps to instance time t: u = clamp(t / duration, 0, 1) (maxss, minss);
  // a looping instance takes loops int(u) and phase u - floor(u), others loops 0 and phase u; previous phase =
  // phase. STAND-IN: the engine also sets +0x8 bit 0, which the port has no field for.
  void SetLayerTime(int layer, float t);
  // An instance's clock set directly (HeroStateBeamMove 0x120c860): loops +0x3fc, phase +0x3f4 and previous phase
  // +0x3f0. STAND-IN: +0x8 bit 0, as SetLayerTime. Aborts on a handle that is not live.
  void SetInstancePhase(uint32_t handle, uint16_t loops, float phase);
  // An instance's rate +0x404 set by handle (HeroWeaponStateFiring's fire animation, 0x14702a0 / 0x1470990); the caller has clamped it to -20 .. 20. Nothing for a
  // handle that is not live.
  void SetInstanceRate(uint32_t handle, float rate);
  // 0x28f3b50 on a probe's own tag set (value 0 removes the tag), then 0x28d7b40: its clip groups re-resolved with
  // it and its durations re-evaluated at its phase (no advance). Aborts on an instance that is not a live probe.
  void SetInstanceTag(const Instance& probe, uint32_t key, uint32_t value);
  // 0x28dafe0(probe, bits, key): nothing on a frozen probe; else its binding of key through 0x28d9be0 (type 0):
  // skipped with entry +8 bit 7, else bits into its target, or into each of its target list with +8 bit 0. Nothing
  // when the class has no such binding. STAND-IN: +0x8 bit 0 on a change, as SetLayerTime. Aborts on an instance
  // that is not a live probe.
  void SetInstanceVar(const Instance& probe, uint32_t key, uint32_t bits);
  // 0x28cadb0(graph, handle, 1.0, 0): the instance blends out over its word 16 seconds (0x28d1a20 at scale 1: not
  // when inactive or already blending out), then the layer currents are re-picked (0x28d5610) and, if it was its
  // layer's current and not blending out before, the layer's new current blends out as well (0x28caf40). Nothing
  // for a handle that is not live.
  void Release(uint32_t handle);
  // 0x28cae60: Release of the current instance of the first layer whose current has class cls; nothing when none
  // has.
  void Remove(uint32_t cls);
  // 0x28cc1a0: the current instance of the first layer (in layer order) whose current has class cls, else nullptr.
  const Instance* CurrentOf(uint32_t cls) const;
  const Instance* Current(int layer) const;
  const Instance* ByHandle(uint32_t handle) const { return Find(handle); }  // nullptr once removed
  const Data& data() const { return *data_; }
  // Instances of a layer in slot order (blending out first, the newest last).
  const std::vector<Instance*>& Layer(int layer) const;
  // The clip a clip node plays now; nullptr when none.
  const ClipDef* NodeClip(const Instance& in, uint32_t nodeOff) const { return in.clipOf[nodeOff / 4]; }

  // A new instance of a class outside the layers (0x28ce180 / 0x28d3aa0) with its own copy of the graph's tags and
  // generator and flag 0x4000000 (its picks leave the variant history), bound and clocked once; it lives until the
  // next Advance.
  const Instance& Probe(uint32_t cls);
  // 0x28d7b40: hash of the resolved clips visited by the selected node tree, or 0 without one. Re-evaluates
  // tags/durations over [0, 1/30] on a copy; the queried instance's clock, pins and node storage stay intact.
  uint32_t Ready(const Instance& in) const;
  LayerCompletion Completion() const { return completion_; }  // 28d4560; last Advance, unchanged by requests
  // 0x28d1f00 (0x28d7de0): class cls has tag key with value (any value when 0) in a clip group entry of one of its
  // clip nodes or in one of its tag bindings; false for a class not in the data.
  bool HasTag(uint32_t cls, uint32_t key, uint32_t value) const;
  // The first event of a payload type over the whole instance (0x28d7820 from time 0 to the end), with its
  // instance time. FirstEvent and EventsOf answer none for a type Data::CarriesEvent refuses, and throw with it.
  struct Event {
    const ClipEvent* ev;
    float time;
    const Instance* in;  // the instance it belongs to
  };
  std::optional<Event> FirstEvent(const Instance& in, uint32_t type) const;
  // Every described event of a payload type over the whole instance, in native final order. FirstEvent limits
  // the native executor to one output before sorting, so it need not be the first item of this unlimited query.
  std::vector<Event> EventsOf(const Instance& in, uint32_t type) const;
  // 28d7820: native commands over 0..end, with its payload type/count filtering and final ordering.
  // Keeps the instance intact. Returned payloads borrow clips; scratch is retained caller input.
  std::vector<pose::CommandEvent> InstanceEvents(const Instance& in, uint32_t type, const Clips& clips,
                                                const pose::Rig& rig, std::span<uint8_t> scratch,
                                                uint32_t maxEvents = 0) const;
  // The clip events the instance's last clock crossed, the per-frame window of the graph evaluation (0x28cde10 ->
  // executor 0x2938e10 -> 0x293e8c0): per clip node from its clip time at the previous phase (+0x3f0) to the one at
  // the phase (+0x3f4), the clip command's times (0x28dddf0: 0x28dbc60, laps for loops, phase x duration for
  // node flag 0x10; nodes with a bound clip phase emit none), events at clip fractions lo <= f < hi as u16
  // (wrapping when the start passes the end), blends kept as in NodeEvents.
  std::vector<Event> Crossed(const Instance& in) const;
  // The events of a layer's last advance that the graph evaluation delivers (0x28d4b80): its instances' Crossed
  // events in slot order, each instance after the first blended onto the ones before it (AnimCmd_EmitBlend
  // 0x291f940, mode 1, channel 0x7f; side a the earlier ones at 1 - w, side c the instance at its weight w).
  // 0x293cc30 keeps an event of side a when 1 - w > 0.498039, of side c when w > 0.501961, at any weight when
  // its kind has bit 1 (channel 0x7f only), and both sides when the instance has kAllEvents. The blends across
  // layers (entries weighted by the layer, 0x28d4ce2) are not ported.
  std::vector<Event> LayerEvents(int layer) const;
  // Bound runtime graphs return the actual selected native frame outputs supplied by SetFrameEvents.
  // Unbound numerical replay graphs use every layer's LayerEvents, in layer order.
  std::vector<Event> Events() const;
  // The character owns emission/evaluation; deliver its actual native outputs before frame consumers run.
  // The graph retains only owned authored descriptors and the actual living instance identities.
  void SetFrameEvents(std::span<const pose::CommandEvent> events);
  const std::vector<Event>& FrameEvents() const { return frameEvents_; }
  // Describe the already selected native outputs with owned authored fields and their actual live instance.
  // Types outside the clip reader's scope stay in the caller's raw records, without an invented descriptor.
  std::vector<Event> DescribeEvents(std::span<const pose::CommandEvent> events, const Clips& clips) const;
  // Root motion of the instance between instance times t0 and t1, 0x28cbdd0: t0 = max(t0, 0); t1 = min(t1,
  // duration - 1e-4), or both min(t0, duration - 1e-4) when |t0 - t1| <= 1e-4; then 0x28d79e0: the instance's
  // commands over [t0, t1] (EvaluateAt) into a 0x2000-byte buffer of stack depth 0x32, run by the root motion
  // interpreter 0x2936380 (pose::RootMotion). q is the rotation from t0 to t1, t the translation in the clip start
  // frame.
  struct RootPose {
    Quat q;
    Vec3 t;
  };
  RootPose RootMotion(const Instance& in, float t0, float t1, const Clips& clips) const;
  // The same run's whole record (pose::RootBlock): pair 0 is RootMotion's, pair 1 the second pair 0x28d79e0's output holds.
  pose::RootBlock RootMotionBlock(const Instance& in, float t0, float t1, const Clips& clips) const;
  // 0x28da330: the instance alone at instance time t (FLT_MAX: its end), as 0x28da620 and the motion warp evaluate
  // it. 0x28db610 on a copy: durations without sync, the clock set to 0 .. min(t, duration - 1e-4), its pose
  // commands (0x28d75c0) into a 0x2000-byte buffer of stack depth 0x32 (header flag 0x20), run on the rig under
  // the identity.
  // attached: as Emit::attached.
  pose::Pose InstancePose(const Instance& in, float t, const Clips& clips, const pose::Rig& rig,
                          const std::unordered_set<uint32_t>* attached) const;

  // anim::AnimGraph
  void SetVar(uint32_t hash, float v) override;
  float LayerTime(int layer) override;
  float LayerDuration(int layer) override;
  float LayerPhase(int layer) override;
  bool NearEnd(float thr, int layer) override;
  void Restart(int layer) override;
  void SetRate(float rate, int layer) override;
  uint32_t Request(uint32_t anim, float blend) override;
  bool LayerInstance(int layer) override;
  bool HandleInstance(uint32_t handle) override;
  void SetInstanceFlag(uint32_t hash) override;  // 0x28db0d0(instance, hash, 1)
  // 0x28db0d0 on the instance of the last LayerInstance / HandleInstance: on stops the variable binding found for
  // hash (its entry byte +8 bit 7, in the instance's blob), off resumes it.
  void SetInstanceFlag(uint32_t hash, bool on);
  void TrackerReset() override {}

  // Graph +0x48. Bit 1: set by the Jump/Fall driver OnExit 0x12e8050, Run OnExit and crawl Idle OnExit 0x13e7ee0,
  // cleared by Run and crawl Idle activation; read by the facing request 0x28c8f30 (root to the clip end).
  uint32_t flags48 = 0;

  // A clip node's clip time at instance phase p after `loops` laps (0x28dddf0 without a bound phase).
  float ClipTime(const Instance& in, uint32_t off, const ClipDef& c, float p, uint16_t loops) const;
 private:
  struct VarValue {
    uint8_t type;  // 0 int, 1 float
    uint32_t bits;
  };
  std::shared_ptr<const Data> data_;
  const Clips* eventSource_ = nullptr;
  const pose::Rig* eventRig_ = nullptr;
  std::span<uint8_t> eventScratch_;
  std::vector<Event> frameEvents_;
  std::shared_ptr<VariantHistory> history_;
  std::unique_ptr<TagSet> tags_;                     // graph +0x158
  std::shared_ptr<std::array<uint32_t, 4>> rng_;     // runtime +0x410
  std::unordered_map<uint32_t, VarValue> vars_;
  std::vector<std::unique_ptr<Instance>> inst_;
  std::vector<std::unique_ptr<Instance>> probes_;
  std::unordered_map<int, std::vector<Instance*>> layers_;  // graph+0x50 slots, at most 6 instances each
  std::unordered_map<int, uint32_t> current_;               // [graph+0xe0][layer] handle
  std::unordered_map<int, SyncRecord> slotRecord_;          // slot +0x1c, phase -1 in a new slot
  Instance* last_ = nullptr;  // instance of the last LayerInstance / HandleInstance
  uint32_t nextHandle_ = 1;
  float defaultBlend_ = 1.0f;  // graph+0x68
  uint32_t lastPrint_ = 0;     // runtime +0x3fc: the tag fingerprint of the last binding refresh
  double time_ = 0.0;          // SetTime
  double blendTime_ = 0.0;     // runtime +0x420
  LayerCompletion completion_;

  Instance* Find(uint32_t handle) const;
  Instance* CurrentMut(int layer) const;
  // 28d9da0's start: the set the instance binds and matches with (+0x58 when frozen or pinned, else +0x50) after
  // fingerprinting it (and re-merging the pins).
  const TagSet& ActiveTags(Instance& in) const;
  // 0x28d8ef0 instance init: tag set, generator and flags (0x28d0620: kActive; 0x28d3aa0: 0x4000000).
  std::unique_ptr<Instance> Make(const ClassDef& cls, TagSet* tags, uint32_t* rng, uint32_t flags);
  // frame: the window of the last clock (+0x3f0 to +0x3f4), else 0 to instance time `end`.
  bool NodeEvents(const Instance& in, uint32_t off, bool frame, float end, std::vector<Event>& out) const;
  std::vector<Event> BoundEvents(const Instance& in, uint32_t type, uint32_t maxEvents) const;
  bool Answers(uint32_t type) const;
  void UpdateBlends(float dt, bool setCurrent);  // 0x28d5050
  // 0x28cff60 after the class lookup: blend time, blends, slot; clock: bind and clock it once (else option 1).
  uint32_t Insert(std::unique_ptr<Instance> in, float blend, bool clock);
  void RefreshBindings();  // 0x28d2b60
  void UpdateCompletion();  // 28d4560 active/non-looping/ended and settled layer masks
  // The layer's current (0x28d5610 per layer): its last active instance not blending, else the heaviest blending
  // in, else the heaviest blending out; nullptr when none is active.
  static Instance* PickCurrent(const std::vector<Instance*>& list);
  void StopInstance(Instance& in);  // 0x28d1a20(sub, in, 1.0, 0) and its 0x28d5610 on every layer
  // 0x28db140: mode 0 (sync) phase-syncs the starting clips to src, mode 1 only runs the graph's own syncs (a clip
  // node's new clip, a blend's new child). The result is in.window.
  void Clock(Instance& in, float dt, const SyncRecord* src, bool sync, const Emit* emit);
  void Bind(Instance& in) const;                  // 0x28d4ac0
  void BindTags(Instance& in) const;              // 0x28d9da0 first loop
  // Durations and sync records, 0x28da200. sync bit 0: phase-sync a clip that starts to the record src (none: the
  // sync fails, the clip starts at 0); bit 1: a second blend child, whose synced start is not stepped back.
  void Node(Instance& in, uint32_t off, uint8_t sync, const SyncRecord* src) const;
  void RootNode(Instance& in, uint8_t sync, const SyncRecord* src) const;  // Node on the root, a new Instance::pass
  void ClipNode(Instance& in, uint32_t off, uint8_t sync, const SyncRecord* src) const;  // 0x28dc900
  // 0x28d75c0's evaluation at the clocked phase: the nodes' sync records and, with emit, their pose commands.
  void Evaluate(Instance& in, uint32_t off, const Emit* emit, uint32_t* clipHash = nullptr) const;
  // 0x28db610 on a copy of the instance: durations without sync (0x28d9da0), the clock set to t0 .. min(t,
  // duration - 1e-4) (FLT_MAX: the end), its pose commands (0x28d75c0) into cmds.
  void EvaluateAt(Instance c, float t0, float t, pose::Commands& cmds, const Clips& clips,
                  const std::unordered_set<uint32_t>* attached) const;
};

}  // namespace msm2::animgraph
