// GTA's frame layout (crFrameData): where each DOF of a pose lives in the flat frame buffer the motion-tree compose
// commands (tse/compose.h) work on. Built as GTA5_Enhanced builds it from a DOF list: 0x1d37fa0 sorts by (track, id)
// and drops repeats, 0x1d381b0 assigns offsets and the signature that track maps and frames are checked against.
#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace tse {

// kind: 0 vector (translation, scale), 1 quaternion, 2 float. track: 0 bone translation, 1 rotation, 2 scale, 5/6
// mover, others facial, IK and expression channels. id: the eAnimBoneTag (bone tag, or 0).
struct FrameDof {
    uint8_t track;
    uint16_t id;
    uint8_t kind;
};

struct FrameLayout {
#pragma pack(push, 1)
    struct Entry {  // GTA's 6-byte record, layout +0
        uint16_t offset, id;
        uint8_t kind, track;
    };
#pragma pack(pop)
    std::vector<Entry> dofs;
    uint32_t signature;                         // +0xc
    uint16_t vectors, quaternions, floats;      // +0x14, +0x16, +0x18
    uint16_t bytes;                             // +0x1a frame bytes
    uint16_t scratch() const { return bytes - 0x10; }  // where tracks the layout lacks are written
};
static_assert(sizeof(FrameLayout::Entry) == 6);

// Fletcher-32 over the words (track << 8 | kind | 0x80, id) per DOF, the sums folded every 180 DOFs (0x1d360e0): the
// signature of a frame layout (DOFs in layout order) and of a crAnimation (+0x1c, its tracks in their order).
uint32_t dofSignature(std::span<const FrameDof> dofs);

// Vectors from offset 0, quaternions from 16 * round4(vectors), floats (4 bytes) from 16 * (round4(vectors) +
// round4(quaternions)); bytes = round16(end of floats) + 0x20.
FrameLayout buildFrameLayout(std::vector<FrameDof> dofs);

// Body of a clip's track map (clip node +0xd0, from +0x30; the header holds +4 the layout signature and +0x18 the
// body bytes): per animation of the clip, its tracks' frame offsets in track order (scratch() for tracks the layout
// lacks), then one scratch() entry; padded with scratch() to a multiple of 8 entries.
std::vector<uint16_t> trackMapBody(const FrameLayout& layout, std::span<const std::vector<FrameDof>> anims);

}  // namespace tse
