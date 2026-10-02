// tse_frame_layout <compose_job capture> <peds.tsc>: the player's frame layout GTA built (the held compose job's +0x10,
// read from the capture's pre.bin) against tse::pedFrameLayout over peds.tsc: every DOF record, the counts, frame
// bytes and signature.
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#include "recording.h"
#include "tse/cache.h"
#include "tse/ped.h"

namespace {

struct Page {  // pre.bin record (held_step.h)
    uint64_t live, unreadable;
    uint8_t data[0x1000];
};
std::vector<Page> g_pages;
std::map<uint64_t, const Page*> g_byAddr;

void read(uint64_t a, void* to, size_t n) {
    for (size_t i = 0; i < n; i++) {
        auto it = g_byAddr.find((a + i) & ~0xfffull);
        if (it == g_byAddr.end() || it->second->unreadable) tse::fatal("pre.bin lacks " + std::to_string(a + i));
        static_cast<uint8_t*>(to)[i] = it->second->data[(a + i) & 0xfff];
    }
}
template <class T>
T at(uint64_t a) {
    T v;
    read(a, &v, sizeof v);
    return v;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: tse_frame_layout <compose_job capture> <peds.tsc>\n");
        return 2;
    }
    const std::string dir = argv[1];
    FILE* f = std::fopen((dir + "/pre.bin").c_str(), "rb");
    if (!f) tse::fatal("no " + dir + "/pre.bin");
    for (Page p; std::fread(&p, sizeof p, 1, f) == 1;) g_pages.push_back(p);
    std::fclose(f);
    for (const Page& p : g_pages) g_byAddr[p.live] = &p;

    const auto rec = ts::Recording::load(dir);
    const ts::HookDef* hook = rec.hook_by_name("ab_job");
    if (!hook) tse::fatal(dir + ": no ab_job hook");
    const ts::CallRecord* held = nullptr;
    for (const auto& cr : rec.records)
        if (cr.hook == hook->id && cr.phase == 0) held = &cr;
    if (!held) tse::fatal(dir + ": no ab_job call");
    const uint64_t job = ts::Call{hook, held->seq, held->frame, held, nullptr}.pre_regs().rcx;

    const uint64_t L = at<uint64_t>(job + 0x10);
    const uint32_t count = at<uint32_t>(L + 0x10);
    std::vector<tse::FrameLayout::Entry> game(count);
    read(at<uint64_t>(L), game.data(), 6 * count);

    tse::CacheFile peds(argv[2]);
    const tse::FrameLayout ours = tse::pedFrameLayout(peds);

    int bad = 0;
    auto check = [&](const char* what, uint32_t g, uint32_t o) {
        std::printf("%-12s game %#x ours %#x%s\n", what, g, o, g == o ? "" : "  MISMATCH");
        bad += g != o;
    };
    check("dofs", count, static_cast<uint32_t>(ours.dofs.size()));
    check("signature", at<uint32_t>(L + 0xc), ours.signature);
    check("vectors", at<uint16_t>(L + 0x14), ours.vectors);
    check("quaternions", at<uint16_t>(L + 0x16), ours.quaternions);
    check("floats", at<uint16_t>(L + 0x18), ours.floats);
    check("bytes", at<uint16_t>(L + 0x1a), ours.bytes);
    size_t shown = 0, differ = 0;
    for (size_t i = 0; i < std::max<size_t>(count, ours.dofs.size()); i++) {
        const auto* g = i < count ? &game[i] : nullptr;
        const auto* o = i < ours.dofs.size() ? &ours.dofs[i] : nullptr;
        if (g && o && std::memcmp(g, o, sizeof *g) == 0) continue;
        differ++;
        if (shown++ < 20)
            std::printf("dof %zu: game %s ours %s\n", i,
                        g ? (std::to_string(g->track) + "/" + std::to_string(g->id) + " k" + std::to_string(g->kind) + " @" + std::to_string(g->offset)).c_str() : "-",
                        o ? (std::to_string(o->track) + "/" + std::to_string(o->id) + " k" + std::to_string(o->kind) + " @" + std::to_string(o->offset)).c_str() : "-");
    }
    std::printf("%zu of %zu DOF records differ\n", differ, std::max<size_t>(count, ours.dofs.size()));
    return bad || differ ? 1 : 0;
}
