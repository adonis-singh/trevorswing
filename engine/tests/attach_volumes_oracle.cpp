// MSM2's attach volume database against Spider-Man2.exe's own code (mapped at its preferred base): the sphere
// database's Init 0x3159470 as GameplayBuiltVolumeSystem<SwingHintVolumeBuilt>::Init 0x1469140 calls it for .data
// 0x99e9dc0 (capacity GameplayBuiltVolumeMaxBuilttVolumes, 20 K in the ?i30 settings), Msm2AttachVolumes' inserts
// through 0x3159140 and the query 0x3159a10 run natively; the allocation 0x312bd60 is a test heap.
// Checked: every .tsvol record in the slot of its index (payload, sphere = record +0x4c, frame); the native query of
// random spheres around the volumes (one in 50 of radius 200-400 m, past the cap) and spheres touching a volume's to within 2 ulps (cap 0x600, as GatherVolumes 0xf423e0 / 0xf430b0) equal to Phase 1's
// (msm2host::VolumeIndex::spheres under GtaVolumeDatabase), record for record and in order.
//
//   tse_attach_volumes_oracle <volumes.tsvol> [queries]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <xmmintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "../../tests/math/pe.h"
#include "attach_volumes.h"

#define MSABI __attribute__((ms_abi))

namespace {

pe::Image g_exe;
uint64_t va(uint64_t rva) { return g_exe.base + rva; }
template <class F>
F fn(uint64_t rva) {
    return reinterpret_cast<F>(va(rva));
}

MSABI void* w_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* w_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }

// The allocator call 0x312bd60(allocator, size, name, alignment) as a test heap.
MSABI void* heap_alloc(void*, size_t n, const char*, uint64_t align) {
    void* p = std::aligned_alloc(align < 16 ? 16 : align, (n + 63) & ~size_t(63));
    std::memset(p, 0xcd, n);
    return p;
}

void patch(uint64_t rva, const void* target) {
    uint8_t* p = reinterpret_cast<uint8_t*>(va(rva));
    p[0] = 0x48, p[1] = 0xb8;  // movabs rax, target ; jmp rax
    std::memcpy(p + 2, &target, 8);
    p[10] = 0xff, p[11] = 0xe0;
}

alignas(16) uint8_t g_teb[0x2000];
void thread_setup() {
    _mm_setcsr(_mm_getcsr() | 0x8040);
    uint64_t self = reinterpret_cast<uint64_t>(g_teb);
    std::memcpy(g_teb + 0x30, &self, 8);
    if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
        std::perror("arch_prctl");
        std::abort();
    }
}

struct ExeModule final : tse::Msm2AttachVolumes::Module {
    uint8_t* at(uint64_t rva) override { return reinterpret_cast<uint8_t*>(va(rva)); }
    uint64_t call(uint32_t rva, std::initializer_list<uint64_t> args) override {
        if (args.size() != 4) std::abort();
        const uint64_t* a = args.begin();
        return fn<MSABI uint64_t (*)(uint64_t, uint64_t, uint64_t, uint64_t)>(rva)(a[0], a[1], a[2], a[3]);
    }
};

long g_checks = 0, g_bad = 0;
void check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok && ++g_bad <= 30) std::fprintf(stderr, "%s\n", what.c_str());
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: tse_attach_volumes_oracle <volumes.tsvol> [queries]\n");
        return 2;
    }
    const int queries = argc > 2 ? std::atoi(argv[2]) : 20000;
    g_exe = pe::map(std::string(std::getenv("HOME")) + "/Games/MSM2/Spider-Man2.exe");
    pe::bind_imports(g_exe, [](const std::string& dll, const std::string& n) -> uint64_t {
        if (dll == "vcruntime140.dll" && n == "memset") return reinterpret_cast<uint64_t>(&w_memset);
        if (dll == "vcruntime140.dll" && (n == "memcpy" || n == "memmove")) return reinterpret_cast<uint64_t>(&w_memmove);
        return 0;
    });
    thread_setup();
    patch(0x312bd60, reinterpret_cast<void*>(&heap_alloc));

    // 0x1469140: 0x3159470(db, allocator 0x2af3f10(), [0xc279af4], "Gameplay Built Volume DB").
    const uint64_t db = va(tse::Msm2AttachVolumes::kDatabase);
    static uint8_t allocator[0x100] = {};
    using Init = MSABI uint8_t (*)(uint64_t, void*, int32_t, const char*);
    if (!fn<Init>(0x3159470)(db, allocator, 20 * 1024, "Gameplay Built Volume DB")) {
        std::fprintf(stderr, "database Init failed\n");
        return 1;
    }
    *reinterpret_cast<uint32_t*>(va(tse::Msm2AttachVolumes::kFrame)) = 0x1234;

    ExeModule module;
    tse::Msm2AttachVolumes volumes(module, argv[1]);
    msm2host::VolumeIndex& index = volumes.volumes();
    const tsvol::Record* recs = index.records();
    const uint32_t n = uint32_t(index.count());

    // The database's arrays (0x3159470 / 0x3159140): spheres in blocks of 4 (x[4] y[4] z[4] r[4]), payloads, frames.
    const uint8_t* spheres = *reinterpret_cast<uint8_t* const*>(db);
    const uint64_t* payloads = *reinterpret_cast<uint64_t* const*>(db + 8);
    const uint32_t* frames = *reinterpret_cast<uint32_t* const*>(db + 0x10);
    for (uint32_t i = 0; i < n; ++i) {
        const float* blk = reinterpret_cast<const float*>(spheres + (i >> 2) * 0x40) + (i & 3);
        const tsvol::Record& r = recs[i];
        const bool ok = payloads[i] == reinterpret_cast<uint64_t>(&r) && frames[i] == 0x1234 &&
                        std::memcmp(&blk[0], &r.center[0], 4) == 0 && std::memcmp(&blk[4], &r.center[1], 4) == 0 &&
                        std::memcmp(&blk[8], &r.center[2], 4) == 0 && std::memcmp(&blk[12], &r.radius, 4) == 0;
        check(ok, "slot " + std::to_string(i) + " entry");
    }

    using Query = MSABI int (*)(uint64_t, const float*, const void**, int);
    std::mt19937 rng(11);
    auto uni = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
    std::vector<const void*> out(0x600);
    std::vector<const tsvol::Record*> phase1;
    long found = 0, most = 0;
    for (int q = 0; q < queries; ++q) {
        const tsvol::Record& at = recs[rng() % n];
        float s[4] = {at.center[0] + uni(-60, 60), at.center[1] + uni(-30, 30), at.center[2] + uni(-60, 60),
                      q % 50 == 0 ? uni(200.0f, 400.0f) : uni(0.5f, 60.0f)};
        // Every other query just touches the sphere of the volume it is placed by (radius = distance - its radius, nudged by up to 2 ulps):
        // the boundary of the test.
        if (q & 1) {
            const tsvol::Record& v = at;
            const float dx = v.center[0] - s[0], dy = v.center[1] - s[1], dz = v.center[2] - s[2];
            float r = std::sqrt(dy * dy + dx * dx + dz * dz) - v.radius;
            for (int k = int(rng() % 5) - 2; k; k += k > 0 ? -1 : 1) r = std::nextafter(r, k > 0 ? 1e9f : -1e9f);
            if (r < 0.0f) r = 0.0f;
            s[3] = r;
        }
        const int k = fn<Query>(tse::Msm2AttachVolumes::kQuery)(db, s, out.data(), 0x600);
        index.spheres({s[0], s[1], s[2]}, s[3], phase1);
        // GtaVolumeDatabase::query keeps the first `cap`.
        if (phase1.size() > 0x600) phase1.resize(0x600);
        bool same = size_t(k) == phase1.size();
        for (int i = 0; same && i < k; ++i) same = out[i] == phase1[i];
        check(same, "query " + std::to_string(q) + ": native " + std::to_string(k) + " volumes, Phase 1 " +
                        std::to_string(phase1.size()));
        found += k;
        most = std::max(most, long(k));
    }
    std::printf("%u volumes in slots 0..%u, %d queries (%ld volumes found, at most %ld of cap 0x600): %ld checks, %ld "
                "differences: %s\n",
                n, n - 1, queries, found, most, g_checks, g_bad, g_bad ? "FAIL" : "PASS");
    return g_bad ? 1 : 0;
}
