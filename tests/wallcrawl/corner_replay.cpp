// Recorded check of the wall crawl Corner (harness/hook/specs/testset/wallcrawl.spec): every recorded shared
// OnEnter 0x13dd150, batch A 0x13dd4f0, driver OnEnter 0x13df780 and driver batch A 0x13dfba0 runs through
// CornerOnEnter, CornerFrame, CornerLocalOnEnter and CornerLocalFrame, with a CornerWorld that answers the engine
// calls from the calls the game made inside that call (the wcc_* and wccl_* hooks, clip instances, anim time,
// facing; per hook, in call order) and checks the arguments the port passes. Compared: the state at return
// (shared OnEnter: every field it writes; the bases come from HeroStateWallCrawlBase(Local)::OnEnter, so they
// are taken from the recording) and that the port made exactly the engine calls the game made.
// Usage: wallcrawl_corner_replay <recordings dir> <test set file> [session dir]
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <set>

#include "msm2/wallcrawl_corner.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallcrawl;

namespace {

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

bool inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
}

// Engine calls inside the Corner code the world consumes.
const char* const kHooks[] = {"wcc_getvar", "wcc_setvar", "wcc_clipsel", "wcc_clipvar", "wcc_event",
                              "wcc_cliproot", "wcc_bone", "wcc_release", "wcc_request", "wcc_alen",
                              "wcc_mup",     "wcc_mmove", "wcc_mface",   "wcc_mstop",   "wrx_anim_inst",
                              "wrx_anim_ltime", "wc_setfacing", "wccl_pressed", "wccl_cfg",  "wccl_stick",
                              "wccl_rate"};

struct ReplayWorld final : CornerWorld {
  ts::Checker& k;
  const ts::Call& outer;
  std::map<std::string, std::deque<const ts::Call*>> q;
  Mat4 actor{};
  std::span<const uint8_t> postBase;  // OnEnter: the base the recorded HeroStateWallCrawlBase(Local)::OnEnter left
  CornerShared* s = nullptr;
  CornerLocal* d = nullptr;
  bool attitude = false, crawlBit = false;
  std::span<const uint8_t> clip;      // the instance the last SelectClip resolved (+0x400 length)
  RootMotion root{};                  // graph +0x5b0 as batch A read it

  ReplayWorld(ts::Checker& k, const ts::Call& o) : k(k), outer(o) {}

  const ts::Call& take(const char* hook) {
    std::deque<const ts::Call*>& d = q[hook];
    if (d.empty()) {
      std::fprintf(stderr, "frame %llu: the port calls %s more often than the game\n",
                   (unsigned long long)outer.frame, hook);
      __builtin_trap();
    }
    const ts::Call* c = d.front();
    d.pop_front();
    return *c;
  }
  void eq(const void* got, std::span<const uint8_t> want, size_t n, const char* what) {
    k.eq_bytes(span_of(got, n), want.first(n), what, outer.frame);
  }
  void eqf(float got, float want, const char* what) { eq(&got, span_of(&want, 4), 4, what); }
  void equ(uint64_t got, uint64_t want, const char* what) { k.eq_u32(uint32_t(got), uint32_t(want), what, outer.frame); }

  // ---- shared state
  void BaseOnEnter() override { std::memcpy(&s->base, postBase.data(), sizeof s->base); }
  void BaseOnExit() override { std::abort(); }
  void BaseRefresh() override { std::abort(); }
  Mat4 ActorTransform() override { return actor; }
  Vec3 ActorPosition() override { return {actor.r[3].x, actor.r[3].y, actor.r[3].z}; }
  float GraphGet(uint32_t hash, uint8_t mode) override {
    const ts::Call& c = take("wcc_getvar");
    equ(hash, c.pre_regs().r8, "graph get hash");
    equ(mode, uint8_t(c.pre_regs().r9), "graph get mode");
    return ts::at<float>(c.post_dump("v"), 0);
  }
  void GraphVar(uint32_t hash, float v) override {
    const ts::Call& c = take("wcc_setvar");
    equ(hash, c.pre_regs().rdx, "graph var hash");
    eqf(v, c.pre_regs().xmm_f(2), "graph var value");
  }
  bool AttitudeAlert() override { return attitude; }
  bool SelectClip(uint32_t hash) override {
    equ(hash, take("wcc_clipsel").pre_regs().r8, "clip select hash");
    const ts::Call& c = take("wrx_anim_inst");
    if (!c.post_regs().rax) return false;
    clip = c.post_dump("clip");
    return true;
  }
  void ClipVar(float v) override {
    const ts::Call& c = take("wcc_clipvar");
    eqf(v, c.pre_regs().xmm_f(1), "clip var value");
    equ(0x9ddabf5c, c.pre_regs().r8, "clip var hash");
  }
  float ClipEvent(uint32_t ev) override { return event(ev); }
  float ClipLength() override { return ts::at<float>(clip, 0x400); }
  RootMotion ClipRootMotion(float t0, float t1) override {
    const ts::Call& c = take("wcc_cliproot");
    eqf(t0, c.pre_regs().xmm_f(2), "clip root t0");
    eqf(t1, c.pre_regs().xmm_f(3), "clip root t1");
    return ts::at<RootMotion>(c.post_dump("out"), 0);
  }
  Mat4 ClipBone() override {
    const ts::Call& c = take("wcc_bone");
    equ(0xbc899af4, ts::at<uint32_t>(c.pre_dump("stk"), 0x28), "clip bone joint");
    return ts::at<Mat4>(c.post_dump("out"), 0);
  }
  void ClipRelease() override { take("wcc_release"); }
  void MoverFlags(bool) override {}
  void GroundProcOn() override {}
  void GroundProcOff() override { std::abort(); }
  void GraphMode(bool) override {}
  bool GraphRequest(uint32_t anim) override {
    equ(anim, take("wcc_request").pre_regs().r8, "graph request clip");
    return take("wrx_anim_inst").post_regs().rax != 0;
  }
  float ActorEvent(uint32_t ev) override { return event(ev); }
  float event(uint32_t ev) {
    const ts::Call& c = take("wcc_event");
    equ(ev, c.pre_regs().r8, "clip event hash");
    return c.post_regs().xmm_f(0);
  }
  bool HasGraph() override { std::abort(); }
  void GraphRestart() override { std::abort(); }
  bool NextIsCrawl() override { std::abort(); }
  void BodyProcExit() override { std::abort(); }
  void AudioOff() override { std::abort(); }
  void MoverRelease() override { std::abort(); }
  void MoverUp(const Vec3& up) override { eq(&up, take("wcc_mup").pre_dump("up"), 12, "mover up"); }
  void MoverModes(int32_t, int32_t) override {}
  void MoverF104(const Vec3&) override { std::abort(); }
  void MoverFacing(const Vec3& f) override { eq(&f, take("wcc_mface").pre_dump("f"), 12, "mover facing"); }
  void MoverMove(const Vec3& d, const Mat3& rot) override {
    const ts::Call& c = take("wcc_mmove");
    eq(&d, c.pre_dump("d"), 12, "mover move displacement");
    eq(&rot, c.pre_dump("rot"), sizeof rot, "mover move rotation");
  }
  void HmmFacing(const Vec3& f) override { eq(&f, take("wc_setfacing").pre_dump("v"), 12, "HMM facing"); }
  bool HasMover() override { return true; }
  bool ClipEnded() override { std::abort(); }
  bool ClipInstance(float*, float*) override { std::abort(); }
  float AnimTime() override { return take("wrx_anim_ltime").post_regs().xmm_f(0); }
  float AnimLength() override { return take("wcc_alen").post_regs().xmm_f(0); }
  RootMotion GraphFrameRoot() override { return root; }
  bool CrawlBit() override { return crawlBit; }
  void LandAudio() override {}
  void MoverStop() override { take("wcc_mstop"); }
  void LeaveCrawl() override { std::abort(); }

  // ---- driver
  void DriverOnEnter() override { std::memcpy(&d->b, postBase.data(), sizeof d->b); }
  void Tracker58(bool) override {}
  void CameraCallback() override {}
  void CameraExit(bool) override { std::abort(); }
  void TmWindow() override { std::abort(); }
  void DriverOnExit() override { std::abort(); }
  bool Pressed(uint32_t hash) override {
    const ts::Call& c = take("wccl_pressed");
    equ(hash, c.pre_regs().rdx, "pressed button");
    return uint8_t(c.post_regs().rax);
  }
  float StickMag() override { return take("wccl_stick").post_regs().xmm_f(0); }
  float StickFull() override { return ts::at<float>(take("wccl_cfg").post_dump("full"), 0); }
  void GraphRate(float r) override { eqf(r, take("wccl_rate").pre_regs().xmm_f(1), "graph rate"); }
  bool Tm2a8() override { std::abort(); }
  bool TmC8() override { std::abort(); }
  bool Tm70() override { std::abort(); }
  bool Tm68() override { std::abort(); }
  bool Tm538() override { std::abort(); }
  bool Tm530() override { std::abort(); }

  void leftover() {
    for (auto& [h, left] : q) {
      const uint64_t n = left.size();
      k.eq_bytes(span_of(&n, 8), span_of("\0\0\0\0\0\0\0\0", 8), ("calls the port did not make: " + h).c_str(),
                 outer.frame);
    }
  }
};

std::deque<const ts::Call*> within(const std::vector<ts::Call>& calls, size_t& cur, const ts::Call& outer) {
  while (cur < calls.size() && calls[cur].pre < outer.pre) cur++;
  std::deque<const ts::Call*> out;
  for (size_t i = cur; i < calls.size() && calls[i].pre < outer.post; ++i)
    if (inside(calls[i], outer)) out.push_back(&calls[i]);
  return out;
}

// The 0x94-byte request (0x13dd7c0) at its offsets.
CornerData request(std::span<const uint8_t> td) {
  CornerData d{};
  d.entity = ts::at<uint32_t>(td, 0x24);
  d.dir = ts::at<Vec3>(td, 0x2c);
  d.pos = ts::at<Vec3>(td, 0x38);
  d.point = ts::at<Vec3>(td, 0x54);
  d.normal = ts::at<Vec3>(td, 0x60);
  d.walkPoint = ts::at<Vec3>(td, 0x6c);
  d.walkNormal = ts::at<Vec3>(td, 0x78);
  d.last = ts::at<Vec3>(td, 0x84);
  d.inside = ts::at<uint8_t>(td, 0x90);
  d.turn = ts::at<uint8_t>(td, 0x91);
  return d;
}

uint64_t session(ts::Checker& k, const std::string& dir) {
  std::set<std::string> keep(std::begin(kHooks), std::end(kHooks));
  keep.insert({"wc_corner_on", "wc_corner_a", "wc_cornerl_on", "wc_cornerl_a"});
  ts::Recording rec = ts::Recording::load(dir, keep);
  if (!rec.hook_by_name("wccl_pressed")) {
    std::printf("%s: no Corner replay hooks\n", dir.c_str());
    return 0;
  }
  std::map<std::string, std::vector<ts::Call>> calls;
  for (const char* h : kHooks) calls[h] = rec.calls(h);
  const uint64_t before = k.checked;
  size_t enters = 0, frames = 0;

  std::map<std::string, size_t> cur;
  for (const ts::Call& c : rec.calls("wc_corner_on")) {
    ReplayWorld w(k, c);
    for (const char* h : kHooks) w.q[h] = within(calls[h], cur[h], c);
    const std::span<const uint8_t> post = c.post_dump("st");
    alignas(16) CornerShared s;
    std::memcpy(&s, post.data(), sizeof s);
    std::memset(reinterpret_cast<uint8_t*>(&s) + sizeof s.base, 0xcd, offsetof(CornerShared, resid) - sizeof s.base);
    std::memset(&s.anim, 0xcd, offsetof(CornerShared, pad292) - offsetof(CornerShared, anim));
    w.s = &s;
    w.postBase = post.first(sizeof s.base);
    w.actor = ts::at<Mat4>(c.pre_dump("actor"), 0);
    w.attitude = ts::at<uint32_t>(c.post_dump("attitude"), 0) != 0;
    CornerOnEnter(s, request(c.pre_dump("td")), w);
    k.eq_bytes(span_of(&s, sizeof s), post, "OnEnter shared state", c.frame);
    w.leftover();
    enters++;
  }

  cur.clear();
  for (const ts::Call& b : rec.calls("wc_corner_a")) {
    if (b.pre_regs().rdx != 1) __builtin_trap();
    ReplayWorld w(k, b);
    for (const char* h : kHooks) w.q[h] = within(calls[h], cur[h], b);
    const std::span<const uint8_t> post = b.post_dump("st");
    alignas(16) CornerShared s;
    std::memcpy(&s, b.pre_dump("st").data(), sizeof s);
    w.s = &s;
    w.actor = ts::at<Mat4>(b.pre_dump("actor"), 0);
    w.root = ts::at<RootMotion>(b.pre_dump("root"), 0);
    w.crawlBit = ts::at<CornerShared>(post, 0).leave != 0;
    CornerFrame(s, b.pre_regs().xmm_f(2), w);
    k.eq_bytes(span_of(&s, sizeof s), post, "batch A shared state", b.frame);
    w.leftover();
    frames++;
  }
  // The driver OnEnter gets the request the shared OnEnter of the same frame got.
  std::map<uint64_t, CornerData> requests;
  for (const ts::Call& c : rec.calls("wc_corner_on")) requests[c.frame] = request(c.pre_dump("td"));
  cur.clear();
  for (const ts::Call& c : rec.calls("wc_cornerl_on")) {
    ReplayWorld w(k, c);
    for (const char* h : kHooks) w.q[h] = within(calls[h], cur[h], c);
    const std::span<const uint8_t> post = c.post_dump("drv");
    alignas(16) CornerLocal d;
    std::memcpy(&d, c.pre_dump("drv").data(), sizeof d);
    w.d = &d;
    w.postBase = post.first(sizeof d.b);
    CornerLocalOnEnter(d, requests.at(c.frame), w);
    k.eq_bytes(span_of(&d, sizeof d), post, "driver OnEnter", c.frame);
    w.leftover();
    enters++;
  }

  cur.clear();
  for (const ts::Call& b : rec.calls("wc_cornerl_a")) {
    if (b.pre_regs().rdx != 1) __builtin_trap();
    ReplayWorld w(k, b);
    for (const char* h : kHooks) w.q[h] = within(calls[h], cur[h], b);
    alignas(16) CornerLocal d;
    alignas(16) CornerShared s{};
    std::memcpy(&d, b.pre_dump("drv").data(), sizeof d);
    CornerLocalFrame(d, s, w);
    k.eq_bytes(span_of(&d, sizeof d), b.post_dump("drv"), "driver batch A", b.frame);
    w.leftover();
    frames++;
  }
  std::printf("%s: %zu Corner entries, %zu Corner frames (shared and driver), %llu checks\n", dir.c_str(), enters,
              frames, (unsigned long long)(k.checked - before));
  return k.checked - before;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Checker k{"wallcrawl_corner_replay"};
  std::vector<std::string> dirs = argc > 3 ? std::vector<std::string>{argv[3]} : ts::testset(argv[1], argv[2]);
  uint64_t n = 0;
  for (const std::string& d : dirs) n += session(k, d);
  if (!n) {
    std::printf("no recorded wall crawl Corner\n");
    return 1;
  }
  return k.report();
}
