// Call trees of a recording: for every recorded call, the hooked calls made directly inside it on the same
// thread (records are written in call order per thread; a post record closes the innermost open call).
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <optional>
#include <string>
#include <vector>

#include "recording.h"

namespace st {

struct Node {
  const ts::HookDef* hook = nullptr;
  const ts::CallRecord* pre = nullptr;
  const ts::CallRecord* post = nullptr;
  std::vector<const Node*> kids;
  uint64_t frame = 0;

  const std::string& name() const { return hook->name; }
  // Dump bytes by label; empty optional when the dump was not readable (e.g. a null pointer argument).
  std::optional<std::span<const uint8_t>> dump(int phase, const std::string& label) const {
    const ts::CallRecord* cr = phase ? post : pre;
    if (!cr) die("no phase record", label);
    for (auto& def : hook->dumps) {
      if (def.phase != phase || def.label != label) continue;
      for (auto& d : cr->dumps)
        if (d.id == def.id) {
          if (!d.ok) return std::nullopt;
          return std::span<const uint8_t>(d.data);
        }
    }
    die("missing dump", label);
  }
  std::span<const uint8_t> pre_dump(const std::string& l) const {
    auto d = dump(0, l);
    if (!d) die("unreadable pre dump", l);
    return *d;
  }
  std::span<const uint8_t> post_dump(const std::string& l) const {
    auto d = dump(1, l);
    if (!d) die("unreadable post dump", l);
    return *d;
  }
  uint64_t dump_addr(int phase, const std::string& label) const {
    const ts::CallRecord* cr = phase ? post : pre;
    for (auto& def : hook->dumps)
      if (def.phase == phase && def.label == label)
        for (auto& d : cr->dumps)
          if (d.id == def.id) return d.addr;
    die("missing dump", label);
  }
  const ts::Regs& pre_regs() const { return regs(pre, 0); }
  const ts::Regs& post_regs() const { return regs(post, 1); }

 private:
  const ts::Regs& regs(const ts::CallRecord* cr, int phase) const {
    if (!cr) die("no phase record", "regs");
    for (auto& def : hook->dumps)
      if (def.phase == phase && def.kind == 1)
        for (auto& d : cr->dumps)
          if (d.id == def.id) return *reinterpret_cast<const ts::Regs*>(d.data.data());
    die("no regs", "regs");
  }
  [[noreturn]] void die(const char* why, const std::string& label) const {
    std::fprintf(stderr, "%s: %s %s at frame %llu\n", hook->name.c_str(), why, label.c_str(), (unsigned long long)frame);
    std::abort();
  }
};

struct Tree {
  std::vector<Node> nodes;  // stable after build
  std::map<std::string, std::vector<const Node*>> by_hook;

  // keep: hook names that become nodes; empty keeps every hook. Other workstreams' hooks on functions a
  // port computes inline would otherwise show up among the recorded callees.
  explicit Tree(const ts::Recording& rec, const std::set<std::string>& keep = {}) {
    std::map<uint32_t, bool> has_post;
    std::set<uint32_t> skip;
    for (auto& [id, h] : rec.hooks)
      if (!keep.empty() && !keep.count(h.name)) skip.insert(id);
    for (auto& [id, h] : rec.hooks) {
      bool p = false;
      for (auto& d : h.dumps) p |= d.phase == 1;
      has_post[id] = p;
    }
    size_t n = 0;
    for (auto& r : rec.records) n += r.phase == 0;
    nodes.reserve(n);
    std::map<uint32_t, std::vector<size_t>> open;  // per thread: stack of node indices
    std::vector<std::pair<size_t, size_t>> edges;  // parent, child
    // Hooks with different names at one address record the same call: their pre records are adjacent, and the DLL
    // writes their post records in the same order as the pres (not nested). They become siblings.
    for (auto& r : rec.records) {
      if (skip.count(r.hook)) continue;
      auto& st = open[r.tid];
      const uint64_t rva = rec.hooks.at(r.hook).rva;
      if (r.phase == 0) {
        nodes.push_back(Node{&rec.hooks.at(r.hook), &r, nullptr, {}, r.frame});
        size_t i = nodes.size() - 1;
        size_t base = st.size();
        while (base > 0 && nodes[st[base - 1]].hook->rva == rva && nodes[st[base - 1]].hook->id != r.hook) base--;
        if (base > 0) edges.push_back({st[base - 1], i});
        if (has_post[r.hook]) st.push_back(i);
      } else {
        size_t k = st.size();
        while (k > 0 && nodes[st[k - 1]].hook->rva == rva &&
               !(nodes[st[k - 1]].pre->hook == r.hook && nodes[st[k - 1]].pre->seq == r.seq))
          k--;
        if (k == 0 || nodes[st[k - 1]].pre->hook != r.hook || nodes[st[k - 1]].pre->seq != r.seq) {
          std::fprintf(stderr, "unbalanced post record for hook %u seq %llu\n", r.hook, (unsigned long long)r.seq);
          std::abort();
        }
        nodes[st[k - 1]].post = &r;
        st.erase(st.begin() + long(k - 1));
      }
    }
    for (auto [p, c] : edges) nodes[p].kids.push_back(&nodes[c]);
    for (auto& nd : nodes)
      if (nd.post || !has_post[nd.pre->hook]) by_hook[nd.hook->name].push_back(&nd);
  }
  const std::vector<const Node*>& calls(const std::string& name) const {
    static const std::vector<const Node*> none;
    auto it = by_hook.find(name);
    return it == by_hook.end() ? none : it->second;
  }
};

template <class T>
T load(std::span<const uint8_t> d, size_t off = 0) {
  if (off + sizeof(T) > d.size()) {
    std::fprintf(stderr, "dump too small: need %zu at %zu, have %zu\n", sizeof(T), off, d.size());
    std::abort();
  }
  T v;
  std::memcpy(&v, d.data() + off, sizeof(T));
  return v;
}

// One ts::Checker per session plus a total, printed as "<test> <session>: N checks, M mismatches".
struct SessionChecks {
  std::string test;
  uint64_t total_checked = 0, total_failed = 0;
  int sessions = 0;
  void add(const ts::Checker& c, const std::string& session) {
    std::printf("%s %s: %llu checks, %llu mismatches\n", test.c_str(), session.c_str(), (unsigned long long)c.checked,
                (unsigned long long)c.failed);
    total_checked += c.checked;
    total_failed += c.failed;
    sessions++;
  }
  int report() const {
    bool ok = total_failed == 0 && total_checked > 0;
    std::printf("%s: %d sessions, %llu checks, %llu mismatches -> %s\n", test.c_str(), sessions,
                (unsigned long long)total_checked, (unsigned long long)total_failed, ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
  }
};

inline std::string session_name(const std::string& dir) {
  auto p = dir.find("/recordings/");
  return p == std::string::npos ? dir : dir.substr(p + 12);
}

}  // namespace st
