#include "tse/cache.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace tse {

void fatal(const std::string& msg) {
    std::fprintf(stderr, "fatal: %s\n", msg.c_str());
    std::abort();
}

// File mapping: POSIX, or Win32 for the GTA plugin DLL (GtaWorld's collision).
#ifdef _WIN32
CacheFile::CacheFile(const std::string& path) : path_(path) {
    HANDLE f = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) fatal("cannot open " + path);
    LARGE_INTEGER sz;
    GetFileSizeEx(f, &sz);
    size_ = static_cast<size_t>(sz.QuadPart);
    HANDLE m = CreateFileMappingA(f, nullptr, PAGE_READONLY, 0, 0, nullptr);
    CloseHandle(f);
    if (!m) fatal("CreateFileMapping failed " + path);
    void* p = MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0);
    CloseHandle(m);
    if (!p) fatal("MapViewOfFile failed " + path);
    base_ = static_cast<const uint8_t*>(p);
    check();
}

CacheFile::~CacheFile() { if (base_) UnmapViewOfFile(base_); }

void CacheFile::release(const void*, size_t) const { fatal("CacheFile::release: GPU uploads only, not on Windows"); }
#else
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
    check();
}

CacheFile::~CacheFile() { if (base_) munmap(const_cast<uint8_t*>(base_), size_); }

void CacheFile::release(const void* p, size_t n) const {
    const uintptr_t page = static_cast<uintptr_t>(sysconf(_SC_PAGESIZE));
    uintptr_t a = (reinterpret_cast<uintptr_t>(p) + page - 1) & ~(page - 1);
    uintptr_t b = (reinterpret_cast<uintptr_t>(p) + n) & ~(page - 1);
    if (b > a && madvise(reinterpret_cast<void*>(a), b - a, MADV_DONTNEED) != 0) fatal("madvise failed on " + path_);
}
#endif

void CacheFile::check() {
    if (std::memcmp(base_, "TSECACHE", 8) != 0) fatal(path_ + ": not an engine cache file");
    uint32_t version;
    std::memcpy(&version, base_ + 8, 4);
    if (version != fmt::kVersion) fatal(path_ + ": cache version " + std::to_string(version) + ", expected " + std::to_string(fmt::kVersion) + " (re-run the importer)");
    strings_ = reinterpret_cast<const char*>(base_ + entry("strings").offset);
}

const fmt::SectionEntry& CacheFile::entry(std::string_view name) const {
    if (!base_) fatal("cache file not mapped (requested section " + std::string(name) + ")");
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

Cache::Cache(const std::string& dir, CollisionOnlyTag)
    : world(dir + "/world.tsc"),
      collision(dir + "/collision.tsc") {}

}  // namespace tse
