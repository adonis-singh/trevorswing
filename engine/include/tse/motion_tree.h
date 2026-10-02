// GTA's motion-tree nodes in GTA's layout, built by the engine for the compose job (tse::compose::runJob, job +0x20
// the root). Fields as the walker 0x22dab30 and its node switch 0x22db0f0 read them (data/gta-re/decomp): u8 +0xa
// flags (2: the node's output is kept for references, 0x40: the walk starts at the second child), u8 +0xd type, u8
// +0xe disabled (an invalidate is emitted, the children are skipped), u8 +0xf silent (nothing is emitted, the
// children are walked), +0x10 first child, +0x18 next sibling. The walk emits a node's commands after its children's.
#pragma once
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "tse/frame_layout.h"

namespace tse::mt {

struct alignas(16) Node {
    uint8_t b[0xe0]{};
};

enum : uint8_t { kBlend = 5, kAdd = 6, kFilter = 7, kFrame = 9, kClip = 0xf, kReference = 0x15 };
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

// Frame (9): +0x50 a frame object (+0 the buffer, u32 +0x1c its layout's signature, u16 +0x20 its bytes), copied in
// (+0x40 a map when the signatures differ, null here).
inline void frame(Node& n, const void* frameObject) { put(n, 0x50, frameObject); }

inline void children(Node& parent, std::initializer_list<Node*> kids) {
    Node* prev = nullptr;
    for (Node* k : kids) {
        put(prev ? *prev : parent, prev ? 0x18 : 0x10, k);
        prev = k;
    }
}

// The compose job 0x22ddad0's objects for one frame layout, as GTA's ped holds them (values from the held
// compose_job captures): job record +0 the 0xa000-byte record staging, +8 the frame state, +0x10 the layout (+0
// DOFs, +0xc signature, +0x10 count, u16 +0x14..+0x1a counts and bytes), +0x18 the block allocator (+0 base, +8
// free-bit words, u32 +0x18 their count, u8 +0x1c unit shift, u32 +0x20 the unit), +0x20 the root, +0x50 the record
// run after it. Frame state: +0x48 the output (+0x248 the composed frame, +0x280 the block), u16 +0xec/+0xee the
// frame offsets the clips' mover deltas go to (the layout's track 5 and 6 DOFs, 0xffff: none; sampler 0x22dc690),
// flags +0xf1 (skeleton, bounds, float outputs) and +0xf2 (no finish record) clear: the job composes the frame and
// frees its block.
class Composer {
public:
    explicit Composer(const FrameLayout& layout);
    Composer(const Composer&) = delete;
    Composer& operator=(const Composer&) = delete;
    // The frame the tree composes (layout bytes; lanes 0xffffffff where nothing wrote). Valid until the next run.
    const uint8_t* run(const Node& root);
    // A frame object over buffer (layout bytes, 16-aligned) for frame().
    struct alignas(16) FrameObject {
        uint8_t b[0x30]{};
    };
    FrameObject frameObject(const uint8_t* buffer) const;

private:
    struct alignas(16) Record {
        uint8_t b[0xa0]{};
    };
    struct alignas(16) Object {
        uint8_t b[0x300]{};
    };
    struct alignas(64) Unit {  // the allocator's unit, 1 << 13 as GTA's
        uint8_t b[0x2000];
    };
    std::vector<FrameLayout::Entry> dofs_;
    Object job_, state_, output_, layout_, allocator_;
    Record after_;
    std::vector<Record> staging_;
    std::vector<Unit> block_;
    uint64_t freeUnits_ = ~0ull;
    uint32_t signature_;
    uint16_t bytes_;
};

}  // namespace tse::mt
