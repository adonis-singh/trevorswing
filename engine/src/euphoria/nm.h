// GTA V's Euphoria (NaturalMotion) agent runtime, translated by engine/tools/lift.py (docs/re-gta/euphoria.md).
#pragma once
#include <cstdint>

namespace tse::euphoria {

// The TEB the translations read through gs (the __chkstk stack limit); the host sets it.
extern const uint8_t* gTeb;

// 0x2116fd0(engine [0x4f45dd8], dt): the step of the active characters (behaviour scheduler 0x217f440, character
// step 0x21275c0, articulated body write 0x212b980).
void nmStep(uint64_t engine, float dt);

}  // namespace tse::euphoria
