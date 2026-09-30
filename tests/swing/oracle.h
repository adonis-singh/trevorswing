// The original MSM2 code as an oracle: Spider-Man2.exe and Wine's ucrtbase.dll (the CRT the recordings ran
// with) mapped into this process. Used to check that a recorded pre state is complete (the original code
// reproduces the recorded post state) and to diff the port against the original function by function.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "pe.h"
#include "physics_case.h"

namespace ts {

struct Oracle {
  PeImage exe, ucrt;
  static Oracle& get();  // loads once; exe math imports resolved to ucrtbase exports
  template <class F> F fn(uint64_t rva) const { return reinterpret_cast<F>(exe.base + rva); }
  template <class F> F crt(const char* name) const { return reinterpret_cast<F>(ucrt.export_va(name)); }
};

// Fake game objects for one Physics call, at fixed addresses (arena at 0x300000000).
struct PhysicsWorld {
  uint8_t *drv, *cache, *trk, *mover, *camera, *player, *cfgtab, *swcfg0, *swcfg1, *actor, *actorxf, *proc, *plat;
  // Copies a recorded case into the fake objects and rewrites the pointers the code follows.
  void load(const PhysicsCase& c);
};
PhysicsWorld& physics_world();

struct PhysicsResult {
  std::vector<uint8_t> drv;
  std::array<float, 3> disp;
  std::array<uint8_t, 16> camhint;
  uint32_t trk76c;
  int query_errors;  // world queries made more often than recorded, or recorded ones not made
};

// Runs the original Physics 0x1334640 on a recorded case, world queries answered from the recording.
PhysicsResult run_original_physics(const PhysicsCase& c);

// Replay queues used by the stubs (exposed so single-function oracle calls can reuse them).
struct QueryReplay {
  const PhysicsCase* c = nullptr;
  size_t fp = 0, gh = 0, pv = 0, pd = 0, cam = 0;
  int errors = 0;
  void reset(const PhysicsCase* cs) { *this = QueryReplay{}; c = cs; }
  int leftover() const;
};
QueryReplay& query_replay();

// Rebases a game pointer stored in a dump: a pointer into the game's tracker becomes the same offset in ours.
uint64_t rebase_trk(const PhysicsCase& c, uint64_t game_ptr, const PhysicsWorld& w);

}  // namespace ts
