// The CreateSound init params fields the ambient code writes (offset, size); +0xaa only bit 0. The position's w lane
// +0xc is left unset (the river shore lines copy it from uninitialised stack).
#pragma once
#include <cstdint>

namespace ambient_oracle {

constexpr struct {
    uint8_t off, size;
} kInitFields[] = {{0x00, 8}, {0x08, 4}, {0x10, 4}, {0x18, 4}, {0x20, 4}, {0x28, 4}, {0x30, 7}, {0x37, 4},
                   {0x3c, 8}, {0x44, 1}, {0x48, 4}, {0x4c, 8}, {0x54, 4}, {0x58, 4}, {0x5c, 4}, {0x60, 4},
                   {0x64, 4}, {0x68, 4}, {0x6c, 4}, {0x70, 4}, {0x74, 8}, {0x80, 4}, {0x88, 8}, {0x90, 8},
                   {0x98, 8}, {0xa0, 4}, {0xa4, 2}, {0xa6, 4}};
constexpr uint8_t kInitFlagsOffset = 0xaa;

}  // namespace ambient_oracle
