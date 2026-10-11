// MSM2's pose VM: the command buffer an animation graph emits (emitters 0x2920c00..0x2920b00), compiled into ops
// (0x29292e0) and run by AnimOps_Run 0x2921c50 into the local pose and the model matrices. The exe's own functions,
// lifted by re/pose/lift.sh (port/pose/vm.inc); they work on the exe's layouts of the buffer, the rig and the clip
// record. Clips are sampled by msm2::assets::AnimClip. Spider-Man2.exe v1.131.0.0; docs/re/anim.md (Pose VM).
#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "msm2/animclip.h"
#include "msm2/math.h"

namespace msm2::pose {

// A model's skeleton as 0x2afef60 builds it from the .model's DAT1: the header section 0x90CDB60C (u16 +2 joints,
// +4 mirror pairs) with +8 joints (0x15DF9D3B, 16 B: i16 parent, u16 index, u16, u16 flags, u32 hash, u32 name),
// +0x10 sorted {hash, index} (0xEE31971C, -1 ends), +0x18 local bind pose (0xDCC88A19, 48 B per joint), +0x20
// (0x2C2CA205), +0x28 (0x0AD3A708), +0x30 mirror table (0xC5354B60), +0x38 (0xB7380E8C), +0x40 (0x7496D749) and
// +0x48 the header's +0x10 word. Absent optional sections are null.
class Rig {
 public:
  explicit Rig(std::vector<uint8_t> modelAsset, uint64_t assetId = 0);
  Rig(const Rig&) = delete;
  uint16_t Joints() const;
  const void* Record() const { return record_; }
  uint64_t AssetId() const { return assetId_; }
  // Borrowed installed model data; the owning Rig must outlive any DAT1 views.
  std::span<const uint8_t> Asset() const { return asset_; }
  // A locator of the model (0x2afcb10: sorted {u32 hash, u32 index} 0x731CBC2E, 64-byte records 0x9F614FAB {u32
  // hash, u32, i32 joint, u32, the offset from the joint as 4 rows of 3 floats}); fails when the model has none.
  struct Locator {
    int32_t joint;  // 2b160f3..2b16111: negative means the standalone local offset.
    float offset[4][3];
  };
  Locator FindLocator(uint32_t hash) const;
  // 0x2b16f60 (0x2afcb10 on the model): the model has a locator `hash`.
  bool HasLocator(uint32_t hash) const;

 private:
  std::vector<uint8_t> asset_;
  uint64_t assetId_;
  alignas(16) uint8_t record_[0x50];
};

struct Joint;

// 0x293fa40 matches an animset's bone translations to the model rig by hash;
// 0x293fc90 builds the sparse rotations/scales and 0x2940780 applies them to a
// sampled clip's local translations, before rig remapping.
class Modifier {
 public:
  struct Match {
    uint16_t source, target;
    float from[3], to[3];
  };
  Modifier(uint64_t key, std::span<const Match> matches, float angle, float translation);
  Modifier(const Rig& rig, std::span<const uint8_t> animset, uint64_t modelAsset = 0);
  Modifier(const Modifier&) = delete;
  bool Empty() const { return record_.empty(); }  // identical skeleton hash: native null modifier
  const uint8_t* Record() const { return record_.data(); }
  void Apply(std::span<Joint> local) const;

 private:
  void Build(uint64_t key, std::span<const Match> matches, float angle, float translation);
  std::vector<uint8_t> record_;
};
static_assert(sizeof(Modifier::Match) == 28);
// A clip as the emitters and ops see it: 0x28b6a50's record (+0x30 flags, with 0x8000000 when the motion track has
// records and bit 23 for flag 0x10; u16 +0x34 frames, +0x40 fps, +0x44 duration, +0x68 the motion track, +0x80
// joints, +0x78 placed event track, +0x90 base records, +0xc2 header u16 +0x32, +0xc4 header byte +0x15), and the
// clip the sampler stubs run.
struct Clip {
  explicit Clip(const assets::AnimClip& clip);
  Clip(const Clip&) = delete;
  alignas(16) uint8_t record[0xe0] = {};
  const assets::AnimClip& clip;
  alignas(16) uint8_t events_[0x20] = {};  // 28b722a..28b72b7; pointers borrow clip.Asset()
};

// Native 20-byte phase record (28b8830): phase, adjacent sync-track values, fractional frame and indices.
struct SyncRecord {
  float phase = 0, lo = -1, hi = -1, frac = 0;
  uint16_t i = 0xffff, j = 0xffff;
};
static_assert(sizeof(SyncRecord) == 20);

// The command buffer (0x2920c00 layout: 0x40-byte header, the node stack, the commands). Each call is the exe's
// emitter; tag is the command's byte +1. A full buffer or a stack underflow sets the header's error bits (+0 bits
// 16-19) and the call returns null; Run fails on them.
class Commands {
 public:
  // flags: OR-ed into header word 0 after the init.
  Commands(uint32_t bytes, uint16_t stackDepth, uint32_t flags);
  Commands(const Commands&) = delete;
  // 0x291fea0: pushes the clip at +8 t, +0xc t1, +0x10 t0, with a clip node's flags and handle (node +0x48). A clip
  // with nothing to sample pushes Empty(2) instead and returns null.
  uint8_t* Clip(const pose::Clip& clip, uint32_t handle, float t, float t1, float t0, uint32_t flags, uint8_t tag);
  // Registers the native modifier for this command buffer; handles belong to this buffer, not the game's pool.
  uint8_t* ClipModified(const pose::Clip& clip, const Modifier* modifier, float t, float t1, float t0,
                        uint32_t flags, uint8_t tag);
  std::span<const Modifier* const> Modifiers() const { return modifiers_; }
  // 0x291f940: replaces the top two nodes by their blend: mode 1 lerp, 2 additive, 3 lerp B, 4 difference; d, e, f
  // the command's bytes +0xd..+0xf, bit3 its flags bit 3.
  uint8_t* Blend(float weight, uint8_t mode, uint8_t tag, uint8_t d, uint8_t e, uint8_t f, bool bit3);
  // 0x2920140: replaces the top node by its mirror (axis 0 YZ, 1 XZ, 2 XY).
  uint8_t* Mirror(uint8_t axis, uint8_t tag);
  // 0x291fac0: pushes a node without a pose source (kind 0 the bind pose, 2 nothing).
  uint8_t* Empty(uint16_t kind, uint8_t tag);
  // 0x2920b00: fixes the root.
  void Finish();
  // 0x2920cb0: header +0x20 = the top node's offset relative to header +0x10 (the graph's root motion node).
  void MarkTop();
  // Top command's relative byte offset, or 0xffff without a node (2920cb0's stack lookup).
  uint16_t Top() const;
  // 291f4a0: advance a retained subtree's sample times and return its native phase record; no new nodes.
  // delta is already the instance's dt*rate. 0xffff keeps the record and returns null.
  uint8_t* Advance(uint16_t node, float delta, SyncRecord& record);
  // 28d4826: after retained updates, restore a finished buffer's one-node stack for the next Finish.
  void ResumeRetained();
  const uint8_t* Data() const { return buffer_.data(); }
  // Header +0x18: the nodes pushed so far (0x28db880 compares it around a child's evaluation).
  uint16_t Nodes() const;

 private:
  std::vector<uint8_t> buffer_;
  std::vector<const Modifier*> modifiers_;
};

// One joint of the local pose as the exe keeps it: scale (w unused), rotation quaternion xyzw, translation.
struct Joint {
  float scale[4], rot[4], trans[4];
};
// A model matrix: four rows, the translation in row 3.
struct Matrix {
  float m[4][4];
};

struct Pose {
  std::vector<Joint> local;      // per rig joint; joints no clip wrote are the bind pose
  std::vector<uint8_t> mask;     // per rig joint, the blended mask
  std::vector<uint32_t> hashes;  // per rig joint, the joint hash
  std::vector<Matrix> model;     // per rig joint, model space under parent
  uint16_t flags;
  // 0x2b15dc0: the model matrix of the rig joint `hash`; fails when the rig has none.
  Mat4 Joint(uint32_t hash) const;
  // 0x2b15fe0 / 0x28da620: the locator's offset (its rows, w 0, then 0 0 0 1) times its joint's model matrix
  // (Mat4_Mul 0x31151c0).
  Mat4 Locator(const Rig& rig, uint32_t hash) const;
};

// AnimOps_Run with the model matrices and the local pose out, no entity: commands finished, parent the matrix the
// root's model matrix is relative to.
Pose Run(const Commands& commands, const Rig& rig, const Matrix& parent);

// 0x2928670: full local QST in model joint order -> model matrices under parent.
// Uses the rig's native parent indices and scale-inheritance flags after pose/IK edits.
std::vector<Matrix> ModelMatrices(std::span<const Joint> local, const Rig& rig, const Matrix& parent);

// 0x2936380(out, commands, 2): the root motion of the finished commands, from the clips' motion tracks (DAT1
// 0xE08AA35F) blended as the commands blend the pose; out (0x78 bytes) +4 the rotation, +0x14 the translation.
struct Root {
  Quat q;
  Vec3 t;
};
Root RootMotion(const Commands& commands);
// The whole 0x78-byte record 0x2936380 fills: four rotation / translation pairs at +4 / +0x14, +0x24 / +0x34, +0x40 / +0x50 and +0x5c / +0x6c
// (RootMotion is the first). The synced-anim manager reads the first two of 0x28d79e0's output (docs/log/claude-syncanim.md).
struct RootBlock {
  Root pair[4];
};
RootBlock RootMotionBlock(const Commands& commands);

struct ControllerRoots {
  Root frame;      // graph +0x538, in the starting root frame after 0x28cb50e..0x28cb5f5
  Root fromStart;  // graph +0x5b0, marked subtree's native 0..current record
};
// 0x2938e10 evaluates the Commands::MarkTop subtree, including wraps, reverse/held clocks, mirrors and blends.
// These cached controller records differ from interval queries. An unmarked buffer produces identity records.
// Other controller outputs (events/entity pose) are not run.
ControllerRoots FrameRoots(const Commands& commands);

// 2938e10's 32-byte event output, in native order. Payload pointer bit0 carries the native flag; the remaining
// values/metadata are preserved without translating them into an actor/event service. Payloads borrow Clips.
struct CommandEvent {
  uint64_t payload;
  float time, value;
  uint32_t metadata[4];
};
static_assert(sizeof(CommandEvent) == 32);
// Native command event selection/blending, using the installed model's real locator/joint tables from Rig.
// Runs no actor handler or audio dispatch. The commands borrow Clips; retain those Clips through consumption.
// Scratch is caller-owned and retained: native empty-clip paths preserve some joint-mask allocation bytes.
// type0 keeps every payload type; maxEvents0 keeps all. The original applies the limit before sorting.
std::vector<CommandEvent> Events(const Commands& commands, const Rig& rig, std::span<uint8_t> scratch,
                                 uint32_t type = 0, uint32_t maxEvents = 0);

}  // namespace msm2::pose
