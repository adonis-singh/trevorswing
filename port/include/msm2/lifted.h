// Spider-Man2.exe's own code, translated whole by engine/tools/lift.py (port/lifted/program.sh): the program from its PE
// entry point, run on the module image the host maps (base relocations applied), with the host as its platform.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "tse/simd.h"
#include "../../../engine/src/core/lifted/crt.h"

namespace msm2::lifted {
namespace code {
#include "../../../engine/src/core/lifted/runtime.h"
}  // namespace code
using Cpu = code::LiftCpu;

// What the translated code reaches outside the module. Called on the thread that runs the code.
struct Platform {
    virtual ~Platform() = default;
    // A call through import slot `slot` (rva in the import address table): the import's arguments in rcx, rdx, r8, r9
    // (xmm0..3) and at entryRsp + 0x28...; its results into rax (xmm0). entryRsp is the import's entry stack (the
    // return address slot).
    virtual void Import(Cpu&, uint32_t slot, uint64_t entryRsp) = 0;
    // A module function SetHook marked was called (its arguments as for Import).
    virtual void Hook(Cpu&, uint32_t rva, uint64_t entryRsp) = 0;
    // gs: the calling thread's TEB.
    virtual uint8_t* Teb() = 0;
    // An indirect call to an address outside the module (a platform object's method, e.g. D3D12/DXGI COM): run it
    // and return true, or false when the address is nothing the platform knows (the caller then stops).
    virtual bool Foreign(Cpu&, uint64_t site, uint64_t address) = 0;
    // The processor's answers, as the original executes them.
    virtual void Cpuid(uint64_t* g) = 0;
    virtual uint64_t Rdtsc() = 0;
    [[noreturn]] virtual void BadTarget(uint64_t site, uint64_t address) = 0;
};
// A translated module: a shared library built on request (port/lifted: msm2lifted, msvcp140lifted), opened at run
// time; construction fails when it is missing.
class Library {
public:
    explicit Library(const std::string& path);
    // The module is mapped at imageBase; the platform serves every thread that runs its translated code.
    void Bind(Platform&, uint64_t imageBase);
    // Runs the module function at `rva` on the register file (rsp = c.g[4] is its entry stack: the return address
    // slot).
    void Call(Cpu&, uint32_t rva);
    // Calls of the module function at `rva` become the platform's Hook (lift.py --hook-bits).
    void SetHook(uint32_t rva);
private:
    void (*bind_)(Platform*, uint64_t);
    void (*call_)(Cpu*, uint32_t);
    void (*hook_)(uint32_t);
};
// Spider-Man2.exe's translation: $TSE_MSM2_LIFTED, else the build's.
Library& Program();
}  // namespace msm2::lifted
