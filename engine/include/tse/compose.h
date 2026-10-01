// GTA's motion-tree compose commands, ported from GTA5_Enhanced (machine translations, src/core/lifted/compose.cpp).
// The compose job 0x22ddad0 writes 0xa0-byte command records (0x22dab30) and runs them (0x22d9f50). A frame is a flat
// buffer of 16-byte DOFs (translations, rotations, scales) followed by 4-byte float DOFs; a lane of 0xffffffff is
// an invalid (unanimated) value. Each function runs one command on its record in GTA's layout.
#pragma once
#include <cstdint>

namespace tse::compose {

// 0x22d5b70: +0 frame, +0x70 u32 bytes: every byte 0xff.
void invalidate(const uint8_t* cmd);
// 0x22d56b0: +0 destination, +8 source, +0x18 u8 same layout: copy +0x70 bytes. Otherwise invalidate the destination
// and copy through the map +0x10 (u16 vector counts at +0 and +2, u16 float count at +4; from +0x10 {u16 source
// offset, u16 destination offset} pairs, the vectors in groups of four, then the floats).
void copy(const uint8_t* cmd);
// 0x22d5800: +0 destination (invalidated over +0x70 bytes), +8 map (u16 rotation, translation and scale counts at
// +0, +2, +4; from +0x10 {u16 destination offset, u16 bone} pairs in groups of four), +0x10 bones (0x50 bytes each:
// translation +0, rotation +0x10, scale +0x20).
void fromSkeleton(const uint8_t* cmd);
// 0x22d6a10: +0 destination, +8 source; every destination lane equal to 0xffffffff takes the source's. Counts: u32
// +0x20 and +0x28 vectors, +0x30 floats.
void fillInvalid(const uint8_t* cmd);

}  // namespace tse::compose
