// Oracle test of port/rangedtarget/candidates.cpp: the candidate add 0x10d8de0
// (called directly on a halo-result list) and stage 2 0x10e72b0 (the eight halo
// queries, the aim target and list, and the removal of candidates not seen)
// from Spider-Man2.exe next to the port, on random processors (candidates,
// handle map, ignore list, hero position, selection offscreen values) and the
// fake world of cworld.h. Compared: the whole processor image, the handle maps
// and the logs of every engine call. Usage: rangedtarget_candidates_oracle
// [cases] [seed]
#include "cworld.h"

using namespace rtest;
using namespace msm2;
using namespace rtest::cw;

namespace {
alignas(16) uint8_t g_proc[2][rt::kProcessorSize];

template <class T> void Both(size_t off, T v) {
  put<T>(g_proc[0] + off, v);
  put<T>(g_proc[1] + off, v);
}

void RandomProcessor(Rng &r, bool stage2) {
  uint8_t *p = g_proc[0];
  std::memset(p, 0, rt::kProcessorSize);
  for (size_t b = 0; b < 0xa400; b += 8)
    put<uint64_t>(p + b, r.next());
  put64(p + 0x48, w.cache);
  put64(w.cache + 0x128, w.aim);
  put64(p + rt::off::kSelection, w.sel);
  for (size_t b = 0; b < sizeof w.sel; b += 8)
    put<uint64_t>(w.sel + b, r.next());
  put<float>(w.sel + 0x128, r.f(0, 12));
  put<float>(w.sel + 0x12c, r.f(0, 12));
  const Vec3 hero = r.chance(15) ? w.pos[r.u(kActors)]
                                 : Vec3{r.f(-8, 8), r.f(-4, 4), r.f(-8, 8)};
  put<Vec3>(p + rt::off::kHeroPosition, hero);
  if (r.chance(10))
    w.pos[r.u(kActors)] = hero;
  // the ignore list: actor handles, sometimes unknown ones
  for (auto &h : w.ignore)
    h = r.chance(80) ? ActorHandleOf(w.actor[r.u(kActors)])
                     : uint32_t(r.next());
  put64(p + 0x9fa8, w.ignore);
  put<int32_t>(p + 0x9fb0,
               r.chance(10) ? int32_t(r.u(3)) - 1 : int32_t(r.u(9)));
  p[0x9fda] = uint8_t(r.next());
  put<int32_t>(p + 0xa0f4, r.chance(40) ? 2 : int32_t(r.u(3)));
  put<uint32_t>(p + 0x54,
                r.chance(70) ? CompHandle(int(r.u(kActors)), int(r.u(kClasses)))
                             : r.u(0x80));
  // the candidates and their map
  std::memset(&w.map, 0, sizeof w.map);
  const int n = r.chance(8) ? int(0x70 + r.u(0x11)) : int(r.u(10));
  p[rt::off::kCandidateCount] = uint8_t(n);
  int used = 0;
  for (int j = 0; j < n; ++j) {
    uint8_t *c = p + rt::off::kCandidates + size_t(j) * rt::kCandidateStride;
    const int a = int(r.u(kActors));
    put<uint32_t>(c + 0x24, r.chance(75) ? ActorHandleOf(w.actor[a])
                                         : uint32_t(r.next()));
    put<uint32_t>(
        c + 4, r.chance(50)
                   ? 0
                   : (r.chance(70) ? CompHandle(a, kInvestigate) : r.u(0x80)));
    for (size_t o : {8, 0xc, 0x10, 0x14, 0x18, 0x1c, 0x20})
      put<uint32_t>(c + o, r.chance(70) ? CompHandle(a, int(r.u(kClasses)))
                                        : r.u(0x80));
    if (r.chance(50))
      put<uint32_t>(c + 0x30, get<uint32_t>(c + 0x30) & ~0x40u);
    if (used < 32 && r.chance(92)) {
      HandleMap &m = w.map[0];
      const uint32_t key = get<uint32_t>(c + 0x24);
      if (m.Find(key) < 0) {
        m.has[used] = true, m.key[used] = key, m.val[used] = uint8_t(j);
        ++used;
      } else {
        m.val[m.Find(key)] = uint8_t(j);
      }
    }
  }
  w.map[1] = w.map[0];
  // halo results (TargetData components), the aim target and list
  for (int k = 0; k < 8; ++k) {
    w.haloHandle[k] = uint32_t(k + 1) | uint32_t(r.next() & 0xffffff00u);
    put<uint32_t>(p + 0x58 + 4 * size_t(k), w.haloHandle[k]);
    w.haloCount[k] = r.chance(40) ? 0 : int(1 + r.u(r.chance(10) ? 8 : 3));
    for (int i = 0; i < 8; ++i) {
      put<uint32_t>(w.halo[k] + 8 * i, CompHandle(int(r.u(kActors)), kTarget));
      put<uint32_t>(w.halo[k] + 8 * i + 4, uint32_t(r.next()));
    }
  }
  w.aimHandle =
      r.chance(80) ? ActorHandleOf(w.actor[r.u(kActors)]) : uint32_t(r.next());
  w.aimCount = r.chance(50) ? 0 : int64_t(r.u(5));
  for (int i = 0; i < 8; ++i) {
    put<uint32_t>(w.aimList + 8 * i, r.chance(85)
                                         ? ActorHandleOf(w.actor[r.u(kActors)])
                                         : uint32_t(r.next()));
    put<uint32_t>(w.aimList + 8 * i + 4, uint32_t(r.next()));
  }
  (void)stage2;
  std::memcpy(g_proc[1], g_proc[0], rt::kProcessorSize);
}

bool Same() {
  if (std::memcmp(g_proc[0], g_proc[1], rt::kProcessorSize) ||
      w.log[0].v != w.log[1].v)
    return false;
  for (int i = 0; i < 32; ++i) {
    const HandleMap &a = w.map[0], &b = w.map[1];
    if (a.has[i] != b.has[i] ||
        (a.has[i] && (a.key[i] != b.key[i] || a.val[i] != b.val[i])))
      return false;
  }
  return true;
}
} // namespace

int main(int argc, char **argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle &o = ts::Oracle::get();
  Install(o);
  g_proc0 = g_proc[0];
  const auto add =
      o.fn<MSABI void (*)(uint64_t *, const uint8_t *, int32_t)>(0x10d8de0);
  const auto stage2 = o.fn<MSABI void (*)(uint8_t *)>(0x10e72b0);
  PortEngine engine;
  engine.proc = g_proc[1];
  Tally t[2] = {{"candidate add 0x10d8de0"}, {"stage 2 0x10e72b0"}};
  long added[2] = {}, removed[2] = {}, refreshed[2] = {};
  for (long i = 0; i < n; ++i) {
    RandomWorld(r);
    for (int which = 0; which < 2; ++which) {
      RandomProcessor(r, which == 1);
      w.log[0].clear(), w.log[1].clear();
      const int before = g_proc[0][0x7c];
      if (which == 0) {
        const int k = int(r.u(8));
        const int count = r.chance(10) ? 0 : int(r.chance(30) ? 8 : 1 + r.u(5));
        w.awarenessVar = r.chance(70) ? uint64_t(w.comp[r.u(kComps)]) : 0;
        w.offscreenVar = uint64_t(w.sel + 0x110);
        uint64_t a1[3] = {uint64_t(&w.awarenessVar), uint64_t(g_proc[0]),
                          uint64_t(&w.offscreenVar)};
        add(a1, w.halo[k], count);
        rt::AddCandidates(g_proc[1], w.awarenessVar, w.halo[k], count, engine);
      } else {
        stage2(g_proc[0]);
        rt::GatherCandidates(g_proc[1], engine);
      }
      ++t[which].cases, t[which].checks += 3;
      const int after = g_proc[0][0x7c];
      added[which] += after > before, removed[which] += after < before,
          refreshed[which] += (get<uint32_t>(g_proc[0] + 0xfff4) != 0);
      if (!Same()) {
        ++t[which].bad;
        if (t[which].shown++ < 4) {
          std::fprintf(stderr, "%s case %ld\n", t[which].name, i);
          int budget = 10;
          DiffReport("proc", g_proc[0], g_proc[1], rt::kProcessorSize, &budget);
          if (w.log[0].v != w.log[1].v) {
            std::fprintf(stderr,
                         "  call logs differ (%zu vs %zu bytes); words from "
                         "the first difference, orig / port:\n",
                         w.log[0].v.size(), w.log[1].v.size());
            size_t at = 0;
            while (at < w.log[0].v.size() && at < w.log[1].v.size() &&
                   w.log[0].v[at] == w.log[1].v[at])
              ++at;
            at &= ~size_t(3);
            at = at >= 32 ? at - 32 : 0;
            for (int side = 0; side < 2; ++side) {
              std::fprintf(stderr, "   ");
              for (size_t k = at; k < at + 32 && k + 4 <= w.log[side].v.size();
                   k += 4)
                std::fprintf(stderr, " %x",
                             get<uint32_t>(w.log[side].v.data() + k));
              std::fprintf(stderr, "\n");
            }
          }
        }
      }
    }
  }
  t[0].report();
  t[1].report();
  std::printf("  candidate count grew / shrank / 0xfff4 nonzero: add %ld / %ld "
              "/ %ld, stage 2 %ld / %ld / %ld\n",
              added[0], removed[0], refreshed[0], added[1], removed[1],
              refreshed[1]);
  return t[0].bad + t[1].bad ? 1 : 0;
}
