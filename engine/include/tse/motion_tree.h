// GTA's motion-tree nodes in GTA's layout, built by the engine for the compose job (tse::compose::runJob, job +0x20
// the root). Fields as the walker 0x22dab30 and its node switch 0x22db0f0 read them (data/gta-re/decomp): u8 +0xa
// flags (2: the node's output is kept for references, 0x40: the walk starts at the second child), u8 +0xd type, u8
// +0xe disabled (an invalidate is emitted, the children are skipped), u8 +0xf silent (nothing is emitted, the
// children are walked), +0x10 first child, +0x18 next sibling. The walk emits a node's commands after its children's.
#pragma once
#include <cstdint>
#include <cstring>
#include <initializer_list>

namespace tse::mt {

struct alignas(16) Node {
    uint8_t b[0xe0]{};
};

enum : uint8_t { kBlend = 5, kAdd = 6, kFilter = 7, kClip = 0xf, kReference = 0x15 };
enum : uint8_t { kKeepOutput = 2, kSkipFirstChild = 0x40 };

inline void header(Node& n, uint8_t type, uint8_t flags = 0, bool disabled = false, bool silent = false) {
    n.b[0xa] = flags, n.b[0xd] = type, n.b[0xe] = disabled, n.b[0xf] = silent;
}

template <class T>
void put(Node& n, uint32_t at, T v) {
    std::memcpy(n.b + at, &v, sizeof v);
}

// Blend (5) and Add (6) of the second child's result onto the first's: +0x40 per-DOF weights (an object whose body
// starts at +0x30, null: the weight for every DOF), f32 +0x60 the weight, u8 +0x71 (Blend only) keeps blending above
// 0.999 (compose::blend's +0x38). f32 +0x48 goes to the record's +0x78 (0 in every captured tree).
inline void blend(Node& n, uint8_t type, float weight, bool blendAtFull, const void* weights = nullptr) {
    put(n, 0x40, weights), put(n, 0x60, weight);
    n.b[0x71] = type == kBlend && blendAtFull;
}

// Clip (0xf): +0x40 the clip object (tse::ClipSet::rageClip), f32 +0x6c time, f32 +0x78 delta, +0xd0 the track map
// (body from +0x30), u32 +0xd8 to the sample record's +0x78 (0x80 in every captured clip node).
inline void clip(Node& n, const uint8_t* clip, const uint8_t* trackMap, float time, float delta, uint32_t d8) {
    put(n, 0x40, clip), put(n, 0x6c, time), put(n, 0x78, delta), put(n, 0xd0, trackMap), put(n, 0xd8, d8);
}

// Reference (0x15): +0x50 the node whose kept output it takes (the target is walked here if it has not run yet).
inline void reference(Node& n, const void* target) { put(n, 0x50, target); }

inline void children(Node& parent, std::initializer_list<Node*> kids) {
    Node* prev = nullptr;
    for (Node* k : kids) {
        put(prev ? *prev : parent, prev ? 0x18 : 0x10, k);
        prev = k;
    }
}

}  // namespace tse::mt
