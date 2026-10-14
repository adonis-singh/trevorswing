// tse_game: the standalone engine's game loop, headless and scripted for now.
//   tse_game <cache> <ipl_active.txt> <volumes.tsvol> <pad> <out_dir> x y z heading --gta <GTA dir> --msm2 <MSM2 dir>
//            --tuning <.tst> --anim-graph <data/anim/graph> [--frames-every N] [--frames-from ROW] [--cond 1300_EXTRASUNNY] [--audio <export dir>]
//            [--enter-jump ROW HEX FX FZ] [--enter-perch ROW IDLE] [--initanim-rng STATES] [--camera RX RZ]
//            [--camera-idle S] [--actor-load 1] [--hero peter|miles] [--suit-choice FILE] [--answers <file>]
//            [--perks SPEC]  (the host's traversal perks, msm2host::PerkSet::parse: the play build runs save,WingsuitDrag)
// --suit-choice uses SuitMenu's saved hero/suit/variant format without changing the live menu preference.
// --actor-load 1 runs MSM2's own asset startup toward the loaded hero Actor and stops at its first unported call.
// --gta is the player's GTA V Enhanced directory: its exe's data sections are mapped at boot (tse::mapGtaImage) for
// the translated GTA systems, whose timers there (tse::timer) advance once per frame. --msm2 is the player's Marvel's
// Spider-Man 2 install, whose hero rig and clips the hero graph's pose runs on.
// Replays a harness pad script (harness/pads/*.pad: frames buttons lt rt lx ly rx ry [dt]) at 60 Hz; the traversal
// steps with the row's MSM2 dt when the script has one. --enter-jump is the plugin's swing_enter_jump: HeroStateJump
// with this 0xb0-byte request (FallData, MSM2 space) on row ROW, the hero facing (FX, 0, FZ), and no ground jump of
// the ped's own before it.
// --enter-perch starts HeroStateBeamIdle on row ROW on the LS point perch closest to the ped (the perched openings),
// the camera's Follower IDLE seconds after MSM2's last camera input (Seed::perchCameraIdle), as swing_enter_perch.
// --enter-swing ROW HEX PX PY PZ VX VY VZ FX FZ C0..C11 matches swing_enter_swing: 0x84-byte SwingEnterData,
// recorded feet/velocity/forward and camera XYZ rows in MSM2 space at the GTA spot. The shown segment starts there.
// --enter-wallrun ROW TMHEX FLAGS DIRHEX ANIM MINSPEED point3 normal3 pos3 vel3 FX FZ camera12 matches
// swing_enter_wallrun: the recorded TransitionWallRun input and its hit, turned into the host frame.
// --seed-graph CLASS TIME NV NT [VARHASH TYPE BITS]*NV [TAGHASH VALUE]*NT matches swing_seed_graph;
// the scripted entry consumes this recorded predecessor pose once. TYPE is 0=int or 1=float.
// --seed-swing-camera HEX restores local numeric SwingCam history from its first pre-update (776B).
// --seed-follow-turn YAW PITCH additionally restores its Follower's pre-update angular speeds (rad/s).
// --seed-swing-tracker HEX matches swing_seed_swing_tracker: the prior-frame trk_update post1920B image.
// Only pointer-free momentum/setup/exertion/flags seed the first Swing; all subsequent updates run the port.
// --initanim-rng is the plugin's initanim_rng: MSM2's RNG state at each swing InitAnim (GraphSwingAnim::initAnimRng).
// --camera-idle: seconds since the player last turned the camera before row 0 (Seed::cameraIdle; default 0).
// --camera points the follow camera stand-in along GTA's camera rotation (order 2) until the traversal's camera takes over. The player ped starts
// at the GTA position (ped origin). As the GTA plugin's host does (gta/plugin/src/msm2host/host.cpp), MSM2 mode
// starts on the first frame no scripted entry waits for: the ported traversal (msm2host::makePorted, tuning from
// gta/plugin/tools/tuning.py) in MSM2's Idle on the ground, else its Fall, and it keeps the hero. Writes <out_dir>/frames.csv and, every N
// frames, <out_dir>/frames/NNNNN.png rendered from the active camera with the selected native hero/suit.
// Native graph current/prior entity poses feed the renderer; native_pose.csv records that source.
// --cond sets the clock and
// weather as the harness's `time` and `weather` commands do in GTA; the ported clock, weather and wind
// (tse::ambient::Ambient, tse::wind) then run every frame, on the player as GTA's code reads it (tse::GtaPlayer). --audio (an audiotool export, data/engine/audio/rel) runs GTA's ambient audio entity
// (tse::audio::AmbientAudio) on the camera after them and writes the sounds it starts and drops to <out_dir>/ambient.csv.
// --answers logs the answers the traversal gives the ported code per pad row (msm2host/answers.h, tests/host/answer_diff).
#include <cstdio>
#include <algorithm>
#include <bit>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "answers.h"
#include "game.h"
#include "padfile.h"
#include "perks.h"
#include "msm2/animgraph.h"
#include "msm2/pose.h"
#include "msm2/suit_pose.h"
#include "tse/gta_image.h"
#include "tse/simd.h"

using namespace tse;
namespace mh = msm2host;

namespace {

void textCell(FILE* csv, const char* text) {
    std::fputc(',', csv);
    if (!text) return;
    std::fputc('"', csv);
    for (; *text; ++text) {
        if (*text == '"') std::fputc('"', csv);
        std::fputc(*text, csv);
    }
    std::fputc('"', csv);
}

void matrixHeader(FILE* csv, const char* prefix, int rows = 4, int cols = 4) {
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) std::fprintf(csv, ",%s_m%d%d", prefix, r, c);
}

void matrixCells(FILE* csv, const float* matrix) {
    for (int i = 0; i < 16; ++i) {
        if (matrix) std::fprintf(csv, ",%.9g", matrix[i]);
        else std::fputc(',', csv);
    }
}

uint64_t partPoseHash(std::span<const msm2::pose::Matrix> matrices) {
    uint64_t hash = 14695981039346656037ull;
    for (const auto& matrix : matrices)
        for (const auto& row : matrix.m)
            for (float value : row) {
                const uint32_t bits = std::bit_cast<uint32_t>(value);
                for (int byte = 0; byte < 4; ++byte) hash = (hash ^ ((bits >> (byte * 8)) & 255)) * 1099511628211ull;
            }
    return hash;
}

void nativePoseRows(FILE* csv, size_t frame, const char* sample, const msm2::pose::Pose* pose) {
    if (!pose) return;
    if (pose->local.size() != pose->hashes.size() || pose->model.size() != pose->hashes.size() ||
        pose->mask.size() != pose->hashes.size()) fatal("native pose diagnostic: inconsistent joint arrays");
    for (size_t j = 0; j < pose->hashes.size(); ++j) {
        std::fprintf(csv, "%zu,%s,%zu,0x%08x,%u,0x%04x", frame, sample, j, pose->hashes[j], pose->mask[j], pose->flags);
        for (const float* words : {pose->local[j].scale, pose->local[j].rot, pose->local[j].trans})
            for (int i = 0; i < 4; ++i) std::fprintf(csv, ",%.9g", words[i]);
        matrixCells(csv, &pose->model[j].m[0][0]);
        std::fputc('\n', csv);
    }
}

}  // namespace

int main(int argc, char** argv) {
    simd::setcsr(kGtaMxcsr);
    if (argc < 18)
        fatal("usage: tse_game <cache> <ipl_active.txt> <volumes.tsvol> <pad> <out_dir> x y z heading --gta <dir> --msm2 <dir> --tuning <.tst> "
              "--anim-graph <dir> [--frames-every N] [--frames-from ROW] [--cond HHMM_WEATHER] [--audio <export dir>] [--enter-jump ROW HEX FX FZ] [--enter-perch ROW IDLE] "
              "[--enter-swing ROW HEX P V FX FZ C0..C11] [--enter-wallrun ROW TMHEX FLAGS DIRHEX ANIM MINSPEED point3 normal3 pos3 vel3 FX FZ camera12] "
              "[--seed-graph CLASS TIME NV NT VARS TAGS] [--seed-swing-tracker HEX] [--seed-swing-camera HEX] [--seed-follow-turn YAW PITCH] "
              "[--initanim-rng STATES] [--camera RX RZ] [--camera-idle S] [--actor-load 1] [--hero peter|miles] [--suit-choice FILE] [--answers <file>]");
    GameSetup setup;
    setup.cache = argv[1], setup.iplActive = argv[2], setup.volumes = argv[3];
    setup.pos = {std::stof(argv[6]), std::stof(argv[7]), std::stof(argv[8])};
    setup.heading = std::stof(argv[9]);
    setup.cond.hour = 13, setup.cond.minute = 0, setup.cond.weather = "EXTRASUNNY";
    const std::string outDir = argv[5];
    int every = 0, framesFrom = 0, jumpRow = -1, perchRow = -1, swingRow = -1, wallRunRow = -1;
    uint8_t jumpReq[0xb0];
    uint8_t swingReq[0x84];
    Game::Enter jump{jumpReq}, perch{nullptr, {}, true};
    Game::Enter swing;
    swing.swing = swingReq;
    mh::WallRunStart wallRunStart;
    Game::Enter wallRun;
    wallRun.wallRun = &wallRunStart;
    mh::SwingTrackerStart swingTracker;
    bool hasSwingTracker = false;
    mh::SwingCameraStart swingCamera;
    bool hasSwingCamera = false;
    mh::GraphStart graph;
    bool hasGraph = false;
    bool heroSpecified = false;
    std::string suitChoicePath;
    for (int i = 10; i + 1 < argc; i += 2) {
        std::string k = argv[i], v = argv[i + 1];
        if (k == "--gta") setup.gtaDir = v;
        else if (k == "--msm2") setup.msm2Dir = v;
        else if (k == "--hero") setup.hero = v, heroSpecified = true;
        else if (k == "--suit-choice") {
            if (!suitChoicePath.empty()) fatal("--suit-choice: specified twice");
            suitChoicePath = v;
        }
        else if (k == "--tuning") setup.tuning = v;
        else if (k == "--anim-graph") setup.animGraph = v;
        else if (k == "--frames-every") every = std::stoi(v);
        else if (k == "--frames-from") framesFrom = std::stoi(v);
        else if (k == "--audio") setup.audioDir = v;
        else if (k == "--answers") mh::answers::open(v);
        else if (k == "--perks") mh::SelectPerks(mh::PerkSet::parse(v));  // as the plugin's ctl `perks`
        else if (k == "--enter-perch") {
            if (i + 2 >= argc) fatal("--enter-perch ROW IDLE");
            perchRow = std::stoi(v);
            perch.perchCameraIdle = std::stof(argv[i + 2]);
            i += 1;
        } else if (k == "--initanim-rng") setup.initAnimRng = v;
        else if (k == "--camera-idle") setup.cameraIdle = std::stof(v);
        else if (k == "--actor-load") setup.actorLoad = std::stoi(v) != 0;
        else if (k == "--platform-settings") setup.platformSettings = v;
        else if (k == "--seed-follow-turn") {
            if (swingCamera.followerTurn) fatal("--seed-follow-turn: specified twice");
            if (i + 2 >= argc) fatal("--seed-follow-turn: want YAW PITCH in radians/s");
            auto speed = [](const std::string& text) {
                size_t used = 0;
                const float value = std::stof(text, &used);
                if (used != text.size() || !std::isfinite(value)) fatal("--seed-follow-turn: want finite angular speeds");
                return value;
            };
            swingCamera.followerTurn = mh::SwingCameraStart::Turn{speed(v), speed(argv[i + 2])};
            ++i;
        }
        else if (k == "--seed-swing-camera") {
            if (hasSwingCamera) fatal("--seed-swing-camera: specified twice");
            if (v.size() != 2 * swingCamera.bytes.size()) fatal("--seed-swing-camera: want776 bytes of hex");
            if (v.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
                fatal("--seed-swing-camera: invalid hex byte");
            for (size_t b = 0; b < swingCamera.bytes.size(); ++b) {
                size_t used = 0;
                const auto value = std::stoul(v.substr(2 * b, 2), &used, 16);
                if (used != 2) fatal("--seed-swing-camera: invalid hex byte");
                swingCamera.bytes[b] = uint8_t(value);
            }
            hasSwingCamera = true;
        }
        else if (k == "--seed-swing-tracker") {
            if (hasSwingTracker) fatal("--seed-swing-tracker: specified twice");
            if (v.size() != 2 * swingTracker.bytes.size()) fatal("--seed-swing-tracker: want1920 bytes of hex");
            for (size_t b = 0; b < swingTracker.bytes.size(); ++b)
                swingTracker.bytes[b] = uint8_t(std::stoul(v.substr(2 * b, 2), nullptr, 16));
            hasSwingTracker = true;
        }
        else if (k == "--seed-graph") {
            if (i + 4 >= argc) fatal("--seed-graph CLASS TIME NV NT [VARHASH TYPE BITS]*NV [TAGHASH VALUE]*NT");
            if (hasGraph) fatal("--seed-graph: specified twice");
            auto word = [&](size_t off) { return uint32_t(std::stoul(argv[off], nullptr, 0)); };
            graph.anim = word(i + 1);
            graph.time = std::stof(argv[i + 2]);
            const size_t nv = word(i + 3), nt = word(i + 4), remaining = argc - i - 5;
            if (nv > remaining / 3 || nt > (remaining - 3 * nv) / 2)
                fatal("--seed-graph: variable/tag count exceeds the remaining words");
            for (size_t n = 0, off = i + 5; n < nv; ++n, off += 3) {
                const uint32_t type = word(off + 1);
                if (type > 1) fatal("--seed-graph: TYPE must be 0=int or 1=float");
                graph.vars.push_back({word(off), type, word(off + 2)});
            }
            for (size_t n = 0, off = i + 5 + 3 * nv; n < nt; ++n, off += 2)
                graph.tags.emplace_back(word(off), word(off + 1));
            hasGraph = true;
            i += 3 + 3 * nv + 2 * nt;
        }
        else if (k == "--cond") setup.cond.hour = std::stoi(v.substr(0, 2)), setup.cond.minute = std::stoi(v.substr(2, 2)), setup.cond.weather = v.substr(5);
        else if (k == "--enter-jump") {
            if (i + 4 >= argc) fatal("--enter-jump ROW HEX FX FZ");
            const std::string h = argv[i + 2];
            if (h.size() != 2 * sizeof jumpReq) fatal("--enter-jump: want 0xb0 bytes of hex");
            for (size_t b = 0; b < sizeof jumpReq; b++) jumpReq[b] = uint8_t(std::stoul(h.substr(2 * b, 2), nullptr, 16));
            jumpRow = std::stoi(v);
            jump.forward = {std::stof(argv[i + 3]), 0.0f, std::stof(argv[i + 4])};
            i += 3;
        } else if (k == "--enter-swing") {
            if (i + 22 >= argc) fatal("--enter-swing ROW HEX P V FX FZ C0..C11");
            const std::string h = argv[i + 2];
            if (h.size() != 2 * sizeof swingReq) fatal("--enter-swing: want 0x84 bytes of hex");
            for (size_t b = 0; b < sizeof swingReq; ++b) swingReq[b] = uint8_t(std::stoul(h.substr(2 * b, 2), nullptr, 16));
            swingRow = std::stoi(v);
            swing.pos = {std::stof(argv[i + 3]), std::stof(argv[i + 4]), std::stof(argv[i + 5])};
            swing.vel = {std::stof(argv[i + 6]), std::stof(argv[i + 7]), std::stof(argv[i + 8])};
            swing.forward = {std::stof(argv[i + 9]), 0.0f, std::stof(argv[i + 10])};
            for (int r = 0; r < 4; ++r)
                swing.camera.r[r] = {std::stof(argv[i + 11 + 3 * r]), std::stof(argv[i + 12 + 3 * r]),
                                     std::stof(argv[i + 13 + 3 * r]), r == 3 ? 1.0f : 0.0f};
            i += 21;
        } else if (k == "--enter-wallrun") {
            if (i + 32 >= argc) fatal("--enter-wallrun ROW TMHEX FLAGS DIRHEX ANIM MINSPEED point3 normal3 pos3 vel3 FX FZ camera12");
            const std::string h = argv[i + 2];
            uint8_t tmf[0x420];
            if (h.size() != 2 * sizeof tmf) fatal("--enter-wallrun: want 0x420 bytes of tmf hex");
            for (size_t b = 0; b < sizeof tmf; ++b) tmf[b] = uint8_t(std::stoul(h.substr(2 * b, 2), nullptr, 16));
            auto& e = wallRunStart;
            auto load = [&](size_t off, auto& out) { std::memcpy(&out, tmf + off, sizeof out); };
            // TM_TransitionWallRun's tm+0x700 overlay, as in wallrun_replay and swing_enter_wallrun.
            load(0xc0, e.input.f7c0); load(0xd4, e.input.f7d4);
            load(0x84, e.input.dir); load(0xa8, e.input.vel);
            load(0, e.input.wall_dir); load(0x10, e.input.pos);
            load(0x40, e.input.cam_x); load(0x48, e.input.cam_z);
            load(0xe0, e.input.lane_angle); load(0xff, e.input.f7ff); load(0x102, e.input.f802);
            load(0x404, e.input.up_override); load(0x410, e.input.min_speed);
            e.input.g181c = 0.04f; e.input.g1820 = 0.02f;
            e.flags = uint32_t(std::stoul(argv[i + 3], nullptr, 0));
            e.anim = uint32_t(std::stoul(argv[i + 5], nullptr, 0));
            e.minSpeed = std::stof(argv[i + 6]);
            const std::string dir = argv[i + 4];
            e.hasDir = dir != "-";
            if (e.hasDir) {
                if (dir.size() != 2 * sizeof e.dir) fatal("--enter-wallrun: want 12 bytes of dir hex or -");
                auto* out = reinterpret_cast<uint8_t*>(&e.dir);
                for (size_t b = 0; b < sizeof e.dir; ++b) out[b] = uint8_t(std::stoul(dir.substr(2 * b, 2), nullptr, 16));
            }
            e.point = {std::stof(argv[i + 7]), std::stof(argv[i + 8]), std::stof(argv[i + 9])};
            e.normal = {std::stof(argv[i + 10]), std::stof(argv[i + 11]), std::stof(argv[i + 12])};
            wallRun.pos = {std::stof(argv[i + 13]), std::stof(argv[i + 14]), std::stof(argv[i + 15])};
            wallRun.vel = {std::stof(argv[i + 16]), std::stof(argv[i + 17]), std::stof(argv[i + 18])};
            wallRun.forward = {std::stof(argv[i + 19]), 0, std::stof(argv[i + 20])};
            for (int r = 0; r < 4; ++r)
                wallRun.camera.r[r] = {std::stof(argv[i + 21 + 3 * r]), std::stof(argv[i + 22 + 3 * r]),
                                       std::stof(argv[i + 23 + 3 * r]), r == 3 ? 1.0f : 0.0f};
            wallRunRow = std::stoi(v);
            i += 31;
        } else if (k == "--camera") {
            if (i + 2 >= argc) fatal("--camera RX RZ");
            setup.aim = {true, std::stof(v), std::stof(argv[i + 2])};
            i++;
        } else fatal("unknown option " + k);
    }
    if (setup.gtaDir.empty()) fatal("--gta is required");
    if (setup.msm2Dir.empty()) fatal("--msm2 is required");
    if (setup.tuning.empty()) fatal("--tuning is required");
    if (setup.animGraph.empty()) fatal("--anim-graph is required");
    if (!suitChoicePath.empty()) {
        if (!std::filesystem::is_regular_file(suitChoicePath)) fatal("--suit-choice: saved choice file is missing");
        const msm2::assets::Archives archives(setup.msm2Dir);
        const auto catalogue = msm2::LoadSuitCatalogue(archives);
        const auto choice = msm2::LoadSuitChoice(suitChoicePath, catalogue);
        const char* hero = choice.hero == msm2::Hero::Peter ? "peter" : "miles";
        if (heroSpecified && setup.hero != hero) fatal("--hero disagrees with --suit-choice hero");
        setup.hero = hero;
        const int selected = int(choice.hero);
        setup.suit = msm2::ResolveSuit(archives, *choice.suit[selected], choice.variant[selected]);
    }
    setup.render = every > 0;
    std::vector<mh::PadRow> pads = mh::loadPadFile(argv[4]);
    if (jumpRow >= static_cast<int>(pads.size())) fatal("--enter-jump: row past the script");
    if (perchRow >= static_cast<int>(pads.size())) fatal("--enter-perch: row past the script");
    if (swingRow >= static_cast<int>(pads.size())) fatal("--enter-swing: row past the script");
    if (framesFrom < 0 || framesFrom >= static_cast<int>(pads.size())) fatal("--frames-from: row outside the script");
    if (wallRunRow >= static_cast<int>(pads.size())) fatal("--enter-wallrun: row past the script");
    if ((jumpRow >= 0) + (perchRow >= 0) + (swingRow >= 0) + (wallRunRow >= 0) > 1) fatal("choose one scripted traversal entry");
    if (hasGraph) {
        if (jumpRow < 0 && perchRow < 0 && swingRow < 0 && wallRunRow < 0)
            fatal("--seed-graph requires a scripted traversal entry");
        jump.graph = perch.graph = swing.graph = wallRun.graph = &graph;
    }
    if (hasSwingTracker) {
        if (swingRow < 0) fatal("--seed-swing-tracker requires --enter-swing");
        swing.swingTracker = &swingTracker;
    }
    if (swingCamera.followerTurn && !hasSwingCamera) fatal("--seed-follow-turn requires --seed-swing-camera");
    if (hasSwingCamera) {
        if (swingRow < 0) fatal("--seed-swing-camera requires --enter-swing");
        swing.swingCamera = &swingCamera;
    }
    Game game(setup);

    std::filesystem::create_directories(outDir);
    if (every > 0) {
        std::filesystem::create_directories(outDir + "/frames");
    }
    FILE* csv = std::fopen((outDir + "/frames.csv").c_str(), "w");
    if (!csv) fatal("cannot write " + outDir);
    std::fprintf(csv, "frame,host,state,x,y,z,vx,vy,vz,heading,grounded,line,ax,ay,az,cx,cy,cz,fx,fy,fz,fov,rt,lx,ly,buttons,graph_class"
                      ",hero,anim_dict,anim_clip,anim_playing,pose_source,native_character_draws,native_playback_class,native_playback_handle,native_playback_weight,native_step,native_pose_ready,graph_handle,graph_flags,graph_time,graph_phase,graph_weight"
                      ",host_fall,mover_contact_time,wings,voice_available,speech,pain,ragdoll_available,ragdoll,root_qx,root_qy,root_qz,root_qw");
    matrixHeader(csv, "actor");
    matrixHeader(csv, "previous_actor");
    matrixHeader(csv, "root_entity");
    std::fprintf(csv, ",ux,uy,uz,native_web_draws,native_web_ropes,native_web_points"
                      ",native_suit_parts,native_cloth_parts,native_cloth_tasks,cloth_controls_available"
                      ",cloth_gravity_command,cloth_gravity_joint_space,cloth_gravity_joint,cloth_gravity_x,cloth_gravity_y,cloth_gravity_z");
    std::fputc('\n', csv);
    FILE* stairsCsv = std::fopen((outDir + "/stairs.csv").c_str(), "w");
    if (!stairsCsv) fatal("cannot write stairs.csv in " + outDir);
    std::fprintf(stairsCsv, "frame,lift,mover_y,mean,under,up,down,blend,weight,move\n");
    FILE* nativeCsv = std::fopen((outDir + "/native_pose.csv").c_str(), "w");
    FILE* graphCsv = std::fopen((outDir + "/graph.csv").c_str(), "w");
    FILE* partCsv = std::fopen((outDir + "/native_parts.csv").c_str(), "w");
    if (!nativeCsv || !graphCsv || !partCsv) fatal("cannot write native pose/graph/part diagnostics in " + outDir);
    std::fprintf(nativeCsv, "frame,sample,joint,hash,mask,flags,sx,sy,sz,sw,qx,qy,qz,qw,tx,ty,tz,tw");
    matrixHeader(nativeCsv, "entity");
    std::fputc('\n', nativeCsv);
    std::fprintf(graphCsv, "frame,kind,hash,type,bits\n");
    std::fprintf(partCsv, "frame,part,path,asset,joints,cloth,current_hash,previous_hash\n");
    FILE* audioCsv = nullptr;
    if (!setup.audioDir.empty()) {
        audioCsv = std::fopen((outDir + "/ambient.csv").c_str(), "w");
        if (!audioCsv) fatal("cannot write " + outDir);
        std::fprintf(audioCsv, "frame,time_ms,event,id,by_ref,x,y,z\n");
    }

    for (size_t f = 0; f < pads.size(); f++) {
        const mh::Pad& pad = pads[f].pad;
        // The traversal steps with the row's MSM2 dt and input dt, as the plugin's padScriptDt / padScriptInputDt
        const float dt = pads[f].dt > 0 ? pads[f].dt : 1.0f / 60.0f;
        const double inputDt = pads[f].inputDt > 0 ? pads[f].inputDt : 1.0 / 60.0;
        const Game::Enter* enter = static_cast<int>(f) == jumpRow ? &jump : static_cast<int>(f) == perchRow ? &perch :
                                  static_cast<int>(f) == swingRow ? &swing : static_cast<int>(f) == wallRunRow ? &wallRun : nullptr;
        try {
            if (game.step(static_cast<uint32_t>(f), pad, dt, inputDt, enter, jumpRow >= 0 || perchRow >= 0 || swingRow >= 0 || wallRunRow >= 0))
                jumpRow = perchRow = swingRow = wallRunRow = -1;
        } catch (const std::exception& e) {
            // The row and the state the throw came from (gta/harness/freeplay_fuzz.py reads this line).
            std::fprintf(stderr, "throw frame=%zu host=%s state=%s what=%s\n", f, game.host(), game.state(), e.what());
            throw;
        }
        // Record this frame's actual native draw result, after rendering, rather than the prior frame's stats.
        if (every > 0 && f >= static_cast<size_t>(framesFrom) && f % every == 0) {
            char name[64];
            std::snprintf(name, sizeof name, "/frames/%05zu.png", f / every);
            game.render(outDir + name);
        }
        for (const audio::EngineAudio::Event& e : game.audioEvents())
            std::fprintf(audioCsv, "%zu,%u,%c,0x%08x,%d,%.3f,%.3f,%.3f\n", f, e.timeMs, e.kind, e.id, e.byRef, e.pos[0], e.pos[1], e.pos[2]);
        const StandInPed& ped = game.ped();
        const Vec3 a = game.lineAnchor(), ce = game.cameraEye(), cf = game.cameraForward();
        std::fprintf(csv, "%zu,%s,%s,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.2f,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f,%.4f,%.4f,%.1f,%.3f,%.3f,%.3f,0x%04x,0x%08X", f,
                     game.host(), game.state(), ped.pos.x, ped.pos.y, ped.pos.z, ped.vel.x, ped.vel.y, ped.vel.z,
                     ped.heading, ped.grounded, game.line(), a.x, a.y, a.z, ce.x, ce.y, ce.z, cf.x, cf.y, cf.z, game.fov(), pad.rt, pad.lx, pad.ly,
                     pad.buttons, game.graphClass());
        const Game::Playback playback = game.playback();
        const Game::CharacterFrame character = game.characterFrame();
        const auto* layer0 = game.graph().Current(0);
        textCell(csv, game.hero().c_str());
        textCell(csv, playback.dict);
        textCell(csv, playback.clip);
        std::fprintf(csv, ",%d,%s,%u,0x%08x,%u,%.9g,%d,%d", playback.playing, playback.poseSource,
                     playback.nativeCharacterDraws, playback.nativePlaybackClass, playback.nativePlaybackHandle,
                     playback.nativePlaybackWeight, character.placed, character.current != nullptr);
        if (layer0) std::fprintf(csv, ",%u,0x%08x,%.9g,%.9g,%.9g", layer0->handle, layer0->flags, layer0->Time(), layer0->phase, layer0->weight);
        else std::fprintf(csv, ",,,,,");
        std::fprintf(csv, ",%d,", playback.hostFall);
        if (playback.moverContactTime) std::fprintf(csv, "%.9g", *playback.moverContactTime);
        std::fprintf(csv, ",%d", playback.wings);
        // Voice and ragdoll are not integrated; unavailable answers must never become passing zero values.
        std::fprintf(csv, ",0,,,0,");
        for (int c = 0; c < 4; ++c) {
            if (character.current && !character.current->local.empty())
                std::fprintf(csv, ",%.9g", character.current->local[0].rot[c]);
            else std::fputc(',', csv);
        }
        matrixCells(csv, character.placed ? reinterpret_cast<const float*>(&character.actor) : nullptr);
        matrixCells(csv, character.placed ? reinterpret_cast<const float*>(&character.previousActor) : nullptr);
        matrixCells(csv, character.current && !character.current->model.empty() ? &character.current->model[0].m[0][0] : nullptr);
        const Vec3 cu = game.cameraUp();
        std::fprintf(csv, ",%.9g,%.9g,%.9g", cu.x, cu.y, cu.z);
        std::fprintf(csv, ",%u,%u,%u", playback.nativeWebDraws, playback.nativeWebRopes, playback.nativeWebPoints);
        std::fprintf(csv, ",%u,%u,%u,0", playback.nativeSuitParts, playback.nativeClothParts, playback.nativeClothTasks);
        if (const auto& gravity = playback.clothGravity)
            std::fprintf(csv, ",1,%u,0x%08x,%.9g,%.9g,%.9g", uint32_t(gravity->jointSpace), gravity->joint,
                         gravity->source.x, gravity->source.y, gravity->source.z);
        else std::fprintf(csv, ",0,0,0,0,0,0");
        std::fputc('\n', csv);
        {
            std::string row = game.stairsRow();
            std::replace(row.begin(), row.end(), '/', ',');
            std::fprintf(stairsCsv, "%zu,%s\n", f, row.c_str());
        }
        nativePoseRows(nativeCsv, f, "current", character.current);
        nativePoseRows(nativeCsv, f, "previous", character.previous);
        if (character.suit)
            for (size_t p = 0; p < character.suit->Parts(); ++p) {
                const auto& part = character.suit->Part(p);
                std::fprintf(partCsv, "%zu,%zu", f, p);
                textCell(partCsv, character.suit->Path(p).c_str());
                std::fprintf(partCsv, ",0x%016llx,%zu,%d,0x%016llx,0x%016llx\n",
                             static_cast<unsigned long long>(part.ModelRig().AssetId()), part.Current().size(), part.HasCloth(),
                             static_cast<unsigned long long>(partPoseHash(part.Current())),
                             static_cast<unsigned long long>(partPoseHash(part.Previous())));
            }
        for (const auto& v : game.graph().Variables())
            std::fprintf(graphCsv, "%zu,var,0x%08x,%u,0x%08x\n", f, v.hash, v.type, v.bits);
        auto tags = game.graph().Tags();
        std::sort(tags.begin(), tags.end());
        for (const auto& [hash, bits] : tags)
            std::fprintf(graphCsv, "%zu,tag,0x%08x,,0x%08x\n", f, hash, bits);
    }
    std::fclose(csv);
    std::fclose(nativeCsv);
    std::fclose(graphCsv);
    std::fclose(partCsv);
    if (audioCsv) std::fclose(audioCsv);
    const Conditions& cond = game.conditions();
    std::printf("%zu frames -> %s, clock %02d:%02d:%02d, weather %s\n", pads.size(), outDir.c_str(), cond.hour, cond.minute,
                cond.second, cond.weather.c_str());
    return 0;
}
