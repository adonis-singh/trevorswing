// GTA's boot steps translated (boot.inc, engine/tools/boot/lift_boot.sh) and the host functions their statements
// call: heap blocks, handles, files, the CRT string functions and the Win32 calls of the code they reach.
#include "boot.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../core/lifted/crt.h"
#include "../core/lifted/teb.h"
#include "tse/cache.h"
#include "tse/gta_image.h"
#include "tse/simd.h"

namespace tse::boot {

namespace {

#include "../core/lifted/runtime.h"
#include "../ambient/lift_host.inc"

timer::TimerHost* gTimer = nullptr;
uint64_t gFrequency = 0;
std::set<uint64_t> gBlocks;
uint64_t gNextHandle = 0x1000;

struct Thread {
    uint64_t start, parameter;
};
std::vector<Thread> gThreads;

uint64_t hostCounter() { return gTimer->counter(); }
uint64_t hostFrequency() { return gFrequency; }
// timeGetTime counts from Windows' start, so it is never 0 (0x145ad0 waits for a nonzero value to seed its random)
constexpr uint32_t kUptimeMs = 3600000;
uint32_t hostTimeGetTime() { return kUptimeMs + static_cast<uint32_t>(gTimer->counter() * 1000 / gFrequency); }
// cpuid: the recording machine's answers (AMD Ryzen 9 9950X3D; Wine passes the instruction through), captured on it
// for the basic and extended leaves GTA reads; leaf 7 subleaf 0 only
struct CpuidLeaf {
    uint32_t leaf, a, b, c, d;
};
constexpr CpuidLeaf kCpuid[] = {
    {0, 0x10, 0x68747541, 0x444d4163, 0x69746e65},
    {1, 0xb40f40, 0x10200800, 0x7ed8320b, 0x178bfbff},
    {7, 0x1, 0xf1bf97ab, 0x19405fde, 0x10000110},
    {0x80000000, 0x80000028, 0x68747541, 0x444d4163, 0x69746e65},
    {0x80000001, 0xb40f40, 0, 0x75c237ff, 0x2fd3fbff},
    {0x80000002, 0x20444d41, 0x657a7952, 0x2039206e, 0x30353939},
    {0x80000003, 0x20443358, 0x432d3631, 0x2065726f, 0x636f7250},
    {0x80000004, 0x6f737365, 0x20202072, 0x20202020, 0x202020},
};
void liftCpuid(uint64_t* g) {
    const uint32_t leaf = static_cast<uint32_t>(g[0]), sub = static_cast<uint32_t>(g[1]);
    if (leaf == 7 && sub != 0) fatal("boot: cpuid leaf 7 subleaf " + std::to_string(sub));
    for (const CpuidLeaf& l : kCpuid)
        if (l.leaf == leaf) {
            g[0] = l.a, g[3] = l.b, g[1] = l.c, g[2] = l.d;
            return;
        }
    fatal("boot: cpuid leaf " + std::to_string(leaf));
}
// rdtsc: GTA's protection times stretches of its own code with it. A 3 GHz count over the same uptime that also
// advances kTscPerRead per read, as consecutive reads on one thread do
constexpr uint64_t kTscHz = 3000000000, kTscPerRead = 100;
uint64_t gTscReads = 0;
uint64_t liftRdtsc() {
    const unsigned __int128 ticks = static_cast<unsigned __int128>(gTimer->counter()) * kTscHz / gFrequency;
    return kUptimeMs * (kTscHz / 1000) + static_cast<uint64_t>(ticks) + kTscPerRead * ++gTscReads;
}

// 0x149060, whose first 28 bytes the dump lost to two jump stubs, rebuilt from its tail and from 0x155390: the
// config's pool sizes are an atMap<u32 hash, u32 size> at +8 (buckets, u16 slot count at +0x10, bucket hash % slots).
// Absent or -1 gives the default; otherwise the size, raised to the default while [0x2e96fa8] is set.
uint32_t hostPoolSize(uint64_t config, uint32_t hash, int32_t fallback) {
    uint16_t slots = rd<uint16_t>(config + 0x10);
    if (slots == 0) return static_cast<uint32_t>(fallback);
    for (uint64_t e = rd<uint64_t>(rd<uint64_t>(config + 8) + 8ull * (hash % slots)); e; e = rd<uint64_t>(e + 8)) {
        if (rd<uint32_t>(e) != hash) continue;
        int32_t size = rd<int32_t>(e + 4);
        if (size == -1) return static_cast<uint32_t>(fallback);
        return static_cast<uint32_t>(rd<uint8_t>(G(0x2e96fa8)) && fallback > size ? fallback : size);
    }
    return static_cast<uint32_t>(fallback);
}

uint64_t hostAlloc(uint64_t size, uint64_t align) {
    if (align < 16) align = 16;
    void* p = std::aligned_alloc(align, (size + align - 1) & ~(align - 1));
    if (!p) fatal("boot: out of memory");
    std::memset(p, 0, size);
    gBlocks.insert(reinterpret_cast<uint64_t>(p));
    return reinterpret_cast<uint64_t>(p);
}
void hostFree(uint64_t p) {
    if (!p) return;
    if (!gBlocks.erase(p)) fatal("boot: free of a block it did not allocate");
    std::free(reinterpret_cast<void*>(p));
}
uint64_t hostHandle() { return gNextHandle += 4; }

// VirtualAlloc(address, size, type, protect): a new reservation is zeroed memory at 64 KB alignment, which the host
// commits only when it is touched (calloc of a large block); committing inside a reservation returns the address.
// VirtualFree: MEM_DECOMMIT zeroes the range (recommitted pages read zero), MEM_RELEASE frees the reservation.
struct Reservation {
    void* raw;
    uint64_t size;
};
std::map<uint64_t, Reservation> gReservations;
constexpr uint64_t kAllocationGranularity = 0x10000, kMemDecommit = 0x4000, kMemRelease = 0x8000;

const std::pair<const uint64_t, Reservation>* reservationOf(uint64_t address, uint64_t size) {
    auto it = gReservations.upper_bound(address);
    if (it == gReservations.begin()) return nullptr;
    --it;
    return address + size <= it->first + it->second.size ? &*it : nullptr;
}
uint64_t hostVirtualAlloc(uint64_t address, uint64_t size) {
    if (address) {
        if (!reservationOf(address, size)) fatal("boot: VirtualAlloc outside a reservation");
        return address;
    }
    void* raw = std::calloc(1, size + kAllocationGranularity);
    if (!raw) fatal("boot: VirtualAlloc out of memory");
    const uint64_t at = (reinterpret_cast<uint64_t>(raw) + kAllocationGranularity - 1) & ~(kAllocationGranularity - 1);
    gReservations[at] = {raw, size};
    return at;
}
uint64_t hostVirtualFree(uint64_t address, uint64_t size, uint64_t type) {
    if (type == kMemRelease) {
        const auto it = gReservations.find(address);
        if (it == gReservations.end() || size) fatal("boot: VirtualFree release of no reservation");
        std::free(it->second.raw);
        gReservations.erase(it);
    } else if (type == kMemDecommit) {
        if (!reservationOf(address, size)) fatal("boot: VirtualFree decommit outside a reservation");
        std::memset(reinterpret_cast<void*>(address), 0, size);
    } else {
        fatal("boot: VirtualFree type");
    }
    return 1;
}

// GTA's random seeds (BCryptGenRandom) and wall clock (_time64) are fixed, so runs repeat
uint64_t gRandomState = 0x9e3779b97f4a7c15ull;
constexpr int64_t kWallClock = 1790000000;  // 2026-09-21
uint64_t hostGenRandom(uint64_t buffer, uint64_t count) {
    for (uint64_t k = 0; k < static_cast<uint32_t>(count); ++k) {
        uint64_t z = (gRandomState += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        wr<uint8_t>(buffer + k, static_cast<uint8_t>(z ^ (z >> 31)));
    }
    return 0;
}
// gethostname(name, length): the machine's name, fixed like the seeds
uint64_t hostGethostname(uint64_t name, uint64_t length) {
    static const char kName[] = "tse";
    if (static_cast<int32_t>(length) < static_cast<int32_t>(sizeof kName)) fatal("boot: gethostname buffer");
    for (size_t k = 0; k < sizeof kName; ++k) wr<uint8_t>(name + k, static_cast<uint8_t>(kName[k]));
    return 0;
}
uint64_t hostTime64(uint64_t out) {
    if (out) wr<int64_t>(out, kWallClock);
    return static_cast<uint64_t>(kWallClock);
}

uint64_t hostCreateThread(uint64_t start, uint64_t parameter, uint64_t rsp) {
    gThreads.push_back({start, parameter});
    const uint64_t id = rd<uint64_t>(rsp + 0x28);
    if (id) wr<uint32_t>(id, static_cast<uint32_t>(gThreads.size()));
    return hostHandle();
}

// SYSTEM_INFO of one processor (the engine runs GTA's code on one thread)
void hostSystemInfo(uint64_t p) {
    liftMemset(p, 0, 0x30);
    wr<uint16_t>(p + 0x00, 9);  // PROCESSOR_ARCHITECTURE_AMD64
    wr<uint32_t>(p + 0x04, 0x1000);
    wr<uint64_t>(p + 0x08, 0x10000);
    wr<uint64_t>(p + 0x10, 0x7ffffffeffffull);
    wr<uint64_t>(p + 0x18, 1);
    wr<uint32_t>(p + 0x20, 1);
    wr<uint32_t>(p + 0x24, 8664);
    wr<uint32_t>(p + 0x28, 0x10000);
}
// MEMORYSTATUSEX: physical memory of the machine the recordings come from (0x138c40 caches the total)
uint64_t hostGlobalMemoryStatusEx(uint64_t p) {
    constexpr uint64_t kPhysical = 0xf99449000ull, kVirtual = 0x7ffffffe0000ull;
    wr<uint32_t>(p + 0x04, 0);
    wr<uint64_t>(p + 0x08, kPhysical);
    wr<uint64_t>(p + 0x10, kPhysical);
    wr<uint64_t>(p + 0x18, kPhysical);
    wr<uint64_t>(p + 0x20, kPhysical);
    wr<uint64_t>(p + 0x28, kVirtual);
    wr<uint64_t>(p + 0x30, kVirtual);
    wr<uint64_t>(p + 0x38, 0);
    return 1;
}
// OSVERSIONINFOA of Windows 10 22H2 (GTA's manifest declares Windows 10, so it is not shown 6.2)
uint64_t hostGetVersionEx(uint64_t p) {
    wr<uint32_t>(p + 0x04, 10);
    wr<uint32_t>(p + 0x08, 0);
    wr<uint32_t>(p + 0x0c, 19045);
    wr<uint32_t>(p + 0x10, 2);
    wr<uint8_t>(p + 0x14, 0);
    return 1;
}
// Files, read-only: GTA's working directory is the importer's files/ directory (engine/importer/Files.cs), named
// kGameDir in Win32 paths, and the local AppData and Documents folders are its appdata/ and documents/ (empty: a
// fresh install); every path GTA opens must be inside one of them. Error codes are Win32's (GetLastError).
constexpr char kGameDir[] = "C:\\GTAV\\";
constexpr char kLocalAppData[] = "C:\\Users\\tse\\AppData\\Local";
constexpr char kDocuments[] = "C:\\Users\\tse\\Documents";
std::filesystem::path gFilesRoot;
std::map<uint64_t, std::FILE*> gFiles;
uint32_t gLastError = 0;
constexpr uint64_t kInvalidHandle = ~0ull;
constexpr uint32_t kFileNotFound = 2, kInvalidFileAttributes = 0xffffffff, kAttributeNormal = 0x80,
                   kAttributeDirectory = 0x10, kGenericWrite = 0x40000000, kOpenExisting = 3;

std::string wideString(uint64_t wide) {
    std::string s;
    for (uint64_t k = 0;; ++k) {
        const uint16_t c = rd<uint16_t>(wide + 2 * k);
        if (!c) return s;
        if (c > 0x7f) fatal("boot: non-ASCII path");
        s.push_back(static_cast<char>(c));
    }
}
std::filesystem::path hostPath(uint64_t wide) {
    std::string p = wideString(wide);
    if (p.rfind(kGameDir, 0) == 0) p.erase(0, sizeof kGameDir - 1);
    if (p.rfind(kLocalAppData, 0) == 0) p = "appdata" + p.substr(sizeof kLocalAppData - 1);
    if (p.rfind(kDocuments, 0) == 0) p = "documents" + p.substr(sizeof kDocuments - 1);
    for (char& c : p)
        if (c == '\\') c = '/';
    if (p.empty() || p[0] == '/' || p.find(':') != std::string::npos || p.find("..") != std::string::npos)
        fatal("boot: path outside the files directory: " + p);
    return gFilesRoot / p;
}
// SHGetFolderPathW(window, csidl, token, flags, [rsp+0x20] path): CSIDL_LOCAL_APPDATA (0x1c), CSIDL_PERSONAL (5)
uint32_t hostShGetFolderPath(uint64_t csidl, uint64_t rsp) {
    if (csidl != 0x1c && csidl != 5) fatal("boot: SHGetFolderPathW of folder " + std::to_string(csidl));
    const char* path = csidl == 5 ? kDocuments : kLocalAppData;
    const uint64_t out = rd<uint64_t>(rsp + 0x20);
    for (size_t k = 0; k <= std::strlen(path); ++k) wr<uint16_t>(out + 2 * k, path[k]);
    return 0;
}
// GetFullPathNameW(name, size, buffer, filePart): a relative name is under kGameDir; '/' becomes '\\'
uint32_t hostGetFullPathName(uint64_t name, uint32_t size, uint64_t buffer, uint64_t filePart) {
    std::string p = wideString(name);
    for (char& c : p)
        if (c == '/') c = '\\';
    if (p.empty() || p[0] == '\\') fatal("boot: GetFullPathNameW of a rooted name: " + p);
    if (p.find(':') == std::string::npos) p = kGameDir + p;
    if (p.find("\\.") != std::string::npos) fatal("boot: GetFullPathNameW with dot segments: " + p);
    if (p.size() + 1 > size) return static_cast<uint32_t>(p.size() + 1);
    for (size_t k = 0; k <= p.size(); ++k) wr<uint16_t>(buffer + 2 * k, k < p.size() ? p[k] : 0);
    if (filePart) {
        const size_t slash = p.rfind('\\');
        wr<uint64_t>(filePart, slash + 1 == p.size() ? 0 : buffer + 2 * (slash + 1));
    }
    return static_cast<uint32_t>(p.size());
}
std::FILE* fileOf(uint64_t h) {
    const auto it = gFiles.find(h);
    if (it == gFiles.end()) fatal("boot: not a file handle");
    return it->second;
}
// CreateFileW(name, access, share, security, [rsp+0x20] disposition, flags, template)
uint64_t hostCreateFile(uint64_t name, uint64_t access, uint64_t rsp) {
    if ((access & kGenericWrite) || rd<uint32_t>(rsp + 0x20) != kOpenExisting) fatal("boot: CreateFileW for writing");
    const std::filesystem::path path = hostPath(name);
    std::FILE* f = std::filesystem::is_regular_file(path) ? std::fopen(path.c_str(), "rb") : nullptr;
    if (!f) {
        gLastError = kFileNotFound;
        return kInvalidHandle;
    }
    const uint64_t h = hostHandle();
    gFiles[h] = f;
    return h;
}
uint64_t hostCloseHandle(uint64_t h) {
    const auto it = gFiles.find(h);
    if (it != gFiles.end()) {
        std::fclose(it->second);
        gFiles.erase(it);
    }
    return 1;
}
// ReadFile(handle, buffer, count, read, [rsp+0x20] overlapped)
uint64_t hostReadFile(uint64_t h, uint64_t buffer, uint64_t count, uint64_t read, uint64_t rsp) {
    if (rd<uint64_t>(rsp + 0x20)) fatal("boot: overlapped ReadFile");
    const uint32_t n = static_cast<uint32_t>(count);
    std::FILE* f = fileOf(h);
    const size_t got = std::fread(reinterpret_cast<void*>(P(buffer, n)), 1, n, f);
    if (got < n && std::ferror(f)) fatal("boot: read failed");
    if (read) wr<uint32_t>(read, static_cast<uint32_t>(got));
    return 1;
}
// SetFilePointerEx(handle, distance, new position, method): FILE_BEGIN, FILE_CURRENT, FILE_END are SEEK_SET/CUR/END
uint64_t hostSetFilePointerEx(uint64_t h, uint64_t distance, uint64_t position, uint64_t method) {
    std::FILE* f = fileOf(h);
    if (std::fseek(f, static_cast<long>(static_cast<int64_t>(distance)), static_cast<int>(method)) != 0)
        fatal("boot: seek failed");
    if (position) wr<uint64_t>(position, static_cast<uint64_t>(std::ftell(f)));
    return 1;
}
uint64_t hostGetFileSizeEx(uint64_t h, uint64_t size) {
    std::FILE* f = fileOf(h);
    const long at = std::ftell(f);
    std::fseek(f, 0, SEEK_END);
    wr<uint64_t>(size, static_cast<uint64_t>(std::ftell(f)));
    std::fseek(f, at, SEEK_SET);
    return 1;
}
uint64_t hostGetFileAttributes(uint64_t name) {
    const std::filesystem::path path = hostPath(name);
    if (!std::filesystem::exists(path)) {
        gLastError = kFileNotFound;
        return kInvalidFileAttributes;
    }
    return std::filesystem::is_directory(path) ? kAttributeDirectory : kAttributeNormal;
}
// GetFileAttributesExW(name, GetFileExInfoStandard, WIN32_FILE_ATTRIBUTE_DATA*): attributes, three FILETIMEs, size
// high, size low. The times are 0: the game files' times are the archive's, which the importer does not keep.
uint64_t hostGetFileAttributesEx(uint64_t name, uint64_t level, uint64_t data) {
    if (level != 0) fatal("boot: GetFileAttributesExW info level");
    const std::filesystem::path path = hostPath(name);
    if (!std::filesystem::exists(path)) {
        gLastError = kFileNotFound;
        return 0;
    }
    const bool dir = std::filesystem::is_directory(path);
    const uint64_t size = dir ? 0 : std::filesystem::file_size(path);
    liftMemset(data, 0, 36);
    wr<uint32_t>(data, dir ? kAttributeDirectory : kAttributeNormal);
    wr<uint32_t>(data + 28, static_cast<uint32_t>(size >> 32));
    wr<uint32_t>(data + 32, static_cast<uint32_t>(size));
    return 1;
}

std::string readString(uint64_t s) {
    std::string r;
    for (uint8_t c; (c = rd<uint8_t>(s + r.size())) != 0;) r.push_back(static_cast<char>(c));
    return r;
}
uint64_t wideLength(uint64_t s) {
    uint64_t n = 0;
    while (rd<uint16_t>(s + 2 * n)) ++n;
    return n;
}
int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
uint64_t result(int r) { return static_cast<uint64_t>(static_cast<int64_t>(r)); }

uint64_t hostStrcmp(uint64_t a, uint64_t b) { return result(std::strcmp(readString(a).c_str(), readString(b).c_str())); }
uint64_t hostStrncmp(uint64_t a, uint64_t b, uint64_t n) {
    for (uint64_t k = 0; k < n; ++k) {
        const int x = rd<uint8_t>(a + k), y = rd<uint8_t>(b + k);
        if (x != y || !x) return result(x - y);
    }
    return 0;
}
uint64_t hostStrnicmp(uint64_t a, uint64_t b, uint64_t n) {
    for (uint64_t k = 0; k < n; ++k) {
        const int x = lower(rd<uint8_t>(a + k)), y = lower(rd<uint8_t>(b + k));
        if (x != y || !x) return result(x - y);
    }
    return 0;
}
uint64_t hostStricmp(uint64_t a, uint64_t b) { return hostStrnicmp(a, b, ~0ull); }
uint64_t hostStrchr(uint64_t s, uint64_t c) {
    for (uint64_t k = 0;; ++k) {
        const uint8_t x = rd<uint8_t>(s + k);
        if (x == static_cast<uint8_t>(c)) return s + k;
        if (!x) return 0;
    }
}
uint64_t hostStrrchr(uint64_t s, uint64_t c) {
    uint64_t last = 0;
    for (uint64_t k = 0;; ++k) {
        const uint8_t x = rd<uint8_t>(s + k);
        if (x == static_cast<uint8_t>(c)) last = s + k;
        if (!x) return last;
    }
}
uint64_t hostStrstr(uint64_t s, uint64_t t) {
    const std::string a = readString(s), b = readString(t);
    const size_t at = a.find(b);
    return at == std::string::npos ? 0 : s + at;
}
uint64_t hostWcscmp(uint64_t a, uint64_t b) {
    for (uint64_t k = 0;; k += 2) {
        const int x = rd<uint16_t>(a + k), y = rd<uint16_t>(b + k);
        if (x != y || !x) return result(x < y ? -1 : x > y ? 1 : 0);
    }
}
uint64_t hostWcsrchr(uint64_t s, uint64_t c) {
    uint64_t last = 0;
    for (uint64_t k = 0;; k += 2) {
        const uint16_t x = rd<uint16_t>(s + k);
        if (x == static_cast<uint16_t>(c)) last = s + k;
        if (!x) return last;
    }
}
uint64_t hostStrcspn(uint64_t s, uint64_t reject) {
    const std::string a = readString(s), b = readString(reject);
    return std::strcspn(a.c_str(), b.c_str());
}
uint64_t hostMemchr(uint64_t p, uint64_t c, uint64_t n) {
    for (uint64_t k = 0; k < n; ++k)
        if (rd<uint8_t>(p + k) == static_cast<uint8_t>(c)) return p + k;
    return 0;
}
// strtok(s, delimiters) on GTA's memory, with the CRT's one saved position
uint64_t hostStrtok(uint64_t s, uint64_t delimiters) {
    static uint64_t next = 0;
    const std::string d = readString(delimiters);
    uint64_t p = s ? s : next;
    if (!p) return 0;
    while (rd<uint8_t>(p) && d.find(static_cast<char>(rd<uint8_t>(p))) != std::string::npos) ++p;
    if (!rd<uint8_t>(p)) {
        next = 0;
        return 0;
    }
    uint64_t e = p;
    while (rd<uint8_t>(e) && d.find(static_cast<char>(rd<uint8_t>(e))) == std::string::npos) ++e;
    if (rd<uint8_t>(e)) {
        wr<uint8_t>(e, 0);
        next = e + 1;
    } else {
        next = 0;
    }
    return p;
}
// LoadLibraryA: the engine has no Direct3D; 0x1ecd390 skips its adapter query without D3D12.DLL and DXGI.DLL
uint64_t hostLoadLibraryA(uint64_t name) {
    const std::string n = readString(name);
    if (n != "D3D12.DLL" && n != "DXGI.DLL") fatal("boot: LoadLibraryA " + n);
    gLastError = 126;
    return 0;
}
uint64_t hostIsspace(uint64_t c) { return c == ' ' || (c >= '\t' && c <= '\r') ? 8 : 0; }
uint64_t hostAtoi(uint64_t s) { return result(std::atoi(readString(s).c_str())); }
uint64_t hostStrtoul(uint64_t s, uint64_t end, uint64_t base) {
    const std::string a = readString(s);
    char* e = nullptr;
    const unsigned long v = std::strtoul(a.c_str(), &e, static_cast<int>(base));
    if (end) wr<uint64_t>(end, s + static_cast<uint64_t>(e - a.c_str()));
    return static_cast<uint32_t>(v);
}
uint64_t hostStrtoui64(uint64_t s, uint64_t end, uint64_t base) {
    const std::string a = readString(s);
    char* e = nullptr;
    const unsigned long long v = std::strtoull(a.c_str(), &e, static_cast<int>(base));
    if (end) wr<uint64_t>(end, s + static_cast<uint64_t>(e - a.c_str()));
    return v;
}
double hostStrtod(uint64_t s, uint64_t end) {
    const std::string a = readString(s);
    char* e = nullptr;
    const double v = std::strtod(a.c_str(), &e);
    if (end) wr<uint64_t>(end, s + static_cast<uint64_t>(e - a.c_str()));
    return v;
}
uint64_t hostStrtol(uint64_t s, uint64_t end, uint64_t base) {
    const std::string a = readString(s);
    char* e = nullptr;
    const long v = std::strtol(a.c_str(), &e, static_cast<int>(base));
    if (end) wr<uint64_t>(end, s + static_cast<uint64_t>(e - a.c_str()));
    return static_cast<uint32_t>(std::clamp<long>(v, INT32_MIN, INT32_MAX));
}
uint64_t hostWcslen(uint64_t s) { return wideLength(s); }

// strcpy_s / strncpy_s / wcsncpy_s / wcsncat_s: up to count characters of src at dst + at; a copy that does not
// fit is fatal unless count is _TRUNCATE (~0), which cuts it and returns STRUNCATE (80)
constexpr uint64_t kTruncate = ~0ull;
uint64_t copyBounded(uint64_t dst, uint64_t dstSize, uint64_t at, uint64_t src, uint64_t count, unsigned width) {
    auto get = [&](uint64_t a) -> uint16_t { return width == 1 ? rd<uint8_t>(a) : rd<uint16_t>(a); };
    auto put = [&](uint64_t a, uint16_t v) { width == 1 ? wr<uint8_t>(a, static_cast<uint8_t>(v)) : wr<uint16_t>(a, v); };
    uint64_t n = 0;
    while (n < count && get(src + width * n)) ++n;
    bool cut = false;
    if (at + n + 1 > dstSize) {
        if (count != kTruncate) fatal("boot: string copy does not fit");
        n = dstSize - at - 1;
        cut = true;
    }
    for (uint64_t k = 0; k < n; ++k) put(dst + width * (at + k), get(src + width * k));
    put(dst + width * (at + n), 0);
    return cut ? 80 : 0;
}
uint64_t hostStrcpyS(uint64_t dst, uint64_t size, uint64_t src) {
    return copyBounded(dst, size, 0, src, readString(src).size(), 1);
}
uint64_t hostStrncpyS(uint64_t dst, uint64_t size, uint64_t src, uint64_t count) {
    return copyBounded(dst, size, 0, src, count, 1);
}
uint64_t hostWcsncpyS(uint64_t dst, uint64_t size, uint64_t src, uint64_t count) {
    return copyBounded(dst, size, 0, src, count, 2);
}
uint64_t hostWcsncatS(uint64_t dst, uint64_t size, uint64_t src, uint64_t count) {
    return copyBounded(dst, size, wideLength(dst), src, count, 2);
}
uint64_t hostItowS(uint64_t value, uint64_t buf, uint64_t size, uint64_t radix) {
    char text[72];
    const int32_t v = static_cast<int32_t>(value);
    if (radix == 10) std::snprintf(text, sizeof text, "%d", v);
    else if (radix == 16) std::snprintf(text, sizeof text, "%x", static_cast<uint32_t>(v));
    else fatal("boot: _itow_s radix " + std::to_string(radix));
    const uint64_t n = std::strlen(text);
    if (n + 1 > size) fatal("boot: _itow_s buffer too small");
    for (uint64_t k = 0; k <= n; ++k) wr<uint16_t>(buf + 2 * k, static_cast<uint8_t>(text[k]));
    return 0;
}

// MultiByteToWideChar(code page, flags, string, bytes (-1: through the terminator), out, out size): ASCII only
uint64_t hostMultiByteToWideChar(uint64_t, uint64_t, uint64_t s, uint64_t bytes, uint64_t rsp) {
    const uint64_t out = rd<uint64_t>(rsp + 0x20);
    const int32_t outSize = rd<int32_t>(rsp + 0x28);
    const int32_t inSize = static_cast<int32_t>(bytes);
    const uint64_t n = inSize < 0 ? readString(s).size() + 1 : static_cast<uint64_t>(inSize);
    if (outSize == 0) return n;
    if (n > static_cast<uint64_t>(outSize)) fatal("boot: MultiByteToWideChar buffer too small");
    for (uint64_t k = 0; k < n; ++k) {
        const uint8_t c = rd<uint8_t>(s + k);
        if (c >= 0x80) fatal("boot: MultiByteToWideChar of a non-ASCII string");
        wr<uint16_t>(out + 2 * k, c);
    }
    return n;
}
// WideCharToMultiByte(codePage, flags, s, chars, [rsp+0x20] out, [rsp+0x28] outSize, defaultChar, usedDefault)
uint64_t hostWideCharToMultiByte(uint64_t s, uint64_t chars, uint64_t rsp) {
    const uint64_t out = rd<uint64_t>(rsp + 0x20);
    const int32_t outSize = rd<int32_t>(rsp + 0x28);
    const int32_t inSize = static_cast<int32_t>(chars);
    const uint64_t n = inSize < 0 ? wideString(s).size() + 1 : static_cast<uint64_t>(inSize);
    if (outSize == 0) return n;
    if (n > static_cast<uint64_t>(outSize)) fatal("boot: WideCharToMultiByte buffer too small");
    for (uint64_t k = 0; k < n; ++k) {
        const uint16_t c = rd<uint16_t>(s + 2 * k);
        if (c >= 0x80) fatal("boot: WideCharToMultiByte of a non-ASCII string");
        wr<uint8_t>(out + k, static_cast<uint8_t>(c));
    }
    return n;
}

// The MSVC printf formatting of f with the va_list at arg (consecutive 8-byte slots, doubles for %f / %g / %e).
// wideStrings: a plain %s / %c is wide (the wide functions with _CRT_INTERNAL_PRINTF_LEGACY_WIDE_SPECIFIERS);
// %hs / %hc are narrow and %ls / %lc wide in either
std::string printfFormat(const std::string& f, uint64_t arg, bool wideStrings) {
    auto next = [&] { const uint64_t v = rd<uint64_t>(arg); arg += 8; return v; };
    std::string out;
    for (size_t i = 0; i < f.size(); ++i) {
        if (f[i] != '%') { out.push_back(f[i]); continue; }
        std::string spec = "%";
        while (++i < f.size() && std::strchr("-+ #0", f[i])) spec.push_back(f[i]);
        if (f[i] == '*') { spec += std::to_string(static_cast<int32_t>(next())); ++i; }
        while (i < f.size() && f[i] >= '0' && f[i] <= '9') spec.push_back(f[i++]);
        if (f[i] == '.') {
            spec.push_back(f[i++]);
            if (f[i] == '*') { spec += std::to_string(static_cast<int32_t>(next())); ++i; }
            while (i < f.size() && f[i] >= '0' && f[i] <= '9') spec.push_back(f[i++]);
        }
        bool wide = false, wideText = wideStrings;
        if (f.compare(i, 3, "I64") == 0 || f.compare(i, 2, "ll") == 0) { wide = true; i += f[i] == 'I' ? 3 : 2; }
        else if (f[i] == 'l' || f[i] == 'h' || f[i] == 'z') { wide = f[i] == 'z'; wideText = f[i] == 'l'; ++i; }
        const char c = f[i];
        char piece[512];
        if (c == '%') { out.push_back('%'); continue; }
        if (c == 'd' || c == 'i') {
            const uint64_t v = next();
            std::snprintf(piece, sizeof piece, (spec + "lld").c_str(),
                          wide ? static_cast<long long>(v) : static_cast<long long>(static_cast<int32_t>(v)));
        } else if (c == 'u' || c == 'x' || c == 'X' || c == 'o') {
            const uint64_t v = next();
            std::snprintf(piece, sizeof piece, (spec + "ll" + c).c_str(),
                          static_cast<unsigned long long>(wide ? v : static_cast<uint32_t>(v)));
        } else if (c == 'c') {
            const uint64_t v = next();
            if (wideText && (v & 0xffff) > 0x7f) fatal("boot: vsprintf of a non-ASCII wide character");
            std::snprintf(piece, sizeof piece, (spec + "c").c_str(), static_cast<int>(static_cast<uint8_t>(v)));
        } else if (c == 's') {
            const uint64_t s = next();
            std::snprintf(piece, sizeof piece, (spec + "s").c_str(), (wideText ? wideString(s) : readString(s)).c_str());
        } else if (c == 'p') {
            std::snprintf(piece, sizeof piece, "%016llX", static_cast<unsigned long long>(next()));
        } else if (c == 'f' || c == 'g' || c == 'e' || c == 'G' || c == 'E') {
            const uint64_t bits = next();
            double v;
            std::memcpy(&v, &bits, 8);
            std::snprintf(piece, sizeof piece, (spec + c).c_str(), v);
        } else {
            fatal(std::string("boot: vsprintf conversion %") + c);
        }
        out += piece;
    }
    return out;
}
// __stdio_common_vsprintf / __stdio_common_vswprintf(options, buffer, count, format, locale, va_list); count in
// characters
constexpr uint64_t kLegacyWideSpecifiers = 4;
uint64_t hostVsprintf(uint64_t, uint64_t buffer, uint64_t count, uint64_t format, uint64_t rsp) {
    const std::string out = printfFormat(readString(format), rd<uint64_t>(rsp + 0x28), false);
    if (out.size() + 1 > count) fatal("boot: vsprintf output does not fit");
    for (size_t k = 0; k < out.size(); ++k) wr<uint8_t>(buffer + k, static_cast<uint8_t>(out[k]));
    wr<uint8_t>(buffer + out.size(), 0);
    return out.size();
}
uint64_t hostVswprintf(uint64_t options, uint64_t buffer, uint64_t count, uint64_t format, uint64_t rsp) {
    const std::string out =
        printfFormat(wideString(format), rd<uint64_t>(rsp + 0x28), (options & kLegacyWideSpecifiers) != 0);
    if (out.size() + 1 > count) fatal("boot: vswprintf output does not fit");
    for (size_t k = 0; k < out.size(); ++k) wr<uint16_t>(buffer + 2 * k, static_cast<uint8_t>(out[k]));
    wr<uint16_t>(buffer + 2 * out.size(), 0);
    return out.size();
}

uint64_t hostStrcat(uint64_t d, uint64_t s) {
    uint64_t at = d;
    while (rd<uint8_t>(at)) ++at;
    for (uint64_t k = 0;; ++k) {
        const uint8_t c = rd<uint8_t>(s + k);
        wr<uint8_t>(at + k, c);
        if (!c) return d;
    }
}
uint64_t hostStrspn(uint64_t s, uint64_t accept) {
    const std::string a = readString(s), b = readString(accept);
    return std::strspn(a.c_str(), b.c_str());
}
uint64_t hostStrncat(uint64_t d, uint64_t s, uint64_t n) {
    uint64_t at = d;
    while (rd<uint8_t>(at)) ++at;
    for (uint64_t k = 0; k < n; ++k) {
        const uint8_t c = rd<uint8_t>(s + k);
        if (!c) break;
        wr<uint8_t>(at++, c);
    }
    wr<uint8_t>(at, 0);
    return d;
}

constexpr int kStaticInits = 1171;  // GTA's initializers: table 0x28386f0 slots 3..1173 (then nulls and the CRT's)

// GTA's stack for the translated code: the entry rsp is the return address slot, with GTA's shadow space above it
alignas(16) uint8_t gStack[1 << 20];
uint64_t stackTop() { return reinterpret_cast<uint64_t>(gStack) + sizeof gStack - 0x8000 + 8; }

#include "boot.inc"

}  // namespace

void boot(const std::string& cacheDir, timer::TimerHost& timer, uint64_t frequency) {
    mapGtaCode(cacheDir + "/gta_code.bin");
    gFilesRoot = cacheDir + "/files";
    gTimer = &timer;
    gFrequency = frequency;
    // the main thread's TLS block starts as a copy of .tls; the TLS callback 0x241a759 then sets +0x638 and runs the
    // thread_local initializer list 0x283abb0, which is empty
    std::memcpy(gTlsBlock, reinterpret_cast<const void*>(G(0x5083000)), 0x15ce8);
    gTlsBlock[0x638] = 1;
    using namespace f10460e0;
    for (int k = 0; k < kStaticInits; ++k) liftedCall(stackTop(), liftCode(rd<uint64_t>(G(0x28386f0) + 8ull * (3 + k))));
    liftedGameInit(stackTop(), nullptr);
    liftedPhysicsInit(stackTop());
    gTimer = nullptr;
}

uint32_t addFixedObject(uint64_t simulator, uint64_t inst) {
    return f10460e0::liftedAddFixedObject(stackTop(), reinterpret_cast<const void*>(simulator), reinterpret_cast<const void*>(inst));
}

}  // namespace tse::boot
