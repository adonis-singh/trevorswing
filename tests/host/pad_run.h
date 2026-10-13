// A pad script through the whole traversal on ped_world.h's rig (msm2host::makePorted with the real HostEnemies over a PedWorld): buttons, sticks and the left
// trigger held over frame spans, and what the run did frame by frame (the hero's states, the WAM moves that started, each ped's hits).
#pragma once
#include <functional>

#include "ped_world.h"

namespace msm2host::pedrig {

struct PadSpan {
    int from, frames;
    uint32_t buttons;
    float lx = 0, ly = 0, lt = 0, rt = 0, rx = 0, ry = 0;
};

struct PadScript {
    std::vector<PadSpan> spans;
    int frames = 360;
    bool oneHit = true;
    bool verbose = false;
    float height = 0;  // the hero starts this far above the floor, falling (0: standing on it)
    bool collisionFinder = false;  // the WAMCollisionFinder runs (Traversal::setCollisionFinder)
    // Called before each frame's step (the test moves peds, changes the world).
    std::function<void(int frame, PedWorld&)> before;
    std::vector<uint32_t> vars;  // hero graph float variables to record each frame (PadRun::Frame::vars)
    std::function<void(int frame, const HostEnemies&)> bots;  // called after each frame's bot host frame
    std::function<void(int frame, Traversal&)> hero;           // called after each frame's bot host frame, with the hero's traversal
    uint32_t reactSeed = 0;      // the bot host's draws start from this seed (HostEnemies::reseed: a take's draw); 0: its own
};

struct PadRun {
    bool threw = false;
    std::string what, sequence;
    std::vector<std::string> states;
    struct Move {
        int frame;
        std::string state;  // the hero's state on the frame the move was first seen
        uint32_t stateType;
        int32_t targets;
    };
    std::vector<Move> moves;  // TM +0x168's moves in order
    struct Frame {
        std::string state;
        uint8_t f802;
        int8_t combat;
        Vec3 pos;
        std::vector<float> vars;
        uint32_t clip = 0;  // the hero graph's layer 0 after the frame: the clip's class, time and rate
        float clipTime = 0, clipRate = 0;
    };
    std::vector<Frame> frame;
    std::map<int, std::vector<int>> hitFrames;  // each ped's hits
    int entered(const std::string& state) const {  // the first frame of a state, -1 never
        for (size_t i = 0; i < frame.size(); ++i)
            if (frame[i].state == state) return int(i);
        return -1;
    }
    int hits(int ped) const {
        const auto it = hitFrames.find(ped);
        return it == hitFrames.end() ? 0 : int(it->second.size());
    }
};

inline PadRun RunPad(const char* const* argv, PedWorld& world, const PadScript& sc) {
    PadRun r;
    GraphSwingAnim anim(argv[2], argv[3], "peter");
    HostEnemies enemies(argv[2], argv[3], argv[4]);
    if (sc.reactSeed) enemies.reseed(sc.reactSeed);
    auto traversal = makePorted(argv[1], anim);
    traversal->setGuests(&enemies);
    traversal->setCollisionFinder(sc.collisionFinder);
    g_oneHit = sc.oneHit;
    Seed seed{{0, kPedOrigin + sc.height, 0}, {}, {0, 0, 1}, kCamera, 0.0f, 0.0f};
    seed.ground = sc.height == 0;
    traversal->enter(seed, world);
    Observed observed{seed.pos, seed.vel};
    std::string last;
    uint32_t lastMove = 0;
    std::map<int, int> hitsBefore;
    for (int f = 0; f < sc.frames; ++f) {
        world.now = f;
        if (sc.before) sc.before(f, world);
        Pad pad;
        for (const PadSpan& s : sc.spans)
            if (f >= s.from && f < s.from + s.frames) {
                pad.buttons |= s.buttons;
                if (s.lx != 0 || s.ly != 0) pad.lx = s.lx, pad.ly = s.ly;
                if (s.lt != 0) pad.lt = s.lt;
                if (s.rt != 0) pad.rt = s.rt;
                if (s.rx != 0 || s.ry != 0) pad.rx = s.rx, pad.ry = s.ry;
            }
        Output out{};
        try {
            out = traversal->step(kDt, kDt, pad, observed, world);
            enemies.frame(world, 0.0, kDt, out.enemy);
            if (sc.bots) sc.bots(f, enemies);
            if (sc.hero) sc.hero(f, *traversal);
        } catch (const std::exception& e) {
            r.threw = true;
            r.what = e.what();
            r.sequence += " THREW@" + std::to_string(f) + ": " + e.what();
            break;
        }
        observed = {out.pos, out.vel};
        if (last != out.state) {
            last = out.state;
            r.states.push_back(last);
            r.sequence += (r.sequence.empty() ? "" : " ") + last + "@" + std::to_string(f);
        }
        if (out.meleeMove != lastMove) {
            lastMove = out.meleeMove;
            if (lastMove) r.moves.push_back({f, last, out.meleeState, out.meleeTargets});
        }
        r.frame.push_back({last, out.transitionFlags802, out.combatState, out.pos, {}});
        for (const uint32_t v : sc.vars) r.frame.back().vars.push_back(anim.heroGraph().Var(v));
        const msm2::animgraph::Instance* clip = anim.heroGraph().Current(0);
        if (clip) r.frame.back().clip = clip->cls->hash(), r.frame.back().clipTime = clip->Time(), r.frame.back().clipRate = clip->rate;
        for (const auto& [id, p] : world.ped)
            if (p.hits != hitsBefore[id]) hitsBefore[id] = p.hits, r.hitFrames[id].push_back(f);
        if (sc.verbose)
            std::printf("        %3d %-18s y %.3f z %.3f 802 %02x combat %d move %x targets %d pick %u/%x clip %08x %.4f s rate %.3f bots %s\n", f, out.state,
                        out.pos.y - kPedOrigin, out.pos.z, out.transitionFlags802, out.combatState, out.meleeMove, out.meleeTargets, out.pickCalls, out.pickHandle,
                        r.frame.back().clip, r.frame.back().clipTime, r.frame.back().clipRate, enemies.row().c_str());
    }
    if (sc.verbose) std::printf("        %s\n", enemies.status().c_str());
    return r;
}

inline void Show(const char* what, const PadRun& r) {
    std::printf("      %s: %s; moves:", what, r.sequence.c_str());
    for (const PadRun::Move& m : r.moves) std::printf(" %s@%d:%08x/%d", m.state.c_str(), m.frame, m.stateType, m.targets);
    std::printf("; hits:");
    for (const auto& [id, frames] : r.hitFrames) {
        std::printf(" ped %d", id);
        for (const int f : frames) std::printf(" @%d", f);
    }
    std::printf("\n");
}

}  // namespace msm2host::pedrig
