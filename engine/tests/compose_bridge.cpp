// tse_compose_bridge <compose_job capture> <clips.tsc>: the engine's clip objects in GTA's motion-tree compose job.
// The held job's pages (pre.bin) are mapped at their addresses and tse::compose::runJob runs the job and its command
// block in one thread, once as captured and once with every enabled clip node's clip (+0x40) and track map (+0xd0)
// replaced by the engine's: ClipSet::rageClip of a clips.tsc clip whose animations have the captured ones' header and
// sequence bytes, and a map over the job's frame layout (+4 its signature, +0x18 body bytes, tse::trackMapBody from
// +0x30). A third run also has every Blend and Add subtree rebuilt as engine nodes (tse/motion_tree.h: the header and
// the fields of the node's type, nothing else). Every word the runs leave in the mapped pages must equal the first
// run's, except the replaced links and the command records' pointers to the engine's sequences, maps and nodes.
// Last, each subtree alone (its references out of it a Frame node of the first run's composed frame) composes the
// same frame in the captured job as in tse::mt::Composer, the engine's job objects over the same layout.
#include <sys/mman.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <vector>

#include "recording.h"
#include "tse/anim.h"
#include "tse/compose.h"
#include "tse/frame_layout.h"
#include "tse/gta_image.h"
#include "tse/motion_tree.h"
#include "tse/simd.h"

namespace {

struct Page {  // pre.bin record (held_step.h)
    uint64_t live, unreadable;
    uint8_t data[0x1000];
};
std::vector<Page> g_pages;
std::set<uint64_t> g_mapped;

bool have(uint64_t a, size_t n) {
    for (uint64_t p = a & ~0xfffull; p < a + n; p += 0x1000)
        if (!g_mapped.count(p)) return false;
    return true;
}
template <class T>
T at(uint64_t a) {
    if (!have(a, sizeof(T))) tse::fatal("pre.bin lacks " + std::to_string(a));
    T v;
    std::memcpy(&v, reinterpret_cast<const void*>(a), sizeof v);
    return v;
}
template <class T>
void put(uint64_t a, T v) {
    std::memcpy(reinterpret_cast<void*>(a), &v, sizeof v);
}

void restore() {
    for (const Page& p : g_pages)
        if (!p.unreadable) std::memcpy(reinterpret_cast<void*>(p.live), p.data, 0x1000);
}

// Enabled clip nodes (type 0xf) under `node`: +0xd type, +0xe disabled, children from +0x10 linked by +0x18; type 0x15
// has its one child at +0x50.
void clipNodes(uint64_t node, std::set<uint64_t>& out, std::set<uint64_t>& seen) {
    if (!node || !have(node, 0x20) || !seen.insert(node).second) return;
    if (at<uint8_t>(node + 0xe)) return;
    const uint8_t type = at<uint8_t>(node + 0xd);
    if (type == 0xf) out.insert(node);
    if (type == 0x15) return clipNodes(at<uint64_t>(node + 0x50), out, seen);
    for (uint64_t c = at<uint64_t>(node + 0x10); c; c = at<uint64_t>(c + 0x18)) clipNodes(c, out, seen);
}

std::vector<uint64_t> clipAnims(uint64_t clip) {
    const uint32_t kind = at<uint32_t>(clip + 0x10);
    if (kind == 1) return {at<uint64_t>(clip + 0x50)};
    if (kind != 2) tse::fatal("clip " + std::to_string(clip) + ": kind " + std::to_string(kind));
    std::vector<uint64_t> out;
    for (uint16_t k = 0; k < at<uint16_t>(clip + 0x58); k++) out.push_back(at<uint64_t>(at<uint64_t>(clip + 0x50) + 0x18 * k + 0x10));
    return out;
}

// Whether clips.tsc animation i has the captured one's flags, frames, duration, sequence and track counts and every
// sequence byte the capture holds (the job reads no others).
bool sameAnim(const tse::ClipSet& clips, uint32_t i, uint64_t anim) {
    if (!have(anim + 0x10, 0x50)) tse::fatal("pre.bin lacks the animation at " + std::to_string(anim));
    const uint8_t* r = clips.rage(i);
    if (std::memcmp(r + 0x10, reinterpret_cast<const void*>(anim + 0x10), 0xc) ||
        std::memcmp(r + 0x48, reinterpret_cast<const void*>(anim + 0x48), 2) ||
        std::memcmp(r + 0x58, reinterpret_cast<const void*>(anim + 0x58), 2))
        return false;
    const tse::fmt::ClipAnim& a = clips.anims()[i];
    for (uint32_t s = 0; s < a.seqCount; s++) {
        const uint64_t seq = at<uint64_t>(at<uint64_t>(anim + 0x40) + 8 * s);
        const uint8_t* ours = clips.seqData(a, s);
        for (uint32_t b = 0; b < clips.seqSize(a, s); b++)
            if (have(seq + b, 1) && ours[b] != *reinterpret_cast<const uint8_t*>(seq + b)) return false;
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: tse_compose_bridge <compose_job capture> <clips.tsc>\n");
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    const std::string dir = argv[1];
    FILE* f = std::fopen((dir + "/pre.bin").c_str(), "rb");
    if (!f) tse::fatal("no " + dir + "/pre.bin");
    for (Page p; std::fread(&p, sizeof p, 1, f) == 1;) g_pages.push_back(p);
    std::fclose(f);
    for (const Page& p : g_pages) {
        if (p.unreadable) continue;
        void* m = mmap(reinterpret_cast<void*>(p.live), 0x1000, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        if (m != reinterpret_cast<void*>(p.live)) tse::fatal("cannot map the capture's page " + std::to_string(p.live));
        g_mapped.insert(p.live);
    }
    restore();

    const auto rec = ts::Recording::load(dir);
    const ts::HookDef* hook = rec.hook_by_name("ab_job");
    if (!hook) tse::fatal(dir + ": no ab_job hook");
    const ts::CallRecord* held = nullptr;
    for (const auto& cr : rec.records)
        if (cr.hook == hook->id && cr.phase == 0) held = &cr;
    if (!held) tse::fatal(dir + ": no ab_job call");
    const uint64_t job = ts::Call{hook, held->seq, held->frame, held, nullptr}.pre_regs().rcx;

    tse::simd::setcsr(tse::kGtaMxcsr);
    auto run = [&] {
        tse::compose::runJob(reinterpret_cast<uint8_t*>(job));
        std::vector<Page> out;
        for (const Page& p : g_pages) {
            if (p.unreadable) continue;
            Page o{p.live, 0, {}};
            std::memcpy(o.data, reinterpret_cast<const void*>(p.live), 0x1000);
            out.push_back(o);
        }
        return out;
    };
    // The composed frame of the last run ([[job+8]+0x48]+0x248), its layout's bytes.
    auto composed = [&] {
        const uint64_t frame = at<uint64_t>(at<uint64_t>(at<uint64_t>(job + 8) + 0x48) + 0x248);
        const uint16_t bytes = at<uint16_t>(at<uint64_t>(job + 0x10) + 0x1a);
        return std::vector<uint8_t>(reinterpret_cast<const uint8_t*>(frame), reinterpret_cast<const uint8_t*>(frame) + bytes);
    };
    const std::vector<Page> reference = run();
    struct alignas(16) Buffer {
        uint8_t b[16];
    };
    std::vector<Buffer> pose(at<uint16_t>(at<uint64_t>(job + 0x10) + 0x1a) / 16);
    std::memcpy(pose.data(), composed().data(), 16 * pose.size());
    size_t written = 0;
    for (size_t i = 0, k = 0; i < g_pages.size(); i++)
        if (!g_pages[i].unreadable) {
            for (uint64_t o = 0; o < 0x1000; o += 8)
                written += std::memcmp(g_pages[i].data + o, reference[k].data + o, 8) != 0;
            k++;
        }
    if (!written) tse::fatal("the captured run wrote nothing");
    restore();

    // The job's frame layout (+0x10): +0 DOF records, +0xc signature, u32 +0x10 count, u16 +0x14..+0x1a counts, bytes
    const uint64_t L = at<uint64_t>(job + 0x10);
    tse::FrameLayout layout;
    layout.dofs.resize(at<uint32_t>(L + 0x10));
    std::memcpy(layout.dofs.data(), reinterpret_cast<const void*>(at<uint64_t>(L)), 6 * layout.dofs.size());
    layout.signature = at<uint32_t>(L + 0xc);
    layout.vectors = at<uint16_t>(L + 0x14), layout.quaternions = at<uint16_t>(L + 0x16);
    layout.floats = at<uint16_t>(L + 0x18), layout.bytes = at<uint16_t>(L + 0x1a);

    const tse::ClipSet clips(argv[2]);
    std::set<uint64_t> nodes, seen;
    clipNodes(at<uint64_t>(job + 0x20), nodes, seen);
    std::vector<std::pair<uint64_t, uint64_t>> writes;  // the captured words we replace
    std::set<uint64_t> seqs;                             // the engine's sequences and track map bodies
    std::vector<std::pair<uint64_t, uint64_t>> nodeRanges;  // the engine's nodes
    auto ours = [&](uint64_t p) {
        if (seqs.count(p)) return true;
        for (auto [a, n] : nodeRanges)
            if (p >= a && p < a + n) return true;
        return false;
    };
    std::vector<std::vector<uint8_t>> maps;
    maps.reserve(nodes.size());
    for (uint64_t node : nodes) {
        const uint64_t clip = at<uint64_t>(node + 0x40);
        const std::vector<uint64_t> anims = clipAnims(clip);
        // Clips whose animations agree on every byte the capture holds pose alike; count them, take the first.
        int found = -1, candidates = 0;
        for (uint32_t c = 0; c < clips.clips().size(); c++) {
            const tse::fmt::Clip& cl = clips.clips()[c];
            if (cl.kind != at<uint32_t>(clip + 0x10) || cl.animCount != anims.size() ||
                std::memcmp(clips.rageClip(c) + 0x58, reinterpret_cast<const void*>(clip + 0x58), 0x10))
                continue;
            bool same = true;
            for (size_t k = 0; k < anims.size() && same; k++) same = sameAnim(clips, cl.animStart + k, anims[k]);
            if (!same) continue;
            if (found < 0) found = static_cast<int>(c);
            candidates++;
        }
        if (found < 0) {
            std::printf("clip node %#lx: no clip in %s has its animations  MISMATCH\n", (unsigned long)node, argv[2]);
            return 1;
        }
        const tse::fmt::Clip& cl = clips.clips()[found];
        std::printf("clip node %#lx: %s/%s kind %u, %zu animations (%d candidates)\n", (unsigned long)node,
                    clips.file().str(cl.dict), clips.name(found), cl.kind, anims.size(), candidates);

        std::vector<std::vector<tse::FrameDof>> dofs;
        for (uint32_t k = 0; k < cl.animCount; k++) {
            dofs.push_back(clips.animDofs(cl.animStart + k));
            for (uint32_t s = 0; s < clips.anims()[cl.animStart + k].seqCount; s++)
                seqs.insert(reinterpret_cast<uint64_t>(clips.seqData(clips.anims()[cl.animStart + k], s)));
        }
        const std::vector<uint16_t> body = tse::trackMapBody(layout, dofs);
        std::vector<uint8_t>& map = maps.emplace_back(0x30 + 2 * body.size() + 0x10);
        uint8_t* m = reinterpret_cast<uint8_t*>((reinterpret_cast<uint64_t>(map.data()) + 0xf) & ~0xfull);
        const uint32_t bytes = static_cast<uint32_t>(2 * body.size());
        std::memcpy(m + 4, &layout.signature, 4), std::memcpy(m + 0x18, &bytes, 4);
        std::memcpy(m + 0x30, body.data(), bytes);
        seqs.insert(reinterpret_cast<uint64_t>(m + 0x30));
        writes.push_back({node + 0x40, reinterpret_cast<uint64_t>(clips.rageClip(found))});
        writes.push_back({node + 0xd0, reinterpret_cast<uint64_t>(m)});
    }
    auto apply = [&] {
        for (auto [a, v] : writes) put(a, v);
    };
    auto compare = [&](const std::vector<Page>& engine, size_t& words, size_t& pointers) {
        std::set<uint64_t> replaced;
        for (auto [a, v] : writes) replaced.insert(a);
        size_t differ = 0;
        words = pointers = 0;
        for (size_t i = 0; i < reference.size(); i++)
            for (uint64_t o = 0; o < 0x1000; o += 8) {
                const uint64_t a = reference[i].live + o;
                uint64_t r, e;
                std::memcpy(&r, reference[i].data + o, 8), std::memcpy(&e, engine[i].data + o, 8);
                if (replaced.count(a)) continue;
                if (r != e && ours(e)) {
                    pointers++;
                    continue;
                }
                words++;
                if (r != e && differ++ < 20)
                    std::printf("  %#lx: captured %016lx, engine's %016lx\n", (unsigned long)a, (unsigned long)r,
                                (unsigned long)e);
            }
        return differ;
    };
    apply();
    size_t words, pointers;
    const size_t differClips = compare(run(), words, pointers);
    std::printf("%zu clip nodes on the engine's clips and track maps: %zu of %zu words differ (the job writes %zu; %zu "
                "record pointers to the engine's sequences and maps)\n", nodes.size(), differClips, words, written,
                pointers);

    // Every Blend and Add subtree as engine nodes (tse/motion_tree.h) with only the header and the fields its type
    // reads; the captured links into them retargeted.
    restore();
    apply();
    std::vector<uint64_t> roots, order;  // order: every node of the subtrees, parents first
    std::set<uint64_t> walked;           // the captured nodes outside them
    auto collect = [&](auto& self, uint64_t n) -> void {
        order.push_back(n);
        for (uint64_t c = at<uint64_t>(n + 0x10); c; c = at<uint64_t>(c + 0x18)) self(self, c);
    };
    auto findRoots = [&](auto& self, uint64_t n) -> void {
        if (!n || walked.count(n) || std::find(order.begin(), order.end(), n) != order.end()) return;
        const uint8_t type = at<uint8_t>(n + 0xd);
        if (type == tse::mt::kBlend || type == tse::mt::kAdd) {
            roots.push_back(n);
            return collect(collect, n);
        }
        walked.insert(n);
        if (type == tse::mt::kReference) return self(self, at<uint64_t>(n + 0x50));
        for (uint64_t c = at<uint64_t>(n + 0x10); c; c = at<uint64_t>(c + 0x18)) self(self, c);
    };
    findRoots(findRoots, at<uint64_t>(job + 0x20));
    std::vector<tse::mt::Node> built(order.size());
    std::map<uint64_t, uint64_t> copyOf;
    for (size_t i = 0; i < order.size(); i++) copyOf[order[i]] = reinterpret_cast<uint64_t>(&built[i]);
    auto mapped = [&](uint64_t p) { return copyOf.count(p) ? copyOf[p] : p; };
    for (size_t i = 0; i < order.size(); i++) {
        const uint64_t n = order[i];
        tse::mt::Node& e = built[i];
        const uint8_t type = at<uint8_t>(n + 0xd);
        const bool disabled = at<uint8_t>(n + 0xe), silent = at<uint8_t>(n + 0xf);
        tse::mt::header(e, type, at<uint8_t>(n + 0xa), disabled, silent);
        tse::mt::put(e, 0x10, mapped(at<uint64_t>(n + 0x10)));
        tse::mt::put(e, 0x18, mapped(at<uint64_t>(n + 0x18)));
        if (type == tse::mt::kBlend || type == tse::mt::kAdd) {
            tse::mt::blend(e, type, at<float>(n + 0x60), at<uint8_t>(n + 0x71), reinterpret_cast<const void*>(at<uint64_t>(n + 0x40)));
            tse::mt::put(e, 0x48, at<float>(n + 0x48));
        } else if (type == tse::mt::kClip) {
            tse::mt::clip(e, reinterpret_cast<const uint8_t*>(at<uint64_t>(n + 0x40)), reinterpret_cast<const uint8_t*>(at<uint64_t>(n + 0xd0)),
                          at<float>(n + 0x6c), at<float>(n + 0x78), at<uint32_t>(n + 0xd8));
        } else if (type == tse::mt::kReference) {
            tse::mt::reference(e, reinterpret_cast<const void*>(mapped(at<uint64_t>(n + 0x50))));
        } else if (type == tse::mt::kFilter) {
            tse::mt::put(e, 0x40, at<uint64_t>(n + 0x40)), tse::mt::put(e, 0x48, at<float>(n + 0x48));
        } else if (!(type >= 0x1e && type <= 0x20) && !(disabled && silent)) {
            tse::fatal("node " + std::to_string(n) + " of type " + std::to_string(type) + " inside a Blend or Add subtree");
        }
    }
    for (uint64_t n : walked) {
        if (copyOf.count(n)) continue;
        std::vector<uint32_t> links{0x10, 0x18};
        if (at<uint8_t>(n + 0xd) == tse::mt::kReference) links.push_back(0x50);
        for (uint32_t f : links)
            if (const uint64_t p = at<uint64_t>(n + f); p != mapped(p)) writes.push_back({n + f, mapped(p)}), put(n + f, mapped(p));
    }
    for (const tse::mt::Node& e : built) nodeRanges.push_back({reinterpret_cast<uint64_t>(&e), sizeof e});
    const size_t differNodes = compare(run(), words, pointers);
    std::printf("%zu Blend/Add subtrees, %zu nodes, built by the engine: %zu of %zu words differ (%zu record pointers "
                "to the engine's objects)\n", roots.size(), order.size(), differNodes, words, pointers);

    // Each subtree alone, its references out of it replaced by a Frame node of the captured composed frame, run by
    // the captured job and by tse::mt::Composer (the engine's job objects over the same layout): equal frames.
    tse::mt::Composer composer(layout);
    const tse::mt::Composer::FrameObject base = composer.frameObject(pose.data()->b);
    size_t differFrames = 0;
    for (uint64_t r : roots) {
        std::vector<tse::mt::Node> tree(built);
        const uint64_t from = reinterpret_cast<uint64_t>(built.data()), to = reinterpret_cast<uint64_t>(tree.data());
        auto inside = [&](uint64_t p) { return p >= from && p < from + built.size() * sizeof(tse::mt::Node); };
        for (tse::mt::Node& e : tree) {
            for (uint32_t f : {0x10u, 0x18u, 0x50u}) {
                uint64_t p;
                std::memcpy(&p, e.b + f, 8);
                if (inside(p)) tse::mt::put(e, f, p - from + to);
            }
            uint64_t target;
            std::memcpy(&target, e.b + 0x50, 8);
            if (e.b[0xd] == tse::mt::kReference && !inside(target - to + from)) {
                tse::mt::header(e, tse::mt::kFrame, e.b[0xa]);
                tse::mt::frame(e, &base);
            }
        }
        tse::mt::Node& root = tree[std::find(order.begin(), order.end(), r) - order.begin()];
        tse::mt::put(root, 0x18, uint64_t{0});
        restore();
        apply();
        put(job + 0x20, reinterpret_cast<uint64_t>(&root));
        run();
        const std::vector<uint8_t> captured = composed();
        const uint8_t* ours = composer.run(root);
        size_t differ = 0;
        for (size_t b = 0; b < captured.size(); b += 4)
            if (std::memcmp(captured.data() + b, ours + b, 4)) {
                uint32_t c, o;
                std::memcpy(&c, captured.data() + b, 4), std::memcpy(&o, ours + b, 4);
                if (differ++ < 12) std::printf("  frame +%#zx: captured job %08x, engine's %08x\n", b, c, o);
            }
        std::printf("subtree %#lx alone: the engine's job objects compose %zu of %zu frame words differently\n",
                    (unsigned long)r, differ, captured.size() / 4);
        differFrames += differ;
    }
    return differClips || differNodes || differFrames ? 1 : 0;
}
