// WAMGraphSystem's move pool and the move a query builds (msm2/wam_picker.h, docs/re/wam-picker.md): the pool
// 0xfd93e0 / 0xfda130 / 0xfbe2c0 / 0xfbe290 / 0xfbe260, the variety cooldowns 0xfbe010, the candidates 0xfc6bc0 with
// MSM2's qsort 0x307f6a0 and the graph runs 0xfca810, the anim variety pick 0xfdb4d0 / 0xfda640 and the move 0xfbdc20.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "msm2/wam_picker.h"

namespace msm2::wam {

namespace {

template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

float MaxSS(float a, float b) { return a > b ? a : b; }  // vmaxss a, b

[[noreturn]] void NotPorted(const std::string& what) { throw std::logic_error("wam picker: " + what + " is not ported"); }

const WamSystem::Category& CategoryOf(const WamSystem& s, int32_t category) {
  if (category < 0) category = 0;
  if (category >= 2) throw std::logic_error("wam picker: a variety category past WAMGraphSystem's two (+0x1d098)");
  return s.category[category];
}

uint32_t CooldownSlot(uint32_t key) {
  const uint64_t m = uint64_t(key) * 0x9e3779b1ull;
  return (uint32_t(m >> 32) ^ uint32_t(m)) % 512u;
}

}  // namespace

// ---- WAMGraphSystem -----------------------------------------------------------------------------------------------

void WamSystem::Init(uint32_t r0, uint32_t r1) {
  // 0xfd93e0: the map (capacity 0x200), the random words, the cursor, the pool (generation 1, not handed out), the two
  // categories (sizes 1 and 3, cooldowns 300 s and 60 s; their rings hold zeros).
  std::memset(this, 0, sizeof *this);
  random[0] = r0;
  random[1] = r1;
  cursor = 0;
  for (uint32_t i = 0; i < 256; ++i) entry[i] = Entry{&moves[i], 1, uint16_t(i), 0, 0};
  category[0] = Category{{0, 0, 0}, 1, 0, 1, 300.0f};
  category[1] = Category{{0, 0, 0}, 3, 0, 3, 60.0f};
}

const double* WamSystem::FindCooldown(uint32_t key) const {
  // 0x3093b20: linear probing from the folded hash until the key or an empty key.
  if (key == 0) return nullptr;
  uint32_t i = CooldownSlot(key);
  while (cooldown[i].key != key) {
    if (cooldown[i].key == 0) return nullptr;
    i = i + 1 < 512 ? i + 1 : i + 1 - 512;
  }
  return &cooldown[i].time;
}

double* WamSystem::InsertCooldown(uint32_t key) {
  // 0x3093350 without its allocator (the map's +0x28; growth never happens below 3/4 of 512 here): null when full.
  if (key == 0) return nullptr;
  if (cooldownCount >= 511) return nullptr;
  if (cooldownCount * 4 > 512 * 3) throw std::logic_error("wam picker: the variety cooldown map would grow (0x3093350)");
  uint32_t i = CooldownSlot(key);
  while (cooldown[i].key != key && cooldown[i].key != 0) i = i + 1 < 512 ? i + 1 : i + 1 - 512;
  if (cooldown[i].key != key) {
    cooldown[i].key = key;
    ++cooldownCount;
  }
  return &cooldown[i].time;
}

WamMove* MoveOf(WamSystem& s, uint32_t h) {
  if (h != 0 && (h >> 8) == s.entry[h & 0xff].generation) return s.entry[h & 0xff].move;
  return nullptr;
}

void MoveAddRef(WamSystem& s, uint32_t h) {
  if (WamMove* m = MoveOf(s, h)) ++m->refs;
}

void MoveRelease(WamSystem& s, uint32_t h) {
  if (WamMove* m = MoveOf(s, h); m && m->refs != 0) --m->refs;
}

uint32_t MoveAlloc(WamSystem& s, WamPickerEngine&) {
  const uint32_t first = s.cursor;
  uint32_t i = first;
  while (s.entry[i].move->refs != 0) {
    i = (i + 1) & 0xff;
    s.cursor = i;
    if (i == first) return 0;
  }
  s.cursor = (i + 1) & 0xff;
  WamSystem::Entry& e = s.entry[i];
  // 0xfbd620: a move handed out before releases its anim request (move +0x138, set by 0xfbe120).
  if (e.live && (e.move->flags & 4)) NotPorted("0xfbd620 (the move's anim request, 0xfbe120)");
  const uint32_t g = (e.generation + 1) & 0xffffff;
  e.live = 1;
  e.generation = g > 1 ? g : 1;
  const uint32_t h = uint32_t(e.index) | e.generation << 8;
  // 0xfbd5d0
  WamMove& m = *e.move;
  m.flags &= 0xf9;
  m.refs = 0;
  m.comp60 = 0;
  m.cbHandle = 0;
  m.perchActor = 0;
  m.handle = h;
  m.fe0 = -1;
  return h;
}

void VarietyStarted(WamSystem& s, const uint8_t* v, WamPickerEngine& e) {
  // 0xfbe010 (0xfdba60 inlined on the global system).
  if (v && Get<uint32_t>(v, 0x14) != 0) {
    if (double* t = s.InsertCooldown(Get<uint32_t>(v, 0x14))) *t = e.gameTime;
    int32_t c = Get<int32_t>(v, 0x28);
    if (c < 0) c = 0;
    if (c >= 2) throw std::logic_error("wam picker: a variety category past WAMGraphSystem's two (+0x1d098)");
    WamSystem::Category& cat = s.category[c];
    const int32_t i = cat.next;
    // The ring holds 3 ids; MSM2 writes recent[next] for any next below the size.
    std::memcpy(reinterpret_cast<uint8_t*>(&cat) + 4 * size_t(i), v + 0x14, 4);
    cat.next = i < cat.size - 1 ? i + 1 : 0;
  }
  s.random[0] = e.Random();
  s.random[1] = e.Random();
}

// ---- MSM2's qsort 0x307f6a0 ------------------------------------------------------------------------------------

namespace {

using Cmp = int64_t (*)(const uint8_t*, const uint8_t*);

void Swap(uint8_t* a, uint8_t* b, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    const uint8_t t = a[i];
    a[i] = b[i];
    b[i] = t;
  }
}

uint8_t* Med3(uint8_t* a, uint8_t* b, uint8_t* c, Cmp cmp) {
  return cmp(a, b) < 0 ? (cmp(b, c) < 0 ? b : (cmp(a, c) < 0 ? c : a))
                       : (cmp(b, c) > 0 ? b : (cmp(a, c) < 0 ? a : c));
}

void InsertionSort(uint8_t* a, size_t n, size_t es, Cmp cmp) {
  for (uint8_t* pm = a + es; pm < a + n * es; pm += es)
    for (uint8_t* pl = pm; pl > a && cmp(pl - es, pl) > 0; pl -= es) Swap(pl, pl - es, es);
}

}  // namespace

void Qsort(uint8_t* a, size_t n, size_t es, Cmp cmp) {
  for (;;) {
    if (n < 7) {
      InsertionSort(a, n, es, cmp);
      return;
    }
    uint8_t* pm = a + (n / 2) * es;
    if (n > 7) {
      uint8_t* pl = a;
      uint8_t* pn = a + (n - 1) * es;
      if (n > 40) {
        const size_t d = (n / 8) * es;
        pl = Med3(pl, pl + d, pl + 2 * d, cmp);
        pm = Med3(pm - d, pm, pm + d, cmp);
        pn = Med3(pn - 2 * d, pn - d, pn, cmp);
      }
      pm = Med3(pl, pm, pn, cmp);
    }
    Swap(a, pm, es);
    uint8_t *pa = a + es, *pb = pa;
    uint8_t *pc = a + (n - 1) * es, *pd = pc;
    bool swapped = false;
    for (;;) {
      int64_t r;
      while (pb <= pc && (r = cmp(pb, a)) <= 0) {
        if (r == 0) {
          swapped = true;
          Swap(pa, pb, es);
          pa += es;
        }
        pb += es;
      }
      while (pb <= pc && (r = cmp(pc, a)) >= 0) {
        if (r == 0) {
          swapped = true;
          Swap(pc, pd, es);
          pd -= es;
        }
        pc -= es;
      }
      if (pb > pc) break;
      Swap(pb, pc, es);
      swapped = true;
      pb += es;
      pc -= es;
    }
    if (!swapped) {
      InsertionSort(a, n, es, cmp);
      return;
    }
    uint8_t* pn = a + n * es;
    ptrdiff_t r = std::min(pa - a, pb - pa);
    if (r > 0) Swap(a, pb - r, size_t(r));
    r = std::min(pd - pc, pn - pd - ptrdiff_t(es));
    if (r > 0) Swap(pb, pn - r, size_t(r));
    if ((r = pb - pa) > ptrdiff_t(es)) Qsort(a, size_t(r) / es, es, cmp);
    if ((r = pd - pc) <= ptrdiff_t(es)) return;
    a = pn - r;
    n = size_t(r) / es;
  }
}

// ---- Candidates ------------------------------------------------------------------------------------------------

namespace {

// 0xfc5360: by the action node's priority (+0xbc), highest first.
int64_t ByPriority(const uint8_t* a, const uint8_t* b) {
  const uint32_t pa = Get<uint32_t>(Get<const uint8_t*>(a, 0), 0xbc), pb = Get<uint32_t>(Get<const uint8_t*>(b, 0), 0xbc);
  if (pa < pb) return 1;
  return pb < pa ? -1 : 0;
}

// 0xfd6ab0(node, ctx + 0xc8): the context's target list of the action's multi-target shape (def +0x460), null below two
// required targets.
const uint8_t* TargetListOf(const uint8_t* node, const Context& ctx) {
  if (Get<uint32_t>(node, 0xc0) < 2) return nullptr;
  const uint8_t* shape = Get<const uint8_t*>(Get<const uint8_t*>(node, 0x18), 0x460);
  if (!shape) return ctx.b + 0xcc;
  const int32_t t = Get<int32_t>(shape, 8);
  if (t == 0x28328ab0) return ctx.b + 0xd8;
  return t == int32_t(0x854215d0) ? ctx.b + 0xe4 : ctx.b + 0xcc;
}

// The default position 0x14ac3cc60 (actor slots without an object).
constexpr Vec3 kNoPosition{-1048576.0f, -1048576.0f, -1048576.0f};

}  // namespace

void Evaluate(WamPicker& p, Candidates& out, Context& ctx, const uint8_t* block, uint64_t graph, WamPickerEngine& e) {
  (void)p;
  Instance* in = e.GraphInstance(graph);
  if (!in) return;
  ctx.at<int32_t>(0x20) = 0;
  in->Run(ctx, out);
  for (int32_t k = 0; k < out.count; ++k)
    if (out.entry[k].required > 1 && ctx.b[0xc8] == 0) {
      const uint32_t t = ctx.at<uint32_t>(0x8c);
      e.TargetList1(ctx.b + 0xcc, t);
      e.TargetList2(ctx.b + 0xd8, t);
      e.TargetList3(ctx.b + 0xe4, t);
      ctx.b[0xc8] = 1;
      break;
    }
  if (ctx.at<int32_t>(0xd4) <= 1) return;
  uint8_t saved[0x58];
  std::memcpy(saved, ctx.b + 0x70, sizeof saved);
  int32_t seen[8] = {Get<int32_t>(block, 0), 0, 0, 0, 0, 0, 0, 0};
  int32_t seenCount = 1;
  for (int32_t k = 0; k < out.count; ++k) {
    const Candidate& c = out.entry[k];
    if (!(c.required > 1 && int32_t(c.targetCount) < int32_t(c.required))) continue;
    const uint8_t* list = TargetListOf(c.node, ctx);
    if (!list) continue;
    const int32_t n = Get<int32_t>(list, 8);
    for (int32_t j = 0; j < n; ++j) {
      const int32_t t = Get<int32_t>(list, 4 * size_t(j));
      bool found = false;
      for (int32_t s = 0; s < seenCount; ++s)
        if (seen[s] == t) {
          found = true;
          break;
        }
      if (found) continue;
      if (seenCount < 8) seen[seenCount++] = t;
      uint8_t b2[0x50];
      std::memcpy(b2, block, sizeof b2);
      Put<int32_t>(b2, 0, t);
      if (const uint64_t actor = e.ActorOf(uint32_t(t))) {
        const uint8_t* m = e.MatrixOf(actor);
        const Vec3 pos = m ? Get<Vec3>(m, 0x30) : kNoPosition;
        Put<float>(b2, 0x30, pos.x);
        Put<float>(b2, 0x34, pos.y);
        Put<float>(b2, 0x38, pos.z);
      }
      e.TargetContext(&p, ctx.b + 0x70, b2);
      ctx.at<int32_t>(0x20) = 1;
      in->Run(ctx, out);
    }
  }
  std::memcpy(ctx.b + 0x70, saved, sizeof saved);
}

bool CollectCandidates(WamPicker& p, Candidates& out, Context& ctx, const uint8_t* block, WamPickerEngine& e) {
  wam::Candidates local{};
  for (int32_t i = 0; i < ctx.at<int32_t>(0x118); ++i) {
    Evaluate(p, local, ctx, block, ctx.at<uint64_t>(0xf8 + 8 * size_t(i)), e);
    if (local.count > 0) break;
  }
  if (local.count > 0) Qsort(reinterpret_cast<uint8_t*>(local.entry), size_t(local.count), 0x20, ByPriority);
  for (int32_t j = 0; j < local.count; ++j) {
    const Candidate& c = local.entry[j];
    if (int32_t(c.required) <= int32_t(c.targetCount) && out.count < 16) {
      Candidate& o = out.entry[out.count];
      o.node = c.node;
      o.required = c.required;
      const uint32_t n = int32_t(c.targetCount) < 2 ? c.targetCount : 2;
      o.targetCount = n;
      for (int32_t k = 0; k < int32_t(n); ++k) o.targets[k] = c.targets[k];
      o.pass = c.pass;
      ++out.count;
    }
    if (out.count > 0) {
      const int32_t next = j + 1 < local.count ? Get<int32_t>(local.entry[j + 1].node, 0xbc) : -1;
      if (Get<int32_t>(c.node, 0xbc) != next) break;
    }
  }
  return out.count > 0;
}

// ---- The action node's tag inputs 0xfd6cb0 / 0xfd6b50 -------------------------------------------------------------

namespace {

// The array member at def +member's elements (+member) and count (+member + 8), each input's pulled tag (value +8).
uint64_t TagInputs(Instance& in, uint8_t* node, uint32_t member, uint32_t cacheOff, uint8_t bit) {
  if (node[0xe0] & bit) return Get<uint64_t>(node, cacheOff);
  const int32_t index = Get<int32_t>(node, 0x10);
  const uint8_t* def = Get<const uint8_t*>(node, 0x18);
  const GraphNode& g = in.graph().nodes[index];
  const uint32_t count = Get<uint32_t>(def, member + 8);
  uint32_t k = 0;
  for (uint32_t i = 0; i < g.plugCount && k < count; ++i) {
    const GraphPlug& pl = in.graph().plugs[g.firstPlug + i];
    if (!pl.element || pl.defOff != member) continue;
    ++k;
    // The instance map lookup by the plug's id (0x3093c70) and the signal type check (0x30bc390 vf 0xf8 0x809a8c2d):
    // a plug the map lacks makes MSM2 read address 8.
    if (pl.id == 0) throw std::logic_error("wam picker: an action tag input without a plug id (MSM2 reads address 8)");
    // An unconnected element's private signal holds the element plug's own value (0x2bc2590: its +0x18; elements of
    // WAMComboTagInputPlug are 0x28 bytes).
    const uint32_t h = in.HandleOfPlug(g.firstPlug + i);
    const uint8_t* v = in.Connected(h, false) ? in.Pull(h) : Get<const uint8_t*>(def, member) + 0x28 * size_t(k - 1) + 0x18;
    const int32_t tag = Get<int32_t>(v, 8);
    if (uint32_t(tag) + 1 > 1 && tag >= 0) {
      // MSM2 sets bit tag & 63 of the word tag >> 6 from +cacheOff (tags past 63 land in the next masks).
      const size_t w = cacheOff + 8 * (uint32_t(tag) >> 6);
      if (w + 8 > 0xe0) throw std::logic_error("wam picker: an action tag past the node's masks (MSM2 writes past them): " + std::to_string(tag) + " plug " + std::to_string(pl.id) + " node " + std::to_string(index));
      Put<uint64_t>(node, w, Get<uint64_t>(node, w) | uint64_t(1) << (tag & 63));
    }
  }
  if (k != count) throw std::logic_error("wam picker: an action's tag inputs are not all in the graph");
  node[0xe0] |= bit;
  return Get<uint64_t>(node, cacheOff);
}

}  // namespace

uint64_t HeroTagsOf(Instance& in, uint8_t* node) { return TagInputs(in, node, 0x70, 0xc8, 1); }
uint64_t TargetTagsOf(Instance& in, uint8_t* node) { return TagInputs(in, node, 0x80, 0xd0, 2); }

// ---- The anim variety pick 0xfdb4d0 / 0xfda640 --------------------------------------------------------------------

namespace {

// A variety in the pick's list (0x20, 0xfd9660's 64 entries).
struct VarietyEntry {
  int32_t candidate;
  uint32_t pad04;
  const uint8_t* variety;
  uint64_t f10;
  float weight;
  uint8_t f1c;
  uint8_t pad1d[3];
};
static_assert(sizeof(VarietyEntry) == 0x20);

// The weight of a variety: 0 while in its category's cooldown or among its recent ids, else its RandomWeight (>= 0).
float VarietyWeight(const WamSystem& s, const uint8_t* v, double gameTime) {
  const WamSystem::Category& cat = CategoryOf(s, Get<int32_t>(v, 0x28));
  const uint32_t id = Get<uint32_t>(v, 0x14);
  if (const double* t = s.FindCooldown(id); t && !(gameTime - *t >= double(cat.cooldown))) return 0.0f;
  for (int32_t i = 0; i < cat.count; ++i)
    if (cat.recent[i] == id) return 0.0f;
  return MaxSS(Get<float>(v, 0x2c), 0.0f);
}

void AddVariety(std::vector<VarietyEntry>& list, std::vector<uint32_t>& keys, int32_t candidate, const uint8_t* v,
                float w, float& total) {
  const uint32_t id = Get<uint32_t>(v, 0x14);
  for (size_t j = 0; j < keys.size(); ++j)
    if (keys[j] == id) {
      const float old = list[j].weight;
      const float nw = MaxSS(old, w);
      list[j].weight = nw;
      total = (total - old) + nw;
      return;
    }
  if (list.size() >= 64) return;
  list.push_back(VarietyEntry{candidate, 0, v, 0, w, 0, {}});
  keys.push_back(id);
  total += w;
}

// 0xfda640(system, out, list, n, total, word, who).
void ChooseVariety(WamSystem& s, uint8_t out[0x20], std::vector<VarietyEntry>& list, float total, uint32_t word,
                   const uint8_t* who, WamPickerEngine& e) {
  Put<uint32_t>(out, 0, 0);
  Put<uint64_t>(out, 8, 0);
  Put<uint64_t>(out, 0x10, 0);
  Put<uint32_t>(out, 0x18, 0);
  out[0x1c] = 0;
  const int32_t n = int32_t(list.size());
  if (e.forcedVariety != 0)
    for (int32_t k = 0; k < n; ++k)
      if (e.forcedVariety == Get<int32_t>(list[k].variety, 0x14)) {
        std::memcpy(out, &list[k], 0x20);
        Put<uint32_t>(out, 0x18, 0);
        return;
      }
  std::vector<uint64_t> bits(size_t((n + 63) / 64), 0);
  const uint64_t target = e.ActorOf(Get<uint32_t>(who, 4));
  const uint64_t hero = e.ActorOf(Get<uint32_t>(who, 0));
  const uint64_t cache = Get<uint64_t>(who, 8);
  float recA = -1.0f, recB = -1.0f;
  uint8_t noRecord = 0;
  bool chk40 = false, chk41 = false, chk42 = false, chk43 = false, chk44 = false, chk45 = false, chk46 = false,
       chk47 = false, chk48 = false, fetched = false;
  uint8_t c40 = 0, c41 = 0, c42 = 0, c43 = 0, c44 = 0, c45 = 0, c46 = 0, c47 = 0, c48 = 0, web3 = 0;
  (void)cache;
  int32_t last = -1;
  for (int32_t pass = 0; pass < 2; ++pass) {
    bool any = false;
    float sum = 0.0f;
    if (n < 1) break;
    uint64_t bit = 1;
    for (int32_t k = 0; k < n; ++k, bit = bit << 1 | bit >> 63) {
      const uint8_t* v = list[k].variety;
      uint8_t excluded = 0;
      if (v[0x30] && !e.DriverCheck(target, Get<uint32_t>(v, 0x24))) {
        excluded = 1;
        goto decide;
      }
      if (v[0x40]) {
        if (!chk40) {
          chk40 = true;
          if (target)
            if (const uint8_t* wt = e.WamTargetOf(target)) c40 = (wt[0x10c] | wt[0x108]) & 1;
        }
        excluded = c40;
        if (excluded) goto decide;
      }
      if (v[0x41]) {
        if (!chk41 && (chk41 = true, target != 0) && hero != 0) {
          const uint8_t* hm = e.MatrixOf(hero);
          const uint8_t* tm = e.MatrixOf(target);
          const float hy = hm ? Get<float>(hm, 0x34) : kNoPosition.y;
          const float ty = tm ? Get<float>(tm, 0x34) : kNoPosition.y;
          const float d = std::fabs(ty - hy);
          if (!(d > 0.15f)) {
            if (c41 == 0) {
              const uint8_t* mv = e.MoverOf(target);
              if (mv && !(0.0f >= Get<float>(mv, 0x6dc)) && mv[0x45f] != 0 && !(Get<float>(mv, 0x374) >= 0.96f)) {
                c41 = 1;
                excluded = 1;
                goto decide;
              }
            }
            excluded = c41;
            if (!excluded) goto check42;
            goto decide;
          }
          c41 = 1;
          excluded = 1;
          goto decide;
        }
        excluded = c41;
        if (excluded) goto decide;
      }
    check42:
      if (v[0x42]) {
        if (!chk42) {
          chk42 = true;
          const bool user = e.UserState(0x100000);
          const uint8_t* t70 = Get<const uint8_t*>(who, 0x18);
          const uint8_t b = t70 ? (t70[0x50] >> 1 & 1) : 0;
          c42 = (user || b) ? 1 : 0;
        }
        excluded = c42;
        if (excluded) goto decide;
      }
      if (v[0x43]) {
        if (!chk43) {
          chk43 = true;
          if (e.Setting6c2978() && e.HasWeb78() && e.Web1069210() == 2) c43 = 1;
          if (e.Web10ede10(0x10)) {
            c43 = 1;
            excluded = 0;
            goto check44;
          }
        }
        excluded = c43 == 0;
        if (excluded) goto decide;
      }
    check44:
      if (v[0x44]) {
        if (!chk44) {
          chk44 = true;
          if (e.HasWeb78()) web3 = e.Web10699a0();
          if (e.Setting6c2978() && e.HasWeb78() && e.Web1069210() == 1) c44 = 1;
          if (e.Web10ede10(4)) c44 = 1;
        }
        if (!c44 || web3) {
          excluded = 1;
          goto decide;
        }
        excluded = 0;
      }
      if (v[0x45]) {
        if (!chk45) {
          chk45 = true;
          if (e.HasWeb78()) web3 = e.Web10699a0();
          if (e.Setting6c2978() && e.HasWeb78() && e.Web1069210() == 1) c45 = 1;
          if (e.Web10ede10(2)) c45 = 1;
        }
        if (!c45 || web3) {
          excluded = 1;
          goto decide;
        }
        excluded = 0;
      }
      if (v[0x46]) {
        if (!chk46) {
          chk46 = true;
          if (e.Setting6c2978() && e.HasWeb78() && e.Web1069210() == 1) c46 = 1;
          if (e.Web10ede10(1)) {
            c46 = 1;
            excluded = 0;
            goto check48;
          }
        }
        excluded = c46 == 0;
        if (excluded) goto decide;
      }
    check48:
      if (v[0x48]) {
        if (!chk48) {
          chk48 = true;
          if (e.HasEf70()) c48 = e.Ef6830();
        }
        excluded = c48 == 0;
        if (excluded) goto decide;
      }
      if (v[0x47]) {
        if (!chk47) {
          chk47 = true;
          if (e.HasEf70()) c47 = e.Ef6860();
        }
        excluded = c47 == 0;
      }
    decide:
      if (pass == 0 && !excluded) {
        if (target && !(0.0f >= Get<float>(v, 0x4c))) {
          if (!fetched && e.HasTargetRecords()) {
            if (const float* r = e.TargetRecord190(e.HandleOf(target))) {
              recA = r[0];
              recB = r[1];
            } else {
              noRecord = 1;
            }
            fetched = true;
          }
          const float lim = Get<float>(v, 0x4c);
          const bool a = !(recA >= 0.0f) || !(lim > recA);
          const bool b = v[0x50] == 0 || !(recB >= 0.0f) || !(lim >= recB);
          excluded = (a && b) ? 0 : 1;
          any = true;
        }
      }
      if (excluded) {
        bits[size_t(k) >> 6] |= bit;
        sum += list[k].weight;
      } else {
        last = k;
      }
    }
    if (last >= 0) {
      const float rem = total - sum;
      if (0.0f < rem) {
        float r = float(word >> 8) * 5.960465e-08f * rem;
        for (int32_t k = 0; k < n; ++k) {
          if (bits[size_t(k) >> 6] >> (k & 63) & 1) continue;
          if (!(r >= list[k].weight) || k == last) {
            std::memcpy(out, &list[k], 0x20);
            Put<float>(out, 0x18, rem);
            out[0x1c] = noRecord;
            return;
          }
          r -= list[k].weight;
        }
      }
      // Every remaining weight spent: the variety longest out of its cooldown (or the smallest random draw).
      double best = double(1e30f);
      int32_t bestIndex = -1;
      for (int32_t k = 0; k < n; ++k) {
        if (bits[size_t(k) >> 6] >> (k & 63) & 1) continue;
        const uint8_t* v = list[k].variety;
        double t = double(float((Get<uint32_t>(v, 0x14) ^ word) >> 8) * 5.960465e-08f);
        if (const double* c = s.FindCooldown(Get<uint32_t>(v, 0x14))) {
          const WamSystem::Category& cat = CategoryOf(s, Get<int32_t>(v, 0x28));
          if (e.gameTime - *c < double(cat.cooldown)) t = *c;
        }
        if (!(t >= best) || bestIndex < 0) {
          best = t;
          bestIndex = k;
        }
      }
      if (bestIndex >= 0) {
        std::memcpy(out, &list[size_t(bestIndex)], 0x20);
        Put<uint32_t>(out, 0x18, 0);
      }
      out[0x1c] = noRecord;
      return;
    }
    if (!any) break;
    std::fill(bits.begin(), bits.end(), 0);
  }
  out[0x1c] = noRecord;
}

}  // namespace

bool PickVariety(WamSystem& s, uint8_t out[0x20], const Candidates& c, int32_t count, const uint8_t* who,
                 WamPickerEngine& e) {
  if (count <= 0) return false;
  std::memset(out, 0, 0x20);
  std::vector<VarietyEntry> list;
  std::vector<uint32_t> keys;
  float total = 0.0f;
  for (int32_t k = 0; k < count; ++k) {
    uint8_t* node = c.entry[k].node;
    const uint8_t* def = Get<const uint8_t*>(node, 0x18);
    if (Get<uint32_t>(def, 0x124) != 0) AddVariety(list, keys, k, def + 0x110, VarietyWeight(s, def + 0x110, e.gameTime), total);
    Instance& in = *Get<Instance*>(node, 0x08);
    for (int32_t a = 0; a < Get<int32_t>(node, 0xb4); ++a) {
      const uint32_t h = Get<uint32_t>(node, 0x34 + 4 * size_t(a));
      if (!h) continue;
      const uint8_t* v = in.Pull(h);
      if (v && Get<uint32_t>(v, 0x14) != 0) AddVariety(list, keys, k, v, VarietyWeight(s, v, e.gameTime), total);
    }
  }
  const uint32_t word = s.random[0];
  if (list.empty()) {
    const int32_t idx = int32_t((uint64_t(uint32_t(count)) * word) >> 32);
    Put<int32_t>(out, 0, idx);
    Put<const uint8_t*>(out, 8, Get<const uint8_t*>(c.entry[idx].node, 0x18) + 0x110);
    Put<uint32_t>(out, 0x10, 0);
    Put<uint32_t>(out, 0x14, 0);
    Put<uint32_t>(out, 0x18, 0);
    return true;
  }
  ChooseVariety(s, out, list, total, word, who, e);
  return Get<uint64_t>(out, 8) != 0;
}

// ---- The move 0xfbdc20 -----------------------------------------------------------------------------------------

void BuildMove(WamMove& m, Candidates& c, const uint8_t* block, const Context& ctx, WamPickerEngine& e) {
  const uint64_t hero = ctx.at<uint64_t>(0);
  uint8_t pick[0x20] = {};
  uint8_t who[0x20] = {};
  Put<uint32_t>(who, 0, hero ? e.HandleOf(hero) : 0);
  Put<uint32_t>(who, 4, ctx.at<uint32_t>(0x70));
  Put<uint64_t>(who, 8, ctx.at<uint64_t>(8));
  Put<const uint8_t*>(who, 0x18, ctx.b + 0x70);
  PickVariety(e.System(), pick, c, c.count, who, e);
  const Candidate& ch = c.entry[Get<int32_t>(pick, 0)];
  uint8_t* node = ch.node;
  Instance& in = *Get<Instance*>(node, 0x08);
  m.node = node;
  m.def = Get<const uint8_t*>(node, 0x18);
  m.graph = e.GraphInstanceHandle(in);
  m.heroTags = HeroTagsOf(in, node);
  m.targetTags = TargetTagsOf(in, node);
  m.selector = Get<uint64_t>(node, 0xd8);
  const uint8_t first = (ch.pass == 2) | (m.flags & 0xfe);
  m.defId = Get<uint64_t>(m.def, 8);
  m.variety = Get<const uint8_t*>(pick, 8);
  m.f88 = 0;
  m.flags = uint8_t((pick[0x1c] & 1) << 3 | (first & 0xf7));
  m.weight = Get<float>(pick, 0x18);
  m.fa0 = 0;
  const int32_t n = int32_t(ch.targetCount) < 2 ? int32_t(ch.targetCount) : 2;
  m.targetCount = n;
  for (int32_t k = 0; k < n; ++k) m.targets[k] = ch.targets[k];
  std::memset(m.perch, 0, 8);
  m.cbFn = 0;
  m.cbOffset = 0;
  // +0x100 = -1; +0x104 is the original's uninitialized stack word (0 here).
  m.f100 = 0xffffffffull;
  std::memcpy(m.query, block, 0x50);
  const uint32_t t0 = m.targetCount > 0 ? m.targets[0] : 0;
  if (Get<uint32_t>(m.query, 0) != t0) Put<uint32_t>(m.query, 0, 0);
  if (!hero) {
    m.hero = 0;
    m.cacheHandle = 0;
  } else {
    m.hero = e.HandleOf(hero);
    m.cacheHandle = e.HeroCacheHandle();
  }
  m.kind = ctx.at<int32_t>(0x24);
  m.comboDepth = Get<int32_t>(m.def, 0x1dc);
  m.comboName = Get<uint32_t>(m.def, 0x1ec);
  m.heroCombo = ctx.at<uint64_t>(0x28);
  m.targetCombo = ctx.at<uint64_t>(0x90);
  if (m.def[0x1d8]) {
    if (const WamMove* cur = MoveOf(e.System(), ctx.at<uint32_t>(0x3c))) {
      m.comboDepth = cur->comboDepth;
      m.comboName = cur->comboName;
    } else {
      m.comboDepth = 0;
      m.comboName = 0;
    }
  }
  if (int8_t(m.selector) < 0) {
    if (const uint64_t perch = Get<uint64_t>(reinterpret_cast<const uint8_t*>(&c), 0x268)) {
      m.perchActor = e.HandleOf(perch);
      std::memcpy(m.perch, reinterpret_cast<const uint8_t*>(&c) + 0x268, 0x28);
    }
  }
  if ((m.selector >> 18 & 1) && ctx.at<uint64_t>(0x40) != 0) m.comp60 = Get<uint32_t>(ctx.at<const uint8_t*>(0x40), 0x1c);
}

}  // namespace msm2::wam
