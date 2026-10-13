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
        const uint32_t range = std::strcmp(n.action, "BackAttack") == 0 ? 0xbe49abbe : 0;
        row.res = RunPair(argv, row.hero, row.guest, packet, move, 1, 2, range);
        g_rows[{n.action, row.guest}] = row;
    }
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
