// Checks tsvol.h against a .tsvol file: header/record sanity and View::query against brute force at random points.
// Build: g++ -std=c++17 -O2 -o tsvol_check tsvol_check.cpp     Run: ./tsvol_check <file.tsvol> [queries]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <vector>

#include "tsvol.h"

int main(int argc, char** argv) {
    std::ifstream f(argv[1], std::ios::binary);
    std::vector<char> buf((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const int queries = argc > 2 ? std::atoi(argv[2]) : 20000;
    tsvol::View v(buf.data());
    const tsvol::Header& h = *v.header;
    if (std::memcmp(h.magic, tsvol::kMagic, 8) || h.version != 1 || h.record_size != sizeof(tsvol::Record) ||
        h.labels_offset + h.volume_count != buf.size()) {
        std::printf("bad header\n");
        return 1;
    }
    for (uint32_t i = 0; i < h.volume_count; ++i) {
        const tsvol::Record& r = v.records[i];
        for (int a = 0; a < 3; ++a) {
            const float* row = r.transform[a];
            if (std::fabs(row[0] * row[0] + row[1] * row[1] + row[2] * row[2] - 1.f) > 1e-4f || row[3] != 0.f) {
                std::printf("record %u axis %d not unit\n", i, a);
                return 1;
            }
        }
        const float* X = r.transform[0];
        const float* Y = r.transform[1];
        const float* Z = r.transform[2];
        const float cz[3] = {X[1] * Y[2] - X[2] * Y[1], X[2] * Y[0] - X[0] * Y[2], X[0] * Y[1] - X[1] * Y[0]};
        if (cz[0] * Z[0] + cz[1] * Z[1] + cz[2] * Z[2] < 0.999f || r.u0 != 1 || r.transform[3][3] != 1.f) {
            std::printf("record %u not a right-handed frame\n", i);
            return 1;
        }
    }
    std::mt19937 rng(1);
    std::uniform_int_distribution<uint32_t> pick(0, h.volume_count - 1);
    std::normal_distribution<float> jitter(0.f, 40.f);
    std::vector<uint8_t> seen(h.volume_count, 0);
    std::vector<uint32_t> got, want;
    long total = 0;
    int over_cap = 0;
    for (int q = 0; q < queries; ++q) {
        const tsvol::Record& c = v.records[pick(rng)];
        const float x = c.center[0] + jitter(rng), z = c.center[2] + jitter(rng), radius = 65.f;
        got.clear();
        want.clear();
        v.query(x, z, radius, seen.data(), [&](uint32_t i) { got.push_back(i); });
        for (uint32_t i = 0; i < h.volume_count; ++i) {
            const tsvol::Record& r = v.records[i];
            const float dx = r.center[0] - x, dz = r.center[2] - z;
            const float reach = radius + std::sqrt(r.half_extents[0] * r.half_extents[0] + r.half_extents[2] * r.half_extents[2]);
            if (dx * dx + dz * dz <= reach * reach) want.push_back(i);
        }
        if (got != want) {
            std::printf("query %d at (%.2f, %.2f): %zu results, brute force %zu\n", q, x, z, got.size(), want.size());
            return 1;
        }
        total += long(got.size());
        over_cap += got.size() > 128;
    }
    std::printf("ok: %u volumes, grid %ux%u cell %.0f m, %d queries of 65 m match brute force, mean %.1f results, %.1f%% over 128\n",
                h.volume_count, h.grid_nx, h.grid_nz, h.grid_cell, queries, double(total) / queries, 100.0 * over_cap / queries);
    return 0;
}
