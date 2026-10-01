// Replay of the translated timer update 0x158d20 (tse::timer::timerUpdate, built with TSE_LIFT_REPLAY) on GTA
// recordings made with gta-re/hook/specs/timer.spec. For every recorded timer_update call the translation runs on the
// call's pre dumps at their GTA addresses; its two counter reads take the update's recorded timer_counter returns
// (same thread, in order). After the update the post dumps must equal the translation's memory.
//   tse_timer_replay <recording dir>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../tests/common/recording.h"
#include "lift_replay.h"
#include "tse/gta_timer.h"

namespace tse::timer {
extern uint64_t liftImageBase;
}  // namespace tse::timer

namespace {

struct Mismatch {};

const ts::Dump& dump(const ts::Recording& rec, const ts::CallRecord* r, const std::string& label) {
    const ts::HookDef& h = rec.hooks.at(r->hook);
    for (const ts::DumpDef& d : h.dumps)
        if (d.label == label && d.phase == r->phase)
            for (const ts::Dump& x : r->dumps)
                if (x.id == d.id) return x;
    std::fprintf(stderr, "timer replay: %s has no %s dump %s\n", h.name.c_str(), r->phase ? "post" : "pre", label.c_str());
    std::exit(2);
}

struct ReplayHost : tse::timer::TimerHost {
    std::vector<uint64_t> counters;
    size_t next = 0;
    uint64_t counter() override {
        if (next == counters.size()) throw Mismatch{};
        return counters[next++];
    }
};

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: tse_timer_replay <recording dir>\n");
        return 2;
    }
    const std::string dir = argv[1];
    ts::Recording rec = ts::Recording::load(dir);
    const ts::HookDef* update = rec.hook_by_name("timer_update");
    const ts::HookDef* counter = rec.hook_by_name("timer_counter");
    if (!update || !counter) {
        std::fprintf(stderr, "timer replay: %s has no timer_update and timer_counter\n", dir.c_str());
        return 2;
    }
    tse::replay::setImage(rec.image_base);
    tse::timer::liftImageBase = rec.image_base;

    std::map<std::pair<uint32_t, uint64_t>, const ts::CallRecord*> posts;
    for (const ts::CallRecord& r : rec.records)
        if (r.phase == 1) posts[{r.hook, r.seq}] = &r;

    ReplayHost host;
    uint64_t updates = 0, failed = 0, checks = 0;
    std::map<std::string, uint64_t> diffs;
    for (size_t i = 0; i < rec.records.size(); i++) {
        const ts::CallRecord& pre = rec.records[i];
        if (pre.hook != update->id || pre.phase != 0) continue;
        auto pit = posts.find({pre.hook, pre.seq});
        if (pit == posts.end()) continue;
        const ts::CallRecord* post = pit->second;
        host.counters.clear(), host.next = 0;
        for (size_t j = i + 1; &rec.records[j] != post; j++) {
            const ts::CallRecord& r = rec.records[j];
            if (r.hook == counter->id && r.phase == 1 && r.tid == pre.tid)
                host.counters.push_back(reinterpret_cast<const ts::Regs*>(dump(rec, &r, "regs").data.data())->rax);
        }

        tse::replay::clearMemory();
        std::vector<tse::replay::Bytes> parts;
        for (const ts::Dump& d : pre.dumps)
            if (d.ok && d.kind == 0) parts.push_back({d.addr, d.data});
        tse::replay::addJoined(parts);
        updates++;
        std::string failure;
        try {
            tse::timer::timerUpdate(host);
            if (host.next != host.counters.size())
                failure = "the game read the counter " + std::to_string(host.counters.size()) + " times, the translation " +
                          std::to_string(host.next);
        } catch (const Mismatch&) {
            failure = "the translation read the counter more than the game's " + std::to_string(host.counters.size());
        }
        if (failure.empty() && !tse::replay::misses().empty()) {
            char b[96];
            std::snprintf(b, sizeof b, "reads %#llx, outside timer.spec's dumps",
                          (unsigned long long)tse::replay::misses().begin()->first);
            failure = b;
        }
        for (const ts::DumpDef& d : update->dumps) {
            if (d.phase != 1 || d.kind != 0) continue;
            const ts::Dump& x = dump(rec, post, d.label);
            checks++;
            const uint8_t* got = tse::replay::region(x.addr, x.data.size());
            size_t k = 0;
            while (k < x.data.size() && got[k] == x.data[k]) k++;
            if (k == x.data.size()) continue;
            diffs[d.label]++;
            if (failure.empty()) {
                char b[160];
                std::snprintf(b, sizeof b, "post %s +%#zx (%#llx): translation %02x, game %02x", d.label.c_str(), k,
                              (unsigned long long)(x.addr + k), got[k], x.data[k]);
                failure = b;
            }
        }
        if (!failure.empty() && failed++ < 20)
            std::printf("MISMATCH timer_update seq %llu frame %llu: %s\n", (unsigned long long)pre.seq,
                        (unsigned long long)pre.frame, failure.c_str());
    }
    for (auto& [label, n] : diffs) std::printf("  post %s differs in %llu updates\n", label.c_str(), (unsigned long long)n);
    std::printf("timer replay %s: %llu updates, %llu checks; %llu mismatches\n", dir.c_str(), (unsigned long long)updates,
                (unsigned long long)checks, (unsigned long long)failed);
    return failed != 0 || updates == 0;
}
