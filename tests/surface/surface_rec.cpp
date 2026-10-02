// MovingSurface Move 0x352f7a0 on the traffic of dev/surface-street-2: every update of a surface, from its
// recorded state before the update (hook ms_update, the 0x220 bytes at rcx), must give the transform fields
// (+0x114..+0x1bf) and the frame counter +0x214 of the surface's next recorded update. The update's arguments
// are that next state's centre, orient and frame counter.
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "msm2/moving_surface.h"
#include "recording.h"

using msm2::surface::MovingSurface;

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: surface_rec <recordings dir>\n");
    return 2;
  }
  ts::set_game_mxcsr();
  const ts::Recording rec = ts::Recording::load(std::string(argv[1]) + "/dev/surface-street-2", {"ms_update"});
  std::map<uint64_t, std::vector<MovingSurface>> bySurface;
  for (const ts::Call& c : rec.calls("ms_update")) {
    MovingSurface s;
    const auto d = c.pre_dump("ms");
    if (d.size() != sizeof s) __builtin_trap();
    std::memcpy(&s, d.data(), sizeof s);
    bySurface[c.pre->dumps[0].addr].push_back(s);
  }
  ts::Checker k{"surface_rec_move"};
  constexpr size_t kFrom = offsetof(MovingSurface, prevOrient), kTo = offsetof(MovingSurface, dt);
  for (const auto& [addr, l] : bySurface)
    for (size_t i = 0; i + 1 < l.size(); ++i) {
      MovingSurface s = l[i];
      const MovingSurface& next = l[i + 1];
      msm2::surface::Move(s, next.centre, next.orient, next.time);
      k.eq_bytes({(const uint8_t*)&s + kFrom, kTo - kFrom}, {(const uint8_t*)&next + kFrom, kTo - kFrom},
                 "transform", i);
      k.eq_u32(s.time, next.time, "time", i);
    }
  std::printf("(%zu surfaces)\n", bySurface.size());
  return k.report();
}
