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
#include "actor_events.h"
#include "wam_press_rig.h"

using namespace msm2host;
using namespace msm2host::rig;

namespace {

bool IsFinisher(const std::string& n) { return n.rfind("Finisher", 0) == 0; }

void Scenario(const char* const* argv) {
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
            {  // the stand-in object holds the class's default image (the exe's constructor: +0xa0 1, +0xa4 2, +0xad 1), not zeros
                const msm2::wam::WamMove* wm = r.wam.move(p.move);
                const uint8_t* type = wm ? *reinterpret_cast<const uint8_t* const*>(wm->def + 0x258) : nullptr;
                uint32_t pos = 0, rot = 0;
                if (type) std::memcpy(&pos, type + 0xa0, 4), std::memcpy(&rot, type + 0xa4, 4);
                Check(type && pos == 1 && rot == 2 && type[0xad] == 1 && type[0xa8] == 0 && type[0xac] == 0 && type[0xae] == 0,
                      "its HeroStateType has the class's default anchor kind 1 (AnchorPosType), mode 2 (AnchorRotType) and SnapOnImpactFrames, as the finishers of dev/finisher-feel-4");
            }
            takeActorEvents();
            takeEnemyActorEvents();
            const bool started = r.wam.start(p.move, 2);  // flags 2: no anim damage (the fake hero has no graph)
            Check(started, "the melee manager starts the move");
            {  // The start's messages (0xfba4f0): the hero's HeroActiveFinisherStartedEvent (Finisher_Start) and the ped's ActiveFinisherStartedVictimSideEvent
               // (CHR_ENM_IsFinisherTarget_On), which the Conduits answer (HeroAudio).
                int heroStarts = 0;
                uint32_t target = 0;
                for (const ActorEvent& e : takeActorEvents())
                    if (e.hash == 0x259ccc86) ++heroStarts, std::memcpy(&target, e.payload.data() + 0x138, 4);
                Check(heroStarts == 1 && target == r.wam.pedHandle(7), "the start sends the hero HeroActiveFinisherStartedEvent once, with the ped's handle at +0x138");
                int victims = 0;
                for (const EnemyActorEvent& e : takeEnemyActorEvents())
                    if (e.hash == 0xa8b23d43 && e.ped == 7) ++victims;
                Check(victims == 1, "the start sends the ped ActiveFinisherStartedVictimSideEvent once");
            }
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
            takeActorEvents();
            takeEnemyActorEvents();
            r.wam.hitWindowStart();
            r.wam.hitWindowEnd();
            {  // The hit window's messages (0xfba930): HeroActiveFinisherCompleteEvent (Finisher_Stop) and ActiveFinisherFinishedVictimSideEvent (CHR_ENM_IsFinisherTarget_Off).
                int heroEnds = 0;
                uint32_t target = 0;
                for (const ActorEvent& e : takeActorEvents())
                    if (e.hash == 0xfbcbf4a2) ++heroEnds, std::memcpy(&target, e.payload.data() + 0x138, 4);
                Check(heroEnds == 1 && target == r.wam.pedHandle(7), "the hit window sends the hero HeroActiveFinisherCompleteEvent once, with the ped's handle");
                int victims = 0;
                for (const EnemyActorEvent& e : takeEnemyActorEvents())
                    if (e.hash == 0xe1f35ae4 && e.ped == 7) ++victims;
                Check(victims == 1, "the hit window sends the ped ActiveFinisherFinishedVictimSideEvent once");
            }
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
    // 7. The impact path of the move: the clip runs through its NoTargetTime and its impact; the impact component's damage
    // requests reach the ped as the move's kill packet (round three: Component::Fire, the gate, the damage request).
    {
        Rig r(argv);
        r.fillBars(3);
        const Pick p = Press(r, kY | kB, 12);
        r.hero.clipOn = true;
        r.hero.clip.rate = 1.0f;
        r.hero.clip.duration = FakeHero::kDuration;
        r.hero.clip.phase = 0.0f;
        const bool started = p.found && r.wam.start(p.move, 0);  // flags 0: the anim damage (the impact component) starts
        Check(started, "the finisher starts with its impact component (flags 0)");
        const auto sent = r.wam.takeStartHits();
        const uint8_t* c = r.wam.impactComponent();
        Check(c != nullptr, "the move added the AnimImpactEventManager");
        auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, c + o, 4); return v; };
        auto f32 = [&](size_t o) { float v; std::memcpy(&v, c + o, 4); return v; };
        if (c) {
            std::printf("      impact component: kind %d, %u impact(s), first at %g s, NoTargetTime %g s, targets %u\n", int32_t(u32(0x1168)), u32(0x1150),
                        f32(0x1078), f32(0x1178), u32(0x115c));
            Check(int32_t(u32(0x1168)) == 2 && u32(0x1150) == 1 && std::fabs(f32(0x1178) - FakeHero::kNoTargetTime) < 1e-6f,
                  "kind 2 (synced with a target), one impact, the NoTargetTime kept (it is before the impact)");
        }
        bool threw = false;
        std::string what;
        std::vector<std::pair<int, int>> codes;  // (code, impact) as the requests came
        float firstAt = -1, secondAt = -1;
        try {
            for (int f = 0; f < 130; ++f) {  // 2.17 s of the clip
                r.hero.clip.phase = (float(f) * kDt) / FakeHero::kDuration;
                r.frame(0);
                const auto& rh = r.wam.requestHits();
                while (codes.size() < rh.size()) {
                    codes.push_back({rh[codes.size()].code, rh[codes.size()].impact});
                    (codes.size() == 1 ? firstAt : secondAt) = float(f) * kDt;
                }
            }
        } catch (const std::exception& e) {
            threw = true;
            what = e.what();
        }
        if (threw) std::printf("      exception: %s\n", what.c_str());
        Check(!threw, "the clip runs through its NoTargetTime and impact without an exception");
        const auto& rh = r.wam.requestHits();
        std::printf("      %zu damage request(s) to the ped: first at %.3f s, second at %.3f s\n", rh.size(), firstAt, secondAt);
        Check(rh.size() == 2, "two damage requests: the no-target hit and the impact");
        if (rh.size() == 2) {
            Check(rh[0].code == 1 && rh[0].impact == -1, "the first is the no-target hit (code 1, no impact)");
            Check(rh[1].code == 2 && rh[1].impact == 0, "the second is the impact (code 2, impact 0)");
            Check(firstAt >= FakeHero::kNoTargetTime - kDt && firstAt <= FakeHero::kNoTargetTime + 2 * kDt, "the no-target hit at the clip's NoTargetTime");
            Check(secondAt >= FakeHero::kImpactTime - kDt && secondAt <= FakeHero::kImpactTime + 2 * kDt, "the impact at the clip's impact time");
            for (const auto& h : rh) {
                Check(h.ped == 7 && (h.packet.requestFlags & msm2::melee::kKill) != 0, "the request carries the ped's kill packet (kKill)");
            }
        }
        Check(c && int32_t(u32(0x1164)) == 2 && u32(0x1178) == 0xbf800000u && c[0x1138] == 1,
              "the component ends with hit result 2, the no-target time spent and the impact fired");
        Check(r.wam.attackFailed() == 0, "no AttackFailedEvent");
        (void)sent;
    }
    // 6. The host's rule (g_focusFull): the bars are full from the first frame and again the frame after a finisher's spend.
    {
        Rig r(argv);
        g_focusFull = true;
        Check(r.fullBars() == 0, "the save's bars before the rule's first frame");
        r.frame(0);
        Check(r.fullBars() == 3, "full after one frame");
        const Pick p = Press(r, kY | kB, 12);
        Check(p.found && IsFinisher(p.name), "Y+B picks a Finisher action without a fight before it");
        if (p.found && IsFinisher(p.name)) {
            Check(r.wam.start(p.move, 2) && r.fullBars() == 2, "MoveStarted spends MSM2's bar");
            r.frame(0);
            const auto& fill = r.wam.finisher().focus();
            Check(r.fullBars() == 3 && fill.fill(0) == 100.0f && fill.fill(1) == 100.0f && fill.fill(2) == 100.0f, "the next frame fills it again");
            bool gain = false;
            for (const auto& e : r.wam.finisher().takeEvents()) gain |= e.hash == msm2::finisher::kEventFullChanged;
            Check(gain, "through AddFocus (its full-bars event)");
        }
        g_focusFull = false;
    }
    // 8. A finisher with two impacts (Kill_v11: a kick, then the killing kick): the sounds of the first are a hit's, the last one's a kill's.
    for (const int count : {1, 2}) {
        Rig r(argv);
        r.fillBars(3);
        r.hero.impactData = {{0xb2dda91f, msm2::wam::Crc32Name("kImpact_Heavy")}};
        r.hero.impactCount = count;
        r.hero.clipOn = true;
        r.hero.clip.rate = 1.0f;
        r.hero.clip.duration = FakeHero::kDuration;
        r.hero.clip.phase = 0.0f;
        const Pick p = Press(r, kY | kB, 12);
        takeImpactSounds();
        const bool started = p.found && r.wam.start(p.move, 0);
        Check(started, "a finisher with " + std::to_string(count) + " impact(s) starts");
        std::vector<bool> dead;
        for (int f = 0; started && f < 130; ++f) {
            r.hero.clip.phase = (float(f) * kDt) / FakeHero::kDuration;
            r.frame(0);
            for (const ImpactSound& s : takeImpactSounds()) dead.push_back(s.dead);
        }
        Check(int(dead.size()) == count, std::to_string(dead.size()) + " impact sound(s) for " + std::to_string(count) + " impact(s)");
        if (int(dead.size()) == count) {
            bool early = false;
            for (int i = 0; i + 1 < count; ++i) early |= dead[size_t(i)];
            Check(!early && dead.back(), count == 1 ? "the only impact kills" : "the first impact does not kill, the last does");
        }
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
