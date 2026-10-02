// GTA's boot steps translated (boot.inc, engine/tools/boot/lift_boot.sh), on the host functions of boot.cpp.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../core/lifted/crt.h"
#include "../core/lifted/teb.h"
#include "boot.h"
#include "host.h"
#include "tse/cache.h"
#include "tse/gta_image.h"
#include "tse/simd.h"

namespace tse::boot {

namespace {

#include "../core/lifted/runtime.h"
#include "../ambient/lift_host.inc"

using namespace host;

uint64_t liftRdtsc() { return rdtsc(); }
void liftCpuid(uint64_t* g) { cpuid(g); }

constexpr int kStaticInits = 1171;  // GTA's initializers: table 0x28386f0 slots 3..1173 (then nulls and the CRT's)

// The stacks for the translated code (the entry rsp is the return address slot, with GTA's shadow space above it):
// the process's first thread, and GTA's main thread (WinMain creates it with 0x400000 bytes)
alignas(16) uint8_t gStack[1 << 20];
alignas(16) uint8_t gMainThreadStack[0x400000];
uint64_t stackTop() { return reinterpret_cast<uint64_t>(gStack) + sizeof gStack - 0x8000 + 8; }
uint64_t mainThreadStackTop() {
    return reinterpret_cast<uint64_t>(gMainThreadStack) + sizeof gMainThreadStack - 0x8000 + 8;
}
// the main thread's return address slot in its game loop, below the frames of its startup, which stay live
uint64_t gGameLoopRsp = 0;
// the main thread's TLS block: a new thread's copy of .tls, +0x638 set by the TLS callback's thread attach
alignas(16) uint8_t gMainThreadTls[sizeof gTlsBlock];

void startTls(uint8_t* block) {
    std::memcpy(block, reinterpret_cast<const void*>(G(0x5083000)), 0x15ce8);
    block[0x638] = 1;
    useTls(reinterpret_cast<uint64_t>(block));
}

#include "boot.inc"

}  // namespace

void boot(const std::string& cacheDir, const std::string& gtaDir, timer::TimerHost& timer, uint64_t frequency) {
    constexpr uint32_t kThreadStartMxcsr = 0x1f80;  // Windows starts every thread with it
    mapGtaCode(cacheDir + "/gta_code.bin");
    host::init(cacheDir, gtaDir, timer, frequency);
    // a thread's TLS block starts as a copy of .tls; the TLS callback 0x241a759 then sets +0x638 and runs the
    // thread_local initializer list 0x283abb0, which is empty
    startTls(gTlsBlock);
    simd::setcsr(kThreadStartMxcsr);
    using namespace f10460e0;
    for (int k = 0; k < kStaticInits; ++k)
        liftedCall(stackTop(), 0, liftCode(rd<uint64_t>(G(0x28386f0) + 8ull * (3 + k))));
    liftedWinMain(stackTop(), reinterpret_cast<const void*>(G(0)));
    if (host::threads().size() != 1)
        fatal("boot: WinMain created " + std::to_string(host::threads().size()) + " threads");
    const host::Thread mainThread = host::threads()[0];
    startTls(gMainThreadTls);
    simd::setcsr(kThreadStartMxcsr);
    try {
        liftedCall(mainThreadStackTop(), mainThread.parameter, liftCode(mainThread.start));
        fatal("boot: GTA's main thread ended before its game loop");
    } catch (const host::GameLoop& loop) {
        gGameLoopRsp = loop.rsp - 8;
    }
    // GTA's thread wrapper 0x138660 turns on flush-to-zero (0x1c47840) on the main thread, which the engine's game
    // loop is
    if (simd::getcsr() != kGtaMxcsr) fatal("boot: GTA's startup left MXCSR " + std::to_string(simd::getcsr()));
    liftedGameInit(gGameLoopRsp, nullptr);
    liftedPedPoolInit(gGameLoopRsp);
    liftedVehiclePoolInit(gGameLoopRsp);
    liftedPhysicsInit(gGameLoopRsp);
    host::finish();
}

uint32_t addFixedObject(uint64_t simulator, uint64_t inst) {
    return f10460e0::liftedAddFixedObject(gGameLoopRsp, reinterpret_cast<const void*>(simulator),
                                          reinterpret_cast<const void*>(inst));
}

}  // namespace tse::boot
