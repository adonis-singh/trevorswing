// The collision query boundary against Spider-Man2.exe's own code (mapped at its preferred base): the exe's query
// API (Coll_IssueRay 0x2c006d0, Coll_IssueSweep 0x2c00900, the capsule cast 0x2c007d0, the overlap 0x2c00680 and
// their sync forms 0x2c00720 / 0x2c00950 / 0x2c00830 / 0x2c006c0), its handle allocation 0x2bf2700, submission and
// recycling 0x2bf3830 / 0x2bf3870, completion 0x2bf4800 / 0x2bf4810, frame recycle 0x2bf4010, result getters
// (0x2beea10, 0x2beea90, 0x2beead0, 0x2beeac0) and hit accessors run natively; only the cut functions
// (Msm2WorldQueries::cut) are patched, each to a thunk that passes the native caller's registers and stack to
// Msm2WorldQueries::dispatch as the translation's --call statement does. Controlled boundaries: the query
// service's heap (0x3132850 alloc, 0x31329a0 free, spin lock 0x2beb920 / 0x2beb9e0) is a test heap and the SRW
// locks are single-threaded no-ops; the service starts as its init 0x2bf3680 leaves it (slots free, stack
// 0..0xfff, no job group).
// Checked over random frames of async and sync queries on GTA scenes: every handle's slot and generation (frame
// + frame / 0xffff + 1), Live / Done before and after completion, every result the native getters and accessors
// read equal byte for byte to msm2host::coll's answer for the same arguments, consumed handles, the frame recycle
// freeing every result (taken or not) with its command and every sync result list.
//
//   tse_world_queries_oracle <cache> <ipl_active.txt> <volumes.tsvol> [frames]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <xmmintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "../../tests/math/pe.h"
#include "coll_answer.h"
#include "coords.h"
#include "engine_world.h"
#include "world_queries.h"

#define MSABI __attribute__((ms_abi))

namespace coll = msm2::coll;
using msm2::Vec3;

namespace {

pe::Image g_exe;
uint64_t va(uint64_t rva) { return g_exe.base + rva; }
template <class F>
F fn(uint64_t rva) {
    return reinterpret_cast<F>(va(rva));
}

MSABI void* w_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* w_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }
MSABI void stub_void() {}

// The service heap (0x3132850 / 0x31329a0) as a test heap.
std::set<void*> g_heap;
MSABI void* heap_alloc(void*, size_t n) {
    void* p = std::aligned_alloc(16, (n + 15) & ~size_t(15));
    std::memset(p, 0xcd, n);
    g_heap.insert(p);
    return p;
}
MSABI void heap_free(void*, void* p) {
    if (!g_heap.erase(p)) {
        std::fprintf(stderr, "heap free of %p not allocated\n", p);
        std::abort();
    }
    std::free(p);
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

struct ExeModule final : tse::Msm2WorldQueries::Module {
    uint8_t* at(uint64_t rva) override { return reinterpret_cast<uint8_t*>(va(rva)); }
    uint64_t call(uint32_t rva, uint64_t rcx, uint64_t rdx) override {
        return fn<MSABI uint64_t (*)(uint64_t, uint64_t)>(rva)(rcx, rdx);
    }
    void lock(uint64_t) override {}
    void unlock(uint64_t) override {}
};

tse::Msm2WorldQueries* g_service;
long g_commands = 0;  // built minus released

}  // namespace

// The thunks: a native call of a cut function arrives with its arguments in rcx, rdx, r8, r9 / xmm0..3 and on the
// stack; the thunk records the xmm registers and the entry rsp, then jumps to wq_entry, which sees the same
// integer registers and builds the translation's register file.
extern "C" {
uint64_t wq_rsp;
uint32_t wq_rva;
alignas(16) float wq_xmm[4][4];
MSABI uint64_t wq_entry(uint64_t rcx, uint64_t rdx, uint64_t r8, uint64_t r9) {
    msm2::lifted::Cpu c{};
    c.g[1] = rcx, c.g[2] = rdx, c.g[8] = r8, c.g[9] = r9, c.g[4] = wq_rsp;
    for (int i = 0; i < 4; i++) c.x[i] = simd::loadu_ps(wq_xmm[i]);
    const uint32_t rva = wq_rva;
    if (rva == tse::Msm2WorldQueries::kRelease) --g_commands;
    g_service->dispatch(c, rva, wq_rsp);
    if (rva >= tse::Msm2WorldQueries::kBuildOverlap && rva <= tse::Msm2WorldQueries::kBuildSweep && c.g[0])
        ++g_commands;
    return c.g[0];
}
}
#define WQ_THUNK(rva)                                                                                   \
    extern "C" __attribute__((naked)) void wq_thunk_##rva() {                                          \
        asm volatile("mov %rsp, wq_rsp(%rip)\n movups %xmm0, wq_xmm(%rip)\n movups %xmm1, wq_xmm+16(%rip)\n" \
                     "movups %xmm2, wq_xmm+32(%rip)\n movups %xmm3, wq_xmm+48(%rip)\n"                \
                     "movl $" #rva ", wq_rva(%rip)\n jmp wq_entry\n");                                 \
    }
WQ_THUNK(0x2bef5f0)
WQ_THUNK(0x2befb30)
WQ_THUNK(0x2bf0670)
WQ_THUNK(0x2bf1070)
WQ_THUNK(0x2bee430)
WQ_THUNK(0x2bee4f0)
WQ_THUNK(0x2bee680)
WQ_THUNK(0x2bee8f0)
WQ_THUNK(0x2bf38b0)
WQ_THUNK(0x2bf4820)
WQ_THUNK(0x2bee9c0)

namespace {

long g_checks = 0, g_bad = 0;
void check(bool ok, const char* what, long frame) {
    ++g_checks;
    if (!ok && ++g_bad <= 30) std::fprintf(stderr, "frame %ld: %s\n", frame, what);
}

bool sameHits(const coll::HitList* l, const std::vector<coll::Hit>& want) {
    if (!l) return want.empty();
    return l->count == want.size() && std::memcmp(l->hits, want.data(), want.size() * sizeof(coll::Hit)) == 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) tse::fatal("usage: tse_world_queries_oracle <cache> <ipl_active.txt> <volumes.tsvol> [frames]");
    const int frames = argc > 4 ? std::atoi(argv[4]) : 300;
    tse::Cache cache(argv[1]);
    auto groups = tse::readIplGroups(argv[2]);
    tse::WorldView view(cache, groups);
    tse::CollisionWorld cw(cache, view, groups);
    tse::EngineWorld world(cw, argv[3]);

    g_exe = pe::map(std::string(std::getenv("HOME")) + "/Games/MSM2/Spider-Man2.exe");
    pe::bind_imports(g_exe, [](const std::string& dll, const std::string& n) -> uint64_t {
        if (dll == "vcruntime140.dll" && n == "memset") return reinterpret_cast<uint64_t>(&w_memset);
        if (dll == "vcruntime140.dll" && (n == "memcpy" || n == "memmove")) return reinterpret_cast<uint64_t>(&w_memmove);
        if (dll == "kernel32.dll" && n.find("SRWLock") != std::string::npos) return reinterpret_cast<uint64_t>(&stub_void);
        return 0;
    });
    thread_setup();
    patch(0x3132850, reinterpret_cast<void*>(&heap_alloc));
    patch(0x31329a0, reinterpret_cast<void*>(&heap_free));
    patch(0x2beb920, reinterpret_cast<void*>(&stub_void));
    patch(0x2beb9e0, reinterpret_cast<void*>(&stub_void));
    const std::map<uint32_t, void (*)()> thunks = {
        {0x2bef5f0, wq_thunk_0x2bef5f0}, {0x2befb30, wq_thunk_0x2befb30}, {0x2bf0670, wq_thunk_0x2bf0670},
        {0x2bf1070, wq_thunk_0x2bf1070}, {0x2bee430, wq_thunk_0x2bee430}, {0x2bee4f0, wq_thunk_0x2bee4f0},
        {0x2bee680, wq_thunk_0x2bee680}, {0x2bee8f0, wq_thunk_0x2bee8f0}, {0x2bf38b0, wq_thunk_0x2bf38b0},
        {0x2bf4820, wq_thunk_0x2bf4820}, {0x2bee9c0, wq_thunk_0x2bee9c0}};
    for (uint32_t rva : tse::Msm2WorldQueries::cut())
        if (thunks.count(rva)) patch(rva, reinterpret_cast<void*>(thunks.at(rva)));

    // The service as 0x2bf3680 leaves it: free stack 0..0xfff (count 0x1000), a job queue object with no group.
    uint8_t* svc = reinterpret_cast<uint8_t*>(va(coll::kService));
    static uint8_t jobs[0x1ce8] = {};
    *reinterpret_cast<uint16_t*>(jobs + 0x1ce0) = 0xff00;
    *reinterpret_cast<uint8_t**>(svc) = jobs;
    for (int i = 0; i < 0x1000; i++) reinterpret_cast<uint16_t*>(svc + coll::kFreeSlots)[i] = uint16_t(i);
    *reinterpret_cast<int32_t*>(svc + coll::kFreeSlots + 0x2000) = 0x1000;
    *reinterpret_cast<uint64_t*>(va(coll::kWorldPtr)) = va(coll::kService - 0x90);

    ExeModule module;
    tse::Msm2WorldQueries service(world, module);
    g_service = &service;
    const uint64_t worldObj = va(coll::kService - 0x90), service0 = va(coll::kService);

    using IssueRay = MSABI uint32_t* (*)(uint64_t, uint32_t*, const coll::Request*, const Vec3*, const Vec3*, uint8_t,
                                         uint8_t, const char*);
    using IssueSweep = MSABI uint32_t* (*)(uint64_t, uint32_t*, const coll::Request*, const Vec3*, const Vec3*, float,
                                           uint8_t, const char*);
    using IssueCapsule = MSABI uint32_t* (*)(uint64_t, uint32_t*, const coll::Request*, const Vec3*, const Vec3*, float,
                                             const Vec3*, uint8_t, const char*);
    using IssueOverlap = MSABI uint32_t* (*)(uint64_t, uint32_t*, const coll::Request*, const Vec3*, float, uint8_t,
                                             const char*);
    using RayNow = MSABI coll::HitList* (*)(uint64_t, const coll::Request*, const Vec3*, const Vec3*, const char*);
    using SweepNow = MSABI coll::HitList* (*)(uint64_t, const coll::Request*, const Vec3*, const Vec3*, float,
                                              const char*);
    using CapsuleNow = MSABI coll::HitList* (*)(uint64_t, const coll::Request*, const Vec3*, const Vec3*, float,
                                                const Vec3*, const char*);
    using OverlapNow = MSABI coll::HitList* (*)(uint64_t, const coll::Request*, const Vec3*, float, const char*);
    using Handle = MSABI uint64_t (*)(uint32_t*);
    using Frame = MSABI void (*)(uint64_t);
    using HitAt = MSABI const void* (*)(const coll::HitList*, int);
    using HitU32 = MSABI uint32_t (*)(const coll::HitList*, int);
    using EntityId = MSABI uint32_t* (*)(const coll::HitList*, uint32_t*, int);
    using Count = MSABI uint16_t (*)(const coll::HitList*);

    std::mt19937 rng(11);
    auto uni = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
    auto dir = [&] {
        Vec3 d;
        do d = {uni(-1, 1), uni(-1, 1), uni(-1, 1)};
        while (msm2host::dot(d, d) > 1 || msm2host::dot(d, d) < 1e-4f);
        return d * (1 / msm2host::length(d));
    };
    const tse::Probe down = tse::losProbe(1 | 16, 0);
    auto place = [&] {
        for (;;) {
            tse::CollisionHit g;
            const float x = uni(-300, 600), y = uni(-1300, -600);
            if (cw.segment({x, y, 400}, {x, y, -50}, down, g))
                return msm2host::toMsm2({g.pos.x + uni(-2, 2), g.pos.y + uni(-2, 2), g.pos.z + uni(0.2f, 2.5f)});
        }
    };

    struct Pending {
        uint32_t handle;
        std::vector<coll::Hit> want;
        long frame;
        bool take;
    };
    std::vector<Pending> pending;
    std::vector<msm2host::RayHit> scratch;
    long issued = 0, syncs = 0, taken = 0, hitsSeen = 0;
    for (long f = 1; f <= frames; f++) {
        *reinterpret_cast<uint32_t*>(va(0xc10e6f4)) = uint32_t(f);
        const uint16_t gen = uint16_t(f / 0xffff + 1 + f);
        const Vec3 base = place();
        for (int k = 0; k < 6; k++) {
            coll::Request req{};
            req.exclusion = -1;
            req.maxHits = 1;
            // A preset's mask, query layer 0 or 1, and one request in eight with an include set (meets no GTA
            // surface: mask 0x800, a bit no surface has).
            req.mask = msm2host::coll::presetMask(uint32_t(rng() % 20));
            req._8 = uint8_t(rng() % 2);
            if (rng() % 8 == 0) req.flags |= 1;
            const uint16_t m = req.flags & 1 ? 0x800 : req.mask;
            const Vec3 to = base + dir() * uni(0.5f, 25.0f), b = base + Vec3{0, uni(0.0f, 1.2f), 0};
            const Vec3 move = dir() * uni(0.05f, 4.0f);
            const float r = uni(0.05f, 0.6f), R = uni(0.3f, 2.0f);
            const uint8_t kind = uint8_t(1 + rng() % 2);
            const int what = int(rng() % 4);
            Pending p{0xdeadbeef, {}, f, rng() % 4 != 0};
            coll::Hit h;
            switch (what) {
            case 0:
                fn<IssueRay>(0x2c006d0)(worldObj, &p.handle, &req, &base, &to, 0, kind, "ray");
                if (msm2host::coll::ray(world, base, to, m, h)) p.want = {h};
                break;
            case 1:
                fn<IssueSweep>(0x2c00900)(worldObj, &p.handle, &req, &base, &to, r, kind, "sweep");
                if (msm2host::coll::sweep(world, base, to, r, m, h)) p.want = {h};
                break;
            case 2:
                fn<IssueCapsule>(0x2c007d0)(worldObj, &p.handle, &req, &base, &b, r, &move, kind, "capsule");
                if (msm2host::coll::capsule(world, base, b, r, move, m, h)) p.want = {h};
                break;
            default:
                req.maxHits = 0x40;
                fn<IssueOverlap>(0x2c00680)(worldObj, &p.handle, &req, &base, R, kind, "overlap");
                p.want = msm2host::coll::overlap(world, base, R, 0x40, m, scratch);
            }
            ++issued;
            check((p.handle & 0xffff) < 0x1000 && p.handle >> 16 == gen, "handle slot / generation", f);
            check((fn<Handle>(0x2beead0)(&p.handle) & 0xff) == 1, "issued handle live", f);
            check((fn<Handle>(0x2beeac0)(&p.handle) & 0xff) == 0, "issued handle not done", f);
            pending.push_back(p);

            // The sync forms.
            const coll::HitList* l = nullptr;
            std::vector<coll::Hit> want;
            switch (what) {
            case 0:
                l = fn<RayNow>(0x2c00720)(worldObj, &req, &base, &to, "ray now");
                if (msm2host::coll::rayNow(world, base, to, m, h)) want = {h};
                break;
            case 1:
                l = fn<SweepNow>(0x2c00950)(worldObj, &req, &base, &to, r, "sweep now");
                if (msm2host::coll::sweep(world, base, to, r, m, h)) want = {h};
                break;
            case 2:
                l = fn<CapsuleNow>(0x2c00830)(worldObj, &req, &base, &b, r, &move, "capsule now");
                if (msm2host::coll::capsule(world, base, b, r, move, m, h)) want = {h};
                break;
            default:
                l = fn<OverlapNow>(0x2c006c0)(worldObj, &req, &base, R, "overlap now");
                want = msm2host::coll::overlap(world, base, R, 0x40, m, scratch);
            }
            ++syncs;
            check(sameHits(l, want), "sync result", f);
            if (l && l->count) {
                check(fn<Count>(0x2bf18b0)(l) == want.size(), "count accessor", f);
                for (int i = 0; i < l->count; i++) {
                    check(fn<HitAt>(0x2bf1a40)(l, i) == &l->hits[i].pos, "position accessor", f);
                    check(fn<HitAt>(0x2bf1960)(l, i) == &l->hits[i].normal, "normal accessor", f);
                    check(fn<HitU32>(0x2bf1880)(l, i) == want[i].flags, "flags accessor", f);
                    uint32_t id = 1;
                    fn<EntityId>(0x2bf17e0)(l, &id, i);
                    check(id == 0, "entity id accessor", f);
                    check(fn<HitU32>(0x2bf1720)(l, i) == 0, "actor accessor", f);
                }
            }
        }
        // The frame: submission (with the recycle of completed slots), completion, then the results are read.
        fn<Frame>(0x2bf3830)(service0);
        fn<Frame>(0x2bf3870)(service0);
        fn<Frame>(0x2bf4800)(service0);
        fn<Frame>(0x2bf4810)(service0);
        for (Pending& p : pending) {
            if (p.frame != f) continue;
            check((fn<Handle>(0x2beeac0)(&p.handle) & 0xff) == 1, "completed handle done", f);
            const auto* peek = reinterpret_cast<const coll::HitList*>(fn<Handle>(0x2beea90)(&p.handle));
            check(sameHits(peek, p.want), "peek result", f);
            if (!p.take) continue;
            uint32_t h = p.handle;
            const auto* got = reinterpret_cast<const coll::HitList*>(fn<Handle>(0x2beea10)(&h));
            check(sameHits(got, p.want), "taken result", f);
            check(h == 0xffff, "taken handle cleared", f);
            check(fn<Handle>(0x2beea90)(&p.handle) == 0, "taken handle no longer peeks", f);
            ++taken;
            hitsSeen += p.want.size();
        }
        fn<Frame>(0x2bf4010)(service0);
        check(g_heap.empty(), "the frame recycle freed every sync result", f);
        // Commands alive: the slots holding one (the recycle released the rest).
        long held = 0;
        for (int s = 0; s < 0x1000; s++) held += reinterpret_cast<coll::Slot*>(svc + coll::kSlots)[s].command != 0;
        check(held == g_commands, "every released command's slot cleared, no command leaked", f);
        // The frame recycle marks every completed result taken and frees it with its command: untaken handles of
        // this frame no longer peek.
        for (const Pending& p : pending) {
            uint32_t h = p.handle;
            check(fn<Handle>(0x2beea90)(&h) == 0, "untaken result freed by the frame recycle", f);
        }
        check(held == 0, "no command held after the frame recycle", f);
        pending.clear();
    }
    std::printf("%ld frames, %ld async queries (%ld taken, %ld hits), %ld sync queries: %ld checks, %ld differences: %s\n",
                long(frames), issued, taken, hitsSeen, syncs, g_checks, g_bad, g_bad ? "FAIL" : "PASS");
    return g_bad ? 1 : 0;
}
