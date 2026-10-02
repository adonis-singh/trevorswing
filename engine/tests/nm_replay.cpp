// The Euphoria translations (tse::euphoria, src/euphoria) against GTA on a held call (held_step.h): the activation
// 0x2114060, the pre-step 0x2116e00, the step 0x2116fd0 and the message post 0x2112c50.
// engine/tools/gta_nm_session.py holds euphoria.spec's nm_activate in the drop, then nm_post, nm_prestep and nm_step
// while the agent is active, each with its return; the replay's entry is the held call's hook (the last entry record
// of the four in the directory's recording).
// timeGetTime (the agent's random seed on its first activation, 0x2120eeb) reads the game's values (euphoria.spec
// nm_time).
//   tse_nm_replay <dir> [--missing out] [--trace out] [--poison seed]
#include "held_step.h"
#include "../src/core/lifted/teb.h"
#include "../src/euphoria/nm.h"

uint32_t liftTimeGetTime() { return held::timeRead(); }

namespace {

constexpr uint64_t kTimeGetTimeSlot = 0x5121f0c;
MSABI uint32_t timeFromGame() { return held::timeRead(); }

float dtOf(const ts::Regs& r) {
    float dt;
    std::memcpy(&dt, r.xmm[1], 4);
    return dt;
}

void setup(const ts::Regs& r) {
    useTls(held::g_tlsBlock);
    *(uint64_t*)(gd::g_exe.base + kTimeGetTimeSlot) = (uint64_t)&timeFromGame;
    std::printf("rcx %#lx rdx %#lx r8 %#lx r9 %#lx dt %g\n", (unsigned long)r.rcx, (unsigned long)r.rdx,
                (unsigned long)r.r8, (unsigned long)r.r9, dtOf(r));
}

// The activation's joint 18 of the ragdoll's articulated body ([[inst +0x68] +0x190] +0xc8 + 8*18, ragdoll.md): the w
// lanes of its rows +0x150, +0x160 that 0x1ca5850 copies from its stack array, and of +0x250..+0x270, +0x3f0, +0x400
// that 0x1cb46f0 computes from those. In the game they hold other stack bytes (7fffffff, 00006fff).
held::Residue activationResidue(const std::function<uint64_t(uint64_t)>& q, const ts::Regs& r) {
    const uint64_t joint = q(q(q(r.rcx + 0x68) + 0x190) + 0xc8 + 8 * 18);
    return {{joint + 0x15c, "joint 18 +0x15c, 0x1ca5850 stack array"},
            {joint + 0x16c, "joint 18 +0x16c, 0x1ca5850 stack array"},
            {joint + 0x25c, "joint 18 +0x25c, 0x1cb46f0 from +0x150"},
            {joint + 0x26c, "joint 18 +0x26c, 0x1cb46f0 from +0x150"},
            {joint + 0x27c, "joint 18 +0x27c, 0x1cb46f0 from +0x150"},
            {joint + 0x3fc, "joint 18 +0x3fc, 0x1cb46f0 +0x150 copy"},
            {joint + 0x40c, "joint 18 +0x40c, 0x1cb46f0 +0x160 copy"}};
}

// The step's entries in the pool [img+0x4f46398] (0x5a of 0x60 bytes from +0x10, allocated by 0x1083640 from
// 0x2172236): the w lane of the first vector (+0x1c), copied from a stack vector whose w lane no one wrote; in the
// game it holds the stack bytes the lock imports left (0x00006fff).
held::Residue stepResidue(const std::function<uint64_t(uint64_t)>& q, const ts::Regs&) {
    const uint64_t pool = q(held::g_live + 0x4f46398);
    held::Residue words;
    for (uint64_t i = 0; i < 0x5a; i++) words.push_back({pool + 0x1c + 0x60 * i, "pool entry w lane, 0x2172236 stack"});
    return words;
}

}  // namespace

int main(int argc, char** argv) {
    const held::Call calls[] = {
        {"nm_activate", {}, setup, 0x2114060,
         [](const ts::Regs& r) { tse::euphoria::nmActivate(r.rsp, r.rcx, r.rdx, r.r8, r.r9); }, {}, nullptr,
         activationResidue, {}, nullptr, false, true, "nm_time"},
        {"nm_prestep", {}, setup, 0x2116e00,
         [](const ts::Regs& r) { tse::euphoria::nmPreStep(r.rsp, r.rcx, dtOf(r)); }},
        {"nm_step", {}, setup, 0x2116fd0, [](const ts::Regs& r) { tse::euphoria::nmStep(r.rsp, r.rcx, dtOf(r)); }, {},
         nullptr, stepResidue},
        {"nm_post", {}, setup, 0x2112c50,
         [](const ts::Regs& r) { tse::euphoria::nmPost(r.rsp, r.rcx, r.rdx, r.r8); }},
    };
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <dir> [--missing out] [--trace out] [--poison seed]\n", argv[0]);
        return 2;
    }
    const auto rec = ts::Recording::load(argv[1]);
    const held::Call* held = nullptr;
    for (const auto& cr : rec.records)
        for (const held::Call& c : calls)
            if (cr.phase == 0 && rec.hook_by_name(c.hook) && cr.hook == rec.hook_by_name(c.hook)->id) held = &c;
    if (!held) {
        std::fprintf(stderr, "%s: no held Euphoria call\n", argv[1]);
        return 2;
    }
    return held::heldStepMain(argc, argv, *held);
}
