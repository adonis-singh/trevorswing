// msm2Subset vs Spider-Man2.exe 0x2b22030, native mesh records and random placed records. Only the record allocator
// and locks are stubbed; half conversions and the bitfield arithmetic run in the exe. No rendering involved.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

#include "../math/pe.h"
#include "msm2_hero.h"

#define MSABI __attribute__((ms_abi))
namespace {
std::array<uint32_t, 16> output;
MSABI void* allocate(void*, uint32_t) { return output.data(); }
MSABI void nothing() {}
void jump(const pe::Image& exe, uint32_t from, void* to) {
    auto* p = reinterpret_cast<uint8_t*>(exe.va(from));
    p[0] = 0x48, p[1] = 0xb8;
    const auto dst = reinterpret_cast<uint64_t>(to);
    std::memcpy(p + 2, &dst, 8);
    p[10] = 0xff, p[11] = 0xe0;
}
}
int main() {
    const std::string install = std::string(std::getenv("HOME")) + "/Games/MSM2";
    const pe::Image exe = pe::map(install + "/Spider-Man2.exe");
    jump(exe, 0x2b20b00, reinterpret_cast<void*>(&allocate));
    jump(exe, 0x3083160, reinterpret_cast<void*>(&nothing));
    jump(exe, 0x500bb6c, reinterpret_cast<void*>(&nothing));
    *reinterpret_cast<uint8_t*>(exe.va(0xc144400)) = 1;
    std::array<uint8_t, 1024> manager{};
    const uint64_t live = reinterpret_cast<uint64_t>(manager.data());
    std::memcpy(manager.data() + 0x40, &live, 8);
    using Fn = void (MSABI *)(void*, void*, void*);
    const auto run = reinterpret_cast<Fn>(exe.va(0x2b22030));
    size_t checks = 0, failures = 0;
    auto check = [&](std::array<uint32_t, 32> m) {
        // Allocation/registration is external; a placed subset already has its id.
        if (m[4] == 0x3ffff) m[4] = 0;
        output.fill(0xcdcdcdcd);
        run(manager.data(), manager.data(), m.data());
        const auto got = tse::msm2Subset(m);
        for (size_t i = 0; i < got.size(); ++i) {
            ++checks;
            if (output[i] == got[i]) continue;
            if (failures++ < 10) std::printf("word %zu: got %08x expected %08x\n", i, got[i], output[i]);
        }
    };
    msm2::assets::Archives a(install);
    for (const char* path : {"characters/hero/hero_spiderman/hero_spiderman_body.model",
                             "characters/prop/prop_web_cone/prop_web_cone_spread_reduced.model"})
        for (const auto& mesh : msm2::assets::LoadModel(a, path).meshes) check(mesh.record);
    std::mt19937 rng(13);
    for (uint32_t i = 0; i < 200000; ++i) {
        std::array<uint32_t, 32> m;
        for (auto& w : m) w = rng();
        check(m);
    }
    std::printf("subset: %zu checks, %zu mismatches\n%s\n", checks, failures, failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
