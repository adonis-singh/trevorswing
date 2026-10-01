// Differential test of the HeroButtonCache port (port/input/buttons.cpp), chained per cache over each session
// recorded with re/specs/abilities/buttons.spec. Every recorded slot update 0x10573b0 runs on the port's cache
// (the input state words answered from its 0x29df650 calls in order) and every Pressed, Down, Consume, Block and
// forced press between updates runs on it in recording order: results and the cache (the slots, last press,
// blocked list) are compared with the recording before and after each update. A cache is seeded from the
// recording at its first update and after a rebind (+0x2801 or a slot's hash differs from its bound hash).
#include <algorithm>
#include <map>
#include <optional>

#include "kids.h"
#include "msm2/buttons.h"

using namespace msm2;
using namespace msm2::input;

namespace {

struct Env final : ButtonCacheEnv {
  ab::Kids k;
  Env(const st::Node& c, const std::set<std::string>& names, ts::Checker& chk) : k(c, names, chk) {}
  std::span<const uint8_t> pre, post;
  std::optional<uint16_t> State(uint32_t i) override {
    const uint32_t s = 0x9d8 + i * 0x78;
    if (st::load<uint32_t>(pre, s + 0x38) != st::load<uint32_t>(post, s + 0x38)) throw 0;  // engine re-lookup
    if (!st::load<uint64_t>(pre, s + 0x30)) return std::nullopt;
    auto* n = k.take("bc_state");
    if (!n) throw 0;
    return st::load<uint16_t>(n->post_dump("out"));
  }
  bool ShareInput(uint32_t a, uint32_t b) override {
    auto* n = k.take("bc_share");
    if (!n) throw 0;
    k.u32(n, a, (uint32_t)n->pre_regs().rcx, "a");
    k.u32(n, b, (uint32_t)n->pre_regs().rdx, "b");
    return n->post_regs().rax & 0xff;
  }
};

// The regions the cache functions own: the slots and +0x27dc..+0x2808.
bool compare(ts::Checker& chk, const ButtonCache& c, std::span<const uint8_t> want, const char* what, uint64_t frame,
             int& prints) {
  bool ok = chk.eq_bytes({c.b + 0x9d8, 0x27d8 - 0x9d8}, want.subspan(0x9d8, 0x27d8 - 0x9d8), what, frame);
  ok &= chk.eq_bytes({c.b + 0x27dc, 0x2808 - 0x27dc}, want.subspan(0x27dc, 0x2808 - 0x27dc), what, frame);
  if (!ok && prints++ < 12)
    for (uint32_t o = 0x9d8; o < 0x2808; o++)
      if ((o < 0x27d8 || o >= 0x27dc) && c.b[o] != want[o])
        std::printf("  %s frame %llu +0x%x (slot %d +0x%x) got %02x want %02x\n", what, (unsigned long long)frame, o,
                    o < 0x27d8 ? int((o - 0x9d8) / 0x78) : -1, o < 0x27d8 ? (o - 0x9d8) % 0x78 : 0, c.b[o],
                    want[o]);
  return ok;
}

bool rebinding(std::span<const uint8_t> d) {
  if (d[0x2801]) return true;
  const uint32_t n = st::load<uint32_t>(d, 0x27e8);
  for (uint32_t i = 0; i < n; i++)
    if (st::load<uint32_t>(d, 0x9d8 + i * 0x78 + 0x20) != st::load<uint32_t>(d, 0x9d8 + i * 0x78 + 0x3c)) return true;
  return false;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"abilities_buttons"};
  const std::set<std::string> kKids = {"bc_state", "bc_share"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    const std::set<std::string> keep = {"bc_update",  "bc_state", "bc_pressed", "bc_down",
                                        "bc_consume", "bc_share", "bc_block",   "bc_force"};
    auto rec = ts::Recording::load(dir, keep);
    if (!rec.hook_by_name("bc_update")) {
      std::printf("%s: no button cache hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    st::Tree tree(rec, keep);
    ts::Checker chk{"abilities_buttons " + st::session_name(dir)};
    std::vector<const st::Node*> seq;
    for (const char* n : {"bc_update", "bc_pressed", "bc_down", "bc_consume", "bc_block", "bc_force"})
      for (auto* c : tree.calls(n)) seq.push_back(c);
    std::sort(seq.begin(), seq.end());  // tree nodes are stored in record order
    // The frame's time (0xc10e6f8) and setting byte 0xbb50cf8, from its update.
    std::map<uint64_t, std::pair<double, bool>> frameNow;
    for (auto* c : tree.calls("bc_update"))
      frameNow[c->frame] = {st::load<double>(c->pre_dump("clock"), 0x18), c->pre_dump("g50cfa")[0] != 0};
    std::map<uint64_t, ButtonCache> caches;
    std::map<std::string, int> n;
    int prints = 0;
    for (auto* c : seq) {
      const std::string& name = c->name();
      const auto& R = c->pre_regs();
      if (name == "bc_update") {
        auto pre = c->pre_dump("cache");
        auto post = c->post_dump("cache");
        auto clk = c->pre_dump("clock");
        if (c->pre_dump("g50cfa")[2]) std::abort();  // byte 0xbb50cfa: rebind every frame
        auto it = caches.find(R.rcx);
        if (it == caches.end() || rebinding(pre)) {
          n["seeded"]++;
          it = caches.insert_or_assign(R.rcx, ButtonCache{}).first;
          if (rebinding(pre)) {
            std::memcpy(it->second.b, post.data(), sizeof it->second.b);
            continue;
          }
        } else {
          compare(chk, it->second, pre, "before update", c->frame, prints);
        }
        ButtonCache& bc = it->second;
        std::memcpy(bc.b, pre.data(), sizeof bc.b);
        Env env(*c, kKids, chk);
        env.pre = pre;
        env.post = post;
        try {
          ButtonCacheUpdate(bc, st::load<double>(clk, 0x18), st::load<double>(clk, 0x20), env);
        } catch (int) {
          n["desynced"]++;
          std::memcpy(bc.b, post.data(), sizeof bc.b);
          continue;
        }
        env.k.done();
        compare(chk, bc, post, "update", c->frame, prints);
        n["updates"]++;
        continue;
      }
      auto it = caches.find(R.rcx);
      auto fn = frameNow.find(c->frame);
      if (it == caches.end() || fn == frameNow.end()) {
        n["unchecked " + name]++;
        continue;
      }
      ButtonCache& bc = it->second;
      const double now = fn->second.first;
      const uint32_t hash = uint32_t(R.rdx);
      if (name == "bc_pressed") {
        const bool got = ButtonPressed(bc, hash, R.xmm_f(2), R.r9 & 0xff, c->pre_dump("stk")[0x28] != 0, now);
        chk.eq_u32(got, c->post_regs().rax & 0xff, "pressed", c->frame);
      } else if (name == "bc_down") {
        chk.eq_u32(ButtonDown(bc, hash, R.r8 & 0xff), c->post_regs().rax & 0xff, "down", c->frame);
      } else if (name == "bc_consume") {
        Env env(*c, kKids, chk);
        try {
          ButtonConsume(bc, hash, R.xmm_f(2), uint32_t(R.r9), c->pre_dump("stk")[0x28] != 0, fn->second.second, now,
                        env);
        } catch (int) {
          n["desynced"]++;
          continue;
        }
        env.k.done();
      } else if (name == "bc_block") {
        ButtonBlock(bc, hash, R.r8 & 0xff);
      } else {
        ButtonForce(bc, hash, R.xmm_f(2), now);
      }
      n[name]++;
    }
    std::printf("%s:", st::session_name(dir).c_str());
    for (auto& [k, v] : n) std::printf(" %s %d,", k.c_str(), v);
    std::printf("\n");
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
