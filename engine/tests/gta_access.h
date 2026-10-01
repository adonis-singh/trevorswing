// First accesses of an offline call of GTA's code, the input of engine/tools/ped_image.py (the GTA-layout object
// graph a translation reads). Around the call the tracked ranges (heap runs, the image's .data) are PROT_NONE; each
// fault records the address's first access in the call (read or write, from the page-fault error code), the
// instruction and the 4 bytes there before it, then opens the page for one single step; the SIGTRAP handler closes it
// again (access_stepped).
// Log per call: "call <n> hook <name> frame <f> base <live image> <root> <addr>..." (the non-null roots, in the live
// process's addresses), "D <label> <addr> <size>" per pre dump, "P <page> <hex>" for each page the first time any call touches
// it (its bytes before the call), then "R|W <addr> <rip> <value>" per first access.
#pragma once
#include <sys/mman.h>
#include <ucontext.h>

#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "gta_dump.h"

namespace gd {

struct Access {
  bool write;
  uint64_t rip;
  uint32_t value;
};
struct AccessRoot {
  std::string name;
  uint64_t addr, size;  // mapped address; the pages of [addr, addr + size) always go into the log
};
inline bool g_access_on = false;
inline std::map<uint64_t, uint64_t> g_access_ranges;  // lo -> hi, page-aligned mapped addresses
inline std::map<uint64_t, Access> g_first_access;
inline std::map<uint64_t, std::vector<uint8_t>> g_page_before;
inline std::vector<uint64_t> g_reprotect;

inline bool access_tracked(uint64_t a) {
  auto it = g_access_ranges.upper_bound(a);
  return it != g_access_ranges.begin() && a < std::prev(it)->second;
}

// From the SIGSEGV handler: true when the fault is on a tracked page (logged, page opened, TF set).
inline bool access_fault(uint64_t a, ucontext_t* uc) {
  if (!g_access_on || !access_tracked(a)) return false;
  uint64_t page = a & ~0xfffull;
  mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
  if (!g_page_before.count(page)) g_page_before[page].assign((uint8_t*)page, (uint8_t*)page + 0x1000);
  uint32_t v = 0;
  std::memcpy(&v, (void*)a, (a & 0xfff) <= 0xffc ? 4 : 1);
  g_first_access.emplace(a, Access{(uc->uc_mcontext.gregs[REG_ERR] & 2) != 0, (uint64_t)uc->uc_mcontext.gregs[REG_RIP], v});
  g_reprotect.push_back(page);
  uc->uc_mcontext.gregs[REG_EFL] |= 0x100;
  return true;
}

// From the SIGTRAP handler: closes the pages access_fault opened; true when there were any (the caller then clears TF
// unless it single-steps anyway).
inline bool access_stepped() {
  if (g_reprotect.empty()) return false;
  for (uint64_t p : g_reprotect) mprotect((void*)p, 0x1000, PROT_NONE);
  g_reprotect.clear();
  return true;
}

// A heap page mapped during the call (a page no dump or snapshot page covers): tracked from now on.
inline void access_track(uint64_t page) {
  if (!g_access_on) return;
  g_access_ranges[page] = page + 0x1000;
  mprotect((void*)page, 0x1000, PROT_NONE);
}

inline void access_begin(const std::vector<std::pair<uint64_t, uint64_t>>& ranges) {
  g_access_ranges.clear();
  for (auto [lo, hi] : ranges) g_access_ranges[lo & ~0xfffull] = (hi + 0xfff) & ~0xfffull;
  g_first_access.clear();
  g_page_before.clear();
  for (auto [lo, hi] : g_access_ranges) mprotect((void*)lo, hi - lo, PROT_NONE);
  g_access_on = true;
}

// After the call: the tracked pages readable again (before the roots are read).
inline void access_stop() {
  g_access_on = false;
  g_reprotect.clear();
  for (auto [lo, hi] : g_access_ranges) mprotect((void*)lo, hi - lo, PROT_READ | PROT_WRITE);
}

inline void access_write(FILE* f, size_t n, const ts::Call& c, const std::vector<const ts::Dump*>& dumps,
                         const std::vector<AccessRoot>& roots) {
  bool (*img)(uint64_t) = [](uint64_t a) { return a >= g_exe.base && a < g_exe.base + g_exe.size; };
  auto live = [&](uint64_t a) { return img(a) ? a - g_exe.base + g_live : a; };
  std::fprintf(f, "call %zu hook %s frame %llu base %lx", n, c.hook->name.c_str(), (unsigned long long)c.frame,
               (unsigned long)g_live);
  for (auto& r : roots)
    if (r.addr) std::fprintf(f, " %s %lx", r.name.c_str(), (unsigned long)live(r.addr));
  std::fprintf(f, "\n");
  for (auto* d : dumps) std::fprintf(f, "D %s %lx %zx\n", label_of(c, d->id).c_str(), (unsigned long)d->addr, d->data.size());
  static std::set<uint64_t> pages_out;
  std::set<uint64_t> pages;
  for (auto& [addr, acc] : g_first_access) pages.insert(addr & ~0xfffull);
  for (auto& r : roots)
    if (r.addr)
      for (uint64_t p = r.addr & ~0xfffull; p < r.addr + r.size; p += 0x1000) pages.insert(p);
  for (uint64_t pg : pages) {
    if (!access_tracked(pg) || !pages_out.insert(pg).second) continue;
    std::fprintf(f, "P %lx ", (unsigned long)live(pg));
    auto before = g_page_before.find(pg);
    const uint8_t* bytes = before != g_page_before.end() ? before->second.data() : (const uint8_t*)pg;
    for (int k = 0; k < 0x1000; k++) std::fprintf(f, "%02x", bytes[k]);
    std::fprintf(f, "\n");
  }
  for (auto& [addr, acc] : g_first_access)
    std::fprintf(f, "%c %lx %lx %08x\n", acc.write ? 'W' : 'R', (unsigned long)live(addr),
                 (unsigned long)(img(acc.rip) ? acc.rip - g_exe.base : acc.rip), acc.value);
}

}  // namespace gd
