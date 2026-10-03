// GTA's own startup in tse_game (docs/re-gta/boot.md): the steps of GTA's boot the engine runs, in GTA's order, on
// the mapped GTA image (tse::mapGtaImage), translated whole by engine/tools/boot/lift_boot.sh into boot.inc:
//   1. The CRT's C and C++ initializer tables, then WinMain and GTA's main-thread startup;
//   2. GTA's init 0x509bf0 up to its game config load: allocators, the parser, the devices (0x4f8660 -> 0x4f72f0:
//      common:/ from common.rpf in the GTA directory), the config [0x2e96fb0] from common:/data/gameconfig.xml
//      (0x1554d0; the pool sizes CPhysics reads);
//   3. CPhysics init 0x10460e0: the level [0x44696b8], the simulator [0x44696c0], the material manager [0x4ef0ab8],
//      the instance pools, the fragment, rope, glass and shape test managers.
// GTA's threads (the streamers, the shape test worker, the watchdog, 30 dependency workers) run one at a time and
// switch where GTA waits (boot/host.h). GTA's heap runs on host VirtualAlloc reservations.
// Not yet: standalone window/device/resource services; display metadata contracts pass, boot has not returned.
#pragma once

#include <cstdint>
#include <functional>
#include "tse/gpu_buffer.h"
#include <string>

#include "tse/gta_timer.h"

namespace tse::boot {

// Bind the actual renderer allocator before resource creation. The captured device must outlive all resources.
// With no service bound, resource creation fails explicitly; no CPU-only substitute is created.
using BufferFactory = std::function<std::unique_ptr<GpuBuffer>(const GpuHeapProperties&, uint32_t,
                                                              const GpuBufferDescription&, uint32_t)>;
void setBufferFactory(BufferFactory factory);

// gtaDir: the player's GTA directory, GTA's working directory (its packfiles are read there). cacheDir: the engine
// cache; its files/ holds the user folders, and gta_code.bin (lift_boot.sh) GTA's decrypted code sections
// (tse::mapGtaCode). QueryPerformanceCounter is timer.counter() and QueryPerformanceFrequency `frequency`. gs is
// core/lifted/teb.h with its own TLS block. The timer must outlive all subsequent translated frame calls.
void boot(const std::string& cacheDir, const std::string& gtaDir, timer::TimerHost& timer, uint64_t frequency);

// Retained main-thread stack after successful startup. Fails until boot() has returned.
// Frame calls run serially on the same host thread/TLS; do not overwrite live startup frames above this slot.
uint64_t frameStack();
// Dispatch a translated void callback taking RCX (an image VA, never executed native code), using the supplied
// entry RSP and current host/TLS services. Includes simulator deferred processing107d630 and completion callbacks.
void runCallback(uint64_t rsp, uint64_t routine, uint64_t parameter);

// 0x107f1b0(simulator, inst): adds a fixed instance to the level (state 2); returns its level index.
uint32_t addFixedObject(uint64_t simulator, uint64_t inst);

}  // namespace tse::boot
