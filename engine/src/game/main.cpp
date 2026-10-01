// tse_game: the standalone engine's game loop, headless and scripted for now.
//   tse_game <cache> <ipl_active.txt> <volumes.tsvol> <pad> <out_dir> x y z heading --gta <GTA dir> --tuning <.tst>
//            --anim-graph <data/anim/graph> [--frames-every N] [--cond 1300_EXTRASUNNY] [--audio <export dir>]
// --gta is the player's GTA V Enhanced directory: its exe's data sections are mapped at boot (tse::mapGtaImage) for
// the translated GTA systems, whose timers there (tse::timer) advance once per frame.
// Replays a harness pad script (harness/pads/*.pad: frames buttons lt rt lx ly rx ry) at 60 Hz. The player ped starts
// at the GTA position (ped origin). As the GTA plugin's host does (gta/plugin/src/msm2host/host.cpp), on the ground
// the ported traversal's ground jump check runs every frame and its jump hands the ped over (msm2host::makePorted,
// tuning from gta/plugin/tools/tuning.py); in the air a fresh RT press does; grounded or cancelled hands it back. Writes <out_dir>/frames.csv and, every N
// frames, <out_dir>/frames/NNNNN.png rendered from the active camera, with the player ped (<cache>/peds.tsc) at the
// ped origin, turned to its heading, posed by the GTA host's clips (msm2host::AnimDriver, <cache>/clips.tsc) over its
// rest pose, and <out_dir>/bones.csv with its bones' world positions on those frames. --cond sets the clock and
// weather as the harness's `time` and `weather` commands do in GTA; the ported clock, weather and wind
// (tse::ambient::Ambient, tse::wind) then run every frame, on the player as GTA's code reads it (tse::GtaPlayer). --audio (an audiotool export, data/engine/audio/rel) runs GTA's ambient audio entity
// (tse::audio::AmbientAudio) on the camera after them and writes the sounds it starts and drops to <out_dir>/ambient.csv.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "anim.h"
#include "clip_sink.h"
#include "coords.h"
#include "engine_world.h"
#include "mxcsr.h"
#include "padfile.h"
#include "ped.h"
#include "ported.h"
#include "swing_anim_graph.h"
#include "tse/ambient.h"
#include "tse/ambient_audio.h"
#include "tse/gta_image.h"
#include "tse/gta_player.h"
#include "tse/gta_timer.h"
#include "tse/heightmap.h"
#include "tse/renderer.h"
#include "tse/simd.h"
#include "tse/wind.h"

using namespace tse;
namespace mh = msm2host;

namespace {

mh::Vec3 m(Vec3 g) { return mh::toMsm2({g.x, g.y, g.z}); }
Vec3 g(mh::Vec3 v) {
    mh::GVec r = mh::toGta(v);
    return {r.x, r.y, r.z};
}

// GTA's follow camera stand-in: 4 m behind and 1 m above the ped origin, looking along its heading, 50 degrees.
mh::Mat4 followCamera(const StandInPed& p) {
    mh::GVec f = mh::forwardOfHeading(p.heading);
    mh::Vec3 fz = mh::toMsm2(f), eye = mh::toMsm2({p.pos.x - f.x * 4, p.pos.y - f.y * 4, p.pos.z + 1});
    mh::Vec3 x = mh::normalized(mh::cross({0, 1, 0}, fz)), u = mh::cross(fz, x);
    mh::Mat4 c{};
    c.r[0] = {x.x, x.y, x.z, 0}, c.r[1] = {u.x, u.y, u.z, 0}, c.r[2] = {fz.x, fz.y, fz.z, 0}, c.r[3] = {eye.x, eye.y, eye.z, 1};
    return c;
}

// GTA's performance counter at 10 MHz, on the loop's 60 Hz frames
constexpr uint64_t kCounterHz = 10000000;
struct FrameCounter final : timer::TimerHost {
    uint64_t frame = 0;
    uint64_t counter() override { return frame * kCounterHz / 60; }
};

// The wind's world: the engine has no water yet.
struct GameWind final : wind::WindHost {
    uint64_t alloc(uint64_t size, uint64_t align) override {
        align = std::max<uint64_t>(align, 16);
        void* p = std::aligned_alloc(align, (size + align - 1) / align * align);
        std::memset(p, 0, size);
        return reinterpret_cast<uint64_t>(p);
    }
    uint32_t waterDepth(uint64_t, uint64_t) override { return 0; }
    void riverFlow(uint64_t, uint64_t) override { fatal("wind: river flow with no water"); }
};

// The ambient audio's world: GTA's height map (0xc86240), no water.
struct GameAudioWorld final : audio::EngineAudio::World {
    explicit GameAudioWorld(const CacheFile& heightmapFile) : heightmap(heightmapFile) {}
    float groundHeight(float x, float y) override { return heightmap.height(x, y); }
    uint32_t water(float, float, float, float&) override { return 0; }
    const Heightmap heightmap;
};

}  // namespace

int main(int argc, char** argv) {
    simd::setcsr(kGtaMxcsr);
    if (argc < 16)
        fatal("usage: tse_game <cache> <ipl_active.txt> <volumes.tsvol> <pad> <out_dir> x y z heading --gta <dir> --tuning <.tst> "
              "--anim-graph <dir> [--frames-every N] [--cond HHMM_WEATHER] [--audio <export dir>]");
    std::string outDir = argv[5], gtaDir, tuning, animGraph, audioDir;
    int every = 0;
    Conditions cond;
    cond.hour = 13, cond.minute = 0, cond.weather = "EXTRASUNNY";
    for (int i = 10; i + 1 < argc; i += 2) {
        std::string k = argv[i], v = argv[i + 1];
        if (k == "--gta") gtaDir = v;
        else if (k == "--tuning") tuning = v;
        else if (k == "--anim-graph") animGraph = v;
        else if (k == "--frames-every") every = std::stoi(v);
        else if (k == "--audio") audioDir = v;
        else if (k == "--cond") cond.hour = std::stoi(v.substr(0, 2)), cond.minute = std::stoi(v.substr(2, 2)), cond.weather = v.substr(5);
        else fatal("unknown option " + k);
    }
    if (gtaDir.empty()) fatal("--gta is required");
    if (tuning.empty()) fatal("--tuning is required");
    if (animGraph.empty()) fatal("--anim-graph is required");
    mapGtaImage(gtaDir);
    timer::timerInit(kCounterHz);
    FrameCounter frameCounter;
    Cache cache(argv[1]);
    ambient::Ambient ambient(cache.timecycle, ambient::kPeekedSettings, {}, cond);
    GtaPlayer player;
    GameWind windHost;
    wind::gWindHost = &windHost;
    wind::windInit(ambient.weather);
    auto groups = readIplGroups(argv[2]);
    WorldView view(cache, groups);
    CollisionWorld collision(cache, view, groups);
    EngineWorld world(collision, argv[3]);
    GameAudioWorld audioWorld(cache.heightmap);
    std::unique_ptr<audio::AmbientAudio> ambientAudio;
    FILE* audioCsv = nullptr;
    std::vector<mh::PadRow> pads = mh::loadPadFile(argv[4]);
    ClipSet clips(std::string(argv[1]) + "/clips.tsc");
    EngineClipSink clipSink(clips);
    mh::AnimDriver anim(clipSink);
    anim.load();
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<PedModel> pedModel;
    std::vector<BoneLocal> pose;
    std::vector<SkinnedMesh> meshes;
    FILE* bonesCsv = nullptr;
    std::filesystem::create_directories(outDir);
    if (every > 0) {
        renderer = std::make_unique<Renderer>(cache, groups);
        pedModel = std::make_unique<PedModel>(cache, std::string(argv[1]) + "/peds.tsc");
        std::filesystem::create_directories(outDir + "/frames");
        // The world position of every bone by skeleton index on the rendered frames, the columns of the GTA plugin's
        // <name>_bones.csv without the rotations (gta/README.md).
        bonesCsv = std::fopen((outDir + "/bones.csv").c_str(), "w");
        if (!bonesCsv) fatal("cannot write " + outDir);
        std::fprintf(bonesCsv, "frame");
        for (size_t i = 0; i < pedModel->bones().size(); i++) std::fprintf(bonesCsv, ",b%zu_x,b%zu_y,b%zu_z", i, i, i);
        std::fprintf(bonesCsv, "\n");
    }
    FILE* csv = std::fopen((outDir + "/frames.csv").c_str(), "w");
    if (!csv) fatal("cannot write " + outDir);
    std::fprintf(csv, "frame,host,state,x,y,z,vx,vy,vz,heading,grounded,line,ax,ay,az,cx,cy,cz,fx,fy,fz,fov,rt,lx,ly,buttons\n");

    StandInPed ped;
    ped.pos = {std::stof(argv[6]), std::stof(argv[7]), std::stof(argv[8])};
    ped.heading = std::stof(argv[9]);
    player.set(&ped.pos.x, &ped.vel.x);
    if (!audioDir.empty()) {
        ambientAudio = std::make_unique<audio::AmbientAudio>(audioDir, audioWorld);
        audioCsv = std::fopen((outDir + "/ambient.csv").c_str(), "w");
        if (!audioCsv) fatal("cannot write " + outDir);
        std::fprintf(audioCsv, "frame,time_ms,event,id,by_ref,x,y,z\n");
    }
    mh::GraphSwingAnim swingAnim(animGraph);
    auto trav = mh::makePorted(tuning.c_str(), swingAnim);
    bool active = false, groundPrev = false;
    float rtPrev = 1, airTime = 0;
    const float dt = 1.0f / 60.0f;
    mh::Output o{};
    for (size_t f = 0; f < pads.size(); f++) {
        const mh::Pad& pad = pads[f].pad;
        frameCounter.frame = f + 1;
        timer::timerUpdate(frameCounter);
        mh::Mat4 cam = followCamera(ped);
        float fov = 50.0f;
        if (!active) {
            ped.step(world, dt, true);
            airTime = ped.grounded ? 0 : airTime + dt;
            bool press = pad.rt > 0.12f && rtPrev <= 0.12f;
            rtPrev = pad.rt;
            mh::Seed s{m(ped.pos), m(ped.vel), mh::toMsm2(mh::forwardOfHeading(ped.heading)), cam, fov, airTime};
            mh::GameMxcsr game;
            bool enter = ped.grounded ? trav->ground(!groundPrev, dt, pad, s, world) : press;
            groundPrev = ped.grounded && !enter;
            if (enter) {
                trav->enter(s, world);
                active = true;
            }
        }
        if (active) {
            mh::Observed obs{m(ped.pos), m(ped.vel)};
            {
                mh::GameMxcsr game;
                o = trav->step(dt, pad, obs, world);
            }
            anim.update(o.anim, swingAnim);
            ped.vel = g((o.pos - obs.pos) * (1.0f / dt));
            ped.step(world, dt, false);
            ped.heading = mh::headingOf(mh::toGta(o.forward));
            cam = o.camera, fov = o.cameraFov;
            if (o.grounded || o.cancelled) {
                if (o.grounded) anim.land();
                else anim.stop();
                ped.vel = g(o.vel);
                active = false;
                rtPrev = 1;
            }
        }
        clipSink.player.update(dt);
        Vec3 ce = g(mh::row(cam, 3)), cf = g(mh::row(cam, 2));
        player.set(&ped.pos.x, &ped.vel.x);
        ambient.step(ce.z, ped.pos.z);
        wind::windUpdate(ambient.weather);
        ambient.fill(cond);
        if (ambientAudio) {
            Vec3 cu = g(mh::row(cam, 1));
            Vec3 cr{cf.y * cu.z - cf.z * cu.y, cf.z * cu.x - cf.x * cu.z, cf.x * cu.y - cf.y * cu.x};
            audio::AudioFrame af{{cr.x, cr.y, cr.z}, {cf.x, cf.y, cf.z}, {cu.x, cu.y, cu.z}, {ce.x, ce.y, ce.z}};
            const size_t before = ambientAudio->host.events.size();
            ambientAudio->update(af);
            const auto& ev = ambientAudio->host.events;
            for (size_t k = before; k < ev.size(); k++)
                std::fprintf(audioCsv, "%zu,%u,%c,0x%08x,%d,%.3f,%.3f,%.3f\n", f, ev[k].timeMs, ev[k].kind, ev[k].id,
                             ev[k].byRef, ev[k].pos[0], ev[k].pos[1], ev[k].pos[2]);
        }
        Vec3 a = g(o.lineAnchor);
        std::fprintf(csv, "%zu,%s,%s,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.2f,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f,%.4f,%.4f,%.1f,%.3f,%.3f,%.3f,0x%04x\n", f,
                     active ? trav->name() : "gta", active ? o.state : "gta", ped.pos.x, ped.pos.y, ped.pos.z, ped.vel.x, ped.vel.y, ped.vel.z,
                     ped.heading, ped.grounded, active && o.line, a.x, a.y, a.z, ce.x, ce.y, ce.z, cf.x, cf.y, cf.z, fov, pad.rt, pad.lx, pad.ly,
                     pad.buttons);
        if (renderer && f % every == 0) {
            char name[64];
            std::snprintf(name, sizeof name, "/frames/%05zu.png", f / every);
            Camera c{ce, {ce.x + cf.x, ce.y + cf.y, ce.z + cf.z}, fov, 1280, 720};
            float h = ped.heading * 3.14159265f / 180.0f, ch = std::cos(h), sh = std::sin(h);
            Mat34 toWorld{{ch, -sh, 0, ped.pos.x, sh, ch, 0, ped.pos.y, 0, 0, 1, ped.pos.z}};
            pose = pedModel->restPose();
            clipSink.player.pose(*pedModel, pose);
            std::vector<Mat34> bones = pedModel->boneWorld(pose, toWorld);
            std::fprintf(bonesCsv, "%zu", f);
            for (const Mat34& b : bones) std::fprintf(bonesCsv, ",%.4f,%.4f,%.4f", b.m[3], b.m[7], b.m[11]);
            std::fprintf(bonesCsv, "\n");
            pedModel->skin(bones, meshes);
            renderer->render(c, cond, outDir + name, meshes);
        }
    }
    std::fclose(csv);
    if (audioCsv) std::fclose(audioCsv);
    if (bonesCsv) std::fclose(bonesCsv);
    std::printf("%zu frames -> %s, clock %02d:%02d:%02d, weather %s\n", pads.size(), outDir.c_str(), cond.hour, cond.minute,
                cond.second, cond.weather.c_str());
    return 0;
}
