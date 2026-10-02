// MoVE network evaluator (port-gta/src/mv_network.cpp) on the player's ped.mrf, which plays pedmotion.mrf (and
// through it onfoothuman.mrf) as its motion network and CTaskJump's taskjump.mrf or CTaskSwapWeapon's
// taskswapweapon.mrf in its task slot (port-gta move_ped.cpp), against GTA's own networks: every parameter the
// player's motion tasks, CTaskJump and CTaskSwapWeapon send in a frame
// (mv_float / mv_flag / mv_bool / mv_trig / mv_pair = ForceStateChange / mv_subnet / mv_motionnet / mv_tasknet /
// mv_secondarynet, gta-re/hook/specs/mvparams.spec; mv_create gives each network player's definition), and each
// network player's clip set variable bindings (dumped in mv_float), goes into one ped update with the frame's time
// step; the onfoothuman outputs the motion task reads in the next frame (mv_getflag 0x16156b0, mv_getfloat
// 0x16157e0) must equal the evaluator's outputs.
// Data (gitignored): data/gta-re/mrf/{ped,pedmotion,upperbodyaimpitch}.mvn and the kNetworks .mvn files
// (gta-re/mrf_export.py),
// data/gta-re/mrf/clipinfo_trevor.txt
// (mrftool clipinfo <gta> move_p_m_two move_m@generic weapons@pistol@ move_action@generic@core
// move_action@p_m_two@unarmed@core move_m@drunk@moderatedrunk move_m@drunk@slightlydrunk move_strafe@generic
// weapons@pistol@pistol weapons@holster_1h move_jump), data/gta-re/mrf/clipsets.txt (mrftool clipsets <gta>).
//   gta_mv_network <recordings dir> <testset>              compare
//   gta_mv_network <recordings dir> trace <session> [a b [float ids]]  per frame: inputs, active states, outputs
#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "gta/move_ped.h"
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

constexpr uint32_t kPistolSet = 0xfcc8a599;  // weapons@pistol@
// The weapon clip set variables are bound in the network player's table in some sessions only (mvparams.spec
// mv_float); the test set's only weapon is the pistol. fa599a03: GTA's targets in sync_strafe_armed are
// weapons@pistol@ idle (1.667 s) and walk (1.1 s); d90143da: aim_2_idle_left/right.
const std::map<uint32_t, uint32_t> kWeaponBindings = {{0xfa599a03, kPistolSet}, {0xd90143da, kPistolSet}};

// Aim sub-network upperbodyaimpitch.mrf, inserted by 0x1639720 (mvparams.spec mv_aim_insert): onfoothuman gets
// trigger kAimTrigger and network kAimNetwork; the sub-network's clip set variable `default` is bound to the weapon
// clip set at aim helper +0x24. 0x1639c40 (mv_aim_pitch) sends it float kAimPitch = aim helper +0x20.
constexpr uint32_t kAimNetwork = 0xe7d67809, kAimTrigger = 0xc69950e0;
constexpr uint32_t kAimDefault = 0xe4df46d5, kAimPitch = 0x3f4bb8cc;


struct Clips {
  std::map<uint32_t, std::map<uint32_t, gta::mv::ClipData>> dicts;
  std::map<uint32_t, std::pair<uint32_t, uint32_t>> sets;  // clip set -> (dictionary, fallback set or 0)
  std::map<uint32_t, std::vector<uint32_t>> setFlags;      // clip set -> its move network flags
  // `bound`: a network player's clip set variable -> clip set. A clip comes from the set's dictionary, else from its
  // fallback sets'; null when none has it (ts_strafe_armed: idle_intro in move_ped_strafing).
  const gta::mv::ClipData* get(const std::map<uint32_t, uint32_t>& bound, uint32_t var, uint32_t clip) const {
    auto b = bound.find(var);
    if (b == bound.end()) {
      std::fprintf(stderr, "clip %08x: unbound clip set variable %08x\n", clip, var);
      std::abort();
    }
    for (uint32_t s = b->second; s != 0; s = sets.at(s).second) {
      const uint32_t d = sets.at(s).first;
      auto dict = dicts.find(d);
      if (dict == dicts.end()) {
        std::fprintf(stderr, "clip %08x: dictionary %08x of clip set %08x not in the clip info\n", clip, d, s);
        std::abort();
      }
      if (auto it = dict->second.find(clip); it != dict->second.end()) return &it->second;
    }
    return nullptr;
  }
};

std::ifstream open(const std::string& path) {
  std::ifstream f(path);
  if (!f) {
    std::fprintf(stderr, "cannot open %s\n", path.c_str());
    std::abort();
  }
  return f;
}

// mrftool clipinfo output: `clip <dict> <clip> <duration> <name>`, `tag <dict> <clip> <tag> <start> <end> <attrs>`
// (in tag list order), `prop <dict> <clip> <property> <attrs>`; mrftool clipsets:
// `clipset <set> <dict> <fallback> {<move network flag>}`.
Clips loadClips(const std::string& clipinfo, const std::string& clipsets) {
  Clips c;
  std::ifstream s = open(clipsets);
  for (std::string line; std::getline(s, line);) {
    std::istringstream ss(line);
    std::string k, set, dict, fallback;
    ss >> k >> set >> dict >> fallback;
    const uint32_t sh = std::stoul(set, nullptr, 16);
    c.sets[sh] = {std::stoul(dict, nullptr, 16), std::stoul(fallback, nullptr, 16)};
    for (std::string f; ss >> f;) c.setFlags[sh].push_back(std::stoul(f, nullptr, 16));
  }
  std::ifstream f = open(clipinfo);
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

// The networks the player's tasks create (mvparams.spec mv_create), by definition id (joaat of the .mrf name): the
// motion task's onfoothuman, CTaskMotionAiming's onfootaiming and CTaskAimGunOnFoot's taskaimgunonfoot (pedmotion
// SubNetworks), and the networks tasks play in the ped's task or secondary slot (ped.mrf b9fcbe75 / c9b4499c,
// move_ped.h). A network player created before the recording started is an onfoothuman.
constexpr uint32_t kOnFootHuman = 0x022cd5db;
const std::map<uint32_t, const char*> kNetworks = {{kOnFootHuman, "onfoothuman"},
                                                   {0xf33d894a, "onfootaiming"},
                                                   {0x07467c0d, "taskaimgunonfoot"},
                                                   {0x3138e83f, "taskjump"},
                                                   {0x8ec81d4a, "taskswapweapon"},
                                                   {0x8d0e389d, "generictask"},
                                                   {0x5b8e8321, "taskmeleeactionresult"},
                                                   {0x51f366f1, "taskscriptedanimation"}};

struct In {
  size_t index;  // record index (call order across hooks)
  uint64_t frame;
  // 0 float, 1 flag, 2 trigger, 3 getflag, 4 getfloat, 5 force state (id state, id2 state machine),
  // 6 clip set binding (id variable, id2 clip set), 7 aim insert (id clip set), 8 aim pitch (f),
  // 9 new network player `np` (onfoothuman, or the task network `net`), 10 pedmotion SubNetwork parameter `id` =
  // network player `np`, 11 new pedmotion for CTaskMotionPed helper `pmh`, 12 the ped's motion network = `pmh`'s
  // pedmotion (f duration, id flags), 13 the ped's task network = `np` or none (f duration, id flags), 14 the same
  // for the ped's secondary task network
  int kind;
  uint32_t id;
  float f;
  bool b;
  uint32_t id2 = 0;
  bool pm = false;    // sent to pedmotion (kinds 0, 1, 2, 5, 10, 11, 12)
  uint64_t np = 0;    // the network player an input goes to (kinds 0-7 when not pm, 9, 10, 13)
  uint64_t pmh = 0;   // pedmotion inputs: the CTaskMotionPed helper
  uint32_t def = 0;   // kind 9: the network's definition id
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
  // The player's network players by creation: address -> record index -> definition. Addresses are reused
  // (sync_jump d5f6448: pedmotion's onfoothuman, then generictask at 353).
  std::map<uint64_t, std::map<size_t, uint32_t>> defs;
  for (const char* h : {"mv_create", "mv_create_generic"})
    for (auto& c : rec.calls(h)) defs[ts::at<uint64_t>(c.post_dump("np"), 0)][ix(c)] = id(c);
  // The creation of network player n current at record index i, {index, definition}; {SIZE_MAX, 0} for one created
  // before the recording.
  auto created = [&](uint64_t n, size_t i) -> std::pair<size_t, uint32_t> {
    if (auto d = defs.find(n); d != defs.end())
      if (auto it = d->second.upper_bound(i); it != d->second.begin()) return *std::prev(it);
    return {SIZE_MAX, 0};
  };
  // A call goes to its helper's network player (mvparams.spec records only the player's): the one of the
  // helper's last SetFloat before the call, or of its first (a new motion task reads its network before it first
  // sends to it). gate_turns 1719: the old task still reads its network in the frame the new task's network replaces
  // it.
  std::map<uint64_t, std::map<size_t, uint64_t>> nps;  // helper -> record index -> network player (npo address)
  auto npo = [](const ts::Call& c) {
    for (auto& def : c.hook->dumps)
      for (auto& x : c.pre->dumps)
        if (x.id == def.id && def.phase == 0 && def.label == "npo") return x.addr;
    std::abort();
  };
  for (auto& c : rec.calls("mv_float"))
    nps[c.pre_regs().rcx][ix(c)] = npo(c);
  // A helper holds the network player it creates from the creation on (gate_jump 4652: the forced state sent after
  // the insert, before the frame's first SetFloat, starts the new network; gate_jump 595: the flags that pick the
  // launch state come before the frame's first SetFloat; ts_jump 816: a flag between the creation and the insert, on a
  // helper address whose last SetFloat, at 71, went to another network player).
  for (const char* h : {"mv_create", "mv_create_generic"})
    for (auto& c : rec.calls(h)) nps[c.pre_regs().rcx][ix(c)] = ts::at<uint64_t>(c.post_dump("np"), 0);
  auto np = [&](const ts::Call& c, uint64_t helper) {
    auto h = nps.find(helper);
    if (h == nps.end()) {
      std::fprintf(stderr, "frame %llu: helper %llx sends no SetFloat\n", (unsigned long long)c.frame,
                   (unsigned long long)helper);
      std::abort();
    }
    auto it = h->second.upper_bound(ix(c));
    return it == h->second.begin() ? it->second : std::prev(it)->second;
  };
  auto ofh = [&](const ts::Call& c) { return np(c, c.pre_regs().rcx); };
  // A CTaskMotionPed's helper sends to pedmotion.mrf, the parent of the networks it inserts. It is the player's when
  // a network it inserts gets inputs; the ped's other motion tasks (gate_stick_sweep 3159: helper 0x551ad90) insert
  // networks nothing drives. A new one replaces the previous (ts_jump 855). CTaskMotionAiming sends to it as well
  // (gate_strafe_armed 0x19265cb).
  std::set<uint64_t> driven, pmHelpers;
  for (auto& [h, m] : nps)
    for (auto& [i, n] : m) driven.insert(n);
  for (auto& c : rec.calls("mv_subnet"))
    if (driven.count(c.pre_regs().rdx)) pmHelpers.insert(c.pre_regs().rcx);
  // The player's CMovePed is the one a player's pedmotion is set in, in a frame that pedmotion gets inputs; every
  // ped's calls are recorded and network players' addresses are reused across peds (gate_jump 153 and 413).
  std::map<uint64_t, std::map<uint64_t, uint64_t>> pmOfNp;  // network player -> frame -> CTaskMotionPed helper
  for (auto& c : rec.calls("mv_float"))
    if (pmHelpers.count(c.pre_regs().rcx)) pmOfNp[npo(c)][c.frame] = c.pre_regs().rcx;
  auto pmAt = [&](uint64_t n, uint64_t frame) -> uint64_t {
    auto it = pmOfNp.find(n);
    if (it == pmOfNp.end()) return 0;
    auto f = it->second.find(frame);
    return f == it->second.end() ? 0 : f->second;
  };
  // The player's CMovePed takes the first of them; another ped's takes a helper only after the player's has left it.
  uint64_t move = 0;
  for (auto& c : rec.calls("mv_motionnet"))
    if (pmAt(c.pre_regs().rdx, c.frame)) {
      move = c.pre_regs().rcx;
      break;
    }
  if (!move) {
    std::fprintf(stderr, "%s: no player CMovePed\n", rec.path.c_str());
    std::abort();
  }
  // A pedmotion helper is the player's from the frame the player's CMovePed takes its pedmotion (the first one from
  // the start) to the frame it takes another helper's; then another ped's CTaskMotionPed can get its address, with a
  // network player at the address of one of the player's that the spec's `nps` still holds (ts_jump 840: b254d60,
  // replaced at 816, with the player's taskjump network player d662908; gate_stick_sweep 1398).
  std::map<uint64_t, std::vector<std::pair<uint64_t, uint64_t>>> pmFrames;  // helper -> frame intervals
  {
    uint64_t cur = 0, from = 0;
    for (auto& c : rec.calls("mv_motionnet")) {
      if (c.pre_regs().rcx != move) continue;
      const uint64_t h = pmAt(c.pre_regs().rdx, c.frame);
      if (!h || h == cur) continue;
      if (cur) pmFrames[cur].push_back({from, c.frame}), from = c.frame;
      cur = h;
    }
    if (cur) pmFrames[cur].push_back({from, ~0ull});
  }
  auto playerHelper = [&](uint64_t h, uint64_t frame) {
    auto it = pmFrames.find(h);
    if (it == pmFrames.end()) return false;
    for (auto [a, b] : it->second)
      if (a <= frame && frame <= b) return true;
    return false;
  };
  for (auto& c : rec.calls("mv_motionnet"))
    if (const uint64_t h = pmAt(c.pre_regs().rdx, c.frame); c.pre_regs().rcx != move && playerHelper(h, c.frame)) {
      std::fprintf(stderr, "frame %llu: CMovePed %llx takes the player's pedmotion helper %llx\n",
                   (unsigned long long)c.frame, (unsigned long long)c.pre_regs().rcx, (unsigned long long)h);
      std::abort();
    }
  auto pedmotion = [&](const ts::Call& c) { return playerHelper(c.pre_regs().rcx, c.frame); };
  // Outside those frames a helper address is a task's again (gate_stick_sweep 1387: the on-foot task's b0f2b70, a
  // pedmotion helper before), unless CTaskMotionPed's code (0x1910000-0x1920000) sends: that is another ped's.
  auto fromMotionPed = [&](const ts::Call& c) {
    const uint64_t r = ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base;
    return r >= 0x1910000 && r < 0x1920000;
  };
  auto other = [&](const ts::Call& c) {
    return !pedmotion(c) && (!nps.count(c.pre_regs().rcx) || fromMotionPed(c));
  };
  auto pmh = [&](const ts::Call& c) { return pedmotion(c) ? c.pre_regs().rcx : 0; };
  // The bindings last sent per network player, by creation: an address reused by a new network player starts unbound
  // (gate_stick_sweep 1387: d5f79c8 gets the bindings an earlier network player at that address had).
  std::map<std::pair<uint64_t, size_t>, std::map<uint32_t, uint32_t>> bound;
  for (auto& c : rec.calls("mv_float")) {
    if (other(c)) continue;
    if (pedmotion(c)) {
      v.push_back({ix(c), c.frame, 0, id(c), c.pre_regs().xmm_f(2), false, 0, true, 0, pmh(c)});
      continue;
    }
    const uint64_t n = ofh(c);
    if (auto b = bindings(c), &last = bound[{n, created(n, ix(c)).first}]; !b.empty() && b != last) {
      last = b;
      for (auto [var, set] : b) v.push_back({ix(c), c.frame, 6, var, 0, false, set, false, n});
    }
    v.push_back({ix(c), c.frame, 0, id(c), c.pre_regs().xmm_f(2), false, 0, false, n});
  }
  for (auto& c : rec.calls("mv_flag"))
    if (!other(c))
      v.push_back({ix(c), c.frame, 1, id(c), 0, (c.pre_regs().rdx & 0xff) != 0, 0, pedmotion(c), pedmotion(c) ? 0 : ofh(c),
                   pmh(c)});
  for (auto& c : rec.calls("mv_bool"))
    if (pedmotion(c)) v.push_back({ix(c), c.frame, 1, id(c), 0, (c.pre_regs().r8 & 0xff) != 0, 0, true, 0, pmh(c)});
  for (auto& c : rec.calls("mv_trig"))
    if (!other(c)) v.push_back({ix(c), c.frame, 2, id(c), 0, false, 0, pedmotion(c), pedmotion(c) ? 0 : ofh(c), pmh(c)});
  for (auto& c : rec.calls("mv_pair"))
    if (!other(c))
      v.push_back({ix(c), c.frame, 5, id(c), 0, false, ts::at<uint32_t>(c.pre_dump("id2"), 0), pedmotion(c),
                   pedmotion(c) ? 0 : ofh(c), pmh(c)});
  for (auto& c : rec.calls("mv_subnet")) {
    if (!pedmotion(c)) continue;
    const uint64_t n = c.pre_regs().rdx;
    if (auto b = bindings(c), &last = bound[{n, created(n, ix(c)).first}]; !b.empty() && b != last) {
      last = b;
      for (auto [var, set] : b) v.push_back({ix(c), c.frame, 6, var, 0, false, set, false, n});
    }
    v.push_back({ix(c), c.frame, 10, ts::at<uint32_t>(c.pre_dump("id"), 0), 0, false, 0, true, n, c.pre_regs().rcx});
  }
  for (auto& c : rec.calls("mv_motionnet"))
    if (c.pre_regs().rcx == move) {
      const uint64_t h = c.pre_regs().rdx ? pmAt(c.pre_regs().rdx, c.frame) : 0;
      if (c.pre_regs().rdx && !h) {
        std::fprintf(stderr, "frame %llu: motion network player %llx is not a pedmotion\n",
                     (unsigned long long)c.frame, (unsigned long long)c.pre_regs().rdx);
        std::abort();
      }
      v.push_back({ix(c), c.frame, 12, uint32_t(c.pre_regs().r9), c.pre_regs().xmm_f(2), false, 0, h != 0, 0, h});
    }
  for (auto& c : rec.calls("mv_tasknet"))
    if (c.pre_regs().rcx == move) {
      const uint64_t n = c.pre_regs().rdx;
      if (const uint32_t d = created(n, ix(c)).second; n && !kNetworks.count(d)) {
        std::fprintf(stderr, "frame %llu: task network player %llx plays network %08x\n", (unsigned long long)c.frame,
                     (unsigned long long)n, d);
        std::abort();
      }
      v.push_back({ix(c), c.frame, 13, uint32_t(c.pre_regs().r9), c.pre_regs().xmm_f(2), false, 0, false, n});
    }
  for (auto& c : rec.calls("mv_secondarynet"))
    if (c.pre_regs().rcx == move) {
      const uint64_t n = c.pre_regs().rdx;
      if (const uint32_t d = created(n, ix(c)).second; n && !kNetworks.count(d)) {
        std::fprintf(stderr, "frame %llu: secondary task network player %llx plays network %08x\n",
                     (unsigned long long)c.frame, (unsigned long long)n, d);
        std::abort();
      }
      v.push_back({ix(c), c.frame, 14, uint32_t(c.pre_regs().r9), c.pre_regs().xmm_f(2), false, 0, false, n});
    }
  for (auto& c : rec.calls("mv_getflag"))
    v.push_back({ix(c), c.frame, 3, id(c), 0, (c.post_regs().rax & 0xff) != 0, 0, false, ofh(c)});
  for (auto& c : rec.calls("mv_getfloat"))
    v.push_back({ix(c), c.frame, 4, id(c), c.post_regs().xmm_f(0), false, 0, false, ofh(c)});
  for (auto& c : rec.calls("mv_aim_insert"))
    v.push_back({ix(c), c.frame, 7, ts::at<uint32_t>(c.post_dump("aimh"), 0x24), 0, false, 0, false,
                 np(c, c.pre_regs().rdx)});
  for (auto& c : rec.calls("mv_aim_pitch"))
    v.push_back({ix(c), c.frame, 8, kAimPitch, ts::at<float>(c.post_dump("aimh"), 0x20), false});
  std::stable_sort(v.begin(), v.end(),
                   [](const In& a, const In& b) { return std::tuple(a.frame, a.index) < std::tuple(b.frame, b.index); });
  // Inputs start with the player's pedmotion in the frame of its first insert (the recorded reset, record_testset.py);
  // that pedmotion was on foot already, which its trigger f5a638b9 reaches from a fresh instance with 0 s transitions.
  auto insert = std::find_if(v.begin(), v.end(), [](const In& x) { return x.kind == 10; });
  if (insert == v.end()) {
    std::fprintf(stderr, "%s: no pedmotion insert\n", rec.path.c_str());
    std::abort();
  }
  v.erase(v.begin(), std::find_if(v.begin(), v.end(), [&](const In& x) { return x.pm && x.frame == insert->frame; }));
  std::erase_if(v, [&](const In& x) { return x.frame + 1 >= rec.frames.back().index; });
  // A network player is created (kind 9 onfoothuman, 11 pedmotion) before its first input or insert; a motion network
  // set is a new pedmotion, whose CTaskMotionPed may reuse an earlier one's address (gate_jump 875).
  std::vector<In> out;
  std::set<std::pair<uint64_t, size_t>> seen;  // network players by creation
  std::set<uint64_t> seenPm;
  for (auto& x : v) {
    if (x.kind == 12) seenPm.erase(x.pmh);
    if (x.pm && seenPm.insert(x.pmh).second) out.push_back({x.index, x.frame, 11, 0, 0, false, 0, true, 0, x.pmh});
    if ((!x.pm || x.kind == 10) && x.kind != 8 && x.np) {
      const auto [at, def] = created(x.np, x.index);
      if (seen.insert({x.np, at}).second)
        out.push_back({x.index, x.frame, 9, 0, 0, false, 0, false, x.np, 0, def ? def : kOnFootHuman});
    }
    out.push_back(x);
  }
  return out;
}

// Frames where GTA updates the ped's tree a second time after the tasks, with dt 0 (Instance::settle): a tag
// synchronizer (sync_pf 0x22d1e10) steps at dt 0 after the frame's first input, one that stepped earlier in the frame
// or, in a frame that inserts a network, a new one. Aiming does it every frame from the aiming networks' insert on
// (sync_strafe_armed 4904-5324, gate_strafe_armed 5052-5472), a jump landing in its insert frame (gate_jump 610,
// 819); the other inserts have none (sync_strafe_armed 4786 and 5325, gate_jump 84 and 469).
std::set<uint64_t> settleFrames(const ts::Recording& rec, const std::vector<In>& in) {
  std::map<uint64_t, size_t> firstInput;
  std::set<uint64_t> inserts;
  for (auto& x : in) {
    firstInput.try_emplace(x.frame, x.index);
    if (x.kind == 10) inserts.insert(x.frame);
  }
  const ts::HookDef* hook = rec.hook_by_name("sync_pf");
  if (!hook) {
    std::fprintf(stderr, "%s: no sync_pf hook (mvsync.spec)\n", rec.path.c_str());
    std::abort();
  }
  uint16_t sync = 0, n0 = 0, n1 = 0;
  for (auto& d : hook->dumps) {
    if (d.label == "sync") sync = d.id;
    if (d.label == "n0" && d.phase == 0) n0 = d.id;
    if (d.label == "n1" && d.phase == 0) n1 = d.id;
  }
  std::set<uint64_t> out;
  std::set<std::pair<uint64_t, uint64_t>> stepped;  // (frame, synchronizer)
  for (auto& c : rec.calls("sync_pf")) {
    uint64_t s = 0;
    float d0 = -1, d1 = 0;  // the first two targets' clip deltas (+0x38); a synchronizer has at least one
    for (auto& x : c.pre->dumps) {
      if (x.id == sync) s = x.addr;
      if (x.id == n0 && x.ok) d0 = ts::at<float>(x.data, 0x38);
      if (x.id == n1 && x.ok) d1 = ts::at<float>(x.data, 0x38);
    }
    auto fi = firstInput.find(c.frame);
    const bool again = !stepped.insert({c.frame, s}).second;
    if (fi != firstInput.end() && size_t(c.pre - rec.records.data()) > fi->second && d0 == 0 && d1 == 0 &&
        (again || inserts.count(c.frame)))
      out.insert(c.frame);
  }
  return out;
}

// FRAME f's dt is read at the pad poll, before the frame's timer step, and the network update that consumes the
// parameters sent in frame f runs in frame f+1 (tag synchronizer calls, mvsync.spec): it moves by FRAME f+2's dt.
float frameDt(const ts::Recording& rec, uint64_t f) { return ts::at<float>(rec.frame(f + 2).dt, 0); }

gta::mv::ClipLookup noClips(const char* net) {
  return [net](uint32_t var, uint32_t clip) -> const gta::mv::ClipData* {
    std::fprintf(stderr, "%s clip %08x (variable %08x)\n", net, clip, var);
    std::abort();
  };
}

struct Networks {
  gta::mv::Network ped, pm, aim;
  std::map<uint32_t, gta::mv::Network> byDef;  // kNetworks
};

// One session's networks: the ped's ped.mrf, the pedmotion networks set in it, the onfoothuman and task network
// players (by address, all kept: a crossfade still updates the old one) with their clip set bindings, and the aim
// sub-networks inserted into them. Declared in dependency order: each instance reads the members above it.
struct Player {
  const Clips& clips;
  const Networks& nets;
  std::map<uint64_t, std::map<uint32_t, uint32_t>> bound;
  std::vector<std::unique_ptr<gta::mv::Instance>> aims;
  std::vector<std::unique_ptr<gta::mv::Instance>> ofhAll;  // a replaced network player still plays in a leaving state
  std::map<uint64_t, gta::mv::Instance*> ofh;               // by address
  std::vector<std::unique_ptr<gta::mv::Instance>> pmsAll;  // a replaced pedmotion still plays in a leaving state
  std::map<uint64_t, gta::mv::Instance*> pms;              // by CTaskMotionPed helper
  gta::mv::Instance ped;

  Player(const Networks& n, const Clips& c) : clips(c), nets(n), ped(n.ped, noClips("ped")) {}
  gta::mv::Instance& of(uint64_t np) const { return *ofh.at(np); }
  const gta::mv::Network& network(const In& x) const {
    auto it = nets.byDef.find(x.def);
    if (it == nets.byDef.end()) {
      std::fprintf(stderr, "frame %llu: network player %llx plays network %08x\n", (unsigned long long)x.frame,
                   (unsigned long long)x.np, x.def);
      std::abort();
    }
    return it->second;
  }
  gta::mv::Instance& to(const In& x) const { return x.pm ? *pms.at(x.pmh) : of(x.np); }

  // Every input kind but the reads (3, 4).
  void apply(const In& x) {
    switch (x.kind) {
      case 9: {
        auto& b = bound[x.np] = kWeaponBindings;
        ofh[x.np] = ofhAll
                        .emplace_back(std::make_unique<gta::mv::Instance>(
                            network(x),
                            [&c = clips, &b](uint32_t var, uint32_t clip) -> const gta::mv::ClipData* {
                              return c.get(b, var, clip);
                            }))
                        .get();
        return;
      }
      case 11:
        pms[x.pmh] = pmsAll.emplace_back(std::make_unique<gta::mv::Instance>(nets.pm, noClips("pedmotion"))).get();
        return;
      case 12: gta::setMotionTaskNetwork(ped, x.pmh ? pms.at(x.pmh) : nullptr, x.f, x.id); return;
      case 13: gta::setTaskNetwork(ped, x.np ? &of(x.np) : nullptr, x.f, x.id); return;
      case 14: gta::setSecondaryTaskNetwork(ped, x.np ? &of(x.np) : nullptr, x.f, x.id); return;
      case 10: to(x).setNetwork(x.id, &of(x.np)); return;
      case 0: to(x).setFloat(x.id, x.f); return;
      case 1: to(x).setFlag(x.id, x.b); return;
      case 2: to(x).trigger(x.id); return;
      case 5: to(x).forceState(x.id2, x.id); return;
      // A bound clip set sets its moveNetworkFlags (clip_sets.ymt) in the network player: no code sends them
      // (sync_strafe_armed 4904: b89fc21d's UseAdditives 34cb64ce puts taskaimgunonfoot's breathing in b1f54320).
      case 6:
        bound.at(x.np)[x.id] = x.id2;
        if (auto f = clips.setFlags.find(x.id2); f != clips.setFlags.end())
          for (uint32_t flag : f->second) of(x.np).setFlag(flag, true);
        return;
      case 7: {
        auto lookup = [&c = clips, b = std::map<uint32_t, uint32_t>{{kAimDefault, x.id}}](
                          uint32_t var, uint32_t clip) -> const gta::mv::ClipData* { return c.get(b, var, clip); };
        aims.push_back(std::make_unique<gta::mv::Instance>(nets.aim, lookup));
        of(x.np).trigger(kAimTrigger);
        of(x.np).setNetwork(kAimNetwork, aims.back().get());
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
  auto load = [&](const char* n) { return gta::mv::Network::load(data + "/gta-re/mrf/" + n + ".mvn"); };
  Networks nets{load("ped"), load("pedmotion"), load("upperbodyaimpitch"), {}};
  for (auto [d, n] : kNetworks) nets.byDef.emplace(d, load(n));
  auto clips = loadClips(data + "/gta-re/mrf/clipinfo_trevor.txt", data + "/gta-re/mrf/clipsets.txt");

  if (std::string(argv[2]) == "trace") {
    auto rec = ts::Recording::load(std::string(argv[1]) + "/" + argv[3]);
    uint64_t a = argc > 5 ? std::stoull(argv[4]) : 0, b = argc > 5 ? std::stoull(argv[5]) : ~0ull;
    std::vector<uint32_t> shown;  // float parameters to print
    for (int i = 6; i < argc; i++) shown.push_back(std::stoul(argv[i], nullptr, 16));
    Player p(nets, clips);
    auto in = inputs(rec);
    const auto settles = settleFrames(rec, in);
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
        else if (x.kind == 9) std::snprintf(buf, sizeof buf, " new:%llx", (unsigned long long)x.np);
        else if (x.kind == 10) std::snprintf(buf, sizeof buf, " net:%08x=%llx", x.id, (unsigned long long)x.np);
        else if (x.kind == 11) std::snprintf(buf, sizeof buf, " newpm:%llx", (unsigned long long)x.pmh);
        else if (x.kind == 12) std::snprintf(buf, sizeof buf, " motion:%llx/%.3g/%x", (unsigned long long)x.pmh, x.f, x.id);
        else if (x.kind == 13) std::snprintf(buf, sizeof buf, " task:%llx/%.3g/%x", (unsigned long long)x.np, x.f, x.id);
        else if (x.kind == 14) std::snprintf(buf, sizeof buf, " secondary:%llx/%.3g/%x", (unsigned long long)x.np, x.f, x.id);
        else if (x.kind == 3) std::snprintf(buf, sizeof buf, " get:%08x=%d(%d)", x.id, x.b, p.of(x.np).getFlag(x.id));
        else std::snprintf(buf, sizeof buf, " getf:%08x=%.3g(%.3g)", x.id, x.f, p.of(x.np).getFloat(x.id));
        if ((x.kind == 0 || x.kind == 4 || x.kind == 8) && !std::count(shown.begin(), shown.end(), x.id)) continue;
        if (x.pm && x.kind != 10) line += " pm";
        line += buf;
      }
      if (settles.count(f)) p.ped.settle();
      p.ped.update(frameDt(rec, f));
      auto states = p.ped.activeStates();
      if (f < a || f > b) continue;
      std::printf("%llu%s\n", (unsigned long long)f, line.c_str());
      if (states == prev && line.empty()) continue;
      prev = states;
      std::printf("  states:");
      for (uint32_t s : states) std::printf(" %08x", s);
      std::printf("\n  clips:");
      for (const auto& c : p.ped.activeClips()) std::printf(" %08x@%.7f", c.clip, c.phase);
      std::printf("\n");
    }
    return 0;
  }

  gtatest::Coverage cov;
  int rc = gtatest::run("mv_network", "sync_pf", argc, argv, [&](const ts::Recording& rec, ts::Checker& chk) {
    Player p(nets, clips);
    auto in = inputs(rec);
    const auto settles = settleFrames(rec, in);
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
            bool ok = x.kind == 3 ? chk.eq_u32(p.of(x.np).getFlag(x.id), x.b, "GetFlag", f)
                                  : chk.eq_u32(gtatest::bits(p.of(x.np).getFloat(x.id)), gtatest::bits(x.f), "GetFloat", f);
            cov.add((x.kind == 3 ? "flag_" : "float_") + std::string(x.b || (x.kind == 4 && x.f != -1) ? "set" : "absent"));
            if (!ok) tally[{x.id, x.kind == 3 ? float(x.b) : x.f}]++;
            if (!ok && chk.failed <= 30) {
              std::printf("    id %08x want %g got %g; states", x.id, x.kind == 3 ? double(x.b) : x.f,
                          x.kind == 3 ? double(p.of(x.np).getFlag(x.id)) : p.of(x.np).getFloat(x.id));
              for (uint32_t s : p.ped.activeStates()) std::printf(" %08x", s);
              std::printf("\n");
            }
            break;
          }
        }
      }
      if (settles.count(f)) p.ped.settle();
      p.ped.update(frameDt(rec, f));
      updated = f;
    }
    for (auto& [k, n] : tally) std::printf("  mismatches id %08x want %g: %d\n", k.first, k.second, n);
  });
  cov.print();
  return rc;
}
