// Host coordinate adapter vs SET_CAM_ROT's matrix builder 0x13d45f0, order 2.
// Like coords.h, trig is host libm: bind only the native cosf/sinf imports to that same boundary.
#include <bit>
#include <cstdio>
#include <cstring>
#include "coords.h"
#include "../math/pe.h"

namespace {
__attribute__((ms_abi)) float hostCos(float x) { return std::cos(x); }
__attribute__((ms_abi)) float hostSin(float x) { return std::sin(x); }
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    auto image = pe::map(argv[1]);
    // IAT operands at 13d4867 / 13d4874 (cosf / sinf).
    auto cosFn = &hostCos, sinFn = &hostSin;
    std::memcpy(reinterpret_cast<void*>(image.va(0x512265c)), &cosFn, 8);
    std::memcpy(reinterpret_cast<void*>(image.va(0x51226e4)), &sinFn, 8);
    using Builder = void(__attribute__((ms_abi)) *)(float*, const float*, int);
    auto build = reinterpret_cast<Builder>(image.va(0x13d45f0));
    uint32_t rng = 12345;
    auto angle = [&]() {
        rng = rng * 1664525u + 1013904223u;
        return float(rng >> 8) * (360.0f / 16777216.0f) - 180.0f;
    };
    unsigned checks = 0, bad = 0, rollMutation = 0;
    for (unsigned i = 0; i < 100025; ++i) {
        msm2host::GVec rotation{angle(), angle(), angle()};
        if (i < 25) rotation = {float(int(i / 5) - 2) * 90, float(int(i % 5) - 2) * 90, 0};
        const float radians[] = {rotation.x * msm2host::kDeg, rotation.y * msm2host::kDeg,
                                 rotation.z * msm2host::kDeg};
        alignas(16) float native[16] = {};
        build(native, radians, 2);
        const msm2host::GVec position{123.5f, -816.25f, 40.0f};
        const auto got = msm2host::cameraFromGta(position, rotation);
        const msm2::Vec3 expected[] = {
            msm2host::toMsm2({-native[0], -native[1], -native[2]}),
            msm2host::toMsm2({native[8], native[9], native[10]}),
            msm2host::toMsm2({native[4], native[5], native[6]}), msm2host::toMsm2(position)};
        for (unsigned row = 0; row < 4; ++row) {
            const float a[] = {got.r[row].x, got.r[row].y, got.r[row].z, got.r[row].w};
            const float b[] = {expected[row].x, expected[row].y, expected[row].z, row == 3 ? 1.0f : 0.0f};
            for (unsigned lane = 0; lane < 4; ++lane) {
                ++checks;
                if (std::bit_cast<uint32_t>(a[lane]) != std::bit_cast<uint32_t>(b[lane])) {
                    if (++bad <= 5) std::printf("case %u row %u lane %u: %a != %a\n", i, row, lane, a[lane], b[lane]);
                }
            }
        }
        // The previous world-up reconstruction must fail on rolled inputs.
        const auto flat = msm2host::cameraFromGta(position, {rotation.x, 0, rotation.z});
        if (std::fabs(flat.r[1].x - got.r[1].x) + std::fabs(flat.r[1].y - got.r[1].y) +
            std::fabs(flat.r[1].z - got.r[1].z) > 0.01f) ++rollMutation;
    }
    std::printf("camera seed: 100025 cases, %u words, %u mismatches; roll omission caught %u cases\n",
                checks, bad, rollMutation);
    return bad || rollMutation < 90000;
}
