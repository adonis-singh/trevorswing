// Included by every translated unit inside msm2::lifted::code after runtime.h: the host side of the translation.
#pragma once
extern uint64_t gImageBase;
inline uint64_t G(uint64_t rva) { return gImageBase + rva; }
inline uint64_t liftCode(uint64_t p) { return p - gImageBase; }
void liftImport(LiftCpu& c, uint64_t slot, uint64_t entryRsp);
uint8_t* liftTeb();
bool liftForeign(LiftCpu& c, uint64_t site, uint64_t target);
void liftHook(LiftCpu& c, uint64_t rva, uint64_t entryRsp);
// lift.py --hook-bits: bit rva & 7 of byte rva >> 3 marks a hooked function (rvas below kLiftHookRvas).
constexpr uint32_t kLiftHookRvas = 0x8000000;
extern uint8_t liftHookBits[kLiftHookRvas / 8];
