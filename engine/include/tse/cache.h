// Memory-mapped reader for engine cache files (.tsc). Missing sections or layout mismatches abort.
#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "tse/cache_format.h"

namespace tse {

[[noreturn]] void fatal(const std::string& msg);

class CacheFile {
public:
    CacheFile() = default;
    explicit CacheFile(const std::string& path);
    ~CacheFile();
    CacheFile(const CacheFile&) = delete;
    CacheFile& operator=(const CacheFile&) = delete;

    template <class T>
    std::span<const T> get(std::string_view name) const {
        const fmt::SectionEntry& e = entry(name);
        if (e.elemSize != sizeof(T)) fatal(path_ + ": section " + std::string(name) + " element size mismatch");
        return {reinterpret_cast<const T*>(base_ + e.offset), static_cast<size_t>(e.count)};
    }
    std::span<const uint8_t> bytes(std::string_view name) const {
        const fmt::SectionEntry& e = entry(name);
        return {base_ + e.offset, static_cast<size_t>(e.size)};
    }
    const char* str(uint32_t off) const { return strings_ + off; }
    const std::string& path() const { return path_; }
    // Drops the whole pages inside [p, p + n) from this process's resident set (they are re-read from the file on the
    // next access). Used after a range has been copied to the GPU.
    void release(const void* p, size_t n) const;

private:
    void check();  // magic, version, strings section
    const fmt::SectionEntry& entry(std::string_view name) const;
    std::string path_;
    const uint8_t* base_ = nullptr;
    size_t size_ = 0;
    const char* strings_ = nullptr;
};

// The whole imported cache of one region (or world + collision only for the GTA plugin).
struct Cache {
    struct CollisionOnlyTag {};
    static constexpr CollisionOnlyTag CollisionOnly{};
    explicit Cache(const std::string& dir);
    Cache(const std::string& dir, CollisionOnlyTag);
    CacheFile world, drawables, textures, collision, timecycle, heightmap, fxtextures, sky, cloudhats;
};

}  // namespace tse
