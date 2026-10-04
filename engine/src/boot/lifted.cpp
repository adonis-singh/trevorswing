// GTA's boot steps translated (boot.inc, engine/tools/boot/lift_boot.sh), on the host functions of boot.cpp.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <map>
#include <mutex>
#include <stdexcept>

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

// One guest process can schedule these workers on several host threads. Copy the
// retained provider while locked; never hold a registry lock across translated code.
std::mutex gExternalMutex;
struct CallbackBinding {
    std::shared_ptr<ExternalCallback> callback;
    bool overrideBody;
};
std::map<uint64_t,CallbackBinding> gExternalCallbacks;
bool dispatchExternal(LiftCpu& cpu,uint64_t target,bool onlyOverride=false) {
    std::shared_ptr<ExternalCallback> callback;
    {
        std::lock_guard lock(gExternalMutex);
        const auto found=gExternalCallbacks.find(target);
        if(found==gExternalCallbacks.end()||(onlyOverride&&!found->second.overrideBody))return false;
        callback=found->second.callback;
    }
    CallbackRegisters registers;
    std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
    std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
    (*callback)(registers);
    std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
    std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
    return true;
}

void bindCallback(uint64_t routine,ExternalCallback callback,bool overrideBody) {
    if(routine<kGtaImageBase||routine-kGtaImageBase>UINT32_MAX)
        throw std::invalid_argument("boot: external callback requires a guest image VA");
    const auto target=liftCode(routine);
    // These two vehicle command roots have canonical bodies owned by vehicle-runtime.
    // Ordinary providers remain fallbacks; replacing any other boot body requires a separate contract.
    if(overrideBody&&target!=0x162d430&&target!=0x162d380)
        throw std::invalid_argument("boot: callback override requires a supported vehicle root");
    std::lock_guard lock(gExternalMutex);
    const auto found=gExternalCallbacks.find(target);
    if(callback) {
        if(found!=gExternalCallbacks.end())throw std::logic_error("boot: external callback already bound");
        gExternalCallbacks.emplace(target,CallbackBinding{std::make_shared<ExternalCallback>(std::move(callback)),overrideBody});
    }else if(found!=gExternalCallbacks.end()) {
        if(found->second.callback.use_count()!=1)throw std::logic_error("boot: external callback still active");
        gExternalCallbacks.erase(found);
    }
}

// Declared before the generated namespace; actual stream and timer-poll bodies live there.
bool startupCpuService(LiftCpu& cpu,uint64_t target);
// Startup156e00 owns CALL/RET. CPU bodies run directly unless the phase oracle
// binds its controlled boundary; absent debug services still require a full CPU provider.
void requiredExternal(LiftCpu& cpu,uint64_t target,uint64_t entryRsp) {
    const auto callerRsp=cpu.g[4];
    struct Restore { uint64_t& rsp;uint64_t value;~Restore(){rsp=value;} } restore{cpu.g[4],callerRsp};
    cpu.g[4]=entryRsp;
    if(!dispatchExternal(cpu,target)&&!startupCpuService(cpu,target))
        throw std::logic_error("boot: required startup callback " + std::to_string(target) + " is not bound");
    if(cpu.g[4]!=entryRsp)
        throw std::logic_error("boot: startup callback changed its entry stack");
}

// The CRT's startup 0x2478f88 runs _initterm_e over the C initializers [0x283abb8, 0x283abd8) (the UCRT's setup,
// the thread-safe statics 0x241a4ec; each returns 0 or fails fast), then _initterm over the C++ initializers
// [0x28386f8, 0x283aba0) (the CRT's 0x2478f6c, then GTA's 1171), skipping nulls; lift_boot.sh reads the same tables
struct InitTable {
    uint64_t begin, end;
};
constexpr InitTable kInitTables[] = {{0x283abb8, 0x283abd8}, {0x28386f8, 0x283aba0}};

// The process's first thread's stack (the entry rsp is the return address slot, with GTA's shadow space above it);
// the stacks of the threads GTA creates are boot.cpp's
alignas(16) uint8_t gStack[1 << 20];
uint64_t stackTop() { return reinterpret_cast<uint64_t>(gStack) + sizeof gStack - 0x8000 + 8; }
// the main thread's return address slot in its game loop, below the frames of its startup, which stay live
uint64_t gGameLoopRsp = 0;
bool gBootComplete = false;
constexpr uint32_t kThreadStartMxcsr = 0x1f80;  // Windows starts every thread with it

// a thread's TLS block starts as a copy of .tls; the TLS callback 0x241a759 then sets +0x638 and runs the
// thread_local initializer list 0x283abb0, which is empty
void startTls(uint8_t* block) {
    std::memcpy(block, reinterpret_cast<const void*>(G(0x5083000)), 0x15ce8);
    block[0x638] = 1;
    useTls(reinterpret_cast<uint64_t>(block));
}

#include "boot.inc"

bool startupCpuService(LiftCpu& cpu,uint64_t target) {
    if(target==0xac30e0){f10460e0::fac30e0(cpu);return true;}
    if(target==0xac27b0){f10460e0::fac27b0(cpu);return true;}
    if(target==0xce16b0){f10460e0::fce16b0(cpu);return true;}
    if(target==0x12f8e0){f10460e0::f12f8e0(cpu);return true;}
    return false;
}

}  // namespace

void setExternalCallback(uint64_t routine,ExternalCallback callback) {
    bindCallback(routine,std::move(callback),false);
}

void setCallbackOverride(uint64_t routine,ExternalCallback callback) {
    bindCallback(routine,std::move(callback),true);
}

void host::runThread(const host::ThreadStart& t) {
    // The process thread and GTA main share this host thread, but are distinct
    // native UCRT threads. This runs once at guest creation, never on resumption.
    host::resetThreadState();
    startTls(t.tls);
    simd::setcsr(kThreadStartMxcsr);
    f10460e0::liftedCall(t.rsp, t.parameter, liftCode(t.routine));
}

uint32_t host::runMonitorCallback(uint64_t rsp, uint64_t monitor, uint64_t dc, uint64_t rect, uint64_t data) {
    return f10460e0::liftedMonitorEnum(rsp, monitor, dc, reinterpret_cast<const void*>(rect),
                                      reinterpret_cast<const void*>(data));
}

void boot(const std::string& cacheDir, const std::string& gtaDir, timer::TimerHost& timer, uint64_t frequency) {
    mapGtaCode(cacheDir + "/gta_code.bin");
    host::init(cacheDir, gtaDir, timer, frequency);
    startTls(host::processThreadTls());
    simd::setcsr(kThreadStartMxcsr);
    using namespace f10460e0;
    for (const InitTable& table : kInitTables)
        for (uint64_t slot = table.begin; slot < table.end; slot += 8)
            if (const uint64_t init = rd<uint64_t>(G(slot))) liftedCall(stackTop(), 0, liftCode(init));
    liftedWinMain(stackTop(), reinterpret_cast<const void*>(G(0)));
    try {
        host::runThread(host::enterMainThread());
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
    // The native resolver 781ab0 normally runs in graphics init 781c90, beyond our game-init
    // cut. 146ab0 copies its export slots because the native predicate 12280 returns true.
    liftedGraphicsExports(gGameLoopRsp);
    // Render init 1194140 stores the selected RAGE device at 11941eb. Its factory initializes
    // display metadata and selects the static object; sampler creation 1e87a90 needs no native graphics device.
    // GPU device creation and resources remain the renderer's service boundary.
    wr<uint64_t>(G(0x44c3950), liftedGraphicsDevice(gGameLoopRsp));
    if (liftedGraphicsInit(gGameLoopRsp, reinterpret_cast<const void*>(rd<uint64_t>(G(0x44c3950)))) != 1)
        fatal("boot: native graphics initialization failed");
    liftedPhysicsInit(gGameLoopRsp);
    gBootComplete = true;
}

uint64_t frameStack() {
    if (!gBootComplete) fatal("boot: frame stack requested before successful startup");
    return gGameLoopRsp;
}

void runCallback(uint64_t rsp, uint64_t routine, CallbackRegisters& registers) {
    if (!rsp || (rsp & 15) != 8) fatal("boot: callback needs an aligned entry stack");
    LiftCpu cpu{};
    static_assert(sizeof cpu.x == sizeof registers.xmm && sizeof cpu.g == sizeof registers.gpr);
    std::memcpy(cpu.x, registers.xmm.data(), sizeof cpu.x);
    std::memcpy(cpu.g, registers.gpr.data(), sizeof cpu.g);
    cpu.g[4] = rsp;
    const auto target=liftCode(routine);
    if(!dispatchExternal(cpu,target,true))f10460e0::liftDispatch(cpu,0,target);
    std::memcpy(registers.xmm.data(), cpu.x, sizeof cpu.x);
    std::memcpy(registers.gpr.data(), cpu.g, sizeof cpu.g);
}

void runContinuation(uint64_t routine, CallbackRegisters& registers) {
    const auto rsp=registers.gpr[4];
    if(routine!=G(0x1a6db12)||!rsp||(rsp&15))
        throw std::invalid_argument("boot: continuation requires native1a6db12 outer frame");
    LiftCpu cpu{};
    std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
    std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
    f10460e0::liftDispatch(cpu,0,0x1a6db12);
    std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
    std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
}

void runImportCallback(uint64_t rsp, uint64_t slotRva, CallbackRegisters& registers) {
    if (!rsp || (rsp & 15) != 8) fatal("boot: import callback needs an aligned entry stack");
    LiftCpu cpu{};
    std::memcpy(cpu.x, registers.xmm.data(), sizeof cpu.x);
    std::memcpy(cpu.g, registers.gpr.data(), sizeof cpu.g);
    cpu.g[4] = rsp;
    f10460e0::liftedImport(cpu, slotRva);
    std::memcpy(registers.xmm.data(), cpu.x, sizeof cpu.x);
    std::memcpy(registers.gpr.data(), cpu.g, sizeof cpu.g);
}

void runExportCallback(uint64_t rsp,uint64_t target,CallbackRegisters& registers) {
    if(!rsp||(rsp&15)!=8)throw std::invalid_argument("boot: export callback needs an aligned entry stack");
    host::hostCheckProcessQueryTarget(target);
    registers.gpr[4]=rsp;
    uint64_t returnLength;std::memcpy(&returnLength,reinterpret_cast<const void*>(rsp+0x28),8);
    registers.gpr[0]=host::hostNtQueryInformationProcess(registers.gpr[1],registers.gpr[2],
        registers.gpr[8],registers.gpr[9],returnLength);
}

uint64_t runCallback(uint64_t rsp, uint64_t routine, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9,
                     std::array<uint32_t, 3> xmm) {
    CallbackRegisters registers{};
    registers.gpr[1] = rcx; registers.gpr[2] = rdx;
    registers.gpr[8] = r8; registers.gpr[9] = r9;
    for (unsigned i = 0; i < xmm.size(); ++i) registers.xmm[i][0] = xmm[i];
    runCallback(rsp, routine, registers);
    return registers.gpr[0];
}

uint32_t addFixedObject(uint64_t simulator, uint64_t inst) {
    return f10460e0::liftedAddFixedObject(gGameLoopRsp, reinterpret_cast<const void*>(simulator),
                                          reinterpret_cast<const void*>(inst));
}

}  // namespace tse::boot
