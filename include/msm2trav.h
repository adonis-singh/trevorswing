/* msm2trav.h: C API of the MSM2 traversal library (the ported Marvel's Spider-Man 2 hero traversal, camera and
 * animation graph, packaged so any game can host it). Spec: docs/library/api-spec.md. Host guide:
 * docs/library/host-guide.md. This header is the design target; the library behind it is built by the refactor in
 * docs/library/split-plan.md (today's code is gta/plugin/src/msm2host + port/, driven by host.cpp and tse_game).
 *
 * Conventions used everywhere below (api-spec.md section 2):
 * - MSM2 space: right-handed, Y up, metres, seconds, radians unless a field says degrees.
 * - Matrices are row-vector 4x4: rows 0..2 are the X, Y, Z axes, row 3 the translation, column 3 = (0, 0, 0, 1);
 *   a point p maps to p.x * row0 + p.y * row1 + p.z * row2 + row3.
 * - The hero's origin is at his feet.
 * - Cameras: row 0 = left, row 1 = up, row 2 = forward (view direction), row 3 = eye.
 * - FOV: MSM2's lens FOV, horizontal, radians, at a 16:9 aspect. A host with a vertical FOV v (radians) at any
 *   aspect converts with h = 2 * atan(tan(v / 2) * 16 / 9).
 * - Every call runs on the thread that created the context. Nothing here is thread safe.
 * - Fail fast: any status other than MSM2T_OK leaves the context failed; only msm2t_error, msm2t_reset and
 *   msm2t_destroy work on it afterwards.
 * Compiles as C99 and C++.
 */
#ifndef MSM2TRAV_H
#define MSM2TRAV_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(MSM2T_STATIC)
#define MSM2T_API
#elif defined(_WIN32)
#if defined(MSM2T_BUILD)
#define MSM2T_API __declspec(dllexport)
#else
#define MSM2T_API __declspec(dllimport)
#endif
#else
#define MSM2T_API __attribute__((visibility("default")))
#endif

/* ---- Versioning (api-spec.md section 10) ---------------------------------------------------------------------- */

/* A host passes MSM2T_VERSION in msm2t_config.api_version. msm2t_create refuses a different major, or a minor
 * newer than the library's. Minor versions only append fields at the end of structs that carry `size`. */
#define MSM2T_VERSION_MAJOR 0u
#define MSM2T_VERSION_MINOR 1u
#define MSM2T_VERSION ((MSM2T_VERSION_MAJOR << 16) | MSM2T_VERSION_MINOR)

typedef struct msm2t_build_info {
    uint32_t version;          /* MSM2T_VERSION the library was built with */
    const char* source_commit; /* commit of the ported code */
    const char* msm2_exe;      /* the executable the port and its addresses come from: "Spider-Man2.exe 1.131.0.0" */
    uint32_t pack_version;     /* tuning pack layout the library reads (api-spec.md section 3.2) */
    uint32_t portable_simd;    /* 1: built with the portable SIMD path (not x86-64 intrinsics) */
} msm2t_build_info;

MSM2T_API const msm2t_build_info* msm2t_build(void);

/* ---- Status (api-spec.md section 8) -------------------------------------------------------------------------- */

typedef enum msm2t_status {
    MSM2T_OK = 0,
    MSM2T_E_USAGE = 1,    /* call not allowed now (e.g. msm2t_reset while active, a NULL pointer, wrong size) */
    MSM2T_E_VERSION = 2,  /* api_version or a data file's version does not match */
    MSM2T_E_DATA = 3,     /* a data file is missing, short or malformed */
    MSM2T_E_HOST = 4,     /* a host callback returned nonzero or broke its contract (e.g. count > max_hits), or
                             the host's world has a hole (a hosted fall with nothing below the hero) */
    MSM2T_E_UNHOSTED = 5, /* the MSM2 code reached a path that has no port or no host answer yet */
    MSM2T_E_INTERNAL = 6, /* an invariant of the ported code failed */
    MSM2T_E_FAILED = 7    /* the context failed on an earlier call; reset or destroy it */
} msm2t_status;

/* ---- Basic types --------------------------------------------------------------------------------------------- */

typedef struct msm2t_vec3 {
    float x, y, z;
} msm2t_vec3;

typedef struct msm2t_mat4 {
    float m[4][4]; /* m[row][column], row-vector convention (see the top of this file) */
} msm2t_mat4;

typedef struct msm2t_ctx msm2t_ctx;

/* ---- Pad (api-spec.md section 4.2) --------------------------------------------------------------------------- */

/* XINPUT_GAMEPAD layout and button bits, before any dead zone: the library runs MSM2's own device conversion
 * (GamepadXInput 0x3221970: radial stick dead zone 7849 / 8689, trigger threshold 30). */
#define MSM2T_PAD_UP 0x0001u
#define MSM2T_PAD_DOWN 0x0002u
#define MSM2T_PAD_LEFT 0x0004u
#define MSM2T_PAD_RIGHT 0x0008u
#define MSM2T_PAD_START 0x0010u
#define MSM2T_PAD_BACK 0x0020u /* cancels the traversal: hand-back */
#define MSM2T_PAD_LS 0x0040u
#define MSM2T_PAD_RS 0x0080u
#define MSM2T_PAD_LB 0x0100u
#define MSM2T_PAD_RB 0x0200u
#define MSM2T_PAD_A 0x1000u
#define MSM2T_PAD_B 0x2000u
#define MSM2T_PAD_X 0x4000u
#define MSM2T_PAD_Y 0x8000u

typedef struct msm2t_pad {
    uint16_t buttons;       /* MSM2T_PAD_* */
    uint8_t lt, rt;         /* 0..255; RT is the swing trigger */
    int16_t lx, ly, rx, ry; /* -32768..32767, +x right, +y up / forward */
} msm2t_pad;

/* ---- MSM2's frame clock (api-spec.md section 4.1) ------------------------------------------------------------ */

/* MSM2's game dt (frame clock 0x315af50): the mean of the last 6 frame intervals, each capped at 1/15 s. */
typedef struct msm2t_clock {
    double interval[6];
} msm2t_clock;

MSM2T_API void msm2t_clock_init(msm2t_clock* clock); /* all intervals 0 */
/* Pushes this frame's real interval (seconds) and returns the dt for msm2t_frame_in.dt. */
MSM2T_API float msm2t_clock_step(msm2t_clock* clock, double interval);

/* ---- World answers (api-spec.md section 5) ------------------------------------------------------------------- */

/* Surface flags (IgShapeTagCodec per-triangle filter info, enum .data 0x9fa5530). A query meets a surface when
 * (query mask & 0x7ff) == 0, or (query mask & surface flags) != 0. */
#define MSM2T_SURF_MOVE 0x001u
#define MSM2T_SURF_HERO_MOVE 0x002u
#define MSM2T_SURF_GROUND 0x004u
#define MSM2T_SURF_PROJECTILE 0x008u
#define MSM2T_SURF_TARGETING 0x010u
#define MSM2T_SURF_CAMERA 0x020u
#define MSM2T_SURF_CAM_OBSTRUCT 0x040u
#define MSM2T_SURF_WALL_RUN 0x080u
#define MSM2T_SURF_WATER 0x100u
#define MSM2T_SURF_WALL_CRAWL 0x200u
#define MSM2T_SURF_HERO_ALT_MOVE 0x400u
/* The flag sets MSM2's static world carries most (165,519 recorded hits) and the GTA host's classes use. */
#define MSM2T_SURF_BUILDING_WALL 0x6bfu /* solid level geometry: runnable, crawlable */
#define MSM2T_SURF_PROP 0x43fu          /* solid geometry owned by an object/prop/vehicle */
#define MSM2T_SURF_RAILING 0x4e7u       /* fences, railings, grilles */
#define MSM2T_SURF_FOLIAGE 0x42fu
#define MSM2T_SURF_WATER_BODY 0x120u

typedef struct msm2t_hit {
    msm2t_vec3 pos;    /* contact point on the obstacle */
    msm2t_vec3 normal; /* unit; points from the obstacle toward the query shape */
    float dist;        /* metres, meaning per query (see msm2t_world) */
    uint32_t entity;   /* 0: anything static (level, static props); else a listed msm2t_entity id (1..0xFFFFF) */
    uint16_t flags;    /* MSM2T_SURF_* of the primitive hit */
    int16_t material;  /* PhysicsAVMaterials index (0..89) the surface plays */
    uint64_t key;      /* MSM2 render .material asset id the surface plays, 0 for none */
} msm2t_hit;

/* Synchronous collision queries against the host's world as it is this frame (after the host's own physics, before
 * it draws). Each returns 0 on success, nonzero to fail the frame (MSM2T_E_HOST). Each writes *count <= max_hits
 * hits to out: the max_hits nearest, at most one per primitive, among the surfaces `mask` meets. The order of the
 * kept hits and the tie rule are in api-spec.md section 5.3. The host must not call back into the library from a
 * callback. Callbacks run under the library's floating-point environment (MXCSR FTZ|DAZ, section 7); a host that
 * calls its own engine from one wraps that call in msm2t_fpenv_host_begin / msm2t_fpenv_host_end. */
typedef struct msm2t_world {
    void* user;
    /* Segment a -> b. Triangles are one-sided: only a segment entering the front face (counter-clockwise seen from
     * the front, normal (b-a)x(c-a)) hits. dist: from a to the contact. A segment starting inside a solid hits only
     * a front face it then enters. */
    int (*rays)(void* user, msm2t_vec3 a, msm2t_vec3 b, uint16_t mask, uint32_t max_hits, msm2t_hit* out,
                uint32_t* count);
    /* Sphere of `radius` swept from a to b. dist: distance the centre moved to first contact. Both sides of triangles
     * collide; a sphere touching at the start and moving away, or starting overlapped, does not hit. */
    int (*sphere_casts)(void* user, msm2t_vec3 a, msm2t_vec3 b, float radius, uint16_t mask, uint32_t max_hits,
                        msm2t_hit* out, uint32_t* count);
    /* Capsule with axis a-b and `radius` moved by `move`. dist: distance moved to first contact. Same contact rules
     * as sphere_casts. */
    int (*capsule_casts)(void* user, msm2t_vec3 a, msm2t_vec3 b, float radius, msm2t_vec3 move, uint16_t mask,
                         uint32_t max_hits, msm2t_hit* out, uint32_t* count);
    /* Convex hull of points[0..point_count) (point_count <= 128) grown by `radius`, moved by `move` (hknp convex
     * shapes: the wall crawl body's 16-vertex cylinder, convex radius 0.015). Same contact rules as capsule_casts. */
    int (*convex_casts)(void* user, const msm2t_vec3* points, uint32_t point_count, float radius, msm2t_vec3 move,
                        uint16_t mask, uint32_t max_hits, msm2t_hit* out, uint32_t* count);
    /* Every primitive closer than `radius` to c, on the surfaces `mask` meets, up to `capacity` (more is
     * MSM2T_E_HOST). dist: distance from c to the primitive's surface (negative inside a sphere, capsule or
     * cylinder primitive); pos the closest point; normal from it toward c. The library keeps the query's hit limit
     * itself (MSM2's hit collector rule). */
    int (*overlap)(void* user, msm2t_vec3 c, float radius, uint16_t mask, uint32_t capacity, msm2t_hit* out,
                   uint32_t* count);
} msm2t_world;

/* Host entities the hero can meet that are not static world: given every frame in msm2t_frame_in. */
#define MSM2T_ENTITY_SWING 0x1u   /* its box is a swing volume (all six faces attachable), as GTA vehicles */
#define MSM2T_ENTITY_SURFACE 0x2u /* a moving surface the hero rides (MSM2 MovingSurface, flags 0xc0) */
#define MSM2T_ENTITY_BOX_HITS 0x4u /* the host's callbacks do not see it: the library tests queries against its box */

typedef struct msm2t_entity {
    uint32_t id;          /* 1..0xFFFFF, stable while the entity exists */
    uint32_t flags;       /* MSM2T_ENTITY_* */
    msm2t_mat4 transform; /* this frame; rows: right, up, back (MSM2 local axes), translation */
    msm2t_vec3 box_min;   /* local box in the transform's frame (metres) */
    msm2t_vec3 box_max;
    msm2t_vec3 velocity;  /* m/s this frame */
} msm2t_entity;

/* ---- Lifecycle (api-spec.md section 3) ----------------------------------------------------------------------- */

#define MSM2T_CFG_KEEP_GROUND 0x1u /* the library keeps the hero in MSM2's Idle/Run on the ground and never hands
                                      back on landing (a host with no locomotion of its own) */

typedef struct msm2t_config {
    uint32_t size;          /* sizeof(msm2t_config) */
    uint32_t api_version;   /* MSM2T_VERSION */
    const char* msm2_dir;   /* the user's MSM2 install: hero rig, clips, suit model, web look, knots, cone, wings */
    const char* hero;       /* "peter" or "miles" */
    const char* suit_model; /* the suit's primary .model path inside the install; NULL: the hero's body model */
    const char* graph_dir;  /* <hero>.tsag, swinganims.tsal, <hero>_clips.tsv (anim/graph_data.py,
                               anim/swing_anim_list.py, the host's bake) */
    const char* tuning_dir; /* the tuning pack (api-spec.md section 3.2) */
    const char* tuning_set; /* the pack's swing set, e.g. "high_swings": <set>.tst and <set>.tsair19 */
    const char* swing_volumes; /* .tsvol (volumes/runtime/tsvol.h), MSM2 space */
    const char* ledge_paths;   /* .tslp (volumes/runtime/tslp.h), MSM2 space */
    const char* perks;      /* skill-tree perks: "save" | "all" | "none", then ",Name" adds and ",-Name" removes */
    uint32_t flags;         /* MSM2T_CFG_* */
    const char* answers_log; /* verification: write the answers log here (api-spec.md section 10); NULL: none */
    msm2t_world world;      /* copied */
} msm2t_config;

/* Loads everything and builds the traversal. Always sets *out (unless out is NULL); on failure the context is in
 * the failed state and msm2t_error says why; destroy it. At most one context exists per process (section 6). */
MSM2T_API msm2t_status msm2t_create(const msm2t_config* config, msm2t_ctx** out);
MSM2T_API void msm2t_destroy(msm2t_ctx* ctx);
/* Rebuilds the traversal as at create, keeping the loaded data (today's Host::restart / Host::recover). Clears the
 * failed state. The context is in host mode afterwards. */
MSM2T_API msm2t_status msm2t_reset(msm2t_ctx* ctx);
/* The last failure: status name, MSM2 state, what failed. Valid until the next call. "" when none. */
MSM2T_API const char* msm2t_error(const msm2t_ctx* ctx);

/* ---- Per frame (api-spec.md section 4) ----------------------------------------------------------------------- */

/* msm2t_frame_in.host flags: what the host's own character is doing. */
#define MSM2T_HOST_READY 0x1u      /* the library may take over this frame: on foot, not in a vehicle, not ragdolled,
                                      not in a cutscene or switch, inside the world the callbacks cover */
#define MSM2T_HOST_GROUNDED 0x2u   /* the host's character stands on ground (host mode) */
#define MSM2T_HOST_TELEPORTED 0x4u /* the host moved its character discontinuously since the last frame */
#define MSM2T_HOST_TAKE_BACK 0x8u  /* end traversal now: vehicle entry, death, left the covered world (active mode) */

/* msm2t_frame_in.request */
typedef enum msm2t_request {
    MSM2T_REQUEST_NONE = 0,     /* the library's own entries: MSM2's ground jump check, an RT press in the air */
    MSM2T_REQUEST_ENTER = 1,    /* enter now in HeroStateFall from the host's character (GTA: forceEnter) */
    MSM2T_REQUEST_PERCH = 2,    /* enter now in HeroStateBeamIdle on the ledge-path perch nearest host_pos */
    MSM2T_REQUEST_GROUND = 3,   /* enter now through TransitionIdle into MSM2's Idle/Run */
    MSM2T_REQUEST_SCRIPTED = 4, /* enter now from msm2t_set_scripted_entry (verification) */
    MSM2T_REQUEST_EXIT = 5,     /* hand back now (as MSM2T_HOST_TAKE_BACK, but asked by the host's script) */
    MSM2T_REQUEST_NO_ENTRY = 6  /* this frame the library makes no entry of its own (a scripted entry is armed) */
} msm2t_request;

typedef struct msm2t_frame_in {
    uint32_t size;      /* sizeof(msm2t_frame_in) */
    float dt;           /* MSM2 game dt (msm2t_clock_step, or a recorded dt in verification) */
    double input_dt;    /* the real frame interval: MSM2's raw frame time 0xc10e700, input clock and hold timers */
    msm2t_pad pad;
    uint32_t host;      /* MSM2T_HOST_* */
    uint32_t request;   /* msm2t_request */
    /* The host's character (read in host mode and at entry; ignored while active: the library's position is
     * authoritative then). */
    msm2t_vec3 host_pos;     /* feet */
    msm2t_vec3 host_vel;     /* m/s */
    msm2t_vec3 host_forward; /* unit, horizontal facing */
    float host_ground;       /* height of the feet above the host's own ground (m); hand-back on landing reads it */
    msm2t_mat4 camera;       /* the camera the host rendered last (entry blends from it) */
    float fov;               /* its FOV, MSM2 units (top of this file) */
    const msm2t_entity* entities; /* entities within 150 m of the hero, this frame */
    uint32_t entity_count;
} msm2t_frame_in;

/* Traversal state, for the host's animation and audio logic (today's msm2host::Move). */
typedef enum msm2t_move {
    MSM2T_MOVE_NONE = 0, /* host mode */
    MSM2T_MOVE_JUMP, MSM2T_MOVE_FALL, MSM2T_MOVE_SWING, MSM2T_MOVE_SWING_RELEASE, MSM2T_MOVE_SWING_JUMP,
    MSM2T_MOVE_ZIP, MSM2T_MOVE_LAUNCH_PULL, MSM2T_MOVE_LAUNCH_AIR, MSM2T_MOVE_GLIDE, MSM2T_MOVE_LEDGE_CREST,
    MSM2T_MOVE_WALL_RUN, MSM2T_MOVE_WALL_CRAWL, MSM2T_MOVE_SWING_KICK, MSM2T_MOVE_SPRINT_MOUNT,
    MSM2T_MOVE_PIVOT_DISMOUNT, MSM2T_MOVE_PERCH, MSM2T_MOVE_SCALED_LEDGE, MSM2T_MOVE_LEDGE_VAULT,
    MSM2T_MOVE_SLINGSHOT, MSM2T_MOVE_VAULT_DISMOUNT, MSM2T_MOVE_DODGE_TO_WALL, MSM2T_MOVE_GROUND
} msm2t_move;

/* msm2t_frame_out.handover */
#define MSM2T_OUT_ENTERED 0x01u           /* the library took the hero this frame */
#define MSM2T_OUT_HANDBACK_GROUNDED 0x02u /* hand back: landed (or in Idle/Run with host ground under the feet) */
#define MSM2T_OUT_HANDBACK_CANCELLED 0x04u /* hand back: the player pressed Back */
#define MSM2T_OUT_HANDBACK_HOST 0x08u     /* hand back: MSM2T_HOST_TAKE_BACK or MSM2T_REQUEST_EXIT */
#define MSM2T_OUT_HANDBACK_STATE 0x10u    /* hand back: the MSM2 code requested a state the library does not run
                                             (today HeroStateSwim, HeroStateWaterSkidLocal: `state` is "swim" or
                                             "water_skid"); the host's own locomotion takes over (GTA swims). The
                                             traversal is rebuilt; the host clears MSM2T_HOST_READY until its
                                             character has left that situation (out of the water). */

/* msm2t_frame_out.flags */
#define MSM2T_OUT_LINE 0x01u      /* the hero hangs on a web line (swing, launch pull); line_anchor is its world end */
#define MSM2T_OUT_FREE_FALL 0x02u /* a jump/fall-family state held by no line, wall or wings */
#define MSM2T_OUT_WINGS 0x04u     /* the web wings are shown (tracker +0x76e bit 2) */
#define MSM2T_OUT_RIGHT_HAND 0x08u /* the swing's web line is in the right hand */
#define MSM2T_OUT_KICK 0x10u      /* the swing kick started this frame */
#define MSM2T_OUT_RUMBLE_MESSAGE 0x20u /* the traversal shaker sent its rumble on/off message (rumble_on valid) */
#define MSM2T_OUT_RUMBLE_SET 0x40u     /* the shaker set its "Swing_Rumble" value (rumble valid) */

/* One layer-0 instance of the hero graph as up to three baked clips of its class grid (hosts that play clips). */
typedef struct msm2t_anim_layer {
    uint32_t class_hash; /* graph class */
    uint32_t variant;    /* baked variant (the clips the instance's tags resolved) */
    uint32_t handle;     /* graph instance; a new handle is a new request */
    const char* dict;    /* the class's baked dictionary name (from <hero>_clips.tsv) */
    const char* clips[3];
    float weights[3];    /* barycentric weights in the class grid, sum 1 */
    float phase;         /* 0..1 */
    float rate;          /* instance clock rate; 0 when the clips follow Swing_Time */
    float blend_in;      /* seconds; 0 = cut */
    float weight;        /* layer entry weight: its blend over the instances before it (1 when not blending) */
} msm2t_anim_layer;

/* Events the MSM2 code raised this frame. */
typedef enum msm2t_event_kind {
    MSM2T_EVENT_GAME = 1, /* Event(id) calls of the ported states: MSM2 audio/effect event ids (Wwise / FX hashes) */
    MSM2T_EVENT_CLIP = 2  /* hero graph clip events delivered this frame: id = event type hash, arg = graph class */
} msm2t_event_kind;

typedef struct msm2t_event {
    uint32_t kind; /* msm2t_event_kind */
    uint32_t id;
    uint32_t arg;
} msm2t_event;

/* The mover's body pushed a host entity (MSM2 0x3523060 -> 0x2a0aad0): the host applies its game's reaction. */
typedef struct msm2t_push {
    uint32_t entity;
    msm2t_vec3 pos;    /* contact */
    msm2t_vec3 normal; /* from the entity toward the hero */
} msm2t_push;

typedef struct msm2t_frame_out {
    uint32_t size;          /* set by the host: sizeof(msm2t_frame_out) */
    uint32_t active;        /* 1 while the library holds the hero after this frame */
    uint32_t handover;      /* MSM2T_OUT_ENTERED, MSM2T_OUT_HANDBACK_* */
    uint32_t flags;         /* MSM2T_OUT_LINE ... */
    uint32_t move;          /* msm2t_move */
    const char* state;      /* MSM2 state class name, e.g. "HeroStateSwing"; "host" in host mode; with
                               MSM2T_OUT_HANDBACK_STATE the requested state ("swim", "water_skid") */
    /* Hero (valid while active and on the hand-back frame). */
    msm2t_vec3 pos;         /* feet, after this frame's move: place the character exactly here */
    msm2t_vec3 vel;         /* m/s, including a ridden surface's carry; give it to the host's physics at hand-back */
    msm2t_vec3 forward;     /* unit, horizontal: the heading */
    msm2t_vec3 up, front;   /* orthonormal body up and facing (crawl, perch, launch pull pose along them) */
    msm2t_mat4 actor;       /* the hero actor matrix, feet origin */
    msm2t_mat4 previous_actor;
    float mover_contact_time; /* MoverStandard +0x6dc: > 0 on ground, < 0 in air */
    float swing_time;       /* Swing_Time = sat(arc angle / 180), monotonic within a swing */
    msm2t_vec3 line_anchor; /* MSM2T_OUT_LINE */
    /* Camera (valid while active and on the hand-back frame). */
    msm2t_mat4 camera;        /* shown camera: rows left, up, forward, eye; includes roll/pitch effects and shakes */
    msm2t_mat4 camera_follow; /* the follow camera before the effects and shakes */
    float fov;                /* MSM2 units */
    /* Hand-back: seconds the host blends its own locomotion animation in over the held last pose. */
    float handback_blend;
    /* Rumble (traversal shaker 0xf812e0): MSM2's mapping of Swing_Rumble to motor speeds is not ported. */
    uint32_t rumble_on;
    float rumble;
    /* Animation for clip-playing hosts; the MSM2-rig pose is msm2t_pose. Valid until the next msm2t_step. */
    const msm2t_anim_layer* layers;
    uint32_t layer_count;
    const msm2t_event* events;
    uint32_t event_count;
    const msm2t_push* pushes;
    uint32_t push_count;
} msm2t_frame_out;

/* One frame: the library's entry checks in host mode, or the traversal step while active (state machine, mover over
 * the world callbacks, camera, graph). Then the host poses its character and calls msm2t_webs. */
MSM2T_API msm2t_status msm2t_step(msm2t_ctx* ctx, const msm2t_frame_in* in, msm2t_frame_out* out);

/* ---- Web lines (api-spec.md section 4.5) --------------------------------------------------------------------- */

/* The hand locators where the host drew the hands this frame (MSM2 locators webStart, gunAttach, webAttach; on a
 * host skeleton: offsets in the hand bones, host-guide.md section 5). [0] left, [1] right. */
typedef struct msm2t_hands {
    msm2t_vec3 web_start[2];  /* the line's near end */
    msm2t_vec3 gun_attach[2]; /* aim and the hand curve's end */
    msm2t_vec3 web_attach[2]; /* the hand curve's start */
} msm2t_hands;

#define MSM2T_ROPE_LINEAR 0x1u   /* draw the points as a polyline (rope +0x840), else Catmull-Rom through them */
#define MSM2T_ROPE_RELEASED 0x2u /* released: dissolving */

typedef struct msm2t_rope {
    uint32_t id;            /* rope index | generation << 16 */
    uint32_t flags;         /* MSM2T_ROPE_* */
    const msm2t_vec3* points; /* world, near end first */
    uint32_t point_count;
    float radius;           /* tube radius (+0x864) */
    float u_tiling;         /* texture u per metre (+0x870) */
    float dissolve;         /* 0..1, release dissolve */
} msm2t_rope;

/* Runs MSM2's rope manager update with the hands (every frame, active or not: lines left dying after a hand-back
 * keep updating until gone) and returns the live ropes. Valid until the next msm2t_step. */
MSM2T_API msm2t_status msm2t_webs(msm2t_ctx* ctx, const msm2t_hands* hands, const msm2t_rope** ropes,
                                  uint32_t* rope_count);

typedef struct msm2t_view {
    msm2t_mat4 camera; /* rows left, up, forward, eye */
    float fov;         /* MSM2 units */
    float aspect;      /* width / height of the host's view */
} msm2t_view;

typedef struct msm2t_web_tri {
    msm2t_vec3 a, b, c; /* world; counter-clockwise seen from outside the mesh */
    float dissolve;     /* 0..1 */
    uint32_t rope;      /* index into the msm2t_webs list */
    uint32_t part;      /* 0 tube, 1 end cone, 2 knot */
} msm2t_web_tri;

/* MSM2's web line geometry for this frame's ropes (render update 0xaaca50: tube, knots inside the view, end cone),
 * with the hero's web look from the install. For hosts that draw triangles; a host with its own rope renderer uses
 * the msm2t_webs polylines instead. Valid until the next msm2t_step. */
MSM2T_API msm2t_status msm2t_web_mesh(msm2t_ctx* ctx, const msm2t_view* view, const msm2t_web_tri** tris,
                                      uint32_t* tri_count);

/* ---- Hero rig, pose, wings (api-spec.md sections 4.4, 4.6) --------------------------------------------------- */

typedef struct msm2t_joint {
    uint32_t hash;   /* MSM2 joint name hash */
    int32_t parent;  /* index, -1 for the root */
    const char* name;
    msm2t_mat4 bind; /* entity-space bind matrix */
} msm2t_joint;

/* The hero model's rig (helpers included), fixed for the context's life. */
MSM2T_API msm2t_status msm2t_rig(msm2t_ctx* ctx, const msm2t_joint** joints, uint32_t* joint_count);
/* The hero graph's evaluated pose after IK, entity space (MSM2 axes, feet origin), indexed as msm2t_rig; current and
 * previous frame. joint_count 0 before the first pose. Valid until the next msm2t_step. */
MSM2T_API msm2t_status msm2t_pose(msm2t_ctx* ctx, const msm2t_mat4** current, const msm2t_mat4** previous,
                                  uint32_t* joint_count);

typedef struct msm2t_skin {
    uint16_t joint[4]; /* indices into msm2t_rig */
    float weight[4];
} msm2t_skin;

typedef struct msm2t_wings_mesh {
    const msm2t_vec3* positions; /* bind pose, entity space */
    const msm2t_skin* skin;
    uint32_t vertex_count;
    const uint16_t* indices;     /* triangles */
    uint32_t index_count;
    const uint8_t* rgba;         /* per triangle: the look's flat colour and alpha (strands, cells) */
} msm2t_wings_mesh;

/* The web wings mesh of the hero's suit (hero_spiderman_webwings, its WingsuitLook), skinned to msm2t_rig. Drawn
 * while MSM2T_OUT_WINGS is set. */
MSM2T_API msm2t_status msm2t_wings(msm2t_ctx* ctx, msm2t_wings_mesh* mesh);

/* ---- Floating-point environment (api-spec.md section 7) ------------------------------------------------------ */

/* Inside a world callback: restore the host's MXCSR captured when the current API call started, for a call into the
 * host's own engine; msm2t_fpenv_host_end puts the library's back. */
MSM2T_API uint32_t msm2t_fpenv_host_begin(void);
MSM2T_API void msm2t_fpenv_host_end(uint32_t saved);

/* ---- Verification (api-spec.md section 10) ------------------------------------------------------------------- */

typedef struct msm2t_graph_var {
    uint32_t hash, type, bits; /* type 0 integer, 1 float (bits are the float's) */
} msm2t_graph_var;

typedef struct msm2t_scripted_entry {
    uint32_t size;            /* sizeof(msm2t_scripted_entry) */
    msm2t_vec3 pos, vel, forward; /* the recorded hero at the entry (feet) */
    msm2t_mat4 camera;
    const uint8_t* jump;      /* HeroStateJump request (FallData, 0xb0 bytes), or NULL */
    const uint8_t* swing;     /* SwingEnterData (0x84 bytes, world attach), or NULL */
    const uint8_t* wall_run;  /* TransitionWallRun inputs and hit as recorded (api-spec.md 10.2), or NULL */
    uint32_t wall_run_size;
    /* The recorded graph before the entry: layer-0 class and time, typed variables and tags. */
    uint32_t graph_class;
    float graph_time;
    const msm2t_graph_var* graph_vars;
    uint32_t graph_var_count;
    const uint32_t* graph_tags; /* key, value pairs */
    uint32_t graph_tag_count;   /* pairs */
    const uint8_t* swing_tracker; /* tracker image 0x780 bytes (numeric ranges restored only), or NULL */
    const uint8_t* swing_camera;  /* SwingCam image 0x308 bytes, or NULL */
    float follower_yaw_speed, follower_pitch_speed; /* FollowModifierFollower +0x11c / +0x120 */
    uint32_t has_follower_turn;
    float perch_camera_idle;  /* MSM2T_REQUEST_PERCH: seconds from the Follower's last input to the entry */
} msm2t_scripted_entry;

/* Arms the next MSM2T_REQUEST_SCRIPTED (or MSM2T_REQUEST_PERCH camera idle). The data is copied. */
MSM2T_API msm2t_status msm2t_set_scripted_entry(msm2t_ctx* ctx, const msm2t_scripted_entry* entry);
/* MSM2's InitAnim xorshift128 states, one per InitAnim call in order (32 hex digits each, comma-separated), so a
 * replay picks MSM2's swing animations. Kept across msm2t_reset. */
MSM2T_API msm2t_status msm2t_set_initanim_rng(msm2t_ctx* ctx, const char* states);

#ifdef __cplusplus
}
#endif

#endif /* MSM2TRAV_H */
