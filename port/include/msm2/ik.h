// MSM2 IK solver (docs/re/ik.md): the per-chain solve 0x28ea350 the IK service runs on posed world matrices after
// the animation update. Rig data from the model section 0x9a434b29.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::ik {

// Model section 0x9a434b29 header.
struct RigHeader {
  uint32_t size;
  uint32_t chains;  // offset of the IkChain array
  uint32_t joints;  // offset of the IkJoint array
  uint32_t bones;   // offset of the IkBone array
  uint32_t jointList;  // offset of the u16 skeleton joint indices
  uint8_t chainCount, jointCount;
};

struct IkChain {
  float tolerance;      // +0x00 relax stops below this relative length error
  uint32_t hash;        // +0x04 chain name (Peter: 0x6c8e2082 / 0x96811de1 legs, 0xbb15a07f / 0xa8a6e397 arms)
  uint16_t joint0;      // +0x08 first IkJoint
  uint16_t bone0;       // +0x0a first IkBone
  uint8_t f0c;
  uint8_t flags;        // +0x0d bit 1: start with the pole push
  uint8_t jointCount;   // +0x0e
  uint8_t boneCount;    // +0x0f
  uint8_t pad10[0x34];
  Vec3 endDir;          // +0x44 in the end joint's frame, turned toward a point target (foot: toward the ball)
  float f50;
  Vec3 axis;            // +0x54 root-to-end rest direction in the root frame
  Vec3 pole;            // +0x60 pole push direction
};
static_assert(sizeof(IkChain) == 0x6c);

struct IkJoint {
  uint8_t pad0[0x10];
  Vec3 restDir;         // +0x10 direction from the parent joint in the parent's frame
  Vec3 bendDir;         // +0x1c in-plane direction the cone limit keeps the joint on
  uint8_t matrix;       // +0x28 index into the chain's posed matrices
  uint8_t f29;
  uint8_t flags;        // +0x2a bit 0: cone limit
  uint8_t f2b;
};
static_assert(sizeof(IkJoint) == 0x2c);

struct IkBone {
  uint8_t a, b;         // +0 / +1 IkJoint indices within the chain
  uint8_t pad2[2];
  float weightA;        // +4 share of the correction moving a
  float weightB;        // +8 share moving b
  uint8_t padc[4];
};
static_assert(sizeof(IkBone) == 0x10);

// One chain's target in the IK service's per-actor block (0x48-byte slots, filled by 0x28e92d0 / 0x28e90f0).
struct Slot {
  float weight;         // +0 write-back slerp weight
  uint8_t flags;        // +4 bit 0: end joint on the target (and turned to it), bit 1: cone limits
  uint8_t result;       // +5 3 relaxed first try, 2 on the rig-weight retry, 1 not relaxed
  uint8_t pad6[2];
  Mat4 target;          // +8 world
};
static_assert(sizeof(Slot) == 0x48);

// 0x28e90f0(svc, handle, hash, &target, weight, flag): the chain named hash (its bit set in the actor's mask by
// 0x28e8f40) gets slot.target = endWorld * InverseAffine(locWorld) * target (target's rotation rows Normalize4'd), so
// the locator named hash (world locWorld, via 0x2b15fe0) lands on target when the chain's end joint (world endWorld)
// does on slot.target. flags = flag*2 | 1, result 0.
void StoreMatrix(Slot& slot, const Mat4& endWorld, const Mat4& locWorld, const Mat4& target, float weight,
                 uint8_t flag);
// 0x28e92d0(svc, handle, hash, &point, weight, flag): StoreMatrix with the locator's rotation and point.
void StorePoint(Slot& slot, const Mat4& endWorld, const Mat4& locWorld, const Vec3& point, float weight,
                uint8_t flag);

// IKManager entry (vtable 0x5419640, hero 0x54196b0: entries at +0x50, count +0x58), one per rig chain.
struct Entry {
  int32_t kind;         // +0x00 -1 none, 0 world point, 1 world matrix, 2 / 3 point / matrix in an entity's frame,
                        //       4 / 5 point / matrix at an entity joint
  uint32_t hash;        // +0x04 chain hash
  float weight;         // +0x08
  float targetWeight;   // +0x0c
  float rate;           // +0x10 weight change per second toward targetWeight
  uint32_t entity;      // +0x14 handle
  Mat4 target;          // +0x18 (a point target is its row 3)
  uint32_t joint;       // +0x58 entity joint hash
  uint8_t driven;       // +0x5c weight = the anim output named by hash
  uint8_t f5d;
  uint8_t flag;         // +0x5e the caller flag, slot flags bit 1
  uint8_t f5f;
};
static_assert(sizeof(Entry) == 0x60);

// The animation's named outputs (anim component +0x6a4).
struct AnimOutputs {
  uint32_t count;
  uint32_t hash[129];
  Vec4 value[129];
};
static_assert(sizeof(AnimOutputs) == 0xa18);

// 0x28cbff0: the value of the first output named hash.
bool Output(const AnimOutputs& out, uint32_t hash, Vec4& value);

// 0x325e410: the first entry named hash becomes driven, weight 0 toward 1, rate 0.
void Drive(Entry* entries, uint32_t count, uint32_t hash);
// 0x325e620: every entry named hash becomes driven at weight 0 toward 0.
void DriveZero(Entry* entries, uint32_t count, uint32_t hash);
// 0x325e480: the first entry named hash stops being driven and moves toward weight in time seconds (time below 0.01
// or NaN: at once).
void BlendTo(Entry* entries, uint32_t count, uint32_t hash, float time, float weight);
// 0x325e670: every entry named hash stops being driven and moves toward 0 in time seconds (as BlendTo).
void BlendOff(Entry* entries, uint32_t count, uint32_t hash, float time);

// IKManager vf11 0x325da60(mgr, dt): a driven entry takes the output named by its hash (igLoc_LF/RT_gunAttach_wide
// fall back to igLoc_LF/RT_gunAttach) clamped to 0..1, or 0 without one, and stops being driven when its target weight
// is 0 and the weight is below 1e-4 (or there is no output); the others move toward their target weight
// (MoveTowards at rate), or jump to it when snap (manager +0x5d) is set. snap is cleared.
void UpdateWeights(Entry* entries, uint32_t count, bool& snap, float dt, const AnimOutputs& out);

// The IK service's globals (image 0x9efc550 block).
struct Globals {
  int iterations;       // +0x88 (0x9efc5d8) relax iterations per pass
  bool limits;          // -0x0c (0x9efc544) cone limits on
};

// 0x28eada0(block) on one actor: rig = model section 0x9a434b29 (model +0x180), chains whose bit (rotating, 1 << c)
// is in mask solve on a copy of the rig joints' posed matrices; each solved matrix's rows are rescaled to the posed
// rows' lengths ((s, 0, 0) below 1e-15 squared), and pose[j] and its descendants[j] following joints (depth-first
// order, hierarchy entry +4) are multiplied by inverse(posed) * solved. pose: model-space joint matrices; world: the
// actor's (pose object +0).
void SolveActor(const uint8_t* rig, uint32_t mask, Slot* slots, const Mat4& world, Mat4* pose,
                const uint16_t* descendants, const Globals& g);

// 0x28ea350(slot, invWorld, -, chain, joints, bones, mats): Setup on the slot's target in the actor frame, rest
// lengths = consecutive joint distances / scale, then Relax with end weights {0.5, 0} (leg chains 0x96811de1 /
// 0x6c8e2082 two passes). Leg chains that fail, and chains with flags bit 1, restart from Setup's positions pushed
// along the pole (negated for 0x6c8e2082) and relax again; a failed relax retries with the rig's end weights.
// WriteBack on mats with orient = slot bit 0 and the last relax converged. The pole push reads rest[1] on a 2-joint
// chain, past the exe's buffer; every rig chain has 3 joints.
void SolveChain(Slot& slot, const Mat4& invWorld, const IkChain& chain, const IkJoint* joints, const IkBone* bones,
                Mat4* mats, const Globals& g);

// 0x28e9c60(target, flags, chain, joints, mats, pos): the chain's joints in the frame of its root joint (inverse of
// mats[joints[0].matrix]), scaled by |target| / |end joint| and turned by QuatFromTo(end, target) so the end joint
// points at the target at the target's distance; pos[0] = 0. flags bit 0 puts the last joint on the target.
// Returns the scale.
float Setup(const Mat4& target, uint32_t flags, const IkChain& chain, const IkJoint* joints, const Mat4* mats,
            Vec3* pos);

// 0x28eb360(orient, target, chain, joints, mats, pos, weight): turns each bone of mats from its posed direction toward
// the solved positions pos (root frame), by QuatSlerp(identity, turn, weight), re-chaining the translations from the
// root along the joints' restDir. The end joint then turns toward the target: with orient its whole rotation
// (target's rows in its frame), else its endDir toward the target's position.
void WriteBack(bool orient, const Mat4& target, const IkChain& chain, const IkJoint* joints, Mat4* mats,
               const Vec3* pos, float weight);

// 0x28e9ac0(p, joint, chain): p loses its part along chain.axis; a remainder longer than sqrt(9.3e-6) is turned onto
// joint.bendDir with its length.
void ConeLimit(Vec3& p, const IkJoint& joint, const IkChain& chain);

// 0x28e9500(pos, tolerance, limits, chain, bones, joints, weights, rest, passes): passes * iterations sweeps over the
// chain's bones, each moving both ends along the bone so its length becomes rest[i] (shares weights[i][0] / [1]),
// cone limits after each bone when g.limits && limits; stops once the largest |length - rest| / length of a sweep is
// at most tolerance. Returns that error < tolerance.
bool Relax(Vec3* pos, float tolerance, bool limits, const IkChain& chain, const IkBone* bones, const IkJoint* joints,
           const float (*weights)[2], const float* rest, int passes, const Globals& g);

}  // namespace msm2::ik
