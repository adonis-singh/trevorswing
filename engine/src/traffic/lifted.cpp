// GTA traffic AI functions translated instruction by instruction (lifted/*.inc, regenerate with
// engine/tools/traffic/lift.sh). They run on GTA-layout objects (CVehicle images, the task tree, CPathFind); the
// statements in the translations call the functions below for virtual calls, the route search port and CRT imports.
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
    gd2a7dd30[0x10], gd481dc00[0x400], gd2e97260[0x20], gd47b4130[0x20], gd44c14e0[0x80];
const paths::PathFind* gPathFind = nullptr;
paths::RouteWorld gRouteWorld;
ProbeStartFn gProbeStart = nullptr;
ProbePollFn gProbePoll = nullptr;
ProbeCancelFn gProbeCancel = nullptr;
NavmeshLoadedFn gNavmeshLoaded = nullptr;

constexpr uint64_t kGtaBase = 0x140000000;
constexpr uint64_t kCruiseVt = 0x2648950;

uint64_t liftCode(uint64_t p) { return p - kGtaBase; }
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

uint64_t vtableOf(uint64_t obj) { return rd<uint64_t>(obj) - kGtaBase; }
bool isVehicleTask(uint64_t vt) { return vt == 0x264ae10 || vt == 0x264b0c0 || vt == 0x2648f40 || vt == 0x264a300; }
uint64_t cruiseOnly(uint64_t task) {
    if (vtableOf(task) != kCruiseVt) __builtin_trap();
    return task;
}

// Task vtable slot 0x240: the node list the task drives (CTaskVehicleCruiseNew 0xfdcb80: route search +0xe8).
uint64_t taskNodeList(uint64_t task) {
    uint64_t vt = vtableOf(task);
    if (vt == kCruiseVt) {
        uint64_t h = rd<uint64_t>(task + 0x108);
        return h ? h + 0xe8 : 0;
    }
    if (!isVehicleTask(vt)) __builtin_trap();
    return 0;
}
// Slot 0x250: the follow-route helper (CTaskVehicleCruiseNew 0xf4210: +0x120).
uint64_t taskFollowRoute(uint64_t task) {
    uint64_t vt = vtableOf(task);
    if (vt == kCruiseVt) return task + 0x120;
    if (!isVehicleTask(vt)) __builtin_trap();
    return 0;
}
// Slot 0x90 (0x1bb0 in every vehicle task vtable).
uint64_t taskVf90(uint64_t task) {
    uint64_t vt = vtableOf(task);
    if (vt != kCruiseVt && !isVehicleTask(vt)) __builtin_trap();
    return 0;
}
// CTaskVehicleCruiseNew slots: 0x2a8 search flags (0x32750: wander, start link search), 0x2b8 (0x1bb0), 0x2c0
// preferred node list (0xfdcc10: +0x100), 0x230 target (0xfc06f0: the target entity's position, +0x90 regd ref,
// unless +0xb6 bit 1; else the target coordinates +0xa0).
uint64_t cruiseSearchFlags(uint64_t task) { return cruiseOnly(task), 0xa; }
uint64_t cruiseVf2b8(uint64_t task) { return cruiseOnly(task), 0; }
uint64_t cruisePreferred(uint64_t task) { return rd<uint64_t>(cruiseOnly(task) + 0x100); }
void cruiseTarget(uint64_t task, uint64_t, uint64_t out) {
    uint64_t ent = rd<uint64_t>(cruiseOnly(task) + 0x98);
    uint64_t src = ent && !(rd<uint8_t>(task + 0xb6) & 2) ? ent + 0x90 : task + 0xa0;
    std::memcpy(reinterpret_cast<void*>(out), reinterpret_cast<const void*>(src), 16);
}

paths::RouteSearch& search(uint64_t h) { return *reinterpret_cast<paths::RouteSearch*>(h); }
const float* f4(uint64_t p) { return reinterpret_cast<const float*>(p); }
void routeConstruct(uint64_t h) { paths::RouteSearchConstruct(search(h)); }
void routeStart(uint64_t h, uint64_t start, uint64_t target, uint64_t dir, uint64_t vel, uint32_t flags,
                uint64_t preferred) {
    paths::RouteSearchStart(search(h), f4(start), f4(target), f4(dir), f4(vel), flags,
                            reinterpret_cast<const paths::NodeList*>(preferred));
}
uint64_t routeRun(uint64_t h) {
    std::memcpy(&gRouteWorld.timeMs, gd2e97260 + 8, 4);
    return paths::RouteSearchRun(*gPathFind, *reinterpret_cast<paths::RecentJunctions*>(gd4426e10 + 0x4be8), search(h),
                                 gRouteWorld);
}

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

}  // namespace

void InitGlobals(const paths::PathFind& pf) {
    gPathFind = &pf;
    std::memset(gd4426e10, 0, sizeof gd4426e10);
    std::memcpy(gd4426e10 + 0x1640, pf.regions, 0x400 * sizeof(void*));
    uint32_t none = paths::kNoNode;
    std::memcpy(gd4426e10 + 0x4f64, &none, 4);
    new (gd4426e10 + 0x4be8) paths::RecentJunctions();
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
