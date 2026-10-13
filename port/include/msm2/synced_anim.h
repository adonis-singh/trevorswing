// SyncedAnimManagerGame (ClassInfo 0xb87e080, base SyncedAnimManager 0xc24eb60): the object that keeps a hero attack
// animation and its target's reaction animation locked together (docs/re/synced-anim-manager.md). MSM2 1.131.0.0.
// The layout is the image the recordings hold (0xcb0 bytes; dev/enemyreact-2 'mgr' dumps); every field named here is
// read or written by a ported function, and its offset is asserted. Pointers inside the manager point into the game
// process: the port keeps them as opaque values and reaches the engine only through SyncedEnv.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::syncanim {

// SAM_AT(offset, type, name): a field at an exact byte offset (an anonymous struct padded to it inside the record's
// anonymous union), so the layout needs no pad arithmetic and static_asserts check what was written.
#define SAM_AT(off, type, name) \
  struct {                      \
    uint8_t pad_##name[off];    \
    type name;                  \
  }

// SAM_ARR: the same for an array field.
#define SAM_ARR(off, type, name, n) \
  struct {                          \
    uint8_t pad_##name[off];        \
    type name[n];                   \
  }

#pragma pack(push, 4)  // the participant records start at +0x4c: 64-bit fields inside them are 4-aligned

// A position and a rotation (the root pose the engine samples from a clip), 28 bytes.
struct PosQuat {
  Vec3 p;
  Quat q;
};
static_assert(sizeof(PosQuat) == 28);

// One participant (the hero and its guests), 0x344 bytes at manager +0x4c + 0x344 * i. Offsets are record-relative;
// the manager's own offsets of record 0 are +0x4c higher (given in the notes).
struct Participant {
  union {
    uint8_t raw[0x344];
    SAM_AT(0x000, uint32_t, id);          // entity record id: (record +0xc & 0xfffff) | (record's ushort +8 & 0x7ff) << 20
    SAM_AT(0x004, uint32_t, handle);      // the participant's anim component handle (0x29bd7b0 resolves it)
    SAM_ARR(0x008, uint32_t, handles, 2); // two more component handles (0x16ec580 resolves them with 0x29bd7b0)
    SAM_AT(0x010, uint32_t, kind);        // 0 host, 1 and 2 guests: graph tag 0x93c5124a = 0x7ad14d6d / 0x6988cdee /
                                          // 0xf0819c54 (0x369d460, 0x369ee00)
    SAM_AT(0x03c, uint32_t, layer);       // (m+0x88) the clip class 0x28cc1a0 looks up in the anim graph
    SAM_AT(0x040, float, startOffset);    // (m+0x8c)
    SAM_AT(0x044, float, impactTime);     // (m+0x90) the SyncedAnimImpactEvent's time in this participant's clip, -1 none (0x369e430)
    SAM_ARR(0x048, float, times, 6);       // (m+0x94 .. 0xa8) the sync windows times; 0x36a2290 writes 0, 1, 3, 4
    SAM_ARR(0x060, PosQuat, samples, 4);   // (m+0xac) the root pose at times[1]: [0] (the second pair of 0x28d79e0's output) and [1]; at
                                          // times[4]: [2] and [3] (0x369e430). [1] is posB / quatB below, [3] ends in anchorQuat.
    SAM_AT(0x07c, Vec3, posB);            // (m+0xc8) the point of the second frame the anchor solve builds
    SAM_AT(0x088, Quat, quatB);           // (m+0xd4)
    SAM_AT(0x0c0, Quat, anchorQuat);      // (m+0x10c)
    SAM_AT(0x0d0, Mat4, locator0);        // (m+0x11c) the participant's sync locator; translation at +0x100 (m+0x14c)
    SAM_AT(0x110, Mat4, locator1);        // (m+0x15c)
    SAM_AT(0x150, Mat4, locator2);        // (m+0x19c) translation at +0x180 (m+0x1cc)
    SAM_AT(0x190, Vec3, localPoint);      // (m+0x1dc)
    SAM_AT(0x19c, Vec3, shift);           // (m+0x1e8) added to xform's translation (0x369d6b0)
    SAM_AT(0x1a8, Mat4, xform);           // (m+0x1f4) the participant's world transform (translation at +0x1d8)
    SAM_AT(0x1e8, Mat4, xformCopy);       // (m+0x234)
    SAM_AT(0x22c, Quat, quatC);           // (m+0x278)
    SAM_AT(0x23c, Vec3, posC);            // (m+0x288)
    SAM_AT(0x2a4, Quat, poseQuat);        // (m+0x2f0) the pose rotation
    SAM_AT(0x2b4, Vec3, posePos);         // (m+0x300)
    SAM_AT(0x318, Vec3, motion);          // (m+0x364) the offset Motion 0x369f210 last returned (UpdateParticipant clears it)
    SAM_AT(0x324, Vec3, pushVec);         // (m+0x370) the vector the push-apart 0x369dcf0 reads
    SAM_AT(0x330, float, clipTime);       // (m+0x37c)
    SAM_AT(0x334, float, clipLimit);      // (m+0x380)
    SAM_ARR(0x338, float, rates, 2);      // (m+0x384) 0x36a0970's answers
    SAM_AT(0x340, uint8_t, flags);        // bit 1 playing, bit 5 (0x20) pending join, bit 6 (0x40) settled, ...
    SAM_AT(0x341, uint8_t, flags2);       // bit 0 ended, bit 1 requests a restart, bit 3, bit 4 ...
  };
};
static_assert(sizeof(Participant) == 0x344);
#define SAM_CHECK(T, name, off) static_assert(offsetof(T, name) == off, #T "::" #name)
SAM_CHECK(Participant, id, 0x000);
SAM_CHECK(Participant, handle, 0x004);
SAM_CHECK(Participant, handles, 0x008);
SAM_CHECK(Participant, kind, 0x010);
SAM_CHECK(Participant, layer, 0x03c);
SAM_CHECK(Participant, startOffset, 0x040);
SAM_CHECK(Participant, impactTime, 0x044);
SAM_CHECK(Participant, samples, 0x060);
SAM_CHECK(Participant, times, 0x048);
SAM_CHECK(Participant, posB, 0x07c);
SAM_CHECK(Participant, quatB, 0x088);
SAM_CHECK(Participant, anchorQuat, 0x0c0);
SAM_CHECK(Participant, locator0, 0x0d0);
SAM_CHECK(Participant, locator1, 0x110);
SAM_CHECK(Participant, locator2, 0x150);
SAM_CHECK(Participant, localPoint, 0x190);
SAM_CHECK(Participant, shift, 0x19c);
SAM_CHECK(Participant, xform, 0x1a8);
SAM_CHECK(Participant, xformCopy, 0x1e8);
SAM_CHECK(Participant, quatC, 0x22c);
SAM_CHECK(Participant, posC, 0x23c);
SAM_CHECK(Participant, poseQuat, 0x2a4);
SAM_CHECK(Participant, posePos, 0x2b4);
SAM_CHECK(Participant, motion, 0x318);
SAM_CHECK(Participant, pushVec, 0x324);
SAM_CHECK(Participant, clipTime, 0x330);
SAM_CHECK(Participant, clipLimit, 0x334);
SAM_CHECK(Participant, rates, 0x338);
SAM_CHECK(Participant, flags, 0x340);
SAM_CHECK(Participant, flags2, 0x341);

// An entry of the manager's list of the host's SyncedAnimImpactEvents (0x369ee00: event type 0x5c8c0ec0), 12 bytes.
struct ClipEventTime {
  uint32_t kind;   // +0 the event's participant kind (its field +0x138); 0x369e430 matches it with the host index
  float time;      // +4 the event's clip time
  uint8_t flags;   // +8 bit 0 cleared when the list is built
  uint8_t pad[3];
};
static_assert(sizeof(ClipEventTime) == 12);

// The graph tags the manager sets on every participant graph (0x369d460), 12 bytes each.
struct GraphTag {
  uint32_t hash;   // +0
  uint32_t value;  // +4
  uint8_t mode;    // +8 0 every graph, 1 the manager owner's graph only, 2 the guests' graphs only
  uint8_t pad[3];
};
static_assert(sizeof(GraphTag) == 12);

constexpr int kMaxParticipants = 3;
constexpr int kMaxEvents = 16;
constexpr int kMaxTags = 16;

struct SyncedAnimManager {
  union {
    uint8_t raw[0xcb0];
    SAM_AT(0x000, const void*, vtable);
    SAM_AT(0x010, const uint8_t*, owner); // the owner entity record (EntityView)
    SAM_AT(0x01c, uint32_t, handle);      // the manager component's own handle (written into the ground component by 0x16ed4f0)
    SAM_ARR(0x04c, Participant, part, kMaxParticipants);
    SAM_AT(0xa18, int32_t, count);        // participants in use
    SAM_ARR(0xa1c, ClipEventTime, events, kMaxEvents);
    SAM_AT(0xadc, uint32_t, eventCount);
    SAM_ARR(0xae0, GraphTag, tags, kMaxTags);
    SAM_AT(0xba0, int32_t, tagCount);
    SAM_AT(0xba4, int32_t, reqKind);      // the kind / mode the last request asked for (0x36a2290 copies them)
    SAM_AT(0xba8, int32_t, reqMode);
    SAM_AT(0xbac, int32_t, kindOverride); // -1 none (0x36a3a10)
    SAM_AT(0xbb0, int32_t, modeOverride); // -1 none
    SAM_AT(0xbb4, int32_t, kind);         // the anchor kind: which participant the translation comes from
    SAM_AT(0xbb8, int32_t, mode);         // the anchor mode: how its rotation is solved (0 .. 3, 7)
    SAM_AT(0xbbc, int32_t, project);      // 2 / 3: the translation is projected on the facing line
    SAM_AT(0xbc4, int32_t, cacheIndex);   // the participant whose sync joint matrix is cached below, -1 none
    SAM_AT(0xbc8, Mat4, syncCache);       // 0x36a0180's cache of that matrix
    SAM_AT(0xc08, Mat4, anchor);          // the solved anchor (0x36a25d0): rotation rows, translation row
    SAM_AT(0xc48, int32_t, hostIndex);    // the participant the anchor follows
    SAM_AT(0xc4c, uint32_t, c4c);
    SAM_AT(0xc50, float, c50);
    SAM_AT(0xc58, uint8_t, pending);      // a queued anchor change (0x369d610)
    SAM_AT(0xc59, uint8_t, c59);
    SAM_AT(0xc5c, int32_t, pendingKind);
    SAM_AT(0xc60, int32_t, pendingMode);
    SAM_AT(0xc64, uint32_t, pendingHost);
    SAM_ARR(0xc68, float, pendingTimes, 4);
    SAM_AT(0xc78, float, c78);
    SAM_AT(0xc80, uint64_t, pendingFlags);
    SAM_AT(0xc88, float, c88);
    SAM_AT(0xc8c, uint8_t, flags);        // bit 1 reselect the host, bit 3 (8) the anchor has been solved once, bit 4 (0x10) the push-apart is on
    SAM_AT(0xc94, int32_t, c94);          // SyncedAnimManagerGame: the ground adjustment mode (0x16ec580)
    SAM_AT(0xc9c, uint8_t, c9c);          // 0x16ec2b0: nonzero turns its height blend on
    SAM_AT(0xc9d, uint8_t, c9d);          // 0x16ec2b0: nonzero copies c9c's result to the owner's component
    SAM_AT(0xca0, uint8_t, ca0);          // 0x16ec2b0: nonzero scales the result by the participant's rate
    SAM_AT(0xca4, float, ca4);            // 0x16ec2b0: the accumulated height change
    SAM_AT(0xca8, float, ca8);            // 0x16ec2b0: the last height step (written to the component)
  };
};
#pragma pack(pop)
static_assert(sizeof(SyncedAnimManager) == 0xcb0);
SAM_CHECK(SyncedAnimManager, vtable, 0x000);
SAM_CHECK(SyncedAnimManager, owner, 0x010);
SAM_CHECK(SyncedAnimManager, handle, 0x01c);
SAM_CHECK(SyncedAnimManager, part, 0x04c);
SAM_CHECK(SyncedAnimManager, count, 0xa18);
SAM_CHECK(SyncedAnimManager, events, 0xa1c);
SAM_CHECK(SyncedAnimManager, eventCount, 0xadc);
SAM_CHECK(SyncedAnimManager, tags, 0xae0);
SAM_CHECK(SyncedAnimManager, tagCount, 0xba0);
SAM_CHECK(SyncedAnimManager, reqKind, 0xba4);
SAM_CHECK(SyncedAnimManager, reqMode, 0xba8);
SAM_CHECK(SyncedAnimManager, kindOverride, 0xbac);
SAM_CHECK(SyncedAnimManager, modeOverride, 0xbb0);
SAM_CHECK(SyncedAnimManager, kind, 0xbb4);
SAM_CHECK(SyncedAnimManager, mode, 0xbb8);
SAM_CHECK(SyncedAnimManager, project, 0xbbc);
SAM_CHECK(SyncedAnimManager, cacheIndex, 0xbc4);
SAM_CHECK(SyncedAnimManager, syncCache, 0xbc8);
SAM_CHECK(SyncedAnimManager, anchor, 0xc08);
SAM_CHECK(SyncedAnimManager, hostIndex, 0xc48);
SAM_CHECK(SyncedAnimManager, c4c, 0xc4c);
SAM_CHECK(SyncedAnimManager, c50, 0xc50);
SAM_CHECK(SyncedAnimManager, pending, 0xc58);
SAM_CHECK(SyncedAnimManager, c59, 0xc59);
SAM_CHECK(SyncedAnimManager, pendingKind, 0xc5c);
SAM_CHECK(SyncedAnimManager, pendingMode, 0xc60);
SAM_CHECK(SyncedAnimManager, pendingHost, 0xc64);
SAM_CHECK(SyncedAnimManager, pendingTimes, 0xc68);
SAM_CHECK(SyncedAnimManager, c78, 0xc78);
SAM_CHECK(SyncedAnimManager, pendingFlags, 0xc80);
SAM_CHECK(SyncedAnimManager, c88, 0xc88);
SAM_CHECK(SyncedAnimManager, flags, 0xc8c);
SAM_CHECK(SyncedAnimManager, c94, 0xc94);
SAM_CHECK(SyncedAnimManager, c9c, 0xc9c);
SAM_CHECK(SyncedAnimManager, c9d, 0xc9d);
SAM_CHECK(SyncedAnimManager, ca0, 0xca0);
SAM_CHECK(SyncedAnimManager, ca4, 0xca4);
SAM_CHECK(SyncedAnimManager, ca8, 0xca8);

// ---- engine objects the manager reads in place ---------------------------------------------------------------------

// The component iterator 0x29be8a0 / 0x29be600 fill (the anchor modifiers: components of ClassInfo 0xc24ea60 on the owner).
struct ComponentIter {
  const uint8_t* block;  // +0x00 the list block (its ushort +0x18 counts the slots), null when the owner has none
  const void* cls;       // +0x08 the ClassInfo asked for
  void* current;         // +0x10 the component the iterator stands on
  uint16_t index;        // +0x18 the slot
  uint16_t flag;         // +0x1a
};
static_assert(sizeof(ComponentIter) == 0x20);

// What the manager reads of an anchor modifier component (ClassInfo 0xc24ea60): flags at +0x98 (bit 1 enabled, bit 0
// initialised) and the cached result at +0x50; its vf +0x58 initialises it, vf +0x60 solves.
constexpr uint32_t kAnchorModifierClass = 0xc24ea60;
constexpr size_t kModifierFlags = 0x98;

// SAAMFixedDistance (ClassInfo 0xb87de70, vtable 0x54bd9d0, 0xb0 bytes; port/syncanim/modifier.cpp). The component's fields as the exe reads them:
// +0x10 the owner's entity record, +0x94 the end time of the clip range the travel is measured over (negative: the clip's end), +0x98 flags (bit 1
// enabled, bit 0 initialised), +0xa0 / +0xa4 the configured horizontal / vertical distance (negative: that axis is left alone; the create call copies
// them from the HeroStateType's modifier config +0x28 / +0x2c), +0xa8 / +0xac the factors Init derives from them.
constexpr size_t kFixedDistanceSize = 0xb0, kFixedDistanceEntity = 0x10, kFixedDistanceEnd = 0x94, kFixedDistanceHorizontal = 0xa0,
                 kFixedDistanceVertical = 0xa4, kFixedDistanceHorizontalScale = 0xa8, kFixedDistanceVerticalScale = 0xac;
constexpr uint32_t kFixedDistanceType = 0xdfd5e633;  // the HeroStateType modifier object's type hash (+8)
// The base class (SyncedAnimAnchorModifierBase) fields: +0x48 / +0x4c the handles of the owner's manager and anim components, +0x90 the window start (+0x94 its end).
constexpr size_t kModifierManager = 0x48, kModifierAnim = 0x4c, kModifierStart = 0x90;
constexpr uint32_t kSyncedManagerBase = 0xc24eb60;  // ClassInfo SyncedAnimManager (the entity's manager component)

// The entity record the anim registry (0xba9da60) maps a handle to (0x28b6720): the manager reads its flags (+4,
// bit 25 = 0x2000000), byte +0x36c, the graph pointer +0x50 and the embedded graph at +0x58.
struct GraphOwnerView {
  const uint8_t* p;
  uint32_t flags() const { uint32_t v; __builtin_memcpy(&v, p + 4, 4); return v; }
  uint8_t b36c() const { return p[0x36c]; }
  void* ptr50() const { void* v; __builtin_memcpy(&v, p + 0x50, 8); return v; }
  void* inline58() const { return const_cast<uint8_t*>(p) + 0x58; }
  // 0x369d460 / 0x369ee00: the graph object tags are set on.
  void* TagTarget() const { return (flags() & 0x2000000u) == 0 && b36c() == 0 ? ptr50() : inline58(); }
};

// The entity record (an Actor) the manager reads in place: [+0] its object (null, or flagged dead at +0x5f), a ushort at
// +8 and the id at +0xc (the participant id), the component list at +0x58, the component table at +0x80 (+0x88 its
// ushort selector).
struct EntityView {
  const uint8_t* p;
  uint32_t ParticipantId() const {
    uint16_t w;
    uint32_t id;
    __builtin_memcpy(&w, p + 8, 2);
    __builtin_memcpy(&id, p + 0xc, 4);
    return (id & 0xfffffu) | (uint32_t(w) & 0x7ffu) << 20;
  }
  // [[p]] unless it is null or its byte +0x5f is set.
  const uint8_t* Object() const {
    const uint8_t* o;
    __builtin_memcpy(&o, p, 8);
    return o == nullptr || o[0x5f] != 0 ? nullptr : o;
  }
  const void* ComponentList() const { return p + 0x58; }
};

// .data 0xa34db58, 8 entries: the sync joint hash by participant index or kind (the first three are the joints: 0xbc899af4
// is 'sync'; the rest is what follows the table in the image).
inline constexpr uint32_t kSyncJoint[8] = {0xbc899af4, 0xbc899af4, 0x95fef271, 0, 0, 0, 0x4ba9e3a0, 1};

// One of the engine's clip events as the config lists it: 0x20 bytes, a tagged pointer (bit 0 set: a payload follows the
// definition at +8) to the definition whose int at +4 is the type hash, and the clip time as a float at +8.
struct EventList {
  const uint8_t* data;
  uint64_t count;
};
enum class EventClass { Impact, SetAnchorType, OrientationHint };

// The push-apart's three tunables (.data 0xa34dbcc, 0xa34dbd0, 0xa34dbd4 of the exe; 0.01, 1, 1 in the image): the shortest
// separation worth pushing, the scale of the push and its cap. The host reads them from the install.
struct PushTunables {
  float minLength = 0.01f;
  float scale = 1.0f;
  float cap = 1.0f;
};

// Everything the manager asks of the engine. Each call is one engine function; the host answers them (docs/log/
// claude-syncanim.md "Host interface").
struct SyncedEnv {
  virtual ~SyncedEnv() = default;
  PushTunables push;  // read by FinishParticipant (not an engine call: a parameter of the exe's .data)
  // 0x29bd7b0(handle): the component the handle resolves to, null when it does not.
  virtual void* Resolve(const uint32_t* handle) = 0;
  // 0x28d2480(component + 0x70, &out, slot): the graph handle at slot 0 ([[obj+0xe0]] if > 0, else 0x80000007); 0x369e430
  // asks slot 0x17 when slot 0 has no owner record.
  virtual uint32_t GraphHandle(void* component, int slot) = 0;
  // 0x28b6720(registry 0xba9da60, handle): the graph owner record, null when the handle is stale.
  virtual const uint8_t* LookupOwner(uint32_t handle) = 0;
  // 0x28ce180(component, &out, layer, 1): the handle of the graph instance of class `layer`.
  virtual uint32_t InstanceHandle(void* component, uint32_t layer) = 0;
  // 0x28f3b50(graph, hash, value): sets a tag of the graph object.
  virtual void SetGraphTag(void* graph, uint32_t hash, uint32_t value) = 0;
  // 0x28da300(owner, &out, actorObject, t, joint, 0x2af4760()): the joint's matrix at clip time t.
  virtual Mat4 JointMatrix(const uint8_t* owner, const void* actorObject, float t, uint32_t joint) = 0;
  // 0x28cc150(component, v): the component's synced-anim flag (owner +0x42c).
  virtual void SetSyncFlag(void* component, uint32_t v) = 0;
  // 0x29be8a0(list, &it, cls) / 0x29be600(&it): the component iterator.
  virtual void IterBegin(const void* list, ComponentIter* it, uint32_t cls) = 0;
  virtual void IterNext(ComponentIter* it) = 0;
  // 0x28ce990(component, hash, value): sets a tag of the component's graph.
  virtual void SetComponentTag(void* component, uint32_t hash, uint32_t value) = 0;
  // 0x28cc1a0(component, layer): the current anim instance of the first layer whose class is `layer` (read in place:
  // floats at +0x3f4 and +0x400), null without.
  virtual const uint8_t* CurrentInstance(void* component, uint32_t layer) = 0;
  // 0x28ce590(component, rate, 0): the component's clip rate.
  virtual void SetClipRate(void* component, float rate) = 0;
  // 0x28d3e60(component + 0x70, flag): drops the graph's synced state (flag 0 from 0x369e170, 1 from 0x369e430).
  virtual void ReleaseGraph(void* component, uint8_t flag) = 0;
  // 0x28a8970(&id): the entity an id (generation << 20 | slot) resolves to, null when it does not.
  virtual const uint8_t* Entity(const uint32_t* id) = 0;
  // 0x28cc330 / 0x28cc700(component, layer): the layer's clip duration and rate; 0x28ce660(component, t, 0): jumps the
  // layer to clip time t.
  virtual float LayerDuration(void* component, int layer) = 0;
  virtual float LayerRate(void* component, int layer) = 0;
  virtual void SetLayerTime(void* component, float t) = 0;
  // 0x28cc750(component, layer): the layer's clip time.
  virtual float LayerTime(void* component, int layer) = 0;
  // 0x3256630(&list, entity, owner record, 0.0f, limit): the clip events of the participant's graph, null list without.
  virtual EventList ConfigBegin(const uint8_t* entity, const uint8_t* owner, float limit) = 0;
  // 0x28d7820(owner record, &data, actorObject + 0x80's value, 0.0f, limit, hash, 0, 0, 0): the events of one type hash over
  // the graph; stores the pointer to their 0x20-byte records (8 bytes: only the pointer) and returns the count. actorObject is
  // null where the exe would fault.
  virtual uint32_t EventsOfType(const uint8_t* owner, const uint8_t** data, const uint8_t* actorObject, float limit,
                                uint32_t hash) = 0;
  // The reflection object of an event record's payload (the pointer the record's tagged word names, null without one):
  // constructor, vf +0x50 and, with a payload, the reader (0x309fe10), vf +0x48 / +0x38 and the deserializer 0x30a38f0;
  // EventEnd runs its two destructor calls. The object layouts are in docs/log/claude-syncanim.md "Host interface".
  virtual const uint8_t* EventBegin(EventClass cls, const uint8_t* payload) = 0;
  virtual void EventEnd(EventClass cls, const uint8_t* object) = 0;
  // 0x28d79e0(owner record, &out, 0.0f, t, 0): the root pose of the graph at clip time t; out is 0x40 bytes: a quaternion at +4
  // and a point at +0x14, a quaternion at +0x24 and a point at +0x34 (the rest is not read).
  virtual void SamplePose(const uint8_t* owner, float t, uint8_t* out) = 0;
  // 0x38d0920(prius) + 0x38d0c60(prius, index): appends an entry to the guest list of a SyncedAnimManagerGamePrius (a dynamic
  // array of 0x18-byte entries, the object's +0x10 array) and returns it.
  virtual uint8_t* AppendEntry(void* prius) = 0;
  // 0x36a1160(m): the three-participant orientation hints (not ported yet: the host answers it).
  virtual void OrientationHints(SyncedAnimManager& m) = 0;
  // 0x29bea20(list, cls) / 0x29bd860(table, cls): the component of a class on an entity (by its list or its table).
  virtual void* ComponentFromList(const void* list, uint32_t cls) = 0;
  virtual void* ComponentFromTable(const void* table, uint32_t cls) = 0;
  // 0x28cb870(component, tag, 0): a graph state query.
  virtual bool QueryTag(void* component, uint32_t tag) = 0;
  // 0x3967b0(entity, &out): the actor's world matrix, basis rows divided by the scale.
  virtual Mat4 ActorMatrix(const uint8_t* entity) = 0;
  // 0x2afa210(participant + 0x14, out): a platform query; writes *out and returns true on success (the first argument is unused).
  virtual bool PlatformQuery(Vec3* out) = 0;
  // 0x3533c10(platform component, &out, &p) / 0x3533ae0(platform component, &out, &p, &d): a point and a direction through the
  // moving platform's transform.
  virtual Vec3 PlatformPoint(void* platform, const Vec3& p) = 0;
  virtual Vec3 PlatformDir(void* platform, const Vec3& p, const Vec3& d) = 0;
  // 0x3257000(entity, graph owner record, hash): a clip range's start from the config (-1 without).
  virtual float ConfigRange(const uint8_t* entity, const uint8_t* owner, uint32_t hash) = 0;
  // 0x28cbd60(component, &block, t0, t1): the root motion of the layer between two clip times; fills the participant's 0x78-byte
  // block at +0x228 (a quaternion at +4, a point at +0x14).
  virtual void RootDelta(void* component, uint8_t* block, float t0, float t1) = 0;
  // The engine calls of SyncedAnimManagerGame's own virtuals vf10 0x16ec2b0, vf11 0x16ec510 and vf12 0x16ec580 (port/syncanim/game.cpp).
  // Where the role of an engine function is not decoded the call is named by its RVA; arguments are as the exe passes them.
  virtual float StateDt(const SyncedAnimManager& m) = 0;       // 0x29ba820(m): the frame dt scaled by the manager's +0x18
  virtual Vec3 ActorPosition(const SyncedAnimManager& m) = 0;  // 0x29ba760(m): the owner actor object's position (+0x30), a default without one
  virtual void* ComponentFromListB(const void* list, uint32_t cls) = 0;  // 0x29becd0(list, cls): the other lookup by list (class 0xc247f40)
  virtual bool Faa950(void* comp, float* out) = 0;              // 0xfaa950(component, &float)
  virtual float E28a5370(const uint8_t* ownerEntity) = 0;       // 0x28a5370(owner entity record): a float
  virtual Vec3 Afa230(void* comp, float f, const Vec3& in) = 0; // 0xafa230(component, &out, f, &in)
  virtual Vec3 E9d9a60(void* comp) = 0;                         // 0x9d9a60(component, &out): a vector
  virtual void* E3f6410() = 0;                                  // 0x3f6410() (vf11)
  virtual void* E3675360() = 0;                                 // 0x3675360()
  virtual void* E3675a90(void* comp, void* key) = 0;            // 0x3675a90(component, 0x3675360's answer, 0)
  virtual const uint8_t* E3f68c0() = 0;                         // 0x3f68c0(): a record whose dword +0xc is read
  virtual const uint8_t* E3f5ba0() = 0;                         // 0x3f5ba0(): another one
  virtual bool E3674f80(void* comp, uint32_t v) = 0;            // 0x3674f80(component, dword)
  virtual Vec3 E8a2e70(void* comp) = 0;                         // 0x8a2e70(component, &tmp): returns a pointer to a Vec3
  virtual uint64_t E354cbb0(void* comp) = 0;                    // 0x354cbb0(component, &out): fills 8 bytes
  virtual Vec3 E3f8490(const Vec3& a, const Vec3& b, uint64_t x, uint32_t y) = 0;  // 0x3f8490(&out, &a, &b, x, y)
  // The component's creation (port/syncanim/init.cpp; round seven).
  // 0x38d0c80(prius, index): the 0x18-byte entry of a SyncedAnimManagerGamePrius's guest list (+8 the guest's entity id, +0xc its clip class, +0x10 its sub-location).
  virtual const uint8_t* GuestEntry(const void* prius, uint32_t index) = 0;
  // 0x2afa600(participant + 0x14, actor object, sub-location, ..): fills the participant's 0x28-byte target location (the MeleeTargetLocation layout).
  virtual void LocationJoint(uint8_t* location, const uint8_t* actorObject, uint32_t sub) = 0;
  // 0x29b9ef0(manager, {handler, type, id, flags}): registers one of the manager's event handlers (init.cpp HandlerKind).
  virtual void AddHandler(uint32_t handlerRva, uint32_t id, uint32_t flags) = 0;
  // 0x32582c0(event): true for an event of an instance that is blending out (the handlers ignore it).
  virtual bool EventIgnored(const uint8_t* event) = 0;
  // The component's vf +0x58 (init) and vf +0x60 (solve) of the anchor modifiers; flags bit 0 is set after the init.
  virtual void ModifierInit(void* mod, const SyncedAnimManager* m, const Mat4* anchor, void* owner) = 0;
  virtual const Mat4* ModifierSolve(void* mod, float dt, const SyncedAnimManager* m, const Mat4* anchor,
                                    void* owner) = 0;
};

// ---- SAAMFixedDistance (port/syncanim/modifier.cpp) ----------------------------------------------------------------------
// vf +0x58 0x16eb460: the two factors from the owner's clip root travel over [clip time, end]. False: the owner's component is gone and the exe
// destroys the modifier (0x29ba570(mod, 0)); the caller drops it.
bool FixedDistanceInit(uint8_t* mod, SyncedAnimManager& m, SyncedEnv& env);
// vf +0x50 0x16eb400 (called with the manager in r8): the modifier is enabled (flags bit 1) while its participant's flags bit 3 is set, and then forces
// the manager's kind override to 0.
void FixedDistanceEnable(uint8_t* mod, SyncedAnimManager& m);
// vf +0x60 0x16eb600: the anchor with its translation replaced (when enabled) by the owner participant's locator2 translation plus the owner component's
// accumulated root travel (+0x54c .. +0x554) scaled by the factors and turned by the owner object's frame. owner: the anim component the participant's
// handle resolves to. The frame of an owner without an object is .data 0xa019980 / 0xa0199a0, the identity matrix at run time (the static image holds zeros).
Mat4 FixedDistanceSolve(const uint8_t* mod, const SyncedAnimManager& m, const Mat4& anchor, const uint8_t* owner);

// vf +0x00 0x16eb3b0 with the base's 0x369bc40: the component filled in from its Prius {start, end, horizontal, vertical}: the window times (+0x90 / +0x94),
// the handles of the owner entity's SyncedAnimManager component (+0x48, class 0xc24eb60) and anim component (+0x4c, class 0xba9e3a0; 0 when the entity has
// none), the distances (+0xa0 / +0xa4), the factors -1 and the enabled and initialised flags cleared. mod +0x10 (the entity record) is set by the caller.
void FixedDistanceCreate(uint8_t* mod, const float* prius, SyncedEnv& env);
// The base's per-frame update 0x369bf80 (the batch update 0x16eb900 calls it for each live component of the class): clears the enabled flag, destroys the
// component (false) when the manager or anim component is gone or its end time has passed (once initialised), and inside its window [start, end) sets the
// flag and runs vf +0x50 (FixedDistanceEnable) with the manager.
bool FixedDistanceUpdate(uint8_t* mod, float dt, SyncedEnv& env);

// ---- the sync anchor (port/syncanim/sync_anchor.cpp) ---------------------------------------------------------------------
// 0x43ef00: the matrix with orthonormal rows (row 0 from the cross of rows 1 and 2, row 2 from row 1 and row 0, row 1 normalised), translation kept.
Mat4 Orthonormalize(const Mat4& m);
// 0x36a0340 (m, out, id, flagA, flagB): the anchor of a participant's clip at its actor's current transform: inverse(pose * start) * actor, orthonormalised
// (the finisher camera's anchor: 0x99e1e0 asks for the camera's participant with flagA = 0 and flagB = its mover's byte +0x2a0). NOT the solved anchor +0xc08.
Mat4 SyncAnchor(SyncedAnimManager& m, uint32_t id, bool flagA, bool flagB, SyncedEnv& env);

// ---- the clip events (port/syncanim/clip_ranges.cpp) ---------------------------------------------------------------
float EventTime(const EventList& list, uint32_t hash, float from, float to);                  // 0x3257200, -1 without
const uint8_t* FindLastEvent(const EventList& list, uint32_t hash, float from, float to);     // 0x32577b0
const uint8_t* FindEvent(const EventList& list, uint32_t hash);                               // 0x3256da0
// 0x3257960 (owner entity, graph owner record, hash, from): the time of the first event of the type at or after `from`.
float FirstEventTime(const uint8_t* entity, const uint8_t* owner, uint32_t hash, float from, SyncedEnv& env);
// 0x36a1ef0 (m, SetAnchorType event object, restart): queues the anchor change the event asks for.
void QueueAnchorEvent(SyncedAnimManager& m, const uint8_t* event, bool restart, SyncedEnv& env);
// ---- start, add, join (port/syncanim/start.cpp) ----------------------------------------------------------------------
// 0x369cc80 (m, participant id): starts a participant: the host picks its clip ranges and the update runs once; a guest gets its
// clip ranges and its clip time clamped to the host's.
void Start(SyncedAnimManager& m, uint32_t id, SyncedEnv& env);
// 0x369cf80 (prius, a, b, c): appends the guest entry (+8, +0xc, +0x10 = the arguments; their meaning is not decoded).
void AddGuest(void* prius, uint32_t a, uint32_t b, uint32_t c, SyncedEnv& env);
// 0x369d2e0 (m, entity, component or null): the manager's tags on the entity's synced component and its participant kind tag.
void Join(SyncedAnimManager& m, const uint8_t* entity, void* component, SyncedEnv& env);

// 0x369ee00 (m, restart): tags the first participant's component, lists the host's impact events, fills the first participant's clip
// ranges and, on a restart, applies a pending change and the orientation hints.
void HostPick(SyncedAnimManager& m, bool restart, SyncedEnv& env);
// 0x369e430 (m, participant, layer, restart): the participant's clip ranges and sync poses.
void ClipRanges(SyncedAnimManager& m, Participant& rec, uint32_t layer, bool restart, SyncedEnv& env);

// 0x36a25d0 (m, dt): the anchor solve; changes the anchor +0xc08.., +0xbb8 and +0xc8c, and the sync cache.
void SolveAnchor(SyncedAnimManager& m, float dt, SyncedEnv& env);
// 0x36a0180 (m, index): the participant's sync joint matrix, cached in the manager (+0xbc4 / +0xbc8).
const Mat4& SyncMatrix(SyncedAnimManager& m, int index, SyncedEnv& env);
// 0x369d460 (m, owner entity, graph owner): the manager's tags on a participant graph.
void ApplyTags(SyncedAnimManager& m, const uint8_t* actor, const GraphOwnerView& graph, SyncedEnv& env);
// ---- the small participant functions (port/syncanim/participants.cpp) ----------------------------------------------

Participant* FindParticipant(SyncedAnimManager& m, int id);                  // 0x369e370, null when absent
void MarkGuestDone(SyncedAnimManager& m, int id);                            // 0x369e3f0: flags2 |= 0x10
void MarkPendingJoin(SyncedAnimManager& m, int id);                          // 0x36a10e0: flags |= 0x20
uint32_t IdAt(const SyncedAnimManager& m, int index);                        // 0x36a0940: the id of participant `index`, 0 outside
float Rate(const SyncedAnimManager& m, int id, uint8_t which);               // 0x36a0970: rates[which], 0 when absent
Mat4 Locator(const SyncedAnimManager& m, int id, uint8_t which);             // 0x36a0c00: locator0 / locator1, identity when absent
Mat4 XformCopyOf(const SyncedAnimManager& m, int id);                        // 0x36a0c80: xformCopy, identity when absent
bool IsPlaying(const SyncedAnimManager& m, int id);                          // 0x36a0d30: flags bit 1
bool Allows(SyncedAnimManager& m, int id, uint32_t mask, SyncedEnv& env);    // 0x36a0db0
bool WindowOpen(SyncedAnimManager& m, int id, SyncedEnv& env);               // 0x36a1040
void Release(SyncedAnimManager& m, int id, SyncedEnv& env);                  // 0x369e170
void QueueAnchor(SyncedAnimManager& m, int kind, int mode, const uint8_t* change);  // 0x369d610
void AddTag(SyncedAnimManager& m, uint32_t hash, uint32_t value, uint8_t mode, SyncedEnv& env);  // 0x369ce70
float Retime(float t, float a, float b);
void ClampGuestTime(SyncedAnimManager& m, Participant& guest, Participant& host, SyncedEnv& env);  // 0x36a2140
void CopyRates(SyncedAnimManager& m, SyncedEnv& env);                         // 0x36a3be0                                     // 0x369e130
void SelectAnchor(SyncedAnimManager& m, SyncedEnv& env);                     // 0x36a3a10
bool ApplyPending(SyncedAnimManager& m, bool restart, SyncedEnv& env);       // 0x36a2290
// 0x36a3fd0 (m, dt): the participants' clip rates for a frame whose step reaches an impact event of the host clip: they land on the event's time.
void ImpactRate(SyncedAnimManager& m, float dt, SyncedEnv& env);
// 0x36a1120 (m, dt): before the frame's graph advance: the anchor overrides cleared, CopyRates, ImpactRate.
void PreUpdate(SyncedAnimManager& m, float dt, SyncedEnv& env);
// 0x36a3d60 (m, dt): the update, its steps in the original's order (the manager's vf +0x50 / +0x58 / +0x60 are SyncedAnimManagerGame's:
// OnParticipant, ParticipantReady, AdjustParticipant; its push-apart tunables are env.push). 0x36a1160 is still an Env call.
constexpr uint32_t kSyncedAnimComponent = 0xba9e3a0;  // the owner's component the tag query asks (0x14ba9e3a0)
void Update(SyncedAnimManager& m, float dt, SyncedEnv& env);
// 0x369d6b0 (m, participant): the participant's transform: clip time and limit, the world transform from the actor matrix (or
// the platform-carried locator for a pending join), the root motion block and the game's adjustment.
void UpdateParticipant(SyncedAnimManager& m, Participant& rec, SyncedEnv& env);
// 0x36a4db0 (m, participant): the participant's placed transform (+0x1e8) from the anchor.
void PlaceGuest(SyncedAnimManager& m, Participant& rec, SyncedEnv& env);
// 0x36a42f0 (m, participant, graph owner or null, force): the participant's two locators at its clip times.
void UpdateLocators(SyncedAnimManager& m, Participant& rec, const uint8_t* ent, bool force, SyncedEnv& env);

// 0x36a09c0 (m, id, alt, &point): the offset of a participant's locator (alt, or its locator0's translation) from the actor position
// through the first participant's placed transform, minus the participant's local point carried by its entity's transform; a zero
// vector without two participants, the participant or its entity. `point` (may be null) gets that carried local point.
Vec3 ParticipantOffset(const SyncedAnimManager& m, uint32_t id, const Vec3* alt, Vec3* point, SyncedEnv& env);
// 0x369dcf0 (m, self): the push-apart of the participants: the offset (y is 0) that moves `self` away from the others, from their
// pushVec vectors; a zero vector without the manager's flag 0x10, and while `self` has a pending join.
Vec3 PushApart(const SyncedAnimManager& m, const Participant* self, const PushTunables& t);
// 0x36a4530 (m, participant): the participant's final position (xformCopy's translation, +0x218) by the anchor kind (+0xbb4).
void FinishParticipant(SyncedAnimManager& m, Participant& rec, const PushTunables& t);
// SyncedAnimManagerGame vf10 0x16ec2b0 (m, participant): the height blend after FinishParticipant (the manager's +0x50).
void OnParticipant(SyncedAnimManager& m, Participant& rec, SyncedEnv& env);
// vf11 0x16ec510 (m, entity): whether the entity is ready (the manager's +0x58; no entity: false).
bool ParticipantReady(SyncedAnimManager& m, const uint8_t* entity, SyncedEnv& env);
// vf12 0x16ec580 (m, entity, participant): the ground adjustment of the participant's shift and transform translation (the manager's +0x60).
void AdjustParticipant(SyncedAnimManager& m, const uint8_t* entity, Participant& rec, SyncedEnv& env);

// 0x369f210 (m, id, &a, &b, &c): the participant `id`'s motion this frame: a = the offset its root travels (also stored in the record's
// `motion`), b = its facing, c = its up; each output may be null. Defaults a (0, 0, 0), b (0, 0, 1), c (0, 1, 0).
// Updates the record's rates, its flags (bits 3, 4 and 7) and motion.
void Motion(SyncedAnimManager& m, int id, Vec3* a, Vec3* b, Vec3* c, SyncedEnv& env);

// 0x369be80: the anchor modifier's step (the anchor unchanged while it is disabled).
Mat4 ModifierStep(SyncedAnimManager& m, void* mod, float dt, const Mat4& anchor, void* owner, SyncedEnv& env);

// ---- the component's creation and its game virtuals' event handlers (port/syncanim/init.cpp) ------------------------------------
// The SyncedAnimManagerGamePrius fields the creation reads (raw layout, the exe's constructor 0x1c6c9e0 / 0x38d0e10 sets the defaults).
struct PriusView {
  const uint8_t* p;
  template <class T> T At(size_t off) const {
    T v;
    __builtin_memcpy(&v, p + off, sizeof v);
    return v;
  }
  uint32_t animClass() const { return At<uint32_t>(0x08); }   // the hero's clip class (participant 0's +0x3c)
  uint32_t guestCount() const { return At<uint32_t>(0x18); }  // the guest list's size (its +0x10 array)
  int32_t kind() const { return At<int32_t>(0x20); }          // the anchor kind (manager +0xba4 / +0xbb4)
  int32_t mode() const { return At<int32_t>(0x24); }          // the anchor mode (+0xba8 / +0xbb8)
  int32_t project() const { return At<int32_t>(0x28); }       // +0xbbc
  int32_t f2c() const { return At<int32_t>(0x2c); }           // +0xbc0
  uint8_t f30() const { return At<uint8_t>(0x30); }           // flags bit 0
  uint32_t f34() const { return At<uint32_t>(0x34); }         // +0xc50 (a float: -1 by default)
  uint8_t f38() const { return At<uint8_t>(0x38); }           // flags bit 2
  int32_t f48() const { return At<int32_t>(0x48); }           // SyncedAnimManagerGame +0xc94
};
// The Prius constructor's defaults (0x1c6c9e0 -> 0x38d0e10): kind 1, mode 2, +0x28 1, +0x2c 0, +0x30 1, +0x34 -1.0f, +0x38 1, +0x48 3.
void PriusDefaults(uint8_t* prius);
// The handlers of the manager's event registrations (the AddHandler call's handler RVA).
constexpr uint32_t kHandlerParticipant = 0x16ed3b0, kHandlerGroundOn = 0x16ed460, kHandlerGroundOff = 0x16ed4a0, kHandlerAnchor = 0x36a0cf0;
constexpr uint32_t kGroundComponent = 0xb87e170;  // the owner's component 0x16ed4f0 / 0x16ed1b0 write to (+0x4c, +0x78, +0x79, +0x6c)
// 0x369cfd0 (m, entity id, kind, clip class, sub-location): appends a participant record. The exe faults when the manager already holds three.
void AddParticipant(SyncedAnimManager& m, uint32_t id, uint32_t kind, uint32_t clipClass, uint32_t sub, SyncedEnv& env);
// 0x369c1d0 (m, prius): the manager's settings from the Prius, the anchor at the owner's matrix, the participants (the owner, then the guest
// entries, at most two), the anchor-type event handler.
void InitManager(SyncedAnimManager& m, const PriusView& prius, SyncedEnv& env);
// 0x16ec130 (SyncedAnimManagerGame vf0: m, prius): the game fields, InitManager and the handlers of the ground component and the participants.
void GameInit(SyncedAnimManager& m, const PriusView& prius, SyncedEnv& env);
void SetActionF34(SyncedAnimManager& m, uint32_t v);                                       // 0x16ed1a0: +0xc98
void GuestFlags(SyncedAnimManager& m, uint8_t b0, uint8_t b1, uint8_t b2, SyncedEnv& env);  // 0x16ed4f0
void Detach(SyncedAnimManager& m, SyncedEnv& env);                                         // 0x16ed1b0
// The handlers the manager registers (the engine calls them with the delivered event object, whose fields start at +0x138).
void OnAnchorEvent(SyncedAnimManager& m, const uint8_t* event, SyncedEnv& env);   // 0x36a0cf0: a SetAnchorType event queues its change while participant 0 plays
void OnGroundOnEvent(SyncedAnimManager& m, const uint8_t* event, SyncedEnv& env); // 0x16ed460: GuestFlags(1, event byte +0x138, 1)
void OnGroundOffEvent(SyncedAnimManager& m, const uint8_t* event, SyncedEnv& env);// 0x16ed4a0: GuestFlags(0, 0, 1)

}  // namespace msm2::syncanim
