// GTA traffic AI functions translated instruction by instruction (lifted/*.inc, regenerate with
// engine/tools/traffic/lift.sh). They run on GTA-layout objects (CVehicle images, the task tree, CPathFind) and
// dispatch virtual calls on the GTA function in the slot (liftCode); the statements in the translations call the
// functions below for allocation, the host functions (navmesh, camera, viewport) and CRT imports.
#include <immintrin.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/math.h"
#include "tse/route_search.h"
#include "tse/traffic.h"

namespace tse::traffic {

#include "../core/lifted/runtime.h"

alignas(16) uint8_t gd4426e10[kPathFindImageSize], gd43e18e0[0x80 * 0x890], gd43dfe90[0x10], gd43e10b0[0x10],
    gd2a7dd30[0x10], gd481dc00[0x400], gd2e97260[0x300], gd47b4130[0x80], gd44c14e0[0xc0], gd29cb210[0x10], gd2e1db70[0x10],
    gd3e31ac0[0x10], gd4a18170[0xc0], gd44357c0[0x1ba0], gd44c1fc0[0x10], gd47a0690[0x10], gd471d3d0[0x10],
    gd47ac740[0x10], gd435f760[0x10], gd512292c[0x10], gd29250c0[0x10], gd42f3950[0x10],
    gd42e40a0[0x10], gd43de120[0x10], gd435f240[0x10], gd4449d10[0x70], gd47125b0[0x2e0], gd4437470[0x10],
    gd47169e0[0x20], gd472daa0[0x10], gd28d2d60[0x10], gd434a950[0x10], gd43ddb00[0x10], gd43ddf10[0x10];
const ImageGlobal kImageGlobals[] = {
    {0x4426e10, gd4426e10, sizeof gd4426e10},
    {0x43e18e0, gd43e18e0, sizeof gd43e18e0},
    {0x43dfe90, gd43dfe90, sizeof gd43dfe90},
    {0x43e10b0, gd43e10b0, sizeof gd43e10b0},
    {0x2a7dd30, gd2a7dd30, sizeof gd2a7dd30},
    {0x481dc00, gd481dc00, sizeof gd481dc00},
    {0x2e97260, gd2e97260, sizeof gd2e97260},
    {0x47b4130, gd47b4130, sizeof gd47b4130},
    {0x44c14e0, gd44c14e0, sizeof gd44c14e0},
    {0x29cb210, gd29cb210, sizeof gd29cb210},
    {0x2e1db70, gd2e1db70, sizeof gd2e1db70},
    {0x3e31ac0, gd3e31ac0, sizeof gd3e31ac0},
    {0x4a18170, gd4a18170, sizeof gd4a18170},
    {0x44357c0, gd44357c0, sizeof gd44357c0},
    {0x44c1fc0, gd44c1fc0, sizeof gd44c1fc0},
    {0x47a0690, gd47a0690, sizeof gd47a0690},
    {0x471d3d0, gd471d3d0, sizeof gd471d3d0},
    {0x47ac740, gd47ac740, sizeof gd47ac740},
    {0x435f760, gd435f760, sizeof gd435f760},
    {0x512292c, gd512292c, sizeof gd512292c},
    {0x29250c0, gd29250c0, sizeof gd29250c0},
    {0x42f3950, gd42f3950, sizeof gd42f3950},
    {0x42e40a0, gd42e40a0, sizeof gd42e40a0},
    {0x43de120, gd43de120, sizeof gd43de120},
    {0x435f240, gd435f240, sizeof gd435f240},
    {0x4449d10, gd4449d10, sizeof gd4449d10},
    {0x47125b0, gd47125b0, sizeof gd47125b0},
    {0x4437470, gd4437470, sizeof gd4437470},
    {0x47169e0, gd47169e0, sizeof gd47169e0},
    {0x472daa0, gd472daa0, sizeof gd472daa0},
    {0x28d2d60, gd28d2d60, sizeof gd28d2d60},
    {0x434a950, gd434a950, sizeof gd434a950},
    {0x43ddb00, gd43ddb00, sizeof gd43ddb00},
    {0x43ddf10, gd43ddf10, sizeof gd43ddf10},
};
const size_t kImageGlobalCount = sizeof kImageGlobals / sizeof *kImageGlobals;
const paths::PathFind* gPathFind = nullptr;
paths::RouteWorld gRouteWorld;
ProbeStartFn gProbeStart = nullptr;
ProbePollFn gProbePoll = nullptr;
ProbeCancelFn gProbeCancel = nullptr;
NavmeshLoadedFn gNavmeshLoaded = nullptr;
AllocFn gAlloc = nullptr, gAllocAligned = nullptr;
DeleteTaskFn gDeleteTask = nullptr;
CameraFrameFn gCameraFrame = nullptr;
SphereVisibleFn gSphereVisible = nullptr;

// Windows TEB for gs operands: +0x58 TLS array, every slot the same zeroed block (thread static-init epoch 0)
alignas(16) uint8_t gTeb[0x60], gTlsBlock[0x1000];
uint8_t* gTlsArray[64];

constexpr uint64_t kGtaBase = 0x140000000;

uint64_t liftCode(uint64_t p) { return p - kGtaBase; }
const uint64_t* gtaVtable(uint64_t rva) { return reinterpret_cast<const uint64_t*>(kGtaBase + rva); }
uint64_t G(uint64_t rva) { return kGtaBase + rva; }
uint64_t crtRand() {
    *gRouteWorld.crtRand = *gRouteWorld.crtRand * 214013u + 2531011u;
    return *gRouteWorld.crtRand >> 16 & 0x7fff;
}
void liftNotTranslated(uint64_t rva) {
    std::fprintf(stderr, "traffic: reached 0x%llx, not translated\n", (unsigned long long)rva);
    std::abort();
}
void liftUnreached(uint64_t rva) {
    std::fprintf(stderr, "traffic: reached 0x%llx, not executed in the trace the translation was made from\n",
                 (unsigned long long)rva);
    std::abort();
}
void liftBadTarget(uint64_t site, uint64_t target) {
    std::fprintf(stderr, "traffic: call at %#llx reached unlifted %#llx\n", (unsigned long long)site,
                 (unsigned long long)target);
    std::abort();
}

float crtSqrtf(float x) { return msm2::crt_sqrtf(x); }
float crtCosf(float x) { return msm2::crt_cosf(x); }
float crtSinf(float x) { return msm2::crt_sinf(x); }
float crtAtan2f(float y, float x) { return msm2::crt_atan2f(y, x); }

namespace {

#include "lifted/1621d30.inc"

void followRouteBuild(uint64_t helper, uint64_t vehicle, uint64_t nodeList, uint64_t p4, uint64_t laneChange,
                      uint64_t p6) {
    f1621d30::liftedFollowRouteBuild(reinterpret_cast<const void*>(helper), reinterpret_cast<const void*>(vehicle),
                                     reinterpret_cast<const void*>(nodeList), uint32_t(p4),
                                     reinterpret_cast<const void*>(laneChange), reinterpret_cast<const void*>(p6));
}

#include "lifted/f87540.inc"
#include "lifted/dd2140.inc"
#include "lifted/f7a350.inc"

}  // namespace

void InitGlobals(const paths::PathFind& pf) {
    gPathFind = &pf;
    std::memset(gd4426e10, 0, sizeof gd4426e10);
    std::memcpy(gd4426e10 + 0x1640, pf.regions, 0x400 * sizeof(void*));
    uint32_t none = paths::kNoNode;
    std::memcpy(gd4426e10 + 0x4f64, &none, 4);
    new (gd4426e10 + 0x4be8) paths::RecentJunctions();
    std::memset(gd4426e10 + 0x5bb0, 0xff, 5000 * 4);
    uint32_t cos4 = 0x3f7f605c;
    std::memcpy(gd4426e10 + 0xa9d0, &cos4, 4);
    gd28d2d60[8] = 1;  // value in the runtime dump
    std::memset(gd43ddb00, 0xff, 4);
    std::memset(gd43e18e0, 0, sizeof gd43e18e0);
    std::memset(gd43dfe90, 0, sizeof gd43dfe90);
    gd43e10b0[0] = pf.lanes4m;
    uint32_t dd30 = 0x00010f0a;  // value in the runtime dump
    std::memcpy(gd2a7dd30, &dd30, 4);
    uint32_t sign = 0xffffffff, one[4] = {0x3f800000, 0, 0, 0}, eps = 0x358637bd;
    std::memcpy(gd481dc00 + 0x74, &sign, 4);
    std::memcpy(gd481dc00 + 0x130, one, 16);
    for (int k = 0; k < 3; k++) std::memcpy(gd481dc00 + 0x180 + 4 * k, &eps, 4);
    uint32_t up[4] = {0, 0, 0x3f800000, 0}, ee8[4] = {0x3f800000, 0, 0x3f000000, 0x3f000000};
    std::memcpy(gd481dc00 + 0x2e0, up, 8);
    std::memcpy(gd481dc00 + 0x2e8, ee8, 16);
    uint32_t stride = 0x40, taskDefault = 0x0540bb62;  // values in the runtime dump
    std::memcpy(gd2e1db70, &stride, 4);
    std::memcpy(gd44c1fc0, &taskDefault, 4);
    uint32_t c1000 = 1000;  // value in the runtime dump
    std::memcpy(gd29250c0 + 4, &c1000, 4);
    const float boundsMin[4] = {-16000, -16000, -1700, -16000}, boundsMax[4] = {16000, 16000, 2700, 16000};
    std::memcpy(gd4449d10, boundsMin, 16), std::memcpy(gd4449d10 + 0x40, boundsMin, 16);
    std::memcpy(gd4449d10 + 0x20, boundsMax, 16), std::memcpy(gd4449d10 + 0x50, boundsMax, 16);
    const float wander[3] = {1783.0f, 3773.0f, 32.0f};
    std::memcpy(gd47b4130 + 0x20, wander, 4), std::memcpy(gd47b4130 + 0x30, wander + 1, 4);
    std::memcpy(gd47b4130 + 0x38, wander + 2, 4);
    float fifth[4] = {0.2f, 0.2f, 0.2f, 0.2f};
    std::memcpy(gd47b4130 + 0x50, fifth, 16);
    for (uint8_t*& slot : gTlsArray) slot = gTlsBlock;
    uint8_t* tls = reinterpret_cast<uint8_t*>(gTlsArray);
    std::memcpy(gTeb + 0x58, &tls, 8);
}

void FollowRouteBuild(uint64_t helper, uint64_t vehicle, uint64_t nodeList, bool p4, uint64_t laneChange, bool p6) {
    followRouteBuild(helper, vehicle, nodeList, p4, laneChange, p6);
}

uint32_t CruiseUpdateFSM(uint64_t task, uint32_t state, uint32_t event) {
    return uint32_t(ff87540::liftedCruiseUpdateFSM(reinterpret_cast<const void*>(task), state, event));
}

void VehicleAIStep(uint64_t vehicle, uint64_t rdx, float dt) {
    fdd2140::liftedVehicleAI(reinterpret_cast<const void*>(vehicle), rdx, dt);
}

void DeferredDrain() { ff7a350::liftedDeferredDrain(); }

}  // namespace tse::traffic
