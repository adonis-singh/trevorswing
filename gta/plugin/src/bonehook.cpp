#include "bonehook.h"

#include <windows.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <stdexcept>

#include "MinHook.h"
#include "tse/simd.h"

namespace bonehook {

namespace {

// GTA5_Enhanced 1.0.1158.13 0x22dd7c0(state, finish record): the motion tree's finish, called only by the finish job
// 0x22ddfc0 that runs after the compose job 0x22ddad0's commands (docs/log/anim-blend.md "crmt nodes", 0x22ddd10).
// state = tree +0x1e0: +0x60 the skeleton's matrices (its locals, then its objects), +0x80 the parent of each bone
// (u16), u16 +0xe6 the bone count, u8 +0xf1 set when the compose ends with the skeleton write 0x22d6c00 (the player's
// trees of phases 0 and 2 have it, phase 1 not: memory dumps veh-drive-19 and vehicle-player-inputs-1004).
constexpr uintptr_t kFinish = 0x22dd7c0;
using FinishFn = void (*)(uint8_t* state, void* record);

FinishFn g_original = nullptr;
void* g_target = nullptr;
std::unique_ptr<msm2host::BoneOverride> g_rig;
std::atomic<const uint8_t*> g_locals{nullptr};
std::mutex g_lock;  // g_targets
msm2host::BoneTargets g_targets;
std::atomic<int> g_inside{0};
Last g_last;  // guarded by g_lock

// The ped's crSkeleton: CPed +0x50 its dynamic entity component, +0x30 the crCreature, +0x20 the skeleton (+0x10 its
// locals, +0x18 its objects = locals + 0x40 * bones, u32 +0x20 bones; the anim director is the component's +0x40).
// Read in the memory dumps above (data/scratch/claude-bones/chain.py, skel.py).
const uint8_t* skeletonLocals(const uint8_t* ped) {
    auto at = [](const uint8_t* p, int off) { return p ? *reinterpret_cast<const uint8_t* const*>(p + off) : nullptr; };
    return at(at(at(at(ped, 0x50), 0x30), 0x20), 0x10);
}

void finish(uint8_t* state, void* record) {
    g_inside.fetch_add(1);
    g_original(state, record);
    const uint8_t* mats = *reinterpret_cast<uint8_t* const*>(state + 0x60);
    if (state[0xf1] && mats && mats == g_locals.load()) {
        msm2host::BoneTargets t;
        {
            std::lock_guard<std::mutex> l(g_lock);
            t = g_targets;
        }
        if (t.mask) {
            const int n = *reinterpret_cast<const uint16_t*>(state + 0xe6);
            uint8_t* locals = *reinterpret_cast<uint8_t**>(state + 0x60);
            // The port's solver runs as MSM2 does, with FTZ | DAZ (msm2host/mxcsr.h).
            const unsigned csr = simd::getcsr();
            simd::setcsr(csr | 0x8040);
            msm2host::BoneDiag d;
            g_rig->apply(t, locals, locals + 64 * n, *reinterpret_cast<const uint16_t* const*>(state + 0x80), n, &d);
            simd::setcsr(csr);
            std::lock_guard<std::mutex> l(g_lock);
            g_last = {g_last.applied + 1, t, d};
        }
    }
    g_inside.fetch_sub(1);
}

void check(MH_STATUS s, const char* what) {
    if (s != MH_OK) throw std::runtime_error(std::string("bone hook: ") + what + " " + MH_StatusToString(s));
}

}  // namespace

void install(const std::string& tsik) {
    g_rig = std::make_unique<msm2host::BoneOverride>(tsik);
    g_target = reinterpret_cast<uint8_t*>(GetModuleHandleA(nullptr)) + kFinish;
    check(MH_Initialize(), "MH_Initialize");
    check(MH_CreateHook(g_target, reinterpret_cast<void*>(&finish), reinterpret_cast<void**>(&g_original)),
          "MH_CreateHook 0x22dd7c0");
    check(MH_EnableHook(g_target), "MH_EnableHook 0x22dd7c0");
}

void uninstall() {
    check(MH_DisableHook(g_target), "MH_DisableHook");
    while (g_inside.load()) Sleep(0);
    check(MH_Uninitialize(), "MH_Uninitialize");
    g_locals = nullptr;
}

void publish(const uint8_t* ped, const msm2host::BoneTargets& t) {
    {
        std::lock_guard<std::mutex> l(g_lock);
        g_targets = t;
    }
    g_locals = skeletonLocals(ped);
}

Last last() {
    std::lock_guard<std::mutex> l(g_lock);
    return g_last;
}

}  // namespace bonehook
