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

// Read-only view over a whole .tsvol file held in memory.
struct View {
    const Header* header;
    const Record* records;
    const uint32_t* cell_start;
    const uint32_t* cell_items;
    const uint8_t* labels;

    explicit View(const void* file) {
        auto base = static_cast<const uint8_t*>(file);
        header = reinterpret_cast<const Header*>(base);
        records = reinterpret_cast<const Record*>(base + header->records_offset);
        cell_start = reinterpret_cast<const uint32_t*>(base + header->cell_start_offset);
        cell_items = reinterpret_cast<const uint32_t*>(base + header->cell_items_offset);
        labels = base + header->labels_offset;
    }

    // Calls fn(index) once for every volume whose XZ disc lies within `radius` of MSM2-space (x, z), i.e.
    // |center_xz - (x, z)| <= radius + |(hx, hz)|, in increasing index order. `seen` is caller scratch of
    // volume_count bytes, all zero on entry and on return.
    template <class Fn>
    void query(float x, float z, float radius, uint8_t* seen, Fn&& fn) const {
        const Header& h = *header;
        const int nx = int(h.grid_nx), nz = int(h.grid_nz);
        int ix0 = int(__builtin_floorf((x - radius - h.grid_origin_x) / h.grid_cell));
        int ix1 = int(__builtin_floorf((x + radius - h.grid_origin_x) / h.grid_cell));
        int iz0 = int(__builtin_floorf((z - radius - h.grid_origin_z) / h.grid_cell));
        int iz1 = int(__builtin_floorf((z + radius - h.grid_origin_z) / h.grid_cell));
        ix0 = ix0 < 0 ? 0 : ix0;
        iz0 = iz0 < 0 ? 0 : iz0;
        ix1 = ix1 >= nx ? nx - 1 : ix1;
        iz1 = iz1 >= nz ? nz - 1 : iz1;
        uint32_t lo = h.volume_count, hi = 0;
        for (int iz = iz0; iz <= iz1; ++iz)
            for (int ix = ix0; ix <= ix1; ++ix) {
                const uint32_t k = uint32_t(iz * nx + ix);
                for (uint32_t j = cell_start[k]; j < cell_start[k + 1]; ++j) {
                    const uint32_t i = cell_items[j];
                    const Record& r = records[i];
                    const float dx = r.center[0] - x, dz = r.center[2] - z;
                    const float reach = radius + __builtin_sqrtf(r.half_extents[0] * r.half_extents[0] +
                                                                 r.half_extents[2] * r.half_extents[2]);
                    if (!seen[i] && dx * dx + dz * dz <= reach * reach) {
                        seen[i] = 1;
                        lo = i < lo ? i : lo;
                        hi = i > hi ? i : hi;
                    }
                }
            }
        for (uint32_t i = lo; i <= hi && lo < h.volume_count; ++i)
            if (seen[i]) {
                seen[i] = 0;
                fn(i);
            }
    }
};

}  // namespace tsvol
