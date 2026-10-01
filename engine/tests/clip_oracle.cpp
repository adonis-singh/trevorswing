// Differential test of the engine's rage clip evaluation (engine/src/core/anim.cpp) against GTA5_Enhanced's own code,
// mapped from the runtime dump and called in-process (tests/math/pe.h):
//   evalClipOps vs 0x1d280a0: every track of every sequence of every animation in clips.tsc, at every frame with
//   alpha 0, 0.25, 0.5, 0.999 and a hashed alpha, from an output vec4 holding a NaN pattern (components without an op
//   must keep it);
//   moverAt vs 0x1d379e0 (root motion refs path): 65 times per animation over [-0.1, duration + 0.1];
//   moverDelta vs 0x1d36810: 200 (time, delta, start, end) per animation, fmodf bound to std::fmod (exact in both).
//   tse_clip_oracle <clips.tsc> <GTA5_Enhanced.dump.exe>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "../../tests/math/pe.h"
#include "tse/anim.h"

using namespace tse;

namespace {

using EvalFn = void(__attribute__((ms_abi)) *)(const uint8_t* seq, float* out, uint32_t frame, float alpha, uint32_t n,
                                                const fmt::ClipOp* ops);
using MoverFn = bool(__attribute__((ms_abi)) *)(void* unused, const uint8_t* anim, float t, float* out);

uint32_t bits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

float hashAlpha(uint32_t a, uint32_t b) {
    uint32_t h = a * 2654435761u ^ (b + 0x9e3779b9u) * 40503u;
    return static_cast<float>(h >> 8) / 16777216.0f;
}

using DeltaFn = bool(__attribute__((ms_abi)) *)(void* unused, const uint8_t* anim, float time, float delta, float start,
                                                float end, float* out);

__attribute__((ms_abi)) float msFmodf(float a, float b) { return std::fmod(a, b); }

uint32_t rng = 12345;
float uniform(float lo, float hi) {
    rng = rng * 1664525u + 1013904223u;
    return lo + (hi - lo) * static_cast<float>(rng >> 8) / 16777216.0f;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) fatal("usage: tse_clip_oracle <clips.tsc> <GTA5_Enhanced.dump.exe>");
    ClipSet clips(argv[1]);
    pe::Image exe = pe::map(argv[2]);
    auto eval = reinterpret_cast<EvalFn>(exe.va(0x1d280a0));
    auto mover = reinterpret_cast<MoverFn>(exe.va(0x1d379e0));
    auto moverDeltaGta = reinterpret_cast<DeltaFn>(exe.va(0x1d36810));
    float(__attribute__((ms_abi)) * fmodSlot)(float, float) = msFmodf;
    std::memcpy(reinterpret_cast<void*>(exe.va(0x512268c)), &fmodSlot, 8);  // api-ms-win-crt-math fmodf import
    const float alphas[] = {0.0f, 0.25f, 0.5f, 0.999f, -1.0f};
    const uint32_t nanPattern = 0x7fc0dead;
    uint64_t checks = 0, mismatches = 0, moverChecks = 0, moverMismatches = 0, deltaChecks = 0, deltaMismatches = 0, typeOps[9] = {};
    auto anims = clips.anims();
    for (uint32_t ai = 0; ai < anims.size(); ai++) {
        const fmt::ClipAnim& a = anims[ai];
        for (uint32_t s = 0; s < a.seqCount; s++) {
            const uint8_t* seq = clips.seqData(a, s);
            uint32_t frames = seq[0x16] | seq[0x17] << 8;
            for (uint32_t tr = 0; tr < a.trackCount; tr++) {
                auto ops = clips.ops(a, s, tr);
                if (ops.empty()) continue;
                for (const fmt::ClipOp& op : ops) typeOps[op.type < 9 ? op.type : 0] += frames - 1;
                for (uint32_t f = 0; f + 1 < frames; f++)
                    for (float al : alphas) {
                        float alpha = al < 0 ? hashAlpha(ai * 131 + s, tr * 977 + f) : al;
                        alignas(16) float mine[4], theirs[4];
                        for (int k = 0; k < 4; k++) std::memcpy(&mine[k], &nanPattern, 4);
                        std::memcpy(theirs, mine, sizeof mine);
                        evalClipOps(seq, ops.data(), static_cast<uint32_t>(ops.size()), f, alpha, mine);
                        eval(seq, theirs, f, alpha, static_cast<uint32_t>(ops.size()), ops.data());
                        checks++;
                        if (std::memcmp(mine, theirs, sizeof mine) != 0) {
                            if (mismatches++ < 10)
                                std::printf("MISMATCH anim %u seq %u track %u frame %u alpha %.6f: %08x %08x %08x %08x vs %08x %08x %08x %08x (op0 type %u)\n",
                                            ai, s, tr, f, alpha, bits(mine[0]), bits(mine[1]), bits(mine[2]), bits(mine[3]), bits(theirs[0]),
                                            bits(theirs[1]), bits(theirs[2]), bits(theirs[3]), ops[0].type);
                        }
                    }
            }
        }
        if (!(a.flags & 0x100)) continue;
        const uint8_t* ra = clips.rage(ai);
        for (int k = 0; k <= 64; k++) {
            float t = -0.1f + (a.duration + 0.2f) * static_cast<float>(k) / 64.0f;
            alignas(16) float mine[8], theirs[8];
            bool r1 = moverAt(ra, t, mine);
            bool r2 = mover(nullptr, ra, t, theirs);
            moverChecks++;
            if (r1 != r2 || std::memcmp(mine, theirs, 28) != 0) {
                if (moverMismatches++ < 10)
                    std::printf("MOVER MISMATCH anim %u t %.6f: rot %g %g %g %g vs %g %g %g %g trans %g %g %g vs %g %g %g\n", ai, t,
                                mine[0], mine[1], mine[2], mine[3], theirs[0], theirs[1], theirs[2], theirs[3], mine[4], mine[5],
                                mine[6], theirs[4], theirs[5], theirs[6]);
            }
        }
        // time, delta, start, end: the whole animation and random sub-ranges, deltas of both signs up to three loops,
        // zero, and times on and outside the range ends.
        for (int k = 0; k < 200; k++) {
            float d = a.duration, start = 0, end = d;
            if (k % 4 == 1) start = uniform(0, d * 0.5f), end = uniform(start, d);
            float len = end - start;
            float time = k % 5 == 0 ? (k & 8 ? start : end) : uniform(start - 0.1f * d, end + 0.1f * d);
            float delta = k % 7 == 0 ? 0.0f : uniform(-3.0f * d - 0.1f, 3.0f * d + 0.1f);
            if (k % 11 == 3) delta = len;
            if (k % 11 == 4) delta = -len;
            // time - delta exactly on a loop boundary
            if (k % 11 == 5) delta = time - start + len * static_cast<float>(k % 3);
            if (k % 11 == 6) delta = time - end - len * static_cast<float>(k % 3);
            alignas(16) float mine[8], theirs[8];
            std::memset(mine, 0xcd, sizeof mine), std::memset(theirs, 0xcd, sizeof theirs);
            bool r1 = moverDelta(ra, time, delta, start, end, mine);
            bool r2 = moverDeltaGta(nullptr, ra, time, delta, start, end, theirs);
            deltaChecks++;
            if (r1 != r2 || std::memcmp(mine, theirs, sizeof mine) != 0) {
                if (deltaMismatches++ < 10)
                    std::printf("DELTA MISMATCH anim %u time %.6f delta %.6f start %.6f end %.6f: %08x %08x %08x %08x %08x %08x %08x %08x vs "
                                "%08x %08x %08x %08x %08x %08x %08x %08x\n", ai, time, delta, start, end, bits(mine[0]), bits(mine[1]),
                                bits(mine[2]), bits(mine[3]), bits(mine[4]), bits(mine[5]), bits(mine[6]), bits(mine[7]),
                                bits(theirs[0]), bits(theirs[1]), bits(theirs[2]), bits(theirs[3]), bits(theirs[4]),
                                bits(theirs[5]), bits(theirs[6]), bits(theirs[7]));
            }
        }
    }
    std::printf("clip_eval %llu checks %llu mismatches; clip_mover %llu checks %llu mismatches (%zu animations, %zu clips)\n",
                static_cast<unsigned long long>(checks), static_cast<unsigned long long>(mismatches),
                static_cast<unsigned long long>(moverChecks), static_cast<unsigned long long>(moverMismatches), anims.size(),
                clips.clips().size());
    std::printf("mover_delta %llu checks %llu mismatches\n", static_cast<unsigned long long>(deltaChecks),
                static_cast<unsigned long long>(deltaMismatches));
    std::printf("op evaluations x5 alphas by channel type 0-8:");
    for (uint64_t n : typeOps) std::printf(" %llu", static_cast<unsigned long long>(n));
    std::printf("\n");
    return mismatches || moverMismatches || deltaMismatches || !checks || !moverChecks || !deltaChecks;
}
