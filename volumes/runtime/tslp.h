// Runtime ledge-path file (.tslp) written by volumes/gen_ledgepaths.py. Little endian, packed. MSM2 space (Y up,
// metres); convert GTA positions with gta_to_msm2 before querying: p_msm2 = R * p_gta + t.
// Paths carry MSM2's LedgePath component values (flags +0x78, material +0x82, flags2 +0x86, perch type +0x87;
// volumes/MSM2_LEDGEPATHS.md). The file also embeds the same paths as an MSM2 LedgePaths asset body (DAT1).
// The grid is ours (uniform XZ cells), as in tsvol.h.
#pragma once
#include <cstdint>

namespace tslp {

inline constexpr char kMagic[8] = {'T', 'S', 'L', 'P', 0, 0, 0, 1};

enum Label : uint8_t { kRoofEdge = 0, kPolePerch = 1, kLightPerch = 2, kRoofPerch = 3, kPropLedge = 4, kRailing = 5 };

// LedgePath component +0x78 bits used by the generated paths (full list in MSM2_LEDGEPATHS.md).
enum Flags : uint64_t {
    kLedge = 1ull << 0,               // InteractType 1-4
    kDoubleSided = 1ull << 2,
    kBackSideTargetable = 1ull << 3,
    kInteract1 = 1ull << 5,           // InteractType 1 or 3
    kHasPerchType = 1ull << 6,
    kBeamWalk = 1ull << 7,            // PerchType 2 or 3 without DisableBeamWalk
    kDisablePointLaunch = 1ull << 15, // point launch "ledge branch" bit (docs/re/pointlaunch.md)
    kPriorityLedge = 1ull << 20,
    kUseForLoading = 1ull << 26,
};

#pragma pack(push, 1)
struct Header {
    char magic[8];
    uint32_t version;           // 1
    uint32_t path_record_size;  // 56
    uint32_t path_count, point_count;
    uint32_t grid_nx, grid_nz, grid_item_count;
    float gta_to_msm2[3][4];    // [R | t]
    float grid_origin_x, grid_origin_z, grid_cell;
    uint32_t paths_offset, points_offset, cell_start_offset, cell_items_offset;
    uint32_t dat1_offset, dat1_size;  // MSM2 LedgePaths asset body, same path order
    uint32_t reserved[2];
};
static_assert(sizeof(Header) == 128);

struct Path {
    uint64_t actor_id;          // entry +0x40
    uint64_t flags;             // component +0x78
    uint32_t first_point, point_count;
    uint16_t material;          // component +0x82
    uint8_t flags2;             // component +0x86 (the loader ORs in 0x80)
    uint8_t perch_type;         // component +0x87: 3 roof edge / beam, 4 point perch, 1 street-light perch
    uint8_t looping;
    uint8_t label;              // Label
    uint16_t pad0;
    float center[3];            // XZ bounding circle centre, y = mean point height
    float radius;               // XZ bounding circle radius
    float length;
    uint32_t pad1;
};
static_assert(sizeof(Path) == 56);

struct Point {
    float pos[3];               // MSM2 world space
    float up[3];
};
static_assert(sizeof(Point) == 24);
#pragma pack(pop)

struct Closest {
    float pos[3];               // closest point on the path
    float tangent[3];           // unit direction of the segment it lies on
    float dist2;                // squared distance to the query point
    uint32_t segment;           // segment index (from point segment to point segment + 1, wrapping when looping)
};

// Read-only view over a whole .tslp file held in memory.
struct View {
    const Header* header;
    const Path* paths;
    const Point* points;
    const uint32_t* cell_start;
    const uint32_t* cell_items;

    explicit View(const void* file) {
        auto base = static_cast<const uint8_t*>(file);
        header = reinterpret_cast<const Header*>(base);
        paths = reinterpret_cast<const Path*>(base + header->paths_offset);
        points = reinterpret_cast<const Point*>(base + header->points_offset);
        cell_start = reinterpret_cast<const uint32_t*>(base + header->cell_start_offset);
        cell_items = reinterpret_cast<const uint32_t*>(base + header->cell_items_offset);
    }

    // Calls fn(index) once for every path whose XZ circle lies within `radius` of (x, z), i.e.
    // |center_xz - (x, z)| <= radius + path.radius, in increasing index order. `seen` is caller scratch of
    // path_count bytes, all zero on entry and on return.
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
        uint32_t lo = h.path_count, hi = 0;
        for (int iz = iz0; iz <= iz1; ++iz)
            for (int ix = ix0; ix <= ix1; ++ix) {
                const uint32_t k = uint32_t(iz * nx + ix);
                for (uint32_t j = cell_start[k]; j < cell_start[k + 1]; ++j) {
                    const uint32_t i = cell_items[j];
                    const Path& p = paths[i];
                    const float dx = p.center[0] - x, dz = p.center[2] - z, reach = radius + p.radius;
                    if (!seen[i] && dx * dx + dz * dz <= reach * reach) {
                        seen[i] = 1;
                        lo = i < lo ? i : lo;
                        hi = i > hi ? i : hi;
                    }
                }
            }
        for (uint32_t i = lo; i <= hi && lo < h.path_count; ++i)
            if (seen[i]) {
                seen[i] = 0;
                fn(i);
            }
    }

    // Closest point of path i to q (3D), over its linear segments.
    Closest closest(uint32_t i, const float q[3]) const {
        const Path& p = paths[i];
        const Point* pt = points + p.first_point;
        const uint32_t nseg = p.looping ? p.point_count : p.point_count - 1;
        Closest best{};
        best.dist2 = 3.4e38f;
        for (uint32_t s = 0; s < nseg; ++s) {
            const float* a = pt[s].pos;
            const float* b = pt[(s + 1) % p.point_count].pos;
            const float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
            const float dd = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
            float t = dd > 0.f ? ((q[0] - a[0]) * d[0] + (q[1] - a[1]) * d[1] + (q[2] - a[2]) * d[2]) / dd : 0.f;
            t = t < 0.f ? 0.f : (t > 1.f ? 1.f : t);
            const float c[3] = {a[0] + t * d[0], a[1] + t * d[1], a[2] + t * d[2]};
            const float e[3] = {q[0] - c[0], q[1] - c[1], q[2] - c[2]};
            const float e2 = e[0] * e[0] + e[1] * e[1] + e[2] * e[2];
            if (e2 < best.dist2) {
                const float inv = dd > 0.f ? 1.f / __builtin_sqrtf(dd) : 0.f;
                best = {{c[0], c[1], c[2]}, {d[0] * inv, d[1] * inv, d[2] * inv}, e2, s};
            }
        }
        return best;
    }
};

}  // namespace tslp
