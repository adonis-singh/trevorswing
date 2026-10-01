// Capture format (engine/tools/ped_image.py write_image), little-endian:
//   "TSCAP001", u64 live image base, u32 blocks, relocations, data words, roots
//   block:      u64 live address, u64 size, size bytes
//   relocation: u32 block, u32 offset, u32 kind (0 into a block, 1 into the image), u32 target block,
//               u64 target offset (kind 0) or image RVA (kind 1)
//   data word:  u32 RVA, u32 kind (0 4-byte value, 1 pointer into a block, 2 pointer into the image),
//               u32 target block, u32 0, u64 value / target offset / RVA
//   root:       char name[16], u32 block, u32 0, u64 offset
#include "tse/gta_capture.h"

#include <sys/mman.h>

#include <cstring>
#include <fstream>

#include "tse/cache.h"
#include "tse/gta_image.h"

namespace tse {

namespace {

template <class T>
T rd(std::ifstream& in, const std::string& path) {
    T v;
    if (!in.read(reinterpret_cast<char*>(&v), sizeof v)) fatal(path + ": truncated");
    return v;
}

}  // namespace

GtaCapture::GtaCapture(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) fatal("cannot open " + path);
    char magic[8];
    if (!in.read(magic, 8) || std::memcmp(magic, "TSCAP001", 8) != 0) fatal(path + ": not a TSCAP001 capture");
    liveImage_ = rd<uint64_t>(in, path);
    uint32_t nBlocks = rd<uint32_t>(in, path), nRelocs = rd<uint32_t>(in, path), nData = rd<uint32_t>(in, path),
             nRoots = rd<uint32_t>(in, path);
    for (uint32_t i = 0; i < nBlocks; i++) {
        uint64_t live = rd<uint64_t>(in, path), size = rd<uint64_t>(in, path);
        void* mem = mmap(reinterpret_cast<void*>(live), size, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (mem != reinterpret_cast<void*>(live)) fatal(path + ": block address " + std::to_string(live) + " is taken");
        blocks_.push_back({live, size});
        if (!in.read(static_cast<char*>(mem), size)) fatal(path + ": truncated block");
    }
    auto blockAddr = [&](uint32_t b, uint64_t off) {
        if (b >= blocks_.size() || off >= blocks_[b].size) fatal(path + ": target outside the blocks");
        return blocks_[b].live + off;
    };
    for (uint32_t i = 0; i < nRelocs; i++) {
        uint32_t b = rd<uint32_t>(in, path), off = rd<uint32_t>(in, path), kind = rd<uint32_t>(in, path),
                 tb = rd<uint32_t>(in, path);
        uint64_t to = rd<uint64_t>(in, path);
        uint64_t v = kind == 0 ? blockAddr(tb, to) : gtaAddr(to);
        std::memcpy(reinterpret_cast<void*>(blockAddr(b, off)), &v, 8);
    }
    for (uint32_t i = 0; i < nData; i++) {
        uint32_t rva = rd<uint32_t>(in, path), kind = rd<uint32_t>(in, path), tb = rd<uint32_t>(in, path);
        rd<uint32_t>(in, path);
        uint64_t v = rd<uint64_t>(in, path);
        void* at = reinterpret_cast<void*>(gtaAddr(rva));
        if (kind == 0) {
            uint32_t w = static_cast<uint32_t>(v);
            std::memcpy(at, &w, 4);
        } else {
            uint64_t p = kind == 1 ? blockAddr(tb, v) : gtaAddr(v);
            std::memcpy(at, &p, 8);
        }
    }
    for (uint32_t i = 0; i < nRoots; i++) {
        char name[16];
        if (!in.read(name, 16)) fatal(path + ": truncated root");
        uint32_t b = rd<uint32_t>(in, path);
        rd<uint32_t>(in, path);
        uint64_t off = rd<uint64_t>(in, path);
        roots_[std::string(name, strnlen(name, 16))] = blockAddr(b, off);
    }
}

GtaCapture::~GtaCapture() {
    for (const Block& b : blocks_) munmap(reinterpret_cast<void*>(b.live), b.size);
}

uint64_t GtaCapture::root(const std::string& name) const {
    auto it = roots_.find(name);
    if (it == roots_.end()) fatal("ped capture has no root " + name);
    return it->second;
}

uint64_t GtaCapture::map(uint64_t live) const {
    if (live >= liveImage_ && live < liveImage_ + 0x6000000) return gtaAddr(live - liveImage_);
    for (const Block& b : blocks_)
        if (live >= b.live && live < b.live + b.size) return live;
    return 0;
}

uint64_t GtaCapture::live(uint64_t host) const {
    if (host >= kGtaImageBase && host < kGtaImageBase + 0x6000000) return liveImage_ + (host - kGtaImageBase);
    for (const Block& b : blocks_)
        if (host >= b.live && host < b.live + b.size) return host;
    return 0;
}

std::vector<std::pair<uint64_t, uint64_t>> GtaCapture::blockRanges() const {
    std::vector<std::pair<uint64_t, uint64_t>> v;
    for (const Block& b : blocks_) v.push_back({b.live, b.live + b.size});
    return v;
}

}  // namespace tse
