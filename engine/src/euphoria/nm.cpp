#include "nm.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../core/lifted/runtime.h"

namespace tse::euphoria {

const uint8_t* gTeb = nullptr;

namespace {

#include "2116fd0.inc"

}  // namespace

void nmPreStep(uint64_t engine, float dt) { f2116fd0::liftedNmPreStep(reinterpret_cast<const void*>(engine), dt); }
void nmStep(uint64_t engine, float dt) { f2116fd0::liftedNmStep(reinterpret_cast<const void*>(engine), dt); }
void nmPost(uint64_t inst, uint64_t name, uint64_t params) {
    f2116fd0::liftedNmPost(reinterpret_cast<const void*>(inst), reinterpret_cast<const void*>(name),
                           reinterpret_cast<const void*>(params));
}
void nmIncoming(uint64_t inst, uint64_t skeleton) {
    f2116fd0::liftedNmIncoming(reinterpret_cast<const void*>(inst), reinterpret_cast<const void*>(skeleton));
}

}  // namespace tse::euphoria
