// Place the raw .yft pages recovered by fragment_pages.py through GTA's callback 0x4dac40 and its translation.
// Both sides start from the same dump (global/heap state); compare every resource word, then report live differences.
//   tse_fragment_place_oracle <memory.bin> <pages.tsfp> [--trace <out>]
#include "gta_dump.h"
#include "tse/vehicle_fragment.h"
#include "tse/simd.h"
#include "../src/core/lifted/teb.h"
#include "tse/physics_bounds.h"
#include "bounds_fixture.h"

namespace {
gd::run::GameMemory memory;
std::vector<uint64_t> extra;
bool tracing = false;
uint64_t liftSite = 0, liftTarget = 0;
uint64_t faultRcx = 0, faultRax = 0;
// The loader also reads TLS +0x15c78 (dependency stack, 0x1f119f6), beyond the physics replay block.
alignas(16) uint8_t loaderTls[0x20000];

void fault(int signal, siginfo_t* info, void* context) {
    auto& gr = static_cast<ucontext_t*>(context)->uc_mcontext.gregs;
    const uint64_t address = reinterpret_cast<uint64_t>(info->si_addr), page = address & ~0xfffull;
    if (signal == SIGSEGV && info->si_code == SEGV_MAPERR && memory.has(page) && extra.size() < 65536 &&
        mmap(reinterpret_cast<void*>(page), 0x1000, PROT_READ | PROT_WRITE,
             MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) == reinterpret_cast<void*>(page)) {
        extra.push_back(page);
        memory.read(page, reinterpret_cast<uint8_t*>(page));
        return;
    }
    faultRcx = gr[REG_RCX];
    faultRax = gr[REG_RAX];
    gd::run::g_fault_rip = gr[REG_RIP];
    gd::run::g_fault_addr = address;
    if (gd::run::g_in_call) siglongjmp(gd::run::g_call_jmp, signal);
    _exit(2);
}

void trap(int signal, siginfo_t* info, void* context) {
    if (tracing) gd::run::trace_step(static_cast<ucontext_t*>(context)->uc_mcontext.gregs[REG_RIP]);
    else fault(signal, info, context);
}

void unresolved(const char* name) {
    std::fprintf(stderr, "unresolved import %s\n", name);
    if (gd::run::g_in_call) siglongjmp(gd::run::g_call_jmp, 20);
    std::exit(2);
}

uint64_t word(const uint8_t* p) {
    uint64_t value;
    std::memcpy(&value, p, 8);
    return value;
}

struct Page {
    tse::bounds::ResourcePage map;
    std::vector<uint8_t> raw, live, original;
};

std::vector<Page> load(const char* path, uint64_t& imageBase) {
    FILE* f = std::fopen(path, "rb");
    uint8_t header[40];
    if (!f || std::fread(header, 1, sizeof header, f) != sizeof header || std::memcmp(header, "TSFP0001", 8)) {
        std::fprintf(stderr, "not a fragment_pages.py fixture: %s\n", path);
        std::exit(2);
    }
    imageBase = word(header + 8);
    uint32_t system, graphics;
    std::memcpy(&system, header + 16, 4);
    std::memcpy(&graphics, header + 20, 4);
    const auto expected = tse::bounds::resourcePages(system, graphics);
    const uint64_t count = word(header + 24);
    if (count != expected.size() || count == 0) std::exit(2);
    std::vector<Page> pages;
    for (const auto& e : expected) {
        uint64_t record[3];
        if (std::fread(record, sizeof record, 1, f) != 1 || record[0] != e.file || record[1] != e.size) std::exit(2);
        Page p{{record[0], record[1], record[2]}, std::vector<uint8_t>(e.size), std::vector<uint8_t>(e.size), {}};
        if (std::fread(p.raw.data(), 1, e.size, f) != e.size || std::fread(p.live.data(), 1, e.size, f) != e.size)
            std::exit(2);
        pages.push_back(std::move(p));
    }
    if (std::fgetc(f) != EOF) std::exit(2);
    std::fclose(f);
    std::printf("fixture: slot %lu, %zu pages\n", (unsigned long)word(header + 32), pages.size());
    return pages;
}
}  // namespace

uint64_t G(uint64_t rva) { return gd::g_exe.base + rva; }
uint64_t liftCode(uint64_t p) { return p - gd::g_exe.base; }
[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target) {
    liftSite = site;
    liftTarget = target;
    siglongjmp(gd::run::g_call_jmp, 21);
}
[[noreturn]] void liftUnreached(uint64_t rva) {
    liftSite = rva;
    siglongjmp(gd::run::g_call_jmp, 22);
}

int main(int argc, char** argv) {
    const char* tracePath = nullptr;
    const char* modulePath = nullptr;
    uint64_t moduleBase = 0;
    for (int i = 3; i < argc;) {
        if (!std::strcmp(argv[i], "--trace") && i + 1 < argc) { tracePath = argv[i + 1]; i += 2; }
        else if (!std::strcmp(argv[i], "--module") && i + 2 < argc) {
            modulePath = argv[i + 1];
            moduleBase = std::strtoull(argv[i + 2], nullptr, 0);
            i += 3;
        } else return 2;
    }
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s <memory.bin> <pages.tsfp> [--trace <out>] [--module <PE path> <base>]\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    uint64_t imageBase;
    auto pages = load(argv[2], imageBase);
    gd::load_images(TSE_GTA_DUMP, imageBase);
    gd::g_live = imageBase;
    if (modulePath) pe::map(modulePath, moduleBase);
    struct RecordedBuffers final : tse::veh::FragmentBuffers {
        // Installed vkd3d-proton d3d12core.dll Resource vf11 at RVA 0x3b4960 is mov rax,[rcx+0x158]; ret.
        // The original calls the mapped DLL; the translation hosts this renderer service on its recorded object.
        uint64_t gpuAddress(uint64_t buffer) const override { return word(reinterpret_cast<const uint8_t*>(buffer + 0x158)); }
    } buffers;
    struct FragmentFixture final : tse::traffic::TrafficServices {
        void call(LiftCpu& cpu,uint64_t target,bool import) final {
            // The original's two placement profiling callbacks are controlled identically below.
            if(!import && target==reinterpret_cast<uint64_t>(&gd::stub_void))return;
            common.call(cpu,target,import);
        }
        BoundsFixture common;
    } fixture;
    tse::traffic::TrafficServiceScope services(fixture);
    memory.open(argv[1]);
    if (memory.image_base != imageBase) {
        std::fprintf(stderr, "fixture and dump image bases differ\n");
        return 2;
    }
    pe::on_unresolved = unresolved;
    const auto [iat, bound] = gd::run::bound_iat(TSE_GTA_DUMP);
    auto globals = gd::run::writable_sections(TSE_GTA_DUMP);
    for (auto& w : globals) {
        for (uint64_t p = w.lo & ~0xfffull; p < w.hi; p += 0x1000) {
            const uint64_t live = p - gd::g_exe.base + imageBase;
            if (memory.has(live)) memory.read(live, reinterpret_cast<uint8_t*>(p));
        }
    }
    std::memcpy(reinterpret_cast<void*>(iat), bound.data(), bound.size());
    for (auto& w : globals)
        w.pristine.assign(reinterpret_cast<const uint8_t*>(w.lo), reinterpret_cast<const uint8_t*>(w.hi));

    std::set<uint64_t> resourcePages;
    for (const auto& p : pages)
        for (uint64_t a = p.map.memory & ~0xfffull; a < p.map.memory + p.map.size; a += 0x1000)
            if (resourcePages.insert(a).second &&
                mmap(reinterpret_cast<void*>(a), 0x1000, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != reinterpret_cast<void*>(a)) {
                std::fprintf(stderr, "resource address already mapped: %#lx\n", (unsigned long)a);
                return 2;
            }
    auto* stack = static_cast<uint8_t*>(mmap(nullptr, 0x82000, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (stack == MAP_FAILED || mprotect(stack + 0x1000, 0x80000, PROT_READ | PROT_WRITE)) return 2;
    const uint64_t rsp = reinterpret_cast<uint64_t>(stack + 0x80000 - 8);
    alignas(16) uint8_t alt[0x10000];
    stack_t ss{alt, 0, sizeof alt};
    sigaltstack(&ss, nullptr);
    struct sigaction action{};
    action.sa_sigaction = fault;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&action.sa_mask);
    for (int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE}) sigaction(s, &action, nullptr);
    action.sa_sigaction = gd::run::on_alarm;
    sigaction(SIGALRM, &action, nullptr);
    action.sa_sigaction = trap;
    sigaction(SIGTRAP, &action, nullptr);
    // _chkstk must preserve rax: patch_jump loads its host target into rax before the return.
    auto* chkstk = reinterpret_cast<uint8_t*>(G(0x241aa30));
    if (mprotect(reinterpret_cast<void*>(G(0x241aa30) & ~0xfffull), 0x1000,
                 PROT_READ | PROT_WRITE | PROT_EXEC)) return 2;
    *chkstk = 0xc3;
    *reinterpret_cast<uint64_t*>(G(0x28de4e8)) = reinterpret_cast<uint64_t>(&gd::stub_void);
    *reinterpret_cast<uint64_t*>(G(0x28de4f0)) = reinterpret_cast<uint64_t>(&gd::stub_void);
    for (auto& w : globals)
        w.pristine.assign(reinterpret_cast<const uint8_t*>(w.lo), reinterpret_cast<const uint8_t*>(w.hi));

    for (int side = 0; side < (tracePath ? 1 : 2); ++side) {
        for (auto& w : globals) std::memcpy(reinterpret_cast<void*>(w.lo), w.pristine.data(), w.pristine.size());
        for (uint64_t a : extra) memory.read(a, reinterpret_cast<uint8_t*>(a));
        std::memset(stack + 0x1000, 0, 0x80000);
        std::memset(loaderTls, 0, sizeof loaderTls);
        loaderTls[0x638] = 1;
        useTls(reinterpret_cast<uint64_t>(loaderTls));
        syscall(SYS_arch_prctl, ARCH_SET_GS, reinterpret_cast<uint64_t>(gTeb));
        tse::simd::setcsr(tse::kGtaMxcsr);
        std::vector<tse::bounds::ResourcePage> mapPages;
        for (const auto& p : pages) {
            std::memcpy(reinterpret_cast<void*>(p.map.memory), p.raw.data(), p.raw.size());
            mapPages.push_back(p.map);
        }
        alignas(16) uint8_t map[tse::bounds::kResourceMapSize];
        tse::bounds::buildResourceMap(map, mapPages);
        gd::run::Args args{};
        args.rdx = reinterpret_cast<uint64_t>(map);
        args.fn = G(0x4dac40);
        args.rsp = rsp;
        args.trace = tracePath != nullptr;
        tracing = args.trace;
        gd::run::g_in_call = true;
        const int stopped = sigsetjmp(gd::run::g_call_jmp, 1);
        if (!stopped) {
            alarm(30);
            if (side == 0) gd::run::invoke(&args);
            else tse::veh::placeFragment(rsp, reinterpret_cast<uint64_t>(map), buffers);
        }
        alarm(0);
        gd::run::g_in_call = false;
        tracing = false;
        if (tracePath) {
            std::sort(gd::run::g_steps.begin(), gd::run::g_steps.end());
            gd::run::g_steps.erase(std::unique(gd::run::g_steps.begin(), gd::run::g_steps.end()), gd::run::g_steps.end());
            FILE* f = std::fopen(tracePath, "w");
            if (!f) return 2;
            for (uint64_t rva : gd::run::g_steps) std::fprintf(f, "%lx\n", (unsigned long)rva);
            std::fclose(f);
            f = std::fopen((std::string(tracePath) + ".icalls").c_str(), "w");
            if (!f) return 2;
            for (auto [site, target] : gd::run::g_icalls_call) {
                if (target - gd::g_exe.base < gd::g_exe.size)
                    std::fprintf(f, "%lx rva %lx\n", (unsigned long)site, (unsigned long)(target - gd::g_exe.base));
                else std::fprintf(f, "%lx %lx\n", (unsigned long)site, (unsigned long)target);
            }
            std::fclose(f);
        }
        if (stopped) {
            std::printf("%s stopped %d: rip %#lx (rva %#lx), address %#lx, rcx %#lx rax %#lx, lift site %#lx target %#lx\n",
                        side ? "translation" : "original", stopped, (unsigned long)gd::run::g_fault_rip,
                        (unsigned long)(gd::run::g_fault_rip - gd::g_exe.base), (unsigned long)gd::run::g_fault_addr,
                        (unsigned long)faultRcx, (unsigned long)faultRax, (unsigned long)liftSite, (unsigned long)liftTarget);
            return 1;
        }
        if (side == 0) {
            for (auto& p : pages)
                p.original.assign(reinterpret_cast<const uint8_t*>(p.map.memory),
                                  reinterpret_cast<const uint8_t*>(p.map.memory + p.map.size));
            std::printf("original returned; %zu heap pages read\n", extra.size());
        }
    }
    if (tracePath) return 0;
    uint64_t checks = 0, differ = 0, liveDiffer = 0;
    for (const auto& p : pages)
        for (size_t o = 0; o < p.map.size; o += 8) {
            const uint64_t original = word(p.original.data() + o);
            const uint64_t got = word(reinterpret_cast<const uint8_t*>(p.map.memory + o));
            const uint64_t live = word(p.live.data() + o);
            checks++;
            if (got != original) {
                if (differ++ < 20) std::printf("file %#lx: port %#lx exe %#lx\n", (unsigned long)(p.map.file + o),
                                             (unsigned long)got, (unsigned long)original);
            }
            if (original != live && !(live - imageBase < gd::g_exe.size &&
                                      original - gd::g_exe.base == live - imageBase)) liveDiffer++;
        }
    std::printf("fragment_place: %lu words, translation/original %lu differ, original/live %lu differ -> %s\n",
                (unsigned long)checks, (unsigned long)differ, (unsigned long)liveDiffer,
                differ || liveDiffer ? "FAIL" : "PASS");
    return differ || liveDiffer ? 1 : 0;
}
