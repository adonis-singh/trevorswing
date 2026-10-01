// GTA host input (gta/plugin/src/msm2host/tminput.{h,cpp}), built for Linux and chained over each recorded
// session: one HostTmInput, started from the input snapshot (tools/buttons_tuning.py), gets the recorded pad of every
// frame (frame() at the frame's slot update 0x10573b0, or at its HTM input update 0x113d250 when the session has no
// button cache hooks) and runs every recorded 0x113d250 on the TM from the recording. The axes, the stick magnitude
// and world direction, the camera stick, the button cache and its queries, the settings and the update are the
// host's own; the hero state the input does not own (TmInputHost: camera rows, up, macro flags, lock mask, gate,
// wingsuit test, ability busy, mover mode) comes from the recording. Pressed, Down, Consume, Block and forced presses
// made outside 0x113d250 run on the host cache in recording order (results compared). Compared: the TM after every
// update and, with the button cache hooks, the cache after every slot update. The cache's last pressed slot and its
// time (+0x27dc, +0x27e0), which only the slot update writes and no input code reads, start from the first recorded
// update's pre-state: until the first press MSM2 holds slot -1 and an unset time there. Reads
// <recordings>/../gta/tuning/buttons.tbc.
#include <algorithm>
#include <filesystem>
#include <map>
#include <vector>

#include "kids.h"
#include "tminput.h"

using namespace msm2;
using namespace msm2host;
namespace mst = msm2::state;

namespace {

const std::set<std::string> kKids = {"ti_lock", "ti_gate", "ww_intest", "ti_busy", "ti_mode"};

// The first sw_cam below a node, depth first.
const st::Node* find_cam(const st::Node& n) {
  for (auto* k : n.kids) {
    if (k->name() == "sw_cam") return k;
    if (auto* c = find_cam(*k)) return c;
  }
  return nullptr;
}

struct Host final : TmInputHost {
  const st::Node& c;
  uint64_t img;
  ab::Kids k;
  std::vector<const st::Node*> cams;
  size_t cam = 0;
  int locks = 0;
  Host(const st::Node& c, uint64_t img, ts::Checker& chk) : c(c), img(img), k(c, kKids, chk) {
    for (auto* n : c.kids)
      if (n->name() == "ti_swd")
        if (auto* m = find_cam(*n)) cams.push_back(m);
  }
  const st::Node* take(const char* name) {
    auto* n = k.take(name);
    if (!n) throw 0;
    return n;
  }
  Mat3 camera() override {
    if (cam >= cams.size()) throw 0;
    return st::load<Mat3>(cams[cam++]->post_dump("m"));
  }
  Vec3 up() override { return st::load<Vec3>(c.pre_dump("up")); }
  uint32_t macroFlags() override { return st::load<uint32_t>(c.pre_dump("macro"), 0x4c); }
  bool macroF82() override { return st::load<uint8_t>(c.pre_dump("macro"), 0x82) != 0; }
  void lockMask(uint32_t out[4]) override { std::memcpy(out, take("ti_lock")->post_dump("flags").data(), 16); }
  void addLock(uint32_t, uint32_t, float) override { locks++; }
  bool localF134Clear() override {
    if (st::load<uint64_t>(c.pre_dump("cache"), 0xa0) == 0) return false;
    return st::load<uint8_t>(c.pre_dump("local"), 4) == 0;
  }
  bool cacheF1c0() override { return st::load<uint64_t>(c.pre_dump("cache"), 0x1c0) != 0; }
  bool gate() override { return take("ti_gate")->post_regs().rax & 0xff; }
  bool wingsuitInputTest() override { return take("ww_intest")->post_regs().rax & 0xff; }
  bool abilityBusy(uint32_t kind) override {
    auto* n = take("ti_busy");
    k.u32(n, kind, (uint32_t)n->pre_regs().rdx, "kind");
    return n->post_regs().rax & 0xff;
  }
  int32_t moverMode() override { return (int32_t)take("ti_mode")->post_regs().rax; }
  bool inAirTrick() override { return st::load<uint64_t>(c.pre_dump("smcls")) == img + 0xb242f10; }
};

// Slot +0x28 (input context, image-relative), +0x30 (cached binding, heap) and +0x38 (the context's generation) are
// MSM2's addresses and bookkeeping, which change with the image base and when MSM2 rebuilds the context; the host
// carries the snapshot's and reads only whether +0x30 is set. That is compared; the bytes are not.
bool compare_cache(ts::Checker& chk, const input::ButtonCache& c, std::span<const uint8_t> wantIn, uint64_t frame,
                   int& prints) {
  std::vector<uint8_t> want(wantIn.begin(), wantIn.end());
  for (uint32_t s = 0x9d8; s < 0x27d8; s += 0x78) {
    uint64_t w;
    std::memcpy(&w, &want[s + 0x30], 8);
    chk.eq_u32(c.get<uint64_t>(s + 0x30) != 0, w != 0, "cache slot bound", frame);
    std::memcpy(&want[s + 0x28], c.b + s + 0x28, 0x14);
  }
  std::span<const uint8_t> wv(want);
  bool ok = chk.eq_bytes({c.b + 0x9d8, 0x27d8 - 0x9d8}, wv.subspan(0x9d8, 0x27d8 - 0x9d8), "cache", frame);
  ok &= chk.eq_bytes({c.b + 0x27dc, 0x2800 - 0x27dc}, wv.subspan(0x27dc, 0x2800 - 0x27dc), "cache", frame);
  if (!ok && prints++ < 12)
    for (uint32_t o = 0x9d8; o < 0x2800; o++)
      if ((o < 0x27d8 || o >= 0x27dc) && c.b[o] != want[o])
        std::printf("  cache frame %llu +0x%x (slot %d +0x%x) got %02x want %02x\n", (unsigned long long)frame, o,
                    o < 0x27d8 ? int((o - 0x9d8) / 0x78) : -1, o < 0x27d8 ? (o - 0x9d8) % 0x78 : 0, c.b[o], want[o]);
  return ok;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"abilities_tminput_host"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    std::set<std::string> names(kKids);
    for (const char* n : {"ti_update", "ti_swd", "sw_basis", "sw_cam", "bc_update", "bc_pressed",
                          "bc_down", "bc_consume", "bc_block", "bc_force"})
      names.insert(n);
    auto rec = ts::Recording::load(dir, names);
    if (!rec.hook_by_name("ti_update") || !rec.hook_by_name("sw_cam")) {
      std::printf("%s: no HTM input update or stick camera hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    const bool buttons = rec.hook_by_name("bc_update") != nullptr;
    st::Tree tree(rec, names);
    ts::Checker chk{"abilities_tminput_host " + st::session_name(dir)};
    std::map<uint64_t, const ts::Pad*> pads;
    for (auto& p : rec.pads) pads[p.frame] = &p;
    std::set<const st::Node*> inUpdate;  // the update's own queries, which the host makes itself
    auto below = [&](auto& self, const st::Node& c) -> void {
      for (auto* k : c.kids) {
        inUpdate.insert(k);
        self(self, *k);
      }
    };
    for (auto* c : tree.calls("ti_update")) below(below, *c);
    std::vector<const st::Node*> seq;
    for (const char* n : {"ti_update", "bc_update", "bc_pressed", "bc_down", "bc_consume", "bc_block", "bc_force"})
      for (auto* c : tree.calls(n))
        if (!inUpdate.count(c)) seq.push_back(c);
    std::sort(seq.begin(), seq.end());  // tree nodes are stored in record order

    HostTmInput h((std::filesystem::path(argv[1]) / ".." / "gta" / "tuning" / "buttons.tbc").string());
    std::map<std::string, int> n;
    int prints = 0;
    uint64_t lastFrame = ~0ull;
    for (auto* c : seq) {
      const std::string& name = c->name();
      const auto& R = c->pre_regs();
      if (name == (buttons ? "bc_update" : "ti_update") && c->frame != lastFrame) {
        if (buttons && lastFrame == ~0ull)
          std::memcpy(h.cache().b + 0x27dc, c->pre_dump("cache").data() + 0x27dc, 12);
        lastFrame = c->frame;
        auto p = pads.find(c->frame);
        if (p == pads.end()) {
          std::printf("frame %llu has no pad record\n", (unsigned long long)c->frame);
          std::abort();
        }
        const ts::Pad& q = *p->second;
        auto clk = c->pre_dump("clock");
        h.frame({q.buttons, q.lt, q.rt, q.lx, q.ly, q.rx, q.ry}, st::load<double>(clk, 0x18),
                st::load<double>(clk, 0x20));
        n["frames"]++;
      }
      if (name == "bc_update") {
        compare_cache(chk, h.cache(), c->post_dump("cache"), c->frame, prints);
        continue;
      }
      if (name == "ti_update") {
        auto pre = c->pre_dump("tm");
        auto want = c->post_dump("tm");
        mst::TransitionManager tm;
        std::memcpy(&tm, pre.data(), sizeof tm);
        Host host(*c, rec.image_base, chk);
        try {
          h.update(tm, st::load<mst::FrameClock>(c->pre_dump("clock")), host);
        } catch (int) {
          n["desynced"]++;
          continue;
        }
        host.k.done();
        chk.eq_u32(uint32_t(host.cam), uint32_t(host.cams.size()), "stick camera reads", c->frame);
        n["updates"]++;
        n["timed locks added"] += host.locks;
        const auto* got = reinterpret_cast<const uint8_t*>(&tm);
        if (!chk.eq_bytes({got, sizeof tm}, want.subspan(0, sizeof tm), "tm", c->frame) && prints++ < 12)
          for (size_t o = 0; o < sizeof tm; o++)
            if (got[o] != want[o])
              std::printf("  tm frame %llu +0x%zx got %02x want %02x (pre %02x)\n", (unsigned long long)c->frame, o,
                          got[o], want[o], pre[o]);
        continue;
      }
      if (lastFrame == ~0ull) {
        n["before first frame"]++;
        continue;
      }
      const uint32_t hash = uint32_t(R.rdx);
      if (name == "bc_pressed") {
        const bool got = h.pressed(hash, R.xmm_f(2), R.r9 & 0xff, c->pre_dump("stk")[0x28] != 0);
        chk.eq_u32(got, c->post_regs().rax & 0xff, "pressed", c->frame);
      } else if (name == "bc_down") {
        chk.eq_u32(h.down(hash, R.r8 & 0xff), c->post_regs().rax & 0xff, "down", c->frame);
      } else if (name == "bc_consume") {
        h.consume(hash, R.xmm_f(2), uint32_t(R.r9), c->pre_dump("stk")[0x28] != 0);
      } else if (name == "bc_block") {
        h.block(hash, R.r8 & 0xff);
      } else {
        std::printf("forced press (0x1056f40) on the host is not ported\n");
        std::abort();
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
