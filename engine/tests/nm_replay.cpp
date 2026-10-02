// The Euphoria translations (tse::euphoria, src/euphoria) against GTA on a held call (held_step.h): the activation
// 0x2114060, the pre-step 0x2116e00, the step 0x2116fd0 and the message post 0x2112c50.
// engine/tools/gta_nm_session.py holds euphoria.spec's nm_activate in the drop, then nm_post, nm_prestep, nm_step and
// the simulator step between them (sim_step_call.h) while the agent is active, each with its return; the replay's
// entry is the held call's hook (the last entry record of the five in the directory's recording).
// timeGetTime (the agent's random seed on its first activation, 0x2120eeb) reads the game's values (euphoria.spec
// nm_time). RAGE tasks (dynamicBalancer's NmRsCBU_DBMBalanceSolve) run when they are queued, on the calling thread: the
// enqueue 0x141f70(task +0x150) runs the worker's 0x141e20 instead, so the call's own waits 0x142280 and 0x142360 find
// them done; the words the game's worker writes in the task slots are left out of the game diff. The CRT's
// WakeAllConditionVariable (thread-safe static init, injuredOnGround's first step) wakes nobody, the replay runs one thread.
//   tse_nm_replay <dir> [--missing out] [--trace out] [--poison seed]
#include "sim_step_call.h"
#include "../src/euphoria/nm.h"

uint32_t liftTimeGetTime() { return held::timeRead(); }

namespace {

constexpr uint64_t kTimeGetTimeSlot = 0x5121f0c, kTaskEnqueue = 0x141f70, kTaskRun = 0x141e20,
                   kTaskRing = 0x2e6f6f0;
// .data pointer the CRT resolves at startup; _Init_thread_notify 0x241a6e8 calls it
constexpr uint64_t kWakeAllConditionVariable = 0x2e97510;
MSABI uint32_t timeFromGame() { return held::timeRead(); }
MSABI void wakeNobody(void*) {}
// only a call that reads the pointer has its page
void placed() {
    const uint64_t a = gd::g_exe.base + kWakeAllConditionVariable;
    if (held::inPre(a)) *(uint64_t*)a = (uint64_t)&wakeNobody;
}

MSABI void taskNow(uint64_t node) {
    const uint64_t task = *(uint64_t*)(node + 8);
    std::printf("task %#lx run inline\n", (unsigned long)(*(uint64_t*)(task + 8) - gd::g_exe.base));
    ((MSABI uint8_t(*)(uint64_t))(gd::g_exe.base + kTaskRun))(node);
}

void jumpTo(uint64_t rva, const void* to) {
    uint8_t* p = (uint8_t*)(gd::g_exe.base + rva);
    mprotect((void*)((uint64_t)p & ~0xfffull), 0x2000, PROT_READ | PROT_WRITE | PROT_EXEC);
    p[0] = 0x48, p[1] = 0xb8;  // mov rax, imm64
    std::memcpy(p + 2, &to, 8);
    p[10] = 0xff, p[11] = 0xe0;  // jmp rax
}

float dtOf(const ts::Regs& r) {
    float dt;
    std::memcpy(&dt, r.xmm[1], 4);
    return dt;
}

void setup(const ts::Regs& r) {
    useTls(held::g_tlsBlock);
    *(uint64_t*)(gd::g_exe.base + kTimeGetTimeSlot) = (uint64_t)&timeFromGame;
    jumpTo(kTaskEnqueue, (const void*)&taskNow);
    std::printf("rcx %#lx rdx %#lx r8 %#lx r9 %#lx dt %g\n", (unsigned long)r.rcx, (unsigned long)r.rdx,
                (unsigned long)r.r8, (unsigned long)r.r9, dtOf(r));
}

// The activation's ragdoll body ([[inst +0x68] +0x190], ragdoll.md): the w lanes of its links' and joints' rows.
held::Residue activationResidue(const std::function<uint64_t(uint64_t)>& q, const ts::Regs& r) {
    return bodyResidue(q, q(q(r.rcx + 0x68) + 0x190));
}

// The step's entries in the pool [img+0x4f46398] (0x5a of 0x60 bytes from +0x10, allocated by 0x1083640 from
// 0x2172236): the w lanes of the vectors +0x10 and +0x20 (+0x1c, +0x2c; 0x10837cd), copied from stack vectors whose
// w lane no one wrote; in the game they hold the stack bytes the lock imports left (0x00006fff). The 32 points of the support polygon
// [img+0x4f58c50] (dynamicBalancer's task, 0x218f7a2): their w lane (+0xc) is copied from stack points whose w lane no
// one wrote (0x218f912); in the game the task runs on a worker's stack. Each active character's five lists
// [char +0x2160..] (entries of 0x28 bytes from +0x10, count +0x370; object +0x18, its size +0x20): the 0xd0-byte
// objects 0x21aded0 adds (0x21af94b): the w lane of +0x20, copied from a stack vector (0x21afa55), and +0xac, from a
// stack word 0x21aded0 does not always write (0x21af88e); the entries of the 0xc0-byte objects 0x21a02f0 adds
// (0x21a1021, copied from a stack entry): +0x14 and the last two bytes of +0x24, which it never writes there. An active dynamicBalancer's (behaviour 1 of the block [char +0x2648],
// active list +0x108, count +0x210) solve output [beh +0xef8 +8] (0x21b5680 r8): the w lane of +0x40, copied from a stack vector (0x21b7905).
held::Residue stepResidue(const std::function<uint64_t(uint64_t)>& q, const ts::Regs& r) {
    const uint64_t pool = q(held::g_live + 0x4f46398);
    held::Residue words;
    for (uint64_t i = 0; i < 0x5a; i++) {
        words.push_back({pool + 0x1c + 0x60 * i, "pool entry w lane, 0x2172236 stack"});
        words.push_back({pool + 0x2c + 0x60 * i, "pool entry w lane, 0x2172236 stack"});
    }
    for (uint64_t i = 0; i < 32; i++) words.push_back({held::g_live + 0x4f58c5c + 0x10 * i, "polygon w lane, 0x218f912 stack"});
    for (uint64_t c = 0; c < (uint32_t)q(r.rcx + 0x1b8); c++) {
        const uint64_t character = q(r.rcx + 0xb8 + 8 * c);
        for (uint64_t l = 0; l < 5; l++) {
            const uint64_t list = q(character + 0x2160 + 8 * l);
            for (uint64_t i = 0; i < (uint32_t)q(list + 0x370); i++) {
                const uint64_t entry = list + 0x10 + 0x28 * i;
                if ((uint32_t)q(entry + 0x20) == 0xd0) {
                    words.push_back({q(entry + 0x18) + 0x2c, "probe w lane, 0x21afa55 stack"});
                    words.push_back({q(entry + 0x18) + 0xac, "probe +0xac, 0x21af88e stack"});
                }
                if ((uint32_t)q(entry + 0x20) == 0xc0) {
                    words.push_back({entry + 0x14, "list entry +0x14, 0x21a1021 stack"});
                    words.push_back({entry + 0x24, "list entry +0x26, 0x21a1021 stack"});
                }
            }
        }
        const uint64_t block = q(character + 0x2648), balancer = q(block + 8 + 8 * 1);
        for (uint64_t i = 0; i < (uint32_t)q(block + 0x210); i++)
            if (q(block + 0x108 + 8 * i) == balancer)
                words.push_back({q(balancer + 0xef8 + 8) + 0x4c, "balance solve output w lane, 0x21b7905 stack"});
    }
    return words;
}

// The RAGE task slots (0x1f0 bytes; the free ring 0x2e6f6f0 lists all 0x200 at +0x808): the game's worker sets the
// queue node's link +0x150 when it takes the task and the task's copy of it +0x80 (0x141e20); run inline, both stay 0.
// The ring itself (head, sequence words +8, slots +0x808; 0x1808 bytes): the game's other threads take and free tasks
// while the call runs thawed.
bool taskWorkerWord(uint64_t a) {
    const uint64_t ring = gd::g_exe.base + kTaskRing;
    if (a >= ring && a < ring + 0x1808) return true;
    static const std::set<uint64_t> slots = [] {
        std::set<uint64_t> s;
        for (uint64_t i = 0; i < 0x200; i++)
            s.insert((uint64_t)held::mapped(*(uint64_t*)(gd::g_exe.base + kTaskRing + 0x808 + 8 * i)));
        return s;
    }();
    auto it = slots.upper_bound(a);
    if (it == slots.begin()) return false;
    const uint64_t o = a - *--it;
    return (o >= 0x80 && o < 0x88) || (o >= 0x150 && o < 0x158);
}

}  // namespace

int main(int argc, char** argv) {
    const held::Call calls[] = {
        {"nm_activate", {}, setup, 0x2114060,
         [](const ts::Regs& r) { tse::euphoria::nmActivate(r.rsp, r.rcx, r.rdx, r.r8, r.r9); }, placed, nullptr,
         activationResidue, {}, nullptr, false, true, "nm_time"},
        {"nm_prestep", {}, setup, 0x2116e00,
         [](const ts::Regs& r) { tse::euphoria::nmPreStep(r.rsp, r.rcx, dtOf(r)); }, placed},
        {"nm_step", {}, setup, 0x2116fd0, [](const ts::Regs& r) { tse::euphoria::nmStep(r.rsp, r.rcx, dtOf(r)); },
         placed, nullptr, stepResidue, taskWorkerWord},
        {"nm_post", {}, setup, 0x2112c50,
         [](const ts::Regs& r) { tse::euphoria::nmPost(r.rsp, r.rcx, r.rdx, r.r8); }, placed},
        sim_step::call(),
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
        std::fprintf(stderr, "%s: no held Euphoria or simulator call\n", argv[1]);
        return 2;
    }
    return held::heldStepMain(argc, argv, *held);
}
