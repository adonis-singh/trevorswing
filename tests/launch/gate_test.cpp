// Differential test of the chord gate 0x1139300 (port/launch/gate.cpp). Each recorded call is replayed with its
// queries answered from the hooks inside it, in order: the debug binding 0x381260, ActionDown 0x1056910,
// 0xbbc910, the binding value 0x29de7d0, the InputMode 1 query 0x29decf0 and Pressed 0x1056720.
// Compared: return value, which queries run, ActionDown and Pressed actions, Pressed windows.
// InputMode is 1 exactly when 0x29decf0 runs. [[tm+0x658]+0x128]+0x68 is not recorded: a session where
// 0xbbc910 returns 1 fails.
#include <bit>
#include <cstdio>
#include <deque>

#include "msm2/launch_gate.h"
#include "recording.h"

using namespace msm2::launch;

namespace {

const ts::CallRecord* g_base;
size_t pre_ix(const ts::Call& c) { return c.pre - g_base; }
size_t post_ix(const ts::Call& c) { return c.post - g_base; }

std::deque<const ts::Call*> inside(const std::vector<ts::Call>& cs, const ts::Call& outer) {
  std::deque<const ts::Call*> r;
  for (auto& c : cs)
    if (pre_ix(c) > pre_ix(outer) && pre_ix(c) < post_ix(outer)) r.push_back(&c);
  return r;
}

[[noreturn]] void fail(uint64_t frame, const char* what) {
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

struct Replay : GateQ {
  ts::Checker* chk;
  uint64_t frame;
  std::deque<const ts::Call*> dbg, down, bbc, value, query, pressed;

  static const ts::Call* pop(std::deque<const ts::Call*>& q, uint64_t frame, const char* what) {
    if (q.empty()) fail(frame, what);
    const ts::Call* c = q.front();
    q.pop_front();
    return c;
  }
  uint32_t DebugAction() override { return (uint32_t)pop(dbg, frame, "no 0x381260 call")->post_regs().rax; }
  bool Down(uint32_t action) override {
    const ts::Call* c = pop(down, frame, "no ActionDown call");
    chk->eq_u32((uint32_t)c->pre_regs().rdx, action, "ActionDown action", frame);
    return c->post_regs().rax & 0xff;
  }
  bool Bbc910() override { return pop(bbc, frame, "no 0xbbc910 call")->post_regs().rax & 0xff; }
  bool Obj68() override { fail(frame, "0xbbc910 returned 1: input object +0x68 not recorded"); }
  int InputMode() override { return query.empty() ? 0 : 1; }
  float Value(uint32_t) override { return pop(value, frame, "no 0x29de7d0 call")->post_regs().xmm_f(0); }
  bool Pressed(uint32_t action, float window) override {
    const ts::Call* c = pop(pressed, frame, "no Pressed call");
    chk->eq_u32((uint32_t)c->pre_regs().rdx, action, "Pressed action", frame);
    chk->eq_u32(c->pre_regs().xmm_u(2), std::bit_cast<uint32_t>(window), "Pressed window", frame);
    return c->post_regs().rax & 0xff;
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("gate_pressed")) {
      std::printf("%s: no gate hooks in spec, skipped\n", dir.c_str());
      continue;
    }
    g_base = rec.records.data();
    ts::Checker chk{"launch_gate " + dir};
    auto gates = rec.calls("gate"), dbgs = rec.calls("gate_dbg"), downs = rec.calls("gate_down");
    auto bbcs = rec.calls("gate_bbc"), values = rec.calls("gate_value"), queries = rec.calls("gate_query");
    auto presseds = rec.calls("gate_pressed");
    int nTrue = 0, nChord = 0;
    for (auto& c : gates) {
      const uint64_t f = c.frame;
      Replay q;
      q.chk = &chk;
      q.frame = f;
      q.dbg = inside(dbgs, c);
      q.down = inside(downs, c);
      q.bbc = inside(bbcs, c);
      q.value = inside(values, c);
      q.query = inside(queries, c);
      q.pressed = inside(presseds, c);
      const bool chord = c.pre_regs().rdx & 0xff;
      const bool got = Gate(q, chord);
      const bool want = c.post_regs().rax & 0xff;
      chk.eq_u32(got, want, "gate result", f);
      chk.eq_u32((uint32_t)(q.dbg.size() + q.down.size() + q.bbc.size() + q.value.size() + q.pressed.size()), 0,
                 "unconsumed queries", f);
      nTrue += want;
      nChord += chord;
    }
    std::printf("%s: %zu gate calls, %d true, %d with chord set\n", dir.c_str(), gates.size(), nTrue, nChord);
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_gate: no gate calls in the test set\n");
    return 1;
  }
  return rc;
}
