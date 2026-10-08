#pragma once
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

// ---- main.cpp
void log(const char* fmt, ...);
[[noreturn]] void fatal(const char* fmt, ...);
std::string env(const char* name);  // fatal if unset
extern uintptr_t g_image_base;
extern std::string g_repo;  // Windows path of the repo, e.g. Z:\home\...\trevorswing
extern std::string g_hook_dir;  // TS_HOOK_DIR: this instance's hook.log and scan_dt.bin (harness/run-msm2.sh)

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
    uint8_t kind;   // 0 memory range, 1 full register context, 2 listed registers
    uint32_t size;
    std::string label, expr_text;
    std::vector<Term>* expr;
    std::vector<Term>* size_expr;  // dynamic count/byte extent, checked against size (the recorded maximum)
    std::vector<Term>* capacity_expr;
    uint32_t stride;
    bool entry_addr;  // post entry:<expr>: resolve the address before the callee changes pointed memory
    std::vector<std::pair<uint16_t, uint8_t>> regs;  // kind 2: (offset in Ctx, bytes) per listed register
};

struct Hook {
    uint32_t id;
    std::string name;
    uint64_t rva;
    bool frame;  // this hook's entry marks the start of a new game frame
    void* target;
    void* trampoline;
    std::vector<Dump> dumps;
    int dt_dump;  // index into dumps of the frame delta time dump, -1 if none
    volatile LONG64 calls;
    uint32_t max_per_frame;  // spec 'max_calls_per_frame': record at most this many calls per frame, 0 = all
    volatile LONG64 window;  // (frame << 16) | calls recorded in that frame
    std::vector<std::pair<uint64_t, uint64_t>> callers;  // spec 'callers': return address RVA ranges [lo, hi), empty = all
    std::string within_name;  // spec 'within': record only inside a selected parent call on this thread
    Hook* within;
    std::vector<Term>* watch_expr;  // spec 'watch': address evaluated at the first call, nullptr = none
    std::vector<std::pair<struct Owner*, std::vector<Term>*>> keep;
    struct Owner* owner;
    std::vector<Term>* owner_expr;
    Hook* next;  // next hook installed at the same address (all share the first one's detour)
    struct Readback* readback;  // spec 'readback', nullptr = none
};

void hooks_reset_owners();
bool dump_size(const Dump& d, const Ctx& cur, const Ctx& entry, uint32_t* out);
int load_spec(const std::string& path);  // installs hooks; returns number of new hooks
std::vector<Hook*> hooks_snapshot();
bool eval_expr(const std::vector<Term>& e, const Ctx& cur, const Ctx& entry, uint64_t* out);
bool readable(uint64_t addr, uint64_t size);
bool read_memory(uint64_t addr, void* out, uint64_t size);

// ---- recorder.cpp
void rec_start(const std::string& session);  // directory data\recordings\<session>
uint64_t rec_stop();                          // returns frames recorded
bool rec_active();
void rec_hookdef(const Hook& h);
void rec_frame(uint64_t frame, const uint8_t* dt, uint32_t dt_len);
struct SavedAddress {
    uint16_t id;
    bool ok;
    uint64_t addr;
};
void rec_call(const Hook& h, uint8_t phase, uint64_t seq, const Ctx& cur, const Ctx& entry,
              const std::vector<SavedAddress>* saved = nullptr);
struct PadState;
void rec_pad(uint64_t frame, uint32_t source, const PadState& p, uint32_t polls);

// ---- frame counter (hooks.cpp)
extern volatile LONG64 g_frame;
extern bool g_frame_from_xinput;  // spec 'frame_source xinput': each XInputGetState(0) poll is a frame
void on_frame_tick(const uint8_t* dt, uint32_t dt_len);
void xinput_frame_tick();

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
void pad_on_frame(uint64_t frame, const uint8_t* dt, uint32_t dt_len);
void pad_set_live(const PadState& p);
void pad_set_enabled(bool on);
int pad_load_script(const std::string& path);  // returns number of lines
bool pad_script_running(uint64_t* start_frame);
std::string pad_status();
std::string pad_probe();  // real XInputGetState for indices 0-3

// ---- scan.cpp
void scan_on_frame();
void scan_dt(int frames, int stall_ms);  // blocks until done
void stall_set(uint64_t period, const std::vector<int>& ms);  // period 0 = off
void stall_on_frame(uint64_t frame);

// ---- watch.cpp
void watch_set(const Hook* h, uint32_t len);          // at spec load; one watch per game
void watch_on_call(const Hook* h, const Ctx& c);      // arms the watch at the watch hook's first call
std::string watch_report();

// ---- readback.cpp
struct Readback* readback_make(std::vector<Term>* resource, std::vector<Term>* subresource, const std::string& count,
                               uint32_t delay, uint32_t limit);
void readback_on_call(const Hook* h, uint64_t seq, const Ctx& c);  // at a call that passed the hook's callers
void readback_on_frame(uint64_t frame);                             // at each frame tick

// ---- ctl.cpp
void ctl_start(int port);
