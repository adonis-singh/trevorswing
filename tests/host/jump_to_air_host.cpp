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
//  - the air combo's height motion (docs/log/claude-combatfix.md "Round nine"): the hero's air combat helper picks the install's entry for each air hit and
//    adds an AirCombatMotion to him and to the ped (air_combat_host.h); with the taps the take's hero made (the second move 11 frames after the first hit, the
//    hits 26 and 28 frames apart) the ped sinks between the hits as the take's bot does: its steps are the component's (dev/aircombat-1's target copy: -2 m/s,
//    8 m/s^2, the copy removed when the hero's move ends), then it falls on at the last step's speed;
//  - the entry's arc from the host's jump config (AirTuning::standMotion for 0xf3c0d0(actor, 3)) on the numbers of dev/jumptoair-1's entry
//    at frame 5901 (the point after 0x1242c70 and the hero's position in, the driver's acceleration, speed and time out), bit for bit.
#include "air.h"
#include "air_combat_host.h"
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
// dev/jumptoair-1, frames 5879 (the bot's knock up is entered: 9 frames after the launcher's hit at 5870) to 6010, heights above the ground (y -
// 1.2126; wt_upd's and nav_hero's transforms, read at the frame's start). The hero's jump is entered at 5901 (row 22), HeroStateMeleeAir at 5929,
// 5955 and 5983 (rows 50, 76, 104), its hits land at 5944, 5970 and 5998 (rows 65, 91, 119).
constexpr float kTakeBot[] = {
    0.365f, 0.546f, 0.722f, 0.892f, 1.052f, 1.208f, 1.357f, 1.502f, 1.636f, 1.765f, 1.889f, 2.005f, 2.116f, 2.218f, 2.316f, 2.407f, 2.491f, 2.570f, 2.640f,
    2.704f, 2.764f, 2.816f, 2.830f, 2.843f, 2.856f, 2.869f, 2.880f, 2.892f, 2.903f, 2.913f, 2.923f, 2.932f, 2.941f, 2.949f, 2.956f, 2.963f, 2.969f, 2.975f,
    2.980f, 2.984f, 2.988f, 2.991f, 2.994f, 2.997f, 2.998f, 2.999f, 3.000f, 3.000f, 2.999f, 2.996f, 2.992f, 2.986f, 2.979f, 2.969f, 2.958f, 2.945f, 2.930f,
    2.913f, 2.895f, 2.874f, 2.852f, 2.828f, 2.802f, 2.775f, 2.745f, 2.714f, 2.714f, 2.682f, 2.622f, 2.594f, 2.569f, 2.545f, 2.524f, 2.505f, 2.489f, 2.474f,
    2.460f, 2.445f, 2.431f, 2.416f, 2.402f, 2.387f, 2.372f, 2.358f, 2.343f, 2.329f, 2.315f, 2.300f, 2.286f, 2.272f, 2.257f, 2.243f, 2.243f, 2.243f, 2.323f,
    2.530f, 2.719f, 2.832f, 2.916f, 2.972f, 3.008f, 3.021f, 3.014f, 3.001f, 2.989f, 2.977f, 2.964f, 2.950f, 2.936f, 2.921f, 2.906f, 2.890f, 2.874f, 2.857f,
    2.839f, 2.821f, 2.803f, 2.783f, 2.763f, 2.743f, 2.743f, 2.710f, 2.679f, 2.663f, 2.637f, 2.614f, 2.593f, 2.575f, 2.558f, 2.544f, 2.532f, 2.522f};
constexpr float kTakeHero[] = {
    0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f, 0.000f,
    0.000f, 0.000f, 0.000f, 0.000f, 0.224f, 0.439f, 0.649f, 0.848f, 1.034f, 1.213f, 1.386f, 1.553f, 1.711f, 1.862f, 2.002f, 2.134f, 2.256f, 2.371f, 2.475f,
    2.574f, 2.665f, 2.749f, 2.826f, 2.894f, 2.955f, 3.010f, 3.055f, 3.091f, 3.114f, 3.130f, 3.126f, 3.116f, 3.102f, 3.092f, 3.084f, 3.079f, 3.073f, 3.068f,
    3.061f, 3.052f, 3.042f, 3.029f, 3.014f, 2.995f, 2.971f, 2.942f, 2.887f, 2.761f, 2.761f, 2.711f, 2.659f, 2.600f, 2.542f, 2.482f, 2.425f, 2.370f, 2.322f,
    2.280f, 2.278f, 2.274f, 2.268f, 2.261f, 2.252f, 2.241f, 2.227f, 2.211f, 2.191f, 2.166f, 2.133f, 2.089f, 2.079f, 2.071f, 2.089f, 2.098f, 2.098f, 2.098f,
    2.194f, 2.418f, 2.593f, 2.653f, 2.665f, 2.658f, 2.652f, 2.643f, 2.634f, 2.625f, 2.656f, 2.690f, 2.728f, 2.768f, 2.809f, 2.851f, 2.893f, 2.934f, 2.976f,
    3.019f, 3.061f, 3.103f, 3.145f, 3.187f, 3.221f, 3.231f, 3.231f, 3.225f, 3.221f, 3.207f, 3.192f, 3.179f, 3.168f, 3.157f, 3.148f, 3.141f, 3.135f};
// dev/jumptoair-1, the hero's height above the ground from the frame HeroStateMeleeAir ends (6031, 33 frames after the last hit at 5998) into the fall (HeroStateFall from
// 6031) to the landing at 6082: the fall eases in over the AirCombatMotion's end phase (0xfaa7b0, 30 frames in dev/aircombat-1: acm_blend 7996 .. 8025).
constexpr float kTakeFall[] = {
    3.060f, 3.059f, 3.058f, 3.057f, 3.056f, 3.054f, 3.051f, 3.049f, 3.045f, 3.041f, 3.037f, 3.032f, 3.026f, 3.019f, 3.012f, 3.003f, 2.994f, 2.983f, 2.971f, 2.958f, 2.944f,
    2.928f, 2.909f, 2.888f, 2.865f, 2.839f, 2.810f, 2.777f, 2.740f, 2.698f, 2.651f, 2.598f, 2.536f, 2.466f, 2.390f, 2.306f, 2.212f, 2.111f, 2.000f, 1.882f, 1.755f, 1.622f,
    1.483f, 1.335f, 1.175f, 1.009f, 0.832f, 0.650f, 0.458f, 0.309f, 0.134f, 0.000f};
// The bot host's generator from this seed draws the take's knock up (TimeToPeak 0.507 s by the take's rise; the node's 0.6 s with its draw).
constexpr uint32_t kTakeSeed = 2927;
constexpr int kTakeRows = int(sizeof kTakeBot / sizeof kTakeBot[0]);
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
        bool taps;    // X at 150, 185 and 215 (take: at 150, 176 and 208, the buffered presses of dev/jumptoair-1's hero)
        bool oneHit;
        bool takeTaps = false;
    };
    for (const Case& c : {Case{"the launcher alone", 0, false, false}, Case{"A before the clip's event", 100, false, false},
                          Case{"A after the event", 124, false, false}, Case{"A after the event, X up there", 124, true, false},
                          Case{"A after the event, X up there, the one-hit rule", 124, true, true},
                          Case{"A after the event, X up there as the take's hero", 124, true, false, true}}) {
        PedWorld w;
        w.ped[7].m = PedAt(0, 1.6f);
        PadScript s;
        s.verbose = verbose, s.frames = 360, s.oneHit = c.oneHit, s.reactSeed = kTakeSeed;
        s.spans = {{60, 54, Pad::X}};
        if (c.jumpAt) s.spans.push_back({c.jumpAt, 4, Pad::A});
        if (c.taps)
            s.spans.push_back({150, 4, Pad::X}), s.spans.push_back({c.takeTaps ? 176 : 185, 4, Pad::X}), s.spans.push_back({c.takeTaps ? 209 : 215, 4, Pad::X});
        std::vector<Vec3> ped;
        std::vector<uint32_t> bits;
        s.before = [&](int, PedWorld& pw) {
            const PedWorld::Ped& p = pw.ped.at(7);
            ped.push_back({p.m.r[3].x, p.m.r[3].y, p.m.r[3].z});
            bits.push_back(p.botFlags);
        };
        // The air combat components after each frame (air_combat_host.h): the hero's and the ped's handle, step (+0xd8) and curve B (+0x74: acceleration, +0x94 in use,
        // +0x95 held), the helper's pick (+0x70), count entry (+0x74) and hit count (+0x68).
        struct AirRow {
            uint32_t hero = 0, ped = 0;
            float heroStep = 0, pedStep = 0, pedAccel = 0;
            uint8_t pedInUse = 0, pedHeld = 0, pedOwnerFree = 0;
            int32_t pick = 0, countEntry = 0, hits = 0;
        };
        std::vector<AirRow> acRows;
        s.hero = [&](int, Traversal& t) {
            AirRow r;
            if (AirCombatHost* ac = t.airCombat()) {
                const uint8_t* h = ac->helperImage();
                std::memcpy(&r.pick, h + 0x70, 4), std::memcpy(&r.countEntry, h + 0x74, 4), std::memcpy(&r.hits, h + 0x68, 4);
                r.hero = ac->heroHandle();
                if (const uint8_t* hc = ac->image(r.hero)) std::memcpy(&r.heroStep, hc + 0xd8, 4);
                r.ped = ac->componentOf(7);
                if (const uint8_t* pc = ac->image(r.ped))
                    std::memcpy(&r.pedStep, pc + 0xd8, 4), std::memcpy(&r.pedAccel, pc + 0x74, 4), r.pedInUse = pc[0x94], r.pedHeld = pc[0x95], r.pedOwnerFree = pc[0xe4];
            }
            acRows.push_back(r);
        };
        std::vector<int> comm;  // the bot's communicator state after each frame (-1: none)
        s.bots = [&](int, const HostEnemies& e) { comm.push_back(e.knockUpCommState(7)); };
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
        // The ped's height against the take's bot, a row a frame from the knock up's entry (frame 110: row 0).
        const auto worst = [&](int row0, int row1) {
            float w = 0.0f;
            for (int row = row0; row < row1; ++row) w = std::max(w, std::fabs(ped[size_t(110 + row)].y - kTakeBot[row]));
            return w;
        };
        int top = 110;
        for (int i = 110; i < 200 && (bits[size_t(i)] & 8); ++i)
            if (ped[size_t(i)].y > ped[size_t(top)].y) top = i;
        std::printf("        the ped against dev/jumptoair-1's bot before the jump (frames 110 .. 131, the take's 5879 .. 5900): largest difference %.4f m; its top %.3f m in frame %d\n",
                    worst(0, 22), ped[size_t(top)].y, top);
        Check(bitOn == 110 && worst(0, 22) < 0.015f, name + ": the launcher's knock up is entered in frame 109 and rises as the take's (within 0.015 m a frame to the take's jump)");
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
            // No hero on his way: the communicator stays 0 and the rise is the plan's own (the take's bot would have topped at about row 28).
            std::printf("        frame 157: the ped at %.3f m (the take's bot, held up for the hero: %.3f m)\n", ped[157].y, kTakeBot[47]);
            bool none = true;
            for (int i = 110; i < bitOff - 1; ++i) none = none && comm[size_t(i)] == 0;
            Check(none, name + ": the bot's communicator stays at state 0 through the knock up");
            Check(top >= 136 && top <= 141 && std::fabs(ped[size_t(top)].y - 3.0f) < 0.005f && ped[157].y < kTakeBot[47] - 0.2f && bitOff > 0 && bitOff < 170,
                  name + ": without the jump the ped tops at 3.0 m about 0.5 s after the entry and has come down 0.2 m or more, soon out of its knock up, when the hero would have arrived");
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
        // The hero on his way (the communicator's state 2 with the time he needs): the bot's rise is planned again and it is at its top when he is there.
        bool up = true;
        for (int i = jta; i <= end; ++i) up = up && (bits[size_t(i)] & 8) && (i == jta || ped[size_t(i)].y >= ped[size_t(i - 1)].y - 1e-4f);
        std::printf("        the ped held up for the hero (frames 132 .. 159, the take's 5901 .. 5928): largest difference %.4f m; at the state's end %.3f m (the take %.3f m)\n",
                    worst(22, 50), ped[size_t(end)].y, kTakeBot[end - 110]);
        std::printf("        frame: host (take) ");
        for (int i = 110; i <= 158; i += 4) std::printf(" %d: %.3f (%.3f)", i, ped[size_t(i)].y, kTakeBot[i - 110]);
        std::printf("\n");
        Check(jta == 132 && up && worst(22, 50) < 0.03f && std::fabs(ped[size_t(end)].y - 3.0f) < 0.005f && top >= end - 1,
              name + ": while the hero jumps the ped keeps rising, slower, to its top of 3.0 m when he arrives, as the take's bot (within 0.03 m a frame)");
        // The communicator's state: 2 from the jump's first message to its last; then 4 (the jump's exit lets go: the fall is no air melee).
        bool coming = comm[size_t(jta - 1)] == 0;
        for (int i = jta; i < end; ++i) coming = coming && comm[size_t(i)] == 2;
        std::printf("        the communicator's state: %d before the jump, %d in its last frame, %d after its exit, %d a frame later\n", comm[size_t(jta - 1)], comm[size_t(end - 1)],
                    comm[size_t(end)], comm[size_t(end + 1)]);
        Check(coming && comm[size_t(end)] == 4, name + ": the communicator is at 2 (0x848f50) in every frame of the jump and at 4 (0x848ef0) after its exit into the fall");
        if (verbose)
            for (int i = 109; i < 300; ++i)
                std::printf("          %d ped %.3f (take %.3f) hero %.3f (take %.3f) bits %x %s\n", i, ped[size_t(i)].y, i >= 110 && i - 110 < kTakeRows ? kTakeBot[i - 110] : 0.0f,
                            r.frame[size_t(i)].pos.y - ground, i >= 110 && i - 110 < kTakeRows ? kTakeHero[i - 110] : 0.0f, bits[size_t(i)], r.frame[size_t(i)].state.c_str());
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
        {
            // HeroStateMeleeAir's processor OnEnter: 0x848f20 (3); its exit: 0x848ef0 (4), where the bot is in a knock up to take it.
            std::vector<int> enters;
            for (const PadRun::Move& m : r.moves)
                if (m.state == "melee_air" || m.state == "fall") enters.push_back(m.frame);
            int last = enters.back();
            while (last < int(r.frame.size()) && r.frame[size_t(last)].state == "melee_air") ++last;
            std::printf("        the communicator's state after the air moves' entries (frames %d, %d, %d): %d, %d, %d; after the last one's exit (frame %d): %d (bits %x)\n", enters[0],
                        enters[1], enters[2], comm[size_t(enters[0])], comm[size_t(enters[1])], comm[size_t(enters[2])], last, comm[size_t(last)], bits[size_t(last)]);
            Check(comm[size_t(enters[0])] == 3 && comm[size_t(enters[1])] == 3 && comm[size_t(enters[2])] == 3,
                  name + ": the communicator is at 3 (0x848f20) after each air move's entry");
            Check(comm[size_t(last)] == 4, name + ": and at 4 (0x848ef0) after the last air move's exit");
        }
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
        // (With the take's taps the next move comes 11 frames after a hit, before the clips' ends this checks.)
        if (!c.takeTaps) Check(clocks, name + ": each air move's clip runs on MSM2's clock (the impact 15 frames after the move's first; the sections' ends within 0.004 s of the take's)");
        if (r.hits(7) == 4) {
            const std::vector<int>& hf = r.hitFrames.at(7);
            std::printf("        the air hits in frames %d, %d, %d (the take's rows 65, 91, 119); the ped then at %.3f, %.3f, %.3f m (the take's bot at 2.714, 2.243, 2.743 m)\n",
                        hf[1], hf[2], hf[3], ped[size_t(hf[1])].y, ped[size_t(hf[2])].y, ped[size_t(hf[3])].y);
            Check(ped[size_t(hf[1])].y > 2.0f && ped[size_t(hf[2])].y > 2.0f && ped[size_t(hf[3])].y > 2.0f,
                  name + ": the ped is still up (above 2 m) at each of the three air hits");
            Check(std::fabs(ped[size_t(hf[1])].y - kTakeBot[65]) < 0.15f, name + ": at the first air hit it is where the take's bot is at its first (within 0.15 m)");
            // The hero after an air hit (the 15 frames after it): MSM2's stays where he is (dev/jumptoair-1 after the hit at 5944: at most 0.09 m forward,
            // 0.05 m back from there, while the bot drifts from 0.45 m to 1.0 m away); the host's went back 0.5 m while its ped fell away (round five).
            const float z0 = r.frame[size_t(hf[1])].pos.z;
            float fwd = 0.0f, back = 0.0f, apart0 = 0.0f, apart1 = 0.0f;
            for (int i = hf[1]; i <= hf[1] + 15; ++i) {
                fwd = std::max(fwd, r.frame[size_t(i)].pos.z - z0);
                back = std::max(back, z0 + fwd - r.frame[size_t(i)].pos.z);
            }
            apart0 = ped[size_t(hf[1])].z - r.frame[size_t(hf[1])].pos.z, apart1 = ped[size_t(hf[1] + 15)].z - r.frame[size_t(hf[1] + 15)].pos.z;
            std::printf("        the 15 frames after the first air hit: the hero at most %.3f m forward, %.3f m back from there (the take: 0.09, 0.05); the ped %.2f -> %.2f m "
                        "ahead of him (the take: 0.45 -> 1.0); at the second hit %.2f m (the take: 0.86)\n",
                        fwd, back, apart0, apart1, ped[size_t(hf[2])].z - r.frame[size_t(hf[2])].pos.z);
            Check(back < 0.15f && fwd < 0.35f, name + ": after the first air hit the hero stays (under 0.15 m back; 0.5 m before the ped was held up)");
            Check(apart1 > 0.8f && apart1 < 1.25f, name + ": and the ped drifts to about 1 m ahead of him, as the take's bot");
            if (c.takeTaps) {
                // The air combo's height motion. The take: dev/jumptoair-1 rows 65 / 91 / 119 are the hits (26 and 28 rows apart); dev/aircombat-1 5927 .. 5939 is
                // the component's life (the hit, the first update paused, the copy's steps -0.0333 .. -0.0125 at 0.0165 s, gone 11 frames after the hit with the hero's
                // move). On the 1/60 s frames the curve (-2 m/s, 8 m/s^2: HeightEaseOut -0.25 m in 0.25 s of entry #1) steps -0.03222, -0.03, -0.02778, ... -0.00222 m.
                const int h1 = hf[1], h2 = hf[2], h3 = hf[3];
                std::printf("        the air hits in frames %d, %d, %d: %d and %d frames apart (the take: 26, 28)\n", h1, h2, h3, h2 - h1, h3 - h2);
                Check(h2 - h1 >= 25 && h2 - h1 <= 27 && h3 - h2 >= 27 && h3 - h2 <= 30, name + ": the taps make the take's air combo: the hits 26 and 28 frames apart (within 1 frame)");
                std::printf("        the helper's pick at the hits: entry %d / %d / %d, count entry %d / %d / %d, hit count after %d / %d / %d\n", acRows[size_t(h1)].pick, acRows[size_t(h2)].pick,
                            acRows[size_t(h3)].pick, acRows[size_t(h1)].countEntry, acRows[size_t(h2)].countEntry, acRows[size_t(h3)].countEntry, acRows[size_t(h1)].hits, acRows[size_t(h2)].hits,
                            acRows[size_t(h3)].hits);
                Check(acRows[size_t(h1)].pick == 1 && acRows[size_t(h2)].pick == 1 && acRows[size_t(h3)].pick == 1 && acRows[size_t(h1)].countEntry == 0 && acRows[size_t(h3)].countEntry == 0,
                      name + ": the install's entry 1 (\"Drop on each basic air attack\": kAirCombo) is the pick for each air move, the count entry 0 (up to 4 hits)");
                Check(acRows[size_t(h1)].hits == 1 && acRows[size_t(h2)].hits == 2 && acRows[size_t(h3)].hits == 3, name + ": the hit count is 1, 2, 3 (MoveCount 1 each)");
                // The copy is made in the hit's frame and first updated in the next (dev/aircombat-1: made at 7927, first update 7928).
                Check(acRows[size_t(h1)].ped != 0 && acRows[size_t(h1)].pedStep == 0.0f && acRows[size_t(h1)].pedInUse == 1,
                      name + ": the ped's copy exists in the hit's frame with its first step not yet made");
                // The ped's copy: from the frame after a hit until the hero's move ends (the first move's: 11 frames in the take).
                int first = h1 + 1;
                while (first < int(acRows.size()) && !acRows[size_t(first)].ped) ++first;
                int last = first;
                while (last + 1 < int(acRows.size()) && acRows[size_t(last + 1)].ped == acRows[size_t(first)].ped) ++last;
                std::printf("        the ped's component: frames %d .. %d (%d frames after the hit; the take's 11), curve B in use %d held %d, acceleration %.3f, owner not checked %d\n", first, last,
                            last - h1, acRows[size_t(first)].pedInUse, acRows[size_t(first)].pedHeld, acRows[size_t(first)].pedAccel, acRows[size_t(first)].pedOwnerFree);
                Check(first == h1 + 1 && last - h1 >= 10 && last - h1 <= 13 && acRows[size_t(first)].pedInUse == 1 && acRows[size_t(first)].pedHeld == 0 &&
                          std::fabs(acRows[size_t(first)].pedAccel - 8.0f) < 1e-4f && acRows[size_t(first)].pedOwnerFree == 1,
                      name + ": the ped has the hero's component from the frame after the hit until his move ends (about 11 frames), curve B in use (8 m/s^2), owner not checked");
                // The hero's own component steps the same curve from his first unpaused update (the take's two components step alike, frame for frame; the host's hero
                // pause runs a frame longer than the ped's).
                int heroFrom = first;
                while (heroFrom <= last && acRows[size_t(heroFrom)].heroStep == 0.0f) ++heroFrom;
                bool same = heroFrom + 6 <= last;
                for (int n = 0; same && n < 6; ++n) {
                    const float v0 = -2.0f + 8.0f / 60.0f * float(n), v1 = v0 + 8.0f / 60.0f;
                    same = std::fabs(acRows[size_t(heroFrom + n)].heroStep - (v0 + v1) * 0.5f / 60.0f) < 1e-5f;
                }
                Check(same, name + ": the hero's component steps the same curve from his first unpaused update (-0.03222, -0.03, ... m)");
                // The frame after the hit is the hero's hit pause: his component stands (dev/aircombat-1 7928: both components' updates are paused, step 0).
                Check(acRows[size_t(h1 + 1)].hero && acRows[size_t(h1 + 1)].heroStep == 0.0f && acRows[size_t(h1 + 2)].heroStep < -0.03f,
                      name + ": the hero's component stands in the frame after the hit (his hit pause) and steps from the next");
                // The ped's steps are the component's: some offset j (the frames before its state takes them: the join, the hit pause) from which 8 frames of its
                // height change equal the curve's steps.
                if (verbose)
                    for (int i = h1; i < int(acRows.size()) && i < h3 + 45; ++i)
                        std::printf("          comp %d: hero %x step %.5f, ped %x step %.5f accel %.2f use %d hold %d, helper hits %d pick %d\n", i, acRows[size_t(i)].hero, acRows[size_t(i)].heroStep,
                                    acRows[size_t(i)].ped, acRows[size_t(i)].pedStep, acRows[size_t(i)].pedAccel, acRows[size_t(i)].pedInUse, acRows[size_t(i)].pedHeld, acRows[size_t(i)].hits,
                                    acRows[size_t(i)].pick);
                std::vector<float> dy;
                for (int i = h1; i < h2; ++i) dy.push_back(ped[size_t(i + 1)].y - ped[size_t(i)].y);
                if (verbose) {
                    std::printf("          ped dy after the first hit:");
                    for (const float d : dy) std::printf(" %.5f", d);
                    std::printf("\n");
                }
                int offset = -1;
                float worstStep = 1e9f;
                for (int j = 0; j < 12 && offset < 0; ++j)
                    for (int start = 0; start + 6 <= int(dy.size()) && offset < 0; ++start) {
                        float worst = 0.0f;
                        for (int n = 0; n < 6; ++n) {
                            const float v0 = -2.0f + 8.0f / 60.0f * float(j + n), v1 = v0 + 8.0f / 60.0f;
                            worst = std::max(worst, std::fabs(dy[size_t(start + n)] - (v0 + v1) * 0.5f / 60.0f));
                        }
                        if (worst < 5e-4f) offset = j, worstStep = worst;
                    }
                std::printf("        the ped's height change after the first hit matches the curve's steps (6 frames within 0.5 mm) from curve step %d on (largest difference %.5f m; the take's "
                            "bot consumes from step 2 in aircombat-1)\n", offset, worstStep);
                Check(offset >= 0 && offset <= 5, name + ": the ped's height change after the first hit is the curve's steps (-0.0322, -0.03, -0.0278 ... m)");
                // The window between the hits: the ped sinks as the take's bot (rows 65 .. 91: 2.714 -> 2.243 m, -0.471 m; today's host: -0.03 m).
                const float sink = ped[size_t(h2)].y - ped[size_t(h1)].y, takeSink = kTakeBot[91] - kTakeBot[65];
                std::printf("        the ped between the first and second hit: %.3f -> %.3f m (%.3f m; the take's bot %.3f -> %.3f m, %.3f m)\n", ped[size_t(h1)].y, ped[size_t(h2)].y, sink,
                            kTakeBot[65], kTakeBot[91], takeSink);
                Check(sink < takeSink * 0.65f && sink > takeSink * 1.25f, name + ": it sinks between the first and second hit (the take's 0.47 m: within 0.15 m)");
                // After the component is gone (the hero's move ended) the ped falls on at the last step's speed (BotStateKnockUp's vy), dy constant to a few mm.
                float fall = 0.0f, worstFall = 0.0f;
                for (int i = last + 3; i < last + 11 && i + 1 <= h2; ++i) {
                    const float d = ped[size_t(i + 1)].y - ped[size_t(i)].y;
                    if (i == last + 3) fall = d;
                    worstFall = std::max(worstFall, std::fabs(d - fall));
                }
                std::printf("        after the component: %.4f m a frame (%.2f m/s) for 8 frames, largest change %.5f m (the take: constant: dev/aircombat-1 vy -0.74 m/s)\n", fall, fall * 60.0f, worstFall);
                Check(fall < -0.008f && fall > -0.02f && worstFall < 5e-4f, name + ": and then falls on at that speed (0.6 .. 1.2 m/s, constant)");

                // ---- Round ten: the pair's heights through the hits, and the combo's end, against the take. The hero's height is his FEET origin as the manager has it (his
                // transform's y: pos.y - 1.0, 0.18 m standing), the ped's its origin on the rig's floor (0 standing); the take's heights are above the floor its hero and enemies
                // stand on (nav_hero and wt_upd y - 1.2126, the same origin convention for both).
                const auto heroFeet = [&](int f) { return r.frame[size_t(f)].pos.y - 1.0f; };
                // For each air hit k the frames from it to the next hit (the last: 13 frames) against the take's rows from its row (65 / 91 / 119) on.
                const int hitRow[3] = {65, 91, 119}, segLen[3] = {26, 28, 13};
                float worstPed = 0.0f, worstHero = 0.0f, worstPedShift = 0.0f, worstHeroShift = 0.0f;
                for (int k = 0; k < 3; ++k)
                    for (int j = 0; j < segLen[k]; ++j) {
                        const int f = hf[size_t(k + 1)] + j, row = hitRow[k] + j;
                        float bp = 1e9f, bh = 1e9f;
                        for (int sh = -1; sh <= 1; ++sh) {  // one frame either way: the take's frames are 0.0168 s, the hits and joins fall on other frames
                            if (row + sh < 0 || row + sh >= kTakeRows) continue;
                            bp = std::min(bp, std::fabs(ped[size_t(f)].y - kTakeBot[row + sh])), bh = std::min(bh, std::fabs(heroFeet(f) - kTakeHero[row + sh]));
                            if (sh == 0) worstPed = std::max(worstPed, bp), worstHero = std::max(worstHero, bh);
                        }
                        worstPedShift = std::max(worstPedShift, bp), worstHeroShift = std::max(worstHeroShift, bh);
                    }
                std::printf("        heights from each air hit to the next against the take's (rows 65 / 91 / 119): the ped's largest difference %.3f m (%.3f with one frame either way), "
                            "the hero's %.3f m (%.3f)\n", worstPed, worstPedShift, worstHero, worstHeroShift);
                Check(worstPed < 0.25f && worstHero < 0.25f, name + ": through the three air hits the ped and the hero stay within 0.25 m of the take's heights (the host before round ten: 0.56 and 0.70 m)");
                // The second hit lifts the pair (the move's reaction): the ped by 0.778 m and the hero by 0.576 m in the take, over the next 14 frames; 0.98 and 0.74 m on the host before
                // round ten, which let the guest and the hero leave the AirCombatMotion's steps (-0.2 m over the lift) out.
                float pedLift = 0.0f, heroLift = 0.0f, takePedLift = 0.0f, takeHeroLift = 0.0f;
                for (int j = 0; j < 15; ++j) {
                    pedLift = std::max(pedLift, ped[size_t(hf[2] + j)].y - ped[size_t(hf[2])].y), heroLift = std::max(heroLift, heroFeet(hf[2] + j) - heroFeet(hf[2]));
                    takePedLift = std::max(takePedLift, kTakeBot[91 + j] - kTakeBot[91]), takeHeroLift = std::max(takeHeroLift, kTakeHero[91 + j] - kTakeHero[91]);
                }
                std::printf("        the second hit's lift over 14 frames: the ped %.3f m (the take %.3f), the hero %.3f m (the take %.3f)\n", pedLift, takePedLift, heroLift, takeHeroLift);
                Check(std::fabs(pedLift - takePedLift) < 0.08f && std::fabs(heroLift - takeHeroLift) < 0.08f,
                      name + ": the second air hit lifts the ped and the hero as the take's does (within 0.08 m)");
                // The hero's height above the ped at each hit, and its largest through the combo.
                float maxOffset = -1e9f, takeMaxOffset = -1e9f;
                for (int row = 65; row < kTakeRows; ++row) takeMaxOffset = std::max(takeMaxOffset, kTakeHero[row] - kTakeBot[row]);
                int exit = hf[3];
                while (exit < int(r.frame.size()) && r.frame[size_t(exit)].state == "melee_air") ++exit;
                for (int f = hf[1]; f < exit; ++f) maxOffset = std::max(maxOffset, heroFeet(f) - ped[size_t(f)].y);
                float offsetErr = 0.0f;
                for (int k = 0; k < 3; ++k)
                    offsetErr = std::max(offsetErr, std::fabs((heroFeet(hf[size_t(k + 1)]) - ped[size_t(hf[size_t(k + 1)])].y) - (kTakeHero[hitRow[k]] - kTakeBot[hitRow[k]])));
                std::printf("        the hero above the ped: at the hits within %.3f m of the take's (+0.173, -0.154, +0.478 m); at most %.3f m through the combo (the take's rows 65 .. 131: %.3f m)\n",
                            offsetErr, maxOffset, takeMaxOffset);
                Check(offsetErr < 0.15f, name + ": at each air hit the hero is as far above the ped as the take's hero is (within 0.15 m)");
                Check(maxOffset < takeMaxOffset + 0.03f, name + ": the hero is never more above the ped than the take's (the host before round ten: 0.18 m more)");
                // After the last hit he does not climb: the take's hero stays within 0.01 m of his height at the hit.
                float climb = 0.0f;
                for (int f = hf[3]; f < exit; ++f) climb = std::max(climb, heroFeet(f) - heroFeet(hf[3]));
                std::printf("        after the last hit he climbs at most %.3f m (the take: 0.010 m)\n", climb);
                Check(climb < 0.05f, name + ": after the last air hit the hero does not climb (the host before round ten: 0.19 m)");
                // The state's end: 33 frames after the last hit in dev/jumptoair-1 (the move's clip), then the fall.
                std::printf("        HeroStateMeleeAir ends %d frames after the last hit (the take: 33), into the %s\n", exit - hf[3], r.frame[size_t(exit)].state.c_str());
                Check(exit - hf[3] >= 32 && exit - hf[3] <= 34 && r.frame[size_t(exit)].state == "fall", name + ": the air state ends 33 frames after the last hit, into the fall");
                // The fall from that frame eases in as the take's (the end phase): the drop from the end frame's height, frame by frame.
                float worstFallErr = 0.0f;
                for (int k = 0; k < 50 && exit + k < int(r.frame.size()); ++k)
                    worstFallErr = std::max(worstFallErr, std::fabs((r.frame[size_t(exit)].pos.y - r.frame[size_t(exit + k)].pos.y) - (kTakeFall[0] - kTakeFall[k])));
                std::printf("        the fall after it: the drop from the end frame, 50 frames, differs from the take's by %.3f m at most (+10: %.3f against %.3f m, +29: %.3f against %.3f m, +39: %.3f against "
                            "%.3f m)\n", worstFallErr, r.frame[size_t(exit)].pos.y - r.frame[size_t(exit + 10)].pos.y, kTakeFall[0] - kTakeFall[10],
                            r.frame[size_t(exit)].pos.y - r.frame[size_t(exit + 29)].pos.y, kTakeFall[0] - kTakeFall[29], r.frame[size_t(exit)].pos.y - r.frame[size_t(exit + 39)].pos.y,
                            kTakeFall[0] - kTakeFall[39]);
                Check(worstFallErr < 0.06f, name + ": the fall eases in over the end phase as the take's: its drop within 0.06 m of the take's for 50 frames (the host before round ten: 3.3 m)");
            }
        }
    }
    std::printf("%s\n", g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}
