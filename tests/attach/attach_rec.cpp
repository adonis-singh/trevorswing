// Recorded check of the SwingPointHunter port: replays harness/hook/specs/testset/attach.spec calls.
// Each stage starts from its own recorded input state, so a mismatch in one stage does not feed the next:
//   slope     SlopeBounds: fb8c..fb98 from the recorded state
//   gather    GatherVolumes on the recorded sphere query result: volume records, grid, planes, fbc4
//   generate  GenerateCandidates on the recorded gather output: log (points, normals, score terms),
//             working fields, queue
//   issue     IssuePotentialValidationTests: ray origin and end per queued record, handles
//   select    SelectBest with line test results taken from the recorded clear bytes
// Sessions: the test set, or ATTACH_SESSIONS=a,b (names under data/recordings).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <array>
#include <memory>

#include "msm2/attach.h"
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
  uint64_t volumes = 0, bottom = 0, interior = 0, anchored = 0, candidateFrames = 0, logRecords = 0, blocked = 0,
           fullQueue = 0, rays = 0, selected = 0;
  void print(const std::string& s) const {
    std::printf("%s coverage: %llu volumes (%llu bottom face, %llu interior, %llu custom anchor), %llu frames with "
                "candidates, %llu log records (%llu blocked), %llu full queues, %llu rays, %llu selections\n",
                s.c_str(), (unsigned long long)volumes, (unsigned long long)bottom, (unsigned long long)interior,
                (unsigned long long)anchored, (unsigned long long)candidateFrames, (unsigned long long)logRecords,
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
  }
  return rc;
}
