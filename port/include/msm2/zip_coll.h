// Collision query results as read by the web-zip code (Physics collision API, docs/re/webzip.md section 3).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::zip {

// First hit record of a collision query result (the game's result holds an array; only hit 0 is read).
struct HitRecord {
  uint8_t u00[4];
  uint32_t flags;         // +0x04 (0x2bf1880)
  uint32_t ent;           // +0x08 entity handle (24 bits) and a table tag in the top byte
  uint8_t u0c[0x18 - 0x0c];
  Vec3 pos;               // +0x18 (0x2bf1a40)
  uint8_t u24[0x40 - 0x24];
};
static_assert(offsetof(HitRecord, pos) == 0x18 && sizeof(HitRecord) == 0x40);

}  // namespace msm2::zip
