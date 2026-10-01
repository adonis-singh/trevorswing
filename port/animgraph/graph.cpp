// Hero animation graph runtime (0x28c7080 request, 0x28d5050 crossfades, 0x28db140 clock, 0x28d9da0 node
// durations). docs/log/anim-blend.md.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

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
  if (r.d.size() < 8 || std::memcmp(r.d.data(), "TSAG0002", 8) != 0) Fail("not a TSAG0002 file");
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

void Graph::BindTags(Instance& in) const {
  if (in.flags & kFrozen) return;
  const ClassDef& c = *in.cls;
  for (uint32_t i = 0; i < c.tags(); ++i) {
    uint32_t e = c.tagOff() + 16 * i;
    uint8_t flags = At<uint8_t>(in.blob, e + 6), count = At<uint8_t>(in.blob, e + 7);
    uint16_t values = At<uint16_t>(in.blob, e + 0xc);
    auto it = tags_.find(At<uint32_t>(in.blob, e + 8));
    uint32_t v = it == tags_.end() ? 0 : it->second, idx = 0;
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

const GroupEntry* Graph::Match(const ClipDef& c) const {
  if (tags_.empty()) return nullptr;
  std::vector<std::pair<uint32_t, uint32_t>> actor(tags_.begin(), tags_.end());
  std::sort(actor.begin(), actor.end());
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
  const GroupEntry* e = Match(c);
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

void Graph::ClipNode(Instance& in, uint32_t off, bool sync) {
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
    return;
  }
  if ((At<uint8_t>(b, off + kFlags) & 1) || (nflags & 0x11)) {
    dur = (nflags & 0x10) ? clip->duration : 1.0f / clip->fps;
    return;
  }
  if (!sync && changed && in.updates != 0 && !(in.flags & kNoSync)) sync = true;
  if (sync) in.syncSkipped = true;
  float seg = clip->duration / float(clip->segments);
  float len;
  if (in.flags & kLoop) {
    len = seg;
  } else {
    float p0 = At<float>(b, off + 0x5c), start = At<float>(b, off + 0x60);
    len = (1.0f - p0) * seg > 1e-5f ? seg - start : 1e-5f;
    if ((nflags & 0x40) && !changed) return;
  }
  dur = Scaled(len, At<float>(b, off + kSpeed));
}

void Graph::Node(Instance& in, uint32_t off, bool sync, bool ref) {
  std::vector<uint8_t>& b = in.blob;
  float speed = At<float>(b, off + kSpeed);
  float& dur = At<float>(b, off + kDur);
  auto childDur = [&](uint16_t w) { return At<float>(b, w * 4u + kDur); };
  bool canSync = in.updates != 0 && !(in.flags & kNoSync);
  switch (At<uint8_t>(b, off + kType)) {
    case 1:
      ClipNode(in, off, sync);
      return;
    case 2: {  // bi-blend 0x28dc2d0
      uint16_t a = At<uint16_t>(b, off + 0x28), c = At<uint16_t>(b, off + 0x2a);
      if (a != kNone) Node(in, a * 4u, sync, ref);
      if (c != kNone) Node(in, c * 4u, sync, ref);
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
      if (ka != kNone) Node(in, ka * 4u, sync || (newA && canSync), ref || (newA && canSync));
      if (kb != kNone) Node(in, kb * 4u, sync || (newB && canSync), ref || (newB && canSync));
      float d = kb == kNone ? childDur(ka) : (childDur(kb) - childDur(ka)) * w + childDur(ka);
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
        if (!(in.flags & kNoSync)) sync = true;
      }
      Node(in, uint16_t(cur) * 4u, sync, ref);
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
        sync = sync || ref;
      }
      Node(in, kid * 4u, sync, ref);
      dur = Scaled(childDur(kid), speed);
      return;
    }
    case 10: {  // mirror 0x28dcdf0
      uint16_t kid = At<uint16_t>(b, off + 0x28);
      Node(in, kid * 4u, sync, ref);
      dur = Scaled(childDur(kid), speed);
      return;
    }
    default:
      Fail("node type not ported", At<uint8_t>(b, off + kType));
  }
}

// ---- events -----------------------------------------------------------------------------------------------

// The events a node's commands carry (0x28d75c0 dispatch, merged by the executor 0x293c830): a clip node its
// clip's events in the query window (0x293e8c0); a two-child blend (0x28ddaa0, 0x28ddc60) that dispatched both
// children keeps each side's events by the blend command's op (+0xc) and event mode (+0xd) (0x293a7b0,
// 0x293cc30); with one child its events pass through. False when the node emits nothing.
bool Graph::NodeEvents(const Instance& in, uint32_t off, float end, std::vector<Event>& out) const {
  const std::vector<uint8_t>& b = in.blob;
  auto blend = [&](uint32_t a, uint32_t c, uint8_t op, uint8_t mode, float w) {
    std::vector<Event> ea, ec;
    bool ha = a != kNone && NodeEvents(in, a * 4u, end, ea);
    bool hc = c != kNone && NodeEvents(in, c * 4u, end, ec);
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
      const float kInv65535 = Bits(0x37800080u);
      float d = c->duration;
      float scale = d * kInv65535;
      auto hi = uint16_t(int32_t(((1.0f / d) * end) * 65535.0f + 0.5f));
      float seg = d / float(c->segments);
      float invSeg = 1.0f / seg;
      float start = (in.flags & kLoop) ? 0.0f : At<float>(b, off + 0x60);
      for (const ClipEvent& e : c->events) {
        if (e.time >= hi) break;
        float t = float(e.time) * scale;
        float a = std::fabs(t);
        float r = a - std::floor(invSeg * a) * seg;
        if (!(0.0f <= t)) r = -r;
        float x = r - start;
        x -= std::floor(invSeg * x) * seg;
        float len = (in.flags & kLoop) ? seg : MaxSS(seg - start, 1e-5f);
        out.push_back(Event{&e, (x / len + 0.0f) * in.duration});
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
      return At<int16_t>(b, off + 0x30) != -1 && NodeEvents(in, uint16_t(At<int16_t>(b, off + 0x30)) * 4u, end, out);
    case 9: {
      uint16_t n = At<uint16_t>(b, off + 0x28);
      int32_t idx = std::min(std::max(At<int32_t>(b, off + 0x2c), 0), int32_t(n) - 1);
      return NodeEvents(in, At<uint16_t>(b, At<uint16_t>(b, off + 0x2a) * 4u + 2u * uint32_t(idx)) * 4u, end, out);
    }
    case 10:
      return NodeEvents(in, At<uint16_t>(b, off + 0x28) * 4u, end, out);
    default:
      Fail("node type not ported", At<uint8_t>(b, off + kType));
  }
}

std::optional<Graph::Event> Graph::FirstEvent(const Instance& in, uint32_t type) const {
  std::vector<Event> all;
  NodeEvents(in, in.cls->root(), in.duration - 1e-4f, all);  // 0x28db610: to FLT_MAX, clamped to the duration
  for (const Event& e : all)
    if (e.ev->type == type) return e;
  return std::nullopt;
}

// ---- root velocity ----------------------------------------------------------------------------------------

Vec3 Graph::NodeRoot(const Instance& in, uint32_t off, const RootSlope& slope) const {
  const std::vector<uint8_t>& b = in.blob;
  auto blend = [&](uint32_t a, uint32_t c, uint8_t op, float w) {
    if (a == kNone || c == kNone) return a != kNone ? NodeRoot(in, a * 4u, slope) : NodeRoot(in, c * 4u, slope);
    Vec3 ra = NodeRoot(in, a * 4u, slope), rc = NodeRoot(in, c * 4u, slope);
    float fa = (op == 2 || op == 3) ? 1.0f : 1.0f - w, fc = op == 3 ? 1.0f : w;
    return Vec3{fa * ra.x + fc * rc.x, fa * ra.y + fc * rc.y, fa * ra.z + fc * rc.z};
  };
  switch (At<uint8_t>(b, off + kType)) {
    case 1: {
      const ClipDef* c = in.clipOf[off / 4];
      return c ? slope(c->key, in.phase) : Vec3{0, 0, 0};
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
      return cur != -1 ? NodeRoot(in, uint16_t(cur) * 4u, slope) : Vec3{0, 0, 0};
    }
    case 9: {
      uint16_t n = At<uint16_t>(b, off + 0x28);
      int32_t idx = std::min(std::max(At<int32_t>(b, off + 0x2c), 0), int32_t(n) - 1);
      return NodeRoot(in, At<uint16_t>(b, At<uint16_t>(b, off + 0x2a) * 4u + 2u * uint32_t(idx)) * 4u, slope);
    }
    case 10: {
      Vec3 r = NodeRoot(in, At<uint16_t>(b, off + 0x28) * 4u, slope);
      return Vec3{-r.x, r.y, r.z};
    }
    default:
      Fail("node type not ported", At<uint8_t>(b, off + kType));
  }
}

Vec3 Graph::RootVelocity(const Instance& in, const RootSlope& slope) const {
  if (in.duration <= 1e-5f) return Vec3{0, 0, 0};
  Vec3 r = NodeRoot(in, in.cls->root(), slope);
  float k = in.rate / in.duration;
  return Vec3{r.x * k, r.y * k, r.z * k};
}

// ---- clock ------------------------------------------------------------------------------------------------

void Graph::Clock(Instance& in, float dt, bool sync) {
  in.step = dt * in.rate;
  BindTags(in);
  Node(in, in.cls->root(), sync, sync);
  float dur = At<float>(in.blob, in.cls->root() + kDur);
  in.duration = dur;
  if (dt != 0.0f) {
    float d = dur <= 1e-5f ? 0.0f : (dt * in.rate) / dur;
    float p = in.phase + d;
    if (!(in.flags & kLoop)) {
      p = MinSS(MaxSS(p, 0.0f), 1.0f);
    } else {
      int whole = int(p);
      in.loops = uint16_t(in.loops + whole);
      in.flags = whole != 0 ? in.flags | kWrapped : in.flags & ~kWrapped;
      p -= std::floor(p);
    }
    in.prevPhase = in.phase;
    in.phase = p;
    in.stepPhase = d;
  }
  ++in.updates;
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

void Graph::UpdateBlends(float dt, bool setCurrent) {
  for (auto it = layers_.begin(); it != layers_.end();) {
    std::vector<Instance*>& list = it->second;
    Instance* cand[3] = {};
    float best[3] = {-1.0f, -1.0f, -1.0f};
    for (Instance* in : list) {
      if (!(in->flags & kActive)) continue;
      float w = 1.0f;
      bool blending = in->flags & (kBlendIn | kBlendOut);
      if (!blending && (in->flags & kAutoOut)) {
        float rem = in->duration - in->duration * in->phase;
        if (rem <= in->words[2]) {
          BlendOut(*in, MinSS(in->words[2], rem), false);
          blending = true;
        }
      }
      if (blending) {
        StepBlend(*in, dt * in->blendRate);
        w = in->weight;
      } else if (in->flags & kWeightHeld) {
        w = in->weight;
      }
      if (!(in->flags & kActive)) continue;
      if (!(in->flags & (kBlendIn | kBlendOut)))
        cand[0] = in;
      else if ((in->flags & kBlendIn) && best[1] < w)
        cand[1] = in, best[1] = w;
      else if ((in->flags & kBlendOut) && best[2] < w)
        cand[2] = in, best[2] = w;
    }
    if (setCurrent)
      for (Instance* c : cand)
        if (c) {
          current_[it->first] = c->handle;
          break;
        }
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
      it = layers_.erase(it);
    } else {
      ++it;
    }
  }
}

void Graph::Advance(float dt) {
  probes_.clear();
  UpdateBlends(dt, true);
  for (const auto& in : inst_) {
    Bind(*in);
    Clock(*in, dt, false);
  }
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
  static const uint8_t kSize[] = {0, 104, 56, 56, 0, 60, 80, 56, 76, 52, 44, 44, 68};  // 0x9efc4c0
  for (uint32_t i = 0; i < cls.nodes(); ++i) {
    uint8_t t = in.blob[off + kType];
    if (t >= sizeof kSize || !kSize[t]) Fail("bad node type", t);
    if (t == 7) At<uint16_t>(in.blob, off + 0x30) = kNone;
    off += kSize[t];
  }
  return own;
}

const Instance& Graph::Probe(uint32_t cls) {
  probes_.push_back(Make(data_->Class(cls)));
  Instance& in = *probes_.back();
  Bind(in);
  Clock(in, 0.0f, false);
  return in;
}

uint32_t Graph::Request(uint32_t anim, float blend) {
  const ClassDef& cls = data_->Class(anim);
  UpdateBlends(0.0f, false);
  int layer = int(cls.layer());
  bool existed = layers_.count(layer) != 0;
  std::vector<Instance*>& list = layers_[layer];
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

  if (layer != 0 && (in.flags & 0xc00)) {
    // Rate taken from layer 0 (0x800) or the previous layer (0x400).
    std::map<int, std::vector<Instance*>*> order;
    for (auto& [l, v] : layers_) order[l] = &v;
    auto self = order.find(layer);
    const Instance* src = nullptr;
    if (in.flags & 0x400) {
      if (self != order.begin()) src = CurrentMut(std::prev(self)->first);
    } else {
      src = CurrentMut(order.begin()->first);
    }
    if (src && std::isfinite(src->rate)) in.rate = MinSS(MaxSS(src->rate, -20.0f), 20.0f);
  }

  list.push_back(&in);
  current_[layer] = in.handle;
  inst_.push_back(std::move(own));
  Bind(in);
  Clock(in, 0.0f, !(in.flags & kNoSync) && (existed || (in.flags & 0xc00)));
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

}  // namespace msm2::animgraph
