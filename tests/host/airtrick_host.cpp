// The host's air trick part (gta/plugin/src/msm2host/airtrick.cpp) over every recorded HeroStateAirTrick2: from each
// processor OnEnter 0x12c2680 to its last frame, the host's trick fields (+0x49c..+0x4e3) are carried from call to
// call and must equal the recorded processor after the OnEnter's trick direction and clips, and after each frame's
// trick direction 0x12c3750 and clips 0x12c3350 in the batch 0x12c2840. Before each call the jump part (+0x0..+0x498,
// HeroStateJump's) is the recorded one. The host reads the trick input from TM fields set from the recording (+0xaf8
// and +0xb00 from the last HTM input update 0x113d250, +0x7d4 / +0x760 / +0x740 from the accessor answers); the anim
// graph answers from the recording. The trick clips' anim events (0x12c3060 / 0x12c3020 / 0x12c2ff0) go to the host
// as recorded, and the trick fields and +0x475 must equal the recorded processor after each. Sessions recorded
// without the event hooks are skipped. Also: the selected hero's installed config and global snapshot type id
// against every recorded config and transition type. Never use Miles' chains for a Peter recording.
//
//   airtrick_host <recordings> <testset> <.tstrick>
#include <algorithm>
#include <cstring>
#include <set>
#include "msm2/hero_tricks.h"

#include "../abilities/kids.h"
#include "airtrick.h"

using namespace msm2;
using namespace msm2::abilities;
using ab::Kids;

namespace {

const std::set<std::string> kClipKids = {"at_comp", "at_anim", "at_ent", "at_range", "at_done", "at_animok",
                                         "at_override", "at_animvar", "at_reward"};

// Anim callees of a 0x12c3350 call with its 0x12c30d0 calls replaced by their own callees. The reward component
// lookup 0x29bd7b0 and the reward 0x1163d30 are left out: the host does not host them.
std::vector<const st::Node*> anim_kids(const st::Node& c) {
  std::vector<const st::Node*> out;
  auto add = [&](const st::Node* q) {
    if (kClipKids.count(q->name()) && q->name() != "at_comp" && q->name() != "at_reward") out.push_back(q);
  };
  for (auto* q : c.kids) {
    if (q->name() == "at_ctrick")
      for (auto* r : q->kids) add(r);
    else
      add(q);
  }
  return out;
}

// Recorded anim answers of one 0x12c3350 call.
struct Anim final : msm2host::TrickAnim {
  Kids& k;
  bool graph;
  int rates = 0;
  Anim(Kids& k, bool graph) : k(k), graph(graph) {}
  bool hasGraph() override { return graph; }
  uint32_t request(uint32_t clip) override {
    auto* q = k.take("at_anim");
    if (!q) return 0;
    k.u32(q, clip, (uint32_t)q->pre_regs().r8, "clip");
    return st::load<uint32_t>(q->post_dump("out"));
  }
  uint64_t entity(uint32_t handle) override {
    auto* q = k.take("at_ent");
    if (!q) return 0;
    k.u32(q, handle, (uint32_t)q->pre_regs().rdx, "handle");
    return q->post_regs().rax;
  }
  float range(uint64_t entity, uint32_t key) override {
    auto* q = k.take("at_range");
    if (!q) return 0.0f;
    k.u32(q, (uint32_t)entity, (uint32_t)q->pre_regs().rdx, "entity");
    k.u32(q, key, (uint32_t)q->pre_regs().r8, "key");
    return q->post_regs().xmm_f(0);
  }
  bool clipDone() override {
    auto* q = k.take("at_done");
    return q && (q->post_regs().rax & 0xff);
  }
  bool clipValid(uint32_t clip) override {
    auto* q = k.take("at_animok");
    if (!q) return false;
    k.u32(q, clip, (uint32_t)q->pre_regs().rdx, "clip");
    return q->post_regs().rax & 0xff;
  }
  uint32_t overrideClip(int32_t trick) override {
    auto* q = k.take("at_override");
    if (!q) return 0;
    k.u32(q, (uint32_t)trick, (uint32_t)q->pre_regs().rdx, "trick");
    return (uint32_t)q->post_regs().rax;
  }
  void setClipVar(uint32_t value) override {
    auto* q = k.take("at_animvar");
    if (!q) return;
    k.u32(q, kTrickClipVar, (uint32_t)q->pre_regs().rdx, "variable");
    k.u32(q, value, (uint32_t)q->pre_regs().r8, "value");
  }
  void setRate(float) override { rates++; }
  void finish() { k.done(); }
};

// FNV-1a over the clip name hashes the trick code reads from each chain.
uint32_t clipHash(const HeroTrickConfig& c) {
  uint32_t h = 0x811c9dc5;
  auto add = [&](uint32_t v) {
    for (int i = 0; i < 4; i++) h = (h ^ ((v >> (8 * i)) & 0xff)) * 0x01000193;
  };
  for (const TrickModeData* m : {&c.up, &c.down, &c.left, &c.right, &c.reverseFall, &c.fastFall}) {
    add(m->intoPose);
    add(m->pose);
    for (const TrickModeData::Trick* t : {&m->up, &m->down, &m->left, &m->right}) {
      add(t->name);
      add(t->loop);
    }
  }
  return h;
}

template <class T>
void tmPut(state::TransitionManager& tm, uint32_t off, const T& v) {
  std::memcpy(reinterpret_cast<uint8_t*>(&tm) + off, &v, sizeof v);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) return 2;
  ts::set_game_mxcsr();
  const msm2::assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  st::SessionChecks all{"airtrick_host"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    const auto config = LoadHeroTrickConfig(archives, ts::session_hero(dir));
    const auto tun = msm2host::loadTrickTuning(argv[3], &config);
    auto rec = ts::Recording::load(dir, {"at_input", "at_tm", "at_penter", "at_dir", "at_trickon", "at_stickmag",
                                         "at_stick", "at_cam", "at_jstate", "at_chain", "at_ctrick", "at_override",
                                         "at_animok", "at_comp", "at_anim", "at_ent", "at_range", "at_done",
                                         "at_reward", "at_animvar", "at_evon", "at_evoff", "at_evfall",
                                         "at_evsupp"});
    if (!rec.hook_by_name("at_evon")) {
      std::printf("%s: recorded without the air trick event hooks, skipped\n", dir.c_str());
      continue;
    }
    st::Tree tree(rec);
    ts::Checker chk{"airtrick_host " + st::session_name(dir)};
    msm2host::HostAirTrick host(*tun);

    for (auto* c : tree.calls("at_tm"))
      chk.eq_u32(tun->typeId, st::load<uint32_t>(c->pre_dump("tid")), "snapshot type id", c->frame);
    for (auto* c : tree.calls("at_chain")) {
      const auto cfg = st::load<HeroTrickConfig>(c->pre_dump("cfg"));
      chk.eq_u32(clipHash(tun->cfg), clipHash(cfg), "snapshot HeroTrickConfig clip names", c->frame);
    }

    // Calls in recorded order: processor OnEnters and the batch's direction / clips (not those inside an OnEnter).
    std::set<const st::Node*> inEnter, nested;
    for (auto* c : tree.calls("at_penter"))
      for (auto* q : c->kids) inEnter.insert(q);
    auto under = [&](auto&& self, const st::Node* c) -> void {
      for (auto* q : c->kids) {
        nested.insert(q);
        self(self, q);
      }
    };
    for (const char* n : {"at_penter", "at_dir", "at_chain"})
      for (auto* c : tree.calls(n)) under(under, c);
    std::vector<const st::Node*> seq;
    for (const char* n : {"at_penter", "at_dir", "at_chain", "at_input"})
      for (auto* c : tree.calls(n))
        if (!inEnter.count(c)) seq.push_back(c);
    for (const char* n : {"at_evon", "at_evoff", "at_evfall"})
      for (auto* c : tree.calls(n)) {
        if (nested.count(c)) chk.eq_u32(0, 1, (std::string(n) + " inside a trick call").c_str(), c->frame);
        else seq.push_back(c);
      }
    std::sort(seq.begin(), seq.end(), [](auto* a, auto* b) { return a->pre < b->pre; });  // records in recorded order

    alignas(16) uint8_t img[sizeof(AirTrickProcessor)];
    state::TransitionManager tm;
    std::memset(&tm, 0, sizeof tm);
    uint64_t live = 0, recCfg = 0;
    const uint64_t hostCfg = reinterpret_cast<uint64_t>(&tun->cfg);
    int nEnter = 0, nFrame = 0, nRates = 0, nEvent = 0, nEventChanged = 0, nEventAfter = 0, nEventBefore = 0;
    uint64_t lastTrickFrame = ~0ull;
    std::set<uint64_t> trickFrames;
    for (auto* c : seq)
      if (c->name() == "at_chain" || c->name() == "at_penter") trickFrames.insert(c->frame);
    const st::Node* pendingDir = nullptr;

    // TM fields from the direction call's accessor answers.
    auto setInput = [&](const st::Node& d) {
      for (auto* q : d.kids) {
        if (q->name() == "at_stickmag") tm.f7d4 = q->post_regs().xmm_f(0);
        if (q->name() == "at_stick") tmPut(tm, 0x760, st::load<Vec3>(q->post_dump("out")));
        if (q->name() == "at_cam") tmPut(tm, 0x740, st::load<Vec3>(q->post_dump("out")));
      }
    };
    auto jumpState = [](const st::Node& d) {
      for (auto* q : d.kids)
        if (q->name() == "at_jstate") return (uint32_t)q->post_regs().rax;
      return 0u;
    };
    auto frameOf = [](const st::Node& chain, uint32_t js) {
      auto clk = chain.pre_dump("clock");
      return msm2host::TrickFrame{st::load<double>(clk, 0), st::load<double>(clk, 8), st::load<double>(clk, 0x18), js};
    };
    // The host's trick fields against a recorded processor, config addresses in the recording's terms; Activate
    // 0x12c23f0 leaves +0x49f (the phase StateValue's pad byte), +0x4bc..+0x4bf and +0x4e3..+0x4e7 unwritten.
    auto compare = [&](std::span<const uint8_t> want, const char* what, uint64_t frame) {
      AirTrickProcessor p;
      std::memcpy(&p, img, sizeof p);
      if (p.cfg == hostCfg) p.cfg = recCfg;
      if (p.chain) p.chain = p.chain - hostCfg + recCfg;
      uint8_t got[0x4e8], exp[0x4e8];
      std::memcpy(got, &p, sizeof got);
      std::memcpy(exp, want.data(), sizeof exp);
      for (uint8_t* b : {got, exp}) {
        b[0x49f] = 0;
        std::memset(b + 0x4bc, 0, 4);
        std::memset(b + 0x4e3, 0, 5);
      }
      chk.eq_bytes({got + 0x49c, 0x4e8 - 0x49c}, {exp + 0x49c, 0x4e8 - 0x49c}, what, frame);
    };

    for (auto* c : seq) {
      const std::string& n = c->name();
      if (n == "at_input") {
        auto t = c->post_dump("trick");
        tmPut(tm, 0xaf8, st::load<float>(t, 0));
        tmPut(tm, 0xb00, t[8]);
        continue;
      }
      if (n == "at_penter") {
        const st::Node *d = nullptr, *ch = nullptr;
        for (auto* q : c->kids) {
          if (q->name() == "at_dir" && !d) d = q;
          if (q->name() == "at_chain" && !ch) ch = q;
        }
        if (!d || !ch) {
          chk.eq_u32(0, 1, "processor OnEnter without direction and clips", c->frame);
          continue;
        }
        live = c->pre_regs().rcx;
        recCfg = st::load<uint64_t>(c->post_dump("this"), offsetof(AirTrickProcessor, cfg));
        std::memset(img, 0xcd, sizeof img);
        std::memcpy(img, d->pre_dump("this").data(), 0x498);
        setInput(*d);
        Kids k(*ch, kClipKids, chk);
        k.list = anim_kids(*ch);
        Anim anim(k, st::load<uint64_t>(ch->pre_dump("gptr")) != 0);
        host.enterProcessor(img, st::load<AirTrickData>(c->pre_dump("td")), tm, frameOf(*ch, jumpState(*d)), anim);
        anim.finish();
        compare(c->post_dump("this"), "processor OnEnter trick fields", c->frame);
        lastTrickFrame = c->frame;
        nEnter++;
        continue;
      }
      if (c->pre_regs().rcx != live) {
        chk.eq_u32(0, 1, "batch call on a processor without a recorded OnEnter", c->frame);
        continue;
      }
      if (n == "at_evon" || n == "at_evoff" || n == "at_evfall") {
        const auto ev = c->dump(0, "ev");
        if (!ev) {  // 0x12c2ff0 with a null event does nothing
          chk.eq_bytes(c->pre_dump("this"), c->post_dump("this"), "null event processor", c->frame);
          continue;
        }
        bool suppressed = false;
        for (auto* q : c->kids)
          if (q->name() == "at_evsupp") suppressed = q->post_regs().rax & 0xff;
        std::memcpy(img, c->pre_dump("this").data(), 0x498);
        const auto kind = n == "at_evon"    ? msm2host::TrickEventKind::TransitionOn
                          : n == "at_evoff" ? msm2host::TrickEventKind::TransitionOff
                                            : msm2host::TrickEventKind::SetToFall;
        msm2host::TrickFrame f{};
        if (kind != msm2host::TrickEventKind::SetToFall) {
          auto clk = c->pre_dump("clock");
          f = {st::load<double>(clk, 0), st::load<double>(clk, 8), st::load<double>(clk, 0x18), 0};
        }
        uint8_t before[0x4e8];
        std::memcpy(before, img, sizeof before);
        host.event(img, kind, {suppressed, st::load<uint32_t>(*ev, 0x144), (*ev)[0x148]}, f);
        nEventChanged += std::memcmp(before, img, sizeof before) != 0;
        chk.eq_u32(img[0x475], c->post_dump("this")[0x475], "event processor +0x475", c->frame);
        compare(c->post_dump("this"), "event trick fields", c->frame);
        nEventAfter += c->frame == lastTrickFrame;
        nEventBefore += c->frame != lastTrickFrame && trickFrames.count(c->frame);
        nEvent++;
        continue;
      }
      if (n == "at_dir") {
        pendingDir = c;
        continue;
      }
      if (!pendingDir) {
        chk.eq_u32(0, 1, "clips without a direction call before them", c->frame);
        continue;
      }
      const st::Node& d = *pendingDir;
      pendingDir = nullptr;
      std::memcpy(img, d.pre_dump("this").data(), 0x498);
      setInput(d);
      const auto f = frameOf(*c, jumpState(d));
      float dtScale;
      std::memcpy(&dtScale, img + 0x18, 4);
      chk.eq_f32((float)f.frameDt * dtScale, d.pre_regs().xmm_f(1), "batch dt * +0x18", c->frame);
      Kids k(*c, kClipKids, chk);
      k.list = anim_kids(*c);
      Anim anim(k, st::load<uint64_t>(c->pre_dump("gptr")) != 0);
      host.frame(img, tm, f, anim);
      anim.finish();
      compare(c->post_dump("this"), "frame trick fields", c->frame);
      lastTrickFrame = c->frame;
      nRates += anim.rates;
      nFrame++;
    }
    std::printf("%s: %d processor OnEnter, %d frames (%d pose rate sets), %d anim events (%d changed the processor, "
                "%d after and %d before the same frame's trick update)\n",
                st::session_name(dir).c_str(), nEnter, nFrame, nRates, nEvent, nEventChanged, nEventAfter, nEventBefore);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
