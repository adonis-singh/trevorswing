// Original2a9ab0 with a caller-owned TEB and raw CPU, directly and through boot's required provider.
#include "boot.h"
#include "host.h"
#include "tse/wind.h"
#include "tse/ambient_audio.h"
#include "../../engine/src/core/lifted/runtime.h"
#include "../../engine/src/core/lifted/teb.h"
#include "../math/pe.h"
#include "../math/site.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <random>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    auto image = pe::map(argv[1]);
    static_assert(sizeof(site::Ctx) == sizeof(LiftCpu));
    alignas(16) std::array<uint8_t, 0x60> actualTeb{};
    alignas(16) std::array<std::array<uint8_t, 0x700>, 2> actualTls{};
    std::array<uint64_t, 1024> slots{};
    for (unsigned j = 0; j != slots.size(); ++j) slots[j] = reinterpret_cast<uint64_t>(actualTls[j & 1].data());
    const uint64_t table = reinterpret_cast<uint64_t>(slots.data());
    std::memcpy(actualTeb.data() + 0x58, &table, 8);
    uint64_t oldGs = 0;
    if (syscall(SYS_arch_prctl, ARCH_GET_GS, &oldGs) ||
        syscall(SYS_arch_prctl, ARCH_SET_GS, actualTeb.data())) return 2;
    tse::NativeTebScope owner(actualTeb.data());
    tse::boot::setExternalCallback(image.va(0x2a9ab0), [](auto& registers) {
        LiftCpu cpu;
        std::memcpy(cpu.x, registers.xmm.data(), sizeof cpu.x);
        std::memcpy(cpu.g, registers.gpr.data(), sizeof cpu.g);
        tse::wind::queryBufferedFlag({cpu.x, cpu.g});
        std::memcpy(registers.xmm.data(), cpu.x, sizeof cpu.x);
        std::memcpy(registers.gpr.data(), cpu.g, sizeof cpu.g);
    });
    alignas(16) std::array<uint8_t, 4096> stack{};
    const auto rsp = reinterpret_cast<uint64_t>(stack.data()) + stack.size() - 256 + 8;
    std::mt19937_64 random(0x2a9ab0);
    unsigned checks = 0;
    {
        // Stop immediately before RET; the native trampoline captures every register.
        site::Patch end(image.va(0x2a9b26));
        for (unsigned trial = 0; trial != 100000; ++trial) {
            site::Ctx input{}, expected{};
            for (auto& lane : input.xmm) for (auto& word : lane) {
                const uint32_t bits = uint32_t(random());
                std::memcpy(&word, &bits, 4);
            }
            for (auto& registerValue : input.gpr) registerValue = random();
            input.gpr[site::RSP] = rsp;
            for (auto& block : actualTls) {
                for (auto& byte : block) byte = uint8_t(random());
                block[0x638] = uint8_t(1 + random() % 255);
            }
            // Opposite default flags expose accidental use of the private default TEB.
            const uint32_t index = uint32_t(trial % slots.size());
            gTlsBlock[0x590] = uint8_t(actualTls[index & 1][0x590] ^ 6);
            const uint32_t selector = uint32_t(trial & 1);
            std::array<uint8_t, 32> flags{};
            for (auto& byte : flags) byte = uint8_t(random());
            flags[0x1e] = trial % 3 ? uint8_t(1 + random() % 255) : 0;
            std::memcpy(reinterpret_cast<void*>(image.va(0x2e97518)), &index, 4);
            std::memcpy(reinterpret_cast<void*>(image.va(0x2fa6d90)), &selector, 4);
            std::memcpy(reinterpret_cast<void*>(image.va(0x2fa8b60)), flags.data(), flags.size());
            for (auto& byte : stack) byte = uint8_t(random());
            const auto savedStack = stack;
            const auto savedTls = actualTls;
            site::run(image.va(0x2a9ab0), input, expected);
            LiftCpu direct;
            std::memcpy(&direct, &input, sizeof direct);
            tse::wind::queryBufferedFlag({direct.x, direct.g});
            tse::boot::CallbackRegisters hosted;
            std::memcpy(hosted.xmm.data(), input.xmm, sizeof input.xmm);
            std::memcpy(hosted.gpr.data(), input.gpr, sizeof input.gpr);
            tse::boot::host::hostSetLastError(0xdeadbeef);
            tse::boot::runCallback(rsp, image.va(0x2a9ab0), hosted);
            std::array<uint8_t, 32> afterFlags{};
            std::memcpy(afterFlags.data(), reinterpret_cast<void*>(image.va(0x2fa8b60)), afterFlags.size());
            checks += 6;
            if (std::memcmp(&direct, &expected, sizeof direct) ||
                std::memcmp(hosted.xmm.data(), expected.xmm, sizeof expected.xmm) ||
                std::memcmp(hosted.gpr.data(), expected.gpr, sizeof expected.gpr) ||
                stack != savedStack || actualTls != savedTls || afterFlags != flags ||
                tse::boot::host::hostGetLastError() != 0xdeadbeef) {
                std::fprintf(stderr, "buffered flag fullCPU case %u\n", trial);
                return 1;
            }
        }
    }
    tse::boot::setExternalCallback(image.va(0x2a9ab0), {});
    if (syscall(SYS_arch_prctl, ARCH_SET_GS, oldGs)) return 2;
    std::printf("boot_buffered_flag_test:100000 original fullCPU queries/direct+boot %u checks/0;"
                " 1024 caller TLS slots/raw byte outputs; uninitialized-TLS guard retained\n", checks);
}
