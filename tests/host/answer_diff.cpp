// answer_diff [--tuning-source FILE] <recording dir> <answers file>: the answers tse_game --answers logged
// (msm2host/answers.h) against the
// inputs of the same calls in an MSM2 recording of the same pad script (script frame = recording frame -
// session.json script_start_frame, as gta/harness/sbs_host.py). Tracker update 0xf2f120: the host's answer of
// script frame s + 1 against the recorded trk_update call of frame s (the host runs the mover job and the tracker
// update at the start of the next step, MSM2 late in the same frame). With --tuning-source (the host tuning's
// <tst>.source, gta/plugin/tools/tuning_source.py) the config, setup and tracker blocks compare their 8-byte words
// through answer_words.h, which proves a differing pointer word the same object (image RVA or same-label dump
// offset); without it raw. InitAnim 0x132b040: the n-th host call against the n-th recorded call from script
// frame 0 (the swing may start a frame apart); chase, indoor and axis only where MSM2 asked. TM_TransitionPointLaunch
// 0x111cb10: the recorded tm_pointlaunch call of the same script frame, from the host's first answer frame. WebZip OnEnter 0x1390520: the n-th host
// zip against the n-th recorded zip_p_enter call, and its swing jump request (TM_TransitionSwingJump from the zip).
// HeroStateJumpLocal OnEnter 0x12e82d0: each recorded request against the host's nearest one within 3 script frames.
// Jump rate vf30 0x12dd030 and exit vf27 0x12e9f30 (answers::JumpProbe): the recorded PRE of the same script frame.
// Every answer kind the log holds is either compared or named as not compared; an unknown kind fails.
// tse_game's world is
// GTA's, turned onto the MSM2 hero path, so vectors compare as (horizontal length, y). Prints per answer the first
// script frame it differs on, both values and how many compared frames differ; the first line names the first
// wiring difference.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "../state/tree.h"
#include "../tracker/update_in.h"
#include "answer_words.h"
#include "answers.h"
#include "msm2/launch_gather.h"
#include "msm2/launch_select.h"
#include "msm2/zip.h"

namespace an = msm2host::answers;

namespace {

uint64_t numericFailures = 0;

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
    ++numericFailures;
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
  // Byte blocks by 8-byte words, pointer words through the two processes (answer_words.h).
  void pointerWords(const std::string& name, uint32_t frame, const uint8_t* h, const uint8_t* m, uint32_t size,
                    answer_words::Matcher& mt) {
    const answer_words::Block b = mt.block({h, size}, {m, size});
    Words& w = blocks[name];
    if (w.frames++ == 0) {
      w.frame = frame, w.first = b;
      for (uint32_t off = 0; off < size; off += 4) w.raw += std::memcmp(h + off, m + off, 4) != 0;
    }
    if (b.differs.empty()) return cmp(name, frame, true, "", "");
    const uint32_t off = b.differs[0];
    char s[64], t[64];
    std::snprintf(s, sizeof s, "+0x%x %016llx", off, (unsigned long long)answer_words::qword({h, size}, off));
    std::snprintf(t, sizeof t, "+0x%x %016llx", off, (unsigned long long)answer_words::qword({m, size}, off));
    cmp(name, frame, false, s, t);
  }
  struct Words {
    uint32_t frames = 0, frame = 0, raw = 0;
    answer_words::Block first;
  };
  std::map<std::string, Words> blocks;
  // Per pointer-compared block, its first compared frame: the raw differing 4-byte words and what the words became.
  void printWords() const {
    for (const auto& [name, w] : blocks) {
      std::set<std::string> labels(w.first.names.begin(), w.first.names.end());
      std::string named, differs;
      for (const std::string& l : labels) named += (named.empty() ? "" : ",") + l;
      for (size_t i = 0; i < w.first.differs.size() && i < 12; i++) {
        char b[16];
        std::snprintf(b, sizeof b, "%s+0x%x", i ? "," : "", w.first.differs[i]);
        differs += b;
      }
      if (w.first.differs.size() > 12) differs += ",...";
      std::printf("  %-28s words at script frame %u: %u raw 4-byte differences; 8-byte words: %u same image RVA, %u same "
                  "dump offset (%s), %zu differ%s%s\n",
                  name.c_str(), w.frame, w.raw, w.first.image, w.first.named, named.c_str(), w.first.differs.size(),
                  differs.empty() ? "" : " at ", differs.c_str());
    }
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

// The host tuning's MSM2 process (gta/plugin/tools/tuning_source.py): image base, the first trk_update call's dumps,
// and the config and setups tracker_rec::updateIn selects from them.
struct TuningSource {
  std::string path;
  std::deque<std::vector<uint8_t>> bytes;
  answer_words::Space space;
  std::span<const uint8_t> config, low, high, fixed;
};

TuningSource loadTuningSource(const std::string& path) {
  std::ifstream f(path);
  std::string line;
  if (!std::getline(f, line) || line != "TSTSRC01") tracker_rec::fail(("not a tuning source: " + path).c_str(), 0);
  TuningSource t;
  t.path = path;
  while (std::getline(f, line)) {
    std::istringstream s(line);
    std::string key, a, b, c;
    s >> key >> a >> b >> c;
    if (key == "recording") continue;
    if (key == "image_base") {
      t.space.imageBase = std::stoull(a, nullptr, 16);
    } else if (key == "dump") {
      std::vector<uint8_t>& v = t.bytes.emplace_back(c.size() / 2);
      for (size_t i = 0; i < v.size(); i++) v[i] = uint8_t(std::stoul(c.substr(2 * i, 2), nullptr, 16));
      t.space.dumps[a] = {std::stoull(b, nullptr, 16), v};
    } else {
      tracker_rec::fail(("tuning source line: " + line.substr(0, 40)).c_str(), 0);
    }
  }
  auto dump = [&](const std::string& label) {
    auto it = t.space.dumps.find(label);
    if (it == t.space.dumps.end()) tracker_rec::fail(("tuning source has no dump " + label).c_str(), 0);
    return it->second.bytes;
  };
  t.config = dump(dump("swflag")[0] ? "swcfg1" : "swcfg0");
  const auto psp = dump("psp");
  const uint64_t f28 = ts::at<uint64_t>(psp, 0x60), f48 = ts::at<uint64_t>(psp, 0x80);
  auto pick = [&](const char* name) { return dump(f48 ? "psf48" : dump("psflag")[0] && f28 ? "psf28" : name); };
  t.low = pick("psee8"), t.high = pick("psec8"), t.fixed = pick("psf08");
  return t;
}

// The call's readable PRE memory dumps by label, in the recording's process.
answer_words::Space callSpace(const ts::Recording& rec, const ts::Call& c) {
  answer_words::Space s{rec.image_base, {}};
  for (const ts::Dump& d : c.pre->dumps) {
    if (!d.ok || d.kind != 0) continue;
    for (const ts::DumpDef& def : c.hook->dumps)
      if (def.id == d.id && def.phase == 0) s.dumps[def.label] = {d.addr, d.data};
  }
  return s;
}

void tracker(const ts::Recording& rec, uint64_t s0, const std::vector<an::Record>& log, const TuningSource* src) {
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
    if (src) {
      // The host blocks are the tuning source's bytes, so that process's addresses are the host side's.
      auto same = [&](const uint8_t* h, std::span<const uint8_t> v, uint32_t size, const char* what) {
        if (v.size() < size || std::memcmp(h, v.data(), size))
          tracker_rec::fail((std::string("host ") + what + " is not the tuning source's: " + src->path).c_str(), s);
      };
      same(h.config, src->config, an::kSwingConfigSize, "config");
      same(h.low, src->low, an::kSetupSize, "setup.low");
      same(h.high, src->high, an::kSetupSize, "setup.high");
      same(h.fixed, src->fixed, an::kSetupSize, "setup.fixed");
      const answer_words::Space ms = callSpace(rec, c);
      answer_words::Matcher mt(src->space, ms);
      rp.pointerWords("config", s, h.config, m.config, an::kSwingConfigSize, mt);
      rp.pointerWords("setup.low", s, h.low, m.low, an::kSetupSize, mt);
      rp.pointerWords("setup.high", s, h.high, m.high, an::kSetupSize, mt);
      rp.pointerWords("setup.fixed", s, h.fixed, m.fixed, an::kSetupSize, mt);
      rp.pointerWords("tracker (state)", s, h.trk, m.trk, msm2::tracker::kTrackerSize, mt);
    } else {
      rp.words("config", s, h.config, m.config, an::kSwingConfigSize);
      rp.words("setup.low", s, h.low, m.low, an::kSetupSize);
      rp.words("setup.high", s, h.high, m.high, an::kSetupSize);
      rp.words("setup.fixed", s, h.fixed, m.fixed, an::kSetupSize);
      rp.words("tracker (state)", s, h.trk, m.trk, msm2::tracker::kTrackerSize);
    }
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
  if (src) {
    std::printf("  host pointer words: the tuning source %s (image base 0x%llx)\n", src->path.c_str(),
                (unsigned long long)src->space.imageBase);
    rp.printWords();
  }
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

// The swing point hunter (attach.spec sph_input, post dump of UpdateInputState 0xf41830 at +0xf960): the host's
// hunter after its frame of script frame s + 1 (it runs after the mover, as the tracker update) against the first
// recorded call of frame s. Horizontal directions compare as the signed yaw from the hero's forward in degrees (0.5
// apart counts as different), points as offsets from the hero position, floor heights from the hero's.
void hunterInput(const ts::Recording& rec, uint64_t s0, const std::vector<an::Record>& log) {
  std::map<uint32_t, const uint8_t*> host;
  for (auto& r : log)
    if (r.kind == an::Kind::HunterInput) {
      if (r.data.size() != an::kHunterInputSize) tracker_rec::fail("hunter answer size", r.frame);
      host.emplace(r.frame, r.data.data());
    }
  std::map<uint32_t, ts::Call> msm2;
  uint32_t extra = 0;
  for (auto& c : rec.calls("sph_input"))
    if (c.frame >= s0) extra += !msm2.emplace(uint32_t(c.frame - s0), c).second;
  auto vec = [](const uint8_t* p, uint32_t off) {
    msm2::Vec3 v;
    std::memcpy(&v, p + off - an::kHunterInputOffset, 12);
    return v;
  };
  auto flt = [](const uint8_t* p, uint32_t off) {
    float v;
    std::memcpy(&v, p + off - an::kHunterInputOffset, 4);
    return v;
  };
  auto byte = [](const uint8_t* p, uint32_t off) { return uint32_t(p[off - an::kHunterInputOffset]); };
  constexpr uint32_t kHero = 0xfa88, kCam = 0xfac8, kSel = 0xfbcc;
  auto yaw = [&](const uint8_t* p, uint32_t off) {
    const msm2::Vec3 f = vec(p, kHero + 32), d = vec(p, off);
    return float(std::atan2(f.z * d.x - f.x * d.z, f.x * d.x + f.z * d.z) * 180.0 / M_PI);
  };
  auto rel = [&](const uint8_t* p, uint32_t off) {
    const msm2::Vec3 a = vec(p, off), h = vec(p, kHero + 48);
    return msm2::Vec3{a.x - h.x, a.y - h.y, a.z - h.z};
  };
  Report rp;
  uint32_t lo = UINT32_MAX, hi = 0;
  for (auto& [s, c] : msm2) {
    auto it = host.find(s + 1);
    if (it == host.end()) continue;
    lo = std::min(lo, s), hi = std::max(hi, s);
    const uint8_t* h = it->second;
    const auto st = c.post_dump("st");
    const uint8_t* m = st.data();
    auto deg = [&](const std::string& name, uint32_t off) {
      const float a = yaw(h, off), b = yaw(m, off);
      rp.cmp(name, s, std::fabs(std::remainder(a - b, 360.0f)) <= 0.5f, std::to_string(a), std::to_string(b));
    };
    rp.f("hero forward.y", s, vec(h, kHero + 32).y, vec(m, kHero + 32).y);
    rp.v("camera - hero", s, rel(h, kCam + 48), rel(m, kCam + 48));
    rp.f("camera forward.y", s, vec(h, kCam + 32).y, vec(m, kCam + 32).y);
    deg("camera forward yaw", 0xfb08);
    deg("stick yaw", 0xfb14);
    rp.f("stick magnitude", s, flt(h, 0xfb68), flt(m, 0xfb68));
    deg("ideal yaw", 0xfb20);
    rp.v("velocity", s, vec(h, 0xfb5c), vec(m, 0xfb5c));
    deg("velocity yaw", 0xfb44);
    rp.f("W", s, flt(h, 0xfb70), flt(m, 0xfb70));
    rp.f("floor - hero.y", s, flt(h, 0xfb74) - vec(h, kHero + 48).y, flt(m, 0xfb74) - vec(m, kHero + 48).y);
    rp.f("height above floor", s, flt(h, 0xfb78), flt(m, 0xfb78));
    rp.f("min dy", s, flt(h, 0xfb80), flt(m, 0xfb80));
    rp.f("camera turn blend", s, flt(h, 0xfb84), flt(m, 0xfb84));
    const char* flags[] = {"noNearVolume", "syncHunt", "flagC6", "stickReversed", "dive", "fastFall", "disabled"};
    for (uint32_t i = 0; i < 7; i++) rp.u(flags[i], s, byte(h, 0xfbc4 + i), byte(m, 0xfbc4 + i));
    rp.u("selected valid", s, byte(h, kSel + 0x60), byte(m, kSel + 0x60));
    if (byte(h, kSel + 0x60) && byte(m, kSel + 0x60)) {
      rp.v("selected point - hero", s, rel(h, kSel + 0x28), rel(m, kSel + 0x28));
      rp.f("selected lift", s, flt(h, kSel + 0x58), flt(m, kSel + 0x58));
      rp.u("selected anchorMode", s, byte(h, kSel + 0x61), byte(m, kSel + 0x61));
    }
  }
  if (lo > hi) {
    std::printf("hunter 0xf41830: no script frame with both a host answer and a recorded call\n");
    return;
  }
  std::printf("hunter 0xf41830: script frames %u-%u (%zu host frames, %u extra recorded calls skipped)\n", lo, hi,
              host.size(), extra);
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
  // Before the host's first answer GTA owns the hero (the hand-over), so no host call can exist there.
  const uint32_t first = std::min_element(log.begin(), log.end(), [](auto& a, auto& b) { return a.frame < b.frame; })->frame;
  Report rp;
  struct Run {
    uint32_t from, to;
    const char* side;
    uint32_t flags;
  };
  std::vector<Run> only;
  for (uint32_t s = first; s < end; s++) {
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
  std::printf("TM_TransitionPointLaunch 0x111cb10: %zu host frames, %zu recorded (%zu before the host's first answer "
              "frame %u: GTA's rows, not compared)\n", host.size(), msm2.size(),
              size_t(std::count_if(msm2.begin(), msm2.end(), [&](auto& m) { return m.first < first; })), first);
  rp.print();
  for (const Run& r : only) std::printf("  called by %s only: script frames %u-%u, flags 0x%x\n", r.side, r.from, r.to, r.flags);
}

// HeroPerchTargeting gather 0x10bfbd0: the host's answer of script frame s against the recorded gt_gather call of
// frame s. View directions compare as vectors, the eye and the target relative to the view's angle origin; the
// targeting's limits, lock and target fields as values.
void perchGather(const ts::Recording& rec, uint64_t s0, const std::vector<an::Record>& log) {
  namespace L = msm2::launch;
  std::map<uint32_t, const an::PerchGather*> host;
  for (auto& r : log)
    if (r.kind == an::Kind::PerchGather) {
      if (r.data.size() != sizeof(an::PerchGather)) tracker_rec::fail("perch gather answer size", r.frame);
      host.emplace(r.frame, reinterpret_cast<const an::PerchGather*>(r.data.data()));
    }
  std::map<uint32_t, ts::Call> msm2;
  for (auto& c : rec.calls("gt_gather"))
    if (c.frame >= s0) msm2.emplace(uint32_t(c.frame - s0), c);
  auto sub = [](const msm2::Vec3& a, const msm2::Vec3& b) { return msm2::Vec3{a.x - b.x, a.y - b.y, a.z - b.z}; };
  Report rp;
  uint32_t lo = UINT32_MAX, hi = 0;
  for (auto& [s, c] : msm2) {
    auto it = host.find(s);
    if (it == host.end()) continue;
    lo = std::min(lo, s), hi = std::max(hi, s);
    const an::PerchGather& a = *it->second;
    L::TargetingView hv, mv;
    std::memcpy(&hv, a.view, sizeof hv);
    std::memcpy(&mv, c.pre_dump("cfg").data(), sizeof mv);
    static L::PerchTargeting ht, mt;
    std::memcpy(reinterpret_cast<uint8_t*>(&ht) + 0xf28, a.tail, sizeof a.tail);
    std::memcpy(reinterpret_cast<uint8_t*>(&mt) + 0xf28, c.pre_dump("ttail").data(), sizeof a.tail);
    L::PerchRecord mr;
    std::memcpy(&mr, c.post_dump("tgt").data(), sizeof mr);
    const L::PerchRecord& hr = a.target;
    rp.v("view aim", s, hv.AimDir, mv.AimDir);
    rp.v("view forward", s, hv.Forward, mv.Forward);
    rp.v("view facing", s, hv.Facing, mv.Facing);
    rp.v("view normal", s, hv.Normal, mv.Normal);
    rp.v("view eye - origin", s, sub(hv.Eye, hv.Origin), sub(mv.Eye, mv.Origin));
    rp.f("view min height", s, hv.MinHeight, mv.MinHeight);
    rp.f("view override angle", s, hv.OverrideAngle, mv.OverrideAngle);
    const std::pair<uint32_t, const char*> kViewBytes[] = {
        {0x1e1, "view +0x1e1"}, {0x1e3, "view +0x1e3"}, {0x1e4, "view +0x1e4"}, {0x1e6, "view ground +0x1e6"},
        {0x1e7, "view ground +0x1e7"}, {0x1e8, "view ground +0x1e8"}, {0x1eb, "view lock hold"},
        {0x1ee, "view traversing"}, {0x1ef, "view no priority bonus"}, {0x1f4, "view +0x1f4"},
        {0x1fc, "view no gather"}, {0x1fd, "view no gather A"}, {0x1fe, "view no gather B"}};
    for (auto [off, name] : kViewBytes) rp.u(name, s, a.view[off], c.pre_dump("cfg")[off]);
    rp.f("range outer", s, ht.RangeOuter, mt.RangeOuter);
    rp.f("horz outer", s, ht.HorzOuter, mt.HorzOuter);
    rp.f("up outer", s, ht.UpOuter, mt.UpOuter);
    rp.f("down outer", s, ht.DownOuter, mt.DownOuter);
    rp.f("cull range", s, ht.CullRange, mt.CullRange);
    rp.f("min aim angle", s, ht.MinAimAngle, mt.MinAimAngle);
    rp.f("lock delay", s, ht.LockDelay, mt.LockDelay);
    rp.u("lock", s, ht.Lock, mt.Lock);
    rp.u("lock ready", s, ht.LockReady, mt.LockReady);
    rp.u("only flag 22", s, ht.OnlyFlag22, mt.OnlyFlag22);
    rp.u("alt builder", s, ht.AltBuilder, mt.AltBuilder);
    rp.u("target selected", s, hr.Selected, mr.Selected);
    if (hr.Selected && mr.Selected) {
      rp.u("target type", s, hr.Type, mr.Type);
      rp.u("target kind", s, hr.Kind, mr.Kind);
      rp.v("target - origin", s, sub(hr.Target, hv.Origin), sub(mr.Target, mv.Origin));
      rp.v("target normal", s, hr.Normal, mr.Normal);
      rp.f("target dist", s, hr.Dist, mr.Dist);
      rp.f("target score", s, hr.Score, mr.Score);
    }
  }
  if (lo > hi) {
    std::printf("perch gather 0x10bfbd0: no script frame with both a host answer and a recorded call\n");
    return;
  }
  std::printf("perch gather 0x10bfbd0: script frames %u-%u (%zu host frames, %zu recorded)\n", lo, hi, host.size(),
              msm2.size());
  rp.print();
}

// HeroStateWebZip processor OnEnter 0x1390520: the n-th host zip against the n-th recorded zip_p_enter call from
// script frame 0. The target point compares relative to the hero; the handles by whether they are set.
void zipEnter(const ts::Recording& rec, uint64_t s0, const std::vector<an::Record>& log) {
  std::vector<std::pair<uint32_t, const an::ZipEnter*>> host;
  for (auto& r : log)
    if (r.kind == an::Kind::ZipEnter) {
      if (r.data.size() != sizeof(an::ZipEnter)) tracker_rec::fail("zip enter answer size", r.frame);
      host.push_back({r.frame, reinterpret_cast<const an::ZipEnter*>(r.data.data())});
    }
  std::vector<ts::Call> calls;
  for (auto& c : rec.calls("zip_p_enter"))
    if (c.frame >= s0) calls.push_back(c);
  std::printf("WebZip OnEnter 0x1390520: %zu host enters, %zu recorded from script frame 0\n", host.size(),
              calls.size());
  auto u32 = [](const uint8_t* p, uint32_t off) {
    uint32_t v;
    std::memcpy(&v, p + off, 4);
    return v;
  };
  auto u64 = [](const uint8_t* p, uint32_t off) {
    uint64_t v;
    std::memcpy(&v, p + off, 8);
    return v;
  };
  auto vec = [](const uint8_t* p, uint32_t off) {
    msm2::Vec3 v;
    std::memcpy(&v, p + off, 12);
    return v;
  };
  auto row = [](const msm2::Mat4& m, int r) { return msm2::Vec3{m.r[r].x, m.r[r].y, m.r[r].z}; };
  // The attach point at td off + 8 in the hero's frame (x side, y up, z forward), zero when the flag is clear.
  auto point = [&](const uint8_t* td, uint32_t off, uint32_t flag, const msm2::Mat4& hero) {
    if (!(u32(td, 0x83) & flag)) return msm2::Vec3{};
    const msm2::Vec3 d = vec(td, off + 8) - row(hero, 3);
    auto dot = [&](int r) { return d.x * hero.r[r].x + d.y * hero.r[r].y + d.z * hero.r[r].z; };
    return msm2::Vec3{dot(0), dot(1), dot(2)};
  };
  Report rp;
  for (size_t i = 0; i < std::min(host.size(), calls.size()); i++) {
    const auto& [hf, h] = host[i];
    const ts::Call& c = calls[i];
    const uint32_t s = uint32_t(c.frame - s0);
    std::printf("  zip %zu: host script frame %u, msm2 %u\n", i, hf, s);
    const uint8_t* m = c.pre_dump("td").data();
    msm2::Mat4 mx;
    std::memcpy(&mx, c.pre_dump("xform").data(), sizeof mx);
    msm2::zip::WebZipProc post;
    std::memcpy(&post, c.post_dump("proc").data(), sizeof post);
    rp.u("td +0x00 type", s, u32(h->td, 0), u32(m, 0));
    rp.u("td +0x23 zip point set", s, u64(h->td, 0x23) != 0, u64(m, 0x23) != 0);
    rp.u("td +0x33 left attached", s, u64(h->td, 0x33) != 0, u64(m, 0x33) != 0);
    rp.u("td +0x47 right attached", s, u64(h->td, 0x47) != 0, u64(m, 0x47) != 0);
    for (const auto& [name, off, flag] : {std::tuple{"td +0x3b left point", 0x33u, 0x1000u},
                                          std::tuple{"td +0x4f right point", 0x47u, 0x2000u}}) {
      const msm2::Vec3 ph = point(h->td, off, flag, h->hero), pm = point(m, off, flag, mx);
      rp.f(std::string(name) + " side", s, ph.x, pm.x);
      rp.f(std::string(name) + " up", s, ph.y, pm.y);
      rp.f(std::string(name) + " forward", s, ph.z, pm.z);
    }
    rp.v("td +0x5b target - hero", s, vec(h->td, 0x5b) - row(h->hero, 3), vec(m, 0x5b) - row(mx, 3));
    rp.v("td +0x67 normal", s, vec(h->td, 0x67), vec(m, 0x67));
    rp.f("td +0x7f point parameter", s, msm2::FloatFromBits(u32(h->td, 0x7f)), msm2::FloatFromBits(u32(m, 0x7f)));
    rp.u("td +0x83 flags", s, u32(h->td, 0x83), u32(m, 0x83));
    rp.u("td +0x87 anim", s, u32(h->td, 0x87), u32(m, 0x87));
    rp.u("td +0x8b anim", s, u32(h->td, 0x8b), u32(m, 0x8b));
    rp.u("td +0x93 kind", s, u32(h->td, 0x93), u32(m, 0x93));
    rp.u("td +0x9b rezip count", s, u32(h->td, 0x9b), u32(m, 0x9b));
    rp.v("hero forward", s, row(h->hero, 2), row(mx, 2));
    rp.v("mover velocity", s, h->moverVel, post.vin);
  }
  rp.print();
}

// The web zip's swing jump request: the n-th host request against the n-th recorded TM_TransitionSwingJump call
// returning into the zip or sling CheckTransitions (0x1394750..0x1394ae3, 0x1395940..0x13959e8, 0x1380170..0x1380400).
void zipExit(const ts::Recording& rec, uint64_t s0, const std::vector<an::Record>& log) {
  std::vector<std::pair<uint32_t, const an::ZipExit*>> host;
  for (auto& r : log)
    if (r.kind == an::Kind::ZipExit) {
      if (r.data.size() != sizeof(an::ZipExit)) tracker_rec::fail("zip exit answer size", r.frame);
      host.push_back({r.frame, reinterpret_cast<const an::ZipExit*>(r.data.data())});
    }
  std::vector<ts::Call> calls;
  for (auto& c : rec.calls("TM_TransitionSwingJump")) {
    const uint64_t ret = ts::at<uint64_t>(c.pre_dump("stk"), 0) - rec.image_base;
    if (c.frame >= s0 && ((ret >= 0x1394750 && ret < 0x1394ae3) || (ret >= 0x1395940 && ret < 0x13959e8) ||
                          (ret >= 0x1380170 && ret < 0x1380400)))
      calls.push_back(c);
  }
  std::printf("WebZip swing jump request 0x111a4b0: %zu host requests, %zu recorded from script frame 0\n",
              host.size(), calls.size());
  Report rp;
  for (size_t i = 0; i < std::min(host.size(), calls.size()); i++) {
    const auto& [hf, h] = host[i];
    const ts::Call& c = calls[i];
    const uint32_t s = uint32_t(c.frame - s0);
    std::printf("  request %zu: host script frame %u, msm2 %u\n", i, hf, s);
    msm2::Vec3 vel;
    std::memcpy(&vel, c.pre_dump("vel").data(), sizeof vel);
    msm2::state::SwingJumpData m;
    std::memcpy(&m, c.pre_dump("data").data(), sizeof m);
    rp.v("vel", s, h->vel, vel);
    rp.u("anim", s, h->data.anim, m.anim);
    rp.f("gravity", s, h->data.gravity, m.gravity);
    rp.f("jump gravity", s, h->data.jumpGravity, m.jumpGravity);
    rp.f("+0x20", s, h->data.f20, m.f20);
    rp.f("blend", s, h->data.blend, m.blend);
    rp.f("+0x30", s, h->data.f30, m.f30);
    rp.u("flags", s, h->flags, ts::at<uint32_t>(c.pre_dump("stk"), 0x28));
    rp.words("data (+0x00..+0x3c)", s, reinterpret_cast<const uint8_t*>(&h->data),
             reinterpret_cast<const uint8_t*>(&m), 0x3c);
  }
  rp.print();
}

// HeroStateJumpLocal OnEnter 0x12e82d0: each recorded request from script frame 0 against the first unused host
// request within 3 script frames (other Locals' OnEnters call it, so counts may differ). The direction compares as the
// signed yaw from the hero's forward in degrees, f40 / f4c as vectors, minStartY relative to the hero's height.
void jumpEnter(const ts::Recording& rec, uint64_t s0, const std::vector<an::Record>& log) {
  std::vector<std::pair<uint32_t, const an::JumpEnter*>> host;
  for (auto& r : log)
    if (r.kind == an::Kind::JumpEnter) {
      if (r.data.size() != sizeof(an::JumpEnter)) tracker_rec::fail("jump enter answer size", r.frame);
      host.push_back({r.frame, reinterpret_cast<const an::JumpEnter*>(r.data.data())});
    }
  std::vector<ts::Call> calls;
  for (auto& c : rec.calls("HeroStateJumpLocal_OnEnter"))
    if (c.frame >= s0) calls.push_back(c);
  std::printf("HeroStateJumpLocal OnEnter 0x12e82d0: %zu host requests, %zu recorded from script frame 0\n",
              host.size(), calls.size());
  auto u8 = [](const uint8_t* p, uint32_t off) { return uint32_t(p[off]); };
  auto u16 = [](const uint8_t* p, uint32_t off) {
    uint16_t v;
    std::memcpy(&v, p + off, 2);
    return uint32_t(v);
  };
  auto u32 = [](const uint8_t* p, uint32_t off) {
    uint32_t v;
    std::memcpy(&v, p + off, 4);
    return v;
  };
  auto f32 = [](const uint8_t* p, uint32_t off) {
    float v;
    std::memcpy(&v, p + off, 4);
    return v;
  };
  auto vec = [](const uint8_t* p, uint32_t off) {
    msm2::Vec3 v;
    std::memcpy(&v, p + off, 12);
    return v;
  };
  auto yaw = [](const msm2::Vec3& d, const msm2::Mat4& m) {
    const float fx = m.r[2].x, fz = m.r[2].z;
    return std::atan2(fz * d.x - fx * d.z, fx * d.x + fz * d.z) * 57.29578f;
  };
  std::vector<bool> used(host.size());
  Report rp;
  uint32_t unmatched = 0;
  for (const ts::Call& c : calls) {
    const uint32_t s = uint32_t(c.frame - s0);
    const uint8_t* m = c.pre_dump("data").data();
    size_t k = host.size();
    for (size_t i = 0; i < host.size() && k == host.size(); i++)
      if (!used[i] && std::abs(int(host[i].first) - int(s)) <= 3) k = i;
    if (k == host.size()) {
      std::printf("  msm2 request at script frame %u (type 0x%x): no host request within 3 frames\n", s, u8(m, 0x91));
      unmatched++;
      continue;
    }
    used[k] = true;
    const uint8_t* h = host[k].second->data;
    const msm2::Mat4& hx = host[k].second->hero;
    msm2::Mat4 mx;
    std::memcpy(&mx, c.pre_dump("xform").data(), sizeof mx);
    std::printf("  request: host script frame %u, msm2 %u, type 0x%x / 0x%x\n", host[k].first, s, u8(h, 0x91), u8(m, 0x91));
    rp.u("+0x00 type id", s, u32(h, 0), u32(m, 0));
    rp.u("+0x91 jump type", s, u8(h, 0x91), u8(m, 0x91));
    rp.u("+0x94 flags", s, u16(h, 0x94), u16(m, 0x94));
    rp.u("+0x2c anim", s, u32(h, 0x2c), u32(m, 0x2c));
    rp.u("+0x30", s, u32(h, 0x30), u32(m, 0x30));
    rp.f("+0x34 dir yaw from forward", s, yaw(vec(h, 0x34), hx), yaw(vec(m, 0x34), mx));
    rp.v("+0x40", s, vec(h, 0x40), vec(m, 0x40));
    rp.v("+0x4c", s, vec(h, 0x4c), vec(m, 0x4c));
    rp.f("+0x70 minStartY - hero y", s, f32(h, 0x70) - hx.r[3].y, f32(m, 0x70) - mx.r[3].y);
    static const struct { uint32_t off; const char* name; } kFloats[] = {
        {0x58, "+0x58 vy"}, {0x5c, "+0x5c hspeed"}, {0x60, "+0x60 gravity"}, {0x64, "+0x64 jumpGravity"},
        {0x68, "+0x68"}, {0x6c, "+0x6c"}, {0x74, "+0x74"}, {0x78, "+0x78"}, {0x7c, "+0x7c"}, {0x80, "+0x80"},
        {0x84, "+0x84"}, {0x88, "+0x88"}, {0x8c, "+0x8c"}};
    for (auto [off, name] : kFloats) rp.f(name, s, f32(h, off), f32(m, off));
    static const struct { uint32_t off; const char* name; } kBytes[] = {
        {0x90, "+0x90"}, {0x92, "+0x92"}, {0x96, "+0x96"}, {0x97, "+0x97 tracker"}, {0x98, "+0x98 tracker"},
        {0x99, "+0x99"}, {0x9a, "+0x9a"}, {0xa8, "+0xa8"}, {0xa9, "+0xa9"}, {0xaa, "+0xaa"}, {0xab, "+0xab"},
        {0xac, "+0xac"}};
    for (auto [off, name] : kBytes) rp.u(name, s, u8(h, off), u8(m, off));
    rp.words("+0x9c fall request", s, h + 0x9c, m + 0x9c, 12);
  }
  for (size_t i = 0; i < host.size(); i++)
    if (!used[i]) std::printf("  host request at script frame %u (type 0x%x): no msm2 request within 3 frames\n", host[i].first, u8(host[i].second->data, 0x91));
  std::printf("  %u msm2 requests without a host request\n", unmatched);
  rp.print();
}

// Jump rate HeroStateJump vf30 0x12dd030 (kind JumpRate, hook HeroStateJump_vf30_inputs: proc, graph, clock) and Jump
// exit JumpLocal vf27 0x12e9f30 (kind JumpExit, hook JumpLocal_vf27_inputs at 0x12e9fa4: proc rax, drv rbx, graph rdi,
// mover rbp, clock): the first host probe of each script frame against the first recorded call of that frame, over
// the script frames the host logged. vf27's hook sits after its gate (driver +0x354 not 0xb, 0xc or 0x38 and
// State_TimeInState 0x3673d70 >= 0.05), the host probe before it, so a host exit probe counts as a call only past the
// same gate on its own driver and clock. Compared: the fields vf30 / vf27 read (msm2/state_jump_exit.h) at their
// native offsets in the host's processor and driver copies, mover +0x6dc and Hero50 +0xa0 / +0xa8. The layer-0
// instance (Handle_Get [cache+0x50]+0x70) is not in these PRE dumps; the clip clock fields are not compared.
void jumpProbes(const ts::Recording& rec, uint64_t s0, const std::vector<an::Record>& log, an::Kind kind,
                const char* hook) {
  const bool exit = kind == an::Kind::JumpExit;
  std::map<uint32_t, const an::JumpProbe*> host;
  uint32_t lo = UINT32_MAX, hi = 0, gated = 0;
  for (auto& r : log) {
    if (r.kind != kind) continue;
    if (r.data.size() != sizeof(an::JumpProbe)) tracker_rec::fail("jump probe answer size", r.frame);
    const auto* p = reinterpret_cast<const an::JumpProbe*>(r.data.data());
    lo = std::min(lo, r.frame), hi = std::max(hi, r.frame);
    const uint32_t type = ts::at<uint32_t>(std::span<const uint8_t>(p->driver, sizeof p->driver), 0x354);
    if (exit && (type - 0xb <= 1 || type == 0x38 || !(float(p->now - p->enteredTime) >= 0.05f))) {
      gated++;
      continue;
    }
    host.emplace(r.frame, p);
  }
  std::map<uint32_t, ts::Call> msm2;
  for (auto& c : rec.calls(hook))
    if (c.frame >= s0) msm2.emplace(uint32_t(c.frame - s0), c);
  std::printf("%s 0x%llx: %zu host frames past the hook's point (%u gated off), %zu recorded, script frames %u-%u\n",
              hook, (unsigned long long)rec.hook_by_name(hook)->rva, host.size(), gated, msm2.size(), lo, hi);
  if (lo > hi) return;
  Report rp;
  struct Run {
    uint32_t from, to;
    const char* side;
  };
  std::vector<Run> only;
  using B = std::span<const uint8_t>;
  auto f32 = [](B b, uint32_t off) { return ts::at<float>(b, off); };
  auto u32 = [](B b, uint32_t off) { return ts::at<uint32_t>(b, off); };
  for (uint32_t s = lo; s <= hi; s++) {
    auto h = host.find(s);
    auto m = msm2.find(s);
    rp.u("called", s, h != host.end(), m != msm2.end());
    if ((h == host.end()) != (m == msm2.end())) {
      const char* side = h != host.end() ? "host" : "msm2";
      if (!only.empty() && only.back().to + 1 == s && only.back().side == side) only.back().to = s;
      else only.push_back({s, s, side});
    }
    if (h == host.end() || m == msm2.end()) continue;
    const an::JumpProbe& a = *h->second;
    const ts::Call& c = m->second;
    const B hp(a.processor, sizeof a.processor), mp = c.pre_dump("proc");
    rp.u("proc +0x474 flags", s, hp[0x474], mp[0x474]);
    if (!exit) {
      rp.u("proc +0x43c type", s, u32(hp, 0x43c), u32(mp, 0x43c));
      static const struct { uint32_t off; const char* name; } kProc[] = {
          {0x3b8, "proc +0x3b8"}, {0x3bc, "proc +0x3bc"}, {0x3c0, "proc +0x3c0"}, {0x3c4, "proc +0x3c4"},
          {0x3c8, "proc +0x3c8"}, {0x3cc, "proc +0x3cc phase limit"}, {0x3d0, "proc +0x3d0"}, {0x3d4, "proc +0x3d4"},
          {0x3dc, "proc +0x3dc vy"}};
      for (auto [off, name] : kProc) rp.f(name, s, f32(hp, off), f32(mp, off));
      continue;
    }
    const B hd(a.driver, sizeof a.driver), md = c.pre_dump("drv");
    rp.u("drv +0x354 type", s, u32(hd, 0x354), u32(md, 0x354));
    rp.u("drv +0x374", s, hd[0x374], md[0x374]);
    static const struct { uint32_t off; const char* name; } kDrv[] = {
        {0x268, "drv +0x268"}, {0x270, "drv +0x270"}, {0x274, "drv +0x274"}, {0x278, "drv +0x278"},
        {0x284, "drv +0x284"}, {0x288, "drv +0x288"}, {0x294, "drv +0x294"}, {0x298, "drv +0x298"},
        {0x2a0, "drv +0x2a0"}};
    for (auto [off, name] : kDrv) rp.f(name, s, f32(hd, off), f32(md, off));
    rp.f("proc +0x3a4 time to land", s, f32(hp, 0x3a4), f32(mp, 0x3a4));
    rp.f("mover +0x6dc", s, a.moverLandProbe, f32(c.pre_dump("mover"), 0x6dc));
    if (!a.hero50Present) tracker_rec::fail("host exit probe without Hero50", s);
    const B g = c.pre_dump("graph");
    rp.u("Hero50 +0xa0", s, a.hero50A0 & 0xff, g[0xa0]);
    rp.u("Hero50 +0xa8", s, a.hero50A8 & 0xff, g[0xa8]);
  }
  rp.print();
  for (const Run& r : only) std::printf("  called by %s only: script frames %u-%u\n", r.side, r.from, r.to);
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> args(argv + 1, argv + argc);
  std::optional<TuningSource> src;
  if (args.size() == 4 && args[0] == "--tuning-source") {
    src = loadTuningSource(args[1]);
    args.erase(args.begin(), args.begin() + 2);
  }
  if (args.size() != 2) {
    std::fprintf(stderr, "usage: answer_diff [--tuning-source <tst>.source] <recording dir> <answers file>\n");
    return 2;
  }
  const std::string dir = args[0];
  const uint64_t s0 = scriptStart(dir);
  const std::vector<an::Record> log = an::read(args[1]);
  const ts::Recording rec = ts::Recording::load(
      dir, {"trk_update", "fn_132b040", "anim_ia_chase", "anim_ia_indoor", "anim_ia_axis", "tm_pointlaunch", "sph_input",
            "zip_p_enter", "TM_TransitionSwingJump", "HeroStateJumpLocal_OnEnter", "gt_gather",
            "HeroStateJump_vf30_inputs", "JumpLocal_vf27_inputs"});
  std::printf("answer_diff %s (script frame 0 = recording frame %llu), %zu answers\n", dir.c_str(),
              (unsigned long long)s0, log.size());
  std::map<an::Kind, uint32_t> kinds;
  for (const an::Record& r : log) {
    if (uint32_t(r.kind) < 1 || uint32_t(r.kind) > uint32_t(an::Kind::JumpExit))
      tracker_rec::fail("unknown answer kind", r.frame);
    kinds[r.kind]++;
  }
  uint32_t coverageFailures = 0;
  auto captured = [&](const char* hook) {
    if (rec.hook_by_name(hook)) return true;
    ++coverageFailures;
    std::printf("COVERAGE FAIL: recording has no hook %s; its boundary is unavailable\n", hook);
    return false;
  };
  //An absent hook is distinct from a captured hook with zero calls. Keep
  //available original boundaries readable without inventing missing answers.
  if (captured("trk_update")) tracker(rec, s0, log, src ? &*src : nullptr);
  const bool hasInit = captured("fn_132b040");
  for (const char* hook : {"anim_ia_chase", "anim_ia_indoor", "anim_ia_axis"}) captured(hook);
  if (hasInit) initAnim(rec, s0, log);
  if (captured("tm_pointlaunch")) launchStart(rec, s0, log);
  if (captured("gt_gather")) perchGather(rec, s0, log);
  if (captured("sph_input")) hunterInput(rec, s0, log);
  if (captured("zip_p_enter")) zipEnter(rec, s0, log);
  if (captured("TM_TransitionSwingJump")) zipExit(rec, s0, log);
  if (captured("HeroStateJumpLocal_OnEnter")) jumpEnter(rec, s0, log);
  for (auto [kind, hook] : {std::pair{an::Kind::JumpRate, "HeroStateJump_vf30_inputs"},
                            std::pair{an::Kind::JumpExit, "JumpLocal_vf27_inputs"}}) {
    if (captured(hook)) jumpProbes(rec, s0, log, kind, hook);
    else std::printf("  %u host records of answer kind %u not compared\n", kinds[kind], uint32_t(kind));
  }
  std::printf("CameraCollision 0x334a440 (answer kind 9): %u host records, not compared by answer_diff\n",
              kinds[an::Kind::CameraCollision]);
  std::printf("answer_diff: %u missing-hook coverage failures, %llu numerical differences\n", coverageFailures,
              static_cast<unsigned long long>(numericFailures));
  return coverageFailures || numericFailures ? 1 : 0;
}
