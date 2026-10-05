// The player ped's bone override in GTA (docs/anim.md 7.3, docs/re-gta/skeleton.md "Ped skeleton"): an inline
// MinHook hook (as TrevorSwingRE.asi's, docs/re-gta/protection.md) on the motion-tree finish 0x22dd7c0 applies the
// host's BoneTargets (msm2host/bones.h) to the ped's skeleton after each compose that wrote it, before the frame's
// physics and render read it.
#pragma once
#include <cstdint>
#include <string>

#include "msm2host/bones.h"

namespace bonehook {

// Loads Trevor's IK rig (fingers: the GTA bone index of each kFingerJoints entry) and hooks GTA. Fails on any error.
void install(const std::string& tsik, const int (&fingers)[2][15]);
// Unhooks and waits for the GTA threads inside the hook to leave it.
void uninstall();
// The ped whose skeleton (its CPed, from getScriptHandleBaseAddress) gets the targets from now on; null: none.
void publish(const uint8_t* ped, const msm2host::BoneTargets& t);
// The rig (chain joints as GTA bones) and the composes the targets were applied to so far.
const msm2host::BoneOverride& rig();
uint64_t applied();

}  // namespace bonehook
