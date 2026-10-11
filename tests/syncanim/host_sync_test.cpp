// The host layer of SyncedAnimManagerGame (gta/plugin/src/msm2host/syncanim_host.{h,cpp}) against MSM2's recorded manager images.
// For every recorded update (hook sam_update: the manager before and after, xmm1 = dt) the host adopts the pre image and runs the
// update with the participants' graphs as the only source of engine answers: each participant's clip class is the record's +0x3c,
// its clip time the recorded post image's (the exe's LayerTime answer), its actor matrix the post image's locator2 (the exe copies
// ActorMatrix there), the hero's graph tags the tags the recorded start set (dev/syncanim-env-1). The host's post image is compared
// with the recorded one field by field: how many frames match exactly, within 1e-4, and the largest difference.
// Usage: syncanim_host_sync_test <recordings> <anim graph dir> <MSM2 install> <session> [<session>...]
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <string>

#include "sam_recorded.h"
#include "syncanim_host.h"

using namespace msm2;
using namespace msm2::syncanim;
using samreplay::EnvCall;
namespace ag = msm2::animgraph;

namespace {

struct Stat {
  uint64_t frames = 0, exact = 0, within = 0, changed = 0, changedExact = 0, changedWithin = 0;
  double maxDiff = 0;
  double sumDiff = 0;
};
std::map<std::string, Stat> gStats;
std::map<std::string, uint64_t> gSkips;
std::map<std::string, uint64_t> gBegin;
// per participant class: frames, frames whose locator0 differs by more than 1e-4, the largest difference
std::map<std::pair<int, uint32_t>, std::tuple<uint64_t, uint64_t, double>> gByClass;
std::map<std::pair<int, uint32_t>, uint64_t> gOnlyX;  // of those, frames where only the translation x differs
std::map<std::pair<int, uint8_t>, uint64_t> gXformByFlags, gXformFrames;  // xform differences by participant and flag bits 1, 5, 6
std::map<std::pair<int, uint32_t>, uint64_t> gRotation;  // frames where the rotation rows differ by more than 1e-4

// floats `n` of got and want: exact when all bits are equal, within when every difference is at most 1e-4 (NaNs only equal when the bits are)
void Compare(const char* field, const float* got, const float* want, const float* pre, int n) {
  Stat& s = gStats[field];
  ++s.frames;
  const bool moved = std::memcmp(want, pre, size_t(n) * 4) != 0;  // the recorded update changed the field
  bool exact = true, within = true;
  double frameMax = 0;
  for (int i = 0; i < n; ++i) {
    uint32_t a, b;
    std::memcpy(&a, got + i, 4);
    std::memcpy(&b, want + i, 4);
    if (a == b) continue;
    exact = false;
    const double d = std::fabs(double(got[i]) - double(want[i]));
    if (!(d <= 1e-4)) within = false;
    frameMax = std::isnan(d) ? INFINITY : std::max(frameMax, d);
  }
  if (exact) ++s.exact;
  if (exact || within) ++s.within;
  if (moved) ++s.changed, s.changedExact += exact, s.changedWithin += exact || within;
  s.maxDiff = std::max(s.maxDiff, frameMax);
  s.sumDiff += frameMax;
}

template <class T> T At(const std::vector<uint8_t>& b, size_t off) {
  T v;
  std::memcpy(&v, b.data() + off, sizeof v);
  return v;
}

struct Game {
  std::string dir, install;
  std::shared_ptr<ag::VariantHistory> history = std::make_shared<ag::VariantHistory>();
  assets::Archives archives;
  struct Hero {
    std::shared_ptr<const ag::Data> data;
    std::unique_ptr<pose::Rig> rig;
    std::unique_ptr<ag::Clips> clips;
    std::vector<uint8_t> scratch = std::vector<uint8_t>(1u << 20);
  };
  std::map<std::string, Hero> heroes;
  explicit Game(const std::string& d, const std::string& i) : dir(d), install(i), archives(i) {}
  Hero& get(const std::string& name) {
    Hero& h = heroes[name];
    if (!h.data) {
      h.data = ag::Data::Load(dir + "/" + name + ".tsag");
      h.rig = std::make_unique<pose::Rig>(archives.Extract(ag::HeroModel(name)), assets::AssetId(ag::HeroModel(name)));
      h.clips = std::make_unique<ag::Clips>(archives, ag::Animsets(archives, name), *h.rig);
    }
    return h;
  }
};

// A graph with one requested class, kept per (rig, class, tags) so a run of updates on one clip reuses it.
struct Slot {
  std::unique_ptr<ag::Graph> g;
  std::unique_ptr<msm2host::GraphActor> actor;
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 5) {
    std::fprintf(stderr, "usage: %s <recordings> <anim graph dir> <MSM2 install> <session>...\n", argv[0]);
    return 2;
  }
  ts::Checker k{"syncanim_host_sync_test"};
  Game game(argv[2], argv[3]);
  uint64_t frames = 0, hosted = 0, whole = 0;
  for (int a = 4; a < argc; a++) {
    ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/" + argv[a], {"sam_update", "sam_start2", "eu_28da300"});
    const std::string hero = ts::session_hero(std::string(argv[1]) + "/" + argv[a]);
    Game::Hero& hd = game.get(hero);
    Game::Hero& gd = game.get("hunter");
    // the hero's actor object scale (+0x70), which the locators are scaled by, as the dumps of 0x28da300's actor object show it (the nearest
    // recorded frame; the takes without such dumps keep the scale 1)
    std::vector<std::pair<uint64_t, Vec3>> scales;
    for (const ts::CallRecord& cr : rec.records)
      if (rec.hooks.at(cr.hook).name == "eu_28da300" && cr.phase == 1) {
        const auto d = EnvCall{0x28da300, &rec, &cr, &cr}.dump(1, "o_r8");
        if (d.size() >= 0x7c) scales.push_back({cr.frame, At<Vec3>(std::vector<uint8_t>(d.begin(), d.end()), 0x70)});
      }
    const auto scaleAt = [&](uint64_t frame) {
      Vec3 best{1, 1, 1};
      uint64_t bestD = ~0ull;
      for (const auto& [f, v] : scales) {
        const uint64_t dist = f > frame ? f - frame : frame - f;
        if (dist < bestD) bestD = dist, best = v;
      }
      return best;
    };
    // The graph tags of a participant: the manager's own tag list (+0xae0: hash, value, mode; AddTag / Join set them on the participants'
    // graphs: mode 0 every graph, 1 the hero's, 2 the guests') and the participant kind tag Join sets.
    const auto tagsOf = [](const std::vector<uint8_t>& img, int who) {
      std::vector<std::pair<uint32_t, uint32_t>> t;
      const int32_t n = At<int32_t>(img, 0xba0);
      for (int32_t q = 0; q < n && q < kMaxTags; ++q) {
        const size_t o = 0xae0 + 12 * size_t(q);
        const uint8_t mode = img[o + 8];
        if (mode == 0 || (mode == 1 && who == 0) || (mode == 2 && who != 0)) t.push_back({At<uint32_t>(img, o), At<uint32_t>(img, o + 4)});
      }
      t.push_back({0x93c5124a, who == 0 ? 0x7ad14d6du : 0x6988cdeeu});
      return t;
    };
    std::map<std::tuple<int, uint32_t, uint64_t>, Slot> slots;
    const auto slot = [&](int who, uint32_t cls, uint32_t id, const std::vector<std::pair<uint32_t, uint32_t>>& tags) -> Slot& {
      uint64_t sig = 1469598103934665603ull;
      for (const auto& [h, v] : tags) sig = (sig ^ h) * 1099511628211ull, sig = (sig ^ v) * 1099511628211ull;
      Slot& s = slots[{who, cls, sig}];
      if (!s.g) {
        Game::Hero& h = who == 0 ? hd : gd;
        s.g = std::make_unique<ag::Graph>(h.data, game.history);
        s.g->BindEvents(*h.clips, *h.rig, h.scratch);
        s.g->SetTime(0.0);
        for (const auto& [hash, value] : tags) s.g->SetTag(hash, value);
        s.g->Request(cls, 0.0f);
        s.actor = std::make_unique<msm2host::GraphActor>(id, *s.g, *h.clips, *h.rig);
      }
      return s;
    };
    // begin(): each recorded start, from the pre image's participants, tags and anchor settings (the guest's entity is gone in these takes)
    for (const ts::Call& c : rec.calls("sam_start2")) {
      const auto pre = c.pre_dump("mgr");
      const std::vector<uint8_t> before(pre.begin(), pre.end());
      ++gBegin["starts"];
      try {
        const int32_t count = At<int32_t>(before, 0xa18);
        std::vector<msm2host::HostSyncedAnim::Member> members;
        std::vector<msm2host::HostSyncedAnim::Tag> tags;
        std::vector<Slot*> keep;
        for (int i = 0; i < count && i < 2; ++i) {
          const size_t o = 0x4c + 0x344 * size_t(i);
          Slot& sl = slot(i == 0 ? 0 : 1, At<uint32_t>(before, o + 0x3c), At<uint32_t>(before, o), tagsOf(before, i));
          sl.actor->setPresent(i == 0);
          members.push_back({sl.actor.get(), At<uint32_t>(before, o + 0x3c)});
        }
        for (int32_t q = 0; q < At<int32_t>(before, 0xba0); ++q) {
          const size_t o = 0xae0 + 12 * size_t(q);
          tags.push_back({At<uint32_t>(before, o), At<uint32_t>(before, o + 4), before[o + 8]});
        }
        msm2host::SyncedSetup setup;
        setup.anchorKind = At<int32_t>(before, 0xbb4), setup.anchorMode = At<int32_t>(before, 0xbb8), setup.project = At<int32_t>(before, 0xbbc);
        setup.hostIndex = At<int32_t>(before, 0xc48), setup.queryTag = At<uint32_t>(before, 0xc4c);
        msm2host::HostSyncedAnim host;
        host.begin(members, tags, setup);
        ++gBegin["begin ran"];
      } catch (const std::exception& e) {
        ++gBegin[std::string("begin threw: ") + e.what()];
      }
    }
    uint64_t sessionFrames = 0;
    for (const ts::Call& c : rec.calls("sam_update")) {
      const auto pre = c.pre_dump("mgr"), post = c.post_dump("mgr");
      const std::vector<uint8_t> want(post.begin(), post.end());
      const std::vector<uint8_t> before(pre.begin(), pre.end());
      const int32_t count = At<int32_t>(before, 0xa18);
      ++frames, ++sessionFrames;
      if (count < 1 || count > 2) {
        ++gSkips["a manager with " + std::to_string(count) + " participants"];
        continue;
      }
      try {
        std::vector<Slot*> slotOf;
        std::vector<msm2host::HostSyncedAnim::Member> members;
        for (int i = 0; i < count; ++i) {
          const size_t o = 0x4c + 0x344 * size_t(i);
          const uint32_t cls = At<uint32_t>(before, o + 0x3c);
          Slot& s = slot(i == 0 ? 0 : 1, cls, At<uint32_t>(before, o), tagsOf(before, i));
          s.actor->setId(At<uint32_t>(before, o));
          ag::Graph& g = *s.g;
          const float t = At<float>(want, o + 0x330);
          // the clip time the exe's LayerTime gave (-1: not playing: the clip at its start)
          g.SetLayerTime(0, t > 0 ? t : 0.0f);
          Mat4 actor = At<Mat4>(want, o + 0x150);  // locator2: the exe copies ActorMatrix there
          s.actor->setActorMatrix(actor);
          s.actor->setObject(actor, i == 0 ? scaleAt(c.frame) : Vec3{1, 1, 1});
          ag::Graph::RootPose fr{At<Quat>(want, o + 0x22c), At<Vec3>(want, o + 0x23c)}, fs{At<Quat>(want, o + 0x2a4), At<Vec3>(want, o + 0x2b4)};
          s.actor->setRoots(fr, fs);
          // an entity that is gone: the recorded record neither took a new actor matrix nor plays
          const bool alive = i == 0 || (At<uint8_t>(want, o + 0x340) & 2) != 0 ||
                             std::memcmp(before.data() + o + 0x150, want.data() + o + 0x150, 0x40) != 0 ||
                             At<uint32_t>(before, o + 0x330) != At<uint32_t>(want, o + 0x330);
          s.actor->setPresent(alive);
          // the component flag the engine shows while the clip is held: the recorded clip time did not move over the update
          s.actor->setComponentFlags(std::getenv("NOHOLD") == nullptr && (At<uint8_t>(want, o + 0x340) & 2) != 0 && At<float>(want, o + 0x330) == At<float>(before, o + 0x330) ? 4u : 0u);
          members.push_back({s.actor.get(), cls});
        }
        msm2host::HostSyncedAnim host;
        host.adopt(before, members);
        host.update(c.pre_regs().xmm_f(1));
        ++hosted;
        std::vector<uint8_t> got(sizeof(SyncedAnimManager));
        std::memcpy(got.data(), &host.manager(), got.size());
        Compare("anchor +0xc08", reinterpret_cast<const float*>(got.data() + 0xc08), reinterpret_cast<const float*>(want.data() + 0xc08), reinterpret_cast<const float*>(before.data() + 0xc08), 16);
        Compare("sync cache +0xbc8", reinterpret_cast<const float*>(got.data() + 0xbc8), reinterpret_cast<const float*>(want.data() + 0xbc8), reinterpret_cast<const float*>(before.data() + 0xbc8), 16);
        for (int i = 0; i < count; ++i) {
          const size_t o = 0x4c + 0x344 * size_t(i);
          const std::string p = "p" + std::to_string(i) + " ";
          const auto f = [&](size_t off) { return reinterpret_cast<const float*>(got.data() + o + off); };
          const auto w = [&](size_t off) { return reinterpret_cast<const float*>(want.data() + o + off); };
          const auto b = [&](size_t off) { return reinterpret_cast<const float*>(before.data() + o + off); };
          Compare((p + "locator0 +0xd0").c_str(), f(0xd0), w(0xd0), b(0xd0), 16);
          {
            double d = 0;
            for (int q = 0; q < 16; ++q) d = std::max(d, double(std::fabs(f(0xd0)[q] - w(0xd0)[q])));
            auto& [n, bad, mx] = gByClass[{i, At<uint32_t>(before, o + 0x3c)}];
            ++n, bad += !(d <= 1e-4), mx = std::max(mx, d);
            if (!(d <= 1e-4)) {
              bool onlyX = true;
              for (int q = 0; q < 16; ++q)
                if (q != 12 && std::memcmp(f(0xd0) + q, w(0xd0) + q, 4) != 0) onlyX = false;
              gOnlyX[{i, At<uint32_t>(before, o + 0x3c)}] += onlyX;
              double rd = 0;
              for (int q = 0; q < 12; ++q) rd = std::max(rd, double(std::fabs(f(0xd0)[q] - w(0xd0)[q])));
              gRotation[{i, At<uint32_t>(before, o + 0x3c)}] += !(rd <= 1e-4);
            }
            static int shown = 0;
            if (i == 0 && std::getenv("SHOW") && At<uint32_t>(before, o + 0x3c) == 0xbe4293d7 && shown++ < 40)
              std::fprintf(stderr, "frame %llu p%d cls %08x t(post) %.4f times1 %.4f: got t (%.4f %.4f %.4f) want (%.4f %.4f %.4f) rot got %.4f %.4f want %.4f %.4f\n", (unsigned long long)c.frame, i,
                           At<uint32_t>(before, o + 0x3c), At<float>(want, o + 0x330), At<float>(before, o + 0x4c), f(0xd0)[12], f(0xd0)[13], f(0xd0)[14],
                           w(0xd0)[12], w(0xd0)[13], w(0xd0)[14], f(0xd0)[0], f(0xd0)[2], w(0xd0)[0], w(0xd0)[2]);
          }
          Compare((p + "locator1 +0x110").c_str(), f(0x110), w(0x110), b(0x110), 16);
          Compare((p + "xform +0x1a8").c_str(), f(0x1a8), w(0x1a8), b(0x1a8), 16);
          if (std::memcmp(f(0x1a8), w(0x1a8), 64) != 0) {
            const uint8_t fl = At<uint8_t>(before, o + 0x340);
            ++gXformByFlags[{i, uint8_t(fl & 0x62)}];
            static int shownX = 0;
            if (i == 0 && std::getenv("SHOWX") && shownX++ < 10) {
              std::fprintf(stderr, "frame %llu fl %02x/%02x: xform t got (%.5f %.5f %.5f) want (%.5f %.5f %.5f) row0 got %.5f %.5f %.5f want %.5f %.5f %.5f; pre t (%.5f %.5f %.5f) loc2 t (%.5f %.5f %.5f) posC (%.5f %.5f %.5f) shift got (%.5f %.5f %.5f) want (%.5f %.5f %.5f)\n",
                           (unsigned long long)c.frame, fl, At<uint8_t>(before, o + 0x341), f(0x1a8)[12], f(0x1a8)[13], f(0x1a8)[14], w(0x1a8)[12], w(0x1a8)[13], w(0x1a8)[14],
                           f(0x1a8)[0], f(0x1a8)[1], f(0x1a8)[2], w(0x1a8)[0], w(0x1a8)[1], w(0x1a8)[2], b(0x1a8)[12], b(0x1a8)[13], b(0x1a8)[14],
                           w(0x150)[12], w(0x150)[13], w(0x150)[14], w(0x23c - 0x0)[0], w(0x23c)[1], w(0x23c)[2], f(0x19c)[0], f(0x19c)[1], f(0x19c)[2], w(0x19c)[0], w(0x19c)[1], w(0x19c)[2]);
            }
          }
          ++gXformFrames[{i, uint8_t(At<uint8_t>(before, o + 0x340) & 0x62)}];
          Compare((p + "xformCopy +0x1e8").c_str(), f(0x1e8), w(0x1e8), b(0x1e8), 16);
          Compare((p + "rates +0x338").c_str(), f(0x338), w(0x338), b(0x338), 2);
          Compare((p + "clipTime/limit +0x330").c_str(), f(0x330), w(0x330), b(0x330), 2);
          if (i == 1 && std::memcmp(f(0x330), w(0x330), 4) != 0) {
            static int sp = 0;
            const ag::Instance* gi = members[1].actor->graph().Current(0);
            if (std::getenv("SHOWP1") && sp++ < 12)
              std::fprintf(stderr, "frame %llu p1 clip got %.4f want %.4f pre %.4f fl %02x dur %.4f cls %08x\n", (unsigned long long)c.frame, f(0x330)[0], w(0x330)[0], b(0x330)[0],
                           At<uint8_t>(before, o + 0x340), gi ? gi->duration : -1.0f, At<uint32_t>(before, o + 0x3c));
          }
          Compare((p + "window times +0x48").c_str(), f(0x48), w(0x48), b(0x48), 6);
          Compare((p + "motion/push vectors +0x318").c_str(), f(0x318), w(0x318), b(0x318), 6);
          Stat& fl = gStats[p + "flags +0x340/1"];
          ++fl.frames;
          if (std::memcmp(got.data() + o + 0x340, want.data() + o + 0x340, 2) == 0) ++fl.exact, ++fl.within;
        }
        // the whole image but the owner pointer, the record handles and the component root blocks (not hosted: pairs 2 to 4)
        std::vector<uint8_t> a2 = got, b2 = want;
        for (std::vector<uint8_t>* v : {&a2, &b2}) {
          std::memset(v->data() + 0x10, 0, 8);
          for (int i = 0; i < count; ++i) {
            std::memset(v->data() + 0x4c + 0x344 * size_t(i) + 4, 0, 4);
            std::memset(v->data() + 0x4c + 0x344 * size_t(i) + 0x228, 0, 0x78 * 2);
          }
        }
        whole += a2 == b2;
      } catch (const std::logic_error& e) {
        ++gSkips[e.what()];
      } catch (const std::exception& e) {
        ++gSkips[std::string("exception: ") + e.what()];
      }
    }
    std::fprintf(stderr, "%s: %llu updates\n", argv[a], (unsigned long long)sessionFrames);
  }
  std::printf("%llu recorded updates, %llu run through the host, %llu with the whole image equal (but the pointers and root blocks)\n",
              (unsigned long long)frames, (unsigned long long)hosted, (unsigned long long)whole);
  std::printf("%-34s %7s %7s %7s | %7s %7s %7s | %10s\n", "field", "frames", "exact", "<=1e-4", "changed", "c.exact", "c.1e-4", "max diff");
  for (const auto& [name, s] : gStats)
    std::printf("%-34s %7llu %7llu %7llu | %7llu %7llu %7llu | %10.3g\n", name.c_str(), (unsigned long long)s.frames, (unsigned long long)s.exact,
                (unsigned long long)s.within, (unsigned long long)s.changed, (unsigned long long)s.changedExact,
                (unsigned long long)s.changedWithin, s.maxDiff);
  std::printf("xform differences by the pre record's flags (bit 1 playing, 5 pending join, 6 settled): who flags: frames, differing\n");
  for (const auto& [key, n] : gXformFrames) std::printf("  p%d %02x: %llu %llu\n", key.first, key.second, (unsigned long long)n, (unsigned long long)gXformByFlags[key]);
  std::printf("classes with a locator0 difference above 1e-4 (who, class: frames, differing, max):\n");
  for (const auto& [key, v] : gByClass)
    if (std::get<1>(v)) std::printf("  p%d 0x%08x: %llu %llu (only x: %llu, rotation differs: %llu) %.3g\n", key.first, key.second, (unsigned long long)std::get<0>(v), (unsigned long long)std::get<1>(v), (unsigned long long)gOnlyX[key], (unsigned long long)gRotation[key], std::get<2>(v));
  for (const auto& [why, n] : gSkips) std::printf("skipped %llu: %s\n", (unsigned long long)n, why.c_str());
  for (const auto& [what, n] : gBegin) std::printf("%llu x %s\n", (unsigned long long)n, what.c_str());
  // The gate: every update ran through the host, and what the graphs alone decide (the locators, the clip times, the sync joint cache) is within
  // 1e-4 of MSM2's in every frame. The transforms and the anchor also depend on inputs the recording cannot supply (see the log).
  bool ok = gSkips.empty() && hosted + 0 == frames;
  for (const char* f : {"p0 locator0 +0xd0", "p0 locator1 +0x110", "p1 locator0 +0xd0", "p1 locator1 +0x110", "p0 clipTime/limit +0x330",
                        "p1 clipTime/limit +0x330", "sync cache +0xbc8"}) {
    const Stat& st = gStats[f];
    if (st.within != st.frames) ok = false;
  }
  std::printf("syncanim_host_sync_test: %s\n", ok ? "PASS" : "FAIL");
  return ok ? 0 : 1;
}
