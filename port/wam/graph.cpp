// The WAM graph's NodeGraph runtime (msm2/wam_graph.h, docs/re/wam.md): instance construction 0x2bc3d90, the queue
// 0x2bc5dd0 / 0x2bc4c30 / 0x2bc23e0 / 0x2bc5cb0, data pulls 0x2bc23d0, the WAM run 0xfccf40 / 0xfccc50.
#include "msm2/wam_graph.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "wam_nodes.h"

namespace msm2::wam {

namespace {

template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

constexpr size_t kQueueCapacity = 1024;  // the instance's +0xd4 (dev/wam-2: 1024 entries of 8 bytes)

}  // namespace

Graph::Graph(std::vector<uint8_t> f, uint64_t graphId) : id(graphId) {
  if (f.size() < 28 || std::memcmp(f.data(), "TSWAM001", 8) != 0) throw std::runtime_error("wam graph: not TSWAM001");
  const uint32_t nn = Get<uint32_t>(f.data(), 12), nc = Get<uint32_t>(f.data(), 16), bs = Get<uint32_t>(f.data(), 20),
                 nr = Get<uint32_t>(f.data(), 24);
  typeHash = Get<uint32_t>(f.data(), 8);
  size_t o = 28;
  uint32_t totalPlugs = 0;
  for (uint32_t i = 0; i < nn; ++i, o += 24) {
    GraphNode n{};
    n.cls = Get<uint32_t>(f.data(), o);
    const uint32_t at = Get<uint32_t>(f.data(), o + 4);
    n.id = Get<uint64_t>(f.data(), o + 8);
    n.plugCount = Get<uint32_t>(f.data(), o + 16);
    n.firstPlug = Get<uint32_t>(f.data(), o + 20);
    n.def = reinterpret_cast<uint8_t*>(uintptr_t(at));  // fixed up below
    totalPlugs += n.plugCount;
    nodes.push_back(n);
  }
  for (uint32_t i = 0; i < totalPlugs; ++i, o += 24) {
    GraphPlug p{};
    p.field = Get<uint32_t>(f.data(), o);
    p.defOff = Get<uint32_t>(f.data(), o + 4);
    p.id = Get<uint64_t>(f.data(), o + 8);
    p.type = Get<uint32_t>(f.data(), o + 16);
    p.output = f[o + 20];
    p.element = f[o + 21];
    p.valueSize = Get<uint16_t>(f.data(), o + 22);
    plugs.push_back(p);
  }
  for (uint32_t i = 0; i < nc; ++i, o += 16) conns.emplace_back(Get<uint64_t>(f.data(), o), Get<uint64_t>(f.data(), o + 8));
  if (o + bs + 4ull * nr != f.size()) throw std::runtime_error("wam graph: size");
  blob_.reset(new (std::align_val_t(16)) uint8_t[bs]);
  std::memcpy(blob_.get(), f.data() + o, bs);
  o += bs;
  for (uint32_t i = 0; i < nr; ++i, o += 4) {
    const uint32_t at = Get<uint32_t>(f.data(), o);
    const uint64_t target = Get<uint64_t>(blob_.get(), at);
    const uint64_t abs = reinterpret_cast<uint64_t>(blob_.get()) + target;
    std::memcpy(blob_.get() + at, &abs, 8);
  }
  for (GraphNode& n : nodes) n.def = blob_.get() + reinterpret_cast<uintptr_t>(n.def);
}

// 0x2bc5d40's entry (+0x08 owner, +0x10 signal, +0x18 handler table, +0x20 plug id) and 0x2bc24e0's signal (+0x04
// flags: bit 3 a private signal of an unconnected input, 0x2bc2590; +0x08 primary entry; +0x20 / +0x28 the entries of
// its connected inputs; +0x48 the value object).
struct Instance::Entry {
  int32_t node;
  int32_t signal;
  const HandlerInfo* handler;  // null: the registry has none for (node type, plug field)
  uint64_t plug;
  int32_t plugIndex;
};
struct Instance::Signal {
  uint32_t flags = 0;
  int32_t primary = -1;
  std::vector<int32_t> list;
  uint8_t* value = nullptr;
  std::unique_ptr<uint8_t[]> owned;
};

Instance::Instance(const Graph& g, World& world, const Registry& registry) : g_(g), world_(world) {
  const size_t nn = g.nodes.size();
  nodes_.resize(nn);
  std::unordered_map<uint64_t, int32_t> sourceOf;  // input plug id -> the signal of its connected output (pass 1)
  std::vector<int32_t>& plugEntry = plugEntry_;
  plugEntry.assign(g.plugs.size(), -1);
  auto addEntry = [&](int32_t node, int32_t signal, int32_t plug) {
    const GraphPlug& p = g.plugs[plug];
    entries_.push_back(Entry{node, signal, registry.handler(g.nodes[node].cls, p.field), p.id, plug});
    plugEntry[plug] = int32_t(entries_.size() - 1);
    return int32_t(entries_.size() - 1);
  };
  for (size_t i = 0; i < nn; ++i) {
    const GraphNode& n = g.nodes[i];
    const NodeClass* c = registry.nodeClass(n.cls);
    if (c && c->size) {
      nodes_[i].reset(new (std::align_val_t(16)) uint8_t[c->size]());
      std::memcpy(nodes_[i].get() + 0x18, &n.def, 8);
      const Instance* self = this;
      std::memcpy(nodes_[i].get() + 0x08, &self, 8);
      const int32_t index = int32_t(i);
      std::memcpy(nodes_[i].get() + 0x10, &index, 4);
    }
  }
  // Pass 1 (0x2bc4900): a signal per output plug field, its primary entry the (type, field) handler; every connection
  // from it names this signal as its target's source.
  for (size_t i = 0; i < nn; ++i) {
    const GraphNode& n = g.nodes[i];
    for (uint32_t k = 0; k < n.plugCount; ++k) {
      const int32_t pi = int32_t(n.firstPlug + k);
      const GraphPlug& p = g.plugs[pi];
      if (!p.output) continue;
      signals_.emplace_back();
      const int32_t s = int32_t(signals_.size() - 1);
      // The value object: the plug type's value (its size - 0x18), at least the 0x80 bytes handlers may write.
      signals_[s].owned.reset(new uint8_t[std::max<size_t>(p.valueSize, 0x80)]());
      InitOutputValue(signals_[s].owned.get(), n.def + p.defOff, p.valueSize);
      signals_[s].value = signals_[s].owned.get();
      signals_[s].primary = addEntry(int32_t(i), s, pi);
      if (p.id)
        for (const auto& [src, dst] : g.conns)
          if (src == p.id) sourceOf[dst] = s;
    }
  }
  // Pass 2 (0x2bc4530) per node: each input plug field's (type, field) handler appended to its source's signal, or to
  // a private signal holding the plug's own value object (0x2bc2590); then the runtime node's bind (0x2bc5bf0, vf1).
  for (size_t i = 0; i < nn; ++i) {
    const GraphNode& n = g.nodes[i];
    for (uint32_t k = 0; k < n.plugCount; ++k) {
      const int32_t pi = int32_t(n.firstPlug + k);
      const GraphPlug& p = g.plugs[pi];
      if (p.output) continue;
      int32_t s;
      auto it = p.id ? sourceOf.find(p.id) : sourceOf.end();
      if (it != sourceOf.end()) {
        s = it->second;
      } else {
        signals_.emplace_back();
        s = int32_t(signals_.size() - 1);
        signals_[s].flags = 0xa;
        if (p.element) {
          // Element e of an array member ({u64 elements, u32 count, u32 capacity}; each element the plug object):
          // e counts the node's element plugs of the same member before this one.
          uint32_t e = 0;
          for (uint32_t j = 0; j < k; ++j) {
            const GraphPlug& q = g.plugs[n.firstPlug + j];
            if (q.element && q.defOff == p.defOff) ++e;
          }
          uint8_t* elems = Get<uint8_t*>(n.def, p.defOff);
          if (e >= Get<uint32_t>(n.def, p.defOff + 8)) throw std::logic_error("wam graph: element plug past its array");
          signals_[s].value = elems + size_t(e) * (p.valueSize + 0x18u) + 0x18;
        } else {
          signals_[s].value = n.def + p.defOff + 0x18;
        }
      }
      signals_[s].list.push_back(addEntry(int32_t(i), s, pi));
    }
    if (const NodeClass* c = registry.nodeClass(n.cls); c && c->bind) c->bind(*this, nodes_[i].get(), int32_t(i), plugEntry);
  }
  queue_.reserve(kQueueCapacity);
}

Instance::~Instance() = default;

void Instance::Fire(uint32_t handle) {
  if (!handle) return;
  // 0x2bc5dd0: a full ring drops its oldest entry.
  if (queue_.size() - head_ == kQueueCapacity) ++head_;
  queue_.push_back(entries_[handle - 1].signal);
}

const uint8_t* Instance::Pull(uint32_t handle) {
  if (!handle) throw std::logic_error("wam graph: pull of an unbound input");
  const Signal& s = signals_[entries_[handle - 1].signal];
  if (s.primary >= 0) Call(s.primary);  // 0x2bc23d0: the signal's primary entry (its producer), if any
  return s.value;
}

uint64_t Instance::PlugOf(uint32_t handle) const { return handle ? entries_[handle - 1].plug : 0; }

uint8_t* Instance::ValueOf(uint32_t handle) {
  if (!handle) throw std::logic_error("wam graph: the value of an unbound plug");
  return signals_[entries_[handle - 1].signal].value;
}

uint32_t Instance::HandleOfPlug(uint32_t plug) const { return uint32_t(plugEntry_[plug] + 1); }

uint32_t Instance::HandleOfPlugId(uint64_t id) const {
  if (!id) return 0;
  for (size_t i = 0; i < g_.plugs.size(); ++i)
    if (g_.plugs[i].id == id) return HandleOfPlug(uint32_t(i));
  throw std::logic_error("wam graph: no plug with that id");
}

bool Instance::Connected(uint32_t handle, bool asSource) const {
  const uint64_t id = PlugOf(handle);
  if (!id) return false;
  for (const auto& [src, dst] : g_.conns)
    if ((asSource ? src : dst) == id) return true;
  return false;
}

void Instance::Call(int32_t e) {
  const Entry& en = entries_[e];
  if (trace) trace->push_back({en.node, en.handler ? en.handler->rva : 0});
  if (!en.handler) return;
  if (en.handler->f0)
    en.handler->f0(*this, g_.nodes[en.node], en.plug);
  else
    en.handler->f1(*this, nodes_[en.node].get());
}

void Instance::RunQueue() {
  // 0x2bc4c30 with the graph's +0x178 0: FIFO; 0x2bc23e0: the primary entry, then the connected inputs' entries.
  while (head_ < queue_.size()) {
    const int32_t s = queue_[head_++];
    const Signal& sig = signals_[s];
    if (sig.primary >= 0) Call(sig.primary);
    for (int32_t e : sig.list) Call(e);
  }
  queue_.clear();
  head_ = 0;
}

void Instance::RunSignal(uint32_t handle) {
  Fire(handle);
  RunQueue();
}

void Instance::Run(Context& ctx, Candidates& out) {
  // 0xfccf40: the data object's +0xa8 / +0xb0, the start signals (+0xd8: the StartSelection output, 0xfcc260); 0xfccc50:
  // run the queue (and the data object's vf 0x18, which reads nothing here), then pop the named inserts (+0x248,
  // last in first out): the context's insert graphs (+0x11c, count +0x13c) get the insert's name; none add a
  // candidate here, so each insert continues (0xfd90d0 fires its Continue).
  ctx_ = &ctx;
  out_ = &out;
  if (ctx.at<int32_t>(0x13c) != 0) throw std::logic_error("wam graph: insert graphs are not ported");
  Fire(start_);
  for (;;) {
    RunQueue();
    if (out.insertCount == 0) break;
    while (out.insertCount != 0) {
      uint8_t* insert = out.inserts[--out.insertCount];
      InsertName(*this, insert);  // 0xfd6b00: pulls the name (the trace sees the pull)
      Fire(Get<uint32_t>(insert, 0x2c));
    }
  }
  ctx_ = nullptr;
  out_ = nullptr;
}

}  // namespace msm2::wam
