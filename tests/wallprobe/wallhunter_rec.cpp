// Recorded check of the WallHunter port (port/wallprobe/wallhunter.cpp) on wallprobe.spec sessions, every engine
// call answered from the recording (rays, sweeps, results, entity ids, live checks, platform maps, the immediate
// sweep):
//   batch A 0xf64410: HunterInput from the recorded actor transform, mover and tracker fields and stick; the anim
//     transform, the velocities, the mode flags and the [cache+0x2c8] bytes from the post state. Collects,
//     update and the post state.
//   batch B 0xf5d3c0 (one instance): HunterPose from the recorded graph variable and crawl frame; requests and
//     the post state.
//   attach 0xf60490: result, outputs, immediate sweep and the post state.
//   crawl attach 0xf60c40 and crawl point check 0xf64b70: result, outputs and the immediate sweeps.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <memory>
#include <set>
#include <string>

#include "msm2/wallhunter.h"
#include "rec_world.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallprobe;
using namespace wallrec;

namespace {

// Engine calls the hunter makes, answered from the recording.
constexpr const char* kEngine[] = {"pi_ray",        "pi_sweep",     "wp_now",       "sel_result", "dh_ready",
                                   "zip_cq_id",     "wrx_pos",      "wrx_stick",    "anim_q28cc260",
                                   "wrx_comp_860",  "wrx_comp_a20", "wh_crawlxf",   "wh_plat",    "sel_hit",
                                   "wh_shape",      "wh_shapecfg",  "wh_shapenew",  "wh_shapecast", "wh_cylcps",
                                   "wh_cyltan"};

constexpr size_t kBase = 0x48, kSize = sizeof(WallHunter) - kBase;

uint8_t* bytes(WallHunter& h) { return reinterpret_cast<uint8_t*>(&h); }
void load(WallHunter& h, std::span<const uint8_t> st) { std::memcpy(bytes(h) + kBase, st.data(), kSize); }

void compare(ts::Checker& k, WallHunter& got, std::span<const uint8_t> want, const char* what, uint64_t f) {
  k.eq_bytes(span_of(bytes(got) + kBase, kSize), want, what, f);
}

const ts::Call* kid(const std::vector<const ts::Call*>& kids, const char* name) {
  for (auto* x : kids)
    if (x->hook->name == name) return x;
  return nullptr;
}

HunterInput input_of(const ts::Call& c, const std::vector<const ts::Call*>& kids, const WallHunter& post) {
  HunterInput in{};
  in.actor = ts::at<Mat4>(c.pre_dump("xf"), 0);
  in.hasAnim = ts::at<uint64_t>(c.pre_dump("anim"), 0) != 0;
  in.anim = post.anim;
  in.stickMag = NAN;
  if (const ts::Call* s = kid(kids, "wrx_stick")) {
    in.stick = ts::at<Vec3>(s->post_dump("out"), 0);
    in.stickMag = ts::at<float>(s->post_dump("mag"), 0);
  }
  in.vel = post.vel;
  in.vel1 = post.vel1;
  const auto mv = c.pre_dump("mv");  // mover +0x2a0..
  in.platform = ts::at<uint32_t>(mv, 0x75c - 0x2a0);
  in.moveMode = ts::at<uint8_t>(mv, 0x716 - 0x2a0);
  in.groundValid = ts::at<uint8_t>(mv, 0x461 - 0x2a0);
  in.groundHeight = ts::at<float>(mv, 0x448 - 0x2a0);
  in.groundFlags = ts::at<uint32_t>(mv, 0);
  in.tracker104 = ts::at<Vec3>(c.pre_dump("trk"), 0);
  in.tracker110 = ts::at<Vec3>(c.pre_dump("trk"), 0xc);
  in.tracker76f = ts::at<uint8_t>(c.pre_dump("trk76f"), 0);
  in.x24d0 = post.x24d0;
  in.x24d1 = post.x24d1;
  in.state4000 = post.crawl;
  in.state10000 = post.state10000;
  in.state4 = post.state4;
  in.state40000 = post.state40000;
  in.fallReact = post.fallReact;
  if (const ts::Call* g = kid(kids, "wh_shapecfg")) {
    in.hasShapeConfig = g->post_regs().rax != 0;
    if (in.hasShapeConfig) in.shapeConfig = ts::at<float>(g->post_dump("cfg"), 8);
  }
  return in;
}

struct Stats {
  uint64_t crawlAttach = 0, crawlTrue = 0, valid = 0, validTrue = 0;
  uint64_t a = 0, b = 0, bMulti = 0, attach = 0, attachTrue = 0, results = 0, hits = 0, shapeCollects = 0, shapeHits = 0, crawl = 0,
           fan7 = 0, side = 0, narrow = 0, platform = 0, stick = 0, creates = 0, shapeOn = 0, shapeCasts = 0,
           externalOverride = 0;
};

int test_session(const ts::Recording& rec, const std::string& s) {
  ts::Checker k{s + " wallhunter"};
  Stats st;
  const auto as = rec.calls("wh_a"), bs = rec.calls("wh_b"), ts_ = rec.calls("tw_attach"),
             cs = rec.calls("wh_crawl"), vs = rec.calls("wh_valid");
  std::vector<std::vector<ts::Call>> engine;
  for (const char* h : kEngine) engine.push_back(engine_calls(rec, h));
  std::vector<const std::vector<ts::Call>*> lists;
  for (auto& e : engine) lists.push_back(&e);
  const auto aKids = children(as, lists), bKids = children(bs, lists), tKids = children(ts_, lists),
             cKids = children(cs, lists), vKids = children(vs, lists);
  auto h = std::make_unique<WallHunter>(), post = std::make_unique<WallHunter>();

  for (size_t i = 0; i < as.size(); i++) {
    const ts::Call& c = as[i];
    load(*h, c.pre_dump("st"));
    load(*post, c.post_dump("st"));
    const HunterInput in = input_of(c, aKids[i], *post);
    RecWorld w(k, c, aKids[i]);
    w.ignore = {"wrx_stick", "wrx_comp_860", "wrx_comp_a20", "wh_shapecfg"};
    st.shapeCollects += h->shapeIssued;
    st.shapeHits += h->shapeIssued ? ts::at<uint8_t>(c.post_dump("st"), 0x23c4 - kBase) : 0;
    st.creates += kid(aKids[i], "wh_shapenew") != nullptr;
    collect_frame(*h, w, in);
    w.finish("batch A engine calls");
    compare(k, *h, c.post_dump("st"), "batch A state", c.frame);
    st.shapeOn += h->shapeOn;
    for (auto& l : w.lists) st.hits += l.count;
    st.results += w.lists.size();
    st.stick += kid(aKids[i], "wrx_stick") != nullptr;
    st.a++;
  }

  for (size_t i = 0; i < bs.size(); i++) {
    const ts::Call& c = bs[i];
    if (c.pre_regs().rdx != 1) {
      st.bMulti++;
      continue;
    }
    load(*h, c.pre_dump("st"));
    HunterPose pose{};
    if (const ts::Call* g = kid(bKids[i], "anim_q28cc260")) pose.narrow = uint32_t(g->post_regs().rax) == 0x248b72be;
    if (const ts::Call* x = kid(bKids[i], "wh_crawlxf")) {
      pose.hasCrawl = true;
      pose.crawl = ts::at<Mat4>(x->post_dump("out"), 0);
    }
    RecWorld w(k, c, bKids[i]);
    w.ignore = {"anim_q28cc260", "wrx_comp_860", "wrx_comp_a20", "wh_crawlxf"};
    st.crawl += h->on && h->crawl;
    st.fan7 += h->on && h->fan7On;
    issue_frame(*h, w, pose);
    w.finish("batch B engine calls");
    // wantedOverride is written outside the hunter (no [reg+0x24d4] store besides the reset 0xf5d140), on
    // another thread, and can land between batch B's pre and post dumps; batch B neither reads nor writes it.
    load(*post, c.post_dump("st"));
    if (std::memcmp(&h->wantedOverride, &post->wantedOverride, sizeof(Vec3)) != 0) {
      h->wantedOverride = post->wantedOverride;
      st.externalOverride++;
    }
    compare(k, *h, c.post_dump("st"), "batch B state", c.frame);
    st.shapeCasts += std::count_if(bKids[i].begin(), bKids[i].end(),
                                   [](const ts::Call* x) { return x->hook->name == "wh_shapecast"; });
    st.side += h->sidePending;
    st.narrow += pose.narrow;
    st.platform += kid(bKids[i], "wh_plat") != nullptr;
    st.b++;
  }

  for (size_t i = 0; i < ts_.size(); i++) {
    const ts::Call& c = ts_[i];
    load(*h, c.pre_dump("st"));
    const auto stk = c.pre_dump("stk");
    const Vec3 dir = ts::at<Vec3>(c.pre_dump("dir"), 0), vel = ts::at<Vec3>(c.pre_dump("vel"), 0);
    const float range = ts::at<float>(stk, 0x38);
    const bool force = ts::at<uint8_t>(stk, 0x40);
    RecWorld w(k, c, tKids[i]);
    AttachHit out{};
    const bool ok = attach_test(*h, w, out, dir, vel, range, force);
    w.finish("attach engine calls");
    k.eq_u32(ok, c.post_regs().rax & 0xff, "attach result", c.frame);
    if (kid(tKids[i], "wp_now")) {
      k.eq_bytes(span_of(&out.point, 12), c.post_dump("p"), "attach point", c.frame);
      k.eq_bytes(span_of(&out.entity, 4), c.post_dump("h"), "attach entity", c.frame);
    }
    if (ok) k.eq_bytes(span_of(&out.normal, 12), c.post_dump("n"), "attach normal", c.frame);
    compare(k, *h, c.post_dump("st"), "attach state", c.frame);
    st.attach++;
    st.attachTrue += ok;
  }

  for (size_t i = 0; i < cs.size(); i++) {
    const ts::Call& c = cs[i];
    const auto stk = c.pre_dump("stk");
    RecWorld w(k, c, cKids[i]);
    Vec3 point;
    uint32_t entity;
    const bool ok = crawl_attach_test(*h, w, point, entity, ts::at<Vec3>(c.pre_dump("origin"), 0),
                                      ts::at<Vec3>(c.pre_dump("dir"), 0), ts::at<float>(stk, 0x30));
    w.finish("crawl attach engine calls");
    k.eq_u32(ok, c.post_regs().rax & 0xff, "crawl attach result", c.frame);
    if (ok) {
      k.eq_bytes(span_of(&point, 12), c.post_dump("p"), "crawl attach point", c.frame);
      k.eq_bytes(span_of(&entity, 4), c.post_dump("e"), "crawl attach entity", c.frame);
    }
    st.crawlAttach++, st.crawlTrue += ok;
  }
  for (size_t i = 0; i < vs.size(); i++) {
    const ts::Call& c = vs[i];
    RecWorld w(k, c, vKids[i]);
    const bool ok = validate_crawl_point(*h, w, ts::at<Vec3>(c.pre_dump("pos"), 0), ts::at<Vec3>(c.pre_dump("off"), 0));
    w.finish("crawl point engine calls");
    k.eq_u32(ok, c.post_regs().rax & 0xff, "crawl point result", c.frame);
    st.valid++, st.validTrue += ok;
  }

  std::printf("%s: crawl attach %llu (%llu true), crawl point %llu (%llu true)\n", s.c_str(),
              (unsigned long long)st.crawlAttach, (unsigned long long)st.crawlTrue, (unsigned long long)st.valid,
              (unsigned long long)st.validTrue);
  std::printf("%s: batch A %llu (%llu results, %llu hits, %llu shape collects with %llu clear casts, %llu stick "
              "reads), batch B %llu "
              "(%llu skipped with several instances; %llu crawl, %llu fan 7, %llu side issues, %llu narrow, %llu "
              "platform maps), attach %llu (%llu true)\n",
              s.c_str(), (unsigned long long)st.a, (unsigned long long)st.results, (unsigned long long)st.hits,
              (unsigned long long)st.shapeCollects, (unsigned long long)st.shapeHits, (unsigned long long)st.stick, (unsigned long long)st.b,
              (unsigned long long)st.bMulti, (unsigned long long)st.crawl, (unsigned long long)st.fan7,
              (unsigned long long)st.side, (unsigned long long)st.narrow, (unsigned long long)st.platform,
              (unsigned long long)st.attach, (unsigned long long)st.attachTrue);
  std::printf("%s: shape creates %llu, shapeOn frames %llu, shape casts %llu, wantedOverride written during "
              "batch B %llu\n",
              s.c_str(), (unsigned long long)st.creates, (unsigned long long)st.shapeOn,
              (unsigned long long)st.shapeCasts, (unsigned long long)st.externalOverride);
  return k.report();
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings dir> <testset file>\n", argv[0]);
    return 2;
  }
  ts::set_game_mxcsr();
  std::vector<std::string> dirs;
  if (const char* env = std::getenv("WALLPROBE_SESSIONS")) {
    std::string s = env;
    for (size_t at = 0; at <= s.size();) {
      size_t e = s.find(',', at);
      if (e == std::string::npos) e = s.size();
      if (e > at) dirs.push_back(std::string(argv[1]) + "/" + s.substr(at, e - at));
      at = e + 1;
    }
  } else {
    dirs = ts::testset(argv[1], argv[2]);
  }
  int rc = 0;
  for (auto& dir : dirs) {
    std::set<std::string> keep = {"wh_a", "wh_b", "tw_attach", "wh_crawl", "wh_valid"};
    keep.insert(std::begin(kEngine), std::end(kEngine));
    ts::Recording rec = ts::Recording::load(dir, keep);
    const std::string s = dir.substr(dir.rfind('/') + 1);
    if (!rec.hook_by_name("wh_a")) {
      std::printf("%s: no wallhunter hooks\n", s.c_str());
      rc = 1;
      continue;
    }
    rc |= test_session(rec, s);
  }
  return rc;
}
