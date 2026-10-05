// A translated module's runtime (one per shared library): the module base, and the platform the translation calls out to.
#include "msm2/lifted.h"
#include <stdexcept>

namespace msm2::lifted {
Platform* platform = nullptr;
namespace {
Platform& Bound() {
    if (!platform) throw std::logic_error("MSM2 translated code runs without a bound platform");
    return *platform;
}
}  // namespace
namespace code {
uint64_t gImageBase = 0;
#include "host.h"
uint8_t liftHookBits[kLiftHookRvas / 8] = {};
void liftImport(LiftCpu& c, uint64_t slot, uint64_t entryRsp) {Bound().Import(c, uint32_t(slot), entryRsp);}
uint8_t* liftTeb() {return Bound().Teb();}
bool liftForeign(LiftCpu& c, uint64_t site, uint64_t target) {return Bound().Foreign(c, site, target + gImageBase);}
void liftHook(LiftCpu& c, uint64_t rva, uint64_t entryRsp) {Bound().Hook(c, uint32_t(rva), entryRsp);}
void liftBadTarget(uint64_t site, uint64_t target) {Bound().BadTarget(site, target + gImageBase);}
void liftUnreached(uint64_t rva) {Bound().BadTarget(rva, 0);}
void liftCpuid(uint64_t* g) {Bound().Cpuid(g);}
uint64_t liftRdtsc() {return Bound().Rdtsc();}
uint32_t liftTimeGetTime() {throw std::logic_error("timeGetTime is an import here");}
namespace LIFT_NAMESPACE {  // the module's translation (port/lifted/CMakeLists.txt)
void liftDispatch(LiftCpu& c, uint64_t site, uint64_t target);
}  // namespace LIFT_NAMESPACE
}  // namespace code
}  // namespace msm2::lifted

// The library's entry points (msm2/lifted.h's Bind/Call reach them through dlopen).
extern "C" __attribute__((visibility("default"))) void tse_msm2_lifted_bind(msm2::lifted::Platform* p, uint64_t imageBase) {
    msm2::lifted::platform = p;
    msm2::lifted::code::gImageBase = imageBase;
}
extern "C" __attribute__((visibility("default"))) void tse_msm2_lifted_call(msm2::lifted::Cpu* c, uint32_t rva) {
    msm2::lifted::code::LIFT_NAMESPACE::liftDispatch(*c, 0, rva);
}
extern "C" __attribute__((visibility("default"))) void tse_msm2_lifted_hook(uint32_t rva) {
    if (rva >= msm2::lifted::code::kLiftHookRvas) throw std::logic_error("MSM2 hook beyond the hookable range");
    msm2::lifted::code::liftHookBits[rva >> 3] |= uint8_t(1u << (rva & 7));
}
