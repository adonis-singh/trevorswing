// The active finisher (Y+B) on the host without a game: HostWam (gta/plugin/src/msm2host/wam.cpp) with Peter's WAM graph, the
// hero's real button cache (the snapshot of MSM2's, whose slot for kActiveFinisher 0x80012eae is the chord B+Y), a GTA ped as
// the target and HostFinisher's trackers and focus bars (finisher_host.h), over a fake hero.
//   finisher_press_host <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc>
// Checks (each prints ok / FAIL): with full bars and a living ped in range, Y+B buffers the picker's slot 6 as kind 6 (the chord
// is the cache's), the graph runs ButtonType -> CanDoFinisherOnTarget ... and picks a Finisher action whose targets are the ped,
// X on the same setup picks no finisher; starting the move spends -100 x level through AddFocus (one full bar of three) and the
// events AddFocus posts follow. Without full bars (one bar short), with the ped out of the finisher's range, with the ped
// dead, Y alone, B alone: no finisher is picked and the buffered press is dropped. The move start leaves the combo state of
// MoveStarted (depth, +0x134 = the ped).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "msm2/finisher.h"
#include "msm2/melee_manager.h"
#include "msm2/melee_transition.h"
#include "msm2/wam_picker.h"
#include "mxcsr.h"
#include "tminput.h"
#include "wam.h"

using namespace msm2host;

namespace {

int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}

struct TrapHunter final : msm2::hunter::HunterEngine {
    Mat4 HeroMatrix() override { __builtin_trap(); }
    bool EntityPos(uint32_t, Vec3*) override { __builtin_trap(); }
    uint32_t IssueRay(const Vec3&, const Vec3&) override { __builtin_trap(); }
    bool RayHit(uint32_t, Vec3*) override { __builtin_trap(); }
    void SetBatchFlags(uint16_t) override { __builtin_trap(); }
    void ClearBatchFlags(uint16_t) override { __builtin_trap(); }
};

// The hero on a flat floor facing +z; everything MSM2 reads from a state the test does not run is the standing hero's.
struct FakeHero final : WamHero {
    HostTmInput input;
    TrapHunter engine;
    msm2::hunter::Hunter swingHunter{};
    alignas(16) uint8_t moverImage[0x780] = {};
    uint32_t rngState[4] = {0x1234567u, 0x2345678u, 0x3456789u, 0x456789au};
    uint32_t frameCount = 0;
    explicit FakeHero(const std::string& buttons) : input(buttons) {
        const float contact = 1.0f, up[3] = {0, 1, 0};
        std::memcpy(moverImage + 0x6dc, &contact, 4);
        std::memcpy(moverImage + 0x2ec, up, 12);
    }
    Mat4 matrix() override {
        Mat4 m{};
        m.r[0] = {1, 0, 0, 0};
        m.r[1] = {0, 1, 0, 0};
        m.r[2] = {0, 0, 1, 0};
        m.r[3] = {0, 0, 0, 1};
        return m;
    }
    msm2::input::ButtonCache& buttons() override { return input.cache(); }
    float stickAmount() override { return 0.0f; }
    Vec3 stickDirection() override { return {0, 0, 1}; }
    float inputWindow() override { return 0.2f; }
    uint32_t tmFrame() override { return frameCount; }
    float animTime() override { return 0.0f; }
    uint8_t combatState() override { return 3; }
    bool abilityLocked(uint32_t) override { return false; }
    const uint8_t* mover() override { return moverImage; }
    Vec3 moverVelocity() override { return {0, 0, 0}; }
    bool trackerSprint() override { return false; }
    msm2::hunter::Hunter& hunter() override { return swingHunter; }
    msm2::hunter::HunterEngine& hunterEngine() override { return engine; }
    bool swingAttachPoint(const Vec3&) override { return false; }
    uint32_t* rng() override { return rngState; }
    uint32_t currentAnim() override { return 0; }
    uint32_t probeAnim(uint32_t) override { return 0; }
    void releaseAnim(uint32_t) override {}
    float animDuration(uint32_t) override { return 1.0f; }
    uint32_t animClass(uint32_t) override { return 0; }
    float animEvent(uint32_t, uint32_t) override { return -1.0f; }
    float animParam(uint32_t) override { return 0.0f; }
    std::vector<float> animEvents(uint32_t, uint32_t) override { return {}; }
    std::vector<std::vector<std::pair<uint32_t, uint32_t>>> animEventData(uint32_t, uint32_t) override { return {}; }
    const msm2::animgraph::Instance* currentOf(uint32_t) override { return nullptr; }
    bool macro(uint32_t) override { return false; }
    const uint8_t* beamIdle() override { return nullptr; }
    bool wallGrasp() override { return false; }
    void trackerFallMode0() override {}
    void trackerF146() override {}
};

constexpr uint16_t kX = 0x4000, kY = 0x8000, kB = 0x2000;
constexpr float kDt = 1.0f / 60.0f;

struct Rig {
    FakeHero hero;
    HostWam wam;
    double now;
    std::vector<WorldPed> peds;
    Rig(const char* const* argv)
        : hero(argv[4]), wam(argv[2], argv[3], hero, loadFinisherInstall(msm2::assets::Archives(argv[1]))), now(hero.input.startTime() + 1.0) {
        wam.reset(now);
        WorldPed p;
        p.entity = 7;
        p.m.r[0] = {-1, 0, 0, 0};
        p.m.r[1] = {0, 1, 0, 0};
        p.m.r[2] = {0, 0, -1, 0};
        p.m.r[3] = {0, 0, 1.5f, 1};
        p.visible = true;
        p.groundTime = 2.0f;
        p.health = 150.0f;
        peds.push_back(p);
        for (int i = 0; i < 5; ++i) frame(0);  // the trackers' first updates and the picker's idle frames
    }
    // One frame: the pad into the cache, HostWam's frame and updates.
    void frame(uint16_t buttons) {
        now += kDt;
        ++hero.frameCount;
        hero.input.frame({buttons, 0, 0, 0, 0, 0, 0}, now, kDt);
        wam.frame(now, now, kDt, peds);
        wam.update();
    }
    void fillBars(int full) {  // the bars as a fight leaves them: `full` bars of three full, the next one a little filled
        HostFinisher& f = wam.finisher();
        f.resetFocus(0.0f);
        msm2::finisher::AddFocus(f.focus(), full * 100.0f + (full < 3 ? 40.0f : 0.0f), 0, f);
        f.takeEvents();
    }
    uint32_t fullBars() { return wam.finisher().focus().at<uint32_t>(msm2::finisher::Focus::kFull); }
};

// The action name of a move.
std::string Name(HostWam& w, uint32_t move) {
    const msm2::wam::WamMove* m = w.move(move);
    if (!m) return "(none)";
    return std::string(*reinterpret_cast<const char* const*>(m->def + 0x28), *reinterpret_cast<const uint32_t*>(m->def + 0x30));
}

// Holds `buttons` for `frames` frames asking for a move each frame (as the ground states' transition does); returns the first
// move picked, its name, and whether any frame picked one.
struct Pick {
    bool found = false;
    uint32_t move = 0;
    std::string name = "(none)";
    uint32_t targets = 0;
    int32_t targetCount = 0;
    int frame = -1;
};
Pick Press(Rig& r, uint16_t buttons, int frames) {
    Pick p;
    for (int i = 0; i < frames && !p.found; ++i) {
        r.frame(buttons);
        msm2::state::WamAttack q;
        if (r.wam.query(q)) {
            p.found = true;
            p.move = q.move;
            p.name = Name(r.wam, q.move);
            p.targetCount = q.targetCount;
            p.targets = q.target;
            p.frame = i;
        }
    }
    return p;
}

bool IsFinisher(const std::string& n) { return n.rfind("Finisher", 0) == 0; }

void Scenario(const char* const* argv) {
    // 0. The play gate (traversal.h g_finishers): off, full bars and a ped in front pick nothing.
    {
        Rig r(argv);
        r.fillBars(3);
        msm2host::g_finishers = false;
        const Pick p = Press(r, kY | kB, 12);
        Check(!(p.found && IsFinisher(p.name)), "with the gate off Y+B picks no Finisher action");
        msm2host::g_finishers = true;
    }
    // 1. Y+B with full bars and a living ped in front.
    {
        Rig r(argv);
        Check(std::fabs(r.wam.finisher().focus().fill(0) - 10.38f) < 1e-4f && r.fullBars() == 0, "the hero starts with the save's bars (10.38 of the first)");
        r.fillBars(3);
        Check(r.fullBars() == 3, "the bars are full (3 of 3)");
        const msm2::finisher::Tracker* t = r.wam.finisher().trackerOf(r.wam.actorOf(r.wam.pedHandle(7)));
        Check(t != nullptr, "the ped has a WAMFinisherStateTracker");
        Check(t && (t->at<uint8_t>(msm2::finisher::Tracker::kState) & 1), "the tracker says possible (0xfc4a40 with the image's switches)");
        Check(t && t->at<uint32_t>(msm2::finisher::Tracker::kLevel) == 1, "level 1 (the standard enemy's one bar)");
        float scale = 0;
        const uint64_t actor = r.wam.actorOf(r.wam.pedHandle(7));
        Check(r.wam.finisher().damageScale(actor, &scale) && scale == 100.0f, "the damage scale of a healthy ped: percent 1 x the health span 100 (0xfc4440)");
        Check(r.wam.finisher().canFinish(actor, 1) && !r.wam.finisher().canFinish(actor, 0), "CanFinish: one bar yes, none no (level 1)");
        const Pick p = Press(r, kY | kB, 12);
        std::printf("      Y+B picked %s (frame %d)\n", p.name.c_str(), p.frame);
        Check(p.found && IsFinisher(p.name), "Y+B with full bars picks a Finisher action");
        Check(p.found && p.targetCount == 1 && p.targets == r.wam.pedHandle(7), "its target is the ped");
        if (p.found && IsFinisher(p.name)) {
            Check(p.name == "FinisherGround", "a healthy ped on the ground: FinisherGround (the kill variant: CanKill 0xfc4320)");
            std::printf("      state type %08x\n", r.wam.stateType(p.move));
            Check(r.wam.stateType(p.move) == msm2::state::kWamStateSynced, "the move's HeroStateType is Synced (HostMeleeSynced runs it)");
            const bool started = r.wam.start(p.move, 2);  // flags 2: no anim damage (the fake hero has no graph)
            Check(started, "the melee manager starts the move");
            const auto sent = r.wam.takeStartHits();
            Check(sent.size() == 1 && sent[0].ped == 7, "the start packet goes to the ped");
            if (!sent.empty()) {
                std::printf("      packet: amount %g, request flags %08x\n", sent[0].packet.amount, sent[0].packet.requestFlags);
                Check((sent[0].packet.requestFlags & msm2::melee::kKill) != 0, "a FinisherGround kills (kKill set)");
                Check((sent[0].packet.requestFlags & msm2::melee::kForceReact) != 0, "and forces the reaction (kForceReact)");
            }
            Check(r.fullBars() == 2, "MoveStarted spent one bar: 2 of 3 full");
            const auto& fill = r.wam.finisher().focus();
            Check(fill.fill(0) == 100.0f && fill.fill(1) == 100.0f && fill.fill(2) == 0.0f, "the third bar emptied (-100 x level 1)");
            const auto& u = r.wam.user();
            Check(u.lastTarget == r.wam.pedHandle(7), "MoveStarted: +0x134 is the ped");
            bool loss = false;
            for (const auto& e : r.wam.finisher().takeEvents()) loss |= e.hash == msm2::finisher::kEventFullLoss;
            Check(loss, "AddFocus posted the full-bars-lost event");
            // The hit window and the move's end (0xfba930 / 0xfba8e0) run without an unhosted call.
            r.wam.hitWindowStart();
            r.wam.hitWindowEnd();
            r.wam.endMove();
            Check((reinterpret_cast<const uint8_t*>(&r.wam.user())[0x16c] & 0xc) == 0, "the move's end cleared the finisher's flags (+0x16c bits 2, 3)");
        }
    }
    // 2. X on the same setup is no finisher.
    {
        Rig r(argv);
        r.fillBars(3);
        const Pick p = Press(r, kX, 12);
        std::printf("      X picked %s\n", p.name.c_str());
        Check(p.found && !IsFinisher(p.name), "X with full bars picks a melee action, not a finisher");
    }
    // 3. Not enough bars: two bars of three full, level 1: still a finisher. Below one full bar: none.
    {
        Rig r(argv);
        r.fillBars(1);
        Check(r.fullBars() == 1, "one full bar");
        const Pick p = Press(r, kY | kB, 12);
        Check(p.found && IsFinisher(p.name), "one full bar is enough for a level-1 ped");
    }
    {
        Rig r(argv);
        r.fillBars(0);
        Check(r.fullBars() == 0, "no full bar (40 of 100 in the first)");
        const Pick p = Press(r, kY | kB, 12);
        std::printf("      Y+B without a full bar picked %s\n", p.name.c_str());
        Check(!p.found, "Y+B without a full bar picks nothing (InCombo is false, the press is dropped)");
    }
    // 4. A ped out of the finisher's range, a dead ped.
    {
        Rig r(argv);
        r.peds[0].m.r[3].z = 12.0f;
        r.fillBars(3);
        const Pick p = Press(r, kY | kB, 12);
        Check(!p.found || !IsFinisher(p.name), "a ped 12 m away: no finisher");
    }
    {
        Rig r(argv);
        r.peds[0].dead = true;
        r.peds[0].health = 100.0f;
        r.fillBars(3);
        r.frame(0);
        const Pick p = Press(r, kY | kB, 12);
        Check(!p.found || !IsFinisher(p.name), "a dead ped: no finisher");
        Check(!r.wam.finisher().canFinish(r.wam.actorOf(r.wam.pedHandle(7)), 3), "the dead ped's tracker is not possible (0xfc4a40: dead health)");
    }
    {
        Rig r(argv);
        r.peds[0].botFlags = 0x20000;  // kActiveFinisherImmune
        r.fillBars(3);
        r.frame(0);
        const Pick p = Press(r, kY | kB, 12);
        Check(!p.found || !IsFinisher(p.name), "a ped immune to active finishers (WAMTarget flag 0x20000): no finisher");
    }
    // 5. Y alone, B alone.
    for (const uint16_t b : {kY, kB}) {
        Rig r(argv);
        r.fillBars(3);
        const Pick p = Press(r, b, 12);
        Check(!p.found || !IsFinisher(p.name), b == kY ? "Y alone: no finisher" : "B alone: no finisher");
    }
    // 6. A hit rewards focus: the install's Energies.MeleeDefault, and DefaultKill for a kill.
    {
        Rig r(argv);
        r.fillBars(0);
        const float before = r.wam.finisher().focus().fill(0);
        r.wam.finisher().reward(false);
        const float gain = r.wam.finisher().focus().fill(0) - before;
        Check(std::fabs(gain - 3.0f) < 1e-4f, "a hit gives Energies.MeleeDefault (3)");
        const float mid = r.wam.finisher().focus().fill(0);
        r.wam.finisher().reward(true);
        Check(std::fabs(r.wam.finisher().focus().fill(0) - mid - 5.0f) < 1e-4f, "a hit that kills gives MeleeDefault + DefaultKill (3 + 2)");
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 5) {
        std::fprintf(stderr, "usage: finisher_press_host <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc>\n");
        return 2;
    }
    GameMxcsr game;
    try {
        Scenario(argv);
    } catch (const std::exception& e) {
        std::printf("FAIL  exception: %s\n", e.what());
        return 1;
    }
    std::printf("finisher_press_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
