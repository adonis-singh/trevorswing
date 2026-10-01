// Replay of the translated ambient entity update 0x1df37d0 (tse::audio::entityUpdate, built with TSE_LIFT_REPLAY) on
// GTA recordings made with gta-re/hook/specs/audio.spec (engine/tools/ambient/audio_spec.py). For every sampled
// amb_update call the translation runs on the recorded memory at its GTA addresses: the call's pre dumps (the global
// regions, the heap graphs) over the session's snap.bin; reads anywhere else are misses. Every AmbientHost call takes
// the next recorded call of the same thread inside that amb_update, checks its arguments (the values the game passed;
// pointers into the caller's stack by the bytes they point to) and answers with the recorded result and memory
// writes. The call the translation drops, the environment group init 0xa917e0, is applied from its record. After the
// update the post dumps (regions, active zones with their slots, this frame's shore lines) must equal the
// translation's memory.
//   tse_ambient_replay <recording dir> [--calls N] [--missing <file>]
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../../tests/common/recording.h"
#include "ambient_init_fields.h"
#include "lift_replay.h"
#include "tse/ambient_audio.h"

uint64_t liftMap(uint64_t a, size_t n);

namespace tse::audio {
extern uint64_t liftImageBase;
}

namespace {

using namespace tse::audio;
using ambient_oracle::kInitFields;
using ambient_oracle::kInitFlagsOffset;

constexpr uint64_t kEntity = 0x49deea0;

struct Mismatch {};  // thrown out of the translation when its host calls leave the recording

struct SubCall {
    std::string hook;
    const ts::CallRecord* pre;
    const ts::CallRecord* post;
};

const ts::Regs& regs(const ts::CallRecord* r) {
    for (const ts::Dump& d : r->dumps)
        if (d.kind == 1) return *reinterpret_cast<const ts::Regs*>(d.data.data());
    std::fprintf(stderr, "ambient replay: record without regs\n");
    std::abort();
}

const ts::Dump& dump(const ts::Recording& rec, const ts::CallRecord* r, const std::string& label) {
    const ts::HookDef& h = rec.hooks.at(r->hook);
    for (const ts::DumpDef& d : h.dumps)
        if (d.label == label && d.phase == r->phase)
            for (const ts::Dump& x : r->dumps)
                if (x.id == d.id) return x;
    std::fprintf(stderr, "ambient replay: %s has no %s dump %s\n", h.name.c_str(), r->phase ? "post" : "pre",
                 label.c_str());
    std::abort();
}

uint8_t* mem(uint64_t a, size_t n) { return reinterpret_cast<uint8_t*>(::liftMap(a, n)); }

struct ReplayHost : AmbientHost {
    const ts::Recording* rec = nullptr;
    std::vector<SubCall> calls;
    size_t next = 0;
    uint64_t checked = 0;
    std::string failure;

    void fail(const std::string& what) {
        failure = what;
        throw Mismatch{};
    }
    void applyDropped() {
        while (next < calls.size() && calls[next].hook == "amb_env_init") {
            const SubCall& c = calls[next++];
            const ts::Dump& d = dump(*rec, c.post, "group");
            if (!tse::replay::region(d.addr, d.data.size())) tse::replay::addRegion(d.addr, d.data);
            std::memcpy(mem(d.addr, d.data.size()), d.data.data(), d.data.size());
        }
    }
    const SubCall& take(std::initializer_list<const char*> hooks) {
        applyDropped();
        if (next == calls.size()) fail(std::string("translation calls ") + *hooks.begin() + " after the recorded calls");
        const SubCall& c = calls[next++];
        bool ok = false;
        for (const char* h : hooks) ok |= c.hook == h;
        if (!ok) fail("translation calls " + std::string(*hooks.begin()) + ", the game called " + c.hook);
        return c;
    }
    void expect(uint64_t got, uint64_t want, const SubCall& c, const char* what) {
        checked++;
        if (got != want) {
            char b[160];
            std::snprintf(b, sizeof b, "%s %s: translation %#llx, game %#llx", c.hook.c_str(), what,
                          (unsigned long long)got, (unsigned long long)want);
            fail(b);
        }
    }
    // pointer arguments: the game's stack addresses are the translation's own stack, checked by what they point to
    void expectPtr(uint64_t got, uint64_t want, const SubCall& c, const char* what) {
        if (want - in(c).rsp + 0x10000 < 0x20000) return;
        expect(got, want, c, what);
    }
    void expectBytes(uint64_t got, std::span<const uint8_t> want, const SubCall& c, const char* what) {
        checked++;
        if (std::memcmp(mem(got, want.size()), want.data(), want.size())) fail(c.hook + " " + what + " differs");
    }
    void expectInit(uint64_t init, const SubCall& c) {
        const ts::Dump& d = dump(*rec, c.pre, "init");
        const uint8_t* p = reinterpret_cast<const uint8_t*>(init);
        for (auto f : kInitFields) {
            checked++;
            if (std::memcmp(p + f.off, d.data.data() + f.off, f.size)) {
                char b[96];
                std::snprintf(b, sizeof b, "%s init +%#x differs", c.hook.c_str(), f.off);
                fail(b);
            }
        }
        expect(p[kInitFlagsOffset] & 1, d.data[kInitFlagsOffset] & 1, c, "init +0xaa bit 0");
    }
    void writeOut(uint64_t to, const SubCall& c, const char* label) {
        const ts::Dump& d = dump(*rec, c.post, label);
        std::memcpy(mem(to, d.data.size()), d.data.data(), d.data.size());
    }
    const ts::Regs& in(const SubCall& c) { return regs(c.pre); }
    const ts::Regs& out(const SubCall& c) { return regs(c.post); }

    uint64_t object(uint32_t hash, uint32_t type) override {
        const SubCall& c = take({"amb_object"});
        expect(hash, uint32_t(in(c).rdx), c, "hash"), expect(type, uint8_t(in(c).r8), c, "type");
        return out(c).rax;
    }
    uint64_t variable(uint32_t hash) override {
        const SubCall& c = take({"amb_variable"});
        expect(hash, uint32_t(in(c).rdx), c, "hash");
        return out(c).rax;
    }
    uint64_t category(uint32_t hash) override {
        const SubCall& c = take({"amb_category"});
        expect(hash, uint32_t(in(c).rdx), c, "hash");
        return out(c).rax;
    }
    void createSound(uint32_t hash, uint64_t ref, uint64_t init) override {
        const SubCall& c = take({"amb_create"});
        expect(hash, uint32_t(in(c).rdx), c, "hash"), expectPtr(ref, in(c).r8, c, "ref"), expectInit(init, c);
        writeOut(ref, c, "ref");
    }
    void prepare(uint64_t sound) override {
        const SubCall& c = take({"amb_prepare"});
        expectPtr(sound, in(c).rcx, c, "sound");
    }
    uint32_t soundParameter(uint64_t sound, uint32_t hash) override {
        const SubCall& c = take({"amb_sound_param"});
        expectPtr(sound, in(c).rcx, c, "sound"), expect(hash, uint32_t(in(c).rdx), c, "hash");
        return uint32_t(out(c).rax);
    }
    bool soundVariable(uint64_t sound, uint32_t hash, uint64_t o) override {
        const SubCall& c = take({"amb_sound_var"});
        expectPtr(sound, in(c).rcx, c, "sound"), expect(hash, uint32_t(in(c).rdx), c, "hash");
        writeOut(o, c, "out");
        return uint8_t(out(c).rax);
    }
    uint32_t slotsFree() override { return uint32_t(out(take({"amb_slots_free"})).rax); }
    int32_t slotAllocate(float priority) override {
        const SubCall& c = take({"amb_slot_alloc"});
        uint32_t p;
        std::memcpy(&p, &priority, 4);
        expect(p, in(c).xmm_u(3), c, "priority");
        return int32_t(out(c).rax);
    }
    uint64_t slot(int32_t index) override {
        const SubCall& c = take({"amb_slot"});
        expect(uint32_t(index), uint32_t(in(c).rdx), c, "index");
        return out(c).rax;
    }
    void slotReference(int32_t index) override {
        const SubCall& c = take({"amb_slot_ref"});
        expect(uint32_t(index), uint32_t(in(c).rdx), c, "index");
    }
    void slotRelease(int32_t index) override {
        const SubCall& c = take({"amb_slot_release"});
        expect(uint32_t(index), uint32_t(in(c).rdx), c, "index");
    }
    bool bankLoaded(uint64_t bank) override {
        const SubCall& c = take({"amb_bank_loaded"});
        expectPtr(bank, in(c).rcx, c, "bank");
        return uint8_t(out(c).rax);
    }
    void bankRelease(uint64_t ref) override {
        const SubCall& c = take({"amb_bank_release"});
        expectPtr(ref, in(c).rcx, c, "ref");
    }
    uint64_t environmentGroup() override { return out(take({"amb_env_group"})).rax; }
    void environmentGroupInterior(uint64_t group, uint64_t interior, int32_t room) override {
        const SubCall& c = take({"amb_env_interior"});
        expectPtr(group, in(c).rcx, c, "group"), expectPtr(interior, in(c).rdx, c, "interior");
        expect(uint32_t(room), uint32_t(in(c).r8), c, "room");
    }
    uint64_t sceneObject(uint32_t hash) override {
        const SubCall& c = take({"amb_object"});
        expect(hash, uint32_t(in(c).rdx), c, "hash"), expect(2, uint8_t(in(c).r8), c, "type");
        return out(c).rax;
    }
    bool sceneStart(uint64_t object, uint64_t o) override {
        const SubCall& c = take({"amb_scene_start"});
        expectPtr(object, in(c).rdx, c, "object"), expectPtr(o, in(c).r8, c, "out");
        writeOut(o, c, "out");
        return uint8_t(out(c).rax);
    }
    void sceneStop(uint64_t scene) override {
        const SubCall& c = take({"amb_scene_stop"});
        expectPtr(scene, in(c).rcx, c, "scene");
    }
    void zoneListAdd(uint64_t position, uint64_t zone) override {
        const SubCall& c = take({"amb_zone_add"});
        expectBytes(position, dump(*rec, c.pre, "pos").data, c, "position"), expectPtr(zone, in(c).r8, c, "zone");
    }
    void zoneListRemove(uint64_t zone) override {
        const SubCall& c = take({"amb_zone_remove"});
        expectPtr(zone, in(c).rdx, c, "zone");
    }
    float groundHeight(float x, float y) override {
        const SubCall& c = take({"amb_ground"});
        uint32_t a, b;
        std::memcpy(&a, &x, 4), std::memcpy(&b, &y, 4);
        expect(a, in(c).xmm_u(0), c, "x"), expect(b, in(c).xmm_u(1), c, "y");
        return out(c).xmm_f(0);
    }
    uint32_t waterHeight(uint64_t position, uint64_t height) override {
        const SubCall& c = take({"amb_water"});
        expectBytes(position, dump(*rec, c.pre, "pos").data, c, "position");
        writeOut(height, c, "height");
        return uint32_t(out(c).rax);
    }
    void soundSetVariable(uint64_t sound, uint32_t hash, float value) override {
        const SubCall& c = take({"amb_set_var"});
        uint32_t v;
        std::memcpy(&v, &value, 4);
        expectPtr(sound, in(c).rcx, c, "sound"), expect(hash, uint32_t(in(c).rdx), c, "hash");
        expect(v, in(c).xmm_u(2), c, "value");
    }
    void createSoundRef(uint32_t metadataRef, uint64_t ref, uint64_t init) override {
        const SubCall& c = take({"amb_create_ref"});
        expect(metadataRef, uint32_t(in(c).rdx), c, "metadata ref"), expectPtr(ref, in(c).r8, c, "ref");
        expectInit(init, c);
        writeOut(ref, c, "ref");
    }
    bool createSoundDeferred(uint32_t metadataRef, uint64_t init) override {
        const SubCall& c = take({"amb_create_deferred"});
        expect(metadataRef, uint32_t(in(c).rdx), c, "metadata ref");
        expectInit(init, c);
        return uint8_t(out(c).rax);
    }
    uint32_t soundPrepare(uint64_t sound, uint64_t slot) override {
        const SubCall& c = take({"amb_sound_prepare"});
        expectPtr(sound, in(c).rcx, c, "sound"), expectPtr(slot, in(c).rdx, c, "slot");
        return uint32_t(out(c).rax);
    }
    bool soundHasStream(uint32_t metadataRef) override {
        const SubCall& c = take({"amb_has_stream"});
        expect(metadataRef, uint32_t(in(c).rdx), c, "metadata ref");
        return dump(*rec, c.post, "flag").data[0] != 0;
    }
    uint64_t streamSlotAllocate(uint64_t params) override {
        const SubCall& c = take({"amb_stream_slot"});
        expectBytes(params, dump(*rec, c.pre, "params").data, c, "params");
        return out(c).rax;
    }
    void slotLoad(uint64_t slot, uint32_t bank, uint32_t wave) override {
        const SubCall& c = take({"amb_slot_load"});
        expectPtr(slot, in(c).rcx, c, "slot"), expect(bank, uint32_t(in(c).rdx), c, "bank");
        expect(wave, uint32_t(in(c).r8), c, "wave");
    }
    uint32_t slotLoadState(uint64_t slot, uint32_t bank, uint32_t wave) override {
        const SubCall& c = take({"amb_slot_state"});
        expectPtr(slot, in(c).rcx, c, "slot"), expect(bank, uint32_t(in(c).rdx), c, "bank");
        expect(wave, uint32_t(in(c).r8), c, "wave");
        return uint32_t(out(c).rax);
    }
    void environmentGroupUpdate(uint64_t group, uint64_t frame, uint64_t entity) override {
        const SubCall& c = take({"amb_env_update"});
        expectPtr(group, in(c).rcx, c, "group"), expectPtr(frame, in(c).rdx, c, "frame");
        expectPtr(entity, in(c).r8, c, "entity");
        writeOut(group, c, "group");
    }
    void sceneSetVariable(uint64_t scene, uint32_t hash, float value) override {
        const SubCall& c = take({"amb_scene_var"});
        uint32_t v;
        std::memcpy(&v, &value, 4);
        expectPtr(scene, in(c).rcx, c, "scene"), expect(hash, uint32_t(in(c).rdx), c, "hash");
        expect(v, in(c).xmm_u(2), c, "value");
    }
    bool bankRequest(uint32_t bank) override {
        const SubCall& c = take({"amb_bank_request"});
        expect(bank, uint32_t(in(c).rdx), c, "bank");
        return uint8_t(out(c).rax);
    }
    bool bankRequestLoaded(uint32_t bank) override {
        const SubCall& c = take({"amb_bank_req_loaded"});
        expect(bank, uint32_t(in(c).rdx), c, "bank");
        return uint8_t(out(c).rax);
    }
    void bankRequestRelease(uint32_t bank) override {
        const SubCall& c = take({"amb_bank_req_release"});
        expect(bank, uint32_t(in(c).rdx), c, "bank");
    }
    uint32_t bankLoadsBusy() override { return uint32_t(out(take({"amb_bank_busy"})).rax); }
    uint64_t bankLoad(uint32_t bank, uint32_t slotType) override {
        const SubCall& c = take({"amb_bank_load"});
        expect(bank, uint32_t(in(c).rdx), c, "bank"), expect(slotType, uint32_t(in(c).r8), c, "slot type");
        return out(c).rax;
    }
    uint32_t speechVariations(uint32_t voice, uint32_t context) override {
        const SubCall& c = take({"amb_speech_vars"});
        expect(voice, uint32_t(in(c).rcx), c, "voice"), expect(context, uint32_t(in(c).rdx), c, "context");
        uint32_t v;
        std::memcpy(&v, dump(*rec, c.post, "out").data.data(), 4);
        return v;
    }
    bool speechRequest(uint64_t spec, uint32_t context) override {
        const SubCall& c = take({"amb_speech_request"});
        expectPtr(spec, in(c).rdx, c, "spec"), expect(context, uint32_t(in(c).r8), c, "context");
        return uint8_t(out(c).rax);
    }
    void speechStop(uint64_t spec) override {
        const SubCall& c = take({"amb_speech_stop"});
        expectPtr(spec, in(c).rdx, c, "spec");
    }
    uint64_t alloc(uint64_t size, uint64_t align) override {
        const SubCall& c = take({"amb_alloc", "amb_alloc16"});
        expect(size, in(c).rcx, c, "size");
        expect(align, c.hook == "amb_alloc16" ? 16 : in(c).rdx, c, "alignment");
        uint64_t p = out(c).rax;
        if (p && !tse::replay::region(p, size)) tse::replay::addRegion(p, std::vector<uint8_t>(size));
        return p;
    }
    void free(uint64_t p) override {
        const SubCall& c = take({"amb_free"});
        expectPtr(p, in(c).rcx, c, "pointer");
    }
};

// Adds the byte ranges as regions, ranges that touch or overlap joined into one (graph pages, snapshot pages and
// region dumps are read across their edges); later ranges overwrite earlier ones.
void addJoined(const std::vector<std::pair<uint64_t, std::span<const uint8_t>>>& parts) {
    std::vector<std::pair<uint64_t, uint64_t>> spans;
    for (auto& [a, b] : parts) spans.push_back({a, a + b.size()});
    std::sort(spans.begin(), spans.end());
    std::vector<std::pair<uint64_t, std::vector<uint8_t>>> runs;
    uint64_t end = 0;
    for (auto [a, e] : spans) {
        if (runs.empty() || a > end) runs.push_back({a, {}}), end = a;
        end = std::max(end, e);
        runs.back().second.resize(end - runs.back().first);
    }
    for (auto& [a, b] : parts) {
        auto r = std::upper_bound(runs.begin(), runs.end(), a, [](uint64_t x, auto& run) { return x < run.first; });
        std::memcpy((r - 1)->second.data() + (a - (r - 1)->first), b.data(), b.size());
    }
    for (auto& [a, bytes] : runs) tse::replay::addRegion(a, bytes);
}

std::vector<uint8_t> readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: tse_ambient_replay <recording dir> [--calls N] [--missing <file>]\n");
        return 2;
    }
    std::string dir = argv[1], missingPath;
    size_t maxCalls = ~size_t(0);
    for (int i = 2; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--calls")) maxCalls = std::strtoull(argv[i + 1], nullptr, 0);
        else if (!std::strcmp(argv[i], "--missing")) missingPath = argv[i + 1];
    }
    ts::Recording rec = ts::Recording::load(dir);
    const ts::HookDef* update = rec.hook_by_name("amb_update");
    if (!update) {
        std::fprintf(stderr, "ambient replay: %s has no amb_update\n", dir.c_str());
        return 2;
    }
    tse::replay::setImage(rec.image_base);
    tse::audio::liftImageBase = rec.image_base;
    // snap.bin: {u64 page, u64 unreadable, 4096 bytes} per page, the game's memory after the session
    std::vector<std::pair<uint64_t, std::span<const uint8_t>>> snapPages;
    std::vector<uint8_t> snap = readFile(dir + "/snap.bin");
    for (size_t o = 0; o + 16 + 4096 <= snap.size(); o += 16 + 4096) {
        uint64_t page, unreadable;
        std::memcpy(&page, snap.data() + o, 8), std::memcpy(&unreadable, snap.data() + o + 8, 8);
        if (!unreadable) snapPages.push_back({page, {snap.data() + o + 16, 4096}});
    }

    std::map<std::pair<uint32_t, uint64_t>, const ts::CallRecord*> posts;
    for (const ts::CallRecord& r : rec.records)
        if (r.phase == 1) posts[{r.hook, r.seq}] = &r;

    ReplayHost host;
    host.rec = &rec;
    gAmbientHost = &host;
    uint64_t updates = 0, failed = 0, checks = 0, hostCalls = 0;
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
            const ts::HookDef& h = rec.hooks.at(r.hook);
            host.calls.push_back({h.name, &r, q == posts.end() ? nullptr : q->second});
        }

        tse::replay::clearMemory();
        std::vector<std::pair<uint64_t, std::span<const uint8_t>>> parts = snapPages;
        for (const ts::Dump& d : pre.dumps)
            if (d.ok && d.kind == 0) parts.push_back({d.addr, d.data});
        addJoined(parts);
        const ts::Regs& r = regs(&pre);
        updates++;
        bool ok = true;
        try {
            entityUpdate(r.rcx, uint32_t(r.rdx));
            host.applyDropped();
            if (host.next != host.calls.size()) {
                host.failure = "the game made " + std::to_string(host.calls.size() - host.next) +
                               " more host calls, next " + host.calls[host.next].hook;
                ok = false;
            }
        } catch (const Mismatch&) {
            ok = false;
        }
        hostCalls += host.next;
        checks += host.checked, host.checked = 0;

        // post state: the regions, the active zones and their slots, this frame's shore lines
        const ts::Dump& ent = dump(rec, post, "entity");
        auto entityWord = [&](uint64_t off, size_t n) {
            uint64_t v = 0;
            std::memcpy(&v, ent.data.data() + (rec.image_base + kEntity + off - ent.addr), n);
            return v;
        };
        const uint64_t zones = entityWord(0x4558, 2), shores = entityWord(0x4578, 4);
        for (const ts::DumpDef& d : update->dumps) {
            if (d.phase != 1 || d.kind != 0) continue;
            const ts::Dump& x = dump(rec, post, d.label);
            if (!x.ok) continue;
            if (d.label.rfind("zone", 0) == 0 && std::stoul(d.label.substr(4)) >= zones) continue;
            if (d.label.rfind("shore", 0) == 0 && std::stoul(d.label.substr(5)) >= shores) continue;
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
        if (!ok) {
            if (failed++ < 20)
                std::printf("MISMATCH amb_update seq %llu frame %llu (%zu/%zu host calls): %s\n",
                            (unsigned long long)pre.seq, (unsigned long long)pre.frame, host.next, host.calls.size(),
                            host.failure.c_str());
        }
    }
    for (auto& [label, n] : diffs) std::printf("  post %s differs in %llu updates\n", label.c_str(), (unsigned long long)n);
    if (!missingPath.empty()) {
        std::ofstream f(missingPath);
        for (uint64_t p : missingPages) f << std::hex << p << "\n";
    }
    std::printf("ambient replay %s: %llu updates, %llu host calls, %llu checks, %zu missing pages; %llu mismatches\n",
                dir.c_str(), (unsigned long long)updates, (unsigned long long)hostCalls, (unsigned long long)checks,
                missingPages.size(), (unsigned long long)failed);
    return failed != 0;
}
