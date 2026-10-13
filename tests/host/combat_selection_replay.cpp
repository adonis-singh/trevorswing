// Replay of the hero camera manager's selection (port/camera/combat_selection.cpp: Select, 0x1065590) on takes with the hooks cm_select (the manager's
// +0x12c0 .. +0x1440 before and after), cam_cm (its first 0x260 bytes round the update), ccm_enter and state_enter. Every call of the selection is
// replayed and compared with what the take has after it: the reasons' mask +0x1310, the clock of the last reason +0x12c8, the hold-off time +0x12d0, the
// byte +0x12de, the chosen camera +0x1b8, and a request for the combat camera exactly on the frames the combat mover's enter fires.
// Read: the frame time (xmm1), the manager's words before, the two cameras' handles, the wanted byte (0x105ba80's answer), the hero state's class and
// the time in it (state_enter; a "Local" class counts as its base), Activation.DeactivationDelaySecs from the install.
// Kept by the replay itself: the camera the manager last asked for (the owned one; the follow camera at the start), taken as the camera system's active
// one; the game clock between two stamps (the stamp before plus the frame times).
// Searched, because no dump has them (each call is first tried with none of them, then with one, then with two; the summary counts what was needed):
// the hero's macro flags (one of 0x3d5004; 2; 0x2000; 0x80000), bit 5 of the hero's byte +0x76f, a script's camera, another reason for the combat
// camera than the wanted byte (the pre-rotate, the blender, the pivot blend, a volume), the far reason 0x8b4a90, the time in a fall being past 1 s or
// not when the replay's sum is within two frames of it, and the camera system still naming the other camera as active.
// Not replayed: 0x105ba80 (the enemies' places are in no dump); the summary gives the wanted byte's changes with the list's count.
// Usage: combat_selection_replay <recordings dir> <game dir> <session> ...
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "combat_camera_host.h"
#include "recording.h"

namespace cc = msm2::combatcam;

namespace {
// The hero state classes' vtables (data/re/vtables.tsv: the class and its Local twin).
uint32_t ClassBits(uint64_t vtable, bool* yank) {
    *yank = vtable == 0x544fe00 || vtable == 0x544fed0;
    switch (vtable) {
        case 0x544ade0: case 0x544aec0: return cc::kStateParkourPivot;
        case 0x5462b00: case 0x5462ca8: return cc::kStateSwingJump;
        case 0x5454c48: case 0x5454e08: return cc::kStateFall;
        case 0x5443600: case 0x5443858: return cc::kStateSyncedAttach;
        case 0x5461d88: case 0x5461f78: return cc::kStateWebZip;
        case 0x544e648: case 0x544e848: return cc::kStateWebLineFire;
        case 0x5468a30: case 0x5468b00: case 0x5469f98: case 0x546a0a0: case 0x546a1d8: case 0x546a2f0: case 0x546a3b0: case 0x546a478: case 0x546a538:
        case 0x546a608: case 0x546a6c8: case 0x546a7c8: case 0x546b2a0: case 0x546b448: case 0x546b5e0: return cc::kStateWallCrawl;
    }
    return 0;
}
struct Hidden {
    const char* name;
    void (*apply)(cc::SelectIn&, cc::SelectState&);
};
const Hidden kHidden[] = {
    {"macro flag of 0x3d5004", [](cc::SelectIn& in, cc::SelectState&) { in.macro |= 4; }},
    {"macro flag 2", [](cc::SelectIn& in, cc::SelectState&) { in.macro |= 2; }},
    {"macro flag 0x2000", [](cc::SelectIn& in, cc::SelectState&) { in.macro |= 0x2000; }},
    {"macro flag 0x80000", [](cc::SelectIn& in, cc::SelectState&) { in.macro |= 0x80000; }},
    {"hero byte +0x76f bit 5", [](cc::SelectIn& in, cc::SelectState&) { in.heroByte |= 0x20; }},
    {"a script's camera", [](cc::SelectIn& in, cc::SelectState&) { in.script = 1; }},
    {"another reason for the combat camera", [](cc::SelectIn& in, cc::SelectState&) { in.preRotate = 1; }},
    {"the far reason", [](cc::SelectIn& in, cc::SelectState&) { in.hasFar = in.farYes = true; }},
    {"the fall's second, the other way", [](cc::SelectIn& in, cc::SelectState&) { in.timeInState = in.timeInState > 1.0f ? 0.5f : 1.5f; }},
    {"the other camera still active", [](cc::SelectIn& in, cc::SelectState& s) { in.pending = in.pending == s.combat ? s.follow : s.combat; }},
};
constexpr int kHiddenCount = int(sizeof kHidden / sizeof kHidden[0]);
}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: combat_selection_replay <recordings dir> <game dir> <session> ...\n");
        return 2;
    }
    ts::set_game_mxcsr();
    const msm2::assets::Archives archives(argv[2]);
    const cc::Activation activation = msm2host::LoadCombatCameraActivation(archives);
    std::printf("Activation: off %g .. %g m, already on %g .. %g m, threshold %g, delay %g s\n", activation.off.perEnemyMin, activation.off.perEnemyMax,
                activation.alreadyOn.perEnemyMin, activation.alreadyOn.perEnemyMax, activation.threshold, activation.deactivationDelay);
    int failed = 0;
    for (int a = 3; a < argc; a++) {
        const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + argv[a], {"cm_select", "cam_cm", "ccm_enter", "state_enter"});
        if (!rec.hook_by_name("cm_select") || !rec.hook_by_name("cam_cm") || !rec.hook_by_name("state_enter")) {
            std::printf("%s: no cm_select / cam_cm / state_enter hooks\n", argv[a]);
            failed++;
            continue;
        }
        // The hero's states: the actor with the most entries (the take's other actors with states are the enemies' and the menu's hero).
        struct Entry {
            uint64_t qpc, vtable;
        };
        std::map<uint64_t, std::vector<Entry>> byActor;
        for (const auto& c : rec.calls("state_enter"))
            byActor[ts::at<uint64_t>(c.pre_dump("actor"), 0)].push_back({c.pre->qpc, ts::at<uint64_t>(c.pre_dump("vt"), 0) - rec.image_base});
        const std::vector<Entry>* states = nullptr;
        for (const auto& [actor, list] : byActor)
            if (!states || list.size() > states->size()) states = &list;
        std::map<uint64_t, std::pair<std::span<const uint8_t>, std::span<const uint8_t>>> managers;  // by frame: cam_cm's dumps
        for (const auto& c : rec.calls("cam_cm")) managers[c.frame] = {c.pre_dump("cm"), c.post_dump("cm")};
        std::map<uint64_t, int> enters;
        if (rec.hook_by_name("ccm_enter"))
            for (const auto& c : rec.calls("ccm_enter")) enters[c.frame]++;

        uint64_t calls = 0, plain = 0, differ = 0, used[kHiddenCount] = {}, combatAsked = 0, followAsked = 0, stamps = 0, stampsPredicted = 0, holds = 0, wantedOn = 0, wantedOff = 0;
        uint64_t firstDiffer = 0, reasonsSeen[9] = {}, combatFrames = 0, noManager = 0;
        uint32_t owned = 0;
        bool haveOwned = false, haveClock = false;
        double clock = 0.0, stateSince = 0.0, now = 0.0;
        size_t stateAt = 0;
        uint8_t wantedBefore = 0;
        for (const auto& c : rec.calls("cm_select")) {
            const auto pre = c.pre_dump("cm"), post = c.post_dump("cm");
            const auto word = [&](std::span<const uint8_t> d, size_t off) { return ts::at<uint32_t>(d, off - 0x12c0); };
            const auto m = managers.find(c.frame);
            if (m == managers.end()) {
                noManager++;
                continue;
            }
            cc::SelectState s;
            s.follow = ts::at<uint32_t>(m->second.first, 0x1a8), s.combat = ts::at<uint32_t>(m->second.first, 0x1ac), s.chosen = ts::at<uint32_t>(m->second.first, 0x1b8);
            s.lastReason = ts::at<double>(pre, 8), s.hold = ts::at<float>(pre, 0x10), s.byte12de = pre[0x1e], s.block = word(pre, 0x1308), s.force = word(pre, 0x130c);
            s.reasons = word(pre, 0x1310), s.wanted = pre[0x142c - 0x12c0];
            if (s.wanted != wantedBefore) (s.wanted ? wantedOn : wantedOff)++;
            wantedBefore = s.wanted;
            if (!haveOwned) owned = s.follow, haveOwned = true;
            cc::SelectIn in;
            in.dt = c.pre_regs().xmm_f(1);
            now += double(in.dt);
            while (states && stateAt < states->size() && (*states)[stateAt].qpc <= c.pre->qpc) stateAt++, stateSince = now - double(in.dt);
            in.hasState = stateAt > 0;
            if (in.hasState) in.stateClasses = ClassBits((*states)[stateAt - 1].vtable, &in.yankCollectible);
            in.timeInState = float(now - stateSince);
            const bool nearSecond = (in.stateClasses & cc::kStateFall) && in.timeInState > 0.96f && in.timeInState < 1.04f;
            in.owned = owned, in.current = owned, in.pending = 0;
            in.debugMode = 1;
            in.deactivationDelay = activation.deactivationDelay;
            // The clock: the stamp this call leaves, when it leaves one; else the last stamp and the frame times since.
            const double lastAfter = ts::at<double>(post, 8);
            const bool stamped = lastAfter != s.lastReason;
            if (stamped) {
                stamps++;
                if (haveClock && std::fabs(clock + double(in.dt) - lastAfter) < 1.0e-6) stampsPredicted++;
                clock = lastAfter, haveClock = true;
            } else if (haveClock) {
                clock += double(in.dt);
            }
            in.clock = haveClock ? clock : s.lastReason + 1.0e6;
            const uint32_t chosenAfter = ts::at<uint32_t>(m->second.second, 0x1b8);
            const bool entered = enters.count(c.frame) != 0;
            const auto matches = [&](const cc::SelectIn& tried, cc::SelectState* left, cc::SelectOut* asked) {
                cc::SelectState t = s;
                const cc::SelectOut out = cc::Select(t, tried);
                *left = t, *asked = out;
                return t.reasons == word(post, 0x1310) && std::memcmp(&t.lastReason, &post[8], 8) == 0 && std::memcmp(&t.hold, &post[0x10], 4) == 0 &&
                       t.byte12de == post[0x1e] && t.chosen == chosenAfter && (out.request == cc::SelectOut::kCombat) == entered;
            };
            cc::SelectState left;
            cc::SelectOut asked;
            int found = -1, second = -1;
            bool ok = matches(in, &left, &asked);
            for (int i = 0; !ok && i < kHiddenCount; i++) {
                if (i == 8 && !nearSecond) continue;
                cc::SelectIn tried = in;
                cc::SelectState dummy = s;
                kHidden[i].apply(tried, dummy);
                if ((ok = matches(tried, &left, &asked))) found = i;
            }
            for (int i = 0; !ok && i < kHiddenCount; i++)
                for (int j = i + 1; !ok && j < kHiddenCount; j++) {
                    if ((i == 8 || j == 8) && !nearSecond) continue;
                    cc::SelectIn tried = in;
                    cc::SelectState dummy = s;
                    kHidden[i].apply(tried, dummy), kHidden[j].apply(tried, dummy);
                    if ((ok = matches(tried, &left, &asked))) found = i, second = j;
                }
            calls++;
            if (!ok) {
                if (!differ) firstDiffer = c.frame;
                differ++;
                // Go on from what the take has: the chosen camera is the owned one after a request.
                owned = chosenAfter;
                continue;
            }
            if (found < 0) plain++;
            if (found >= 0) used[found]++;
            if (second >= 0) used[second]++;
            if (asked.request == cc::SelectOut::kCombat) combatAsked++, owned = s.combat;
            if (asked.request == cc::SelectOut::kFollow) followAsked++, owned = s.follow;
            if (left.hold != s.hold) holds++;
            for (int b = 0; b < 9; b++) reasonsSeen[b] += left.reasons >> b & 1;
            combatFrames += left.chosen == s.combat;
        }
        std::printf("%s: %llu calls of 0x1065590: %llu replay with the read inputs alone, %llu with searched ones, %llu differ", argv[a], (unsigned long long)calls,
                    (unsigned long long)plain, (unsigned long long)(calls - plain - differ), (unsigned long long)differ);
        if (differ) std::printf(" (first at frame %llu)", (unsigned long long)firstDiffer);
        if (noManager) std::printf("; %llu calls without cam_cm", (unsigned long long)noManager);
        std::printf("\n  the combat camera chosen on %llu calls; asked for %llu times (the enters: %zu), the follow camera %llu times; %llu stamps of +0x12c8 (%llu within a microsecond of the clock kept from the stamp "
                    "before), %llu hold-off steps; the wanted byte on %llu times, off %llu\n  reasons:",
                    (unsigned long long)combatFrames, (unsigned long long)combatAsked, enters.size(), (unsigned long long)followAsked, (unsigned long long)stamps,
                    (unsigned long long)stampsPredicted, (unsigned long long)holds, (unsigned long long)wantedOn, (unsigned long long)wantedOff);
        for (int b = 0; b < 9; b++) std::printf(" %#x:%llu", 1 << b, (unsigned long long)reasonsSeen[b]);
        std::printf("\n  searched:");
        for (int i = 0; i < kHiddenCount; i++)
            if (used[i]) std::printf(" %s %llu;", kHidden[i].name, (unsigned long long)used[i]);
        std::printf("\n");
        if (differ || calls == 0) failed++;
    }
    std::printf("combat_selection_replay: %s\n", failed ? "FAIL" : "PASS");
    return failed ? 1 : 0;
}
