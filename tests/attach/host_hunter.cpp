// GTA host adapter check (gta/plugin/src/msm2host/hunter.{h,cpp}), built for Linux against a recorded World:
// HostHunter (HunterFrame -> InputHost, World::spheres -> VolumeDatabase, World::ray -> line tests) chained over
// each session against the port called directly with a reference InputHost and line service written from the
// contract in docs/re/attach-points.md section 2. Compares the whole hunter, every ray the World sees and the
// attach point read. Host values come from the recorded input state; volumes are the recorded query results;
// ray hits are a function of the segment. Floor probes come from a HostDropoff run over its own world each frame
// (collect before the hunter, issue after), read by the reference through msm2::dropoff::highest_point.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <array>
#include <deque>
#include <map>
#include <memory>

#include "hunter.h"
#include "msm2/zip_target.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::attach;
using msm2host::HunterFrame;
using msm2host::RayHit;

namespace {

constexpr size_t kSt = 0xf960;

uint8_t* bytes(Hunter& h) { return reinterpret_cast<uint8_t*>(&h); }
std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

bool inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
}

uint32_t seg_hash(const Vec3& a, const Vec3& b) {
  const float s[6] = {a.x, a.y, a.z, b.x, b.y, b.z};
  uint32_t h = 2166136261u;
  for (int i = 0; i < 24; i++) h = (h ^ reinterpret_cast<const uint8_t*>(s)[i]) * 16777619u;
  return h;
}

struct RecWorld final : msm2host::World {
  const std::vector<const tsvol::Record*>* found = nullptr;
  std::vector<std::array<float, 6>> rays;
  int queries = 0;
  float sphere[4] = {};
  void gather(Vec3, float, std::vector<msm2host::Volume>&) override { std::abort(); }
  Mat4 entityTransform(int) override { std::abort(); }
  bool sweep(Vec3 a, Vec3 b, float, RayHit& hit) override { return ray(a, b, hit); }
  bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
  void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
  bool ray(Vec3 a, Vec3 b, RayHit& hit) override {
    rays.push_back({a.x, a.y, a.z, b.x, b.y, b.z});
    const uint32_t h = seg_hash(a, b);
    if (h % 3) return false;
    const float t = float(h >> 8 & 0xff) / 256.0f;
    hit = {{a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), a.z + t * (b.z - a.z)}, {0.0f, 1.0f, 0.0f}, t, 0, false};
    return true;
  }
  void spheres(Vec3 c, float r, std::vector<const tsvol::Record*>& out) override {
    sphere[0] = c.x, sphere[1] = c.y, sphere[2] = c.z, sphere[3] = r;
    queries++;
    out = *found;
  }
};

// Reference answers of UpdateInputState's queries for a HunterFrame (attach-points.md section 2).
struct RefInput final : InputHost {
  const HunterFrame* f;
  RecWorld* world;
  const SwingPointParameters* params() override { return f->params; }
  bool flag_c6() override { return false; }
  void tweaks(float* len, float* ang) override { *len = f->lenTweak, *ang = f->angTweak; }
  float setting_5b() override { return f->setting5b; }
  bool camera(float out[4][4]) override {
    if (f->hasCamera) std::memcpy(out, &f->camera, 64);
    return f->hasCamera;
  }
  float camera_turn_active() override { return f->camTurnActive; }
  float camera_turn_rate() override { return f->camTurnRate; }
  Vec3 stick(float* m) override {
    *m = f->stickMag;
    return f->stick;
  }
  bool stick_assist_enabled() override { return f->stickAssist; }
  Vec3 stick_assist(const Vec3& s, const float cam[4][4]) override {
    Mat4 m;
    std::memcpy(&m, cam, sizeof m);
    return msm2::zip::StickCone(s, m, 0.7853982f);
  }
  void stick_idle(Vec3&) override {}
  void stick_override(Vec3&) override {}
  void hero(float out[4][4]) override { std::memcpy(out, &f->hero, 64); }
  bool mover(Vec3* v, bool* fa, float* fay, bool* fb, float* fby) override {
    *v = f->moverVel, *fa = f->floorA, *fay = f->floorAY, *fb = f->floorB, *fby = f->floorBY;
    return true;
  }
  Vec3 floor_probe(float maxDist) override {
    return msm2::dropoff::highest_point(f->dropoff->state(), {f->hero.r[3].x, f->hero.r[3].y, f->hero.r[3].z},
                                        maxDist, 0.0f);
  }
  float ground_height(const Vec3& p) override {
    RayHit h;
    return world->ray(p, {p.x, p.y - 200.0f, p.z}, h) ? h.pos.y : -1e30f;
  }
  bool dive(bool* on) override {
    *on = f->dive;
    return true;
  }
  bool transition(bool* d) override {
    *d = f->transitionDisabled;
    return true;
  }
};

struct RefDb final : VolumeDatabase {
  RecWorld* world;
  int query(const float c[3], float r, const SwingVolume** out, int cap) const override {
    std::vector<const tsvol::Record*> v;
    world->spheres({c[0], c[1], c[2]}, r, v);
    const int n = std::min(int(v.size()), cap);
    for (int i = 0; i < n; i++) out[i] = reinterpret_cast<const SwingVolume*>(v[i]);
    return n;
  }
};

// Game semantics of 0x2beea10: a handle reads its own finished test; kNoLineTest, never-issued and replaced
// handles read as no hit.
struct RefLines final : LineTestService {
  RecWorld* world;
  std::map<uint32_t, bool> live;
  std::deque<uint32_t> order;
  uint32_t next = 0;
  uint32_t issue(const float from[3], const float to[3]) override {
    const uint32_t slot = next % 0x1000;
    const uint32_t gen = next / 0x1000 % 0xffff + 1;
    next++;
    const uint32_t handle = gen << 16 | slot;
    if (order.size() == 0x1000) {
      live.erase(order.front());
      order.pop_front();
    }
    RayHit h;
    live[handle] = world->ray({from[0], from[1], from[2]}, {to[0], to[1], to[2]}, h);
    order.push_back(handle);
    return handle;
  }
  bool hit(uint32_t handle) const override {
    const auto it = live.find(handle);
    return it != live.end() && it->second;
  }
};

void compare_hunters(ts::Checker& k, Hunter& a, Hunter& b, const char* what, uint64_t frame) {
  std::string w = what;
  const size_t g = offsetof(Hunter, grid), gc = offsetof(Hunter, gridCount);
  k.eq_bytes(span_of(bytes(b), g), span_of(bytes(a), g), (w + " state before grid").c_str(), frame);
  k.eq_bytes(span_of(bytes(b) + gc, sizeof(Hunter) - gc), span_of(bytes(a) + gc, sizeof(Hunter) - gc),
             (w + " state after grid").c_str(), frame);
  for (int cell = 0; cell < 16; cell++)
    for (uint32_t i = 0; i < a.gridCount[cell] && i < b.gridCount[cell]; i++)
      k.eq_u32(uint32_t(b.grid[cell][i] - b.vol), uint32_t(a.grid[cell][i] - a.vol), (w + " grid").c_str(), frame);
}

void compare_worlds(ts::Checker& k, const RecWorld& a, const RecWorld& b, uint64_t frame) {
  k.eq_u32(uint32_t(b.rays.size()), uint32_t(a.rays.size()), "rays", frame);
  for (size_t i = 0; i < a.rays.size() && i < b.rays.size(); i++)
    k.eq_bytes(span_of(b.rays[i].data(), 24), span_of(a.rays[i].data(), 24), "ray segment", frame);
  k.eq_u32(uint32_t(b.queries), uint32_t(a.queries), "volume queries", frame);
  k.eq_bytes(span_of(b.sphere, 16), span_of(a.sphere, 16), "query sphere", frame);
}

struct Stats {
  uint64_t frames = 0, rays = 0, queued = 0, selections = 0, points = 0, resets = 0, commits = 0, disabled = 0,
           floorPoints = 0;
};

void test_session(const ts::Recording& rec, ts::Checker& k, Stats& st) {
  msm2host::HostHunter host;
  auto ref = std::make_unique<Hunter>(), post = std::make_unique<Hunter>();
  init_hunter(*ref);
  RecWorld wa, wb, wd;
  msm2host::HostDropoff dropoff;
  RefInput in;
  in.world = &wb;
  RefDb db;
  db.world = &wb;
  RefLines lines;
  lines.world = &wb;
  SwingPointParameters cfg{};
  std::vector<SwingVolume> vols;
  std::vector<const tsvol::Record*> found;
  wa.found = wb.found = wd.found = &found;

  auto inputs = rec.calls("sph_input");
  auto gathers = rec.calls("sph_gather");
  auto queries = rec.calls("sph_query");
  size_t gi = 0, qi = 0;
  uint64_t n = 0;
  for (auto& c : inputs) {
    *post = Hunter{};
    std::memcpy(bytes(*post) + kSt, c.post_dump("st").data(), c.post_dump("st").size());
    found.clear();
    while (gi < gathers.size() && gathers[gi].frame < c.frame) gi++;
    while (qi < queries.size() && queries[qi].frame < c.frame) qi++;
    if (gi < gathers.size() && gathers[gi].frame == c.frame) {
      std::memcpy(&cfg, gathers[gi].pre_dump("cfg").data(), sizeof cfg);
      if (qi < queries.size() && inside(queries[qi], gathers[gi])) {
        const ts::Call& qc = queries[qi];
        const int count = std::min(int(int32_t(qc.pre_regs().rax)), 640);
        vols.assign(count, SwingVolume{});
        for (int i = 0; i < count; i++) {
          char label[8];
          std::snprintf(label, sizeof label, "v%03d", i);
          std::memcpy(&vols[i], qc.pre_dump(label).data(), sizeof(SwingVolume));
          found.push_back(reinterpret_cast<const tsvol::Record*>(&vols[i]));
        }
      }
    }

    const float dt = c.pre_regs().xmm_f(1);
    const Hunter& p = *post;
    HunterFrame f{};
    std::memcpy(&f.hero, p.hero, 64);
    std::memcpy(&f.camera, p.cam, 64);
    f.hasCamera = n % 23 != 0;
    f.stick = p.stick;
    f.stickMag = p.stickMag;
    f.camTurnActive = n % 3 ? 1.0f : 0.0f;
    f.camTurnRate = p.camTurnRing[(p.camTurnIdx + 59) % 60] / dt;
    f.moverVel = p.vel;
    f.floorA = n % 4 != 1;
    f.floorAY = p.floorY;
    f.floorB = n % 2;
    f.floorBY = p.floorY - 1.5f;
    f.dive = p.dive;
    f.transitionDisabled = p.disabled || n % 50 == 49;
    f.setting5b = p.setting5b;
    f.params = &cfg;
    f.lenTweak = p.lenTweak;
    f.angTweak = p.angTweak;
    f.stickAssist = n % 5 == 2;
    f.dropoff = &dropoff;
    in.f = &f;

    if (n == 0 || n % 1000 == 999) dropoff.reset(f.hero);
    if (n % 1000 == 999) {
      host.reset();
      init_hunter(*ref);
      st.resets++;
    }
    dropoff.collect(f.hero);
    for (float d : {16.0f, 8.0f}) {
      const Vec3 fp = in.floor_probe(d);
      st.floorPoints += fp.x != 0.0f || fp.y != 0.0f || fp.z != 0.0f;
    }
    wa.rays.clear(), wb.rays.clear();
    wa.queries = wb.queries = 0;
    host.frame(dt, f, wa);
    hunter_frame(*ref, dt, in, db, lines);
    compare_hunters(k, const_cast<Hunter&>(host.state()), *ref, "frame", c.frame);
    compare_worlds(k, wa, wb, c.frame);
    st.frames++;
    st.rays += wa.rays.size();
    st.queued += ref->queueCount;
    st.disabled += ref->disabled;
    st.selections += ref->selected.clear;
    dropoff.issue({f.hero, false, n % 7 == 3, f.moverVel}, wd);

    if (n % 10 == 4) {
      const Vec3 H = {p.hero[3][0] + 0.25f, p.hero[3][1], p.hero[3][2] - 0.5f};
      AttachPoint pa{}, pb{};
      const bool oa = host.attachPoint(H, &pa);
      const bool ob = get_attach_point(*ref, H, lines, &pb);
      k.eq_u32(oa, ob, "attach point found", c.frame);
      k.eq_bytes(span_of(&pa, sizeof pa), span_of(&pb, sizeof pb), "attach point", c.frame);
      compare_hunters(k, const_cast<Hunter&>(host.state()), *ref, "attach point", c.frame);
      st.points += ob;
    }
    if (n % 97 == 50) {
      host.commit();
      commit_history(*ref);
      compare_hunters(k, const_cast<Hunter&>(host.state()), *ref, "commit", c.frame);
      st.commits++;
    }
    n++;
  }
}

// HunterLines handle semantics against the game getter: slot < 0x1000, generation checked, no hit otherwise.
int test_lines() {
  ts::Checker k{"host line handles"};
  RecWorld w;
  std::vector<const tsvol::Record*> none;
  w.found = &none;
  msm2host::HunterLines l;
  l.world = &w;
  const float a[3] = {0, 0, 0};
  std::vector<uint32_t> hs;
  std::vector<bool> want;
  for (int i = 0; i < 0x1001; i++) {
    const float b[3] = {float(i), 1.0f, 2.0f};
    hs.push_back(l.issue(a, b));
    RayHit h;
    want.push_back(w.ray({0, 0, 0}, {b[0], b[1], b[2]}, h));
  }
  for (int i = 1; i < 0x1001; i++) k.eq_u32(l.hit(hs[i]), want[i], "issued handle", i);
  k.eq_u32(hs[0] & 0xffff, hs[0x1000] & 0xffff, "slot reused", 0);
  k.eq_u32(l.hit(hs[0]), 0, "replaced handle", 0);
  k.eq_u32(l.hit(kNoLineTest), 0, "kNoLineTest", 0);
  k.eq_u32(l.hit(0), 0, "handle 0", 0);
  uint32_t wrong = 0;
  for (uint32_t h : hs) wrong += (h & 0xffff) >= 0x1000 || h >> 16 == 0;
  k.eq_u32(wrong, 0, "handle layout", 0);
  return k.report();
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings dir> <testset file>\n", argv[0]);
    return 2;
  }
  int rc = test_lines();
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    ts::Recording rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("sph_input")) {
      std::printf("%s: no attach hooks\n", dir.c_str());
      rc = 1;
      continue;
    }
    std::string s = dir.substr(dir.rfind('/') + 1);
    ts::Checker k{s + " host hunter"};
    Stats st;
    test_session(rec, k, st);
    std::printf("%s host hunter: %llu frames, %llu rays, %llu queued, %llu frames with a selection, %llu attach "
                "points, %llu commits, %llu resets, %llu disabled, %llu floor probes found a point\n",
                s.c_str(), (unsigned long long)st.frames, (unsigned long long)st.rays, (unsigned long long)st.queued,
                (unsigned long long)st.selections, (unsigned long long)st.points, (unsigned long long)st.commits,
                (unsigned long long)st.resets, (unsigned long long)st.disabled, (unsigned long long)st.floorPoints);
    rc |= k.report();
  }
  return rc;
}
