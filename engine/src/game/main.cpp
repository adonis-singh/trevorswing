// tse_game: the standalone engine's game loop, headless and scripted for now.
//   tse_game <cache> <ipl_active.txt> <volumes.tsvol> <pad> <out_dir> x y z heading [--frames-every N] [--hhmm_weather 1300_EXTRASUNNY]
// Replays a harness pad script (harness/pads/*.pad: frames buttons lt rt lx ly rx ry) at 60 Hz. The player ped starts
// at the GTA position (ped origin); a fresh RT press hands it to the traversal as the GTA plugin's host does
// (gta/plugin/src/msm2host/host.cpp); grounded or cancelled hands it back. Writes <out_dir>/frames.csv and, every N
// frames, <out_dir>/frames/NNNNN.png rendered from the active camera.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "coords.h"
#include "engine_world.h"
#include "mxcsr.h"
#include "ped.h"
#include "tse/renderer.h"

using namespace tse;
namespace mh = msm2host;

namespace {

uint32_t buttons(const std::string& s) {
    if (s == "-") return 0;
    static const std::pair<const char*, uint32_t> names[] = {
        {"UP", mh::Pad::Up}, {"DOWN", mh::Pad::Down}, {"LEFT", mh::Pad::Left}, {"RIGHT", mh::Pad::Right}, {"START", mh::Pad::Start},
        {"BACK", mh::Pad::Back}, {"LS", mh::Pad::LS}, {"RS", mh::Pad::RS}, {"LB", mh::Pad::LB}, {"RB", mh::Pad::RB},
        {"A", mh::Pad::A}, {"B", mh::Pad::B}, {"X", mh::Pad::X}, {"Y", mh::Pad::Y}};
    uint32_t v = 0;
    std::istringstream ss(s);
    for (std::string part; std::getline(ss, part, '+');) {
        bool found = false;
        for (auto& [n, b] : names)
            if (part == n) v |= b, found = true;
        if (!found) fatal("unknown button " + part);
    }
    return v;
}

std::vector<mh::Pad> readPad(const std::string& path) {
    std::ifstream f(path);
    if (!f) fatal("cannot open pad script " + path);
    std::vector<mh::Pad> rows;
    std::string line;
    auto stick = [](long v) { return std::fmax(-1.0f, static_cast<float>(v) / 32767.0f); };
    for (int lineno = 1; std::getline(f, line); ++lineno) {
        if (auto k = line.find('#'); k != std::string::npos) line.resize(k);
        std::istringstream ls(line);
        long n, lt, rt, lx, ly, rx, ry;
        std::string b;
        if (!(ls >> n)) continue;
        if (!(ls >> b >> lt >> rt >> lx >> ly >> rx >> ry)) fatal(path + ":" + std::to_string(lineno) + ": bad pad line");
        mh::Pad p;
        p.buttons = buttons(b);
        p.lt = lt / 255.0f, p.rt = rt / 255.0f;
        p.lx = stick(lx), p.ly = stick(ly), p.rx = stick(rx), p.ry = stick(ry);
        rows.insert(rows.end(), static_cast<size_t>(n), p);
    }
    return rows;
}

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

}  // namespace

int main(int argc, char** argv) {
    if (argc < 10) fatal("usage: tse_game <cache> <ipl_active.txt> <volumes.tsvol> <pad> <out_dir> x y z heading [--frames-every N] [--cond HHMM_WEATHER]");
    std::string outDir = argv[5];
    int every = 0;
    Conditions cond;
    cond.hour = 13, cond.minute = 0, cond.weather = "EXTRASUNNY";
    for (int i = 10; i + 1 < argc; i += 2) {
        std::string k = argv[i], v = argv[i + 1];
        if (k == "--frames-every") every = std::stoi(v);
        else if (k == "--cond") cond.hour = std::stoi(v.substr(0, 2)), cond.minute = std::stoi(v.substr(2, 2)), cond.weather = v.substr(5);
        else fatal("unknown option " + k);
    }
    Cache cache(argv[1]);
    auto groups = readIplGroups(argv[2]);
    WorldView view(cache, groups);
    CollisionWorld collision(cache, view, groups);
    EngineWorld world(collision, argv[3]);
    std::vector<mh::Pad> pads = readPad(argv[4]);
    std::unique_ptr<Renderer> renderer;
    if (every > 0) {
        renderer = std::make_unique<Renderer>(cache, groups);
        std::filesystem::create_directories(outDir + "/frames");
    }
    std::filesystem::create_directories(outDir);
    FILE* csv = std::fopen((outDir + "/frames.csv").c_str(), "w");
    if (!csv) fatal("cannot write " + outDir);
    std::fprintf(csv, "frame,host,state,x,y,z,vx,vy,vz,heading,grounded,line,ax,ay,az,cx,cy,cz,fx,fy,fz,fov,rt,lx,ly,buttons\n");

    StandInPed ped;
    ped.pos = {std::stof(argv[6]), std::stof(argv[7]), std::stof(argv[8])};
    ped.heading = std::stof(argv[9]);
    auto trav = mh::makeStandIn();
    bool active = false;
    float rtPrev = 1, airTime = 0;
    const float dt = 1.0f / 60.0f;
    mh::Output o{};
    for (size_t f = 0; f < pads.size(); f++) {
        const mh::Pad& pad = pads[f];
        mh::Mat4 cam = followCamera(ped);
        float fov = 50.0f;
        if (!active) {
            ped.step(world, dt, true);
            airTime = ped.grounded ? 0 : airTime + dt;
            bool press = pad.rt > 0.12f && rtPrev <= 0.12f;
            rtPrev = pad.rt;
            if (press) {
                mh::Seed s{m(ped.pos), m(ped.vel), mh::toMsm2(mh::forwardOfHeading(ped.heading)), cam, fov, airTime};
                mh::GameMxcsr game;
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
            ped.vel = g((o.pos - obs.pos) * (1.0f / dt));
            ped.step(world, dt, false);
            ped.heading = mh::headingOf(mh::toGta(o.forward));
            cam = o.camera, fov = o.cameraFov;
            if (o.grounded || o.cancelled) {
                ped.vel = g(o.vel);
                active = false;
                rtPrev = 1;
            }
        }
        Vec3 ce = g(mh::row(cam, 3)), cf = g(mh::row(cam, 2));
        Vec3 a = g(o.lineAnchor);
        std::fprintf(csv, "%zu,%s,%s,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.2f,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.4f,%.4f,%.4f,%.1f,%.3f,%.3f,%.3f,0x%04x\n", f,
                     active ? trav->name() : "gta", active ? o.state : "gta", ped.pos.x, ped.pos.y, ped.pos.z, ped.vel.x, ped.vel.y, ped.vel.z,
                     ped.heading, ped.grounded, active && o.line, a.x, a.y, a.z, ce.x, ce.y, ce.z, cf.x, cf.y, cf.z, fov, pad.rt, pad.lx, pad.ly,
                     pad.buttons);
        if (renderer && f % every == 0) {
            char name[64];
            std::snprintf(name, sizeof name, "/frames/%05zu.png", f / every);
            Camera c{ce, {ce.x + cf.x, ce.y + cf.y, ce.z + cf.z}, fov, 1280, 720};
            renderer->render(c, cond, outDir + name);
        }
    }
    std::fclose(csv);
    std::printf("%zu frames -> %s\n", pads.size(), outDir.c_str());
    return 0;
}
