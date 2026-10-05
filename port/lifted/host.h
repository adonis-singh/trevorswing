// Included by every translated unit inside msm2::lifted::code after runtime.h: the host side of the translation.
#pragma once
extern uint64_t gImageBase;
inline uint64_t G(uint64_t rva) { return gImageBase + rva; }
inline uint64_t liftCode(uint64_t p) { return p - gImageBase; }
void liftImport(LiftCpu& c, uint64_t slot, uint64_t entryRsp);
uint8_t* liftTeb();
bool liftForeign(LiftCpu& c, uint64_t site, uint64_t target);
