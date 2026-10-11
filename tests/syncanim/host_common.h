// Shared by the host layer's tests (host_sync_test.cpp, host_take_test.cpp): per-field comparison statistics, the loaders for the hero and hunter
// graphs (the project's own: Data::Load, the install's rig, Animsets, Clips) and one requested graph per (who, class, tags).
#pragma once
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include "recording.h"
#include "syncanim_host.h"

namespace hosttest {
using namespace msm2;
using namespace msm2::syncanim;
namespace ag = msm2::animgraph;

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


// The graph tags of a participant: the manager's own tag list (+0xae0: hash, value, mode; AddTag / Join set them on the participants' graphs:
// mode 0 every graph, 1 the hero's, 2 the guests') and the participant kind tag Join sets.
using Tags = std::vector<std::pair<uint32_t, uint32_t>>;
inline Tags TagsOf(const std::vector<uint8_t>& img, int who) {
  Tags t;
  const int32_t n = At<int32_t>(img, 0xba0);
  for (int32_t q = 0; q < n && q < kMaxTags; ++q) {
    const size_t o = 0xae0 + 12 * size_t(q);
    const uint8_t mode = img[o + 8];
    if (mode == 0 || (mode == 1 && who == 0) || (mode == 2 && who != 0)) t.push_back({At<uint32_t>(img, o), At<uint32_t>(img, o + 4)});
  }
  t.push_back({0x93c5124a, who == 0 ? 0x7ad14d6du : who == 1 ? 0x6988cdeeu : 0xf0819c54u});
  return t;
}

// One requested graph per (hero or hunter, class, tags): a run of updates on one clip reuses it.
struct SlotCache {
  Game& game;
  Game::Hero &hero, &guest;
  std::map<std::tuple<int, uint32_t, uint64_t>, Slot> slots;
  SlotCache(Game& g, const std::string& heroName) : game(g), hero(g.get(heroName)), guest(g.get("hunter")) {}
  // seed: a non-zero value sets the graph's generator before the request (the variant a class picks depends on it; the engine's state is not recorded)
  Slot& get(int who, uint32_t cls, uint32_t id, const Tags& tags, uint32_t seed = 0) {
    uint64_t sig = 1469598103934665603ull;
    for (const auto& [h, v] : tags) sig = (sig ^ h) * 1099511628211ull, sig = (sig ^ v) * 1099511628211ull;
    if (seed != 0) sig ^= uint64_t(seed) * 0x9e3779b97f4a7c15ull;
    Slot& s = slots[{who, cls, sig}];
    if (!s.g) {
      Game::Hero& h = who == 0 ? hero : guest;
      s.g = std::make_unique<ag::Graph>(h.data, game.history);
      s.g->BindEvents(*h.clips, *h.rig, h.scratch);
      s.g->SetTime(0.0);
      for (const auto& [hash, value] : tags) s.g->SetTag(hash, value);
      if (seed != 0) s.g->Rng() = {seed, seed * 2654435761u + 1, seed ^ 0x5bd1e995u, seed * 40503u + 7};
      if (cls != 0) s.g->Request(cls, 0.0f);
      s.actor = std::make_unique<msm2host::GraphActor>(id, *s.g, *h.clips, *h.rig);
    }
    s.actor->setId(id);
    return s;
  }
};

}  // namespace hosttest
