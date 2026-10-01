// Replays CWanted::Update 0x12c8eb0, the level from points 0x12c89f0 and the spotted report 0x12cb8e0 (the port,
// engine/src/ambient/wanted.cpp) on recordings made with gta-re/hook/specs/wanted.spec. For every recorded call, the
// recorded object, arguments and globals go into the port. Each host call takes the next recorded call of that callee
// inside the same call (by record order and thread): the port's object must equal that callee's pre dump, and then
// becomes its post dump. The rand() draw of a difficulty refresh is found from the recorded result (0x12cdd30's pre
// object and return value). Checked: every intermediate object, the calls made, and the object after the call.
//
//   tse_wanted_replay <recording dir> [...]
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "../../tests/common/recording.h"
#include "tse/wanted.h"

using namespace tse::ambient;

namespace {

[[noreturn]] void fatal(const std::string& m) {
    std::fprintf(stderr, "tse_wanted_replay: %s\n", m.c_str());
    std::exit(2);
}

std::optional<std::span<const uint8_t>> dump(const ts::Call& c, int phase, const char* label) {
    const ts::CallRecord* cr = phase ? c.post : c.pre;
    for (const auto& def : c.hook->dumps)
        if (def.phase == phase && def.label == label)
            for (const auto& d : cr->dumps)
                if (d.id == def.id) return d.ok ? std::optional(std::span<const uint8_t>(d.data)) : std::nullopt;
    fatal("hook " + c.hook->name + " has no dump " + label);
}
std::span<const uint8_t> need(const ts::Call& c, int phase, const char* label) {
    auto d = dump(c, phase, label);
    if (!d) fatal("dump " + std::string(label) + " of " + c.hook->name + " unreadable at frame " + std::to_string(c.frame));
    return *d;
}
template <class T> T at(std::span<const uint8_t> d, size_t off) { return ts::at<T>(d, off); }

Wanted toWanted(std::span<const uint8_t> d) {
    if (d.size() != sizeof(Wanted)) fatal("CWanted dump of the wrong size");
    Wanted w;
    std::memcpy(&w, d.data(), sizeof w);
    return w;
}

// The hooks whose calls the port makes through WantedHost, and the ported functions (entered, not answered).
const std::set<std::string> kPorted = {"wanted_update", "wanted_set_level", "wanted_spotted", "wanted_difficulty"};
const std::set<std::string> kAll = {"wanted_update", "wanted_set_level", "wanted_spotted", "wanted_difficulty",
                                    "wanted_9c50", "wanted_9d40", "wanted_a870", "wanted_a8e0", "wanted_ab80",
                                    "wanted_aed0", "wanted_cb100", "wanted_crime", "wanted_attach", "wanted_d3ff30",
                                    "wanted_area_add", "wanted_stats_ready", "wanted_character", "wanted_create3f8",
                                    "wanted_a0fac0", "wanted_dispatch_delay"};

struct Entry {
    ts::Call call;
    size_t prePos, postPos;
    const std::string* name;
};

struct Replay {
    const ts::Recording& rec;
    std::vector<Entry> all;  // by pre record position
    size_t pos(const ts::CallRecord* r) const { return static_cast<size_t>(r - rec.records.data()); }

    explicit Replay(const ts::Recording& r) : rec(r) {
        for (const auto& n : kAll)
            for (const auto& c : rec.calls(n)) all.push_back({c, pos(c.pre), pos(c.post), &c.hook->name});
        std::sort(all.begin(), all.end(), [](const Entry& a, const Entry& b) { return a.prePos < b.prePos; });
    }
    // The calls made inside e on its thread, in order.
    std::vector<const Entry*> inside(const Entry& e) const {
        std::vector<const Entry*> out;
        auto it = std::upper_bound(all.begin(), all.end(), e.prePos, [](size_t p, const Entry& x) { return p < x.prePos; });
        for (; it != all.end() && it->prePos < e.postPos; ++it)
            if (it->call.pre->tid == e.call.pre->tid) out.push_back(&*it);
        return out;
    }
};

struct Stats {
    uint64_t calls = 0, failed = 0, callees = 0, refreshes = 0, levelChanges = 0;
};

// Answers the port's host calls from the calls recorded inside one call.
struct RecordedHost : WantedHost {
    std::vector<const Entry*> nested;
    size_t cursor = 0;
    Wanted* w = nullptr;
    const uint64_t* pool = nullptr;
    std::string error;
    uint64_t callees = 0;

    void fail(const std::string& m) {
        if (error.empty()) error = m;
    }
    // Skips the ported functions' own records (the port runs them inline); any other record skipped means the port
    // left out a call the game made.
    const Entry* next(const char* name) {
        while (cursor < nested.size()) {
            const Entry* e = nested[cursor];
            if (*e->name == name) {
                size_t end = e->postPos;
                while (cursor < nested.size() && nested[cursor]->prePos < end) cursor++;
                callees++;
                return e;
            }
            if (!kPorted.count(*e->name)) {
                fail("port calls " + std::string(name) + ", the game called " + *e->name);
                return nullptr;
            }
            cursor++;
        }
        fail("port calls " + std::string(name) + ", the game made no more calls");
        return nullptr;
    }
    bool pending(const char* name) const {
        for (size_t i = cursor; i < nested.size(); i++) {
            if (*nested[i]->name == name) return true;
            if (!kPorted.count(*nested[i]->name)) return false;
        }
        return false;
    }
    void finish() {
        while (cursor < nested.size() && kPorted.count(*nested[cursor]->name)) cursor++;
        if (cursor < nested.size()) fail("the game also called " + *nested[cursor]->name);
    }
    void objectCall(const char* name, Wanted& obj) {
        const Entry* e = next(name);
        if (!e) return;
        Wanted pre = toWanted(need(e->call, 0, "wanted"));
        if (std::memcmp(&pre, &obj, sizeof obj) != 0) {
            const uint8_t* a = reinterpret_cast<const uint8_t*>(&obj);
            const uint8_t* b = reinterpret_cast<const uint8_t*>(&pre);
            size_t o = 0;
            while (a[o] == b[o]) o++;
            char buf[160];
            std::snprintf(buf, sizeof buf, "object before %s differs at +0x%zx (port %02x, game %02x)", name, o, a[o], b[o]);
            fail(buf);
        }
        obj = toWanted(need(e->call, 1, "wanted"));
    }
    uint8_t al(const char* name) {
        const Entry* e = next(name);
        return e ? static_cast<uint8_t>(e->call.post_regs().rax) : 0;
    }

    void sideEffect(uint32_t, uint32_t, uint32_t, uint32_t) override {}
    void requestNoose() override {}
    float dispatchDelay() override {
        const Entry* e = next("wanted_dispatch_delay");
        return e ? e->call.post_regs().xmm_f(0) : 0.0f;
    }
    void vehicleVelocity(float out[3]) override {
        float v = pending("wanted_crime") ? 1e4f : 0.0f;
        out[0] = v, out[1] = 0.0f, out[2] = 0.0f;
    }
    void reportCrime(Wanted& obj) override { objectCall("wanted_crime", obj); }
    void markVehicle() override {}
    bool attachedPosition(float out[4]) override {
        const Entry* e = next("wanted_attach");
        if (!e || !static_cast<uint8_t>(e->call.post_regs().rax)) return false;
        std::memcpy(out, need(e->call, 1, "out").data(), 16);
        return true;
    }
    bool d3ff30(float) override { return al("wanted_d3ff30"); }
    bool createSearchArea(Wanted&, uint32_t& index) override {
        const Entry* e = next("wanted_area_add");
        if (!e) return false;
        index = at<uint32_t>(need(e->call, 1, "index"), 0);
        return e->call.post_regs().rax != 0;
    }
    uint64_t searchAreaPool(uint32_t index) override { return pool[index]; }
    void assignRef(uint64_t& field, uint64_t value) override { field = value; }
    bool statsReady() override { return al("wanted_stats_ready"); }
    int32_t currentCharacter() override {
        const Entry* e = next("wanted_character");
        return e ? static_cast<int32_t>(e->call.post_regs().rax) : 0;
    }
    int32_t statIndex(uint32_t, int32_t) override { return 0; }
    void statOp(uint32_t, int32_t, float, int32_t) override {}
    void perFrame(uint32_t fn, Wanted& obj) override {
        static const std::pair<uint32_t, const char*> kNames[] = {{0x12c9c50, "wanted_9c50"}, {0x12c9d40, "wanted_9d40"},
                                                                   {0x12ca870, "wanted_a870"}, {0x12ca8e0, "wanted_a8e0"},
                                                                   {0x12cab80, "wanted_ab80"}, {0x12caed0, "wanted_aed0"}};
        for (const auto& [f, n] : kNames)
            if (f == fn) return objectCall(n, obj);
        fatal("unknown per-frame callee");
    }
    uint64_t create3f8() override {
        const Entry* e = next("wanted_create3f8");
        return e ? e->call.post_regs().rax : 0;
    }
    void release3f8(uint64_t) override {}
    int32_t a0fac0() override {
        const Entry* e = next("wanted_a0fac0");
        return e ? static_cast<int32_t>(e->call.post_regs().rax) : 0;
    }
    void cb100(Wanted& obj) override { objectCall("wanted_cb100", obj); }
};

WantedTuning tuning(const ts::Call& c, bool radii) {
    auto d = need(c, 0, "dispatch");  // 0x4716040
    WantedTuning t{};
    auto g = [&](uint64_t rva) { return rva - 0x4716040; };
    for (int l = 0; l < 6; l++) {
        WantedDifficulty& x = t.difficulty[l];
        size_t o = g(0x4716078) + l * 0x28;
        x.base = at<float>(d, o), x.baseWeight = at<float>(d, o + 4), x.radiusWeight = at<float>(d, o + 8);
        x.randomWeight = at<float>(d, o + 0xc), x.decayMaxSec = at<float>(d, o + 0x10), x.decayWeight = at<float>(d, o + 0x14);
        x.decayGated = at<uint8_t>(d, o + 0x18);
    }
    t.heliRadiusScale = at<float>(d, g(0x4717060));
    t.knownMs = at<uint32_t>(d, g(0x471664c));
    t.hiddenRadiusSq = at<float>(d, g(0x4716688));
    t.escapeMs = at<int32_t>(d, g(0x4716ff8));
    t.difficultyPeriodSec = at<float>(d, g(0x471663c));
    t.knownMsUnseen = at<uint32_t>(d, g(0x4716650));
    t.hiddenDecayMs = at<int32_t>(d, g(0x4716648));
    t.speedingDelayMs = at<uint32_t>(d, g(0x4716640));
    t.evasionBaseSec = at<float>(d, g(0x4716654));
    t.speedingSpeed = at<float>(need(c, 0, "speeding_speed"), 0);
    if (at<uint16_t>(d, g(0x4716fa0)) != 6) fatal("WantedLevelThresholds count is not 6");
    if (radii) {
        std::memcpy(t.spRadius, need(c, 0, "sp_radius").data(), sizeof t.spRadius);
        std::memcpy(t.mpRadius, need(c, 0, "mp_radius").data(), sizeof t.mpRadius);
    }
    return t;
}

void pedInputs(const ts::Call& c, WantedFrame& f) {
    std::memcpy(f.pedPos, need(c, 0, "ped_pos").data(), 16);
    auto p = need(c, 0, "ped_flags");  // ped +0x1080
    f.pedAttached = at<uint8_t>(p, 0x14a2 - 0x1080) & 2;
    f.pedType2 = (at<uint8_t>(p, 0x1090 - 0x1080) & 3) == 2;
    f.inVehicle = at<uint8_t>(p, 0x144b - 0x1080) & 0x40;
    f.hasVehicle = at<uint64_t>(p, 0x1530 - 0x1080) != 0;
    f.hasPlayerInfo = at<uint64_t>(p, 0x10a8 - 0x1080) != 0;
}

void timers(const ts::Call& c, WantedFrame& f) {
    f.timerMs = at<uint32_t>(need(c, 0, "timer"), 0);
    auto fr = need(c, 0, "frame");  // 0x2e97238
    f.statFrameMs = at<uint32_t>(fr, 0);
    f.gameTimerMs = at<uint32_t>(fr, 0x30);
    f.timestep = at<float>(fr, 0x3c);
    f.frameMs = at<uint32_t>(fr, 0x40);
}

// The rand() state whose next step is `next`.
uint32_t seedBefore(uint32_t next) {
    uint32_t inv = 1;  // 214013^-1 mod 2^32 by Newton iteration
    for (int i = 0; i < 5; i++) inv *= 2u - 214013u * inv;
    return (next - 2531011u) * inv;
}

// The rand() state that makes the port's difficulty refresh return the recorded value.
std::optional<uint32_t> difficultySeed(const Entry& d, const WantedFrame& f, const WantedTuning& t, bool inHeli) {
    Wanted w = toWanted(need(d.call, 0, "wanted"));
    float want = d.call.post_regs().xmm_f(0);
    WantedDifficultyIn in{w.level,     w.searchCentre[0], w.searchCentre[1], w.decaySec, w.ped != 0,
                          f.pedPos[0], f.pedPos[1],       inHeli,            f.useRadius, f.network,
                          f.decayGate};
    for (int r = 0; r < 32768; r++) {
        uint32_t seed = seedBefore(static_cast<uint32_t>(r) << 16);
        uint32_t s = seed;
        float got = wantedDifficulty(in, t, s);
        if (std::memcmp(&got, &want, 4) == 0) return seed;
    }
    return std::nullopt;
}

void report(Stats& st, const ts::Call& c, const char* what, const std::string& error, const Wanted& port, const Wanted& game) {
    st.failed++;
    if (st.failed > 12) return;
    std::printf("MISMATCH %s frame %llu:", what, static_cast<unsigned long long>(c.frame));
    if (!error.empty()) std::printf(" %s;", error.c_str());
    const uint8_t* a = reinterpret_cast<const uint8_t*>(&port);
    const uint8_t* b = reinterpret_cast<const uint8_t*>(&game);
    int shown = 0;
    for (size_t o = 0; o < sizeof(Wanted) && shown < 6; o += 4)
        if (std::memcmp(a + o, b + o, 4) != 0) {
            uint32_t x, y;
            std::memcpy(&x, a + o, 4), std::memcpy(&y, b + o, 4);
            std::printf(" +0x%zx port %08x game %08x;", o, x, y);
            shown++;
        }
    std::printf("\n");
}

void replayUpdate(const Replay& rp, const Entry& e, Stats& st) {
    const ts::Call& c = e.call;
    const ts::Regs& regs = c.pre_regs();
    WantedFrame f{};
    std::memcpy(f.pos, need(c, 0, "pos").data(), 16);
    auto veh = dump(c, 0, "arg_vehicle");  // r8 + 0x970
    f.vehicleSeen = regs.r8 && veh && (at<uint8_t>(*veh, 7) & 2);
    f.local = static_cast<uint8_t>(regs.r9);
    f.singlePlayer = at<uint8_t>(need(c, 0, "args"), 0);
    pedInputs(c, f);
    if (f.hasPlayerInfo) f.playerInfo274 = at<int32_t>(need(c, 0, "player_info"), 4);
    if (f.hasVehicle) f.vehicleType = at<uint32_t>(need(c, 0, "ped_vehicle"), 8);
    timers(c, f);
    auto cd = need(c, 0, "cooldowns");  // 0x47107c8
    f.cooldownMs[0] = at<uint32_t>(cd, 8), f.cooldownMs[1] = at<uint32_t>(cd, 0x14), f.cooldownMs[2] = at<uint32_t>(cd, 0);
    f.useRadius = at<uint8_t>(need(c, 0, "use_radius"), 0);
    f.network = at<uint8_t>(need(c, 0, "network"), 0);
    f.decayGate = at<uint8_t>(need(c, 0, "decay_gate"), 0);
    f.g4738fbc = at<int32_t>(need(c, 0, "g4738fbc"), 0) != 0;
    WantedTuning t = tuning(c, true);
    std::memcpy(t.thresholds, need(c, 0, "thresholds").data(), sizeof t.thresholds);
    t.pointsCap = at<int32_t>(need(c, 0, "points_cap"), 0);
    uint64_t pool[0x32];
    std::memcpy(pool, need(c, 0, "search_pool").data(), sizeof pool);

    Wanted w = toWanted(need(c, 0, "wanted"));
    RecordedHost h;
    h.nested = rp.inside(e);
    h.pool = pool;
    uint32_t seed = 0;
    for (const Entry* n : h.nested)
        if (*n->name == "wanted_difficulty") {
            bool inHeli = f.inVehicle && f.hasVehicle && (f.vehicleType & ~1u) == 8;
            auto s = difficultySeed(*n, f, t, inHeli);
            if (!s) h.fail("no rand() value reproduces the recorded difficulty");
            else seed = *s;
            st.refreshes++;
        }
    int32_t level0 = w.level;
    wantedUpdate(w, f, t, h, seed);
    h.finish();
    Wanted game = toWanted(need(c, 1, "wanted"));
    st.calls++;
    st.callees += h.callees;
    st.levelChanges += game.level != level0;
    if (!h.error.empty() || std::memcmp(&w, &game, sizeof w) != 0) report(st, c, "wanted_update", h.error, w, game);
}

// 0x12c89f0 and 0x12cb8e0 called outside Update (natives, crime reports), from their own dumps.
void replayDirect(const Replay& rp, const Entry& e, Stats& st) {
    const ts::Call& c = e.call;
    const ts::Regs& regs = c.pre_regs();
    bool setLevel = *e.name == "wanted_set_level";
    WantedFrame f{};
    pedInputs(c, f);
    timers(c, f);
    WantedTuning t = tuning(c, false);
    if (setLevel) {
        f.network = at<uint8_t>(need(c, 0, "network"), 0);
        f.g4738fbc = at<int32_t>(need(c, 0, "g4738fbc"), 0) != 0;
        std::memcpy(t.thresholds, need(c, 0, "thresholds").data(), sizeof t.thresholds);
        t.pointsCap = at<int32_t>(need(c, 0, "points_cap"), 0);
    }
    float pos[4];
    std::memcpy(pos, need(c, 0, "pos").data(), 16);
    Wanted w = toWanted(need(c, 0, "wanted"));
    RecordedHost h;
    h.nested = rp.inside(e);
    int32_t level0 = w.level;
    if (setLevel) {
        wantedSetLevelFromPoints(w, f, t, h, pos, static_cast<uint8_t>(regs.r8), static_cast<uint8_t>(regs.r9));
    } else {
        WantedCop cop{};
        if (regs.rdx) {
            cop.cop = (at<uint32_t>(need(c, 0, "cop_flags"), 8) & 0x1fc000) == 0x18000;
            cop.lastMs = at<uint32_t>(need(c, 0, "cop_last"), 4);
            cop.range = at<float>(need(c, 0, "cop_range"), 0xc);
            cop.inVehicle = (at<uint8_t>(need(c, 0, "cop_vehicle"), 0xb) & 0x40) &&
                            at<uint64_t>(need(c, 0, "cop_vehicle_ptr"), 0) != 0;
            std::memcpy(cop.pos, need(c, 0, "cop_pos").data(), 16);
        }
        auto args = need(c, 0, "args");
        wantedSpotted(w, f, t, h, regs.rdx ? &cop : nullptr, pos, static_cast<int32_t>(regs.r9), at<uint8_t>(args, 0),
                      at<uint8_t>(args, 8));
    }
    h.finish();
    Wanted game = toWanted(need(c, 1, "wanted"));
    st.calls++;
    st.callees += h.callees;
    st.levelChanges += game.level != level0;
    if (!h.error.empty() || std::memcmp(&w, &game, sizeof w) != 0) report(st, c, e.name->c_str(), h.error, w, game);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) fatal("usage: tse_wanted_replay <recording dir> [...]");
    int rc = 0;
    for (int i = 1; i < argc; i++) {
        ts::Recording rec = ts::Recording::load(argv[i], kAll);
        Replay rp(rec);
        Stats up, direct;
        std::vector<std::pair<size_t, size_t>> updates;  // record positions spanned by Update calls
        for (const Entry& e : rp.all)
            if (*e.name == "wanted_update") {
                replayUpdate(rp, e, up);
                updates.push_back({e.prePos, e.postPos});
            }
        for (const Entry& e : rp.all) {
            if (*e.name != "wanted_set_level" && *e.name != "wanted_spotted") continue;
            bool nested = false;
            for (const auto& [a, b] : updates) nested |= e.prePos > a && e.prePos < b;
            for (const Entry& o : rp.all)
                if (&o != &e && (*o.name == "wanted_set_level" || *o.name == "wanted_spotted") && e.prePos > o.prePos &&
                    e.prePos < o.postPos && o.call.pre->tid == e.call.pre->tid)
                    nested = true;
            if (!nested) replayDirect(rp, e, direct);
        }
        auto u = [](uint64_t v) { return static_cast<unsigned long long>(v); };
        std::printf("%s: wanted_update %llu calls (%llu callee answers, %llu difficulty refreshes, %llu level changes), "
                    "%llu mismatches; set level / spotted outside Update %llu calls (%llu level changes), %llu mismatches\n",
                    argv[i], u(up.calls), u(up.callees), u(up.refreshes), u(up.levelChanges), u(up.failed), u(direct.calls),
                    u(direct.levelChanges), u(direct.failed));
        if (up.failed || direct.failed || !up.calls) rc = 1;
    }
    return rc;
}
