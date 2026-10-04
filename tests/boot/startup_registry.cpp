// Native3030's first call aa52f0 retains the registry and prepares each linked group.
#include "boot.h"
#include "../../engine/src/core/lifted/teb.h"
#include "../math/pe.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <random>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    auto image = pe::map(argv[1]);
    auto library = pe::map(argv[2], 0x5e0000000000);
    // Both original sorting roots retain their actual installed UCRT tail thunks.
    const uint64_t strcmpImport = library.export_va("strcmp"), moveImport = library.export_va("memmove");
    std::memcpy(reinterpret_cast<void*>(image.va(0x512285c)), &strcmpImport, 8);
    std::memcpy(reinterpret_cast<void*>(image.va(0x51223c4)), &moveImport, 8);
    using Start = void (__attribute__((ms_abi)) *)();
    const auto start = reinterpret_cast<Start>(image.va(0xaa52f0));
    useTls(reinterpret_cast<uint64_t>(gTlsBlock));
    gTlsBlock[0x638] = 1;
    uint64_t oldGs = 0;
    if (syscall(SYS_arch_prctl, ARCH_GET_GS, &oldGs) ||
        syscall(SYS_arch_prctl, ARCH_SET_GS, gTeb)) return 2;
    const uint32_t index = 3;
    std::memcpy(reinterpret_cast<void*>(image.va(0x2e97518)), &index, 4);
    alignas(16) std::array<uint8_t, 4096> stack{};
    const auto rsp = reinterpret_cast<uint64_t>(stack.data()) + stack.size() - 256 + 8;
    alignas(16) std::array<std::array<uint8_t, 48>, 16> groups{};
    std::mt19937_64 random(0xaa52f0);
    unsigned checks = 0, preparedVisits = 0, overflowEdges = 0;
    for (unsigned trial = 0; trial != 100000; ++trial) {
        for (auto& group : groups) for (auto& byte : group) byte = uint8_t(random());
        const unsigned length = trial % 17;
        for (unsigned j = 0; j != length; ++j) {
            const uint64_t ready = random() | 1;
            const uint64_t next = j + 1 == length ? 0 : reinterpret_cast<uint64_t>(groups[j + 1].data());
            std::memcpy(groups[j].data() + 8, &ready, 8);
            std::memcpy(groups[j].data() + 0x20, &next, 8);
        }
        std::array<uint8_t, 32> registry{};
        for (auto& byte : registry) byte = uint8_t(random());
        const uint64_t head = length ? reinterpret_cast<uint64_t>(groups.data()) : 0;
        const int32_t tlsEpoch = int32_t(random() & 0x3fffffff);
        const int32_t guardEpoch = (trial & 1) ? tlsEpoch : INT32_MIN;
        std::memcpy(registry.data(), &head, 8);
        std::memcpy(registry.data() + 0x10, &guardEpoch, 4);
        std::memcpy(gTlsBlock + 0x634, &tlsEpoch, 4);
        std::array<uint8_t, 16> counterBytes{};
        for (auto& byte : counterBytes) byte = uint8_t(random());
        const uint32_t counter = trial % 3 == 0 ? 0 : trial % 3 == 1 ? UINT32_MAX : uint32_t(random() | 1);
        std::memcpy(counterBytes.data() + 4, &counter, 4);
        if (!counter || counter == UINT32_MAX) preparedVisits += length;
        if (counter == UINT32_MAX) ++overflowEdges;
        const auto originalGroups = groups;
        std::array<uint8_t, 128> originalTls{};
        std::memcpy(originalTls.data(), gTlsBlock + 0x600, originalTls.size());
        std::memcpy(reinterpret_cast<void*>(image.va(0x4152120)), registry.data(), registry.size());
        std::memcpy(reinterpret_cast<void*>(image.va(0x4151848)), counterBytes.data(), counterBytes.size());
        start(); start();
        std::array<uint8_t, 16> nativeCounter{};
        std::array<uint8_t, 32> nativeRegistry{};
        std::memcpy(nativeCounter.data(), reinterpret_cast<void*>(image.va(0x4151848)), nativeCounter.size());
        std::memcpy(nativeRegistry.data(), reinterpret_cast<void*>(image.va(0x4152120)), nativeRegistry.size());
        const auto nativeGroups = groups;
        std::array<uint8_t, 128> nativeTls{};
        std::memcpy(nativeTls.data(), gTlsBlock + 0x600, nativeTls.size());
        groups = originalGroups;
        std::memcpy(gTlsBlock + 0x600, originalTls.data(), originalTls.size());
        std::memcpy(reinterpret_cast<void*>(image.va(0x4152120)), registry.data(), registry.size());
        std::memcpy(reinterpret_cast<void*>(image.va(0x4151848)), counterBytes.data(), counterBytes.size());
        const auto callerStack = stack;
        tse::boot::runCallback(rsp, image.va(0xaa52f0), 0);
        tse::boot::runCallback(rsp, image.va(0xaa52f0), 0);
        std::array<uint8_t, 16> actualCounter{};
        std::array<uint8_t, 32> actualRegistry{};
        std::array<uint8_t, 128> actualTls{};
        std::memcpy(actualCounter.data(), reinterpret_cast<void*>(image.va(0x4151848)), actualCounter.size());
        std::memcpy(actualRegistry.data(), reinterpret_cast<void*>(image.va(0x4152120)), actualRegistry.size());
        std::memcpy(actualTls.data(), gTlsBlock + 0x600, actualTls.size());
        // Original functions own bytes below entry RSP; the caller's frame must remain untouched.
        const auto callerOffset = size_t(rsp - reinterpret_cast<uint64_t>(stack.data()));
        const bool callerIntact = !std::memcmp(stack.data() + callerOffset, callerStack.data() + callerOffset,
                                             stack.size() - callerOffset);
        checks += 5;
        if (actualCounter != nativeCounter || actualRegistry != nativeRegistry || groups != nativeGroups ||
            actualTls != nativeTls || !callerIntact) {
            std::fprintf(stderr, "startup registry case %u\n", trial);
            return 1;
        }
    }
    using Sort = void (__attribute__((ms_abi)) *)(uint64_t*, uint64_t*, int64_t);
    alignas(16) std::array<std::array<uint8_t, 64>, 96> records{};
    unsigned sortChecks = 0;
    for (unsigned trial = 0; trial != 6000; ++trial) {
        for (auto& record : records) {
            for (auto& byte : record) byte = uint8_t(random());
            // Names end before the native explicit flag/priority bytes at30/31.
            const unsigned nameLength = unsigned(random() % 27);
            for (unsigned j = 0; j != nameLength; ++j) record[0x14 + j] = uint8_t(1 + random() % 255);
            record[0x14 + nameLength] = 0;
            record[0x30] = uint8_t(random() % 3);
            const uint32_t key = trial % 4 ? uint32_t(random()) : uint32_t(random() % 5);
            std::memcpy(record.data() + 0xc, &key, 4);
        }
        const auto originalRecords = records;
        const unsigned length = trial % 97;
        const int64_t depth = trial % 3 == 0 ? 0 : trial % 3 == 1 ? -1 : int64_t(length);
        std::array<uint64_t, 100> pointers{};
        for (auto& pointer : pointers) pointer = random();
        for (unsigned j = 0; j != length; ++j)
            pointers[j + 2] = reinterpret_cast<uint64_t>(records[random() % records.size()].data());
        for (uint64_t target : {uint64_t(0xabf290), uint64_t(0xabfde0)}) {
            auto nativePointers = pointers, actualPointers = pointers;
            reinterpret_cast<Sort>(image.va(target))(nativePointers.data() + 2,
                                                     nativePointers.data() + 2 + length, depth);
            const auto callerStack = stack;
            tse::boot::runCallback(rsp, image.va(target), reinterpret_cast<uint64_t>(actualPointers.data() + 2),
                                  reinterpret_cast<uint64_t>(actualPointers.data() + 2 + length), uint64_t(depth));
            const auto callerOffset = size_t(rsp - reinterpret_cast<uint64_t>(stack.data()));
            const bool callerIntact = !std::memcmp(stack.data() + callerOffset, callerStack.data() + callerOffset,
                                                 stack.size() - callerOffset);
            sortChecks += 3;
            if (actualPointers != nativePointers || records != originalRecords || !callerIntact) {
                std::fprintf(stderr, "startup registry sort %llx case %u\n",
                             static_cast<unsigned long long>(target), trial);
                return 1;
            }
        }
    }
    if (syscall(SYS_arch_prctl, ARCH_SET_GS, oldGs)) return 2;
    std::printf("boot_startup_registry_test:100000 retained pairs/200000 native calls/%u checks/0;"
                " prepared visits %u/counter wraps %u; cold allocation/sort paths not exercised\n",
                checks, preparedVisits, overflowEdges);
    std::printf("startup group sorts:12000 native roots/%u pointer-order/record/caller checks/0;"
                " insertion/partition/heap branches; allocation remains unchecked\n", sortChecks);
}
