// The RB web shooter through the whole traversal (msm2host::makePorted, as the plugin runs it) without a game, on the rig of webstrike_host (ped_world.h): the hero on a
// flat floor facing +z, peds and walls in a fake World, the real HostEnemies. RB is tapped as gta/harness/combat_check.py --button RB does.
//   webshooter_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>
// The shot's target is the aim manager's type-3 pick (kGadget) on MSM2's pipeline (HostRangedTarget); the shot's flight, hit, damage event and the ped's web status
// tracker are the ports of docs/log/claude-webshooter.md. What MSM2 does with the web (takes dev/webshot-3 .. 5): a hit has no damage, only a status amount; at the
// tracker's limit the Webbed effect starts (4 s) and, with a wall behind the enemy, the react graph asks for BotStateWallStuck, whose OnEnter queues the kill; away from a
// wall the enemy is webbed for the effect's time. The host's rules checked here (OURS, the one-hit rule): no web shot is a hit of GTA's (World::hitPed is never called by a
// shot before the tracker's limit), a ped webbed with a wall behind it is pinned and killed by the wall state, a ped webbed without one plays the react graph's knock-back (React_ImpactWeb) and takes its final blow as it is webbed
// (webbed down is the knock-out; with one_hit 0 it is webbed for the effect's 4 s and lives).
// Scenes: RB tapped four times at a ped 6 m ahead (open ground, with a wall 1 m behind it, with one 3 m behind it); at a ped behind a 2.5 m wall; at a ped 8 m to the side; at nobody.
#include "fire_overlay.h"
#include "ped_world.h"
#include "webshot.h"

using namespace msm2host;
using namespace msm2host::pedrig;

namespace {

Script Taps(int count, int gap) {
    Script sc;
    sc.frames = 60 + count * gap + 420;
    for (int i = 0; i < count; ++i) sc.rbTaps.push_back(60 + i * gap);
    return sc;
}


// The shots' own sounds against dev/rbaudio-1 (RB x 3 at an enemy 15.5 m away, plan rb*3; frames 3384 / 3400 / 3417 the shots, 3385 / 3401 / 3418 the hero's vibration, 3401 / 3417 / 3434 the hits):
//   the shot's creation: WPN_gdgt_webShooter_bullet_shoot (the shot actor's ProjectileFlyingStartEvent) on the shot's own object, the frame the shot leaves;
//   one frame later HAP_Hero_WPN_Web_Shoot_Switch on the hero with HAPTICSWEBSHOTHANDPAN_RIGHT / _LEFT / _RIGHT (the hands take turns, the first the right);
//   the hit, a frame after the shot reaches the enemy: WPN_gdgt_webShooter_bullet_impact on the same object, and on the third hit in a row at one enemy first
//   Wpn_Gdgt_Web_Shooter_Splash and _Burst (WebShooterSplashZoneEvent) and after the impact WPN_Web_FullyWebbed on the enemy (the same frame as the webbed effect).
int PostIndex(const AudioTrace& a, const char* name, const std::string& who) {
    for (size_t i = 0; i < a.posts.size(); ++i)
        if (a.posts[i].id == WwiseId(name) && a.posts[i].who == who) return int(i);
    return -1;
}
int PostsAt(const AudioTrace& a, const char* name, const std::string& who, int frame) {
    int n = 0;
    for (const AudioTrace::Post& p : a.posts) n += p.id == WwiseId(name) && p.who == who && p.frame == frame;
    return n;
}
void ShotSounds(const AudioTrace& a, const Result& r, int webbedAt, const std::string& name) {
    const char *shoot = "WPN_gdgt_webShooter_bullet_shoot", *impact = "WPN_gdgt_webShooter_bullet_impact", *vibration = "HAP_Hero_WPN_Web_Shoot_Switch";
    const char *splash = "Wpn_Gdgt_Web_Shooter_Splash", *burst = "Wpn_Gdgt_Web_Shooter_Burst";
    Check(r.shotFrames.size() >= 3, name + ": three shots to read the sounds of");
    if (r.shotFrames.size() < 3) return;
    int flight[3] = {0, 0, 0};
    const uint32_t hands[3] = {WwiseId("HAPTICSWEBSHOTHANDPAN_RIGHT"), WwiseId("HAPTICSWEBSHOTHANDPAN_LEFT"), WwiseId("HAPTICSWEBSHOTHANDPAN_RIGHT")};
    for (int n = 0; n < 3; ++n) {
        const std::string obj = "shot " + std::to_string(n + 1), tap = name + ", shot " + std::to_string(n + 1);
        const int at = r.shotFrames[n];
        Check(a.count(shoot, obj) == 1 && a.first(shoot, obj) == at, tap + ": WPN_gdgt_webShooter_bullet_shoot on its own object on the frame it leaves (" + std::to_string(a.first(shoot, obj)) + " against " + std::to_string(at) + ")");
        Check(PostsAt(a, vibration, "hero", at + 1) == 1 && a.count(vibration, "hero") >= n + 1, tap + ": HAP_Hero_WPN_Web_Shoot_Switch on the hero one frame after the shot (the take: 3384 -> 3385)");
        int pan = 0;
        for (const AudioTrace::Switch& sw : a.switches)
            if (sw.frame == at + 1 && sw.group == WwiseId("HAPTICSWEBSHOTHANDPAN")) pan = int(sw.value);
        Check(uint32_t(pan) == hands[n], tap + ": the hand's pan switch is the take's (right, left, right)");
        const int hit = a.first(impact, obj);
        flight[n] = hit - at;
        Check(a.count(impact, obj) == 1 && hit > at, tap + ": WPN_gdgt_webShooter_bullet_impact on the same object once, at the hit (" + std::to_string(hit) + ")");
    }
    Check(flight[0] == flight[1] && flight[1] == flight[2], name + ": the three shots fly the same frames to the enemy (" + std::to_string(flight[0]) + " " + std::to_string(flight[1]) + " " + std::to_string(flight[2]) + "; the take: 17 17 17)");
    Check(a.first(impact, "shot 3") == webbedAt, name + ": the third hit's impact is on the frame the webbed effect starts (" + std::to_string(a.first(impact, "shot 3")) + " against " + std::to_string(webbedAt) + "; the take: 3434 both)");
    Check(a.count(splash, "shot 3") == 1 && a.count(burst, "shot 3") == 1 && a.first(splash, "shot 3") == webbedAt && a.first(burst, "shot 3") == webbedAt,
          name + ": the splash perk's Splash and Burst sound on the third hit's object on that frame");
    Check(a.count(splash, "shot 1") + a.count(splash, "shot 2") + a.count(burst, "shot 1") + a.count(burst, "shot 2") == 0, name + ": none on the first two hits");
    const int i0 = PostIndex(a, splash, "shot 3"), i1 = PostIndex(a, burst, "shot 3"), i2 = PostIndex(a, impact, "shot 3"), i3 = PostIndex(a, "WPN_Web_FullyWebbed", "ped 7");
    Check(i0 >= 0 && i0 < i1 && i1 < i2 && i2 < i3, name + ": in the take's order: Splash, Burst, impact, then the enemy's WPN_Web_FullyWebbed");
}

void Show(const char* what, const Result& r, const PedWorld& w) {
    std::printf("      %s: %s; shots %d", what, r.sequence().c_str(), r.shots);
    for (const auto& [id, p] : w.ped)
        std::printf("; ped %d: web impacts %d, webbed calls %d (%.0f s), hits %d, taken %d, dead %d, at %.2f %.2f %.2f", id, p.webImpacts, p.webbedCalls, p.webbedSeconds, p.hits, p.taken,
                    p.dead || p.doomed, p.m.r[3].x, p.m.r[3].y, p.m.r[3].z);
    for (const auto& [id, p] : w.ped) {
        std::string clips;
        for (const std::string& c : p.clips) clips += (clips.empty() ? "" : " ") + c;
        if (!clips.empty()) std::printf("; clips: %s", clips.c_str());
    }
    for (const auto& [id, p] : w.ped)
        if (p.takenAt >= 0) std::printf("; taken at %d, hit at %d, last moved at %d", p.takenAt, p.hitAt, p.movedAt);
    if (!r.deathState.empty()) std::printf("; dead from frame %d of %s", r.deathFrame, r.deathState.c_str());
    std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: webshooter_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>\n");
        return 2;
    }
    GameMxcsr game;
    const Script taps = Taps(4, 40);
    for (const bool oneHit : {true, false}) {  // 1. Open ground: the ped is webbed by the third shot; under the one-hit rule that is its knock-out.
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        Script sc = taps;
        sc.oneHit = oneHit;
        AudioTrace audio(argv[3]);
        sc.audio = &audio;
        const Result r = Run(argv, w, sc);
        const std::string name = oneHit ? "open ground, one hit" : "open ground, one_hit 0";
        audio.print(name.c_str());
        // The sounds (docs/log/claude-audio-combat.md round eight; no take of the shots has audio hooks, the events are the install's Conduits' and the exe's senders'): the
        // webbed effect's start sends the ped TargetWebbedEvent (StatusEffectWebbed vf0 0x16c62c0), enm_aud_shared answers WPN_Web_FullyWebbed; once.
        Check(audio.count("WPN_Web_FullyWebbed", "ped 7") == 1 && audio.first("WPN_Web_FullyWebbed", "ped 7") == w.ped[7].takenAt,
              name + ": the ped's WPN_Web_FullyWebbed sounds once, on the frame the webbed effect starts (" + std::to_string(audio.first("WPN_Web_FullyWebbed", "ped 7")) + " against " +
                  std::to_string(w.ped[7].takenAt) + ")");
        Check(audio.count("Stop_OBJ_Yanked_Flewby", "ped 7") == 0, name + ": no wall stick, no BotWallStuckEvent sound");
        if (oneHit) ShotSounds(audio, r, w.ped[7].takenAt, name);
        Show(("RB x 4 at a ped 6 m ahead, " + name).c_str(), r, w);
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw, name + ": no exception");
        Check(r.frames("stationary_fire") > 0, name + ": the ground idle takes HeroStateStationaryFire");
        Check(r.shots >= 3, name + ": the taps shoot (" + std::to_string(r.shots) + " shots)");
        Check(p.webImpacts >= 3, name + ": the shots reach the picked ped (" + std::to_string(p.webImpacts) + " web impacts)");
        // The tracker's effect start sends the bot StatusWebbedImpact: the react graph's knock-back (AR_Knockback, React_ImpactWeb) on the bot host, in place of the World's ragdoll.
        Check(p.taken && !p.clips.empty() && p.clips[0].rfind("react_impactweb", 0) == 0, name + ": the bot host plays the react graph's React_ImpactWeb on the webbed ped");
        Check(p.m.r[3].z > 6.5f && p.m.r[3].z < 8.0f, name + ": the knock-back moves it back along the shot (z " + std::to_string(p.m.r[3].z).substr(0, 4) + " from 6.00; MSM2's Distance is 1.5)");
        Check(p.released, name + ": the ped goes back to GTA when the reaction ends");
        if (oneHit) {
            // The window 0.1 s by MSM2's countdown (WallWindowStep, the head of 0x4a84d0) from the reaction's second frame on: five steps of the rig's 1/60 leave
            // 0.0166666731, above the dt's 0.0166666675, so the sixth leaves 5.6e-9 and the seventh spends it: frame 8.
            Check(p.hitAt - p.takenAt == 8, name + ": the final blow comes when the reaction's wall window is spent without a wall (" + std::to_string(p.hitAt - p.takenAt) + " frames after its start)");
            Check(p.hits == 1 && p.dead, name + ": webbed down is the knock-out (one final blow, GTA's death when the reaction lets the ped go)");
            Check(p.impactsAtHit == 3, name + ": the final blow comes with the webbed state at the third shot (" + std::to_string(p.impactsAtHit) + " web impacts before it), not with the first web");
        } else {
            Check(p.hits == 0 && !p.dead && !p.doomed, name + ": no shot is a hit of GTA's, the ped lives");
        }
    }
    {  // 1a. The takes' distance (dev/webshot-5's second chain: the hunter 7.65 m away, presses 4066 / 4084 / 4102, the Webbed effect on 4117): the third press to the effect.
        PedWorld w;
        w.ped[7].m = PedAt(0, 7.65f);
        Script sc = Taps(3, 18);
        sc.oneHit = false;
        const Result r = Run(argv, w, sc);
        const PedWorld::Ped& p = w.ped[7];
        const int third = 60 + 2 * 18;
        std::printf("      RB x 3, 18 frames apart, at a ped 7.65 m ahead: the shots on frames %d %d %d, the effect's reaction from frame %d (%d after the third press)\n",
                    r.shotFrames.size() > 0 ? r.shotFrames[0] : -1, r.shotFrames.size() > 1 ? r.shotFrames[1] : -1, r.shotFrames.size() > 2 ? r.shotFrames[2] : -1, p.takenAt, p.takenAt - third);
        Check(!r.threw && r.shotFrames.size() == 3 && r.shotFrames[0] == 67 && r.shotFrames[1] == 60 + 18 + 6 && r.shotFrames[2] == third + 6,
              "the takes' taps at 60 Hz: the shots leave 7, 6 and 6 frames after their presses, each two frames after Firing's entry: when the phase's time has reached "
              "DefaultFireTime 0.0333 s (dev/webshot-5's 8 / 6 / 6 are its frame times': state_weapon_firing_replay)");
        Check(p.takenAt - third == 15, "the takes' taps: the third press reaches the effect in " + std::to_string(p.takenAt - third) + " frames (MSM2: 15, 4102 -> 4117)");
        // The renderer's side (webshot.h): each tap is one shot with its own number, from the hand it fired with to the ped, flying as long as MSM2's (dev/webshot-5: created on 4108, its
        // first move on 4109, the hit on the eighth move 4116: nine frames of the list) and ending on its last frame at the ped.
        std::map<uint32_t, std::vector<std::pair<int, WebShot>>> by;
        for (const auto& [frame, shot] : r.shotLog) by[shot.id].push_back({frame, shot});
        Check(by.size() == 3, "the shots: one number per tap (" + std::to_string(by.size()) + ")");
        Vec3 lastOrigin{};
        int tap = 0;
        for (const auto& [id, list] : by) {
            const WebShot& first = list.front().second;
            const WebShot& end = list.back().second;
            bool onlyLastEnded = end.ended;
            for (size_t i = 0; i + 1 < list.size(); ++i) onlyLastEnded = onlyLastEnded && !list[i].second.ended;
            const float pedZ = 7.65f;  // where the ped stood when the shot reached it (it is knocked back later)
            std::printf("      shot %u: frames %d .. %d (%zu), from %.2f %.2f %.2f to %.2f %.2f %.2f, hit ped %d\n", id, list.front().first, list.back().first, list.size(), first.origin.x, first.origin.y,
                        first.origin.z, end.pos.x, end.pos.y, end.pos.z, end.hitPed);
            Check(list.size() == 9 && onlyLastEnded, "shot " + std::to_string(id) + ": nine frames in the list (MSM2's creation and eight moves), only the last one ended (" + std::to_string(list.size()) + ")");
            Check(list.front().first == r.shotFrames[size_t(tap)], "shot " + std::to_string(id) + ": listed from its creation frame");
            Check(end.hitPed == 7 && std::fabs(end.pos.z - pedZ) < 0.5f && end.pos.y > 0.2f && end.pos.y < 2.0f, "shot " + std::to_string(id) + ": it ends on the ped's body");
            Check(first.origin.y > 0.8f && first.origin.y < 1.8f && std::fabs(first.origin.x) > 0.05f && first.origin.z < 1.0f && length(first.pos - first.origin) < 1e-4f,
                  "shot " + std::to_string(id) + ": it leaves the hero's hand (chest height, to a side of him) and sits at it on its first frame");
            Check(length(first.dir) > 0.99f && first.dir.z > 0.95f, "shot " + std::to_string(id) + ": its direction is the unit vector towards the ped");
            if (tap > 0) Check(length(first.origin - lastOrigin) > 0.1f, "shot " + std::to_string(id) + ": the hands take turns (it leaves the other hand than the shot before)");
            lastOrigin = first.origin;
            ++tap;
        }
        // The same list fed to the drawer, as the plugin does each frame.
        WebShotFx fx{msm2::assets::Archives(argv[3])};
        std::map<uint32_t, std::vector<std::pair<int, std::string>>> seen;
        const Vec3 eye{0.0f, 2.5f, -4.0f};
        std::map<uint32_t, int> balls, trails, bursts;
        std::map<uint32_t, std::vector<float>> ballLength;
        std::map<uint32_t, uint32_t> ballTris, bigBurst;
        std::map<uint32_t, float> nearGap, startGap;  // the rows' first point from the hand's shooter point (worst frame); the first ball's nose from it
        std::map<uint32_t, Vec3> lastNose;
        size_t at = 0;
        for (int frame = 0; frame < 600; ++frame) {
            std::vector<WebShot> now;
            while (at < r.shotLog.size() && r.shotLog[at].first == frame) now.push_back(r.shotLog[at++].second);
            // GTA's hands, drawn behind the graph's and moving: the web shooter points the drawer is given (webshot.h).
            const std::array<Vec3, 2> hands{Vec3{-0.3f + 0.004f * float(frame), 1.15f, 0.25f}, Vec3{0.3f - 0.003f * float(frame), 1.25f, 0.3f}};
            fx.frame(now, 1.0f / 60.0f, eye, &hands);
            for (const WebShotRow& row : fx.rows()) {
                if (row.kind == kBallKind || row.kind == kTrailKind) {
                    const bool right = by.at(row.id).front().second.right;
                    const Vec3 near = toMsm2(row.nearEnd);
                    nearGap[row.id] = std::max(nearGap[row.id], length(near - hands[right ? 1 : 0]));
                    if (row.kind == kBallKind && ballLength[row.id].empty()) startGap[row.id] = length(toMsm2(row.farEnd) - hands[right ? 1 : 0]);
                    if (row.kind == kBallKind) lastNose[row.id] = toMsm2(row.farEnd);
                }
                if (row.kind == kBallKind) ++balls[row.id], ballTris[row.id] = std::max(ballTris[row.id], row.tris), ballLength[row.id].push_back(row.size);
                if (row.kind == kTrailKind) ++trails[row.id];
                if (row.kind == kBurstKind) ++bursts[row.id], bigBurst[row.id] = std::max(bigBurst[row.id], row.tris);
            }
            for (const FxTri& t : fx.tris()) {
                const Vec3 a = toMsm2(t.a), b = toMsm2(t.b), c = toMsm2(t.c);
                if (!(dot(cross(b - a, c - a), eye - a) > 0.0f)) Check(false, "a drawn polygon faces away from the eye");
            }
        }
        for (const auto& [id, list] : by) {
            Check(balls[id] == 8 && ballTris[id] > 800, "shot " + std::to_string(id) + ": the ball is drawn on the eight frames before the hit (" + std::to_string(balls[id]) + ", up to " + std::to_string(ballTris[id]) + " triangles)");
            Check(trails[id] >= 8 + 17, "shot " + std::to_string(id) + ": the trail is drawn from the hand to the hit (not on the creation frame, where the ball sits at the hand) and for 0.3 s after it (" + std::to_string(trails[id]) + " frames)");
            Check(bursts[id] >= 17, "shot " + std::to_string(id) + ": a burst follows the hit (" + std::to_string(bursts[id]) + " frames)");
        }
        for (const auto& [id, list] : by) {
            Check(nearGap[id] < 1e-3f, "shot " + std::to_string(id) + ": the ball's and the trail's first point is the firing hand's web shooter point on every frame they are drawn, also after the hit (" + std::to_string(nearGap[id]) + " m)");
            Check(startGap[id] < 1e-3f, "shot " + std::to_string(id) + ": the ball first shows at that point, not at the flight's origin (" + std::to_string(startGap[id]) + " m)");
            Check(length(lastNose[id] - list[list.size() - 2].second.pos) < 1e-3f, "shot " + std::to_string(id) + ": its last ball is back on the flight's own line");
        }
        for (const auto& [id, len] : ballLength)
            Check(len.size() == 8 && std::fabs(len[0] - 0.25f * kBallLength) < 0.01f && std::fabs(len[1] - kBallLength) < 0.01f && std::fabs(len[7] - kBallLength) < 0.01f,
                  "shot " + std::to_string(id) + ": the ball is a small round ball at the hand on its first frame (" + std::to_string(len[0]) + " m) and the whole 0.42 m capsule from the next on");
        Check(bigBurst[std::next(by.begin(), 1)->first] < 12, "the second hit's burst is the small one (" + std::to_string(bigBurst[std::next(by.begin(), 1)->first]) + " triangles)");
        const auto it = by.begin();
        Check(bigBurst[it->first] < 12 && bigBurst[std::next(it, 2)->first] > 40, "the burst of the third hit is the big one with the mist (" + std::to_string(bigBurst[it->first]) + " triangles at the first hit, " +
              std::to_string(bigBurst[std::next(it, 2)->first]) + " at the third)");
        // The shell's build-up over the hits (webblanket.h): a share of its pieces, more after each hit.
        const auto grow = [&](int frame) { return frame < int(r.shellGrow.size()) ? r.shellGrow[size_t(frame)] : 0.0f; };
        const int hit1 = by.begin()->second.back().first, hit2 = std::next(by.begin(), 1)->second.back().first, hit3 = std::next(by.begin(), 2)->second.back().first;
        std::printf("      the shell's share of pieces: %.2f at the first hit's frame %d, %.2f 5 frames later, %.2f before the second hit (frame %d), %.2f at it, %.2f 20 frames after it, %.2f at the third\n", grow(hit1 + 1), hit1,
                    grow(hit1 + 6), grow(hit2 - 1), hit2, grow(hit2 + 1), grow(hit2 + 21), grow(hit3 + 1));
        Check(grow(hit1 + 1) > 0.1f && grow(hit1 + 1) < 0.35f, "the shell begins thin after the first hit (" + std::to_string(grow(hit1 + 1)) + ")");
        Check(grow(hit1 + 6) > grow(hit1 + 1) + 0.1f && grow(hit2 - 1) < 0.7f, "it builds up towards the first stage's ceiling, " + std::to_string(grow(hit2 - 1)));
        Check(grow(hit2 + 21) > grow(hit2 - 1) + 0.1f, "the second hit thickens it (" + std::to_string(grow(hit2 + 21)) + ")");
        Check(grow(hit3 + 20) > 0.85f, "it is dense after the third (" + std::to_string(grow(hit3 + 20)) + ")");
    }
    {  // 1b. An unaware ped's first web hit (docs/re/enemy-react.md "Round thirty-one"; dev/webshot-4 / 5, dev/webopen-1): MSM2's BotStatePlayAnim StandToTense, the turn to the
       // shooter, which the second hit leaves alone; the third's React_ImpactWeb takes the ped from it 34 frames on (the takes' 34, 34 and 35). The ped stands 7.65 m ahead facing away.
        const auto away = [](float x, float z) {
            Mat4 m = PedAt(x, z);
            m.r[0] = {1, 0, 0, 0}, m.r[2] = {0, 0, 1, 0};
            return m;
        };
        PedWorld w;
        w.ped[7].m = away(0.8f, 7.65f);
        w.ped[7].aware = false;
        Script sc = Taps(3, 18);
        sc.oneHit = false;
        const Result r = Run(argv, w, sc);
        const PedWorld::Ped& p = w.ped[7];
        std::string clips;
        for (const std::string& c : p.clips) clips += (clips.empty() ? "" : " ") + c;
        std::printf("      RB x 3, 18 frames apart, at an unaware ped 7.65 m ahead facing away: clips %s; web impacts %d, taken at %d\n", clips.c_str(), p.webImpacts, p.takenAt);
        Check(!r.threw && p.webImpacts == 3, "unaware ped, three taps: the shots reach it (" + std::to_string(p.webImpacts) + " web impacts)");
        Check(!p.clips.empty() && p.clips[0].rfind("standtotense_v", 0) == 0, "its first clip is StandToTense's turn (" + (p.clips.empty() ? std::string("none") : p.clips[0]) + ")");
        const int firstHit = 60 + 7 + 9;  // the first shot leaves 7 frames after its press and flies nine frames
        Check(p.takenAt >= firstHit - 2 && p.takenAt <= firstHit + 2, "the bot has the ped from the first hit (frame " + std::to_string(p.takenAt) + ", the hit on " + std::to_string(firstHit) + ")");
        Check(p.clips.size() >= 2 && p.clips[1].rfind("react_impactweb", 0) == 0, "the second hit starts nothing; the third's knock-back follows the StandToTense (" + clips + ")");
        Check(p.clips.size() == 2, "and no other clip (" + std::to_string(p.clips.size()) + ")");
        // The effect's React_Webbed_Partial (docs/re/enemy-react.md "Round thirty-three"): the body's React_ImpactWeb with the arm partial over it on both arms' masks, from the third hit only.
        Check(p.overlays.size() == 1 && p.overlays[0].rfind("react_webbed_partial_v", 0) == 0 && p.overlays[0].find("@" + std::to_string(msm2host::kArmOnlyRight) + "/" + std::to_string(msm2host::kArmOnlyLeft)) != std::string::npos,
              "the third hit's body (React_ImpactWeb) carries the arm partial on the right and left arm masks, the first two hits none (" + std::to_string(p.overlays.size()) + " overlay starts)");
    }
    {  // 1c. The same two taps without a third: the clip plays out and GTA has the ped back facing the hero; an aware ped is left to GTA as before.
        for (const bool aware : {false, true}) {
            PedWorld w;
            Mat4 m = PedAt(0.8f, 7.65f);
            m.r[0] = {1, 0, 0, 0}, m.r[2] = {0, 0, 1, 0};
            w.ped[7].m = m;
            w.ped[7].aware = aware;
            Script sc = Taps(2, 18);
            sc.oneHit = false;
            sc.frames = 60 + 2 * 18 + 300;
            const Result r = Run(argv, w, sc);
            const PedWorld::Ped& p = w.ped[7];
            const Vec3 to = normalized(Vec3{-p.m.r[3].x, 0.0f, -p.m.r[3].z});
            const float facing = p.m.r[2].x * to.x + p.m.r[2].z * to.z;
            std::printf("      RB x 2 at an %s ped facing away: taken %d, released %d, clips %zu, facing the hero %.3f\n", aware ? "aware" : "unaware", p.taken, p.released, p.clips.size(), facing);
            Check(!r.threw && p.webImpacts == 2 && p.webbedCalls == 0, std::string(aware ? "aware" : "unaware") + " ped, two taps: no webbed effect");
            if (aware) {
                Check(!p.taken && p.clips.empty() && facing < -0.9f, "an aware ped: GTA keeps it (no bot, no clip, still facing away)");
            } else {
                Check(p.taken && p.released && p.clips.size() == 1 && p.clips[0].rfind("standtotense_v", 0) == 0, "an unaware ped: one StandToTense, then GTA has it back");
                Check(facing > 0.98f, "turned to face the shooter within 11 degrees (the takes' natural turns end 0, 1 and -8 off; " + std::to_string(facing).substr(0, 5) + ")");
                Check(p.hits == 0 && !p.dead, "no hit, the ped lives");
            }
        }
    }
    {  // 1b. One tap at a ped that lives: the web shell lasts as long as the web status' build-up. The hunter's config (the install): a shot's 10 of
       //     WebbedThreshold 30, WebbedDecayDelay 2 s, WebbedDecayRate 10 a second (the takes' trackers hold these: status_webbed_config_replay on
       //     dev/webshot-3 .. 5), so the build-up is gone 3 s after the hit: 180 updates at 60 a second.
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        Script sc = Taps(1, 40);
        sc.oneHit = false;
        const Result r = Run(argv, w, sc);
        const int held = r.shellFirst < 0 ? 0 : r.shellLast - r.shellFirst + 1;
        std::printf("      one RB tap at a ped that lives: the web shell whole on frames %d .. %d (%d frames)\n", r.shellFirst, r.shellLast, held);
        Check(!r.threw && w.ped[7].webImpacts == 1 && !w.ped[7].dead, "one tap: one web impact, the ped lives");
        Check(held >= 178 && held <= 184, "one tap: the web shell is whole for " + std::to_string(held) + " frames (MSM2: 2 s of delay and 1 s of decay, 180), then goes");
        Check(r.shellLast < sc.frames - 60, "one tap: the shell is gone before the run ends");
    }
    {  // 2. A tall wall 1 m behind the ped: the web sticks it to the wall (BotStateWallStuck on the bot host), which kills it. The trajectory check's upper probe
       //    meets the wall too: the high stick, kind 6 (React_Webbed_ToWall / React_Webbed_Wall, the body's pivot 1.25 under the wall point).
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        w.walls = {{{-3, 0, 7.0f}, {3, 4, 7.4f}}};
        AudioTrace audio(argv[3]);
        Script sc = taps;
        sc.audio = &audio;
        const Result r = Run(argv, w, sc);
        Show("RB x 4 at a ped 6 m ahead with a wall 1 m behind it", r, w);
        audio.print("wall behind");
        Check(audio.count("WPN_Web_FullyWebbed", "ped 7") == 1 && audio.first("WPN_Web_FullyWebbed", "ped 7") == w.ped[7].takenAt, "wall behind: WPN_Web_FullyWebbed on the frame the webbed effect starts");
        // BotStateWallStuck's OnEnter 0x896610 posts BotWallStuckEvent: enm_aud_shared answers Stop_OBJ_Yanked_Flewby (dev/camera-10 and the stealth kills: the same stop
        // after a yanked or thrown bot's landing). It comes on the frame of the stick; dev/rbaudio-1's stick (5520 -> 5523 and 5534) has no Play_WPN_Web_FullWrap and no
        // WPN_gdgt_webShooter_bullet_impact on the enemy: the blanket over the pinned ped makes no sound of its own.
        Check(audio.count("Stop_OBJ_Yanked_Flewby", "ped 7") == 1 && audio.first("Stop_OBJ_Yanked_Flewby", "ped 7") == w.ped[7].hitAt, "wall behind: Stop_OBJ_Yanked_Flewby sounds once on the frame of the stick (" +
              std::to_string(audio.first("Stop_OBJ_Yanked_Flewby", "ped 7")) + " against " + std::to_string(w.ped[7].hitAt) + ")");
        Check(audio.count("WPN_gdgt_webShooter_bullet_impact", "ped 7") == 0 && audio.count("Play_WPN_Web_FullWrap", "ped 7") <= 1,
              "wall behind: no blanket sound over the pinned ped (the impact " + std::to_string(audio.count("WPN_gdgt_webShooter_bullet_impact", "ped 7")) + " times, Play_WPN_Web_FullWrap " +
                  std::to_string(audio.count("Play_WPN_Web_FullWrap", "ped 7")) + " times, the react clip's own at most once; the take: none)");
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw, "wall behind: no exception");
        Check(p.webImpacts == 3, "wall behind: three shots reach the ped (the third fills the tracker; the fourth has no live target)");
        Check(p.taken && p.webbedCalls == 0, "wall behind: the bot host takes the ped for the wall state (MeleeGuests::webWall), no loose webbed state");
        Check(p.hits == 1 && r.deathState == "stationary_fire" && p.impactsAtHit == 3, "wall behind: the one hit is the wall state's kill, after the third shot and after the ped was taken");
        Check(p.m.r[3].z > 6.2f && p.m.r[3].z < 7.0f, "wall behind: the ped is moved to the wall (z " + std::to_string(p.m.r[3].z).substr(0, 4) + ", the wall at 7.0)");
        Check(p.dead || p.doomed, "wall behind: the wall state's own kill takes the ped out");
        // MSM2's order and frames (dev/webshot-4 3996 / 3998, dev/webshot-5 4117 / 4119 .. 4123, dev/webwall-1 4029 .. 4032): the reaction on the effect's frame, the
        // stick two frames later, the body at the wall after the state's warp (four frames for the takes' 0.89 m; 0.84 m here).
        // The variants are the hit react tags' (msm2/hit_react_tags.h, hosted in wallstuck.h): the ped faced the hero, so its back is to the wall (kDirectionSouth),
        // and it is on its feet in the knock-back's pose (kUpright): clips 675dfc44 / 7543378b.
        Check(p.clips.size() >= 3 && p.clips[0].rfind("react_impactweb", 0) == 0 && p.clips[1] == "react_webbed_towall_v8afe99a9" && p.clips[2] == "react_webbed_wall_v82d5d93f",
              "wall behind: the knock-back first, then the high stick's classes in their South / Upright variants (kind 6: React_Webbed_ToWall, React_Webbed_Wall)");
        // The wall point is block C's hit, at the mover radius + 1.1 over the feet (1.55); the pivot is 1.25 under it.
        Check(std::fabs(p.m.r[3].y - 0.30f) < 0.02f, "wall behind: the body hangs with its root " + std::to_string(p.m.r[3].y).substr(0, 4) + " over the ground (kind 6: the wall point 1.55 less the pivot 1.25)");
        Check(p.hitAt - p.takenAt == 2, "wall behind: the stick comes two frames after the reaction's start (" + std::to_string(p.hitAt - p.takenAt) + "), as in the takes");
        // The intro is the variant's own 0.233 s: the warp takes frames, as in 2c.
        Check(p.movedAt - p.hitAt >= 3 && p.movedAt - p.hitAt <= 4, "wall behind: the wall state warps the body to its place over frames (" + std::to_string(p.movedAt - p.hitAt) + " after the stick; the takes' low stick: four)");
    }
    {  // 2b. The same wall with the host stepping 1 / 30 s: the first wall check is the reaction's second update, by MSM2's order (the kind's update 0x4bfa40: the
       //     update after the effect's frame starts the reaction and asks no wall check), not a time after its start.
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        w.walls = {{{-3, 0, 7.0f}, {3, 4, 7.4f}}};
        Script sc = taps;
        sc.dt = 1.0f / 30.0f;
        const Result r = Run(argv, w, sc);
        Show("RB x 4 at a ped 6 m ahead with a wall 1 m behind it, 30 steps a second", r, w);
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw && p.taken && p.hits == 1 && p.impactsAtHit == 3, "wall behind, 30 Hz: the ped is stuck by the third shot's web");
        Check(p.hitAt - p.takenAt == 2, "wall behind, 30 Hz: the stick comes on the second update after the reaction's start (" + std::to_string(p.hitAt - p.takenAt) + ")");
    }
    {  // 2c. A low obstacle 1 m behind the ped (its top 1.05 over the ground: the upper probe passes over it): the low stick, kind 5, as the takes' generator.
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        w.walls = {{{-3, 0, 7.0f}, {3, 1.05f, 7.4f}}};
        const Result r = Run(argv, w, taps);
        Show("RB x 4 at a ped 6 m ahead with a low obstacle 1 m behind it", r, w);
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw && p.taken && p.hits == 1 && p.hitAt - p.takenAt == 2, "low obstacle: stuck two frames after the reaction's start");
        Check(p.clips.size() >= 3 && p.clips[1].rfind("react_webbed_towall_low", 0) == 0 && p.clips[2].rfind("react_webbed_wall_low", 0) == 0,
              "low obstacle: the low stick's classes (kind 5: React_Webbed_ToWall_Low, React_Webbed_Wall_Low)");
        // The wall point is block B's hit, 1.0 over the feet (the takes: 1.002); the pivot is 1.0 under it: the root stays on the ground.
        // dev/webshot-5: the stick 4119, the body at its place after the update of 4123 (0.886 m; here about 0.84 m at the state's 17 m/s).
        Check(p.movedAt - p.hitAt >= 3 && p.movedAt - p.hitAt <= 4, "low obstacle: the body is warped to its place over frames (" + std::to_string(p.movedAt - p.hitAt) + " after the stick; the take: four)");
        Check(std::fabs(p.m.r[3].y) < 0.02f && p.m.r[3].z > 6.7f && p.m.r[3].z < 7.0f, "low obstacle: the root stays on the ground at the obstacle (y " + std::to_string(p.m.r[3].y).substr(0, 4) + ", z " + std::to_string(p.m.r[3].z).substr(0, 4) + ")");
    }
    {  // 2a. A wall 1.6 m behind the ped: out of the check's reach when the reaction starts; the knock-back carries the ped towards it while the window is open.
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        w.walls = {{{-3, 0, 7.6f}, {3, 4, 8.0f}}};
        const Result r = Run(argv, w, taps);
        Show("RB x 4 at a ped 6 m ahead with a wall 1.6 m behind it", r, w);
        const PedWorld::Ped& p = w.ped[7];
        // No take has this distance. The check's probes reach 1.45 m (the test world meets a sweep's axis, not its sphere), and the clip does not carry the ped
        // into reach while the 0.1 s window is open: not stuck, short of the wall.
        Check(!r.threw && p.clips.size() == 1 && p.hits == 1 && p.m.r[3].z < 7.6f, "wall 1.6 m behind: knocked back, not stuck (z " + std::to_string(p.m.r[3].z).substr(0, 4) + ", the wall at 7.6)");
    }
    {  // 2a'. A wall 1.45 m behind the ped, just out of the first check's reach (1.40 m sticks). MSM2 seeds the trajectory check with the event's distance once, at the
       //      reaction's start; the window's later checks run on the default seed, the bot's own motion over the look-ahead of 0.066 s (dev/webopen-1: 6 .. 14 cm),
       //      so the knock-back's first centimetres do not bring the wall into reach. (A seed by distance on every frame sticks it on the reaction's fourth frame.)
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        w.walls = {{{-3, 0, 7.45f}, {3, 4, 7.85f}}};
        const Result r = Run(argv, w, taps);
        Show("RB x 4 at a ped 6 m ahead with a wall 1.45 m behind it", r, w);
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw && p.clips.size() == 1 && p.hits == 1 && p.hitAt - p.takenAt == 8,
              "wall 1.45 m behind: not stuck, the final blow when the window is spent (" + std::to_string(p.hitAt - p.takenAt) + " frames after the reaction's start)");
    }
    {  // 2b. The wall 3 m behind the ped, beyond the stick's reach: webbed where it stands, as on open ground.
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        w.walls = {{{-3, 0, 9.0f}, {3, 4, 9.4f}}};
        const Result r = Run(argv, w, taps);
        Show("RB x 4 at a ped 6 m ahead with a wall 3 m behind it", r, w);
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw && p.webImpacts >= 3, "wall 3 m behind: the shots reach the ped");
        Check(!p.clips.empty() && p.clips[0].rfind("react_impactweb", 0) == 0 && p.m.r[3].z < 8.5f, "wall 3 m behind: knocked back short of the wall, not stuck to it (z " + std::to_string(p.m.r[3].z).substr(0, 4) + ", the wall at 9.0)");
        Check(p.hits == 1 && p.dead && p.impactsAtHit == 3, "wall 3 m behind: webbed down is the knock-out, at the third shot");
    }
    {  // 3. The ped behind cover: a 2.5 m wall across the line. The gadget pick has no target; the shots stop at the wall.
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        w.walls = {{{-3, 0, 3.0f}, {3, 2.5f, 3.2f}}};
        AudioTrace audio(argv[3]);
        Script sc = taps;
        sc.audio = &audio;
        const Result r = Run(argv, w, sc);
        Show("RB x 4 at a ped behind a 2.5 m wall", r, w);
        audio.print("behind cover");
        // The shots that hit the map sound their impact too (dev/rbaudio-1 5004 -> 5007: shoot, impact on the shot's object 1 m away), with no splash perk (it counts hits on an enemy).
        int impacts = 0, splashes = 0;
        for (int n = 1; n <= 4; ++n) {
            impacts += audio.count("WPN_gdgt_webShooter_bullet_impact", "shot " + std::to_string(n)) == 1 && audio.first("WPN_gdgt_webShooter_bullet_impact", "shot " + std::to_string(n)) > audio.first("WPN_gdgt_webShooter_bullet_shoot", "shot " + std::to_string(n));
            splashes += audio.count("Wpn_Gdgt_Web_Shooter_Splash", "shot " + std::to_string(n));
        }
        Check(impacts == 4 && splashes == 0, "behind cover: each of the four shots sounds its impact on the wall once after its shot, and no splash (" + std::to_string(impacts) + " impacts, " + std::to_string(splashes) + " splashes)");
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw, "behind cover: no exception");
        Check(p.webImpacts == 0 && p.webbedCalls == 0 && p.hits == 0 && !p.taken, "behind cover: the ped is not picked and not webbed");
    }
    {  // 4. A ped 8 m to the side (outside the pick's cone and the view): not picked.
        PedWorld w;
        w.ped[7].m = PedAt(8, 1);
        const Result r = Run(argv, w, taps);
        Show("RB x 4 with a ped 8 m to the side", r, w);
        const PedWorld::Ped& p = w.ped[7];
        Check(!r.threw, "to the side: no exception");
        Check(p.webImpacts == 0 && p.webbedCalls == 0 && p.hits == 0, "to the side: the ped is not picked and not webbed");
    }
    {  // 5. Nobody.
        PedWorld w;
        const Result r = Run(argv, w, taps);
        Show("RB x 4 at nobody", r, w);
        Check(!r.threw && r.shots == 4, "nobody: four shots, no exception");
        // The shot's timing, MSM2's (dev/webshot-5, RB down four frames as here; dev/webtap-1 for the rule): the weapon's triggers are kSingleShotTap, read by the
        // ported poll through the button cache, so a press is answered when RB is up again; the request goes to the manager and the hero's weapon transition takes it
        // on the next frame, HeroWeaponStateFiring with it (4066 -> 4071); a later tap inside the fire state re-enters Firing on the frame it is read (4084 -> 4088,
        // 4102 -> 4106). Firing to the shot is the takes' (STAND-IN): three frames after the first entry (4071 -> 4074), two after a re-entry (4088 -> 4090, 4106 -> 4108).
        const int entry = r.frames("idle");
        std::string shots;
        for (const int f : r.shotFrames) shots += (shots.empty() ? "" : " ") + std::to_string(f);
        std::printf("      taps at 60 100 140 180: the fire state from frame %d, the shots on frames %s\n", entry, shots.c_str());
        Check(entry == 65, "nobody: the fire state (and Firing) starts five frames after the press (" + std::to_string(entry - 60) + "; the takes: 3 .. 5, with this tap 5)");
        Check(r.shotFrames.size() == 4 && r.shotFrames[0] - entry == 2,
              "nobody: the first shot leaves two 60 Hz frames after Firing's entry (0.0333 s; the take's 4071 -> 4074 has 16.4 + 16.8 ms in its first two)");
        Check(r.shotFrames.size() == 4 && r.shotFrames[1] == 106 && r.shotFrames[2] == 146 && r.shotFrames[3] == 186,
              "nobody: a later tap's shot leaves six frames after its press: Firing re-entered on the fourth, the shot two later (the takes: 4084 -> 4088 -> 4090, 4102 -> 4106 -> 4108)");
        // HeroStateStationaryFire has no end of its own: in dev/webshot-4 and -5 it is held 336, 341, 452 and 454 frames from its entry, until the harness's stick, and 919
        // frames until a hit, while the weapon's Firing state inside it ends 39 frames after its last entry.
        Check(r.frames("stationary_fire") >= 454, "nobody: with no other input the fire state is still held " + std::to_string(r.frames("stationary_fire")) + " frames after its entry (the takes: up to 454 and 919)");
    }
    {  // 6. The stick after the taps: the takes' HeroStateRun starts on the stick's first frame or the next (webshot-5 frames 3866 and 4524 -> 4525, webshot-4 3744 and 4290 -> 4291).
        PedWorld w;
        Script sc = taps;
        sc.stickFrom = 300;
        sc.frames = 360;
        const Result r = Run(argv, w, sc);
        Show("RB x 4 at nobody, the stick forward from frame 300", r, w);
        const int held = r.frames("stationary_fire");
        Check(!r.threw && r.shots == 4, "stick after the taps: four shots, no exception");
        Check(held >= 235 - 2 && held <= 235 + 1, "stick after the taps: the fire state ends within a frame of the stick (" + std::to_string(held) + " frames from its entry on frame 65; the stick at 300)");
        Check(r.states.size() >= 3 && r.states[2].first != "stationary_fire" && r.states[2].first != "idle", "stick after the taps: the hero moves off (" + r.sequence() + ")");
    }
    {  // 7. RB while running (no take has it: nothing of MSM2's to compare; the host leaves the fire state for the run at once and the shot still leaves).
        PedWorld w;
        Script sc = Taps(1, 40);
        sc.stickFrom = 30;
        sc.frames = 200;
        const Result r = Run(argv, w, sc);
        Show("RB x 1 with the stick held", r, w);
        Check(!r.threw && r.shots == 1, "stick held: the shot leaves, no exception");
    }
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails != 0;
}
