// Replay of the translated wind update 0x12d1690 (tse::wind::windUpdate, built with TSE_LIFT_REPLAY) on GTA recordings
// made with gta-re/hook/specs/wind.spec. For every sampled wind_update call the translation runs on the recorded memory
// at its GTA addresses (the call's pre dumps over the session's snap.bin) and the recorded TLS block; the game must
// have called it as windUpdate does, with the weather's +0x1b60 and its wind speed. The water depth and river flow host
// calls take the next recorded call of the same thread inside that update, check the position and answer with the
// recorded result. After the update the post dumps (weather, field, group entries, generator, noise, grid) must equal
// the translation's memory.
//   tse_wind_replay <recording dir> [--calls N] [--missing <file>]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../../tests/common/recording.h"
#include "lift_replay.h"
#include "tse/gta_image.h"
#include "tse/simd.h"
#include "tse/weather.h"
#include "tse/wind.h"
#include "../src/core/lifted/teb.h"

uint64_t liftMap(uint64_t a, size_t n);

namespace tse::wind {
extern uint64_t liftImageBase;
}  // namespace tse::wind

namespace {

constexpr uint64_t kWeather = 0x4710ad8, kWindField = 0x1b60;
// wind.spec's group entry dumps: offset of the group's capacity (u16) in the field, dump label, entry stride
constexpr struct {
    uint32_t capacity;
    const char* label;
    uint32_t stride;
} kGroupDumps[] = {{0x2a, "group08", 0x60}, {0x52, "group30", 0x60}, {0x7a, "group58", 0x50},
                   {0xa2, "group80", 0x60}, {0xca, "groupa8", 0x60}, {0x11a, "groupd0", 0x60}};

struct Mismatch {};  // thrown out of the translation when its host calls leave the recording

struct SubCall {
    std::string hook;
    const ts::CallRecord* pre;
    const ts::CallRecord* post;
};

const ts::Regs& regs(const ts::CallRecord* r) {
    for (const ts::Dump& d : r->dumps)
        if (d.kind == 1) return *reinterpret_cast<const ts::Regs*>(d.data.data());
    std::fprintf(stderr, "wind replay: record without regs\n");
    std::abort();
}

const ts::Dump& dump(const ts::Recording& rec, const ts::CallRecord* r, const std::string& label) {
    const ts::HookDef& h = rec.hooks.at(r->hook);
    for (const ts::DumpDef& d : h.dumps)
        if (d.label == label && d.phase == r->phase)
            for (const ts::Dump& x : r->dumps)
                if (x.id == d.id) return x;
    std::fprintf(stderr, "wind replay: %s has no %s dump %s\n", h.name.c_str(), r->phase ? "post" : "pre", label.c_str());
    std::abort();
}

uint8_t* mem(uint64_t a, size_t n) { return reinterpret_cast<uint8_t*>(::liftMap(a, n)); }

struct ReplayHost : tse::wind::WindHost {
    const ts::Recording* rec = nullptr;
    std::vector<SubCall> calls;
    size_t next = 0;
    uint64_t checked = 0;
    std::string failure;

    [[noreturn]] void fail(const std::string& what) {
        failure = what;
        throw Mismatch{};
    }
    const SubCall& take(const char* hook) {
        if (next == calls.size()) fail(std::string("translation calls ") + hook + " after the recorded calls");
        const SubCall& c = calls[next++];
        if (c.hook != hook) fail("translation calls " + std::string(hook) + ", the game called " + c.hook);
        return c;
    }
    void expectPosition(uint64_t position, const SubCall& c) {
        checked++;
        if (std::memcmp(mem(position, 12), dump(*rec, c.pre, "pos").data.data(), 12)) fail(c.hook + " position differs");
    }
    void writeOut(uint64_t to, const SubCall& c, const char* label) {
        const ts::Dump& d = dump(*rec, c.post, label);
        std::memcpy(mem(to, d.data.size()), d.data.data(), d.data.size());
    }

    uint64_t alloc(uint64_t, uint64_t) override { fail("the wind update allocated"); }
    uint32_t waterDepth(uint64_t position, uint64_t depth) override {
        const SubCall& c = take("wind_water_depth");
        expectPosition(position, c);
        writeOut(depth, c, "depth");
        return uint32_t(regs(c.post).rax);
    }
    void riverFlow(uint64_t position, uint64_t flow) override {
        const SubCall& c = take("wind_river_flow");
        expectPosition(position, c);
        writeOut(flow, c, "flow");
    }
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: tse_wind_replay <recording dir> [--calls N] [--missing <file>]\n");
        return 2;
    }
    std::string dir = argv[1], missingPath;
    size_t maxCalls = ~size_t(0);
    for (int i = 2; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--calls")) maxCalls = std::strtoull(argv[i + 1], nullptr, 0);
        else if (!std::strcmp(argv[i], "--missing")) missingPath = argv[i + 1];
    }
    tse::simd::setcsr(tse::kGtaMxcsr);
    ts::Recording rec = ts::Recording::load(dir);
    const ts::HookDef* update = rec.hook_by_name("wind_update");
    if (!update) {
        std::fprintf(stderr, "wind replay: %s has no wind_update\n", dir.c_str());
        return 2;
    }
    tse::replay::setImage(rec.image_base);
    tse::wind::liftImageBase = rec.image_base;
    const tse::replay::Snapshot snap = tse::replay::loadSnapshot(dir + "/snap.bin");

    std::map<std::pair<uint32_t, uint64_t>, const ts::CallRecord*> posts;
    for (const ts::CallRecord& r : rec.records)
        if (r.phase == 1) posts[{r.hook, r.seq}] = &r;

    static tse::ambient::Weather weather;
    ReplayHost host;
    host.rec = &rec;
    tse::wind::gWindHost = &host;
    const uint64_t weatherAddr = rec.image_base + kWeather;
    uint64_t updates = 0, failed = 0, checks = 0, hostCalls = 0, withPlayer = 0;
    std::map<std::string, uint64_t> diffs;
    std::set<uint64_t> missingPages;
    for (size_t i = 0; i < rec.records.size() && updates < maxCalls; i++) {
        const ts::CallRecord& pre = rec.records[i];
        if (pre.hook != update->id || pre.phase != 0) continue;
        auto pit = posts.find({pre.hook, pre.seq});
        if (pit == posts.end()) continue;
        const ts::CallRecord* post = pit->second;
        host.calls.clear(), host.next = 0, host.failure.clear();
        for (size_t j = i + 1; &rec.records[j] != post; j++) {
            const ts::CallRecord& r = rec.records[j];
            if (r.phase != 0 || r.tid != pre.tid) continue;
            auto q = posts.find({r.hook, r.seq});
            host.calls.push_back({rec.hooks.at(r.hook).name, &r, q == posts.end() ? nullptr : q->second});
        }

        const ts::Regs& r = regs(&pre);
        const ts::Dump& w = dump(rec, &pre, "weather");
        std::memcpy(&weather, w.data.data(), sizeof weather);
        uint32_t speed;
        std::memcpy(&speed, &weather.windSpeed, 4);
        if (r.rcx != weatherAddr + kWindField || r.xmm_u(1) != speed) {
            std::fprintf(stderr, "wind replay: wind_update seq %llu called with rcx %#llx xmm1 %08x, not weather +0x1b60 "
                         "and its wind speed %08x\n", (unsigned long long)pre.seq, (unsigned long long)r.rcx,
                         r.xmm_u(1), speed);
            return 2;
        }
        const ts::Dump& tls = dump(rec, &pre, "tls");
        if (!tls.ok) {
            std::fprintf(stderr, "wind replay: wind_update seq %llu has no TLS block\n", (unsigned long long)pre.seq);
            return 2;
        }
        std::memcpy(gTlsBlock, tls.data.data(), tls.data.size());
        withPlayer += dump(rec, &pre, "ped").ok;
        const ts::Dump& field = dump(rec, &pre, "field");
        for (auto& g : kGroupDumps) {
            const ts::Dump& entries = dump(rec, &pre, g.label);
            uint16_t capacity;
            std::memcpy(&capacity, field.data.data() + g.capacity, 2);
            if (!entries.ok || capacity * g.stride > entries.data.size()) {
                std::fprintf(stderr, "wind replay: wind_update seq %llu: %s holds %u entries, wind.spec dumps %zu bytes\n",
                             (unsigned long long)pre.seq, g.label, capacity, entries.data.size());
                return 2;
            }
        }

        tse::replay::clearMemory();
        std::vector<tse::replay::Bytes> parts = snap.pages;
        for (const ts::Dump& d : pre.dumps)
            if (d.ok && d.kind == 0) parts.push_back({d.addr, d.data});
        tse::replay::addJoined(parts);
        liftHostRange(&weather, sizeof weather);
        updates++;
        bool ok = true;
        try {
            tse::wind::windUpdate(weather);
            if (host.next != host.calls.size()) {
                host.failure = "the game made " + std::to_string(host.calls.size() - host.next) +
                               " more host calls, next " + host.calls[host.next].hook;
                ok = false;
            }
        } catch (const Mismatch&) {
            ok = false;
        }
        std::memcpy(mem(weatherAddr, sizeof weather), &weather, sizeof weather);
        hostCalls += host.next;
        checks += host.checked, host.checked = 0;

        for (const ts::DumpDef& d : update->dumps) {
            if (d.phase != 1 || d.kind != 0) continue;
            const ts::Dump& x = dump(rec, post, d.label);
            if (!x.ok) continue;
            checks++;
            const uint8_t* got = tse::replay::region(x.addr, x.data.size());
            size_t k = 0;
            if (got)
                while (k < x.data.size() && got[k] == x.data[k]) k++;
            if (got && k == x.data.size()) continue;
            diffs[d.label]++;
            if (ok) {
                char b[160];
                if (got)
                    std::snprintf(b, sizeof b, "post %s +%#zx (%#llx): translation %02x, game %02x", d.label.c_str(), k,
                                  (unsigned long long)(x.addr + k), got[k], x.data[k]);
                else
                    std::snprintf(b, sizeof b, "post %s at %#llx not in the replay memory", d.label.c_str(),
                                  (unsigned long long)x.addr);
                host.failure = b;
            }
            ok = false;
        }
        for (auto& [a, n] : tse::replay::misses()) missingPages.insert(a & ~0xfffull);
        if (!ok && failed++ < 20)
            std::printf("MISMATCH wind_update seq %llu frame %llu (%zu/%zu host calls): %s\n", (unsigned long long)pre.seq,
                        (unsigned long long)pre.frame, host.next, host.calls.size(), host.failure.c_str());
    }
    for (auto& [label, n] : diffs) std::printf("  post %s differs in %llu updates\n", label.c_str(), (unsigned long long)n);
    if (!missingPath.empty()) {
        std::ofstream f(missingPath);
        for (uint64_t p : missingPages) f << std::hex << p << "\n";
    }
    std::printf("wind replay %s: %llu updates (%llu with the player), %llu host calls, %llu checks, %zu missing pages; "
                "%llu mismatches\n",
                dir.c_str(), (unsigned long long)updates, (unsigned long long)withPlayer, (unsigned long long)hostCalls,
                (unsigned long long)checks, missingPages.size(), (unsigned long long)failed);
    return failed != 0;
}
