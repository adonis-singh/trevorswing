// Replay world for the recorded wallprobe / wallhunter tests: answers every World call with the next recorded
// engine call inside the outer call (same thread, in order), and checks the request arguments against it.
#pragma once
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

#include "msm2/wallprobe.h"
#include "recording.h"

namespace wallrec {

using namespace msm2;
using namespace msm2::wallprobe;

inline std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

// Calls of an engine hook; none when the session's specs lack the hook (the replay then fails where the port asks).
inline std::vector<ts::Call> engine_calls(const ts::Recording& r, const char* name) {
  return r.hook_by_name(name) ? r.calls(name) : std::vector<ts::Call>{};
}

inline bool inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
}

// For each outer call, the calls of `lists` made inside it, in call order.
inline std::vector<std::vector<const ts::Call*>> children(const std::vector<ts::Call>& outer,
                                                          const std::vector<const std::vector<ts::Call>*>& lists) {
  std::vector<std::vector<const ts::Call*>> out(outer.size());
  for (auto& o : outer)
    if (!o.post) {
      std::fprintf(stderr, "%s has no post record (spec without post dumps)\n", o.hook->name.c_str());
      std::exit(1);
    }
  // Calls come in seq order; threads interleave, so scan in record order.
  for (auto* l : lists) {
    std::vector<const ts::Call*> v;
    for (auto& x : *l) v.push_back(&x);
    std::sort(v.begin(), v.end(), [](auto* a, auto* b) { return a->pre < b->pre; });
    size_t j = 0;
    for (size_t i = 0; i < outer.size(); i++) {
      while (j < v.size() && v[j]->pre < outer[i].pre) j++;
      for (size_t m = j; m < v.size() && v[m]->pre < outer[i].post; m++)
        if (inside(*v[m], outer[i])) out[i].push_back(v[m]);
    }
  }
  for (auto& v : out) std::sort(v.begin(), v.end(), [](auto* a, auto* b) { return a->pre < b->pre; });
  return out;
}

struct RecWorld final : World {
  ts::Checker& k;
  const ts::Call& c;
  const std::vector<const ts::Call*>& kids;
  size_t next = 0;
  float radius = 0.0f;
  std::vector<std::string> ignore;  // recorded calls the port does not make through World (host inputs)
  std::deque<std::array<uint8_t, 0x100>> configs;
  std::deque<std::array<Hit, 4>> hits;
  std::deque<HitList> lists;
  uint64_t entitySkips = 0;
  RecWorld(ts::Checker& k, const ts::Call& c, const std::vector<const ts::Call*>& kids) : k(k), c(c), kids(kids) {}

  bool ignored(const ts::Call& x) const { return std::find(ignore.begin(), ignore.end(), x.hook->name) != ignore.end(); }
  void skip_ignored() {
    while (next < kids.size() && ignored(*kids[next])) next++;
  }
  // The engine reads the entity id of every hit it uses; the port asks only for handles with a generation byte
  // (the others are 0 without a lookup), so recorded lookups the port skips must have returned 0.
  void skip_entities() {
    skip_ignored();
    while (next < kids.size() && kids[next]->hook->name == "zip_cq_id") {
      k.eq_u32(ts::at<uint32_t>(kids[next]->post_dump("id"), 0), 0, "skipped entity lookup id", c.frame);
      next++, entitySkips++;
      skip_ignored();
    }
  }
  const ts::Call& pop(const char* hook) {
    skip_ignored();
    if (std::strcmp(hook, "zip_cq_id")) skip_entities();
    if (next == kids.size() || kids[next]->hook->name != hook) {
      std::fprintf(stderr, "%s frame %llu: port calls %s, recording has %s\n", c.hook->name.c_str(),
                   (unsigned long long)c.frame, hook, next == kids.size() ? "nothing" : kids[next]->hook->name.c_str());
      for (size_t i = 0; i < kids.size(); i++)
        std::fprintf(stderr, "  %c %s\n", i == next ? '>' : ' ', kids[i]->hook->name.c_str());
      std::exit(1);
    }
    return *kids[next++];
  }
  void finish(const char* what) {
    skip_entities();
    k.eq_u32(uint32_t(next), uint32_t(kids.size()), what, c.frame);
  }
  HitList* list(const ts::Call& r) {
    if (!r.post_regs().rax) return nullptr;
    HitList l = ts::at<HitList>(r.post_dump("hl"), 0);
    if (l.count > 4) {
      std::fprintf(stderr, "frame %llu: result with %u hits\n", (unsigned long long)c.frame, l.count);
      std::exit(1);
    }
    auto& h = hits.emplace_back();
    std::memcpy(h.data(), r.post_dump("hits").data(), l.count * sizeof(Hit));
    l.hits = h.data();
    return &lists.emplace_back(l);
  }
  void eq_vec(const Vec3& got, const ts::Call& r, const char* label, const char* what) {
    k.eq_bytes(span_of(&got, 12), r.pre_dump(label), what, c.frame);
  }

  Vec3 actorPosition() override { return ts::at<Vec3>(pop("wrx_pos").post_dump("pos"), 0); }
  const uint8_t* heroConfig() override {
    auto& cfg = configs.emplace_back();
    std::memcpy(cfg.data(), pop("wr_cfg_dd60").post_dump("ret").data(), cfg.size());
    return cfg.data();
  }
  uint32_t ray(const Vec3& from, const Vec3& to, const Filter&, uint8_t) override {
    const ts::Call& r = pop("pi_ray");
    eq_vec(from, r, "from", "ray from");
    eq_vec(to, r, "to", "ray to");
    return ts::at<uint32_t>(r.post_dump("h"), 0);
  }
  uint32_t sweep(const Vec3& from, const Vec3& to, float rad, const Filter&) override {
    const ts::Call& r = pop("pi_sweep");
    eq_vec(from, r, "from", "sweep from");
    eq_vec(to, r, "to", "sweep to");
    k.eq_bytes(span_of(&rad, 4), r.pre_dump("rad"), "sweep radius", c.frame);
    return ts::at<uint32_t>(r.post_dump("h"), 0);
  }
  uint32_t capsule(const Vec3& a, const Vec3& b, float rad, const Vec3& move, const Filter&) override {
    const ts::Call& r = pop("wp_capsule");
    eq_vec(a, r, "a", "capsule a");
    eq_vec(b, r, "b", "capsule b");
    eq_vec(move, r, "move", "capsule move");
    k.eq_bytes(span_of(&rad, 4), r.pre_dump("rad"), "capsule radius", c.frame);
    return ts::at<uint32_t>(r.post_dump("h"), 0);
  }
  HitList* result(uint32_t& h) override {
    const ts::Call& r = pop("sel_result");
    k.eq_u32(h, ts::at<uint32_t>(r.pre_dump("h"), 0), "result handle", c.frame);
    h = ts::at<uint32_t>(r.post_dump("h"), 0);
    return list(r);
  }
  uint32_t entity(uint32_t) override { return ts::at<uint32_t>(pop("zip_cq_id").post_dump("id"), 0); }
  Vec3 lane(const Vec3& normal, float) override {
    const ts::Call& r = pop("wp_lane");
    eq_vec(normal, r, "n", "lane normal");
    return ts::at<Vec3>(r.post_dump("out"), 0);
  }
  bool live(uint32_t h) override {
    const ts::Call& r = pop("dh_ready");
    k.eq_u32(h, ts::at<uint32_t>(r.pre_dump("h"), 0), "live handle", c.frame);
    return r.post_regs().rax & 0xff;
  }
  HitList* sweepNow(const Vec3& from, const Vec3& to, float rad, const Filter&) override {
    const ts::Call& r = pop("wp_now");
    eq_vec(from, r, "from", "immediate sweep from");
    eq_vec(to, r, "to", "immediate sweep to");
    k.eq_bytes(span_of(&rad, 4), r.pre_dump("rad"), "immediate sweep radius", c.frame);
    return list(r);
  }
  float moverRadius() override { return radius; }
  // The engine maps the point only when the platform resolves; then the next recorded call is the map.
  Vec3 platformPoint(uint32_t, const Vec3& p) override {
    skip_ignored();
    if (next == kids.size() || kids[next]->hook->name != "wh_plat") return p;
    const ts::Call& r = *kids[next++];
    eq_vec(p, r, "p", "platform point");
    return ts::at<Vec3>(r.post_dump("out"), 0);
  }
  bool contourPlatform(uint32_t handle) override {
    const ts::Call& r = pop("fn_29bd7b0");
    k.eq_u32(handle, ts::at<uint32_t>(r.pre_dump("h"), 0), "contour platform handle", c.frame);
    return r.post_regs().rax && (ts::at<uint32_t>(r.post_dump("m78"), 0) >> 19 & 1);
  }
  uint32_t createShape(const Vec3& s) override {
    const ts::Call& r = pop("wh_shapenew");
    Mat4 m{};
    m.r[0].x = s.x, m.r[1].y = s.y, m.r[2].z = s.z, m.r[3].w = 1.0f;
    k.eq_bytes(span_of(&m, sizeof m), r.pre_dump("scale"), "shape scale", c.frame);
    return ts::at<uint32_t>(r.post_dump("h"), 0);
  }
  bool shapeLive(uint32_t shape) override {
    const ts::Call& r = pop("wh_shape");
    k.eq_u32(shape, ts::at<uint32_t>(r.pre_dump("h"), 0), "shape handle", c.frame);
    return r.post_regs().rax != 0;
  }
  uint32_t shapeCast(uint32_t, const Mat4& xf, const Filter&) override {
    const ts::Call& r = pop("wh_shapecast");
    k.eq_bytes(span_of(&xf, sizeof xf), r.pre_dump("xf"), "shape cast placement", c.frame);
    k.eq_bytes(span_of(&xf.r[3], 12), r.pre_dump("to"), "shape cast to", c.frame);
    return ts::at<uint32_t>(r.post_dump("h"), 0);
  }
  uint32_t entityKey(uint32_t) override {
    const ts::Call& r = pop("sel_hit");
    if (!r.post_regs().rax) return 0;
    const auto rec = r.post_dump("info");
    return uint32_t(ts::at<uint16_t>(rec, 8) & 0x7ff) << 20 | (ts::at<uint32_t>(rec, 0xc) & 0xfffff);
  }
  void crawlCylinders(const Vec3& pos, std::vector<CrawlCylinder>& out) override {
    for (skip_entities(); next < kids.size() && kids[next]->hook->name == "wh_cylcps"; skip_entities()) {
      const ts::Call& r = pop("wh_cylcps");
      eq_vec(pos, r, "p", "crawl cylinder position");
      CrawlCylinder c;
      const auto ent = r.pre_dump("ent"), comp = r.pre_dump("comp"), rows = r.pre_dump("rows");
      c.key = uint32_t(ts::at<uint16_t>(ent, 0) & 0x7ff) << 20 | (ts::at<uint32_t>(ent, 4) & 0xfffff);
      c.radius = ts::at<float>(comp, 0);
      c.flags = ts::at<uint8_t>(comp, 0x10);
      for (int j = 0; j < 3; j++) c.rows.r[j] = ts::at<Vec3>(rows, 0x10 * j);
      c.closest = ts::at<Vec3>(r.post_dump("out"), 0);
      c.dir = ts::at<Vec3>(pop("wh_cyltan").post_dump("out"), 0);
      out.push_back(c);
    }
  }
};

}  // namespace wallrec
