// Hero animation graph runtime (0x28c7080 request, 0x28d5050 crossfades, 0x28db140 clock, 0x28d9da0 node
// durations). docs/log/anim-blend.md.
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <stdexcept>

#include "msm2/anim_initanim.h"
#include "msm2/animgraph.h"

namespace msm2::animgraph {
namespace {

[[noreturn]] void Fail(const char* what, uint32_t v = 0) {
  std::fprintf(stderr, "animgraph: %s %#x\n", what, v);
  std::abort();
}

// The audio payload types a bound graph's events hold from the install with their authored payloads (Clips::Events):
// SoundEvent, FootstepEvent, DialogEvent.
bool IsAuthoredEvent(uint32_t type) { return type == 0x3609711f || type == 0xf786c9b6 || type == 0xb3badb74; }

float Bits(uint32_t u) {
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
uint32_t Bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

// SSE maxss / minss operand order (the second operand when unordered).
float MaxSS(float a, float b) { return a > b ? a : b; }
float MinSS(float a, float b) { return a < b ? a : b; }

const float kMinDur = Bits(0x3d088889u);  // 1/30

// Node duration rule shared by every node type: d / speed, kept only when at least 1/30 s.
float Scaled(float d, float speed) {
  float r = speed > 1e-5f ? d / speed : 0.0f;
  return kMinDur <= r ? r : 0.0f;
}

template <class T>
T& At(std::vector<uint8_t>& b, uint32_t off) {
  return *reinterpret_cast<T*>(b.data() + off);
}
template <class T>
T At(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof(T));
  return v;
}
template <class T>
T At(const std::vector<uint8_t>& b, uint32_t off) { return At<T>(b.data() + off); }

// Node fields (byte offsets in the node).
enum : uint32_t { kType = 4, kFlags = 5, kDur = 0xc, kSpeed = 0x10 };

SyncRecord& Rec(std::vector<uint8_t>& b, uint32_t off) { return At<SyncRecord>(b, off + 0x14); }

// 308def0: the index of the u32 key at the start of one of n records (stride bytes apart, sorted), -1 if none.
int64_t SearchKey(const uint8_t* base, uint32_t stride, uint32_t n, uint32_t key) {
  if (!n) return -1;
  uint32_t half = n >> 1;
  const uint8_t* p = base + size_t(half) * stride;
  for (;;) {
    const uint32_t v = At<uint32_t>(p);
    if (v == key) return int64_t((p - base) / stride);
    if (v > key) {
      n = half;
      half >>= 1;
      p -= size_t(n - half) * stride;
    } else {
      n = (n - 1) >> 1;
      half = n >> 1;
      p += size_t(half + 1) * stride;
    }
    if (!n) return -1;
  }
}

// 0x28b9760: a clip's sync track value at motion record i.
float TrackValue(const ClipDef& c, uint32_t i) {
  return (float(c.sync.at(i)) * 0.0078125f + 1.0f) * Bits(0x3f808081u) - 1.0f;
}

}  // namespace

// 0x28b8830: clip c's record at clip time t. Without a sync track only the phase is written (-1).
void ClipPhaseRecord(SyncRecord& r, const ClipDef& c, float t) {
  if (c.sync.empty() || !(c.flags & 0x100)) {
    r.phase = -1.0f;
    return;
  }
  const float x = t * c.fps, k = std::floor(x);
  const int f = int(k), n = int(c.frames);
  int i, j;
  if (c.flags & 0x20) {
    i = f % n;
    j = i + 1;
  } else {
    i = std::min(std::max(f, 0), n - 1);
    j = std::min(i + 1, n - 1);
  }
  r.phase = t / c.duration;
  r.lo = TrackValue(c, uint32_t(i));
  r.hi = TrackValue(c, uint32_t(j));
  r.frac = x - k;
  r.i = uint16_t(i);
  r.j = uint16_t(j);
}

// 0x28b9c30: the clip time at which clip c's sync track crosses src's value in src's direction, scanning the motion
// frames from start phase p (when the clip and its motion have the same frame count, else from frame 0); wrap: the
// scan and the time wrap around the clip. False (time 0) without a valid src or a sync track.
bool FindSyncTime(float& out, const ClipDef& c, const SyncRecord* src, bool wrap, float p) {
  out = 0.0f;
  if (!src || src->phase < 0.0f || (c.flags & 0x300) != 0x100) return false;
  float lo = src->lo, hi = src->hi;
  if (lo == hi) {
    lo = MinSS(MaxSS(lo - Bits(0x3a83126fu), -1.0f), 1.0f);
    hi = MinSS(MaxSS(hi + Bits(0x3a83126fu), -1.0f), 1.0f);
  }
  const bool rising = hi >= lo;
  const float target = (hi - lo) * src->frac + lo;
  const int64_t n = c.motionFrames, last = (c.flags & 0x20) ? n : n - 1, m = last + 1;
  auto value = [&](int64_t i) { return float(c.sync.at(size_t(i))) * Bits(0x3c008081u) + Bits(0x3b808100u); };
  auto next = [&](int64_t i) {
    if (!wrap) return std::min(i + 1, last);
    ++i;
    return i >= m ? i - m : i < 0 ? i + m : i;
  };
  int64_t a = int64_t((uint32_t(c.frames) == n ? p : 0.0f) * float(n));
  int64_t b = wrap ? (a + 1 >= m ? a + 1 - m : a + 1) : std::min(a + 1, last);
  for (int64_t k = 0; k < n; ++k, a = next(a), b = next(b)) {
    const float va = value(a), vb = value(b);
    const bool up = vb >= va;
    if (!(rising ? up && vb >= target && va <= target : !up && va >= target && vb <= target)) continue;
    if (va == vb) return false;
    const float fa = float(a), fb = float(b);
    const float x = fa < fb ? (target - va) / (vb - va) * (fb - fa) + fa : 0.0f;
    if (wrap) {
      const float t = x / c.fps;
      out = t - std::floor(t / c.duration) * c.duration;
    } else {
      out = MinSS(MaxSS(x / c.fps, 0.0f), c.duration);
    }
    return true;
  }
  return false;
}

namespace {

// 0x28dd730: both valid: every float interpolated by w and the frames cleared; else only the phase is written (-1).
void Combine(SyncRecord& out, const SyncRecord& a, const SyncRecord& b, float w) {
  if (!(a.phase >= 0.0f) || !(b.phase >= 0.0f)) {
    out.phase = -1.0f;
    return;
  }
  out.phase = (b.phase - a.phase) * w + a.phase;
  out.lo = (b.lo - a.lo) * w + a.lo;
  out.hi = (b.hi - a.hi) * w + a.hi;
  out.frac = (b.frac - a.frac) * w + a.frac;
  out.i = out.j = 0xffff;
}

// A two-child blend's record (0x28dc2d0, 0x28ddaa0) by its mode: 1 combined at +0x34 (or the first child for
// operation +0x2c 2), 2 / 3 the first / second child when valid. STAND-IN: an invalid result is the engine's
// uninitialised stack record with phase -1; the node's previous record stands in for it.
void BlendRecord(std::vector<uint8_t>& b, uint32_t off, uint16_t a, uint16_t c, uint8_t mode) {
  SyncRecord r = Rec(b, off);
  r.phase = -1.0f;
  if (mode == 1 && At<uint8_t>(b, off + 0x2c) != 2) {
    Combine(r, Rec(b, a * 4u), Rec(b, c * 4u), At<float>(b, off + 0x34));
  } else if (mode == 1 || mode == 2) {
    if (Rec(b, a * 4u).phase >= 0.0f) r = Rec(b, a * 4u);
  } else if (mode == 3) {
    if (Rec(b, c * 4u).phase >= 0.0f) r = Rec(b, c * 4u);
  }
  Rec(b, off) = r;
}
constexpr uint16_t kNone = 0xffff;

struct Reader {
  std::vector<uint8_t> d;
  size_t o = 0;
  uint32_t U32() {
    if (o + 4 > d.size()) Fail("truncated graph data at", uint32_t(o));
    uint32_t v;
    std::memcpy(&v, d.data() + o, 4);
    o += 4;
    return v;
  }
};

}  // namespace

float ClassDef::word(int i) const { return Bits(w[i]); }

// ---- native tag sets and random choices -------------------------------------------------------------------

TagSet::TagSet() { std::memset(bytes.data() + 0xc, 0xff, 8); }
uint16_t TagSet::Flags() const { return At<uint16_t>(bytes.data()); }
uint16_t TagSet::Count() const { return At<uint16_t>(bytes.data() + 2); }
uint32_t TagSet::Print() const { return At<uint32_t>(bytes.data() + 4); }
std::pair<uint32_t, uint32_t> TagSet::Entry(uint32_t i) const {
  return {At<uint32_t>(bytes.data() + 0xc + 8 * i), At<uint32_t>(bytes.data() + 0x10 + 8 * i)};
}

namespace {
void SortEntries(uint8_t* entries, uint32_t n) {  // 3080580 with 3080840: 8-byte {key, value} by key
  std::vector<std::array<uint8_t, 8>> e(n);
  std::memcpy(e.data(), entries, 8 * size_t(n));
  std::sort(e.begin(), e.end(), [](const auto& a, const auto& b) { return At<uint32_t>(a.data()) < At<uint32_t>(b.data()); });
  std::memcpy(entries, e.data(), 8 * size_t(n));
}
}  // namespace

bool SetNativeTag(void* tags, uint32_t key, uint32_t value) {
  uint8_t* t = static_cast<uint8_t*>(tags);
  uint16_t flags = At<uint16_t>(t);
  if (key == kTagAny) {
    flags = uint16_t((flags & 0xfffc) | (value ? 2 : 0));
    std::memcpy(t, &flags, 2);
    return true;
  }
  uint16_t count = At<uint16_t>(t + 2);
  uint8_t* entries = t + 0xc;
  const int64_t i = SearchKey(entries, 8, count, key);
  if (i >= 0) {
    if (value) {
      std::memcpy(entries + 8 * i, &key, 4);
      std::memcpy(entries + 8 * i + 4, &value, 4);
    } else {
      if (const uint32_t after = uint32_t(count - i - 1)) std::memmove(entries + 8 * i, entries + 8 * i + 8, 8 * size_t(after));
      --count;
      std::memcpy(t + 2, &count, 2);  // no terminator: 28f3a60 writes one before the set is read again
    }
  } else if (value) {
    if (count > 0x5f) return false;
    std::memcpy(entries + 8 * count, &key, 4);
    std::memcpy(entries + 8 * count + 4, &value, 4);
    ++count;
    std::memcpy(t + 2, &count, 2);
    SortEntries(entries, count);
  }
  flags = uint16_t(At<uint16_t>(t) & 0xfffc);
  std::memcpy(t, &flags, 2);
  return true;
}

uint32_t NativeTagValue(const void* tags, uint32_t key) {
  const uint8_t* t = static_cast<const uint8_t*>(tags);
  const int64_t i = SearchKey(t + 0xc, 8, At<uint16_t>(t + 2), key);
  return i < 0 ? 0 : At<uint32_t>(t + 0x10 + 8 * i);
}

bool PinNativeTag(uint8_t& count, std::array<uint8_t, 0x48>& pins, const void* tags, void* merged, uint32_t key,
                  bool pin) {
  const int64_t i = SearchKey(pins.data(), 8, count, key);
  if (i >= 0) {
    if (!pin && i < int64_t(count) - 1)
      std::memmove(pins.data() + 8 * i, pins.data() + 8 * i + 8, 8 * size_t(count - i) - 8);
    return true;
  }
  if (!pin || !tags || count >= 8) return false;
  const uint32_t value = NativeTagValue(tags, key);
  std::memcpy(pins.data() + 8 * count, &key, 4);
  std::memcpy(pins.data() + 8 * count + 4, &value, 4);
  ++count;
  if (count > 1) SortEntries(pins.data(), count);
  std::memset(pins.data() + 8 * count, 0xff, 8);
  std::memset(static_cast<uint8_t*>(merged) + 8, 0, 4);
  return true;
}

uint32_t RandomStep(uint32_t rng[4]) { return anim::Xorshift128(rng); }

int32_t RandomRange(uint32_t rng[4], int32_t lo, int32_t hi) {
  const uint64_t r = RandomStep(rng);
  const int64_t base = hi >= lo ? lo : hi, span = hi >= lo ? int64_t(hi) - lo + 1 : int64_t(lo) - hi + 1;
  return int32_t(uint32_t(int64_t(r * uint64_t(span)) >> 32) + uint32_t(base));
}

uint32_t PickVariant(uint8_t flags, const uint8_t* weights, uint32_t stride, uint32_t count, uint16_t weightSum,
                     uint8_t last, uint32_t rng[4], bool noCommit) {
  if (count == 1) return 0;
  const bool avoid = !noCommit && last != 0xff;
  if (flags & 1) {
    if (!avoid) return uint32_t(RandomRange(rng, 0, int32_t(count) - 1));
    uint32_t r = uint32_t(RandomRange(rng, last + 1, int32_t(last) - 1 + int32_t(count)));
    return r < count ? r : r - count;
  }
  int64_t r = RandomRange(rng, 0, int32_t(weightSum) - 1);
  uint32_t i = 0;
  if (avoid) {
    r -= weights[size_t(stride) * last];
    for (;; ++i) {  // 28f7e37: the native walk steps one byte per variant and stops on a negative remainder
      if (i > 0xff) Fail("variant walk past the weights", i);
      if (i == last) continue;
      r -= weights[i];
      if (r < 0) return i;
    }
  }
  int64_t w = weights[0];
  while (r > w) {
    r -= w;
    ++i;
    w = weights[size_t(i) * stride];
  }
  return i;
}

uint16_t PickRandomChild(const std::vector<uint8_t>& b, uint32_t off, uint32_t rng[4]) {
  const uint32_t n = At<uint16_t>(b, off + 0x2a);
  const uint32_t kids = At<uint16_t>(b, off + 0x2c) * 4u;
  const uint16_t weights = At<uint16_t>(b, off + 0x2e);
  uint32_t i = 0;
  if (weights != 0xffff) {
    int64_t r = int64_t(uint64_t(RandomStep(rng)) << 16) >> 32;
    for (; i < n; ++i) {
      const int64_t w = At<uint16_t>(b, weights * 4u + 2 * i);
      if (r <= w) break;
      r -= w;
    }
  } else {
    if (n == 0) Fail("random select without children at", off);
    i = uint32_t(int64_t(uint64_t(RandomStep(rng)) * n) >> 32);
  }
  if (n == 0) Fail("random select without children at", off);
  return At<uint16_t>(b, kids + 2 * std::min(i, n - 1));
}

const uint32_t* ClipEvent::Field(uint32_t name) const {
  for (auto& [k, v] : fields)
    if (k == name) return &v;
  return nullptr;
}

std::shared_ptr<const Data> Data::Load(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) Fail(("cannot open " + path).c_str());
  Reader r;
  std::fseek(f, 0, SEEK_END);
  r.d.resize(size_t(std::ftell(f)));
  std::fseek(f, 0, SEEK_SET);
  if (std::fread(r.d.data(), 1, r.d.size(), f) != r.d.size()) Fail("short read");
  std::fclose(f);
  if (r.d.size() < 8 || std::memcmp(r.d.data(), "TSAG0006", 8) != 0) Fail("not a TSAG0006 file (anim/graph_data.py)");
  r.o = 8;
  auto data = std::make_shared<Data>();
  for (uint32_t n = r.U32(); n; --n) {
    ClassDef c;
    for (uint32_t& w : c.w) w = r.U32();
    uint32_t sz = r.U32();
    c.blob.assign(r.d.begin() + long(r.o), r.d.begin() + long(r.o + sz));
    r.o += sz;
    data->classes.emplace(c.hash(), std::move(c));
  }
  for (uint32_t n = r.U32(); n; --n) {
    ClipDef c;
    c.id = c.key = r.U32();
    c.kind = ClipDef::Kind(r.U32());
    if (c.kind == ClipDef::Clip || c.kind == ClipDef::Group) {
      c.key = r.U32();
      c.animset = r.U32();
    }
    if (c.kind == ClipDef::Clip) {
      c.asset = r.U32();
      c.asset |= uint64_t(r.U32()) << 32;
      c.flags = r.U32();
      c.fps = Bits(r.U32());
      c.duration = Bits(r.U32());
      c.segments = r.U32();
      c.frames = r.U32();
      c.motionFrames = r.U32();
      c.sync.resize(r.U32());
      std::memcpy(c.sync.data(), r.d.data() + r.o, c.sync.size());
      r.o += (c.sync.size() + 3) & ~size_t(3);
      c.events.resize(r.U32());
      for (ClipEvent& e : c.events) {
        e.type = r.U32();
        e.group = r.U32();
        uint32_t tk = r.U32();
        e.time = uint16_t(tk);
        e.kind = uint16_t(tk >> 16);
        e.fields.resize(r.U32());
        for (auto& [k, v] : e.fields) {
          k = r.U32();
          v = r.U32();
        }
      }
    } else if (c.kind == ClipDef::Group) {
      c.next = r.U32();
      c.defaultEntry = r.U32();
      c.group.resize(r.U32());
      for (GroupEntry& e : c.group) {
        e.tags.resize(r.U32());
        for (auto& [k, v] : e.tags) {
          k = r.U32();
          v = r.U32();
        }
        e.variants.resize(r.U32());
        for (uint32_t& v : e.variants) v = r.U32();
        e.flags = uint8_t(r.U32());
        e.weightSum = uint16_t(r.U32());
        if (r.o + e.variants.size() > r.d.size()) Fail("truncated group weights at", uint32_t(r.o));
        e.weights.assign(r.d.begin() + long(r.o), r.d.begin() + long(r.o + e.variants.size()));
        r.o += (e.variants.size() + 3) & ~size_t(3);
        // 0x28f7d90 walks the weights until its draw (below the sum) is spent: weighted records must hold their
        // weights' sum, and one without weight cannot choose among several variants.
        uint32_t sum = 0;
        for (uint8_t w : e.weights) sum += w;
        if (!(e.flags & 1) && e.variants.size() > 1 && (sum != e.weightSum || sum == 0)) Fail("group weights", c.id);
      }
    } else if (c.kind != ClipDef::Missing) {
      Fail("bad clip kind", c.kind);
    }
    if (!data->clips.emplace(c.id, std::move(c)).second) Fail("clip id written twice");
  }
  for (uint32_t n = r.U32(); n; --n) data->eventTypes.insert(r.U32());
  for (uint32_t n = r.U32(); n; --n) {
    const uint32_t type = r.U32();
    data->droppedEventTypes[type] = r.U32() != 0;
  }
  if (r.o != r.d.size()) Fail("trailing bytes in graph data");
  for (const auto& [id, c] : data->clips) {
    if (c.next != 0 && !data->clips.count(c.next)) Fail("group without its next animset's record", id);
    for (const GroupEntry& e : c.group)
      for (const uint32_t v : e.variants)
        if (const auto clip = data->clips.find(v); clip == data->clips.end() || clip->second.kind != ClipDef::Clip)
          Fail("group variant", v);
  }
  return data;
}

bool Data::CarriesEvent(uint32_t type) const {
  if (eventTypes.count(type)) return true;
  const auto dropped = droppedEventTypes.find(type);
  if (dropped == droppedEventTypes.end() || dropped->second) return false;
  char what[160];
  std::snprintf(what, sizeof what, "animgraph: clip event type %#x is on the graph's clips but not in the graph data "
                "(anim/graph_data.py EVENT_TYPES)", type);
  throw std::logic_error(what);
}

const ClassDef& Data::Class(uint32_t hash) const {
  auto it = classes.find(hash);
  if (it == classes.end()) Fail("class not in the animset", hash);
  return it->second;
}

Graph::Graph(std::shared_ptr<const Data> data, std::shared_ptr<VariantHistory> history)
    : data_(std::move(data)), history_(std::move(history)), tags_(std::make_unique<TagSet>()),
      rng_(std::make_shared<std::array<uint32_t, 4>>()) {
  anim::ResetXorshift128(rng_->data());  // 0x28cac10 -> 0x307eba0(controller + 0x480)
}

std::vector<std::pair<uint32_t, uint32_t>> Graph::Tags() const {
  std::vector<std::pair<uint32_t, uint32_t>> out;
  for (uint32_t i = 0; i < tags_->Count(); ++i) out.push_back(tags_->Entry(i));
  return out;
}

Instance* Graph::Find(uint32_t handle) const {
  for (const auto& in : inst_)
    if (in->handle == handle) return in.get();
  return nullptr;
}

Instance* Graph::CurrentMut(int layer) const {
  auto it = current_.find(layer);
  return it == current_.end() ? nullptr : Find(it->second);
}

const Instance* Graph::Current(int layer) const { return CurrentMut(layer); }

const Instance* Graph::CurrentOf(uint32_t cls) const {
  std::vector<int> layers;
  for (auto& [layer, h] : current_) layers.push_back(layer);
  std::sort(layers.begin(), layers.end());
  for (int layer : layers)
    if (const Instance* in = CurrentMut(layer); in && in->cls->hash() == cls) return in;
  return nullptr;
}

void Graph::SetLayerTime(int layer, float t) {
  Instance* in = CurrentMut(layer);
  if (!in) return;
  float u = MinSS(MaxSS(t / in->duration, 0.0f), 1.0f);
  if (in->flags & kLoop) {
    in->loops = uint16_t(int(u));
    in->phase = u - std::floor(u);
  } else {
    in->loops = 0;
    in->phase = u;
  }
  in->prevPhase = in->phase;
}

void Graph::SetInstancePhase(uint32_t handle, uint16_t loops, float phase) {
  Instance* in = Find(handle);
  if (!in) Fail("SetInstancePhase on an instance that is not live", handle);
  in->loops = loops;
  in->phase = phase;
  in->prevPhase = phase;
}

void Graph::SetInstanceRate(uint32_t handle, float rate) {
  if (Instance* in = Find(handle)) in->rate = rate;
}

void Graph::SetInstanceTag(const Instance& probe, uint32_t key, uint32_t value) {
  auto it = std::find_if(probes_.begin(), probes_.end(), [&](auto& p) { return p.get() == &probe; });
  if (it == probes_.end()) Fail("SetInstanceTag on an instance that is not a live probe", key);
  Instance* in = it->get();
  if (!SetNativeTag(in->tags->bytes.data(), key, value)) Fail("probe tag set full", key);
  BindTags(*in);
  RootNode(*in, 0, nullptr);
  in->duration = At<float>(in->blob, in->cls->root() + kDur);
}

void Graph::SetInstanceVar(const Instance& probe, uint32_t key, uint32_t bits) {
  auto it = std::find_if(probes_.begin(), probes_.end(), [&](auto& p) { return p.get() == &probe; });
  if (it == probes_.end()) Fail("SetInstanceVar on an instance that is not a live probe", key);
  Instance& in = **it;
  if (in.flags & kFrozen) return;
  const ClassDef& c = *in.cls;
  for (uint32_t i = 0; i < c.vars(); ++i) {
    const uint32_t e = c.varOff() + 12 * i;
    if (At<uint32_t>(in.blob, e) != key) continue;
    const uint8_t flags = At<uint8_t>(in.blob, e + 8);
    if (flags & 0x80) return;
    uint32_t list = flags & 1 ? At<uint16_t>(in.blob, e + 6) * 4u : e + 6;
    for (uint16_t t; (t = At<uint16_t>(in.blob, list)) != 0; list += 2) {
      if (t & 0x8000) Fail("ramp binding target", t);
      At<uint32_t>(in.blob, t * 4u) = bits;
      if (!(flags & 1)) break;
    }
    return;
  }
}

const std::vector<Instance*>& Graph::Layer(int layer) const {
  static const std::vector<Instance*> kEmpty;
  auto it = layers_.find(layer);
  return it == layers_.end() ? kEmpty : it->second;
}

// ---- variables and tags -----------------------------------------------------------------------------------

void Graph::SetTag(uint32_t key, uint32_t value) {
  if (!SetNativeTag(tags_->bytes.data(), key, value)) Fail("graph tag set full", key);
}

void Graph::SetVar(uint32_t hash, float v) { vars_[hash] = {1, Bits(v)}; }
void Graph::SetVarInt(uint32_t hash, int32_t v) { vars_[hash] = {0, uint32_t(v)}; }

std::vector<Graph::Variable> Graph::Variables() const {
  std::vector<Variable> out;
  out.reserve(vars_.size());
  for (const auto& [hash, value] : vars_) out.push_back({hash, value.type, value.bits});
  std::sort(out.begin(), out.end(), [](const Variable& a, const Variable& b) { return a.hash < b.hash; });
  return out;
}

float Graph::Var(uint32_t hash) const {
  auto it = vars_.find(hash);
  if (it == vars_.end()) return 0.0f;
  if (it->second.type != 1) Fail("int variable read as float:", hash);
  return Bits(it->second.bits);
}

int32_t Graph::VarInt(uint32_t hash) const {
  auto it = vars_.find(hash);
  if (it == vars_.end()) return 0;
  if (it->second.type != 0) Fail("float variable read as int:", hash);
  return int32_t(it->second.bits);
}

void Graph::Bind(Instance& in) const {
  if (in.flags & kFrozen) return;
  const ClassDef& c = *in.cls;
  for (uint32_t i = 0; i < c.vars(); ++i) {
    uint32_t e = c.varOff() + 12 * i;
    uint8_t flags = At<uint8_t>(in.blob, e + 8);
    if (flags & 0x80) continue;
    auto it = vars_.find(At<uint32_t>(in.blob, e));
    if (it == vars_.end()) continue;
    uint32_t list = e + 6;
    if (flags & 1) list = At<uint16_t>(in.blob, e + 6) * 4u;
    for (uint16_t t; (t = At<uint16_t>(in.blob, list)) != 0; list += 2) {
      if (t & 0x8000) Fail("ramp binding target", t);
      At<uint32_t>(in.blob, t * 4u) = it->second.bits;
      if (!(flags & 1)) break;
    }
  }
}

std::optional<uint32_t> Graph::InstanceParam(const Instance& in, uint32_t hash) const {
  const ClassDef& c = *in.cls;
  for (uint32_t i = 0; i < c.vars(); ++i) {
    uint32_t e = c.varOff() + 12 * i;
    if (At<uint32_t>(in.blob, e) != hash) continue;
    uint32_t list = At<uint8_t>(in.blob, e + 8) & 1 ? At<uint16_t>(in.blob, e + 6) * 4u : e + 6;
    return At<uint32_t>(in.blob, (At<uint16_t>(in.blob, list) & 0x7fffu) * 4u);
  }
  return std::nullopt;
}

uint32_t Graph::BoundBits(const Instance& in, uint32_t hash) const {
  if (const std::optional<uint32_t> bits = InstanceParam(in, hash)) return *bits;
  Fail("BoundBits: class does not bind", hash);
}

const TagSet& Graph::ActiveTags(Instance& in) const {
  if (in.tags) {
    if (!(in.flags & kFrozen)) {
      FingerprintTags(in.tags->bytes.data());
      if (in.pinCount) MergeNativePinnedTags(in.merged.bytes.data(), in.tags->bytes.data(), in.pins.data());
    } else {
      FingerprintTags(in.merged.bytes.data());
    }
  }
  if (!in.tags && !(in.flags & kFrozen) && !in.pinCount) Fail("instance without a tag set");
  return (in.flags & kFrozen) || in.pinCount ? in.merged : *in.tags;
}

namespace {
bool Pinned(const Instance& in, uint32_t key) { return SearchKey(in.pins.data(), 8, in.pinCount, key) >= 0; }
}  // namespace

void Graph::BindTags(Instance& in) const {  // 28d9da0's first loop
  const TagSet& set = ActiveTags(in);
  const ClassDef& c = *in.cls;
  for (uint32_t i = 0; i < c.tags(); ++i) {
    uint32_t e = c.tagOff() + 16 * i;
    uint8_t flags = At<uint8_t>(in.blob, e + 6), count = At<uint8_t>(in.blob, e + 7);
    uint16_t values = At<uint16_t>(in.blob, e + 0xc);
    const uint32_t key = At<uint32_t>(in.blob, e + 8);
    if (Pinned(in, key)) continue;
    uint32_t v = NativeTagValue(set.bytes.data(), key), idx = 0;
    if (v != 0)
      for (uint32_t k = 0; k < count; ++k) {
        uint32_t x = At<uint32_t>(in.blob, (values + k) * 4u);
        if (x == kTagAny || x == v) {
          idx = k;
          break;
        }
      }
    uint32_t list = e + 0xc;
    if (flags & 1) list = (values + count) * 4u;
    for (uint16_t t; (t = At<uint16_t>(in.blob, list)) != 0; list += 2) {
      At<uint32_t>(in.blob, t * 4u) = idx;
      if (!(flags & 1)) break;
    }
  }
}

// ---- clip groups ------------------------------------------------------------------------------------------

int64_t MatchGroupEntry(const ClipDef& c, const TagSet& tags) {
  const uint32_t n = uint32_t(c.group.size());
  const uint16_t count = tags.Count();
  // 28f7245: best tag match: every position equal or a wildcard; score = set wildcards - entry wildcards +
  // positions, the first all-wildcard entry while nothing scored.
  int64_t best = -1;
  uint32_t bestScore = 0;
  for (uint32_t e = 0; e < n; ++e) {
    const auto& et = c.group[e].tags;
    uint32_t positions = 0, entryAny = 0, setAny = 0, match = 0;
    size_t a = 0, b = 0;
    while (a < count || b < et.size()) {
      const uint32_t ka = a < count ? tags.Entry(uint32_t(a)).first : 0xffffffffu;
      const uint32_t kb = b < et.size() ? et[b].first : 0xffffffffu;
      uint32_t va, vb;
      if (ka == kb) {
        va = tags.Entry(uint32_t(a++)).second;
        vb = et[b++].second;
      } else if (ka < kb) {
        va = tags.Entry(uint32_t(a++)).second;
        vb = kTagAny;
      } else {
        va = 0;
        vb = et[b++].second;
      }
      ++positions;
      entryAny += vb == kTagAny;
      setAny += va == kTagAny;
      match += va == vb || va == kTagAny || vb == kTagAny;
    }
    const uint32_t score = setAny - entryAny + positions;
    if ((positions == entryAny && bestScore == 0) || (match == positions && score > bestScore)) {
      best = e;
      bestScore = score;
    }
  }
  if (best < 0) {
    if (c.defaultEntry == 0xffff || n == 0) return -1;
    best = std::min<uint32_t>(c.defaultEntry, n - 1);
  }
  return best;
}

ResolvedClip ResolveEntry(const Data& data, VariantHistory& history, const ClipDef& c, const TagSet& tags,
                          uint16_t prevEntry, uint32_t rng[4], bool noCommit) {
  if (c.kind == ClipDef::Clip) return {0, &c, 0xffff, false};
  if (c.kind == ClipDef::Missing) return {1, nullptr, 0xffff, false};
  bool drew = false;
  auto variant = [&](uint32_t e) {  // 0x28f7e80, then the variant's lookup in the same animset (0x308def0, 0x28f81d0)
    const GroupEntry& g = c.group[e];
    uint8_t& last = history.At(c.id, e);
    if (history.observe) history.observe(c.id, e, g, last, rng, noCommit);
    const uint32_t v = PickVariant(g.flags, g.weights.data(), 1, uint32_t(g.variants.size()), g.weightSum, last,
                                   rng, noCommit);
    drew |= g.variants.size() > 1;
    if (!noCommit) last = uint8_t(v);
    if (v >= g.variants.size()) Fail("variant pick outside the group entry", c.id);
    return &data.clips.at(g.variants[v]);
  };
  const uint32_t n = uint32_t(c.group.size());
  const uint16_t flags = tags.Flags(), count = tags.Count();
  if (flags & 2) {  // 28f71be: any mode or an empty set: a random entry, reported as no entry
    drew = true;
    const uint32_t e = uint32_t(RandomRange(rng, 0, int32_t(n) - 1));
    if (e >= n) Fail("random group entry outside the group", c.id);
    const ClipDef* clip = variant(e);
    return {0, clip, 0xffff, drew};
  }
  if (!count) return {1, nullptr, 0xffff, false};
  const int64_t best = MatchGroupEntry(c, tags);
  if (best < 0) return {1, nullptr, 0xffff, false};
  if (uint16_t(best) == prevEntry) return {2, nullptr, prevEntry, false};
  const ClipDef* clip = variant(uint32_t(best));
  return {0, clip, uint16_t(best), drew};
}

ResolvedClip ResolveClip(const Data& data, VariantHistory& history, uint32_t key, const TagSet& tags,
                         uint16_t prevEntry, uint32_t rng[4], bool noCommit) {
  const auto it = data.clips.find(key);
  if (it == data.clips.end()) Fail("clip key not in the data", key);
  // 28f8829..28f88b4: status 1 goes on to the next animset; 0 and 2 return.
  for (const ClipDef* c = &it->second;; c = &data.clips.at(c->next)) {
    const ResolvedClip r = ResolveEntry(data, history, *c, tags, prevEntry, rng, noCommit);
    if (r.status != 1 || c->next == 0) return r;
  }
}

// ---- node durations ---------------------------------------------------------------------------------------

void Graph::ClipNode(Instance& in, uint32_t off, uint8_t sync, const SyncRecord* src) const {
  std::vector<uint8_t>& b = in.blob;
  in.reachedIn[off / 4] = in.pass;
  uint16_t nflags = At<uint16_t>(b, off + 0x28);
  bool changed = false;
  if (!(nflags & 0x20)) {  // 0x28dbef0
    const TagSet* set = (in.flags & kFrozen) || in.pinCount ? &in.merged : in.tags;
    const ClipDef* old = in.clipOf[off / 4];
    uint32_t print = At<uint32_t>(b, off + 0x30);
    bool resolve;
    if (print != 0 && (in.flags & 0x22000000)) {
      resolve = !old;
    } else if (!set || !set->Print()) {
      print = 0;
      resolve = true;
    } else {
      resolve = print != set->Print() || !old;
      print = set->Print();
    }
    const uint32_t key = At<uint32_t>(b, off + 0x2c);
    if (resolve && key) {
      if (!set) Fail("clip node resolve without a tag set", key);
      const ResolvedClip r = ResolveClip(*data_, *history_, key, *set, At<uint16_t>(b, off + 0x64), in.rng,
                                         in.flags & 0x4000000);
      in.picked |= r.drew;
      if (r.status == 0) {
        At<uint32_t>(b, off + 0x30) = print;
        in.clipOf[off / 4] = r.clip;
        At<uint16_t>(b, off + 0x64) = r.entry;
      } else if (r.status == 1) {
        At<uint32_t>(b, off + 0x30) = print;
        in.clipOf[off / 4] = nullptr;
        At<uint32_t>(b, off + 0x64) = 0xffffffffu;
      }
    }
    changed = in.clipOf[off / 4] != old;
  }
  const ClipDef* clip = in.clipOf[off / 4];
  float& dur = At<float>(b, off + kDur);
  if (!clip) {
    dur = kMinDur;
    Rec(b, off) = SyncRecord{};
    return;
  }
  if ((At<uint8_t>(b, off + kFlags) & 1) || (nflags & 0x11)) {
    dur = (nflags & 0x10) ? clip->duration : 1.0f / clip->fps;
    Rec(b, off) = SyncRecord{};
    return;
  }
  if (!(sync & 1)) src = nullptr;
  if (!(sync & 1) && changed && in.updates != 0 && !(in.flags & kNoSync)) {
    sync |= 1;
    src = &in.window;
  }
  bool hit = false;
  if (sync & 1) {
    in.synced = true;
    hit = FindSyncTime(At<float>(b, off + 0x60), *clip, src, in.flags & kLoop, in.updates == 0 ? 0.0f : in.phase);
    At<float>(b, off + 0x5c) = hit ? in.phase : 0.0f;
  }
  float seg = clip->duration / float(clip->segments);
  float len;
  bool setDur = true;
  if (in.flags & kLoop) {
    len = seg;
  } else {
    float p0 = At<float>(b, off + 0x5c), start = At<float>(b, off + 0x60);
    len = (1.0f - p0) * seg > 1e-5f ? seg - start : 1e-5f;
    setDur = (in.flags & 0x4000000) || !(nflags & 0x40) || changed;
  }
  if (hit && in.updates != 0)
    dur = Scaled(in.duration, At<float>(b, off + kSpeed));
  else if (setDur)
    dur = Scaled(len, At<float>(b, off + kSpeed));
  ClipPhaseRecord(Rec(b, off), *clip, ClipTime(in, off, *clip, in.phase, in.loops));
  if (hit && in.updates != 0 && !(sync & 2)) At<float>(b, off + 0x60) -= in.step;
}

void Graph::RootNode(Instance& in, uint8_t sync, const SyncRecord* src) const {
  ++in.pass;
  Node(in, in.cls->root(), sync, src);
}

std::vector<uint32_t> ReachableNodes(const ClassDef& cls) {
  const std::vector<uint8_t>& b = cls.blob;
  std::vector<uint32_t> out, todo;
  if (cls.nodes() != 0) todo.push_back(cls.root());
  auto word = [&](uint16_t w) {
    if (w != kNone) todo.push_back(w * 4u);
  };
  while (!todo.empty()) {
    const uint32_t off = todo.back();
    todo.pop_back();
    if (std::find(out.begin(), out.end(), off) != out.end()) continue;
    out.push_back(off);
    switch (At<uint8_t>(b, off + kType)) {
      case 1:
        break;
      case 2:
        word(At<uint16_t>(b, off + 0x28));
        word(At<uint16_t>(b, off + 0x2a));
        break;
      case 5:
      case 7:
        for (uint32_t i = 0, n = At<uint16_t>(b, off + 0x2a); i < n; ++i)
          word(At<uint16_t>(b, At<uint16_t>(b, off + 0x2c) * 4u + 2 * i));
        break;
      case 9:
        for (uint32_t i = 0, n = At<uint16_t>(b, off + 0x28); i < n; ++i)
          word(At<uint16_t>(b, At<uint16_t>(b, off + 0x2a) * 4u + 2 * i));
        break;
      case 10:
        word(At<uint16_t>(b, off + 0x28));
        break;
      default:
        Fail("node type not ported", At<uint8_t>(b, off + kType));
    }
  }
  return out;
}

void Graph::Node(Instance& in, uint32_t off, uint8_t sync, const SyncRecord* src) const {
  std::vector<uint8_t>& b = in.blob;
  float speed = At<float>(b, off + kSpeed);
  float& dur = At<float>(b, off + kDur);
  auto childDur = [&](uint16_t w) { return At<float>(b, w * 4u + kDur); };
  bool canSync = in.updates != 0 && !(in.flags & kNoSync);
  switch (At<uint8_t>(b, off + kType)) {
    case 1:
      ClipNode(in, off, sync, src);
      return;
    case 2: {  // bi-blend 0x28dc2d0: the second child syncs to the first child's record
      uint16_t a = At<uint16_t>(b, off + 0x28), c = At<uint16_t>(b, off + 0x2a);
      if (a != kNone) Node(in, a * 4u, sync, src);
      if (c != kNone) Node(in, c * 4u, sync, a != kNone ? &Rec(b, a * 4u) : src);
      uint8_t mode = a != kNone ? (c != kNone ? At<uint8_t>(b, off + 0x2d) : 2) : (c != kNone ? 3 : 0);
      float da = a != kNone ? childDur(a) : 0.0f, db = c != kNone ? childDur(c) : 0.0f, d;
      if (mode == 1)
        d = (db - da) * At<float>(b, off + 0x34) + da;
      else if (mode == 2)
        d = da;
      else if (mode == 3)
        d = db;
      else
        d = 0.0f;
      BlendRecord(b, off, a, c, mode);
      dur = Scaled(d, speed);
      return;
    }
    case 5: {  // 1-D blend 0x28dc4e0
      uint16_t n = At<uint16_t>(b, off + 0x2a);
      uint32_t kids = At<uint16_t>(b, off + 0x2c) * 4u, ranges = At<uint16_t>(b, off + 0x2e) * 4u;
      auto lo = [&](uint32_t i) { return At<float>(b, ranges + 8 * i); };
      auto hi = [&](uint32_t i) { return At<float>(b, ranges + 8 * i + 4); };
      auto kid = [&](uint32_t i) { return At<uint16_t>(b, kids + 2 * i); };
      if (n == 0) Fail("empty 1-D blend at", off);
      float x = MinSS(hi(n - 1u) - 1e-5f, MaxSS(lo(0), At<float>(b, off + 0x30)));
      int first = -1, second = -1;
      for (uint32_t i = 0; i < n; ++i)
        if (lo(i) <= x && x < hi(i)) {
          first = int(i);
          if (i + 1 < n && lo(i + 1) <= x && x < hi(i + 1)) second = int(i + 1);
          break;
        }
      if (first < 0) Fail("1-D blend input outside its ranges at", off);
      int8_t& prevA = At<int8_t>(b, off + 0x34);
      int8_t& prevB = At<int8_t>(b, off + 0x35);
      float w = 0.0f;
      uint16_t ka = kid(uint32_t(first)), kb = kNone;
      bool newA, newB;
      if (second >= 0) {
        w = (x - lo(uint32_t(second))) / (hi(uint32_t(first)) - lo(uint32_t(second)));
        kb = kid(uint32_t(second));
      }
      if (second >= 0 && second != prevB && second == prevA) {
        // Keep the previous order: A stays the child that was A.
        std::swap(ka, kb);
        w = 1.0f - w;
        newA = false;
        newB = first != prevB;
        if (newB) prevB = int8_t(first);
      } else {
        newA = first != prevA;
        if (newA) prevA = int8_t(first);
        newB = second != prevB;
        if (newB) prevB = int8_t(second);
      }
      At<float>(b, off + 0x38) = w;
      // A newly active child syncs to the given record, else the instance's last window; the second child to the
      // first child's record.
      uint8_t fa = sync;
      const SyncRecord* sa = src;
      if (ka != kNone) {
        if (!(fa & 1) && newA && canSync) {
          fa |= 1;
          if (!sa) sa = &in.window;
        }
        Node(in, ka * 4u, fa, sa);
      }
      uint8_t fb = uint8_t(fa | (~(fa << 1) & 2));
      const SyncRecord* sb = ka != kNone ? &Rec(b, ka * 4u) : src;
      if (!(fb & 1) && newB && canSync) {
        fb |= 1;
        if (!sb) sb = &in.window;
      }
      if (kb != kNone) Node(in, kb * 4u, fb, sb);
      float d = kb == kNone ? childDur(ka) : (childDur(kb) - childDur(ka)) * w + childDur(ka);
      if (kb != kNone)
        Combine(Rec(b, off), Rec(b, ka * 4u), Rec(b, kb * 4u), w);
      else
        Rec(b, off) = Rec(b, ka * 4u);
      dur = Scaled(d, speed);
      return;
    }
    case 7: {  // random select 0x28dd0a0
      int16_t& cur = At<int16_t>(b, off + 0x30);
      if (cur == -1 || ((At<uint8_t>(b, off + 0x28) & 1) && (in.flags & kWrapped))) {
        cur = int16_t(PickRandomChild(b, off, in.rng));
        in.picked = true;
        if (!(in.flags & kNoSync)) sync |= 1;
      }
      Node(in, uint16_t(cur) * 4u, sync, src);
      Rec(b, off) = Rec(b, uint16_t(cur) * 4u);
      dur = Scaled(childDur(uint16_t(cur)), speed);
      return;
    }
    case 9: {  // select by index 0x28dd240
      uint16_t n = At<uint16_t>(b, off + 0x28);
      int32_t& idx = At<int32_t>(b, off + 0x2c);
      idx = std::min(std::max(idx, 0), int32_t(n) - 1);
      uint16_t kid = At<uint16_t>(b, At<uint16_t>(b, off + 0x2a) * 4u + 2u * uint32_t(idx));
      int32_t& prev = At<int32_t>(b, off + 0x30);
      if (idx != prev && canSync) {
        prev = idx;
        if (src) sync |= 1;
      }
      Node(in, kid * 4u, sync, src);
      Rec(b, off) = Rec(b, kid * 4u);
      dur = Scaled(childDur(kid), speed);
      return;
    }
    case 10: {  // mirror 0x28dcdf0: the child syncs to the mirrored record
      uint16_t kid = At<uint16_t>(b, off + 0x28);
      SyncRecord m;
      if (src) {
        m = *src;
        m.lo = -m.lo;
        m.hi = -m.hi;
      }
      Node(in, kid * 4u, sync, src ? &m : nullptr);
      SyncRecord r = Rec(b, kid * 4u);
      r.lo = -r.lo;
      r.hi = -r.hi;
      Rec(b, off) = r;
      dur = Scaled(childDur(kid), speed);
      return;
    }
    default:
      Fail("node type not ported", At<uint8_t>(b, off + kType));
  }
}

void Graph::Evaluate(Instance& in, uint32_t off, const Emit* emit, uint32_t* clipHash) const {
  std::vector<uint8_t>& b = in.blob;
  pose::Commands* cmds = emit ? &emit->cmds : nullptr;
  const uint8_t tag = uint8_t(in.layer);
  auto child = [&](uint16_t w) {  // 0x28db880: true when the child pushed a node
    const uint16_t before = cmds ? cmds->Nodes() : 0;
    Evaluate(in, w * 4u, emit, clipHash);
    return cmds && cmds->Nodes() != before;
  };
  switch (At<uint8_t>(b, off + kType)) {
    case 1: {  // 0x28dddf0
      const ClipDef* c = in.clipOf[off / 4];
      const uint16_t nflags = At<uint16_t>(b, off + 0x28);
      if (!c) {
        if (cmds) cmds->Empty(2, tag);
      } else {
        const float d = c->duration;
        float t, t0;
        uint8_t flags = 0;
        if (!(At<uint8_t>(b, off + kFlags) & 1) && !(nflags & 0x11)) {
          t = ClipTime(in, off, *c, in.phase, in.loops);
          t0 = ClipTime(in, off, *c, in.prevPhase, in.prevLoops);
          At<float>(b, off + 8) = (1.0f / d) * t;
          At<float>(b, off + 0x58) = (1.0f / d) * t0;
        } else if (!(nflags & 0x10)) {
          float f;
          if (!(At<uint8_t>(b, off + kFlags) & 1)) {
            t = float(At<int16_t>(b, off + 0x2a)) / c->fps;
            f = t / d;
          } else {
            f = MinSS(MaxSS(At<float>(b, off + 8), 0.0f), 1.0f);
            t = f * d;
          }
          t0 = t;
          At<float>(b, off + 8) = f;
          At<float>(b, off + 0x58) = f;
          flags = 4;
        } else {
          t = in.phase * d;
          t0 = in.prevPhase * d;
          At<float>(b, off + 8) = in.phase;
          At<float>(b, off + 0x58) = in.prevPhase;
        }
        if (cmds) {
          flags |= uint8_t((in.stepPhase < 0.0f ? 1 : 0) | (in.flags & kLoop ? 2 : 0));
          if (in.flags & 0x10000000) Fail("clip node of an instance with flag 0x10000000 (0x291fba0, not ported)");
          // 0x28dbef0 resolves the clip and its animset/model modifier together (0x28f87c0). A recorded blob's
          // +0x48 is a game-pool handle; the host builds the same modifier from this stack's bone data.
          if (emit->played) emit->played->insert(c->id);
          const bool bulk = !emit->attached || emit->attached->count(c->id);
          if (uint8_t* cmd = cmds->ClipModified(emit->clips.Get(*c, bulk), emit->clips.Modifier(*c),
                                               t, t, t0, flags, tag)) {
            // 28de0e4..28de267: instance/node event time mapping and delivery identity after the emitter.
            auto put = [cmd]<class T>(uint32_t offset, T value) { std::memcpy(cmd + offset, &value, sizeof value); };
            put(0x18, At<uint32_t>(b, off + 0x10));
            put(0x1c, in.duration);
            put(0x20, At<uint32_t>(b, off + 0x5c));
            put(0x24, At<uint32_t>(b, off + 0x60));
            put(0x28, in.handle);
            put(0x2c, in.cls->hash());
            put(0x30, in.flags);
          }
        }
        ClipPhaseRecord(Rec(b, off), *c, t);
        if (clipHash)
          for (uint32_t shift = 0; shift != 32; shift += 8)
            *clipHash = (*clipHash * 0x01000193u) ^ ((c->key >> shift) & 0xffu);  // 28de27a..28de2e8
      }
      At<uint16_t>(b, off + 0x28) |= 0x40;
      return;
    }
    case 2: {  // 0x28ddaa0
      uint16_t a = At<uint16_t>(b, off + 0x28), c = At<uint16_t>(b, off + 0x2a);
      const bool pa = a != kNone && child(a), pc = c != kNone && child(c);
      uint8_t* cmd = nullptr;
      if (pa && pc)
        cmd = cmds->Blend(MinSS(MaxSS(At<float>(b, off + 0x34), 0.0f), 1.0f), At<uint8_t>(b, off + 0x2c), tag,
                          At<uint8_t>(b, off + 0x2e), At<uint8_t>(b, off + 0x2f), At<uint8_t>(b, off + 0x30), false);
      const uint8_t mode = a != kNone ? (c != kNone ? At<uint8_t>(b, off + 0x2d) : 2) : (c != kNone ? 3 : 0);
      BlendRecord(b, off, a, c, mode);
      if (cmd) cmd[0x10] = mode;
      return;
    }
    case 5: {  // 0x28ddc60
      uint32_t kids = At<uint16_t>(b, off + 0x2c) * 4u;
      int8_t ia = At<int8_t>(b, off + 0x34), ib = At<int8_t>(b, off + 0x35);
      uint16_t a = ia != -1 ? At<uint16_t>(b, kids + 2u * uint32_t(ia)) : kNone;
      uint16_t c = ib != -1 ? At<uint16_t>(b, kids + 2u * uint32_t(ib)) : kNone;
      const bool pa = a != kNone && child(a), pc = c != kNone && child(c);
      uint8_t* cmd = nullptr;
      if (pa && pc)
        cmd = cmds->Blend(At<float>(b, off + 0x38), uint8_t((At<uint8_t>(b, off + 0x28) & 1) * 2 | 1), tag, 1, 1, 1,
                          false);
      else if (cmds && a == kNone && c == kNone)
        cmds->Empty(0x8000, tag);
      uint8_t mode = 0;
      if (a != kNone && c != kNone) {
        Combine(Rec(b, off), Rec(b, a * 4u), Rec(b, c * 4u), At<float>(b, off + 0x38));
        mode = 1;
      } else if (a != kNone || c != kNone) {
        Rec(b, off) = Rec(b, (a != kNone ? a : c) * 4u);
        mode = a != kNone ? 2 : 3;
      }
      if (cmd) cmd[0x10] = mode;
      return;
    }
    case 7: {  // 0x28de8d0
      uint16_t cur = At<uint16_t>(b, off + 0x30);
      child(cur);
      Rec(b, off) = Rec(b, cur * 4u);
      return;
    }
    case 9: {  // 0x28de930
      uint16_t n = At<uint16_t>(b, off + 0x28);
      int32_t idx = std::min(std::max(At<int32_t>(b, off + 0x2c), 0), int32_t(n) - 1);
      uint16_t kid = At<uint16_t>(b, At<uint16_t>(b, off + 0x2a) * 4u + 2u * uint32_t(idx));
      child(kid);
      Rec(b, off) = Rec(b, kid * 4u);
      return;
    }
    case 10: {  // 0x28de4e0
      uint16_t kid = At<uint16_t>(b, off + 0x28);
      if (child(kid)) cmds->Mirror(At<uint8_t>(b, off + 0x2a), tag);
      SyncRecord r = Rec(b, kid * 4u);
      r.lo = -r.lo;
      r.hi = -r.hi;
      Rec(b, off) = r;
      return;
    }
    default:
      Fail("node type not ported", At<uint8_t>(b, off + kType));
  }
}

// ---- events -----------------------------------------------------------------------------------------------

float Graph::ClipTime(const Instance& in, uint32_t off, const ClipDef& c, float p, uint16_t loops) const {
  const std::vector<uint8_t>& b = in.blob;
  const float d = c.duration, seg = d / float(c.segments);
  const float p0 = At<float>(b, off + 0x5c), from = At<float>(b, off + 0x60);
  if (At<uint16_t>(b, off + 0x28) & 0x10) return p * d;
  if (in.flags & kLoop) {
    float x = (float(loops % c.segments) + (p - p0)) * seg + from;
    x -= std::floor((1.0f / d) * x) * d;
    return x - std::floor((1.0f / d) * x) * d;
  }
  if (!((1.0f - p0) * seg > 1e-5f)) return seg;
  return MinSS(MaxSS(MaxSS((p - p0) / (1.0f - p0), 0.0f) * (seg - from) + from, 0.0f), seg);
}

// The events a node's commands carry (0x28d75c0 dispatch, merged by the executor 0x293c830): a clip node its
// clip's events in the query window (0x293e8c0); a two-child blend (0x28ddaa0, 0x28ddc60) that dispatched both
// children keeps each side's events by the blend command's op (+0xc) and event mode (+0xd) (0x293a7b0,
// 0x293cc30); with one child its events pass through. False when the node emits nothing.
bool Graph::NodeEvents(const Instance& in, uint32_t off, bool frame, float end, std::vector<Event>& out) const {
  const std::vector<uint8_t>& b = in.blob;
  auto blend = [&](uint32_t a, uint32_t c, uint8_t op, uint8_t mode, float w) {
    std::vector<Event> ea, ec;
    bool ha = a != kNone && NodeEvents(in, a * 4u, frame, end, ea);
    bool hc = c != kNone && NodeEvents(in, c * 4u, frame, end, ec);
    if (!ha || !hc) {
      out.insert(out.end(), ea.begin(), ea.end());
      out.insert(out.end(), ec.begin(), ec.end());
      return ha || hc;
    }
    float fa = (op == 2 || op == 3) ? 1.0f : 1.0f - w, fc = op == 3 ? 1.0f : w;
    float ta = Bits(0x3efefeffu), tc = Bits(0x3f008080u);
    bool keepA = true, keepC = true;
    if (mode == 2) ta = -1.0f, keepC = false;
    else if (mode == 3) keepA = false, tc = -1.0f;
    else if (mode == 5) ta = tc = -1.0f;
    if (keepA && ta < fa) out.insert(out.end(), ea.begin(), ea.end());
    if (keepC && tc < fc) out.insert(out.end(), ec.begin(), ec.end());
    return true;
  };
  switch (At<uint8_t>(b, off + kType)) {
    case 1: {
      const ClipDef* c = in.clipOf[off / 4];
      if (!c) return false;
      // Event times are divided by the clip node's speed and the window end is in clip time (end * speed).
      const float kInv65535 = Bits(0x37800080u);
      float d = c->duration, speed = At<float>(b, off + kSpeed);
      float scale = (d * kInv65535) / speed;
      float seg = d / float(c->segments);
      float invSeg = 1.0f / seg;
      float start = (in.flags & kLoop) ? 0.0f : At<float>(b, off + 0x60);
      auto frac = [&](float t) { return uint16_t(int32_t(((1.0f / d) * t) * 65535.0f + 0.5f)); };
      uint16_t lo = 0, hi;
      bool wrap = false;
      if (frame) {
        uint16_t nflags = At<uint16_t>(b, off + 0x28);
        if ((At<uint8_t>(b, off + kFlags) & 1) || (nflags & 1)) return true;
        float c0 = ClipTime(in, off, *c, in.prevPhase, in.prevLoops), c1 = ClipTime(in, off, *c, in.phase, in.loops);
        lo = frac(c0), hi = frac(c1), wrap = c0 > c1;
      } else {
        hi = frac(end * speed);
      }
      const std::span<const ClipEvent> events=eventSource_?eventSource_->Events(*c):std::span<const ClipEvent>(c->events);
      for (const ClipEvent& e : events) {
        if (wrap ? (e.time < lo && e.time >= hi) : e.time < lo) continue;
        if (!wrap && e.time >= hi) break;
        float t = float(e.time) * scale;
        float a = std::fabs(t);
        float r = a - std::floor(invSeg * a) * seg;
        if (!(0.0f <= t)) r = -r;
        float x = r - start;
        x -= std::floor(invSeg * x) * seg;
        float len = (in.flags & kLoop) ? seg : MaxSS(seg - start, 1e-5f);
        out.push_back(Event{&e, (x / len + 0.0f) * in.duration, &in});
      }
      return true;
    }
    case 2:
      return blend(At<uint16_t>(b, off + 0x28), At<uint16_t>(b, off + 0x2a), At<uint8_t>(b, off + 0x2c),
                   At<uint8_t>(b, off + 0x2e), MinSS(MaxSS(At<float>(b, off + 0x34), 0.0f), 1.0f));
    case 5: {
      uint32_t kids = At<uint16_t>(b, off + 0x2c) * 4u;
      int8_t a = At<int8_t>(b, off + 0x34), c = At<int8_t>(b, off + 0x35);
      return blend(a != -1 ? At<uint16_t>(b, kids + 2u * uint32_t(a)) : kNone,
                   c != -1 ? At<uint16_t>(b, kids + 2u * uint32_t(c)) : kNone,
                   uint8_t((At<uint8_t>(b, off + 0x28) & 1) * 2 | 1), 1, At<float>(b, off + 0x38));
    }
    case 7:
      return At<int16_t>(b, off + 0x30) != -1 && NodeEvents(in, uint16_t(At<int16_t>(b, off + 0x30)) * 4u, frame, end, out);
    case 9: {
      uint16_t n = At<uint16_t>(b, off + 0x28);
      int32_t idx = std::min(std::max(At<int32_t>(b, off + 0x2c), 0), int32_t(n) - 1);
      return NodeEvents(in, At<uint16_t>(b, At<uint16_t>(b, off + 0x2a) * 4u + 2u * uint32_t(idx)) * 4u, frame, end, out);
    }
    case 10:
      return NodeEvents(in, At<uint16_t>(b, off + 0x28) * 4u, frame, end, out);
    default:
      Fail("node type not ported", At<uint8_t>(b, off + kType));
  }
}

// Whether a query for a payload type can have an answer: every query of 0x28d7820's wildcards (0, 0xffffffff), a
// bound graph's authored audio types, else the types the data carries (Data::CarriesEvent throws for a dropped one).
bool Graph::Answers(uint32_t type) const {
  return type == 0 || type == 0xffffffffu || (eventSource_ && IsAuthoredEvent(type)) || data_->CarriesEvent(type);
}

std::optional<Graph::Event> Graph::FirstEvent(const Instance& in, uint32_t type) const {
  if (!Answers(type)) return std::nullopt;
  std::vector<Event> e = eventSource_ ? BoundEvents(in, type, 1) : EventsOf(in, type);
  if (e.empty()) return std::nullopt;
  return e.front();
}

std::vector<Graph::Event> Graph::EventsOf(const Instance& in, uint32_t type) const {
  if (!Answers(type)) return {};
  if (eventSource_) return BoundEvents(in, type, 0);
  std::vector<Event> all;
  NodeEvents(in, in.cls->root(), false, in.duration - 1e-4f, all);  // 0x28db610: to FLT_MAX, clamped to the duration
  std::erase_if(all, [&](const Event& e) { return e.ev->type != type; });
  return all;
}

std::vector<Graph::Event> Graph::BoundEvents(const Instance& in, uint32_t type, uint32_t maxEvents) const {
  const auto native = InstanceEvents(in, type, *eventSource_, *eventRig_, eventScratch_, maxEvents);
  std::vector<Event> out;
  for (const auto& e : native) {
    const ClipEvent* authored = eventSource_->FindEvent(*data_, e);
    if (!authored) continue;
    // Probed instances need not belong to a live layer, but the emitted identity must still be theirs.
    if (e.metadata[2] != in.cls->hash() || e.metadata[3] != in.handle)
      Fail("native query instance identity mismatch", in.handle);
    out.push_back({authored, e.time, &in});
  }
  return out;
}

std::vector<pose::CommandEvent> Graph::InstanceEvents(const Instance& in, uint32_t type, const Clips& clips,
                                                     const pose::Rig& rig, std::span<uint8_t> scratch,
                                                     uint32_t maxEvents) const {
  pose::Commands commands(0x2000, 0x32, 0);
  EvaluateAt(in, 0.f, FLT_MAX, commands, clips, nullptr);
  commands.Finish();
  return pose::Events(commands, rig, scratch, type, maxEvents);
}

std::vector<Graph::Event> Graph::Crossed(const Instance& in) const {
  std::vector<Event> out;
  NodeEvents(in, in.cls->root(), true, 0.0f, out);
  return out;
}

std::vector<Graph::Event> Graph::LayerEvents(int layer) const {
  std::vector<Event> acc;
  bool first = true;
  for (const Instance* in : Layer(layer)) {
    std::vector<Event> own = Crossed(*in);
    if (!first) {
      const float w = in->weight;
      const bool all = in->flags & kAllEvents;
      auto keep = [&](std::vector<Event>& v, float f, float threshold) {
        std::erase_if(v, [&](const Event& e) { return !(f > threshold || (e.ev->kind & 2) || all); });
      };
      keep(acc, 1.0f - w, Bits(0x3efefeffu));
      keep(own, w, Bits(0x3f008080u));
    }
    acc.insert(acc.end(), own.begin(), own.end());
    first = false;
  }
  return acc;
}

std::vector<Graph::Event> Graph::Events() const {
  if (eventSource_) return frameEvents_;
  std::set<int> order;
  for (const auto& entry : layers_) order.insert(entry.first);
  std::vector<Event> out;
  for (int l : order) {
    std::vector<Event> e = LayerEvents(l);
    out.insert(out.end(), e.begin(), e.end());
  }
  return out;
}

void Graph::SetFrameEvents(std::span<const pose::CommandEvent> events) {
  if (!eventSource_) Fail("native frame events without bound clip ownership");
  frameEvents_ = DescribeEvents(events, *eventSource_);
}

std::vector<Graph::Event> Graph::DescribeEvents(std::span<const pose::CommandEvent> events,
                                             const Clips& clips) const {
  std::vector<Event> out;
  for (const auto& e : events) {
    const ClipEvent* authored = clips.FindEvent(*data_, e);
    if (!authored) continue;
    const Instance* in = ByHandle(e.metadata[3]);
    if (!in || in->cls->hash() != e.metadata[2]) Fail("native event instance not alive", e.metadata[3]);
    out.push_back({authored, e.time, in});
  }
  return out;
}

pose::RootBlock Graph::RootMotionBlock(const Instance& in, float t0, float t1, const Clips& clips) const {
  const float end = in.duration - 1e-4f;
  const bool apart = std::fabs(t0 - t1) > 1e-4f;
  t0 = MaxSS(t0, 0.0f);
  if (apart) {
    t1 = MinSS(end, t1);
  } else {
    t0 = t1 = MinSS(end, t0);
  }
  pose::Commands cmds(0x2000, 0x32, 0);
  EvaluateAt(in, t0, t1, cmds, clips, nullptr);
  cmds.Finish();
  return pose::RootMotionBlock(cmds);
}

Graph::RootPose Graph::RootMotion(const Instance& in, float t0, float t1, const Clips& clips) const {
  const pose::Root r = RootMotionBlock(in, t0, t1, clips).pair[0];
  return {r.q, r.t};
}

// ---- clock ------------------------------------------------------------------------------------------------

void AdvancePhase(Instance& in, float dt, float duration) {
  if (dt == 0.0f || std::isnan(dt)) return;
  const float delta = duration > 1e-5f ? float((sf(dt) * sf(in.rate)) / sf(duration)) : 0.0f;
  const float p = float(sf(in.phase) + sf(delta));
  if (in.flags & kLoop) {
    const int32_t previous = tse::simd::cvttss_si32(tse::simd::set_ss(float(sf(in.stepPhase) + sf(in.prevPhase))));
    in.prevLoops = uint16_t(in.prevLoops + uint16_t(previous));
    const int64_t whole = tse::simd::cvttss_si64(tse::simd::set_ss(p));
    in.loops = uint16_t(in.loops + uint16_t(whole));
    in.flags = uint32_t(whole) ? in.flags | kWrapped : in.flags & ~kWrapped;
    in.prevPhase = in.phase;
    in.phase = float(sf(p) - sf(std::floor(p)));
  } else {
    const bool ended = !(p >= 0.0f) || p >= 1.0f || !(duration > 1e-5f);
    in.flags = (in.flags & ~kEnded) | (ended ? kEnded : 0);
    in.prevPhase = in.phase;
    in.phase = MinSS(MaxSS(p, 0.0f), 1.0f);
  }
  in.stepPhase = delta;
}

void Graph::Clock(Instance& in, float dt, const SyncRecord* src, bool sync, const Emit* emit) {
  if (in.cls->nodes() == 0) {
    in.identity = 0;
    if (emit) {
      emit->cmds.Empty(1, uint8_t(in.layer));
      in.flags |= kPushed;
    }
    return;
  }
  in.step = dt * in.rate;
  in.synced = false;
  BindTags(in);
  RootNode(in, sync ? 1 : 0, src);
  float dur = At<float>(in.blob, in.cls->root() + kDur);
  in.duration = dur;
  AdvancePhase(in, dt, dur);
  in.flags &= ~kPushed;
  const uint16_t before = emit ? emit->cmds.Nodes() : 0;
  in.identity = 0x811c9dc5u;
  Evaluate(in, in.cls->root(), emit, &in.identity);
  if (emit && emit->cmds.Nodes() != before) in.flags |= kPushed;
  ++in.updates;
  // 28db30f: an unfrozen, unpinned instance keeps the tags of its last clock at +0x58.
  if (in.tags && !(in.flags & kFrozen) && !in.pinCount) in.merged = *in.tags;
  in.window = Rec(in.blob, in.cls->root());
}

void Graph::EvaluateAt(Instance c, float t0, float t, pose::Commands& cmds, const Clips& clips,
                       const std::unordered_set<uint32_t>* attached) const {
  if (c.cls->nodes() == 0) {
    cmds.Empty(1, uint8_t(c.layer));
    return;
  }
  BindTags(c);
  RootNode(c, 0, nullptr);
  const float dur = At<float>(c.blob, c.cls->root() + kDur);
  const float end = dur - 1e-4f;
  const float t1 = MinSS(end, t == FLT_MAX ? end : t), inv = 1.0f / dur;
  if (dur <= 1e-5f) {
    c.prevPhase = 0;
    c.phase = 0;
  } else {
    c.prevPhase = inv * t0;
    c.phase = inv * t1;
  }
  c.step = std::fabs(t1 - t0);
  c.loops = 0;
  c.prevLoops = 0;
  c.stepPhase = c.step * inv;
  c.duration = dur;
  const Emit emit{cmds, clips, attached};
  Evaluate(c, c.cls->root(), &emit);
}

pose::Pose Graph::InstancePose(const Instance& in, float t, const Clips& clips, const pose::Rig& rig,
                               const std::unordered_set<uint32_t>* attached) const {
  pose::Commands cmds(0x2000, 0x32, 0x20);
  EvaluateAt(in, 0.0f, t, cmds, clips, attached);
  cmds.Finish();
  pose::Matrix identity{};
  for (int i = 0; i < 4; ++i) identity.m[i][i] = 1.0f;
  return pose::Run(cmds, rig, identity);
}

Clips::Clips(const assets::Archives& archives, std::span<const std::string> animsets, const pose::Rig& rig)
    : archives_(archives) {
  for (const std::string& path : animsets) {
    const std::vector<uint8_t> asset = archives.Extract(path);
    modifiers_.push_back(std::make_unique<pose::Modifier>(rig, asset));
  }
}

const pose::Modifier* Clips::Modifier(const ClipDef& clip) const {
  if (clip.animset >= modifiers_.size()) Fail("modifier of an animset the stack does not have", clip.id);
  const pose::Modifier& m = *modifiers_[clip.animset];
  return m.Empty() ? nullptr : &m;
}

// Payload-less config markers the graph data carries (anim/graph_data.py MARKER_EVENTS): the table entry's hash is their type.
static bool IsMarkerEvent(uint32_t type) { return type==0xb4549942; }

std::span<const ClipEvent> Clips::Events(const ClipDef& clip) const {
  if (const auto found=events_.find(clip.id);found!=events_.end()) return found->second;
  const auto bytes=archives_.Extract(clip.asset);
  auto native=assets::ClipEvents(assets::Dat1(bytes));
  std::vector<ClipEvent> events;
  std::vector<const ClipEvent*> plain,markers;
  for (const auto& prior:clip.events) (IsMarkerEvent(prior.type)?markers:plain).push_back(&prior);
  size_t metadata=0;
  for (auto& e:native) {
    if (metadata<plain.size()) {
      const auto& prior=*plain[metadata];
      if (prior.type==e.type&&prior.group==e.group&&prior.time==e.time&&prior.kind==e.kind) {
        events.push_back(prior);events.back().nativeIndex=e.index;++metadata;continue;
      }
    }
    if (IsAuthoredEvent(e.type)) {
      ClipEvent audio;audio.type=e.type;audio.group=e.group;audio.time=e.time;audio.kind=e.kind;
      audio.nativeIndex=e.index;
      audio.authored=std::move(e);events.push_back(std::move(audio));
    }
  }
  size_t matched=0;
  if (!markers.empty()) {  // the table's entries without a payload object, matched by hash, group, kind and time
    const assets::Dat1 dat(bytes);
    const auto head=dat.Section(0xDBF17DE9),data=dat.Section(0x6962F7DE);
    if (head.size()<8) Fail("native event clip header truncated",clip.id);
    const uint16_t groups=At<uint16_t>(head.data()),count=At<uint16_t>(head.data()+2);
    const size_t table=(groups?4*size_t(groups)+4:0)+At<uint32_t>(head.data()+4);
    if (table>data.size()||16*size_t(count)>data.size()-table) Fail("native event clip table truncated",clip.id);
    for (uint32_t i=0;i<count&&matched<markers.size();++i) {
      const uint8_t* entry=data.data()+table+16*i;
      const size_t offset=4*size_t(At<uint16_t>(entry+12));  // a u16, as FindEvent's (293933f)
      if (offset<=data.size()&&data.size()-offset>=8) continue;
      const auto& prior=*markers[matched];
      if (prior.type==At<uint32_t>(entry)&&prior.group==At<uint32_t>(entry+4)&&prior.kind==At<uint16_t>(entry+8)&&prior.time==At<uint16_t>(entry+10)) {
        events.push_back(prior);events.back().nativeIndex=i;++matched;
      }
    }
    std::stable_sort(events.begin(),events.end(),[](const ClipEvent& a,const ClipEvent& b){return a.nativeIndex<b.nativeIndex;});
  }
  if (metadata!=plain.size()||matched!=markers.size()) Fail("event metadata does not match the installed clip",clip.id);
  return events_.emplace(clip.id,std::move(events)).first->second;
}

const ClipEvent* Clips::FindEvent(const Data& data, const pose::CommandEvent& event) const {
  const uint64_t payload = event.payload & ~uint64_t(1);
  for (const auto& [key, loaded] : loaded_) {
    const auto asset = loaded.clip->Asset();
    if (asset.size() < 8 || payload < uint64_t(asset.data()) ||
        payload - uint64_t(asset.data()) > asset.size() - 8) continue;
    const auto definition = data.clips.find(key);
    if (definition == data.clips.end()) Fail("native event clip absent from graph data", key);
    const assets::Dat1 clip(asset);
    const auto header = clip.Section(0xDBF17DE9), section = clip.Section(0x6962F7DE);
    if (header.size() < 8) Fail("native event clip header truncated", key);
    const uint16_t groups = At<uint16_t>(header.data()), count = At<uint16_t>(header.data() + 2);
    const size_t table = (groups ? 4 * size_t(groups) + 4 : 0) + At<uint32_t>(header.data() + 4);
    if (table > section.size() || 16 * size_t(count) > section.size() - table)
      Fail("native event clip table truncated", key);
    const ClipEvent* found = nullptr;
    for (const auto& e : Events(definition->second)) {
      if (e.nativeIndex >= count) Fail("native event table index missing", key);
      const uint8_t* entry = section.data() + table + 16 * e.nativeIndex;
      // 293933f..9388: payload offset is u16 words; outputs retain the table's hash/group.
      const size_t offset = 4 * size_t(At<uint16_t>(entry + 12));
      if (offset > section.size() || section.size() - offset < 8) Fail("native event payload outside clip", key);
      if (uint64_t(section.data() + offset) != payload || At<uint32_t>(entry) != event.metadata[1] ||
          At<uint32_t>(entry + 4) != event.metadata[0]) continue;
      if (found) Fail("ambiguous native event descriptor", key);
      found = &e;
    }
    return found;
  }
  Fail("native event payload not owned by clips");
}

const pose::Clip& Clips::Get(const ClipDef& clip, bool bulk) const {
  auto it = loaded_.find(clip.id);
  if (it == loaded_.end()) {
    if (clip.kind != ClipDef::Clip) Fail("not a clip", clip.id);
    Loaded l;
    std::vector<uint8_t> asset = archives_.Extract(clip.asset);
    l.clip = std::make_unique<assets::AnimClip>(asset, assets::AnimClip::Frames::kBulk);
    l.record = std::make_unique<pose::Clip>(*l.clip);
    if (l.clip->HasBulk()) {
      l.resident = std::make_unique<assets::AnimClip>(std::move(asset), assets::AnimClip::Frames::kResident);
      l.residentRecord = std::make_unique<pose::Clip>(*l.resident);
    }
    it = loaded_.emplace(clip.id, std::move(l)).first;
  }
  const Loaded& l = it->second;
  return bulk || !l.residentRecord ? *l.record : *l.residentRecord;
}

std::string HeroActor(std::string_view hero) {
  if (hero == "peter") return "actors/HRM_BDY_firstHero/Hero_SpiderMan.actor";
  if (hero == "miles") return "actors/HRM_BDY_firstHero/Hero_MilesMorales.actor";
  // The GTA peds' MSM2 enemy (docs/re/enemy-react.md): the unarmed Kraven hunter.
  if (hero == "hunter") return "characters/enemy/enm_kraven_unarmed/actors/enm_kraven_melee.actor";
  Fail("no body actor for this hero");
}

std::vector<std::string> Animsets(const assets::Archives& archives, std::string_view hero) {
  return assets::ActorAnimsets(archives, HeroActor(hero));
}

std::string HeroModel(std::string_view hero) {
  // Default worn models, rather than the source models whose bone translations the animsets were authored on.
  // ground-outputs modifier +0x54 identifies Peter's base model; the suit catalogue resolves Miles' base likewise.
  if (hero == "peter") return R"(characters\hero\hero_spiderman_base\hero_spiderman_base.model)";
  if (hero == "miles") return R"(characters\hero\hero_spiderman_miles_base\hero_spiderman_miles_base.model)";
  // The hunter's body parts share one rig (assets/extract_skeleton.py hunter).
  if (hero == "hunter") return R"(characters\enemy\enm_kraven_machete_male\export\tor_04.model)";
  Fail("no model for this hero");
}

// ---- crossfades -------------------------------------------------------------------------------------------

namespace {

void BlendIn(Instance& in, float secs) {  // 0x28dab40
  BlendState state{in.flags, in.blendElapsed, in.weight, in.blendSecs, in.blendInv};
  StartBlendIn(state, secs);
  in.flags = state.flags;
  in.blendElapsed = state.elapsed;
  in.blendSecs = state.seconds;
  in.blendInv = state.inverse;
}

void BlendOut(Instance& in, float secs, bool keepIn) {  // 0x28daba0
  BlendState state{in.flags, in.blendElapsed, in.weight, in.blendSecs, in.blendInv};
  StartBlendOut(state, secs, keepIn);
  in.flags = state.flags;
  in.blendElapsed = state.elapsed;
  in.blendSecs = state.seconds;
  in.blendInv = state.inverse;
}

void StepBlend(Instance& in, float d) {  // 0x28db420
  BlendState state{in.flags, in.blendElapsed, in.weight, in.blendSecs, in.blendInv};
  AdvanceBlend(state, d);
  in.flags = state.flags;
  in.blendElapsed = state.elapsed;
  in.weight = state.weight;
}

}  // namespace

Instance* Graph::PickCurrent(const std::vector<Instance*>& list) {
  Instance* cand[3] = {};
  float best[3] = {-1.0f, -1.0f, -1.0f};
  for (Instance* in : list) {
    if (!(in->flags & kActive)) continue;
    if (!(in->flags & (kBlendIn | kBlendOut)))
      cand[0] = in;
    else if ((in->flags & kBlendIn) && best[1] < in->weight)
      cand[1] = in, best[1] = in->weight;
    else if ((in->flags & kBlendOut) && best[2] < in->weight)
      cand[2] = in, best[2] = in->weight;
  }
  for (Instance* c : cand)
    if (c) return c;
  return nullptr;
}

void Graph::UpdateBlends(float dt, bool setCurrent) {
  dt = MaxSS(dt, 0.f);  // 28d50a8: blend clocks clamp negative/unordered frame time, phase clocks do not.
  for (auto it = layers_.begin(); it != layers_.end();) {
    std::vector<Instance*>& list = it->second;
    for (Instance* in : list) {
      if (!(in->flags & kActive)) continue;
      bool blending = in->flags & (kBlendIn | kBlendOut);
      if (!blending && (in->flags & kAutoOut)) {
        float rem = in->duration - in->duration * in->phase;
        if (rem <= in->words[2]) {
          BlendOut(*in, MinSS(in->words[2], rem), false);
          blending = true;
        }
      }
      if (blending) StepBlend(*in, dt * in->blendRate);
    }
    if (setCurrent)
      if (const Instance* c = PickCurrent(list)) current_[it->first] = c->handle;
    for (size_t i = 0; i < list.size();) {
      if (list[i]->flags & kActive) {
        ++i;
        continue;
      }
      Instance* dead = list[i];
      list.erase(list.begin() + long(i));
      if (last_ == dead) last_ = nullptr;
      inst_.erase(std::find_if(inst_.begin(), inst_.end(), [&](auto& p) { return p.get() == dead; }));
    }
    if (list.empty()) {
      current_.erase(it->first);
      slotRecord_.erase(it->first);
      it = layers_.erase(it);
    } else {
      ++it;
    }
  }
  blendTime_ = time_;  // 28d55bd: runtime +0x420 = the actor time
}

void Graph::Advance(float dt, const Emit* emit) {
  AdvanceBlends(dt);
  AdvanceClocks(dt, emit);
}

void Graph::AdvanceBlends(float dt) {
  probes_.clear();
  RefreshBindings();
  UpdateBlends(dt, true);
}

void Graph::AdvanceClocks(float dt, const Emit* emit) {
  std::vector<int> order;
  for (const auto& entry : layers_) order.push_back(entry.first);
  std::sort(order.begin(), order.end());
  const SyncRecord* src = nullptr;
  const Instance* prev = nullptr;
  if (!order.empty()) {
    const SyncRecord& first = slotRecord_.at(order.front());
    if (!(first.phase < 0.0f)) src = &first;
  }
  // 0x28d5050's entries: weight, non-additive ones over the layer's running sum, the slot's min(sum, 1).
  struct Entry {
    Instance* in;
    float w;
  };
  std::vector<Entry> entries;
  std::unordered_map<int, float> slotWeight;
  for (const int layer : order) {
    float sum = 0.0f;
    for (Instance* in : layers_.at(layer)) {
      float w = in->flags & (kBlendIn | kBlendOut) ? in->weight : in->flags & kWeightHeld ? in->weight : 1.0f;
      if (!(in->flags & kAdditive)) {
        sum += w;
        w = w / MaxSS(sum, FLT_MIN);
      }
      entries.push_back({in, w});
    }
    slotWeight[layer] = MinSS(sum, 1.0f);
  }
  const bool single = entries.size() == 1 && (entries[0].in->flags & kAdditive);
  if (emit && single) emit->cmds.Empty(0x80, 0x7f);
  int prevLayer = entries.empty() ? 0 : entries[0].in->layer;
  size_t e = 0;
  for (size_t k = 0; k < order.size(); ++k) {
    const int layer = order[k];
    for (Instance* in : layers_.at(layer)) {
      bool sync = false;
      if (prev && src && !(src->phase < 0.0f) && !(in->flags & kNoSync)) {
        if (prev->layer == layer) {
          sync = prev->synced;
        } else if (in->flags & 0xc00) {
          const bool hasSlot = !(in->flags & 0x400) || k != 0;
          const Instance* o = hasSlot ? CurrentMut((in->flags & 0x400) ? order[k - 1] : order.front()) : nullptr;
          sync = o && o->synced;
        }
      }
      Bind(*in);
      const uint16_t before = emit ? emit->cmds.Top() : 0xffff;
      Clock(*in, dt, src, sync, emit);
      slotRecord_.at(layer) = in->window;
      src = &in->window;
      prev = in;
      if (emit) {
        const uint16_t top = emit->cmds.Top();
        in->commandOffset = top == before ? 0xffff : top;
        in->commandBuffer = emit->cmds.Data();
        const bool additive = in->flags & kAdditive;
        if (layer == 0 && in == CurrentMut(0)) emit->cmds.MarkTop();
        if ((e > 0 && (in->flags & kPushed)) || single) {
          const bool changed = layer != prevLayer;
          const uint8_t d = changed && layer == 0x17 ? 1 : 5;
          emit->cmds.Blend(changed && !additive ? slotWeight.at(layer) : entries[e].w,
                           additive ? 2 : uint8_t(((in->flags >> 12) & 4) | 1), 0x7f, 1, d, d, in->flags & kAllEvents);
        }
      }
      prevLayer = layer;
      ++e;
    }
  }
  UpdateCompletion();
}

void Graph::AdvanceRetained(float dt, pose::Commands& commands) {
  probes_.clear();
  RefreshBindings();
  std::vector<int> order;
  for (const auto& entry : layers_) order.push_back(entry.first);
  std::sort(order.begin(), order.end());
  for (const int layer : order)
    for (Instance* in : layers_.at(layer)) {
      if (!(in->flags & kActive)) continue;
      if (in->commandOffset != 0xffff && in->commandBuffer != commands.Data())
        Fail("retained phase update needs the last emitted command buffer", in->handle);
      AdvancePhase(*in, dt, in->duration);
      SyncRecord& record = slotRecord_.at(layer);
      commands.Advance(in->commandOffset, float(sf(dt) * sf(in->rate)), record);
      in->window = record;
    }
  UpdateCompletion();
  commands.ResumeRetained();
}

void Graph::UpdateCompletion() {
  completion_ = {};
  for (const auto& [layer, instances] : layers_)
    for (const Instance* in : instances)
      if ((in->flags & (kActive | kLoop | kEnded)) == (kActive | kEnded)) {
        const uint64_t bit = uint64_t(1) << (uint32_t(layer) & 63u);
        completion_.ended |= bit;
        if (!(in->flags & (kBlendIn | kBlendOut))) completion_.settled |= bit;
      }
}

void Graph::StopInstance(Instance& in) {
  if (!(in.flags & kActive) || (in.flags & kBlendOut)) return;
  BlendOut(in, in.words[2], true);
  for (auto& [layer, list] : layers_)
    if (const Instance* c = PickCurrent(list)) current_[layer] = c->handle;
}

void Graph::Release(uint32_t handle) {
  Instance* in = Find(handle);
  if (!in) return;
  const int layer = in->layer;
  const bool wasCurrent = !(in->flags & kBlendOut) && CurrentMut(layer) == in;
  StopInstance(*in);
  if (wasCurrent)
    if (Instance* now = CurrentMut(layer)) StopInstance(*now);
}

void Graph::Remove(uint32_t cls) {
  for (int layer = 0; layer < 0x28; ++layer) {
    const Instance* in = CurrentMut(layer);
    if (!in || in->cls->hash() != cls) continue;
    Release(in->handle);
    return;
  }
}

static uint32_t NodeSize(uint8_t type) {
  if (type >= NodeSizes.size() || !NodeSizes[type]) Fail("bad node type", type);
  return NodeSizes[type];
}

std::unique_ptr<Instance> Graph::Make(const ClassDef& cls, TagSet* tags, uint32_t* rng, uint32_t flags) {
  auto own = std::make_unique<Instance>();
  Instance& in = *own;
  in.cls = &cls;
  in.blob = cls.blob;
  in.clipOf.assign(in.blob.size() / 4 + 1, nullptr);
  in.reachedIn.assign(in.blob.size() / 4 + 1, 0);
  // 28d8ef0: +0x50 the tag set, +0x58 a fingerprinted copy of it, +0x3b8 the generator.
  in.tags = tags;
  in.merged = *tags;
  FingerprintTags(in.merged.bytes.data());
  in.rng = rng;
  std::memset(in.pins.data(), 0xff, 8);
  in.handle = nextHandle_++;
  in.flags = cls.flags() | flags;
  in.layer = int(cls.layer());
  for (int i = 0; i < 4; ++i) in.words[size_t(i)] = cls.word(14 + i);
  uint32_t off = 0;
  for (uint32_t i = 0; i < cls.nodes(); ++i) {
    const uint8_t t = in.blob[off + kType];
    if (t == 7) At<uint16_t>(in.blob, off + 0x30) = kNone;
    off += NodeSize(t);
  }
  return own;
}

bool Graph::HasTag(uint32_t cls, uint32_t key, uint32_t value) const {
  const auto ci = data_->classes.find(cls);
  if (ci == data_->classes.end()) return false;
  const ClassDef& c = ci->second;
  const std::vector<uint8_t>& b = c.blob;
  uint32_t off = 0;
  for (uint32_t i = 0; i < c.nodes(); ++i) {
    const uint8_t t = b[off + kType];
    if (t == 1) {
      const auto it = data_->clips.find(At<uint32_t>(b, off + 0x2c));
      if (it != data_->clips.end())
        for (const GroupEntry& e : it->second.group)
          for (const auto& [k, v] : e.tags)
            if (k == key && (value == 0 || v == value)) return true;
    }
    off += NodeSize(t);
  }
  for (uint32_t i = 0; i < c.tags(); ++i) {
    const uint32_t e = c.tagOff() + 16 * i;
    if (At<uint32_t>(b, e + 8) != key) continue;
    if (value == 0) return true;
    const uint16_t values = At<uint16_t>(b, e + 0xc);
    for (uint32_t k = 0; k < At<uint8_t>(b, e + 7); ++k)
      if (At<uint32_t>(b, (values + k) * 4u) == value) return true;
  }
  return false;
}

const Instance& Graph::Probe(uint32_t cls) {
  // 28d3aa0: the graph's tag set (graph +0x158) and generator (runtime +0x410) copied after the node blob.
  auto tags = std::make_shared<TagSet>(*tags_);
  auto rng = std::make_shared<std::array<uint32_t, 4>>(*rng_);
  probes_.push_back(Make(data_->Class(cls), tags.get(), rng->data(), 0x4000000));
  Instance& in = *probes_.back();
  in.ownTags = std::move(tags);
  in.ownRng = std::move(rng);
  Bind(in);
  Clock(in, 0.0f, nullptr, false, nullptr);
  return in;
}

uint32_t Graph::Ready(const Instance& in) const {
  if (in.cls->nodes() == 0) return 0;
  Instance copy = in;
  BindTags(copy);
  RootNode(copy, 0, nullptr);
  const float duration = At<float>(copy.blob, copy.cls->root() + kDur);
  copy.prevPhase = 0.0f;
  copy.phase = duration > 1e-5f ? (MinSS(duration - 1e-4f, kMinDur) / duration) : 0.0f;
  copy.loops = copy.prevLoops = 0;
  copy.step = std::fabs(MinSS(duration - 1e-4f, kMinDur));
  copy.stepPhase = copy.step / duration;
  uint32_t hash = 0x811c9dc5u;
  Evaluate(copy, copy.cls->root(), nullptr, &hash);
  return hash == 0x811c9dc5u ? 0 : hash;
}

uint32_t Graph::Request(uint32_t anim, float blend) {
  const auto found = data_->classes.find(anim);
  if (found == data_->classes.end()) return kMissingClassHandle;  // 28d0580 rejects before slot/blend writes.
  return Insert(Make(found->second, tags_.get(), rng_->data(), kActive), blend, true);
}

uint32_t Graph::Insert(std::unique_ptr<Instance> own, float blend, bool clock) {  // 0x28cff60
  Instance& in = *own;
  const ClassDef& cls = *in.cls;
  UpdateBlends(float(time_ - blendTime_), false);  // 28d0054: actor time since runtime +0x420
  int layer = in.layer;
  const bool newSlot = !layers_.count(layer);
  std::vector<Instance*>& list = layers_[layer];
  if (newSlot) slotRecord_[layer] = SyncRecord{-1.0f};
  if (list.size() == 6) {
    auto drop = list.end();
    float lowest = 1e30f;
    for (auto i = list.begin(); i != list.end(); ++i)
      if (((*i)->flags & (kActive | kBlendOut)) == (kActive | kBlendOut) && (*i)->weight < lowest)
        drop = i, lowest = (*i)->weight;
    if (drop != list.end()) list.erase(drop);
  }

  // Blend time: the new class's word 15 with no current instance, word 17 for the same class, the current
  // class's transition entry, else the new class's word 14.
  const Instance* cur = CurrentMut(layer);
  float t;
  if (!cur) {
    t = in.words[1];
  } else if (cur->cls == &cls) {
    t = in.words[3];
  } else {
    t = in.words[0];
    const ClassDef& cc = *cur->cls;
    for (uint32_t i = 0; i < cc.transitions(); ++i)
      if (At<uint32_t>(cc.blob, cc.transOff() + 8 * i) == cls.hash()) {
        t = At<float>(cc.blob, cc.transOff() + 8 * i + 4);
        break;
      }
  }
  float secs = t * (blend < 0.0f ? defaultBlend_ : blend);
  BlendIn(in, secs);
  for (Instance* o : list)
    if (o->flags & kActive) BlendOut(*o, secs, true);

  list.push_back(&in);
  current_[layer] = in.handle;
  inst_.push_back(std::move(own));
  if (!clock) return in.handle;  // request option 1 (0x28d2b60's clone): no binding, no first clock

  // The first clock's sync source: the layer slot's record, or with flags 0xc00 the record and rate of the
  // first layer (0x800) or the previous layer (0x400) when that has a current instance.
  const SyncRecord* src = &slotRecord_.at(layer);
  if (layer != 0 && (in.flags & 0xc00)) {
    std::map<int, std::vector<Instance*>*> order;
    for (auto& [l, v] : layers_) order[l] = &v;
    auto self = order.find(layer);
    int from = -1;
    if (in.flags & 0x400) {
      if (self != order.begin()) from = std::prev(self)->first;
    } else {
      from = order.begin()->first;
    }
    if (const Instance* o = from < 0 ? nullptr : from == layer ? &in : CurrentMut(from)) {
      src = &slotRecord_.at(from);
      if (std::isfinite(o->rate)) in.rate = MinSS(MaxSS(o->rate, -20.0f), 20.0f);
    }
  }
  const bool sync = (!newSlot || (in.flags & 0xc00)) && !(src->phase < 0.0f) && !(in.flags & kNoSync);
  Bind(in);
  Clock(in, 0.0f, src, sync, nullptr);
  return in.handle;
}

void Graph::RefreshBindings() {  // 0x28d2b60 (runtime +4 bit 0x200, set for the hero's graph)
  FingerprintTags(tags_->bytes.data());
  const uint32_t print = tags_->Print();
  if (lastPrint_ && print != lastPrint_) {
    std::vector<int> order;
    for (const auto& entry : layers_) order.push_back(entry.first);
    std::sort(order.begin(), order.end());
    for (const int layer : order) {
      // A clone's Insert runs UpdateBlends, which drops a layer whose instances all finished: the native slot is then
      // empty (count 0) and has nothing to refresh.
      const auto slot = layers_.find(layer);
      if (slot == layers_.end()) continue;
      std::vector<Instance*>& list = slot->second;
      const size_t count = list.size();  // 28d2bf0: the count before the clones join the slot
      for (size_t j = 0; j < count && j < list.size(); ++j) {  // a clone's blend update may drop finished ones
        Instance& in = *list[j];
        if ((in.flags & (kActive | kBlendOut)) != kActive || in.updates == 0) continue;
        if (Ready(in) == in.identity) continue;
        // 28d9290 + 28dae90: the instance and its clock, its blend state cleared, frozen; inserted at blend 1.
        auto clone = std::make_unique<Instance>(in);
        clone->handle = nextHandle_++;
        clone->blendElapsed = clone->weight = clone->blendSecs = clone->blendInv = 0.0f;
        clone->synced = false;
        clone->flags |= kFrozen;
        Instance& c = *clone;
        const float seconds = in.words[3];  // +0x428
        Insert(std::move(clone), 1.0f, false);
        BlendOut(c, seconds, false);
        c.flags |= 0x80000000u;
        BlendIn(in, seconds);
        if (in.pinCount) {  // 28dae00
          std::memset(in.merged.bytes.data() + 8, 0, 4);
          MergeNativePinnedTags(in.merged.bytes.data(), in.tags->bytes.data(), in.pins.data());
        }
        current_[layer] = in.handle;
      }
    }
  }
  lastPrint_ = print;
}

// ---- layer queries ----------------------------------------------------------------------------------------

float Graph::LayerTime(int layer) {
  const Instance* in = CurrentMut(layer);
  return in ? in->duration * in->phase : 0.0f;
}

float Graph::LayerDuration(int layer) {
  const Instance* in = CurrentMut(layer);
  return in ? in->duration : 0.0f;
}

float Graph::LayerPhase(int layer) {
  const Instance* in = CurrentMut(layer);
  return in ? MinSS(MaxSS((in->duration * in->phase) / in->duration, 0.0f), 1.0f) : 0.0f;
}

bool Graph::NearEnd(float thr, int layer) {
  const Instance* in = CurrentMut(layer);
  if (in && (in->flags & kLoop)) return false;
  float time = in ? in->duration * in->phase : 0.0f;
  float dur = in ? in->duration : 0.0f;
  float rate = in ? in->rate : 1.0f;
  return dur - time <= rate * thr;
}

void Graph::Restart(int layer) {
  if (Instance* in = CurrentMut(layer)) in->flags |= kFrozen;
}

void Graph::SetRate(float rate, int layer) {
  Instance* in = CurrentMut(layer);
  if (in && std::isfinite(rate)) in->rate = MinSS(MaxSS(rate, -20.0f), 20.0f);
}

bool Graph::LayerInstance(int layer) {
  last_ = CurrentMut(layer);
  return last_ != nullptr;
}

bool Graph::HandleInstance(uint32_t handle) {
  last_ = Find(handle);
  return last_ != nullptr;
}

void Graph::SetInstanceFlag(uint32_t hash) { SetInstanceFlag(hash, true); }

void Graph::SetInstanceFlag(uint32_t hash, bool on) {  // 0x28db0d0: the binding's entry byte +8 bit 7
  if (!last_) Fail("SetInstanceFlag without an instance", hash);
  const ClassDef& c = *last_->cls;
  const int64_t i = SearchKey(last_->blob.data() + c.varOff(), 12, c.vars(), hash);
  if (i < 0) return;
  uint8_t& flags = last_->blob[c.varOff() + 12 * uint32_t(i) + 8];
  flags = uint8_t(on ? flags | 0x80 : flags & 0x7f);
}

void Graph::PinTag(uint32_t key, bool pin) {
  if (!last_) Fail("PinTag without an instance", key);
  PinNativeTag(last_->pinCount, last_->pins, last_->tags ? last_->tags->bytes.data() : nullptr,
               last_->merged.bytes.data(), key, pin);
}

}  // namespace msm2::animgraph
