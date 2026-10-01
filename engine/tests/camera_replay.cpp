// The gameplay director's update 0x1b01c0 (camBaseDirector's update on camGameplayDirector, docs/re-gta/camera.md)
// against GTA on a held call (held_step.h): engine/tools/gta_camera_session.py holds camera.spec cam_director at its
// entry and at its return.
//   tse_camera_replay <dir> [--missing out] [--trace out]
#include <sys/mman.h>

#include "held_step.h"

namespace {

typedef MSABI void (*DirectorUpdate)(uint64_t, uint64_t);

// [img+0x3e0c630]: an object of another module; 0x701cb0 asks its vf2 (which forwards to vf2 of the object at +8,
// in a third module) and returns true when it is, else what the input flags 0x12f3b0 reads give. In the replay vf2
// returns 0x701cb0's result on the held thread (camera.spec cam_input_query in <dir>_input, recorded just before
// the capture): 0 means vf2 was false, 1 is 0x701cb0's result either way.
constexpr uint64_t kExternal = 0x3e0c630;

// The qword at a live address from pre.bin; false while a capture round has not fetched its page yet.
bool livePointer(const std::vector<held::Page>& pre, uint64_t live, uint64_t& v) {
    for (const held::Page& p : pre)
        if (p.live == (live & ~0xfffull) && !p.unreadable) {
            std::memcpy(&v, p.data + (live & 0xfff), 8);
            return true;
        }
    return false;
}

uint8_t heldAnswer(const std::string& dir) {
    const auto rec = ts::Recording::load(dir, {"cam_director"});
    const uint32_t tid = rec.calls("cam_director").back().pre->tid;
    const auto input = ts::Recording::load(dir + "_input", {"cam_input_query"});
    int answer = -1;
    for (const ts::Call& c : input.calls("cam_input_query")) {
        if (c.pre->tid != tid) continue;
        const int al = (uint8_t)c.post_regs().rax;
        if (answer >= 0 && al != answer) {
            std::fprintf(stderr, "cam_input_query answers %d and %d on the held thread\n", answer, al);
            std::exit(2);
        }
        answer = al;
    }
    if (answer < 0) {
        std::fprintf(stderr, "%s_input: no cam_input_query call on the held thread\n", dir.c_str());
        std::exit(2);
    }
    return (uint8_t)answer;
}

uint64_t g_externalVf2;
uint8_t g_answer;

}  // namespace

int main(int argc, char** argv) {
    held::Call update{"cam_director",
                      {},
                      [&](const ts::Regs& r) {
                          const auto pre = held::loadPages(std::string(argv[1]) + "/pre.bin");
                          g_answer = heldAnswer(argv[1]);
                          uint64_t object, vtable, code;
                          if (!livePointer(pre, held::g_live + kExternal, object) ||
                              !livePointer(pre, object, vtable) || !livePointer(pre, vtable + 0x10, g_externalVf2) ||
                              !livePointer(pre, g_externalVf2, code))
                              g_externalVf2 = 0;
                          std::printf("director %#lx frame out %#lx, external vf2 %#lx answers %u\n",
                                      (unsigned long)r.rcx, (unsigned long)r.rdx, (unsigned long)g_externalVf2,
                                      g_answer);
                      },
                      [](const ts::Regs& r) { ((DirectorUpdate)(gd::g_exe.base + 0x1b01c0))(r.rcx, r.rdx); },
                      {},
                      [] {
                          if (!g_externalVf2) return;
                          uint8_t* code = held::mapped(g_externalVf2);
                          mprotect((void*)((uint64_t)code & ~0xfffull), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC);
                          const uint8_t movAlRet[] = {0xb0, g_answer, 0xc3};  // mov al, answer; ret
                          std::memcpy(code, movAlRet, sizeof movAlRet);
                      }};
    return held::heldStepMain(argc, argv, update);
}
