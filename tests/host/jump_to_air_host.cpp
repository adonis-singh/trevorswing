// HeroStateJumpToAirTarget on the host (HostJumpToAirTarget, docs/log/claude-combatfix.md "Round five") through the whole traversal without a
// game: the hero on a flat floor at the origin facing +z, a ped 1.6 m ahead (ped_world.h), X held (the launcher: the second move of the hold,
// whose clip has EnableJumpToAirTargetEvent at 0.8178 s), A tapped, X tapped up there.
//   jump_to_air_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]
//  - the launcher alone: the ped goes up and comes down, the hero stays on the ground;
//  - A before the clip's event: nothing (the press is 0.2 s old before the event comes);
//  - A after it, the ped in its knock up (WAMTarget bit 3): HeroStateJumpToAirTarget for about 0.4 s, up to 1 m short of the ped and level with
//    it, then the fall; with X taps HeroStateMeleeAir three times with the ped as its target, a hit each (the ped lives: the one-hit rule off);
//  - the same with the one-hit rule (the plugin's): the launcher kills the ped, the jump goes up to the flying body, X up there has no target;
//  - the launcher's clock is MSM2's, from sam_solve's records of the hero's clip (KnockUp_Attack be4293d7) in dev/jumptoair-1, F = the move's first frame
//    5847: 0.0169 s at F, the impact's 0.4000 s at F+23 = 5870 and standing there through F+28 (the hit pause), 0.4166 s at F+29, 0.8195 s at F+53,
//    HeroStateJumpToAirTarget entered at F+54 = 5901 (A down 5894 .. 5898); the clip steps 0.0163 .. 0.0170 s a frame on both sides of the impact, a rate
//    of 1 (the same in jumptoair-1 9758 with the jump at 9820 and in hitaudio-1 4426: 0.0158 .. 0.0177 s over 42 frames after the pause). The launcher has
//    no timed section; the Combo_Ground_1 before it has (0.673 on the host, 0.0109 s a frame in the take's 5836 .. 5846) and its rate must not come back
//    after the launcher's impact. On the host's 1/60 s frames the clip is 0.8167 s at F+53, under the event's 0.8178 s by 0.0011 s, so the event comes in
//    F+54 and the state at F+55 (the take's frames are 0.0168 s on average: the event in F+53, the state at F+54);
//  - the three air moves' clocks are MSM2's (dev/jumptoair-1, the moves from 5929, 5955 and 5983, the hits at 5944, 5970 and 5998, 15 frames in each):
//    a8703c07 0.267 s 13 frames after its first, 0.304 at 14, the impact's 0.3333 at 15, one frame standing, 0.506 at 25; 31796dbd 0.234, 0.253, 0.2667, two
//    frames standing, 0.504 at 26; 467e5d2b 0.332, 0.352, 0.3667, one frame standing, 0.505 at 28; a rate of 1 after;
//  - the entry's arc from the host's jump config (AirTuning::standMotion for 0xf3c0d0(actor, 3)) on the numbers of dev/jumptoair-1's entry
//    at frame 5901 (the point after 0x1242c70 and the hero's position in, the driver's acceleration, speed and time out), bit for bit.
#include "air.h"
#include "msm2/state_jump_to_air_target.h"
#include "pad_run.h"

using namespace msm2host;
using namespace msm2host::pedrig;

namespace {
// The arc 0x1242340's two callees.
struct ArcEnv final : msm2::state::JumpToAirTargetDriverEnv {
    msm2::state::JumpMotionConfig cfg{};
    Vec3 pos{};
    [[noreturn]] static void no() { throw std::logic_error("jump_to_air_host: not the arc's callee"); }
    bool Target() override { no(); }
    Vec3 TargetPosition() override { no(); }
    bool TargetFlag8() override { no(); }
    bool Communicator(uint8_t*, Vec3*) override { no(); }
    const float* TargetTransform() override { no(); }
    bool TargetPlatform(const Vec3&, const Vec3&, Vec3*) override { no(); }
    Vec3 Position() override { return pos; }
    const Mat4& Transform() override { no(); }
    float GraphTime() override { no(); }
    Vec3 GraphRoot() override { no(); }
    void SendAction(const msm2::state::JumpToAirTargetAction&) override { no(); }
    void BaseOnEnter() override { no(); }
    uint64_t ActionTag() override { no(); }
    uint32_t Cache178F1c() override { no(); }
    bool Clip(uint32_t) override { no(); }
    float ClipRange(uint32_t) override { no(); }
    float ClipLength() override { no(); }
    bool ClipWindow(msm2::state::TransitionWindow&) override { no(); }
    void ClipRelease() override { no(); }
    void Cache108() override { no(); }
    void CameraTargetId() override { no(); }
    msm2::state::JumpMotionConfig MotionConfig() override { return cfg; }
    void ActorFb8ca0() override { no(); }
    void CameraTarget() override { no(); }
    void JumpEvent() override { no(); }
    void CombatD8() override { no(); }
    void TargetLock() override { no(); }
    bool GraphA0() override { no(); }
    bool GraphA8() override { no(); }
    const uint8_t* Mover() override { no(); }
    bool Window(const msm2::state::TransitionWindow&, uint32_t) override { no(); }
    bool Fall(const Vec3&) override { no(); }
    bool Land() override { no(); }
    void BaseOnExit() override { no(); }
    void TargetUnlock() override { no(); }
};
}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: jump_to_air_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]\n");
        return 2;
    }
    GameMxcsr game;
    const bool verbose = argc > 5 && std::string(argv[5]) == "-v";
    {
        const std::string tst = argv[1];
        const auto tun = loadAirTuning(tst.substr(0, tst.size() - 4) + ".tsair20");
        ArcEnv e;
        e.cfg = tun->standMotion;
        e.pos = {-693.3021240234375f, 1.2126209735870361f, -2372.3408203125f};
        msm2::state::JumpToAirTargetDriver d{};
        d.point = {-693.2844848632812f, 4.1294403076171875f, -2372.6875f};
        msm2::state::JumpToAirTargetTrajectory(d, e);
        std::printf("      the arc of dev/jumptoair-1's entry from the host's jump config (height %.3f m, %.3f s to the peak): acceleration %.5f, speed "
                    "%.5f, time %.5f (the take: -32.65306, 13.80167, 0.42268)\n", e.cfg.jumpHeight, e.cfg.timeToPeak, d.accel, d.vel.y, d.time);
        Check(d.accel == -32.65306091308594f && d.vel.y == 13.801671981811523f && d.time == 0.4226762056350708f && d.vel.x == 0.0f && d.vel.z == 0.0f,
              "the entry's arc from the host's jump config is the take's, bit for bit");
    }
    struct Case {
        const char* what;
        int jumpAt;   // A tapped here (0: never)
        bool taps;    // X at 150, 185 and 215
        bool oneHit;
    };
    for (const Case& c : {Case{"the launcher alone", 0, false, false}, Case{"A before the clip's event", 100, false, false},
                          Case{"A after the event", 124, false, false}, Case{"A after the event, X up there", 124, true, false},
                          Case{"A after the event, X up there, the one-hit rule", 124, true, true}}) {
        PedWorld w;
        w.ped[7].m = PedAt(0, 1.6f);
        PadScript s;
        s.verbose = verbose, s.frames = 360, s.oneHit = c.oneHit;
        s.spans = {{60, 54, Pad::X}};
        if (c.jumpAt) s.spans.push_back({c.jumpAt, 4, Pad::A});
        if (c.taps) s.spans.push_back({150, 4, Pad::X}), s.spans.push_back({185, 4, Pad::X}), s.spans.push_back({215, 4, Pad::X});
        std::vector<Vec3> ped;
        std::vector<uint32_t> bits;
        s.before = [&](int, PedWorld& pw) {
            const PedWorld::Ped& p = pw.ped.at(7);
            ped.push_back({p.m.r[3].x, p.m.r[3].y, p.m.r[3].z});
            bits.push_back(p.botFlags);
        };
        const PadRun r = RunPad(argv, w, s);
        const std::string name = c.what;
        Show(c.what, r);
        const int jta = r.entered("jump_to_air_target");
        int bitOn = -1, bitOff = -1;
        for (size_t i = 0; i < bits.size(); ++i) {
            if ((bits[i] & 8) && bitOn < 0) bitOn = int(i);
            if (bitOn >= 0 && bitOff < 0 && !(bits[i] & 8)) bitOff = int(i);
        }
        std::printf("        the ped's WAMTarget bit 3 from frame %d to %d; jump_to_air_target from frame %d\n", bitOn, bitOff, jta);
        Check(!r.threw, name + ": no exception");
        if (r.threw) continue;
        Check(r.moves.size() >= 2 && r.moves[1].frame == 77 && r.hits(7) >= 1 && r.hitFrames.at(7)[0] == 100 && bitOn > 100,
              name + ": the hold's second move is the launcher, its hit at frame 100, the ped's bit 3 after it");
        // The launcher's clip between its first frame and the event: a step of 1/60 s every frame but the hit pause's five, where it stands at the impact.
        {
            int paused = 0, off = 0;
            float before = 0, after = 0;
            for (int i = 78; i <= 130 && i < int(r.frame.size()); ++i) {
                const PadRun::Frame &a = r.frame[size_t(i - 1)], &b = r.frame[size_t(i)];
                const float step = b.clipTime - a.clipTime;
                if (a.clip != 0xbe4293d7 || b.clip != 0xbe4293d7) ++off;
                else if (i > 100 && i <= 105) paused += step == 0.0f && b.clipRate == 1.0f;
                else if (std::fabs(step - 1.0f / 60) > 1e-5f || b.clipRate != 1.0f) ++off;
                (i <= 100 ? before : after) = step;
            }
            const float hit = r.frame.size() > 130 ? r.frame[100].clipTime : 0, last = r.frame.size() > 130 ? r.frame[130].clipTime : 0;
            std::printf("        the launcher's clip: %.4f s at the hit's frame 100, %d frames standing, %.4f s at frame 130 (the take: 0.4000, 5, 0.8195 at F+53)\n", hit, paused, last);
            Check(off == 0 && paused == 5 && std::fabs(hit - 0.4f) < 1e-5f && std::fabs(last - 49.0f / 60) < 1e-4f && before > 0 && after > 0,
                  name + ": the launcher's clip runs at a rate of 1 on both sides of its impact (0.4 s, 23 frames in; 5 frames of pause; 0.8167 s 53 frames in)");
        }
        if (c.jumpAt < 120) {
            Check(jta < 0 && r.states == std::vector<std::string>{"idle", "melee_synced", "idle"}, name + ": the hero stays in the launcher, then idle");
            continue;
        }
        Check(jta == 77 + 55, name + ": HeroStateJumpToAirTarget is entered the frame after the launcher clip's event (0.8178 s), 55 frames after the move's first");
        if (jta < 0) continue;
        int end = jta;
        while (end < int(r.frame.size()) && r.frame[size_t(end)].state == "jump_to_air_target") ++end;
        const float ground = r.frame[size_t(jta - 1)].pos.y;  // the hero's origin over his feet
        const Vec3 h0 = r.frame[size_t(jta)].pos, h1 = r.frame[size_t(end - 1)].pos, p1 = ped[size_t(end - 1)];
        bool rising = true;
        for (int i = jta + 1; i < end - 2; ++i) rising = rising && r.frame[size_t(i)].pos.y > r.frame[size_t(i - 1)].pos.y;
        std::printf("        the state lasts %d frames; the hero's feet %.2f -> %.2f m, the ped's %.2f m then; flat %.2f m short of the ped; the first frame's rise %.3f m\n",
                    end - jta, h0.y - ground, h1.y - ground, p1.y, std::hypot(p1.x - h1.x, p1.z - h1.z), h0.y - ground);
        Check(end - jta >= 20 && end - jta <= 30, name + ": the state lasts about 0.4 s (26 frames in dev/jumptoair-1)");
        Check(rising && h0.y - ground > 0.15f && h0.y - ground < 0.3f, name + ": the hero rises from the entry frame on (0.22 m in the take's first frame)");
        Check(std::fabs((h1.y - ground) - p1.y) < 0.35f, name + ": he ends level with the ped's feet (within 0.35 m)");
        Check(std::fabs(std::hypot(p1.x - h1.x, p1.z - h1.z) - 1.0f) < 0.25f, name + ": 1 m short of the ped (within 0.25 m)");
        Check(end < int(r.frame.size()) && r.frame[size_t(end)].state == "fall", name + ": then the fall");
        if (!c.taps) {
            Check(r.states.back() == "idle" && r.hits(7) == 1, name + ": he lands, idle; the ped is not hit again");
            continue;
        }
        int air = 0, withTarget = 0;
        for (const PadRun::Move& m : r.moves) air += m.state == "melee_air" || m.state == "fall", withTarget += (m.state == "melee_air" || m.state == "fall") && m.targets == 1;
        if (c.oneHit) {
            Check(air == 3 && withTarget == 0 && r.hits(7) == 1, name + ": three air moves without a target, the ped (dead of the launcher) not hit again");
            continue;
        }
        Check(air == 3 && withTarget == 3, name + ": three HeroStateMeleeAir moves, each with the ped as its target");
        Check(r.hits(7) == 4, name + ": the ped is hit once by each");
        if (r.hits(7) == 4) std::printf("        the air hits in frames %d, %d, %d\n", r.hitFrames.at(7)[1], r.hitFrames.at(7)[2], r.hitFrames.at(7)[3]);
        // The air moves' clocks (the hero's AnimRateWindowController through HeroStateMeleeAir): the clip's time k frames after the move's first.
        struct AirClip {
            uint32_t cls;
            int pause;                   // frames standing at the impact
            float t13, t14, impact, end;  // the take's clip time at k = 13, 14, 15 and at the last frame of the section after the impact
            int endAt;
        };
        // dev/jumptoair-1 5929 / 5955 / 5983 (sam_solve's hero clip): the request's sections 1.161, 2.084, 1.145 / 1.000, 1.111, 1.580 / 1.422, 1.164, 0.692.
        const AirClip clips[3] = {{0xa8703c07, 1, 0.267f, 0.304f, 0.3333f, 0.506f, 25}, {0x31796dbd, 2, 0.234f, 0.253f, 0.2667f, 0.504f, 26},
                                  {0x467e5d2b, 1, 0.332f, 0.352f, 0.3667f, 0.505f, 28}};
        bool clocks = r.hits(7) == 4 && r.moves.size() == 5;
        for (int k = 0; clocks && k < 3; ++k) {
            const int f0 = r.moves[size_t(k + 2)].frame;
            const AirClip& c2 = clips[k];
            auto at = [&](int i) { return r.frame.at(size_t(f0 + i)); };
            bool ok = r.hitFrames.at(7)[size_t(k + 1)] == f0 + 15;
            for (int i = 0; i <= c2.endAt; ++i) ok = ok && at(i).clip == c2.cls;
            ok = ok && std::fabs(at(13).clipTime - c2.t13) < 0.004f && std::fabs(at(14).clipTime - c2.t14) < 0.004f && std::fabs(at(15).clipTime - c2.impact) < 1e-4f;
            for (int i = 1; i <= c2.pause; ++i) ok = ok && at(15 + i).clipTime == at(15).clipTime;
            ok = ok && at(16 + c2.pause).clipTime > at(15).clipTime && std::fabs(at(c2.endAt).clipTime - c2.end) < 0.004f && at(c2.endAt + 2).clipRate == 1.0f;
            std::printf("        air move %d (%08x) from frame %d: the hit %d frames in; the clip %.4f, %.4f, %.4f s at 13, 14, 15; %.4f s at %d\n", k + 1, c2.cls, f0,
                        r.hitFrames.at(7)[size_t(k + 1)] - f0, at(13).clipTime, at(14).clipTime, at(15).clipTime, at(c2.endAt).clipTime, c2.endAt);
            clocks = ok;
        }
        Check(clocks, name + ": each air move's clip runs on MSM2's clock (the impact 15 frames after the move's first; the sections' ends within 0.004 s of the take's)");
    }
    std::printf("%s\n", g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}
