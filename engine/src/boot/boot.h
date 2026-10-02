// GTA's own startup in tse_game (docs/re-gta/boot.md): the steps of GTA's boot the engine runs, in GTA's order, on
// the mapped GTA image (tse::mapGtaImage), translated whole by engine/tools/boot/lift_boot.sh into boot.inc:
//   1. GTA's 1171 static initializers (CRT table 0x28386f0, slots 3..1173) in table order;
//   2. GTA's init 0x509bf0 up to its game config load: allocators, the parser, the devices (0x4f8660 -> 0x4f72f0:
//      common:/ from common.rpf in the GTA directory), the config [0x2e96fb0] from common:/data/gameconfig.xml
//      (0x1554d0; the pool sizes CPhysics reads);
//   3. CPhysics init 0x10460e0: the level [0x44696b8], the simulator [0x44696c0], the material manager [0x4ef0ab8],
//      the instance pools, the fragment, rope, glass and shape test managers.
// One thread: locks are no-ops, the job counts are 0 (every simulator job runs inline), and the threads GTA creates
// (the shape test worker) are recorded but never run. Not yet: the ped and vehicle pools CPhysics init sizes from,
// shaders (none found), GTA's heap (blocks come from the host).
#pragma once

#include <cstdint>
#include <string>

#include "tse/gta_timer.h"

namespace tse::boot {

// gtaDir: the player's GTA directory, GTA's working directory (its packfiles are read there). cacheDir: the engine
// cache; its files/ holds the user folders, and gta_code.bin (lift_boot.sh) GTA's decrypted code sections
// (tse::mapGtaCode). QueryPerformanceCounter is timer.counter() and QueryPerformanceFrequency `frequency`. gs is
// core/lifted/teb.h with its own TLS block.
void boot(const std::string& cacheDir, const std::string& gtaDir, timer::TimerHost& timer, uint64_t frequency);

// 0x107f1b0(simulator, inst): adds a fixed instance to the level (state 2); returns its level index.
uint32_t addFixedObject(uint64_t simulator, uint64_t inst);

}  // namespace tse::boot
