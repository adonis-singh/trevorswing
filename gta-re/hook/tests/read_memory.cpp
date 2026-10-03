// Production GTA graph/range/expression reads with freed, protected and concurrently changing pages.
#include "common.h"
#include "MinHook.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

uintptr_t g_image_base;
uint64_t g_image_size;
std::string g_repo, g_dir;
void log(const char*, ...) {}
[[noreturn]] void fatal(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    std::exit(1);
}
void pad_on_frame(uint64_t) {}

extern "C" __attribute__((noinline)) uint64_t page_call(uint64_t) {
    asm volatile("nop; nop; nop; nop; nop; nop; nop; nop");
    return 73;
}
extern "C" __attribute__((noinline)) uint64_t count_call(uint64_t) {
    asm volatile("nop; nop; nop; nop; nop; nop; nop; nop");
    return 91;
}
static uint8_t* page;
static volatile LONG running;
static DWORD WINAPI permissions(void*) {
    DWORD old;
    while (running) {
        VirtualProtect(page, 0x1000, PAGE_NOACCESS, &old);
        Sleep(0);
        VirtualProtect(page, 0x1000, PAGE_READWRITE, &old);
        Sleep(0);
    }
    return 0;
}
static void call() {
    if (page_call(reinterpret_cast<uint64_t>(page)) != 73) fatal("hook changed native return");
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    g_repo = argv[1];
    g_image_base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(g_image_base);
    g_image_size = reinterpret_cast<IMAGE_NT_HEADERS64*>(g_image_base + dos->e_lfanew)->OptionalHeader.SizeOfImage;
    if (MH_Initialize() != MH_OK) fatal("MinHook initialization failed");
    hooks_init();
    const std::string spec = g_repo + "\\read.spec";
    FILE* f = fopen(spec.c_str(), "w");
    fprintf(f, "hook page %llx\n  pre regs\n  pre bytes rcx 0x1000\n  graph reach rcx 0x1000 1 4\n  post regs\n",
            reinterpret_cast<uint64_t>(&page_call) - g_image_base);
    fprintf(f, "hook nonempty %llx\n  when d[rcx] != 0\n  pre regs\n  pre count rcx 4\n  post regs\n",
            reinterpret_cast<uint64_t>(&count_call) - g_image_base);
    fclose(f);
    load_spec(spec);
    page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    auto* child = VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!page || !child) fatal("VirtualAlloc failed");
    memset(page, 0x5a, 0x1000);
    memset(child, 0x6b, 0x1000);
    *reinterpret_cast<uint64_t*>(page) = reinterpret_cast<uint64_t>(child);
    const auto deref = parse_expr("[rcx]");
    for (const char* name : {"r8d", "@r8d"}) {
        Ctx a{}, b{};
        a.gpr[8] = 0xaabbccdd12345678ull;
        b.gpr[8] = 0x1122334487654321ull;
        uint64_t n = 0;
        if (!eval_expr(*parse_expr(name), a, b, &n) || n != (name[0] == '@' ? 0x87654321u : 0x12345678u))
            fatal("low32 register mismatch");
    }
    Ctx ctx{};
    ctx.gpr[1] = reinterpret_cast<uint64_t>(page);
    uint64_t value = 0;
    if (!eval_expr(*deref, ctx, ctx, &value) || value != reinterpret_cast<uint64_t>(child)) fatal("valid deref failed");
    rec_start("case");
    call();
    // Prime the old readability cache, then invalidate that exact region.
    if (!readable(reinterpret_cast<uint64_t>(child), 0x1000)) fatal("child unreadable before free");
    VirtualFree(child, 0, MEM_RELEASE);
    if (readable(reinterpret_cast<uint64_t>(child), 0x1000) || read_memory(reinterpret_cast<uint64_t>(child), &value, 8))
        fatal("freed page accepted");
    call();
    DWORD old;
    if (!readable(reinterpret_cast<uint64_t>(page), 0x1000)) fatal("root unreadable before protect");
    VirtualProtect(page, 0x1000, PAGE_NOACCESS, &old);
    if (readable(reinterpret_cast<uint64_t>(page), 8) || eval_expr(*deref, ctx, ctx, &value)) fatal("protected page accepted");
    call();
    VirtualProtect(page, 0x1000, PAGE_READWRITE | PAGE_GUARD, &old);
    call();
    MEMORY_BASIC_INFORMATION mbi;
    VirtualQuery(page, &mbi, sizeof mbi);
    if (!(mbi.Protect & PAGE_GUARD)) fatal("reading consumed game's guard page");
    VirtualProtect(page, 0x1000, PAGE_READWRITE, &old);
    running = 1;
    HANDLE worker = CreateThread(nullptr, 0, permissions, nullptr, 0, nullptr);
    for (int i = 0; i < 1000; ++i) {
        call();
        if (eval_expr(*deref, ctx, ctx, &value) && value != reinterpret_cast<uint64_t>(child)) fatal("partial deref accepted");
    }
    running = 0;
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);
    // Nonempty event gate must exclude zero and unreadable inputs, including protected pages.
    const uint32_t values[] = {0, 1, 0xffffffffu, 0, 7};
    for (const uint32_t n : values) {
        *reinterpret_cast<uint32_t*>(page) = n;
        if (count_call(reinterpret_cast<uint64_t>(page)) != 91) fatal("filtered return changed");
    }
    VirtualProtect(page, 0x1000, PAGE_NOACCESS, &old);
    if (count_call(reinterpret_cast<uint64_t>(page)) != 91 || count_call(0) != 91) fatal("unreadable filtered return changed");
    VirtualProtect(page, 0x1000, PAGE_READWRITE, &old);
    rec_stop();
    VirtualFree(page, 0, MEM_RELEASE);
    puts("PASS freed/protected/guarded expression reads, 1000 concurrent permission changes, native returns intact");
    return 0;
}
