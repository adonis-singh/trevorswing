// Runtime swing-volume file (.tsvol) written by volumes/runtime.py. Little endian, packed.
// Records are MSM2's baked SwingVolumes records (116 bytes) in MSM2 space (Y up, metres).
// Convert GTA world positions/directions with gta_to_msm2 before querying: p_msm2 = R * p_gta + t.
// The grid is ours (uniform XZ cells); MSM2's own volume registry is not documented.
#pragma once
#include <cstdint>

namespace tsvol {

inline constexpr char kMagic[8] = {'T', 'S', 'V', 'O', 'L', 0, 0, 1};

enum Flags : uint32_t {
    kBottomFace = 0x01,   // face 4 (underside) is attachable unless kZFaceOnly is set
    kZFaceOnly = 0x02,    // only face 1 (+Z) is attachable
    kAnchorMode = 0x08,   // lines attach to the anchor point (unused by generated volumes)
    kSixFaces = 0x10,     // side faces two-sided, face 5 (top plane) attachable, unless kZFaceOnly is set
};

#pragma pack(push, 1)
struct Header {
    char magic[8];
    uint32_t version;         // 1
    uint32_t record_size;     // 116
    uint32_t volume_count;
    uint32_t grid_nx, grid_nz;
    uint32_t grid_item_count;
    float gta_to_msm2[3][4];  // [R | t]
    float grid_origin_x, grid_origin_z, grid_cell;
    uint32_t records_offset, cell_start_offset, cell_items_offset, labels_offset;
    uint32_t reserved[5];
};
static_assert(sizeof(Header) == 128);

struct Record {
    float transform[4][4];    // row-vector: rows 0..2 local X, Y, Z axes, row 3 center
    float half_extents[3];
    float center[3];
    float radius;             // |half_extents|
    uint32_t u0;              // 1
    float anchor[3];          // local anchor point, 0
    uint32_t id;              // 0
    uint32_t flags;           // Flags
};
static_assert(sizeof(Record) == 116);
#pragma pack(pop)

// Cell (ix, iz) lists volumes cell_items[cell_start[k] .. cell_start[k + 1]) with k = iz * grid_nx + ix,
// ix = floor((x - grid_origin_x) / grid_cell), iz = floor((z - grid_origin_z) / grid_cell).
// A cell lists every volume whose XZ disc (center, |(hx, hz)|) overlaps it.

}  // namespace tsvol
