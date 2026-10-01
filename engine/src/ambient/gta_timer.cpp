// GTA's timer code translated instruction by instruction (lifted/158bf0.inc, lifted/158d20.inc, regenerate with
// engine/tools/ambient/lift_timer.sh). The update's counter reads forward to the TimerHost; the game's globals are
// those of the mapped GTA image (G(rva) = gtaAddr(rva)).
#include "tse/gta_timer.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../core/lifted/crt.h"
#include "../core/lifted/teb.h"
#include "tse/gta_image.h"
#include "tse/simd.h"

namespace tse::timer {

#include "../core/lifted/runtime.h"
#include "lift_host.inc"

#ifdef TSE_LIFT_REPLAY
}  // namespace tse::timer
uint64_t liftMap(uint64_t a, size_t n);
void liftHostRange(const void* p, size_t n);
namespace tse::timer {
uint64_t liftImageBase = 0;
uint64_t liftMap(uint64_t a, size_t n) { return ::liftMap(a, n); }
void liftHostRange(const void* p, size_t n) { ::liftHostRange(p, n); }
#endif

TimerHost* gTimerHost = nullptr;

uint64_t hostQpc() { return gTimerHost->counter(); }

namespace {
#include "lifted/158bf0.inc"
#include "lifted/158d20.inc"
}  // namespace

void timerInit(uint64_t frequency) {
    f158bf0::liftedTimerInit();
    // 0x12d311: 1.0f (0x247b2e4) / the frequency
    wr<float>(G(0x2e1dab8), 1.0f / float(int64_t(frequency)));
}
void timerUpdate(TimerHost& host) {
    gTimerHost = &host;
    f158d20::liftedTimerUpdate();
    gTimerHost = nullptr;
}

}  // namespace tse::timer
