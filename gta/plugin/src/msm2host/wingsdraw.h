// MSM2's web wings on Trevor: the wings mesh MSM2 spawns while the tracker shows them (hero_spiderman_webwings, Peter's
// look hero_spiderman_webwings_advanced), from data/gta/tuning/webwings.tww (gta/plugin/tools/webwings.py). Each vertex
// is skinned on Trevor's bones through the segment frames the file names; each textured piece of a triangle is one
// GRAPHICS::DRAW_POLY in its colour and alpha (strands opaque white, the cells between them translucent), wound to face
// the eye (script polygons are one-sided and unlit).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "coords.h"

namespace msm2host {

class WingsDrawer {
 public:
    explicit WingsDrawer(const std::string& path);
    // Draws the wings on ped p; eye in GTA world. Returns the triangles submitted (every piece, one each).
    uint32_t draw(int ped, const GVec& eye);
    uint32_t pieces() const { return uint32_t(pieces_.size()); }
    GVec centre() const;  // mean of the last draw's skinned vertices

 private:
    struct Segment {
        uint16_t origin, end, ref;  // GTA bone tags
    };
    struct Influence {
        uint8_t segment;
        float weight, x, y, z;  // x in units of the segment's length, y and z in metres
    };
    struct Piece {
        uint16_t tri;
        float b[3][2];  // barycentric (b1, b2) of each corner
        uint8_t rgba[4];
    };
    std::vector<Segment> segments_;
    std::vector<std::vector<Influence>> verts_;
    std::vector<uint16_t> tris_;
    std::vector<Piece> pieces_;
    std::vector<GVec> skinned_;
};

}  // namespace msm2host
