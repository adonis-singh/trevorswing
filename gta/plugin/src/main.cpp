// TrevorSwing ScriptHookV plugin: control channel, per-frame state log, kinematic/physical ped driving,
// shape-test raycasts. Protocol: see gta/README.md.
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cassert>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <functional>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "hangwatch.h"
#include "msm2host/anim_gta.h"
#include "msm2host/answers.h"
#include "msm2host/attach_world.h"
#include "msm2host/coords.h"
#include "msm2host/handback.h"
#include "msm2host/host.h"
#include "msm2host/wam.h"
#include "msm2host/input.h"
#include "msm2host/mxcsr.h"
#include "msm2host/padscript.h"
#include "msm2host/perks.h"
#include "msm2host/selftest.h"
#include "msm2host/settings.h"
#include "msm2host/webshooter.h"
#include "msm2host/webwhip.h"
#include "native_table.h"
#include "natives.h"

namespace {

// ---------------------------------------------------------------- math

struct V3 {
    float x, y, z;
};
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float len(V3 a) { return std::sqrt(dot(a, a)); }
V3 v3(const Vector3& a) { return {a.x, a.y, a.z}; }
constexpr float kDeg = 3.14159265358979f / 180.0f;

V3 dirFromRot(V3 rotDeg) {
    float p = rotDeg.x * kDeg, yaw = rotDeg.z * kDeg;
    return {-std::sin(yaw) * std::cos(p), std::cos(yaw) * std::cos(p), std::sin(p)};
}

std::string fmt(const char* f, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, f);
    vsnprintf(buf, sizeof buf, f, ap);
    va_end(ap);
    return buf;
}
std::string fmtv(V3 a) { return fmt("%.4f,%.4f,%.4f", a.x, a.y, a.z); }

// ---------------------------------------------------------------- control channel

std::string g_dir;       // Windows path of the control directory (harness) or logs directory (release)
bool g_hasCtl = false;   // true only when TREVORSWING_CTL is set (dev/harness mode)
FILE* g_out = nullptr;   // harness out.txt, or release logs\TrevorSwing.log
long g_inOffset = 0;
// `log <name>`: <name>.csv one row per frame; <name>_bones.csv Trevor's skeleton per frame, world position and world
// rotation (GET_ENTITY_BONE_ROTATION) by bone index; <name>_world.csv the peds within kWorldRadius and the vehicles within kWorldRadiusVehicles;
// <name>_webs.csv one row per web line the host drew this frame (WebDrawer::lines).
FILE* g_csv = nullptr;
FILE* g_bones = nullptr;
FILE* g_world = nullptr;
FILE* g_webs = nullptr;
FILE* g_pedBones = nullptr;  // <name>_pedbones.csv: the bone tags of kPedBones for the ped the bot host drives (the first of enemyRow), world x y z
int g_boneCount = 0;
// SKEL_Pelvis, SKEL_Spine3 (the chest), SKEL_Head, and the right and left upper arm, forearm and hand: GTA's bone tags. The hero's same bones follow the ped's in each row (h_*).
// then (appended, the first nine keep their columns) SKEL_Neck_1, the clavicles, SKEL_Spine0, the thighs, calves, feet and toes of the right and left leg.
constexpr int kPedBones[] = {11816, 24818, 31086, 40269, 28252, 57005, 45509, 61163, 18905, 39317, 10706, 64729, 23553, 51826, 36864, 52301, 20781, 58271, 63931, 14201, 2108};
constexpr const char* kPedBoneNames[] = {"pelvis", "chest", "head", "r_upper", "r_fore", "r_hand", "l_upper", "l_fore", "l_hand",
                                         "neck", "r_clav", "l_clav", "spine0", "r_thigh", "r_calf", "r_foot", "r_toe", "l_thigh", "l_calf", "l_foot", "l_toe"};
constexpr float kWorldRadius = 80.0f, kWorldRadiusVehicles = 250.0f;  // vehicles farther out too: a helicopter pulled from 170 m (grabcam_report.py)

void flushLog() {
    for (FILE* f : {g_csv, g_bones, g_world, g_webs, g_pedBones})
        if (f) fflush(f);
}

void closeLog() {
    for (FILE* f : {g_csv, g_bones, g_world, g_webs, g_pedBones})
        if (f) fclose(f);
    g_csv = g_bones = g_world = g_webs = g_pedBones = nullptr;
    msm2host::answers::close();
}

void reply(long id, const char* status, const std::string& payload) {
    if (!g_out) return;
    if (!g_hasCtl) {
        // Release log: record startup, errors, fatals and notices; skip high-rate harness events.
        if (std::strcmp(status, "evt") == 0 &&
            !(payload.starts_with("started ") || payload.starts_with("init_error ") ||
              payload.starts_with("fatal") || payload.starts_with("fault") || payload.starts_with("notice ")))
            return;
    }
    fprintf(g_out, "%ld %s %s\n", id, status, payload.c_str());
    fflush(g_out);
}

struct Task {
    long id;
    std::function<bool()> poll;  // returns true when finished (and has replied)
};
std::vector<Task> g_tasks;

// swing_enter_jump: the start the next padscript enters on the frame that reads `row` (-1: none).
struct ArmedJump {
    int row = -1;
    msm2host::JumpSeed seed;
} g_armedJump;

// swing_enter_perch: the row of the next padscript on which the traversal starts perched (-1: none) and its
// Seed::perchCameraIdle.
int g_armedPerch = -1;
int g_armedGround = -1;  // swing_enter_ground's row
float g_armedPerchCameraIdle;

// swing_enter_swing: the swing the next padscript starts in on the frame that reads `row` (-1: none).
struct ArmedSwing {
    int row = -1;
    msm2host::SwingSeed seed;
} g_armedSwing;

struct ArmedWallRun {
    int row = -1;
    msm2host::WallRunSeed seed;
} g_armedWallRun;

// padscript_camera: the gameplay camera yaw and pitch (GET_GAMEPLAY_CAM_ROT z, x) the next padscript sets on the
// frame that reads `row` (-1: none); the pitch is held from then until the traversal takes over (GTA pitches its
// camera as the ped starts walking: -13 instead of -10 at the hand-over in sbs-20261002-104440).
struct ArmedCamera {
    int row = -1;
    float yaw = 0.0f;
    float pitch = 0.0f;
    float restPitch = 0.0f;
    bool holdPitch = false;
} g_armedCamera;

Hash g_trevor, g_michael, g_franklin;
Cam g_cam = 0;
bool g_hud = true;
// Live play (gta/harness/play.sh sets TREVORSWING_PLAY=1; the `play` command): an exception out of the tick hands the
// ped back to GTA and is shown on screen instead of ending the game, so the player keeps playing and can say what
// happened. Harness sessions keep the hard fatal.
bool g_play = false;
std::string g_faultKind;           // ctl `inject`: the failure the next tick makes
volatile int* volatile g_nullPtr = nullptr;
bool g_failRecover = false;        // ctl `inject recover`: the next recovery fails too
std::vector<long long> g_fatalTimes;  // wall clock of the recent fatals (core_tick)
float g_recoverPause = 3.0f;       // seconds the host's entries stay off after the fatal being handled
std::string g_notice;    // shown top-left while g_noticeLeft > 0
float g_noticeLeft = 0;  // seconds

void showNotice(std::string text) {
    std::replace(text.begin(), text.end(), '~', '-');  // GTA text tokens
    g_notice = text.substr(0, 495);
    g_noticeLeft = 12.0f;
}

void noticeTick() {
    if (g_noticeLeft <= 0) return;
    g_noticeLeft -= MISC::GET_FRAME_TIME();
    HUD::SET_TEXT_FONT(0);
    HUD::SET_TEXT_SCALE(0.0f, 0.38f);
    HUD::SET_TEXT_COLOUR(255, 255, 255, 255);
    HUD::SET_TEXT_OUTLINE();
    HUD::SET_TEXT_WRAP(0.02f, 0.75f);
    // CELL_EMAIL_BCON takes several string components of at most 99 characters.
    HUD::BEGIN_TEXT_COMMAND_DISPLAY_TEXT("CELL_EMAIL_BCON");
    for (size_t i = 0; i < g_notice.size(); i += 99) HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(g_notice.substr(i, 99).c_str());
    HUD::END_TEXT_COMMAND_DISPLAY_TEXT(0.02f, 0.03f, 0);
}
bool g_freeze = false;  // freeze: static world for oracle shots

void clearAmbient(V3 at) {
    MISC::CLEAR_AREA_OF_PEDS(at.x, at.y, at.z, 3000.0f, 0);
    MISC::CLEAR_AREA_OF_VEHICLES(at.x, at.y, at.z, 3000.0f, false, false, false, false, false, false, 0);
}

void freezeTick() {
    if (!g_freeze) return;
    PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(0);
    PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(0, 0);
    VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0);
    VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0);
    VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(0);
}
bool g_reload = false;
msm2host::Host g_host;

// The settings menu (docs/menu.md): L3 + R3 together on the pad, or F8, opens and closes it; the D-pad moves and
// changes, A changes, B closes. Play builds keep the settings in TrevorSwing.ini beside GTA's exe and TrevorSwing.asi;
// harness sessions run on the defaults (their scripts set what they test).
msm2host::Settings g_settings;
std::string g_iniPath;
struct Menu {
    bool open = false;
    int row = 0;
    uint32_t prev = 0;  // pad buttons last frame
    bool keyPrev = false;  // F8 last frame
    bool settle = false;   // closed, and a button of the closing press is still down: the pad stays the menu's until all are up
} g_menu;
constexpr int kMenuRows = 7;

void applySettings() {
    g_host.setControl(g_settings.control);
    g_host.wingsMesh = g_settings.wingsMesh;
    g_host.rumble = g_settings.rumble;
    g_host.audioVolume(g_settings.audioVolume / 100.0f);
    msm2host::SelectPerks(msm2host::PerkSet::parse(g_settings.allPerks ? "all" : "save,WingsuitDrag"));
}

void menuText(const std::string& text, float x, float y, float scale, int r, int g, int b) {
    HUD::SET_TEXT_FONT(0);
    HUD::SET_TEXT_SCALE(0.0f, scale);
    HUD::SET_TEXT_COLOUR(r, g, b, 255);
    HUD::SET_TEXT_DROPSHADOW(1, 0, 0, 0, 255);
    HUD::BEGIN_TEXT_COMMAND_DISPLAY_TEXT("STRING");
    HUD::ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME(text.c_str());
    HUD::END_TEXT_COMMAND_DISPLAY_TEXT(x, y, 0);
}

// One step of row `row`'s value (dir -1 / +1).
void menuChange(int row, int dir) {
    using msm2host::ControlMode;
    if (row == 0) {
        const int m = (static_cast<int>(g_settings.control) + dir + 3) % 3;
        g_settings.control = static_cast<ControlMode>(m);
    } else if (row == 1) {
        g_settings.allPerks = !g_settings.allPerks;
    } else if (row == 2) {
        g_settings.wingsMesh = !g_settings.wingsMesh;
    } else if (row == 3) {
        g_settings.audioVolume = std::min(std::max(g_settings.audioVolume + 10 * dir, 0), 100);
    } else if (row == 4) {
        g_settings.rumble = !g_settings.rumble;
    } else if (row == 5) {
        g_settings.notices = !g_settings.notices;
    }
    applySettings();
    if (g_play) g_settings.save(g_iniPath);
}

void menuTick() {
    using msm2host::Pad;
    const Pad pad = msm2host::readPad();
    const uint32_t pressed = pad.buttons & ~g_menu.prev;
    g_menu.prev = pad.buttons;
    const bool key = (GetAsyncKeyState(VK_F8) & 0x8000) != 0;
    const bool keyPressed = key && !g_menu.keyPrev;
    g_menu.keyPrev = key;
    const bool combo = (pad.buttons & (Pad::LS | Pad::RS)) == (Pad::LS | Pad::RS) && (pressed & (Pad::LS | Pad::RS));
    const bool wasOpen = g_menu.open;
    if (combo || keyPressed) g_menu.open = !g_menu.open;
    // The press that closes the menu (B, A on Close, the combo) is not the game's: the user, 2026-10-13, "b to close the menu just has him dodge".
    if (wasOpen && !g_menu.open) g_menu.settle = true;
    if (g_menu.settle && pad.buttons == 0) g_menu.settle = false;
    g_host.menuOpen = g_menu.open || g_menu.settle;
    // GTA's own use of the pad stops while the menu has it (the D-pad is GTA's phone, wheel and radio).
    if (g_host.menuOpen) PAD::DISABLE_ALL_CONTROL_ACTIONS(0);
    if (!g_menu.open) return;
    if (pressed & Pad::Up) g_menu.row = (g_menu.row + kMenuRows - 1) % kMenuRows;
    if (pressed & Pad::Down) g_menu.row = (g_menu.row + 1) % kMenuRows;
    if (pressed & (Pad::Left | Pad::Right | Pad::A)) {
        if (g_menu.row == kMenuRows - 1) {
            if (pressed & Pad::A) g_menu.open = false;
        } else {
            menuChange(g_menu.row, (pressed & Pad::Left) ? -1 : 1);
        }
    }
    if (pressed & Pad::B) g_menu.open = false;
    if (!g_menu.open) g_menu.settle = true;

    static const char* kControl[] = {"MSM2 on foot with fists", "MSM2 for traversal only", "Off (GTA only)"};
    const std::string rows[kMenuRows] = {
        std::string("Control: ") + kControl[static_cast<int>(g_settings.control)],
        std::string("Traversal perks: ") + (g_settings.allPerks ? "all" : "recorded save"),
        std::string("Web wings mesh: ") + (g_settings.wingsMesh ? "on" : "off"),
        "MSM2 audio volume: " + std::to_string(g_settings.audioVolume) + " %",
        std::string("Controller rumble: ") + (g_settings.rumble ? "MSM2" : "off"),
        std::string("Error messages: ") + (g_settings.notices ? "on" : "off"),
        "Close",
    };
    const float x = 0.03f, w = 0.30f, top = 0.18f, h = 0.035f;
    GRAPHICS::DRAW_RECT(x + w / 2, top - h / 2, w, h, 20, 20, 20, 230, false);
    menuText("TrevorSwing settings", x + 0.006f, top - h + 0.004f, 0.42f, 255, 255, 255);
    for (int i = 0; i < kMenuRows; ++i) {
        const float y = top + h * i;
        const bool sel = i == g_menu.row;
        GRAPHICS::DRAW_RECT(x + w / 2, y + h / 2, w, h, sel ? 230 : 0, sel ? 230 : 0, sel ? 230 : 0, sel ? 230 : 170,
                            false);
        menuText(rows[i], x + 0.006f, y + 0.004f, 0.36f, sel ? 0 : 255, sel ? 0 : 255, sel ? 0 : 255);
    }
    menuText("D-pad: move / change   A: change   B: close", x + 0.006f, top + h * kMenuRows + 0.004f, 0.30f, 200, 200,
             200);
}


// cam_orbit: GTA's third-person orbit distance, held every frame until the traversal takes over (< 0: GTA's own);
// the traversal's camera starts from GTA's, at 4.6-4.7 m from Trevor standing still (sbs-20261002-202927)
float g_camOrbit = -1.0f;

void camOrbitTick() {
    if (g_camOrbit >= 0.0f && g_host.active()) g_camOrbit = -1.0f;
    if (g_camOrbit >= 0.0f) CAMERA::SET_THIRD_PERSON_CAM_ORBIT_DISTANCE_LIMITS_THIS_UPDATE(g_camOrbit, g_camOrbit);
}

Ped player() { return PLAYER::PLAYER_PED_ID(); }

void setRagdoll(bool on) {
    Ped p = player();
    PED::SET_PED_CAN_RAGDOLL(p, on);
    PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(p, on);
    PED::SET_PED_RAGDOLL_ON_COLLISION(p, false);
}

// QueryPerformanceCounter in microseconds: Wine's counter is the host CLOCK_MONOTONIC(_RAW), so harness
// scripts align frames with Linux-side recordings (audio) through ping replies.
long long qpcMicros() {
    LARGE_INTEGER c, f;
    QueryPerformanceCounter(&c);
    QueryPerformanceFrequency(&f);
    return static_cast<long long>(c.QuadPart / (f.QuadPart / 1000000));
}

// One event per collision square swapped in (GtaWorld::stream): its box, its build time and the script thread's time in
// the swap.
int g_swapsLogged = 0;
void squareTick() {
    const msm2host::GtaWorld::StreamLog sq = g_host.world().streamLog();
    if (sq.swaps == g_swapsLogged) return;
    g_swapsLogged = sq.swaps;
    reply(0, "evt", fmt("square frame=%d box=%.0f,%.0f,%.0f,%.0f build_ms=%.0f swap_us=%lld qpc_us=%lld", MISC::GET_FRAME_COUNT(),
                        sq.square[0], sq.square[1], sq.square[2], sq.square[3], sq.buildMs, sq.streamUs, qpcMicros()));
}

// One event per melee hit the hosted hero sent a ped (GtaWorld::hitPed): the packet's values.
void hitTick() {
    for (const msm2host::PedHit& h : g_host.world().takeHits())
        reply(0, "evt", fmt("melee_hit frame=%d ped=%d amount=%.2f knockback=%d knockback_amount=%.2f", MISC::GET_FRAME_COUNT(),
                            h.entity, h.amount, h.knockback, h.knockbackAmount));
    // One event per GTA hit on the hosted hero (HeroHits): GTA's side, the packet MSM2 got, the state it found and the
    // state after this frame's step.
    for (const msm2host::Host::HitLog& h : g_host.takeHeroHits())
        reply(0, "evt", fmt("hero_hit frame=%d kind=%s damage=%d attacker=%d closing=%.2f center=%d type=%d category=%d "
                            "knockback=%d knockback_amount=%.1f state_before=%s state_after=%s %s",
                            MISC::GET_FRAME_COUNT(), msm2host::kindName(h.gta.kind), h.gta.amount, h.gta.attacker,
                            h.gta.closing, h.gta.center, h.msm2.type, h.msm2.category, h.msm2.knockback,
                            h.msm2.knockbackAmount, h.stateBefore,
                            g_host.active() && g_host.last().out.state ? g_host.last().out.state : "gta",
                            g_host.hitNote().c_str()));
}

void logTick() {
    if (!g_csv) return;
    Ped p = player();
    V3 pos = v3(ENTITY::GET_ENTITY_COORDS(p, true));
    V3 vel = v3(ENTITY::GET_ENTITY_VELOCITY(p));
    V3 rot = v3(ENTITY::GET_ENTITY_ROTATION(p, 2));
    const msm2host::Frame& hf = g_host.last();
    const msm2host::GVec drift = g_host.active() ? hf.drift : msm2host::GVec{};
    const bool line = g_host.active() && hf.out.line;
    const msm2host::GVec anchor = line ? msm2host::toGta(hf.out.lineAnchor) : msm2host::GVec{};
    const msm2host::AnimDriver& an = g_host.anim();
    const msm2host::PerchLock pl = g_host.perchLock();
    const char* clip = an.clip() ? an.clip() : "-";
    bool playing = an.clip() && ENTITY::IS_ENTITY_PLAYING_ANIM(p, an.dict(), an.clip(), 3);
    std::string blend = "-";
    char weights[48] = "-";
    if (const std::string* bc = an.blendClips()) {
        blend = bc[0] + "|" + bc[1] + "|" + bc[2];
        const float* w = an.blendWeights();
        snprintf(weights, sizeof weights, "%.3f|%.3f|%.3f", w[0], w[1], w[2]);
    }
    // The host's follow camera for this row's ped (GET_FINAL_RENDERED_CAM_* is the last rendered frame's, with shakes)
    // and the host's step (MSM2's frame clock, not GET_FRAME_TIME).
    char hostRow[112] = ",,,,,";
    if (g_host.active()) {
        const msm2host::GVec hp = msm2host::toGta(msm2host::row(hf.out.cameraFollow, 3));
        const msm2host::GVec hr = msm2host::camRotation(msm2host::toGta(msm2host::row(hf.out.cameraFollow, 2)),
                                                        msm2host::toGta(msm2host::row(hf.out.cameraFollow, 1)));
        snprintf(hostRow, sizeof hostRow, "%.4f,%.4f,%.4f,%.3f,%.3f,%.6f", hp.x, hp.y, hp.z, hr.x, hr.z, hf.dt);
    }
    // Output::camera is the actual SET_CAM_* command after native CameraBlend/effects; raw hcam_* stays separate.
    char cameraRow[192] = ",,,,,,";
    if (hf.cameraWritten) {
        const msm2host::GtaCamera shown = msm2host::gtaCamera(hf.out.camera, hf.out.cameraFov);
        snprintf(cameraRow, sizeof cameraRow, "%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%.3f", shown.position.x, shown.position.y, shown.position.z,
                 shown.rotation.x, shown.rotation.y, shown.rotation.z, shown.fov);
    }
    V3 cam = v3(CAMERA::GET_FINAL_RENDERED_CAM_COORD());
    V3 camRot = v3(CAMERA::GET_FINAL_RENDERED_CAM_ROT(2));
    Hash weatherFrom = 0, weatherTo = 0;
    float weatherMix = 0;
    MISC::GET_CURR_WEATHER_STATE(&weatherFrom, &weatherTo, &weatherMix);
    const msm2::animgraph::Graph& graph = g_host.heroGraph();
    const msm2::animgraph::Instance* layer0 = graph.Current(0);
    V3 hitNormal = v3(ENTITY::GET_COLLISION_NORMAL_OF_LAST_HIT_FOR_ENTITY(p));
    const msm2host::GtaWorld::StreamLog sq = g_host.world().streamLog();
    // The weapon in hand (GET_SELECTED_PED_WEAPON is the one picked), its object, GTA's holster / draw task, the wheel
    // shown (HUD_WEAPON_WHEEL) and its highlighted slot.
    Hash current = 0;
    WEAPON::GET_CURRENT_PED_WEAPON(p, &current, true);
    int frame = MISC::GET_FRAME_COUNT();
    fprintf(g_csv, "%d,%d,%.6f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,%.3f,%s,%.3f,%.3f,%.3f,%u,%d,"
                   "%.4f,%s,%d,%.4f,%d,%d,%d,%d,%d,%lld,%s,%d,%s,%s,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,0x%08X,"
                   "0x%08X,%.4f,%.4f,%.4f,%.4f,%d,%.4f,%.4f,%.4f,%.3f,%d,%d,%d,%u,0x%08X,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%s,%d,0x%08X,%d,0x%08X,%.3f,%.3f,%.3f,%.6f,%.6f,%.6f,%d,%s,%.3f,%d,%d,%lld,%d,%d,%d,%d,0x%08X,%d,%d,%s,%d,%d,%u,%u,%d,%u,%d,0x%08X,%u,%d,%d,%u,0x%08X,%u,0x%08X,%d,%d,%d,0x%08X,%.4f,%.4f,%s,%.3f,%.3f,%s,%d,%s,%s,%s\n",
            frame, MISC::GET_GAME_TIMER(), MISC::GET_FRAME_TIME(), pos.x, pos.y, pos.z, vel.x,
            vel.y, vel.z, ENTITY::GET_ENTITY_HEADING(p), rot.x, rot.y, rot.z, ENTITY::IS_ENTITY_IN_AIR(p),
            PED::IS_PED_RAGDOLL(p), PED::CAN_PED_RAGDOLL(p), ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(p),
            g_host.active() ? hf.out.state : "gta", hf.pad.rt, hf.pad.lx, hf.pad.ly,
            hf.pad.buttons, line, hf.out.anim.swingTime, clip, playing,
            playing ? ENTITY::GET_ENTITY_ANIM_CURRENT_TIME(p, an.dict(), an.clip()) : -1.0f,
            AUDIO::IS_ANY_SPEECH_PLAYING(p), AUDIO::IS_AMBIENT_SPEECH_PLAYING(p), PED::IS_PED_FALLING(p),
            PED::GET_PED_PARACHUTE_STATE(p), PED::IS_PED_ON_FOOT(p), qpcMicros(), g_host.voice().last().c_str(),
            msm2host::painPlaying(p), blend.c_str(), weights, cam.x, cam.y, cam.z, camRot.x, camRot.y, camRot.z,
            CAMERA::GET_FINAL_RENDERED_CAM_FOV(), CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES(),
            CLOCK::GET_CLOCK_SECONDS(), weatherFrom, weatherTo, weatherMix, drift.x, drift.y, drift.z,
            g_host.active() && hf.out.freeFall, anchor.x, anchor.y, anchor.z, hf.pad.lt, pl.lock,
            pl.lockReady, pl.found, pl.count, layer0 ? layer0->cls->hash() : 0u,
            graph.Var(msm2::anim::kVarSwingAngle), graph.Var(msm2::anim::kVarLean), graph.Var(msm2::anim::kVarTwist),
            graph.Var(msm2::anim::kVarFlop), graph.Var(msm2::anim::kVarSwingTime),
            graph.Var(msm2::anim::kVarDirectionPitch), hostRow,
            INTERIOR::GET_INTERIOR_FROM_ENTITY(p), INTERIOR::GET_ROOM_KEY_FROM_ENTITY(p),
            ENTITY::HAS_ENTITY_COLLIDED_WITH_ANYTHING(p), ENTITY::GET_LAST_MATERIAL_HIT_BY_ENTITY(p), hitNormal.x,
            hitNormal.y, hitNormal.z, hf.dt, hf.pad.rx, hf.pad.ry, hf.cameraWritten, cameraRow, an.releaseSecs(), sq.building, sq.freeing,
            sq.streamUs, sq.swaps, g_host.active() && hf.out.wings, PED::GET_PED_DRAWABLE_VARIATION(p, msm2host::WingsModel::kComponent),
            ENTITY::GET_ENTITY_HEALTH(p), WEAPON::GET_SELECTED_PED_WEAPON(p),
            PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(p), g_host.active() && hf.out.settled, g_host.lastExit().c_str(),
            PLAYER::IS_PLAYER_FREE_AIMING(PLAYER::PLAYER_ID()), PLAYER::IS_PLAYER_CONTROL_ON(PLAYER::PLAYER_ID()),
            unsigned(hf.out.transitionFlags801), unsigned(hf.out.transitionFlags802), int(hf.out.combatState),
            hf.out.meleeMove, hf.out.meleeTargets, hf.out.meleeState, hf.out.pickCalls, hf.out.pickType, hf.out.pickKind,
            hf.out.pickHalo, hf.out.pickHandle, hf.out.wamPeds, current, WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(p, true),
            PED::IS_PED_SWITCHING_WEAPON(p), HUD::IS_HUD_COMPONENT_ACTIVE(19), HUD::HUD_GET_WEAPON_WHEEL_CURRENTLY_HIGHLIGHTED(),
            an.taskBlend(), layer0 ? layer0->blendSecs : -1.0f, hf.audioPosts.c_str(), hf.rumbleLeft, hf.rumbleRight,
            g_host.enemyRow().c_str(), g_host.active() ? hf.out.combatCamera : 0, (msm2host::fireAnimStatus(graph) + "|" + an.overlayWeights()).c_str(),
            g_host.enemyYawRow().c_str(), g_host.finisherCameraRow().c_str());

    int bones = ENTITY::GET_ENTITY_BONE_COUNT(p);
    if (bones != g_boneCount) throw std::runtime_error(fmt("ped has %d bones, the log has %d", bones, g_boneCount));
    fprintf(g_bones, "%d", frame);
    for (int i = 0; i < bones; ++i) {
        V3 bp = v3(ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(p, i));
        V3 br = v3(ENTITY::GET_ENTITY_BONE_ROTATION(p, i));
        fprintf(g_bones, ",%.4f,%.4f,%.4f,%.3f,%.3f,%.3f", bp.x, bp.y, bp.z, br.x, br.y, br.z);
    }
    fprintf(g_bones, "\n");

    if (g_pedBones) {
        // The first ped of the bot host's row ("<ped>:<phase>:..."): its chest and arm bones, to see the pose the host puts on it.
        const std::string row = g_host.enemyRow();
        if (const int bot = row[0] == '-' ? 0 : std::atoi(row.c_str()); bot > 0) {
            fprintf(g_pedBones, "%d,%d", frame, bot);
            for (int tag : kPedBones) {
                const V3 bp = v3(PED::GET_PED_BONE_COORDS(bot, tag, 0.0f, 0.0f, 0.0f));
                fprintf(g_pedBones, ",%.4f,%.4f,%.4f", bp.x, bp.y, bp.z);
            }
            for (int tag : kPedBones) {  // and the hero's own, for the body-to-body clearance of the air throw (grab_check.py bodies)
                const V3 bp = v3(PED::GET_PED_BONE_COORDS(p, tag, 0.0f, 0.0f, 0.0f));
                fprintf(g_pedBones, ",%.4f,%.4f,%.4f", bp.x, bp.y, bp.z);
            }
            fprintf(g_pedBones, "\n");
        }
    }

    if (g_host.websDrawn())
        for (const msm2host::WebLineBuilt& w : g_host.webs().lines())
            fprintf(g_webs, "%d,%u,%d,%d,0x%02X,%u,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.5f,%.4f,%u,%u,%u,%u,%u,%u,%u,%u,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f\n", frame, w.index,
                    w.kind, w.slot, w.flags, w.points, w.nearEnd.x, w.nearEnd.y, w.nearEnd.z, w.farEnd.x, w.farEnd.y,
                    w.farEnd.z, w.radius, w.dissolve, w.tubeTris, w.knots, w.knotTris, w.coneTris, w.drawnTris,
                    g_host.webs().polys(), g_host.webs().texturedPolys(), msm2host::texturedBudget().used(frame), w.hand.x, w.hand.y, w.hand.z, w.poseStart.x, w.poseStart.y,
                    w.poseStart.z, w.poseEnd.x, w.poseEnd.y, w.poseEnd.z, w.posePelvis.x, w.posePelvis.y, w.posePelvis.z);
    // The frame's textured polys of all drawing (kind -9; drawbudget.h: the web shells and the spider sense share kTexturedFrameCap), on frames that drew any.
    if (const uint32_t textured = msm2host::texturedBudget().used(frame))
        fprintf(g_webs, "%d,0,-9,0,0x00,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,%u,%u,0,0,0,0,0,0,0,0,0,0,0,0\n", frame, g_host.webs().texturedPolys(), textured);
    // The RB shots' balls (kind -3), trails (-4) and bursts (-5), webshot.h: rope = the shot's number, radius = the ball's length, the trail's alpha or the burst's age.
    if (g_host.websDrawn())
        for (const msm2host::WebShotRow& r : g_host.shotFx().rows())
            fprintf(g_webs, "%d,%u,%d,0,0x01,2,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.5f,0.0000,%u,0,0,0,%u,0,0,%u,0,0,0,0,0,0,0,0,0,0,0,0\n", frame, r.id, r.kind, r.nearEnd.x, r.nearEnd.y, r.nearEnd.z, r.farEnd.x, r.farEnd.y,
                r.farEnd.z, r.size, r.tris, r.tris, msm2host::texturedBudget().used(frame));

    int arr[1024];
    for (char kind : {'v', 'p'}) {
        int cnt = kind == 'v' ? shv::worldGetAllVehicles(arr, 1024) : shv::worldGetAllPeds(arr, 1024);
        for (int i = 0; i < cnt; ++i) {
            if (arr[i] == p) continue;
            V3 ep = v3(ENTITY::GET_ENTITY_COORDS(arr[i], true));
            if (len(ep - pos) > (kind == 'v' ? kWorldRadiusVehicles : kWorldRadius)) continue;
            fprintf(g_world, "%d,%c,%d,0x%08X,%.4f,%.4f,%.4f,%.3f\n", frame, kind, arr[i], ENTITY::GET_ENTITY_MODEL(arr[i]),
                    ep.x, ep.y, ep.z, ENTITY::GET_ENTITY_HEADING(arr[i]));
        }
    }
    flushLog();
}

// ---------------------------------------------------------------- raycast

// Shape tests return a handle for map buildings too; those have entity type 0 and GET_ENTITY_MODEL crashes on
// them inside the game, so only peds (1), vehicles (2) and objects (3) are queried further.
std::string entityDesc(Entity e) {
    if (e == 0 || !ENTITY::DOES_ENTITY_EXIST(e)) return "entity=0 type=none";
    int type = ENTITY::GET_ENTITY_TYPE(e);
    if (type == 0) return fmt("entity=%d type=0 kind=building", e);
    Hash model = ENTITY::GET_ENTITY_MODEL(e);
    static const char* kinds[] = {"building", "ped", "vehicle", "object"};
    std::string s = fmt("entity=%d type=%d kind=%s model=0x%08X", e, type, kinds[type], model);
    if (type == 2) s += fmt(" name=%s", VEHICLE::GET_DISPLAY_NAME_FROM_VEHICLE_MODEL(model));
    return s;
}

struct DebugLine {
    V3 a, b;
    int r, g, bl, until;
};
std::vector<DebugLine> g_lines;
int g_ikIndex = 0;  // SET_IK_TARGET part, re-applied every frame; 0 = off
V3 g_ikTarget{};
std::string g_holdDict, g_holdClip;  // anim_hold: phase re-applied every frame; empty = off
float g_holdPhase = 0;
msm2host::GtaClipSink g_blendProbe;  // anim_blend: the host's blend sink held at a phase; ped 0 = off
float g_blendWeights[3] = {}, g_blendPhase = 0;
std::string g_blendClips[3];
// bone_trace: SKEL_ROOT (bone 0) and pelvis (bone 1) world rotation at the start and the end of each script tick.
FILE* g_trace = nullptr;
int g_traceLeft = 0;

void traceBones(const char* when) {
    if (!g_trace) return;
    Ped p = player();
    V3 r0 = v3(ENTITY::GET_ENTITY_BONE_ROTATION(p, 0)), r1 = v3(ENTITY::GET_ENTITY_BONE_ROTATION(p, 1));
    fprintf(g_trace, "%d,%s,%lld,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n", MISC::GET_FRAME_COUNT(), when, qpcMicros(), r0.x,
            r0.y, r0.z, r1.x, r1.y, r1.z);
    if (when[0] == 'e' && --g_traceLeft == 0) {
        fclose(g_trace);
        g_trace = nullptr;
    }
}

// stairs_trace: the ped's origin, both feet and toes (world), the camera, and the stairs smoothing's last frame (Traversal::stairsRow) at the end of each script tick.
FILE* g_stairsTrace = nullptr;
int g_stairsLeft = 0;

void traceStairs() {
    if (!g_stairsTrace) return;
    Ped p = player();
    const V3 o = v3(ENTITY::GET_ENTITY_COORDS(p, true));
    constexpr int kBones[4] = {0x3779, 0xCC4D, 0x83C, 0x512D};  // SKEL_L_Foot, SKEL_R_Foot, SKEL_L_Toe0, SKEL_R_Toe0
    fprintf(g_stairsTrace, "%d,%lld,%.4f,%.4f,%.4f", MISC::GET_FRAME_COUNT(), qpcMicros(), o.x, o.y, o.z);
    for (int bone : kBones) {
        const V3 b = v3(PED::GET_PED_BONE_COORDS(p, bone, 0.0f, 0.0f, 0.0f));
        fprintf(g_stairsTrace, ",%.4f,%.4f,%.4f", b.x, b.y, b.z);
    }
    const V3 c = v3(CAMERA::GET_GAMEPLAY_CAM_COORD());
    fprintf(g_stairsTrace, ",%.4f,%.4f,%.4f,%s\n", c.x, c.y, c.z, g_host.stairsRow().c_str());
    if (--g_stairsLeft == 0) {
        fclose(g_stairsTrace);
        g_stairsTrace = nullptr;
    }
}

void addLine(V3 a, V3 b, int r, int g, int bl) {
    constexpr size_t kMaxDebugLines = 2000;  // harness lines only (ctl); a frame never submits more (docs/log/claude-robust.md)
    if (g_lines.size() >= kMaxDebugLines) return;
    g_lines.push_back({a, b, r, g, bl, MISC::GET_FRAME_COUNT() + 600});
}

void drawTick() {
    int now = MISC::GET_FRAME_COUNT();
    std::erase_if(g_lines, [now](const DebugLine& l) { return l.until < now; });
    for (const DebugLine& l : g_lines) GRAPHICS::DRAW_LINE(l.a.x, l.a.y, l.a.z, l.b.x, l.b.y, l.b.z, l.r, l.g, l.bl, 255);
    if (!g_holdDict.empty())
        ENTITY::SET_ENTITY_ANIM_CURRENT_TIME(player(), g_holdDict.c_str(), g_holdClip.c_str(), g_holdPhase);
    if (g_blendProbe.ped) {
        g_blendProbe.ped = player();
        g_blendProbe.setWeights(g_blendWeights);
        g_blendProbe.setRate(0.0f);
        const float phases[3] = {g_blendPhase, g_blendPhase, g_blendPhase};
        g_blendProbe.setTimes(phases);
    }
    if (g_ikIndex) PED::SET_IK_TARGET(player(), g_ikIndex, 0, 0, g_ikTarget.x, g_ikTarget.y, g_ikTarget.z, 0, 100, 100);
}

// Each ray is drawn for 600 frames: red to the hit plus a 1 m blue normal, or green when nothing was hit.
// flags: shape-test include mask (-1 = everything); opts: 1 ignore glass, 2 ignore see-through, 4 ignore no-collision.
std::string raycast(V3 a, V3 b, int flags, int opts) {
    int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a.x, a.y, a.z, b.x, b.y, b.z, flags, player(), opts);
    BOOL hit = 0;
    Vector3 end{}, normal{};
    Hash material = 0;
    Entity ent = 0;
    int status = SHAPETEST::GET_SHAPE_TEST_RESULT_INCLUDING_MATERIAL(h, &hit, &end, &normal, &material, &ent);
    if (status != 2) throw std::runtime_error(fmt("shape test status %d", status));
    if (!hit) {
        addLine(a, b, 0, 255, 0);
        return fmt("hit=0 from=%s to=%s", fmtv(a).c_str(), fmtv(b).c_str());
    }
    V3 e = v3(end);
    addLine(a, e, 255, 0, 0);
    addLine(e, e + v3(normal), 0, 0, 255);
    return fmt("hit=1 pos=%s normal=%s dist=%.3f material=0x%08X ", fmtv(e).c_str(), fmtv(v3(normal)).c_str(),
               len(e - a), material) +
           entityDesc(ent);
}

// ---------------------------------------------------------------- commands

float f(const std::vector<std::string>& a, size_t i) { return std::stof(a.at(i)); }
int n(const std::vector<std::string>& a, size_t i) { return std::stoi(a.at(i), nullptr, 0); }

std::string charName(Hash m) {
    if (m == g_trevor) return "trevor";
    if (m == g_michael) return "michael";
    if (m == g_franklin) return "franklin";
    return "other";
}

std::string stateString() {
    Ped p = player();
    Player pl = PLAYER::PLAYER_ID();
    V3 pos = v3(ENTITY::GET_ENTITY_COORDS(p, true));
    V3 vel = v3(ENTITY::GET_ENTITY_VELOCITY(p));
    Hash model = ENTITY::GET_ENTITY_MODEL(p);
    return fmt("pos=%s vel=%s heading=%.3f model=0x%08X char=%s health=%d in_vehicle=%d in_air=%d falling=%d ragdoll=%d "
               "wanted=%d clock=%02d:%02d:%02d weather=0x%08X switching=%d control=%d frame=%d",
               fmtv(pos).c_str(), fmtv(vel).c_str(), ENTITY::GET_ENTITY_HEADING(p), model, charName(model).c_str(),
               ENTITY::GET_ENTITY_HEALTH(p), PED::IS_PED_IN_ANY_VEHICLE(p, false), ENTITY::IS_ENTITY_IN_AIR(p),
               PED::IS_PED_FALLING(p) || PED::IS_PED_IN_PARACHUTE_FREE_FALL(p), PED::IS_PED_RAGDOLL(p), PLAYER::GET_PLAYER_WANTED_LEVEL(pl),
               CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES(), CLOCK::GET_CLOCK_SECONDS(),
               MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS(),
               PLAYER::IS_PLAYER_CONTROL_ON(pl), MISC::GET_FRAME_COUNT());
}

uint64_t g_lastNative = 0;

// %XX in a native's string argument is the byte XX (an IPL group name with spaces: s:mg-flight%20school%205).
std::string unescape(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%') {
            out += static_cast<char>(std::stoi(s.substr(i + 1, 2), nullptr, 16));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

// Generic native call by NativeDB name:
//   native <NAME> <ret v|i|f|s|b|x|v3> [i:INT u:UINT f:FLOAT s:STR (%XX escapes) b:0/1 o:BYTES l: ...]
// o:N passes a pointer to an N-byte zeroed buffer; its contents are appended to the reply as hex words.
// l: passes the raw return value of the previous native command (chain calls within one frame).
std::string callNative(const std::vector<std::string>& a) {
    uint64_t hash = nativeHashByName(a.at(1));
    const std::string& ret = a.at(2);
    std::vector<std::string> strs;
    strs.reserve(a.size());
    std::vector<std::vector<uint64_t>> outs;
    outs.reserve(a.size());
    shv::nativeInit(hash);
    for (size_t i = 3; i < a.size(); ++i) {
        const std::string& arg = a[i];
        std::string v = arg.substr(2);
        switch (arg.at(0)) {
            case 'i': nativePush(std::stoi(v, nullptr, 0)); break;
            case 'u': nativePush(static_cast<uint32_t>(std::stoul(v, nullptr, 0))); break;
            case 'f': nativePush(std::stof(v)); break;
            case 'b': nativePush(static_cast<BOOL>(std::stoi(v))); break;
            case 's': strs.push_back(unescape(v)); nativePush(strs.back().c_str()); break;
            case 'o': outs.emplace_back((std::stoul(v) + 7) / 8, 0); nativePush(outs.back().data()); break;
            case 'l': nativePush(g_lastNative); break;
            default: throw std::runtime_error("bad arg " + arg);
        }
    }
    uint64_t* r = shv::nativeCall();
    g_lastNative = *r;
    std::string s;
    if (ret == "v") s = "void";
    else if (ret == "i") s = fmt("%d", *reinterpret_cast<int*>(r));
    else if (ret == "x") s = fmt("0x%llX", static_cast<unsigned long long>(*r));
    else if (ret == "b") s = fmt("%d", *reinterpret_cast<int*>(r) != 0);
    else if (ret == "f") s = fmt("%.6f", *reinterpret_cast<float*>(r));
    else if (ret == "s") s = *reinterpret_cast<const char**>(r) ? *reinterpret_cast<const char**>(r) : "(null)";
    else if (ret == "v3") s = fmtv(v3(*reinterpret_cast<Vector3*>(r)));
    else throw std::runtime_error("bad ret " + ret);
    for (const auto& o : outs) {
        s += " out=";
        for (uint64_t w : o) s += fmt("%016llX,", static_cast<unsigned long long>(w));
    }
    return s;
}

void handle(long id, const std::vector<std::string>& a) {
    const std::string& c = a.at(0);
    Ped p = player();
    if (c == "ping") {
        reply(id, "ok", fmt("pong frame=%d version=%d qpc_us=%lld", MISC::GET_FRAME_COUNT(), shv::getGameVersion(), qpcMicros()));
    } else if (c == "state") {
        reply(id, "ok", stateString());
    } else if (c == "tp") {
        V3 t{f(a, 1), f(a, 2), f(a, 3)};
        g_host.teleport(true);
        ENTITY::FREEZE_ENTITY_POSITION(p, true);
        ENTITY::SET_ENTITY_COORDS(p, t.x, t.y, t.z, false, false, false, false);
        if (a.size() > 4) ENTITY::SET_ENTITY_HEADING(p, f(a, 4));
        STREAMING::NEW_LOAD_SCENE_START_SPHERE(t.x, t.y, t.z, 200.0f, 0);
        int start = MISC::GET_FRAME_COUNT();
        g_tasks.push_back({id, [id, start]() {
                               bool loaded = STREAMING::IS_NEW_LOAD_SCENE_LOADED();
                               int waited = MISC::GET_FRAME_COUNT() - start;
                               if (!loaded && waited < 900) return false;
                               STREAMING::NEW_LOAD_SCENE_STOP();
                               ENTITY::FREEZE_ENTITY_POSITION(player(), false);
                               g_host.teleport(false);
                               reply(id, loaded ? "ok" : "err", fmt("loaded=%d frames=%d ", loaded, waited) + stateString());
                               return true;
                           }});
    } else if (c == "time") {
        // time h m [s] [freeze]
        bool freeze = a.back() == "freeze";
        size_t nargs = a.size() - freeze;
        CLOCK::SET_CLOCK_TIME(n(a, 1), n(a, 2), nargs > 3 ? n(a, 3) : 0);
        CLOCK::PAUSE_CLOCK(freeze || g_freeze);
        reply(id, "ok", fmt("clock=%02d:%02d:%02d paused=%d", CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES(),
                            CLOCK::GET_CLOCK_SECONDS(), freeze || g_freeze));
    } else if (c == "jolt") {
        // jolt gain back delay lever: vehicle impulse shape of the cross-game rule (calibration)
        msm2host::CrossGame& cg = g_host.cross();
        cg.gain = f(a, 1);
        cg.back = f(a, 2);
        cg.delay = n(a, 3);
        cg.lever = f(a, 4);
        reply(id, "ok", fmt("gain=%.3f back=%.3f delay=%d lever=%.3f", cg.gain, cg.back, cg.delay, cg.lever));
    } else if (c == "trace") {
        // trace e n: per frame for n frames, entity e's position relative to the first frame, velocity, rotation
        // velocity (rad/s) and rotation (deg): "frame:dx,dy,dz:vx,vy,vz:wx,wy,wz:rx,ry,rz;..."
        Entity e = n(a, 1);
        int count = n(a, 2);
        auto out = std::make_shared<std::string>();
        auto origin = std::make_shared<V3>(v3(ENTITY::GET_ENTITY_COORDS(e, true)));
        auto left = std::make_shared<int>(count);
        g_tasks.push_back({id, [id, e, out, origin, left]() {
                               V3 d = v3(ENTITY::GET_ENTITY_COORDS(e, true)) - *origin;
                               V3 v = v3(ENTITY::GET_ENTITY_VELOCITY(e));
                               V3 w = v3(ENTITY::GET_ENTITY_ROTATION_VELOCITY(e));
                               V3 r = v3(ENTITY::GET_ENTITY_ROTATION(e, 2));
                               *out += fmt("%d:%.4f,%.4f,%.4f:%.4f,%.4f,%.4f:%.4f,%.4f,%.4f:%.3f,%.3f,%.3f;",
                                           MISC::GET_FRAME_COUNT(), d.x, d.y, d.z, v.x, v.y, v.z, w.x, w.y, w.z, r.x,
                                           r.y, r.z);
                               if (--*left > 0) return false;
                               reply(id, "ok", *out);
                               return true;
                           }});
    } else if (c == "freeze") {
        // freeze 1|0: static world for oracle shots: no ambient peds or vehicles (cleared within 3 km of the
        // player and the streaming focus), clock paused, no wind, player hidden and frozen
        g_freeze = n(a, 1);
        CLOCK::PAUSE_CLOCK(g_freeze);
        MISC::SET_WIND_SPEED(g_freeze ? 0.0f : -1.0f);
        ENTITY::SET_ENTITY_VISIBLE(p, !g_freeze, false);
        ENTITY::FREEZE_ENTITY_POSITION(p, g_freeze);
        if (g_freeze) clearAmbient(v3(ENTITY::GET_ENTITY_COORDS(p, true)));
        reply(id, "ok", fmt("freeze=%d", g_freeze));
    } else if (c == "oracle_cam") {
        // oracle_cam look ex ey ez tx ty tz vfov | oracle_cam rot x y z pitch roll yaw vfov | oracle_cam off
        // Exact scripted camera (rotation order 2, roll 0 for look); the streaming focus moves to the camera and a
        // load scene along the view direction runs before the reply, which reads back the rendered camera.
        if (a.at(1) == "off") {
            STREAMING::CLEAR_FOCUS();
            CAMERA::RENDER_SCRIPT_CAMS(false, false, 0, true, false, 0);
            if (g_cam) CAMERA::DESTROY_CAM(g_cam, false);
            g_cam = 0;
            reply(id, "ok", "");
            return;
        }
        V3 e{f(a, 2), f(a, 3), f(a, 4)}, rot;
        if (a[1] == "look") {
            V3 d = V3{f(a, 5), f(a, 6), f(a, 7)} - e;
            rot = {std::atan2(d.z, std::hypot(d.x, d.y)) * 57.2957795f, 0, std::atan2(-d.x, d.y) * 57.2957795f};
        } else if (a[1] == "rot") {
            rot = {f(a, 5), f(a, 6), f(a, 7)};
        } else {
            throw std::runtime_error("oracle_cam look|rot|off");
        }
        float fov = f(a, 8);
        if (!g_cam) g_cam = CAMERA::CREATE_CAM_WITH_PARAMS("DEFAULT_SCRIPTED_CAMERA", 0, 0, 0, 0, 0, 0, 60, true, 2);
        CAMERA::DETACH_CAM(g_cam);
        CAMERA::STOP_CAM_POINTING(g_cam);
        CAMERA::SET_CAM_COORD(g_cam, e.x, e.y, e.z);
        CAMERA::SET_CAM_ROT(g_cam, rot.x, rot.y, rot.z, 2);
        CAMERA::SET_CAM_FOV(g_cam, fov);
        CAMERA::SET_CAM_ACTIVE(g_cam, true);
        CAMERA::RENDER_SCRIPT_CAMS(true, false, 0, true, false, 0);
        V3 fwd = dirFromRot(rot);
        STREAMING::SET_FOCUS_POS_AND_VEL(e.x, e.y, e.z, 0, 0, 0);
        STREAMING::NEW_LOAD_SCENE_STOP();
        STREAMING::NEW_LOAD_SCENE_START(e.x, e.y, e.z, fwd.x, fwd.y, fwd.z, 3000.0f, 0);
        if (g_freeze) clearAmbient(e);
        int start = MISC::GET_FRAME_COUNT();
        g_tasks.push_back({id, [id, start]() {
                               bool loaded = STREAMING::IS_NEW_LOAD_SCENE_LOADED();
                               int waited = MISC::GET_FRAME_COUNT() - start;
                               if (!loaded && waited < 1800) return false;
                               if (waited < 30) return false;
                               STREAMING::NEW_LOAD_SCENE_STOP();
                               V3 c = v3(CAMERA::GET_FINAL_RENDERED_CAM_COORD());
                               V3 r = v3(CAMERA::GET_FINAL_RENDERED_CAM_ROT(2));
                               reply(id, loaded ? "ok" : "err",
                                     fmt("loaded=%d frames=%d coord=%s rot=%s fov=%.4f near=%.4f far=%.2f", loaded, waited,
                                         fmtv(c).c_str(), fmtv(r).c_str(), CAMERA::GET_FINAL_RENDERED_CAM_FOV(),
                                         CAMERA::GET_CAM_NEAR_CLIP(g_cam), CAMERA::GET_CAM_FAR_CLIP(g_cam)));
                               return true;
                           }});
    } else if (c == "weather") {
        if (a.at(1) == "clear") {
            MISC::CLEAR_OVERRIDE_WEATHER();
        } else {
            MISC::SET_OVERRIDE_WEATHER(a[1].c_str());
            MISC::SET_WEATHER_TYPE_NOW_PERSIST(a[1].c_str());
        }
        reply(id, "ok", fmt("weather=0x%08X", MISC::GET_PREV_WEATHER_TYPE_HASH_NAME()));
    } else if (c == "god") {
        PLAYER::SET_PLAYER_INVINCIBLE(PLAYER::PLAYER_ID(), n(a, 1));
        reply(id, "ok", "");
    } else if (c == "wanted") {
        PLAYER::SET_PLAYER_WANTED_LEVEL(PLAYER::PLAYER_ID(), n(a, 1), false);
        PLAYER::SET_PLAYER_WANTED_LEVEL_NOW(PLAYER::PLAYER_ID(), false);
        reply(id, "ok", fmt("wanted=%d", PLAYER::GET_PLAYER_WANTED_LEVEL(PLAYER::PLAYER_ID())));
    } else if (c == "maxwanted") {
        PLAYER::SET_MAX_WANTED_LEVEL(n(a, 1));
        reply(id, "ok", "");
    } else if (c == "cam_orbit") {
        // cam_orbit D: hold GTA's orbit distance at D until the traversal takes over (D < 0: release)
        g_camOrbit = f(a, 1);
        reply(id, "ok", fmt("orbit=%.3f", g_camOrbit));
    } else if (c == "hud") {
        g_hud = n(a, 1);
        HUD::DISPLAY_HUD(g_hud);
        HUD::DISPLAY_RADAR(g_hud);
        reply(id, "ok", "");
    } else if (c == "ragdoll") {
        setRagdoll(n(a, 1));
        reply(id, "ok", "");
    } else if (c == "log") {
        closeLog();
        if (a.at(1) != "off") {
            auto open = [&](const std::string& suffix) {
                std::string path = g_dir + "\\" + a[1] + suffix + ".csv";
                FILE* f = fopen(path.c_str(), "wb");
                if (!f) throw std::runtime_error("cannot open " + path);
                return f;
            };
            g_csv = open("");
            g_bones = open("_bones");
            g_world = open("_world");
            g_webs = open("_webs");
            g_pedBones = open("_pedbones");
            fprintf(g_pedBones, "frame,ped");
            for (const char* n : kPedBoneNames) fprintf(g_pedBones, ",%s_x,%s_y,%s_z", n, n, n);
            for (const char* n : kPedBoneNames) fprintf(g_pedBones, ",h_%s_x,h_%s_y,h_%s_z", n, n, n);
            fprintf(g_pedBones, "\n");
            msm2host::answers::open(g_dir + "\\" + a[1] + "_answers.bin");
            // Host::tick retains the actual pad read and its dt even while GTA owns locomotion.
            fprintf(g_csv, "frame,game_ms,dt,x,y,z,vx,vy,vz,heading,rx,ry,rz,in_air,ragdoll,can_ragdoll,height,host,rt,lx,ly,buttons,line,swing_time,anim_clip,anim_playing,anim_time,speech_any,speech_amb,falling,para,on_foot,qpc_us,voice,pain,anim_blend,anim_weights,cam_x,cam_y,cam_z,cam_rx,cam_ry,cam_rz,cam_fov,clock_h,clock_m,clock_s,weather_from,weather_to,weather_mix,drift_x,drift_y,drift_z,host_fall,anchor_x,anchor_y,anchor_z,lt,perch_lock,perch_lock_ready,perch_found,perch_count,graph_class,graph_swing_angle,graph_lean,graph_twist,graph_flop,graph_swing_time,graph_direction_pitch,hcam_x,hcam_y,hcam_z,hcam_rx,hcam_rz,host_dt,interior,room,collided,hit_material,hit_nx,hit_ny,hit_nz,input_dt,pad_rx,pad_ry,camera_written,host_cam_x,host_cam_y,host_cam_z,host_cam_rx,host_cam_ry,host_cam_rz,host_cam_fov,anim_release,sq_build,sq_free,sq_us,sq_swaps,wings,wings_drawable,health,weapon,phone,settled,last_exit,aiming,control,tm801,tm802,combat,melee_move,melee_targets,melee_state,pick_calls,pick_type,pick_kind,pick_halo,pick_handle,wam_peds,weapon_current,weapon_object,weapon_switching,wheel,wheel_pick,anim_task_blend,graph_blend,audio_posts,rumble_left,rumble_right,enemy,combat_camera,fire_anim,enemy_yaw,fin_cam\n");
            g_boneCount = ENTITY::GET_ENTITY_BONE_COUNT(p);
            fprintf(g_bones, "frame");
            for (int i = 0; i < g_boneCount; ++i) fprintf(g_bones, ",b%d_x,b%d_y,b%d_z,b%d_rx,b%d_ry,b%d_rz", i, i, i, i, i, i);
            fprintf(g_bones, "\n");
            fprintf(g_world, "frame,kind,id,model,x,y,z,heading\n");
            fprintf(g_webs, "frame,rope,kind,slot,flags,points,near_x,near_y,near_z,far_x,far_y,far_z,radius,dissolve,"
                            "tube_tris,knots,knot_tris,cone_tris,drawn_tris,polys,textured,textured_frame,hand_x,hand_y,hand_z,ps_x,ps_y,ps_z,pe_x,pe_y,pe_z,pp_x,pp_y,pp_z\n");
        }
        reply(id, "ok", a[1]);
    } else if (c == "anim_hold") {
        // anim_hold dict clip phase | anim_hold off: the clip must already be playing (anim ...)
        if (a.at(1) == "off") {
            g_holdDict.clear();
        } else {
            g_holdDict = a.at(1);
            g_holdClip = a.at(2);
            g_holdPhase = f(a, 3);
        }
        reply(id, "ok", "");
    } else if (c == "anim_blend") {
        // anim_blend dict c0 c1 c2 w0 w1 w2 phase blend_in blend_out [filter0 filter1 filter2] | anim_blend off: weights and phase are
        // re-applied every frame; other clips start a new blend over the running one, as AnimDriver does; the filters are
        // GTA bone mask names (BONEMASK_ARMONLY_R), 0 for none
        if (a.at(1) == "off") {
            g_blendProbe.stop(0.0f);
            g_blendProbe.ped = 0;
            reply(id, "ok", "");
            return;
        }
        for (int i = 0; i < 3; ++i) g_blendWeights[i] = f(a, 5 + i);
        g_blendPhase = f(a, 8);
        std::string dict = a.at(1);
        std::string clips[3] = {a.at(2), a.at(3), a.at(4)};
        float blendIn = f(a, 9), blendOut = f(a, 10);
        uint32_t filters[3] = {};
        for (size_t i = 0; i < 3 && a.size() > 11 + i; ++i)
            filters[i] = a[11 + i] == "0" ? 0u : static_cast<uint32_t>(MISC::GET_HASH_KEY(a[11 + i].c_str()));
        if (g_blendProbe.ped && std::equal(clips, clips + 3, g_blendClips)) {
            reply(id, "ok", "updated");
            return;
        }
        std::copy(clips, clips + 3, g_blendClips);
        int start = MISC::GET_FRAME_COUNT();
        g_tasks.push_back({id, [id, dict, clips, start, blendIn, blendOut, filters]() {
                               g_blendProbe.ped = player();
                               bool loaded = g_blendProbe.load(dict.c_str());
                               if (!loaded && MISC::GET_FRAME_COUNT() - start < 300) {
                                   g_blendProbe.ped = 0;
                                   return false;
                               }
                               if (!loaded) {
                                   g_blendProbe.ped = 0;
                                   reply(id, "err", "dict_not_loaded " + dict);
                                   return true;
                               }
                               const float phases[3] = {g_blendPhase, g_blendPhase, g_blendPhase};
                               const std::string dicts[3] = {dict, dict, dict};
                               g_blendProbe.setFilters(filters);
                               g_blendProbe.playBlend(dicts, clips, g_blendWeights, phases, blendIn, blendOut,
                                                      msm2host::kAnimHoldLast | msm2host::kAnimSecondary);
                               reply(id, "ok", "playing");
                               return true;
                           }});
    } else if (c == "bone_trace") {
        // bone_trace FRAMES NAME: <NAME>_trace.csv, traceBones for the next FRAMES script ticks
        if (g_trace) fclose(g_trace);
        std::string path = g_dir + "\\" + a.at(2) + "_trace.csv";
        g_trace = fopen(path.c_str(), "wb");
        if (!g_trace) throw std::runtime_error("cannot open " + path);
        fprintf(g_trace, "frame,when,qpc_us,r0x,r0y,r0z,r1x,r1y,r1z\n");
        g_traceLeft = n(a, 1);
        reply(id, "ok", path);
    } else if (c == "stairs_trace") {
        // stairs_trace FRAMES NAME: <NAME>_stairs.csv, traceStairs for the next FRAMES script ticks
        if (g_stairsTrace) fclose(g_stairsTrace);
        std::string path = g_dir + "\\" + a.at(2) + "_stairs.csv";
        g_stairsTrace = fopen(path.c_str(), "wb");
        if (!g_stairsTrace) throw std::runtime_error("cannot open " + path);
        fprintf(g_stairsTrace, "frame,qpc_us,px,py,pz,lfx,lfy,lfz,rfx,rfy,rfz,ltx,lty,ltz,rtx,rty,rtz,cx,cy,cz,lift,mover_y,mean,under,up,down,blend,weight,move\n");
        g_stairsLeft = n(a, 1);
        reply(id, "ok", path);
    } else if (c == "stairs_slope") {
        // stairs_slope [0|1]: the hero's mover and the stairs smoothing meet GTA's stair slopes (default) or only the tread boxes; replies the setting
        if (a.size() > 1) msm2host::g_stairsSlope = n(a, 1) != 0;
        reply(id, "ok", fmt("stairs_slope=%d", msm2host::g_stairsSlope));
    } else if (c == "stairs_raise") {
        // stairs_raise [M]: metres the drawn body is raised per unit of grade while climbing stairs (default StairSmoother::kClimbRaise); replies the setting
        if (a.size() > 1) msm2host::g_stairsRaise = f(a, 1);
        reply(id, "ok", fmt("stairs_raise=%.3f", msm2host::g_stairsRaise));
    } else if (c == "stairs_phase") {
        // stairs_phase [0|1]: the run graph's slope variable is held to 0 on stairs (default) or left to the mover (the strobing run clip); replies the setting
        if (a.size() > 1) msm2host::g_stairsPhase = n(a, 1) != 0;
        reply(id, "ok", fmt("stairs_phase=%d", msm2host::g_stairsPhase));
    } else if (c == "ik") {
        // ik index x y z | ik 0
        g_ikIndex = n(a, 1);
        if (g_ikIndex) g_ikTarget = {f(a, 2), f(a, 3), f(a, 4)};
        reply(id, "ok", "");
    } else if (c == "clear_lines") {
        g_lines.clear();
        reply(id, "ok", "");
    } else if (c == "ray") {
        reply(id, "ok", raycast({f(a, 1), f(a, 2), f(a, 3)}, {f(a, 4), f(a, 5), f(a, 6)}, a.size() > 7 ? n(a, 7) : -1,
                                a.size() > 8 ? n(a, 8) : 7));
    } else if (c == "ray_to_entity") {
        // ray_to_entity <entity> [dx dy dz [flags opts]]: from Trevor's chest, or from the entity's current origin + (dx,dy,dz),
        // to 2 m past the entity's current origin, in the same frame.
        Entity e = n(a, 1);
        V3 t = v3(ENTITY::GET_ENTITY_COORDS(e, true)) + V3{0, 0, 0.3f};
        V3 o = a.size() > 4 ? t + V3{f(a, 2), f(a, 3), f(a, 4)} : v3(ENTITY::GET_ENTITY_COORDS(p, true)) + V3{0, 0, 0.5f};
        V3 d = t - o;
        reply(id, "ok", raycast(o, t + d * (2.0f / len(d)), a.size() > 5 ? n(a, 5) : -1, a.size() > 6 ? n(a, 6) : 7));
    } else if (c == "ray_cam") {
        V3 o = v3(CAMERA::GET_GAMEPLAY_CAM_COORD());
        V3 d = dirFromRot(v3(CAMERA::GET_GAMEPLAY_CAM_ROT(2)));
        reply(id, "ok", raycast(o, o + d * f(a, 1), a.size() > 2 ? n(a, 2) : -1, 7));
    } else if (c == "vehicles") {
        float r = f(a, 1);
        V3 pos = v3(ENTITY::GET_ENTITY_COORDS(p, true));
        int arr[1024];
        int cnt = shv::worldGetAllVehicles(arr, 1024);
        std::string s = "";
        for (int i = 0; i < cnt; ++i) {
            V3 vp = v3(ENTITY::GET_ENTITY_COORDS(arr[i], true));
            if (len(vp - pos) > r) continue;
            s += fmt("%d:%s:%s;", arr[i], VEHICLE::GET_DISPLAY_NAME_FROM_VEHICLE_MODEL(ENTITY::GET_ENTITY_MODEL(arr[i])),
                     fmtv(vp).c_str());
        }
        reply(id, "ok", s);
    } else if (c == "spawn_vehicle") {
        Hash model = MISC::GET_HASH_KEY(a.at(1).c_str());
        STREAMING::REQUEST_MODEL(model);
        V3 t{f(a, 2), f(a, 3), f(a, 4)};
        float h = f(a, 5);
        g_tasks.push_back({id, [id, model, t, h]() {
                               if (!STREAMING::HAS_MODEL_LOADED(model)) return false;
                               Vehicle v = VEHICLE::CREATE_VEHICLE(model, t.x, t.y, t.z, h, false, false, false);
                               STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(model);
                               reply(id, "ok", fmt("vehicle=%d", v));
                               return true;
                           }});
    } else if (c == "spawn_ped" || c == "spawn_ped_in_vehicle") {
        // spawn_ped model x y z h [type] | spawn_ped_in_vehicle model vehicle seat (-1 = driver); type: GET_PED_TYPE's (default 26, a mission ped; the
        // ambient crowd is 4 civmale / 5 civfemale)
        Hash model = MISC::GET_HASH_KEY(a.at(1).c_str());
        STREAMING::REQUEST_MODEL(model);
        bool inVehicle = c == "spawn_ped_in_vehicle";
        V3 t = inVehicle ? V3{} : V3{f(a, 2), f(a, 3), f(a, 4)};
        float h = inVehicle ? 0 : f(a, 5);
        int veh = inVehicle ? n(a, 2) : 0, seat = inVehicle ? n(a, 3) : 0;
        const int pedType = !inVehicle && a.size() > 6 ? n(a, 6) : 26;
        g_tasks.push_back({id, [id, model, t, h, inVehicle, veh, seat, pedType]() {
                               if (!STREAMING::HAS_MODEL_LOADED(model)) return false;
                               Ped ped = inVehicle ? PED::CREATE_PED_INSIDE_VEHICLE(veh, 26, model, seat, false, false)
                                                   : PED::CREATE_PED(pedType, model, t.x, t.y, t.z, h, false, false);
                               STREAMING::SET_MODEL_AS_NO_LONGER_NEEDED(model);
                               reply(id, "ok", fmt("ped=%d", ped));
                               return true;
                           }});
    } else if (c == "force") {
        // force e fx fy fz [type [mass_relative [time_warp]]]: replies the velocity before and one frame after
        Entity e = n(a, 1);
        V3 before = v3(ENTITY::GET_ENTITY_VELOCITY(e));
        ENTITY::APPLY_FORCE_TO_ENTITY(e, a.size() > 5 ? n(a, 5) : 1, f(a, 2), f(a, 3), f(a, 4), 0, 0, 0, 0, false, true,
                                      a.size() > 6 ? n(a, 6) != 0 : true, false, a.size() > 7 ? n(a, 7) != 0 : true);
        int frame = MISC::GET_FRAME_COUNT();
        g_tasks.push_back({id, [id, e, before, frame]() {
                               if (MISC::GET_FRAME_COUNT() == frame) return false;
                               reply(id, "ok", "before=" + fmtv(before) + " after=" + fmtv(v3(ENTITY::GET_ENTITY_VELOCITY(e))) +
                                                   fmt(" dt=%.4f", MISC::GET_FRAME_TIME()));
                               return true;
                           }});
    } else if (c == "delete") {
        Entity e = n(a, 1);
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, true, true);
        ENTITY::DELETE_ENTITY(&e);
        reply(id, "ok", "");
    } else if (c == "entity") {
        Entity e = n(a, 1);
        reply(id, "ok", entityDesc(e) + " pos=" + fmtv(v3(ENTITY::GET_ENTITY_COORDS(e, true))) +
                            " vel=" + fmtv(v3(ENTITY::GET_ENTITY_VELOCITY(e))));
    } else if (c == "pedwatch") {
        // pedwatch ped...: the frame and what the harness needs to see a ped's fate (pedreact_check.py). The first ped's values as words, then all=ped:health:dead:ragdoll;...
        Ped e = n(a, 1);
        std::string all;
        for (size_t i = 1; i < a.size(); ++i) {
            const Ped q = n(a, i);
            all += fmt("%s%d:%d:%d:%d", i > 1 ? ";" : "", q, ENTITY::DOES_ENTITY_EXIST(q) ? ENTITY::GET_ENTITY_HEALTH(q) : -1, PED::IS_PED_DEAD_OR_DYING(q, true) ? 1 : 0,
                       PED::IS_PED_RAGDOLL(q) ? 1 : 0);
        }
        reply(id, "ok",
              fmt("frame=%d health=%d dead=%d ragdoll=%d type=%d model=0x%08X speed=%.2f scenario=%d all=", MISC::GET_FRAME_COUNT(), ENTITY::GET_ENTITY_HEALTH(e),
                  PED::IS_PED_DEAD_OR_DYING(e, true) ? 1 : 0, PED::IS_PED_RAGDOLL(e) ? 1 : 0, PED::GET_PED_TYPE(e), uint32_t(ENTITY::GET_ENTITY_MODEL(e)),
                  ENTITY::GET_ENTITY_SPEED(e), PED::IS_PED_USING_ANY_SCENARIO(e) ? 1 : 0) + all);
    } else if (c == "cam") {
        if (a.at(1) == "off") {
            CAMERA::RENDER_SCRIPT_CAMS(false, false, 0, true, false, 0);
            if (g_cam) CAMERA::DESTROY_CAM(g_cam, false);
            g_cam = 0;
        } else {
            if (!g_cam) g_cam = CAMERA::CREATE_CAM_WITH_PARAMS("DEFAULT_SCRIPTED_CAMERA", 0, 0, 0, 0, 0, 0, 60, true, 2);
            CAMERA::DETACH_CAM(g_cam);
            if (a.at(1) == "rel") {
                // cam rel dx dy dz fov: attached to the player, offset in the player's frame
                CAMERA::ATTACH_CAM_TO_ENTITY(g_cam, p, f(a, 2), f(a, 3), f(a, 4), true);
                CAMERA::POINT_CAM_AT_ENTITY(g_cam, p, 0, 0, 0, true);
            } else {
                CAMERA::SET_CAM_COORD(g_cam, f(a, 1), f(a, 2), f(a, 3));
                if (a.at(4) == "player")
                    CAMERA::POINT_CAM_AT_ENTITY(g_cam, p, 0, 0, 0, true);
                else
                    CAMERA::POINT_CAM_AT_COORD(g_cam, f(a, 4), f(a, 5), f(a, 6));
            }
            CAMERA::SET_CAM_FOV(g_cam, f(a, a.size() - 1));
            CAMERA::SET_CAM_ACTIVE(g_cam, true);
            CAMERA::RENDER_SCRIPT_CAMS(true, false, 0, true, false, 0);
        }
        reply(id, "ok", "");
    } else if (c == "gamecam") {
        // gamecam heading pitch: the gameplay camera relative to the player ped, degrees
        CAMERA::SET_GAMEPLAY_CAM_RELATIVE_HEADING(f(a, 1));
        CAMERA::SET_GAMEPLAY_CAM_RELATIVE_PITCH(f(a, 2), 1.0f);
        reply(id, "ok", "");
    } else if (c == "anim") {
        // anim dict name [flags [ped]]
        std::string dict = a.at(1), name = a.at(2);
        int flags = a.size() > 3 ? n(a, 3) : 0;
        Ped target = a.size() > 4 ? n(a, 4) : p;
        STREAMING::REQUEST_ANIM_DICT(dict.c_str());
        int start = MISC::GET_FRAME_COUNT();
        g_tasks.push_back({id, [id, dict, name, flags, start, target]() {
                               bool loaded = STREAMING::HAS_ANIM_DICT_LOADED(dict.c_str());
                               if (!loaded && MISC::GET_FRAME_COUNT() - start < 300) return false;
                               if (!loaded) {
                                   reply(id, "err", "dict_not_loaded " + dict);
                                   return true;
                               }
                               TASK::TASK_PLAY_ANIM(target, dict.c_str(), name.c_str(), 8.0f, -8.0f, -1, flags, 0.0f,
                                                    false, false, false);
                               reply(id, "ok", "dict_loaded " + dict);
                               return true;
                           }});
    } else if (c == "anim_playing") {
        Ped target = a.size() > 3 ? n(a, 3) : p;
        reply(id, "ok", fmt("playing=%d", ENTITY::IS_ENTITY_PLAYING_ANIM(target, a.at(1).c_str(), a.at(2).c_str(), 3)));
    } else if (c == "inject") {
        // inject <throw|logic|unknown|abort|assert|segv|ud2|recover>: the next tick fails that way before the host runs (crash safety test; live play and `play 1` hand back)
        g_faultKind = a.at(1);
        reply(id, "ok", "inject=" + g_faultKind);
    } else if (c == "play") {
        // play [0|1]: live play's fatal hand-back (g_play) off/on; replies the setting
        if (a.size() > 1) g_play = n(a, 1);
        reply(id, "ok", fmt("play=%d", g_play));
    } else if (c == "web_spin") {
        // web_spin: the web throw's vehicle (the hero's HeroStateWebYankAndThrow on a vehicle, msm2host::HostWebWhip; the pad starts it): replies the vehicle on
        // the web now and the vehicles thrown so far
        reply(id, "ok", fmt("carried=%d throws=%d", g_host.cross().carried(), g_host.cross().throws));
    } else if (c == "web_throw") {
        // web_throw: HARNESS ONLY, replies the last web throw (msm2host::g_webThrowLog): its count, the aim point, whether the ray found it, where it left from, its launch velocity
        // and pitch, the plan's iterations
        const auto& t = msm2host::g_webThrowLog;
        const auto aim = msm2host::toGta(t.aim), from = msm2host::toGta(t.from), vel = msm2host::toGta(t.velocity);  // GTA's axes
        reply(id, "ok", fmt("throws=%d person=%d aim=%.2f,%.2f,%.2f aim_hit=%d target=%d from=%.2f,%.2f,%.2f vel=%.2f,%.2f,%.2f pitch=%.2f reached=%d iters=%d residual=%.5f", t.throws,
                            int(t.person), aim.x, aim.y, aim.z, int(t.aimHit), t.aimEntity, from.x, from.y, from.z, vel.x, vel.y, vel.z, t.pitchDeg, int(t.reached), t.aimIterations, t.aimResidualDeg));
    } else if (c == "one_hit") {
        // one_hit [0|1]: the one-hit rule (msm2host::g_oneHit) off / on; replies the setting
        if (a.size() > 1) msm2host::g_oneHit = n(a, 1) != 0;
        reply(id, "ok", fmt("one_hit=%d", int(msm2host::g_oneHit)));
    } else if (c == "focus_full") {
        // focus_full [0|1]: the hero's focus bars kept full (msm2host::g_focusFull) off / on; replies the setting
        if (a.size() > 1) msm2host::g_focusFull = n(a, 1) != 0;
        reply(id, "ok", fmt("focus_full=%d", int(msm2host::g_focusFull)));
    } else if (c == "force_variety") {
        // force_variety [hex hero class id]: HARNESS ONLY, the WAM picker's forced variety (msm2host::g_forcedVariety) set / off with 0; replies the setting
        if (a.size() > 1) msm2host::g_forcedVariety = uint32_t(std::stoul(a[1], nullptr, 16));
        reply(id, "ok", fmt("force_variety=%08x", msm2host::g_forcedVariety));
    } else if (c == "force_camera_clip") {
        // force_camera_clip [name|-]: HARNESS ONLY, the finisher's camera clip (msm2host::g_forcedCameraClip: a substring of the clip's file name) set / off with "-"; replies the setting
        if (a.size() > 1) msm2host::g_forcedCameraClip = a[1] == "-" ? std::string() : a[1];
        reply(id, "ok", fmt("force_camera_clip=%s", msm2host::g_forcedCameraClip.empty() ? "-" : msm2host::g_forcedCameraClip.c_str()));
    } else if (c == "combat_camera") {
        // combat_camera [0|1]: MSM2's combat camera in fights (msm2host::g_combatCamera, HostCombatCamera) off / on; replies the setting
        if (a.size() > 1) msm2host::g_combatCamera = n(a, 1) != 0;
        reply(id, "ok", fmt("combat_camera=%d", int(msm2host::g_combatCamera)));
    } else if (c == "ipl_active") {
        // ipl_active: writes the IPL groups the host's map collision took from the running game, one per line, to
        // <ctl>/ipl_active.txt (the offline tools' data/engine/ipl_active.txt); replies the count
        const std::vector<std::string> groups = g_host.world().iplActive();
        FILE* f = fopen((g_dir + "\\ipl_active.txt").c_str(), "wb");
        if (!f) throw std::runtime_error("ipl_active: cannot write " + g_dir + "\\ipl_active.txt");
        for (const std::string& g : groups) fprintf(f, "%s\n", g.c_str());
        fclose(f);
        reply(id, "ok", fmt("groups=%d", int(groups.size())));
    } else if (c == "swing") {
        // swing [0|1]: the mod on (MSM2 mode whenever Trevor is on foot with fists) or off (GTA's); replies the host status
        if (a.size() > 1) g_host.enabled = n(a, 1);
        reply(id, "ok", g_host.status());
    } else if (c == "perks") {
        // perks [spec]: select the host's traversal perks (PerkSet::parse: save|all|none, then [-]Name,...);
        // replies the selected set
        if (a.size() > 1) msm2host::SelectPerks(msm2host::PerkSet::parse(a.at(1)));
        reply(id, "ok", "perks=" + msm2host::Perks().str());
    } else if (c == "pad") {
        // pad off | pad [rt=F] [lt=F] [lx=F] [ly=F] [rx=F] [ry=F] [buttons=A,B,...]: injected every frame through
        // SET_CONTROL_VALUE_NEXT_FRAME until changed
        using msm2host::Pad;
        if (a.at(1) == "off") {
            msm2host::g_inject = {};
        } else {
            Pad pad;
            for (size_t i = 1; i < a.size(); ++i) {
                std::string k = a[i].substr(0, a[i].find('=')), v = a[i].substr(a[i].find('=') + 1);
                if (k == "rt") pad.rt = std::stof(v);
                else if (k == "lt") pad.lt = std::stof(v);
                else if (k == "lx") pad.lx = std::stof(v);
                else if (k == "ly") pad.ly = std::stof(v);
                else if (k == "rx") pad.rx = std::stof(v);
                else if (k == "ry") pad.ry = std::stof(v);
                else if (k == "buttons") {
                    static const std::pair<const char*, uint32_t> names[] = {
                        {"A", Pad::A}, {"B", Pad::B}, {"X", Pad::X}, {"Y", Pad::Y}, {"LB", Pad::LB}, {"RB", Pad::RB},
                        {"LS", Pad::LS}, {"RS", Pad::RS}, {"UP", Pad::Up}, {"DOWN", Pad::Down}, {"LEFT", Pad::Left},
                        {"RIGHT", Pad::Right}, {"START", Pad::Start}, {"BACK", Pad::Back}};
                    std::istringstream bs(v);
                    for (std::string b; std::getline(bs, b, ',');) {
                        auto it = std::find_if(std::begin(names), std::end(names), [&](auto& e) { return b == e.first; });
                        if (it == std::end(names)) throw std::runtime_error("bad button " + b);
                        pad.buttons |= it->second;
                    }
                } else throw std::runtime_error("bad pad key " + k);
            }
            msm2host::g_inject = {true, pad};
        }
        reply(id, "ok", "");
    } else if (c == "padscript" || c == "padscript_device") {
        // padscript <linux path of an MSM2 .pad>: one row per frame (msm2host/padscript.h); `0 evt padscript_start`
        // names the frame on which row 0 is read, the reply comes on the frame the last row is read. The host
        // restarts first (Host::restart): a script runs the same whatever ran before it.
        std::string path = "Z:" + a.at(1);
        std::replace(path.begin(), path.end(), '/', '\\');
        // padscript_device PATH N: N is the pad-consumption frame; recorder-owned XInput has its own return clock.
        if (msm2host::g_padScript.next >= 0) throw std::runtime_error("a pad script is already armed");
        const bool device = c == "padscript_device";
        g_host.restart();
        int frames = device ? msm2host::padScriptLoadDevice(path, n(a, 2), MISC::GET_FRAME_COUNT())
                            : msm2host::padScriptLoad(path);
        if (device)
            reply(0, "evt", fmt("padscript_armed frame=%d frames=%d device=1", msm2host::g_padScript.startFrame, frames));
        g_tasks.push_back({id, [id, frames, started = false]() mutable {
                               int frame = MISC::GET_FRAME_COUNT();
                               bool done = msm2host::padScriptStep(frame);
                               const auto& script = msm2host::g_padScript;
                               // Preserve the software replay's held-A jump shim. Device replay is native GTA input.
                               if (!script.device && !done && !g_host.active() && script.aHeld % 2 == 1)
                                   PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, msm2host::kInputJump, 1.0f);
                               if (!started && (!script.device || frame >= script.startFrame)) {
                                   reply(0, "evt", fmt("padscript_start frame=%d frames=%d qpc_us=%lld",
                                                       msm2host::g_padScript.startFrame, frames, qpcMicros()));
                                   started = true;
                               }
                               if (g_armedJump.row >= 0)
                                   ENTITY::FREEZE_ENTITY_POSITION(PLAYER::PLAYER_PED_ID(),
                                                                  frame < msm2host::g_padScript.startFrame + g_armedJump.row);
                               if (g_armedJump.row >= 0 && frame == msm2host::g_padScript.startFrame + g_armedJump.row) {
                                   g_host.ownEntry = true;
                                   g_host.forceEnter(nullptr, &g_armedJump.seed);
                                   reply(0, "evt", fmt("enter_jump frame=%d row=%d", frame, g_armedJump.row));
                                   g_armedJump.row = -1;
                               }
                               if (g_armedSwing.row >= 0)
                                   ENTITY::FREEZE_ENTITY_POSITION(PLAYER::PLAYER_PED_ID(),
                                                                  frame < msm2host::g_padScript.startFrame + g_armedSwing.row);
                               if (g_armedSwing.row >= 0 && frame == msm2host::g_padScript.startFrame + g_armedSwing.row) {
                                   g_host.ownEntry = true;
                                   g_host.forceEnter(nullptr, nullptr, nullptr, &g_armedSwing.seed);
                                   reply(0, "evt", fmt("enter_swing frame=%d row=%d", frame, g_armedSwing.row));
                                   g_armedSwing.row = -1;
                               }
                               if (g_armedWallRun.row >= 0)
                                   ENTITY::FREEZE_ENTITY_POSITION(PLAYER::PLAYER_PED_ID(),
                                                                  frame < msm2host::g_padScript.startFrame + g_armedWallRun.row);
                               if (g_armedWallRun.row >= 0 && frame == msm2host::g_padScript.startFrame + g_armedWallRun.row) {
                                   g_host.ownEntry = true;
                                   g_host.forceEnter(nullptr, nullptr, nullptr, nullptr, &g_armedWallRun.seed);
                                   reply(0, "evt", fmt("enter_wallrun frame=%d row=%d", frame, g_armedWallRun.row));
                                   g_armedWallRun.row = -1;
                               }
                               if (g_armedPerch >= 0)
                                   ENTITY::FREEZE_ENTITY_POSITION(PLAYER::PLAYER_PED_ID(),
                                                                  frame < msm2host::g_padScript.startFrame + g_armedPerch);
                               if (g_armedPerch >= 0 && frame == msm2host::g_padScript.startFrame + g_armedPerch) {
                                   g_host.ownEntry = true;
                                   g_host.forceEnter(nullptr, nullptr, &g_armedPerchCameraIdle);
                                   // the `cam` camera sbs_host left at the perch camera: the host's camera continues it
                                   if (g_cam) CAMERA::DESTROY_CAM(g_cam, false);
                                   g_cam = 0;
                                   reply(0, "evt", fmt("enter_perch frame=%d row=%d", frame, g_armedPerch));
                                   g_armedPerch = -1;
                               }
                               if (g_armedGround >= 0)
                                   ENTITY::FREEZE_ENTITY_POSITION(PLAYER::PLAYER_PED_ID(),
                                                                  frame < msm2host::g_padScript.startFrame + g_armedGround);
                               if (g_armedGround >= 0 && frame == msm2host::g_padScript.startFrame + g_armedGround) {
                                   g_host.ownEntry = true;
                                   g_host.forceEnter(nullptr, nullptr, nullptr, nullptr, nullptr, true);
                                   reply(0, "evt", fmt("enter_ground frame=%d row=%d", frame, g_armedGround));
                                   g_armedGround = -1;
                               }
                               if (g_armedCamera.row >= 0 && frame == msm2host::g_padScript.startFrame + g_armedCamera.row) {
                                   const float rel = g_armedCamera.yaw - ENTITY::GET_ENTITY_HEADING(PLAYER::PLAYER_PED_ID());
                                   CAMERA::SET_GAMEPLAY_CAM_RELATIVE_HEADING(std::fmod(rel + 540.0f, 360.0f) - 180.0f);
                                   g_armedCamera.row = -1;
                                   // relative pitch is added to the rest pitch (-3 on foot: relative -10 rendered -13,
                                   // sbs-20261002-105703); GET_GAMEPLAY_CAM_RELATIVE_PITCH returns the absolute pitch
                                   // (sbs-20261002-111613), so the rest is read here, before the first set
                                   g_armedCamera.restPitch = CAMERA::GET_GAMEPLAY_CAM_ROT(2).x;
                                   g_armedCamera.holdPitch = true;
                               }
                               if (g_armedCamera.holdPitch) g_armedCamera.holdPitch = !g_host.active() && !done;
                               if (g_armedCamera.holdPitch)
                                   CAMERA::SET_GAMEPLAY_CAM_RELATIVE_PITCH(g_armedCamera.pitch - g_armedCamera.restPitch, 1.0f);
                               if (done && g_armedJump.row >= 0)
                                   throw std::runtime_error(fmt("swing_enter_jump: row %d past the script", g_armedJump.row));
                               if (done && g_armedSwing.row >= 0)
                                   throw std::runtime_error(fmt("swing_enter_swing: row %d past the script", g_armedSwing.row));
                               if (done && g_armedWallRun.row >= 0)
                                   throw std::runtime_error(fmt("swing_enter_wallrun: row %d past the script", g_armedWallRun.row));
                               if (done && g_armedPerch >= 0)
                                   throw std::runtime_error(fmt("swing_enter_perch: row %d past the script", g_armedPerch));
                               if (done && g_armedGround >= 0)
                                   throw std::runtime_error(fmt("swing_enter_ground: row %d past the script", g_armedGround));
                               if (done && g_armedCamera.row >= 0)
                                   throw std::runtime_error(fmt("padscript_camera: row %d past the script", g_armedCamera.row));
                               if (done) g_host.initAnimRng("");
                               if (done) reply(id, "ok", fmt("padscript_done frame=%d frames=%d", MISC::GET_FRAME_COUNT(), frames));
                               return done;
                           }});
    } else if (c == "swing_enter") {
        // swing_enter [vx vy vz]: enter traversal mode now, optionally with this seed velocity
        float v[3];
        bool has = a.size() > 3;
        if (has) v[0] = f(a, 1), v[1] = f(a, 2), v[2] = f(a, 3);
        g_host.forceEnter(has ? v : nullptr);
        reply(id, "ok", g_host.status());
    } else if (c == "settings") {
        // settings [key=value ...] (TrevorSwing.ini's keys: control, all_perks, wings_mesh, audio_volume, rumble,
        // notices): applied as the
        // menu does (saved in play builds); replies the settings. `settings menu` opens or closes the menu.
        for (size_t i = 1; i < a.size(); ++i) {
            if (a[i] == "menu") {
                g_menu.open = !g_menu.open;
                continue;
            }
            const size_t eq = a[i].find('=');
            if (eq == std::string::npos) throw std::runtime_error("settings: want key=value or menu, not " + a[i]);
            g_settings.set(a[i].substr(0, eq), a[i].substr(eq + 1));
        }
        applySettings();
        if (g_play && a.size() > 1) g_settings.save(g_iniPath);
        reply(id, "ok", fmt("control=%s all_perks=%d wings_mesh=%d audio_volume=%d rumble=%s notices=%d menu=%d",
                            msm2host::name(g_settings.control), g_settings.allPerks, g_settings.wingsMesh,
                            g_settings.audioVolume, g_settings.rumble ? "msm2" : "off", g_settings.notices, g_menu.open));
    } else if (c == "swing_hold") {
        // swing_hold: end MSM2 mode now and keep the host's own entries off until a scripted entry (sbs_host's setup
        // runs in GTA mode: placement, camera calibration)
        g_host.holdOff();
        reply(id, "ok", g_host.status());
    } else if (c == "swing_own") {
        // swing_own: the host's own entries back on (MSM2 mode whenever Trevor is on foot with fists)
        g_host.ownEntry = true;
        reply(id, "ok", g_host.status());
    } else if (c == "swing_enter_ground") {
        // swing_enter_ground ROW: for the next padscript, enter MSM2 mode on the ground (Idle) on the frame that reads
        // row ROW, the ped held in place until then (the ground side-by-sides start with Peter standing)
        g_armedGround = n(a, 1);
        g_host.holdOff();
        reply(id, "ok", fmt("armed ground row=%d", g_armedGround));
    } else if (c == "swing_exit") {
        // swing_exit: end MSM2 mode now if it is active (it comes back on the next tick unless swing_hold)
        const bool was = g_host.active();
        if (was) g_host.forceExit();
        reply(id, "ok", fmt("was_active=%d ", was) + g_host.status());
    } else if (c == "swing_enter_jump") {
        // swing_enter_jump ROW HEX FX FZ: for the next padscript, enter traversal mode in HeroStateJump with this
        // request on the frame that reads row ROW, before the host's step of that frame, the hero facing (FX, 0, FZ);
        // until then the host takes no ground jump of its own (the script's earlier A presses are Peter's perch) and
        // the ped is held in place (MSM2's hero does not move before the takeoff; GTA's run start moved Trevor 0.13 m,
        // sbs-20261002-175741).
        // HEX: the 0xb0 bytes of a recorded HeroStateJumpLocal_OnEnter 'data' (FallData), FX FZ the hero's forward
        // there (pre 'xform' row 2), both turned into the host's frame (MSM2 space).
        const std::string& h = a.at(2);
        if (h.size() != 2 * sizeof g_armedJump.seed.req) throw std::runtime_error("swing_enter_jump: want 0xb0 bytes of hex");
        for (size_t i = 0; i < sizeof g_armedJump.seed.req; ++i)
            g_armedJump.seed.req[i] = uint8_t(std::stoul(h.substr(2 * i, 2), nullptr, 16));
        g_armedJump.seed.forward = {std::stof(a.at(3)), 0.0f, std::stof(a.at(4))};
        g_armedJump.row = n(a, 1);
        g_host.holdOff();
        reply(id, "ok", fmt("armed row=%d", g_armedJump.row));
    } else if (c == "initanim_rng") {
        // initanim_rng STATES: for the next padscript, MSM2's RNG state at each swing InitAnim (32 hex digits per
        // call, comma-separated: fn_132b040 pre 'rng'), which the host's InitAnim draws from (GraphSwingAnim::initAnimRng).
        g_host.initAnimRng(a.at(1));
        reply(id, "ok", "armed initanim_rng");
    } else if (c == "swing_seed_swing_tracker") {
        // HEX is prior-frame trk_update post; pointer-free ranges only (SwingTrackerStart, ported.cpp).
        msm2host::SwingTrackerStart start;
        if (a.size() != 2 || a[1].size() != 2 * start.bytes.size())
            throw std::runtime_error("swing_seed_swing_tracker: want1920 bytes of hex");
        for (size_t i = 0; i < start.bytes.size(); ++i)
            start.bytes[i] = uint8_t(std::stoul(a[1].substr(2 * i, 2), nullptr, 16));
        g_host.seedSwingTracker = start;
        reply(id, "ok", "armed prior-frame Swing tracker numeric context");
    } else if (c == "swing_seed_graph") {
        // CLASS TIME NV NT [VARHASH TYPE BITS]*NV [TAGHASH VALUE]*NT. Integer words accept 0x prefixes;
        // BITS preserves floats and integers exactly as the recorded AnimGraph variable table stores them.
        if (a.size() < 5) throw std::runtime_error("swing_seed_graph: want CLASS TIME NV NT and variable/tag words");
        auto word = [&](size_t i) { return uint32_t(std::stoul(a.at(i), nullptr, 0)); };
        msm2host::GraphStart graph;
        graph.anim = word(1);
        graph.time = f(a, 2);
        const size_t nv = word(3), nt = word(4);
        if (nv > (a.size() - 5) / 3 || nt > (a.size() - 5) / 2 || a.size() != 5 + 3 * nv + 2 * nt)
            throw std::runtime_error("swing_seed_graph: variable/tag count disagrees with words");
        for (size_t i = 0, off = 5; i < nv; ++i, off += 3) {
            const uint32_t type = word(off + 1);
            if (type > 1) throw std::runtime_error("swing_seed_graph: TYPE must be 0=int or 1=float");
            graph.vars.push_back({word(off), type, word(off + 2)});
        }
        for (size_t i = 0, off = 5 + 3 * nv; i < nt; ++i, off += 2)
            graph.tags.emplace_back(word(off), word(off + 1));
        g_host.seedGraph = std::move(graph);
        reply(id, "ok", fmt("armed graph class=%08x vars=%u tags=%u", g_host.seedGraph->anim,
                           unsigned(nv), unsigned(nt)));
    } else if (c == "swing_enter_perch") {
        // swing_enter_perch ROW IDLE: for the next padscript, enter traversal mode in HeroStateBeamIdle on the LS point
        // perch nearest the ped (Seed::perch, at most 5 m) on the frame that reads row ROW, the camera's Follower IDLE
        // seconds after MSM2's last camera input (Seed::perchCameraIdle); until then the host takes no ground jump of
        // its own. The recorded openings start on a point perch. The ped is put on that point now and held there
        // (MSM2's hero is on it from row 0; GTA's landing after the placement slid Trevor 0.03 m off the spot, which is
        // the perch rounded to 0.01 m: airmelee4-20261005-193513 peter_air_tricks_perch moved 0.015 m at the entry).
        g_armedPerch = n(a, 1);
        g_armedPerchCameraIdle = f(a, 2);
        g_host.holdOff();
        const msm2host::GVec at = g_host.perchPoint();
        ENTITY::FREEZE_ENTITY_POSITION(p, true);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, at.x, at.y, at.z, false, false, false);
        reply(id, "ok", fmt("armed perch row=%d at=%.4f,%.4f,%.4f", g_armedPerch, at.x, at.y, at.z));
    } else if (c == "swing_enter_swing") {
        // swing_enter_swing ROW HEX PX PY PZ VX VY VZ FX FZ C0..C11: for the next padscript, move the ped to Peter's
        // position and enter traversal mode in HeroStateSwing with his recorded transition data on the frame that
        // reads row ROW (no hunter: the attach is his); until then the ped is held in place and the host enters on
        // nothing of its own. The seeded side-by-sides start at Peter's first attach.
        // HEX: the 0x84 bytes of a recorded HeroStateSwingLocal_OnEnter 'data' (SwingEnterData, world attach), P V
        // the hero's feet position and velocity, FX FZ his forward, C the camera rows X, Y, Z, translation; all in
        // the host's frame (MSM2 space).
        const std::string& h = a.at(2);
        msm2host::SwingSeed& s = g_armedSwing.seed;
        if (h.size() != 2 * sizeof s.data) throw std::runtime_error("swing_enter_swing: want 0x84 bytes of hex");
        if (a.size() != 23) throw std::runtime_error("swing_enter_swing: want ROW HEX P V FX FZ and 12 camera floats");
        for (size_t i = 0; i < sizeof s.data; ++i) s.data[i] = uint8_t(std::stoul(h.substr(2 * i, 2), nullptr, 16));
        s.pos = {f(a, 3), f(a, 4), f(a, 5)};
        s.vel = {f(a, 6), f(a, 7), f(a, 8)};
        s.forward = {f(a, 9), 0.0f, f(a, 10)};
        for (int r = 0; r < 4; ++r)
            s.camera.r[r] = {f(a, 11 + 3 * r), f(a, 12 + 3 * r), f(a, 13 + 3 * r), r == 3 ? 1.0f : 0.0f};
        g_armedSwing.row = n(a, 1);
        g_host.holdOff();
        reply(id, "ok", fmt("armed swing row=%d", g_armedSwing.row));
    } else if (c == "swing_enter_wallrun") {
        // ROW TMHEX FLAGS DIRHEX-or-- ANIM MINSPEED point3 normal3 pos3 vel3 FX FZ camera12, all in MSM2 space.
        // TMHEX is TM_TransitionWallRun's 0x420-byte 'tmf' dump (tm+0x700); DIRHEX is its optional 12-byte 'ovr'.
        // The recording's world hit is moved to the LS facade. TransitionWallRun builds the entry request;
        // OnEnter and every subsequent frame use the host's own wall run, probes, graph and camera.
        if (a.size() != 33) throw std::runtime_error("swing_enter_wallrun: want ROW TMHEX FLAGS DIRHEX ANIM MINSPEED P N pos vel FX FZ camera12");
        const std::string& hex = a.at(2);
        if (hex.size() != 2 * 0x420) throw std::runtime_error("swing_enter_wallrun: want 0x420 bytes of tmf hex");
        uint8_t tmf[0x420];
        for (size_t i = 0; i < sizeof tmf; ++i) tmf[i] = uint8_t(std::stoul(hex.substr(2 * i, 2), nullptr, 16));
        msm2host::WallRunSeed& s = g_armedWallRun.seed;
        auto& e = s.entry;
        auto load = [&](size_t off, auto& out) { std::memcpy(&out, tmf + off, sizeof out); };
        // Field offsets from wallrun.spec TM_TransitionWallRun, matching wallrun_replay's EntryInput overlay.
        load(0xc0, e.input.f7c0); load(0xd4, e.input.f7d4);
        load(0x84, e.input.dir); load(0xa8, e.input.vel);
        load(0, e.input.wall_dir); load(0x10, e.input.pos);
        load(0x40, e.input.cam_x); load(0x48, e.input.cam_z);
        load(0xe0, e.input.lane_angle); load(0xff, e.input.f7ff); load(0x102, e.input.f802);
        load(0x404, e.input.up_override); load(0x410, e.input.min_speed);
        e.input.g181c = 0.04f; e.input.g1820 = 0.02f;
        e.flags = uint32_t(std::stoul(a.at(3), nullptr, 0));
        e.anim = uint32_t(std::stoul(a.at(5), nullptr, 0));
        e.minSpeed = f(a, 6);
        e.hasDir = a.at(4) != "-";
        if (e.hasDir) {
            const std::string& dir = a.at(4);
            if (dir.size() != 2 * sizeof e.dir) throw std::runtime_error("swing_enter_wallrun: want 12 bytes of dir hex or -");
            auto* out = reinterpret_cast<uint8_t*>(&e.dir);
            for (size_t i = 0; i < sizeof e.dir; ++i) out[i] = uint8_t(std::stoul(dir.substr(2 * i, 2), nullptr, 16));
        }
        e.point = {f(a, 7), f(a, 8), f(a, 9)};
        e.normal = {f(a, 10), f(a, 11), f(a, 12)};
        s.pos = {f(a, 13), f(a, 14), f(a, 15)};
        s.vel = {f(a, 16), f(a, 17), f(a, 18)};
        s.forward = {f(a, 19), 0.0f, f(a, 20)};
        for (int r = 0; r < 4; ++r)
            s.camera.r[r] = {f(a, 21 + 3 * r), f(a, 22 + 3 * r), f(a, 23 + 3 * r), r == 3 ? 1.0f : 0.0f};
        g_armedWallRun.row = n(a, 1);
        g_host.holdOff();
        reply(id, "ok", fmt("armed wallrun row=%d", g_armedWallRun.row));
    } else if (c == "padscript_camera") {
        // padscript_camera ROW YAW PITCH: for the next padscript, turn the gameplay camera to world yaw YAW and pitch
        // PITCH (degrees, as GET_GAMEPLAY_CAM_ROT z, x) on the frame that reads ROW: GTA turns its camera by rate x
        // frame time, so a stick turn in the script lands elsewhere at every frame rate (sbs-20261002-091544: 121
        // deg, 160 in its dry run); the traversal's camera starts from this one
        g_armedCamera.row = n(a, 1);
        g_armedCamera.yaw = f(a, 2);
        g_armedCamera.pitch = f(a, 3);
        reply(id, "ok", fmt("armed row=%d yaw=%.2f pitch=%.2f", g_armedCamera.row, g_armedCamera.yaw, g_armedCamera.pitch));
    } else if (c == "swing_drop") {
        // swing_drop e ox oy oz: put the player at an offset in entity e's frame and enter traversal mode with e's
        // velocity, in the same frame
        Entity e = n(a, 1);
        V3 t = v3(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(e, f(a, 2), f(a, 3), f(a, 4)));
        V3 ev = v3(ENTITY::GET_ENTITY_VELOCITY(e));
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, t.x, t.y, t.z, false, false, false);
        float v[3] = {ev.x, ev.y, ev.z};
        g_host.forceEnter(v);
        reply(id, "ok", "pos=" + fmtv(t) + " vel=" + fmtv(ev) + " " + g_host.status());
    } else if (c == "velprobe") {
        // velprobe vx vy vz frames [clear] [nograv] [coords|hold]: set the player's velocity (GTA coordinates) every
        // frame for `frames` frames, ragdoll off as in traversal mode; clear: CLEAR_PED_TASKS first; nograv: ped and
        // entity gravity off; coords: also put the player where the velocity alone would have taken it; hold: put the
        // player back at the start every frame. Replies per frame "frame,in_air,falling,x,y,z,vx,vy,vz,dt" separated
        // by ';' (the position before that frame's command).
        V3 cmd{f(a, 1), f(a, 2), f(a, 3)};
        int frames = n(a, 4);
        auto has = [&](const char* o) { return std::find(a.begin() + 5, a.end(), o) != a.end(); };
        bool nograv = has("nograv"), coords = has("coords"), hold = has("hold");
        setRagdoll(false);
        if (has("clear")) TASK::CLEAR_PED_TASKS(p);
        if (nograv) {
            PED::SET_PED_GRAVITY(p, false);
            ENTITY::SET_ENTITY_HAS_GRAVITY(p, false);
        }
        V3 start = v3(ENTITY::GET_ENTITY_COORDS(p, true));
        auto log = std::make_shared<std::string>();
        auto k = std::make_shared<int>(0);
        auto elapsed = std::make_shared<float>(0.0f);
        g_tasks.push_back({id, [id, cmd, frames, nograv, coords, hold, start, log, k, elapsed]() {
                               Ped q = player();
                               V3 pos = v3(ENTITY::GET_ENTITY_COORDS(q, true)), vel = v3(ENTITY::GET_ENTITY_VELOCITY(q));
                               *log += fmt("%d,%d,%d,", MISC::GET_FRAME_COUNT(), ENTITY::IS_ENTITY_IN_AIR(q),
                                           PED::IS_PED_FALLING(q)) +
                                       fmtv(pos) + "," + fmtv(vel) + fmt(",%.4f;", MISC::GET_FRAME_TIME());
                               if (*k == frames) {
                                   if (nograv) {
                                       PED::SET_PED_GRAVITY(q, true);
                                       ENTITY::SET_ENTITY_HAS_GRAVITY(q, true);
                                   }
                                   setRagdoll(true);
                                   reply(id, "ok", *log);
                                   return true;
                               }
                               ++*k;
                               if (coords || hold) {
                                   float t = hold ? 0.0f : (*elapsed += MISC::GET_FRAME_TIME());
                                   ENTITY::SET_ENTITY_COORDS_NO_OFFSET(q, start.x + cmd.x * t, start.y + cmd.y * t,
                                                                       start.z + cmd.z * t, false, false, false);
                               }
                               ENTITY::SET_ENTITY_VELOCITY(q, cmd.x, cmd.y, cmd.z);
                               return false;
                           }});
    } else if (c == "relpos") {
        // relpos e: the player's position in entity e's frame, the player's and e's velocities
        Entity e = n(a, 1);
        V3 pp = v3(ENTITY::GET_ENTITY_COORDS(p, true));
        reply(id, "ok", "local=" + fmtv(v3(ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(e, pp.x, pp.y, pp.z))) +
                            " vel=" + fmtv(v3(ENTITY::GET_ENTITY_VELOCITY(p))) +
                            " evel=" + fmtv(v3(ENTITY::GET_ENTITY_VELOCITY(e))) +
                            fmt(" ragdoll=%d attached=%d", PED::IS_PED_RAGDOLL(p), ENTITY::IS_ENTITY_ATTACHED(p)));
    } else if (c == "road") {
        // road x y z: closest main-road vehicle node and its heading
        Vector3 pos;
        float h = 0;
        BOOL ok = PATH::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(f(a, 1), f(a, 2), f(a, 3), &pos, &h, 0, 3.0f, 0);
        if (!ok) throw std::runtime_error("no road node");
        reply(id, "ok", "pos=" + fmtv(v3(pos)) + fmt(" heading=%.3f", h));
    } else if (c == "peds") {
        // peds r: handle:type:x,y,z;... of peds (not the player) within r metres
        float r = f(a, 1);
        V3 pos = v3(ENTITY::GET_ENTITY_COORDS(p, true));
        int arr[1024];
        int cnt = shv::worldGetAllPeds(arr, 1024);
        std::string s;
        for (int i = 0; i < cnt; ++i) {
            if (arr[i] == p) continue;
            V3 q = v3(ENTITY::GET_ENTITY_COORDS(arr[i], true));
            if (len(q - pos) > r) continue;
            s += fmt("%d:%d:%s;", arr[i], PED::GET_PED_TYPE(arr[i]), fmtv(q).c_str());
        }
        reply(id, "ok", s);
    } else if (c == "portcheck") {
        // msm2port self-test with the game MXCSR (as the host runs port code) and with GTA's own
        unsigned host = simd::getcsr(), inside;
        msm2host::SelfTest game, plain = msm2host::portSelfTest();
        {
            msm2host::GameMxcsr guard;
            inside = simd::getcsr();
            game = msm2host::portSelfTest();
        }
        reply(id, "ok", fmt("mxcsr_host=0x%04X mxcsr_port=0x%04X mxcsr_after=0x%04X game: ", host, inside, simd::getcsr()) +
                            game.str() + " host: " + plain.str());
    } else if (c == "padread") {
        // pad as the host reads it this frame (after injection)
        msm2host::Pad pad = msm2host::readPad();
        reply(id, "ok", fmt("rt=%.3f lt=%.3f lx=%.3f ly=%.3f rx=%.3f ry=%.3f buttons=0x%04X ulx=%.4f urx=%.4f urt=%.4f",
                            pad.rt, pad.lt, pad.lx, pad.ly, pad.rx, pad.ry, pad.buttons,
                            PAD::GET_DISABLED_CONTROL_UNBOUND_NORMAL(0, 30),
                            PAD::GET_DISABLED_CONTROL_UNBOUND_NORMAL(0, 1),
                            PAD::GET_DISABLED_CONTROL_UNBOUND_NORMAL(0, 24)));
    } else if (c == "attachdb") {
        // attachdb x y z r: port/attach VolumeDatabase query (cap 0x600) vs a brute-force scan
        using namespace msm2host;
        Vec3 q = toMsm2({f(a, 1), f(a, 2), f(a, 3)});
        g_host.world().beginFrame(q, 150.0f, p);
        GtaVolumeDatabase db(g_host.world());
        std::vector<const msm2::attach::SwingVolume*> out(0x600);
        float qc[3] = {q.x, q.y, q.z};
        int cnt = db.query(qc, f(a, 4), out.data(), 0x600);
        bool ordered = std::is_sorted(out.begin(), out.begin() + cnt, [](const auto* x, const auto* y) {
            return g_host.world().storageIndex(reinterpret_cast<const tsvol::Record*>(x)) <
                   g_host.world().storageIndex(reinterpret_cast<const tsvol::Record*>(y));
        });
        reply(id, "ok", fmt("query=%d brute=%zu ordered=%d", cnt, g_host.world().spheresBrute(q, f(a, 4)), ordered));
    } else if (c == "hostcapsule" || c == "hostoverlap") {
        // hostcapsule ax ay az bx by bz r mx my mz | hostoverlap x y z r (GTA coordinates): the host World's capsule
        // cast and overlap (map collision from the engine cache)
        using namespace msm2host;
        auto at = [&](int i) { return toMsm2({f(a, i), f(a, i + 1), f(a, i + 2)}); };
        auto hit = [](const RayHit& h) {
            GVec hp = toGta(h.pos), hn = toGta(h.normal);
            return fmt("pos=%.4f,%.4f,%.4f normal=%.4f,%.4f,%.4f dist=%.5f", hp.x, hp.y, hp.z, hn.x, hn.y, hn.z, h.dist);
        };
        if (c == "hostcapsule") {
            RayHit h;
            bool any = g_host.world().capsuleCast(at(1), at(4), f(a, 7), at(8), h);
            reply(id, "ok", any ? "hit=1 " + hit(h) : std::string("hit=0"));
        } else {
            std::vector<RayHit> out;
            g_host.world().overlap(at(1), f(a, 4), out);
            std::string s = fmt("n=%d", static_cast<int>(out.size()));
            for (const RayHit& h : out) s += " | " + hit(h);
            reply(id, "ok", s);
        }
    } else if (c == "hostray" || c == "gather") {
        // hostray x1 y1 z1 x2 y2 z2 | gather x y z r (GTA coordinates): the host World's queries
        using namespace msm2host;
        Vec3 q = toMsm2({f(a, 1), f(a, 2), f(a, 3)});
        g_host.world().beginFrame(q, 150.0f, p);
        if (c == "hostray") {
            RayHit h;
            Vec3 e = toMsm2({f(a, 4), f(a, 5), f(a, 6)});
            if (!g_host.world().ray(q, e, h)) {
                reply(id, "ok", "hit=0");
            } else {
                GVec hp = toGta(h.pos), hn = toGta(h.normal);
                reply(id, "ok", fmt("hit=1 pos=%.3f,%.3f,%.3f normal=%.3f,%.3f,%.3f dist=%.3f entity=%d vehicle=%d", hp.x,
                                    hp.y, hp.z, hn.x, hn.y, hn.z, h.dist, h.entity, h.vehicle));
            }
        } else {
            std::vector<Volume> vols;
            g_host.world().gather(q, f(a, 4), vols);
            int veh = 0;
            for (const Volume& v : vols) veh += v.entity != 0;
            reply(id, "ok", fmt("static=%d vehicle=%d", static_cast<int>(vols.size()) - veh, veh));
        }
    } else if (c == "native") {
        reply(id, "ok", callNative(a));
    } else if (c == "stall") {
        // stall MS: hold the script fiber (GTA's main thread) MS ms; over 3 s the plugin writes a hang dump (hangwatch)
        Sleep(static_cast<DWORD>(n(a, 1)));
        reply(id, "ok", "");
    } else if (c == "reload") {
        g_reload = true;
        reply(id, "ok", "reloading");
    } else {
        reply(id, "err", "unknown command " + c);
    }
}

void pollCommands() {
    if (!g_hasCtl) return;
    FILE* in = fopen((g_dir + "\\in.txt").c_str(), "rb");
    if (!in) return;
    fseek(in, 0, SEEK_END);
    long size = ftell(in);
    if (size <= g_inOffset) {
        fclose(in);
        return;
    }
    std::string buf(size - g_inOffset, '\0');
    fseek(in, g_inOffset, SEEK_SET);
    buf.resize(fread(buf.data(), 1, buf.size(), in));
    fclose(in);
    size_t last = buf.rfind('\n');
    if (last == std::string::npos) return;
    g_inOffset += static_cast<long>(last + 1);
    std::istringstream lines(buf.substr(0, last));
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream ts(line);
        long id = 0;
        ts >> id;
        std::vector<std::string> args;
        for (std::string t; ts >> t;) args.push_back(t);
        if (args.empty()) continue;
        try {
            handle(id, args);
        } catch (const std::exception& e) {
            reply(id, "err", std::string("exception ") + e.what());
        }
    }
}

std::string toWinPath(const std::string& raw) {
    std::string p = raw;
    if (!p.empty() && p[0] == '/') p = "Z:" + p;
    std::replace(p.begin(), p.end(), '/', '\\');
    return p;
}

std::string exeDir() {
    char exe[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, exe, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return ".";
    std::string p(exe, n);
    size_t sep = p.find_last_of("\\/");
    return sep == std::string::npos ? "." : p.substr(0, sep);
}

void writeErrorFile(const std::string& msg) {
    if (FILE* e = fopen("TrevorSwing.error.txt", "wb")) {
        fprintf(e, "%s\n", msg.c_str());
        fclose(e);
    }
}

void initChannel(const std::string& releaseLogDir) {
    const char* dir = getenv("TREVORSWING_CTL");
    if (dir && dir[0]) {
        g_hasCtl = true;
        g_dir = toWinPath(dir);
        g_out = fopen((g_dir + "\\out.txt").c_str(), "ab");
        if (!g_out) {
            writeErrorFile("cannot open " + g_dir + "\\out.txt");
            std::abort();
        }
        // Commands written before this plugin loaded belong to a previous run.
        if (FILE* in = fopen((g_dir + "\\in.txt").c_str(), "rb")) {
            fseek(in, 0, SEEK_END);
            g_inOffset = ftell(in);
            fclose(in);
        }
    } else {
        g_hasCtl = false;
        g_dir = releaseLogDir;
        CreateDirectoryA(g_dir.c_str(), nullptr);
        g_out = fopen((g_dir + "\\TrevorSwing.log").c_str(), "ab");
    }
}

// A hardware fault in the script fiber ends GTA with no message. This writes the fault and the unwound stack as
// offsets into this DLL (gta/harness/fault_sym.py names them) before GTA's own handling ends the process.
// Live play (g_play) survives a fault in this DLL's code on the script thread and an abort() / assert (the ported code's "not hosted" paths) the same way an exception does
// (docs/log/claude-robust.md): the handler redirects the thread to faultJump, which jumps back into guarded() below the tick (no destructor of the failed frames runs; the
// host rebuilds everything the failed frame could have left half done, Host::recover), and core_tick hands Trevor back to GTA.
uintptr_t g_coreBase = 0, g_coreEnd = 0;
PVOID g_faultHandler = nullptr;
void* g_jump[5];                       // __builtin_setjmp buffer of guarded()
volatile bool g_jumpArmed = false;     // guarded() is on the stack
DWORD g_scriptThread = 0;              // the thread guarded() runs on: faults on other threads (audio) are not recoverable
char g_faultWhat[480] = "";            // what left the tick (set by the handlers)

bool inCore(DWORD64 a) { return a >= g_coreBase && a < g_coreEnd; }

[[noreturn]] __attribute__((noinline)) void faultJump() { __builtin_longjmp(g_jump, 1); }

bool recoverableHere() { return g_play && g_jumpArmed && GetCurrentThreadId() == g_scriptThread; }

LONG CALLBACK onFault(EXCEPTION_POINTERS* ep) {
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_STACK_OVERFLOW:
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_PRIV_INSTRUCTION:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
        case 0xC0000409:  // STATUS_STACK_BUFFER_OVERRUN (__fastfail)
            break;
        default:
            return EXCEPTION_CONTINUE_SEARCH;
    }
    CONTEXT ctx = *ep->ContextRecord;
    bool fatal = inCore(ctx.Rip) || code == EXCEPTION_STACK_OVERFLOW;
    char stack[400];
    int n = 0;
    bool coreFrame = false;
    for (int i = 0; i < 24 && ctx.Rip && n < static_cast<int>(sizeof stack) - 24; ++i) {
        coreFrame |= inCore(ctx.Rip);
        n += inCore(ctx.Rip) ? snprintf(stack + n, sizeof stack - n, "%llx,", ctx.Rip - g_coreBase)
                             : snprintf(stack + n, sizeof stack - n, "?,");
        DWORD64 imageBase;
        PRUNTIME_FUNCTION fe = RtlLookupFunctionEntry(ctx.Rip, &imageBase, nullptr);
        if (!fe) {
            ctx.Rip = *reinterpret_cast<DWORD64*>(ctx.Rsp);
            ctx.Rsp += 8;
            continue;
        }
        PVOID handlerData;
        DWORD64 frame;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, ctx.Rip, fe, &ctx, &handlerData, &frame, nullptr);
    }
    if (!fatal && !coreFrame) return EXCEPTION_CONTINUE_SEARCH;
    // A fault in GTA code under one of our native calls may be handled by GTA, so it is reported but not fatal.
    char rip[160];
    if (inCore(ep->ContextRecord->Rip))
        snprintf(rip, sizeof rip, "core+0x%llx", ep->ContextRecord->Rip - g_coreBase);
    else
        hangwatch::name(ep->ContextRecord->Rip, rip, sizeof rip);
    // In this DLL's code, or in the C / C++ runtime called from it (a bad pointer given to strlen is ours); not in GTA's own code under a native, which may handle it.
    const bool ours = inCore(ep->ContextRecord->Rip) || (coreFrame && (strstr(rip, "ucrtbase") || strstr(rip, "msvcrt") || strstr(rip, "libstdc++") || strstr(rip, "libgcc")));
    const bool recover = code != EXCEPTION_STACK_OVERFLOW && ours && recoverableHere();
    if (g_out) {
        fprintf(g_out, "0 evt %s code=0x%08lX rip=%s addr=0x%llx stack=%s\n", recover ? "fault_handback" : fatal ? "fatal fault" : "fault_outside", code, rip,
                ep->ExceptionRecord->NumberParameters > 1 ? ep->ExceptionRecord->ExceptionInformation[1] : 0ull, stack);
        fflush(g_out);
    }
    flushLog();
    if (!recover) return EXCEPTION_CONTINUE_SEARCH;
    snprintf(g_faultWhat, sizeof g_faultWhat, "hardware fault code=0x%08lX rip=%s addr=0x%llx stack=%s", code, rip,
             ep->ExceptionRecord->NumberParameters > 1 ? ep->ExceptionRecord->ExceptionInformation[1] : 0ull, stack);
    g_jumpArmed = false;
    ep->ContextRecord->Rsp = ((ep->ContextRecord->Rsp - 0x1000) & ~0xFull) - 8;  // below anything the faulting frames use, as at a function's entry
    ep->ContextRecord->Rip = reinterpret_cast<DWORD64>(&faultJump);
    return EXCEPTION_CONTINUE_EXECUTION;
}

// abort(), assert() and the CRT's fatal paths (the ported code's unreached cases: std::abort in port/) raise SIGABRT on the calling thread: in live play that leaves the tick
// like a fault; otherwise the default (the process ends).
void onAbort(int) {
    if (recoverableHere()) {
        void* frames[16];
        const USHORT count = CaptureStackBackTrace(0, 16, frames, nullptr);
        int n = snprintf(g_faultWhat, sizeof g_faultWhat, "abort() or a failed assert, stack=");
        for (USHORT i = 0; i < count && n < static_cast<int>(sizeof g_faultWhat) - 24; ++i) {
            const auto a = reinterpret_cast<uintptr_t>(frames[i]);
            n += a >= g_coreBase && a < g_coreEnd ? snprintf(g_faultWhat + n, sizeof g_faultWhat - n, "%llx,", static_cast<unsigned long long>(a - g_coreBase))
                                                  : snprintf(g_faultWhat + n, sizeof g_faultWhat - n, "?,");
        }
        if (g_out) {
            fprintf(g_out, "0 evt fault_handback abort %s\n", g_faultWhat);
            fflush(g_out);
        }
        flushLog();
        g_jumpArmed = false;
        faultJump();
    }
    signal(SIGABRT, SIG_DFL);
    raise(SIGABRT);
}

// assert() of the ported code (its "not hosted" cases): the CRT's own `_assert` ends the process, so the plugin defines it (mingw's assert.h declares it plain, not as an import):
// a live-play assert leaves the tick like an abort(), with its text, file and line in the report.
[[noreturn]] void failAssert(const char* expression, const char* file, unsigned line) {
    snprintf(g_faultWhat, sizeof g_faultWhat, "assert(%.200s) failed at %.160s:%u", expression, file, line);
    fprintf(stderr, "TrevorSwing: %s\n", g_faultWhat);
    if (recoverableHere()) {
        if (g_out) {
            fprintf(g_out, "0 evt fault_handback %s\n", g_faultWhat);
            fflush(g_out);
        }
        flushLog();
        g_jumpArmed = false;
        faultJump();
    }
    if (g_out) {
        fprintf(g_out, "0 evt fatal assert %s\n", g_faultWhat);
        fflush(g_out);
    }
    flushLog();
    std::abort();
}

void installFaultHandler() {
    HMODULE m;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&onFault), &m);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(m);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(reinterpret_cast<char*>(m) + dos->e_lfanew);
    g_coreBase = reinterpret_cast<uintptr_t>(m);
    g_coreEnd = g_coreBase + nt->OptionalHeader.SizeOfImage;
    g_faultHandler = AddVectoredExceptionHandler(1, onFault);
    // A failed assert or abort() must not open a message box (it would freeze the script thread): the CRT writes to stderr and raises SIGABRT.
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    signal(SIGABRT, onAbort);
}

}  // namespace

extern "C" [[noreturn]] void __cdecl _assert(const char* expression, const char* file, unsigned line) { failAssert(expression, file, line); }

// The game's exit. ExitProcess ends every other thread first (the sound engine's and the core's workers among them, wherever they stand) and then runs
// each DLL's detach on the thread that is left. The core's static destructors wait for those threads (the sound engine's shutdown, the workers' joins), which
// no longer exist: the wait never ends and the game stays "exiting" with its window open (the user, 2026-10-14: "closing gta doesn't close it fully ...
// stuck on exiting"; reproduced headless: the main thread gone, one thread left in a wait). The process is ending: end it here, before the destructors.
// A hot reload (FreeLibrary, reserved == nullptr) still runs them with every thread alive.
extern "C" BOOL APIENTRY DllMain(HMODULE, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_DETACH && reserved) TerminateProcess(GetCurrentProcess(), 0);
    return TRUE;
}

// Called by the TrevorSwing.asi stub from its script fiber.
extern "C" __declspec(dllexport) void core_init() {
    shv::load();
    const std::string gameDir = exeDir();
    g_iniPath = gameDir + "\\TrevorSwing.ini";
    const bool hasCtlEnv = getenv("TREVORSWING_CTL") != nullptr && getenv("TREVORSWING_CTL")[0] != '\0';
    g_play = !hasCtlEnv || (getenv("TREVORSWING_PLAY") != nullptr);
    if (g_play) {
        try {
            g_settings.load(g_iniPath);
        } catch (const std::exception& e) {
            writeErrorFile(std::string("init_error ") + e.what());
            std::abort();
        }
    }
    const std::string dataDir = g_settings.dataDir.empty() ? (gameDir + "\\TrevorSwing") : toWinPath(g_settings.dataDir);
    initChannel(dataDir + "\\logs");
    installFaultHandler();
    g_trevor = MISC::GET_HASH_KEY("player_two");
    g_michael = MISC::GET_HASH_KEY("player_zero");
    g_franklin = MISC::GET_HASH_KEY("player_one");
    try {
        auto envOr = [](const char* var, const std::string& fallback) {
            if (const char* v = getenv(var); v && v[0]) return toWinPath(v);
            return fallback;
        };
        const std::string volumes = envOr("TREVORSWING_VOLUMES", dataDir + "\\volumes.tsvol");
        const std::string ledgepaths = envOr("TREVORSWING_LEDGEPATHS", dataDir + "\\ledgepaths.tslp");
        const std::string tuning = envOr("TREVORSWING_TUNING", dataDir + "\\tuning\\high_swings.tst");
        const std::string animgraph = envOr("TREVORSWING_ANIMGRAPH", dataDir + "\\anim\\graph");
        const std::string engineCache = envOr("TREVORSWING_ENGINE_CACHE", dataDir + "\\cache");
        const std::string msm2 = envOr("TREVORSWING_MSM2", g_settings.msm2Dir.empty() ? std::string() : toWinPath(g_settings.msm2Dir));
        if (msm2.empty())
            throw std::runtime_error("msm2_dir is not set in TrevorSwing.ini (and TREVORSWING_MSM2 is unset)");
        // TrevorSwingExeTls.dll lives next to the core (dataDir in release, or TREVORSWING_CORE's dir in harness mode).
        std::string exeTls = dataDir + "\\TrevorSwingExeTls.dll";
        if (const char* coreEnv = getenv("TREVORSWING_CORE"); coreEnv && coreEnv[0]) {
            const std::string core = toWinPath(coreEnv);
            exeTls = core.substr(0, core.find_last_of('\\') + 1) + "TrevorSwingExeTls.dll";
        }
        g_host.init(volumes, ledgepaths, tuning, animgraph, engineCache, msm2, exeTls, g_dir + "\\wwise.log");
    } catch (const std::exception& e) {
        writeErrorFile(std::string("init_error ") + e.what());
        reply(0, "evt", std::string("init_error ") + e.what());
        std::abort();
    }
    if (g_play) applySettings();
    // The hang dump suspends and walks every thread. With GTA paused (pause menu, map) scripts stop ticking, it fires,
    // and unwinding a running thread can fault the game. Harness sessions only, never live play.
    if (!g_play) hangwatch::start(g_dir + "\\hang.txt");
    reply(0, "evt", fmt("started frame=%d version=%d play=%d", MISC::GET_FRAME_COUNT(), shv::getGameVersion(), g_play));
}

namespace {

// Test hook (ctl `inject <kind>`, docs/log/claude-robust.md): makes the next tick fail the way real failures do, just before the host runs.
void injectNow() {
    const std::string kind = std::exchange(g_faultKind, {});
    if (kind.empty()) return;
    if (kind == "throw") throw std::runtime_error("injected exception");
    if (kind == "logic") throw std::logic_error("injected logic_error (a case the host does not host)");
    if (kind == "unknown") throw 7;
    if (kind == "abort") std::abort();
    if (kind == "assert") assert(kind.empty() && "injected assert");
    if (kind == "segv") *g_nullPtr = 1;
    if (kind == "ud2") __builtin_trap();
    if (kind == "recover") g_failRecover = true, throw std::runtime_error("injected exception, and its recovery fails");
}

// One frame of the plugin. An exception must not leave the script fiber (core_tick catches it).
void tickBody() {
    traceBones("start");
    pollCommands();
    for (size_t i = 0; i < g_tasks.size();) {
        if (g_tasks[i].poll())
            g_tasks.erase(g_tasks.begin() + static_cast<long>(i));
        else
            ++i;
    }
    msm2host::answers::frame(static_cast<uint32_t>(MISC::GET_FRAME_COUNT()));
    menuTick();
    injectNow();
    g_host.tick();
    squareTick();
    hitTick();
    for (const std::string& e : g_host.takeThreatEvents()) reply(0, "evt", "threat " + e);
    for (const std::string& e : msm2host::takeWamStarts()) reply(0, "evt", fmt("wam_start frame=%d %s", MISC::GET_FRAME_COUNT(), e.c_str()));
    if (!g_host.notice.empty()) {
        reply(0, "evt", fmt("notice frame=%d %s", MISC::GET_FRAME_COUNT(), g_host.notice.c_str()));
        if (g_play && g_settings.notices) showNotice(g_host.notice);
        g_host.notice.clear();
    }
    noticeTick();
    drawTick();
    if (!g_hud) {
        HUD::HIDE_HUD_AND_RADAR_THIS_FRAME();
        HUD::THEFEED_HIDE_THIS_FRAME();
        HUD::HIDE_HELP_TEXT_THIS_FRAME();
    }
    freezeTick();
    camOrbitTick();
    logTick();
    traceBones("end");
    traceStairs();
}

// Runs fn below a __builtin_setjmp: true when a hardware fault or an abort() in this DLL's code left it (g_faultWhat), false when it returned. Exceptions pass through.
__attribute__((noinline)) bool guarded(void (*fn)()) {
    g_scriptThread = GetCurrentThreadId();
    const unsigned csr = simd::getcsr();
    if (__builtin_setjmp(g_jump) == 0) {
        g_jumpArmed = true;
        fn();
        g_jumpArmed = false;
        return false;
    }
    g_jumpArmed = false;
    simd::setcsr(csr);  // the failed frame may have been inside GameMxcsr
    return true;
}

// The state the failed tick leaves for the log: the host's last hosted state, or "gta".
const char* hostedState() { return g_host.active() && g_host.last().out.state ? g_host.last().out.state : "gta"; }

// Trevor back to GTA when the host itself cannot do it (its recovery failed): control on, thawed, script cameras off, time scale 1; the mod stays off for the session.
void emergencyHandBack() {
    const Ped p = PLAYER::PLAYER_PED_ID();
    g_host.enabled = false;
    ENTITY::FREEZE_ENTITY_POSITION(p, false);
    PLAYER::SET_PLAYER_CONTROL(PLAYER::PLAYER_ID(), true, 0);
    PED::SET_PED_CAN_RAGDOLL(p, true);
    CAMERA::RENDER_SCRIPT_CAMS(false, false, 0, true, false, 0);
    MISC::SET_TIME_SCALE(1.0f);
    PAD::STOP_CONTROL_SHAKE(0);
}

void recoverBody() {
    if (std::exchange(g_failRecover, false)) throw std::runtime_error("injected failure of the recovery");
    g_host.recover(g_recoverPause);
}

}  // namespace

// An exception must not leave the script fiber: it would abort GTA with no message.
extern "C" __declspec(dllexport) int core_tick() {
    hangwatch::beat();
    bool failed = false;
    std::string what;
    const char* state = "gta";
    try {
        if (guarded(tickBody)) failed = true, what = g_faultWhat;
    } catch (const std::exception& e) {
        failed = true, what = e.what();
    } catch (...) {
        failed = true, what = "an exception that is not a std::exception";
    }
    g_jumpArmed = false;
    if (failed) {
        state = hostedState();
        reply(0, "evt", fmt("%s frame=%d state=%s %s", g_play ? "fatal_handback" : "fatal", MISC::GET_FRAME_COUNT(), state, what.c_str()));
        flushLog();
        if (!g_play) std::abort();
        // Fatals within two minutes of each other make the pause longer (3, 10, 30, 60 s): a failure that repeats on every entry costs the player a rebuild now and then, not a
        // hand-back loop.
        const long long now = time(nullptr);
        g_recoverPause = msm2host::RecoverPause(g_fatalTimes, now);
        const bool giveUp = msm2host::GiveUp(g_fatalTimes);
        bool recovered = false;
        std::string again;
        try {
            if (guarded(recoverBody))
                again = g_faultWhat;
            else
                recovered = true;
        } catch (const std::exception& e) {
            again = e.what();
        } catch (...) {
            again = "an exception that is not a std::exception";
        }
        g_jumpArmed = false;
        if (recovered && giveUp) {
            reply(0, "evt", fmt("fatal_handback frame=%d six failures within two minutes (the mod is off until the game restarts)", MISC::GET_FRAME_COUNT()));
            guarded(+[] { emergencyHandBack(); });
            g_jumpArmed = false;
        }
        if (!recovered) {
            reply(0, "evt", fmt("fatal_handback frame=%d recover failed (the mod is off until the game restarts): %s", MISC::GET_FRAME_COUNT(), again.c_str()));
            guarded(+[] { emergencyHandBack(); });
            g_jumpArmed = false;
        }
        // The session's fatals outlive the next launch (play.sh empties out.txt).
        if (FILE* f = fopen((g_dir + "\\play_fatals.txt").c_str(), "ab")) {
            fprintf(f, "%lld frame=%d state=%s %s%s%s\n", now, MISC::GET_FRAME_COUNT(), state, what.c_str(), recovered ? "" : " | recover failed: ", recovered ? "" : again.c_str());
            fclose(f);
        }
        if (g_settings.notices)
            showNotice(giveUp ? fmt("TrevorSwing failed six times in two minutes and is off until the game restarts (GTA has control). Last: %s", what.substr(0, 200).c_str()) : recovered ? fmt("TrevorSwing error in %s (GTA has control, swinging is back in %.0f s): %s", state, g_recoverPause, what.substr(0, 200).c_str())
                                 : fmt("TrevorSwing error in %s and its recovery failed: the mod is off until the game restarts. %s", state, what.substr(0, 200).c_str()));
    }
    return g_reload;
}

extern "C" __declspec(dllexport) void core_shutdown() {
    hangwatch::stop();
    RemoveVectoredExceptionHandler(g_faultHandler);
    g_host.shutdown();
    if (g_cam) {
        CAMERA::RENDER_SCRIPT_CAMS(false, false, 0, true, false, 0);
        CAMERA::DESTROY_CAM(g_cam, false);
    }
    closeLog();
    if (g_out) fclose(g_out);
}
