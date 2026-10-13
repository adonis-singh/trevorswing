// Replay of Hero::HeroJustFrameTracker (port/melee/just_frame.cpp, docs/re/just-frame.md) on the take dev/hitfx-2 (re/specs/enemyreact/hit_effects.spec:
// jf_start, jf_update, jf_tick): every recorded start and update is run from the tracker's image before the call and compared with the image after it, byte
// for byte (the rings' pointers as offsets), and every tick's decision with the perfect-hit sweetener's posts. What the take does not dump is searched and
// counted: which buttons were pressed this frame (8 ways), each button's last consume (before or after each of its recorded presses), whether the move has
// one target and an impact component, and the real frame time (the recording's frame times around the call). Also printed: where the tracker's two calls
// sit in the frame among the other hooked calls.
//   just_frame_replay <recordings dir> <hero_meleeconfig.bin>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include "msm2/just_frame.h"
#include "recording.h"

namespace jf = msm2::justframe;

namespace {

int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}
template <class T> T rd(const uint8_t* c, size_t o) {
    T v;
    std::memcpy(&v, c + o, sizeof v);
    return v;
}
template <class T> void wr(uint8_t* c, size_t o, T v) { std::memcpy(c + o, &v, sizeof v); }

using Image = std::array<uint8_t, jf::kSize>;
constexpr size_t kPointers[] = {jf::kRing + 0x10, jf::kRing + jf::kRingSize + 0x10, jf::kRing + 2 * jf::kRingSize + 0x10, jf::kJudged};
// The take's image with its pointers (the game's addresses into the tracker itself) moved onto the copy.
Image Load(std::span<const uint8_t> d, uint64_t game) {
    Image c{};
    std::memcpy(c.data(), d.data(), std::min(d.size(), c.size()));
    for (size_t o : kPointers) {
        const uint64_t p = rd<uint64_t>(c.data(), o);
        if (p) wr<uint64_t>(c.data(), o, p - game + reinterpret_cast<uint64_t>(c.data()));
    }
    return c;
}
bool Same(const Image& a, const Image& b) {
    for (size_t o = jf::kRing; o < jf::kSize; o++) {
        bool pointer = false;
        for (size_t p : kPointers) pointer = pointer || o == p;
        if (pointer) {
            const uint64_t x = rd<uint64_t>(a.data(), o), y = rd<uint64_t>(b.data(), o);
            if ((x ? x - reinterpret_cast<uint64_t>(a.data()) : ~0ull) != (y ? y - reinterpret_cast<uint64_t>(b.data()) : ~0ull)) return false;
            o += 7;
        } else if (a[o] != b[o]) {
            return false;
        }
    }
    return true;
}

struct TakeEnv final : jf::Env {
    double now = 0, dt = 0;
    bool pressed[jf::kButtons] = {};
    float since[jf::kButtons] = {};
    bool moveOk = false;
    uint8_t move[0x1c0] = {}, def[0x300] = {}, impact[0x1190] = {};
    bool impactOk = false;
    float window = 0;
    TakeEnv() { wr<const uint8_t*>(move, 0x90, def); }
    double Now() override { return now; }
    double FrameDt() override { return dt; }
    double TimeScale() override { return 1.0; }
    bool Pressed(int b) override { return pressed[b]; }
    float SinceConsumed(int b) override { return since[b]; }
    const uint8_t* Move(uint32_t h) override { return h && moveOk ? move : nullptr; }
    const uint8_t* ImpactComponent() override { return impactOk ? impact : nullptr; }
    float WindowTime() override { return window; }
};

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: just_frame_replay <recordings dir> <hero_meleeconfig.bin>\n");
        return 2;
    }
    std::vector<uint8_t> cfg;
    {
        std::ifstream f(argv[2], std::ios::binary);
        cfg.assign(std::istreambuf_iterator<char>(f), {});
    }
    if (cfg.size() != 0xf88) {
        std::fprintf(stderr, "just_frame_replay: %s is not a HeroMeleeConfig\n", argv[2]);
        return 2;
    }
    const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/dev/hitfx-2",
                                                  {"jf_start", "jf_update", "jf_tick", "jf_failed", "ak_post_event", "imp_vib", "hfx_update", "state_enter", "hp_apply", "att_phase_b", "cc_solve"});
    std::map<uint64_t, double> frameDt;
    for (const auto& f : rec.frames) frameDt[f.index] = f.dt_f64();
    TakeEnv env;
    env.window = rd<float>(cfg.data(), 0x6f4);
    std::printf("   HeroMeleeConfig.JustFrameWindowTime %.3f s\n", env.window);

    // ---- 0xfac120: the start. Not in the take: the clock (the image's +0x228 after the call, 0.25 s later with the web line's mark) and the move's flag
    // (the image's +0x255 after the call).
    {
        int n = 0, bad = 0, allowed = 0, fromWebLine = 0;
        for (const auto& c : rec.calls("jf_start")) {
            if (!c.pre || !c.post) continue;
            const uint64_t game = c.pre_regs().rcx;
            Image img = Load(c.pre_dump("comp"), game);
            const Image after = Load(c.post_dump("comp"), game);
            env.now = rd<double>(after.data(), jf::kStart) + (img[jf::kFromWebLine] ? 0.25 : 0.0);
            env.moveOk = true;
            env.move[0x1b8] = 0, env.def[0x2cc] = after[jf::kEnabled];
            jf::Start(img.data(), uint32_t(c.pre_regs().rdx), env);
            ++n, allowed += after[jf::kEnabled] != 0, fromWebLine += after[jf::kFromWebLine] != 0;
            bad += !Same(img, after);
        }
        std::printf("   0xfac120: %d starts, %d of a move that allows the just frame, %d out of a web line fire\n", n, allowed, fromWebLine);
        Check(n > 50 && bad == 0, "0xfac120: every start's tracker image (" + std::to_string(n) + ", " + std::to_string(bad) + " differ)");
    }

    // ---- 0xfac310: the update.
    std::map<uint64_t, bool> judgedTimed;
    {
        int n = 0, bad = 0, pushes = 0, opened = 0, timed = 0, missed = 0, withDt[4] = {}, searched = 0;
        for (const auto& c : rec.calls("jf_update")) {
            if (!c.pre || !c.post) continue;
            const uint64_t game = c.pre_regs().rcx;
            const Image before = Load(c.pre_dump("comp"), game), after = Load(c.post_dump("comp"), game);
            ++n;
            env.now = rd<double>(after.data(), jf::kUpdated);
            // the presses pushed: a ring whose newest record is this frame's
            int pressedMask = -1;
            // the judged record and what it needs
            const bool judged = rd<uint64_t>(after.data(), jf::kJudged) != 0;
            const int32_t firedAfter = rd<int32_t>(after.data(), jf::kImpact);
            const double dts[3] = {frameDt.count(c.frame) ? frameDt[c.frame] : 0.0, frameDt.count(c.frame - 1) ? frameDt[c.frame - 1] : 0.0,
                                   frameDt.count(c.frame + 1) ? frameDt[c.frame + 1] : 0.0};
            bool ok = false;
            int usedDt = 3;
            for (int mask = 0; mask < 8 && !ok; mask++) {
                for (int b = 0; b < jf::kButtons; b++) env.pressed[b] = (mask >> b) & 1;
                // the rings must come out as the take's whatever the judgement: check them first on an inactive update
                {
                    Image img = before;
                    for (size_t o : kPointers) {
                        const uint64_t p = rd<uint64_t>(before.data(), o);
                        if (p) wr<uint64_t>(img.data(), o, p - reinterpret_cast<uint64_t>(before.data()) + reinterpret_cast<uint64_t>(img.data()));
                    }
                    env.moveOk = false, env.dt = 0;
                    jf::Update(img.data(), env);
                    bool rings = true;
                    for (int b = 0; b < jf::kButtons && rings; b++)
                        rings = std::memcmp(img.data() + jf::kRing + jf::kRingSize * size_t(b), after.data() + jf::kRing + jf::kRingSize * size_t(b), 6) == 0;
                    if (!rings) continue;
                }
                pressedMask = mask;
                for (int active = 0; active < 2 && !ok; active++) {
                    env.moveOk = env.impactOk = active != 0;
                    wr<int32_t>(env.move, 0x68, 1);
                    wr<int32_t>(env.impact, 0x1184, firedAfter);
                    // each button's last consume: before all its presses (the move's start decides), or after its k-th newest press
                    int choices[jf::kButtons] = {1, 1, 1};
                    if (active)
                        for (int b = 0; b < jf::kButtons; b++) choices[b] = 2 + std::min<int>(rd<uint16_t>(after.data(), jf::kRing + jf::kRingSize * size_t(b) + 4), 3);
                    for (int c0 = 0; c0 < choices[0] && !ok; c0++)
                        for (int c1 = 0; c1 < choices[1] && !ok; c1++)
                            for (int c2 = 0; c2 < choices[2] && !ok; c2++)
                                for (int d = 0; d < 3 && !ok; d++) {
                                    const int pick[3] = {c0, c1, c2};
                                    Image img = before;
                                    for (size_t o : kPointers) {
                                        const uint64_t p = rd<uint64_t>(before.data(), o);
                                        if (p) wr<uint64_t>(img.data(), o, p - reinterpret_cast<uint64_t>(before.data()) + reinterpret_cast<uint64_t>(img.data()));
                                    }
                                    for (int b = 0; b < jf::kButtons; b++) {
                                        // 0: consumed long ago; 1: consumed now (nothing counts); k >= 2: consumed just after the (k - 1)-th newest press
                                        if (pick[b] == 0) env.since[b] = 1.0e6f;
                                        else if (pick[b] == 1) env.since[b] = 0.0f;
                                        else {
                                            const uint8_t* r = after.data() + jf::kRing + jf::kRingSize * size_t(b);
                                            const uint32_t count = rd<uint16_t>(r, 4), at = (rd<uint16_t>(r, 0) + count - uint32_t(pick[b] - 1)) % rd<uint16_t>(r, 2);
                                            const double t = rd<double>(after.data(), jf::kRecords + size_t(b) * 0x80 + at * jf::kRecordSize);
                                            env.since[b] = float(env.now - t) * 0.999f;
                                        }
                                    }
                                    env.dt = dts[d];
                                    jf::Update(img.data(), env);
                                    ++searched;
                                    if (Same(img, after)) ok = true, usedDt = d;
                                }
                }
            }
            if (ok) withDt[usedDt]++;
            else if (bad++ < 5)
                std::printf("   update at frame %llu differs: timer %.4f -> %.4f, impact %d -> %d, judged %d, presses %d\n", (unsigned long long)c.frame, rd<float>(before.data(), jf::kTimer),
                            rd<float>(after.data(), jf::kTimer), rd<int32_t>(before.data(), jf::kImpact), firedAfter, int(judged), pressedMask);
            for (int b = 0; b < jf::kButtons; b++) pushes += pressedMask >= 0 && ((pressedMask >> b) & 1);
            opened += firedAfter > rd<int32_t>(before.data(), jf::kImpact);
            if (judged) {
                const uint8_t* recd = rd<const uint8_t*>(after.data(), jf::kJudged);
                const bool t = rd<int32_t>(recd, 8) == 1;
                (t ? timed : missed)++;
                if (t && after[jf::kEnabled]) judgedTimed[c.frame] = true;
            }
        }
        std::printf("   0xfac310: %d updates (%d tries): %d presses pushed, %d windows opened, %d judged timed and %d missed; the real frame time is the frame's on %d, the "
                    "frame before's on %d, the frame after's on %d\n", n, searched, pushes, opened, timed, missed, withDt[0], withDt[1], withDt[2]);
        Check(n > 1000 && bad == 0, "0xfac310: every update's tracker image (" + std::to_string(n) + ", " + std::to_string(bad) + " differ)");
    }

    // ---- 0xfac790: the tick's decision against the sweetener's posts (ak_post_event 0x8d071f4b = Play_FOL_Hero_Combat_PerfectHit_Swtnr).
    {
        std::map<uint64_t, int> sweet;
        for (const auto& c : rec.calls("ak_post_event"))
            if (c.pre && uint32_t(ts::at<uint64_t>(c.pre_dump("args"), 0)) == 0x8d071f4bu) sweet[c.frame]++;
        int n = 0, timed = 0, afterJudgement = 0, postsWithout = 0;
        std::map<int, int> offsets;  // the post's frame less the tick's
        std::map<uint64_t, bool> posted;
        for (const auto& c : rec.calls("jf_tick")) {
            if (!c.pre) continue;
            const Image img = Load(c.pre_dump("comp"), c.pre_regs().rcx);
            env.moveOk = true;
            ++n;
            if (!jf::Tick(img.data(), env).timed) continue;
            ++timed;
            afterJudgement += judgedTimed.count(c.frame) != 0;  // the record this frame's update judged: the update runs before the tick
            for (int k = 0; k <= 3; k++)
                if (sweet.count(c.frame + uint64_t(k)) && !posted[c.frame + uint64_t(k)]) {
                    offsets[k]++, posted[c.frame + uint64_t(k)] = true;
                    break;
                }
        }
        for (const auto& [f, k] : sweet) postsWithout += !posted[f];
        std::string spread;
        int matched = 0;
        for (const auto& [k, count] : offsets) spread += " +" + std::to_string(k) + " x" + std::to_string(count), matched += count;
        std::printf("   0xfac790: %d ticks, %d with a timed impact (%d of them the judgement of the same frame's update); the sweetener's post follows by frames:%s; %zu frames "
                    "with the post, %d of them without a timed tick\n", n, timed, afterJudgement, spread.c_str(), sweet.size(), postsWithout);
        Check(timed > 5 && afterJudgement == timed && matched == timed && postsWithout == 0 && offsets.size() == 1,
              "0xfac790: every timed impact's tick is followed by the perfect-hit sweetener's post, and every post has its tick (" + std::to_string(timed) + ")");
    }

    // ---- the order in the frame: the hooked calls' sequence numbers.
    {
        const char* others[] = {"imp_vib", "hfx_update", "state_enter", "hp_apply", "att_phase_b", "cc_solve", "jf_start", "jf_update"};
        for (const char* mine : {"jf_tick", "jf_update"}) {
            // the records are in the file in the order the calls ran
            std::map<uint64_t, const void*> at;
            for (const auto& c : rec.calls(mine))
                if (c.pre) at[c.frame] = c.pre;
            std::string line;
            for (const char* name : others) {
                int before = 0, after = 0;
                for (const auto& c : rec.calls(name)) {
                    const auto u = at.find(c.frame);
                    if (u == at.end() || !c.pre) continue;
                    (std::less<const void*>()(c.pre, u->second) ? before : after)++;
                }
                line += std::string(" ") + name + " " + std::to_string(before) + "/" + std::to_string(after);
            }
            std::printf("   order: calls of the frame before / after %s:%s\n", mine, line.c_str());
        }
    }
    std::printf("just_frame_replay: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
