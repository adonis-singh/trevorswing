// Differential test of the engine's motion-tree compose commands (engine/src/core/lifted/compose.cpp) against
// GTA5_Enhanced's own handlers, mapped from the runtime dump and called in-process (tests/math/pe.h). Each case builds
// one random command record and its frames, maps and bones in an arena, runs the translation on one copy of the arena
// and the original on another, and compares the whole arenas. The sample command reads a random sequence of a random
// animation in clips.tsc in place.
//   tse_compose_oracle <GTA5_Enhanced.dump.exe> <clips.tsc> [cases per command]
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../tests/math/pe.h"
#include "tse/anim.h"
#include "tse/compose.h"

namespace {

using HandlerFn = uint8_t(__attribute__((ms_abi)) *)(const void* cmd);

__attribute__((ms_abi)) void* msMemset(void* d, int v, size_t n) { return std::memset(d, v, n); }
__attribute__((ms_abi)) void* msMemcpy(void* d, const void* s, size_t n) { return std::memcpy(d, s, n); }
__attribute__((ms_abi)) void* msMemmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }
__attribute__((ms_abi)) float msFmodf(float a, float b) { return std::fmod(a, b); }

uint64_t rngState = 0x2545f4914f6cdd1dull;
uint32_t rnd() {
    rngState ^= rngState << 13;
    rngState ^= rngState >> 7;
    rngState ^= rngState << 17;
    return static_cast<uint32_t>(rngState >> 16);
}
uint32_t below(uint32_t n) { return rnd() % n; }

// A random 32-bit lane: a float in [-4, 4], the invalid pattern, or raw bits.
uint32_t lane() {
    uint32_t k = below(8);
    if (k == 0) return 0xffffffffu;
    if (k == 1) return rnd();
    float f = (static_cast<float>(rnd() >> 8) / 16777216.0f - 0.5f) * 8.0f;
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

constexpr size_t kArena = 0x18200, kRandom = 0x10000;
// Arena layout: record at 0, destination frame at kDst, source frame at kSrc, map at kMap, bones at kBones, the sample
// command's track map at kTrackMap (written per case; randomFill covers the first kRandom bytes).
constexpr size_t kDst = 0x100, kSrc = 0x4100, kMap = 0x8100, kBones = 0xa100, kTrackMap = 0x10000;
constexpr uint32_t kTrackMapEntries = 0x4000 + 64;
constexpr uint32_t kFrameBytes = 0x4000;

struct alignas(64) Arena {
    uint8_t b[kArena];
};

void put16(uint8_t* p, uint16_t v) { std::memcpy(p, &v, 2); }
void put32(uint8_t* p, uint32_t v) { std::memcpy(p, &v, 4); }
void put64(uint8_t* p, uint64_t v) { std::memcpy(p, &v, 8); }

uint32_t ceil4(uint32_t n) { return (n + 3) & ~3u; }

// The template arena: random lanes everywhere; the record's pointer fields are set per arena by `bind`.
void randomFill(Arena& a) {
    for (size_t i = 0; i < kRandom; i += 4) put32(a.b + i, lane());
}

// Frame offsets of a random layout: `vectors` 16-byte DOFs, then `floats` 4-byte DOFs.
uint16_t vectorOffset(uint32_t vectors) { return static_cast<uint16_t>(16 * below(vectors)); }
uint16_t floatOffset(uint32_t vectors, uint32_t floats) {
    return static_cast<uint16_t>(16 * vectors + 4 * below(floats));
}

struct Case {
    const char* name;
    uint32_t rva;
    void (*mine)(const uint8_t*);
    // Writes the record's non-pointer fields and the map into the template; returns false for an unused draw.
    void (*make)(Arena& t);
    // Pointer fields (offsets into the arena) of the record, per command.
    std::vector<std::pair<uint32_t, size_t>> pointers;
};

void makeInvalidate(Arena& t) { put32(t.b + 0x70, 16 * below(kFrameBytes / 16 + 1)); }

void makeCopy(Arena& t) {
    uint32_t na = below(80), nb = below(80), nf = below(40), vectors = na + nb + 1;
    bool same = below(4) == 0;
    t.b[0x18] = same;
    put32(t.b + 0x70, same ? 16 * below(kFrameBytes / 16 + 1) : 16 * vectors + 16 * ceil4(nf) / 4);
    uint8_t* m = t.b + kMap;
    put16(m, static_cast<uint16_t>(na));
    put16(m + 2, static_cast<uint16_t>(nb));
    put16(m + 4, static_cast<uint16_t>(nf));
    uint8_t* e = m + 0x10;
    for (uint32_t i = 0; i < ceil4(na) + ceil4(nb); i++, e += 4) {
        put16(e, vectorOffset(vectors));
        put16(e + 2, vectorOffset(vectors));
    }
    for (uint32_t i = 0; i < ceil4(nf); i++, e += 4) {
        put16(e, floatOffset(vectors, ceil4(nf)));
        put16(e + 2, floatOffset(vectors, ceil4(nf)));
    }
}

void makeFromSkeleton(Arena& t) {
    uint32_t nr = below(60), nt = below(60), ns = below(60), vectors = nr + nt + ns + 1, bones = 80;
    put32(t.b + 0x70, 16 * vectors);
    uint8_t* m = t.b + kMap;
    put16(m, static_cast<uint16_t>(nr));
    put16(m + 2, static_cast<uint16_t>(nt));
    put16(m + 4, static_cast<uint16_t>(ns));
    uint8_t* e = m + 0x10;
    for (uint32_t i = 0; i < ceil4(nr) + ceil4(nt) + ceil4(ns); i++, e += 4) {
        put16(e, vectorOffset(vectors));
        put16(e + 2, static_cast<uint16_t>(below(bones)));
    }
}

void makeFillInvalid(Arena& t) {
    put32(t.b + 0x20, below(80));
    put32(t.b + 0x28, below(80));
    put32(t.b + 0x30, below(160));
}

// A weight: the edges the commands branch on (0, 1, 0.001, 0.999), outside [0, 1], or uniform in [0, 1].
float weight() {
    static const float edges[] = {0.0f, 1.0f, 0.0005f, 0.001f, 0.9995f, 0.999f, -0.25f, 1.25f};
    if (below(3) == 0) return edges[below(8)];
    return static_cast<float>(rnd() >> 8) / 16777216.0f;
}
void putWeight(uint8_t* p) {
    float w = weight();
    std::memcpy(p, &w, 4);
}

// blend / add: per-DOF weights at kMap (one float per DOF) or none.
void makeWeighted(Arena& t) {
    uint32_t na = below(120), nb = below(120), nf = below(200);
    put64(t.b + 0x10, 0);
    putWeight(t.b + 0x18);
    put32(t.b + 0x20, na);
    put32(t.b + 0x28, nb);
    put32(t.b + 0x30, nf);
    t.b[0x38] = below(2);
    for (uint32_t i = 0; i < ceil4(na) + ceil4(nb) + ceil4(nf); i++)
        if (below(6)) putWeight(t.b + kMap + 4 * i);
}

void makeAddFill(Arena& t) {
    put32(t.b + 0x18, below(120));
    put32(t.b + 0x20, below(120));
    put32(t.b + 0x28, below(200));
    putWeight(t.b + 0x30);
    put32(t.b + 0x38, below(2) ? 0xffffffffu : rnd());
}

void makeFilterMask(Arena& t) {
    uint32_t na = below(120), nb = below(120), nf = below(200);
    put64(t.b + 0x10, na);
    put64(t.b + 0x18, nb);
    put64(t.b + 0x20, nf);
    for (uint32_t i = 0; i < ceil4(na) + ceil4(nb) + ceil4(nf); i++)
        if (below(3) == 0) put32(t.b + kMap + 4 * i, below(2) ? 0u : 0x80000000u);
}

const tse::ClipSet* clips;

// A time in frames of a sequence with `frames` frames: the ends, whole frames, just inside, or uniform.
float frameTime(uint32_t frames) {
    float last = static_cast<float>(frames) - 1.0f;
    switch (below(8)) {
    case 0: return 0.0f;
    case 1: return last;
    case 2: return static_cast<float>(below(frames));
    case 3: return last - 0.0001f;
    case 4: return -0.5f;
    case 5: return last + 0.5f;
    default: return last * static_cast<float>(rnd() >> 8) / 16777216.0f;
    }
}
void putFloat(uint8_t* p, float f) { std::memcpy(p, &f, 4); }

void makeSample(Arena& t) {
    auto anims = clips->anims();
    // Mostly animations whose sequences carry root motion refs (the mover delta's input).
    bool mover = below(4) != 0;
    const tse::fmt::ClipAnim* a;
    do a = &anims[below(static_cast<uint32_t>(anims.size()))];
    while (a->seqCount == 0 || (mover && !(a->flags & 0x100)));
    const uint8_t* seq = clips->seqData(*a, below(a->seqCount));
    uint32_t frames = seq[0x16] | seq[0x17] << 8;
    put64(t.b + 8, reinterpret_cast<uint64_t>(seq));
    put32(t.b + 0x48, below(2) ? 0 : below(64));
    put32(t.b + 0x70, 16 * below(kFrameBytes / 16 + 1));
    for (uint32_t i = 0; i < kTrackMapEntries; i++) put16(t.b + kTrackMap + 2 * i, vectorOffset(kFrameBytes / 16));
    putFloat(t.b + 0x18, frameTime(frames));
    t.b[0x28] = mover;
    // Mover delta over the loop [start, end] (at least a frame unless equal), a step up to one (or three) loop lengths.
    float last = static_cast<float>(frames) - 1.0f, start = 0.0f, end = last;
    if (below(2)) {
        start = std::fmax(0.0f, frameTime(frames));
        end = below(8) == 0 ? start : std::fmin(last, start + 1.0f + (last - start) * static_cast<float>(rnd() >> 8) / 16777216.0f);
    }
    float step = (end - start) * (static_cast<float>(rnd() >> 8) / 8388608.0f - 1.0f) * (below(4) ? 1.0f : 3.0f);
    putFloat(t.b + 0x20, below(8) == 0 ? 0.0f : step);
    putFloat(t.b + 0x38, start);
    putFloat(t.b + 0x40, end);
    put16(t.b + 0x30, below(4) ? vectorOffset(kFrameBytes / 16) : 0xffff);
    put16(t.b + 0x32, below(4) ? vectorOffset(kFrameBytes / 16) : 0xffff);
}

// The skeleton commands: frame at kDst, map at kMap, hierarchy or parents at kTrackMap, default locals at kSrc,
// matrices (locals, then objects) at kBones.
uint32_t skeletonBones() { return 1 + below(150); }
void putSkeletonMap(Arena& t, uint32_t bones) {
    uint32_t n[3] = {below(60), below(60), below(60)};
    uint8_t* m = t.b + kMap;
    for (int k = 0; k < 3; k++) put16(m + 2 * k, static_cast<uint16_t>(n[k]));
    uint8_t* e = m + 0x10;
    for (uint32_t i = 0; i < ceil4(n[0]) + ceil4(n[1]) + ceil4(n[2]); i++, e += 4) {
        put16(e, vectorOffset(kFrameBytes / 16));
        put16(e + 2, static_cast<uint16_t>(below(bones)));
    }
}

void makeToSkeleton(Arena& t) {
    uint32_t bones = skeletonBones(), pairs = below(2 * bones);
    putSkeletonMap(t, bones);
    for (uint32_t i = 0; i < 2 * ((pairs + 7) / 8 * 8); i++) put16(t.b + kTrackMap + 2 * i, static_cast<uint16_t>(below(bones)));
    put32(t.b + 0x28, bones);
    put32(t.b + 0x30, pairs);
    t.b[0x38] = below(4) == 0;
    t.b[0x40] = below(4) == 0;
}

void makeFromMatrices(Arena& t) {
    uint32_t bones = skeletonBones();
    putSkeletonMap(t, bones);
    for (uint32_t i = 0; i < bones; i++) put16(t.b + kTrackMap + 2 * i, static_cast<uint16_t>(below(bones)));
    put32(t.b + 0x20, bones);
    t.b[0x28] = below(4) == 0;
    t.b[0x30] = below(2);
    put32(t.b + 0x70, 16 * below(kFrameBytes / 16 + 1));
}

// Float outputs: frame at kDst, DOFs (6 bytes) at kMap, outputs (16 bytes, ids ascending) at kSrc. Ids from a small
// range so that DOFs and outputs meet; DOF ids ascending in most cases, as a layout's are.
void makeFloatOutputs(Arena& t) {
    uint32_t dofs = below(200), outputs = below(120), id = 0;
    bool sorted = below(4) != 0;
    for (uint32_t i = 0; i < dofs; i++) {
        uint8_t* d = t.b + kMap + 6 * i;
        put16(d, static_cast<uint16_t>(4 * below(kFrameBytes / 4)));
        id = sorted ? id + below(3) : below(160);
        put16(d + 2, static_cast<uint16_t>(id));
        d[5] = below(3) ? 0x17 : static_cast<uint8_t>(rnd());
    }
    id = 0;
    for (uint32_t i = 0; i < outputs; i++) {
        uint8_t* o = t.b + kSrc + 16 * i;
        o[0] = below(4) == 0;
        id += below(3);
        put16(o + 2, static_cast<uint16_t>(id));
    }
    put32(t.b + 0x18, dofs);
    put32(t.b + 0x20, outputs);
}

// 0x22d7b90: elements (0x150 bytes, bones u16 +0x140 and +0x142) at kSrc, locals at kBones, then the objects, the
// matrix +0x18 at kMap; dt on the edges (1e-6, 1/30) or in between.
constexpr uint32_t kSpringBones = (kTrackMap - kBones) / 0x80;
void makeSpring(Arena& t) {
    uint32_t elements = below(kFrameBytes / 0x150 + 1);
    for (uint32_t i = 0; i < elements; i++) {
        uint8_t* e = t.b + kSrc + 0x150 * i;
        put16(e + 0x140, static_cast<uint16_t>(below(kSpringBones)));
        put16(e + 0x142, static_cast<uint16_t>(below(kSpringBones)));
        e[0x144] = below(2);
    }
    static const float edges[] = {0.0f, 1e-6f, 9.9e-7f, 0.033333335f, 0.0333f, 0.05f};
    putFloat(t.b + 0x20, below(3) == 0 ? edges[below(6)] : 0.04f * static_cast<float>(rnd() >> 8) / 16777216.0f);
    put32(t.b + 0x28, elements);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: tse_compose_oracle <GTA5_Enhanced.dump.exe> <clips.tsc> [cases per command]\n");
        return 2;
    }
    pe::Image exe = pe::map(argv[1]);
    tse::ClipSet clipSet(argv[2]);
    clips = &clipSet;
    uint32_t cases = argc > 3 ? static_cast<uint32_t>(std::strtoul(argv[3], nullptr, 0)) : 20000;
    // memcpy 0x2479f10, memmove 0x2479f20 and memset 0x2479f30 are the CRT's import thunks; patch in jumps.
    auto patchJump = [&](uint32_t rva, void* target) {
        uint8_t* p = reinterpret_cast<uint8_t*>(exe.va(rva));
        p[0] = 0x48, p[1] = 0xb8;  // mov rax, imm64
        std::memcpy(p + 2, &target, 8);
        p[10] = 0xff, p[11] = 0xe0;  // jmp rax
    };
    patchJump(0x2479f30, reinterpret_cast<void*>(msMemset));
    patchJump(0x2479f10, reinterpret_cast<void*>(msMemcpy));
    patchJump(0x2479f20, reinterpret_cast<void*>(msMemmove));
    float(__attribute__((ms_abi)) * fmodSlot)(float, float) = msFmodf;
    std::memcpy(reinterpret_cast<void*>(exe.va(0x512268c)), &fmodSlot, 8);  // api-ms-win-crt-math fmodf import

    const Case all[] = {
        {"invalidate 0x22d5b70", 0x22d5b70, tse::compose::invalidate, makeInvalidate, {{0, kDst}}},
        {"copy 0x22d56b0", 0x22d56b0, tse::compose::copy, makeCopy, {{0, kDst}, {8, kSrc}, {0x10, kMap}}},
        {"fromSkeleton 0x22d5800", 0x22d5800, tse::compose::fromSkeleton, makeFromSkeleton,
         {{0, kDst}, {8, kMap}, {0x10, kBones}}},
        {"fillInvalid 0x22d6a10", 0x22d6a10, tse::compose::fillInvalid, makeFillInvalid, {{0, kDst}, {8, kSrc}}},
        {"blend 0x22d4780", 0x22d4780, tse::compose::blend, makeWeighted, {{0, kDst}, {8, kSrc}}},
        {"blend 0x22d4780 per-DOF", 0x22d4780, tse::compose::blend, makeWeighted, {{0, kDst}, {8, kSrc}, {0x10, kMap}}},
        {"add 0x22d34a0", 0x22d34a0, tse::compose::add, makeWeighted, {{0, kDst}, {8, kSrc}}},
        {"add 0x22d34a0 per-DOF", 0x22d34a0, tse::compose::add, makeWeighted, {{0, kDst}, {8, kSrc}, {0x10, kMap}}},
        {"addFill 0x22d5000", 0x22d5000, tse::compose::addFill, makeAddFill, {{0, kDst}, {8, kSrc}, {0x10, kMap}}},
        {"filterMask 0x22d5580", 0x22d5580, tse::compose::filterMask, makeFilterMask, {{0, kDst}, {8, kMap}}},
        {"sample 0x22d4580", 0x22d4580, tse::compose::sample, makeSample, {{0, kDst}, {0x10, kTrackMap}}},
        {"toSkeleton 0x22d6c00", 0x22d6c00, tse::compose::toSkeleton, makeToSkeleton,
         {{0, kDst}, {8, kMap}, {0x10, kTrackMap}, {0x18, kSrc}, {0x20, kBones}}},
        {"fromMatrices 0x22d5b90", 0x22d5b90, tse::compose::fromMatrices, makeFromMatrices,
         {{0, kDst}, {8, kMap}, {0x10, kTrackMap}, {0x18, kBones}}},
        {"floatOutputs 0x22d9e10", 0x22d9e10, tse::compose::floatOutputs, makeFloatOutputs,
         {{0, kDst}, {8, kMap}, {0x10, kSrc}}},
        {"spring 0x22d7b90", 0x22d7b90, tse::compose::spring, makeSpring,
         {{0, kSrc}, {8, kBones}, {0x10, kBones + 0x40 * kSpringBones}, {0x18, kMap}}},
    };
    auto* t = new Arena, *mine = new Arena, *theirs = new Arena;
    uint64_t total = 0, bad = 0;
    for (const Case& c : all) {
        auto gta = reinterpret_cast<HandlerFn>(exe.va(c.rva));
        uint64_t mismatches = 0;
        for (uint32_t i = 0; i < cases; i++) {
            randomFill(*t);
            c.make(*t);
            std::memcpy(mine->b, t->b, kArena);
            std::memcpy(theirs->b, t->b, kArena);
            for (auto [field, off] : c.pointers) {
                put64(mine->b + field, reinterpret_cast<uint64_t>(mine->b + off));
                put64(theirs->b + field, reinterpret_cast<uint64_t>(theirs->b + off));
            }
            c.mine(mine->b);
            gta(theirs->b);
            for (auto [field, off] : c.pointers) put64(mine->b + field, reinterpret_cast<uint64_t>(theirs->b + off));
            if (std::memcmp(mine->b, theirs->b, kArena) != 0 && mismatches++ < 5) {
                size_t k = 0;
                while (mine->b[k] == theirs->b[k]) k++;
                k &= ~size_t(3);
                uint32_t a, b, in;
                std::memcpy(&a, mine->b + k, 4);
                std::memcpy(&b, theirs->b + k, 4);
                std::memcpy(&in, t->b + k, 4);
                std::printf("MISMATCH %s case %u: arena +0x%zx %08x vs %08x (input %08x)\n", c.name, i, k, a, b, in);
            }
        }
        std::printf("%s: %u cases, %llu mismatches\n", c.name, cases, static_cast<unsigned long long>(mismatches));
        total += cases;
        bad += mismatches;
    }
    std::printf("compose_oracle: %llu cases, %llu mismatches -> %s\n", static_cast<unsigned long long>(total),
                static_cast<unsigned long long>(bad), bad ? "FAIL" : "PASS");
    return bad ? 1 : 0;
}
