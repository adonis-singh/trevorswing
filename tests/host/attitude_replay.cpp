// Replay of Hero::Attitude (port/character/attitude.cpp: phase A 0xf0a0e0 / 0xf09cf0, phase B 0xf0a370) on the takes dev/hitfx-2, dev/hitfx-3 and dev/hitfx-6 (the one whose fight ends: the tracker out of combat, the 5 s, mode 0) (att_phase_b: the
// component's words +0x50 .. +0x8c after each frame's phase B). Each frame's words are computed from the frame before's by the port's phase A and phase B and
// compared byte for byte. The take has no dump of the phases' inputs: the ones phase B stores as flags are read from the frame's own flags (the weapon
// states' two, the TM's two modes, the mover's actor component, the combat tracker's state as in or out of combat); the others are searched (the TM's
// melee state or flag 0x400, the rage and stealth components, the TM's flag 0x100, its vf258, the halo count's shorter limit), the frame time is the
// recording's (the frame's for 0xc10e6e8 as phase B reads it and for phase B's dt; the frame before's for phase A's dt and for 0xc10e6e8 as phase A reads it: its 5 s
// countdown, seen on dev/hitfx-6 only). A frame whose message counts or message-set timers (+0x5c .. +0x64, +0x7c, +0x80) change is counted as a message's and restarts the chain.
//   attitude_replay <recordings dir>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "msm2/hero_attitude.h"
#include "recording.h"

namespace {
using msm2::hero::Attitude;
using msm2::hero::AttitudeInputs;
int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}
Attitude Of(std::span<const uint8_t> comp) {
    Attitude a;
    std::memcpy(&a, comp.data() + 0x50, sizeof a);
    return a;
}
bool Same(const Attitude& a, const Attitude& b) { return std::memcmp(&a, &b, offsetof(Attitude, pad)) == 0; }
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: attitude_replay <recordings dir>\n");
        return 2;
    }
  for (const char* session : {"dev/hitfx-2", "dev/hitfx-3", "dev/hitfx-6"}) {
    const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + session, {"att_phase_b"});
    std::map<uint64_t, double> frameDt;
    for (const auto& f : rec.frames) frameDt[f.index] = f.dt_f64();
    std::map<uint64_t, Attitude> at;
    for (const auto& c : rec.calls("att_phase_b"))
        if (c.post) at[c.frame] = Of(c.post_dump("comp"));
    int n = 0, exact = 0, messages = 0, bad = 0, byMode[3] = {}, reset68 = 0, inCombat = 0, shortLimit = 0, vf258 = 0, flag100 = 0;
    float longest68 = 0;
    int usedTime[625] = {};
    for (const auto& [frame, after] : at) {
        const auto prev = at.find(frame - 1);
        if (prev == at.end() || !frameDt.count(frame)) continue;
        const Attitude& before = prev->second;
        ++n;
        byMode[std::min(std::max(after.mode, 0), 2)]++;
        inCombat += !(after.flags88 & 0x10);
        AttitudeInputs in{};
        in.tmPresent = true;
        // what phase B writes straight into the flags
        in.combat770 = after.flags88 & 0x40, in.combat720 = after.flags88 & 0x80;
        in.tmMode801 = after.flags88 & 0x20, in.tmMode802 = after.flags89 & 4;
        in.moverActorComponent = after.flags89 & 1;
        in.mode148 = int8_t(after.flags88 & 0x10 ? 1 : 2);
        in.profileMode = after.baseMode;
        bool ok = false;
        // the frame time (0xc10e6e8) and the phases' dt: the recording's frame times around the call
        double times[5];
        for (int k = 0; k < 5; k++) {
            static constexpr int kOff[5] = {0, -1, 1, -2, 2};
            const auto t = frameDt.find(frame + uint64_t(int64_t(kOff[k])));
            times[k] = t == frameDt.end() ? 0.0 : t->second;
        }
        float dt = 0;
        for (int which = 0; which < 625 && !ok; which++) {
            const double frameTimeB = times[which % 5], frameTimeA = times[which / 125];  // 0xc10e6e8 as phase B reads it, and as phase A does (the 5 s countdown)
            dt = float(times[which / 5 % 5]);
            const float dtB = float(times[which / 25 % 5]);  // phase B's own dt (its two message timers' countdown)
            for (int combo = 0; combo < 64 && !ok; combo++) {
                in.tmStateResets68 = combo & 1;
                in.component220Bit0 = combo & 2;
                in.component120Active = combo & 4;
                in.tmFlags7d0 = combo & 8 ? 0x100u : 0u;
                in.tmVf258 = combo & 16;
                in.component2c8Count = combo & 32 ? 1 : 0;
                Attitude a = before;
                in.frameTime = frameTimeA;
                msm2::hero::AttitudePhaseA(a, dt, in);
                in.frameTime = frameTimeB;
                msm2::hero::AttitudePhaseB(a, dtB, in);
                if (!Same(a, after)) continue;
                ok = true;
                usedTime[which]++;
                reset68 += (combo & 3) != 0, flag100 += (combo & 8) != 0, vf258 += (combo & 16) != 0, shortLimit += (combo & 32) != 0;
            }
        }
        if (ok) {
            ++exact;
            longest68 = std::max(longest68, after.time68 < 1.0e29f ? after.time68 : 0.0f);
            continue;
        }
        const bool message = before.count5c != after.count5c || before.count60 != after.count60 || before.count64 != after.count64 || after.time7c > before.time7c ||
                             after.time80 > before.time80 || ((before.flags88 ^ after.flags88) & 0x0f) || ((before.flags89 ^ after.flags89) & 0x0a);
        if (message) ++messages;
        else if (bad++ < 6)
            std::printf("   frame %llu differs: mode %d -> %d, +0x68 %.4f -> %.4f, +0x6c %.4f -> %.4f, +0x70 %.4f -> %.4f, +0x74 %.4g -> %.4g, +0x78 %.4f -> %.4f, +0x84 %.4f -> %.4f, flags %02x %02x -> "
                        "%02x %02x, dt %.6f\n", (unsigned long long)frame, before.mode, after.mode, before.time68, after.time68, before.time6c, after.time6c, before.time70, after.time70,
                        before.time74, after.time74, before.time78, after.time78, before.time84, after.time84, before.flags88, before.flags89, after.flags88, after.flags89, dt);
    }
    std::printf("   %s Hero::Attitude: %d frames (mode 0 / 1 / 2: %d / %d / %d; the combat tracker in combat on %d): %d exact, %d a message's, %d differ; in the exact ones the melee "
                "state or flag reset +0x68 on %d, the TM's flag 0x100 on %d, its vf258 on %d, the halo count's limit was needed on %d; the longest +0x68 %.2f s\n", session, n, byMode[0], byMode[1],
                byMode[2], inCombat, exact, messages, bad, reset68, flag100, vf258, shortLimit, longest68);
    std::printf("   phase B's frame time / phase A's dt / phase B's dt / phase A's frame time from the recording's frame (0 this, 1 the one before, 2 after, 3 two before, 4 two after):");
    for (int w = 0; w < 625; w++)
        if (usedTime[w]) std::printf(" %d/%d/%d/%d x%d", w % 5, w / 5 % 5, w / 25 % 5, w / 125, usedTime[w]);
    std::printf("\n");
    // The host's rule over the fight's end (dev/hitfx-6): from the frame the tracker leaves combat, the two phases in a closed loop with the frame time as
    // HostAttitude gives it (AttitudeFrameTime) and one dt for both phases, nothing else changing: +0x70's countdown and the mode against MSM2's, frame by frame.
    if (std::string(session) == "dev/hitfx-6") {
        uint64_t left = 0;
        for (const auto& [frame, after] : at) {
            const auto prev = at.find(frame - 1);
            if (prev != at.end() && !(prev->second.flags88 & 0x10) && (after.flags88 & 0x10)) left = frame;
        }
        int frames = 0, same = 0, hostOff = -1, gameOff = -1;
        if (left && at.count(left)) {
            Attitude a = at[left];
            msm2::hero::AttitudeFrameTime clock;
            clock.PhaseB(frameDt[left]);
            for (uint64_t f = left + 1; at.count(f) && frameDt.count(f) && frames < 360; ++f, ++frames) {
                AttitudeInputs in{};
                in.tmPresent = true, in.mode148 = int8_t(1), in.profileMode = a.baseMode;
                in.frameTime = clock.PhaseA(frameDt[f]);
                msm2::hero::AttitudePhaseA(a, float(frameDt[f]), in);
                in.frameTime = frameDt[f];
                msm2::hero::AttitudePhaseB(a, float(frameDt[f]), in);
                clock.PhaseB(frameDt[f]);
                const Attitude& want = at[f];
                same += a.mode == want.mode && std::memcmp(&a.time70, &want.time70, 4) == 0;
                if (hostOff < 0 && a.mode == 0) hostOff = frames + 1;
                if (gameOff < 0 && want.mode == 0) gameOff = frames + 1;
            }
        }
        std::printf("   the host's rule from frame %llu (the tracker out of combat): %d frames, the mode and +0x70 equal MSM2's on %d; the mode 0 after %d frames (MSM2 after %d)\n",
                    (unsigned long long)left, frames, same, hostOff, gameOff);
        Check(frames == 360 && same == frames && hostOff == gameOff && gameOff == 300, "dev/hitfx-6 the host's frame times over the 5 s: the countdown and the mode's return, frame for frame (300 frames)");
    }
    Check(n > 1000 && bad == 0, std::string(session) + " Hero::Attitude: every frame's words from the frame before's (" + std::to_string(exact) + " of " + std::to_string(n) + ", " +
                                    std::to_string(messages) + " frames a message changed)");
  }
    std::printf("attitude_replay: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
