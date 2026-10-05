// Host coordinate adapter vs SET_CAM_ROT's matrix builder 0x13d45f0, order 2.
// Like coords.h, trig is host libm: bind only the native cosf/sinf imports to that same boundary.
#include <bit>
#include <cstdio>
#include <cstring>
#include "coords.h"
#include "camera_world.h"
#include "gta_camera.h"
#include "../math/pe.h"
#include "oracle.h"

namespace {
__attribute__((ms_abi)) float hostCos(float x) { return std::cos(x); }
__attribute__((ms_abi)) float hostSin(float x) { return std::sin(x); }
__attribute__((ms_abi)) float hostAsin(float x) { return std::asin(x); }
__attribute__((ms_abi)) float hostAtan2(float y, float x) { return std::atan2(y, x); }
__attribute__((ms_abi)) float hostSqrt(float x) { return std::sqrt(x); }
__attribute__((ms_abi)) void* noCameraObject(void*) { return nullptr; }
__attribute__((ms_abi)) void noNodeRelease() {}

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
    // MSM2's mode 1 lens whatever GTA's camera: the block FOV (degrees) times Output 0xf7be60's 0x3c8efa35, which
    // Camera_SetFov 0x2983b20 stores as it is inside (1e-4, pi).
    const float lens = t.m1_cfg.fov * std::bit_cast<float>(0x3c8efa35u);
    unsigned bad = 0, words = 0;
    for (unsigned i = 0; i < 64; ++i) {
        const auto actor = msm2::BasisFromDirPos({195.f + i, 29.68f, 933.f}, {0, 0, 1}, {0, 1, 0});
        const auto seed = cameraFromGta({196.f + i, -928.f, 31.5f},
                                       {float(i % 5) * -10, float(i % 7) * 4, float(i * 5)});
        auto camera = GtaCameraWorld::place(t, seed, actor, 0);
        // view() must be the host pose even before the first CameraSystem update, with MSM2's lens.
        words += 18;
        if (std::memcmp(&camera.view(), &seed, sizeof seed) ||
            std::bit_cast<uint32_t>(camera.viewFov()) != std::bit_cast<uint32_t>(lens) ||
            std::bit_cast<uint32_t>(camera.lensFov()) != std::bit_cast<uint32_t>(lens)) ++bad;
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
        // A newly pushed blend has zero weight: its lens is the placed source lens.
        ++words;
        if (std::bit_cast<uint32_t>(camera.viewFov()) != std::bit_cast<uint32_t>(lens)) ++bad;
    }
    std::printf("camera placement: 64 prior views/first pushes, %u words, %u mismatches\n", words, bad);
    return bad;
}

unsigned activationChecks(const char* tuning) {
    using namespace msm2host;
    auto& original = ts::Oracle::get();
    // Native node focus/release services have no readers or owners in this controlled host layer.
    original.exe.patch_jump(0x2d40a60, reinterpret_cast<const void*>(&noNodeRelease));
    original.exe.patch_jump(0x2984f10, reinterpret_cast<const void*>(&noNodeRelease));
    original.exe.patch_jump(0x312b540, reinterpret_cast<const void*>(&noNodeRelease));
    const auto nativeUpdate = original.fn<void(__attribute__((ms_abi)) *)(void*, cam::CameraNode*, void*, cam::CameraNode*)>(0x2987f60);
    void* vt[8]{};
    vt[2] = reinterpret_cast<void*>(&noCameraObject);
    const auto t = loadCameraTuning(tuning);
    EmptyWorld queries;
    GtaCameraWorld world(t, 0x140000000, queries);
    unsigned bad = 0, words = 0, frames = 0;
    for (unsigned i = 0; i < 64; ++i) {
        const auto actor = msm2::BasisFromDirPos({195.f + i, 29.68f, 933.f}, {0, 0, 1}, {0, 1, 0});
        auto camera = GtaCameraWorld::place(t, cameraFromGta({196.f + i, -928.f, 31.5f}, {-10, 0, 150}), actor, 0);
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
        cam::CameraNode previous{};
        previous.m = previous.pose = cameraFromGta({200.f + i, -918.f, 36.f}, {float(i % 5) * -10, float(i % 7) * 4, float(i * 5)});
        previous.fov = (65.f + i) * kDeg;
        previous.nearZ = 0.05f;
        previous.farZ = 10000;
        const float requested = i % 4 == 0 ? -1.f : i % 4 == 1 ? 0.f : i % 4 == 2 ? 0.2f : 1.f;
        camera.mover().turn_vx = 15;
        camera.mover().turn_vy = -22;
        camera.activateFrom(previous, i % 2 ? 0.5f : 0.f, requested, world);
        cam::CameraNode from = previous, to{}, blend{};
        blend.vtable = vt;
        blend.kind = 2;
        blend.from = &from;
        blend.to = &to;
        blend.duration = requested < 0 ? 0.75f : requested;
        blend.type = 0;
        blend.flags = 0x81 | (blend.duration < 1e-4f ? 2 : 0);
        blend.easeIn = blend.easeOut = 1;
        bool done = false;
        for (unsigned frame = 0; frame < 46; ++frame) {
            const float dt = frame == 0 ? 0.f : 1.f / 30;
            camera.systemUpdate(dt, world);
            to.m = camera.matrix();
            to.fov = camera.lensFov();
            if (!done) {
                void* nodes[4] = {&blend};
                unsigned char system[0x60]{};
                void* slots = nodes;
                std::memcpy(system, &slots, sizeof slots);
                unsigned char layer[0x10]{};
                blend.dt = dt;
                nativeUpdate(system, &blend, layer, nullptr);
                done = nodes[0] == &to;
            }
            const auto& expected = done ? to : blend;
            words += 17;
            ++frames;
            if (std::memcmp(&camera.view(), &expected.m, sizeof expected.m) ||
                std::bit_cast<uint32_t>(camera.viewFov()) != std::bit_cast<uint32_t>(expected.fov) ||
                camera.blending() == done) ++bad;
            if (frame == 0 && (camera.mover().turn_vx != 0 || camera.mover().turn_vy != 0)) ++bad;
            // A world blend retains its source while the new camera continues moving.
            camera.matrixState().r[3].x += 0.05f;
            camera.matrixState().r[3].z -= 0.03f;
        }
    }
    std::printf("external camera activation: 64 lifecycles/%u frames, %u native view words, %u mismatches\n", frames, words, bad);
    return bad;
}

unsigned handbackChecks(const pe::Image& image) {
    using namespace msm2host;
    alignas(16) unsigned char director[0x900]{}, camera[0x700]{}, metadata[0x900]{};
    uintptr_t vt[80]{};
    vt[51] = image.va(0x1cbe50);
    vt[52] = image.va(0x2144d0);
    auto put = [](void* p, size_t off, auto value) { std::memcpy(static_cast<unsigned char*>(p) + off, &value, sizeof value); };
    put(reinterpret_cast<void*>(image.va(0x2e97778)), 0, reinterpret_cast<uintptr_t>(director));
    put(director, 0x3c0, reinterpret_cast<uintptr_t>(camera));
    put(camera, 0, reinterpret_cast<uintptr_t>(vt));
    put(camera, 0x230, reinterpret_cast<uintptr_t>(metadata));
    put(camera, 0x540, reinterpret_cast<uintptr_t>(metadata));
    camera[0x678] = 0x40; // Captured FollowPed camera uses its blended native pitch metadata.
    unsigned bad = 0, checks = 0, wrong = 0;
    const auto setPitch = reinterpret_cast<void(__attribute__((ms_abi)) *)(void*)>(image.va(0x1be0350));
    for (unsigned i = 0; i < 10000; ++i) {
        const float desired = -0.9f + float(i % 100) * 0.018f;
        const float sourceBias = -15.f + float(i % 101) * 0.3f;
        put(camera, 0x56c, sourceBias);
        const float zoom = float(i % 5) * 0.25f;
        const float alternateBias = 5.f;
        metadata[0x64] = i % 2;
        put(camera, 0x254, zoom);
        put(camera, 0x584, alternateBias);
        const float expectedBias = i % 2 ? (zoom * (alternateBias - sourceBias) + sourceBias) * kDeg : sourceBias * kDeg;
        const auto bias = gameplayPitchBias(image.base);
        ++checks;
        if (!bias || std::bit_cast<uint32_t>(*bias) != std::bit_cast<uint32_t>(expectedBias)) { ++bad; continue; }
        alignas(16) unsigned char args[16]{}, context[0x20]{};
        put(args, 0, (desired - *bias) * 57.2957795f);
        put(args, 8, 1.f);
        put(context, 0x10, reinterpret_cast<uintptr_t>(args));
        setPitch(context);
        float nativeInput;
        std::memcpy(&nativeInput, director + 0x68c, 4);
        ++checks;
        if (std::fabs((nativeInput + *bias) - desired) > 2e-7f || director[0x6c9] != 1) ++bad;
        if (std::fabs((desired + *bias) - desired) > 0.001f) ++wrong;
    }
    vt[51] = image.va(0x1cbe50) + 1;
    ++checks;
    if (gameplayPitchBias(image.base)) ++bad;
    put(camera, 0, uintptr_t(0));
    ++checks;
    if (gameplayPitchBias(image.base)) ++bad;
    put(director, 0x3c0, uintptr_t(0));
    ++checks;
    if (gameplayPitchBias(image.base)) ++bad;
    ++checks;
    if (gameplayPitchBias(0)) ++bad;
    put(reinterpret_cast<void*>(image.va(0x2e97778)), 0, uintptr_t(0));
    ++checks;
    if (gameplayPitchBias(image.base)) ++bad;
    std::printf("GTA handback pitch: %u native query/set checks, %u mismatches; absolute-input error caught %u cases\n", checks, bad, wrong);
    return bad || wrong < 9000;
}
}

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    // MSM2's oracle also uses its preferred 0x140000000 base in the activation checks below.
    auto image = pe::map(argv[1], 0x600000000);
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
    return bad || rollMutation < 90000 || handbackChecks(image) || placementChecks(argv[2]) || activationChecks(argv[2]);
}
