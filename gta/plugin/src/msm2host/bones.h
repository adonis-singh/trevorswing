// Trevor's IK bones: MSM2's IK result carried onto the GTA ped's composed skeleton (docs/anim.md 7.3).
//
// The host solves MSM2's IK on Peter's pose (HostWallCrawl's pass: chain targets, IKManager, the IK service). Each
// solved chain becomes a limb target in the ped's frame: the world turn and shift Peter's end joint took in the solve,
// applied to Trevor's composed end joint, so the chain moves Trevor's limb as it moved Peter's on his clip heights.
// BoneOverride then runs the ported solver (msm2::ik::SolveActor) on Trevor's IK rig (anim/ik_rig.py:
// data/anim/ik/trevor.tsik, Peter's section rebuilt on player_two's bones and lengths) over the composed skeleton and
// writes back the chains' joints (locals) and their subtrees (objects). Nothing else of GTA's pose changes.
//
// Retarget contact (not MSM2; the crawl's counterpart of anim/retarget.py's web-hand and perch-grip rules): an arm
// with a wall contact has its target moved along the contact normal until the lowest of Trevor's finger joints sits
// at Peter's lowest finger joint height above that plane times the retarget scale. MSM2's crawl IK keeps each limb at
// its clip height above the wall, and Trevor's retargeted crawl clips put his fingers 1-7 cm into the face where
// Peter's are on it (docs/log/claude-crawl.md); this puts them where Peter's are.
//
// No GTA natives or memory: the plugin's skeleton hook (gta/plugin/src/bonehook.cpp) and tests/host/bones_host.cpp
// call it.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "msm2/math.h"

namespace msm2host {

using msm2::Mat3;
using msm2::Mat4;
using msm2::Vec3;

// anim/retarget.py's s: GTA leg length / MSM2 leg length.
constexpr float kRetargetScale = 0.9507f;

// anim/bonemap.tsv's finger rows, left then right hand: GTA bone tag (player_two) and the MSM2 joint it copies (crc32
// of the name, data/msm2/skeleton/peter_spiderman.json): thumb 00-02 = thumb_A-C, 10-42 = finger_A-D segments B-D.
struct FingerJoint {
    uint16_t tag;
    uint32_t msm2;
};
inline constexpr FingerJoint kFingerJoints[2][15] = {
    {{26610, 0xa1bc5feb}, {4089, 0x38b50e51}, {4090, 0x4fb23ec7}, {26611, 0xabf9cb08}, {4169, 0xdcfefb9e},
     {4170, 0x429a6e3d}, {26612, 0xa9bf7551}, {4185, 0xdeb845c7}, {4186, 0x40dcd064}, {26613, 0xa87d1f66},
     {4137, 0xdf7a2ff0}, {4138, 0x411eba53}, {26614, 0xad3209e3}, {4153, 0xda353975}, {4154, 0x4451acd6}},
    {{58866, 0x1aed8447}, {64016, 0x83e4d5fd}, {64017, 0xf4e3e56b}, {58867, 0x053b1201}, {64096, 0x723c2297},
     {64097, 0xec58b734}, {58868, 0x077dac58}, {64112, 0x707a9cce}, {64113, 0xee1e096d}, {58869, 0x06bfc66f},
     {64064, 0x71b8f6f9}, {64065, 0xefdc635a}, {58870, 0x03f0d0ea}, {64080, 0x74f7e07c}, {64081, 0xea9375df}},
};
// The rig's arm chains (crc32 igLoc_LF_gunAttach / igLoc_RT_gunAttach): hand 0 / 1 of kFingerJoints.
constexpr uint32_t kLeftArmChain = 0xbb15a07f, kRightArmChain = 0xa8a6e397;

// One chain's target, in the ped's frame (GTA axes: x right, y forward, z up; origin the ped's).
struct LimbTarget {
    Mat3 turn;        // world turn of the end joint in the solve, as Peter's: target rotation = composed * turn
    Vec3 shift;       // world move of the end joint in the solve: target position = composed + shift
    float weight;     // the IK service slot's write-back weight
    uint8_t flags;    // the slot's flags (bit 0 orient, bit 1 cone limits)
    bool contact;     // an arm with a wall contact: the finger rule applies
    Vec3 planePoint, planeNormal;  // the contact's plane
    float fingerHeight;            // Peter's lowest finger joint above the plane, times kRetargetScale
};

// The chains to solve (bit c = chain c of the rig: legs L / R, arms L / R), their targets and the ped's GTA bone index
// of each kFingerJoints entry.
struct BoneTargets {
    uint32_t mask = 0;
    LimbTarget limb[4];
    int fingers[2][15];
};

// What one apply did per solved chain (ped space): the composed end joint, its target and the solved end joint; for an
// arm with a contact, the lowest finger joint above the plane as composed and as solved (else NaN).
struct BoneDiag {
    Vec3 end[4], target[4], solved[4];
    float lowComposed[4], lowSolved[4];
};

class BoneOverride {
public:
    // tsik: anim/ik_rig.py's file.
    explicit BoneOverride(const std::string& tsik);
    // The rig's chain joints as GTA bone indices (3 per chain, root first).
    int chainBone(int chain, int joint) const;
    int chainCount() const;
    uint32_t chainHash(int chain) const;
    // GTA's composed skeleton of the ped: count bones, `locals` then `objects` (ped space), 0x40-byte row-vector
    // affine matrices (rows 0-2 the axes, row 3 the translation; GTA leaves the fourth lane of each row undefined),
    // parents (0xffff for the root) in depth-first order. Solves t.mask's chains; only their joints' locals and the
    // objects of their subtrees are written, the fourth lanes kept. diag (optional): what was done.
    void apply(const BoneTargets& t, uint8_t* locals, uint8_t* objects, const uint16_t* parents, int count,
               BoneDiag* diag = nullptr) const;

private:
    std::vector<uint8_t> rig_;
};

}  // namespace msm2host
