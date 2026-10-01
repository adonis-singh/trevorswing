// Chained test of the HeroPerchTargeting frame (msm2::launch ResolveFrame, SetupFrame with MarkupCandidates,
// IssueSweeps) over the three recorded batch updates 0x10be6c0, 0x10be790, 0x10be550 (hooks ptf_update,
// ptf_setup, ptf_issue: the first targeting of the list before and after) and the launch TM's resolve through
// ResolvedTarget 0x10c0f10 (sel_resolve with that caller; the first resolve of a frame does the work). The port's
// targeting is carried from one update to the next; at each entry, words that differ from the recorded state were
// written by code outside these updates and are listed (the host must write them), then taken from the recording.
// The gather 0x10bfbd0 inside the issue update is not run: its result is the targeting at the sweep issue entry
// (pi_issue), and the words it changed are listed too. Each update is compared word by word at return; its world
// queries come from the hooks inside it (issue_replay.h).
#include <cstdio>
#include <map>
#include <set>
#include <string>

#include "issue_replay.h"

using namespace issue_replay;

namespace {

enum Phase { kUpdate, kSetup, kIssue, kResolve };
const char* kPhaseName[4] = {"update", "setup", "issue", "TM resolve"};
constexpr uint64_t kTmResolveRet = 0x10c0f1e;  // 0x10c4190 called from ResolvedTarget 0x10c0f10

constexpr size_t kRecOff = offsetof(PerchTargeting, Records);

// Loads the recorded targeting at tAddr into t with its Ranked pointers into t.Records.
void rebase(PerchTargeting& t, std::span<const uint8_t> d, uint64_t tAddr) {
  t = load<PerchTargeting>(d);
  for (auto& p : t.Ranked) {
    uint64_t off = (uint64_t)p - tAddr - kRecOff;
    if (off < sizeof t.Records && off % sizeof(PerchRecord) == 0) p = &t.Records[off / sizeof(PerchRecord)];
  }
}

// t with its Ranked pointers into t.Records moved to the recorded targeting at tAddr.
PerchTargeting unrebased(const PerchTargeting& t, uint64_t tAddr) {
  PerchTargeting u;
  std::memcpy(&u, &t, sizeof t);
  for (int k = 0; k < 10; k++) {
    uint64_t off = (uint64_t)t.Ranked[k] - (uint64_t)t.Records;
    if (off < sizeof t.Records) u.Ranked[k] = (PerchRecord*)(tAddr + kRecOff + off);
  }
  return u;
}

// Word offsets where a differs from b, into hist.
int diff_words(const PerchTargeting& a, const PerchTargeting& b, std::map<size_t, int>& hist) {
  int n = 0;
  auto x = (const uint8_t*)&a, y = (const uint8_t*)&b;
  for (size_t o = 0; o < sizeof a; o += 4)
    if (std::memcmp(x + o, y + o, 4)) hist[o]++, n++;
  return n;
}

const char* field(size_t o) {
  static char buf[32];
  if (o >= kRecOff && o < kRecOff + sizeof(PerchTargeting::Records)) {
    std::snprintf(buf, sizeof buf, "Records[%zu]+0x%zx", (o - kRecOff) / sizeof(PerchRecord),
                  (o - kRecOff) % sizeof(PerchRecord));
    return buf;
  }
  if (o >= offsetof(PerchTargeting, Target) && o < offsetof(PerchTargeting, Ranked)) {
    std::snprintf(buf, sizeof buf, "Target+0x%zx", o - offsetof(PerchTargeting, Target));
    return buf;
  }
  std::snprintf(buf, sizeof buf, "+0x%zx", o);
  return buf;
}

// Words of Target and of each record are summarized (word count, most frequent count); others listed.
void print_hist(const char* what, const std::map<size_t, int>& hist) {
  std::printf("  %s: %zu words\n", what, hist.size());
  std::map<std::string, std::pair<int, int>> regions;
  for (auto& [o, n] : hist) {
    std::string f = field(o);
    const size_t plus = f.find('+');
    if (plus != std::string::npos && plus > 0) {
      auto& r = regions[f.substr(0, plus)];
      r.first++, r.second = std::max(r.second, n);
      continue;
    }
    std::printf("    %-22s %d\n", f.c_str(), n);
  }
  for (auto& [name, r] : regions)
    std::printf("    %-22s %d words, at most %d times\n", name.c_str(), r.first, r.second);
}

// Frames in which a hook recorded its max_calls_per_frame (later calls are missing).
void add_capped(const ts::Recording& rec, const char* hook, uint32_t cap, std::set<uint64_t>& out) {
  std::map<uint64_t, uint32_t> n;
  for (auto& c : rec.calls(hook))
    if (++n[c.frame] >= cap) out.insert(c.frame);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("ptf_update") || !rec.hook_by_name("pm_comp") || !rec.hook_by_name("pi_issue")) {
      std::printf("%s: no perch frame hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_frame " + dir};
    uint64_t base = rec.image_base;

    std::vector<ts::Call> drivers[3] = {rec.calls("ptf_update"), rec.calls("ptf_setup"), rec.calls("ptf_issue")};
    std::vector<std::pair<const ts::Call*, Phase>> order;
    for (int p = 0; p < 3; p++)
      for (auto& c : drivers[p]) order.push_back({&c, Phase(p)});
    auto resolves = rec.calls("sel_resolve");
    for (auto& c : resolves)
      if (ret_rva(c, base) == kTmResolveRet) order.push_back({&c, kResolve});
    std::sort(order.begin(), order.end(), [](auto& a, auto& b) { return pre_ix(*a.first) < pre_ix(*b.first); });

    auto ready = rec.calls("sel_ready"), result = rec.calls("sel_result"), kind = rec.calls("sel_kind");
    auto hit = rec.calls("sel_hit"), hitpos = rec.calls("sel_hitpos");
    auto msgs = rec.calls("pi_msg");
    std::vector<ts::Call> pays[4] = {rec.calls("pi_pay1"), rec.calls("pi_pay2"), rec.calls("pi_pay3"),
                                     rec.calls("pi_pay4")};
    auto cfg = rec.calls("pi_cfg"), pos = rec.calls("pi_pos"), range = rec.calls("pi_range");
    auto angle = rec.calls("pi_angle"), flag = rec.calls("pi_flag22"), vel = rec.calls("pi_vel");
    auto lockent = rec.calls("pi_lockent"), hunter = rec.calls("pi_hunter");
    auto mlist = rec.calls("pm_list"), mcomp = rec.calls("pm_comp"), ment = rec.calls("pm_ent");
    auto mset = rec.calls("pm_set"), mworld = rec.calls("pm_world"), mins = rec.calls("pm_ins");
    auto comp = rec.calls("pb_comp"), comp2 = rec.calls("pb_comp2");
    auto issues = rec.calls("pi_issue"), cplign = rec.calls("pi_cplign"), ign = rec.calls("pi_ign");
    auto unign = rec.calls("pi_unign"), cplact = rec.calls("pi_cplact"), cplent = rec.calls("pi_cplent");
    auto sweep = rec.calls("pi_sweep"), ray = rec.calls("pi_ray");

    std::set<uint64_t> capped;
    add_capped(rec, "pm_comp", 64, capped);
    add_capped(rec, "pm_ent", 64, capped);
    for (const char* h : {"pm_set", "pm_world", "pm_ins"}) add_capped(rec, h, 16, capped);

    static PerchTargeting cur;
    bool carry = false;
    uint64_t carryAddr = 0;
    std::map<size_t, int> external[4], gathered;
    int nRun[4] = {}, nIdle = 0, nMulti = 0, nCapped = 0, nCarried = 0, nMarkups = 0, nInserts = 0, nSweeps = 0;
    int nPosts = 0;
    for (auto& [c, ph] : order) {
      uint64_t f = c->frame;
      const uint32_t n = ph == kResolve ? 1 : (uint32_t)c->pre_regs().rdx;
      if (n == 0) continue;
      if (n != 1 || !dump_ok(*c, 0, "t")) {
        nMulti++, carry = false;
        continue;
      }
      if (ph == kSetup && capped.count(f)) {
        nCapped++, carry = false;
        continue;
      }
      const uint64_t tAddr = ph == kResolve ? c->pre_regs().rcx : ts::at<uint64_t>(c->pre_dump("tp"), 0);
      auto pre = c->pre_dump("t");
      if (carry && carryAddr == tAddr && !diff_words(unrebased(cur, tAddr), load<PerchTargeting>(pre), external[ph]))
        nCarried++;
      rebase(cur, pre, tAddr);
      uint8_t flags = pre[0x25];
      float dt = (sf(c->pre_regs().xmm_f(2)) * sf(ts::at<float>(pre, 0x18))).v;
      if (ph == kResolve) {
        SweepReplay q;
        q.chk = &chk, q.frame = f;
        q.ready = inside(ready, *c), q.result = inside(result, *c), q.kind = inside(kind, *c);
        q.hit = inside(hit, *c), q.hitpos = inside(hitpos, *c);
        Resolve(cur, ts::at<uint32_t>(c->pre_dump("frame"), 0), ts::at<uint8_t>(c->pre_dump("dbg"), 0) != 0, q);
        if (!q.empty()) fail(f, "recorded resolve calls left over");
      } else if (!(flags & 1) || (flags & 2)) {
        nIdle++;
      } else if (ph == kUpdate) {
        SweepReplay q;
        q.chk = &chk, q.frame = f;
        q.ready = inside(ready, *c), q.result = inside(result, *c), q.kind = inside(kind, *c);
        q.hit = inside(hit, *c), q.hitpos = inside(hitpos, *c);
        ChangeReplay cq;
        cq.chk = &chk, cq.frame = f, cq.base = base;
        cq.msg = inside(msgs, *c);
        for (int k = 0; k < 4; k++) cq.pay[k] = inside(pays[k], *c);
        ResolveFrame(cur, ts::at<uint32_t>(c->pre_dump("frame"), 0), dt, ts::at<uint8_t>(c->pre_dump("dbg"), 0) != 0, q,
                     cq);
        if (!q.empty() || !cq.empty()) fail(f, "recorded update calls left over");
        nPosts += cq.nPosts;
      } else if (ph == kSetup) {
        auto view = load<TargetingView>(c->pre_dump("view"));
        SetupReplay sq;
        sq.chk = &chk, sq.frame = f;
        sq.cfg = inside(cfg, *c), sq.pos = inside(pos, *c), sq.range = inside(range, *c);
        sq.angle = inside(angle, *c), sq.flag = inside(flag, *c), sq.vel = inside(vel, *c);
        sq.lockent = inside(lockent, *c), sq.hunter = inside(hunter, *c);
        MarkupReplay mq;
        mq.chk = &chk, mq.frame = f;
        mq.list = inside(mlist, *c), mq.comp = inside(mcomp, *c), mq.ent = inside(ment, *c);
        mq.lp = merged(inside(comp, *c), inside(comp2, *c));
        mq.set = inside(mset, *c), mq.world = inside(mworld, *c), mq.ins = inside(mins, *c);
        SetupFrame(cur, view, dt, sq, mq);
        if (!sq.empty() || !mq.empty()) fail(f, "recorded setup calls left over");
        nMarkups += mq.nMarkups, nInserts += mq.nInserts;
      } else {
        auto in = inside(issues, *c);
        if (in.size() != 1) fail(f, "not one sweep issue in the issue update");
        const ts::Call& is = *in.front();
        auto view = load<TargetingView>(c->pre_dump("view"));
        diff_words(unrebased(cur, tAddr), load<PerchTargeting>(is.pre_dump("t")), gathered);
        rebase(cur, is.pre_dump("t"), tAddr);
        Vec3 origin = IssueOrigin(view);
        eq_vec(chk, origin, vec(is.pre_dump("origin")), "sweep origin", f);
        IssueReplay q;
        q.chk = &chk, q.frame = f, q.base = base;
        q.comp = merged(inside(comp, is), inside(comp2, is));
        q.cplign = inside(cplign, is), q.ign = inside(ign, is), q.unign = inside(unign, is);
        q.cplact = inside(cplact, is), q.cplent = inside(cplent, is), q.sweep = inside(sweep, is), q.ray = inside(ray, is);
        IssueSweeps(cur, view, origin, ts::at<uint32_t>(c->pre_dump("frame"), 0), q);
        if (!q.empty()) fail(f, "recorded issue calls left over");
        nSweeps += q.nSweeps + q.nRays;
      }
      nRun[ph]++;
      PerchTargeting got = unrebased(cur, tAddr);
      char what[32];
      std::snprintf(what, sizeof what, "%s targeting", kPhaseName[ph]);
      compare_words(chk, &got, c->post_dump("t"), sizeof got, what, f);
      carry = true, carryAddr = tAddr;
    }
    std::printf("%s: %d update, %d setup, %d issue, %d TM resolve runs (%d with the targeting idle); %d markups, "
                "%d markup inserts, %d sweeps/rays, %d messages; skipped %d (several targetings), %d (capped "
                "hooks); %d entries with the carried state unchanged\n",
                dir.c_str(), nRun[0], nRun[1], nRun[2], nRun[3], nIdle, nMarkups, nInserts, nSweeps, nPosts, nMulti, nCapped,
                nCarried);
    for (int p = 0; p < 4; p++) {
      char what[64];
      std::snprintf(what, sizeof what, "written outside the updates before %s", kPhaseName[p]);
      print_hist(what, external[p]);
    }
    print_hist("written by the gather", gathered);
    if (nRun[0] + nRun[1] + nRun[2] == 0) continue;
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_frame: no perch frames in the test set\n");
    return 1;
  }
  return rc;
}
