#include "tse/euphoria.h"
#include "tse/traffic.h"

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

void runPhysics(LiftCpu& cpu,uint64_t target) {
    switch(liftCode(target)) {
    case 0x2116df0:case 0x2116fc0:
        cpu.g[1]=rd<uint64_t>(G(0x4f45dd8)); // Original mov RCX,[4f45dd8],then JMP; no pushed return slot.
        tse::traffic::CallTrafficService(cpu,G(liftCode(target)==0x2116df0?0x2116e00:0x2116fd0),cpu.g[4]);return;
    case 0x2116e00:f2116fd0::f2116e00(cpu);return;
    case 0x2116fd0:f2116fd0::f2116fd0(cpu);return;
    case 0x2112c50:f2116fd0::f2112c50(cpu);return;
    case 0x2114060:f2116fd0::f2114060(cpu);return;
    default:liftBadTarget(0,liftCode(target));
    }
}

void runTask(LiftCpu& cpu) { f2116fd0::f141e20(cpu); }
void runWorker(LiftCpu& cpu, uint64_t target) {
    switch(liftCode(target)) {
    case 0x21b5660: f2116fd0::f21b5660(cpu); return;
    case 0x21b8bd0: f2116fd0::f21b8bd0(cpu); return;
    case 0x21b9770: f2116fd0::f21b9770(cpu); return;
    default: liftBadTarget(0x141e37,liftCode(target));
    }
}

}  // namespace tse::euphoria
