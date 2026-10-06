// Replay of the WAM graph runtime (port/wam, msm2/wam_graph.h) on recorded graph runs: for every 0xfca810 (wam_eval)
// the recorded context (+ the WAMUser and the melee config it points at, the hero and target actors) runs the graph
// snapshot (gta/plugin/tools/wam_graph.py); checked: the handler entries run (0x2bc5cb0, wam_node: the handler and the
// node's def id where the node has a runtime object), the candidates (the post `out` dump: count, each entry's
// required targets, targets and pass; the entries' nodes are the Action handlers in that order), the named insert
// stack and the CollisionFeature flag. One instance per session, as MSM2 keeps it.
// Usage: wam_graph_replay <recordings> <sessions file> <graph .twam>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>

#include "../common/recording.h"
#include "msm2/wam_graph.h"

using namespace msm2::wam;

namespace {

constexpr uint64_t kPeterGraph = 0x8e4a3f4bea4223ddull;  // spiderman_default.wam.nodegraph

uint32_t ActorHandle(std::span<const uint8_t> actor) {
  return (ts::at<uint16_t>(actor, 8) & 0x7ffu) << 20 | (ts::at<uint32_t>(actor, 0xc) & 0xfffffu);
}

struct RecordedWorld final : World {
  uint64_t hero = 0, target = 0;
  uint32_t heroHandle = 0, targetHandle = 0;
  std::map<uint32_t, std::vector<uint8_t>> moves;
  uint64_t ActorOf(uint32_t h) override {
    if (h && h == heroHandle) return hero;
    if (h && h == targetHandle) return target;
    return 0;
  }
  uint32_t HandleOf(uint64_t a) override {
    if (a == hero) return heroHandle;
    if (a == target) return targetHandle;
    throw std::runtime_error("replay: the handle of an unrecorded actor");
  }
  bool ActorPosition(uint64_t, float[3]) override { throw std::runtime_error("replay: actor positions are not recorded"); }
  const uint8_t* Move(uint32_t h) override {
    if (!h) return nullptr;
    auto it = moves.find(h);
    if (it == moves.end()) throw std::runtime_error("replay: an unrecorded move");
    return it->second.data();
  }
  bool TargetNearGround(uint64_t, float) override { throw std::runtime_error("replay: 0xfb5510 is not recorded"); }
  int32_t CharacterKind() override { throw std::runtime_error("replay: 0x1069280 is not recorded"); }
  bool HasItem(int64_t) override { throw std::runtime_error("replay: the inventory (0xfd8050) is not recorded"); }
  bool DriverExists(uint64_t, uint32_t) override { throw std::runtime_error("replay: the anim drivers (0x3258070) are not recorded"); }
};

// A pre dump that may be unreadable (a null fn table, no runtime node): empty then.
std::span<const uint8_t> PreOpt(const ts::Call& c, const char* label) {
  for (const ts::DumpDef& d : c.hook->dumps)
    if (d.phase == 0 && d.label == label)
      for (const ts::Dump& x : c.pre->dumps)
        if (x.id == d.id) return x.ok ? x.data : std::span<const uint8_t>{};
  return {};
}

std::vector<uint8_t> ReadFile(const std::string& p) {
  std::ifstream f(p, std::ios::binary);
  if (!f) throw std::runtime_error("cannot read " + p);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc != 4) {
    std::fprintf(stderr, "usage: wam_graph_replay <recordings> <sessions> <graph>\n");
    return 2;
  }
  ts::Checker k{"wam_graph_replay"};
  const Graph g(ReadFile(argv[3]), kPeterGraph);
  std::map<uint64_t, int32_t> nodeById;
  for (size_t i = 0; i < g.nodes.size(); ++i) nodeById[g.nodes[i].id] = int32_t(i);
  uint64_t runs = 0;
  for (const std::string& dir : ts::testset(argv[1], argv[2])) {
    const ts::Recording rec = ts::Recording::load(dir, {"wam_eval", "wam_node", "wam_movelook"});
    const auto evals = rec.calls("wam_eval");
    const auto nodes = rec.calls("wam_node");
    const auto looks = rec.calls("wam_movelook");
    RecordedWorld w;
    Instance in(g, w);
    size_t ni = 0, li = 0;
    for (const ts::Call& e : evals) {
      ++runs;
      Context ctx{};
      const auto c = e.pre_dump("ctx");
      std::memcpy(ctx.b, c.data(), sizeof ctx.b);
      const auto user = e.pre_dump("user");
      const auto cfg = e.pre_dump("cfg");
      std::vector<uint8_t> userImg(user.begin(), user.end()), cfgImg(cfg.begin(), cfg.end());
      ctx.at<const uint8_t*>(0x10) = userImg.data();
      ctx.at<const uint8_t*>(0x18) = cfgImg.data();
      w.hero = ctx.at<uint64_t>(0x00);
      w.target = ctx.at<uint64_t>(0x78);
      w.heroHandle = ActorHandle(e.pre_dump("heroact"));
      w.targetHandle = w.target ? ActorHandle(e.pre_dump("tgtact")) : 0;
      // The recorded handler entries inside this run, and the moves 0xfd79f0 looked up.
      std::vector<std::pair<uint32_t, uint64_t>> want;  // (handler rva, def id or 0)
      for (; ni < nodes.size() && nodes[ni].pre < e.pre; ++ni) {}
      for (; ni < nodes.size() && nodes[ni].pre < e.post; ++ni) {
        const ts::Call& n = nodes[ni];
        const auto fns = PreOpt(n, "fns");
        const uint64_t fn = fns.empty() ? 0 : ts::at<uint64_t>(fns, 0) ? ts::at<uint64_t>(fns, 0) : ts::at<uint64_t>(fns, 8);
        uint64_t id = 0;
        const auto nd = PreOpt(n, "node");
        const auto df = PreOpt(n, "def");
        if (nd.size() >= 0x20 && df.size() >= 0x10) id = ts::at<uint64_t>(df, 8);
        want.emplace_back(fn ? uint32_t(fn - rec.image_base) : 0u, id);
      }
      for (; li < looks.size() && looks[li].pre < e.pre; ++li) {}
      for (; li < looks.size() && looks[li].pre < e.post; ++li) {
        const uint32_t h = ts::at<uint32_t>(looks[li].pre_dump("h"), 0);
        if (looks[li].post_regs().rax) w.moves[h].assign(looks[li].post_dump("mv").begin(), looks[li].post_dump("mv").end());
      }
      Candidates out{};
      std::vector<Instance::Step> got;
      in.trace = &got;
      in.Run(ctx, out);
      in.trace = nullptr;
      k.eq_u32(uint32_t(got.size()), uint32_t(want.size()), "handler entries run", e.frame);
      for (size_t i = 0; i < got.size() && i < want.size(); ++i) {
        k.eq_u32(got[i].fn, want[i].first, "handler", e.frame);
        if (want[i].second) k.eq_u32(uint32_t(g.nodes[got[i].node].id >> 32), uint32_t(want[i].second >> 32), "handler node", e.frame);
      }
      const auto o = e.post_dump("out");
      k.eq_u32(uint32_t(out.count), ts::at<uint32_t>(o, 0x200), "candidates", e.frame);
      // (The entries' nodes are the Action nodes in the order the handler sequence above ran them.)
      for (int32_t i = 0; i < out.count && i < ts::at<int32_t>(o, 0x200); ++i) {        k.eq_u32(out.entry[i].required, ts::at<uint32_t>(o, 0x20 * size_t(i) + 0x08), "candidate required", e.frame);
        k.eq_u32(out.entry[i].targetCount, ts::at<uint32_t>(o, 0x20 * size_t(i) + 0x14), "candidate targets", e.frame);
        k.eq_u32(out.entry[i].pass, ts::at<uint32_t>(o, 0x20 * size_t(i) + 0x18), "candidate pass", e.frame);
      }
      k.eq_u32(uint32_t(out.insertCount), ts::at<uint32_t>(o, 0x248), "inserts", e.frame);
    }
  }
  std::printf("wam_graph_replay: %llu graph runs\n", (unsigned long long)runs);
  return k.report();
}
