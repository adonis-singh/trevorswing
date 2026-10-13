// Oracle test of the participants' final placement and SyncedAnimManagerGame's own virtuals (port/syncanim/finish.cpp, game.cpp):
// the push-apart 0x369dcf0, FinishParticipant 0x36a4530, the participant offset 0x36a09c0, vf10 0x16ec2b0, vf11 0x16ec510 and vf12
// 0x16ec580 from Spider-Man2.exe next to the port on random managers (sam_case.h). Their engine calls are logging stubs
// (sam_fixture.h); the push-apart's three tunables (.data 0xa34dbcc, dd0, dd4) are random per case in the exe image and the same
// values are the port's parameters. Compares the manager and the fake objects byte for byte, the call logs and the results.
// Usage: syncanim_game_oracle <recordings> <test set> [cases]
#include <cmath>

#include "recording.h"
#include "sam_case.h"

using namespace sam;

namespace {

enum Which { kPush, kFinish, kOffset, kOnPart, kReady, kAdjust, kMotion, kCount };
const char* kNames[kCount] = {"PushApart", "FinishParticipant", "ParticipantOffset", "OnParticipant", "ParticipantReady",
                              "AdjustParticipant", "Motion"};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  gDump = std::getenv("DBG") != nullptr;
  auto& o = ts::Oracle::get();
  patch_engine();
  const auto o_push = o.fn<MSABI void* (*)(const void*, Vec3*, const void*)>(0x369dcf0);
  const auto o_finish = o.fn<MSABI void (*)(void*, void*)>(0x36a4530);
  const auto o_offset = o.fn<MSABI void* (*)(const void*, Vec3*, uint32_t, const Vec3*, Vec3*)>(0x36a09c0);
  const auto o_vf10 = o.fn<MSABI void (*)(void*, void*)>(0x16ec2b0);
  const auto o_vf11 = o.fn<MSABI bool (*)(void*, const uint8_t*)>(0x16ec510);
  const auto o_vf12 = o.fn<MSABI void (*)(void*, const uint8_t*, void*)>(0x16ec580);
  const auto o_motion = o.fn<MSABI void (*)(void*, int, Vec3*, Vec3*, Vec3*)>(0x369f210);
  float* const tun = &o.exe.ref<float>(0xa34dbcc);  // .data 0xa34dbcc, dd0, dd4 (dd0 and dd4 are the next two floats at +4 / +8)
  ts::Checker k{"syncanim_game_oracle"};
  int counts[kCount] = {};
  for (int i = 0; i < n; i++) {
    Rng r(uint64_t(i) + 1);
    const int which = int(r.below(kCount));
    counts[which]++;
    setup(r);
    World& w = gw;
    Script& s = S();
    SyncedAnimManager& m = *reinterpret_cast<SyncedAnimManager*>(w.mgr);
    m.vtable = w.mgrVt;
    for (int p = 0; p < kMaxParticipants; p++) m.part[p].id = r.chance(90) ? uint32_t(1 + p + r.below(2)) : uint32_t(r.next());
    m.hostIndex = int(r.below(3));
    m.flags = r.chance(60) ? uint8_t(m.flags | 0x10) : uint8_t(m.flags & ~0x10);
    m.reqKind = int(r.below(4));
    if (r.chance(50)) m.project = 0;
    m.c94 = r.chance(80) ? int(r.below(4)) : int(r.next());
    m.c9c = r.chance(70) ? uint8_t(1 + r.below(3)) : 0;
    m.c9d = r.chance(50) ? 1 : 0;
    m.ca0 = r.chance(50) ? 1 : 0;
    m.ca4 = pick(r, -1, 1);
    m.ca8 = pick(r, -1, 1);
    put<uint32_t>(w.mgr + 0x18, bits(r.chance(80) ? 1.0f : pick(r, 0, 2)));
    const float sameT = m.part[0].clipTime;
    for (auto& p : m.part) {
      p.kind = r.chance(88) ? p.kind % 3 : uint32_t(r.below(8));
      if (r.chance(50)) p.kind = uint32_t(m.hostIndex);
      p.flags = uint8_t(r.next());
      if (r.chance(70)) p.flags |= 8;
      if (r.chance(85)) p.flags &= ~0x20;
      if (r.chance(15)) p.times[2] = sameT;
      if (r.chance(15)) p.times[1] = sameT;
      p.pushVec = r.chance(8) ? Vec3{0, 0, 0} : vec(r, 1.5f);
      if (r.chance(10)) p.pushVec.y = 0;
      if (r.chance(20)) p.localPoint = vec(r, 1.0f);
      if (r.chance(10)) p.pushVec = m.part[r.below(3)].pushVec;
      if (r.chance(5)) p.pushVec = {1e-9f * float(r.below(3)), 0.0f, 1e-9f * float(r.below(3))};
      if (r.chance(10)) p.rates[0] = pick(r, 0, 2);
      if (r.chance(30)) p.handles[0] = uint32_t(r.below(0x100)) | uint32_t(r.next() << 9), p.handles[1] = uint32_t(r.below(0x100));
    }
    if (r.chance(10)) m.part[1].pushVec = {-m.part[0].pushVec.x, m.part[0].pushVec.y, -m.part[0].pushVec.z};
    if (r.chance(6)) m.part[2].pushVec = m.part[1].pushVec;
    if (r.chance(60)) m.part[0].xformCopy = m.part[1].xform;
    for (auto& e : w.ents) put<uint16_t>(e + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.below(4)));
    put<uint16_t>(w.owner + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.below(4)));
    put<uint64_t>(w.owner, r.chance(90) ? uint64_t(w.actorObj) : 0);
    // the push-apart's tunables: the image's own values most of the time, else the cases that matter (0, tiny, NaN, inf)
    PushTunables t;
    static const float kMin[] = {0.0f, 1e-20f, -0.0f, NAN, 1e-9f};
    t.minLength = r.chance(55) ? 0.01f : r.chance(60) ? kMin[r.below(5)] : pick(r, -0.2f, 1.0f);
    t.scale = r.chance(55) ? 1.0f : r.chance(50) ? ext(r) : pick(r, 0.0f, 2.0f);
    t.cap = r.chance(55) ? 1.0f : r.chance(50) ? ext(r) : pick(r, 0.0f, 2.0f);
    tun[0] = t.minLength, tun[1] = t.scale, tun[2] = t.cap;
    const int pi = int(r.below(3)), pj = int(r.below(3));
    const uint32_t id = r.chance(70) ? m.part[r.below(3)].id : uint32_t(r.below(8));
    const bool useAlt = r.chance(30), usePoint = r.chance(30);
    const Vec3 alt = vec(r, 2.0f);
    const uint8_t* const entArg = r.chance(10) ? nullptr : r.chance(40) ? w.owner : w.ents[r.below(kEnts)];
    const Participant* const self = r.chance(85) ? &m.part[pj] : &m.part[pi];
    // structured push vectors: the boundary of the tiny test (a pair whose squared lengths add to exactly 1e-15), equal lengths in
    // different directions, and the self participants (the first one and the host) at zero
    const int pmode = int(r.below(100));
    if (pmode < 8 || (pmode < 16 && (which == kPush || which == kFinish))) {
      const Vec3 zero{0, 0, 0};
      for (auto& p : m.part) p.pushVec = pmode < 8 ? Vec3{__builtin_bit_cast(float, 0x3307c5e4u), 0.0f, __builtin_bit_cast(float, 0x3061ac1bu)}
                                                   : (r.chance(50) ? Vec3{pick(r, 0.0f, 1.0f), 0, 0} : Vec3{0, 0, pick(r, 0.0f, 1.0f)});
      m.part[0].pushVec = zero;
      m.part[m.hostIndex].pushVec = zero;
      const_cast<Participant*>(self)->pushVec = zero;
      if (pmode >= 8) {
        const float a = pick(r, 0.1f, 1.0f);
        for (auto& p : m.part) p.pushVec = r.chance(50) ? Vec3{r.chance(50) ? a : -a, 0, 0} : Vec3{0, 0, r.chance(50) ? a : -a};
        if (r.chance(60)) m.part[0].pushVec = zero, m.part[m.hostIndex].pushVec = zero, const_cast<Participant*>(self)->pushVec = zero;
      }
      if (pmode < 8) t.minLength = r.chance(50) ? 0.0f : 1e-20f, tun[0] = t.minLength;
    }
    // a NaN storm: many floats of the participants and the anchor are NaNs of different payloads, so operand orders show
    if (r.chance(8)) {
      const auto st = [&](float& f) {
        if (r.chance(35)) f = ext(r);
      };
      for (auto& p : m.part) {
        for (float* f : {&p.pushVec.x, &p.pushVec.y, &p.pushVec.z, &p.localPoint.x, &p.localPoint.y, &p.localPoint.z, &p.shift.x, &p.shift.y,
                         &p.shift.z, &p.posePos.x, &p.posePos.y, &p.posePos.z, &p.posB.x, &p.posB.y, &p.posB.z, &p.rates[0], &p.rates[1]})
          st(*f);
        for (Mat4* mat : {&p.locator0, &p.locator2, &p.xform, &p.xformCopy})
          for (auto& row : mat->r)
            for (float* f : {&row.x, &row.y, &row.z}) st(*f);
        st(p.samples[0].p.x), st(p.samples[0].q.x), st(p.samples[0].q.w);
      }
      for (auto& row : m.anchor.r)
        for (float* f : {&row.x, &row.y, &row.z}) st(*f);
      st(m.ca4), st(m.ca8);
    }
    // the motion: windows in order with the clip limit around them, the actor object's matrix and lengths, the poses
    if (which == kMotion) {
      for (auto& p : m.part) {
        float t = r.uni(-0.3f, 0.2f);
        for (auto& tm : p.times) {
          tm = r.chance(3) ? ext(r) : t;
          if (!r.chance(12)) t += r.uni(0.0f, 0.3f);
        }
        p.clipLimit = r.chance(35) ? p.times[r.below(6)] : r.chance(3) ? ext(r) : r.uni(-0.5f, 1.5f);
        if (r.chance(85)) p.flags |= 2;
        if (r.chance(50)) p.flags |= 0x80; else p.flags &= ~0x80;
        if (r.chance(50)) p.flags2 |= 0x10; else p.flags2 &= ~0x10;
        p.posC = vec(r, 2.0f);
        p.posB = vec(r, 1.5f);
        p.posePos = r.chance(25) ? p.posB : vec(r, 1.5f);
        if (r.chance(10)) p.posC = {0, 0, 0};
        p.shift = vec(r, 0.3f);
        p.xformCopy = xform(r, 3);
        if (r.chance(15)) p.xformCopy.r[3] = r.chance(50) ? m.part[0].xformCopy.r[3] : Vec4{0, 0, 0, 1};
      }
      Mat4 om = xform(r, 3);
      // the boundaries: a total of exactly 0.001 (|posC| alone, the rest zero), a squared distance of exactly 1e-15 in the second window
      // (a pair whose squares add to it, the object and the shift at zero), and the clip limit inside the second window for it
      if (r.chance(5)) {
        for (auto& p : m.part) {
          p.posC = r.chance(50) ? Vec3{0.001f, 0, 0} : Vec3{0, 0, 0.001f};
          p.posePos = p.posB;
        }
      }
      if (r.chance(5)) {
        om.r[3] = {0, 0, 0, 1};
        for (auto& p : m.part) {
          p.shift = {0, 0, 0};
          p.xformCopy.r[3] = {__builtin_bit_cast(float, 0x3307c5e4u), 0.0f, __builtin_bit_cast(float, 0x3061ac1bu), 1.0f};
          p.times[0] = 0.1f, p.times[1] = 0.5f, p.clipLimit = 0.3f;
          p.flags |= 2;
          p.flags &= ~0x80;
        }
      }
      // a NaN storm (operand orders only show with NaNs of different payloads meeting)
      if (r.chance(8)) {
        const auto st = [&](float& f) {
          if (r.chance(30)) f = ext(r);
        };
        for (auto& p : m.part) {
          for (float* f : {&p.posC.x, &p.posC.y, &p.posC.z, &p.posB.x, &p.posB.y, &p.posB.z, &p.posePos.x, &p.posePos.y, &p.posePos.z,
                           &p.shift.x, &p.shift.y, &p.shift.z, &p.poseQuat.x, &p.poseQuat.w, &p.quatC.x, &p.quatC.y, &p.anchorQuat.x})
            st(*f);
          for (auto& row : p.xformCopy.r)
            for (float* f : {&row.x, &row.y, &row.z}) st(*f);
        }
        for (auto& row : om.r)
          for (float* f : {&row.x, &row.y, &row.z}) st(*f);
      }
      std::memcpy(w.actorObj, &om, sizeof om);
      if (r.chance(10)) { put<float>(w.actorObj + 0x30, 0.0f), put<float>(w.actorObj + 0x34, 0.0f), put<float>(w.actorObj + 0x38, 0.0f); }
      put<float>(w.actorObj + 0x74, r.chance(75) ? r.uni(0.1f, 3.0f) : pick(r, -1, 2));
      put<float>(w.actorObj + 0x78, r.chance(75) ? r.uni(0.1f, 3.0f) : pick(r, -1, 2));
      if (r.chance(8)) put<float>(w.actorObj + 0x74, 0.0f);
      if (r.chance(8)) put<float>(w.actorObj + 0x78, 0.0f);
      w.actorObj[0x5f] = 0;
    }
    std::memcpy(&gpre, &w, sizeof w);
    alignas(16) Vec3 out{}, point{};
    alignas(16) Vec3 mb{}, mc{}, wantMb{}, wantMc{};
    Vec3* const pa = r.chance(85) ? &out : nullptr;
    Vec3* const pb = r.chance(85) ? &mb : nullptr;
    Vec3* const pc = r.chance(85) ? &mc : nullptr;
    Vec3 wantOut{}, wantPoint{};
    uint64_t want = 0, got = 0;

    s.reset();
    switch (which) {
      case kPush: o_push(w.mgr, &out, self); break;
      case kFinish: o_finish(w.mgr, &m.part[pi]); break;
      case kOffset: o_offset(w.mgr, &out, id, useAlt ? &alt : nullptr, usePoint ? &point : nullptr); break;
      case kOnPart: o_vf10(w.mgr, &m.part[pi]); break;
      case kReady: want = o_vf11(w.mgr, entArg); break;
      case kAdjust: o_vf12(w.mgr, entArg == nullptr ? w.owner : entArg, &m.part[pi]); break;
      case kMotion: o_motion(w.mgr, int(id), pa, pb, pc); break;
    }
    std::memcpy(&gpost, &w, sizeof w);
    const std::vector<uint8_t> wantLog = s.log;
    wantOut = out, wantPoint = point, wantMb = mb, wantMc = mc;
    std::memcpy(&w, &gpre, sizeof w);

    s.reset();
    PortEnv env;
    env.push = t;
    out = {}, point = {}, mb = {}, mc = {};
    switch (which) {
      case kPush: out = PushApart(m, self, t); break;
      case kFinish: FinishParticipant(m, m.part[pi], t); break;
      case kOffset: out = ParticipantOffset(m, id, useAlt ? &alt : nullptr, usePoint ? &point : nullptr, env); break;
      case kOnPart: OnParticipant(m, m.part[pi], env); break;
      case kReady: got = ParticipantReady(m, entArg, env); break;
      case kAdjust: AdjustParticipant(m, entArg == nullptr ? w.owner : entArg, m.part[pi], env); break;
      case kMotion: Motion(m, int(id), pa, pb, pc, env); break;
    }
    if (which == kReady) got &= 0xff, want &= 0xff;
    const auto failedBefore = k.failed;
    k.eq_bytes({w.mgr, sizeof w.mgr}, {gpost.mgr, sizeof gpost.mgr}, "manager", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&w) + sizeof w.mgr, sizeof w - sizeof w.mgr},
               {reinterpret_cast<const uint8_t*>(&gpost) + sizeof w.mgr, sizeof w - sizeof w.mgr}, "objects", i);
    k.eq_bytes(s.log, wantLog, "calls", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 8}, {reinterpret_cast<const uint8_t*>(&want), 8}, "result", i);
    if (which == kPush || which == kOffset || which == kMotion)
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&out), 12}, {reinterpret_cast<const uint8_t*>(&wantOut), 12}, "vector", i);
    if (which == kMotion) {
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&mb), 12}, {reinterpret_cast<const uint8_t*>(&wantMb), 12}, "facing", i);
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&mc), 12}, {reinterpret_cast<const uint8_t*>(&wantMc), 12}, "up", i);
    }
    if (which == kOffset)
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&point), 12}, {reinterpret_cast<const uint8_t*>(&wantPoint), 12}, "point", i);
    if (gDump && k.failed != failedBefore) std::fprintf(stderr, "case %d %s failed\n", i, kNames[which]);
  }
  for (int q = 0; q < kCount; q++) std::fprintf(stderr, "%s: %d cases\n", kNames[q], counts[q]);
  return k.report();
}
