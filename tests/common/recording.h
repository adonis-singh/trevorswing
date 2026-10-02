// Reader for hook recordings, format TSREC001 (harness/RECORDING_FORMAT.md).
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace ts {

struct DumpDef {
  uint16_t id;
  uint8_t phase;  // 0 pre, 1 post
  uint8_t kind;   // 0 memory, 1 register context
  uint32_t size;
  std::string label, expr;
};

struct HookDef {
  uint32_t id;
  uint64_t rva;
  bool frame;
  std::string name;
  std::vector<DumpDef> dumps;
};

struct Frame {
  uint64_t index, qpc;
  std::vector<uint8_t> dt;
  double dt_f64() const;  // the f64 simulation dt recorded by boot.spec
};

struct Dump {
  uint16_t id;
  bool ok;
  uint8_t kind;
  uint64_t addr;
  std::span<const uint8_t> data;  // points into Recording::map
};

// Register context layout of a kind-1 dump (400 bytes).
struct Regs {
  uint8_t xmm[16][16];
  uint64_t rax, rcx, rdx, rbx, rsp, rbp, rsi, rdi, r8, r9, r10, r11, r12, r13, r14, r15;
  uint64_t rflags, pad;
  float xmm_f(int i) const { float f; std::memcpy(&f, xmm[i], 4); return f; }
  uint32_t xmm_u(int i) const { uint32_t u; std::memcpy(&u, xmm[i], 4); return u; }
};
static_assert(sizeof(Regs) == 400);

struct Pad {
  uint64_t frame;
  uint32_t source;
  uint16_t buttons;
  uint8_t lt, rt;
  int16_t lx, ly, rx, ry;
  uint32_t polls_prev_frame;
};

struct CallRecord {
  uint32_t hook;
  uint8_t phase;
  uint32_t tid;
  uint64_t seq, frame, qpc;
  std::span<const Dump> dumps;  // points into Recording::dumps
};

// One call of a hooked function with its pre and post records joined by sequence number.
struct Call {
  const HookDef* hook;
  uint64_t seq, frame;
  const CallRecord* pre;
  const CallRecord* post;

  // Dump bytes by the label written in the spec. Aborts if the label or the phase record is missing,
  // or if the dump was not readable in the game.
  std::span<const uint8_t> pre_dump(const std::string& label) const;
  std::span<const uint8_t> post_dump(const std::string& label) const;
  const Regs& pre_regs() const;
  const Regs& post_regs() const;
};

struct Recording {
  std::string path;
  uint64_t image_base = 0, qpc_freq = 0, qpc_start = 0;
  std::map<uint32_t, HookDef> hooks;
  std::vector<Frame> frames;
  std::vector<CallRecord> records;
  std::vector<Dump> dumps;  // every kept record's dumps, in record order
  std::vector<Pad> pads;
  std::shared_ptr<const void> map;  // read-only mapping of rec.bin, page cache rather than process memory

  // Loads <dir>/rec.bin. Aborts with a message on malformed input. keep: hook names whose call records are
  // kept (empty keeps all); the others are skipped while reading, which bounds memory on large sessions.
  static Recording load(const std::string& dir, const std::set<std::string>& keep = {});
  Recording() = default;
  Recording(Recording&&) = default;
  Recording& operator=(Recording&&) = default;
  Recording(const Recording&) = delete;  // records point into dumps

  const HookDef* hook_by_name(const std::string& name) const;  // nullptr if absent
  // All complete calls of a hook (every phase that has dumps in the spec is present), in call order.
  std::vector<Call> calls(const std::string& hook_name) const;
  const Frame& frame(uint64_t index) const;
};

// Reads a value of type T at byte offset `off` of a dump.
template <class T>
T at(std::span<const uint8_t> d, size_t off) {
  if (off + sizeof(T) > d.size()) __builtin_trap();
  T v;
  std::memcpy(&v, d.data() + off, sizeof(T));
  return v;
}

// Session directories listed in the test set file (one name per line, '#' comments), resolved against
// the recordings directory.
std::vector<std::string> testset(const std::string& recordings_dir, const std::string& testset_file);
// The session's hero ("peter" or "miles", session.json "hero").
std::string session_hero(const std::string& session_dir);

// MSM2's engine threads run with FTZ|DAZ set in MXCSR (docs/re/log: OR 0x8040). Call before any port code.
void set_game_mxcsr();

// Bit-exact comparison helpers: count mismatches and print the first few with context.
struct Checker {
  std::string name;
  uint64_t checked = 0, failed = 0;
  bool eq_f32(float got, float want, const char* what, uint64_t frame);
  bool eq_u32(uint32_t got, uint32_t want, const char* what, uint64_t frame);
  bool eq_bytes(std::span<const uint8_t> got, std::span<const uint8_t> want, const char* what, uint64_t frame);
  int report() const;  // prints a summary line, returns process exit code
};

}  // namespace ts
