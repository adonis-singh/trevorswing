// Replays of SyncedAnimManagerGame's update, motion and start with the engine's answers taken from the calls the recording
// holds (hooks eu_<rva> / em_<rva> / es_<rva>, re/specs/enemyreact/syncanim_env.spec, recorded only inside their parent hook):
// RecordedEnv answers each SyncedEnv call with the next top-level recorded engine call of the parent, after checking that it is
// the same engine function and that its arguments are (pointers through the arena below, class pointers against the image base,
// registers as the exe passed them). A call the port makes that the recording lacks, a recorded call the port does not make and
// every argument that differs are failures. Engine calls nested in another engine call (28d2480 inside 28cc750) are that call's
// own business and are skipped; calls inside the ported functions' own hooks (eu_36a4530, eu_16ec580, ...) are the port's.
#pragma once
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>

#include "sam_replay.h"

namespace samreplay {

struct ReplayError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// One top-level engine call of a parent with its registers and dumps.
struct EnvCall {
  uint32_t rva = 0;
  const ts::Recording* rec = nullptr;
  const ts::CallRecord* pre = nullptr;
  const ts::CallRecord* post = nullptr;

  const ts::HookDef& hook() const { return rec->hooks.at(pre->hook); }
  const ts::Dump* find(const ts::CallRecord* cr, int phase, const char* label, bool memory) const {
    for (const ts::DumpDef& d : hook().dumps) {
      if (d.phase != phase || (memory ? d.kind != 0 : d.kind != 1) || (memory && d.label != label)) continue;
      for (const ts::Dump& dd : cr->dumps)
        if (dd.id == d.id) return &dd;
    }
    return nullptr;
  }
  const ts::Regs& preRegs() const { return *reinterpret_cast<const ts::Regs*>(find(pre, 0, "", false)->data.data()); }
  const ts::Regs& postRegs() const { return *reinterpret_cast<const ts::Regs*>(find(post, 1, "", false)->data.data()); }
  // A memory dump by its label from the record of the phase (empty when it was not readable).
  std::span<const uint8_t> dump(int phase, const char* label) const {
    const ts::Dump* d = find(phase == 0 ? pre : post, phase, label, true);
    return d != nullptr && d->ok ? d->data : std::span<const uint8_t>{};
  }
};

struct Parent {
  const ts::CallRecord* pre = nullptr;
  const ts::CallRecord* post = nullptr;
  std::vector<EnvCall> calls;
};

// The engine functions whose calls the spec records inside the update, motion and start (the hooks eu_ / em_ / es_<rva>).
inline const uint32_t kRecordedEngineRvas[] = {
    0x28a8970, 0x29bd7b0, 0x29bea20, 0x29bd860, 0x28d2480, 0x28ce180, 0x28b6720, 0x28cc1a0, 0x28cc750, 0x28cc330, 0x28cc700, 0x28ce660,
    0x28ce590, 0x28cc150, 0x28d3e60, 0x28f3b50, 0x28ce990, 0x28cb870, 0x28da300, 0x3256630, 0x28d7820, 0x28d79e0, 0x3967b0, 0x2afa210,
    0x3533c10, 0x3533ae0, 0x3257000, 0x28cbd60, 0x29be8a0, 0x29be600, 0x3257200, 0x32577b0, 0x3256da0, 0x3257960};

// The parents (calls of the hook `parent`) with their top-level engine calls: hooks named <prefix><rva>. `transparent` are the
// RVAs of the ported (or soon ported) functions whose own hooks only bracket engine calls the port makes itself.
inline std::vector<Parent> CollectParents(const ts::Recording& rec, const std::string& parent, const std::string& prefix,
                                          const std::set<uint32_t>& transparent) {
  struct Open {
    uint32_t rva;
    bool engine;
    size_t index;
  };
  std::vector<Parent> out;
  std::vector<Open> stack;
  Parent* cur = nullptr;
  for (const ts::CallRecord& cr : rec.records) {
    const ts::HookDef& h = rec.hooks.at(cr.hook);
    if (h.name == parent) {
      if (cr.phase == 0) {
        out.emplace_back();
        cur = &out.back();
        cur->pre = &cr;
        stack.clear();
      } else if (cur != nullptr) {
        cur->post = &cr;
        cur = nullptr;
      }
      continue;
    }
    if (cur == nullptr || h.name.compare(0, prefix.size(), prefix) != 0) continue;
    const uint32_t rva = uint32_t(std::stoul(h.name.substr(prefix.size()), nullptr, 16));
    if (cr.phase == 0) {
      const bool inEngine = [&] {
        for (const Open& o : stack)
          if (o.engine) return true;
        return false;
      }();
      const bool container = transparent.count(rva) != 0;
      if (!container && !inEngine) {
        cur->calls.push_back({rva, &rec, &cr, nullptr});
        stack.push_back({rva, true, cur->calls.size() - 1});
      } else {
        stack.push_back({rva, !container, SIZE_MAX});
      }
    } else {
      if (stack.empty() || stack.back().rva != rva) throw ReplayError("unbalanced engine call records at " + h.name);
      if (stack.back().index != SIZE_MAX) cur->calls[stack.back().index].post = &cr;
      stack.pop_back();
    }
  }
  return out;
}

// The local copies of the game's objects: a region is a block of local memory standing for the game's memory at `rec`.
class Arena {
 public:
  struct Region {
    uint64_t rec;
    size_t size;
    uint8_t* data;
    std::vector<uint64_t> own;
  };
  Region* AddOwned(uint64_t rec, size_t size) {
    auto r = std::make_unique<Region>();
    r->rec = rec, r->size = size;
    r->own.assign((size + 7) / 8, 0);
    r->data = reinterpret_cast<uint8_t*>(r->own.data());
    regions_.push_back(std::move(r));
    return regions_.back().get();
  }
  Region* AddView(uint64_t rec, uint8_t* data, size_t size) {
    auto r = std::make_unique<Region>();
    r->rec = rec, r->size = size, r->data = data;
    regions_.push_back(std::move(r));
    return regions_.back().get();
  }
  Region* ByRec(uint64_t a) const {
    for (const auto& r : regions_)
      if (a >= r->rec && a < r->rec + r->size) return r.get();
    return nullptr;
  }
  Region* ByLocal(const void* p) const {
    const uint8_t* q = static_cast<const uint8_t*>(p);
    for (const auto& r : regions_)
      if (q >= r->data && q < r->data + r->size) return r.get();
    return nullptr;
  }
  uint8_t* Local(uint64_t a) const {
    if (a == 0) return nullptr;
    Region* r = ByRec(a);
    return r != nullptr ? r->data + (a - r->rec) : nullptr;
  }
  // The recorded address of a local pointer: 0 for null, ~0 for a pointer no region holds (a stack object).
  uint64_t Rec(const void* p) const {
    if (p == nullptr) return 0;
    Region* r = ByLocal(p);
    return r != nullptr ? r->rec + uint64_t(static_cast<const uint8_t*>(p) - r->data) : ~uint64_t(0);
  }

 private:
  std::vector<std::unique_ptr<Region>> regions_;
};

// Every memory dump of the recording by recorded address: the game's objects the port reads in place beyond what one call dumped
// (an entity's actor object, whose scale drifts by a few ulps over the take) are looked up here, in the parent's own dumps first and
// else in the nearest parent that has one.
struct GlobalMemory {
  struct Item {
    uint64_t addr;
    std::span<const uint8_t> bytes;
    uint64_t time;  // the frame of the parent that holds the dump
  };
  std::vector<Item> items;
  void Add(const Parent& p, uint64_t time) {
    for (const EnvCall& c : p.calls)
      for (const ts::CallRecord* cr : {c.pre, c.post})
        if (cr != nullptr)
          for (const ts::Dump& d : cr->dumps)
            if (d.kind == 0 && d.ok && d.addr > 0x10000 && d.addr < 0x100000000ull) items.push_back({d.addr, d.data, time});
  }
  void AddRecord(const ts::CallRecord& cr, uint64_t time) {
    for (const ts::Dump& d : cr.dumps)
      if (d.kind == 0 && d.ok && d.addr > 0x10000 && d.addr < 0x100000000ull) items.push_back({d.addr, d.data, time});
  }
  // n bytes at addr from the dump covering them that is nearest in time (earlier first); the distance in frames, or -1.
  int64_t Bytes(uint64_t addr, size_t n, uint64_t time, uint8_t* out) const {
    int64_t best = -1;
    const Item* pick = nullptr;
    for (const Item& it : items) {
      if (addr < it.addr || addr + n > it.addr + it.bytes.size()) continue;
      const int64_t dist = it.time > time ? int64_t(it.time - time) * 2 - 1 : int64_t(time - it.time) * 2;  // ties: the earlier
      if (best < 0 || dist < best) best = dist, pick = &it;
    }
    if (pick == nullptr) return -1;
    std::memcpy(out, pick->bytes.data() + (addr - pick->addr), n);
    return pick->time > time ? int64_t(pick->time - time) : int64_t(time - pick->time);
  }
  // The covering dumps just before and just after `time` (a dump in the same frame counts as both): false for a side without one.
  bool Around(uint64_t addr, size_t n, uint64_t time, uint8_t* before, uint8_t* after) const {
    const Item *lo = nullptr, *hi = nullptr;
    for (const Item& it : items) {
      if (addr < it.addr || addr + n > it.addr + it.bytes.size()) continue;
      if (it.time <= time && (lo == nullptr || it.time >= lo->time)) lo = &it;
      if (it.time >= time && (hi == nullptr || it.time <= hi->time)) hi = &it;
    }
    if (lo == nullptr || hi == nullptr) return false;
    std::memcpy(before, lo->bytes.data() + (addr - lo->addr), n);
    std::memcpy(after, hi->bytes.data() + (addr - hi->addr), n);
    return true;
  }
};

// The engine as the recording shows it for one parent.
class RecordedEnv : public SyncedEnv {
 public:
  RecordedEnv(const Parent& parent, uint64_t imageBase, const GlobalMemory& global, ts::Checker& k, uint64_t index, uint64_t time)
      : parent_(parent), base_(imageBase), global_(global), k_(k), index_(index), time_(time) {}

  Arena arena;
  uint64_t mgrRec = 0;                // the manager's recorded address
  const uint8_t* mgrLocal = nullptr;  // and its local copy
  std::set<int> blocksFromPost;      // participants whose component's root blocks (+0x538 / +0x5b0) were filled from the post image
  const std::vector<uint8_t>* post = nullptr;  // the recorded post image of the manager
  uint64_t objectAddr = 0;                       // the last actor object looked up (recorded address)
  std::function<void(uint8_t*)> patchObject;     // applied to each new actor object region (a replay that knows better)
  uint64_t calls = 0, checks = 0, objectsNotInDumps = 0, objectsFromOtherParent = 0, maxObjectDistance = 0;
  size_t cursor() const { return cursor_; }
  size_t total() const { return parent_.calls.size(); }
  // Selector inference: an entity looked up through its table (+0x80) has a selector above 0, through its list (+0x58) one of 0.
  void ScanSelectors() {
    for (const EnvCall& c : parent_.calls) {
      if (c.rva == 0x29bd860) SetSelector(c.preRegs().rcx - 0x80, 1);
      if (c.rva == 0x29bea20 || c.rva == 0x29becd0) SetSelector(c.preRegs().rcx - 0x58, 0);
    }
  }
  // The entity record at a recorded address with its 0x80 dumped bytes, the selector and the object pointer in place.
  uint8_t* EntityRegion(uint64_t rec, std::span<const uint8_t> dump) {
    Arena::Region* r = arena.ByRec(rec);
    if (r == nullptr) r = arena.AddOwned(rec, 0x100);
    if (!dump.empty()) std::memcpy(r->data, dump.data(), std::min<size_t>(dump.size(), 0x80));
    const uint16_t sel = selectors_.count(rec) != 0 ? uint16_t(selectors_.at(rec)) : uint16_t(0);
    std::memcpy(r->data + 0x88, &sel, 2);
    uint64_t obj;
    std::memcpy(&obj, r->data, 8);
    const uint8_t* local = ObjectRegion(obj);
    std::memcpy(r->data, &local, 8);
    return r->data;
  }
  // The actor object at a recorded address: its bytes from whatever dump of the recording covers them (zero otherwise).
  const uint8_t* ObjectRegion(uint64_t rec) {
    if (rec == 0) return nullptr;
    if (Arena::Region* r = arena.ByRec(rec)) return r->data + (rec - r->rec);
    Arena::Region* r = arena.AddOwned(rec, 0x100);
    const int64_t dist = global_.Bytes(rec, 0x80, time_, r->data);
    objectAddr = rec;
    if (patchObject) patchObject(r->data);
    if (dist < 0) ++objectsNotInDumps;
    else if (dist > 0) ++objectsFromOtherParent, maxObjectDistance = std::max<uint64_t>(maxObjectDistance, uint64_t(dist));
    return r->data;
  }

  // ---- argument checks ---------------------------------------------------------------------------------------------
  void Check(bool ok, const char* what, const EnvCall& c) {
    ++checks, ++k_.checked;
    if (ok) return;
    ++k_.failed;
    if (k_.failed <= 30)
      std::fprintf(stderr, "[%s] parent %llu call %zu (0x%x): %s differs\n", k_.name.c_str(), (unsigned long long)index_, cursor_ - 1,
                   c.rva, what);
  }
  void CheckPtr(const void* local, uint64_t recorded, const char* what, const EnvCall& c) {
    const uint64_t r = arena.Rec(local);
    Check(r == recorded, what, c);
  }
  void CheckBits(float v, float want, const char* what, const EnvCall& c) {
    Check(std::memcmp(&v, &want, 4) == 0, what, c);
  }
  void CheckClass(uint64_t reg, uint32_t cls, const EnvCall& c) { Check(reg - base_ == cls, "class pointer", c); }

  // ---- SyncedEnv ------------------------------------------------------------------------------------------------------
  const uint8_t* Entity(const uint32_t* id) override {
    const EnvCall& c = Next(0x28a8970, "Entity");
    if (arena.Rec(id) != ~uint64_t(0)) CheckPtr(id, c.preRegs().rcx, "Entity: id pointer", c);  // not a stack copy of the id (the motion's)
    const uint64_t rax = c.postRegs().rax;
    return rax == 0 ? nullptr : EntityRegion(rax, c.dump(1, "o_rax"));
  }
  void* Resolve(const uint32_t* h) override {
    const EnvCall& c = Next(0x29bd7b0, "Resolve");
    CheckPtr(h, c.preRegs().rcx, "Resolve: handle pointer", c);
    return Component(c);
  }
  void* ComponentFromTable(const void* table, uint32_t cls) override {
    const EnvCall& c = Next(0x29bd860, "ComponentFromTable");
    CheckPtr(table, c.preRegs().rcx, "table pointer", c);
    CheckClass(c.preRegs().rdx, cls, c);
    return Component(c);
  }
  void* ComponentFromList(const void* list, uint32_t cls) override {
    const EnvCall& c = Next(0x29bea20, "ComponentFromList");
    CheckPtr(list, c.preRegs().rcx, "list pointer", c);
    CheckClass(c.preRegs().rdx, cls, c);
    return Component(c);
  }
  bool QueryTag(void* comp, uint32_t tag) override {
    const EnvCall& c = Next(0x28cb870, "QueryTag");
    CheckPtr(comp, c.preRegs().rcx, "QueryTag: component", c);
    Check(uint32_t(c.preRegs().rdx) == tag, "QueryTag: tag", c);
    return (c.postRegs().rax & 0xff) != 0;
  }
  uint32_t GraphHandle(void* comp, int slot) override {
    const EnvCall& c = Next(0x28d2480, "GraphHandle");
    CheckPtr(static_cast<uint8_t*>(comp) + 0x70, c.preRegs().rcx, "GraphHandle: component + 0x70", c);
    Check(uint32_t(c.preRegs().r8) == uint32_t(slot), "GraphHandle: slot", c);
    const auto d = c.dump(1, "o_rdx");
    lastHandle_ = ts::at<uint32_t>(d, 0);
    return lastHandle_;
  }
  const uint8_t* LookupOwner(uint32_t handle) override {
    const EnvCall& c = Next(0x28b6720, "LookupOwner");
    Check(c.preRegs().rcx - base_ == 0xba9da60, "LookupOwner: registry", c);
    Check(uint32_t(c.preRegs().rdx) == handle, "LookupOwner: handle", c);
    const uint64_t rax = c.postRegs().rax;
    if (rax == 0) return nullptr;
    Arena::Region* r = arena.ByRec(rax);
    if (r == nullptr) r = arena.AddOwned(rax, 0x440);
    const auto d = c.dump(1, "o_rax");
    std::memcpy(r->data, d.data(), std::min<size_t>(d.size(), 0x80));
    return r->data;
  }
  float LayerTime(void* comp, int layer) override {
    const EnvCall& c = Next(0x28cc750, "LayerTime");
    CheckPtr(comp, c.preRegs().rcx, "LayerTime: component", c);
    Check(uint32_t(c.preRegs().rdx) == uint32_t(layer), "LayerTime: layer", c);
    return c.postRegs().xmm_f(0);
  }
  void SetClipRate(void* comp, float rate) override {
    const EnvCall& c = Next(0x28ce590, "SetClipRate");
    CheckPtr(comp, c.preRegs().rcx, "SetClipRate: component", c);
    CheckBits(rate, c.preRegs().xmm_f(1), "SetClipRate: rate", c);
  }
  bool PlatformQuery(Vec3* out) override {
    const EnvCall& c = Next(0x2afa210, "PlatformQuery");
    const bool ok = (c.postRegs().rax & 0xff) != 0;
    if (ok) std::memcpy(out, c.dump(1, "o_rdx").data(), sizeof *out);
    return ok;
  }
  Mat4 ActorMatrix(const uint8_t* ent) override {
    const EnvCall& c = Next(0x3967b0, "ActorMatrix");
    CheckPtr(ent, c.preRegs().rcx, "ActorMatrix: entity", c);
    Mat4 m;
    std::memcpy(&m, c.dump(1, "o_rdx").data(), sizeof m);
    return m;
  }
  Mat4 JointMatrix(const uint8_t* owner, const void* actorObject, float t, uint32_t) override {
    const EnvCall& c = Next(0x28da300, "JointMatrix");
    CheckPtr(owner, c.preRegs().rcx, "JointMatrix: graph owner", c);
    CheckPtr(actorObject, c.preRegs().r8, "JointMatrix: actor object", c);
    CheckBits(t, c.preRegs().xmm_f(3), "JointMatrix: time", c);
    Mat4 m;
    std::memcpy(&m, c.dump(1, "o_rdx").data(), sizeof m);
    return m;
  }
  void IterBegin(const void* list, ComponentIter* it, uint32_t cls) override {
    const EnvCall& c = Next(0x29be8a0, "IterBegin");
    CheckPtr(list, c.preRegs().rcx, "IterBegin: list", c);
    CheckClass(c.preRegs().r8, cls, c);
    SetIter(it, c);
  }
  void IterNext(ComponentIter* it) override {
    const EnvCall& c = Next(0x29be600, "IterNext");
    SetIter(it, c);
  }

  // The frame dt a replay computed from the recording (State_Dt's global is not hooked).
  float stateDt = 0.0f;
  float StateDt(const SyncedAnimManager&) override { return stateDt; }

  // ---- the calls the recordings of this parent do not hold: a failure when the port makes one --------------------------
#define SAM_UNRECORDED(sig) \
  sig override {            \
    throw ReplayError(std::string("port called ") + __func__ + ", which this replay has no recorded call for"); \
  }
  SAM_UNRECORDED(uint32_t InstanceHandle(void*, uint32_t))
  SAM_UNRECORDED(void SetGraphTag(void*, uint32_t, uint32_t))
  SAM_UNRECORDED(void SetSyncFlag(void*, uint32_t))
  SAM_UNRECORDED(void SetComponentTag(void*, uint32_t, uint32_t))
  SAM_UNRECORDED(const uint8_t* CurrentInstance(void*, uint32_t))
  SAM_UNRECORDED(void ReleaseGraph(void*, uint8_t))
  SAM_UNRECORDED(float LayerDuration(void*, int))
  SAM_UNRECORDED(float LayerRate(void*, int))
  SAM_UNRECORDED(void SetLayerTime(void*, float))
  SAM_UNRECORDED(EventList ConfigBegin(const uint8_t*, const uint8_t*, float))
  SAM_UNRECORDED(uint32_t EventsOfType(const uint8_t*, const uint8_t**, const uint8_t*, float, uint32_t))
  SAM_UNRECORDED(const uint8_t* EventBegin(EventClass, const uint8_t*))
  SAM_UNRECORDED(void EventEnd(EventClass, const uint8_t*))
  SAM_UNRECORDED(void SamplePose(const uint8_t*, float, uint8_t*))
  SAM_UNRECORDED(uint8_t* AppendEntry(void*))
  SAM_UNRECORDED(void OrientationHints(SyncedAnimManager&))
  SAM_UNRECORDED(Vec3 PlatformPoint(void*, const Vec3&))
  SAM_UNRECORDED(Vec3 PlatformDir(void*, const Vec3&, const Vec3&))
  SAM_UNRECORDED(float ConfigRange(const uint8_t*, const uint8_t*, uint32_t))
  SAM_UNRECORDED(void RootDelta(void*, uint8_t*, float, float))
  SAM_UNRECORDED(Vec3 ActorPosition(const SyncedAnimManager&))
  SAM_UNRECORDED(void* ComponentFromListB(const void*, uint32_t))
  SAM_UNRECORDED(bool Faa950(void*, float*))
  SAM_UNRECORDED(float E28a5370(const uint8_t*))
  SAM_UNRECORDED(Vec3 Afa230(void*, float, const Vec3&))
  SAM_UNRECORDED(Vec3 E9d9a60(void*))
  SAM_UNRECORDED(void* E3f6410())
  SAM_UNRECORDED(void* E3675360())
  SAM_UNRECORDED(void* E3675a90(void*, void*))
  SAM_UNRECORDED(const uint8_t* E3f68c0())
  SAM_UNRECORDED(const uint8_t* E3f5ba0())
  SAM_UNRECORDED(bool E3674f80(void*, uint32_t))
  SAM_UNRECORDED(Vec3 E8a2e70(void*))
  SAM_UNRECORDED(uint64_t E354cbb0(void*))
  SAM_UNRECORDED(Vec3 E3f8490(const Vec3&, const Vec3&, uint64_t, uint32_t))
  SAM_UNRECORDED(const uint8_t* GuestEntry(const void*, uint32_t))
  SAM_UNRECORDED(void LocationJoint(uint8_t*, const uint8_t*, uint32_t))
  SAM_UNRECORDED(void AddHandler(uint32_t, uint32_t, uint32_t))
  SAM_UNRECORDED(bool EventIgnored(const uint8_t*))
  SAM_UNRECORDED(void ModifierInit(void*, const SyncedAnimManager*, const Mat4*, void*))
  SAM_UNRECORDED(const Mat4* ModifierSolve(void*, float, const SyncedAnimManager*, const Mat4*, void*))
#undef SAM_UNRECORDED

 private:
  const EnvCall& Next(uint32_t rva, const char* what) {
    char buf[160];
    if (cursor_ >= parent_.calls.size()) {
      std::snprintf(buf, sizeof buf, "port made %s (0x%x) but the recording has no further call (%zu consumed)", what, rva, cursor_);
      throw ReplayError(buf);
    }
    const EnvCall& c = parent_.calls[cursor_];
    if (c.rva != rva) {
      std::snprintf(buf, sizeof buf, "port made %s (0x%x) where the recording has 0x%x (call %zu of %zu)", what, rva, c.rva, cursor_,
                    parent_.calls.size());
      throw ReplayError(buf);
    }
    ++cursor_, ++calls;
    return c;
  }
  void SetSelector(uint64_t ent, int v) {
    auto [it, fresh] = selectors_.emplace(ent, v);
    if (!fresh && it->second != v) throw ReplayError("an entity is looked up by both its table and its list");
  }
  // The component a lookup returned (the 0x80 bytes dumped at its address; the root blocks beyond are filled for Resolve).
  void* Component(const EnvCall& c) {
    const uint64_t rax = c.postRegs().rax;
    if (rax == 0) return nullptr;
    Arena::Region* r = arena.ByRec(rax);
    if (r == nullptr) r = arena.AddOwned(rax, 0x700);
    const auto d = c.dump(1, "o_rax");
    std::memcpy(r->data, d.data(), std::min<size_t>(d.size(), 0x80));
    if (c.rva == 0x29bd7b0 && post != nullptr) {
      // the root blocks the participant update copies from the component (+0x538, +0x5b0): not in any dump; the post image's
      const uint64_t h = c.preRegs().rcx;
      const int64_t off = int64_t(h) - int64_t(mgrRec) - 0x4c - 4;
      if (off >= 0 && off % 0x344 == 0 && off / 0x344 < 3) {
        const int i = int(off / 0x344);
        std::memcpy(r->data + 0x538, post->data() + 0x4c + 0x344 * i + 0x228, 0x78);
        std::memcpy(r->data + 0x5b0, post->data() + 0x4c + 0x344 * i + 0x2a0, 0x78);
        blocksFromPost.insert(i);
      }
    }
    return r->data;
  }
  void SetIter(ComponentIter* it, const EnvCall& c) {
    const auto d = c.dump(1, "o_rdx");
    uint64_t current;
    std::memcpy(&current, d.data() + 0x10, 8);
    if (current != 0) throw ReplayError("a component iterator stands on a component: no anchor modifier decoder");
    std::memset(it, 0, sizeof *it);
    it->index = ts::at<uint16_t>(d, 0x18);
    it->flag = ts::at<uint16_t>(d, 0x1a);
  }

  const Parent& parent_;
  uint64_t base_;
  const GlobalMemory& global_;
  ts::Checker& k_;
  uint64_t index_;
  uint64_t time_;
  size_t cursor_ = 0;
  uint32_t lastHandle_ = 0;
  std::map<uint64_t, int> selectors_;
};

}  // namespace samreplay
