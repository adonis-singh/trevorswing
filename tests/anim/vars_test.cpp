// Graph variable table: SetVar 0x28cebc0 and VarWrite 0x28d4340 (port/anim/vars.cpp) against recordings.
// For every HeroStateSwing update the hero graph's table is loaded from the pre dumps, the recorded writes made
// during the update are replayed in order (SetVariable on the hero graph through SetVar, other writes to the
// hero table through VarWrite with the recorded arguments), and the table, its changed flag and the graph's dirty
// word must equal the post dumps. Entry flag bits 0 and 2 and bytes 6-7 are also written by the graph evaluator
// (bit 2 and byte 6 change on entries VarWrite never touched; frame 2989 of anim2-swing_jump_chain has an entry
// inserted in the window with bit 0 set), so of the entry flags only bit 1 (written) is compared. Each
// recorded sub-graph SetVariable (fan-out, vf 0x70) must repeat the hero SetVariable before it; how many there are
// depends on which sub-graph handles resolve (0x29bd7b0, host side), at most one per SetVar fan-out call.
// Needs sessions recorded without `callers` on anim_setvar / anim_varwrite.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "msm2/anim.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::anim;

namespace {

constexpr uint64_t kSetVarWriteRet = 0x28cec1b;  // VarWrite's return address inside SetVariable
constexpr uint64_t kFanOutRet = 0x29c1e1b;       // SetVariable's return address in the sub-graph vf 0x70

const ts::Dump* dump(const ts::Recording& rec, const ts::CallRecord* r, const char* label) {
  const ts::HookDef& h = rec.hooks.at(r->hook);
  for (auto& def : h.dumps)
    if (def.label == label && def.phase == r->phase)
      for (auto& d : r->dumps)
        if (d.id == def.id) return d.ok ? &d : nullptr;
  return nullptr;
}

const ts::Regs& regs(const ts::Recording& rec, const ts::CallRecord* r) {
  return *reinterpret_cast<const ts::Regs*>(dump(rec, r, "regs")->data.data());
}

uint64_t ret(const ts::Recording& rec, const ts::CallRecord* r) {
  return ts::at<uint64_t>(std::span<const uint8_t>(dump(rec, r, "ret")->data), 0) - rec.image_base;
}

struct Fan final : SubGraphs {
  uint32_t hash = 0, bits = 0, n = 0;  // fan-out calls of the last SetVar
  void SetVar(int, uint32_t h, float v) override {
    hash = h;
    std::memcpy(&bits, &v, 4);
    n++;
  }
};

bool caller_filtered(const std::string& dir) {
  std::FILE* f = std::fopen((dir + "/spec.spec").c_str(), "r");
  if (!f) return false;
  char line[512];
  std::string hook;
  bool filtered = false;
  while (std::fgets(line, sizeof line, f)) {
    std::string s = line;
    if (s.rfind("hook ", 0) == 0) hook = s.substr(5, s.find(' ', 5) - 5);
    else if (s.find("callers") != std::string::npos && (hook == "anim_setvar" || hook == "anim_varwrite"))
      filtered = true;
  }
  std::fclose(f);
  return filtered;
}

}  // namespace

int main(int, char** argv) {
  ts::set_game_mxcsr();
  std::vector<std::string> dirs = ts::testset(argv[1], argv[2]);
  std::filesystem::path dev = std::filesystem::path(argv[1]) / "dev";
  if (std::filesystem::exists(dev))
    for (auto& e : std::filesystem::directory_iterator(dev))
      if (e.path().filename().string().rfind("anim", 0) == 0) dirs.push_back(e.path().string());

  ts::Checker ck{"anim_vars"};
  for (auto& dir : dirs) {
    if (!std::filesystem::exists(dir + "/rec.bin")) continue;
    if (caller_filtered(dir)) continue;
    ts::Recording rec = ts::Recording::load(dir);
    const ts::HookDef* up = rec.hook_by_name("anim_swing_update");
    const ts::HookDef* sv = rec.hook_by_name("anim_setvar");
    const ts::HookDef* vw = rec.hook_by_name("anim_varwrite");
    if (!up || !sv || !vw) continue;
    bool hasTable = false;
    for (auto& d : up->dumps) hasTable |= d.label == "vtab";
    if (!hasTable) continue;
    std::printf("%s\n", dir.c_str());

    for (auto& c : rec.calls("anim_swing_update")) {
      const ts::Dump* vhdr = dump(rec, c.pre, "vhdr");
      const ts::Dump* vtab = dump(rec, c.pre, "vtab");
      const ts::Dump* hcfl = dump(rec, c.pre, "hcfl");
      const ts::Dump* gsub = dump(rec, c.pre, "gsub");
      const ts::Dump* gdirty = dump(rec, c.pre, "gdirty");
      if (!vhdr || !vtab || !hcfl || !gsub || !gdirty) continue;
      std::span<const uint8_t> hdr(vhdr->data);
      uint64_t table = vhdr->addr, graph = table - 0x70;
      std::vector<VarEntry> entries(256);
      uint16_t count = ts::at<uint16_t>(hdr, 0x28), cap = ts::at<uint16_t>(hdr, 0x2a);
      if (cap > 256) __builtin_trap();
      std::memcpy(entries.data(), vtab->data.data(), 256 * sizeof(VarEntry));
      GraphVars g;
      g.ctrlFlags = ts::at<uint32_t>(std::span<const uint8_t>(hcfl->data), 0);
      g.table = {ts::at<uint32_t>(hdr, 4), entries.data(), count, cap};
      g.dirty = ts::at<int32_t>(std::span<const uint8_t>(gdirty->data), 0);
      g.subMask = ts::at<uint32_t>(std::span<const uint8_t>(gsub->data), 0);

      Fan fan;
      uint32_t recFan = 0;
      auto endFan = [&] {
        if (recFan > fan.n) ck.eq_u32(recFan, fan.n, "fan-out calls above SetVar's", c.frame);
        fan.n = 0;
        recFan = 0;
      };
      size_t lo = (size_t)(c.pre - rec.records.data()), hi = (size_t)(c.post - rec.records.data());
      for (size_t i = lo + 1; i < hi; i++) {
        const ts::CallRecord& r = rec.records[i];
        if (r.tid != c.pre->tid || r.phase != 0) continue;
        if (r.hook == sv->id) {
          const ts::Regs& R = regs(rec, &r);
          if (R.rcx == graph) {
            endFan();
            SetVar(g, fan, (uint32_t)R.rdx, R.xmm_f(2));
          } else if (ret(rec, &r) == kFanOutRet) {
            ck.eq_u32((uint32_t)R.rdx, fan.hash, "fan-out hash", c.frame);
            ck.eq_u32(R.xmm_u(2), fan.bits, "fan-out value", c.frame);
            recFan++;
          }
        } else if (r.hook == vw->id) {
          const ts::Regs& R = regs(rec, &r);
          if (R.rcx != table || ret(rec, &r) == kSetVarWriteRet) continue;
          uint32_t val[2];
          std::memcpy(val, dump(rec, &r, "val")->data.data(), 8);
          VarWrite(g.table, val, (uint32_t)R.r8, (uint8_t)R.r9);
        }
      }
      endFan();

      std::span<const uint8_t> phdr(dump(rec, c.post, "vhdr")->data);
      std::span<const uint8_t> ptab(dump(rec, c.post, "vtab")->data);
      ck.eq_u32(g.table.count, ts::at<uint16_t>(phdr, 0x28), "count", c.frame);
      ck.eq_u32(g.table.flags & 4, ts::at<uint32_t>(phdr, 4) & 4, "changed flag", c.frame);
      ck.eq_u32((uint32_t)g.dirty, ts::at<uint32_t>(std::span<const uint8_t>(dump(rec, c.post, "gdirty")->data), 0),
                "dirty", c.frame);
      for (uint32_t k = 0; k < g.table.count; k++) {
        VarEntry w;
        std::memcpy(&w, ptab.data() + k * 16, 16);
        const VarEntry& e = entries[k];
        ck.eq_u32(e.hash, w.hash, "entry hash", c.frame);
        ck.eq_u32(e.type, w.type, "entry type", c.frame);
        ck.eq_u32(e.flags & 2, w.flags & 2, "entry written flag", c.frame);
        ck.eq_u32(e.v[0], w.v[0], "entry v0", c.frame);
        ck.eq_u32(e.v[1], w.v[1], "entry v1", c.frame);
      }
    }
  }
  return ck.report();
}
