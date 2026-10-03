// Native 156fe0/15c260/15c200 run unchanged on generated live trees. Only leaf system callbacks are observed.
// Compare callback order, RCX, native stack depth/return slot, and every tree byte, including callback mutations.
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "../../tests/math/pe.h"
#include "tse/frame.h"

extern "C" {
uint64_t frameNativeTarget = 0, frameNativeRootRsp = 0;
void __attribute__((ms_abi)) frameNativeRoot(void*, uint32_t);
void __attribute__((ms_abi)) frameNativeLeaf(void*);
void __attribute__((ms_abi)) frameNativeCustom(void*);
void __attribute__((ms_abi)) frameNativeBody(void*, uint64_t);
}
asm(".text\n"
    "frameNativeRoot:\n mov %rsp,frameNativeRootRsp(%rip)\n jmp *frameNativeTarget(%rip)\n"
    "frameNativeLeaf:\n mov %rsp,%rdx\n jmp frameNativeBody\n"
    "frameNativeCustom:\n mov %rsp,%rdx\n jmp frameNativeBody\n");

namespace {
uint64_t imageBase;
struct Node {
    uint64_t vtable, unused;
    uint32_t name, flags;
    uint64_t next, payload;
};
static_assert(sizeof(Node) == 0x28 && offsetof(Node, next) == 0x18 && offsetof(Node, payload) == 0x20);
struct Mode { uint32_t type, unused; uint64_t first, next; };
struct Event {
    uint64_t target, node, depth, returnRva;
    uint32_t name;
    bool operator==(const Event&) const = default;
};
struct Context {
    std::vector<Event> events;
    uint64_t rootRsp;
    unsigned mutations;
};
Context* active;

uint64_t read64(uint64_t address) {
    uint64_t value; std::memcpy(&value, reinterpret_cast<void*>(address), 8); return value;
}
void observe(void* context, uint64_t target, uint64_t rsp, uint64_t address) {
    auto& c = *static_cast<Context*>(context);
    auto& node = *reinterpret_cast<Node*>(address);
    c.events.push_back({target, address, c.rootRsp - rsp, read64(rsp) - imageBase, node.name});
    ++node.name;
    if (c.mutations && node.next && (node.flags & 1)) {
        // Read-after-call traversal must follow this changed link rather than a prefetched sibling.
        node.next = reinterpret_cast<Node*>(node.next)->next;
    }
    if (c.mutations && node.next && (node.flags & 2)) reinterpret_cast<Node*>(node.next)->name ^= 0xfedcba98;
}
}

extern "C" void __attribute__((ms_abi)) frameNativeBody(void* pointer, uint64_t rsp) {
    auto& node = *static_cast<Node*>(pointer);
    const auto vf = read64(node.vtable + 8);
    const auto target = vf == imageBase + 0x15c200 ? node.payload : vf;
    active->rootRsp = frameNativeRootRsp;
    observe(active, target, rsp, reinterpret_cast<uint64_t>(pointer));
}
uint64_t G(uint64_t rva) { return imageBase + rva; }
uint64_t liftCode(uint64_t address) { return address - imageBase; }

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const auto image = pe::map(argv[1]); imageBase = image.base;
    frameNativeTarget = image.va(0x156fe0);
    const uint64_t customVtable[] = {0, reinterpret_cast<uint64_t>(&frameNativeCustom)};
    std::mt19937_64 rng(0x156fe015c260ull);
    alignas(16) std::array<uint8_t, 0x10000> stack{};
    const uint64_t rsp = reinterpret_cast<uint64_t>(stack.data() + stack.size() - 0x108);
    uint64_t checks = 0, bad = 0, callbacks = 0, missing = 0, empty = 0;
    for (unsigned trial = 0; trial < 100000; ++trial) {
        std::array<Node, 96> nodes{};
        std::array<uint64_t, 97> heads{}, tails{};
        std::vector<unsigned> groups{96};  // 96 is the top-level list, not a native node.
        const unsigned count = rng() % nodes.size();
        for (unsigned i = 0; i < count; ++i) {
            auto& node = nodes[i];
            const unsigned parent = groups[rng() % groups.size()];
            const auto address = reinterpret_cast<uint64_t>(&node);
            if (tails[parent]) reinterpret_cast<Node*>(tails[parent])->next = address;
            else heads[parent] = address;
            tails[parent] = address;
            node.name = uint32_t(rng()); node.flags = uint32_t(rng()); node.unused = rng();
            const auto kind = rng() % 4;
            if (kind == 0) { node.vtable = image.va(0x248fce0); groups.push_back(i); }
            else if (kind == 1) node.vtable = reinterpret_cast<uint64_t>(customVtable);
            else { node.vtable = image.va(0x248fcc0); node.payload = reinterpret_cast<uint64_t>(&frameNativeLeaf); }
        }
        for (auto group : groups) if (group != 96) nodes[group].payload = heads[group];
        std::array<Mode, 8> modes{};
        for (unsigned i = 0; i < modes.size(); ++i) {
            // Duplicate modes, missing modes, a matching empty first mode, and high-bit mode values.
            modes[i].type = uint32_t(rng() % 4) | ((trial & 8) ? 0x80000000u : 0);
            modes[i].unused = uint32_t(rng());
            modes[i].first = rng() % 4 ? heads[96] : 0;
            modes[i].next = i + 1 < modes.size() ? reinterpret_cast<uint64_t>(&modes[i + 1]) : 0;
        }
        std::array<uint8_t, 0x148> skeleton{};
        const uint64_t modeHead = trial % 11 ? reinterpret_cast<uint64_t>(modes.data()) : 0;
        std::memcpy(skeleton.data() + 0x140, &modeHead, 8);
        const uint32_t mode = uint32_t(rng() % 5) | ((trial & 8) ? 0x80000000u : 0);
        auto selected = modeHead;
        while (selected && reinterpret_cast<Mode*>(selected)->type != mode) selected = reinterpret_cast<Mode*>(selected)->next;
        if (!selected) ++missing;
        else if (!reinterpret_cast<Mode*>(selected)->first) ++empty;
        const auto before = nodes;
        Context native{{}, 0, trial & 1}; active = &native;
        frameNativeRoot(skeleton.data(), mode);
        const auto nativeAfter = nodes;
        nodes = before;
        Context port{{}, rsp, trial & 1};
        tse::traffic::UpdateFrame(rsp, reinterpret_cast<uint64_t>(skeleton.data()), mode, observe, &port);
        callbacks += native.events.size();
        const bool order = native.events == port.events;
        const bool state = std::memcmp(nodes.data(), nativeAfter.data(), sizeof nodes) == 0;
        checks += 2;
        if ((!order || !state) && bad++ < 10)
            std::printf("trial %u order=%d state=%d native=%zu port=%zu\n", trial, order, state,
                        native.events.size(), port.events.size());
    }
    std::printf("frame oracle 100000 trees/%llu callbacks/%llu checks/%llu mismatches; missing%llu empty%llu: %s\n",
        (unsigned long long)callbacks, (unsigned long long)checks, (unsigned long long)bad,
        (unsigned long long)missing, (unsigned long long)empty, bad ? "FAIL" : "PASS");
    return bad ? 1 : 0;
}
