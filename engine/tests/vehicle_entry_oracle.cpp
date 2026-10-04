// Native164b4b0 construction with actual33f90 reference registration and1e700f0 pool allocation.
// The controlled pool uses native layouts; the game constructor and all its callees remain unmodified.
#include "tse/vehicle_tasks.h"
#include "tse/vehicle_boot.h"
#include "tse/traffic_boot.h"
#include "boot.h"
#include "../../tests/math/pe.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

template<class T> void put(void* destination, T value) { std::memcpy(destination, &value, sizeof value); }
namespace { uint64_t imageBase; }
uint64_t G(uint64_t rva) { return imageBase + rva; }
uint64_t liftCode(uint64_t address) { return address - imageBase; }
[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target) {
    std::fprintf(stderr, "entry untranslated target %llx at %llx\n",
                 (unsigned long long)target, (unsigned long long)site);
    std::exit(2);
}
[[noreturn]] void liftUnreached(uint64_t site) { liftBadTarget(site, site); }

struct ReferenceState {
    alignas(16) std::array<uint8_t, 0x40> pool{};
    alignas(16) std::array<uint8_t, 0x200> nodes{};
    alignas(16) std::array<uint8_t, 0x30> vehicle{}, reference{};
    alignas(16) std::array<uint8_t, 0x220> resource{};
    alignas(16) std::array<uint8_t, 0x60> clip{};
    alignas(16) std::array<uint8_t, 0x30> clipParent{};
    alignas(16) std::array<uint8_t, 0x90> clipManager{};
    bool operator==(const ReferenceState&) const = default;
};
struct ExitConfigState {
    alignas(16) std::array<uint8_t, 0x40> table{};
    std::array<uint64_t, 4> buckets{};
    std::array<std::array<uint8_t, 0x30>, 3> entries{};
    bool operator==(const ExitConfigState&) const = default;
};

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) return 2;
    const uint64_t cases = argc == 3 ? std::strtoull(argv[2], nullptr, 10) : 100000;
    if (!cases) return 2;
    auto image = pe::map(argv[1]);
    imageBase = image.base;
    using Native = void*(__attribute__((ms_abi)) *)(void*, void*, int32_t, int32_t,
                                                   const void*, float, float, void*, const void*);
    const auto native = reinterpret_cast<Native>(image.va(0x164b4b0));
    using NativeDestroy = void(__attribute__((ms_abi)) *)(void*);
    using NativeRegister = void(__attribute__((ms_abi)) *)(void*, void*);
    const auto nativeDestroy = reinterpret_cast<NativeDestroy>(image.va(0x165c0a0));
    const auto nativeRegister = reinterpret_cast<NativeRegister>(image.va(0x33f90));
    using NativeExit = void*(__attribute__((ms_abi)) *)(void*, void*, const void*, float, void*, int32_t);
    const auto nativeExit = reinterpret_cast<NativeExit>(image.va(0x1647000));
    using NativeDestroyExit = void*(__attribute__((ms_abi)) *)(void*, uint32_t);
    const auto nativeDestroyExit = reinterpret_cast<NativeDestroyExit>(image.va(0x16f7b50));
    using NativeAA = void*(__attribute__((ms_abi)) *)(void*, void*, void*);
    using NativeAD = void*(__attribute__((ms_abi)) *)(void*);
    const auto nativeAA = reinterpret_cast<NativeAA>(image.va(0x16d6950));
    const auto nativeAD = reinterpret_cast<NativeAD>(image.va(0x16d4100));
    const auto nativeDestroyAA = reinterpret_cast<NativeDestroy>(image.va(0x16d6ea0));
    const auto nativeDestroyAD = reinterpret_cast<NativeDestroy>(image.va(0x16d4200));
    tse::traffic::BootTrafficServices services;
    tse::traffic::TrafficServiceScope serviceScope(services);
    tse::veh::BootVehicleBindings vehicleBindings(services);
    alignas(16) std::array<uint8_t, 0x2a0> allocation{}, initial{}, expected{};
    alignas(16) std::array<uint8_t, 0x10000> stack{};
    const uint64_t rsp = reinterpret_cast<uint64_t>(stack.data() + stack.size() - 0x100 + 8);
    const uint64_t task = reinterpret_cast<uint64_t>(allocation.data() + 16);
    ReferenceState references{}, beforeReferences{}, expectedReferences{};
    ExitConfigState config{}, beforeConfig{};
    alignas(16) std::array<uint8_t, 0x210> exitAllocation{}, initialExit{}, expectedExit{};
    const uint64_t exitTask = reinterpret_cast<uint64_t>(exitAllocation.data() + 16);
    alignas(16) std::array<uint8_t, 0x350> aaAllocation{}, initialAA{}, expectedAA{};
    alignas(16) std::array<uint8_t, 0x1e0> adAllocation{}, initialAD{}, expectedAD{};
    const auto aaTask = reinterpret_cast<uint64_t>(aaAllocation.data() + 16);
    const auto adTask = reinterpret_cast<uint64_t>(adAllocation.data() + 16);
    // Native1388f0/138920 skip the OS critical section when its header is zero.
    put(reinterpret_cast<void*>(image.va(0x2e97430)), uint64_t(0));
    std::mt19937_64 rng(0x164b4b0);
    uint64_t checks = 0;
    uint64_t drivingChecks = 0;
    uint64_t drivingReleaseChecks = 0;
    uint64_t activeClipCases = 0, parentClipCases = 0, releasedClips = 0;
    auto attachRetainedClip = [&](uint64_t taskAddress, uint64_t caseIndex) {
        put(references.clip.data() + 0x48, uint32_t(10 + rng() % 100));
        put(references.clip.data() + 0x28, caseIndex & 1
            ? reinterpret_cast<uint64_t>(references.clipParent.data()) : uint64_t(0));
        put(references.clipParent.data() + 0x10, uint32_t(10 + rng() % 100));
        put(reinterpret_cast<void*>(taskAddress + 0x40), caseIndex & 2
            ? reinterpret_cast<uint64_t>(references.clip.data()) : uint64_t(0));
        put(reinterpret_cast<void*>(taskAddress + 0x60), uint32_t(caseIndex % 5));
        put(reinterpret_cast<void*>(taskAddress + 0x64), uint32_t(caseIndex & 4
            ? *reinterpret_cast<const uint32_t*>(image.va(0x2e97268)) + 1
            : *reinterpret_cast<const uint32_t*>(image.va(0x2e97268))));
        put(reinterpret_cast<void*>(taskAddress + 0x70), reinterpret_cast<uint64_t>(references.clipManager.data()));
        put(reinterpret_cast<void*>(taskAddress + 0x7a), uint8_t(0x40));
        for (unsigned slot : {0x20u, 0x28u, 0x30u}) put(references.clipManager.data() + slot, uint64_t(0));
        put(references.clipManager.data() + 0x20 + (caseIndex % 3) * 8, taskAddress + 0x40);
    };
    auto releaseDriving = [&](auto& storage, uint64_t address, NativeDestroy original,
                              auto portRelease, uint64_t routine, uint64_t caseIndex) {
        const auto before = storage;
        const auto referencesBefore = references;
        const bool active = *reinterpret_cast<const uint64_t*>(storage.data() + 16 + 0x40) != 0;
        if (active) {
            ++activeClipCases;
            parentClipCases += *reinterpret_cast<const uint64_t*>(references.clip.data() + 0x28) != 0;
        }
        original(reinterpret_cast<void*>(address));
        const auto after = storage;
        const auto referencesAfter = references;
        if (active && *reinterpret_cast<const uint32_t*>(referencesAfter.clip.data() + 0x48)
                      < *reinterpret_cast<const uint32_t*>(referencesBefore.clip.data() + 0x48)) ++releasedClips;
        for (bool boot : {false, true}) {
            storage = before;
            references = referencesBefore;
            if (boot) {
                tse::boot::CallbackRegisters registers{};
                registers.gpr[1] = address;
                tse::boot::runCallback(rsp, G(routine), registers);
                ++drivingReleaseChecks;
                if (registers.gpr[4] != rsp) return false;
            } else portRelease(rsp, address);
            drivingReleaseChecks += 3;
            if (storage != after || references != referencesAfter ||
                std::memcmp(storage.data(), before.data(), 16) ||
                std::memcmp(storage.data() + storage.size() - 16, before.data() + before.size() - 16, 16)) {
                std::fprintf(stderr, "driving release%llx case%llu %s task/guards/registry differs\n",
                             (unsigned long long)routine, (unsigned long long)caseIndex, boot ? "boot" : "direct");
                return false;
            }
        }
        return true;
    };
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
        for (auto& byte : references.clip) byte = uint8_t(rng());
        for (auto& byte : references.clipParent) byte = uint8_t(rng());
        for (auto& byte : references.clipManager) byte = uint8_t(rng());
        put(references.clip.data() + 0x48, uint32_t(2 + rng() % 100));
        put(references.clip.data() + 0x28, (i & 8)
            ? reinterpret_cast<uint64_t>(references.clipParent.data()) : uint64_t(0));
        put(references.clipParent.data() + 0x10, uint32_t(2 + rng() % 100));
        put(reinterpret_cast<void*>(task + 0x40), (i & 16)
            ? reinterpret_cast<uint64_t>(references.clip.data()) : uint64_t(0));
        put(reinterpret_cast<void*>(task + 0x60), uint32_t(i % 5));
        const uint32_t time = uint32_t(rng());
        put(reinterpret_cast<void*>(task + 0x64), time);
        put(reinterpret_cast<void*>(image.va(0x2e97268)), i & 32 ? time + 1 : time);
        put(reinterpret_cast<void*>(task + 0x70), reinterpret_cast<uint64_t>(references.clipManager.data()));
        put(references.clipManager.data() + 0x20, uint64_t(0));
        put(references.clipManager.data() + 0x28, uint64_t(0));
        put(references.clipManager.data() + 0x30, uint64_t(0));
        put(references.clipManager.data() + 0x20 + (i % 3) * 8, task + 0x40);
        // Native deferred-release flag keeps the manager's remaining slots live; no replacement manager call.
        put(reinterpret_cast<void*>(task + 0x7a), uint8_t(0x40));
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
        for (auto& byte : config.table) byte = uint8_t(rng());
        for (auto& entry : config.entries) for (auto& byte : entry) byte = uint8_t(rng());
        const uint16_t bucketCount = uint16_t(i % 5);
        config.buckets.fill(0);
        put(config.table.data() + 0x30, reinterpret_cast<uint64_t>(config.buckets.data()));
        put(config.table.data() + 0x38, bucketCount);
        constexpr uint32_t configKey = 0xb8db31cf;
        for (unsigned n = 0; n < config.entries.size(); ++n) {
            put(config.entries[n].data(), n == 2 && i % 3 ? configKey : configKey ^ (n + 1));
            put(config.entries[n].data() + 0x28, n == 2 ? uint64_t(0)
                : reinterpret_cast<uint64_t>(config.entries[n + 1].data()));
        }
        put(config.entries[2].data() + 0x20, uint8_t(i & 1 ? 2 : 0));
        put(config.entries[2].data() + 0x24, uint32_t(i & 2 ? 2 : 3));
        put(config.entries[2].data() + 0x18, uint8_t(i & 4 ? 0 : 127));
        if (bucketCount) config.buckets[configKey % bucketCount] = reinterpret_cast<uint64_t>(config.entries.data());
        put(reinterpret_cast<void*>(image.va(0x29c76f0)), reinterpret_cast<uint64_t>(config.table.data()));
        beforeConfig = config;
        for (auto& byte : exitAllocation) byte = uint8_t(rng());
        initialExit = exitAllocation;
        tse::veh::ExitTaskInput exitInput{};
        exitInput.vehicle = input.vehicle;
        exitInput.reference = input.reference;
        exitInput.parameters = input.parameters;
        exitInput.scalar4 = std::bit_cast<float>(uint32_t(rng()));
        exitInput.index6 = std::bit_cast<int32_t>(uint32_t(rng()));
        std::array<uint8_t, sizeof exitInput> beforeExitInput{};
        std::memcpy(beforeExitInput.data(), &exitInput, sizeof exitInput);
        beforeReferences = references;
        const auto exitResult = reinterpret_cast<uint64_t>(nativeExit(reinterpret_cast<void*>(exitTask),
            reinterpret_cast<void*>(exitInput.vehicle), exitInput.parameters.data(), exitInput.scalar4,
            reinterpret_cast<void*>(exitInput.reference), exitInput.index6));
        expectedExit = exitAllocation;
        expectedReferences = references;
        exitAllocation = initialExit;
        references = beforeReferences;
        const auto portExitResult = tse::veh::constructExitTask(rsp, exitTask, exitInput);
        checks += 5;
        if (exitResult != exitTask || portExitResult != exitResult || exitAllocation != expectedExit ||
            std::memcmp(exitAllocation.data(), initialExit.data(), 16) ||
            std::memcmp(exitAllocation.data() + 0x200, initialExit.data() + 0x200, 16) ||
            std::memcmp(&exitInput, beforeExitInput.data(), sizeof exitInput) ||
            references != expectedReferences || config != beforeConfig) {
            std::fprintf(stderr, "exit constructor case%llu return/task/input/registry/config differs\n",
                         (unsigned long long)i);
            return 1;
        }
        if (i & 64) {
            const auto entity = reinterpret_cast<uint64_t>(references.reference.data());
            put(reinterpret_cast<void*>(exitTask + 0x160), entity);
            nativeRegister(reinterpret_cast<void*>(entity), reinterpret_cast<void*>(exitTask + 0x160));
        }
        put(references.resource.data() + 0x210, uint32_t(2 + rng() % 100));
        put(reinterpret_cast<void*>(exitTask + 0x140), resourcePresent
            ? reinterpret_cast<uint64_t>(references.resource.data()) : uint64_t(0));
        initialExit = exitAllocation;
        beforeReferences = references;
        const auto destroyExitResult = reinterpret_cast<uint64_t>(nativeDestroyExit(reinterpret_cast<void*>(exitTask), 0));
        expectedExit = exitAllocation;
        expectedReferences = references;
        exitAllocation = initialExit;
        references = beforeReferences;
        const auto portDestroyExitResult = tse::veh::destroyExitTask(rsp, exitTask);
        checks += 4;
        if (destroyExitResult != exitTask || portDestroyExitResult != destroyExitResult ||
            exitAllocation != expectedExit || references != expectedReferences ||
            std::memcmp(&exitInput, beforeExitInput.data(), sizeof exitInput) || config != beforeConfig) {
            std::fprintf(stderr, "exit release case%llu return/task/input/registry/config differs\n",
                         (unsigned long long)i);
            return 1;
        }
        // Native seated task storage: AA330 bytes, AD1c0 bytes. Preserve constructor-unwritten
        // bytes and both guards; reuse the same real reference registry as the enter/exit roots.
        for (auto& byte : aaAllocation) byte = uint8_t(rng());
        for (auto& byte : adAllocation) byte = uint8_t(rng());
        initialAA = aaAllocation;
        initialAD = adAllocation;
        const auto helper = i & 2 ? reinterpret_cast<uint64_t>(references.clipManager.data()) : uint64_t(0);
        beforeReferences = references;
        const auto aaResult = reinterpret_cast<uint64_t>(nativeAA(reinterpret_cast<void*>(aaTask),
            reinterpret_cast<void*>(input.vehicle), reinterpret_cast<void*>(helper)));
        expectedAA = aaAllocation;
        expectedReferences = references;
        for (bool boot : {false, true}) {
            aaAllocation = initialAA;
            references = beforeReferences;
            uint64_t result;
            if (boot) {
                tse::boot::CallbackRegisters registers{};
                registers.gpr[1] = aaTask;
                registers.gpr[2] = input.vehicle;
                registers.gpr[8] = helper;
                tse::boot::runCallback(rsp, G(0x16d6950), registers);
                result = registers.gpr[0];
                ++drivingChecks;
                if (registers.gpr[4] != rsp) return 1;
            } else result = tse::veh::constructDrivingAATask(rsp, aaTask, input.vehicle, helper);
            drivingChecks += 4;
            if (aaResult != aaTask || result != aaResult || aaAllocation != expectedAA ||
                std::memcmp(aaAllocation.data(), initialAA.data(), 16) ||
                std::memcmp(aaAllocation.data() + 0x340, initialAA.data() + 0x340, 16) ||
                references != expectedReferences) {
                std::fprintf(stderr, "AA constructor case%llu %s return/task/guards/registry differs\n",
                             (unsigned long long)i, boot ? "boot" : "direct");
                return 1;
            }
        }
        attachRetainedClip(aaTask, i);
        if (!releaseDriving(aaAllocation, aaTask, nativeDestroyAA, tse::veh::destroyDrivingAATask, 0x16d6ea0, i))
            return 1;
        beforeReferences = references;
        const auto adResult = reinterpret_cast<uint64_t>(nativeAD(reinterpret_cast<void*>(adTask)));
        expectedAD = adAllocation;
        expectedReferences = references;
        for (bool boot : {false, true}) {
            adAllocation = initialAD;
            references = beforeReferences;
            uint64_t result;
            if (boot) {
                tse::boot::CallbackRegisters registers{};
                registers.gpr[1] = adTask;
                tse::boot::runCallback(rsp, G(0x16d4100), registers);
                result = registers.gpr[0];
                ++drivingChecks;
                if (registers.gpr[4] != rsp) return 1;
            } else result = tse::veh::constructDrivingADTask(rsp, adTask);
            drivingChecks += 4;
            if (adResult != adTask || result != adResult || adAllocation != expectedAD ||
                std::memcmp(adAllocation.data(), initialAD.data(), 16) ||
                std::memcmp(adAllocation.data() + 0x1d0, initialAD.data() + 0x1d0, 16) ||
                references != expectedReferences) {
                std::fprintf(stderr, "AD constructor case%llu %s return/task/guards/registry differs\n",
                             (unsigned long long)i, boot ? "boot" : "direct");
                return 1;
            }
        }
        // Acquired seated-task references are registered by the native function before teardown.
        // Retained resource counts deliberately keep last-owner allocation/deletion outside this oracle.
        for (unsigned slot : {0x120u, 0x128u, 0x158u, 0x1a0u}) {
            if (rng() & 1) {
                const auto entity = reinterpret_cast<uint64_t>((rng() & 1) ? references.vehicle.data()
                                                                         : references.reference.data());
                put(reinterpret_cast<void*>(adTask + slot), entity);
                nativeRegister(reinterpret_cast<void*>(entity), reinterpret_cast<void*>(adTask + slot));
            }
        }
        put(references.resource.data() + 0x210, uint32_t(2 + rng() % 100));
        put(reinterpret_cast<void*>(adTask + 0x148), resourcePresent
            ? reinterpret_cast<uint64_t>(references.resource.data()) : uint64_t(0));
        attachRetainedClip(adTask, i);
        if (!releaseDriving(adAllocation, adTask, nativeDestroyAD, tse::veh::destroyDrivingADTask, 0x16d4200, i))
            return 1;
    }
    std::printf("vehicle_entry_oracle:%llu native-reference enter/release/exit/release cases/%llu return+guarded-task+input+registry+config checks/0\n",
                (unsigned long long)cases, (unsigned long long)checks);
    std::printf("seated AA/AD construction:%llu cases/%llu direct+boot return+guarded-task+registry+stack checks/0\n",
                (unsigned long long)cases, (unsigned long long)drivingChecks);
    std::printf("seated AA/AD release:%llu cases/%llu direct+boot guarded-task+registry+stack checks/0; last-owner/physics services required\n",
                (unsigned long long)cases, (unsigned long long)drivingReleaseChecks);
    std::printf("seated clip release:%llu active/%llu parents/%llu native count decreases; residual base+40 branch not reached\n",
                (unsigned long long)activeClipCases, (unsigned long long)parentClipCases, (unsigned long long)releasedClips);
    if (cases >= 4 && (!activeClipCases || !parentClipCases || releasedClips != activeClipCases)) return 1;
}
