// Every synced melee move the hero's picker can start against a standing GTA ped, run on the real melee manager and the bot host over a fake world:
// the ped must play its side of the move (the user, 2026-10-13: finishers "where he puts the guys between his thighs and flips them" left the ped standing).
//   synced_guest_host <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc> <anim graph dir> <react_hunter.twam> [-v]
#include <map>
#include <set>

#include "synced_pair_rig.h"

using namespace msm2host;
using namespace msm2host::rig;

namespace {

bool verbose = false;

struct Row {
    std::string action, heroName, guestName;
    uint32_t hero = 0, guest = 0;
    PairResult res;
};
std::map<std::pair<std::string, uint32_t>, Row> g_rows;

uint32_t Word(const uint8_t* p, size_t off) {
    uint32_t v;
    std::memcpy(&v, p + off, 4);
    return v;
}

// Start the picked move (as HostMeleeSynced does) and run it.
void RunPicked(const char* const* argv, Rig& r, const Pick& p, bool endMove) {
    const msm2::wam::WamMove* wm = r.wam.move(p.move);
    if (!wm || !wm->variety) return;
    const uint32_t hero = Word(wm->variety, 0x14), guest = Word(wm->variety, 0x24);
    const auto key = std::make_pair(p.name, guest);
    if (g_rows.count(key)) {
        r.wam.start(p.move, 2);
        r.wam.takeStartHits();
        if (endMove) r.wam.hitWindowStart(), r.wam.hitWindowEnd(), r.wam.endMove();
        return;
    }
    if (!r.wam.start(p.move, 2)) return;
    const auto sent = r.wam.takeStartHits();
    if (sent.empty()) return;
    const uint8_t* type = *reinterpret_cast<const uint8_t* const*>(wm->def + 0x258);
    int32_t kind = 1, mode = 2;
    if (type) std::memcpy(&kind, type + 0xa0, 4), std::memcpy(&mode, type + 0xa4, 4);
    Row row;
    row.action = p.name, row.hero = hero, row.guest = guest;
    row.res = RunPair(argv, hero, guest, sent[0].packet, reinterpret_cast<const uint8_t*>(wm), kind, mode);
    g_rows[key] = row;
    if (endMove) r.wam.hitWindowStart(), r.wam.hitWindowEnd(), r.wam.endMove();
}

// Y+B (or `buttons`) at a ped `dist` metres ahead (facing the hero, or with its back to him), over many draws of the variety pick.
void Sweep(const char* const* argv, uint16_t buttons, float dist, bool backToHero, bool aware, int seeds) {
    for (int seed = 0; seed < seeds; ++seed) {
        Rig r(argv, Ped(dist, backToHero, aware));
        r.hero.rngState[0] += uint32_t(seed) * 0x9e3779b9u;
        r.hero.rngState[1] += uint32_t(seed) * 0x7f4a7c15u;
        r.wam.reset(r.now);
        for (int i = 0; i < 5; ++i) r.frame(0);
        r.fillBars(3);
        Pick p = Press(r, buttons, 12);
        if (p.found) RunPicked(argv, r, p, buttons != kX);
        // The chain: X again right after the move started picks the combo's next hit and the ender.
        for (int hit = 0; hit < 6 && p.found && buttons == kX; ++hit) {
            r.wam.hitWindowStart();
            r.wam.hitWindowEnd();
            for (int i = 0; i < 20; ++i) r.frame(0);
            p = Press(r, buttons, 12);
            if (p.found) RunPicked(argv, r, p, hit == 5);
        }
        if (buttons == kX) r.wam.endMove();
    }
}

// The ground and air actions whose class pair is the node's own (no variety): the pair by class name, as `wam_graph_dump.py <twam> table` lists it.
// The move is a bare one (no selector tags), as takedown_press_host's OtherActions.
struct Named {
    const char* action;
    const char* hero;
    const char* guest;
};
constexpr Named kNamed[] = {
    {"ComboGround2", "Combo_Ground_2", "React_Combo_Ground_2"},
    {"ComboGround3", "Combo_Ground_3", "React_Combo_Ground_3"},
    {"ComboEnderGround", "Combo_Ender_Ground_v1", "React_Combo_Ender_Ground_v1"},
    {"ComboEnderGround", "Combo_Ender_Ground_v2", "React_Combo_Ender_Ground_v2"},
    {"ComboEnderGround", "Combo_Ender_Ground_v3", "React_Combo_Ender_Ground_v3"},
    {"KnockUp", "KnockUp_Attack", "React_KnockUp_Attack"},
    {"CarryUp", "CarryUp_Attack", "React_CarryUp_Attack"},
    {"WebStrikeGround", "Webstrike_Ground", "React_Webstrike_Ground"},
    {"TraversalStrikeGround", "TraversalStrike_Ground", "React_TraversalStrike_Ground"},
    {"DodgeUnder", "DodgeUnder", "React_DodgeUnder"},
    {"ParkourAttack", "Parkour_Attack", "React_Parkour_Attack"},
    {"BackAttack", "BackAttack", "React_BackAttack"},
};

constexpr uint32_t kRangeShort = 0xbe49abbe, kRangeLong = 0x3b482ae0, kHitFront = 0x85e3862c;  // takedown_press_host's OtherActions

void Named_(const char* const* argv) {
    alignas(16) static uint8_t def[0x400] = {};
    alignas(16) static uint8_t move[0x200] = {};
    const uint8_t* defp = def;
    std::memcpy(move + 0x90, &defp, 8);
    msm2::melee::DamagePacket packet;
    packet.damager = 1;
    packet.knockback = 1;
    for (const Named& n : kNamed) {
        Row row;
        row.action = n.action, row.hero = msm2::wam::Crc32Name(n.hero), row.guest = msm2::wam::Crc32Name(n.guest);
        const uint32_t range = std::strcmp(n.action, "BackAttack") == 0 ? kRangeShort : 0;
        row.res = RunPair(argv, row.hero, row.guest, packet, move, 1, 2, range);
        // A hero clip that lasts a frame lacks a tag its clip group keys on (the attack tags HostWam::userAttack sets): ask again with each.
        for (const uint32_t r : {kRangeShort, kRangeLong})
            for (const uint32_t d : {uint32_t(0), kHitFront})
                if (row.res.frames < 30) row.res = RunPair(argv, row.hero, row.guest, packet, move, 1, 2, r, d);
        g_rows[{n.action, row.guest}] = row;
    }
}

// The picker's own exclusion (RequireReactAnimExists -> DriverCheck, HostWam::setGuestPlayable): a move whose react class the ped cannot play is not picked.
void Exclusion(const char* const* argv) {
    // The canary: of the graph's (hero, react) pairs the bot host cannot play exactly the four whose react class the hunter lacks, and none of them is reachable: the
    // non-kill finishers (a finisher is a kill at any health, finisher_host.cpp) and the two perch moves (HeroStateMeleeSyncedToPerch is not hosted, ported.cpp).
    {
        HostEnemies enemies(argv[5], argv[1], argv[6]);
        Rig r(argv, Ped(1.5f, false, true));
        std::set<uint32_t> unplayable;
        size_t pairs = 0;
        for (const auto& [hero, guest] : r.wam.animPairs()) {
            ++pairs;
            if (!enemies.canPlay(guest)) unplayable.insert(guest);
        }
        const std::set<uint32_t> expected{msm2::wam::Crc32Name("React_WAM_NonKill_Air_1"), msm2::wam::Crc32Name("React_WAM_NonKill_Air_To_Ground"),
                                          msm2::wam::Crc32Name("React_StealthStrike_WebPopUp"), msm2::wam::Crc32Name("React_TraversalStrike_Perch")};
        std::printf("      %zu hero / react pairs in the graph, %zu react classes the bot host cannot play\n", pairs, unplayable.size());
        Check(pairs > 100 && unplayable == expected, "the react classes the bot host cannot play are the four unreachable ones (non-kill air finishers, perch moves)");
    }
    const uint32_t only = msm2::wam::Crc32Name("React_Kill_v13");
    std::set<uint32_t> picked;
    int taken = 0;
    for (int seed = 0; seed < 40; ++seed) {
        Rig r(argv, Ped(1.5f, false, true));
        r.hero.rngState[0] += uint32_t(seed) * 0x9e3779b9u;
        r.hero.rngState[1] += uint32_t(seed) * 0x7f4a7c15u;
        r.wam.setGuestPlayable([only](uint32_t c) { return c == only; });
        r.wam.reset(r.now);
        for (int i = 0; i < 5; ++i) r.frame(0);
        r.fillBars(3);
        const Pick p = Press(r, kY | kB, 12);
        const msm2::wam::WamMove* wm = p.found ? r.wam.move(p.move) : nullptr;
        if (wm && wm->variety) picked.insert(Word(wm->variety, 0x24)), ++taken;
    }
    std::printf("      only React_Kill_v13 playable: %d finishers picked, %zu distinct react classes\n", taken, picked.size());
    // An action with one anim has no other to pick: nothing playable still picks it (a pick with no variety left would be a move without one).
    {
        Rig r(argv, Ped(1.5f, false, true));
        r.wam.setGuestPlayable([](uint32_t) { return false; });
        r.wam.reset(r.now);
        for (int i = 0; i < 5; ++i) r.frame(0);
        const Pick p = Press(r, kX, 12);
        const msm2::wam::WamMove* wm = p.found ? r.wam.move(p.move) : nullptr;
        Check(p.found && p.name == "ComboGround1" && wm && wm->variety, "an action with one anim is picked as the asset has it (ComboGround1)");
    }
    Check(taken > 0 && picked.size() == 1 && *picked.begin() == only, "a finisher whose react class the ped cannot play is not picked (only Kill_v13 is)");
}

// Another task takes the ped's clip from him (a gunman's aim task, a flee): the bot host plays the clip again at the phase it has reached.
void Faults(const char* const* argv) {
    alignas(16) static uint8_t def[0x400] = {};
    alignas(16) static uint8_t move[0x200] = {};
    const uint8_t* defp = def;
    std::memcpy(move + 0x90, &defp, 8);
    msm2::melee::DamagePacket packet;
    packet.damager = 1;
    packet.knockback = 1;
    const uint32_t hero = msm2::wam::Crc32Name("Combo_Ground_3"), guest = msm2::wam::Crc32Name("React_Combo_Ground_3");
    const PairResult ok = RunPair(argv, hero, guest, packet, move, 1, 2);
    const PairResult cut = RunPair(argv, hero, guest, packet, move, 1, 2, 0, 0, nullptr, -1.0f, 30);
    Check(ok.plays == 1, "(fault) without a fault the clip is started once");
    Check(cut.plays == 2, "(fault) a clip another task replaced is started again (" + std::to_string(cut.plays) + " plays)");
    // The phase continues where it was: no restart from 0, the same end.
    bool continued = cut.phases.size() > 40;
    for (size_t i = 29; continued && i < cut.phases.size(); ++i) continued = cut.phases[i] >= cut.phases[28] - 1e-4f;
    Check(continued && !cut.phases.empty() && std::fabs(cut.phases.back() - ok.phases.back()) < 1e-4f, "(fault) the replay is at the phase the clip had reached and ends where the unbroken one does");
    const PairResult stuck = RunPair(argv, hero, guest, packet, move, 1, 2, 0, 0, nullptr, -1.0f, 5, true);
    Check(stuck.plays > 1 && stuck.plays <= 1 + 4, "(fault) a ped whose task is taken at once is asked at most four times more");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 7) {
        std::fprintf(stderr, "usage: synced_guest_host <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc> <anim graph dir> <react_hunter.twam> [-v]\n");
        return 2;
    }
    verbose = argc > 7;
    GameMxcsr game;
    try {
        for (const float d : {1.0f, 1.5f, 2.0f, 2.4f, 3.0f})
            for (const bool back : {false, true})
                for (const bool aware : {true, false}) {
                    Sweep(argv, kY | kB, d, back, aware, 40);
                    Sweep(argv, kX, d, back, aware, 40);
                }
        Named_(argv);
        // The rule: every move the picker can start leaves the ped playing its side.
        for (const auto& [k, row] : g_rows) {
            const std::string what = row.action + " (guest " + std::to_string(row.guest) + ", " + (row.res.clips.empty() ? "no clip" : row.res.clips[0]) + ")";
            Check(!row.res.threw && row.res.joined && !row.res.clips.empty() && row.res.phases.size() >= 10 && row.res.phases.back() > 0.3f,
                  what + ": the ped joins and plays its clip to the end of the move");
        }
        Check(g_rows.size() >= 24, "the sweep reached " + std::to_string(g_rows.size()) + " moves (at least 24: 11 finishers, 4 stealth kills, 9 ground moves)");
        Faults(argv);
        Exclusion(argv);
        for (const auto& [k, row] : g_rows)
            std::printf("%-24s hero %08x guest %08x joined %d frames %d clips %zu phases %zu last %.2f lift %.2f first %s\n", row.action.c_str(), row.hero, row.guest, int(row.res.joined),
                        row.res.frames, row.res.clips.size(), row.res.phases.size(), row.res.phases.empty() ? -1.0f : row.res.phases.back(), row.res.maxHeight,
                        row.res.clips.empty() ? "-" : row.res.clips[0].c_str());
    } catch (const std::exception& e) {
        std::printf("FAIL  exception: %s\n", e.what());
        return 1;
    }
    std::printf("synced_guest_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
