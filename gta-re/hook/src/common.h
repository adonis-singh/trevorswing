#pragma once
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

// ---- main.cpp
void log(const char* fmt, ...);
[[noreturn]] void fatal(const char* fmt, ...);
extern uintptr_t g_image_base;
extern uint64_t g_image_size;
extern std::string g_repo;  // Windows path of the repo, e.g. Z:\home\...\trevorswing
extern std::string g_dir;   // Windows path of this instance's directory: hook.log and ctl\ (gta/harness/gtalock.py RE)

// ---- hooks.cpp
struct Ctx {
    uint8_t xmm[16][16];
    uint64_t gpr[16];  // rax rcx rdx rbx rsp rbp rsi rdi r8..r15
    uint64_t rflags;
    uint64_t pad;
};
static_assert(sizeof(Ctx) == 400);

struct Term;  // parsed address expression
struct Dump {
    uint16_t id;
    uint8_t phase;  // 0 pre, 1 post
    uint8_t kind;   // 0 memory range, 1 full register context, 2 pointer graph (pre only, written as kind 0 pages)
    uint32_t size;
    uint32_t depth, max_pages;  // kind 2
    std::string label, expr_text;
    std::vector<Term>* expr;
};

struct Hook {
    uint32_t id;
    std::string name;
    uint64_t rva;  // 0 for the 'frame' pseudo-hook that carries 'watch' dumps
    bool frame;    // this hook's entry marks the start of a new game frame
    void* target;
    void* trampoline;
    std::vector<Dump> dumps;
    int dt_dump;  // index into dumps of the frame delta time dump, -1 if none
    volatile LONG64 calls;
    uint32_t max_per_frame;  // spec 'max_calls_per_frame': record at most this many calls per frame, 0 = all
    uint32_t sample;         // spec 'sample <n>': record only every n-th counted call, 0 = all
    uint32_t graph_sample;   // spec 'graph_sample <n>': graph dumps only in calls whose seq is a multiple of n
    volatile LONG64 window;  // (frame << 16) | calls recorded in that frame
    std::vector<std::pair<uint64_t, uint64_t>> callers;  // spec 'callers': return address RVA ranges [lo, hi), empty = all
    // spec 'when a == b' lines: only calls where, for one of them, both evaluate at entry and are equal
    std::vector<std::pair<std::vector<Term>*, std::vector<Term>*>> when, when_not;
    // spec 'when a in <set>' lines: also calls where a evaluates at entry to a value of the set
    std::vector<std::pair<std::vector<Term>*, struct ValueSet*>> when_in;
    // spec 'keep <set> <expr>' / 'keep_post' / 'drop': each call that passes the filters adds the value at entry /
    // at return to the set, or removes the value at entry from it
    std::vector<std::pair<struct ValueSet*, std::vector<Term>*>> keep, keep_post, drop;
};

// A named set of the last 64 distinct values kept by hooks ('keep'), read by other hooks' 'when a in <set>'.
struct ValueSet {
    std::string name;
    volatile LONG64 v[64];
    volatile LONG next;
};

void hooks_init();  // called once from DLL init, before the control channel starts
int load_spec(const std::string& path);  // installs hooks; returns number of new hooks
std::vector<Hook*> hooks_snapshot();
// The next recorded call (the next call when no recording runs) of any of the comma-separated hooks waits in its
// entry, after its pre dumps, until hook_release; hook_hold returns "ok <seq> <hook>" once that call waits (with
// memory, the held thread first writes dump_memory there and the reply adds its). A call held at its return goes on
// (with the frozen threads) only after the hold is set, so the hold gets the very next call.
std::string hook_hold(const std::string& names, const std::string& memory, const std::string& cond);
// The call held in its entry runs to its return and waits there, after its post dumps, until hook_release.
std::string hook_hold_return();
// While a call is held (in its entry or at its return): suspends the process's other threads (all but the held one
// and the control thread) until hook_thaw or hook_release, so no other thread writes memory or allocates between a
// capture's reads and the call.
std::string hook_freeze();
// Resumes the frozen threads; the call stays held.
std::string hook_thaw();
// Resumes the frozen threads; the held call continues.
void hook_release();
std::vector<Term>* parse_expr(const std::string& text);
bool eval_expr(const std::vector<Term>& e, const Ctx& cur, const Ctx& entry, uint64_t* out);
bool readable(uint64_t addr, uint64_t size);
bool read_memory(uint64_t addr, void* out, uint64_t size);

// ---- recorder.cpp
void rec_start(const std::string& session);  // directory data\recordings\gta\<session>
uint64_t rec_stop();                          // returns frames recorded
bool rec_active();
void rec_hookdef(const Hook& h);
void rec_frame(uint64_t frame, const uint8_t* dt, uint32_t dt_len);
void rec_call(const Hook& h, uint8_t phase, uint64_t seq, const Ctx& cur, const Ctx& entry);
struct PadState;
void rec_pad(uint64_t frame, uint32_t source, const PadState& p, uint32_t polls);

// ---- frame counter (hooks.cpp)
extern volatile LONG64 g_frame;
extern bool g_frame_from_xinput;  // spec 'frame_source xinput': each XInputGetState(0) poll is a frame
void on_frame_tick(const uint8_t* dt, uint32_t dt_len);
void xinput_frame_tick();
bool game_frame_count(uint32_t* out);  // checked u32 from the spec's existing frame_count watch

// ---- pad.cpp
#pragma pack(push, 1)
struct PadState {  // XINPUT_GAMEPAD
    uint16_t buttons;
    uint8_t lt, rt;
    int16_t lx, ly, rx, ry;
};
#pragma pack(pop)
static_assert(sizeof(PadState) == 12);
void pad_install();
void pad_on_frame(uint64_t frame);
void pad_set_live(const PadState& p);
void pad_set_enabled(bool on);
int pad_load_script(const std::string& path);  // returns number of frames
std::string pad_load_script_at_game_frame(const std::string& path, uint32_t start);
bool pad_script_running(uint64_t* end_frame);
std::string pad_script_error();
std::string pad_status();
std::string pad_probe();  // real XInputGetState for indices 0-3
std::string pad_poll_stats();  // XInputGetState calls per pad index and caller return addresses

// ---- tools.cpp (static analysis support from inside the process)
std::string dump_image(const std::string& path);  // writes the mapped image, returns a summary
std::string dump_memory(const std::string& path);  // writes every committed readable region, returns a summary
std::string init_natives(uint64_t rva, const std::string& in, const std::string& out);
std::string crc_range(uint64_t rva, uint64_t size);
std::string peek(const std::string& expr, uint32_t size);
std::string poke(const std::string& expr, const std::string& hex);
// Pages listed in `in` ("w <page>" to read, "h <page>" already read) to `out`, {u64 page, u64 unreadable, 4096
// bytes} each, then `depth` levels of the heap pages they point to; at most max_pages records.
std::string peek_pages(const std::string& in, const std::string& out, int depth, uint32_t max_pages);
// DR0 data breakpoint on all threads for ms; returns the trapping instruction addresses with counts.
std::string watch_writes(const std::string& expr, uint32_t len, uint32_t ms, bool reads);

// ---- ctl.cpp
void ctl_start();
