#include "cwanted.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::ambient {

namespace {

#include "lifted/12c8eb0.inc"

}  // namespace

void cwantedUpdate(uint64_t rsp, uint64_t wanted, uint64_t pos, uint64_t vehicle, uint32_t local) {
    f12c8eb0::liftedWantedUpdate(rsp, reinterpret_cast<const void*>(wanted), reinterpret_cast<const void*>(pos),
                                 reinterpret_cast<const void*>(vehicle), local);
}

}  // namespace tse::ambient
