// Replay of the bot react graph (port/bot/react_graph.cpp, msm2/bot_react.h) on recorded react graph runs: every
// DamageIncoming (0x4c7390, rg_inc), DamageImpact (0x4c76e0, rg_imp) and reaction output (0x4c88f0, rg_out, with the
// plug lookup 0x45b580 before it, takes with react6.spec) run of a bot on the hunter's graph (a bot that
// queued a node of it) runs the port on the recorded context. The world calls the run made (move lookups 0xfbe2c0 with
// the move images, the special react 0xbe08d0, custom data checks 0x3426850 and reads 0x3426610) are its script: the
// port's ReactWorld calls must come in the same order with the same arguments and get the recorded answers. Checked:
// the handler entries run (0x2bc5cb0: the handler; its owner dump is no def for the react nodes, so not the node), every
// world call before the selection 0x4c9c90 consumed, the candidates (the post context +0x8d8: node id, data, pass; the count +0xbd8).
// Usage: bot_react_replay <recordings> <sessions file> <graph .twam>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "../common/recording.h"
#include "msm2/bot_react.h"

using namespace msm2;
using msm2::bot::ReactContext;

namespace {

constexpr uint64_t kHunterGraph = 0x8354eb3574d2f8fcull;  // Enm_kraven_melee_reacts.botreact.nodegraph
constexpr uint32_t kCdMove = 0xf74cf9d6u;

// One world call inside a recorded run, in call order.
struct WorldCall {
  enum Kind { kMove, kSpecial, kCdHas, kCdRead } kind;
  const ts::Call* call;
};

struct ScriptWorld final : bot::ReactWorld {
  std::vector<WorldCall> script;
  size_t next = 0;
  uint64_t frame = 0;
  std::vector<std::unique_ptr<uint8_t[]>> images;  // move images (+0x90 pointing at the recorded +0x90 object)
  const WorldCall& Pop(WorldCall::Kind k, const char* what) {
    if (next >= script.size()) throw std::runtime_error(std::string("replay: an unrecorded world call: ") + what);
    const WorldCall& c = script[next++];
    if (c.kind != k) throw std::runtime_error(std::string("replay: the world call out of order: ") + what);
    return c;
  }
  const uint8_t* Image(const ts::Call& c) {
    if (!c.post_regs().rax) return nullptr;
    const auto mv = c.post_dump("mv");
    auto img = std::make_unique<uint8_t[]>(mv.size() + 0x40);
    std::memcpy(img.get(), mv.data(), mv.size());
    const auto mvc = c.post_dump("mvc");
    std::memcpy(img.get() + mv.size(), mvc.data(), mvc.size());
    const uint8_t* p = img.get() + mv.size();
    std::memcpy(img.get() + 0x90, &p, 8);
    images.push_back(std::move(img));
    return images.back().get();
  }
  const uint8_t* PacketMove(const ReactContext&) override {
    const WorldCall& r = Pop(WorldCall::kCdRead, "PacketMove (0x3426610)");
    if (uint32_t(r.call->pre_regs().r9) != kCdMove) throw std::runtime_error("replay: PacketMove read another custom data");
    const uint32_t h = (r.call->post_regs().rax & 0xff) ? ts::at<uint32_t>(r.call->post_dump("out"), 0) : 0u;
    // 0xfbe2c0 takes the handle by pointer: the read's out word.
    const WorldCall& m = Pop(WorldCall::kMove, "PacketMove (0xfbe2c0)");
    if (m.call->pre_regs().rcx != r.call->pre_regs().rcx) throw std::runtime_error("replay: PacketMove looked up another move");
    (void)h;
    return Image(*m.call);
  }
  // The context's move handles (0xfbe2c0 by pointer into the context): the recorded lookup's answer.
  const uint8_t* Move(uint32_t) override { return Image(*Pop(WorldCall::kMove, "Move (0xfbe2c0)").call); }
  bool SpecialMatches(uint32_t, const uint8_t*) override { throw std::runtime_error("replay: 0x3f8a10 is not recorded"); }
  int32_t SpecialReact(const ReactContext&) override {
    return int32_t(Pop(WorldCall::kSpecial, "SpecialReact (0xbe08d0)").call->post_regs().rax);
  }
  bool CustomData(const ReactContext&, uint32_t hash) override {
    const WorldCall& c = Pop(WorldCall::kCdHas, "CustomData (0x3426850)");
    if (uint32_t(c.call->pre_regs().rdx) != hash) throw std::runtime_error("replay: CustomData asked for another hash");
    return (c.call->post_regs().rax & 0xff) != 0;
  }
  bool HeroHasItem(int64_t) override { throw std::runtime_error("replay: the inventory is not recorded"); }
  bool GuestWaiting(const ReactContext&) override { throw std::runtime_error("replay: 0x36a0db0 is not recorded"); }
  void ResetHitCount(const ReactContext&) override { throw std::runtime_error("replay: 0x693620 is not recorded"); }
  float Now() override { throw std::runtime_error("replay: the game clock is not recorded"); }
};

std::vector<uint8_t> ReadFile(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) throw std::runtime_error("cannot read " + p);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

// A pre dump that may be unreadable (a null fn table, no runtime node): empty then.
std::span<const uint8_t> PreOpt(const ts::Call& c, const char* label) {
  for (const ts::DumpDef& d : c.hook->dumps)
    if (d.phase == 0 && d.label == label)
      for (const ts::Dump& x : c.pre->dumps)
        if (x.id == d.id) return x.ok ? x.data : std::span<const uint8_t>{};
  return {};
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc != 4) {
    std::fprintf(stderr, "usage: bot_react_replay <recordings> <sessions> <graph>\n");
    return 2;
  }
  ts::Checker k{"bot_react_replay"};
  const wam::Graph g(ReadFile(argv[3]), kHunterGraph);
  std::set<uint64_t> ids;
  for (const wam::GraphNode& n : g.nodes) ids.insert(n.id);
  bot::ReactGraph graph(g);
  uint64_t runs = 0;
  for (const std::string& dir : ts::testset(argv[1], argv[2])) {
    const ts::Recording rec = ts::Recording::load(
        dir, {"rg_inc", "rg_imp", "rg_node_inc", "rg_node_imp", "rw_move_inc", "rw_move_imp", "rw_special_inc",
              "rw_special_imp", "rw_cdhas_inc", "rw_cdhas_imp", "rw_cdread_inc", "rw_cdread_imp", "rg_sel_inc", "rg_sel_imp",
              "rg_out", "rg_plug", "rg_node_out", "rw_move_out", "rw_special_out", "rw_cdhas_out", "rw_cdread_out", "rg_sel_out"});
    for (const char* par : {"inc", "imp", "out"}) {
      const std::string P = par;
      // Output runs need react6.spec (rg_out 0x4c88f0 with rg_plug); earlier takes have none.
      if (!rec.hook_by_name("rg_" + P) || (P == "out" && !rec.hook_by_name("rg_plug"))) continue;
      const auto rgs = rec.calls("rg_" + P);
      const auto nodes = rec.calls("rg_node_" + P);
      const auto sels = rec.hook_by_name("rg_sel_" + P) ? rec.calls("rg_sel_" + P) : std::vector<ts::Call>{};
      const auto looks = P == "out" ? rec.calls("rg_plug") : std::vector<ts::Call>{};
      std::vector<WorldCall> world;
      std::vector<std::vector<ts::Call>> keep;
      keep.reserve(4);
      for (const auto& [kind, name] : std::vector<std::pair<WorldCall::Kind, std::string>>{
               {WorldCall::kMove, "rw_move_"}, {WorldCall::kSpecial, "rw_special_"}, {WorldCall::kCdHas, "rw_cdhas_"},
               {WorldCall::kCdRead, "rw_cdread_"}}) {
        keep.push_back(rec.calls(name + P));
        for (const ts::Call& c : keep.back()) world.push_back({kind, &c});
      }
      std::sort(world.begin(), world.end(), [](const WorldCall& a, const WorldCall& b) { return a.call->pre < b.call->pre; });
      // The hunter's bots: those whose runs queued a node of its graph.
      std::set<uint32_t> hunters;
      for (const ts::Call& r : rgs) {
        const auto post = r.post_dump("ctx");
        for (int32_t i = 0; i < ts::at<int32_t>(post, ReactContext::kCandidateCount); ++i)
          if (ids.count(ts::at<uint64_t>(post, ReactContext::kCandidates + 0x18 * size_t(i))))
            hunters.insert(ts::at<uint32_t>(post, ReactContext::kBot));
      }
      size_t ni = 0, wi = 0, si = 0;
      for (const ts::Call& r : rgs) {
        // An output run's context is the one vf12 rebuilds inside it: its post image (the run writes only the candidates).
        const auto pre = P == "out" ? r.post_dump("ctx") : r.pre_dump("ctx");
        std::vector<std::pair<uint32_t, uint64_t>> want;
        for (; ni < nodes.size() && nodes[ni].pre < r.pre; ++ni) {}
        const size_t firstNode = ni;
        for (; ni < nodes.size() && nodes[ni].pre < r.post; ++ni) {
          const auto fns = PreOpt(nodes[ni], "fns");
          const uint64_t fn = fns.empty() ? 0 : ts::at<uint64_t>(fns, 0) ? ts::at<uint64_t>(fns, 0) : ts::at<uint64_t>(fns, 8);
          const auto nd = PreOpt(nodes[ni], "node");
          const auto df = PreOpt(nodes[ni], "def");
          want.emplace_back(fn ? uint32_t(fn - rec.image_base) : 0u, nd.size() >= 0x20 && df.size() >= 0x10 ? ts::at<uint64_t>(df, 8) : 0);
        }
        ScriptWorld w;
        w.frame = r.frame;
        // An output run rebuilds its context first (vf12 reads the packet): its world calls count from its first handler.
        const ts::CallRecord* begin = r.pre;
        if (P == "out" && firstNode < ni) begin = nodes[firstNode].pre;
        for (; wi < world.size() && world[wi].call->pre < begin; ++wi) {}
        // The run's world calls up to its selection 0x4c9c90 (which makes its own after the handlers).
        for (; si < sels.size() && sels[si].pre < r.pre; ++si) {}
        const ts::CallRecord* end = si < sels.size() && sels[si].pre < r.post ? sels[si].pre : r.post;
        for (; wi < world.size() && world[wi].call->pre < end; ++wi) w.script.push_back(world[wi]);
        for (; wi < world.size() && world[wi].call->pre < r.post; ++wi) {}
        if (!hunters.count(ts::at<uint32_t>(pre, ReactContext::kBot))) continue;
        ++runs;
        auto ctx = std::make_unique<ReactContext>();
        std::memcpy(ctx->b, pre.data(), sizeof ctx->b);
        try {
          if (P == "imp") {
            graph.Impact(*ctx, w);
          } else if (P == "inc") {
            graph.Incoming(*ctx, w);
          } else {
            // The fired plug: the last 0x45b580 lookup (its plug's id) before the run.
            const ts::Call* lk = nullptr;
            for (const ts::Call& l : looks)
              if (l.pre < r.pre) lk = &l;
            if (!lk) throw std::runtime_error("replay: an outputs run without its plug lookup");
            graph.Output(ts::at<uint64_t>(lk->pre_dump("plug"), 8), *ctx, w);
          }
        } catch (const std::exception& e) {
          std::printf("frame %llu rg_%s: %s\n", (unsigned long long)r.frame, par, e.what());
          k.eq_u32(1, 0, "run completed", r.frame);
          continue;
        }
        const auto& got = graph.trace;
        static int shown = 0;
        bool same = got.size() == want.size();
        for (size_t i = 0; same && i < got.size(); ++i) same = got[i].fn == want[i].first;
        if (!same && shown++ < 3) {
          std::printf("frame %llu rg_%s handler sequences (port | MSM2):\n", (unsigned long long)r.frame, par);
          for (size_t i = 0; i < std::max(got.size(), want.size()); ++i)
            std::printf("  %3zu  %8x %-6d | %8x\n", i, i < got.size() ? got[i].fn : 0u, i < got.size() ? got[i].node : -1,
                        i < want.size() ? want[i].first : 0u);
        }
        k.eq_u32(uint32_t(got.size()), uint32_t(want.size()), "handler entries run", r.frame);
        for (size_t i = 0; i < got.size() && i < want.size(); ++i) {
          k.eq_u32(got[i].fn, want[i].first, "handler", r.frame);
        }
        k.eq_u32(uint32_t(w.next), uint32_t(w.script.size()), "world calls consumed", r.frame);
        const auto post = r.post_dump("ctx");
        const int32_t n = ts::at<int32_t>(post, ReactContext::kCandidateCount);
        k.eq_u32(uint32_t(ctx->at<int32_t>(ReactContext::kCandidateCount)), uint32_t(n), "candidates", r.frame);
        for (int32_t i = 0; i < n && i < ctx->at<int32_t>(ReactContext::kCandidateCount); ++i)
          k.eq_bytes({ctx->b + ReactContext::kCandidates + 0x18 * size_t(i), 0x18},
                     post.subspan(ReactContext::kCandidates + 0x18 * size_t(i), 0x18), "candidate", r.frame);
      }
    }
  }
  std::printf("%llu hunter runs\n", (unsigned long long)runs);
  if (!runs) throw std::runtime_error("replay: no hunter runs");
  return k.report();
}
