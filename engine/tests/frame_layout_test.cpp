// tse_frame_layout <compose_job capture> <peds.tsc> <clips.tsc>: the player's frame layout GTA built (the held compose
// job's +0x10, read from the capture's pre.bin) against tse::pedFrameLayout over peds.tsc: every DOF record, the counts,
// frame bytes and signature. Then every clip node's track map (+0xd0) against tse::trackMapBody over the same clip in
// clips.tsc, found by name and the animations' track signatures (crAnimation +0x1c).
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <vector>

#include "recording.h"
#include "tse/anim.h"
#include "tse/cache.h"
#include "tse/ped.h"

namespace {

struct Page {  // pre.bin record (held_step.h)
    uint64_t live, unreadable;
    uint8_t data[0x1000];
};
std::vector<Page> g_pages;
std::map<uint64_t, const Page*> g_byAddr;

bool have(uint64_t a, size_t n) {
    for (uint64_t p = a & ~0xfffull; p < a + n; p += 0x1000) {
        auto it = g_byAddr.find(p);
        if (it == g_byAddr.end() || it->second->unreadable) return false;
    }
    return true;
}
void read(uint64_t a, void* to, size_t n) {
    if (!have(a, n)) tse::fatal("pre.bin lacks " + std::to_string(a));
    for (size_t i = 0; i < n; i++) static_cast<uint8_t*>(to)[i] = g_byAddr[(a + i) & ~0xfffull]->data[(a + i) & 0xfff];
}
template <class T>
T at(uint64_t a) {
    T v;
    read(a, &v, sizeof v);
    return v;
}

// Enabled clip nodes (type 0xf) of the crmt tree under `node`: +0xd type, +0xe disabled, children from +0x10 linked by
// +0x18; type 0x15 has its one child at +0x50.
void clipNodes(uint64_t node, std::set<uint64_t>& out, std::set<uint64_t>& seen) {
    if (!node || !have(node, 0x20) || !seen.insert(node).second) return;  // !have: nodes the capture did not reach
    if (at<uint8_t>(node + 0xe)) return;
    const uint8_t type = at<uint8_t>(node + 0xd);
    if (type == 0xf) out.insert(node);
    if (type == 0x15) return clipNodes(at<uint64_t>(node + 0x50), out, seen);
    for (uint64_t c = at<uint64_t>(node + 0x10); c; c = at<uint64_t>(c + 0x18)) clipNodes(c, out, seen);
}

std::string clipName(uint64_t clip) {  // +0x18 "pack:/<name>.clip"; "" when the capture lacks it
    std::string s;
    for (uint64_t p = at<uint64_t>(clip + 0x18);; p++) {
        if (!have(p, 1)) return "";
        if (const char ch = at<char>(p)) s += ch;
        else break;
    }
    s = s.substr(s.rfind('/') + 1);
    return s.substr(0, s.size() - 5);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: tse_frame_layout <compose_job capture> <peds.tsc> <clips.tsc>\n");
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
    bad += differ != 0;

    // Clip objects (kind 2): +0x50 entries of 0x18 bytes with the crAnimation at +0x10, +0x58 u16 count.
    const tse::ClipSet clips(argv[3]);
    std::set<uint64_t> nodes, seen;
    clipNodes(at<uint64_t>(job + 0x20), nodes, seen);
    std::printf("job %#lx: %zu enabled clip nodes\n", job, nodes.size());
    seen.clear();
    int maps = 0;
    for (uint64_t node : nodes) {
        const uint64_t clip = at<uint64_t>(node + 0x40), map = at<uint64_t>(node + 0xd0);
        if (!clip || !map || !seen.insert(map).second) continue;
        const uint32_t kind = at<uint32_t>(clip + 0x10);
        std::string name = clipName(clip);
        std::vector<uint64_t> anims;
        if (kind == 1) {
            anims.push_back(at<uint64_t>(clip + 0x50));
        } else if (kind == 2) {
            const uint64_t entries = at<uint64_t>(clip + 0x50);
            for (uint16_t k = 0; k < at<uint16_t>(clip + 0x58); k++) anims.push_back(at<uint64_t>(entries + 0x18 * k + 0x10));
        } else {
            std::printf("map %#lx %s: clip kind %u  MISMATCH\n", map, name.c_str(), kind);
            bad++;
            continue;
        }
        const uint16_t n = static_cast<uint16_t>(anims.size());

        // The map depends only on the animations' tracks: any clip with the same track signatures and counts will do.
        int found = -1;
        bool named = false;
        for (uint32_t c = 0; c < clips.clips().size() && found < 0; c++) {
            const tse::fmt::Clip& cl = clips.clips()[c];
            named |= clips.name(c) == name;
            if (cl.animCount != n) continue;
            bool same = true;
            for (uint16_t k = 0; k < n; k++) {
                uint32_t sig;
                uint16_t tracks;
                std::memcpy(&sig, clips.rage(cl.animStart + k) + 0x1c, 4);
                std::memcpy(&tracks, clips.rage(cl.animStart + k) + 0x58, 2);
                same &= sig == at<uint32_t>(anims[k] + 0x1c) && tracks == at<uint16_t>(anims[k] + 0x58);
            }
            if (same) found = static_cast<int>(c);
        }
        if (found < 0) {
            std::printf("map %#lx %s: no clip in clips.tsc with these animation signatures%s\n", map,
                        name.empty() ? "(name not captured)" : name.c_str(), named ? "  MISMATCH" : "");
            bad += named;
            continue;
        }
        const tse::fmt::Clip& cl = clips.clips()[found];
        if (name.empty()) name = std::string("(") + clips.name(found) + ")";
        std::vector<std::vector<tse::FrameDof>> dofs;
        size_t used = 0;
        for (uint16_t k = 0; k < n; k++) {
            dofs.push_back(clips.animDofs(cl.animStart + k));
            used += dofs.back().size() + 1;
        }
        const std::vector<uint16_t> body = tse::trackMapBody(ours, dofs);
        std::vector<uint16_t> gameBody(at<uint32_t>(map + 0x18) / 2);
        read(map + 0x30, gameBody.data(), 2 * gameBody.size());
        size_t wrong = 0;
        for (size_t i = 0; i < used; i++) wrong += i >= gameBody.size() || gameBody[i] != body[i];
        const bool ok = at<uint32_t>(map + 4) == ours.signature && gameBody.size() == body.size() && !wrong;
        std::printf("map %#lx %-24s %u anims, %zu entries (%zu used), %zu differ%s\n", map, name.c_str(), n, body.size(),
                    used, wrong, ok ? "" : "  MISMATCH");
        bad += !ok;
        maps++;
    }
    std::printf("%d track maps checked\n", maps);
    return bad ? 1 : 0;
}
