// What a web shot of the RB shooter shows in GTA (docs/log/claude-weblines.md round twelve): the projectile from the firing hand to its hit, its trail,
// and the burst where it lands. The shot's flight itself is the shooter's (webshooter.h: ported homing motion, its hit and its time); this class only draws it.
// MSM2's, read from the install and measured in its footage (dev/webwall-1, the second rb x 3 step, video 19.2 s on, 60 fps frames):
//  - THE BALL: the weapon's shot actor (wpn_Web_Shooter_Projectile.actor) plays its conduit's visual effect wpn_ImpactWeb_Projectile.visualeffect, whose model is
//    objects/fx/webs/gadget_impactweb/ig_impactweb_projectile_01.model (3,072 triangles, 0.055 x 0.07 m across, 0.42 m long from its nose at the origin back
//    along -z, the material gdgt_impactweb_projectile_web; ShotMotionWebShooter's Orientation is FaceVelocityOrientation). In the footage it appears at the
//    hand as a small round ball (frame 51), is the full stretched grey-white capsule from the next frame on (52 .. 55) and is gone at the hit (56).
//  - THE TRAIL: the effect's smoke trail material (gbl_smoke_sim_trail_no_heat_00): a thin grey-white line from the hand to the ball, which stays from the hit
//    back to the hand and fades over the frames after it (still there 13 frames after the hit, frame 70, faint).
//  - THE BURST: the impact splash effect gdgt_ImpactWeb_Projectile_Impact_Splash.visualeffect (web debris pieces, a smoke puff, a liquid splash): the third hit
//    on a ped, which sticks him to the wall, is a white mist and flying shreds (frames 72 .. 90 of the take); the first two hits only throw a few sparks at the body.
// OURS, each a STAND-IN for the visual effect's emitters (the effect format is not read): the ball's growth over its first 0.42 m of flight (from the footage:
// a small round ball at the hand), the trail's width and fade, the shreds (their count, speed, length and life) and the mist's puffs. The ball is the
// model's own triangles, shaded by one fixed light (script polygons are unlit; the material's grey and its highlights as a two-level shade).
// WHERE THE SHOT STARTS (docs/log/claude-weblines.md round thirteen): MSM2's shot leaves its emitter locator igLoc_webShooter_R / _L (joint RT_ / LF_webShooter on the
// wrist, 3 mm from igLoc_*_webStart in the rig), and the shooter's flight starts at the graph's pose (webshooter.cpp hand()). GTA's arm plays the fire animation 2 to 4 frames
// behind the graph's with a smaller thrust, so the picture starts the ball and the trail at that emitter ON THE PED AS GTA DRAWS HIM: the host reads the hand bone plus the
// locator's offset (kShooterInHand: the offset of webStart through retarget.py's wrist alignment, host.cpp kLocators) on every frame. The ball's drawn place is the flight's
// plus the gap between that point and the flight's origin at the shot's creation, which fades over the first kLeadDistance metres of flight (the flight itself, its
// times and its hit are not touched); the trail's near end is that point on every frame it is drawn, also after the hit.
// MSM2 space in, GTA triangles out; call inside GameMxcsr.
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "coords.h"
#include "msm2/assets.h"
#include "webshooter.h"

namespace msm2host {

// One coloured script polygon (GTA world), wound to face the eye.
struct FxTri {
    GVec a, b, c;
    uint8_t r, g, bl, alpha;
};

// What was built for one shot this frame (the combat log's web rows, kind kBallKind / kTrailKind / kBurstKind).
constexpr int32_t kBallKind = -3, kTrailKind = -4, kBurstKind = -5;
struct WebShotRow {
    uint32_t id;
    int32_t kind;
    GVec nearEnd, farEnd;
    float size;      // the ball: its length; the trail: its alpha; the burst: its age
    uint32_t tris;   // triangles built (before the eye's facing test the ball's are all of them)
};

// A shot's whole flight, for the checks: where it left, where it ended, the frames between.
struct WebShotFlight {
    uint32_t id = 0;
    Vec3 origin{}, end{};
    Vec3 start{};  // where the ball first showed (the drawn hand's web shooter point at the creation)
    int firstFrame = 0, lastFrame = 0;  // the frames the shooter reported it (the frame counter of this class)
    bool ended = false;
    int hitPed = 0;
    uint32_t hitNumber = 0;  // the ped's hit count within kHitWindow seconds (1, 2, 3 ..)
};

class WebShotFx {
public:
    explicit WebShotFx(const msm2::assets::Archives& archives);
    // One frame: the shots the shooter stepped (flying()), the frame's dt in seconds, the eye (MSM2 world).
    // `hands`: the web shooter point of the left and the right hand as GTA draws the ped this frame (MSM2 space); without them the shots' own origins.
    void frame(const std::vector<WebShot>& shots, float dt, const Vec3& eye, const std::array<Vec3, 2>* hands = nullptr);
    // A new traversal or a hand-back: nothing in flight, nothing fading.
    void reset();
    const std::vector<FxTri>& tris() const { return tris_; }
    const std::vector<WebShotRow>& rows() const { return rows_; }
    const std::vector<WebShotFlight>& flights() const { return flights_; }
    int frames() const { return frame_; }

private:
    struct Tri {
        Vec3 a, b, c;  // model space (nose at the origin, tail along -z), wound outward
    };
    struct Fly {
        uint32_t id;
        Vec3 origin, nose, dir;
        bool right = true;
        Vec3 lead{};  // the drawn start at the creation minus the flight's origin
        Vec3 start{};  // the drawn start now (the hand's shooter point)
        float travelled = 0.0f, age = 0.0f;
        bool ended = false;
        float since = 0.0f;  // seconds since the end
    };
    struct Burst {
        uint32_t id;
        Vec3 at, dir;
        float age = 0.0f;
        uint32_t number;  // the hit's number on its ped
    };
    std::vector<Tri> ball_;
    std::vector<Fly> flying_;
    std::vector<Burst> bursts_;
    struct Hits {
        uint32_t count = 0;
        float since = 0.0f;
    };
    std::map<int, Hits> hits_;
    std::vector<FxTri> tris_;
    std::vector<WebShotRow> rows_;
    std::vector<WebShotFlight> flights_;
    int frame_ = 0;
};

// The offset of MSM2's web shooter locator from GTA's hand bone, in the bone's own frame ([0] SKEL_L_Hand 18905, [1] SKEL_R_Hand 57005): igLoc_*_webStart through the wrist's
// rest alignment (host.cpp kLocators[i][0]; webShooter is 3 mm from webStart in data/msm2/skeleton/peter_spiderman.json).
constexpr float kShooterInHand[2][3] = {{-0.0089f, 0.0073f, 0.0299f}, {-0.0089f, 0.0073f, -0.0299f}};
constexpr int kHandBones[2] = {18905, 57005};
constexpr float kLeadDistance = 1.5f;     // metres of flight over which the ball's drawn place joins the flight's (OURS)

// The fx constants, here for the test.
constexpr float kBallLength = 0.42f;      // the model's z extent
constexpr float kTrailFade = 0.3f;        // seconds the trail stays after the hit (OURS; the footage: still there at 0.22 s, faint)
constexpr float kHitWindow = 4.0f;        // seconds a ped's hit count lives (the web status' build-up window, OURS)
constexpr uint32_t kBigBurstHit = 3;      // the hit that sticks him to the wall: the mist and the shreds

}  // namespace msm2host
