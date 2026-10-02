// Replays the player's motion-tree compose (engine/src/core/lifted/22ddad0.inc) on recordings with the ab_emit and
// ab_run hooks (data/scratch/anim-blend/compose_cmds.spec), from the memory reachable from the context (graph pages)
// with the context, allocator and command buffer on top as the call saw them.
// - Emitter 0x22dab30(context, root): expected are the context after the call and every command buffer byte it wrote.
// - Runner 0x22d9f50(context, allocator, finish record, priority): expected are the context, the allocator bitmap and
//   the block's records (header and 0xa0-byte records, without the pending counts +0x68, which GTA's workers count
//   down as soon as the records are submitted; the frames after the records are theirs too).
// Written bytes are found by running twice over a buffer (block) filled with 0x00 and with 0xff. Calls whose run reads
// memory the recording lacks are counted, not compared.
//
//   tse_compose_job_replay <recording dir> [...]
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#include "tse/simd.h"
#include "../src/core/lifted/crt.h"
#include "../../tests/common/recording.h"
#include "lift_replay.h"
#include "tse/gta_image.h"

uint64_t liftMap(uint64_t a, size_t n);
void liftBadTarget(uint64_t site, uint64_t target);

namespace job {
namespace simd {
using namespace tse::simd::portable;
using tse::simd::Flags;
}  // namespace simd
#include "../src/core/lifted/runtime.h"
uint64_t liftImageBase = 0;
uint64_t liftMap(uint64_t a, size_t n) { return ::liftMap(a, n); }
void liftHostRange(const void* p, size_t n) { ::liftHostRange(p, n); }
void liftBadTarget(uint64_t site, uint64_t target) {
    ::liftBadTarget(site, target);
    __builtin_unreachable();
}
void composeSubmit(uint64_t, uint32_t) {}
#include "../src/core/lifted/22ddad0.inc"
}  // namespace job

namespace {

constexpr uint32_t kBuffer = 0xcc00, kRecord = 0xa0;

const ts::Dump& postDump(const ts::Call& c, const char* label) {
    for (const ts::DumpDef& d : c.hook->dumps)
        if (d.phase == 1 && d.label == label)
            for (const ts::Dump& x : c.post->dumps)
                if (x.id == d.id && x.ok) return x;
    std::fprintf(stderr, "call %llu: no post dump %s\n", static_cast<unsigned long long>(c.seq), label);
    std::exit(1);
}

std::vector<tse::replay::Bytes> preParts(const ts::Call& c) {
    std::vector<tse::replay::Bytes> parts;
    for (const ts::Dump& d : c.pre->dumps)
        if (d.ok && d.kind == 0) parts.push_back({d.addr, d.data});
    return parts;
}

struct Run {
    uint8_t al;
    std::vector<uint8_t> ctx, out;
};

std::map<uint64_t, uint64_t> missPages;
uint64_t incomplete = 0;

bool complete() {
    if (tse::replay::misses().empty()) return true;
    incomplete++;
    for (auto& [addr, n] : tse::replay::misses()) missPages[addr & ~0xfffull] += n;
    return false;
}

// Bytes of out that both fills agree on are written by the call; the others must be untouched.
void checkWritten(ts::Checker& check, const Run& zero, const Run& ones, std::span<const uint8_t> want,
                  const char* what, uint64_t frame, const std::vector<bool>& skip) {
    std::vector<uint8_t> got(want.begin(), want.end());
    for (size_t i = 0; i < got.size(); i++)
        if (zero.out[i] == ones.out[i] && !skip[i]) got[i] = zero.out[i];
    check.eq_bytes(got, want, what, frame);
}

// graph_sample leaves most emitter calls without their node pages.
bool hasGraph(const ts::Call& c, const char* label) {
    for (const ts::DumpDef& d : c.hook->dumps)
        if (d.phase == 0 && d.label == label)
            for (const ts::Dump& x : c.pre->dumps)
                if (x.id == d.id && x.ok) return true;
    return false;
}

void replayEmit(const ts::Recording& rec, ts::Checker& check) {
    for (const ts::Call& c : rec.calls("ab_emit")) {
        if (!hasGraph(c, "nodes")) continue;
        const uint64_t ctx = c.pre_regs().rcx, root = c.pre_regs().rdx;
        auto ctxPre = c.pre_dump("ctx");
        const uint64_t buffer = ts::at<uint64_t>(ctxPre, 0);
        const ts::Dump& bufferPost = postDump(c, "buffer");
        if (bufferPost.addr != buffer) {
            std::fprintf(stderr, "emit %llu: buffer %#llx, dumped at %#llx\n", static_cast<unsigned long long>(c.seq),
                         static_cast<unsigned long long>(buffer), static_cast<unsigned long long>(bufferPost.addr));
            std::exit(1);
        }
        bool ok = true;
        Run runs[2];
        for (int fill = 0; fill < 2 && ok; fill++) {
            std::vector<uint8_t> blank(kBuffer, fill ? 0xff : 0x00);
            tse::replay::clearMemory();
            auto parts = preParts(c);
            parts.push_back({buffer, blank});
            parts.push_back({ctx, ctxPre});
            tse::replay::addJoined(parts);
            runs[fill].al = job::f22ddad0::liftedComposeEmit(reinterpret_cast<const void*>(ctx),
                                                              reinterpret_cast<const void*>(root));
            ok = complete();
            if (!ok) break;
            const uint8_t* r = tse::replay::region(ctx, ctxPre.size());
            runs[fill].ctx.assign(r, r + ctxPre.size());
            r = tse::replay::region(buffer, kBuffer);
            runs[fill].out.assign(r, r + kBuffer);
        }
        if (!ok) continue;
        check.eq_u32(runs[0].al, static_cast<uint8_t>(c.post_regs().rax), "emit al", c.frame);
        check.eq_bytes(runs[0].ctx, c.post_dump("ctx"), "emit context", c.frame);
        checkWritten(check, runs[0], runs[1], bufferPost.data, "emit buffer", c.frame, std::vector<bool>(kBuffer));
    }
}

void replayRun(const ts::Recording& rec, ts::Checker& check) {
    for (const ts::Call& c : rec.calls("ab_run")) {
        const ts::Regs& regs = c.pre_regs();
        auto ctxPre = c.pre_dump("ctx");
        const ts::Dump& blockPost = postDump(c, "block");
        const ts::Dump& bitmapPost = postDump(c, "bitmap");
        // The block's two-word header (bitmap word, bits taken) sits before its records.
        const uint64_t block = blockPost.addr - 0x10;
        const size_t blockBytes = blockPost.data.size() + 0x10;
        bool ok = true;
        Run runs[2];
        for (int fill = 0; fill < 2 && ok; fill++) {
            std::vector<uint8_t> blank(blockBytes, fill ? 0xff : 0x00);
            tse::replay::clearMemory();
            auto parts = preParts(c);
            parts.push_back({ts::at<uint64_t>(ctxPre, 0x10), c.pre_dump("buffer")});
            parts.push_back({regs.rdx, c.pre_dump("alloc")});
            parts.push_back({ts::at<uint64_t>(c.pre_dump("alloc"), 8), c.pre_dump("bitmap")});
            parts.push_back({regs.rcx, ctxPre});
            parts.push_back({block, blank});
            tse::replay::addJoined(parts);
            runs[fill].al = job::f22ddad0::liftedComposeRun(
                reinterpret_cast<const void*>(regs.rcx), reinterpret_cast<const void*>(regs.rdx),
                reinterpret_cast<const void*>(regs.r8), static_cast<uint32_t>(regs.r9));
            ok = complete();
            if (!ok) break;
            const uint8_t* r = tse::replay::region(regs.rcx, ctxPre.size());
            runs[fill].ctx.assign(r, r + ctxPre.size());
            r = tse::replay::region(block, blockBytes);
            runs[fill].out.assign(r, r + blockBytes);
            r = tse::replay::region(bitmapPost.addr, bitmapPost.data.size());
            if (fill == 0) check.eq_bytes({r, bitmapPost.data.size()}, bitmapPost.data, "run bitmap", c.frame);
        }
        if (!ok) continue;
        check.eq_u32(runs[0].al, static_cast<uint8_t>(c.post_regs().rax), "run al", c.frame);
        check.eq_bytes(runs[0].ctx, c.post_dump("ctx"), "run context", c.frame);
        const uint32_t records = ts::at<uint32_t>(c.post_dump("ctx"), 0xb24);
        const size_t end = 0x10 + static_cast<size_t>(records) * kRecord;
        if (end > blockBytes) {
            std::fprintf(stderr, "run %llu: %u records exceed the block dump\n", static_cast<unsigned long long>(c.seq),
                         records);
            std::exit(1);
        }
        std::vector<uint8_t> want(blockBytes);
        std::memcpy(want.data() + 0x10, blockPost.data.data(), blockPost.data.size());
        std::memcpy(want.data(), runs[0].out.data(), 0x10);
        std::vector<bool> skip(end);
        for (uint32_t i = 0; i < records; i++)
            for (uint32_t k = 0; k < 4; k++) skip[0x10 + i * kRecord + 0x68 + k] = true;
        Run zero{0, {}, {runs[0].out.begin(), runs[0].out.begin() + end}};
        Run ones{0, {}, {runs[1].out.begin(), runs[1].out.begin() + end}};
        checkWritten(check, zero, ones, {want.data(), end}, "run records", c.frame, skip);
    }
}

}  // namespace

int main(int argc, char** argv) {
    tse::simd::setcsr(tse::kGtaMxcsr);
    ts::Checker check{"compose job 0x22ddad0"};
    for (int a = 1; a < argc; a++) {
        auto rec = ts::Recording::load(argv[a], {"ab_emit", "ab_run"});
        job::liftImageBase = rec.image_base;
        tse::replay::setImage(rec.image_base);
        replayEmit(rec, check);
        replayRun(rec, check);
    }
    std::printf("compose job: %llu calls with unrecorded reads (%zu pages)\n",
                static_cast<unsigned long long>(incomplete), missPages.size());
    for (auto it = missPages.begin(); it != missPages.end() && std::distance(missPages.begin(), it) < 8; ++it)
        std::printf("  page %#llx: %llu reads\n", static_cast<unsigned long long>(it->first),
                    static_cast<unsigned long long>(it->second));
    if (check.checked == 0) {
        std::fprintf(stderr, "no complete compose calls\n");
        return 1;
    }
    return check.report();
}
