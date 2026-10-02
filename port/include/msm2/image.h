// Spider-Man2.exe v1.131.0.0's data sections (.rdata to .reloc, no code) read from the player's exe into host memory
// and relocated to it. Lifted MSM2 code (re/lift_msm2.py) finds the vtables, constant tables and statically
// initialised globals at base + RVA, as the game does; the code pointers in them are base + RVA as well.
#pragma once
#include <cstdint>
#include <string>

namespace msm2 {

constexpr uint32_t kExeTimestamp = 0x679cb7f5;  // PE TimeDateStamp of v1.131.0.0

// Loads <msm2Dir>/Spider-Man2.exe once per process and returns the base (the address of RVA 0); fatal on another
// exe version.
uint64_t loadImage(const std::string& msm2Dir);

}  // namespace msm2
