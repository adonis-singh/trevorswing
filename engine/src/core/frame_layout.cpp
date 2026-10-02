#include "tse/frame_layout.h"

#include <algorithm>
#include <stdexcept>

namespace tse {

namespace {
uint32_t key(const FrameDof& d) { return uint32_t(d.track) << 16 | d.id; }
uint32_t round4(uint32_t n) { return (n + 3) & ~3u; }
}  // namespace

FrameLayout buildFrameLayout(std::vector<FrameDof> dofs) {
    std::stable_sort(dofs.begin(), dofs.end(), [](const FrameDof& a, const FrameDof& b) { return key(a) < key(b); });
    dofs.erase(std::unique(dofs.begin(), dofs.end(), [](const FrameDof& a, const FrameDof& b) { return key(a) == key(b); }),
               dofs.end());

    FrameLayout l{};
    for (const FrameDof& d : dofs) {
        if (d.kind > 2) throw std::runtime_error("frame layout: DOF kind " + std::to_string(d.kind));
        (d.kind == 0 ? l.vectors : d.kind == 1 ? l.quaternions : l.floats)++;
    }
    const uint32_t quatBase = 16 * round4(l.vectors), floatBase = quatBase + 16 * round4(l.quaternions);
    l.bytes = uint16_t(((floatBase + 4 * l.floats + 15) & ~15u) + 0x20);

    uint32_t next[3] = {0, quatBase, floatBase};
    uint32_t c = 0xffff, s = 0xffff;
    for (size_t i = 0; i < dofs.size(); i++) {
        const FrameDof& d = dofs[i];
        l.dofs.push_back({uint16_t(next[d.kind]), d.id, d.kind, d.track});
        next[d.kind] += d.kind == 2 ? 4 : 16;
        c += (uint32_t(d.track) << 8) + (d.kind | 0x80);
        s += c;
        c += d.id;
        s += c;
        if ((i + 1) % 180 == 0 || i + 1 == dofs.size()) {
            c = (c & 0xffff) + (c >> 16);
            s = (s & 0xffff) + (s >> 16);
        }
    }
    l.signature = (((s << 16) + s) & 0xffff0000u) | ((c & 0xffff) + (c >> 16));
    return l;
}

}  // namespace tse
