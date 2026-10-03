// Exercises the production parser, MinHook stubs, shadow stack and recorder on overwritten pointers.
#define INITGUID
#include "common.h"
#include <d3d12.h>
#include "MinHook.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

uintptr_t g_image_base;
std::string g_repo, g_hook_dir;
void log(const char*, ...) {}
[[noreturn]] void fatal(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}
void pad_on_frame(uint64_t, const uint8_t*, uint32_t) {}
void scan_on_frame() {}
void stall_on_frame(uint64_t) {}
void watch_set(const Hook*, uint32_t) {}
void watch_on_call(const Hook*, const Ctx&) {}

extern "C" uint64_t overwritten_slots(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                       uint32_t*, uint32_t*);
extern "C" uint64_t misaligned_slots(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                      uint32_t*, uint32_t*);
// Same Win64 output-pointer slots rn_headlook overwrites: entry rsp+0x30 and +0x38.
asm(".text\n"
    ".globl overwritten_slots\n"
    "overwritten_slots:\n"
    "mov 0x30(%rsp), %rax\n"
    "mov 0x38(%rsp), %rdx\n"
    "mov %ecx, (%rax)\n"
    "add $1, %ecx\n"
    "mov %ecx, (%rdx)\n"
    "movq $0, 0x30(%rsp)\n"
    "movq $0, 0x38(%rsp)\n"
    "mov $73, %eax\n"
    "ret\n"
    ".globl misaligned_slots\n"
    "misaligned_slots:\n"
    "sub $64, %rsp\n"  // Deliberately call with rsp % 16 = 8, as at a mid-function hook.
    "mov 0x68(%rsp), %rax\n"
    "mov %rax, 0x20(%rsp)\n"
    "mov 0x70(%rsp), %rax\n"
    "mov %rax, 0x28(%rsp)\n"
    "mov 0x78(%rsp), %rax\n"
    "mov %rax, 0x30(%rsp)\n"
    "call overwritten_slots\n"
    "add $64, %rsp\n"
    "ret\n");

struct Cursor { uint32_t* output; };
extern "C" __attribute__((noinline)) uint64_t nested(uint64_t tag, Cursor* cursor) {
    uint32_t* output = cursor->output;
    if (tag > 1) {
        uint32_t child = 0;
        Cursor inner{&child};
        if (nested(tag - 1, &inner) != tag + 6 || child != tag - 1)
            fatal("nested return/state changed");
    }
    if (output) *output = uint32_t(tag);
    cursor->output = nullptr;
    return tag + 7;
}

extern "C" __attribute__((noinline)) uint64_t scoped_leaf(uint64_t tag) { return tag * 3 + 11; }
static DWORD WINAPI foreign_leaf(void*) {
    if (scoped_leaf(10000) != 30011) fatal("foreign-thread leaf return changed");
    return 0;
}
extern "C" __attribute__((noinline)) uint64_t scoped_parent(uint64_t tag) {
    if (tag == 10) {
        HANDLE thread = CreateThread(nullptr, 0, foreign_leaf, nullptr, 0, nullptr);
        if (!thread || WaitForSingleObject(thread, 10000) != WAIT_OBJECT_0) fatal("scope fixture thread failed");
        CloseHandle(thread);
    }
    return scoped_leaf(tag) + scoped_leaf(tag + 1);
}

extern "C" __attribute__((noinline)) uint64_t page_call(uint64_t) {
    asm volatile("nop; nop; nop; nop; nop; nop; nop; nop");
    return 73;
}
static uint8_t* page;
static volatile LONG changing;
static DWORD WINAPI permissions(void*) {
    DWORD old;
    while (changing) {
        VirtualProtect(page, 0x1000, PAGE_NOACCESS, &old);
        Sleep(0);
        VirtualProtect(page, 0x1000, PAGE_READWRITE, &old);
        Sleep(0);
    }
    return 0;
}
static void memory_case() {
    FILE* f = fopen((g_repo + "\\memory.spec").c_str(), "w");
    if (!f) fatal("cannot write memory spec");
    fprintf(f, "hook page %llx frame\n  dt rcx 8\n  pre bytes rcx 0x1000\n"
               "  pre pointed [rcx] 8\n  post result reg:rax 8\n",
            (unsigned long long)((uintptr_t)&page_call - g_image_base));
    fclose(f);
    load_spec(g_repo + "\\memory.spec");
    page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    auto* child = VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!page || !child) fatal("VirtualAlloc failed");
    memset(page, 0x5a, 0x1000);
    memset(child, 0x6b, 0x1000);
    *reinterpret_cast<uint64_t*>(page) = reinterpret_cast<uint64_t>(child);
    const auto call = [] {
        if (page_call(reinterpret_cast<uint64_t>(page)) != 73) fatal("memory hook changed native return");
    };
    rec_start("memory");
    call();
    if (!readable(reinterpret_cast<uint64_t>(child), 0x1000)) fatal("child unreadable before free");
    VirtualFree(child, 0, MEM_RELEASE);
    if (readable(reinterpret_cast<uint64_t>(child), 0x1000)) fatal("freed page accepted by cached permissions");
    call();
    DWORD old;
    if (!readable(reinterpret_cast<uint64_t>(page), 0x1000)) fatal("page unreadable before protect");
    VirtualProtect(page, 0x1000, PAGE_NOACCESS, &old);
    if (readable(reinterpret_cast<uint64_t>(page), 8)) fatal("protected page accepted by cached permissions");
    call();
    VirtualProtect(page, 0x1000, PAGE_READWRITE | PAGE_GUARD, &old);
    call();
    MEMORY_BASIC_INFORMATION mbi;
    VirtualQuery(page, &mbi, sizeof mbi);
    if (!(mbi.Protect & PAGE_GUARD)) fatal("recorder consumed native guard page");
    VirtualProtect(page, 0x1000, PAGE_READWRITE, &old);
    changing = 1;
    HANDLE worker = CreateThread(nullptr, 0, permissions, nullptr, 0, nullptr);
    if (!worker) fatal("permissions thread failed");
    for (int i = 0; i < 1000; ++i) call();
    changing = 0;
    WaitForSingleObject(worker, INFINITE);
    CloseHandle(worker);
    rec_stop();
    VirtualFree(page, 0, MEM_RELEASE);
    puts("PASS freed/protected/guarded reads, 1000 concurrent permission changes, native returns intact");
}

// Proton's vkd3d Map returns host memory that VirtualQuery calls MEM_FREE; a checked copy can still read it.
static void upload_case() {
    using Create = HRESULT(WINAPI*)(IUnknown*, D3D_FEATURE_LEVEL, REFIID, void**);
    auto dll = LoadLibraryA("d3d12.dll");
    auto create = dll ? reinterpret_cast<Create>(GetProcAddress(dll, "D3D12CreateDevice")) : nullptr;
    if (!create) fatal("D3D12CreateDevice unavailable");
    ID3D12Device* device = nullptr;
    if (FAILED(create(nullptr, D3D_FEATURE_LEVEL_11_0, IID_ID3D12Device, reinterpret_cast<void**>(&device))))
        fatal("cannot create upload device");
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_UPLOAD;
    heap.CreationNodeMask = heap.VisibleNodeMask = 1;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = 4096;
    desc.Height = desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ID3D12Resource* buffer = nullptr;
    if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ,
                                               nullptr, IID_ID3D12Resource, reinterpret_cast<void**>(&buffer))))
        fatal("cannot create upload buffer");
    void* mapped = nullptr;
    D3D12_RANGE range{};
    if (FAILED(buffer->Map(0, &range, &mapped))) fatal("cannot map upload buffer");
    memset(mapped, 0x35, 4096);
    FILE* f = fopen((g_repo + "\\upload.spec").c_str(), "w");
    if (!f) fatal("cannot write upload spec");
    fprintf(f, "hook upload %llx frame\n  dt rcx 8\n  pre bytes rcx 0x1000\n  post result reg:rax 8\n",
            (unsigned long long)((uintptr_t)&page_call - g_image_base));
    fclose(f);
    load_spec(g_repo + "\\upload.spec");
    rec_start("upload");
    if (page_call(reinterpret_cast<uint64_t>(mapped)) != 73) fatal("upload hook changed native return");
    rec_stop();
    buffer->Unmap(0, nullptr);
    buffer->Release();
    device->Release();
}


struct CommandHeader {
    uint32_t ignored;
    uint16_t used, capacity;
    uint64_t stack;
    uint8_t* data;
};
extern "C" __attribute__((noinline)) uint64_t owned_entry(uint64_t owner) {
    asm volatile("nop; nop; nop; nop; nop; nop; nop; nop");
    return owner + 5;
}
extern "C" __attribute__((noinline)) uint64_t emitted(uint64_t owner, CommandHeader* h, void*, uint64_t count) {
    asm volatile("nop; nop; nop; nop; nop; nop; nop; nop");
    h->used = uint16_t(count * 4);
    return count + 113;
}
struct EmitThread { uint64_t owner; CommandHeader* header; void* entries; uint64_t count; };
static DWORD WINAPI emit_thread(void* arg) {
    auto& a = *static_cast<EmitThread*>(arg);
    if (emitted(a.owner, a.header, a.entries, a.count) != a.count + 113) fatal("emitted return changed");
    return 0;
}
static void emission_case() {
    FILE* f = fopen((g_repo + "\\emission.spec").c_str(), "w");
    fprintf(f, "hook hero_entry %llx\n  keep runtime rcx 12\n  pre owner reg:rcx 8\n"
               "hook emit %llx\n  when rcx in runtime\n  pre regs\n"
               "  pre entries r8 count:r9d:16 0x20\n"
               "  post header @rdx 0x18\n"
               "  post commands [@rdx+0x10] bytes:w[@rdx+4] capacity:w[@rdx+6] 0x10\n"
               "  post result reg:rax 8\n",
            (unsigned long long)((uintptr_t)&owned_entry - g_image_base),
            (unsigned long long)((uintptr_t)&emitted - g_image_base));
    fclose(f);
    load_spec(g_repo + "\\emission.spec");
    auto* pages = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x2000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    DWORD old;
    VirtualProtect(pages + 0x1000, 0x1000, PAGE_NOACCESS, &old);
    memset(pages, 0x67, 0x1000);
    uint8_t data[32]; memset(data, 0x39, sizeof(data));
    CommandHeader header{0, 0, 16, 0, data};
    rec_start("emission");
    const float dt = 1.0f / 60;
    on_frame_tick(reinterpret_cast<const uint8_t*>(&dt), sizeof(dt));
    // Calls before owner activation and to foreign runtimes never appear.
    EmitThread a{0x1234, &header, pages + 0x1000 - 32, 1};
    emit_thread(&a);
    for (int cycle = 0; cycle < 2; ++cycle) {
        if (owned_entry(a.owner) != a.owner + 5) fatal("entry return changed");
        for (int i = 0; i < 15; ++i) {
            const uint64_t counts[] = {0, 1, 2, 3, 7, 2};
            a.count = i == 1 ? 0x100000001ull : counts[i % 6];
            header.capacity = i % 6 == 3 ? 8 : 16;
            if (i == 5) header.data = nullptr;
            else header.data = data;
            // Cross-thread owner match: budget is global to the owner, not a thread stack scope.
            HANDLE t = CreateThread(nullptr, 0, emit_thread, &a, 0, nullptr);
            if (!t || WaitForSingleObject(t, 10000) != WAIT_OBJECT_0) fatal("emission fixture thread failed");
            CloseHandle(t);
            const auto saved = a.owner;
            a.owner = 0x9999; emit_thread(&a); a.owner = saved;
        }
    }
    owned_entry(0);
    emit_thread(&a);
    rec_stop();
    rec_start("emission-restart");
    on_frame_tick(reinterpret_cast<const uint8_t*>(&dt), sizeof(dt));
    a.count = 1;
    emit_thread(&a);
    rec_stop();
    VirtualFree(pages, 0, MEM_RELEASE);
    puts("PASS owned emission fixture: two 12-call budgets, foreign/null owners excluded, bounded pages and native returns");
}

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) fatal("usage: post_address.exe <scratch Windows path> [invalid-scope]");
    const std::string invalid = argc == 3 ? argv[2] : "";
    g_repo = argv[1];
    g_image_base = (uintptr_t)GetModuleHandleA(nullptr);
    if (MH_Initialize() != MH_OK) fatal("MinHook initialization failed");
    if (invalid == "emission") { emission_case(); return 0; }
    if (invalid == "memory") { memory_case(); return 0; }
    if (invalid == "upload") { upload_case(); return 0; }
    const std::string spec = g_repo + "\\post.spec";
    FILE* f = fopen(spec.c_str(), "w");
    if (!f) fatal("cannot write spec");
    fprintf(f, "hook slots %llx\n  pre tag reg:rcx 8\n"
               "  post y entry:[rsp+0x30] 4\n  post p entry:[rsp+0x38] 4\n"
               "  post stale [@rsp+0x30] 4\n",
            (unsigned long long)((uintptr_t)&overwritten_slots - g_image_base));
    for (int i = 0; i < 2; i++)
        fprintf(f, "hook nested%d %llx\n  pre tag reg:rcx 8\n"
                   "  post result entry:[rdx] 4\n  post stale [@rdx] 4\n"
                   "  post invalid entry:[[rdx]] 4\n",
                i, (unsigned long long)((uintptr_t)&nested - g_image_base));
    fprintf(f, "hook leaf %llx\n  within %s\n  pre tag reg:rcx 8\n  post result reg:rax 8\n",
            (unsigned long long)((uintptr_t)&scoped_leaf - g_image_base), invalid == "missing" ? "absent" : "parent");
    fprintf(f, "hook parent %llx\n  max_calls_per_frame 2\n  pre tag reg:rcx 8\n",
            (unsigned long long)((uintptr_t)(invalid == "same" ? &scoped_leaf : &scoped_parent) - g_image_base));
    if (invalid != "preonly") fputs("  post result reg:rax 8\n", f);
    if (invalid == "cycle") fputs("  within leaf\n", f);
    fclose(f);
    load_spec(spec);
    if (!invalid.empty()) fatal("invalid scope unexpectedly accepted");
    rec_start("case");
    double dt = 1.0 / 60;
    on_frame_tick((const uint8_t*)&dt, sizeof(dt));
    for (uint32_t i = 0; i < 1000; i++) {
        uint32_t y = 0, p = 0;
        if (overwritten_slots(i, 0, 0, 0, 0, &y, &p) != 73 || y != i || p != i + 1)
            fatal("slot return/state changed");
        uint32_t output = 0;
        Cursor cursor{&output};
        if (nested(3, &cursor) != 10 || output != 3)
            fatal("chain return/state changed");
    }
    for (uint32_t i = 1000; i < 1010; i++) {
        uint32_t y = 0, p = 0;
        if (misaligned_slots(i, 0, 0, 0, 0, &y, &p) != 73 || y != i || p != i + 1)
            fatal("misaligned return/state changed");
    }
    Cursor unreadable{nullptr};
    if (nested(1, &unreadable) != 8) fatal("unreadable return changed");
    for (uint32_t frame = 1; frame <= 3; ++frame) {
        on_frame_tick((const uint8_t*)&dt, sizeof(dt));
        for (uint32_t i = 0; i < 5; ++i) {
            uint32_t tag = frame * 10 + i;
            if (scoped_parent(tag) != tag * 6 + 25) fatal("scoped return changed");
        }
        if (scoped_leaf(20000 + frame) != (20000 + frame) * 3 + 11) fatal("unscoped return changed");
    }
    rec_stop();
    puts("PASS callee returns/state: 1010 slot calls (10 misaligned), 3001 nested calls, shared hooks; "
         "scoped parent cap, nested helpers and foreign-thread/unscoped helpers");
}
