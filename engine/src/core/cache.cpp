#include "tse/cache.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace tse {

void fatal(const std::string& msg) {
    std::fprintf(stderr, "fatal: %s\n", msg.c_str());
    std::abort();
}

CacheFile::CacheFile(const std::string& path) : path_(path) {
    int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) fatal("cannot open " + path);
    struct stat st{};
    fstat(fd, &st);
    size_ = static_cast<size_t>(st.st_size);
    void* p = mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (p == MAP_FAILED) fatal("mmap failed " + path);
    base_ = static_cast<const uint8_t*>(p);
    if (std::memcmp(base_, "TSECACHE", 8) != 0) fatal(path + ": not an engine cache file");
    uint32_t version;
    std::memcpy(&version, base_ + 8, 4);
    if (version != fmt::kVersion) fatal(path + ": cache version " + std::to_string(version) + ", expected " + std::to_string(fmt::kVersion) + " (re-run the importer)");
    strings_ = reinterpret_cast<const char*>(base_ + entry("strings").offset);
}

CacheFile::~CacheFile() { munmap(const_cast<uint8_t*>(base_), size_); }

void CacheFile::release(const void* p, size_t n) const {
    const uintptr_t page = static_cast<uintptr_t>(sysconf(_SC_PAGESIZE));
    uintptr_t a = (reinterpret_cast<uintptr_t>(p) + page - 1) & ~(page - 1);
    uintptr_t b = (reinterpret_cast<uintptr_t>(p) + n) & ~(page - 1);
    if (b > a && madvise(reinterpret_cast<void*>(a), b - a, MADV_DONTNEED) != 0) fatal("madvise failed on " + path_);
}

const fmt::SectionEntry& CacheFile::entry(std::string_view name) const {
    uint32_t n;
    std::memcpy(&n, base_ + 12, 4);
    auto* e = reinterpret_cast<const fmt::SectionEntry*>(base_ + 16);
    for (uint32_t i = 0; i < n; i++)
        if (name == e[i].name) return e[i];
    fatal(path_ + ": missing section " + std::string(name));
}

Cache::Cache(const std::string& dir)
    : world(dir + "/world.tsc"),
      drawables(dir + "/drawables.tsc"),
      textures(dir + "/textures.tsc"),
      collision(dir + "/collision.tsc"),
      timecycle(dir + "/timecycle.tsc"),
      heightmap(dir + "/heightmap.tsc"),
      fxtextures(dir + "/fxtextures.tsc"),
      sky(dir + "/sky.tsc"),
      cloudhats(dir + "/cloudhats.tsc") {}

}  // namespace tse
