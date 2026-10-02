#include "nm.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::euphoria {

namespace {

#include "2116fd0.inc"

}  // namespace

void nmPreStep(uint64_t rsp, uint64_t engine, float dt) {
    f2116fd0::liftedNmPreStep(rsp, reinterpret_cast<const void*>(engine), dt);
}
void nmStep(uint64_t rsp, uint64_t engine, float dt) {
    f2116fd0::liftedNmStep(rsp, reinterpret_cast<const void*>(engine), dt);
}
void nmPost(uint64_t rsp, uint64_t inst, uint64_t name, uint64_t params) {
    f2116fd0::liftedNmPost(rsp, reinterpret_cast<const void*>(inst), reinterpret_cast<const void*>(name),
                           reinterpret_cast<const void*>(params));
}
uint64_t nmActivate(uint64_t rsp, uint64_t inst, uint64_t a, uint64_t b, uint64_t c) {
    return f2116fd0::liftedNmActivate(rsp, reinterpret_cast<const void*>(inst), reinterpret_cast<const void*>(a),
                                      reinterpret_cast<const void*>(b), reinterpret_cast<const void*>(c));
}

}  // namespace tse::euphoria
