#include "cwanted.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::ambient {

namespace {

#include "lifted/12c8eb0.inc"

}  // namespace

void cwantedUpdate(uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9) {
    f12c8eb0::liftedWantedUpdate(rsp, rcx, rdx, r8, r9);
}
void cwantedLevelFromPoints(uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9) {
    f12c8eb0::liftedWantedLevelFromPoints(rsp, rcx, rdx, r8, r9);
}
void cwantedSpotted(uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9) {
    f12c8eb0::liftedWantedSpotted(rsp, rcx, rdx, r8, r9);
}
void cwantedRaiseLevel(uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9) {
    f12c8eb0::liftedWantedRaiseLevel(rsp, rcx, rdx, r8, r9);
}
void cwantedSetLevel(uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9) {
    f12c8eb0::liftedWantedSetLevel(rsp, rcx, rdx, r8, r9);
}
void cwantedReportCrime(uint64_t rsp, uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9) {
    f12c8eb0::liftedWantedReportCrime(rsp, rcx, rdx, r8, r9);
}

}  // namespace tse::ambient
