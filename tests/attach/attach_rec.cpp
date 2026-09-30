// Recorded check of the SwingPointHunter port: replays harness/hook/specs/testset/attach.spec calls.
// Each stage starts from its own recorded input state, so a mismatch in one stage does not feed the next:
//   slope     SlopeBounds: fb8c..fb98 from the recorded state
//   gather    GatherVolumes on the recorded sphere query result: volume records, grid, planes, fbc4
//   generate  GenerateCandidates on the recorded gather output: log (points, normals, score terms),
//             working fields, queue
//   issue     IssuePotentialValidationTests: ray origin and end per queued record, handles
//   select    SelectBest with line test results taken from the recorded clear bytes
//   collider  SwingCollider issue (rays and sweeps as submitted in the game), update, line check, wall hit
// Sessions: the test set, or ATTACH_SESSIONS=a,b (names under data/recordings).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <array>
#include <limits>
#include <memory>
#include <optional>

#include "msm2/attach.h"
#include "msm2/attach_collider.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::attach;

namespace {

constexpr size_t kSt = 0xf960, kStSize = 0x918, kQ = 0xfbcc, kQSize = 0x6ac;

std::vector<std::string> sessions(const std::string& rec_dir, const std::string& testset_file) {
  const char* env = std::getenv("ATTACH_SESSIONS");
  if (!env) return ts::testset(rec_dir, testset_file);
  std::vector<std::string> out;
  std::string s = env;
  for (size_t p = 0; p <= s.size();) {
    size_t q = s.find(',', p);
    if (q == std::string::npos) q = s.size();
    if (q > p) out.push_back(rec_dir + "/" + s.substr(p, q - p));
    p = q + 1;
  }
  return out;
}

uint8_t* bytes(Hunter& h) { return reinterpret_cast<uint8_t*>(&h); }
std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

void put(Hunter& h, size_t off, std::span<const uint8_t> d) { std::memcpy(bytes(h) + off, d.data(), d.size()); }

uint64_t dump_addr(const ts::Call& c, int phase, const std::string& label) {
  const ts::CallRecord* cr = phase == 0 ? c.pre : c.post;
  for (auto& def : c.hook->dumps)
    if (def.phase == phase && def.label == label)
      for (auto& d : cr->dumps)
        if (d.id == def.id) return d.addr;
  std::fprintf(stderr, "no dump %s\n", label.c_str());
  std::abort();
}

// Calls are ordered across hooks by the position of their records in the file (seq counts per hook); a
// nested call's records lie between its caller's pre and post records.
// Last call in `v` that returned before `c` was entered, on the same thread.
const ts::Call* before(const std::vector<ts::Call>& v, const ts::Call& c) {
  const ts::Call* r = nullptr;
  for (auto& x : v) {
    if (x.post >= c.pre) break;
    if (x.pre->tid == c.pre->tid) r = &x;
  }
  return r;
}
bool inside(const ts::Call& inner, const ts::Call& outer) {
  return inner.pre > outer.pre && inner.pre < outer.post && inner.pre->tid == outer.pre->tid;
}

// Hunter after GatherVolumes as recorded: input state, parameters, fbc4, volumes and grid (game pointers
// mapped to the port's records).
void load_gathered(Hunter& h, SwingPointParameters& cfg, const ts::Call& g) {
  put(h, kSt, g.pre_dump("st"));
  std::memcpy(&cfg, g.pre_dump("cfg").data(), sizeof cfg);
  h.cfg = &cfg;
  put(h, 0x58, g.post_dump("vol"));
  h.noNearVolume = g.post_dump("st")[0];
  auto grid = g.post_dump("grid");
  const uint64_t vol0 = dump_addr(g, 1, "vol");
  std::memcpy(h.gridCount, grid.data() + 0x4000, 0x58);
  for (int cell = 0; cell < 16; cell++)
    for (uint32_t i = 0; i < h.gridCount[cell]; i++)
      h.grid[cell][i] = &h.vol[(ts::at<uint64_t>(grid, (cell * 128 + i) * 8) - vol0) / sizeof(VolumeRecord)];
}

// Database stand-in returning the recorded query result.
struct RecordedQuery {
  std::vector<const SwingVolume*> found;
  std::vector<SwingVolume> storage;
};

struct RecordedLines : LineTestService {
  std::vector<uint32_t> handles;
  std::vector<bool> hits;
  std::vector<std::array<float, 6>> issued;
  mutable size_t next = 0;
  uint32_t issue(const float from[3], const float to[3]) override {
    issued.push_back({from[0], from[1], from[2], to[0], to[1], to[2]});
    return issued.size() <= handles.size() ? handles[issued.size() - 1] : 0;
  }
  bool hit(uint32_t) const override { return hits.at(next++); }
};

// What the replayed frames exercised (counted from the recorded outputs).
struct Coverage {
  uint64_t volumes = 0, bottom = 0, interior = 0, anchored = 0, leftHanded = 0, candidateFrames = 0, logRecords = 0,
           blocked = 0, fullQueue = 0, rays = 0, selected = 0;
  void print(const std::string& s) const {
    std::printf("%s coverage: %llu volumes (%llu bottom face, %llu interior, %llu custom anchor, %llu left-handed), "
                "%llu frames with candidates, %llu log records (%llu blocked), %llu full queues, %llu rays, %llu "
                "selections\n",
                s.c_str(), (unsigned long long)volumes, (unsigned long long)bottom, (unsigned long long)interior,
                (unsigned long long)anchored, (unsigned long long)leftHanded, (unsigned long long)candidateFrames,
                (unsigned long long)logRecords,
                (unsigned long long)blocked, (unsigned long long)fullQueue, (unsigned long long)rays,
                (unsigned long long)selected);
  }
};

void test_gather(const ts::Recording& rec, ts::Checker& k, uint64_t& skipped, Coverage& cov) {
  auto gathers = rec.calls("sph_gather");
  auto queries = rec.calls("sph_query");
  size_t qi = 0;
  auto h = std::make_unique<Hunter>();
  auto want = std::make_unique<Hunter>();
  SwingPointParameters cfg;
  for (auto& g : gathers) {
    *h = Hunter{};
    *want = Hunter{};
    put(*h, kSt, g.pre_dump("st"));
    std::memcpy(&cfg, g.pre_dump("cfg").data(), sizeof cfg);
    h->cfg = &cfg;
    RecordedQuery q;
    if (!h->disabled) {
      while (qi < queries.size() && queries[qi].pre < g.pre) qi++;
      if (qi == queries.size() || !inside(queries[qi], g)) {
        std::fprintf(stderr, "gather at frame %llu has no query\n", (unsigned long long)g.frame);
        std::abort();
      }
      const ts::Call& qc = queries[qi++];
      const int count = int(int32_t(qc.pre_regs().rax));
      if (count > 640) {
        skipped++;
        continue;
      }
      auto ptr = qc.pre_dump("ptr");
      q.storage.resize(count);
      for (int i = 0; i < count; i++) {
        if (ts::at<uint64_t>(ptr, i * 8) == 0) {
          q.found.push_back(nullptr);
          continue;
        }
        char label[8];
        std::snprintf(label, sizeof label, "v%03d", i);
        std::memcpy(&q.storage[i], qc.pre_dump(label).data(), sizeof(SwingVolume));
        q.found.push_back(&q.storage[i]);
      }
    }
    gather_volumes(*h, q.found.data(), int(q.found.size()));

    SwingPointParameters wcfg;
    load_gathered(*want, wcfg, g);
    k.eq_u32(h->volCount, want->volCount, "volCount", g.frame);
    k.eq_u32(h->noNearVolume, want->noNearVolume, "fbc4", g.frame);
    if (h->disabled) continue;  // returns before touching the grid
    for (uint32_t i = 0; i < want->volCount; i++) {
      cov.volumes++;
      cov.bottom += want->vol[i].bottomFace;
      cov.interior += want->vol[i].sixFaces;
      cov.anchored += want->vol[i].anchorMode;
      const auto& m = want->vol[i].m;
      const double det = double(m[0][0]) * (double(m[1][1]) * m[2][2] - double(m[1][2]) * m[2][1]) -
                         double(m[0][1]) * (double(m[1][0]) * m[2][2] - double(m[1][2]) * m[2][0]) +
                         double(m[0][2]) * (double(m[1][0]) * m[2][1] - double(m[1][1]) * m[2][0]);
      cov.leftHanded += det < 0.0;
    }
    // The 3 padding bytes after anchorMode are never written and hold stale game memory.
    for (uint32_t i = 0; i < want->volCount && i < 128; i++)
      k.eq_bytes(span_of(&h->vol[i], offsetof(VolumeRecord, _pad)), span_of(&want->vol[i], offsetof(VolumeRecord, _pad)),
                 "vol", g.frame);
    k.eq_bytes(span_of(h->gridCount, 0x58), span_of(want->gridCount, 0x58), "gridCount+planes", g.frame);
    for (int cell = 0; cell < 16; cell++)
      for (uint32_t i = 0; i < want->gridCount[cell] && i < h->gridCount[cell]; i++)
        k.eq_u32(uint32_t(h->grid[cell][i] - h->vol), uint32_t(want->grid[cell][i] - want->vol), "grid", g.frame);
  }
}

void test_generate(const ts::Recording& rec, ts::Checker& k, Coverage& cov) {
  auto gathers = rec.calls("sph_gather");
  auto gens = rec.calls("sph_generate");
  auto h = std::make_unique<Hunter>();
  SwingPointParameters cfg;
  for (auto& c : gens) {
    const ts::Call* g = before(gathers, c);
    if (!g) continue;
    *h = Hunter{};
    load_gathered(*h, cfg, *g);
    generate_candidates(*h);

    auto log = c.post_dump("log");
    const uint32_t n = ts::at<uint32_t>(log, 0x2e00);
    k.eq_u32(h->logCount, n, "logCount", c.frame);
    cov.candidateFrames += n > 0;
    cov.logRecords += n;
    for (uint32_t i = 0; i <= n && i < 128; i++) {
      const LogRecord& got = h->log[i];
      LogRecord w;
      std::memcpy(&w, log.data() + i * sizeof(LogRecord), sizeof w);
      k.eq_bytes(span_of(&got, 0x3c), span_of(&w, 0x3c), "log p/n/anchor", c.frame);
      static const char* terms[6] = {"term facing", "term direction", "term length", "term elevation",
                                     "term turning", "term total"};
      for (int t = 0; t < 6; t++) k.eq_f32(got.term[t], w.term[t], terms[t], c.frame);
      k.eq_bytes(span_of(&got.facingIdx, 8), span_of(&w.facingIdx, 8), "log facingIdx/flags", c.frame);
      cov.blocked += w.blocked;
    }
    auto st = c.post_dump("st");
    auto region = [&](size_t off, size_t size, const char* what) {
      k.eq_bytes(span_of(bytes(*h) + off, size), st.subspan(off - kSt, size), what, c.frame);
    };
    region(kSt, 0xfb9c - kSt, "st input");
    region(0xfb9c, 0xfbc4 - 0xfb9c, "st working");
    region(0xfbc4, 0xfc30 - 0xfbc4, "st flags/selected");
    for (int i = 0; i < 16; i++) region(0xfc30 + i * 100, 100, "queue record");
    region(0x10270, 8, "queueCount/pending");
    cov.fullQueue += ts::at<uint32_t>(st, 0x10270 - kSt) == 16;
  }
}

void test_issue(const ts::Recording& rec, ts::Checker& k, Coverage& cov) {
  auto gens = rec.calls("sph_generate");
  auto issues = rec.calls("sph_issue");
  auto rays = rec.calls("sph_ray");
  size_t ri = 0;
  auto h = std::make_unique<Hunter>();
  for (auto& c : issues) {
    RecordedLines lines;
    std::vector<const ts::Call*> mine;
    for (; ri < rays.size() && rays[ri].pre < c.post; ri++)
      if (inside(rays[ri], c)) mine.push_back(&rays[ri]);
    for (auto* r : mine) lines.handles.push_back(ts::at<uint32_t>(r->pre_dump("h"), 0));
    const ts::Call* g = before(gens, c);
    if (!g) continue;
    *h = Hunter{};
    put(*h, kSt, g->post_dump("st"));
    put(*h, kQ, c.pre_dump("q"));
    issue_line_tests(*h, lines);
    cov.rays += mine.size();
    k.eq_u32(uint32_t(lines.issued.size()), uint32_t(mine.size()), "ray count", c.frame);
    for (size_t i = 0; i < lines.issued.size() && i < mine.size(); i++) {
      float want[6];
      std::memcpy(want, mine[i]->pre_dump("o").data(), 12);
      std::memcpy(want + 3, mine[i]->pre_dump("e").data(), 12);
      static const char* what[6] = {"from.x", "from.y", "from.z", "to.x", "to.y", "to.z"};
      for (int j = 0; j < 6; j++) k.eq_f32(lines.issued[i][j], want[j], what[j], c.frame);
    }
    k.eq_bytes(span_of(bytes(*h) + kQ, kQSize), c.post_dump("q"), "queue after issue", c.frame);
  }
}

void test_select(const ts::Recording& rec, ts::Checker& k, Coverage& cov) {
  auto h = std::make_unique<Hunter>();
  for (auto& c : rec.calls("sph_select")) {
    *h = Hunter{};
    put(*h, kQ, c.pre_dump("q"));
    auto post = c.post_dump("q");
    RecordedLines lines;
    for (uint32_t i = 0; i < h->queueCount; i++) lines.hits.push_back(post[0xfc30 - kQ + i * 100 + 0x60] == 0);
    select_best(*h, lines);
    cov.selected += post[0x60];
    k.eq_bytes(span_of(&h->selected, 100), post.subspan(0, 100), "selected", c.frame);
    k.eq_bytes(span_of(bytes(*h) + 0xfc30, kQSize - 100), post.subspan(100), "queue/count/pending", c.frame);
  }
}

void test_slope(const ts::Recording& rec, ts::Checker& k) {
  auto h = std::make_unique<Hunter>();
  for (auto& c : rec.calls("sph_slope")) {
    *h = Hunter{};
    put(*h, 0xfb00, c.pre_dump("st"));
    slope_bounds(*h);
    k.eq_bytes(span_of(bytes(*h) + 0xfb00, 0x100), c.post_dump("st"), "slope bounds", c.frame);
  }
}

// ---- SwingCollider ------------------------------------------------------------------------------------

template <class T>
T load(std::span<const uint8_t> d, size_t off = 0) {
  T v;
  std::memcpy(&v, d.data() + off, sizeof v);
  return v;
}
bool nonzero(const Vec3& v) {
  return __builtin_bit_cast(uint32_t, v.x) | __builtin_bit_cast(uint32_t, v.y) | __builtin_bit_cast(uint32_t, v.z);
}

// Recorded collision manager: the issued rays/sweeps are checked against the recorded submissions; results
// are the ones the recorded collider stored (a stored hit position or normal means the test hit).
struct RecordedCollision : CollisionQueries {
  struct Op {
    char kind;
    Vec3 from, to;
    float radius;  // NaN: not recorded
    uint32_t handle;
  };
  std::vector<Op> expected, issued;
  std::vector<bool> readies;
  std::vector<std::optional<Hit>> results;
  size_t yi = 0, ri = 0;
  bool overrun = false;

  uint32_t issue(char kind, const Vec3& from, const Vec3& to, float radius) {
    issued.push_back({kind, from, to, radius, 0});
    return issued.size() <= expected.size() ? expected[issued.size() - 1].handle : 0;
  }
  uint32_t issue_ray(const Vec3& from, const Vec3& to) override { return issue('r', from, to, 0.0f); }
  uint32_t issue_sweep(const Vec3& from, const Vec3& to, float radius) override {
    return issue('s', from, to, radius);
  }
  bool ready(uint32_t) override {
    if (yi >= readies.size()) return overrun = true, false;
    return readies[yi++];
  }
  bool result(uint32_t& handle, Hit* hit) override {
    handle = kNoCollision;
    if (ri >= results.size()) return overrun = true, false;
    const auto& r = results[ri++];
    if (r) *hit = *r;
    return r.has_value();
  }
  // Line result read by 0x14678c0 when the line test was pending in `pre`.
  void add_line(const SwingCollider& pre, const SwingCollider& post) {
    if (!(0.0f > pre.lineFraction)) return;
    const bool ready = !(0.0f > post.lineFraction);
    readies.push_back(ready);
    if (!ready) return;
    if (post.lineFraction == 1.0f && !nonzero(post.lineHit))
      results.push_back(std::nullopt);
    else
      results.push_back(Hit{post.lineFraction, post.lineHit, {}});
  }
  void add_sweep(const Vec3& pos, const Vec3& normal) {
    if (nonzero(pos) || nonzero(normal))
      results.push_back(Hit{0.0f, pos, normal});
    else
      results.push_back(std::nullopt);
  }
};

struct ColliderCoverage {
  uint64_t issues = 0, wallPlants = 0, sweeps = 0, updates = 0, sweepHits = 0, lineReads = 0, lineHits = 0,
           stuck = 0, blocked = 0, checks = 0, broken = 0, wallCalls = 0, wallNormals = 0;
  void print(const std::string& s) const {
    std::printf("%s collider coverage: %llu issues (%llu with wall plant rays, %llu sweeps), %llu updates (%llu "
                "sweep hits, %llu stuck, %llu blocked), %llu line checks (%llu broken), %llu line results read "
                "(%llu hits), %llu wall hit calls (%llu normals)\n",
                s.c_str(), (unsigned long long)issues, (unsigned long long)wallPlants, (unsigned long long)sweeps,
                (unsigned long long)updates, (unsigned long long)sweepHits, (unsigned long long)stuck,
                (unsigned long long)blocked, (unsigned long long)checks, (unsigned long long)broken,
                (unsigned long long)lineReads, (unsigned long long)lineHits, (unsigned long long)wallCalls,
                (unsigned long long)wallNormals);
  }
};

void compare_issued(ts::Checker& k, const RecordedCollision& q, uint64_t frame) {
  k.eq_u32(uint32_t(q.issued.size()), uint32_t(q.expected.size()), "collider issue count", frame);
  for (size_t i = 0; i < q.issued.size() && i < q.expected.size(); i++) {
    const auto &e = q.expected[i], &p = q.issued[i];
    k.eq_u32(uint32_t(p.kind), uint32_t(e.kind), "collider issue kind", frame);
    k.eq_bytes(span_of(&p.from, 12), span_of(&e.from, 12), "collider issue from", frame);
    k.eq_bytes(span_of(&p.to, 12), span_of(&e.to, 12), "collider issue to", frame);
    if (e.radius == e.radius) k.eq_bytes(span_of(&p.radius, 4), span_of(&e.radius, 4), "collider issue radius", frame);
  }
}

// Issue 0x14686c0: inputs are the hero matrix and swing velocity; the attach point and the wall plant flag
// are taken from the collider after the call (lineTo, +0x250).
void test_collider_issue(const ts::Recording& rec, ts::Checker& k, ColliderCoverage& cov) {
  std::vector<std::pair<const char*, std::vector<ts::Call>>> subs;
  for (const char* n : {"col_wallray", "col_ahead", "col_sidea", "col_sideb"}) subs.push_back({n, rec.calls(n)});
  for (auto& c : rec.calls("fn_14686c0")) {
    SwingCollider col, post;
    std::memcpy(&col, c.pre_dump("cin").data(), sizeof col);
    std::memcpy(&post, c.post_dump("cout").data(), sizeof post);
    ColliderInput in{};
    in.heroPos = load<Vec3>(c.pre_dump("hero"), 0x30);
    in.vel = load<Vec3>(c.pre_dump("ovel"));
    in.attach = post.lineTo;
    in.wallPlant = post.wallPending;

    std::vector<std::pair<const ts::CallRecord*, RecordedCollision::Op>> nested;
    for (auto& [name, calls] : subs)
      for (auto& s : calls)
        if (inside(s, c)) {
          const bool ahead = std::string(name) == "col_ahead";
          nested.push_back({s.pre,
                            {std::string(name) == "col_wallray" ? 'r' : 's', load<Vec3>(s.pre_dump("o")),
                             load<Vec3>(s.pre_dump("e")),
                             ahead ? load<float>(s.pre_dump("r")) : std::numeric_limits<float>::quiet_NaN(),
                             load<uint32_t>(s.pre_dump("h"))}});
        }
    std::sort(nested.begin(), nested.end(), [](auto& a, auto& b) { return a.first < b.first; });
    RecordedCollision q;
    size_t i = 0;
    for (; i < nested.size() && nested[i].second.kind == 'r'; i++) q.expected.push_back(nested[i].second);
    q.expected.push_back({'r', post.lineFrom, post.lineTo, std::numeric_limits<float>::quiet_NaN(), post.lineHandle});
    for (; i < nested.size(); i++) q.expected.push_back(nested[i].second);

    collider_issue(col, in, q);
    compare_issued(k, q, c.frame);
    k.eq_bytes(span_of(&col, sizeof col), span_of(&post, sizeof post), "collider after issue", c.frame);
    cov.issues++;
    cov.wallPlants += post.wallPending;
    for (auto& e : q.expected) cov.sweeps += e.kind == 's';
  }
}

// SwingCollider_Update 0x14684c0. The mover velocity and time in state behind the stuck timer are not
// recorded: they are chosen so that the mover/time part of the condition matches the recorded outcome, which
// checks the swing speed part, dt + previous time and the reset (the oracle test covers the rest).
void test_collider_update(const ts::Recording& rec, ts::Checker& k, ColliderCoverage& cov) {
  for (auto& c : rec.calls("swing_collider")) {
    SwingCollider col, post;
    std::memcpy(&col, c.pre_dump("cin").data(), sizeof col);
    std::memcpy(&post, c.post_dump("col").data(), sizeof post);
    ColliderInput in{};
    in.vel = load<Vec3>(c.pre_dump("ovel"));
    const Vec3 opos = load<Vec3>(c.pre_dump("opos"));
    in.ownerX = opos.x, in.ownerZ = opos.z;
    const bool stuck = post.stuckTime != 0.0f;
    in.moverVel = stuck ? Vec3{0.0f, 0.0f, 0.0f} : Vec3{100.0f, 0.0f, 0.0f};
    in.timeInState = 1.0f;
    RecordedCollision q;
    q.add_line(col, post);
    for (int i = 0; i < 7; i++) q.add_sweep(post.aheadHit[i], post.aheadNormal[i]);
    for (int i = 0; i < 4; i++) {
      q.add_sweep(post.sideHitA[i], post.sideNormalA[i]);
      q.add_sweep(post.sideHitB[i], post.sideNormalB[i]);
    }
    const bool lineRead = !q.readies.empty() && q.readies[0];
    collider_update(col, c.pre_regs().xmm_f(1), in, q);
    k.eq_bytes(span_of(&col, sizeof col), span_of(&post, sizeof post), "collider after update", c.frame);
    k.eq_u32(q.overrun || q.ri != q.results.size() || q.yi != q.readies.size(), 0, "collider update result reads",
             c.frame);
    cov.updates++;
    for (size_t i = lineRead; i < q.results.size(); i++) cov.sweepHits += q.results[i].has_value();
    cov.lineReads += lineRead;
    cov.lineHits += lineRead && q.results[0].has_value();
    cov.stuck += stuck;
    cov.blocked += post.lineBlockedTime != 0.0f;
  }
}

// Line check 0x1468470 (dt = the simulation dt global converted to float) and WallHit 0x1467aa0.
void test_collider_checks(const ts::Recording& rec, ts::Checker& k, ColliderCoverage& cov) {
  for (auto& c : rec.calls("fn_1468470")) {
    SwingCollider col, post;
    std::memcpy(&col, c.pre_dump("cin").data(), sizeof col);
    post = col;
    std::memcpy(&post, c.post_dump("col").data(), 0x250);
    RecordedCollision q;
    q.add_line(col, post);
    const bool broken = collider_line_broken(col, float(load<double>(c.pre_dump("dt"))), q);
    k.eq_u32(broken, uint32_t(c.post_regs().rax & 0xff), "line broken return", c.frame);
    k.eq_bytes(span_of(&col, 0x250), span_of(&post, 0x250), "collider after line check", c.frame);
    cov.checks++;
    cov.broken += broken;
    const bool lineRead = !q.readies.empty() && q.readies[0];
    cov.lineReads += lineRead;
    cov.lineHits += lineRead && q.results[0].has_value();
  }
  auto hits = rec.calls("col_wallhit");
  for (auto& c : rec.calls("fn_1466b70")) {
    SwingCollider col, post;
    std::memcpy(&col, c.pre_dump("cin").data(), sizeof col);
    post = col;
    std::memcpy(&post, c.post_dump("col").data(), 0x250);
    RecordedCollision q;
    for (auto& h : hits)
      if (inside(h, c)) q.results.push_back(CollisionQueries::Hit{0.0f, load<Vec3>(h.pre_dump("p")), {}});
    if (col.wallPending && q.results.size() < 9) q.results.push_back(std::nullopt);
    Vec3 n{};
    const bool ok = collider_wall_hit(col, q, &n);
    k.eq_u32(ok, uint32_t(c.post_regs().rax & 0xff), "wall hit return", c.frame);
    if (ok) k.eq_bytes(span_of(&n, 12), c.post_dump("hit").subspan(0, 12), "wall hit normal", c.frame);
    k.eq_bytes(span_of(&col, 0x250), span_of(&post, 0x250), "collider after wall hit", c.frame);
    cov.wallCalls++;
    cov.wallNormals += ok;
  }
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings dir> <testset file>\n", argv[0]);
    return 2;
  }
  int rc = 0;
  for (auto& dir : sessions(argv[1], argv[2])) {
    ts::Recording rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("sph_generate")) {
      std::printf("%s: no attach hooks\n", dir.c_str());
      rc = 1;
      continue;
    }
    std::string s = dir.substr(dir.rfind('/') + 1);
    ts::Checker slope{s + " slope"}, gather{s + " gather"}, gen{s + " generate"}, issue{s + " issue"},
        select{s + " select"};
    uint64_t skipped = 0;
    Coverage cov;
    test_slope(rec, slope);
    test_gather(rec, gather, skipped, cov);
    test_generate(rec, gen, cov);
    test_issue(rec, issue, cov);
    test_select(rec, select, cov);
    cov.print(s);
    if (skipped) std::printf("%s gather: %llu calls skipped (query returned more than 640 volumes)\n", s.c_str(),
                             (unsigned long long)skipped);
    rc |= slope.report() | gather.report() | gen.report() | issue.report() | select.report();
    if (!rec.hook_by_name("col_ahead")) {
      std::printf("%s: no collider hooks\n", s.c_str());
      rc = 1;
      continue;
    }
    ts::Checker cissue{s + " collider issue"}, cupdate{s + " collider update"}, cchecks{s + " collider checks"};
    ColliderCoverage ccov;
    test_collider_issue(rec, cissue, ccov);
    test_collider_update(rec, cupdate, ccov);
    test_collider_checks(rec, cchecks, ccov);
    ccov.print(s);
    rc |= cissue.report() | cupdate.report() | cchecks.report();
  }
  return rc;
}
