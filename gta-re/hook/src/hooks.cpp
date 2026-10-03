// Config-driven function hooks. Spec format: gta-re/hook/README.md (MSM2 harness format plus 'watch').
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#include "MinHook.h"
#include "common.h"

#include <tlhelp32.h>

struct Term {
    enum Op : uint8_t { Reg, Reg8, Reg32, Img, Crt, Teb, Add, Deref, Deref32, Index } op;
    uint8_t reg;
    bool entry;  // '@reg': register value at function entry (for post dumps)
    int64_t imm;
    std::vector<Term>* sub;  // Index: adds imm * (the u8, u16 or u64 at sub; reg is the width)
};

extern "C" void ts_entry();
extern "C" void ts_exit();

volatile LONG64 g_frame;
bool g_frame_from_xinput;
static std::vector<Term>* g_frame_dt;  // spec 'frame_dt': read at each xinput frame tick
static uint32_t g_frame_dt_size;

static CRITICAL_SECTION g_hooks_cs;
static std::vector<Hook*> g_hooks;
static uint32_t g_next_id = 1;
static uint16_t g_next_dump = 1;

static const char* kRegs[16] = {"rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi",
                                "r8",  "r9",  "r10", "r11", "r12", "r13", "r14", "r15"};
static const char* kRegs8[16] = {"al",  "cl",  "dl",   "bl",   "spl",  "bpl",  "sil",  "dil",
                                 "r8b", "r9b", "r10b", "r11b", "r12b", "r13b", "r14b", "r15b"};

static const char* kRegs32[16] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi",
                                  "r8d", "r9d", "r10d", "r11d", "r12d", "r13d", "r14d", "r15d"};

// ---- address expressions:  expr := atom (('+'|'-') number ('*w[' expr ']' | '*b[' expr ']')?)* ;
//      atom := reg | @reg | reg8 | @reg8 | reg32 | @reg32 | img | crt | number | d[expr] | '[' expr ']'
//      reg8 (al, dl, r8b, ...): the register's low byte, for bool arguments whose upper bits are left over
//      number*w[e] / number*b[e]: number times the u16 / u8 at address e (an array index read at run time)
//      crt: the calling thread's ucrtbase thread data (Wine's struct __thread_data; rand seed at +0x1c)

// ucrtbase's rand starts 'push rbp; mov rbp, rsp; sub rsp, 0x20; call <thread data accessor>'.
typedef void*(__cdecl* CrtThreadData)();
static CrtThreadData g_crt_thread_data;
static void resolve_crt() {
    if (g_crt_thread_data) return;
    HMODULE m = GetModuleHandleA("ucrtbase.dll");
    if (!m) fatal("crt: ucrtbase.dll not loaded");
    const uint8_t* r = (const uint8_t*)GetProcAddress(m, "rand");
    static const uint8_t kRand[] = {0x55, 0x48, 0x89, 0xe5, 0x48, 0x83, 0xec, 0x20, 0xe8};
    if (!r || memcmp(r, kRand, sizeof kRand)) fatal("crt: ucrtbase rand is not Wine's");
    int32_t rel;
    memcpy(&rel, r + 9, 4);
    g_crt_thread_data = (CrtThreadData)(r + 13 + rel);
}
struct Parser {
    const char* s;
    std::string src;
    void ws() { while (*s == ' ') s++; }
    [[noreturn]] void fail(const char* why) { fatal("bad expression '%s': %s", src.c_str(), why); }
    void expr(std::vector<Term>& out) {
        ws();
        if (*s == '[' || (*s == 'd' && s[1] == '[')) {
            const bool dword = *s == 'd';
            s += dword ? 2 : 1;
            expr(out);
            ws();
            if (*s != ']') fail("missing ]");
            s++;
            out.push_back({dword ? Term::Deref32 : Term::Deref, 0, false, 0});
        } else if (isdigit((unsigned char)*s)) {
            char* end;
            out.push_back({Term::Add, 0, false, strtoll(s, &end, 0)});
            s = end;
        } else {
            bool entry = false;
            if (*s == '@') { entry = true; s++; }
            const char* b = s;
            while (isalnum((unsigned char)*s)) s++;
            std::string id(b, s);
            if (id == "img" && !entry) {
                out.push_back({Term::Img, 0, false, 0});
            } else if (id == "crt" && !entry) {
                resolve_crt();
                out.push_back({Term::Crt, 0, false, 0});
            } else if (id == "teb" && !entry) {
                out.push_back({Term::Teb, 0, false, 0});
            } else {
                int r = -1;
                Term::Op op = Term::Reg;
                for (int i = 0; i < 16; i++) {
                    if (id == kRegs[i]) r = i;
                    if (id == kRegs8[i]) r = i, op = Term::Reg8;
                    if (id == kRegs32[i]) r = i, op = Term::Reg32;
                }
                if (r < 0) fail("unknown register");
                out.push_back({op, (uint8_t)r, entry, 0});
            }
        }
        for (;;) {
            ws();
            if (*s != '+' && *s != '-') return;
            int sign = *s == '-' ? -1 : 1;
            s++;
            ws();
            char* end;
            int64_t v = strtoll(s, &end, 0);
            if (end == s) fail("expected number");
            s = end;
            if (*s == '*') {
                if ((s[1] != 'w' && s[1] != 'b' && s[1] != 'q') || s[2] != '[') fail("expected b[, w[ or q[ after *");
                uint8_t width = s[1] == 'b' ? 1 : s[1] == 'w' ? 2 : 8;
                s += 3;
                auto* sub = new std::vector<Term>;
                expr(*sub);
                ws();
                if (*s != ']') fail("missing ]");
                s++;
                out.push_back({Term::Index, width, false, sign * v, sub});
                continue;
            }
            out.push_back({Term::Add, 0, false, sign * v});
        }
    }
};

std::vector<Term>* parse_expr(const std::string& text) {
    auto* out = new std::vector<Term>;
    Parser p{text.c_str(), text};
    p.expr(*out);
    p.ws();
    if (*p.s) p.fail("trailing characters");
    return out;
}

static bool readable_range(uint64_t addr, uint64_t size, bool checked_copy) {
    uint64_t end = addr + size;
    if (end < addr) return false;
    while (addr < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((void*)addr, &mbi, sizeof mbi)) return false;
        // vkd3d mapped upload buffers are outside Wine's VM views and report MEM_FREE. Only RPM may read them.
        if (!(checked_copy && mbi.State == MEM_FREE) &&
            (mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) || mbi.Protect == 0))
            return false;
        const uint64_t next = (uint64_t)mbi.BaseAddress + mbi.RegionSize;
        if (next <= addr) return false;
        addr = next;
    }
    return true;
}

bool readable(uint64_t addr, uint64_t size) { return readable_range(addr, size, false); }

bool read_memory(uint64_t addr, void* out, uint64_t size) {
    SIZE_T got = 0;
    return readable_range(addr, size, true) &&
           ReadProcessMemory(GetCurrentProcess(), (const void*)addr, out, size, &got) && got == size;
}

bool eval_expr(const std::vector<Term>& e, const Ctx& cur, const Ctx& entry, uint64_t* out) {
    uint64_t v = 0;
    for (const Term& t : e) {
        switch (t.op) {
            case Term::Reg: v = (t.entry ? entry : cur).gpr[t.reg]; break;
            case Term::Reg8: v = (t.entry ? entry : cur).gpr[t.reg] & 0xff; break;
            case Term::Reg32: v = (t.entry ? entry : cur).gpr[t.reg] & 0xffffffff; break;
            case Term::Img: v = g_image_base; break;
            case Term::Crt: v = (uint64_t)g_crt_thread_data(); break;
            case Term::Teb: v = (uint64_t)NtCurrentTeb(); break;
            case Term::Add: v += (uint64_t)t.imm; break;
            case Term::Deref:
                if (!read_memory(v, &v, sizeof v)) return false;
                break;
            case Term::Deref32: {
                uint32_t d;
                if (!read_memory(v, &d, sizeof d)) return false;
                v = d;
                break;
            }
            case Term::Index: {
                uint64_t a;
                uint64_t m = 0;
                if (!eval_expr(*t.sub, cur, entry, &a) || !read_memory(a, &m, t.reg)) return false;
                v += (uint64_t)t.imm * m;
                break;
            }
        }
    }
    *out = v;
    return true;
}

// ---- per-thread shadow stack of pending post-calls
struct Pending {
    Hook* hook;
    uint64_t ret;
    uint64_t seq;
    bool record;  // the pre call was recorded: record the post call too
    bool held;    // the call was held at its entry (hook_hold): hook_hold_return can hold it at its return
    Ctx entry;
};
struct Shadow {
    int n;
    Pending e[256];
};
static DWORD g_tls;

static Shadow* shadow() {
    auto* s = (Shadow*)TlsGetValue(g_tls);
    if (!s) {
        s = (Shadow*)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(Shadow));
        TlsSetValue(g_tls, s);
    }
    return s;
}

static bool has_post(const Hook* h) {
    for (auto& d : h->dumps)
        if (d.phase == 1) return true;
    return false;
}

static Hook* g_watch;  // pseudo-hook 'frame' (rva 0): its pre dumps are the 'watch' lines, read at every frame tick

bool game_frame_count(uint32_t* out) {
    // frame.spec's frame_count is the same fwTimer u32 consumed by GET_FRAME_COUNT.
    EnterCriticalSection(&g_hooks_cs);
    bool ok = false;
    if (g_watch) {
        static const Ctx zero{};
        for (const auto& d : g_watch->dumps) {
            if (d.label != "frame_count" || d.size != sizeof(*out)) continue;
            uint64_t addr;
            ok = eval_expr(*d.expr, zero, zero, &addr) && read_memory(addr, out, sizeof(*out));
            break;
        }
    }
    LeaveCriticalSection(&g_hooks_cs);
    return ok;
}
static Hook* volatile g_hold[8];  // hooks whose next recorded call (of any of them) waits in ts_on_pre (hook_hold)
static volatile LONG g_holds;      // ... how many of g_hold are set, 0 when no hold is set
static Hook* volatile g_held;      // the hook of the waiting call
static volatile LONG64 g_held_seq;  // seq of the waiting call, 0 when none
static volatile DWORD g_held_tid;   // its thread
static std::vector<Term>* volatile g_hold_if;  // hook_hold 'if': only a call where it evaluates at entry, nonzero
static std::string g_hold_memory;        // hook_hold: the held call's thread writes dump_memory there at its entry
static std::string g_hold_memory_reply;  // dump_memory's reply
static std::vector<HANDLE> g_frozen;  // hook_freeze: the process's other threads, suspended until hook_release

static size_t thaw() {
    const size_t n = g_frozen.size();
    for (HANDLE t : g_frozen) ResumeThread(t), CloseHandle(t);
    g_frozen.clear();
    return n;
}

static Hook* volatile g_hold_ret;          // hook_hold_return: the held call of this hook waits at its return
static volatile LONG64 g_hold_ret_seq;     // ... the call with this seq
static volatile LONG64 g_held_ret_seq;     // seq of the call waiting at its return, 0 when none

static bool holding(Hook* h) {
    for (LONG i = 0; i < g_holds; i++)
        if (g_hold[i] == h) return true;
    return false;
}

static bool hold_if_holds(const Ctx& c) {
    uint64_t v;
    return !g_hold_if || (eval_expr(*g_hold_if, c, c, &v) && v);
}

void on_frame_tick(const uint8_t* dt, uint32_t dt_len) {
    uint64_t f = (uint64_t)InterlockedIncrement64(&g_frame);
    if (rec_active()) rec_frame(f, dt, dt_len);
    if (g_watch) {
        uint64_t seq = (uint64_t)InterlockedIncrement64(&g_watch->calls);
        static const Ctx zero{};
        if (rec_active()) rec_call(*g_watch, 0, seq, zero, zero);
    }
    pad_on_frame(f);
}

// Claims one of the hook's recording slots for the current frame (max_calls_per_frame).
static bool take_slot(Hook* h) {
    if (!h->max_per_frame) return true;
    uint64_t cur = (uint64_t)g_frame & 0xffffffffffffull;
    for (;;) {
        uint64_t old = (uint64_t)h->window, nw;
        if (old >> 16 != cur) nw = cur << 16 | 1;
        else if ((old & 0xffff) >= h->max_per_frame) return false;
        else nw = old + 1;
        if ((uint64_t)InterlockedCompareExchange64(&h->window, (LONG64)nw, (LONG64)old) == old) return true;
    }
}

void xinput_frame_tick() {
    uint8_t dt[64];
    uint32_t dt_len = 0;
    if (g_frame_dt) {
        static const Ctx zero{};
        uint64_t a;
        if (eval_expr(*g_frame_dt, zero, zero, &a) && read_memory(a, dt, g_frame_dt_size)) {
            dt_len = g_frame_dt_size;
        }
    }
    on_frame_tick(dt, dt_len);
}

static bool from_callers(const Hook* h, uint64_t ret) {
    if (h->callers.empty()) return true;
    uint64_t rva = ret - g_image_base;
    for (auto& [lo, hi] : h->callers)
        if (rva >= lo && rva < hi) return true;
    return false;
}

static std::vector<ValueSet*> g_sets;  // spec load only (g_hooks_cs)

static ValueSet* value_set(const std::string& name) {
    for (auto* s : g_sets)
        if (s->name == name) return s;
    auto* s = new ValueSet{};
    s->name = name;
    g_sets.push_back(s);
    return s;
}

static bool in_set(const ValueSet* s, uint64_t x) {
    for (auto& v : s->v)
        if ((uint64_t)v == x) return true;
    return false;
}

static bool when_holds(const Hook* h, const Ctx& c) {
    if (h->when.empty() && h->when_not.empty() && h->when_in.empty()) return true;
    for (auto& [ea, eb] : h->when) {
        uint64_t a, b;
        if (eval_expr(*ea, c, c, &a) && eval_expr(*eb, c, c, &b) && a == b) return true;
    }
    for (auto& [ea, eb] : h->when_not) {
        uint64_t a, b;
        if (eval_expr(*ea, c, c, &a) && eval_expr(*eb, c, c, &b) && a != b) return true;
    }
    for (auto& [ea, s] : h->when_in) {
        uint64_t a;
        if (eval_expr(*ea, c, c, &a) && a && in_set(s, a)) return true;
    }
    return false;
}

static void keep_values(const std::vector<std::pair<ValueSet*, std::vector<Term>*>>& keep, const Ctx& c,
                        const Ctx& entry) {
    for (auto& [s, e] : keep) {
        uint64_t a;
        if (!eval_expr(*e, c, entry, &a) || !a || in_set(s, a)) continue;
        s->v[(uint32_t)(InterlockedIncrement(&s->next) - 1) % 64] = (LONG64)a;
    }
}

static void drop_values(const Hook* h, const Ctx& c) {
    for (auto& [s, e] : h->drop) {
        uint64_t a;
        if (!eval_expr(*e, c, c, &a) || !a) continue;
        for (auto& v : s->v) InterlockedCompareExchange64(&v, 0, (LONG64)a);
    }
}

extern "C" void* ts_on_pre(Hook* h, Ctx* c) {
    if (!from_callers(h, *(uint64_t*)c->gpr[4]) || !when_holds(h, *c)) return h->trampoline;
    keep_values(h->keep, *c, *c);
    drop_values(h, *c);
    uint64_t seq = (uint64_t)InterlockedIncrement64(&h->calls);
    if (h->frame) {
        uint8_t dt[64];
        uint32_t dt_len = 0;
        if (h->dt_dump >= 0) {
            const Dump& d = h->dumps[h->dt_dump];
            uint64_t a;
            if (eval_expr(*d.expr, *c, *c, &a) && read_memory(a, dt, d.size)) {
                dt_len = d.size;
            }
        }
        on_frame_tick(dt, dt_len);
    }
    const bool active = rec_active();
    const bool record = active && !(h->sample && seq % h->sample) && take_slot(h);
    bool held = false;
    if (record) rec_call(*h, 0, seq, *c, *c);
    if (holding(h) && (record || !active) && hold_if_holds(*c)) {
        held = true;
        g_held = h;
        g_held_tid = GetCurrentThreadId();
        if (!g_hold_memory.empty()) g_hold_memory_reply = dump_memory(g_hold_memory);
        g_held_seq = seq;
        while (holding(h)) Sleep(1);
        g_held_seq = 0;
    }
    if ((record && has_post(h)) || !h->keep_post.empty() || held) {
        Shadow* s = shadow();
        if (s->n == 256) fatal("shadow stack overflow in hook %s", h->name.c_str());
        Pending& p = s->e[s->n++];
        p.hook = h;
        p.seq = seq;
        p.record = record && has_post(h);
        p.held = held;
        p.entry = *c;
        uint64_t* ret = (uint64_t*)c->gpr[4];
        p.ret = *ret;
        *ret = (uint64_t)&ts_exit;
    }
    return h->trampoline;
}

extern "C" uint64_t ts_on_post(Ctx* c) {
    Shadow* s = shadow();
    if (s->n == 0) fatal("shadow stack underflow");
    Pending& p = s->e[--s->n];
    keep_values(p.hook->keep_post, *c, p.entry);
    if (p.record && rec_active()) rec_call(*p.hook, 1, p.seq, *c, p.entry);
    if (p.held && g_hold_ret == p.hook && g_hold_ret_seq == (LONG64)p.seq) {
        g_held_ret_seq = (LONG64)p.seq;
        while (g_hold_ret == p.hook) Sleep(1);
        g_held_ret_seq = 0;
    }
    return p.ret;
}

static void* make_thunk(Hook* h) {
    auto* t = (uint8_t*)VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    t[0] = 0x49; t[1] = 0xBB;  // mov r11, imm64
    memcpy(t + 2, &h, 8);
    t[10] = 0xFF; t[11] = 0x25;  // jmp [rip+0]
    memset(t + 12, 0, 4);
    void* e = (void*)&ts_entry;
    memcpy(t + 16, &e, 8);
    return t;
}

// Spec lines:
//   frame_source xinput            frames tick on XInputGetState(0) polls
//   frame_dt <expr> <size>          bytes read at each xinput frame tick, stored in FRAME records
//   hook <name> <rva> [frame]       hook image_base+rva; 'frame' = each entry starts a new frame
//   pre|post regs                   dump the full register context
//   pre|post <label> <expr> <size>  dump <size> bytes at <expr>
//   dt <expr> <size>                (frame hooks) frame delta time bytes, stored in FRAME records
//   max_calls_per_frame <n>         record only the first n calls of the hook in each frame
//   sample <n>                      record only every n-th counted call
//   graph_sample <n>                record the graph dumps only in calls whose seq is a multiple of n
//   callers <lo>-<hi> ...           count and record only calls whose return address RVA is in one of the ranges
//   when <expr> == <expr>           count and record only calls where both expressions evaluate at entry and are equal
//   when <expr> != <expr>           unequal readable expressions; unreadable operands never match
//   when <expr> in <set>            ... or where the expression evaluates to a value kept in <set> (several 'when'
//                                   lines: any one holds)
//   keep <set> <expr>               each call passing the filters adds the expression's value at entry to <set>
//                                   (the last 64 distinct values, shared by name across hooks and specs)
//   keep_post <set> <expr>          the same at the call's return (@reg: the register at entry)
//   drop <set> <expr>               each call passing the filters removes the expression's value at entry from <set>
//   graph <label> <expr> <size> <depth> <max_pages>
//                                   pre dump of the 4 KB pages of [expr, expr+size) and of every page reachable from
//                                   them through 8-byte values that point into readable heap or the image's
//                                   writable sections (that page and the next), breadth first, at most <depth>
//                                   pointer hops and <max_pages> pages; each page is one dump entry under <label>
void hooks_init() {
    InitializeCriticalSection(&g_hooks_cs);
    g_tls = TlsAlloc();
}

int load_spec(const std::string& path) {
    std::ifstream f(path);
    if (!f) fatal("cannot open spec %s", path.c_str());
    std::vector<Hook*> fresh;
    std::string line;
    int lineno = 0;
    while (std::getline(f, line)) {
        lineno++;
        if (auto k = line.find('#'); k != std::string::npos) line.resize(k);
        std::istringstream ls(line);
        std::string w;
        if (!(ls >> w)) continue;
        if (w == "frame_source") {
            std::string src;
            ls >> src;
            if (src != "xinput") fatal("%s:%d: unknown frame_source %s", path.c_str(), lineno, src.c_str());
            g_frame_from_xinput = true;
        } else if (w == "frame_dt") {
            std::string rest;
            std::getline(ls, rest);
            auto k = rest.find_last_not_of(' ');
            auto sp = rest.find_last_of(' ', k);
            g_frame_dt_size = (uint32_t)strtoul(rest.c_str() + sp + 1, nullptr, 0);
            g_frame_dt = parse_expr(rest.substr(0, sp));
            if (g_frame_dt_size > 64) fatal("%s:%d: frame_dt size > 64", path.c_str(), lineno);
        } else if (w == "watch") {
            std::vector<std::string> tok;
            for (std::string t; ls >> t;) tok.push_back(t);
            if (tok.size() < 3) fatal("%s:%d: expected watch <label> <expr> <size>", path.c_str(), lineno);
            if (rec_active()) fatal("%s:%d: watch cannot be added while recording", path.c_str(), lineno);
            EnterCriticalSection(&g_hooks_cs);
            if (!g_watch) {
                g_watch = new Hook{};
                g_watch->name = "frame";
                g_watch->frame = true;
                g_watch->dt_dump = -1;
                g_watch->id = g_next_id++;
                g_hooks.push_back(g_watch);
            }
            Dump d{};
            d.id = g_next_dump++;
            d.label = tok[0];
            d.size = (uint32_t)strtoul(tok.back().c_str(), nullptr, 0);
            for (size_t i = 1; i + 1 < tok.size(); i++) d.expr_text += (i > 1 ? " " : "") + tok[i];
            d.expr = parse_expr(d.expr_text);
            for (auto& o : g_watch->dumps)
                if (o.label == d.label) fatal("%s:%d: watch %s defined twice", path.c_str(), lineno, d.label.c_str());
            g_watch->dumps.push_back(d);
            LeaveCriticalSection(&g_hooks_cs);
        } else if (w == "hook") {
            auto* h = new Hook{};
            std::string rva, flag;
            ls >> h->name >> rva >> flag;
            h->rva = strtoull(rva.c_str(), nullptr, 16);
            h->frame = flag == "frame";
            h->dt_dump = -1;
            if (h->name.empty() || !h->rva) fatal("%s:%d: bad hook line", path.c_str(), lineno);
            fresh.push_back(h);
        } else if (w == "max_calls_per_frame") {
            if (fresh.empty()) fatal("%s:%d: max_calls_per_frame before any hook", path.c_str(), lineno);
            uint32_t n = 0;
            ls >> n;
            if (n == 0 || n > 0xffff) fatal("%s:%d: max_calls_per_frame must be 1..65535", path.c_str(), lineno);
            fresh.back()->max_per_frame = n;
        } else if (w == "sample" || w == "graph_sample") {
            if (fresh.empty()) fatal("%s:%d: %s before any hook", path.c_str(), lineno, w.c_str());
            uint32_t n = 0;
            ls >> n;
            if (n == 0) fatal("%s:%d: %s must be >= 1", path.c_str(), lineno, w.c_str());
            (w == "sample" ? fresh.back()->sample : fresh.back()->graph_sample) = n;
        } else if (w == "callers") {
            if (fresh.empty()) fatal("%s:%d: callers before any hook", path.c_str(), lineno);
            Hook* h = fresh.back();
            if (h->frame) fatal("%s:%d: a frame hook cannot have callers", path.c_str(), lineno);
            for (std::string r; ls >> r;) {
                auto dash = r.find('-');
                if (dash == std::string::npos) fatal("%s:%d: callers range '%s' is not lo-hi", path.c_str(), lineno, r.c_str());
                uint64_t lo = strtoull(r.c_str(), nullptr, 16), hi = strtoull(r.c_str() + dash + 1, nullptr, 16);
                if (lo >= hi) fatal("%s:%d: empty callers range '%s'", path.c_str(), lineno, r.c_str());
                h->callers.push_back({lo, hi});
            }
            if (h->callers.empty()) fatal("%s:%d: callers without ranges", path.c_str(), lineno);
        } else if (w == "when") {
            if (fresh.empty()) fatal("%s:%d: when before any hook", path.c_str(), lineno);
            Hook* h = fresh.back();
            if (h->frame) fatal("%s:%d: when on a frame hook", path.c_str(), lineno);
            std::string rest;
            std::getline(ls, rest);
            if (auto eq = rest.find("=="); eq != std::string::npos) {
                h->when.push_back({parse_expr(rest.substr(0, eq)), parse_expr(rest.substr(eq + 2))});
            } else if (auto ne = rest.find("!="); ne != std::string::npos) {
                h->when_not.push_back({parse_expr(rest.substr(0, ne)), parse_expr(rest.substr(ne + 2))});
            } else if (auto in = rest.find(" in "); in != std::string::npos) {
                std::istringstream name(rest.substr(in + 4));
                std::string set;
                name >> set;
                h->when_in.push_back({parse_expr(rest.substr(0, in)), value_set(set)});
            } else {
                fatal("%s:%d: expected when <expr> ==/!= <expr> or when <expr> in <set>", path.c_str(), lineno);
            }
        } else if (w == "keep" || w == "keep_post" || w == "drop") {
            if (fresh.empty()) fatal("%s:%d: %s before any hook", path.c_str(), lineno, w.c_str());
            if (fresh.back()->frame) fatal("%s:%d: %s on a frame hook", path.c_str(), lineno, w.c_str());
            std::string set, rest;
            ls >> set;
            std::getline(ls, rest);
            if (set.empty() || rest.find_first_not_of(' ') == std::string::npos)
                fatal("%s:%d: expected %s <set> <expr>", path.c_str(), lineno, w.c_str());
            (w == "keep" ? fresh.back()->keep : w == "keep_post" ? fresh.back()->keep_post : fresh.back()->drop)
                .push_back({value_set(set), parse_expr(rest)});
        } else if (w == "graph") {
            if (fresh.empty()) fatal("%s:%d: graph before any hook", path.c_str(), lineno);
            std::vector<std::string> tok;
            for (std::string t; ls >> t;) tok.push_back(t);
            if (tok.size() < 5) fatal("%s:%d: expected graph <label> <expr> <size> <depth> <max_pages>", path.c_str(), lineno);
            Dump d{};
            d.id = g_next_dump++;
            d.kind = 2;
            d.label = tok[0];
            size_t n = tok.size();
            d.size = (uint32_t)strtoul(tok[n - 3].c_str(), nullptr, 0);
            d.depth = (uint32_t)strtoul(tok[n - 2].c_str(), nullptr, 0);
            d.max_pages = (uint32_t)strtoul(tok[n - 1].c_str(), nullptr, 0);
            for (size_t i = 1; i + 3 < n; i++) d.expr_text += (i > 1 ? " " : "") + tok[i];
            d.expr = parse_expr(d.expr_text);
            if (!d.size || !d.max_pages || d.max_pages > 60000) fatal("%s:%d: bad graph size or max_pages", path.c_str(), lineno);
            fresh.back()->dumps.push_back(d);
        } else if (w == "pre" || w == "post" || w == "dt") {
            if (fresh.empty()) fatal("%s:%d: dump before any hook", path.c_str(), lineno);
            Hook* h = fresh.back();
            Dump d{};
            d.id = g_next_dump++;
            d.phase = w == "post";
            std::string rest;
            std::getline(ls, rest);
            std::istringstream rs(rest);
            std::vector<std::string> tok;
            for (std::string t; rs >> t;) tok.push_back(t);
            if (w != "dt" && tok.size() == 1 && tok[0] == "regs") {
                d.kind = 1;
                d.size = sizeof(Ctx);
                d.label = "regs";
            } else {
                if (w == "dt") tok.insert(tok.begin(), "dt");
                if (tok.size() < 3) fatal("%s:%d: expected <label> <expr> <size>", path.c_str(), lineno);
                d.label = tok[0];
                d.size = (uint32_t)strtoul(tok.back().c_str(), nullptr, 0);
                for (size_t i = 1; i + 1 < tok.size(); i++) d.expr_text += (i > 1 ? " " : "") + tok[i];
                d.expr = parse_expr(d.expr_text);
                if (w == "dt") {
                    if (!h->frame || d.size > 64) fatal("%s:%d: dt needs a frame hook and size <= 64", path.c_str(), lineno);
                    h->dt_dump = (int)h->dumps.size();
                }
            }
            h->dumps.push_back(d);
        } else {
            fatal("%s:%d: unknown directive %s", path.c_str(), lineno, w.c_str());
        }
    }
    EnterCriticalSection(&g_hooks_cs);
    for (Hook* h : fresh) {
        for (Hook* o : g_hooks)
            if (o->name == h->name || (o->rva && o->rva == h->rva)) fatal("hook %s (rva %llx) already installed", h->name.c_str(), h->rva);
        h->id = g_next_id++;
        h->target = (void*)(g_image_base + h->rva);
        if (MH_CreateHook(h->target, make_thunk(h), &h->trampoline) != MH_OK)
            fatal("MH_CreateHook failed for %s at rva %llx", h->name.c_str(), h->rva);
        g_hooks.push_back(h);
        if (rec_active()) rec_hookdef(*h);
    }
    for (Hook* h : fresh) {
        if (MH_EnableHook(h->target) != MH_OK) fatal("MH_EnableHook failed for %s", h->name.c_str());
        log("hooked %s at rva 0x%llx (%zu dumps%s)", h->name.c_str(), h->rva, h->dumps.size(), h->frame ? ", frame" : "");
    }
    LeaveCriticalSection(&g_hooks_cs);
    return (int)fresh.size();
}

std::vector<Hook*> hooks_snapshot() {
    EnterCriticalSection(&g_hooks_cs);
    auto v = g_hooks;
    LeaveCriticalSection(&g_hooks_cs);
    return v;
}

std::string hook_hold(const std::string& names, const std::string& memory, const std::string& cond) {
    std::vector<Hook*> hs;
    std::stringstream ss(names);
    for (std::string name; std::getline(ss, name, ',');) {
        Hook* found = nullptr;
        for (Hook* h : hooks_snapshot())
            if (h->name == name) found = h;
        if (!found) return "err no hook " + name;
        hs.push_back(found);
    }
    if (hs.empty() || hs.size() > 8) return "err hold takes 1 to 8 hooks";
    g_hold_memory = memory;
    g_hold_if = cond.empty() ? nullptr : parse_expr(cond);
    auto arm = [&] {
        for (size_t i = 0; i < hs.size(); i++) g_hold[i] = hs[i];
        MemoryBarrier();
        g_holds = (LONG)hs.size();
    };
    if (g_hold_ret) {
        // armed before the call held at its return goes on: the next call of the hooks is held, however soon
        arm();
        thaw();
        g_hold_ret = nullptr;
        while (g_held_ret_seq) Sleep(1);
    } else {
        hook_release();
        arm();
    }
    while (!g_held_seq) Sleep(1);
    std::string r = "ok " + std::to_string((long long)g_held_seq) + " " + g_held->name;
    if (!g_hold_memory.empty()) r += " " + g_hold_memory_reply;
    g_hold_memory.clear();
    return r;
}

std::string hook_hold_return() {
    Hook* h = g_held;
    const LONG64 seq = g_held_seq;
    if (!g_holds || !seq) return "err no call held at its entry";
    g_hold_ret_seq = seq;
    g_hold_ret = h;
    g_holds = 0;
    while (!g_held_ret_seq) Sleep(1);
    return "ok " + std::to_string((long long)seq);
}

std::string hook_freeze() {
    if (!g_held_seq && !g_held_ret_seq) return "err no call held";
    if (!g_frozen.empty()) return "err already frozen";
    // no heap allocation while threads are suspended: one of them may hold the heap lock
    g_frozen.reserve(4096);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te{sizeof te};
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != GetCurrentProcessId() || te.th32ThreadID == GetCurrentThreadId() ||
            te.th32ThreadID == g_held_tid)
            continue;
        if (g_frozen.size() == g_frozen.capacity()) fatal("freeze: more than %zu threads", g_frozen.capacity());
        // a thread that exited since the snapshot has nothing to suspend
        HANDLE t = OpenThread(THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
        if (!t) continue;
        if (SuspendThread(t) == (DWORD)-1) {
            CloseHandle(t);
            continue;
        }
        g_frozen.push_back(t);
    }
    CloseHandle(snap);
    return "ok " + std::to_string(g_frozen.size());
}

std::string hook_thaw() {
    if (g_frozen.empty()) return "err not frozen";
    return "ok " + std::to_string(thaw());
}

void hook_release() {
    thaw();
    g_holds = 0;
    g_hold_ret = nullptr;
    while (g_held_seq || g_held_ret_seq) Sleep(1);
}
