#include "tse/motion_tree.h"

#include "tse/compose.h"

namespace tse::mt {

namespace {

template <class T>
void at(uint8_t* p, uint32_t off, T v) {
    std::memcpy(p + off, &v, sizeof v);
}

}  // namespace

Composer::Composer(const FrameLayout& layout)
    : dofs_(layout.dofs), staging_(0xa000 / sizeof(Record)), block_(64), signature_(layout.signature),
      bytes_(layout.bytes) {
    uint8_t* L = layout_.b;
    at(L, 0, dofs_.data()), at(L, 0xc, layout.signature), at(L, 0x10, static_cast<uint32_t>(dofs_.size()));
    at(L, 0x14, layout.vectors), at(L, 0x16, layout.quaternions), at(L, 0x18, layout.floats), at(L, 0x1a, layout.bytes);
    uint8_t* A = allocator_.b;
    at(A, 0, block_.data()), at(A, 8, &freeUnits_), at(A, 0x18, 1u), at(A, 0x1c, uint8_t{13});
    at(A, 0x20, static_cast<uint32_t>(sizeof(Unit)));
    at(state_.b, 0x48, output_.b);
    uint16_t mover[2] = {0xffff, 0xffff};  // the mover's translation (track 5) and rotation (track 6), id 0
    for (const FrameLayout::Entry& e : dofs_)
        if ((e.track == 5 || e.track == 6) && e.id == 0) mover[e.track - 5] = e.offset;
    at(state_.b, 0xec, mover[0]), at(state_.b, 0xee, mover[1]);
    at(after_.b, 0x60, uint64_t{0x12280});  // a record that does nothing (tse::compose's runRecord)
    uint8_t* J = job_.b;
    at(J, 0, staging_.data()), at(J, 8, state_.b), at(J, 0x10, layout_.b), at(J, 0x18, allocator_.b);
    at(J, 0x50, after_.b), at(J, 0x70, 0xa000u), J[0x92] = 2;
}

Composer::FrameObject Composer::frameObject(const uint8_t* buffer) const {
    FrameObject f;
    std::memcpy(f.b, &buffer, 8), std::memcpy(f.b + 0x1c, &signature_, 4), std::memcpy(f.b + 0x20, &bytes_, 2);
    return f;
}

const uint8_t* Composer::run(const Node& root) {
    at(job_.b, 0x20, &root);
    compose::runJob(job_.b);
    const uint8_t* frame;
    std::memcpy(&frame, output_.b + 0x248, 8);
    return frame;
}

}  // namespace tse::mt
