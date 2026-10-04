// GTA's wind field code translated instruction by instruction (lifted/12cf417.inc, lifted/12d1690.inc, regenerate
// with engine/tools/ambient/lift_wind.sh). The statements in the translations call the functions below, which
// forward to the WindHost; the game's globals are those of the mapped GTA image (G(rva) = gtaAddr(rva)).
#include "tse/wind.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../core/lifted/crt.h"
#include "../core/lifted/teb.h"
#include "tse/gta_image.h"
#include "tse/simd.h"
#include "tse/weather.h"
#include "tse/ambient_audio.h"

namespace tse::wind {

#include "../core/lifted/runtime.h"
#include "lift_host.inc"

#ifdef TSE_LIFT_REPLAY
}  // namespace tse::wind
uint64_t liftMap(uint64_t a, size_t n);
void liftHostRange(const void* p, size_t n);
namespace tse::wind {
uint64_t liftImageBase = 0;
uint64_t liftMap(uint64_t a, size_t n) { return ::liftMap(a, n); }
void liftHostRange(const void* p, size_t n) { ::liftHostRange(p, n); }
#endif

WindHost* gWindHost = nullptr;

uint64_t hostAlloc(uint64_t size, uint64_t align) { return gWindHost->alloc(size, align); }
uint64_t hostWaterDepth(uint64_t position, uint64_t depth) { return gWindHost->waterDepth(position, depth); }
void hostRiverFlow(uint64_t position, uint64_t flow) { gWindHost->riverFlow(position, flow); }

namespace {
#include "lifted/12cf417.inc"
#include "lifted/12d1690.inc"
}  // namespace

void windInit(ambient::Weather& w) {
    liftHostTeb();
    f12cf417::liftedWindInit(&w);
}
void windUpdate(ambient::Weather& w) {
    liftHostTeb();
    f12d1690::liftedWindUpdate(w.windField, w.windSpeed);
}

void queryBufferedFlag(audio::AmbientRegisters registers) {
    f12d1690::Cpu cpu;
    std::memcpy(cpu.x, registers.x, sizeof cpu.x);
    std::memcpy(cpu.g, registers.g, sizeof cpu.g);
    f12d1690::f2a9ab0(cpu);
    std::memcpy(registers.x, cpu.x, sizeof cpu.x);
    std::memcpy(registers.g, cpu.g, sizeof cpu.g);
}

}  // namespace tse::wind
