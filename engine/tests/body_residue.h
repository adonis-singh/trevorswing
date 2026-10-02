// Call.residue (held_step.h) of an articulated body (docs/re-gta/ragdoll.md: +0 type, +0x88 its u8 link count;
// +0x10 + 8i link i; +0xc8 + 8k joint k, +0x10 its type, +0x15 there the kind): the w lanes of the links' and joints'
// three-lane rows. 0x1ca5850 copies the unwritten w lanes of its stack array into each joint's inertia block
// (+0xe0..+0x130), and the solver carries them into the other rows' w lanes: in the original they are stack bytes
// Wine ucrtbase's float math left (0xffffffff in the game), in the translation, whose CRT math runs on the host stack,
// other bytes. Not in the lists: the rows with four lanes of data (joint axes +0x180..+0x1bc, three-axis frames
// +0x290..+0x2e4 and muscles +0x410.., one-axis muscle +0x1fc). --poison on the ragdoll captures: nothing else reads
// them.
#pragma once

#include "held_step.h"

inline held::Residue bodyResidue(const std::function<uint64_t(uint64_t)>& q, uint64_t body) {
    held::Residue words;
    auto lanes = [&](uint64_t base, uint64_t first, uint64_t last, const char* what) {
        for (uint64_t off = first; off <= last; off += 0x10) words.push_back({base + off, what});
    };
    const unsigned links = q(q(body) + 0x88) & 0xff;
    for (unsigned i = 0; i < links; i++) lanes(q(body + 0x10 + 8 * i), 0xac, 0xcc, "link row");
    for (unsigned k = 0; k + 1 < links; k++) {
        const uint64_t joint = q(body + 0xc8 + 8 * k);
        lanes(joint, 0x5c, 0x16c, "joint row");
        const unsigned kind = (q(q(joint + 0x10) + 0x10) >> 40) & 0xff;
        if (kind == 0) {
            lanes(joint, 0x1ac, 0x1ac, "one-axis joint row");
            lanes(joint, 0x1cc, 0x1cc, "one-axis joint row");
        } else if (kind == 1) {
            lanes(joint, 0x1cc, 0x27c, "three-axis joint row");
            lanes(joint, 0x2fc, 0x40c, "three-axis joint row");
        }
    }
    return words;
}
