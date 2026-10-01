// MoVE network evaluator (port-gta/src/mv_network.cpp) on onfoothuman.mrf against GTA's own network: every
// parameter the player's motion task sends in a frame (mv_float / mv_flag / mv_trig / mv_pair = ForceStateChange,
// gta-re/hook/specs/mvparams.spec), and the network player's clip set variable bindings (dumped in mv_float),
// goes into one evaluator update with the frame's time step; the network outputs the motion task reads in the next
// frame (mv_getflag 0x16156b0, mv_getfloat 0x16157e0) must equal the evaluator's outputs.
// Data (gitignored): data/gta-re/mrf/onfoothuman.mvn (gta-re/mrf_export.py), data/gta-re/mrf/clipinfo_trevor.txt
// (mrftool clipinfo <gta> move_p_m_two move_m@generic weapons@pistol@ move_action@generic@core
// move_action@p_m_two@unarmed@core).
//   gta_mv_network <recordings dir> <testset>              compare
//   gta_mv_network <recordings dir> trace <session> [a b [float ids]]  per frame: inputs, active states, outputs
#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>

#include "gta/mv_network.h"
#include "gta_common.h"

namespace {

// Clip tags that become network outputs (tag message handler 0x1fc6e40): MoveEvent outputs its hash attribute;
// Foot with Heel=true outputs one of two ids by its Right attribute (table at .rdata 0x2722dd4).
constexpr uint32_t kMoveEvent = 0x7ea9dfc4;  // joaat("MoveEvent"): tag name and its hash attribute
constexpr uint32_t kFoot = 0xb82e430b, kHeel = 0x2bc03824, kRight = 0xb8ccc339;
constexpr uint32_t kLeftHeel = 0x1c2b5199, kRightHeel = 0xd97c4c50;
// Clip property that sets a tag synchronizer's zero weight (0x22d0510); the port assumes no clip has it.
constexpr uint32_t kSynchronizerProp = 0x210160ac;

constexpr uint32_t kTrevorDict = 0xcaa4074f, kGenericDict = 0x07e333c8;  // move_p_m_two, move_m@generic
constexpr uint32_t kActionDict = 0xd4b513fe;        // move_action@generic@core
constexpr uint32_t kTrevorActionDict = 0x134e66b7;  // move_action@p_m_two@unarmed@core
constexpr uint32_t kPistolDict = 0xfcc8a599;        // weapons@pistol@
// Clip sets: the set's dictionary, then its fallback sets' (fwClipSet +0x14 dictionary, +0x10 fallback set, read
// from the live clip set manager at .data 0x47a24d0).
const std::map<uint32_t, std::vector<uint32_t>> kClipSets = {
    {0xcaa4074f, {kTrevorDict, kGenericDict}},
    {0x070afdba, {kGenericDict}},
    {0xd4b513fe, {kActionDict, kGenericDict}},
    {0x134e66b7, {kTrevorActionDict, kActionDict, kGenericDict}},
    {kPistolDict, {kPistolDict}},
    {0xb89fc21d, {kPistolDict}},
};
// The weapon clip set variables are bound in the network player's table in some sessions only (mvparams.spec
// mv_float); the test set's only weapon is the pistol. fa599a03: GTA's targets in sync_strafe_armed are
// weapons@pistol@ idle (1.667 s) and walk (1.1 s); d90143da: aim_2_idle_left/right.
const std::map<uint32_t, uint32_t> kWeaponBindings = {{0xfa599a03, kPistolDict}, {0xd90143da, kPistolDict}};

// Aim sub-network upperbodyaimpitch.mrf, inserted by 0x1639720 (mvparams.spec mv_aim_insert): onfoothuman gets
// trigger kAimTrigger and network kAimNetwork; the sub-network's clip set variable `default` is bound to the weapon
// clip set at aim helper +0x24. 0x1639c40 (mv_aim_pitch) sends it float kAimPitch = aim helper +0x20.
constexpr uint32_t kAimNetwork = 0xe7d67809, kAimTrigger = 0xc69950e0;
constexpr uint32_t kAimDefault = 0xe4df46d5, kAimPitch = 0x3f4bb8cc;

struct Clips {
  std::map<uint32_t, std::map<uint32_t, gta::mv::ClipData>> dicts;
  std::map<uint32_t, uint32_t> bound;  // onfoothuman's clip set variable -> clip set
  const gta::mv::ClipData& get(uint32_t var, uint32_t clip) const { return get(bound, var, clip); }
  const gta::mv::ClipData& get(const std::map<uint32_t, uint32_t>& bound, uint32_t var, uint32_t clip) const {
    auto b = bound.find(var);
    if (b == bound.end()) {
      std::fprintf(stderr, "clip %08x: unbound clip set variable %08x\n", clip, var);
      std::abort();
    }
    auto s = kClipSets.find(b->second);
    if (s == kClipSets.end()) {
      std::fprintf(stderr, "clip %08x: variable %08x bound to unknown clip set %08x\n", clip, var, b->second);
      std::abort();
    }
    for (uint32_t d : s->second)
      if (auto it = dicts.at(d).find(clip); it != dicts.at(d).end()) return it->second;
    std::fprintf(stderr, "clip %08x not in clip set %08x (variable %08x)\n", clip, b->second, var);
    std::abort();
  }
};

// mrftool clipinfo output: `clip <dict> <clip> <duration> <name>`, `tag <dict> <clip> <tag> <start> <end> <attrs>`
// (in tag list order), `prop <dict> <clip> <property> <attrs>`.
Clips loadClips(const std::string& path) {
  std::ifstream f(path);
  if (!f) {
    std::fprintf(stderr, "cannot open %s\n", path.c_str());
    std::abort();
  }
  Clips c;
  for (std::string line; std::getline(f, line);) {
    std::istringstream ss(line);
    std::string k, d, n;
    ss >> k >> d >> n;
    uint32_t dh = std::stoul(d, nullptr, 16), ch = std::stoul(n, nullptr, 16);
    if (k == "clip") {
      float dur;
      ss >> dur;
      c.dicts[dh][ch].duration = dur;
      continue;
    }
    std::string tag;
    ss >> tag;
    auto& cd = c.dicts.at(dh).at(ch);
    uint32_t name = std::stoul(tag, nullptr, 16);
    if (k == "prop") {
      if (name == kSynchronizerProp) std::abort();
      continue;
    }
    float s, e;
    ss >> s >> e;
    std::map<uint32_t, std::string> attrs;
    for (std::string a; ss >> a;) attrs[std::stoul(a.substr(0, 8), nullptr, 16)] = a.substr(9);
    cd.tag_list = true;
    cd.tag_phases.push_back(s);
    if (name == kMoveEvent) {
      const std::string& v = attrs.at(kMoveEvent);
      if (v[0] != '#') std::abort();
      cd.events.push_back({s, e, uint32_t(std::stoul(v.substr(1), nullptr, 16))});
    } else if (name == kFoot && attrs.count(kHeel) && attrs[kHeel] == "1") {
      bool right = attrs.at(kRight) == "1";
      cd.events.push_back({s, e, right ? kRightHeel : kLeftHeel, true});
      cd.sync_tags.push_back({s, int(cd.tag_phases.size()) - 1, right});
    }
  }
  return c;
}

struct In {
  size_t index;  // record index (call order across hooks)
  uint64_t frame;
  // 0 float, 1 flag, 2 trigger, 3 getflag, 4 getfloat, 5 force state (id state, id2 state machine),
  // 6 clip set binding (id variable, id2 clip set), 7 aim insert (id clip set), 8 aim pitch (f),
  // 9 new network player (the motion task created a fresh network; first in its frame)
  int kind;
  uint32_t id;
  float f;
  bool b;
  uint32_t id2 = 0;
};

// The network player's clip set variable bindings in an mv_float call (11-bucket map, chains of at most 2 nodes
// dumped); empty for a network player the motion task has just created (it is bound before its first update).
std::map<uint32_t, uint32_t> bindings(const ts::Call& c) {
  std::map<std::string, const ts::Dump*> d;
  for (auto& def : c.hook->dumps)
    for (auto& x : c.pre->dumps)
      if (x.id == def.id && def.phase == 0) d[def.label] = &x;
  const uint16_t buckets = ts::at<uint16_t>(d.at("cs_h")->data, 8);
  if (buckets != 0 && buckets != 11) {
    std::fprintf(stderr, "frame %llu: %u clip set buckets\n", (unsigned long long)c.frame, buckets);
    std::abort();
  }
  std::map<uint32_t, uint32_t> out;
  for (int i = 0; i < buckets; i++) {
    const ts::Dump* n = d.at("cs" + std::to_string(i));
    for (int k = 0; n->ok; k++) {
      out[ts::at<uint32_t>(n->data, 0)] = ts::at<uint32_t>(n->data, 4);
      if (ts::at<uint64_t>(n->data, 8) == 0) break;
      if (k == 1) {
        std::fprintf(stderr, "frame %llu: clip set bucket %d longer than 2\n", (unsigned long long)c.frame, i);
        std::abort();
      }
      n = d.at("cs" + std::to_string(i) + "n");
    }
  }
  return out;
}

std::vector<In> inputs(const ts::Recording& rec) {
  std::vector<In> v;
  auto id = [](const ts::Call& c) { return ts::at<uint32_t>(c.pre_dump("id"), 0); };
  auto ix = [&](const ts::Call& c) { return size_t(c.pre - rec.records.data()); };
  // CTaskMotionPed (functions 0x1910000-0x1920000) sends to pedmotion.mrf, onfoothuman's parent network
  auto pedmotion = [&](const ts::Call& c) {
    const uint64_t r = ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base;
    return r >= 0x1910000 && r < 0x1920000;
  };
  std::map<uint32_t, uint32_t> bound;
  uint64_t player = 0;  // the network player's clip set map (cs_h dump address)
  for (auto& c : rec.calls("mv_float")) {
    if (pedmotion(c)) continue;
    for (auto& def : c.hook->dumps)
      for (auto& x : c.pre->dumps)
        if (x.id == def.id && def.phase == 0 && def.label == "cs_h") {
          if (player != 0 && x.addr != player) v.push_back({ix(c), c.frame, 9, 0, 0, false});
          player = x.addr;
        }
    if (auto b = bindings(c); !b.empty() && b != bound) {
      bound = b;
      for (auto [var, set] : b) v.push_back({ix(c), c.frame, 6, var, 0, false, set});
    }
    v.push_back({ix(c), c.frame, 0, id(c), c.pre_regs().xmm_f(2), false});
  }
  for (auto& c : rec.calls("mv_flag"))
    if (!pedmotion(c)) v.push_back({ix(c), c.frame, 1, id(c), 0, (c.pre_regs().rdx & 0xff) != 0});
  for (auto& c : rec.calls("mv_trig"))
    if (!pedmotion(c)) v.push_back({ix(c), c.frame, 2, id(c), 0, false});
  for (auto& c : rec.calls("mv_pair"))
    if (!pedmotion(c)) v.push_back({ix(c), c.frame, 5, id(c), 0, false, ts::at<uint32_t>(c.pre_dump("id2"), 0)});
  if (rec.hook_by_name("mv_getflag"))
    for (auto& c : rec.calls("mv_getflag")) v.push_back({ix(c), c.frame, 3, id(c), 0, (c.post_regs().rax & 0xff) != 0});
  if (rec.hook_by_name("mv_getfloat"))
    for (auto& c : rec.calls("mv_getfloat")) v.push_back({ix(c), c.frame, 4, id(c), c.post_regs().xmm_f(0), false});
  if (rec.hook_by_name("mv_aim_insert")) {
    for (auto& c : rec.calls("mv_aim_insert"))
      v.push_back({ix(c), c.frame, 7, ts::at<uint32_t>(c.post_dump("aimh"), 0x24), 0, false});
    for (auto& c : rec.calls("mv_aim_pitch"))
      v.push_back({ix(c), c.frame, 8, kAimPitch, ts::at<float>(c.post_dump("aimh"), 0x20), false});
  }
  std::sort(v.begin(), v.end(), [](const In& a, const In& b) {
    return std::tuple(a.frame, a.kind != 9, a.index) < std::tuple(b.frame, b.kind != 9, b.index);
  });
  std::erase_if(v, [&](const In& x) { return x.frame + 1 >= rec.frames.back().index; });
  return v;
}

// FRAME f's dt is read at the pad poll, before the frame's timer step, and the network update that consumes the
// parameters sent in frame f runs in frame f+1 (tag synchronizer calls, mvsync.spec): it moves by FRAME f+2's dt.
float frameDt(const ts::Recording& rec, uint64_t f) { return ts::at<float>(rec.frame(f + 2).dt, 0); }

// One session's network and the aim sub-networks inserted into it (declared first: `mv` reads them until it goes).
struct Player {
  Clips& clips;
  const gta::mv::Network& aimNet;
  const gta::mv::Network& net;
  std::vector<std::unique_ptr<gta::mv::Instance>> aims;
  std::unique_ptr<gta::mv::Instance> mv;

  Player(const gta::mv::Network& net, const gta::mv::Network& aimNet, Clips& c)
      : clips(c), aimNet(aimNet), net(net) {
    clips.bound = kWeaponBindings;
    create();
  }
  void create() {
    mv = std::make_unique<gta::mv::Instance>(
        net, [&c = clips](uint32_t var, uint32_t clip) -> const gta::mv::ClipData& { return c.get(var, clip); });
  }

  // Every input kind but the reads (3, 4).
  void apply(const In& x) {
    auto& mv = *this->mv;
    switch (x.kind) {
      case 9: create(); return;
      case 0: mv.setFloat(x.id, x.f); return;
      case 1: mv.setFlag(x.id, x.b); return;
      case 2: mv.trigger(x.id); return;
      case 5: mv.forceState(x.id2, x.id); return;
      case 6: clips.bound[x.id] = x.id2; return;
      case 7: {
        auto lookup = [&c = clips, b = std::map<uint32_t, uint32_t>{{kAimDefault, x.id}}](
                          uint32_t var, uint32_t clip) -> const gta::mv::ClipData& { return c.get(b, var, clip); };
        aims.push_back(std::make_unique<gta::mv::Instance>(aimNet, lookup));
        mv.trigger(kAimTrigger);
        mv.setNetwork(kAimNetwork, aims.back().get());
        return;
      }
      case 8:
        if (aims.empty()) {
          std::fprintf(stderr, "frame %llu: aim pitch before an aim insert\n", (unsigned long long)x.frame);
          std::abort();
        }
        aims.back()->setFloat(kAimPitch, x.f);
        return;
    }
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  std::string data = std::string(argv[1]) + "/..";
  auto net = gta::mv::Network::load(data + "/gta-re/mrf/onfoothuman.mvn");
  auto aimNet = gta::mv::Network::load(data + "/gta-re/mrf/upperbodyaimpitch.mvn");
  auto clips = loadClips(data + "/gta-re/mrf/clipinfo_trevor.txt");

  if (std::string(argv[2]) == "trace") {
    auto rec = ts::Recording::load(std::string(argv[1]) + "/" + argv[3]);
    uint64_t a = argc > 5 ? std::stoull(argv[4]) : 0, b = argc > 5 ? std::stoull(argv[5]) : ~0ull;
    std::vector<uint32_t> shown;  // float parameters to print
    for (int i = 6; i < argc; i++) shown.push_back(std::stoul(argv[i], nullptr, 16));
    Player p(net, aimNet, clips);
    auto& mv = p.mv;
    auto in = inputs(rec);
    std::vector<uint32_t> prev;
    std::map<uint32_t, bool> flags;
    size_t i = 0;
    while (i < in.size()) {
      uint64_t f = in[i].frame;
      std::string line;
      char buf[64];
      for (; i < in.size() && in[i].frame == f; i++) {
        const In& x = in[i];
        p.apply(x);
        if (x.kind == 0 || x.kind == 8) std::snprintf(buf, sizeof buf, " %08x=%.3g", x.id, x.f);
        else if (x.kind == 1) {
          if (flags.count(x.id) && flags[x.id] == x.b) continue;
          flags[x.id] = x.b;
          std::snprintf(buf, sizeof buf, " %c%08x", x.b ? '+' : '-', x.id);
        }
        else if (x.kind == 2) std::snprintf(buf, sizeof buf, " !%08x", x.id);
        else if (x.kind == 5) std::snprintf(buf, sizeof buf, " =%08x/%08x", x.id2, x.id);
        else if (x.kind == 6) std::snprintf(buf, sizeof buf, " %08x:%08x", x.id, x.id2);
        else if (x.kind == 7) std::snprintf(buf, sizeof buf, " aim:%08x", x.id);
        else if (x.kind == 3) std::snprintf(buf, sizeof buf, " get:%08x=%d(%d)", x.id, x.b, mv->getFlag(x.id));
        else std::snprintf(buf, sizeof buf, " getf:%08x=%.3g(%.3g)", x.id, x.f, mv->getFloat(x.id));
        if ((x.kind == 0 || x.kind == 4 || x.kind == 8) && !std::count(shown.begin(), shown.end(), x.id)) continue;
        line += buf;
      }
      mv->update(frameDt(rec, f));
      auto states = mv->activeStates();
      if (f < a || f > b || (states == prev && line.empty())) continue;
      prev = states;
      std::printf("%llu%s\n  states:", (unsigned long long)f, line.c_str());
      for (uint32_t s : states) std::printf(" %08x", s);
      std::printf("\n");
    }
    return 0;
  }

  gtatest::Coverage cov;
  int rc = gtatest::run("mv_network", "mv_getflag", argc, argv, [&](const ts::Recording& rec, ts::Checker& chk) {
    Player p(net, aimNet, clips);
    auto& mv = p.mv;
    auto in = inputs(rec);
    uint64_t updated = ~0ull;
    std::map<std::pair<uint32_t, float>, int> tally;  // mismatches by (id, GTA's value)
    for (size_t i = 0; i < in.size();) {
      uint64_t f = in[i].frame;
      for (; i < in.size() && in[i].frame == f; i++) {
        const In& x = in[i];
        switch (x.kind) {
          default: p.apply(x); break;
          case 3:
          case 4: {
            if (updated + 1 != f) break;
            bool ok = x.kind == 3 ? chk.eq_u32(mv->getFlag(x.id), x.b, "GetFlag", f)
                                  : chk.eq_u32(gtatest::bits(mv->getFloat(x.id)), gtatest::bits(x.f), "GetFloat", f);
            cov.add((x.kind == 3 ? "flag_" : "float_") + std::string(x.b || (x.kind == 4 && x.f != -1) ? "set" : "absent"));
            if (!ok) tally[{x.id, x.kind == 3 ? float(x.b) : x.f}]++;
            if (!ok && chk.failed <= 30) {
              std::printf("    id %08x want %g got %g; states", x.id, x.kind == 3 ? double(x.b) : x.f,
                          x.kind == 3 ? double(mv->getFlag(x.id)) : mv->getFloat(x.id));
              for (uint32_t s : mv->activeStates()) std::printf(" %08x", s);
              std::printf("\n");
            }
            break;
          }
        }
      }
      mv->update(frameDt(rec, f));
      updated = f;
    }
    for (auto& [k, n] : tally) std::printf("  mismatches id %08x want %g: %d\n", k.first, k.second, n);
  });
  cov.print();
  return rc;
}
