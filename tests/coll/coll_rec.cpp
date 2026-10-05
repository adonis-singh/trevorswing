// Recorded check of the collision query records (port/include/msm2/coll.h) the standalone's query service writes
// (engine/src/msm2/world_queries.cpp): on every test set session, every recorded call of the exe's query API checks
// the layout the service relies on.
// - Issue (Coll_IssueRay 0x2c006d0, Coll_IssueSweep 0x2c00900, capsule 0x2c007d0, overlap 0x2c00680) with a post
//   handle: slot < 0x1000 and generation != 0 (0x2bf2700); the generation of the frame's handles is the frame's.
// - Requests (pre req, wallcorner.spec): hit limit +4 in 1..0x40, flags +0x14 bit 0 clear.
// - Results (Coll_GetResult 0x2beea10 / Peek 0x2beea90 with the list and its hits, wallcorner.spec): the stored
//   count +8 equals the hit count +0xa, which is at least 1 and at most the issuing request's hit limit; each hit
//   with part -1 has a zero local position and a nonzero body has a generation byte (how often material +0x3a
//   equals +0x3c is reported).
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <map>
#include <set>
#include <string>

#include "msm2/coll.h"
#include "recording.h"

namespace {

namespace coll = msm2::coll;

const std::set<uint64_t> kIssue = {0x2c006d0, 0x2c00900, 0x2c007d0, 0x2c00680};
const std::set<uint64_t> kGet = {0x2beea10, 0x2beea90};

// The session's hooks on these functions (its spec.spec: "hook <name> <rva>").
std::set<std::string> hooksOn(const std::string& dir) {
    std::set<std::string> names;
    std::ifstream in(dir + "/spec.spec");
    for (std::string line; std::getline(in, line);) {
        std::istringstream w(line);
        std::string word, name, rva;
        if (w >> word >> name >> rva && word == "hook") {
            const uint64_t r = std::stoull(rva, nullptr, 16);
            if (kIssue.count(r) || kGet.count(r)) names.insert(name);
        }
    }
    return names;
}

bool has(const ts::Call& c, int phase, const char* label) {
    for (auto& d : c.hook->dumps)
        if (d.phase == phase && d.label == label) return true;
    return false;
}

// A dump that may be unreadable (a null result).
const ts::Dump* dump(const ts::Call& c, const ts::CallRecord* r, int phase, const char* label) {
    for (auto& def : c.hook->dumps)
        if (def.phase == phase && def.label == label)
            for (auto& d : r->dumps)
                if (d.id == def.id) return d.ok ? &d : nullptr;
    return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s <recordings dir> <testset file>\n", argv[0]);
        return 2;
    }
    ts::Checker k{"coll_rec"};
    uint64_t handles = 0, requests = 0, results = 0, hits = 0, sameGen = 0, pairs = 0, frames = 0, materials = 0;
    for (const std::string& dir : ts::testset(argv[1], argv[2])) {
        const std::set<std::string> keep = hooksOn(dir);
        if (keep.empty()) continue;
        ts::Recording rec = ts::Recording::load(dir, keep);
        std::map<uint32_t, uint16_t> limit;      // handle -> its request's hit limit
        std::map<uint64_t, uint16_t> frameGen;   // recording frame -> generation of its first handle
        for (auto& [id, h] : rec.hooks) {
            if (!kIssue.count(h.rva)) continue;
            for (const ts::Call& c : rec.calls(h.name)) {
                if (!has(c, 1, "h")) break;
                const uint32_t handle = ts::at<uint32_t>(c.post_dump("h"), 0);
                ++handles;
                if (handle == 0xffff) continue;
                k.eq_u32((handle & 0xffff) < 0x1000, 1, "handle slot < 0x1000", c.frame);
                k.eq_u32((handle >> 16) != 0, 1, "handle generation != 0", c.frame);
                auto [it, fresh] = frameGen.emplace(c.frame, uint16_t(handle >> 16));
                if (!fresh) {
                    ++pairs;
                    sameGen += k.eq_u32(handle >> 16, it->second, "same-frame handles share the generation", c.frame);
                }
                if (has(c, 0, "req")) {
                    const auto q = c.pre_dump("req");
                    const uint16_t n = ts::at<uint16_t>(q, offsetof(coll::Request, maxHits));
                    k.eq_u32(n >= 1 && n <= 0x40, 1, "request hit limit in 1..0x40", c.frame);
                    k.eq_u32(ts::at<uint8_t>(q, offsetof(coll::Request, flags)) & 1, 0, "request flags bit 0", c.frame);
                    limit[handle] = n;
                    ++requests;
                }
            }
        }
        frames += frameGen.size();
        for (auto& [id, h] : rec.hooks) {
            if (!kGet.count(h.rva)) continue;
            for (const ts::Call& c : rec.calls(h.name)) {
                if (!has(c, 1, "list") || !has(c, 1, "hits")) break;
                const ts::Dump* l = dump(c, c.post, 1, "list");
                const ts::Dump* hs = dump(c, c.post, 1, "hits");
                if (!l || !hs) continue;
                ++results;
                const uint16_t stored = ts::at<uint16_t>(l->data, offsetof(coll::HitList, stored));
                const uint16_t count = ts::at<uint16_t>(l->data, offsetof(coll::HitList, count));
                k.eq_u32(stored, count, "result stored count = hit count", c.frame);
                k.eq_u32(count >= 1, 1, "a returned result has hits", c.frame);
                const uint32_t handle = ts::at<uint32_t>(c.pre_dump("h"), 0);
                if (auto it = limit.find(handle); it != limit.end())
                    k.eq_u32(count <= it->second, 1, "hit count <= request hit limit", c.frame);
                for (int i = 0; i < count && (i + 1) * int(sizeof(coll::Hit)) <= int(hs->data.size()); i++, hits++) {
                    coll::Hit hit;
                    std::memcpy(&hit, hs->data.data() + i * sizeof(coll::Hit), sizeof hit);
                    if (hit.part == -1) {
                        const coll::Hit zero{};
                        k.eq_u32(std::memcmp(&hit.local, &zero.local, sizeof hit.local) == 0, 1,
                                 "part -1: local position 0", c.frame);
                    }
                    materials += uint16_t(hit.material) == hit.material2;
                    k.eq_u32(hit.body == 0 || (hit.body >> 24) != 0, 1, "body has a generation byte", c.frame);
                }
            }
        }
    }
    std::printf("%llu handles (%llu frames; %llu of %llu same-frame pairs share the generation), %llu requests, "
                "%llu results, %llu hits (%llu with material +0x3a = +0x3c)\n",
                (unsigned long long)handles, (unsigned long long)frames, (unsigned long long)sameGen,
                (unsigned long long)pairs,
                (unsigned long long)requests, (unsigned long long)results, (unsigned long long)hits,
                (unsigned long long)materials);
    return k.report();
}
