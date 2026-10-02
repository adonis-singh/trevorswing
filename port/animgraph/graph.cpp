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

#include "msm2/animgraph.h"

namespace msm2::animgraph {
namespace {

[[noreturn]] void Fail(const char* what, uint32_t v = 0) {
  std::fprintf(stderr, "animgraph: %s %#x\n", what, v);
  std::abort();
}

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
T At(const std::vector<uint8_t>& b, uint32_t off) {
  T v;
  std::memcpy(&v, b.data() + off, sizeof(T));
  return v;
}

// Node fields (byte offsets in the node).
enum : uint32_t { kType = 4, kFlags = 5, kDur = 0xc, kSpeed = 0x10 };

SyncRecord& Rec(std::vector<uint8_t>& b, uint32_t off) { return At<SyncRecord>(b, off + 0x14); }

// 0x28b9760: a clip's sync track value at motion record i.
float TrackValue(const ClipDef& c, uint32_t i) {
  return (float(c.sync.at(i)) * 0.0078125f + 1.0f) * Bits(0x3f808081u) - 1.0f;
}

// 0x28b8830: clip c's record at clip time t. Without a sync track only the phase is written (-1).
void ClipRecord(SyncRecord& r, const ClipDef& c, float t) {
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
bool SyncSearch(float& out, const ClipDef& c, const SyncRecord* src, bool wrap, float p) {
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
constexpr uint8_t kNodeSize[] = {0, 104, 56, 56, 0, 60, 80, 56, 76, 52, 44, 44, 68};  // by type, .data 0x9efc4c0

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
  if (r.d.size() < 8 || std::memcmp(r.d.data(), "TSAG0003", 8) != 0) Fail("not a TSAG0003 file (anim/graph_data.py)");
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
    c.key = r.U32();
    c.kind = ClipDef::Kind(r.U32());
    if (c.kind == ClipDef::Clip) {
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
      }
    } else if (c.kind != ClipDef::SubClass && c.kind != ClipDef::Missing) {
      Fail("bad clip kind", c.kind);
    }
    data->clips.emplace(c.key, std::move(c));
  }
  if (r.o != r.d.size()) Fail("trailing bytes in graph data");
  return data;
}

const ClassDef& Data::Class(uint32_t hash) const {
  auto it = classes.find(hash);
  if (it == classes.end()) Fail("class not in the animset", hash);
  return it->second;
}

Graph::Graph(std::shared_ptr<const Data> data, Pick pick) : data_(std::move(data)), pick_(std::move(pick)) {}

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

void Graph::SetInstanceTag(const Instance& probe, uint32_t key, uint32_t value) {
  auto it = std::find_if(probes_.begin(), probes_.end(), [&](auto& p) { return p.get() == &probe; });
  if (it == probes_.end()) Fail("SetInstanceTag on an instance that is not a live probe", key);
  Instance* in = it->get();
  if (value)
    (*in->tags)[key] = value;
  else
    in->tags->erase(key);
  std::fill(in->resolved.begin(), in->resolved.end(), kUnresolved);
  BindTags(*in);
  Node(*in, in->cls->root(), 0, nullptr);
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
    if ((flags & 0x80) || in.varOff[i]) return;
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
  if (value == 0) {
    if (tags_.erase(key)) ++tagsVersion_;
    return;
  }
  auto [it, added] = tags_.emplace(key, value);
  if (added || it->second != value) ++tagsVersion_;
  it->second = value;
}

void Graph::SetVar(uint32_t hash, float v) { vars_[hash] = {1, Bits(v)}; }
void Graph::SetVarInt(uint32_t hash, int32_t v) { vars_[hash] = {0, uint32_t(v)}; }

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
    if ((flags & 0x80) || in.varOff[i]) continue;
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

void Graph::BindTags(Instance& in) const {
  if (in.flags & kFrozen) return;
  const ClassDef& c = *in.cls;
  for (uint32_t i = 0; i < c.tags(); ++i) {
    uint32_t e = c.tagOff() + 16 * i;
    uint8_t flags = At<uint8_t>(in.blob, e + 6), count = At<uint8_t>(in.blob, e + 7);
    uint16_t values = At<uint16_t>(in.blob, e + 0xc);
    const uint32_t key = At<uint32_t>(in.blob, e + 8);
    if (std::any_of(in.pins.begin(), in.pins.end(), [&](auto& p) { return p.first == key; })) continue;
    const auto& set = TagSet(in);
    auto it = set.find(key);
    uint32_t v = it == set.end() ? 0 : it->second, idx = 0;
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

const GroupEntry* Graph::Match(const ClipDef& c, const Instance& in) const {
  const auto& set = TagSet(in);
  std::map<uint32_t, uint32_t> merged(set.begin(), set.end());  // 0x28f3970: the instance's own tag set
  for (auto [k, v] : in.pins) {
    if (v) merged[k] = v;
    else merged.erase(k);
  }
  if (merged.empty()) return nullptr;
  const std::vector<std::pair<uint32_t, uint32_t>> actor(merged.begin(), merged.end());
  // Best tag match: every position equal or a wildcard; score = actor wildcards - entry wildcards + positions.
  const GroupEntry* best = nullptr;
  uint32_t bestScore = 0;
  for (const GroupEntry& e : c.group) {
    uint32_t n = 0, entryAny = 0, actorAny = 0, match = 0;
    size_t a = 0, b = 0;
    while (a < actor.size() || b < e.tags.size()) {
      uint32_t ka = a < actor.size() ? actor[a].first : 0xffffffffu;
      uint32_t kb = b < e.tags.size() ? e.tags[b].first : 0xffffffffu;
      uint32_t va, vb;
      if (ka == kb) {
        va = actor[a++].second;
        vb = e.tags[b++].second;
      } else if (ka < kb) {
        va = actor[a++].second;
        vb = kTagAny;
      } else {
        va = 0;
        vb = e.tags[b++].second;
      }
      ++n;
      entryAny += vb == kTagAny;
      actorAny += va == kTagAny;
      match += va == vb || va == kTagAny || vb == kTagAny;
    }
    uint32_t score = actorAny - entryAny + n;
    if ((n == entryAny && bestScore == 0) || (match == n && score > bestScore)) {
      best = &e;
      bestScore = score;
    }
  }
  if (!best && c.defaultEntry != 0xffff && !c.group.empty())
    best = &c.group[std::min<size_t>(c.defaultEntry, c.group.size() - 1)];
  return best && !best->variants.empty() ? best : nullptr;
}

const ClipDef* Graph::Resolve(const ClipDef& c, Instance& in) const {
  if (c.kind == ClipDef::Clip) return &c;
  if (c.kind == ClipDef::Missing) return nullptr;
  if (c.kind == ClipDef::SubClass) {
    in.subClass = true;
    return nullptr;
  }
  const GroupEntry* e = Match(c, in);
  if (!e) return nullptr;
  int k = 0;
  if (e->variants.size() > 1) {
    k = pick_(int(e->variants.size()));
    in.picked = true;
  }
  auto it = data_->clips.find(e->variants[size_t(k)]);
  if (it == data_->clips.end() || it->second.kind != ClipDef::Clip) Fail("group variant", e->variants[size_t(k)]);
  return &it->second;
}

// ---- node durations ---------------------------------------------------------------------------------------

void Graph::ClipNode(Instance& in, uint32_t off, uint8_t sync, const SyncRecord* src) {
  std::vector<uint8_t>& b = in.blob;
  uint16_t nflags = At<uint16_t>(b, off + 0x28);
  bool changed = false;
  uint32_t& seen = in.resolved[off / 4];
  if (!(nflags & 0x20) && (seen == kUnresolved || (!(in.flags & kFrozen) && seen != tagsVersion_))) {
    seen = tagsVersion_;
    auto it = data_->clips.find(At<uint32_t>(b, off + 0x2c));
    if (it == data_->clips.end()) Fail("clip key not in the data", At<uint32_t>(b, off + 0x2c));
    const ClipDef* r = Resolve(it->second, in);
    changed = r != in.clipOf[off / 4];
    in.clipOf[off / 4] = r;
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
    hit = SyncSearch(At<float>(b, off + 0x60), *clip, src, in.flags & kLoop, in.updates == 0 ? 0.0f : in.phase);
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
  ClipRecord(Rec(b, off), *clip, ClipTime(in, off, *clip, in.phase, in.loops));
  if (hit && in.updates != 0 && !(sync & 2)) At<float>(b, off + 0x60) -= in.step;
}

void Graph::Node(Instance& in, uint32_t off, uint8_t sync, const SyncRecord* src) {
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
        uint16_t n = At<uint16_t>(b, off + 0x2a);
        int k = 0;
        if (n > 1) {
          k = std::min(pick_(int(n)), int(n) - 1);
          in.picked = true;
        }
        cur = int16_t(At<uint16_t>(b, At<uint16_t>(b, off + 0x2c) * 4u + 2u * uint32_t(k)));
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

void Graph::Evaluate(Instance& in, uint32_t off, const Emit* emit) {
  std::vector<uint8_t>& b = in.blob;
  pose::Commands* cmds = emit ? &emit->cmds : nullptr;
  const uint8_t tag = uint8_t(in.layer);
  auto child = [&](uint16_t w) {  // 0x28db880: true when the child pushed a node
    const uint16_t before = cmds ? cmds->Nodes() : 0;
    Evaluate(in, w * 4u, emit);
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
          cmds->Clip(emit->clips.Get(c->key), At<uint32_t>(b, off + 0x48), t, t, t0, flags, tag);
        }
        ClipRecord(Rec(b, off), *c, t);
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
      for (const ClipEvent& e : c->events) {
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

std::optional<Graph::Event> Graph::FirstEvent(const Instance& in, uint32_t type) const {
  std::vector<Event> e = EventsOf(in, type);
  if (e.empty()) return std::nullopt;
  return e.front();
}

std::vector<Graph::Event> Graph::EventsOf(const Instance& in, uint32_t type) const {
  std::vector<Event> all;
  NodeEvents(in, in.cls->root(), false, in.duration - 1e-4f, all);  // 0x28db610: to FLT_MAX, clamped to the duration
  std::erase_if(all, [&](const Event& e) { return e.ev->type != type; });
  return all;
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
  std::set<int> order;
  for (const auto& entry : layers_) order.insert(entry.first);
  std::vector<Event> out;
  for (int l : order) {
    std::vector<Event> e = LayerEvents(l);
    out.insert(out.end(), e.begin(), e.end());
  }
  return out;
}

namespace {

Quat QMul(const Quat& a, const Quat& b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
Quat QConj(const Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }
Vec3 QRotate(const Quat& q, const Vec3& v) {
  Quat r = QMul(QMul(q, Quat{v.x, v.y, v.z, 0.0f}), QConj(q));
  return {r.x, r.y, r.z};
}
// Normalised wa * a + wb * b, b on a's hemisphere.
Quat QBlend(const Quat& a, float wa, const Quat& b, float wb) {
  if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f) wb = -wb;
  Quat q{wa * a.x + wb * b.x, wa * a.y + wb * b.y, wa * a.z + wb * b.z, wa * a.w + wb * b.w};
  float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  return {q.x / n, q.y / n, q.z / n, q.w / n};
}
// Pose from the start of clip key to clip time c (sample is relative to the clip start).
Graph::RootPose Lap(const Graph::RootSample& sample, uint32_t key, float c0, float c1) {
  const Graph::RootPose a = sample(key, c0), b = sample(key, c1);
  return {QMul(QConj(a.q), b.q), {b.t.x - a.t.x, b.t.y - a.t.y, b.t.z - a.t.z}};
}

}  // namespace

Graph::RootPose Graph::NodeMotion(const Instance& in, uint32_t off, float t0, float t1,
                                  const RootSample& sample) const {
  const std::vector<uint8_t>& b = in.blob;
  constexpr RootPose kNoMotion{{0, 0, 0, 1}, {0, 0, 0}};
  auto blend = [&](uint32_t a, uint32_t c, uint8_t op, float w) {
    if (a == kNone || c == kNone)
      return a != kNone ? NodeMotion(in, a * 4u, t0, t1, sample) : NodeMotion(in, c * 4u, t0, t1, sample);
    RootPose ra = NodeMotion(in, a * 4u, t0, t1, sample), rc = NodeMotion(in, c * 4u, t0, t1, sample);
    float fa = (op == 2 || op == 3) ? 1.0f : 1.0f - w, fc = op == 3 ? 1.0f : w;
    Vec3 t{fa * ra.t.x + fc * rc.t.x, fa * ra.t.y + fc * rc.t.y, fa * ra.t.z + fc * rc.t.z};
    Quat q = (op == 2 || op == 3) ? QMul(ra.q, QBlend(Quat{0, 0, 0, 1}, 1.0f - fc, rc.q, fc))
                                  : QBlend(ra.q, fa, rc.q, fc);
    return RootPose{q, t};
  };
  switch (At<uint8_t>(b, off + kType)) {
    case 1: {
      const ClipDef* c = in.clipOf[off / 4];
      if (!c || in.duration <= 0.0f) return kNoMotion;
      float seg = c->duration / float(c->segments);
      bool loop = in.flags & kLoop;
      float start = loop ? 0.0f : At<float>(b, off + 0x60);
      float len = loop ? seg : MaxSS(seg - start, 1e-5f);
      float c0 = start + t0 / in.duration * len, c1 = start + t1 / in.duration * len;
      if (c1 >= c0) return Lap(sample, c->key, c0, c1);
      // Wrapped: to the end of the lap, then from the start of the next.
      const RootPose a = Lap(sample, c->key, c0, start + len), n = Lap(sample, c->key, start, c1);
      const Vec3 nt = QRotate(sample(c->key, start + len).q, n.t);
      return {QMul(a.q, n.q), {a.t.x + nt.x, a.t.y + nt.y, a.t.z + nt.z}};
    }
    case 2:
      return blend(At<uint16_t>(b, off + 0x28), At<uint16_t>(b, off + 0x2a), At<uint8_t>(b, off + 0x2c),
                   MinSS(MaxSS(At<float>(b, off + 0x34), 0.0f), 1.0f));
    case 5: {
      uint32_t kids = At<uint16_t>(b, off + 0x2c) * 4u;
      int8_t a = At<int8_t>(b, off + 0x34), c = At<int8_t>(b, off + 0x35);
      return blend(a != -1 ? At<uint16_t>(b, kids + 2u * uint32_t(a)) : kNone,
                   c != -1 ? At<uint16_t>(b, kids + 2u * uint32_t(c)) : kNone,
                   uint8_t((At<uint8_t>(b, off + 0x28) & 1) * 2 | 1), At<float>(b, off + 0x38));
    }
    case 7: {
      int16_t cur = At<int16_t>(b, off + 0x30);
      return cur != -1 ? NodeMotion(in, uint16_t(cur) * 4u, t0, t1, sample) : kNoMotion;
    }
    case 9: {
      uint16_t n = At<uint16_t>(b, off + 0x28);
      int32_t idx = std::min(std::max(At<int32_t>(b, off + 0x2c), 0), int32_t(n) - 1);
      return NodeMotion(in, At<uint16_t>(b, At<uint16_t>(b, off + 0x2a) * 4u + 2u * uint32_t(idx)) * 4u, t0, t1,
                        sample);
    }
    case 10: {  // 0x28de4e0 negates the child's root x and the rotation's y, z
      RootPose r = NodeMotion(in, At<uint16_t>(b, off + 0x28) * 4u, t0, t1, sample);
      return {{r.q.x, -r.q.y, -r.q.z, r.q.w}, {-r.t.x, r.t.y, r.t.z}};
    }
    default:
      Fail("node type not ported", At<uint8_t>(b, off + kType));
  }
}

RootTracks RootTracks::Load(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) Fail(("cannot open " + path).c_str());
  char magic[8];
  uint32_t n = 0;
  if (std::fread(magic, 1, 8, f) != 8 || std::memcmp(magic, "TSROOT02", 8) != 0 || std::fread(&n, 4, 1, f) != 1)
    Fail(("not a TSROOT02 file (anim/bake_root.py): " + path).c_str());
  RootTracks r;
  for (uint32_t i = 0; i < n; ++i) {
    uint32_t head[2];
    if (std::fread(head, 4, 2, f) != 2) Fail("short root track file");
    Track& t = r.tracks_[head[0]];
    t.t.resize(head[1]);
    t.q.resize(head[1]);
    if (std::fread(t.t.data(), sizeof(Vec3), t.t.size(), f) != t.t.size() ||
        std::fread(t.q.data(), sizeof(Quat), t.q.size(), f) != t.q.size())
      Fail("short root track", head[0]);
  }
  std::fclose(f);
  return r;
}

const RootTracks::Track& RootTracks::Get(uint32_t key) const {
  auto it = tracks_.find(key);
  if (it == tracks_.end()) Fail("clip has no root track (anim/bake_root.py)", key);
  return it->second;
}

Graph::RootPose RootTracks::At(const Data& d, uint32_t key, float time) const {
  const Track& r = Get(key);
  const size_t n = r.t.size();
  const float f = std::clamp(time * d.clips.at(key).fps, 0.0f, float(n - 1));
  const size_t i = n > 1 ? std::min(size_t(f), n - 2) : 0, j = std::min(i + 1, n - 1);
  const float u = n > 1 ? f - float(i) : 0.0f;
  const Vec3 &a = r.t[i], &b = r.t[j];
  // QuatSlerp 0x31233f0: no normalisation (the i16 records give |q| = 32767/32768 for identity).
  const Quat p = r.q[i];
  Quat q = r.q[j];
  float c = q.z * p.z + q.w * p.w + (q.x * p.x + q.y * p.y);
  if (c < 0.0f) q = {-q.x, -q.y, -q.z, -q.w}, c = -c;
  Quat o;
  if (c > 0.9999f) {
    o = {(q.x - p.x) * u + p.x, (q.y - p.y) * u + p.y, (q.z - p.z) * u + p.z, (q.w - p.w) * u + p.w};
  } else {
    const float th = std::acos(c), inv = 1.0f / std::sin(th);
    const float wp = std::sin((1.0f - u) * th) * inv, wq = std::sin(th * u) * inv;
    o = {wp * p.x + q.x * wq, wp * p.y + q.y * wq, wp * p.z + q.z * wq, wp * p.w + q.w * wq};
  }
  return {o, {(b.x - a.x) * u + a.x, (b.y - a.y) * u + a.y, (b.z - a.z) * u + a.z}};
}

JointTracks JointTracks::Load(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) Fail(("cannot open " + path).c_str());
  char magic[8];
  uint32_t nj = 0, n = 0;
  if (std::fread(magic, 1, 8, f) != 8 || std::memcmp(magic, "TSJOINT1", 8) != 0 || std::fread(&nj, 4, 1, f) != 1)
    Fail(("not a TSJOINT1 file (anim/bake_joints.py): " + path).c_str());
  JointTracks r;
  r.joints_.resize(nj);
  if (std::fread(r.joints_.data(), 4, nj, f) != nj || std::fread(&n, 4, 1, f) != 1) Fail("short joint track file");
  for (uint32_t i = 0; i < n; ++i) {
    uint32_t head[2];
    if (std::fread(head, 4, 2, f) != 2) Fail("short joint track file");
    std::vector<Vec3>& t = r.tracks_[head[0]];
    t.resize(size_t(nj) * head[1]);
    if (std::fread(t.data(), sizeof(Vec3), t.size(), f) != t.size()) Fail("short joint track", head[0]);
  }
  std::fclose(f);
  return r;
}

Vec3 JointTracks::At(const Data& d, uint32_t key, uint32_t joint, float time) const {
  auto it = tracks_.find(key);
  if (it == tracks_.end()) Fail("clip has no joint track (anim/bake_joints.py; additive clips have none)", key);
  auto j = std::find(joints_.begin(), joints_.end(), joint);
  if (j == joints_.end()) Fail("joint not baked (anim/bake_joints.py)", joint);
  const size_t n = it->second.size() / joints_.size();
  const Vec3* p = it->second.data() + size_t(j - joints_.begin()) * n;
  const float f = std::clamp(time * d.clips.at(key).fps, 0.0f, float(n - 1));
  const size_t i = n > 1 ? std::min(size_t(f), n - 2) : 0, k = std::min(i + 1, n - 1);
  const float u = n > 1 ? f - float(i) : 0.0f;
  return {(p[k].x - p[i].x) * u + p[i].x, (p[k].y - p[i].y) * u + p[i].y, (p[k].z - p[i].z) * u + p[i].z};
}

Graph::RootPose Graph::RootMotion(const Instance& in, float t0, float t1, const RootSample& sample) const {
  const float end = in.duration - 1e-4f;
  const bool apart = std::fabs(t0 - t1) > 1e-4f;
  t0 = MaxSS(t0, 0.0f);
  if (apart) {
    t1 = MinSS(end, t1);
  } else {
    t0 = t1 = MinSS(end, t0);
  }
  return NodeMotion(in, in.cls->root(), t0, t1, sample);
}

std::optional<Vec3> Graph::NodeJoint(const Instance& in, uint32_t off, const JointSample& sample) const {
  const std::vector<uint8_t>& b = in.blob;
  auto blend = [&](uint32_t a, uint32_t c, uint8_t op, float w) -> std::optional<Vec3> {
    std::optional<Vec3> pa = a != kNone ? NodeJoint(in, a * 4u, sample) : std::nullopt;
    if (op == 2 || op == 3) return pa;
    std::optional<Vec3> pc = c != kNone ? NodeJoint(in, c * 4u, sample) : std::nullopt;
    if (!pa || !pc) return pa ? pa : pc;
    return Vec3{(pc->x - pa->x) * w + pa->x, (pc->y - pa->y) * w + pa->y, (pc->z - pa->z) * w + pa->z};
  };
  switch (At<uint8_t>(b, off + kType)) {
    case 1: {
      const ClipDef* c = in.clipOf[off / 4];
      if (!c) return std::nullopt;
      if (At<uint8_t>(b, off + kFlags) & 1) return sample(c->key, At<float>(b, off + 8) * c->duration);
      if (At<uint16_t>(b, off + 0x28) & 1) Fail("joint position: clip node phase source not ported", off);
      return sample(c->key, ClipTime(in, off, *c, in.phase, in.loops));
    }
    case 2:
      return blend(At<uint16_t>(b, off + 0x28), At<uint16_t>(b, off + 0x2a), At<uint8_t>(b, off + 0x2c),
                   MinSS(MaxSS(At<float>(b, off + 0x34), 0.0f), 1.0f));
    case 5: {
      uint32_t kids = At<uint16_t>(b, off + 0x2c) * 4u;
      int8_t a = At<int8_t>(b, off + 0x34), c = At<int8_t>(b, off + 0x35);
      return blend(a != -1 ? At<uint16_t>(b, kids + 2u * uint32_t(a)) : kNone,
                   c != -1 ? At<uint16_t>(b, kids + 2u * uint32_t(c)) : kNone, 1, At<float>(b, off + 0x38));
    }
    case 7: {
      int16_t cur = At<int16_t>(b, off + 0x30);
      return cur != -1 ? NodeJoint(in, uint16_t(cur) * 4u, sample) : std::nullopt;
    }
    case 9: {
      uint16_t n = At<uint16_t>(b, off + 0x28);
      int32_t idx = std::min(std::max(At<int32_t>(b, off + 0x2c), 0), int32_t(n) - 1);
      return NodeJoint(in, At<uint16_t>(b, At<uint16_t>(b, off + 0x2a) * 4u + 2u * uint32_t(idx)) * 4u, sample);
    }
    case 10: {
      std::optional<Vec3> p = NodeJoint(in, At<uint16_t>(b, off + 0x28) * 4u, sample);
      if (p) p->x = -p->x;
      return p;
    }
    default:
      Fail("node type not ported", At<uint8_t>(b, off + kType));
  }
}

std::optional<Vec3> Graph::JointPosition(const Instance& in, const JointSample& sample) const {
  return NodeJoint(in, in.cls->root(), sample);
}

std::optional<Vec3> Graph::LayerJointPosition(int layer, const JointSample& sample) const {
  std::optional<Vec3> p;
  for (const Instance* in : Layer(layer)) {
    const std::optional<Vec3> q = JointPosition(*in, sample);
    if (!q) continue;
    const float w = p ? in->weight : 1.0f;
    p = p ? Vec3{(q->x - p->x) * w + p->x, (q->y - p->y) * w + p->y, (q->z - p->z) * w + p->z} : *q;
  }
  return p;
}

// ---- clock ------------------------------------------------------------------------------------------------

void Graph::Clock(Instance& in, float dt, const SyncRecord* src, bool sync, const Emit* emit) {
  if (in.cls->nodes() == 0) {
    if (emit) {
      emit->cmds.Empty(1, uint8_t(in.layer));
      in.flags |= kPushed;
    }
    return;
  }
  in.step = dt * in.rate;
  in.synced = false;
  BindTags(in);
  Node(in, in.cls->root(), sync ? 1 : 0, src);
  float dur = At<float>(in.blob, in.cls->root() + kDur);
  in.duration = dur;
  if (dt != 0.0f) {
    float d = dur <= 1e-5f ? 0.0f : (dt * in.rate) / dur;
    float p = in.phase + d;
    if (!(in.flags & kLoop)) {
      p = MinSS(MaxSS(p, 0.0f), 1.0f);
    } else {
      in.prevLoops = uint16_t(in.prevLoops + int(in.prevPhase + in.stepPhase));
      int whole = int(p);
      in.loops = uint16_t(in.loops + whole);
      in.flags = whole != 0 ? in.flags | kWrapped : in.flags & ~kWrapped;
      p -= std::floor(p);
    }
    in.prevPhase = in.phase;
    in.phase = p;
    in.stepPhase = d;
  }
  in.flags &= ~kPushed;
  const uint16_t before = emit ? emit->cmds.Nodes() : 0;
  Evaluate(in, in.cls->root(), emit);
  if (emit && emit->cmds.Nodes() != before) in.flags |= kPushed;
  in.window = Rec(in.blob, in.cls->root());
  ++in.updates;
}

pose::Pose Graph::InstancePose(const Instance& in, float t, const Clips& clips, const pose::Rig& rig) {
  Instance c = in;
  pose::Commands cmds(0x2000, 0x32, 0x20);
  if (c.cls->nodes() == 0) {
    cmds.Empty(1, uint8_t(c.layer));
  } else {
    BindTags(c);
    Node(c, c.cls->root(), 0, nullptr);
    const float dur = At<float>(c.blob, c.cls->root() + kDur);
    const float end = dur - 1e-4f;
    const float t1 = MinSS(end, t == FLT_MAX ? end : t), inv = 1.0f / dur;
    if (dur <= 1e-5f) {
      c.prevPhase = 0;
      c.phase = 0;
    } else {
      c.prevPhase = inv * 0.0f;
      c.phase = inv * t1;
    }
    c.step = std::fabs(t1);
    c.loops = c.prevLoops = 0;
    c.stepPhase = c.step * inv;
    c.duration = dur;
    const Emit emit{cmds, clips};
    Evaluate(c, c.cls->root(), &emit);
  }
  cmds.Finish();
  pose::Matrix identity{};
  for (int i = 0; i < 4; ++i) identity.m[i][i] = 1.0f;
  return pose::Run(cmds, rig, identity);
}

Clips::Clips(const assets::Archives& archives, std::span<const std::string> animsets) : archives_(archives) {
  for (const std::string& path : animsets) {
    const std::vector<uint8_t> asset = archives.Extract(path);
    const auto lookup = assets::Dat1(asset).Section(0xB79CF1D7);
    for (size_t o = 0; o + 24 <= lookup.size(); o += 24) {
      uint32_t key, kind;
      uint64_t id;
      std::memcpy(&key, lookup.data() + o, 4);
      std::memcpy(&kind, lookup.data() + o + 4, 4);
      std::memcpy(&id, lookup.data() + o + 12, 8);
      if (kind != 1) assets_.emplace(key, id);
    }
  }
}

const pose::Clip& Clips::Get(uint32_t key) const {
  auto it = loaded_.find(key);
  if (it == loaded_.end()) {
    auto a = assets_.find(key);
    if (a == assets_.end()) Fail("clip key in no animset of the stack", key);
    Loaded l;
    l.clip = std::make_unique<assets::AnimClip>(archives_.Extract(a->second));
    l.record = std::make_unique<pose::Clip>(*l.clip);
    it = loaded_.emplace(key, std::move(l)).first;
  }
  return *it->second.record;
}

std::vector<std::string> Animsets(std::string_view hero) {
  const std::string master = R"(characters\hero\hma_master\spiderman_traversal.animset)";
  if (hero == "peter") return {master, R"(characters\hero\hma_master\spiderman_base.animset)"};
  if (hero == "miles")
    return {R"(characters\hero\hero_spiderman_milesmorales\miles_spiderman_traversal.animset)", master,
            R"(characters\hero\hma_master\miles_spiderman_base.animset)"};
  Fail("no animset stack for this hero");
}

// ---- crossfades -------------------------------------------------------------------------------------------

namespace {

void BlendIn(Instance& in, float secs) {  // 0x28dab40
  in.blendElapsed = 0;
  in.blendSecs = secs < 1e-4f ? 0.0f : secs;
  in.flags = (in.flags & ~kBlendOut) | kBlendIn;
  in.blendInv = 0.0001f <= secs ? 1.0f / secs : 0.0f;
}

void BlendOut(Instance& in, float secs, bool keepIn) {  // 0x28daba0
  float e = secs;
  if (!(in.flags & kBlendIn)) {
    if (in.flags & kBlendOut) e = secs * in.weight;
  } else if (keepIn) {
    e = MinSS(in.blendElapsed, secs);
  }
  in.blendElapsed = e;
  in.blendSecs = secs < 1e-4f ? 0.0f : secs;
  in.flags = (in.flags & ~kBlendIn) | kBlendOut;
  in.blendInv = 0.0001f <= secs ? 1.0f / secs : 0.0f;
}

void StepBlend(Instance& in, float d) {  // 0x28db420
  if (in.flags & kBlendIn) {
    float e = in.blendElapsed + d;
    bool done = in.blendSecs <= e;
    in.weight = done ? 1.0f : e * in.blendInv;
    in.blendElapsed = MinSS(in.blendSecs, e);
    if (done) in.flags &= ~kBlendIn;
    return;
  }
  float e = in.blendElapsed;
  if (in.flags & kBlendOut) {
    e -= d;
    if (0.0f < e) {
      in.weight = e * in.blendInv;
      in.blendElapsed = e;
      return;
    }
    e = 0;
    in.flags &= ~(kBlendOut | kActive);
  }
  in.weight = 0;
  in.blendElapsed = e;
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
}

void Graph::Advance(float dt, const Emit* emit) {
  probes_.clear();
  UpdateBlends(dt, true);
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
      Clock(*in, dt, src, sync, emit);
      slotRecord_.at(layer) = in->window;
      src = &in->window;
      prev = in;
      if (emit) {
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
  if (type >= sizeof kNodeSize || !kNodeSize[type]) Fail("bad node type", type);
  return kNodeSize[type];
}

std::unique_ptr<Instance> Graph::Make(const ClassDef& cls) {
  auto own = std::make_unique<Instance>();
  Instance& in = *own;
  in.cls = &cls;
  in.blob = cls.blob;
  in.clipOf.assign(in.blob.size() / 4 + 1, nullptr);
  in.resolved.assign(in.blob.size() / 4 + 1, kUnresolved);
  in.varOff.assign(cls.vars(), 0);
  in.handle = nextHandle_++;
  in.flags = cls.flags() | kActive;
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
  probes_.push_back(Make(data_->Class(cls)));
  Instance& in = *probes_.back();
  in.tags = tags_;
  Bind(in);
  Clock(in, 0.0f, nullptr, false, nullptr);
  return in;
}

uint32_t Graph::Request(uint32_t anim, float blend) {
  const ClassDef& cls = data_->Class(anim);
  UpdateBlends(0.0f, false);
  int layer = int(cls.layer());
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

  auto own = Make(cls);
  Instance& in = *own;

  // Blend time (0x28cff60): the new class's word 15 with no current instance, word 17 for the same class, the
  // current class's transition entry, else the new class's word 14.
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
      if (At<uint32_t>(cc.blob, cc.transOff() + 8 * i) == anim) {
        t = At<float>(cc.blob, cc.transOff() + 8 * i + 4);
        break;
      }
  }
  float secs = t * (blend < 0.0f ? defaultBlend_ : blend);
  BlendIn(in, secs);
  for (Instance* o : list)
    if (o->flags & kActive) BlendOut(*o, secs, true);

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

  list.push_back(&in);
  current_[layer] = in.handle;
  inst_.push_back(std::move(own));
  Bind(in);
  Clock(in, 0.0f, src, sync, nullptr);
  return in.handle;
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

void Graph::SetInstanceFlag(uint32_t hash) {
  if (!last_) Fail("SetInstanceFlag without an instance", hash);
  const ClassDef& c = *last_->cls;
  for (uint32_t i = 0; i < c.vars(); ++i)
    if (At<uint32_t>(c.blob, c.varOff() + 12 * i) == hash) last_->varOff[i] = 1;
}

void Graph::PinTag(uint32_t key, bool pin) {
  if (!last_) Fail("PinTag without an instance", key);
  auto& pins = last_->pins;
  auto it = std::find_if(pins.begin(), pins.end(), [&](auto& p) { return p.first == key; });
  if (it != pins.end()) {
    if (!pin) pins.erase(it);
    return;
  }
  if (!pin || pins.size() >= 8) return;
  pins.emplace_back(key, Tag(key));  // 0x28f3ac0 on the graph's tag set
  std::sort(pins.begin(), pins.end());
}

}  // namespace msm2::animgraph
