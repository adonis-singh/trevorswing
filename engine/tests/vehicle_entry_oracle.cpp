// Native164b4b0 construction with actual33f90 reference registration and1e700f0 pool allocation.
// The controlled pool uses native layouts; the game constructor and all its callees remain unmodified.
#include "tse/vehicle_tasks.h"
#include "tse/traffic_boot.h"
#include "../../tests/math/pe.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

template<class T> void put(void* destination, T value) { std::memcpy(destination, &value, sizeof value); }

struct ReferenceState {
    alignas(16) std::array<uint8_t, 0x40> pool{};
    alignas(16) std::array<uint8_t, 0x200> nodes{};
    alignas(16) std::array<uint8_t, 0x30> vehicle{}, reference{};
    alignas(16) std::array<uint8_t, 0x220> resource{};
    bool operator==(const ReferenceState&) const = default;
};

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) return 2;
    const uint64_t cases = argc == 3 ? std::strtoull(argv[2], nullptr, 10) : 100000;
    if (!cases) return 2;
    auto image = pe::map(argv[1]);
    using Native = void*(__attribute__((ms_abi)) *)(void*, void*, int32_t, int32_t,
                                                   const void*, float, float, void*, const void*);
    const auto native = reinterpret_cast<Native>(image.va(0x164b4b0));
    using NativeDestroy = void(__attribute__((ms_abi)) *)(void*);
    using NativeRegister = void(__attribute__((ms_abi)) *)(void*, void*);
    const auto nativeDestroy = reinterpret_cast<NativeDestroy>(image.va(0x165c0a0));
    const auto nativeRegister = reinterpret_cast<NativeRegister>(image.va(0x33f90));
    tse::traffic::BootTrafficServices services;
    tse::traffic::TrafficServiceScope serviceScope(services);
    alignas(16) std::array<uint8_t, 0x2a0> allocation{}, initial{}, expected{};
    alignas(16) std::array<uint8_t, 0x10000> stack{};
    const uint64_t rsp = reinterpret_cast<uint64_t>(stack.data() + stack.size() - 0x100 + 8);
    const uint64_t task = reinterpret_cast<uint64_t>(allocation.data() + 16);
    ReferenceState references{}, beforeReferences{}, expectedReferences{};
    // Native1388f0/138920 skip the OS critical section when its header is zero.
    put(reinterpret_cast<void*>(image.va(0x2e97430)), uint64_t(0));
    std::mt19937_64 rng(0x164b4b0);
    uint64_t checks = 0;
    for (uint64_t i = 0; i < cases; ++i) {
        for (auto& byte : allocation) byte = uint8_t(rng());
        initial = allocation;
        tse::veh::EnterTaskInput input{};
        input.mode = std::bit_cast<int32_t>(uint32_t(rng()));
        input.seat = std::bit_cast<int32_t>(uint32_t(rng()));
        for (auto& word : input.parameters) word = uint32_t(rng());
        input.scalar6 = std::bit_cast<float>(uint32_t(rng()));
        input.scalar7 = std::bit_cast<float>(uint32_t(rng()));
        input.animationSet = uint32_t(rng());
        for (auto& byte : references.pool) byte = uint8_t(rng());
        for (auto& byte : references.nodes) byte = uint8_t(rng());
        for (auto& byte : references.vehicle) byte = uint8_t(rng());
        for (auto& byte : references.reference) byte = uint8_t(rng());
        const uint64_t nodes = reinterpret_cast<uint64_t>(references.nodes.data());
        // Native1e700f0 pops pool+28 and decrements+18; node stride is pool+20.
        put(references.pool.data() + 8, nodes);
        put(references.pool.data() + 0x18, uint64_t(28));
        put(references.pool.data() + 0x20, uint64_t(16));
        put(references.pool.data() + 0x28, nodes + 4 * 16);
        for (unsigned n = 4; n < 32; ++n)
            put(references.nodes.data() + n * 16, n == 31 ? uint64_t(0) : nodes + (n + 1) * 16);
        // Existing lists cover both insertion and removal. Their unrelated reference slots remain valid.
        put(references.nodes.data(), reinterpret_cast<uint64_t>(references.vehicle.data() + 0x20));
        put(references.nodes.data() + 8, uint16_t(0xffff));
        put(references.nodes.data() + 10, uint16_t(0xffff));
        put(references.nodes.data() + 16, reinterpret_cast<uint64_t>(references.reference.data() + 0x20));
        put(references.nodes.data() + 24, uint16_t(0xffff));
        put(references.nodes.data() + 26, uint16_t(0xffff));
        put(references.vehicle.data() + 8, i % 5 ? uint16_t(0xffff) : uint16_t(0));
        put(references.reference.data() + 8, i % 7 ? uint16_t(0xffff) : uint16_t(1));
        const uint64_t key = rng(), rotatedKey = std::rotl(key, 29);
        const uint64_t pool = reinterpret_cast<uint64_t>(references.pool.data());
        // Native33f90 decoding: complement(rotl(rotl(encoded^rotl(key,29),keyLow5+1),32)).
        const uint64_t encoded = std::rotr(std::rotr(~pool, 32), int(rotatedKey & 31) + 1) ^ rotatedKey;
        put(reinterpret_cast<void*>(image.va(0x2e97468)), key);
        put(reinterpret_cast<void*>(image.va(0x2e97460)), encoded);
        put(reinterpret_cast<void*>(image.va(0x2e97458)), uint8_t(1));
        input.vehicle = (i & 1) ? reinterpret_cast<uint64_t>(references.vehicle.data()) : 0;
        input.reference = (i & 2) ? reinterpret_cast<uint64_t>(references.reference.data()) : 0;
        if (i % 11 == 0 && input.vehicle && input.reference) input.reference = input.vehicle;
        beforeReferences = references;
        std::array<uint8_t, sizeof input> beforeInput{};
        std::memcpy(beforeInput.data(), &input, sizeof input);
        const uint64_t er = reinterpret_cast<uint64_t>(native(reinterpret_cast<void*>(task),
            reinterpret_cast<void*>(input.vehicle),
            input.mode, input.seat, input.parameters.data(), input.scalar6, input.scalar7,
            reinterpret_cast<void*>(input.reference), &input.animationSet));
        expected = allocation;
        expectedReferences = references;
        allocation = initial;
        references = beforeReferences;
        const uint64_t pr = tse::veh::constructEnterTask(rsp, task, input);
        checks += 4;
        if (er != task || pr != er || allocation != expected ||
            std::memcmp(allocation.data(), initial.data(), 16) ||
            std::memcmp(allocation.data() + 0x290, initial.data() + 0x290, 16) ||
            std::memcmp(&input, beforeInput.data(), sizeof input) || references != expectedReferences) {
            std::fprintf(stderr, "entry case%llu return/task/input differs\n", (unsigned long long)i);
            return 1;
        }
        // Lifecycle state acquired after construction: actual registration for each additional entity slot.
        for (unsigned slot : {0x170u, 0x1b8u, 0x1e0u}) {
            if (rng() & 1) {
                const auto entity = reinterpret_cast<uint64_t>((rng() & 1) ? references.vehicle.data()
                                                                                  : references.reference.data());
                put(reinterpret_cast<void*>(task + slot), entity);
                nativeRegister(reinterpret_cast<void*>(entity), reinterpret_cast<void*>(task + slot));
            }
        }
        for (auto& byte : references.resource) byte = uint8_t(rng());
        const bool resourcePresent = (i & 4) != 0;
        put(references.resource.data() + 0x210, uint32_t(2 + rng() % 100));
        put(reinterpret_cast<void*>(task + 0x160), resourcePresent
            ? reinterpret_cast<uint64_t>(references.resource.data()) : uint64_t(0));
        initial = allocation;
        beforeReferences = references;
        nativeDestroy(reinterpret_cast<void*>(task));
        expected = allocation;
        expectedReferences = references;
        allocation = initial;
        references = beforeReferences;
        tse::veh::destroyEnterTask(rsp, task);
        checks += 3;
        if (allocation != expected || references != expectedReferences ||
            std::memcmp(&input, beforeInput.data(), sizeof input)) {
            std::fprintf(stderr, "entry lifecycle case%llu task/input/registry differs\n", (unsigned long long)i);
            return 1;
        }
    }
    std::printf("vehicle_entry_oracle:%llu native-reference constructors+releases/%llu return+guarded-task+input+registry checks/0\n",
                (unsigned long long)cases, (unsigned long long)checks);
}
