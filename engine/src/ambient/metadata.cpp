#include "tse/audio_metadata.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace tse::audio {

namespace {

struct Reader {
    const std::vector<uint8_t>& b;
    size_t o = 0;
    uint32_t u32() {
        if (o + 4 > b.size()) {
            fprintf(stderr, "audio metadata: .rel ends at %zu\n", o);
            abort();
        }
        uint32_t v;
        memcpy(&v, b.data() + o, 4);
        o += 4;
        return v;
    }
};

}  // namespace

void MetadataStore::load(const std::vector<uint8_t>& rel, const std::string& path) {
    Reader r{rel};
    r.u32();
    MetadataChunk& c = chunks.emplace_back();
    c.path = path;
    uint32_t dataLength = r.u32();
    c.data.assign(rel.begin() + r.o, rel.begin() + r.o + dataLength);
    r.o += dataLength;
    r.o += r.u32();  // name table
    uint32_t count = r.u32();
    c.index.resize(size_t(count) * 2);
    for (uint32_t i = 0; i < count; i++) {
        c.index[i * 2 + 1] = r.u32();
        c.index[i * 2] = r.u32();
        r.u32();
    }
    memset(c.buckets, 0, sizeof c.buckets);
    for (uint32_t i = 0; i < count; i++) c.buckets[c.index[i * 2 + 1] & 0xff][1]++;
    for (int i = 1; i < 256; i++) c.buckets[i][0] = c.buckets[i - 1][0] + c.buckets[i - 1][1];

    uint32_t refs = r.u32();
    for (uint32_t i = 0; i < refs; i++) {
        uint32_t at = r.u32() - 8, hash, chunk, offset;
        memcpy(&hash, c.data.data() + at, 4);
        uint32_t ref = find(hash, &chunk, &offset) ? (offset & 0xffffff) | chunk << 24 : ~0u;
        memcpy(c.data.data() + at, &ref, 4);
    }
    if (r.u32() != 0) {
        fprintf(stderr, "audio metadata: %s has a pack table\n", path.c_str());
        abort();
    }
}

bool MetadataStore::find(uint32_t hash, uint32_t* chunk, uint32_t* offset) const {
    *chunk = *offset = ~0u;
    if (hash == 0) return false;
    for (size_t n = chunks.size(); n-- > 0;) {
        const MetadataChunk& c = chunks[n];
        if (c.index.empty()) continue;
        int32_t first = int32_t(c.buckets[hash & 0xff][0]);
        int32_t lo = 0, hi = int32_t(c.buckets[hash & 0xff][1]) - 1;
        while (lo <= hi) {
            int32_t mid = (lo + hi) >> 1;
            uint32_t at = uint32_t(mid + first), h = c.index[size_t(at) * 2 + 1];
            if (h < hash) {
                lo = mid + 1;
            } else if (h > hash) {
                hi = mid - 1;
            } else {
                *offset = c.index[size_t(at) * 2];
                *chunk = uint32_t(n);
                return true;
            }
        }
    }
    return false;
}

const uint8_t* MetadataStore::object(uint32_t hash, uint8_t type) const {
    uint32_t chunk, offset;
    if (!find(hash, &chunk, &offset)) return nullptr;
    const uint8_t* p = chunks[chunk].data.data() + offset;
    return *p == type ? p : nullptr;
}

}  // namespace tse::audio
