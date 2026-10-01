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

void nmStep(uint64_t engine, float dt) { f2116fd0::liftedNmStep(reinterpret_cast<const void*>(engine), dt); }

}  // namespace tse::euphoria
