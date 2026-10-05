// The translated program's runtime: the module base, and the platform the translation calls out to.
#include "msm2/lifted.h"
#include <stdexcept>

namespace msm2::lifted {
namespace {
Platform* platform = nullptr;
Platform& Bound() {
    if (!platform) throw std::logic_error("MSM2 translated code runs without a bound platform");
    return *platform;
}
}  // namespace
namespace code {
uint64_t gImageBase = 0;
#include "host.h"
void liftImport(LiftCpu& c, uint64_t slot, uint64_t entryRsp) {Bound().Import(c, uint32_t(slot), entryRsp);}
uint8_t* liftTeb() {return Bound().Teb();}
bool liftForeign(LiftCpu& c, uint64_t site, uint64_t target) {return Bound().Foreign(c, site, target + gImageBase);}
void liftBadTarget(uint64_t site, uint64_t target) {Bound().BadTarget(site, target + gImageBase);}
void liftUnreached(uint64_t rva) {Bound().BadTarget(rva, 0);}
void liftCpuid(uint64_t* g) {Bound().Cpuid(g);}
uint64_t liftRdtsc() {return Bound().Rdtsc();}
uint32_t liftTimeGetTime() {throw std::logic_error("timeGetTime is an import here");}
namespace f5067fd4 {
void liftDispatch(LiftCpu& c, uint64_t site, uint64_t target);
uint32_t programEntry(uint64_t a_rsp);
}  // namespace f5067fd4
}  // namespace code
void Bind(Platform& p, uint64_t imageBase) {platform = &p;code::gImageBase = imageBase;}
void Call(Cpu& c, uint32_t rva) {code::f5067fd4::liftDispatch(c, 0, rva);}
uint32_t RunEntry(uint64_t entryRsp) {return code::f5067fd4::programEntry(entryRsp);}
}  // namespace msm2::lifted
