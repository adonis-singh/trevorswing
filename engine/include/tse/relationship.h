// GTA V relationship groups (CRelationshipGroup, GTA5_Enhanced 1.0.1158.13): each group's relation to every other
// group by that group's index. docs/re-gta/wanted.md.
#pragma once

#include <cstddef>
#include <cstdint>

namespace tse::ambient {

struct RelationshipGroup {
    uint8_t unk0[0x14];
    uint32_t hash;            // 0x14
    uint8_t relation[300];    // 0x18: to the group with that index, 0xff none (4 is how the police see a wanted player)
    uint8_t count[8];         // 0x144: how many groups this one has each relation to
    uint16_t index;           // 0x14c
    uint8_t unk14e[2];
};
static_assert(offsetof(RelationshipGroup, relation) == 0x18 && offsetof(RelationshipGroup, count) == 0x144 &&
              offsetof(RelationshipGroup, index) == 0x14c);

// 0x10ae470
inline void setRelation(RelationshipGroup& g, int32_t relation, const RelationshipGroup& other) {
    uint8_t& r = g.relation[other.index];
    if (r != 0xff) g.count[r]--;
    r = static_cast<uint8_t>(relation);
    if (relation != 0xff) g.count[relation]++;
}

// 0x10ae4b0
inline void clearRelation(RelationshipGroup& g, const RelationshipGroup& other) {
    uint8_t& r = g.relation[other.index];
    if (r != 0xff) g.count[r]--;
    r = 0xff;
}

}  // namespace tse::ambient
