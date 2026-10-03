// Native164b4b0 with null vehicle/reference: complete constructor state, guarded allocation and input words.
// Non-null reference registration requires boot-created state and remains outside this fixture.
#include "tse/vehicle_tasks.h"
#include "../../tests/math/pe.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) return 2;
    const uint64_t cases = argc == 3 ? std::strtoull(argv[2], nullptr, 10) : 100000;
    if (!cases) return 2;
    auto image = pe::map(argv[1]);
    using Native = void*(__attribute__((ms_abi)) *)(void*, void*, int32_t, int32_t,
                                                   const void*, float, float, void*, const void*);
    const auto native = reinterpret_cast<Native>(image.va(0x164b4b0));
    alignas(16) std::array<uint8_t, 0x2a0> allocation{}, initial{}, expected{};
    alignas(16) std::array<uint8_t, 0x10000> stack{};
    const uint64_t rsp = reinterpret_cast<uint64_t>(stack.data() + stack.size() - 0x100 + 8);
    const uint64_t task = reinterpret_cast<uint64_t>(allocation.data() + 16);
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
        std::array<uint8_t, sizeof input> beforeInput{};
        std::memcpy(beforeInput.data(), &input, sizeof input);
        const uint64_t er = reinterpret_cast<uint64_t>(native(reinterpret_cast<void*>(task), nullptr,
            input.mode, input.seat, input.parameters.data(), input.scalar6, input.scalar7,
            nullptr, &input.animationSet));
        expected = allocation;
        allocation = initial;
        const uint64_t pr = tse::veh::constructEnterTask(rsp, task, input);
        checks += 3;
        if (er != task || pr != er || allocation != expected ||
            std::memcmp(allocation.data(), initial.data(), 16) ||
            std::memcmp(allocation.data() + 0x290, initial.data() + 0x290, 16) ||
            std::memcmp(&input, beforeInput.data(), sizeof input)) {
            std::fprintf(stderr, "entry case%llu return/task/input differs\n", (unsigned long long)i);
            return 1;
        }
    }
    std::printf("vehicle_entry_oracle:%llu null-reference constructors/%llu return+guarded-task+input checks/0\n",
                (unsigned long long)cases, (unsigned long long)checks);
}
