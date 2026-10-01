// The AmbientHost fake that the ambient audio oracles give both sides (the exe's cut functions are patched to the
// MS-ABI wrappers below): its answers come from an RNG in its state, so the same call sequence gets the same
// answers; every call and its arguments go into the log. Objects it hands out live in one arena that the oracles
// save and restore around each side's run.
#pragma once

#include <asm/prctl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "../../tests/math/pe.h"
#include "ambient_init_fields.h"
#include "tse/ambient_audio.h"

namespace ambient_oracle {

using namespace tse::audio;

#define MS __attribute__((ms_abi))

[[noreturn]] inline void fatal(const std::string& m) {
    std::fprintf(stderr, "%s\n", m.c_str());
    std::exit(2);
}

constexpr const char* UCRT = "/Games/prefixes/gta5/pfx/drive_c/windows/system32/ucrtbase.dll";

MS inline uint64_t stub_zero() { return 0; }
MS inline uint64_t stub_one() { return 1; }
MS inline void stub_void() {}
alignas(16) inline uint8_t t_thread_data[4096];
MS inline void* stub_tlsget(uint32_t) { return t_thread_data; }
MS inline void* ms_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MS inline void* ms_memcpy(void* d, const void* s, size_t n) { return std::memcpy(d, s, n); }

constexpr size_t kArena = 32 << 20;
alignas(64) inline uint8_t g_arena[kArena], g_saved[kArena], g_exeOut[kArena];

template <class T>
void put(uint64_t a, T v) {
    std::memcpy(reinterpret_cast<void*>(a), &v, sizeof v);
}
template <class T>
T get(uint64_t a) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void*>(a), sizeof v);
    return v;
}
inline uint32_t bits(float f) {
    uint32_t b;
    std::memcpy(&b, &f, 4);
    return b;
}

// dat151 objects the host's object() finds
struct Object {
    uint32_t hash, type;
    uint64_t addr;
};

// Everything the fake host keeps between calls; saved and restored with the arena.
struct HostState {
    uint64_t rng, log, calls, used;
    uint32_t slotsFree, sounds;
    uint32_t created, prepared, slotsAllocated, scenes, envGroups, zoneAdds, frees;
    uint32_t variablesSet, streamSlots, bankLoads, bankRequests, speech, deferred;
};
inline HostState g_host;
inline const char* g_phase = "setup";
inline std::vector<Object> g_objects;
inline std::vector<uint32_t> g_variableHashes;
inline uint64_t g_variables = 0;  // float per variable hash
inline uint64_t g_settings = 0;   // requested settings, 0x1b0 each
inline uint32_t g_settingsCount = 0;
// objects not yet in g_objects: the oracle's lookup (copies into the arena), or none
inline uint64_t (*g_objectMiss)(uint32_t hash, uint32_t type) = nullptr;

inline uint64_t hostRand() {
    g_host.rng = g_host.rng * 6364136223846793005ull + 1442695040888963407ull;
    return g_host.rng >> 33;
}
struct Call {
    uint64_t v[4];
};
inline std::vector<Call> g_trace;  // this run's calls, for the mismatch report
inline void logCall(uint64_t kind, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0) {
    for (uint64_t v : {kind, a, b, c}) g_host.log = (g_host.log ^ v) * 0x100000001b3ull;
    g_trace.push_back({{kind, a, b, c}});
    g_host.calls++;
}
inline std::unordered_map<uint64_t, uint64_t> g_blockSize;  // arena block -> size
inline uint64_t arenaAlloc(uint64_t size, uint64_t align) {
    uint64_t base = reinterpret_cast<uint64_t>(g_arena);
    uint64_t p = (base + g_host.used + align - 1) & ~(align - 1);
    g_host.used = p + size - base;
    if (g_host.used > kArena) fatal("ambient oracle: arena full");
    std::memset(reinterpret_cast<void*>(p), 0, size);
    g_blockSize[p] = size;
    return p;
}
// the arena never reuses a block; a freed one is cleared, so the comparisons see live memory only
inline void arenaFree(uint64_t p) { std::memset(reinterpret_cast<void*>(p), 0, g_blockSize.at(p)); }

inline uint64_t initHash(uint64_t init) {
    if (!init) return 0;
    uint64_t h = 0;
    for (auto f : kInitFields) {
        uint64_t v = 0;
        std::memcpy(&v, reinterpret_cast<const void*>(init + f.off), f.size);
        h = (h ^ v) * 0x100000001b3ull;
    }
    return (h ^ (get<uint8_t>(init + kInitFlagsOffset) & 1)) * 0x100000001b3ull;
}

// the sounds' vtable: vf 1 SetVariable(sound, hash, value) goes to the fake
MS void exe_soundSetVariable(uint64_t sound, uint32_t hash, float value);
inline uint64_t g_soundVtable[8];

struct FakeHost final : AmbientHost {
    uint64_t object(uint32_t hash, uint32_t type) override {
        logCall(1, hash, type);
        for (const Object& o : g_objects)
            if (o.hash == hash && o.type == type) return o.addr;
        return g_objectMiss ? g_objectMiss(hash, type) : 0;
    }
    uint64_t variable(uint32_t hash) override {
        logCall(2, hash);
        for (size_t k = 0; k < g_variableHashes.size(); k++)
            if (g_variableHashes[k] == hash) return g_variables + 4 * k;
        return 0;
    }
    uint64_t category(uint32_t hash) override {
        logCall(3, hash);
        return hash % 3 ? arenaAlloc(0x40, 16) : 0;
    }
    void makeSound(uint64_t kind, uint32_t id, uint64_t ref, uint64_t init) {
        logCall(kind, id, ref, initHash(init));
        if (hostRand() % 8 == 0 || g_host.sounds == g_settingsCount) return;
        uint64_t s = arenaAlloc(0x100, 16);
        put<uint64_t>(s, reinterpret_cast<uint64_t>(g_soundVtable));
        put<uint64_t>(s + 0x28, ref);
        put<uint8_t>(s + 0x62, 0);
        put<uint8_t>(s + 0x80, uint8_t(g_host.sounds++));
        put<uint8_t>(s + 0x89, uint8_t(hostRand() % 3 == 0 ? 4 : hostRand() % 7 == 0 ? 2 : 0));
        put<uint64_t>(ref, s);
        g_host.created++;
    }
    void createSound(uint32_t hash, uint64_t ref, uint64_t init) override { makeSound(4, hash, ref, init); }
    void createSoundRef(uint32_t metadataRef, uint64_t ref, uint64_t init) override {
        makeSound(27, metadataRef, ref, init);
    }
    bool createSoundDeferred(uint32_t metadataRef, uint64_t init) override {
        logCall(28, metadataRef, initHash(init));
        g_host.deferred++;
        return hostRand() % 8 != 0;
    }
    void prepare(uint64_t sound) override { logCall(5, sound), g_host.prepared++; }
    uint32_t soundParameter(uint64_t sound, uint32_t hash) override {
        logCall(6, sound, hash);
        return uint32_t(hostRand() % 6);
    }
    bool soundVariable(uint64_t sound, uint32_t hash, uint64_t out) override {
        logCall(7, sound, hash);
        if (hostRand() % 3 == 0) return false;
        float v = float(int(hostRand() % 200) - 100) * 0.05f;
        put<float>(out, v);
        return true;
    }
    void soundSetVariable(uint64_t sound, uint32_t hash, float value) override {
        logCall(26, sound, hash, bits(value));
        g_host.variablesSet++;
    }
    uint32_t soundPrepare(uint64_t sound, uint64_t slot) override {
        logCall(29, sound, slot);
        return uint32_t(hostRand() % 3);
    }
    bool soundHasStream(uint32_t metadataRef) override {
        logCall(30, metadataRef);
        return hostRand() % 2;
    }
    uint64_t streamSlotAllocate(uint64_t params) override {
        logCall(31, get<uint8_t>(params + 0x14));
        if (hostRand() % 3 == 0) return 0;
        uint64_t s = arenaAlloc(0x40, 16);
        put<uint64_t>(s + 0x30, arenaAlloc(0x80, 16));
        put<uint8_t>(s + 0x38, uint8_t(hostRand() % 2));
        g_host.streamSlots++;
        return s;
    }
    uint32_t slotsFree() override { return logCall(8), g_host.slotsFree; }
    int32_t slotAllocate(float priority) override {
        logCall(9, bits(priority));
        if (hostRand() % 4 == 0) return -1;
        g_host.slotsAllocated++;
        return int32_t(hostRand() % 20);
    }
    uint64_t slot(int32_t index) override {
        logCall(10, uint32_t(index));
        return hostRand() % 5 ? arenaAlloc(0x80, 16) : 0;
    }
    void slotReference(int32_t index) override { logCall(11, uint32_t(index)); }
    void slotRelease(int32_t index) override { logCall(12, uint32_t(index)); }
    void slotLoad(uint64_t slot, uint32_t bank, uint32_t wave) override { logCall(32, slot, bank, wave); }
    uint32_t slotLoadState(uint64_t slot, uint32_t bank, uint32_t wave) override {
        logCall(33, slot, bank, wave);
        return uint32_t(hostRand() % 3);
    }
    bool bankLoaded(uint64_t bank) override {
        logCall(13, bank);
        return hostRand() % 4 != 0;
    }
    // ref points at the holder of the reference (on the stack in Init)
    void bankRelease(uint64_t ref) override { logCall(14, get<uint64_t>(ref)); }
    uint32_t bankLoadsBusy() override {
        logCall(39);
        return hostRand() % 4 == 0;
    }
    // a dynamic bank reference: +0x20 the wave slot (into the CreateSound init params +0x58), +0x30 the bank
    uint64_t bankRef(uint32_t bank) {
        uint64_t r = arenaAlloc(0x40, 16);
        put<uint64_t>(r + 0x20, arenaAlloc(0x80, 16));
        put<uint32_t>(r + 0x30, bank);
        return r;
    }
    uint64_t bankLoad(uint32_t bank, uint32_t slotType) override {
        logCall(40, bank, slotType);
        if (hostRand() % 4 == 0) return 0;
        g_host.bankLoads++;
        return bankRef(bank);
    }
    bool bankRequest(uint32_t bank) override {
        logCall(36, bank);
        g_host.bankRequests++;
        return hostRand() % 3 != 0;
    }
    bool bankRequestLoaded(uint32_t bank) override {
        logCall(37, bank);
        return hostRand() % 2;
    }
    void bankRequestRelease(uint32_t bank) override { logCall(38, bank); }
    uint64_t environmentGroup() override {
        logCall(15);
        if (hostRand() % 6 == 0) return 0;
        g_host.envGroups++;
        return arenaAlloc(0x140, 16);
    }
    void environmentGroupInterior(uint64_t group, uint64_t interior, int32_t room) override {
        logCall(16, group, interior, uint32_t(room));
    }
    void environmentGroupUpdate(uint64_t group, uint64_t frame, uint64_t entity) override {
        logCall(34, group, frame, entity);
    }
    uint64_t sceneObject(uint32_t hash) override {
        logCall(24, hash);
        return hash % 5 ? arenaAlloc(0x40, 16) : 0;
    }
    bool sceneStart(uint64_t object, uint64_t out) override {
        logCall(17, object);
        if (hostRand() % 4 == 0) return false;
        g_host.scenes++;
        put<uint64_t>(out, arenaAlloc(0x40, 16));
        return true;
    }
    void sceneStop(uint64_t scene) override { logCall(18, scene); }
    void sceneSetVariable(uint64_t scene, uint32_t hash, float value) override {
        logCall(35, scene, hash, bits(value));
    }
    void zoneListAdd(uint64_t position, uint64_t zone) override {
        logCall(19, get<uint64_t>(position), get<uint64_t>(position + 8), zone);
        g_host.zoneAdds++;
    }
    void zoneListRemove(uint64_t zone) override { logCall(20, zone); }
    float groundHeight(float x, float y) override {
        logCall(21, bits(x), bits(y));
        return float(int(hostRand() % 400)) * 0.25f - 20.0f;
    }
    uint32_t waterHeight(uint64_t position, uint64_t height) override {
        logCall(25, get<uint64_t>(position), get<uint32_t>(position + 8));
        uint32_t r = uint32_t(hostRand() % 3);
        put<float>(height, r ? float(int(hostRand() % 80)) * 0.25f - 5.0f : -9999.0f);
        return r;
    }
    uint32_t speechVariations(uint32_t voice, uint32_t context) override {
        logCall(41, voice, context);
        return uint32_t(hostRand() % 4);
    }
    bool speechRequest(uint64_t spec, uint32_t context) override {
        logCall(42, spec, context);
        g_host.speech++;
        return hostRand() % 2;
    }
    void speechStop(uint64_t spec) override { logCall(43, spec); }
    uint64_t alloc(uint64_t size, uint64_t align) override {
        logCall(22, size, align);
        return arenaAlloc(size, align < 16 ? 16 : align);
    }
    void free(uint64_t p) override { logCall(23, p), g_host.frees++, arenaFree(p); }
    uint64_t poolNew(uint64_t size) override {
        logCall(48, size);
        return arenaAlloc(size, 16);
    }
    void poolDelete(uint64_t p) override { logCall(49, p), arenaFree(p); }
    uint64_t waveSlotByName(uint32_t hash) override {
        logCall(50, hash);
        return arenaAlloc(0x100, 16);
    }
};
inline FakeHost g_fake;

// exe side of the cut calls (MS ABI, the game's argument order)
inline uint64_t g_gameObjects = 0, g_mixObjects = 0;  // the exe's 0x3f3de80 and 0x3fa0028
MS inline uint64_t exe_object(uint64_t mgr, uint32_t hash, uint8_t type) {
    if (mgr == g_mixObjects) {
        if (type != 2) fatal("ambient oracle: dat15 object type " + std::to_string(type));
        return g_fake.sceneObject(hash);
    }
    if (mgr != g_gameObjects) fatal("ambient oracle: object lookup in another metadata manager");
    return g_fake.object(hash, type);
}
MS inline uint64_t exe_variable(uint64_t, uint32_t hash) { return g_fake.variable(hash); }
MS inline uint64_t exe_category(uint64_t, uint32_t hash) { return g_fake.category(hash); }
MS inline void exe_createSound(uint64_t, uint32_t hash, uint64_t ref, uint64_t init) {
    g_fake.createSound(hash, ref, init);
}
MS inline void exe_createSoundRef(uint64_t, uint32_t metadataRef, uint64_t ref, uint64_t init) {
    g_fake.createSoundRef(metadataRef, ref, init);
}
MS inline uint8_t exe_createSoundDeferred(uint64_t, uint32_t metadataRef, uint64_t init) {
    return g_fake.createSoundDeferred(metadataRef, init);
}
MS inline void exe_prepare(uint64_t sound) { g_fake.prepare(sound); }
MS inline uint32_t exe_soundParameter(uint64_t sound, uint32_t hash) { return g_fake.soundParameter(sound, hash); }
MS inline uint8_t exe_soundVariable(uint64_t sound, uint32_t hash, uint64_t out) {
    return g_fake.soundVariable(sound, hash, out);
}
MS inline void exe_soundSetVariable(uint64_t sound, uint32_t hash, float value) {
    g_fake.soundSetVariable(sound, hash, value);
}
MS inline uint32_t exe_soundPrepare(uint64_t sound, uint64_t slot) { return g_fake.soundPrepare(sound, slot); }
MS inline void exe_soundTree(uint64_t, uint32_t metadataRef, uint64_t visitor) {
    if (g_fake.soundHasStream(metadataRef)) put<uint8_t>(visitor + 8, 1);
}
MS inline uint64_t exe_streamSlotAllocate(uint64_t params) { return g_fake.streamSlotAllocate(params); }
MS inline uint32_t exe_slotsFree(uint64_t) { return g_fake.slotsFree(); }
MS inline int32_t exe_slotAllocate(uint64_t, uint64_t, uint64_t, float priority) {
    return g_fake.slotAllocate(priority);
}
MS inline uint64_t exe_slot(uint64_t, int32_t index) { return g_fake.slot(index); }
MS inline void exe_slotReference(uint64_t, int32_t index) { g_fake.slotReference(index); }
MS inline void exe_slotRelease(uint64_t, int32_t index) { g_fake.slotRelease(index); }
MS inline void exe_slotLoad(uint64_t slot, uint32_t bank, uint32_t wave) { g_fake.slotLoad(slot, bank, wave); }
MS inline uint32_t exe_slotLoadState(uint64_t slot, uint32_t bank, uint32_t wave) {
    return g_fake.slotLoadState(slot, bank, wave);
}
MS inline uint8_t exe_bankLoaded(uint64_t bank) { return g_fake.bankLoaded(bank); }
MS inline void exe_bankRelease(uint64_t ref) { g_fake.bankRelease(ref); }
MS inline uint32_t exe_bankLoadsBusy() { return g_fake.bankLoadsBusy(); }
MS inline uint64_t exe_bankLoad(uint64_t, uint32_t bank, uint32_t slotType) { return g_fake.bankLoad(bank, slotType); }
MS inline uint8_t exe_bankRequest(uint64_t, uint32_t bank) { return g_fake.bankRequest(bank); }
MS inline uint8_t exe_bankRequestLoaded(uint64_t, uint32_t bank) { return g_fake.bankRequestLoaded(bank); }
MS inline void exe_bankRequestRelease(uint64_t, uint32_t bank) { g_fake.bankRequestRelease(bank); }
MS inline uint64_t exe_environmentGroup() { return g_fake.environmentGroup(); }
MS inline void exe_environmentGroupInterior(uint64_t group, uint64_t interior, int32_t room) {
    g_fake.environmentGroupInterior(group, interior, room);
}
MS inline void exe_environmentGroupUpdate(uint64_t group, uint64_t frame, uint64_t entity) {
    g_fake.environmentGroupUpdate(group, frame, entity);
}
MS inline uint8_t exe_sceneStart(uint64_t, uint64_t object, uint64_t out) { return g_fake.sceneStart(object, out); }
MS inline void exe_sceneStop(uint64_t scene) { g_fake.sceneStop(scene); }
MS inline void exe_sceneSetVariable(uint64_t scene, uint32_t hash, float value) {
    g_fake.sceneSetVariable(scene, hash, value);
}
MS inline void exe_zoneListAdd(uint64_t, uint64_t position, uint64_t zone) { g_fake.zoneListAdd(position, zone); }
MS inline void exe_zoneListRemove(uint64_t, uint64_t zone) { g_fake.zoneListRemove(zone); }
MS inline float exe_groundHeight(float x, float y) { return g_fake.groundHeight(x, y); }
MS inline uint32_t exe_waterHeight(uint64_t position, uint64_t height) {
    return g_fake.waterHeight(position, height);
}
MS inline void exe_speechVariations(uint32_t voice, uint32_t context, uint64_t count) {
    put<uint32_t>(count, g_fake.speechVariations(voice, context));
}
MS inline uint8_t exe_speechRequest(uint64_t, uint64_t spec, uint32_t context) {
    return g_fake.speechRequest(spec, context);
}
MS inline void exe_speechStop(uint64_t, uint64_t spec) { g_fake.speechStop(spec); }
// hash-string namespaces 0xaa4680(namespace, string): the exe's atStringHash 0x11a530 with seed 0
inline uint32_t(MS* g_atStringHash)(const char*, uint32_t) = nullptr;
MS inline uint32_t exe_hashString(uint32_t, const char* s) { return g_atStringHash(s, 0); }
MS inline uint64_t exe_alloc(uint64_t size, uint64_t align) { return g_fake.alloc(size, align); }
MS inline uint64_t exe_alloc16(uint64_t size) { return g_fake.alloc(size, 16); }
MS inline void exe_free(uint64_t p) { g_fake.free(p); }
MS inline uint64_t exe_poolNew(uint64_t, uint64_t size) { return g_fake.poolNew(size); }
MS inline void exe_poolDelete(uint64_t, uint64_t p) { g_fake.poolDelete(p); }
MS inline uint64_t exe_waveSlotByName(uint32_t hash) { return g_fake.waveSlotByName(hash); }

// the .rel file the exe's metadata loader 0xa95510 reads: open 0x1012c0 returns it, read 0x1037e0 copies from it
struct Stream {
    const std::vector<uint8_t>* bytes;
    size_t at;
};
inline Stream g_stream;
MS inline uint64_t exe_open() {
    g_stream.at = 0;
    return reinterpret_cast<uint64_t>(&g_stream);
}
MS inline int32_t exe_read(Stream* s, void* dst, int32_t n) {
    if (s->at + size_t(n) > s->bytes->size()) fatal("ambient oracle: exe reads past the file");
    std::memcpy(dst, s->bytes->data() + s->at, size_t(n));
    s->at += size_t(n);
    return n;
}
MS inline void* exe_heap(uint64_t size, uint64_t align) {
    return std::aligned_alloc(align < 16 ? 16 : align, (size + 15) & ~15ull);
}
MS inline void* exe_heap16(uint64_t size) { return exe_heap(size, 16); }
MS inline void exe_heapFree(void* p) { std::free(p); }

// The exe's calls into host code (patched functions, bound imports) go through hostTrampoline, which afterwards fills
// the native stack below the caller's rsp, the return address slot and the callee's 0x20-byte home space included,
// with g_stackFill: the translation's host calls leave its stack as it was, so what the exe later reads there is
// garbage on both sides. fillStack fills
// below its caller before an exe run. Two exe runs with different fills show which bytes the exe computed from
// uninitialised stack. hostTrampoline is entered with the host function in r11 (the stubs of hostStub).
extern "C" {
extern uint8_t g_stackFill;
void hostTrampoline();
void fillStack();
}
asm(R"(
    .intel_syntax noprefix
    .pushsection .bss
    .balign 64
g_trampReturn: .zero 8 * 64
g_trampDepth: .zero 8
    .globl g_stackFill
g_stackFill: .zero 1
    .popsection
    .text
    .globl hostTrampoline
hostTrampoline:
    mov r10, qword ptr [rip + g_trampDepth]
    cmp r10, 64
    jae 1f
    lea rax, [rip + g_trampReturn]
    pop qword ptr [rax + r10 * 8]
    inc r10
    mov qword ptr [rip + g_trampDepth], r10
    call r11
    mov r10, qword ptr [rip + g_trampDepth]
    dec r10
    mov qword ptr [rip + g_trampDepth], r10
    lea r11, [rip + g_trampReturn]
    mov r11, qword ptr [r11 + r10 * 8]
    mov r10, rax
    mov r8, rdi
    lea rdi, [rsp - 0x8000]
    mov ecx, 0x8020
    movzx eax, byte ptr [rip + g_stackFill]
    rep stosb
    mov rdi, r8
    mov rax, r10
    jmp r11
1:  ud2
    .globl fillStack
fillStack:
    lea rdi, [rsp - 0x40000]
    mov ecx, 0x40000
    movzx eax, byte ptr [rip + g_stackFill]
    rep stosb
    ret
    .att_syntax
)");
// a stub that enters hostTrampoline with fn: mov r11, fn; mov rax, hostTrampoline; jmp rax
inline const void* hostStub(const void* fn) {
    static uint8_t* page = nullptr;
    static size_t used = 0;
    if (!page || used + 32 > 0x10000) {
        page = static_cast<uint8_t*>(
            mmap(nullptr, 0x10000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
        if (page == MAP_FAILED) fatal("ambient oracle: mmap");
        used = 0;
    }
    uint8_t* s = page + used;
    used += 32;
    const void* tramp = reinterpret_cast<const void*>(&hostTrampoline);
    s[0] = 0x49, s[1] = 0xbb;
    std::memcpy(s + 2, &fn, 8);
    s[10] = 0x48, s[11] = 0xb8;
    std::memcpy(s + 12, &tramp, 8);
    s[20] = 0xff, s[21] = 0xe0;
    return s;
}
inline void patchJump(uint64_t at, const void* target) {
    const void* stub = hostStub(target);
    uint8_t* p = reinterpret_cast<uint8_t*>(at);
    p[0] = 0x48, p[1] = 0xb8;
    std::memcpy(p + 2, &stub, 8);
    p[10] = 0xff, p[11] = 0xe0;
}

alignas(16) inline uint8_t g_teb[0x2000];
alignas(16) inline uint8_t g_tls[0x1000];
inline void* g_tlsArray[64];

inline uint64_t g_exeBase = 0, g_exeSize = 0;
// the fault and the stack words after it that are return addresses into the exe (a call instruction before them)
inline void onSegv(int, siginfo_t* si, void* ctx) {
    char buf[160];
    const greg_t* r = static_cast<ucontext_t*>(ctx)->uc_mcontext.gregs;
    uint64_t rip = uint64_t(r[REG_RIP]);
    int n = std::snprintf(buf, sizeof buf, "ambient oracle: SIGSEGV in %s at %p, rip %#llx, rva %#llx; stack", g_phase,
                          si->si_addr, (unsigned long long)rip, (unsigned long long)(rip - g_exeBase));
    (void)!write(2, buf, n);
    const uint64_t* sp = reinterpret_cast<const uint64_t*>(r[REG_RSP]);
    for (int k = 0, shown = 0; k < 512 && shown < 16; k++) {
        uint64_t v = sp[k];
        if (v < g_exeBase + 5 || v >= g_exeBase + g_exeSize) continue;
        const uint8_t* p = reinterpret_cast<const uint8_t*>(v);
        if (p[-5] != 0xe8 && !(p[-6] == 0xff && p[-5] == 0x15) && !(p[-3] == 0xff) && !(p[-2] == 0xff)) continue;
        n = std::snprintf(buf, sizeof buf, " %#llx", (unsigned long long)(v - g_exeBase));
        (void)!write(2, buf, n);
        shown++;
    }
    (void)!write(2, "\n", 1);
    _exit(3);
}

// whether va is in an executable section of the mapped image
inline bool inCode(const pe::Image& img, uint64_t va) {
    const uint32_t pe = get<uint32_t>(img.base + 0x3c);
    uint64_t sec = img.base + pe + 0x18 + get<uint16_t>(img.base + pe + 0x14);
    for (uint16_t k = 0; k < get<uint16_t>(img.base + pe + 6); k++, sec += 0x28) {
        const uint64_t lo = img.base + get<uint32_t>(sec + 0xc), hi = lo + get<uint32_t>(sec + 8);
        if (va >= lo && va < hi) return get<uint32_t>(sec + 0x24) & 0x20000000u;
    }
    return false;
}

// The exe and ucrt mapped from the dump, imports bound, the fake TEB in gs, the SIGSEGV report installed.
struct Exe {
    pe::Image ucrt, exe;
    uint64_t at(uint64_t rva) const { return exe.va(rva); }
};
inline Exe mapExe(const char* dump) {
    Exe e;
    std::string home = getenv("HOME");
    e.ucrt = pe::map(home + UCRT);
    pe::bind_imports(e.ucrt, [](const std::string&, const std::string& n) -> uint64_t {
        if (n == "GetLastError" || n == "__wine_dbg_get_channel_flags" || n == "IsBadStringPtrA")
            return (uint64_t)&stub_zero;
        if (n == "SetLastError") return (uint64_t)&stub_void;
        if (n == "TlsGetValue") return (uint64_t)&stub_tlsget;
        return 0;
    });
    for (uint8_t* q = (uint8_t*)e.ucrt.base; q + 8 < (uint8_t*)(e.ucrt.base + e.ucrt.size); ++q)
        if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
    e.exe = pe::map(dump);
    g_exeBase = e.exe.base, g_exeSize = e.exe.size;
    const pe::Image& ucrt = e.ucrt;
    pe::bind_imports(e.exe, [&](const std::string& dll, const std::string& n) -> uint64_t {
        if (n == "memset") return (uint64_t)hostStub((const void*)&ms_memset);
        if (n == "memcpy") return (uint64_t)hostStub((const void*)&ms_memcpy);
        if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
            auto it = ucrt.exports.find(n);
            if (it == ucrt.exports.end()) return 0;
            return inCode(ucrt, it->second) ? (uint64_t)hostStub((const void*)it->second) : it->second;
        }
        return 0;
    });

    uint32_t tlsIndex = get<uint32_t>(e.at(0x2e97518));
    if (tlsIndex >= 64) fatal("ambient oracle: tls index " + std::to_string(tlsIndex));
    g_tlsArray[tlsIndex] = g_tls;
    g_tls[0x638] = 1;
    uint64_t self = (uint64_t)g_teb;
    std::memcpy(g_teb + 0x30, &self, 8);
    void* arr = g_tlsArray;
    std::memcpy(g_teb + 0x58, &arr, 8);
    if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) fatal("arch_prctl");
    struct sigaction sa{};
    sa.sa_sigaction = onSegv;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, nullptr);
    g_soundVtable[1] = reinterpret_cast<uint64_t>(&exe_soundSetVariable);
    return e;
}

// The manager as the engine's loadMetadata builds it (metadataInit, then the files of metadataFiles with the same
// chunk names and paths), by the exe's own loader 0xa95510 with its file device stubbed; heap blocks from the arena
// (inArena) or from malloc. The patched heap and critical sections are left to the caller to repatch.
inline void loadManager(const Exe& e, const MetadataManager& m, const char* exportDir, bool inArena) {
    const struct {
        uint32_t rva;
        const void* fn;
    } loader[] = {
        {0x6ebdb0, (const void*)&stub_void},
        {0x101e00, (const void*)&stub_one},
        {0x1012c0, (const void*)&exe_open},
        {0x1037e0, (const void*)&exe_read},
        {0x1014c0, (const void*)&stub_void},
        {0x18b0, inArena ? (const void*)&exe_alloc : (const void*)&exe_heap},
        {0x18a0, inArena ? (const void*)&exe_alloc16 : (const void*)&exe_heap16},
        {0x18d0, inArena ? (const void*)&exe_free : (const void*)&exe_heapFree},
        {0x1388f0, (const void*)&stub_void},
        {0x138920, (const void*)&stub_void},
    };
    for (auto& p : loader) patchJump(e.at(p.rva), p.fn);
    auto load = reinterpret_cast<uint8_t(MS*)(uint64_t, const char*, const char*, uint64_t, uint32_t)>(
        e.at(0xa95510));
    metadataInit(m);
    bool base = true;
    for (const MetadataFile& file : metadataFiles(exportDir, m)) {
        std::ifstream f(std::filesystem::path(exportDir) / file.file, std::ios::binary);
        std::vector<uint8_t> rel{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
        g_stream.bytes = &rel;
        if (!load(e.at(m.rva), base ? "BASE" : file.path.c_str(), file.path.c_str(), 0, 0))
            fatal("ambient oracle: " + file.path + " not loaded");
        base = false;
    }
}

// The objects of a manager loaded by the exe (chunk records 0x78: +0x10 data, +0x18 size, +0x1c object count, +0x20
// index of {offset, hash}), looked up by the exe's own 0xa96e60 with 0xa97770's type check.
struct LoadedObjects {
    const Exe& e;
    uint64_t mgr;
    uint64_t record(uint32_t chunk) const { return get<uint64_t>(mgr) + 0x78ull * chunk; }
    uint32_t chunks() const { return get<uint16_t>(mgr + 8); }
    uint64_t object(uint32_t hash, uint8_t type) const {
        uint32_t chunk, offset;
        if (!reinterpret_cast<uint8_t(MS*)(uint64_t, uint32_t, uint32_t*, uint32_t*)>(e.at(0xa96e60))(mgr, hash, &chunk,
                                                                                                    &offset))
            return 0;
        const uint64_t obj = get<uint64_t>(record(chunk) + 0x10) + offset;
        return get<uint8_t>(obj) == type ? obj : 0;
    }
    // the object's bytes run to the next object of its chunk
    size_t extent(uint64_t obj) const {
        for (uint32_t c = 0; c < chunks(); c++) {
            const uint64_t data = get<uint64_t>(record(c) + 0x10), index = get<uint64_t>(record(c) + 0x20);
            const uint32_t size = get<uint32_t>(record(c) + 0x18), n = get<uint32_t>(record(c) + 0x1c);
            if (obj < data || obj >= data + size) continue;
            uint32_t off = uint32_t(obj - data), end = size;
            for (uint32_t i = 0; i < n; i++) {
                const uint32_t o = get<uint32_t>(index + 8ull * i);
                if (o > off && o < end) end = o;
            }
            return end - off;
        }
        fatal("ambient oracle: object outside the manager");
    }
    // f(hash, object) for every indexed object of every chunk
    template <class F>
    void each(F f) const {
        for (uint32_t c = 0; c < chunks(); c++) {
            const uint64_t data = get<uint64_t>(record(c) + 0x10), index = get<uint64_t>(record(c) + 0x20);
            for (uint32_t i = 0, n = get<uint32_t>(record(c) + 0x1c); i < n; i++)
                f(get<uint32_t>(index + 8ull * i + 4), data + get<uint32_t>(index + 8ull * i));
        }
    }
};

// the exe's cut functions, patched to the fake
inline const struct {
    uint32_t rva;
    const void* fn;
} kPatches[] = {
    {0xa97770, (const void*)&exe_object},           {0xa9a080, (const void*)&exe_variable},
    {0xa821c0, (const void*)&exe_category},         {0x20e8370, (const void*)&exe_createSound},
    {0x20e8210, (const void*)&exe_createSoundRef},  {0x20e84f0, (const void*)&exe_createSoundDeferred},
    {0x1fab840, (const void*)&exe_prepare},         {0x1fac280, (const void*)&exe_soundParameter},
    {0x1faa530, (const void*)&exe_soundVariable},   {0x1fabea0, (const void*)&exe_soundPrepare},
    {0xa99780, (const void*)&exe_soundTree},        {0x980390, (const void*)&exe_streamSlotAllocate},
    {0x9958a0, (const void*)&exe_slotsFree},        {0x975b20, (const void*)&exe_slotAllocate},
    {0x975f00, (const void*)&exe_slot},             {0x975ec0, (const void*)&exe_slotReference},
    {0x975f20, (const void*)&exe_slotRelease},      {0xa583d0, (const void*)&exe_slotLoad},
    {0xa58340, (const void*)&exe_slotLoadState},    {0x98ff00, (const void*)&exe_bankLoaded},
    {0x98eba0, (const void*)&exe_bankRelease},      {0xa271f0, (const void*)&exe_bankLoadsBusy},
    {0xa27260, (const void*)&exe_bankLoad},         {0x9ca790, (const void*)&exe_bankRequest},
    {0x9c9c10, (const void*)&exe_bankRequestLoaded}, {0x9caf00, (const void*)&exe_bankRequestRelease},
    {0x1da2f30, (const void*)&exe_environmentGroup}, {0xa917e0, (const void*)&stub_void},
    {0x1dd1bc0, (const void*)&exe_environmentGroupInterior},
    {0x1e250a0, (const void*)&exe_environmentGroupUpdate}, {0x1dcca20, (const void*)&exe_sceneStart},
    {0x1dc6140, (const void*)&exe_sceneStop},       {0x1dc7380, (const void*)&exe_sceneSetVariable},
    {0xa20c10, (const void*)&exe_zoneListAdd},      {0xa20cb0, (const void*)&exe_zoneListRemove},
    {0xc86240, (const void*)&exe_groundHeight},     {0xb0c0c0, (const void*)&exe_waterHeight},
    {0x1fad1c0, (const void*)&exe_speechVariations}, {0x9a3f50, (const void*)&exe_speechRequest},
    {0x9a4050, (const void*)&exe_speechStop},       {0x784180, (const void*)&stub_void},
    {0xaa4680, (const void*)&exe_hashString},
    {0x18b0, (const void*)&exe_alloc},              {0x18a0, (const void*)&exe_alloc16},
    {0x18d0, (const void*)&exe_free},               {0x1388f0, (const void*)&stub_void},
    {0x138920, (const void*)&stub_void},
};
inline void patchCuts(const Exe& e) {
    for (auto& p : kPatches) patchJump(e.at(p.rva), p.fn);
    g_gameObjects = e.at(0x3f3de80), g_mixObjects = e.at(0x3fa0028);
    g_atStringHash = reinterpret_cast<uint32_t(MS*)(const char*, uint32_t)>(e.at(0x11a530));
    gAmbientHost = &g_fake;
}

// The globals the translations read and write (rva, size, label in gta-re/hook/specs/audio.spec): the oracles save,
// restore and compare them around each run.
constexpr struct {
    uint64_t rva, size;
    const char* label;
} kRegions[] = {
    {0x3f3de00, 0x65a00, "audio"},        // metadata managers, listener, wave slots, RNG 0x3fa337c
    {0x49dee80, 0x11b00, "entity"},       // the ambient entity 0x49deea0 and its statics
    {0x289c000, 0x1300, "audioConfig"},
    {0x28ba980, 0x20, "interiorZones"},
    {0x2943f00, 0x700, "occlusion"},
    {0x289dc90, 0x10, "recorder"},        // replay recorder (calls through it are no-ops)
    {0x29c8800, 0x20, "locale"},          // printf options
    {0x29cb210, 0x10, "network"},         // network game flag 0x29cb211
    {0x2e97200, 0x1100, "timers"},        // game timer 0x2e97268, TLS index 0x2e97518
    {0x2fa6d80, 0x1e10, "camera"},
    {0x3d73c20, 0x20, "water"},
    {0x3e31ac0, 0x100, "replay"},         // replay mode 0x3e31acc
    {0x41518b0, 0x60, "hashSpaces"},      // hash-string namespaces
    {0x42eab70, 0x10, "interior"},
    {0x434a950, 0x10, "player"},          // player info pointer 0x434a958
    {0x43528c0, 0x60, "phone"},
    {0x444af80, 0x80, "pools"},
    {0x4710a00, 0x1f00, "population"},
    {0x471d3d0, 0x10, "conversation"},
    {0x481c300, 0x2500, "consts"},        // vector constants, river geometry
    {0x499e080, 0x10, "weather"},
    {0x4f1c8f0, 0x40, "settings"},        // requested settings stride 0x4f1c8fc, table 0x4f1c920
    {0x4f2eb00, 0x10, "soundQueue"},
    {0x5122650, 0xb0, "imports"},
};
inline size_t regionBytes() {
    size_t n = 0;
    for (auto& r : kRegions) n += r.size;
    return n;
}
inline void regionsOut(const Exe& e, uint8_t* dst) {
    for (auto& r : kRegions) std::memcpy(dst, reinterpret_cast<const void*>(e.at(r.rva)), r.size), dst += r.size;
}
inline void regionsIn(const Exe& e, const uint8_t* src) {
    for (auto& r : kRegions) std::memcpy(reinterpret_cast<void*>(e.at(r.rva)), src, r.size), src += r.size;
}
// the first differing byte of two regionsOut copies, or none
inline void printRegionDiff(const std::vector<uint8_t>& exe, const std::vector<uint8_t>& port) {
    size_t off = 0;
    for (auto& r : kRegions) {
        for (size_t k = 0; k < r.size; k++)
            if (exe[off + k] != port[off + k]) {
                std::printf(", global %#llx exe %02x port %02x", (unsigned long long)(r.rva + k), exe[off + k],
                            port[off + k]);
                return;
            }
        off += r.size;
    }
}

}  // namespace ambient_oracle
