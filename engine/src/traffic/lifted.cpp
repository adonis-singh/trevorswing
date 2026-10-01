// GTA traffic AI functions translated instruction by instruction (lifted/*.inc, regenerate with
// engine/tools/traffic/lift.sh). They run on GTA-layout objects (CVehicle images, the task tree, CPathFind); the
// statements in the translations call the functions below for virtual calls and CRT imports.
#include <immintrin.h>

#include <cstdint>
#include <cstring>

#include "msm2/math.h"
#include "tse/traffic.h"

#include "../core/lifted/runtime.h"

namespace tse::traffic {

alignas(16) uint8_t gd4426e10[kPathFindImageSize], gd43e18e0[0x80 * 0x890], gd43dfe90[0x10], gd43e10b0[0x10],
    gd2a7dd30[0x10], gd481dc00[0x200];

namespace {

constexpr uint64_t kGtaBase = 0x140000000;

uint64_t vtableOf(uint64_t task) { return rd<uint64_t>(task) - kGtaBase; }

// Task vtable slot 0x240: the node list the task drives (CTaskVehicleCruiseNew 0xfdcb80: route search +0xe8).
uint64_t taskNodeList(uint64_t task) {
    switch (vtableOf(task)) {
        case 0x2648950: {
            uint64_t h = rd<uint64_t>(task + 0x108);
            return h ? h + 0xe8 : 0;
        }
        case 0x264ae10: case 0x264b0c0: case 0x2648f40: case 0x264a300: return 0;
    }
    __builtin_trap();
}

// Task vtable slot 0x250: the follow-route helper (CTaskVehicleCruiseNew 0xf4210: +0x120).
uint64_t taskFollowRoute(uint64_t task) {
    switch (vtableOf(task)) {
        case 0x2648950: return task + 0x120;
        case 0x264ae10: case 0x264b0c0: case 0x2648f40: case 0x264a300: return 0;
    }
    __builtin_trap();
}

float crtSqrtf(float x) { return msm2::crt_sqrtf(x); }
float crtCosf(float x) { return msm2::crt_cosf(x); }
float crtSinf(float x) { return msm2::crt_sinf(x); }
float crtAtan2f(float y, float x) { return msm2::crt_atan2f(y, x); }

#include "lifted/1621d30.inc"

}  // namespace

void InitGlobals(const paths::PathFind& pf) {
    std::memset(gd4426e10, 0, sizeof gd4426e10);
    std::memcpy(gd4426e10 + 0x1640, pf.regions, 0x400 * sizeof(void*));
    uint32_t none = paths::kNoNode;
    std::memcpy(gd4426e10 + 0x4f64, &none, 4);
    std::memset(gd43e18e0, 0, sizeof gd43e18e0);
    std::memset(gd43dfe90, 0, sizeof gd43dfe90);
    gd43e10b0[0] = pf.lanes4m;
    uint32_t dd30 = 0x00010f0a;  // value in the runtime dump
    std::memcpy(gd2a7dd30, &dd30, 4);
    uint32_t sign = 0xffffffff, one[4] = {0x3f800000, 0, 0, 0}, eps = 0x358637bd;
    std::memcpy(gd481dc00 + 0x74, &sign, 4);
    std::memcpy(gd481dc00 + 0x130, one, 16);
    for (int k = 0; k < 3; k++) std::memcpy(gd481dc00 + 0x180 + 4 * k, &eps, 4);
}

void FollowRouteBuild(uint64_t helper, uint64_t vehicle, uint64_t nodeList, bool p4, uint64_t laneChange, bool p6) {
    f1621d30::liftedFollowRouteBuild(reinterpret_cast<const void*>(helper), reinterpret_cast<const void*>(vehicle),
                                     reinterpret_cast<const void*>(nodeList), p4,
                                     reinterpret_cast<const void*>(laneChange),
                                     reinterpret_cast<const void*>(uint64_t(p6)));
}

}  // namespace tse::traffic
