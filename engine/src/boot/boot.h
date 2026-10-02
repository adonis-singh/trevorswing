// GTA's own startup in tse_game (docs/re-gta/boot.md): the steps of GTA's boot the engine runs, in GTA's order, on
// the mapped GTA image (tse::mapGtaImage), translated whole by engine/tools/boot/lift_boot.sh into boot.inc:
//   1. GTA's static initializers (CRT table 0x28386f0) in table order from slot 3 through 0x5198f0 (the relative
//      devices), the last one the steps below need;
//   2. common:/ on the loose files directory, as 0x4f72f0 mounts it without common.rpf (0x109b20, 0x109d80);
//   3. the game config [0x2e96fb0]: constructor 0x155e10, common:/data/gameconfig.xml loaded by 0x1554d0 (rage's
//      parser; the pool sizes CPhysics reads);
//   4. CPhysics init 0x10460e0: the level [0x44696b8], the simulator [0x44696c0], the material manager [0x4ef0ab8],
//      the instance pools, the fragment, rope, glass and shape test managers.
// One thread: locks are no-ops, the job counts are 0 (every simulator job runs inline), and the threads GTA creates
// (the shape test worker) are recorded but never run. Not yet: the ped and vehicle pools CPhysics init sizes from,
// shaders (none found), GTA's heap (blocks come from the host).
#pragma once

#include <cstdint>
#include <string>

#include "tse/gta_timer.h"

namespace tse::boot {

// files: the importer's files/ directory (engine/importer/Files.cs), GTA's working directory. QueryPerformanceCounter
// is timer.counter() and QueryPerformanceFrequency `frequency`. gs is core/lifted/teb.h with its own TLS block.
void boot(const std::string& files, timer::TimerHost& timer, uint64_t frequency);

// 0x107f1b0(simulator, inst): adds a fixed instance to the level (state 2); returns its level index.
uint32_t addFixedObject(uint64_t simulator, uint64_t inst);

}  // namespace tse::boot
