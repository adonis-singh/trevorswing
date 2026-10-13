// Two clip events of round two's graph data (TSAG0006) read through the whole traversal (msm2host::makePorted), each in a scenario that fails without it:
//  1. The combo's window. The WAM picker's lock-on entry (port/wam/picker.cpp LockOnEntry 0xfca200) ends at the playing move's ComboWindowEndEvent: 1.0363 s into
//     Combo_Ground_1's 2.1 s clip (MSM2's own answer in dev/wampick-2; without the event the entry ended at 0.8687 s). A ped that survives the first hit stands 1.6 m
//     ahead (the ped rig, one_hit off); X, then X again 0.87 s into the first hit: the second hit of the combo (class Combo_Ground_2) follows. 1.10 s into it: it does
//     not (the press starts a new first hit when the move is over). The window is on the clip's time: with the clip's rate from the move's timed sections
//     (AnimRateWindowController: 0.8687 s of clip in 0.70 s, and the hit pause's three frames) the clip passes 1.0363 s about 0.92 s after the move's first
//     frame, where a clip at rate 1 passed it 1.09 s after (the gap was 0.95 s then).
//  2. The dodge's time scale start. HeroDodgeManager_Start 0x1088d40 keeps the dodge clip's HeroDodgeTimeScaleStartEvent time in +0x1cfc (0x3256ed0(actor, 0xa1d4a502,
//     0)); the manager update 0x108dde0 starts the recovery time scale 0x108a940 once the hero graph's layer 0 time reaches it (DodgeManagerRecovery). Without the
//     event (+0x1cfc -1) Start starts it at once.
//     - The jump dodge off a wall (WallGrasp_Dodge, the event at 0.1333 s; dodge_host's dodge_wall_jump) inside the perfect window of a registered attack: the game
//       time scale (ThreatOutput::timeScale, the plugin's SET_TIME_SCALE) stays 1 until the frame after the clip passes the event, then runs the perfect dodge's
//       envelope down and back to 1.
//     - The ground roll (Dodge_Ground, no event) inside the perfect window: the envelope starts on the frame after the dodge's first.
//   combat_events_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>
#include "ped_world.h"
#include "planes_world.h"
#include "threat_host.h"

using namespace msm2host;
using namespace msm2host::pedrig;

namespace {

constexpr uint32_t kComboGround1 = 0x017bc414, kComboGround2 = 0x987295ae, kWallGraspDodge = 0x0292086c, kDodgeGround = 0xec2a937d;
constexpr uint32_t kTimeScaleStart = 0xa1d4a502;  // HeroDodgeTimeScaleStartEvent

// X at a surviving ped, X again `gap` frames (60 Hz) after the first hit's state began: the hero graph's layer 0 classes in the melee state, in order.
std::vector<uint32_t> Combo(const char* const* argv, int gap, bool* threw) {
    PedWorld world;
    world.ped[7].m = PedAt(0, 1.6f);
    GraphSwingAnim anim(argv[2], argv[3], "peter");
    HostEnemies enemies(argv[2], argv[3], argv[4]);
    auto traversal = makePorted(argv[1], anim);
    traversal->setGuests(&enemies);
    g_oneHit = false;
    Seed seed{{0, kPedOrigin, 0}, {}, {0, 0, 1}, pedrig::kCamera, 0.0f, 0.0f};
    seed.ground = true;
    traversal->enter(seed, world);
    Observed observed{seed.pos, seed.vel};
    std::vector<uint32_t> classes;
    int first = -1;
    for (int f = 0; f < 420; ++f) {
        Pad pad;
        if (f >= 60 && f < 65) pad.buttons = Pad::X;
        if (first >= 0 && f >= first + gap && f < first + gap + 5) pad.buttons = Pad::X;
        Output out{};
        try {
            out = traversal->step(pedrig::kDt, pedrig::kDt, pad, observed, world);
            enemies.frame(world, 0.0, pedrig::kDt, out.enemy);
        } catch (const std::exception& e) {
            std::printf("      frame %d threw: %s\n", f, e.what());
            *threw = true;
            break;
        }
        observed = {out.pos, out.vel};
        if (std::string(out.state) != "melee_synced") continue;
        if (first < 0) first = f;
        const msm2::animgraph::Instance* in = anim.hero().Current(0);
        const uint32_t cls = in ? in->cls->hash() : 0;
        if (classes.empty() || classes.back() != cls) classes.push_back(cls);
    }
    return classes;
}

// A dodge inside an attack's perfect window, per frame from the dodge state's first.
struct Dodge {
    bool threw = false, entered = false;
    uint32_t cls = 0, result = 0;  // the dodge's class; the attack's dodge result (0x1088650: 3 perfect)
    float eventTime = -1;          // the class's HeroDodgeTimeScaleStartEvent on the host graph (-1 none)
    int firstPast = -1;            // frames into the dodge at which the clip time first is at or past eventTime
    int firstSlow = -1;            // and at which the time scale first is below 1
    float lowest = 1.0f;
    bool back = false;             // the time scale is 1 again afterwards
};

template <class World>
Dodge Play(const char* const* argv, World& world, const Seed& seed, float dt, int frames, const char* state, int impact, const std::function<Pad(int, const std::string&, int)>& pad) {
    Dodge d;
    GraphSwingAnim anim(argv[2], argv[3], "peter");
    auto traversal = makePorted(argv[1], anim);
    traversal->enter(seed, world);
    Observed observed{seed.pos, seed.vel};
    std::string last;
    int enteredAt = 0, into = -1;
    for (int f = 0; f < frames; ++f) {
        ThreatInput in;
        in.actors.push_back({7, {seed.pos.x, seed.pos.y + 0.3f, seed.pos.z + 1.6f}, true, ThreatClass::Melee});
        if (f == 0) in.ops.push_back({ThreatOp::Kind::Register, 7, ThreatClass::Melee, false, impact * dt});
        traversal->threat(in);
        Output out{};
        try {
            out = traversal->step(dt, dt, pad(f, last, f - enteredAt), observed, world);
        } catch (const std::exception& e) {
            std::printf("      frame %d threw: %s\n", f, e.what());
            d.threw = true;
            break;
        }
        observed = {out.pos, out.vel};
        if (last != out.state) enteredAt = f, last = out.state;
        const ThreatOutput* t = out.threats;
        if (!t) continue;
        if (last == state && !d.entered) {
            d.entered = true, into = 0;
            const msm2::animgraph::Instance* c = anim.hero().Current(0);
            d.cls = c ? c->cls->hash() : 0;
            if (c)
                if (const auto e = anim.hero().FirstEvent(*c, kTimeScaleStart)) d.eventTime = e->time;
            for (const auto& x : t->dodged) d.result = x.result;
        } else if (into >= 0) {
            ++into;
        }
        if (into < 0) continue;
        if (last == state && d.firstPast < 0 && d.eventTime >= 0.0f && anim.heroGraph().LayerTime(0) >= d.eventTime) d.firstPast = into;
        if (t->timeScale < 1.0f && d.firstSlow < 0) d.firstSlow = into;
        d.lowest = std::fmin(d.lowest, t->timeScale);
        d.back = d.firstSlow >= 0 && t->timeScale == 1.0f;
    }
    return d;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: combat_events_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>\n");
        return 2;
    }
    GameMxcsr game;
    // 1. The combo window.
    for (const auto& [gap, continues] : {std::pair{52, true}, std::pair{66, false}}) {
        bool threw = false;
        const std::vector<uint32_t> c = Combo(argv, gap, &threw);
        char n[96];
        std::snprintf(n, sizeof n, "X again %.2f s into the first hit", gap / 60.0f);
        std::string seq;
        for (const uint32_t h : c) {
            char b[16];
            std::snprintf(b, sizeof b, " %08x", h);
            seq += b;
        }
        std::printf("      %s: the melee state's classes%s\n", n, seq.c_str());
        Check(!threw && !c.empty() && c.front() == kComboGround1, std::string(n) + ": the first press is Combo_Ground_1");
        const bool second = std::find(c.begin(), c.end(), kComboGround2) != c.end();
        Check(second == continues, std::string(n) + (continues ? ": inside the combo window (ComboWindowEndEvent 1.0363 s): Combo_Ground_2 follows"
                                                              : ": past the combo window: no Combo_Ground_2"));
    }
    // 2a. The jump dodge off a wall, 30 Hz as dodge_host: B in the air toward a wall 5 m ahead, A six frames into DodgeToWall (the jump dodge begins at frame 18);
    //     the attack registered at frame 0 with its impact at frame 19.
    {
        planes::Planes world;
        world.planes.push_back({{0, 0, -1}, -5.0f});
        const Seed seed{{0, kPedOrigin + 3.0f, 0}, {0, 0, 2}, {0, 0, 1}, pedrig::kCamera, 0.0f, 0.0f, {}};
        const Dodge d = Play(argv, world, seed, 1.0f / 30.0f, 90, "jump_dodge", 19, [](int f, const std::string& state, int in) {
            Pad pad;
            if (f >= 2 && f < 6) pad.buttons = Pad::B;
            if (state == "dodge_to_wall" && in >= 6 && in < 10) pad.buttons = Pad::A;
            return pad;
        });
        std::printf("      the wall's jump dodge: class %08x, dodge result %u, the event at %.4f s, the clip past it %d frames in, the time scale below 1 from %d frames in, "
                    "lowest %.3f\n", d.cls, d.result, d.eventTime, d.firstPast, d.firstSlow, d.lowest);
        Check(!d.threw && d.entered && d.cls == kWallGraspDodge && d.result == 3, "the wall's jump dodge: WallGrasp_Dodge, a perfect dodge of the attack");
        Check(d.eventTime > 0.05f, "the wall's jump dodge: its clip carries HeroDodgeTimeScaleStartEvent");
        Check(d.firstPast > 1 && d.firstSlow == d.firstPast + 1, "the wall's jump dodge: the time scale starts on the frame after the clip passes the event, not with the dodge");
        Check(d.lowest < 0.35f && d.back, "the wall's jump dodge: the perfect dodge's envelope runs down and back to 1");
    }
    // 2b. The ground roll, 60 Hz on the ped rig's floor: the attack's impact at frame 96, B six frames before it.
    {
        PedWorld world;
        Seed seed{{0, kPedOrigin, 0}, {}, {0, 0, 1}, pedrig::kCamera, 0.0f, 0.0f};
        seed.ground = true;
        const Dodge d = Play(argv, world, seed, pedrig::kDt, 240, "roll", 96, [](int f, const std::string&, int) {
            Pad pad;
            if (f >= 90 && f < 95) pad.buttons = Pad::B;
            return pad;
        });
        std::printf("      the ground roll: class %08x, dodge result %u, the event at %.4f s, the time scale below 1 from %d frames in, lowest %.3f\n", d.cls, d.result,
                    d.eventTime, d.firstSlow, d.lowest);
        Check(!d.threw && d.entered && d.cls == kDodgeGround && d.result == 3, "the ground roll: Dodge_Ground, a perfect dodge of the attack");
        Check(d.eventTime < 0.0f && d.firstSlow == 1, "the ground roll: no HeroDodgeTimeScaleStartEvent on its clip, the time scale starts with the dodge");
        Check(d.lowest < 0.35f && d.back, "the ground roll: the perfect dodge's envelope runs down and back to 1");
    }
    std::printf("combat_events_host: %s\n", g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}
