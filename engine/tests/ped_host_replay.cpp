// The ped physics step on an engine-built ped: the player's GTA5_Enhanced.exe mapped by tse::mapGtaImage, the ped's
// object graph loaded from a ped_image.py capture (tse::GtaCapture), and the five translations (ProcessPhysics, the
// collider job, the ground from the contacts, the write-back, the ground update) run in recorded order on that
// memory, as tse_ped_dump_trace --loop does on the dump, with its rules: bytes no dump covers go back to the capture
// before each call; the call's memory is compared with its pre dumps (4-byte words at the mapped addresses), then the
// dumps --loop applies are applied (the collider job only its image dumps, ProcessPhysics also those of the hooks
// inside it): all their words, or with --inputs only the words listed in the inputs file (lines "label +offset",
// --loop labels).
//
//   tse_ped_host_replay <capture> <GTA dir> <out> [--inputs file] [--access out] <recording dir>...
// <out> gets the differing words as --loop writes them; --access the first accesses of each call (writeAccess). Camera heading and pitch (the engine camera's input) are
// answered from the calls recorded inside the ProcessPhysics call.
#include <sys/mman.h>
#include <ucontext.h>

#include <algorithm>
#include <csetjmp>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "tse/simd.h"
#include "../../tests/common/recording.h"
#include "../src/core/lifted/runtime.h"
#include "../src/physics/ped/pedphys.h"
#include "ped_fixture.h"
#include "tse/gta_image.h"
#include "tse/gta_capture.h"

namespace {

sigjmp_buf g_jmp;
uint64_t g_faultRip = 0, g_faultAddr = 0, g_liftSite = 0, g_liftTarget = 0;
std::vector<simd::f32x4> g_heading, g_pitch;
size_t g_headingNext, g_pitchNext;

extern "C" char __executable_start;

tse::GtaImageRange g_image;
std::vector<uint8_t> g_pristine;
std::vector<uint64_t> g_dirty;  // image pages written since the recording's capture was loaded
std::map<uint64_t, std::vector<uint8_t>> g_imageBase;  // each written image page before its first write
bool g_keepBase = false;

// --access: during a call the image and the capture's blocks are PROT_NONE; each first access is logged (the
// instruction is then single-stepped and the page protected again).
bool g_accessOn = false;
std::vector<std::pair<uint64_t, uint64_t>> g_blocks;
struct Access {
    bool write;
    uint32_t value;
    uint64_t qword;  // the aligned 8 bytes holding the address, at the access
};
std::map<uint64_t, Access> g_firstAccess;
uint64_t g_trapPage = 0;

void dirty(uint64_t page) {
    if (g_keepBase) {
        if (g_imageBase.count(page)) return;
        g_imageBase[page].assign(reinterpret_cast<uint8_t*>(page), reinterpret_cast<uint8_t*>(page) + 0x1000);
    }
    g_dirty.push_back(page);
}

bool inBlocks(uint64_t a) {
    for (auto [lo, hi] : g_blocks)
        if (a >= lo && a < hi) return true;
    return false;
}

void protectTracked(int prot) {
    mprotect(reinterpret_cast<void*>(g_image.lo), g_image.hi - g_image.lo, prot == PROT_NONE ? PROT_NONE : PROT_READ);
    for (auto [lo, hi] : g_blocks) mprotect(reinterpret_cast<void*>(lo), hi - lo, prot);
}

void on_trap(int, siginfo_t*, void* ctx) {
    auto* uc = static_cast<ucontext_t*>(ctx);
    uc->uc_mcontext.gregs[REG_EFL] &= ~0x100ll;
    if (g_trapPage) mprotect(reinterpret_cast<void*>(g_trapPage), 0x1000, PROT_NONE);
    g_trapPage = 0;
}

void on_segv(int, siginfo_t* si, void* ctx) {
    uint64_t a = reinterpret_cast<uint64_t>(si->si_addr);
    bool image = a >= g_image.lo && a < g_image.hi;
    if (g_accessOn && si->si_code == SEGV_ACCERR && (image || inBlocks(a))) {
        auto* uc = static_cast<ucontext_t*>(ctx);
        uint64_t page = a & ~0xfffull;
        mprotect(reinterpret_cast<void*>(page), 0x1000, PROT_READ | PROT_WRITE);
        if (image) dirty(page);
        uint32_t v = 0;
        std::memcpy(&v, reinterpret_cast<void*>(a), (a & 0xfff) <= 0xffc ? 4 : 1);
        uint64_t q;
        std::memcpy(&q, reinterpret_cast<void*>(a & ~7ull), 8);
        g_firstAccess.emplace(a, Access{(uc->uc_mcontext.gregs[REG_ERR] & 2) != 0, v, q});
        g_trapPage = page;
        uc->uc_mcontext.gregs[REG_EFL] |= 0x100;
        return;
    }
    if (si->si_code == SEGV_ACCERR && image) {
        uint64_t page = a & ~0xfffull;
        mprotect(reinterpret_cast<void*>(page), 0x1000, PROT_READ | PROT_WRITE);
        dirty(page);
        return;
    }
    g_faultRip = static_cast<ucontext_t*>(ctx)->uc_mcontext.gregs[REG_RIP] - reinterpret_cast<uint64_t>(&__executable_start);
    g_faultAddr = a;
    siglongjmp(g_jmp, 1);
}

std::vector<const ts::Dump*> memoryDumps(const ts::CallRecord& r) {
    std::vector<const ts::Dump*> v;
    for (auto& d : r.dumps)
        if (d.ok && d.kind == 0) v.push_back(&d);
    return v;
}

std::string labelOf(const ts::Call& c, uint16_t id) {
    for (auto& dd : c.hook->dumps)
        if (dd.id == id) return dd.label;
    return "?";
}

const char* g_extraCall = nullptr;

template <class T>
T take(const std::vector<T>& v, size_t& next, const char* what) {
    if (next >= v.size()) {
        g_extraCall = what;
        siglongjmp(g_jmp, 4);
    }
    return v[next++];
}

}  // namespace

uint64_t G(uint64_t rva) { return tse::gtaAddr(rva); }
uint64_t liftCode(uint64_t p) { return p - tse::kGtaImageBase; }
[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target) {
    g_liftSite = site, g_liftTarget = target;
    siglongjmp(g_jmp, 3);
}
[[noreturn]] void liftUnreached(uint64_t rva) {
    g_liftSite = rva;
    siglongjmp(g_jmp, 2);
}

namespace tse::pedphys {
simd::f32x4 cameraHeading(uint64_t) { return take(g_heading, g_headingNext, "camera heading"); }
simd::f32x4 cameraPitch(uint64_t) { return take(g_pitch, g_pitchNext, "camera pitch"); }
}  // namespace tse::pedphys

// "call <n> hook <name> frame <f>", then "R|W <game address> <value>" per first access, as tse_ped_dump_trace
// --loop --access writes them (block pointers in the values mapped back to game addresses), for a per-call diff.
void writeAccess(FILE* f, size_t n, const ts::Call& c, const tse::GtaCapture& ped) {
    std::fprintf(f, "call %zu hook %s frame %llu\n", n, c.hook->name.c_str(), (unsigned long long)c.frame);
    auto blockLive = [&](uint64_t v) { return v >= g_image.lo && v < g_image.hi ? 0 : ped.live(v); };
    for (auto& [addr, acc] : g_firstAccess) {
        uint32_t v = acc.value;
        if (addr % 4 == 0)
            if (uint64_t l = blockLive(acc.qword)) v = static_cast<uint32_t>(addr % 8 ? l >> 32 : l);
        std::fprintf(f, "%c %lx %08x\n", acc.write ? 'W' : 'R', (unsigned long)ped.live(addr), v);
    }
}

int main(int argc, char** argv) {
    PedFixture physicsFixture(tse::pedphys::cameraHeading,tse::pedphys::cameraPitch);tse::traffic::TrafficServiceScope physicsServices(physicsFixture);
    if (argc < 5) {
        std::fprintf(stderr, "usage: %s <capture> <GTA dir> <out> [--inputs file] [--access out] <recording dir>...\n",
                     argv[0]);
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    std::string capture = argv[1], gtaDir = argv[2], outPath = argv[3];
    int a = 4;
    std::set<std::string> inputs;
    bool inputsOnly = false;
    if (std::string(argv[a]) == "--inputs") {
        inputsOnly = true;
        std::ifstream in(argv[a + 1]);
        for (std::string l; std::getline(in, l);)
            if (!l.empty() && l[0] != '#') inputs.insert(l);
        a += 2;
    }
    FILE* accessFile = nullptr;
    if (std::string(argv[a]) == "--access") {
        accessFile = std::fopen(argv[a + 1], "w");
        if (!accessFile) {
            std::fprintf(stderr, "cannot write %s\n", argv[a + 1]);
            return 2;
        }
        a += 2;
    }
    g_image = tse::mapGtaImage(gtaDir);
    g_pristine.assign(reinterpret_cast<const uint8_t*>(g_image.lo), reinterpret_cast<const uint8_t*>(g_image.hi));
    mprotect(reinterpret_cast<void*>(g_image.lo), g_image.hi - g_image.lo, PROT_READ);
    simd::setcsr(tse::kGtaMxcsr);
    struct sigaction sa{};
    sa.sa_sigaction = on_segv;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGBUS, &sa, nullptr);
    struct sigaction st{};
    st.sa_sigaction = on_trap;
    st.sa_flags = SA_SIGINFO;
    sigaction(SIGTRAP, &st, nullptr);

    struct Word {
        uint64_t differ = 0, compared = 0;
        uint32_t got = 0, want = 0;
        uint64_t frame = 0;
    };
    std::map<std::string, Word> words;
    std::map<std::string, uint64_t> stops, ran;
    uint64_t unmapped = 0;
    size_t accessCall = 0;
    for (; a < argc; a++) {
        auto rec = ts::Recording::load(argv[a]);
        for (uint64_t page : g_dirty) {
            std::memcpy(reinterpret_cast<void*>(page), g_pristine.data() + (page - g_image.lo), 0x1000);
            mprotect(reinterpret_cast<void*>(page), 0x1000, PROT_READ);
        }
        g_dirty.clear();
        g_imageBase.clear();
        auto pedp = std::make_unique<tse::GtaCapture>(capture);
        tse::pedphys::useTls(pedp->root("tls"));
        for (uint64_t page : g_dirty) mprotect(reinterpret_cast<void*>(page), 0x1000, PROT_READ);
        g_dirty.clear();
        g_keepBase = true;
        auto idx = [&](const ts::CallRecord* r) { return static_cast<size_t>(r - rec.records.data()); };
        std::vector<ts::Call> events, nested, camera, jobs = rec.calls("pj_job");
        for (const char* h : {"pp_process", "pj_vel", "pp_impacts", "pp_post", "pp_ground"})
            for (auto& c : rec.calls(h))
                if (c.pre && c.post) events.push_back(c);
        for (const char* h : {"pp_prestep", "pp_angvel", "pp_desvel", "pp_apply"})
            for (auto& c : rec.calls(h))
                if (c.pre) nested.push_back(c);
        for (const char* h : {"pp_camheading", "pp_camheading2"})
            for (auto& c : rec.calls(h)) camera.push_back(c);
        auto byIdx = [&](auto& x, auto& y) { return idx(x.pre) < idx(y.pre); };
        std::sort(events.begin(), events.end(), byIdx);
        std::sort(nested.begin(), nested.end(), byIdx);
        std::sort(camera.begin(), camera.end(), byIdx);
        // As --loop: bytes some dump covers carry over between calls, the rest goes back to the capture before each
        // call (block pages from blockBase, image pages a call wrote from the copy taken at their first write).
        std::map<uint64_t, std::vector<uint8_t>> covered;  // page -> byte flags
        for (auto* v : {&events, &nested, &jobs})
            for (auto& c : *v)
                for (auto* d : memoryDumps(*c.pre))
                    for (size_t k = 0; k < d->data.size();) {
                        uint64_t at = pedp->map(d->addr + k);
                        size_t n = std::min<size_t>(0x1000 - ((d->addr + k) & 0xfff), d->data.size() - k);
                        if (at) {
                            auto& cv = covered[at & ~0xfffull];
                            if (cv.empty()) cv.assign(0x1000, 0);
                            std::memset(cv.data() + (at & 0xfff), 1, n);
                        }
                        k += n;
                    }
        auto restorePage = [&](uint64_t page, const uint8_t* base) {
            auto cv = covered.find(page);
            if (cv == covered.end()) return std::memcpy(reinterpret_cast<void*>(page), base, 0x1000), void();
            for (uint32_t o = 0; o < 0x1000; o++)
                if (!cv->second[o]) reinterpret_cast<uint8_t*>(page)[o] = base[o];
        };
        std::vector<std::pair<uint64_t, std::vector<uint8_t>>> blockBase;
        for (auto [lo, hi] : pedp->blockRanges())
            blockBase.push_back({lo, std::vector<uint8_t>(reinterpret_cast<uint8_t*>(lo), reinterpret_cast<uint8_t*>(hi))});
        auto reset = [&] {
            for (auto& [lo, bytes] : blockBase)
                for (size_t o = 0; o < bytes.size(); o += 0x1000) restorePage(lo + o, bytes.data() + o);
            for (auto& [page, bytes] : g_imageBase) restorePage(page, bytes.data());
        };
        auto inImage = [&](const ts::Dump* d) {
            uint64_t m = pedp->map(d->addr);
            return m >= g_image.lo && m < g_image.hi;
        };
        // Pointers in dumped bytes (8-byte aligned words, tag bits kept) to this process's addresses.
        auto put = [&](const ts::Dump* d, uint32_t o, uint32_t n) {
            for (uint32_t k = o; k < o + n; k += 4) {
                uint64_t at = pedp->map(d->addr + k);
                if (!at) {
                    unmapped++;
                    continue;
                }
                std::memcpy(reinterpret_cast<void*>(at), d->data.data() + k, 4);
            }
            for (uint32_t k = (8 - d->addr % 8) % 8; k + 8 <= d->data.size(); k += 8) {
                if (k + 8 <= o || k >= o + n) continue;
                uint64_t v, at = pedp->map(d->addr + k);
                std::memcpy(&v, d->data.data() + k, 8);
                if (uint64_t m = pedp->map(v); m && at) std::memcpy(reinterpret_cast<void*>(at), &m, 8);
            }
        };
        auto key = [](const ts::Call& c, const ts::Dump* d, uint32_t o) {
            char k[96];
            std::snprintf(k, sizeof k, "%s %s +0x%x", c.hook->name.c_str(), labelOf(c, d->id).c_str(), o);
            return std::string(k);
        };
        auto inputKey = [](const ts::Call& c, const ts::Dump* d, uint32_t o) {
            char k[64];
            std::snprintf(k, sizeof k, "%s +0x%x", labelOf(c, d->id).c_str(), o);
            return std::string(k);
        };
        auto compare = [&](const ts::Call& c, const ts::Dump* d) {
            for (uint32_t o = 0; o + 4 <= d->data.size(); o += 4) {
                uint64_t at = pedp->map(d->addr + o);
                if (!at) continue;
                uint32_t want, got;
                std::memcpy(&want, d->data.data() + o, 4);
                uint64_t v8;
                if ((d->addr + o) % 8 == 0 && o + 8 <= d->data.size()) {
                    std::memcpy(&v8, d->data.data() + o, 8);
                    if (uint64_t m = pedp->map(v8)) want = static_cast<uint32_t>(m);
                } else if ((d->addr + o) % 8 == 4 && o >= 4) {
                    std::memcpy(&v8, d->data.data() + o - 4, 8);
                    if (uint64_t m = pedp->map(v8)) want = static_cast<uint32_t>(m >> 32);
                }
                std::memcpy(&got, reinterpret_cast<void*>(at), 4);
                Word& w = words[key(c, d, o)];
                w.compared++;
                if (got != want && w.differ++ == 0) w.got = got, w.want = want, w.frame = c.frame;
            }
        };
        auto apply = [&](const ts::Call& c, const ts::Dump* d) {
            if (!inputsOnly) return put(d, 0, d->data.size() & ~3u);
            for (uint32_t o = 0; o + 4 <= d->data.size(); o += 4)
                if (inputs.count(inputKey(c, d, o))) put(d, o, 4);
        };
        alignas(16) static uint8_t jobCopy[0x110];
        static uint32_t counter;
        static uint16_t index;
        static uint64_t array;
        static uint8_t outFlag;
        for (auto& c : events) {
            reset();
            const std::string& h = c.hook->name;
            const ts::Regs& r = c.pre_regs();
            const ts::Call* job = nullptr;
            if (h == "pj_vel") {
                for (const ts::Call& j : jobs)
                    if (j.pre->tid == c.pre->tid && idx(j.pre) < idx(c.pre) && idx(c.post) < idx(j.post)) job = &j;
                if (!job) {
                    stops["pj_vel outside a recorded job"]++;
                    continue;
                }
                for (auto* d : memoryDumps(*job->pre))
                    if (inImage(d)) compare(*job, d), apply(*job, d);
            } else {
                for (auto* d : memoryDumps(*c.pre)) compare(c, d);
            }
            if (h == "pp_process")
                for (auto& d : nested) {
                    if (d.pre->tid != c.pre->tid || idx(d.pre) < idx(c.pre) || idx(d.pre) > idx(c.post)) continue;
                    for (auto* x : memoryDumps(*d.pre)) apply(d, x);
                }
            if (h != "pj_vel")
                for (auto* d : memoryDumps(*c.pre)) apply(c, d);
            g_heading.clear(), g_pitch.clear();
            g_headingNext = g_pitchNext = 0;
            if (h == "pp_process")
                for (auto& d : camera) {
                    if (d.pre->tid != c.pre->tid || idx(d.pre) < idx(c.pre) || idx(d.pre) > idx(c.post)) continue;
                    const ts::Regs& pr = d.post_regs();
                    simd::f32x4 x0;
                    std::memcpy(&x0, pr.xmm[0], 16);
                    if (d.hook->name == "pp_camheading") g_heading.push_back(x0);
                    else g_pitch.push_back(x0);
                }
            uint64_t rcx = pedp->map(r.rcx);
            // 0x1049b30 passes the ground update a stack copy of the ped matrix (+0x60..+0x9f); the 16 bytes after it
            // are stale stack the update reads with one 16-byte load
            alignas(16) static uint8_t groundArg[0x50];
            // the translations' stack (pedphys.h), zeroed per call as ped_dump_trace's
            alignas(16) static uint8_t stack[0x40000];
            auto rsp = [] {
                std::memset(stack, 0, sizeof stack);
                return reinterpret_cast<uint64_t>(stack) + sizeof stack - 0x1000 - 8;
            };
            if (accessFile) {
                g_blocks = pedp->blockRanges();
                g_firstAccess.clear();
                g_accessOn = true;
                protectTracked(PROT_NONE);
            }
            int code = sigsetjmp(g_jmp, 1);
            if (code == 0) {
                if (h == "pp_process") tse::pedphys::processPhysics(rsp(), rcx, r.xmm_f(1), r.r8, r.r9);
                else if (h == "pp_post") tse::pedphys::postPhysics(rsp(), rcx, pedp->map(r.rdx), r.r8);
                else if (h == "pp_impacts") tse::pedphys::impacts(rsp(), rcx, pedp->map(r.rdx));
                else if (h == "pp_ground") {
                    std::memcpy(groundArg, reinterpret_cast<const void*>(rcx + 0x60), 0x40);
                    tse::pedphys::groundUpdate(rsp(), rcx, reinterpret_cast<uint64_t>(groundArg));
                }
                else {
                    counter = 0, index = 0, array = rcx, outFlag = 0;
                    auto jb = job->pre_dump("job");
                    std::memcpy(jobCopy, jb.data(), sizeof jobCopy);
                    for (size_t o = 0; o < sizeof jobCopy; o += 8) {
                        uint64_t v;
                        std::memcpy(&v, jobCopy + o, 8);
                        if (uint64_t m = pedp->map(v)) std::memcpy(jobCopy + o, &m, 8);
                    }
                    auto set = [](size_t o, uint64_t val, size_t n) { std::memcpy(jobCopy + o, &val, n); };
                    set(0x90, reinterpret_cast<uint64_t>(&counter), 8), set(0x98, 1, 4);
                    set(0xa0, reinterpret_cast<uint64_t>(&index), 8), set(0xa8, reinterpret_cast<uint64_t>(&array), 8);
                    set(0xe0, reinterpret_cast<uint64_t>(&outFlag), 8);
                    tse::pedphys::colliderJob(reinterpret_cast<uint64_t>(jobCopy));
                }
                ran[h]++;
            } else {
                char k[160];
                if (code == 1)
                    std::snprintf(k, sizeof k, "%s fault at binary +%#lx address %#lx", h.c_str(), (unsigned long)g_faultRip,
                                  (unsigned long)g_faultAddr);
                else if (code == 2)
                    std::snprintf(k, sizeof k, "%s unreached %#lx", h.c_str(), (unsigned long)g_liftSite);
                else if (code == 4)
                    std::snprintf(k, sizeof k, "%s more %s calls than recorded", h.c_str(), g_extraCall);
                else
                    std::snprintf(k, sizeof k, "%s bad target %#lx at %#lx", h.c_str(), (unsigned long)g_liftTarget,
                                  (unsigned long)g_liftSite);
                stops[k]++;
            }
            if (accessFile) {
                g_accessOn = false;
                protectTracked(PROT_READ | PROT_WRITE);
                writeAccess(accessFile, accessCall++, c, *pedp);
            }
        }
    }
    FILE* f = std::fopen(outPath.c_str(), "w");
    uint64_t differ = 0;
    for (auto& [k, w] : words) {
        if (!w.differ) continue;
        differ++;
        std::fprintf(f, "%s %lu %lu %08x %08x %lu\n", k.c_str(), (unsigned long)w.differ, (unsigned long)w.compared,
                     w.got, w.want, (unsigned long)w.frame);
    }
    std::fclose(f);
    for (auto& [k, v] : ran) std::printf("ran %s: %lu\n", k.c_str(), (unsigned long)v);
    for (auto& [k, v] : stops) std::printf("stopped: %s: %lu\n", k.c_str(), (unsigned long)v);
    std::printf("%zu words compared, %lu differ at least once, %lu dumped words outside the capture -> %s\n",
                words.size(), (unsigned long)differ, (unsigned long)unmapped, outPath.c_str());
    return 0;
}
