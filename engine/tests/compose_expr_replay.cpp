// Replays the expression command 0x22d4f60 (crExpressions interpreter 0x1c6c680, engine/src/core/lifted/22d4f60.inc)
// on recordings with the ab_expr hook (data/scratch/anim-blend/compose_cmds.spec): the memory reachable from the
// record (graph pages) with the record and its frame on top, as the call saw them; expected is the frame after the
// call, over its +0x70 bytes. Calls whose run reads memory the recording lacks are counted, not compared.
//
//   tse_compose_expr_replay <recording dir> [...]
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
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

namespace expr {
// compose.cpp's binding: only the portable path keeps x86's NaN operand order.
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
#include "../src/core/lifted/22d4f60.inc"
}  // namespace expr

int main(int argc, char** argv) {
    tse::simd::setcsr(tse::kGtaMxcsr);
    ts::Checker check{"expressions 0x22d4f60"};
    uint64_t incomplete = 0;
    std::map<uint64_t, uint64_t> missPages;
    for (int a = 1; a < argc; a++) {
        auto rec = ts::Recording::load(argv[a], {"ab_expr"});
        expr::liftImageBase = rec.image_base;
        tse::replay::setImage(rec.image_base);
        for (const ts::Call& c : rec.calls("ab_expr")) {
            const uint64_t cmd = c.pre_regs().rcx;
            auto recBytes = c.pre_dump("rec");
            const uint64_t frame = ts::at<uint64_t>(recBytes, 0);
            const uint32_t frameBytes = ts::at<uint32_t>(recBytes, 0x70);
            auto pre = c.pre_dump("frame"), post = c.post_dump("frame");
            if (frameBytes > pre.size()) {
                std::fprintf(stderr, "frame of %u bytes exceeds the 0x%zx-byte dump\n", frameBytes, pre.size());
                return 1;
            }
            tse::replay::clearMemory();
            std::vector<tse::replay::Bytes> parts;
            for (const ts::Dump& d : c.pre->dumps)
                if (d.ok && d.kind == 0) parts.push_back({d.addr, d.data});
            parts.push_back({cmd, recBytes});
            parts.push_back({frame, pre});
            tse::replay::addJoined(parts);
            expr::f22d4f60::liftedFrameExpressions(reinterpret_cast<const void*>(cmd));
            if (!tse::replay::misses().empty()) {
                incomplete++;
                for (auto& [addr, n] : tse::replay::misses()) missPages[addr & ~0xfffull] += n;
                continue;
            }
            const uint8_t* got = tse::replay::region(frame, frameBytes);
            check.eq_bytes({got, frameBytes}, post.first(frameBytes), "frame", c.frame);
        }
    }
    std::printf("expressions: %llu calls with unrecorded reads (%zu pages)\n", static_cast<unsigned long long>(incomplete),
                missPages.size());
    for (auto it = missPages.begin(); it != missPages.end() && std::distance(missPages.begin(), it) < 8; ++it)
        std::printf("  page %#llx: %llu reads\n", static_cast<unsigned long long>(it->first),
                    static_cast<unsigned long long>(it->second));
    if (check.checked == 0) {
        std::fprintf(stderr, "no complete expression calls\n");
        return 1;
    }
    return check.report();
}
