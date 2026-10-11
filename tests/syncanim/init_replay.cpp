// Replay of the manager's creation (port/syncanim/init.cpp) on the recorded hero Starts: for every recorded Start of a hero that has not
// started (sam_start2: participant 0's flags clear), the port creates the manager from the move's Prius on a zeroed image and the fields the
// creation decides are compared with the recorded pre image of that Start (the engine's pooled bytes elsewhere stay out). The Prius is the
// raw 0x80-byte dump of the first AddGuest of the move (hook sam_add: pre prius + regs), its guest entries the AddGuest arguments of the
// same frame (rdx, r8, r9); a move without an AddGuest has an empty guest list. A HeroStateMeleeSynced move (hook syn_vf25: the state's
// +0x460..+0x46c) also has its Prius rebuilt from the state the way vf25 does (port/state/melee_synced.cpp) and compared with the dump.
// What the recording cannot check, named in the summary: the entities' component handles (the replay answers them from the recorded image).
// Usage: syncanim_init_replay <recordings> <session> [<session> ...]
#include <algorithm>
#include <array>
#include <cstdlib>
#include <stdexcept>

#include "sam_replay.h"

using namespace samreplay;

namespace {

template <class T> T At(std::span<const uint8_t> d, size_t o) {
  T v;
  std::memcpy(&v, d.data() + o, sizeof v);
  return v;
}

// The engine as the recorded pre image of the hero's Start answers it: an entity exists when its participant record names one, its components
// carry the recorded handles (a handle of 0 is a missing component), the actor matrix is the record's +0x150.
struct CreateEnv final : ReplayEnv {
  const SyncedAnimManager& want;
  alignas(16) uint8_t ents[3][0x100] = {};
  alignas(16) uint8_t comps[3][3][0x100] = {};  // entity, 0 synced / 1 platform / 2 third
  std::vector<std::array<uint32_t, 3>> entries;
  alignas(16) uint8_t entry[2][0x18] = {};
  std::vector<std::array<uint32_t, 3>> handlers;
  explicit CreateEnv(const SyncedAnimManager& w) : want(w) {
    for (int i = 0; i < 3; i++) {
      const uint32_t id = w.part[i].id;
      std::memset(ents[i], 0, sizeof ents[i]);
      const uint16_t hi = uint16_t(id >> 20 & 0x7ff);
      const uint32_t lo = id & 0xfffff;
      std::memcpy(ents[i] + 8, &hi, 2);
      std::memcpy(ents[i] + 0xc, &lo, 4);
      for (int c = 0; c < 3; c++) {
        const uint32_t h = c == 0 ? w.part[i].handle : w.part[i].handles[c - 1];
        std::memcpy(comps[i][c] + 0x1c, &h, 4);
      }
    }
  }
  int entOf(const uint8_t* p) const {
    for (int i = 0; i < 3; i++)
      if (p >= ents[i] && p < ents[i] + sizeof ents[i]) return i;
    return -1;
  }
  const uint8_t* Entity(const uint32_t* id) override {
    if (*id == 0) return nullptr;
    for (int i = 0; i < want.count; i++)
      if (want.part[i].id == *id && (want.part[i].handle | want.part[i].handles[0] | want.part[i].handles[1]) != 0) return ents[i];
    return nullptr;
  }
  void* Lookup(const void* list, uint32_t cls) {
    const int e = entOf(static_cast<const uint8_t*>(list) - 0x58);
    if (e < 0) return nullptr;
    const int c = cls == kSyncedAnimComponent ? 0 : cls == 0xc22b320 ? 1 : cls == 0xc22e2c0 ? 2 : -1;
    if (c < 0) return nullptr;
    const uint32_t h = c == 0 ? want.part[e].handle : want.part[e].handles[c - 1];
    return h != 0 ? comps[e][c] : nullptr;
  }
  void* ComponentFromList(const void* list, uint32_t cls) override { return Lookup(list, cls); }
  void* ComponentFromTable(const void*, uint32_t) override { throw std::runtime_error("a table lookup: the recorded entities use their lists"); }
  Mat4 ActorMatrix(const uint8_t* ent) override {
    const int e = ent == nullptr ? -1 : entOf(ent);
    if (e >= 0) return want.part[e].locator2;
    return want.part[0].locator2;  // the owner's: the hero's actor matrix is its record's
  }
  const uint8_t* GuestEntry(const void*, uint32_t i) override {
    std::memset(entry[i], 0, 0x18);
    std::memcpy(entry[i] + 8, entries.at(i).data(), 12);
    return entry[i];
  }
  void LocationJoint(uint8_t*, const uint8_t*, uint32_t) override { throw std::runtime_error("a sub-location: no recorded guest has one"); }
  void AddHandler(uint32_t rva, uint32_t id, uint32_t flags) override { handlers.push_back({rva, id, flags}); }
  bool EventIgnored(const uint8_t*) override { return false; }
};

struct Ev {
  uint64_t qpc;
  int kind;  // 0 syn_vf25, 1 sam_add, 2 sam_start2
  const ts::Call* call;
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings> <session>...\n", argv[0]);
    return 2;
  }
  ts::Checker k{"syncanim_init_replay"};
  uint64_t foreign = 0, starts = 0, fields = 0, priusFromState = 0, noGuests = 0, withGuests = 0, skipped = 0;
  for (int a = 2; a < argc; a++) {
    const std::string dir = std::string(argv[1]) + "/" + argv[a];
    ts::Recording rec = ts::Recording::load(dir, {"syn_vf25", "sam_add", "sam_start2", "state_enter"});
    const auto st = rec.calls("syn_vf25");
    const auto adds = rec.calls("sam_add");
    const auto starts2 = rec.calls("sam_start2");
    const auto enters = rec.calls("state_enter");
    std::vector<Ev> evs;
    for (const auto& c : st) evs.push_back({c.pre ? c.pre->qpc : c.post->qpc, 0, &c});
    for (const auto& c : adds) evs.push_back({c.pre->qpc, 1, &c});
    for (const auto& c : starts2) evs.push_back({c.pre->qpc, 2, &c});
    for (const auto& c : enters) evs.push_back({c.pre->qpc, 3, &c});
    std::sort(evs.begin(), evs.end(), [](const Ev& x, const Ev& y) { return x.qpc < y.qpc; });
    const ts::Call* state = nullptr;
    uint64_t stateRva = 0;  // the last state entered: its vtable's RVA
    std::vector<const ts::Call*> pending;  // the AddGuest calls since the last Start
    uint64_t sessionStarts = 0, before = k.failed;
    for (const Ev& e : evs) {
      if (e.kind == 0) {
        state = e.call;
        pending.clear();
        continue;
      }
      if (e.kind == 3) {
        stateRva = At<uint64_t>(e.call->pre_dump("vt"), 0) - rec.image_base;
        continue;
      }
      if (e.kind == 1) {
        pending.push_back(e.call);
        continue;
      }
      const auto pre = e.call->pre_dump("mgr");
      const SyncedAnimManager& want = *reinterpret_cast<const SyncedAnimManager*>(pre.data());
      if (want.part[0].flags & 2) continue;  // a guest's Start, or a restart
      // The Prius: the first AddGuest's dump of this move, else the state's, else the defaults of a move whose state is not recorded.
      alignas(16) uint8_t prius[0x80] = {};
      std::vector<std::array<uint32_t, 3>> entries;
      for (const ts::Call* c : pending) {
        const ts::Regs& r = c->pre_regs();
        entries.push_back({uint32_t(r.rdx), uint32_t(r.r8), uint32_t(r.r9)});
      }
      if (!pending.empty()) {
        const auto d = pending[0]->pre_dump("prius");
        std::memcpy(prius, d.data(), sizeof prius);
      } else if (state != nullptr) {
        // No guest: no AddGuest dump. The Prius from the state the way vf25 builds it (the damage mode +0x2c is the move's, taken from the recorded
        // image; +0x38 stays the default: the recorded flags bit 2 checks it).
        PriusDefaults(prius);
        const auto s = state->post_dump("st");
        const auto put32 = [&](size_t off, uint32_t v) { std::memcpy(prius + off, &v, 4); };
        put32(8, At<uint32_t>(s, 0x150));
        put32(0x20, At<uint32_t>(s, 0x464));
        put32(0x24, At<uint32_t>(s, 0x460));
        put32(0x28, (s[0x46c] >> 2) & 1u);
        { uint32_t bc0; std::memcpy(&bc0, want.raw + 0xbc0, 4); put32(0x2c, bc0); }
        prius[0x30] = (s[0x46c] >> 1) & 1u;
        put32(0x48, At<uint32_t>(s, 0x468));
      } else {
        ++skipped;
        continue;
      }
      if (state != nullptr) {
        // vf25's fields from the state: 0x464 -> +0x20, 0x460 -> +0x24, 0x46c bit 2 -> +0x28, bit 1 -> +0x30, 0x468 -> +0x48, animClass +0x150 -> +8.
        const auto s = state->post_dump("st");
        const uint32_t f460 = At<uint32_t>(s, 0x460), f464 = At<uint32_t>(s, 0x464), f468 = At<uint32_t>(s, 0x468);
        const uint8_t f46c = s[0x46c];
        const bool mine = pending.empty() || (At<uint32_t>(pending[0]->pre_dump("prius"), 8) == At<uint32_t>(s, 0x150));
        if (mine) {
          ++priusFromState;
          const PriusView v{prius};
          k.eq_u32(uint32_t(v.kind()), f464, "prius kind from the state", e.call->seq);
          k.eq_u32(uint32_t(v.mode()), f460, "prius mode from the state", e.call->seq);
          k.eq_u32(uint32_t(v.project()), (f46c >> 2) & 1u, "prius project from the state", e.call->seq);
          k.eq_u32(v.f30() & 1u, (f46c >> 1) & 1u, "prius flag from the state", e.call->seq);
          k.eq_u32(uint32_t(v.f48()), f468, "prius +0x48 from the state", e.call->seq);
          k.eq_u32(v.animClass(), At<uint32_t>(s, 0x150), "prius animClass from the state", e.call->seq);
        }
      }
      PriusView pv{prius};
      const uint32_t guestCount = uint32_t(entries.size());
      std::memcpy(prius + 0x18, &guestCount, 4);
      // The creation on a zeroed manager (the engine's component is new).
      Image img(std::span<const uint8_t>(std::vector<uint8_t>(0xcb0, 0)));
      SyncedAnimManager& m = img.m();
      const uint32_t oid = want.part[0].id;
      const uint16_t hi = uint16_t(oid >> 20 & 0x7ff);
      const uint32_t lo = oid & 0xfffff;
      std::memcpy(img.owner + 8, &hi, 2);
      std::memcpy(img.owner + 0xc, &lo, 4);
      CreateEnv env(want);
      env.entries = entries;
      GameInit(m, pv, env);
      ++starts;
      (entries.empty() ? noGuests : withGuests)++;
      // The fields the creation decides, against the recorded pre image of the hero's Start.
      const auto eq = [&](const char* what, const void* got, const void* wnt, size_t n) {
        k.eq_bytes({static_cast<const uint8_t*>(got), n}, {static_cast<const uint8_t*>(wnt), n}, what, e.call->seq);
        fields += n;
      };
      // HeroStateMeleeSynced (vtable 0x54499f0, the recorded syn_vf25 state) is the port's: everything is compared. Other state classes build
      // their managers with their own code after the shared creation: HeroStateMeleeIntoCollision (0x5449758) sets the anchor itself;
      // HeroStateMeleeTweakSync (0x544b390) sets the anchor, kind, mode and project itself (its Prius dump holds the defaults at the AddGuest).
      const bool synced = state != nullptr;
      const bool tweak = !synced && (stateRva == 0x544b390 || stateRva == 0x544b788);
      if (!synced) ++foreign;
      if (!tweak) eq("anchor settings +0xba4..0xbc0", &m.reqKind, &want.reqKind, 0x20);
      eq("cache index", &m.cacheIndex, &want.cacheIndex, 4);
      eq("sync cache identity", &m.syncCache, &want.syncCache, 0x40);
      if (synced) eq("anchor +0xc08", &m.anchor, &want.anchor, 0x40);
      eq("host index, c4c, c50", &m.hostIndex, &want.hostIndex, 12);
      eq("pending byte", &m.pending, &want.pending, 1);
      eq("c88", &m.c88, &want.c88, 4);
      const uint8_t gf = m.flags & 0x1f, wf = want.flags & 0x1f;
      eq("flags bits 0..4", &gf, &wf, 1);
      eq("c94", &m.c94, &want.c94, 4);
      eq("count", &m.count, &want.count, 4);
      for (int i = 0; i < want.count; i++) {
        const std::string p = "p" + std::to_string(i) + " ";
        eq((p + "id, handles").c_str(), &m.part[i].id, &want.part[i].id, 16);
        eq((p + "kind").c_str(), &m.part[i].kind, &want.part[i].kind, 4);
        eq((p + "clip class +0x3c").c_str(), &m.part[i].layer, &want.part[i].layer, 4);
        eq((p + "start offset").c_str(), &m.part[i].startOffset, &want.part[i].startOffset, 4);
        eq((p + "locator2").c_str(), &m.part[i].locator2, &want.part[i].locator2, 0x40);
        eq((p + "local point").c_str(), &m.part[i].localPoint, &want.part[i].localPoint, 12);
        eq((p + "motion, push vector").c_str(), &m.part[i].motion, &want.part[i].motion, 24);
        eq((p + "clip time, limit, rates").c_str(), &m.part[i].clipTime, &want.part[i].clipTime, 16);
        const uint8_t g0 = m.part[i].flags, w0 = want.part[i].flags, g1 = m.part[i].flags2 & 0x1f, w1 = want.part[i].flags2 & 0x1f;
        eq((p + "flags").c_str(), &g0, &w0, 1);
        eq((p + "flags2 bits 0..4").c_str(), &g1, &w1, 1);
      }
      std::fprintf(stderr, "  start seq %llu frame %llu: count %d, p0 flags %02x, kind/mode %d/%d, guests %zu, state %s\n", (unsigned long long)e.call->seq,
                   (unsigned long long)e.call->frame, want.count, want.part[0].flags, want.reqKind, want.reqMode, entries.size(), state ? "yes" : "no");
      state = nullptr;
      pending.clear();
      sessionStarts++;
    }
    std::fprintf(stderr, "%s: %llu hero Starts replayed, %llu failed\n", argv[a], (unsigned long long)sessionStarts,
                 (unsigned long long)(k.failed - before));
  }
  std::fprintf(stderr, "%llu foreign-state Starts (anchor not compared)\n", (unsigned long long)foreign);
  std::fprintf(stderr, "%llu Starts (%llu without guests, %llu with), %llu bytes compared, %llu Priuses checked against vf25's state fields, %llu skipped (no Prius source)\n",
               (unsigned long long)starts, (unsigned long long)noGuests, (unsigned long long)withGuests, (unsigned long long)fields,
               (unsigned long long)priusFromState, (unsigned long long)skipped);
  return k.report();
}
