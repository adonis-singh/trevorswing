// Differential test of TransitionLedgeGrab 0x1110150 (port/state/ledge_grab.cpp) on recordings made with
// harness/hook/specs/testset/scaled_ledge.spec. Every recorded call is replayed from its recorded inputs (TM
// +0x6e0..+0x810, mover, cache pointers, SSM +0xe38, the two globals, the config the game returned); the port's
// LedgeGrabWorld answers from the recorded callees, which must come in the recorded order with the recorded
// arguments (query, hit, ledge refs, walk distances, standing / hang / wall-run-ledge arguments, capsules,
// mount data, request class and data). The result and TM +0x7fe must match.
// Usage: state_ledge_grab <recordings> <test set>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#include "msm2/state_ledge_grab.h"
#include "tree.h"

using namespace msm2;
using namespace msm2::state;

namespace {

// Callees the port does not call through its world (config, the actor handle, the path component lookups);
// skipped when matching the next expected call.
const std::set<std::string> kPassive = {"sal_grab_cfg", "sal_grab_actor", "sal_grab_path"};

struct Calls final : LedgeGrabWorld {
  const st::Node& on;
  ts::Checker& chk;
  uint64_t base;
  size_t next = 0;
  bool desync = false;
  bool ntvComp, hunter, f1c0, e38;
  std::map<int, uint64_t> capsules;
  alignas(16) uint8_t path[0x80]{};
  int nQuery = 0, nCapsule = 0, nReq = 0, nMount = 0, nWrl = 0;

  Calls(const st::Node& n, ts::Checker& c, uint64_t imageBase) : on(n), chk(c), base(imageBase) {
    ntvComp = st::load<uint64_t>(on.pre_dump("ntvc")) != 0;
    hunter = st::load<uint64_t>(on.pre_dump("hunter")) != 0;
    f1c0 = st::load<uint64_t>(on.pre_dump("f1c0")) != 0;
    e38 = on.pre_dump("e38")[0] != 0;
  }
  void skip() {
    while (next < on.kids.size() && kPassive.count(on.kids[next]->name())) next++;
  }
  bool done() {
    if (desync) return false;
    skip();
    if (next != on.kids.size()) {
      std::fprintf(stderr, "frame %llu: recording has further calls: %s\n", (unsigned long long)on.frame,
                   on.kids[next]->name().c_str());
      chk.eq_u32(0, 1, "call order", on.frame);
      return false;
    }
    return true;
  }
  const st::Node* kid(const char* name) {
    if (desync) return nullptr;
    skip();
    if (next >= on.kids.size() || on.kids[next]->name() != name) {
      std::fprintf(stderr, "frame %llu: expected %s, recording has %s\n", (unsigned long long)on.frame, name,
                   next < on.kids.size() ? on.kids[next]->name().c_str() : "no further call");
      chk.eq_u32(0, 1, "call order", on.frame);
      desync = true;
      return nullptr;
    }
    return on.kids[next++];
  }
  template <class T>
  void eq(const T& got, std::span<const uint8_t> want, const char* what) {
    chk.eq_bytes({reinterpret_cast<const uint8_t*>(&got), sizeof got}, want.subspan(0, sizeof got), what, on.frame);
  }
  void eqf(float got, float want, const char* what) {
    chk.eq_u32(__builtin_bit_cast(uint32_t, got), __builtin_bit_cast(uint32_t, want), what, on.frame);
  }
  static bool al(const st::Node* k) { return k && uint8_t(k->post_regs().rax); }

  bool InNoTraversalVolume() override {
    if (!ntvComp) return false;
    const st::Node* k = kid("sal_grab_ntv");
    return k && k->post_regs().rax != 0;
  }
  bool GrabPressed() override {
    const st::Node* k = kid("sal_grab_pressed");
    if (!k) return false;
    chk.eq_u32(uint32_t(k->pre_regs().rdx), 0xd69724b0, "pressed hash", on.frame);
    eqf(k->pre_regs().xmm_f(2), 0.2f, "pressed time");
    return al(k);
  }
  bool HasHunter() override { return hunter; }
  bool HunterQuery(const wallprobe::LedgeQuery& q, wallprobe::LedgeHit* hit) override {
    const st::Node* k = kid("sal_grab_query");
    if (!k) return false;
    uint8_t got[sizeof q], want[sizeof q];
    std::memcpy(got, &q, sizeof q);
    std::memcpy(want, k->pre_dump("q").data(), sizeof q);
    got[0x65] = got[0x66] = got[0x67] = want[0x65] = want[0x66] = want[0x67] = 0;
    chk.eq_bytes({got, sizeof got}, {want, sizeof want}, "query", on.frame);
    *hit = st::load<wallprobe::LedgeHit>(k->post_dump("hit"));
    nQuery++;
    return al(k);
  }
  void FromHit(ledge::Entry& e, const wallprobe::LedgeHit& h) override {
    const st::Node* k = kid("sal_grab_fromhit");
    if (!k) return;
    eq(h, k->pre_dump("hit"), "0xfa51b0 hit");
    e = st::load<ledge::Entry>(k->post_dump("ref"));
  }
  bool Walk(ledge::Entry& e, int dir, float dist, float* walked) override {
    const st::Node* k = kid(dir ? "sal_grab_walk1" : "sal_grab_walk0");
    if (!k) return false;
    eq(e, k->pre_dump("ref"), "walk ref");
    eqf(dist, k->pre_regs().xmm_f(2), "walk distance");
    e = st::load<ledge::Entry>(k->post_dump("ref"));
    *walked = st::load<float>(k->post_dump("walked"));
    return al(k);
  }
  void WalkOn(ledge::Entry& e, float dist) override {
    const st::Node* k = kid("sal_grab_walkon");
    if (!k) return;
    eq(e, k->pre_dump("ref"), "walk-on ref");
    eqf(dist, k->pre_regs().xmm_f(2), "walk-on distance");
    e = st::load<ledge::Entry>(k->post_dump("ref"));
  }
  uint64_t Resolve(uint64_t handle) override {
    const st::Node* k = kid("sal_grab_resolve");
    if (!k) return 0;
    eq(handle, k->pre_dump("h"), "resolve handle");
    return k->post_regs().rax;
  }
  const uint8_t* LedgePath(uint64_t entity) override {
    for (size_t i = next; i < on.kids.size(); ++i) {
      const st::Node* k = on.kids[i];
      if (k->name() != "sal_grab_path" || k->pre_regs().rcx != entity + 0x58) continue;
      std::memcpy(path + 0x78, k->post_dump("bits").data(), 4);
      return path;
    }
    chk.eq_u32(0, 1, "LedgePath lookup of the resolved entity", on.frame);
    desync = true;
    return path;
  }
  bool PathFlag(const uint8_t*, uint32_t bit) override {
    const st::Node* k = kid("sal_grab_flag");
    if (!k) return false;
    chk.eq_u32(uint32_t(k->pre_regs().rdx), bit, "path flag bit", on.frame);
    return al(k);
  }
  bool StandingLedge(const ledge::Entry& e, float radius) override {
    const st::Node* k = kid("sal_grab_standing");
    if (!k) return false;
    eq(e, k->pre_dump("ref"), "standing ref");
    eqf(radius, k->pre_regs().xmm_f(3), "standing radius");
    return al(k);
  }
  bool HangValid(const Vec3& point, const Vec3& side) override {
    const st::Node* k = kid("sal_grab_hang");
    if (!k) return false;
    eq(point, k->pre_dump("point"), "hang point");
    eq(side, k->pre_dump("side"), "hang side");
    return al(k);
  }
  bool WallRunLedge(const ledge::Entry& e, float radius, float height, bool b4) override {
    const st::Node* k = kid("sal_grab_wrl");
    if (!k) return false;
    eq(e, k->pre_dump("ref"), "wall-run ledge ref");
    eqf(radius, k->pre_regs().xmm_f(2), "wall-run ledge radius");
    eqf(height, k->pre_regs().xmm_f(3), "wall-run ledge height");
    chk.eq_u32(b4, k->pre_dump("stk")[0], "wall-run ledge flag", on.frame);
    nWrl++;
    return al(k);
  }
  int Capsule(const Vec3& from, const Vec3& to, float radius) override {
    const st::Node* k = kid("sal_grab_capsule");
    if (!k) return 0;
    eq(from, k->pre_dump("from"), "capsule from");
    eq(to, k->pre_dump("to"), "capsule to");
    eq(radius, k->pre_dump("radius"), "capsule radius");
    const uint64_t r = k->post_regs().rax;
    if (!r) return 0;
    capsules[++nCapsule] = r;
    return nCapsule;
  }
  Vec3 HitPosition(int hit) override {
    const st::Node* k = kid("sal_grab_hitpos");
    if (!k) return {};
    chk.eq_bytes({reinterpret_cast<const uint8_t*>(&capsules[hit]), 8},
                 {reinterpret_cast<const uint8_t*>(&k->pre_regs().rcx), 8}, "hit position result", on.frame);
    return st::load<Vec3>(k->post_dump("pos"));
  }
  bool HasF1c0() override { return f1c0; }
  uint32_t EntityId(uint64_t handle) override {
    const st::Node* k = kid("sal_grab_entityid");
    if (!k) return 0;
    eq(handle, k->pre_dump("h"), "entity id handle");
    return st::load<uint32_t>(k->post_dump("id"));
  }
  bool Mount(const LedgeMountData& m) override {
    const st::Node* k = kid("sal_grab_mount");
    if (!k) return false;
    auto d = k->pre_dump("data");
    eq(m.id, d.subspan(0), "mount id");
    eq(m.side, d.subspan(4), "mount side");
    eq(m.point, d.subspan(0x10), "mount point");
    eq(m.t, d.subspan(0x28), "mount t");
    eq(m.flag, d.subspan(0x3c), "mount flag");
    eq(uint16_t(1), d.subspan(0x44), "mount +0x44");
    eq(uint8_t(0), d.subspan(0x46), "mount +0x46");
    chk.eq_u32(uint8_t(k->pre_regs().r8), 0, "mount arg 3", on.frame);
    chk.eq_u32(uint8_t(k->pre_regs().r9), 0, "mount arg 4", on.frame);
    nMount++;
    return al(k);
  }
  bool RequestScaledLedge(const LedgeGrabRequest& r) override {
    const st::Node* k = kid("sal_grab_req");
    if (!k) return false;
    const uint64_t cls = base + (r.jump ? 0xb238ee0 : 0xb238de0);
    chk.eq_bytes({reinterpret_cast<const uint8_t*>(&cls), 8},
                 {reinterpret_cast<const uint8_t*>(&k->pre_regs().rdx), 8}, "request class", on.frame);
    auto d = k->pre_dump("data");
    eq(uint8_t(r.jump ? 0x70 : 0x6c), d.subspan(4), "request size");
    eq(r.t, d.subspan(0x37), "request t");
    eq(r.flag, d.subspan(0x3b), "request flag");
    eq(r.anim, d.subspan(0x54), "request anim");
    eq(uint8_t(0), d.subspan(0x60), "request +0x60");
    eq(r.path5, d.subspan(0x65), "request path5");
    eq(uint8_t(1), d.subspan(0x66), "request +0x66");
    if (r.jump) {
      eq(r.second, d.subspan(0x6c), "request second");
      eq(uint16_t(0x101), d.subspan(0x69), "request +0x69");
    } else {
      eq(r.second, d.subspan(0x58), "request second");
      eq(r.scale, d.subspan(0x69), "request scale");
      if (r.f1c0) eq(uint16_t(1), d.subspan(0x61), "request +0x61");
    }
    nReq++;
    return al(k);
  }
  bool KeepButton() override { return e38; }
  void ConsumeGrab() override { kid("sal_grab_consume"); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_ledge_grab"};
  std::set<std::string> keep = {"sal_grab", "sal_grab_ntv", "sal_grab_pressed", "sal_grab_cfg", "sal_grab_query",
                                "sal_grab_path", "sal_grab_fromhit", "sal_grab_walk0", "sal_grab_walk1",
                                "sal_grab_walkon", "sal_grab_resolve", "sal_grab_actor", "sal_grab_standing",
                                "sal_grab_hang", "sal_grab_flag", "sal_grab_wrl", "sal_grab_capsule",
                                "sal_grab_hitpos", "sal_grab_entityid", "sal_grab_mount", "sal_grab_req",
                                "sal_grab_consume"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    ts::Checker chk{"state_ledge_grab"};
    st::Tree tree(rec, keep);
    int n = 0, nTrue = 0, nQuery = 0, nCapsule = 0, nReq = 0, nMount = 0, nWrl = 0;
    for (const st::Node* on : tree.calls("sal_grab")) {
      const ts::Regs& g = on->pre_regs();
      auto tm = on->pre_dump("tm");
      auto mover = on->pre_dump("mover");
      LedgeGrabInput in{};
      in.basis = st::load<Mat4>(tm, 0);
      in.dir = st::load<Vec3>(tm, 0x80);
      in.f7c0 = st::load<uint32_t>(tm, 0xe0), in.f7c4 = st::load<uint32_t>(tm, 0xe4);
      in.f7d0 = st::load<uint32_t>(tm, 0xf0), in.f7d4 = st::load<float>(tm, 0xf4);
      in.f7ff = tm[0x11f], in.f802 = tm[0x122];
      in.g181c = st::load<float>(on->pre_dump("g181c")), in.g7a90 = st::load<float>(on->pre_dump("g7a90"));
      in.moverHeight = st::load<float>(mover, 0), in.moverRadius = st::load<float>(mover, 8);
      in.mover380 = st::load<float>(on->pre_dump("ground")), in.mover45f = on->pre_dump("m45f")[0];
      LedgeGrabConfig cfg{};
      for (const st::Node* k : on->kids)
        if (k->name() == "sal_grab_cfg") cfg = st::load<LedgeGrabConfig>(k->post_dump("cfg"));
      uint8_t f7fe = tm[0x11e];
      Calls calls(*on, chk, rec.image_base);
      const bool got = TransitionLedgeGrab(uint32_t(g.rdx), in, f7fe, cfg, calls);
      if (!calls.done()) continue;
      chk.eq_u32(got, uint8_t(on->post_regs().rax), "result", on->frame);
      chk.eq_u32(f7fe, on->post_dump("f7fe")[0], "TM +0x7fe", on->frame);
      n++;
      nTrue += got;
      nQuery += calls.nQuery, nCapsule += calls.nCapsule, nReq += calls.nReq, nMount += calls.nMount;
      nWrl += calls.nWrl;
    }
    std::fprintf(stderr, "%s: %d calls (%d true); %d queries, %d capsule hits, %d requests, %d mounts, %d wall-run "
                 "ledge\n", st::session_name(dir).c_str(), n, nTrue, nQuery, nCapsule, nReq, nMount, nWrl);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
