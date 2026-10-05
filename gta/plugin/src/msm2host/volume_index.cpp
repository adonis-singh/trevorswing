#include "volume_index.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace msm2host {

bool segmentBox(const tsvol::Record& r, Vec3 a, Vec3 b, float& tOut, Vec3& nOut) {
    Vec3 c{r.center[0], r.center[1], r.center[2]};
    float t0 = 0, t1 = 1;
    Vec3 n{};
    for (int i = 0; i < 3; ++i) {
        Vec3 ax{r.transform[i][0], r.transform[i][1], r.transform[i][2]};
        float o = dot(a - c, ax), d = dot(b - a, ax), h = r.half_extents[i];
        if (std::fabs(d) < 1e-9f) {
            if (o < -h || o > h) return false;
            continue;
        }
        float ta = (-h - o) / d, tb = (h - o) / d;
        Vec3 na = ax * -1.0f;
        if (ta > tb) {
            std::swap(ta, tb);
            na = ax;
        }
        if (ta > t0) {
            t0 = ta;
            n = na;
        }
        t1 = std::fmin(t1, tb);
        if (t0 > t1) return false;
    }
    if (t0 <= 0) return false;
    tOut = t0;
    nOut = n;
    return true;
}

void VolumeIndex::load(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    fseek(f, 0, SEEK_END);
    file_.resize(ftell(f));
    fseek(f, 0, SEEK_SET);
    size_t got = fread(file_.data(), 1, file_.size(), f);
    fclose(f);
    if (got != file_.size() || file_.size() < sizeof(tsvol::Header)) throw std::runtime_error("short read " + path);
    hdr_ = reinterpret_cast<const tsvol::Header*>(file_.data());
    if (std::memcmp(hdr_->magic, tsvol::kMagic, 8) != 0 || hdr_->version != 1 || hdr_->record_size != sizeof(tsvol::Record))
        throw std::runtime_error("bad tsvol header " + path);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j)
            if (hdr_->gta_to_msm2[i][j] != (j < 3 ? kR[i][j] : 0.0f)) throw std::runtime_error("tsvol gta_to_msm2 differs from coords.h");
    recs_ = reinterpret_cast<const tsvol::Record*>(file_.data() + hdr_->records_offset);
    cellStart_ = reinterpret_cast<const uint32_t*>(file_.data() + hdr_->cell_start_offset);
    cellItems_ = reinterpret_cast<const uint32_t*>(file_.data() + hdr_->cell_items_offset);
    stamp_.assign(hdr_->volume_count, 0);
    maxRadius_ = 0;
    for (uint32_t i = 0; i < hdr_->volume_count; ++i) maxRadius_ = std::max(maxRadius_, recs_[i].radius);
    path_ = path;
}

void VolumeIndex::gather(Vec3 center, float radius, std::vector<const tsvol::Record*>& out) {
    out.clear();
    if (!hdr_) return;
    ++stampNow_;
    float cell = hdr_->grid_cell;
    int ix0 = static_cast<int>(std::floor((center.x - radius - hdr_->grid_origin_x) / cell));
    int ix1 = static_cast<int>(std::floor((center.x + radius - hdr_->grid_origin_x) / cell));
    int iz0 = static_cast<int>(std::floor((center.z - radius - hdr_->grid_origin_z) / cell));
    int iz1 = static_cast<int>(std::floor((center.z + radius - hdr_->grid_origin_z) / cell));
    ix0 = std::max(ix0, 0), iz0 = std::max(iz0, 0);
    ix1 = std::min(ix1, static_cast<int>(hdr_->grid_nx) - 1), iz1 = std::min(iz1, static_cast<int>(hdr_->grid_nz) - 1);
    for (int iz = iz0; iz <= iz1; ++iz)
        for (int ix = ix0; ix <= ix1; ++ix) {
            uint32_t k = iz * hdr_->grid_nx + ix;
            for (uint32_t j = cellStart_[k]; j < cellStart_[k + 1]; ++j) {
                uint32_t v = cellItems_[j];
                if (stamp_[v] == stampNow_) continue;
                stamp_[v] = stampNow_;
                const tsvol::Record& r = recs_[v];
                float dx = r.center[0] - center.x, dz = r.center[2] - center.z;
                float rxz = std::sqrt(r.half_extents[0] * r.half_extents[0] + r.half_extents[2] * r.half_extents[2]);
                if (std::sqrt(dx * dx + dz * dz) <= radius + rxz) out.push_back(&r);
            }
        }
}

// MSM2's sphere database test (query 0x3159a10): dy^2 + dx^2 + dz^2 <= (r + R)^2 with R >= 0, in that order.
static bool touches(const tsvol::Record& v, Vec3 c, float r) {
    const float dx = c.x - v.center[0], dy = c.y - v.center[1], dz = c.z - v.center[2], s = r + v.radius;
    return dy * dy + dx * dx + dz * dz <= s * s && 0.0f <= v.radius;
}

void VolumeIndex::spheres(Vec3 c, float r, std::vector<const tsvol::Record*>& out) {
    out.clear();
    if (!hdr_) return;
    // A touching volume's center is within r + radius <= r + maxRadius_ in XZ, and every volume is listed in
    // the cell of its center, so visiting that square finds all of them.
    ++stampNow_;
    float cell = hdr_->grid_cell, reach = r + maxRadius_;
    int ix0 = std::max(static_cast<int>(std::floor((c.x - reach - hdr_->grid_origin_x) / cell)), 0);
    int ix1 = std::min(static_cast<int>(std::floor((c.x + reach - hdr_->grid_origin_x) / cell)), static_cast<int>(hdr_->grid_nx) - 1);
    int iz0 = std::max(static_cast<int>(std::floor((c.z - reach - hdr_->grid_origin_z) / cell)), 0);
    int iz1 = std::min(static_cast<int>(std::floor((c.z + reach - hdr_->grid_origin_z) / cell)), static_cast<int>(hdr_->grid_nz) - 1);
    for (int iz = iz0; iz <= iz1; ++iz)
        for (int ix = ix0; ix <= ix1; ++ix) {
            uint32_t k = iz * hdr_->grid_nx + ix;
            for (uint32_t j = cellStart_[k]; j < cellStart_[k + 1]; ++j) {
                uint32_t v = cellItems_[j];
                if (stamp_[v] == stampNow_) continue;
                stamp_[v] = stampNow_;
                const tsvol::Record& rec = recs_[v];
                if (touches(rec, c, r)) out.push_back(&rec);
            }
        }
    std::sort(out.begin(), out.end());
}

size_t VolumeIndex::spheresBrute(Vec3 c, float r) const {
    size_t n = 0;
    for (uint32_t i = 0; i < count(); ++i) {
        const tsvol::Record& v = recs_[i];
        n += touches(v, c, r);
    }
    return n;
}

}  // namespace msm2host
