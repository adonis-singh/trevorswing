// Checks tslp.h against a .tslp file: header and path sanity, the embedded MSM2 LedgePaths records against the runtime
// paths (walked with the entry size rule of MSM2_LEDGEPATHS.md), View::query against brute force and View::closest
// against dense sampling at random points.
// Build: g++ -std=c++17 -O2 -o tslp_check tslp_check.cpp     Run: ./tslp_check <file.tslp> [queries]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <vector>

#include "tslp.h"

template <class T>
static T rd(const uint8_t* p) {
    T v;
    std::memcpy(&v, p, sizeof(T));
    return v;
}

static int fail(const char* what, uint32_t i) {
    std::printf("%s (path %u)\n", what, i);
    return 1;
}

int main(int argc, char** argv) {
    std::ifstream f(argv[1], std::ios::binary);
    std::vector<char> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const int queries = argc > 2 ? std::atoi(argv[2]) : 20000;
    tslp::View v(buf.data());
    const tslp::Header& h = *v.header;
    if (std::memcmp(h.magic, tslp::kMagic, 8) || h.version != 1 || h.path_record_size != sizeof(tslp::Path) ||
        h.dat1_offset + h.dat1_size != buf.size())
        return fail("bad header", 0);
    // embedded MSM2 asset: DAT1 magic, type, sections (entries 0x5804E6D5 at +0x50, count 0x752C4A43 at +0x40)
    const uint8_t* d = reinterpret_cast<const uint8_t*>(buf.data()) + h.dat1_offset;
    if (rd<uint32_t>(d) != 0x44415431 || rd<uint32_t>(d + 4) != 0xD8CC8FD1 || rd<uint32_t>(d + 0x40) != h.path_count)
        return fail("bad DAT1", 0);
    const uint8_t* e = d + 0x50;
    for (uint32_t i = 0; i < h.path_count; ++i) {
        const tslp::Path& p = v.paths[i];
        if (p.first_point + p.point_count > h.point_count || p.point_count < 2) return fail("point range", i);
        const uint64_t flags = rd<uint64_t>(e + 0x50);
        if (rd<uint64_t>(e + 0x40) != p.actor_id || flags != p.flags || rd<uint16_t>(e + 0x58) != p.material ||
            e[0x5a] != p.flags2 || e[0x5b] != p.perch_type)
            return fail("entry header differs", i);
        const uint8_t* s = e + 0x60;
        const uint32_t ssize = rd<uint32_t>(s + 0x7c) & 0x7fffffff;
        const uint16_t n = rd<uint16_t>(s + 0x9c), o_pts = rd<uint16_t>(s + 0x9e);
        if (n != p.point_count || s[0xae] != p.looping || int8_t(s[0xaf]) != 2) return fail("curve header differs", i);
        const float* M = reinterpret_cast<const float*>(e);
        for (uint32_t k = 0; k < n; ++k) {
            const float* lp = reinterpret_cast<const float*>(s + o_pts + 12 * k);
            const float* wp = v.points[p.first_point + k].pos;
            for (int a = 0; a < 3; ++a)
                if (std::fabs(lp[a] + M[12 + a] - wp[a]) > 1e-3f) return fail("curve point differs", i);
        }
        e = s + ssize + ((flags >> 25) & 1 ? 0x78 : 0) + ((flags >> 24) & 1 ? 4 : 0);
    }
    if (e != d + h.dat1_size) return fail("entry walk does not end at the DAT1 end", h.path_count);
    std::mt19937 rng(1);
    std::uniform_int_distribution<uint32_t> pick(0, h.path_count - 1);
    std::normal_distribution<float> jitter(0.f, 20.f);
    std::vector<uint8_t> seen(h.path_count, 0);
    std::vector<uint32_t> got, want;
    long total = 0;
    float worst = 0.f;
    for (int q = 0; q < queries; ++q) {
        const tslp::Path& c = v.paths[pick(rng)];
        const float x = c.center[0] + jitter(rng), z = c.center[2] + jitter(rng), radius = 30.f;
        got.clear();
        want.clear();
        v.query(x, z, radius, seen.data(), [&](uint32_t i) { got.push_back(i); });
        for (uint32_t i = 0; i < h.path_count; ++i) {
            const tslp::Path& p = v.paths[i];
            const float dx = p.center[0] - x, dz = p.center[2] - z, reach = radius + p.radius;
            if (dx * dx + dz * dz <= reach * reach) want.push_back(i);
        }
        if (got != want) {
            std::printf("query %d at (%.2f, %.2f): %zu results, brute force %zu\n", q, x, z, got.size(), want.size());
            return 1;
        }
        total += long(got.size());
        if (q % 20 == 0 && !got.empty()) {
            const uint32_t i = got[0];
            const tslp::Path& p = v.paths[i];
            const float qp[3] = {x, c.center[1] + jitter(rng) * 0.1f, z};
            const tslp::Closest cl = v.closest(i, qp);
            const uint32_t nseg = p.looping ? p.point_count : p.point_count - 1;
            float best = 3.4e38f;
            for (uint32_t s = 0; s < nseg; ++s) {
                const float* a = v.points[p.first_point + s].pos;
                const float* b = v.points[p.first_point + (s + 1) % p.point_count].pos;
                for (int k = 0; k <= 2000; ++k) {
                    const float t = k / 2000.f, c3[3] = {a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), a[2] + t * (b[2] - a[2])};
                    const float d2 = (qp[0] - c3[0]) * (qp[0] - c3[0]) + (qp[1] - c3[1]) * (qp[1] - c3[1]) + (qp[2] - c3[2]) * (qp[2] - c3[2]);
                    best = d2 < best ? d2 : best;
                }
            }
            const float err = std::sqrt(best) - std::sqrt(cl.dist2);
            if (err < -1e-3f) return fail("closest point worse than sampling", i);
            worst = err > worst ? err : worst;
        }
    }
    std::printf("ok: %u paths, %u points, DAT1 %u bytes walks to its end and matches, grid %ux%u cell %.0f m, "
                "%d queries of 30 m match brute force (mean %.1f results), closest point within %.4f m of sampling\n",
                h.path_count, h.point_count, h.dat1_size, h.grid_nx, h.grid_nz, h.grid_cell, queries,
                double(total) / queries, worst);
    return 0;
}
