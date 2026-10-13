// Oracle test of the creation of SyncedAnimManagerGame (port/syncanim/init.cpp): the component's vf0 0x16ec130, the base's 0x369c1d0, the
// participant record 0x369cfd0, 0x16ed1a0, 0x16ed4f0, 0x16ed1b0 and the three event handlers 0x36a0cf0, 0x16ed460, 0x16ed4a0, from
// Spider-Man2.exe next to the port on random managers, Priuses and fake entities. Engine calls are logging stubs (sam_fixture.h). Compares the
// manager and the fake objects byte for byte, the call logs and the returned values.
// Usage: syncanim_init_oracle <recordings> <test set> [cases]
#include <cmath>

#include "recording.h"
#include "sam_case.h"

using namespace sam;

namespace {

enum Which { kInit, kAddPart, kGameInit, kGuestFlags, kDetach, kSetF34, kEvAnchor, kEvOn, kEvOff, kCount };
const char* kNames[kCount] = {"InitManager", "AddParticipant", "GameInit", "GuestFlags", "Detach", "SetActionF34", "OnAnchorEvent",
                              "OnGroundOnEvent", "OnGroundOffEvent"};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  gDump = std::getenv("DBG") != nullptr;
  auto& o = ts::Oracle::get();
  patch_engine();
  const auto o_init = o.fn<MSABI void (*)(void*, const void*)>(0x369c1d0);
  const auto o_addp = o.fn<MSABI void (*)(void*, uint32_t, uint32_t, uint32_t, uint32_t)>(0x369cfd0);
  const auto o_ginit = o.fn<MSABI void (*)(void*, const void*)>(0x16ec130);
  const auto o_flags = o.fn<MSABI void (*)(void*, uint8_t, uint8_t, uint8_t)>(0x16ed4f0);
  const auto o_detach = o.fn<MSABI void (*)(void*)>(0x16ed1b0);
  const auto o_f34 = o.fn<MSABI void (*)(void*, uint32_t)>(0x16ed1a0);
  const auto o_ev = o.fn<MSABI void (*)(void*, const uint8_t*)>(0x36a0cf0);
  const auto o_evon = o.fn<MSABI void (*)(void*, const uint8_t*)>(0x16ed460);
  const auto o_evoff = o.fn<MSABI void (*)(void*, const uint8_t*)>(0x16ed4a0);
  ts::Checker k{"syncanim_init_oracle"};
  int counts[kCount] = {};
  for (int i = 0; i < n; i++) {
    Rng r(uint64_t(i) + 1);
    const int which = int(r.below(kCount));
    counts[which]++;
    setup(r);
    World& w = gw;
    Script& s = S();
    SyncedAnimManager& m = *reinterpret_cast<SyncedAnimManager*>(w.mgr);
    m.vtable = w.mgrVt;
    put<uint16_t>(w.owner + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.below(4)));
    // the creation starts from an empty manager (the exe faults past three participants)
    if (which == kInit || which == kGameInit) m.count = 0;
    if (which == kAddPart) m.count = int(r.below(3));
    // the Prius: the guest list size and entries, the settings
    for (size_t q = 0; q < sizeof w.prius; q += 4) put<uint32_t>(w.prius + q, uint32_t(r.next()));
    put<uint32_t>(w.prius + 0x18, r.chance(25) ? 0 : uint32_t(1 + r.below(4)));
    if (r.chance(60)) put<uint32_t>(w.prius + 0x20, r.below(4)), put<uint32_t>(w.prius + 0x24, r.below(9));
    if (r.chance(50)) w.prius[0x30] = uint8_t(r.below(2)), w.prius[0x38] = uint8_t(r.below(2));
    if (r.chance(60)) put<float>(w.prius + 0x34, r.chance(50) ? -1.0f : pick(r, -1, 2));
    for (auto& e : w.entries) {
      if (r.chance(50)) put<uint32_t>(e + 0x10, 0);  // no sub-location
      if (r.chance(30)) put<uint32_t>(e + 8, 0);
    }
    const uint32_t id = r.chance(60) ? uint32_t(r.next()) : uint32_t(r.below(4));
    const uint32_t kind = r.chance(70) ? uint32_t(r.below(3)) : uint32_t(r.next());
    const uint32_t cls = uint32_t(r.next()), sub = r.chance(50) ? 0 : uint32_t(r.next());
    const uint8_t b0 = r.chance(50) ? 0 : uint8_t(r.next()), b1 = uint8_t(r.next()), b2 = uint8_t(r.next());
    const uint32_t f34 = uint32_t(r.next());
    if (r.chance(50)) m.c9c = 0;
    if (r.chance(40)) put<uint64_t>(w.owner, 0);
    put<uint32_t>(w.owner + 0xc, uint32_t(r.next()));
    for (int q = 0; q < 8; q++) put<uint32_t>(w.comps[q] + 0x1c, r.chance(30) ? 0 : uint32_t(r.next()));
    s.reset();
    if (which == kEvAnchor) FillEvent(w.evobj, 1);
    if (which == kEvOn || which == kEvOff || which == kEvAnchor) {
      m.part[0].flags = uint8_t(r.chance(60) ? m.part[0].flags | 2 : m.part[0].flags & ~2);
      put<uint64_t>(w.owner, uint64_t(w.actorObj));
      w.actorObj[0x5f] = 0;
    }
    if (which == kEvOn) w.evobj[0x138] = uint8_t(r.next());
    std::memcpy(&gpre, &w, sizeof w);
    s.reset();
    switch (which) {
      case kInit: o_init(w.mgr, w.prius); break;
      case kAddPart: o_addp(w.mgr, id, kind, cls, sub); break;
      case kGameInit: o_ginit(w.mgr, w.prius); break;
      case kGuestFlags: o_flags(w.mgr, b0, b1, b2); break;
      case kDetach: o_detach(w.mgr); break;
      case kSetF34: o_f34(w.mgr, f34); break;
      case kEvAnchor: o_ev(w.mgr, w.evobj); break;
      case kEvOn: o_evon(w.mgr, w.evobj); break;
      case kEvOff: o_evoff(w.mgr, w.evobj); break;
    }
    std::memcpy(&gpost, &w, sizeof w);
    const std::vector<uint8_t> wantLog = s.log;
    std::memcpy(&w, &gpre, sizeof w);

    s.reset();
    PortEnv env;
    switch (which) {
      case kInit: InitManager(m, PriusView{w.prius}, env); break;
      case kAddPart: AddParticipant(m, id, kind, cls, sub, env); break;
      case kGameInit: GameInit(m, PriusView{w.prius}, env); break;
      case kGuestFlags: GuestFlags(m, b0, b1, b2, env); break;
      case kDetach: Detach(m, env); break;
      case kSetF34: SetActionF34(m, f34); break;
      case kEvAnchor: OnAnchorEvent(m, w.evobj, env); break;
      case kEvOn: OnGroundOnEvent(m, w.evobj, env); break;
      case kEvOff: OnGroundOffEvent(m, w.evobj, env); break;
    }
    const auto failedBefore = k.failed;
    k.eq_bytes({w.mgr, sizeof w.mgr}, {gpost.mgr, sizeof gpost.mgr}, "manager", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&w) + sizeof w.mgr, sizeof w - sizeof w.mgr},
               {reinterpret_cast<const uint8_t*>(&gpost) + sizeof w.mgr, sizeof w - sizeof w.mgr}, "objects", i);
    k.eq_bytes(s.log, wantLog, "calls", i);
    if (gDump && k.failed != failedBefore) {
      std::fprintf(stderr, "case %d %s failed\n", i, kNames[which]);
      for (size_t q = 0; q < sizeof w.mgr; q++)
        if (w.mgr[q] != gpost.mgr[q]) std::fprintf(stderr, "  mgr +%zx port %02x orig %02x\n", q, w.mgr[q], gpost.mgr[q]);
      for (const std::vector<uint8_t>* l : std::initializer_list<const std::vector<uint8_t>*>{&s.log, &wantLog}) {
        for (size_t q = 0; q < l->size(); q++) std::fprintf(stderr, "%02x%s", (*l)[q], q % 4 == 3 ? " " : "");
        std::fprintf(stderr, "\n");
      }
    }
  }
  for (int q = 0; q < kCount; q++) std::fprintf(stderr, "%s: %d cases\n", kNames[q], counts[q]);
  return k.report();
}
