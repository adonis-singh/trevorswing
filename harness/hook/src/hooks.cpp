// Config-driven function hooks. See harness/hook/README.md for the spec format.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

#include "MinHook.h"
#include "common.h"
extern "C" {
#include "../third_party/minhook/src/trampoline.h"
}

struct Term {
    enum Op : uint8_t { Reg, Reg32, Img, Add, Deref } op;
    uint8_t reg;
    bool entry;  // '@reg': register value at function entry (for post dumps)
    int64_t imm;
};

extern "C" void ts_entry();
extern "C" void ts_exit();

volatile LONG64 g_frame;
bool g_frame_from_xinput;
static std::vector<Term>* g_frame_dt;  // spec 'frame_dt': read at each xinput frame tick
static uint32_t g_frame_dt_size;

static CRITICAL_SECTION g_hooks_cs;
static std::vector<Hook*> g_hooks;
struct Owner { std::string name; uint64_t value; uint32_t budget, remaining; };
static CRITICAL_SECTION g_owner_cs;
static std::vector<Owner*> g_owners;
static Owner* owner_named(const std::string& name) {
    for (auto* o : g_owners) if (o->name == name) return o;
    auto* o = new Owner{name, 0, 0, 0};
    g_owners.push_back(o);
    return o;
}
static uint32_t g_next_id = 1;
static uint16_t g_next_dump = 1;

static const char* kRegs[16] = {"rax", "rcx", "rdx", "rbx", "rsp", "rbp", "rsi", "rdi",
                                "r8",  "r9",  "r10", "r11", "r12", "r13", "r14", "r15"};

static const char* kRegs32[16] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi",
                                  "r8d", "r9d", "r10d", "r11d", "r12d", "r13d", "r14d", "r15d"};

// ---- address expressions:  expr := atom (('+'|'-') number)* ;  atom := reg | @reg | img | '[' expr ']'
struct Parser {
    const char* s;
    std::string src;
    void ws() { while (*s == ' ') s++; }
    [[noreturn]] void fail(const char* why) { fatal("bad expression '%s': %s", src.c_str(), why); }
    void expr(std::vector<Term>& out) {
        ws();
        if (*s == '[' || ((*s == 'b' || *s == 'w' || *s == 'd') && s[1] == '[')) {
            const uint8_t width = *s == '[' ? 8 : *s == 'b' ? 1 : *s == 'w' ? 2 : 4;
            s += width == 8 ? 1 : 2;
            expr(out);
            ws();
            if (*s != ']') fail("missing ]");
            s++;
            out.push_back({Term::Deref, width, false, 0});
        } else {
            bool entry = false;
            if (*s == '@') { entry = true; s++; }
            const char* b = s;
            while (isalnum((unsigned char)*s)) s++;
            std::string id(b, s);
            if (id == "img" && !entry) {
                out.push_back({Term::Img, 0, false, 0});
            } else {
                int r = -1;
                Term::Op op = Term::Reg;
                for (int i = 0; i < 16; i++) {
                    if (id == kRegs[i]) r = i;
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
            out.push_back({Term::Add, 0, false, sign * v});
        }
    }
};

// "reg:rcx,rdx,xmm1": (offset in Ctx, bytes) per register, gprs 8 bytes and xmms 16, written in list order.
static std::vector<std::pair<uint16_t, uint8_t>> parse_reg_list(const std::string& text) {
    std::vector<std::pair<uint16_t, uint8_t>> out;
    std::istringstream ss(text.substr(4));
    for (std::string id; std::getline(ss, id, ',');) {
        int r = -1;
        for (int i = 0; i < 16; i++)
            if (id == kRegs[i]) r = i;
        if (r >= 0) {
            out.push_back({(uint16_t)(offsetof(Ctx, gpr) + 8 * r), 8});
        } else if (id.size() > 3 && id.compare(0, 3, "xmm") == 0 && atoi(id.c_str() + 3) < 16) {
            out.push_back({(uint16_t)(offsetof(Ctx, xmm) + 16 * atoi(id.c_str() + 3)), 16});
        } else {
            fatal("bad register list '%s': unknown register %s", text.c_str(), id.c_str());
        }
    }
    return out;
}

static std::vector<Term>* parse_expr(const std::string& text) {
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
    // Permissions can change after VirtualQuery; the checked copy reports failure without native dereferences.
    return readable_range(addr, size, true) &&
           ReadProcessMemory(GetCurrentProcess(), (const void*)addr, out, size, &got) && got == size;
}

bool eval_expr(const std::vector<Term>& e, const Ctx& cur, const Ctx& entry, uint64_t* out) {
    uint64_t v = 0;
    for (const Term& t : e) {
        switch (t.op) {
            case Term::Reg: v = (t.entry ? entry : cur).gpr[t.reg]; break;
            case Term::Reg32: v = (t.entry ? entry : cur).gpr[t.reg] & 0xffffffff; break;
            case Term::Img: v = g_image_base; break;
            case Term::Add: v += (uint64_t)t.imm; break;
            case Term::Deref: {
                uint64_t value = 0;
                if (!read_memory(v, &value, t.reg)) return false;
                v = value;
                break;
            }
        }
    }
    *out = v;
    return true;
}

bool dump_size(const Dump& d, const Ctx& cur, const Ctx& entry, uint32_t* out) {
    *out = d.size;
    if (!d.size_expr) return true;
    uint64_t count = 0, capacity = d.size;
    if (!eval_expr(*d.size_expr, cur, entry, &count) ||
        (d.capacity_expr && !eval_expr(*d.capacity_expr, cur, entry, &capacity)) ||
        count > d.size / d.stride || count > capacity / d.stride) return false;
    *out = uint32_t(count * d.stride);
    return true;
}

void hooks_reset_owners() {
    if (g_owners.empty()) return;
    EnterCriticalSection(&g_owner_cs);
    for (auto* o : g_owners) o->value = 0, o->remaining = 0;
    LeaveCriticalSection(&g_owner_cs);
}

static bool owned_call(Hook* h, const Ctx& c) {
    if (!h->owner && h->keep.empty()) return true;
    EnterCriticalSection(&g_owner_cs);
    for (auto& [o, expr] : h->keep) {
        uint64_t value = 0;
        const bool ok = eval_expr(*expr, c, c, &value);
        o->value = ok ? value : 0;
        o->remaining = value && ok ? o->budget : 0;
    }
    bool ok = true;
    if (h->owner) {
        uint64_t value = 0;
        auto* o = h->owner;
        ok = eval_expr(*h->owner_expr, c, c, &value) && value && value == o->value && o->remaining;
        if (ok) --o->remaining;
    }
    LeaveCriticalSection(&g_owner_cs);
    return ok;
}

// ---- per-thread shadow stack of pending post-calls
constexpr int kMaxPerAddress = 64;
struct Pending {
    int n;
    Hook* hook[kMaxPerAddress];  // hooks at this address that recorded this call's pre and have post dumps
    uint64_t seq[kMaxPerAddress];
    uint64_t ret;
    Ctx entry;
    std::vector<SavedAddress>* saved;  // allocated once per shadow depth, only for entry-address dumps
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

// Parent entries exist only for calls actually recorded (including their max_calls_per_frame selection).
static bool recorded_within(const Hook* h) {
    if (!h->within) return true;
    const Shadow* s = shadow();
    for (int depth = s->n - 1; depth >= 0; --depth)
        for (int i = 0; i < s->e[depth].n; ++i)
            if (s->e[depth].hook[i] == h->within) return true;
    return false;
}

void on_frame_tick(const uint8_t* dt, uint32_t dt_len) {
    uint64_t f = (uint64_t)InterlockedIncrement64(&g_frame);
    rec_frame(f, dt, dt_len);
    pad_on_frame(f, dt, dt_len);
    scan_on_frame();
    stall_on_frame(f);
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

// MinHook's instruction boundaries of one trampoline (offsets in the original code and in the trampoline;
// the last entry is the jump back). A call that a hook at a call site relocated into the trampoline returns
// into trampoline memory.
struct TrampMap {
    uint64_t tramp, target;
    uint32_t n;
    uint8_t old_ip[8], new_ip[8];
};
static std::vector<TrampMap>* volatile g_tramps = new std::vector<TrampMap>();  // sorted by tramp; replaced whole

// The trampoline layout does not depend on its address, so MinHook's own builder run on a scratch buffer
// gives the boundaries of the trampoline MH_CreateHook made.
static TrampMap tramp_map(void* target, void* tramp) {
    alignas(16) static uint8_t scratch[64];
    TRAMPOLINE ct{};
    ct.pTarget = target;
    ct.pDetour = scratch;
    ct.pTrampoline = scratch;
    if (!CreateTrampolineFunction(&ct)) fatal("trampoline layout of %p", target);
    TrampMap m{(uint64_t)tramp, (uint64_t)target, ct.nIP, {}, {}};
    memcpy(m.old_ip, ct.oldIPs, sizeof m.old_ip);
    memcpy(m.new_ip, ct.newIPs, sizeof m.new_ip);
    return m;
}

// A return address inside a trampoline becomes the original instruction after the relocated call.
static uint64_t untrampoline(uint64_t ret) {
    const std::vector<TrampMap>& v = *g_tramps;
    auto it = std::upper_bound(v.begin(), v.end(), ret, [](uint64_t r, const TrampMap& m) { return r < m.tramp; });
    if (it == v.begin()) return ret;
    const TrampMap& m = *--it;
    uint64_t off = ret - m.tramp;
    if (off > m.new_ip[m.n - 1]) return ret;
    uint32_t i = 0;
    while (m.new_ip[i] < off) i++;
    return m.target + m.old_ip[i];
}

// A function reached by a tail jump from a hooked function with post dumps returns to ts_exit; its real
// return address is the one saved by that function's pending entry (or further down for chained tail jumps),
// so filtering does not depend on which other functions are hooked.
static uint64_t real_ret(uint64_t ret) {
    if (ret != (uint64_t)&ts_exit) return untrampoline(ret);
    Shadow* s = shadow();
    for (int i = s->n - 1; i >= 0; i--)
        if (s->e[i].ret != (uint64_t)&ts_exit) return untrampoline(s->e[i].ret);
    fatal("return address ts_exit without a pending hooked call");
}

static bool from_callers(const Hook* h, uint64_t ret) {
    if (h->callers.empty()) return true;
    uint64_t rva = ret - g_image_base;
    for (auto& [lo, hi] : h->callers)
        if (rva >= lo && rva < hi) return true;
    return false;
}

static void frame_hook_tick(const Hook* h, const Ctx* c) {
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

// spec 'copy': size bytes from src to dst inside the game, skipped when either side is not mapped.
static void copy_on_call(const Hook::Copy& k, const Ctx& c) {
    uint8_t buf[64];
    uint64_t dst, src;
    SIZE_T put = 0;
    if (eval_expr(*k.dst, c, c, &dst) && eval_expr(*k.src, c, c, &src) && read_memory(src, buf, k.size) && readable(dst, k.size))
        WriteProcessMemory(GetCurrentProcess(), (void*)dst, buf, k.size, &put);
}

// `first` is the first hook installed at this address; the others at the same address follow via `next`.
extern "C" void* ts_on_pre(Hook* first, Ctx* c) {
    uint64_t* ret = (uint64_t*)c->gpr[4];
    Pending* p = nullptr;
    for (Hook* h = first; h; h = h->next) {
        if (h->frame) frame_hook_tick(h, c);
    }
    uint64_t caller = real_ret(*ret);
    for (Hook* h = first; h; h = h->next) {
        if (!from_callers(h, caller)) continue;
        if (h->watch_expr) watch_on_call(h, *c);
        for (const Hook::Copy& k : h->copies) copy_on_call(k, *c);
        uint64_t seq = (uint64_t)InterlockedIncrement64(&h->calls);
        if (!rec_active() || !recorded_within(h) || !take_slot(h) || !owned_call(h, *c)) continue;
        rec_call(*h, 0, seq, *c, *c);
        if (!has_post(h)) continue;
        if (!p) {
            Shadow* s = shadow();
            if (s->n == 256) fatal("shadow stack overflow in hook %s", h->name.c_str());
            p = &s->e[s->n++];
            p->n = 0;
            p->entry = *c;
            p->ret = *ret;
            if (p->saved) p->saved->clear();
        }
        p->hook[p->n] = h;
        p->seq[p->n++] = seq;
        for (const Dump& d : h->dumps) {
            if (!d.entry_addr) continue;
            if (!p->saved) p->saved = new std::vector<SavedAddress>();
            uint64_t addr = 0;
            bool ok = eval_expr(*d.expr, *c, *c, &addr);
            p->saved->push_back({d.id, ok, addr});
        }
    }
    if (p) *ret = (uint64_t)&ts_exit;
    return first->trampoline;
}

extern "C" uint64_t ts_on_post(Ctx* c) {
    Shadow* s = shadow();
    if (s->n == 0) fatal("shadow stack underflow");
    Pending& p = s->e[--s->n];
    if (rec_active())
        for (int i = 0; i < p.n; i++) rec_call(*p.hook[i], 1, p.seq[i], *c, p.entry, p.saved);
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
//   within <parent>                record only within a recorded parent call, on the same thread (parent has post)
//   callers <lo>-<hi> ...           count and record only calls whose return address RVA is in one of the ranges
//   watch <expr> <len>              hardware write watchpoint on <expr> at the hook's first call (watch.cpp)
// Up to kMaxPerAddress hooks (different names) can share an address; each keeps its own dumps, counters and filters.
int load_spec(const std::string& path) {
    static bool inited = false;
    if (!inited) {
        InitializeCriticalSection(&g_hooks_cs);
        InitializeCriticalSection(&g_owner_cs);
        g_tls = TlsAlloc();
        inited = true;
    }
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
        } else if (w == "keep") {
            if (fresh.empty()) fatal("%s:%d: keep before hook", path.c_str(), lineno);
            std::string name, expr, extra;
            uint32_t budget = 0;
            if (!(ls >> name >> expr >> budget) || (ls >> extra) || !budget || budget > 65535)
                fatal("%s:%d: expected keep <owner> <expr> <budget1..65535>", path.c_str(), lineno);
            auto* o = owner_named(name);
            if (o->budget && o->budget != budget) fatal("%s:%d: conflicting owner budget", path.c_str(), lineno);
            o->budget = budget;
            fresh.back()->keep.push_back({o, parse_expr(expr)});
        } else if (w == "when") {
            if (fresh.empty()) fatal("%s:%d: when before hook", path.c_str(), lineno);
            std::string expr, in, name, extra;
            if (!(ls >> expr >> in >> name) || in != "in" || (ls >> extra) || fresh.back()->owner)
                fatal("%s:%d: expected when <expr> in <owner>", path.c_str(), lineno);
            fresh.back()->owner = owner_named(name);
            fresh.back()->owner_expr = parse_expr(expr);
        } else if (w == "within") {
            if (fresh.empty()) fatal("%s:%d: within before any hook", path.c_str(), lineno);
            std::string parent, extra;
            if (!(ls >> parent) || (ls >> extra)) fatal("%s:%d: expected within <parent>", path.c_str(), lineno);
            fresh.back()->within_name = parent;
        } else if (w == "watch") {
            if (fresh.empty()) fatal("%s:%d: watch before any hook", path.c_str(), lineno);
            std::string expr, len;
            if (!(ls >> expr >> len)) fatal("%s:%d: expected watch <expr> <len>", path.c_str(), lineno);
            fresh.back()->watch_expr = parse_expr(expr);
            watch_set(fresh.back(), (uint32_t)strtoul(len.c_str(), nullptr, 0));
        } else if (w == "copy") {
            if (fresh.empty()) fatal("%s:%d: copy before any hook", path.c_str(), lineno);
            std::string dst, src, extra;
            uint32_t size = 0;
            if (!(ls >> dst >> src >> size) || (ls >> extra) || !size || size > 64)
                fatal("%s:%d: expected copy <dst expr> <src expr> <size 1..64>", path.c_str(), lineno);
            fresh.back()->copies.push_back({parse_expr(dst), parse_expr(src), size});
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
                std::string address;
                d.stride = 1;
                for (size_t i = 1; i + 1 < tok.size(); i++) {
                    const auto& t = tok[i];
                    if (t.compare(0, 6, "count:") == 0) {
                        auto split = t.find_last_of(':');
                        if (split <= 6 || d.size_expr) fatal("%s:%d: invalid dynamic count", path.c_str(), lineno);
                        d.size_expr = parse_expr(t.substr(6, split - 6));
                        d.stride = uint32_t(strtoul(t.c_str() + split + 1, nullptr, 0));
                    } else if (t.compare(0, 6, "bytes:") == 0) {
                        if (d.size_expr) fatal("%s:%d: duplicate dynamic extent", path.c_str(), lineno);
                        d.size_expr = parse_expr(t.substr(6));
                    } else if (t.compare(0, 9, "capacity:") == 0) {
                        if (d.capacity_expr) fatal("%s:%d: duplicate capacity", path.c_str(), lineno);
                        d.capacity_expr = parse_expr(t.substr(9));
                    } else address += (address.empty() ? "" : " ") + t;
                    d.expr_text += (d.expr_text.empty() ? "" : " ") + t;
                }
                if (!d.stride || (d.capacity_expr && !d.size_expr))
                    fatal("%s:%d: invalid dynamic extent/capacity", path.c_str(), lineno);
                if (address.compare(0, 4, "reg:") == 0) {
                    d.kind = 2;
                    d.regs = parse_reg_list(address);
                    uint32_t total = 0;
                    for (auto& r : d.regs) total += r.second;
                    if (w == "dt" || d.size_expr || total != d.size)
                        fatal("%s:%d: register list is %u bytes, size says %u", path.c_str(), lineno, total, d.size);
                } else {
                    d.entry_addr = address.compare(0, 6, "entry:") == 0;
                    if (d.entry_addr && w != "post")
                        fatal("%s:%d: entry: address requires a post dump", path.c_str(), lineno);
                    d.expr = parse_expr(d.entry_addr ? address.substr(6) : address);
                }
                if (w == "dt") {
                    if (!h->frame || d.size > 64 || d.size_expr) fatal("%s:%d: dt needs a frame hook and size <= 64", path.c_str(), lineno);
                    h->dt_dump = (int)h->dumps.size();
                }
            }
            h->dumps.push_back(d);
        } else {
            fatal("%s:%d: unknown directive %s", path.c_str(), lineno, w.c_str());
        }
    }
    for (Hook* h : fresh)
        if (h->owner && !h->owner->budget) fatal("%s: owner %s has no keep producer", path.c_str(), h->owner->name.c_str());
    EnterCriticalSection(&g_hooks_cs);
    for (Hook* h : fresh) {
        if (h->within_name.empty()) continue;
        for (Hook* p : fresh)
            if (p->name == h->within_name) h->within = p;
        for (Hook* p : g_hooks)
            if (p->name == h->within_name) h->within = p;
        if (!h->within || !has_post(h->within))
            fatal("hook %s: within parent %s must exist and have post dumps", h->name.c_str(), h->within_name.c_str());
        if (h->within->rva == h->rva)
            fatal("hook %s: within parent must have a different RVA", h->name.c_str());
    }
    for (Hook* h : fresh) {
        size_t depth = 0;
        for (Hook* p = h; p; p = p->within)
            if (++depth > fresh.size() + g_hooks.size()) fatal("hook %s: cyclic within parents", h->name.c_str());
    }
    std::vector<Hook*> detoured;
    for (Hook* h : fresh) {
        Hook* first = nullptr;
        int at_address = 0;
        for (Hook* o : g_hooks) {
            if (o->name == h->name) fatal("hook %s already installed", h->name.c_str());
            if (o->rva == h->rva) {
                if (!first) first = o;
                if (o->frame && h->frame) fatal("two frame hooks at rva %llx (%s, %s)", h->rva, o->name.c_str(), h->name.c_str());
                at_address++;
            }
        }
        if (at_address == kMaxPerAddress) fatal("more than %d hooks at rva %llx", kMaxPerAddress, h->rva);
        h->id = g_next_id++;
        h->target = (void*)(g_image_base + h->rva);
        if (first) {
            h->trampoline = first->trampoline;
            Hook* last = first;
            while (last->next) last = last->next;
            MemoryBarrier();
            last->next = h;
        } else {
            if (MH_CreateHook(h->target, make_thunk(h), &h->trampoline) != MH_OK)
                fatal("MH_CreateHook failed for %s at rva %llx", h->name.c_str(), h->rva);
            detoured.push_back(h);
        }
        g_hooks.push_back(h);
        rec_hookdef(*h);
    }
    auto* tramps = new std::vector<TrampMap>(*g_tramps);
    for (Hook* h : detoured) tramps->push_back(tramp_map(h->target, h->trampoline));
    std::sort(tramps->begin(), tramps->end(), [](const TrampMap& a, const TrampMap& b) { return a.tramp < b.tramp; });
    MemoryBarrier();
    g_tramps = tramps;
    for (Hook* h : detoured)
        if (MH_EnableHook(h->target) != MH_OK) fatal("MH_EnableHook failed for %s", h->name.c_str());
    for (Hook* h : fresh)
        log("hooked %s at rva 0x%llx (%zu dumps%s%s)", h->name.c_str(), h->rva, h->dumps.size(), h->frame ? ", frame" : "",
            h->callers.empty() ? "" : ", caller filter");
    LeaveCriticalSection(&g_hooks_cs);
    return (int)fresh.size();
}

std::vector<Hook*> hooks_snapshot() {
    EnterCriticalSection(&g_hooks_cs);
    auto v = g_hooks;
    LeaveCriticalSection(&g_hooks_cs);
    return v;
}
