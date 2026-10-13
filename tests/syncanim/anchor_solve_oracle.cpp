// Oracle test of the anchor solve of SyncedAnimManagerGame (port/syncanim/anchor_solve.cpp, msm2/synced_anim.h): the
// original 0x36a25d0 (SolveAnchor), 0x36a0180 (SyncMatrix), 0x369d460 (ApplyTags) and 0x369be80 (ModifierStep) from
// Spider-Man2.exe next to the port on random managers. The math library (QuatToMatrix, Mat4_Mul, InverseRigid,
// BasisFromDirection, RotateAxisAngle, Atan2, the CRT's acosf / asinf, ...) runs for real; every engine call is a
// logging stub (sam_fixture.h). Compares the whole manager and every fake object byte for byte, the call logs and the
// returned values.
// Usage: syncanim_anchor_solve_oracle <recordings> <test set> [cases]
#include <cmath>

#include "recording.h"
#include "sam_case.h"

using namespace sam;

namespace {



void boundary(Rng& r) {
  World& w = gw;
  SyncedAnimManager& m = *reinterpret_cast<SyncedAnimManager*>(w.mgr);
  // boundary sampling: a short way to steer by (0.05), a heading and a turn axis near their limits
  const Participant& rh = m.part[m.hostIndex];
  if (m.hostIndex != 0 && (m.mode == 2 || m.mode == 3) && r.chance(15)) {
    const Mat4& X = rh.xform;
    const sf px = rh.localPoint.x, py = rh.localPoint.y, pz = rh.localPoint.z;
    const Vec3 p{float((py * X.r[1].x + px * X.r[0].x) + (pz * X.r[2].x + X.r[3].x)),
                 float((px * X.r[0].y + py * X.r[1].y) + (pz * X.r[2].y + X.r[3].y)),
                 float((py * X.r[1].z + px * X.r[0].z) + (pz * X.r[2].z + X.r[3].z))};
    static const float L[] = {0.03f, 0.0499f, 0.05f, 0.0501f, 0.07f, 1e-4f};
    const float l = L[r.below(6)];
    const Vec3 B = {p.x - l, p.y - (m.mode == 3 ? l * 0.3f : 0.0f), p.z};
    Participant& r0 = m.part[0];
    if (m.kind == 0) r0.xform.r[3] = {B.x, B.y, B.z, 1.0f};
    else r0.locator2.r[3] = {B.x, B.y, B.z, 1.0f};
  }
  if (r.chance(10)) {  // the heading's length near 1e-4 .. 1e-3
    Participant& r0 = m.part[0];
    const float e = r.chance(50) ? 1.5e-4f : 8e-4f;
    r0.locator0.r[3].x = e * r.uni(0.7f, 1.4f), r0.locator0.r[3].z = e * r.uni(0.7f, 1.4f);
  }
  if (r.chance(10)) {  // the pose's offset from the second frame's point near 0.05
    Participant& r0 = m.part[0];
    const float e = r.chance(50) ? 0.05f : 0.049f;
    r0.posePos = {r0.posB.x + e, r0.posB.y, r0.posB.z};
    r0.poseQuat = {0, 0, 0, 1}, r0.quatB = {0, 0, 0, 1};
  }
}


}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  gDump = std::getenv("DBG") != nullptr;
  auto& o = ts::Oracle::get();
  patch_engine();
  // ts::Oracle's own patches (the swing physics' stubs) are not reached by this code.
  using FSolve = MSABI void (*)(void*, float);
  using FSync = MSABI const void* (*)(void*, int);
  using FTags = MSABI void (*)(void*, const void*, const void*);
  using FMod = MSABI void* (*)(void*, void*, float, void*, void*, void*);
  const auto o_solve = o.fn<FSolve>(0x36a25d0);
  const auto o_sync = o.fn<FSync>(0x36a0180);
  const auto o_tags = o.fn<FTags>(0x369d460);
  const auto o_mod = o.fn<FMod>(0x369be80);
  ts::Checker k{"syncanim_anchor_solve_oracle"};
  static const char* kNames[] = {"SolveAnchor", "SyncMatrix", "ApplyTags", "ModifierStep"};
  int counts[4] = {};
  for (int i = 0; i < n; i++) {
    Rng r(uint64_t(i) + 1);
    const int which = r.chance(70) ? 0 : int(1 + r.below(3));
    counts[which]++;
    setup(r);
    if (which == 0) boundary(r);
    World& w = gw;
    Script& s = S();
    SyncedAnimManager& m = *reinterpret_cast<SyncedAnimManager*>(w.mgr);
    const float dt = r.chance(5) ? ext(r) : r.uni(0, 0.05f);
    // the entry's arguments
    int idx = int(r.below(3));
    if (r.chance(30)) idx = m.cacheIndex;
    const uint8_t* actor = r.chance(10) ? nullptr : r.chance(45) ? w.owner : w.ents[r.below(kEnts)];
    const uint8_t* graph = r.chance(10) ? nullptr : w.gowners[r.below(kOwners)];
    if (which == 2 && actor != nullptr && r.chance(40)) m.part[r.below(3)].id = EntityView{actor}.ParticipantId();
    uint8_t* mod = w.mods[r.below(kMods)];
    void* ownerArg = w.comps[r.below(kComps)];
    std::memcpy(&gpre, &w, sizeof w);
    alignas(16) uint8_t outBuf[64] = {};
    const void* gotRet = nullptr;
    const void* wantRet = nullptr;

    // the original
    s.reset();
    switch (which) {
      case 0: o_solve(w.mgr, dt); break;
      case 1: wantRet = o_sync(w.mgr, idx); break;
      case 2: o_tags(w.mgr, actor, graph); break;
      case 3: wantRet = o_mod(mod, outBuf, dt, w.mgr, w.mgr + 0xc08, ownerArg); break;
    }
    std::memcpy(&gpost, &w, sizeof w);
    std::vector<uint8_t> wantLog = s.log;
    alignas(16) uint8_t wantOut[64];
    std::memcpy(wantOut, outBuf, 64);
    std::memcpy(&w, &gpre, sizeof w);

    // the port
    s.reset();
    PortEnv env;
    alignas(16) uint8_t gotOut[64] = {};
    switch (which) {
      case 0: SolveAnchor(m, dt, env); break;
      case 1: gotRet = &SyncMatrix(m, idx, env); break;
      case 2: ApplyTags(m, actor, GraphOwnerView{graph}, env); break;
      case 3: {
        const Mat4 res = ModifierStep(m, mod, dt, m.anchor, ownerArg, env);
        std::memcpy(gotOut, &res, 64);
        wantRet = nullptr;
        break;
      }
    }
    k.eq_bytes({reinterpret_cast<const uint8_t*>(w.mgr), sizeof w.mgr}, {gpost.mgr, sizeof gpost.mgr}, "manager", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&w) + sizeof w.mgr, sizeof w - sizeof w.mgr},
               {reinterpret_cast<const uint8_t*>(&gpost) + sizeof w.mgr, sizeof w - sizeof w.mgr}, "objects", i);
    k.eq_bytes(s.log, wantLog, "calls", i);
    if (which == 1) k.eq_u32(gotRet == w.mgr + 0xbc8, wantRet == w.mgr + 0xbc8, "returned cache", i);
    if (which == 3) k.eq_bytes({gotOut, 64}, {wantOut, 64}, "modifier result", i);
    if (gDump && k.failed && k.failed < 4) {
      std::fprintf(stderr, "case %d %s\n", i, kNames[which]);
      for (size_t q = 0; q < sizeof w.mgr; q += 4)
        if (std::memcmp(w.mgr + q, gpost.mgr + q, 4))
          std::fprintf(stderr, "  mgr+%03zx got %08x want %08x\n", q, ld<uint32_t>(w.mgr + q), ld<uint32_t>(gpost.mgr + q));
      std::fprintf(stderr, "  log sizes %zu / %zu\n", s.log.size(), wantLog.size());
    }
  }
  for (int q = 0; q < 4; q++) std::fprintf(stderr, "%s: %d cases\n", kNames[q], counts[q]);
  return k.report();
}
