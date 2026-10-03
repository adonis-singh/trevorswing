// Host coordinate adapter vs SET_CAM_ROT's matrix builder 0x13d45f0, order 2.
// Like coords.h, trig is host libm: bind only the native cosf/sinf imports to that same boundary.
#include <bit>
#include <cstdio>
#include <cstring>
#include "coords.h"
#include "camera_world.h"
#include "../math/pe.h"

namespace {
__attribute__((ms_abi)) float hostCos(float x) { return std::cos(x); }
__attribute__((ms_abi)) float hostSin(float x) { return std::sin(x); }
__attribute__((ms_abi)) float hostAsin(float x) { return std::asin(x); }
__attribute__((ms_abi)) float hostAtan2(float y, float x) { return std::atan2(y, x); }
__attribute__((ms_abi)) float hostSqrt(float x) { return std::sqrt(x); }

struct EmptyWorld final : msm2host::CameraQueries {
    bool sweep(const msm2::Vec3&, const msm2::Vec3&, float, msm2::camera::SweepSet,
               std::vector<msm2::camera::CollisionHit>& hits) override {
        hits.clear();
        return false;
    }
    bool ray(const msm2::Vec3&, const msm2::Vec3&, msm2::Vec3&) override { return false; }
};

unsigned placementChecks(const char* tuning) {
    using namespace msm2host;
    const auto t = loadCameraTuning(tuning);
    EmptyWorld queries;
    GtaCameraWorld world(t, 0x140000000, queries);
    unsigned bad = 0, words = 0;
    for (unsigned i = 0; i < 64; ++i) {
        const auto actor = msm2::BasisFromDirPos({195.f + i, 29.68f, 933.f}, {0, 0, 1}, {0, 1, 0});
        const auto seed = cameraFromGta({196.f + i, -928.f, 31.5f},
                                       {float(i % 5) * -10, float(i % 7) * 4, float(i * 5)});
        const float fov = 60.f + i;
        auto camera = GtaCameraWorld::place(t, seed, fov, actor, 0);
        // view() must be the host pose even before the first CameraSystem update.
        words += 17;
        if (std::memcmp(&camera.view(), &seed, sizeof seed) ||
            std::bit_cast<uint32_t>(camera.viewFov()) != std::bit_cast<uint32_t>(camera.lensFov())) ++bad;
        unsigned char tracker[0x1000]{};
        msm2::mover::MoverStandard mover{};
        mover.refUp = {0, 1, 0};
        CameraHero hero;
        hero.actor = actor;
        hero.tracker = tracker;
        hero.mover = &mover;
        hero.pivotUp = {0, 1, 0};
        hero.collision = false;
        world.frame(hero, camera);
        camera.targetMode(1, 2);
        camera.cutPush(1);
        camera.systemUpdate(0, world);
        // A newly pushed blend has zero weight: its lens is the seeded source lens.
        ++words;
        if (std::bit_cast<uint32_t>(camera.viewFov()) != std::bit_cast<uint32_t>(fov * 0.0174532925f)) ++bad;
    }
    std::printf("camera placement: 64 prior views/first pushes, %u words, %u mismatches\n", words, bad);
    return bad;
}
}

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    auto image = pe::map(argv[1]);
    // IAT operands at 13d4867 / 13d4874 (cosf / sinf).
    auto cosFn = &hostCos, sinFn = &hostSin;
    std::memcpy(reinterpret_cast<void*>(image.va(0x512265c)), &cosFn, 8);
    std::memcpy(reinterpret_cast<void*>(image.va(0x51226e4)), &sinFn, 8);
    auto asinFn = &hostAsin, sqrtFn = &hostSqrt;
    auto atan2Fn = &hostAtan2;
    // Extractor's CRT imports at22676a /2266f5 /226562.
    std::memcpy(reinterpret_cast<void*>(image.va(0x512262c)), &asinFn, 8);
    std::memcpy(reinterpret_cast<void*>(image.va(0x5122644)), &atan2Fn, 8);
    std::memcpy(reinterpret_cast<void*>(image.va(0x51226fc)), &sqrtFn, 8);
    using Builder = void(__attribute__((ms_abi)) *)(float*, const float*, int);
    auto build = reinterpret_cast<Builder>(image.va(0x13d45f0));
    using Extractor = void(__attribute__((ms_abi)) *)(const float*, float*);
    auto extract = reinterpret_cast<Extractor>(image.va(0x2264d0));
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
        // Also exercise exact vertical, degenerate, scaled and imperfect host bases.
        if (i < 2) {
            native[4] = native[5] = 0; native[6] = i ? -1.0f : 1.0f;
            native[8] = 1; native[9] = native[10] = 0;
        } else if (i == 2) {
            std::memset(native, 0, sizeof native);
        } else if (i % 3 == 0) {
            for (unsigned j = 4; j < 11; ++j) native[j] *= 1.25f;
            native[8] += 0.001f;
        }
        float radiansOut[3];
        extract(native, radiansOut);
        const auto euler = msm2host::camRotation({native[4], native[5], native[6]},
                                                {native[8], native[9], native[10]});
        const float e[] = {euler.x, euler.y, euler.z};
        for (unsigned j = 0; j < 3; ++j) {
            ++checks;
            const float expectedAngle = radiansOut[j] / msm2host::kDeg;
            if (std::bit_cast<uint32_t>(e[j]) != std::bit_cast<uint32_t>(expectedAngle)) {
                if (++bad <= 5) std::printf("extract case %u lane %u: %a != %a\n", i, j, e[j], expectedAngle);
            }
        }
    }
    std::printf("camera seed: 100025 cases, %u words, %u mismatches; roll omission caught %u cases\n",
                checks, bad, rollMutation);
    return bad || rollMutation < 90000 || placementChecks(argv[2]);
}
