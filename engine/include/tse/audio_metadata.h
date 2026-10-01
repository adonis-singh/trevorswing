// GTA's audio metadata stores (audMetadataManager, docs/re-gta/audio.md): the game objects (dat151, 0x3f3de80) and
// the mixer (dat15, 0x3fa0028). Each loaded .rel file is a chunk: its data block with the object references fixed
// up, its index (offset, name hash) sorted by (low byte, hash) and the per-low-byte buckets. Lookups go from the last
// loaded chunk to the first, so later files override earlier ones.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tse::audio {

struct MetadataChunk {
    std::string path;
    std::vector<uint8_t> data;
    std::vector<uint32_t> index;  // (offset, hash) pairs, as the game's chunk +0x20
    uint32_t buckets[256][2];     // (first index, count) per low byte of the hash, as chunk +0x28
};

struct MetadataStore {
    std::vector<MetadataChunk> chunks;

    // 0xa95510 / 0xa958d0 for these stores (type 4, buckets on): a .rel file as stored, appended as the next chunk;
    // each hash in the file's hash table becomes (chunk << 24 | offset) of the object it names, or ~0
    void load(const std::vector<uint8_t>& rel, const std::string& path);
    // 0xa96e60: the chunk and offset of the object with this name hash
    bool find(uint32_t hash, uint32_t* chunk, uint32_t* offset) const;
    // 0xa97770: the object with this name hash if its type byte is type, else nullptr
    const uint8_t* object(uint32_t hash, uint8_t type) const;
};

}  // namespace tse::audio
