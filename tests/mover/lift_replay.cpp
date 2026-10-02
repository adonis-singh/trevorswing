// port/mover/lift.cpp replayed on recordings made with harness/hook/specs/testset/mover_lift.spec: each hero manager
// batch 0x10bbd60 starts from the manager's lifts and the MoverStandard before the call, runs the joint lift (when
// the batch read a joint: hmm_jposed / hmm_jmat inside it) and UpdateLifts with the batch's dt and actor, and must
// give the lifts after the call and every MoverStandard field the update writes.
#include <cstdio>
#include <cstring>

#include "../common/recording.h"
#include "msm2/mover_lift.h"

namespace {

using msm2::Vec3;
using msm2::mover::LiftActor;
using msm2::mover::MoverLifts;
using msm2::mover::MoverStandard;

// The sub-hook call recorded between the batch's pre and post records on the same thread, or null.
const ts::Call* inside(const std::vector<ts::Call>& v, size_t& i, const ts::Call& u) {
  while (i < v.size() && v[i].pre < u.pre) ++i;
  if (i < v.size() && v[i].post < u.post && v[i].pre->tid == u.pre->tid) return &v[i++];
  return nullptr;
}

// MoverStandard byte ranges 0x350daf0 writes: capsule offset .. +0x57, radius and push speed +0x78..+0x7f, +0x89,
// probe offset +0x8c..+0x97, +0xb8, +0xbc..+0xc7, +0xdc, +0xe0..+0xef, +0xf4, +0x100.
constexpr struct {
  uint32_t off, len;
  const char* what;
} kWritten[] = {{0x4c, 12, "capsule offset"}, {0x78, 8, "capsule radius, push speed"}, {0x89, 1, "capsule world"},
                {0x8c, 12, "probe offset"},   {0xb8, 1, "probe world"},   {0xbc, 12, "offset +0xbc"},
                {0xdc, 1, "world +0xdc"},     {0xe0, 16, "offset +0xe0, +0xec"}, {0xf4, 4, "+0xf4"},
                {0x100, 1, "world +0x100"}};

uint64_t session(ts::Checker& k, const std::string& dir, uint64_t& joints) {
  const ts::Recording rec = ts::Recording::load(dir, {"hmm_upd", "hmm_jposed", "hmm_jmat"});
  if (!rec.hook_by_name("hmm_upd")) return 0;
  const std::vector<ts::Call> upd = rec.calls("hmm_upd"), jp = rec.calls("hmm_jposed"), jm = rec.calls("hmm_jmat");
  const uint64_t before = k.checked;
  size_t ip = 0, im = 0;
  for (const ts::Call& c : upd) {
    const std::span<const uint8_t> mgr = c.pre_dump("mgr");
    MoverLifts l;
    std::memcpy(&l, mgr.data(), sizeof l);
    MoverStandard m;
    std::memcpy(&m, c.pre_dump("mv").data(), sizeof m);
    const std::span<const uint8_t> a = c.pre_dump("actor");
    LiftActor actor;
    std::memcpy(&actor.m, a.data(), sizeof actor.m);
    actor.scale = ts::at<Vec3>(a, 0x70);
    const ts::Call* posed = inside(jp, ip, c);
    const ts::Call* joint = posed ? posed : inside(jm, im, c);
    if (joint) {
      msm2::mover::JointLift(l, m, ts::at<Vec3>(joint->post_dump("m"), 0x30));
      joints++;
    }
    msm2::mover::UpdateLifts(l, m, &actor, c.pre_regs().xmm_f(1));
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&l), sizeof l}, c.post_dump("lifts"), "lifts after the batch",
               c.frame);
    const std::span<const uint8_t> want = c.post_dump("mv");
    const auto* got = reinterpret_cast<const uint8_t*>(&m);
    for (const auto& w : kWritten) k.eq_bytes({got + w.off, w.len}, want.subspan(w.off, w.len), w.what, c.frame);
  }
  std::printf("%s: %zu batches\n", dir.c_str(), upd.size());
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"lift_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0, joints = 0;
  for (const std::string& d : dirs) n += session(k, d, joints);
  if (!n) {
    std::printf("no mover_lift recordings\n");
    return 1;
  }
  std::printf("%llu batches read a joint\n", (unsigned long long)joints);
  return k.report();
}
