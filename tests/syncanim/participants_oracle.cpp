// Oracle test of the small participant functions of SyncedAnimManagerGame (port/syncanim/participants.cpp): 0x369e370,
// 0x369e3f0, 0x36a10e0, 0x36a0940, 0x36a0970, 0x36a0c00, 0x36a0c80, 0x36a0d30, 0x36a0db0, 0x36a1040, 0x369e170,
// 0x369d610, 0x369e130, 0x36a3a10 and 0x36a2290 from Spider-Man2.exe next to the port on random managers. Engine calls are
// logging stubs (sam_fixture.h); 0x369e430 (the clip ranges, not ported yet) is one of them. Compares the manager and the
// fake objects byte for byte, the call logs and the returned values.
// Usage: syncanim_participants_oracle <recordings> <test set> [cases]
#include <cmath>

#include "recording.h"
#include "sam_case.h"

using namespace sam;

namespace {

enum Which { kFind, kDone, kJoin, kIdAt, kRate, kLocator, kXformCopy, kPlaying, kAllows, kWindow, kRelease, kQueue,
             kRetime, kSelect, kPending, kLocators, kAddTag, kUpdate, kGuestTime, kRates, kCount };
const char* kNames[kCount] = {"FindParticipant", "MarkGuestDone", "MarkPendingJoin", "IdAt", "Rate", "Locator",
                              "XformCopyOf", "IsPlaying", "Allows", "WindowOpen", "Release", "QueueAnchor", "Retime",
                              "SelectAnchor", "ApplyPending", "UpdateLocators", "AddTag", "Update", "ClampGuestTime", "CopyRates"};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  gDump = std::getenv("DBG") != nullptr;
  auto& o = ts::Oracle::get();
  patch_engine();
  const auto o_find = o.fn<MSABI void* (*)(void*, int)>(0x369e370);
  const auto o_done = o.fn<MSABI void (*)(void*, int)>(0x369e3f0);
  const auto o_join = o.fn<MSABI void (*)(void*, int)>(0x36a10e0);
  const auto o_idat = o.fn<MSABI uint32_t* (*)(void*, uint32_t*, int)>(0x36a0940);
  const auto o_rate = o.fn<MSABI float (*)(void*, int, uint8_t)>(0x36a0970);
  const auto o_loc = o.fn<MSABI Mat4* (*)(void*, Mat4*, int, uint8_t)>(0x36a0c00);
  const auto o_xc = o.fn<MSABI Mat4* (*)(void*, Mat4*, int)>(0x36a0c80);
  const auto o_play = o.fn<MSABI bool (*)(void*, int)>(0x36a0d30);
  const auto o_allows = o.fn<MSABI bool (*)(void*, int, uint32_t)>(0x36a0db0);
  const auto o_window = o.fn<MSABI bool (*)(void*, int)>(0x36a1040);
  const auto o_release = o.fn<MSABI void (*)(void*, int)>(0x369e170);
  const auto o_queue = o.fn<MSABI void (*)(void*, int, int, const uint8_t*)>(0x369d610);
  const auto o_retime = o.fn<MSABI float (*)(void*, float, float, float)>(0x369e130);
  const auto o_select = o.fn<MSABI void (*)(void*)>(0x36a3a10);
  const auto o_pending = o.fn<MSABI uint8_t (*)(void*, uint8_t)>(0x36a2290);
  const auto o_addtag = o.fn<MSABI void (*)(void*, uint32_t, uint32_t, uint8_t)>(0x369ce70);
  const auto o_gtime = o.fn<MSABI void (*)(void*, void*, void*)>(0x36a2140);
  const auto o_rates = o.fn<MSABI void (*)(void*)>(0x36a3be0);
  const auto o_update = o.fn<MSABI void (*)(void*, float)>(0x36a3d60);
  const auto o_locators = o.fn<MSABI void (*)(void*, void*, const void*, uint8_t)>(0x36a42f0);
  ts::Checker k{"syncanim_participants_oracle"};
  int counts[kCount] = {};
  for (int i = 0; i < n; i++) {
    Rng r(uint64_t(i) + 1);
    const int which = int(r.below(kCount));
    counts[which]++;
    setup(r);
    World& w = gw;
    Script& s = S();
    SyncedAnimManager& m = *reinterpret_cast<SyncedAnimManager*>(w.mgr);
    // ids from a small set so lookups find and miss; the guests' ids are all different mostly
    for (int p = 0; p < kMaxParticipants; p++) m.part[p].id = r.chance(90) ? uint32_t(1 + p + r.below(2)) : uint32_t(r.next());
    int id = r.chance(75) ? int(m.part[r.below(3)].id) : int(r.below(8));
    if (r.chance(20)) m.part[r.below(3)].kind = 0;
    if (r.chance(30)) m.part[0].flags2 &= ~1;
    m.c50 = r.chance(70) ? pick(r, -0.5f, 2.0f) : -1.0f;
    m.hostIndex = int(r.below(3));
    m.pending = r.chance(70) ? 1 : uint8_t(r.below(3));
    m.c59 = uint8_t(r.below(3));
    m.c78 = pick(r, -1, 2);
    m.pendingFlags = r.chance(15) ? 0 : r.below(8) | (r.chance(10) ? uint64_t(r.next()) << 3 : 0);
    for (auto& t : m.pendingTimes) t = pick(r, -0.5f, 1.5f);
    m.pendingHost = r.chance(80) ? r.below(4) : uint32_t(r.next());
    m.pendingKind = r.chance(60) ? int(r.below(3)) : int(r.next());
    m.pendingMode = r.chance(60) ? int(r.below(9)) : int(r.next());
    m.reqKind = int(r.below(4)), m.reqMode = int(r.below(9));
    m.kindOverride = r.chance(50) ? -1 : int(r.below(4)), m.modeOverride = r.chance(50) ? -1 : int(r.below(9));
    // the times and the clip limit equal now and then
    for (auto& p : m.part) {
      if (r.chance(20)) p.clipLimit = p.times[2];
      if (r.chance(20)) p.clipLimit = p.times[5];
      if (r.chance(10)) p.times[2] = p.times[5];
    }
    if (r.chance(25)) m.c50 = m.part[0].times[1];
    const uint32_t mask = r.chance(60) ? r.below(32) : uint32_t(r.next());
    const uint8_t which8 = r.chance(70) ? uint8_t(r.below(2)) : uint8_t(r.below(2));
    const int idx = r.chance(80) ? int(r.below(4)) : int(r.below(8)) - 2;
    const int kind = int(r.below(4)), mode = int(r.below(9));
    uint8_t change[0x40];
    for (auto& b : change) b = uint8_t(r.next());
    for (size_t q = 0x28; q < 0x3c; q += 4)
      if (q >= 0x2c) put<float>(change + q, pick(r, -0.5f, 1.5f));
    const float t = pick(r, -1, 2), a = r.chance(15) ? 1e30f : pick(r, -1, 2), b = r.chance(15) ? 1e30f : pick(r, -1, 2);
    const bool restart = r.chance(60);
    const int pi = int(r.below(3)), pj = int(r.below(3));
    if (r.chance(30)) m.part[pj].kind = m.part[pi].kind;
    if (r.chance(40)) m.part[r.below(3)].id = m.part[r.below(3)].id;
    const float dtArg = r.chance(5) ? ext(r) : r.uni(0, 0.05f);
    m.vtable = w.mgrVt;
    put<uint16_t>(w.owner + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.below(4)));
    m.c4c = uint32_t(r.next());
    for (auto& p : m.part) if (r.chance(30)) p.flags |= 4;
    m.tagCount = r.chance(25) ? int(14 + r.below(3)) : m.tagCount;  // near the 16 entries
    for (auto& tg : m.tags) tg.hash = uint32_t(r.below(6));
    const uint32_t hashArg = uint32_t(r.below(6)), valArg = uint32_t(r.next());
    const uint8_t modeArg = uint8_t(r.below(4));
    const uint8_t force = r.chance(40) ? 1 : 0;
    const uint8_t* ent = r.chance(65) ? nullptr : w.gowners[r.below(kOwners)];
    for (auto& p : m.part) p.kind = r.chance(88) ? p.kind % 3 : uint32_t(r.below(8));  // the joint table has 8 entries
    std::memcpy(&gpre, &w, sizeof w);
    alignas(16) Mat4 outM{};
    uint64_t want = 0, got = 0;
    uint32_t idOut = 0;

    s.reset();
    switch (which) {
      case kFind: want = uint64_t(o_find(w.mgr, id)); break;
      case kDone: o_done(w.mgr, id); break;
      case kJoin: o_join(w.mgr, id); break;
      case kIdAt: o_idat(w.mgr, &idOut, idx), want = idOut; break;
      case kRate: want = bits(o_rate(w.mgr, id, which8)); break;
      case kLocator: o_loc(w.mgr, &outM, id, which8); break;
      case kXformCopy: o_xc(w.mgr, &outM, id); break;
      case kPlaying: want = o_play(w.mgr, id); break;
      case kAllows: want = o_allows(w.mgr, id, mask); break;
      case kWindow: want = o_window(w.mgr, id); break;
      case kRelease: o_release(w.mgr, id); break;
      case kQueue: o_queue(w.mgr, kind, mode, change); break;
      case kRetime: want = bits(o_retime(nullptr, t, a, b)); break;
      case kSelect: o_select(w.mgr); break;
      case kPending: want = o_pending(w.mgr, restart); break;
      case kLocators: o_locators(w.mgr, &m.part[pi], ent, force); break;
      case kAddTag: o_addtag(w.mgr, hashArg, valArg, modeArg); break;
      case kUpdate: o_update(w.mgr, dtArg); break;
      case kGuestTime: o_gtime(w.mgr, &m.part[pi], &m.part[pj]); break;
      case kRates: o_rates(w.mgr); break;
    }
    std::memcpy(&gpost, &w, sizeof w);
    const std::vector<uint8_t> wantLog = s.log;
    const Mat4 wantM = outM;
    std::memcpy(&w, &gpre, sizeof w);

    s.reset();
    PortEnv env;
    outM = {};
    switch (which) {
      case kFind: got = uint64_t(FindParticipant(m, id)); break;
      case kDone: MarkGuestDone(m, id); break;
      case kJoin: MarkPendingJoin(m, id); break;
      case kIdAt: got = IdAt(m, idx); break;
      case kRate: got = bits(Rate(m, id, which8)); break;
      case kLocator: outM = Locator(m, id, which8); break;
      case kXformCopy: outM = XformCopyOf(m, id); break;
      case kPlaying: got = IsPlaying(m, id); break;
      case kAllows: got = Allows(m, id, mask, env); break;
      case kWindow: got = WindowOpen(m, id, env); break;
      case kRelease: Release(m, id, env); break;
      case kQueue: QueueAnchor(m, kind, mode, change); break;
      case kRetime: got = bits(Retime(t, a, b)); break;
      case kSelect: SelectAnchor(m, env); break;
      case kPending: got = ApplyPending(m, restart, env); break;
      case kLocators: UpdateLocators(m, m.part[pi], ent, force, env); break;
      case kAddTag: AddTag(m, hashArg, valArg, modeArg, env); break;
      case kUpdate: Update(m, dtArg, env); break;
      case kGuestTime: ClampGuestTime(m, m.part[pi], m.part[pj], env); break;
      case kRates: CopyRates(m, env); break;
    }
    if (which == kPending || which == kPlaying || which == kAllows || which == kWindow) got &= 0xff, want &= 0xff;
    k.eq_bytes({w.mgr, sizeof w.mgr}, {gpost.mgr, sizeof gpost.mgr}, "manager", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&w) + sizeof w.mgr, sizeof w - sizeof w.mgr},
               {reinterpret_cast<const uint8_t*>(&gpost) + sizeof w.mgr, sizeof w - sizeof w.mgr}, "objects", i);
    k.eq_bytes(s.log, wantLog, "calls", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 8}, {reinterpret_cast<const uint8_t*>(&want), 8}, "result", i);
    if (which == kLocator || which == kXformCopy)
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&outM), 64}, {reinterpret_cast<const uint8_t*>(&wantM), 64}, "matrix", i);
    if (gDump && s.log != wantLog) {
      std::fprintf(stderr, "case %d %s: port log %zu bytes, original %zu\n", i, kNames[which], s.log.size(), wantLog.size());
      if (which == kLocators) {
        const SyncedAnimManager& pm = *reinterpret_cast<const SyncedAnimManager*>(gpre.mgr);
        std::fprintf(stderr, "  rec %d kind %u host %d force %d ent %p flags %02x/%02x rec0.flags %02x t1 %g t4 %g rec0 t1 %g t4 %g\n", pi,
                     pm.part[pi].kind, pm.hostIndex, force, (const void*)ent, pm.part[pi].flags, pm.part[pi].flags2,
                     pm.part[0].flags, pm.part[pi].times[1], pm.part[pi].times[4], pm.part[0].times[1], pm.part[0].times[4]);
      }
      for (const std::vector<uint8_t>* l : std::initializer_list<const std::vector<uint8_t>*>{&s.log, &wantLog}) {
        for (size_t q = 0; q < l->size(); q++) std::fprintf(stderr, "%02x%s", (*l)[q], q % 4 == 3 ? " " : "");
        std::fprintf(stderr, "\n");
      }
    }
  }
  for (int q = 0; q < kCount; q++) std::fprintf(stderr, "%s: %d cases\n", kNames[q], counts[q]);
  return k.report();
}
