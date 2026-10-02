// GTA5_Enhanced.exe's data sections from .rdata to the import table (.rdata, .data and its zero-filled tail, .pdata,
// .tls, .rsrc, .reloc, .idata; no code) and the header page mapped read-write at the exe's preferred base, from the
// player's own exe (1.0.1158.13). Translated GTA code (engine/tools/lift.py) then finds vtables, constant tables and the statically initialised globals at kGtaImageBase + RVA, as the game does;
// the globals GTA's init code sets at runtime are written by the engine systems that own them.
#pragma once
#include <cstdint>
#include <string>

namespace tse {

constexpr uint64_t kGtaImageBase = 0x140000000;
constexpr uint32_t kGtaExeTimestamp = 0x6a4f97f6;  // PE TimeDateStamp of 1.0.1158.13
// MXCSR of GTA's threads (flush-to-zero on, denormals-are-zero off; plugin portcheck read 0x9FBF with sticky
// flags). Translated GTA code runs under it: tiny angular velocities give denormal products.
constexpr unsigned kGtaMxcsr = 0x9f80;

struct GtaImageRange {
    uint64_t lo, hi;
};

// Maps <gtaDir>/GTA5_Enhanced.exe once per process and returns the mapped range; fatal on another exe version or
// when the range is taken.
GtaImageRange mapGtaImage(const std::string& gtaDir);

inline uint64_t gtaAddr(uint64_t rva) { return kGtaImageBase + rva; }

}  // namespace tse
