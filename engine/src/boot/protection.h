// d8c8c0 -> 3c36f6/17ca536 rewrites native return slots to5906b63 (boot.md).
#pragma once
#include "boot.h"

namespace tse::boot {
// CMP53df036 -> PUSHFQ59629f9; retain initial guest control bits and all six CMP flags.
class ZoneProtectionFlags {
public:
    explicit ZoneProtectionFlags(uint64_t initialProcessorFlags):bits_(initialProcessorFlags) {}
    void compare32(uint32_t left,uint32_t right);
    void push(uint64_t& rsp) const;
    uint64_t value() const {return bits_;}
private:
    uint64_t bits_;
};
struct ProtectionServices {
    // Required physical clock boundaries. Shared SystemTime.LowPart is the
    // cached DWORD read at7ffe0014, not a fresh FILETIME, uptime or event time.
    std::function<uint32_t()> systemTimeLow;
    std::function<uint64_t()> timestampCounter;
    // Actual guard-selected controller, with original full CPU/entry stack.
    // Targets5906b63/1a6db12; caller supplies their canonical translations.
    std::function<void(uint32_t,CallbackRegisters&)> continuation;
    // Required actual PEB address for zone anti-debug paths (GS:60, byte+2).
    // No zero/default process page; owner retains its complete readable storage.
    std::function<uint64_t()> processEnvironmentBlock;
    // Required guest processor state at entry, including nonarithmetic flags.
    // The guard's CMP computes arithmetic flags; no physical host flags or fixed TF.
    std::function<uint64_t()> processorFlags;
};
// Covers the source-audited cold/retained guard paths. Other instructions stop
// explicitly. Preserves self-writes and stale native stack; never executes code.
// Caller owns mapped image, stack and process state, as for runCallback().
void populationCycleEntry(CallbackRegisters&,ProtectionServices&);
// Covers measured cold/retained d90a30 guard paths; unseen clock/PEB branches stop.
// Continuation1a6db12 receives the actual saved outer frame (RSP=rootRSP-0x48).
void populationZoneEntry(CallbackRegisters&,ProtectionServices&);
} // namespace tse::boot
