#include "tse/frame.h"
#include "../core/lifted/runtime.h"

namespace tse::traffic {
namespace {

void updateNode(uint64_t rsp, uint64_t node, FrameCall call, void* context) {
    const uint64_t target = rd<uint64_t>(rd<uint64_t>(node) + 8);
    switch (liftCode(target)) {
    case 0x15c260:
        // push rsi; sub rsp,0x20; call [vtable+8]. Next is read AFTER the callback (0x15c279).
        for (uint64_t child = rd<uint64_t>(node + 0x20); child; child = rd<uint64_t>(child + 0x18)) {
            wr<uint64_t>(rsp - 0x30, G(0x15c279));
            updateNode(rsp - 0x30, child, call, context);
        }
        break;
    case 0x15c200:
        // jmp [rcx+0x20]: no extra stack frame and RCX remains the element.
        call(context, rd<uint64_t>(node + 0x20), rsp, node);
        break;
    default:
        call(context, target, rsp, node);
        break;
    }
}

}  // namespace

void UpdateFrame(uint64_t rsp, uint64_t skeleton, uint32_t mode, FrameCall call, void* context) {
    // 0x156fe0: compare DWORD mode, follow +0x10, stop at the FIRST exact match.
    uint64_t entry = rd<uint64_t>(skeleton + 0x140);
    while (entry && rd<uint32_t>(entry) != mode) entry = rd<uint64_t>(entry + 0x10);
    if (!entry) return;
    for (uint64_t node = rd<uint64_t>(entry + 8); node; node = rd<uint64_t>(node + 0x18)) {
        wr<uint64_t>(rsp - 0x30, G(0x157029));
        updateNode(rsp - 0x30, node, call, context);
    }
}

}  // namespace tse::traffic
