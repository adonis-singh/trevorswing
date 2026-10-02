// answer_diff <recording dir> <answers file>: the answers tse_game --answers logged (msm2host/answers.h) against the
// inputs of the same calls in an MSM2 recording of the same pad script (script frame = recording frame -
// session.json script_start_frame, as gta/harness/sbs_host.py). Tracker update 0xf2f120: the host's answer of
// script frame s + 1 against the recorded trk_update call of frame s (the host runs the mover job and the tracker
// update at the start of the next step, MSM2 late in the same frame). InitAnim 0x132b040: the n-th host call against the n-th recorded call from script
// frame 0 (the swing may start a frame apart); chase, indoor and axis only where MSM2 asked. TM_TransitionPointLaunch
// 0x111cb10: the recorded tm_pointlaunch call of the same script frame. tse_game's world is
// GTA's, turned onto the MSM2 hero path, so vectors compare as (horizontal length, y). Prints per answer the first
// script frame it differs on, both values and how many compared frames differ; the first line names the first
// wiring difference.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "../state/tree.h"
#include "../tracker/update_in.h"
#include "answers.h"

namespace an = msm2host::answers;

namespace {

uint64_t scriptStart(const std::string& dir) {
  std::ifstream f(dir + "/session.json");
  std::stringstream ss;
  ss << f.rdbuf();
  std::smatch m;
  const std::string s = ss.str();
  if (!std::regex_search(s, m, std::regex("\"script_start_frame\":\\s*(\\d+)")))
    tracker_rec::fail("session.json has no script_start_frame", 0);
  return std::stoull(m[1]);
}

struct Diff {
  uint32_t first = 0, n = 0, compared = 0;
  std::string host, msm2;
};

struct Report {
  std::map<std::string, Diff> d;
  void cmp(const std::string& name, uint32_t frame, bool same, const std::string& host, const std::string& msm2) {
    Diff& x = d[name];
    x.compared++;
    if (same) return;
    if (x.n++ == 0) x.first = frame, x.host = host, x.msm2 = msm2;
  }
  void f(const std::string& name, uint32_t frame, float h, float m) {
    const bool same = std::fabs(h - m) <= 1e-4f * std::max({1.0f, std::fabs(h), std::fabs(m)});
    cmp(name, frame, same, std::to_string(h), std::to_string(m));
  }
  void u(const std::string& name, uint32_t frame, uint32_t h, uint32_t m) {
    cmp(name, frame, h == m, std::to_string(h), std::to_string(m));
  }
  void v(const std::string& name, uint32_t frame, const msm2::Vec3& h, const msm2::Vec3& m) {
    f(name + ".xz", frame, std::hypot(h.x, h.z), std::hypot(m.x, m.z));
    f(name + ".y", frame, h.y, m.y);
  }
  // Byte blocks by their first differing 4-byte word.
  void words(const std::string& name, uint32_t frame, const uint8_t* h, const uint8_t* m, uint32_t size) {
    for (uint32_t off = 0; off < size; off += 4)
      if (std::memcmp(h + off, m + off, 4)) {
        uint32_t a, b;
        std::memcpy(&a, h + off, 4);
        std::memcpy(&b, m + off, 4);
        char s[64];
        std::snprintf(s, sizeof s, "+0x%x %08x", off, a);
        char t[64];
        std::snprintf(t, sizeof t, "+0x%x %08x", off, b);
        cmp(name, frame, false, s, t);
        return;
      }
    cmp(name, frame, true, "", "");
  }
  void print() const {
    std::vector<std::pair<std::string, Diff>> v(d.begin(), d.end());
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) {
      return (a.second.n == 0) != (b.second.n == 0) ? a.second.n != 0 : a.second.first < b.second.first;
    });
    for (auto& [name, x] : v) {
      if (x.n == 0) std::printf("  %-28s same on %u frames\n", name.c_str(), x.compared);
      else
        std::printf("  %-28s first differs at script frame %u: host %s, msm2 %s (%u of %u frames)\n", name.c_str(),
                    x.first, x.host.c_str(), x.msm2.c_str(), x.n, x.compared);
    }
  }
};

void tracker(const ts::Recording& rec, uint64_t s0, const std::vector<an::Record>& log) {
  std::map<uint32_t, const an::TrackerUpdate*> host;
  uint32_t twice = 0;
  for (auto& r : log)
    if (r.kind == an::Kind::TrackerUpdate) {
      if (r.data.size() != sizeof(an::TrackerUpdate)) tracker_rec::fail("tracker answer size", r.frame);
      twice += !host.emplace(r.frame, reinterpret_cast<const an::TrackerUpdate*>(r.data.data())).second;
    }
  Report rp;
  uint32_t lo = UINT32_MAX, hi = 0;
  for (auto& c : rec.calls("trk_update")) {
    if (c.frame < s0) continue;
    const uint32_t s = uint32_t(c.frame - s0);
    auto it = host.find(s + 1);
    if (it == host.end()) continue;
    lo = std::min(lo, s), hi = std::max(hi, s);
    const an::TrackerUpdate& h = *it->second;
    const an::TrackerUpdate m = an::trackerUpdate(tracker_rec::updateIn(rec, c), c.pre_dump("trk").data(), c.pre_dump("mover").data());
    rp.f("dt", s, h.dt, m.dt);
    rp.u("dataOverride", s, h.dataOverride, m.dataOverride);
    rp.u("trackerSetup", s, h.hasTrackerSetup, m.hasTrackerSetup);
    rp.u("mover716", s, h.mover716, m.mover716);
    rp.f("moverHeight", s, h.moverHeight, m.moverHeight);
    rp.v("moverVel", s, h.moverVel, m.moverVel);
    rp.v("moverVelNoPlatform", s, h.moverVelNoPlatform, m.moverVelNoPlatform);
    rp.u("tmFixedSetup", s, h.tmFixedSetup, m.tmFixedSetup);
    rp.u("tmNoSpeedMomentum", s, h.tmNoSpeedMomentum, m.tmNoSpeedMomentum);
    rp.u("tm802b5", s, h.tm802b5, m.tm802b5);
    rp.u("tmAe0", s, h.tmAe0, m.tmAe0);
    rp.v("tm7a8", s, h.tm7a8, m.tm7a8);
    rp.f("tm7d4", s, h.tm7d4, m.tm7d4);
    rp.v("tm760", s, h.tm760, m.tm760);
    rp.v("tm740", s, h.tm740, m.tm740);
    rp.words("config", s, h.config, m.config, an::kSwingConfigSize);
    rp.words("setup.low", s, h.low, m.low, an::kSetupSize);
    rp.words("setup.high", s, h.high, m.high, an::kSetupSize);
    rp.words("setup.fixed", s, h.fixed, m.fixed, an::kSetupSize);
    rp.words("tracker (state)", s, h.trk, m.trk, msm2::tracker::kTrackerSize);
    // The MoverStandard words MoverVelocity reads: (+0x2d4 - +0x3c4 [- +0x304]) / +0x44c.
    auto mv = [](const uint8_t* p, uint32_t off) {
      msm2::Vec3 v;
      std::memcpy(&v, p + off, 12);
      return v;
    };
    auto mf = [](const uint8_t* p, uint32_t off) {
      float v;
      std::memcpy(&v, p + off, 4);
      return v;
    };
    rp.v("mover +0x2d4", s, mv(h.mover, 0x2d4), mv(m.mover, 0x2d4));
    rp.v("mover +0x304", s, mv(h.mover, 0x304), mv(m.mover, 0x304));
    rp.v("mover +0x3c4", s, mv(h.mover, 0x3c4), mv(m.mover, 0x3c4));
    rp.f("mover +0x44c", s, mf(h.mover, 0x44c), mf(m.mover, 0x44c));
  }
  if (lo > hi) {
    std::printf("tracker update 0xf2f120: no script frame with both a host answer and a recorded call\n");
    return;
  }
  std::printf("tracker update 0xf2f120: script frames %u-%u (%zu host frames, %u logged twice)\n", lo, hi, host.size(),
              twice);
  rp.print();
}

void initAnim(const ts::Recording& rec, uint64_t s0, const std::vector<an::Record>& log) {
  std::vector<std::pair<uint32_t, an::InitAnim>> host;
  for (auto& r : log)
    if (r.kind == an::Kind::InitAnim) {
      if (r.data.size() != sizeof(an::InitAnim)) tracker_rec::fail("InitAnim answer size", r.frame);
      an::InitAnim a;
      std::memcpy(&a, r.data.data(), sizeof a);
      host.push_back({r.frame, a});
    }
  st::Tree tree(rec, {"fn_132b040", "anim_ia_chase", "anim_ia_indoor", "anim_ia_axis"});
  std::vector<const st::Node*> calls;
  for (const st::Node* c : tree.calls("fn_132b040"))
    if (c->frame >= s0) calls.push_back(c);
  std::printf("InitAnim 0x132b040: %zu host calls, %zu recorded from script frame 0\n", host.size(), calls.size());
  Report rp;
  for (size_t i = 0; i < std::min(host.size(), calls.size()); i++) {
    const st::Node& c = *calls[i];
    const auto& [hf, h] = host[i];
    const uint32_t s = uint32_t(c.frame - s0);
    std::printf("  call %zu: host script frame %u, msm2 %u\n", i, hf, s);
    rp.u("trackerState", s, h.trackerState, ts::at<uint32_t>(c.pre_dump("trk130"), 0));
    rp.u("tracker700", s, h.tracker700, c.pre_dump("trk700")[0]);
    for (const st::Node* k : c.kids) {
      if (k->name() == "anim_ia_chase") rp.u("chase", s, h.chase, k->post_regs().rax & 0xff);
      else if (k->name() == "anim_ia_indoor") rp.u("indoors", s, h.indoors, k->post_regs().rax & 0xff);
      else if (k->name() == "anim_ia_axis") rp.f("inputAxis", s, h.inputAxis, k->post_regs().xmm_f(0));
    }
  }
  rp.print();
}

// TM_TransitionPointLaunch 0x111cb10: the first host call of each script frame against the recorded tm_pointlaunch
// call of that frame, over the script frames both runs cover; `called` compares which frames have a call. The hero
// matrix rows compare as vectors (the position is the world's); the frame counters as the frames since TM +0xa28;
// the input object by the two prompt slots the transition reads (4 and 0xe: code +0x1c, flags +0x30) and +0xba86.
void launchStart(const ts::Recording& rec, uint64_t s0, const std::vector<an::Record>& log) {
  std::map<uint32_t, const an::LaunchStart*> host;
  for (auto& r : log)
    if (r.kind == an::Kind::LaunchStart) {
      if (r.data.size() != sizeof(an::LaunchStart)) tracker_rec::fail("launch start answer size", r.frame);
      host.emplace(r.frame, reinterpret_cast<const an::LaunchStart*>(r.data.data()));
    }
  std::map<uint32_t, ts::Call> msm2;
  for (auto& c : rec.calls("tm_pointlaunch"))
    if (c.frame >= s0) msm2.emplace(uint32_t(c.frame - s0), c);
  const uint32_t end = std::min<uint64_t>(rec.frames.back().index + 1 - s0, log.back().frame + 1);
  Report rp;
  struct Run {
    uint32_t from, to;
    const char* side;
    uint32_t flags;
  };
  std::vector<Run> only;
  for (uint32_t s = 0; s < end; s++) {
    auto h = host.find(s);
    auto m = msm2.find(s);
    rp.u("called", s, h != host.end(), m != msm2.end());
    if ((h == host.end()) != (m == msm2.end())) {
      const char* side = h != host.end() ? "host" : "msm2";
      const uint32_t flags = h != host.end() ? h->second->flags : uint32_t(m->second.pre_regs().rdx);
      if (!only.empty() && only.back().to + 1 == s && only.back().side == side && only.back().flags == flags)
        only.back().to = s;
      else
        only.push_back({s, s, side, flags});
    }
    if (h == host.end() || m == msm2.end()) continue;
    const an::LaunchStart& a = *h->second;
    const ts::Call& c = m->second;
    const auto tm = c.pre_dump("tm");
    const auto inp = c.pre_dump("inp");
    msm2::launch::TmFields t;
    std::memcpy(&t, tm.data(), sizeof t);
    const uint32_t frame = ts::at<uint32_t>(c.pre_dump("frame"), 0);
    rp.u("flags", s, a.flags, uint32_t(c.pre_regs().rdx));
    rp.u("arg3", s, a.arg3, uint32_t(c.pre_regs().r8));
    for (int r = 0; r < 3; r++) {
      const char* row[] = {"tm hero right", "tm hero up", "tm hero forward"};
      rp.v(row[r], s, {a.tm.Hero[r][0], a.tm.Hero[r][1], a.tm.Hero[r][2]}, {t.Hero[r][0], t.Hero[r][1], t.Hero[r][2]});
    }
    rp.v("tm +0x7a8 vel", s, a.tm.Vel, t.Vel);
    rp.u("tm +0x7c0", s, a.tm.F7c0, t.F7c0);
    rp.u("tm +0x7c4", s, a.tm.F7c4, t.F7c4);
    rp.u("tm +0x7d0", s, a.tm.F7d0, t.F7d0);
    rp.u("tm +0x7ff", s, a.tm.F7ff, t.F7ff);
    rp.u("tm +0x800", s, a.tm.F800, t.F800);
    rp.u("tm +0x801", s, a.tm.F801, t.F801);
    rp.u("frames since tm +0xa28", s, a.frame - a.tm.LastFrame, frame - t.LastFrame);
    rp.f("tracker +0x328", s, a.trackerSpeed, ts::at<float>(c.pre_dump("trk"), 0));
    rp.u("input +0xba86", s, a.input[6], inp[6]);
    for (uint32_t slot : {4u, 0xeu}) {
      const uint32_t o = 8 + slot * 0x34;
      const std::string n = "input slot " + std::to_string(slot);
      rp.u(n + " code", s, ts::at<uint32_t>(a.input, o + 0x1c), ts::at<uint32_t>(inp, o + 0x1c));
      rp.u(n + " flags", s, a.input[o + 0x30], inp[o + 0x30]);
    }
  }
  std::printf("TM_TransitionPointLaunch 0x111cb10: %zu host frames, %zu recorded\n", host.size(), msm2.size());
  rp.print();
  for (const Run& r : only) std::printf("  called by %s only: script frames %u-%u, flags 0x%x\n", r.side, r.from, r.to, r.flags);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: answer_diff <recording dir> <answers file>\n");
    return 2;
  }
  const std::string dir = argv[1];
  const uint64_t s0 = scriptStart(dir);
  const std::vector<an::Record> log = an::read(argv[2]);
  const ts::Recording rec = ts::Recording::load(
      dir, {"trk_update", "fn_132b040", "anim_ia_chase", "anim_ia_indoor", "anim_ia_axis", "tm_pointlaunch"});
  std::printf("answer_diff %s (script frame 0 = recording frame %llu), %zu answers\n", dir.c_str(),
              (unsigned long long)s0, log.size());
  tracker(rec, s0, log);
  initAnim(rec, s0, log);
  launchStart(rec, s0, log);
  return 0;
}
