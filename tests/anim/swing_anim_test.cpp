// HeroStateSwing animation drivers (port/anim/swing_anim.cpp) against recorded calls
// (spec: harness/hook/specs/testset/anim.spec). Each driver call starts from the recorded processor, replays the
// graph and engine calls it made (arguments compared, recorded results returned) and must leave the processor
// byte-identical to the recorded post state.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <unordered_map>

#include "msm2/anim.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::anim;

namespace {

const std::set<std::string> kApi = {
    "anim_setvar",   "anim_varwrite", "anim_getvar",   "anim_setvari",    "anim_ltime",  "anim_ldur",
    "anim_lphase",   "anim_nearend",  "anim_q28cb8c0", "anim_q28cc260",   "anim_restart", "anim_setrate",
    "anim_request",  "anim_iflag",    "anim_iflag2",   "anim_instance",   "anim_joint_a", "anim_joint_b",
    "anim_joint_anim", "anim_tolocal", "anim_webline", "anim_chestoff"};

// Return addresses of calls made by the HeroStateSwing processor code.
constexpr uint64_t kProcLo = 0x1328000, kProcHi = 0x1330000;

bool is_driver(const ts::HookDef& h) { return h.name.rfind("anim_swing_", 0) == 0; }

bool has_phase(const ts::HookDef& h, int phase) {
  for (auto& d : h.dumps)
    if (d.phase == phase) return true;
  return false;
}

const ts::Dump* dump(const ts::Recording& rec, const ts::CallRecord* r, const char* label) {
  if (!r) return nullptr;
  const ts::HookDef& h = rec.hooks.at(r->hook);
  for (auto& def : h.dumps)
    if (def.label == label && def.phase == r->phase)
      for (auto& d : r->dumps)
        if (d.id == def.id) return d.ok ? &d : nullptr;
  return nullptr;
}

const ts::Regs& regs(const ts::Recording& rec, const ts::CallRecord* r) {
  const ts::HookDef& h = rec.hooks.at(r->hook);
  for (auto& def : h.dumps)
    if (def.kind == 1 && def.phase == r->phase)
      for (auto& d : r->dumps)
        if (d.id == def.id) return *reinterpret_cast<const ts::Regs*>(d.data.data());
  std::fprintf(stderr, "%s has no registers\n", h.name.c_str());
  __builtin_trap();
}

template <class T>
T get(const ts::Dump* d, size_t off = 0) {
  return ts::at<T>(std::span<const uint8_t>(d->data), off);
}

uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

struct Ev {
  const ts::HookDef* h;
  const ts::CallRecord* pre;
  const ts::CallRecord* post;
};

struct Session {
  const ts::Recording& rec;
  std::map<std::pair<uint32_t, uint64_t>, const ts::CallRecord*> post_of;  // (hook, seq) -> post record
  std::set<uint64_t> graphs;                                                // hero graphs (r8 of the parts)
  bool has_ret = false;

  explicit Session(const ts::Recording& r) : rec(r) {
    for (auto& cr : rec.records)
      if (cr.phase == 1 && kApi.count(rec.hooks.at(cr.hook).name)) post_of[{cr.hook, cr.seq}] = &cr;
    for (auto& [id, h] : rec.hooks)
      if (kApi.count(h.name))
        for (auto& d : h.dumps)
          if (d.label == "ret") has_ret = true;
  }

  size_t idx(const ts::CallRecord* r) const { return (size_t)(r - rec.records.data()); }

  // API calls made by the code of the call [pre, post) (driver hooks inside it are transparent), in order.
  std::vector<Ev> children(const ts::CallRecord* pre, const ts::CallRecord* post) const {
    std::vector<Ev> out;
    std::vector<uint64_t> open;
    for (size_t i = idx(pre) + 1; i < idx(post); i++) {
      const ts::CallRecord& r = rec.records[i];
      if (r.tid != pre->tid) continue;
      const ts::HookDef& h = rec.hooks.at(r.hook);
      if (!kApi.count(h.name)) continue;
      if (r.phase == 0) {
        if (open.empty()) {
          auto it = post_of.find({r.hook, r.seq});
          out.push_back({&h, &r, it == post_of.end() ? nullptr : it->second});
        }
        if (has_phase(h, 1)) open.push_back(r.seq);
      } else if (!open.empty() && open.back() == r.seq) {
        open.pop_back();
      } else if (!has_phase(h, 0) && open.empty()) {
        out.push_back({&h, nullptr, &r});
      }
    }
    std::vector<Ev> kept;
    for (auto& e : out) {
      if (has_ret) {
        uint64_t ret = get<uint64_t>(dump(rec, e.pre, "ret")) - rec.image_base;
        if (ret < kProcLo || ret >= kProcHi) continue;
      } else {
        // Without return addresses: SetVariable, SetRate and Restart fan out to sub-graphs, and SetVariable's table
        // write follows it.
        if ((e.h->name == "anim_setvar" || e.h->name == "anim_setrate" || e.h->name == "anim_restart") &&
            !graphs.count(regs(rec, e.pre).rcx))
          continue;
        if (e.h->name == "anim_varwrite" && !kept.empty() && kept.back().h->name == "anim_setvar" &&
            (uint32_t)regs(rec, kept.back().pre).rdx == (uint32_t)regs(rec, e.pre).r8)
          continue;
        // Restart and SetRate look up the layer instance themselves.
        if (e.h->name == "anim_instance" && !kept.empty() &&
            (kept.back().h->name == "anim_restart" || kept.back().h->name == "anim_setrate"))
          continue;
      }
      kept.push_back(e);
    }
    return kept;
  }
};

struct Replay final : AnimGraph, SwingAnimEngine {
  const ts::Recording& rec;
  std::vector<Ev> ev;
  size_t i = 0;
  std::string err;
  uint64_t lastInst = 0;
  bool chestHooked;
  uint32_t lineAfter = 0;  // recordings without the webline `line` dump: the driver's post proc +0x10c

  Replay(const ts::Recording& r, std::vector<Ev> e) : rec(r), ev(std::move(e)) {
    chestHooked = rec.hook_by_name("anim_chestoff") != nullptr;
  }

  void fail(const std::string& s) {
    if (err.empty()) err = s + " (call " + std::to_string(i) + ")";
  }
  const Ev* next(const char* name) {
    if (!err.empty()) return nullptr;
    if (i >= ev.size()) {
      fail(std::string("extra call ") + name);
      return nullptr;
    }
    const Ev& e = ev[i];
    if (e.h->name != name) {
      fail(std::string("called ") + name + ", recorded " + e.h->name);
      return nullptr;
    }
    i++;
    return &e;
  }
  const ts::Regs& R(const Ev* e) { return regs(rec, e->pre); }
  const ts::Regs& Rpost(const Ev* e) { return regs(rec, e->post); }
  void arg(uint64_t got, uint64_t want, const char* what) {
    if (got != want) {
      char b[128];
      std::snprintf(b, sizeof b, "%s: port 0x%llx, recorded 0x%llx", what, (unsigned long long)got,
                    (unsigned long long)want);
      fail(b);
    }
  }

  void SetVar(uint32_t hash, float v) override {
    if (!err.empty()) return;
    if (i < ev.size() && ev[i].h->name == "anim_varwrite") {
      const Ev* e = next("anim_varwrite");
      arg(hash, (uint32_t)R(e).r8, "varwrite hash");
      arg(bits(v), get<uint32_t>(dump(rec, e->pre, "val")), "varwrite value");
      return;
    }
    const Ev* e = next("anim_setvar");
    if (!e) return;
    arg(hash, (uint32_t)R(e).rdx, "setvar hash");
    arg(bits(v), R(e).xmm_u(2), "setvar value");
  }
  float layer_query(const char* name, int layer) {
    const Ev* e = next(name);
    if (!e) return 0;
    arg((uint32_t)layer, (uint32_t)R(e).rdx, name);
    return Rpost(e).xmm_f(0);
  }
  float LayerTime(int layer) override { return layer_query("anim_ltime", layer); }
  float LayerDuration(int layer) override { return layer_query("anim_ldur", layer); }
  float LayerPhase(int layer) override { return layer_query("anim_lphase", layer); }
  bool NearEnd(float thr, int layer) override {
    const Ev* e = next("anim_nearend");
    if (!e) return false;
    arg(bits(thr), R(e).xmm_u(1), "nearend thr");
    arg((uint32_t)layer, (uint32_t)R(e).r8, "nearend layer");
    return (Rpost(e).rax & 0xff) != 0;
  }
  void Restart(int layer) override {
    const Ev* e = next("anim_restart");
    if (e) arg((uint8_t)layer, (uint8_t)R(e).rdx, "restart layer");
  }
  void SetRate(float rate, int layer) override {
    const Ev* e = next("anim_setrate");
    if (!e) return;
    arg(bits(rate), R(e).xmm_u(1), "setrate rate");
    arg((uint32_t)layer, (uint32_t)R(e).r8, "setrate layer");
  }
  uint32_t Request(uint32_t anim, float blend) override {
    const Ev* e = next("anim_request");
    if (!e) return 0;
    arg(anim, (uint32_t)R(e).r8, "request anim");
    arg(bits(blend), get<uint32_t>(dump(rec, e->pre, "stk")), "request blend");
    return get<uint32_t>(dump(rec, e->post, "out"));
  }
  bool instance() {
    const Ev* e = next("anim_instance");
    if (!e) return false;
    const ts::Dump* d = dump(rec, e->post, "inst");
    lastInst = d ? d->addr : 0;
    return d != nullptr;
  }
  bool LayerInstance(int) override { return instance(); }
  bool HandleInstance(uint32_t) override { return instance(); }
  void SetInstanceFlag(uint32_t hash) override {
    const Ev* e = next("anim_iflag");
    if (!e) return;
    arg(lastInst, R(e).rcx, "iflag instance");
    arg(hash, (uint32_t)R(e).rdx, "iflag hash");
    arg(1, (uint8_t)R(e).r8, "iflag value");
  }
  void TrackerReset() override {}

  Mat4 mat(const Ev* e) {
    Mat4 m{};
    if (e) std::memcpy(&m, dump(rec, e->post, "m")->data.data(), 64);
    return m;
  }
  Vec3 ToLocal(uint32_t, const Vec3& world) override {
    const Ev* e = next("anim_tolocal");
    if (!e) return {};
    if (const ts::Dump* pt = dump(rec, e->pre, "pt")) {
      arg(bits(world.x), get<uint32_t>(pt, 0), "tolocal x");
      arg(bits(world.y), get<uint32_t>(pt, 4), "tolocal y");
      arg(bits(world.z), get<uint32_t>(pt, 8), "tolocal z");
    }
    const ts::Dump* o = dump(rec, e->post, "out");
    return {get<float>(o, 0), get<float>(o, 4), get<float>(o, 8)};
  }
  Mat4 JointA(uint32_t hash) override {
    const Ev* e = next("anim_joint_a");
    if (e) arg(hash, (uint32_t)R(e).r8, "joint_a hash");
    return mat(e);
  }
  Mat4 JointB(uint32_t hash) override {
    const Ev* e = next("anim_joint_b");
    if (e) arg(hash, (uint32_t)R(e).r8, "joint_b hash");
    return mat(e);
  }
  Mat4 JointAnim(uint32_t) override { return mat(next("anim_joint_anim")); }
  void ChestOffset(const Mat4& m) override {
    if (!chestHooked) return;
    const Ev* e = next("anim_chestoff");
    if (e && std::memcmp(&m, dump(rec, e->pre, "m")->data.data(), 64) != 0) fail("chest offset matrix");
  }
  bool WebAttach(uint32_t& line, uint32_t hand) override {
    const Ev* e = next("anim_webline");
    if (!e) return false;
    arg(hand, (uint32_t)R(e).r9, "webline hand");
    const ts::Dump* d = dump(rec, e->post, "line");
    line = d ? get<uint32_t>(d) : lineAfter;
    return (Rpost(e).rax & 0xff) != 0;
  }
  void WebSetEnd(uint32_t, uint32_t, const Vec3&) override {}
  void WebSetHand(uint32_t, uint32_t) override {}
  void WebHandChanged(uint32_t) override {}
  void WebTwoHand(uint32_t) override {}
  void WebGrip(uint32_t, float) override {}
};

// Inputs read by the drivers: from the call's own dumps, else the enclosing update call and the driver calls
// inside it.
struct Inputs {
  Mat4 xf{};
  SwingAnimIn in{};
};

Inputs inputs(const Session& s, const SwingAnimProc& proc, const std::vector<const ts::CallRecord*>& srcs) {
  auto find = [&](const char* label) -> const ts::Dump* {
    for (auto* r : srcs)
      if (const ts::Dump* d = dump(s.rec, r, label)) return d;
    return nullptr;
  };
  Inputs x;
  if (const ts::Dump* d = find("xform")) {
    std::memcpy(&x.xf, d->data.data(), 64);
    x.in.actorXf = &x.xf;
  }
  if (const ts::Dump* d = find("actor")) std::memcpy(&x.in.clock, d->data.data() + 0x90, sizeof x.in.clock);
  if (const ts::Dump* d = find("time")) x.in.gameTime = get<double>(d);
  if (const ts::Dump* d = find("time2")) x.in.gameTime2 = get<double>(d);
  if (const ts::Dump* d = find("hca0")) {
    x.in.graphA0 = get<uint8_t>(d, 0);
    x.in.graphA8 = get<uint8_t>(d, 8);
  }
  if (const ts::Dump* d = find("web")) x.in.webObj = get<uint64_t>(d) != 0;
  if (const ts::Dump* d = find("actor")) {
    // 0x28a8970: the handle's generation must match the slot's (actor+8); the slot is the hero's.
    uint32_t gen = (proc.phaseActorHandle >> 20) & 0x7ff;
    x.in.phaseActor = gen != 0 && get<uint16_t>(d, 8) == gen;
  }
  if (const ts::Dump* d = find("g81d8")) {
    x.in.leanDirect = get<uint8_t>(d, 0);
    x.in.leanPow = get<float>(d, 4);
    x.in.leanRampA = get<float>(d, 8);
  }
  return x;
}

void print_diff(const std::string& hook, uint64_t frame, const SwingAnimProc& got, std::span<const uint8_t> want) {
  const uint8_t* g = reinterpret_cast<const uint8_t*>(&got);
  int n = 0;
  for (size_t o = 0; o < sizeof(SwingAnimProc) && n < 8; o += 4) {
    if (std::memcmp(g + o, want.data() + o, 4) == 0) continue;
    float gf, wf;
    std::memcpy(&gf, g + o, 4);
    std::memcpy(&wf, want.data() + o, 4);
    uint32_t gu, wu;
    std::memcpy(&gu, g + o, 4);
    std::memcpy(&wu, want.data() + o, 4);
    std::fprintf(stderr, "  [%s] frame %llu +0x%zx: port %08x (%g), recorded %08x (%g)\n", hook.c_str(),
                 (unsigned long long)frame, o, gu, gf, wu, wf);
    n++;
  }
}

}  // namespace

int main(int, char** argv) {
  ts::set_game_mxcsr();
  std::vector<std::string> dirs;
  for (auto& d : ts::testset(argv[1], argv[2])) dirs.push_back(d);
  std::filesystem::path dev = std::filesystem::path(argv[1]) / "dev";
  if (std::filesystem::exists(dev))
    for (auto& e : std::filesystem::directory_iterator(dev))
      if (e.path().filename().string().rfind("anim", 0) == 0) dirs.push_back(e.path().string());

  const char* kHooks[] = {"anim_swing_hand", "anim_swing_phase", "anim_swing_request", "anim_swing_vars",
                          "anim_swing_flop", "anim_swing_bend",  "anim_swing_rate",    "anim_swing_web",
                          "anim_swing_update"};
  std::map<std::string, ts::Checker> chk;
  for (auto* h : kHooks) chk[h].name = h;

  for (auto& dir : dirs) {
    if (!std::filesystem::exists(dir + "/rec.bin")) continue;
    ts::Recording rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("anim_swing_update")) continue;
    std::printf("%s\n", dir.c_str());
    Session s(rec);
    for (auto* h : kHooks)
      if (h != std::string("anim_swing_update") && h != std::string("anim_swing_hand"))
        for (auto& c : rec.calls(h)) s.graphs.insert(c.pre_regs().r8);

    auto updates = rec.calls("anim_swing_update");
    std::vector<std::vector<const ts::CallRecord*>> drivers_in(updates.size());
    for (size_t u = 0; u < updates.size(); u++)
      for (size_t i = s.idx(updates[u].pre) + 1; i < s.idx(updates[u].post); i++) {
        const ts::CallRecord& r = rec.records[i];
        if (r.phase == 0 && r.tid == updates[u].pre->tid && is_driver(rec.hooks.at(r.hook)))
          drivers_in[u].push_back(&r);
      }
    auto enclosing = [&](const ts::CallRecord* r) -> int {
      for (size_t u = 0; u < updates.size(); u++)
        if (updates[u].pre->tid == r->tid && s.idx(updates[u].pre) <= s.idx(r) && s.idx(r) < s.idx(updates[u].post))
          return (int)u;
      return -1;
    };

    for (auto* hname : kHooks) {
      ts::Checker& ck = chk[hname];
      for (auto& c : rec.calls(hname)) {
        std::vector<const ts::CallRecord*> srcs{c.pre};
        int u = enclosing(c.pre);
        if (u >= 0) {
          srcs.push_back(updates[u].pre);
          for (auto* r : drivers_in[u]) srcs.push_back(r);
        }
        SwingAnimProc p;
        std::memcpy(&p, c.pre_dump("proc").data(), sizeof p);
        Inputs x = inputs(s, p, srcs);
        Replay env(rec, s.children(c.pre, c.post));
        env.lineAfter = ts::at<uint32_t>(c.post_dump("proc"), 0x10c);
        std::string h = hname;
        float dt = h == "anim_swing_hand" ? 0.0f : c.pre_regs().xmm_f(1);
        if (h == "anim_swing_update") SwingAnimUpdate(p, dt, x.in, env, env);
        else if (h == "anim_swing_hand") SwingHand(p, x.in, env);
        else if (h == "anim_swing_phase") SwingPhase(p, dt, x.in, env);
        else if (h == "anim_swing_request") SwingRequest(p, x.in, env, env);
        else if (h == "anim_swing_vars") SwingVars(p, dt, x.in, env, env);
        else if (h == "anim_swing_flop") SwingFlop(p, dt, env);
        else if (h == "anim_swing_bend") SwingBend(p, dt, env);
        else if (h == "anim_swing_rate") SwingRate(p, dt, env);
        else if (h == "anim_swing_web") SwingWeb(p, dt, x.in, env);
        if (env.err.empty() && env.i != env.ev.size()) env.fail("missing call " + env.ev[env.i].h->name);
        auto want = c.post_dump("proc");
        bool calls_ok = env.err.empty();
        ck.checked++;
        bool same = std::memcmp(&p, want.data(), sizeof p) == 0;
        if (!calls_ok || !same) {
          if (ck.failed++ < 6) {
            std::fprintf(stderr, "[%s] frame %llu mismatch%s%s\n", hname, (unsigned long long)c.frame,
                         calls_ok ? "" : ": ", env.err.c_str());
            print_diff(h, c.frame, p, want);
            std::fprintf(stderr, "  recorded calls:");
            for (auto& e : env.ev) std::fprintf(stderr, " %s", e.h->name.c_str() + 5);
            std::fprintf(stderr, "\n");
          }
        }
      }
    }
  }
  int rc = 0;
  for (auto* h : kHooks) rc |= chk[h].report();
  return rc;
}
