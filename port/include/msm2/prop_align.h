// ProceduralJointAlign (ClassInfo 0xc1e2870, 0xd8 bytes, vtable 0x52fb838) and its subclass SyncedAnimPropAlign (0xc24ec50, 0xe0, vtable 0x83e62c0):
// the component of a prop actor (the cine web strands `prop_web_1.actor`, docs/re/melee-weblines.md) that moves the prop's joints from where the
// animation assumes the synced move's guest is to where the guest really is. Each frame the batch 0x32656a0 runs vf11 (the blend, 0x3265520), the
// job 0x3266140 -> 0x32664b0 (a matrix per listed joint) and writes the matrices into the prop's model pose (0x2b12ce0). Spider-Man2.exe v1.131.0.0.
#pragma once
#include <cstdint>
#include <functional>
#include <span>

#include "msm2/math.h"

namespace msm2::propalign {

// Component +0xd4.
constexpr uint8_t kBlendIn = 1;        // vf11 moves blend to its target and vf12 0x3265620 clears the bit
constexpr uint8_t kBlendOut = 2;       // vf11 moves blend to its target; vf13 0x3265630 clears the bit, or removes the component with kRemove
constexpr uint8_t kRemove = 4;
constexpr uint8_t kPositionOnly = 8;   // the Prius' DoPositionalAdjustmentOnly (vf7 0x3265160 copies Prius +0xc)
constexpr uint8_t kGuestOffset = 0x10; // the guest's position gets +0x94 added
constexpr uint8_t kFromGuest = 0x40;   // SyncedAnimPropAlign vf10 0x36a5710: the prop's owner is a guest of the synced move (0x36a0db0(sync, owner, 4))

// One listed joint, 0x94 bytes at component +0xb0 (count +0xb8). vf7 0x3265160 fills joint and weight from the Prius' JointData (JointAlignEntry
// 0x79186207: JointName, Weight (default -1: auto), ApplyToChildren adds every descendant with the entry's weight; a later entry overwrites a
// joint's weight, 0x3265d90).
#pragma pack(push, 4)
struct JointEntry {
  uint32_t joint;  // +0x00 the joint's name hash
  float weight;    // +0x04 0 .. 1, negative: the auto weight
  Mat4 delta;      // +0x08 0x32664b0's matrix, applied to the joint's model matrix by 0x2b12ce0
  Mat4 pose;       // +0x48 the joint's model matrix before the last apply
  Vec3 applied;    // +0x88 the joint's position after the last apply (the batch reads it back)
};
#pragma pack(pop)
static_assert(sizeof(JointEntry) == 0x94);

// The component's fields the job and vf11 read.
struct Align {
  Mat4 target;          // +0x48 vf10: where the animation has the guest, in the host's model space (SyncedAnimPropAlign: the guest participant's
                        //       sync locator, 0x36a0c00(sync, guest, 0); ProceduralJointAlign: the host driver's SyncJoint, 0x28da300)
  Vec3 guestOffset;     // +0x94
  float blend;          // +0xc4 0 after vf7
  float blendTime;      // +0xc8 1e30 after vf7
  float rate;           // +0xcc 1e30 after vf7: the first vf11 with a dt takes blend to its target
  float blendTarget;    // +0xd0 1 after vf7
  uint8_t flags;        // +0xd4 (flags & ~3) | kBlendIn after vf7
};

// vf7 0x3265160's values of the blend.
void Init(Align& c);
// vf11 0x3265520 after its vf10: the blend's step. Returns false when the component removes itself (kBlendOut done with kRemove: vf13 -> 0x29ba570).
bool BlendStep(Align& c, float dt);
// 0x3266290 (c, time, remove): starts the blend out (SyncedAnimPropAlign vf11 0x36a5560 calls it with 0.1 s for a guest whose model is in the set 0x9f57530).
void BlendOut(Align& c, float time, bool remove);

// 0x40e0a0: the lengths of a matrix's three basis rows (each divided by its largest component first; 0 for a zero row).
Vec3 RowLengths(const Mat4& m);

// 0x3265ac0: a matrix whose basis row is shorter than 1e-4 gets the row from the cross of the other two (a right angle to the longest row when the
// cross is zero) and is then made orthonormal (0x43ef00); any other matrix is returned as it is.
Mat4 FixBasis(const Mat4& m);

// 0x32664b0: every entry's delta. host and guest are the two actors' object matrices (identity for an actor without an object; guest is the caller's
// product joint * object when the component names a guest joint, +0xc0). joint answers a model matrix of the prop's pose by name hash (0x2afca90 and
// 0x2b15e60), null when the model has no such joint; start / end are the Prius' AutoWeightJointStart / End hashes (+0x1c / +0x2c).
using JointFn = std::function<const Mat4*(uint32_t)>;
void Process(const Align& c, uint32_t start, uint32_t end, const Mat4& host, const Mat4& guest, std::span<JointEntry> entries, const JointFn& joint);

// 0x2b12ce0 on one joint: the model matrix times the delta (packed fused multiply-adds; the rows' w come out 0, the translation's 1).
Mat4 Apply(const Mat4& model, const Mat4& delta);

}  // namespace msm2::propalign
