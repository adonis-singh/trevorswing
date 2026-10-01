// GTA's route search over the path graph (CPathNodeRouteSearchHelper, vtable 0x26a9550), ported from the exe:
// the start link search and the wander fill a cruising vehicle drives. The structs are binary-identical to the
// game's, so the oracle compares them byte for byte. Docs: docs/re-gta/traffic.md.
#pragma once
#include <cstdint>
#include <functional>
#include <span>

#include "tse/paths.h"

namespace tse::paths {

// One route entry: node address, link index into the node's region link array (or relative, see users), lane.
struct RouteEntry {
    uint32_t node;
    int16_t link;
    int8_t lane;
    uint8_t pad;
};

// 14 route entries (CPathNodeRouteSearchHelper +0x74 preferred, +0xe8 result); 0xf57210 resets it.
struct NodeList {
    RouteEntry e[14];
    int16_t target;  // +0x70
    uint8_t dirty;   // +0x72, set on every write
    uint8_t pad73;
};
static_assert(sizeof(NodeList) == 0x74);

// CPathNodeRouteSearchHelper, 0x160 bytes.
struct RouteSearch {
    uint64_t vft;
    int32_t state;     // +0x08: 0 start, 1/2 find start link, 3 wander, 4 route to target, 5 done, 6 failed
    uint8_t flags0c;   // bit 3: state changed this update
    uint8_t pad0d;
    uint8_t flags0e;   // bit 0: repeat the state
    uint8_t pad0f;
    float radius;      // +0x10, start link search radius
    uint8_t pad14[0xc];
    float start[4], target[4], dir[4], vel[4];  // +0x20 .. +0x5c
    float radiusMult;  // +0x60, radius growth after a failed start search
    uint32_t flags;    // +0x64
    int32_t keep;      // +0x68, entries of the previous route still ahead
    int32_t result;    // +0x6c, entries in the route when done
    int32_t i70;       // +0x70
    NodeList preferred;  // +0x74
    NodeList route;      // +0xe8
    uint8_t b15c;
    uint8_t pad15d[3];
};
static_assert(sizeof(RouteSearch) == 0x160);

// A vehicle as the stopped-vehicle check 0x161e560 reads it from the vehicle pool.
struct PoolVehicle {
    float matrix[16];         // CVehicle +0x60: right, forward, up, position rows
    float bbMin[4], bbMax[4];  // virtual 0x1c8 / 0x1d0: model bounding box
    float speedB6c;           // CVehicle +0xb6c
};

// Game state the route search reads besides the path graph.
struct RouteWorld {
    uint32_t* crtRand;  // the game thread's CRT rand() state (ucrtbase: x * 214013 + 2531011)
    uint64_t* mwc;      // multiply-with-carry generator 0x286ad30
    const float* playerPos = nullptr;  // player ped matrix translation (CPed +0x90, 4 floats), null without a player
    bool alwaysBias = false;           // byte 0x29cb211
    int32_t biasNodeCount = 0;         // 0x43ddf10
    uint32_t biasNode = kNoNode;       // 0x43ddb00
    int32_t cameraFrame1c = 0;         // int at +0x1c of the frame 0xd6ba20(frame, 0) fills
    std::function<bool(const float pos[3], float radius)> sphereVisible;  // 0x160e10 on the game viewport
    uint32_t timeMs = 0;               // game timer 0x2e97268
    std::span<const PoolVehicle> vehicles;
};

// CPathFind +0x4be8 / +0x4c68: junction nodes the wander passed recently, with the time each was recorded.
struct RecentJunctions {
    uint32_t node[32];
    uint32_t time[32];
    RecentJunctions() {
        for (int i = 0; i < 32; i++) node[i] = kNoNode, time[i] = 0;
    }
};

// 0x1619eb0.
void RouteSearchConstruct(RouteSearch& h);
// 0x161b5b0: a new search from start toward target (flags bit 3: wander instead of routing to the target).
void RouteSearchStart(RouteSearch& h, const float start[4], const float target[4], const float dir[4],
                      const float vel[4], uint32_t flags, const NodeList* preferred);
// 0x16150f0: up to 30 state machine steps; true when the search finished (state 5 or 6 reached).
bool RouteSearchRun(const PathFind& pf, RecentJunctions& junctions, RouteSearch& h, RouteWorld& w);

// Pieces, exported for the oracle.
// 0x161f810: turn class of P -> C -> N (1 straight when the cosine exceeds threshold, 2 right, 4 left, 0 invalid).
int TurnClass(const PathFind& pf, uint32_t p, uint32_t c, uint32_t n, bool* sharp, float* cross, float threshold,
              float* dot);
// 0x161e560: a stopped vehicle (speed < 0.25) overlaps the segment from node n to its other neighbour (not from).
bool StoppedVehicleOnLink(const PathFind& pf, const uint8_t* n, uint32_t from, std::span<const PoolVehicle> vehicles);
// 0x161b940 (param_7 = mustTurn): picks entry idx from entries idx-2 and idx-1; *link = chosen link (relative to
// the node's first link), *found = whether one was taken.
void NextNode(const PathFind& pf, RouteSearch& h, uint32_t idx, uint32_t lanes, int16_t* link, bool* found,
              uint32_t mustTurn, bool pW24Bit31, bool pW20Bit7, bool pW20Bit6, bool notVisible, const float biasDir[3],
              RouteWorld& w);

}  // namespace tse::paths
