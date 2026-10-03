// The gameplay director's update 0x1b01c0 (camBaseDirector's update on camGameplayDirector, docs/re-gta/camera.md)
// against GTA on a held call (held_step.h): engine/tools/gta_camera_session.py holds camera.spec cam_director at its
// entry and at its return.
//   tse_camera_replay <dir> [--missing out] [--trace out]
#include "held_step.h"

namespace {

// [img+0x3e0c630]: an object of another module; 0x701cb0 asks its vf2 (which forwards to vf2 of the object at +8,
// in a third module) and returns true when it is, else what the input flags 0x12f3b0 reads give. In the replay vf2
// returns 0x701cb0's result on the held thread (camera.spec cam_input_query in <dir>_input, recorded just before
// the capture): 0 means vf2 was false, 1 is 0x701cb0's result either way.
constexpr uint64_t kExternal = 0x3e0c630;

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

uint8_t g_answer;
MSABI uint8_t externalAnswer(void*) { return g_answer; }

// Capture starts with no pages. Resolve this chain again after each fetch, including heap pages, before the
// original reaches vf2. Patch the vtable slot rather than executing or modifying another module's code.
void placeExternalAnswer() {
    uint64_t slot = held::g_exe.base + kExternal;
    if (!held::inPre(slot)) return;
    const uint64_t object = *(const uint64_t*)slot;
    if (!object || !held::inPre(object)) return;
    const uint64_t vtable = *(const uint64_t*)object;
    if (!vtable || !held::inPre(vtable + 0x10)) return;
    *(uint64_t*)(vtable + 0x10) = (uint64_t)&externalAnswer;
}

}  // namespace

int main(int argc, char** argv) {
    held::Call update{"cam_director",
                      {},
                      [&](const ts::Regs& r) {
                          g_answer = heldAnswer(argv[1]);
                          std::printf("director %#lx frame out %#lx, external vf2 answers %u\n",
                                      (unsigned long)r.rcx, (unsigned long)r.rdx, g_answer);
                      },
                      0x1b01c0,
                      {},
                      placeExternalAnswer};
    return held::heldStepMain(argc, argv, update);
}
