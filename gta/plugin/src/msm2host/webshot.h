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
// MSM2 space in, GTA triangles out; call inside GameMxcsr.
#pragma once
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
    int firstFrame = 0, lastFrame = 0;  // the frames the shooter reported it (the frame counter of this class)
    bool ended = false;
    int hitPed = 0;
    uint32_t hitNumber = 0;  // the ped's hit count within kHitWindow seconds (1, 2, 3 ..)
};

class WebShotFx {
public:
    explicit WebShotFx(const msm2::assets::Archives& archives);
    // One frame: the shots the shooter stepped (flying()), the frame's dt in seconds, the eye (MSM2 world).
    void frame(const std::vector<WebShot>& shots, float dt, const Vec3& eye);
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

// The fx constants, here for the test.
constexpr float kBallLength = 0.42f;      // the model's z extent
constexpr float kTrailFade = 0.3f;        // seconds the trail stays after the hit (OURS; the footage: still there at 0.22 s, faint)
constexpr float kHitWindow = 4.0f;        // seconds a ped's hit count lives (the web status' build-up window, OURS)
constexpr uint32_t kBigBurstHit = 3;      // the hit that sticks him to the wall: the mist and the shreds

}  // namespace msm2host
