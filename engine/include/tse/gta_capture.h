// GTA objects as GTA lays them out in memory (a CPed or a vehicle and every object its translated code reaches), so
// GTA's code translated by engine/tools/lift.py runs on them (engine/src/physics/ped, docs/re-gta/ped-physics.md).
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace tse {

class GtaCapture {
public:
    // Loads a capture written by engine/tools/ped_image.py --emit: maps its blocks (runs of pages of the game
    // process) at their addresses in the game process, since GTA code also keeps pointers to them in forms no
    // relocation finds (a bound's +0x4c/+0x5c dword halves, read at 0xea6010), relocates the pointers into the image,
    // and writes its .data words into the GTA image (mapGtaImage first); fatal when a block's address is taken. The
    // capture holds the physics level objects the captured code reaches, so there is one GtaCapture per process
    // until the level is the engine's own.
    explicit GtaCapture(const std::string& path);
    ~GtaCapture();
    GtaCapture(const GtaCapture&) = delete;
    GtaCapture& operator=(const GtaCapture&) = delete;
    // Engine address of a capture root (ped, p50, inst, arch, bound, col<i>, task<i>); fatal when there is none.
    uint64_t root(const std::string& name) const;
    // The address in this process of an address of the captured game process (image, or a captured block, which is
    // at the same address); 0 when neither holds it.
    uint64_t map(uint64_t live) const;
    // The inverse of map: the captured game process's address of an address in this process; 0 when neither holds it.
    uint64_t live(uint64_t host) const;
    // [begin, end) of each captured block in this process.
    std::vector<std::pair<uint64_t, uint64_t>> blockRanges() const;

private:
    struct Block {
        uint64_t live, size;
    };
    uint64_t liveImage_ = 0;
    std::vector<Block> blocks_;
    std::map<std::string, uint64_t> roots_;
};

}  // namespace tse
