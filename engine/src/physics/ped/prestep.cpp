#include <cmath>
#include <cstdint>

#include "../../core/lifted/runtime.h"
#include "pedphys.h"

namespace tse::pedphys {

uint32_t g_3e31acc = 0;
uint8_t g_3e31b2e = 0;

namespace {

uint64_t g_fmodfSlot = 0;  // .idata 0x512268c (fmodf); the calls through it are mapped to std::fmod
#include "1b62070.inc"

}  // namespace

void preStep(uint8_t* ped, float dt, bool calcVel, bool calcAngVel) {
    f1b62070::liftedPreStep(ped, dt, calcVel, calcAngVel);
}

}  // namespace tse::pedphys
