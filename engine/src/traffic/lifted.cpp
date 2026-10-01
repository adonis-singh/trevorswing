// GTA traffic AI functions translated instruction by instruction (lifted/*.inc, regenerate with
// engine/tools/traffic/lift.sh). They run on GTA-layout objects (CVehicle images, the task tree, CPathFind) and
// dispatch virtual calls on the GTA function in the slot (liftCode); the statements in the translations call the
// functions below for allocation, the host functions (navmesh, camera, viewport) and CRT imports.
#include <immintrin.h>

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
const paths::PathFind* gPathFind = nullptr;
paths::RouteWorld gRouteWorld;
ProbeStartFn gProbeStart = nullptr;
ProbePollFn gProbePoll = nullptr;
ProbeCancelFn gProbeCancel = nullptr;
NavmeshLoadedFn gNavmeshLoaded = nullptr;
AllocFn gAlloc = nullptr;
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

uint64_t allocAligned(uint64_t size) {
    void* p = std::aligned_alloc(16, (size + 15) & ~uint64_t(15));
    std::memset(p, 0, size);
    return reinterpret_cast<uint64_t>(p);
}

#include "lifted/1621d30.inc"

void followRouteBuild(uint64_t helper, uint64_t vehicle, uint64_t nodeList, uint64_t p4, uint64_t laneChange,
                      uint64_t p6) {
    f1621d30::liftedFollowRouteBuild(reinterpret_cast<const void*>(helper), reinterpret_cast<const void*>(vehicle),
                                     reinterpret_cast<const void*>(nodeList), uint32_t(p4),
                                     reinterpret_cast<const void*>(laneChange), reinterpret_cast<const void*>(p6));
}

#include "lifted/f87830.inc"
#include "lifted/f87c30.inc"
#include "lifted/f87fb0.inc"
#include "lifted/f881d0.inc"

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

uint32_t CruiseState0Enter(uint64_t task) {
    return uint32_t(ff87830::liftedCruiseState0Enter(reinterpret_cast<const void*>(task)));
}
uint32_t CruiseState0Update(uint64_t task) {
    return uint32_t(ff87c30::liftedCruiseState0Update(reinterpret_cast<const void*>(task)));
}

}  // namespace tse::traffic

namespace tse::traffic {
uint32_t CruiseState2Enter(uint64_t task) {
    return uint32_t(ff87fb0::liftedCruiseState2Enter(reinterpret_cast<const void*>(task)));
}
}  // namespace tse::traffic

namespace tse::traffic {
uint32_t CruiseState2Update(uint64_t task) {
    return uint32_t(ff881d0::liftedCruiseState2Update(reinterpret_cast<const void*>(task)));
}
}  // namespace tse::traffic
