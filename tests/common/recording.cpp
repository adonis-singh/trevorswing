#include "recording.h"

#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <regex>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include "tse/simd.h"

namespace ts {

[[noreturn]] static void die(const std::string& msg) {
  std::fprintf(stderr, "recording: %s\n", msg.c_str());
  std::abort();
}

namespace {
struct Cursor {
  const uint8_t* p;
  size_t n, o = 0;
  template <class T>
  T get() {
    if (o + sizeof(T) > n) die("truncated record");
    T v;
    std::memcpy(&v, p + o, sizeof(T));
    o += sizeof(T);
    return v;
  }
  std::string str() {
    auto len = get<uint16_t>();
    if (o + len > n) die("truncated string");
    std::string s(reinterpret_cast<const char*>(p + o), len);
    o += len;
    return s;
  }
  std::vector<uint8_t> bytes(size_t len) {
    if (o + len > n) die("truncated bytes");
    std::vector<uint8_t> v(p + o, p + o + len);
    o += len;
    return v;
  }
  std::span<const uint8_t> view(size_t len) {
    if (o + len > n) die("truncated bytes");
    std::span<const uint8_t> v(p + o, len);
    o += len;
    return v;
  }
};

// Read-only map of a file. The pages are page cache, not process memory, so a session of several GB costs only the
// record index; dump bytes are read in place.
struct Mapped {
  const uint8_t* p = nullptr;
  size_t n = 0;
  explicit Mapped(const std::string& path) {
    int fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) die("cannot open " + path);
    struct stat st;
    if (fstat(fd, &st) != 0) die("cannot stat " + path);
    n = size_t(st.st_size);
    if (n) {
      void* m = mmap(nullptr, n, PROT_READ, MAP_PRIVATE, fd, 0);
      if (m == MAP_FAILED) die("cannot map " + path);
      madvise(m, n, MADV_SEQUENTIAL);
      p = static_cast<const uint8_t*>(m);
    }
    close(fd);
  }
  ~Mapped() {
    if (p) munmap(const_cast<uint8_t*>(p), n);
  }
  Mapped(const Mapped&) = delete;
  Mapped& operator=(const Mapped&) = delete;
};
}  // namespace

double Frame::dt_f64() const {
  if (dt.size() != 8) die("frame has no f64 dt");
  double d;
  std::memcpy(&d, dt.data(), 8);
  return d;
}

Recording Recording::load(const std::string& dir, const std::set<std::string>& keep) {
  auto m = std::make_shared<const Mapped>(dir + "/rec.bin");
  const std::span<const uint8_t> b(m->p, m->n);
  if (b.size() < 32 || std::memcmp(b.data(), "TSREC001", 8) != 0) die("bad magic in " + dir);
  Recording r;
  r.path = dir;
  r.map = m;
  std::memcpy(&r.image_base, &b[8], 8);
  std::memcpy(&r.qpc_freq, &b[16], 8);
  std::memcpy(&r.qpc_start, &b[24], 8);
  auto walk = [&](auto&& fn) {
    size_t o = 32;
    while (o + 8 <= b.size()) {
      uint32_t type, len;
      std::memcpy(&type, &b[o], 4);
      std::memcpy(&len, &b[o + 4], 4);
      o += 8;
      if (o + len > b.size()) break;  // truncated tail of a recording still being written
      fn(type, Cursor{&b[o], len});
      o += len;
    }
  };
  // First pass: hook definitions, and the kept records' and dumps' counts, so both are allocated once.
  std::set<uint32_t> skip;
  size_t nrec = 0, ndump = 0;
  walk([&](uint32_t type, Cursor c) {
    if (type == 3) {
      if (skip.count(c.get<uint32_t>())) return;
      c.o = 36;  // the dump count after hook, phase, pad, tid, seq, frame, qpc
      nrec++;
      ndump += c.get<uint16_t>();
    } else if (type == 1) {
      HookDef h;
      h.id = c.get<uint32_t>();
      h.rva = c.get<uint64_t>();
      h.frame = c.get<uint8_t>() != 0;
      h.name = c.str();
      auto nd = c.get<uint16_t>();
      for (int i = 0; i < nd; i++) {
        DumpDef d;
        d.id = c.get<uint16_t>();
        d.phase = c.get<uint8_t>();
        d.kind = c.get<uint8_t>();
        d.size = c.get<uint32_t>();
        d.label = c.str();
        d.expr = c.str();
        h.dumps.push_back(d);
      }
      if (!keep.empty() && !keep.count(h.name)) skip.insert(h.id);
      r.hooks[h.id] = h;
    } else if (type < 1 || type > 4) {
      die("unknown record type " + std::to_string(type) + " in " + dir);
    }
  });
  r.records.reserve(nrec);
  r.dumps.reserve(ndump);
  walk([&](uint32_t type, Cursor c) {
    switch (type) {
      case 2: {
        Frame fr;
        fr.index = c.get<uint64_t>();
        fr.qpc = c.get<uint64_t>();
        fr.dt = c.bytes(c.get<uint32_t>());
        r.frames.push_back(std::move(fr));
        break;
      }
      case 3: {
        CallRecord cr;
        cr.hook = c.get<uint32_t>();
        if (skip.count(cr.hook)) break;
        cr.phase = c.get<uint8_t>();
        c.get<uint8_t>();
        c.get<uint16_t>();
        cr.tid = c.get<uint32_t>();
        cr.seq = c.get<uint64_t>();
        cr.frame = c.get<uint64_t>();
        cr.qpc = c.get<uint64_t>();
        auto nd = c.get<uint16_t>();
        const size_t first = r.dumps.size();
        for (int i = 0; i < nd; i++) {
          Dump d;
          d.id = c.get<uint16_t>();
          d.ok = c.get<uint8_t>() != 0;
          d.kind = c.get<uint8_t>();
          auto dl = c.get<uint32_t>();
          d.addr = c.get<uint64_t>();
          d.data = c.view(dl);
          r.dumps.push_back(d);
        }
        cr.dumps = std::span<const Dump>(r.dumps.data() + first, nd);
        r.records.push_back(cr);
        break;
      }
      case 4: {
        Pad p;
        p.frame = c.get<uint64_t>();
        p.source = c.get<uint32_t>();
        p.buttons = c.get<uint16_t>();
        p.lt = c.get<uint8_t>();
        p.rt = c.get<uint8_t>();
        p.lx = c.get<int16_t>();
        p.ly = c.get<int16_t>();
        p.rx = c.get<int16_t>();
        p.ry = c.get<int16_t>();
        p.polls_prev_frame = c.get<uint32_t>();
        r.pads.push_back(p);
        break;
      }
    }
  });
  return r;
}

const HookDef* Recording::hook_by_name(const std::string& name) const {
  for (auto& [id, h] : hooks)
    if (h.name == name) return &h;
  return nullptr;
}

std::vector<Call> Recording::calls(const std::string& hook_name) const {
  const HookDef* h = hook_by_name(hook_name);
  if (!h) die("no hook named " + hook_name + " in " + path);
  std::map<uint64_t, Call> by_seq;
  for (auto& cr : records) {
    if (cr.hook != h->id) continue;
    auto& call = by_seq.try_emplace(cr.seq, Call{h, cr.seq, cr.frame, nullptr, nullptr}).first->second;
    (cr.phase == 0 ? call.pre : call.post) = &cr;
  }
  bool needs_pre = false, needs_post = false;
  for (auto& d : h->dumps) (d.phase == 0 ? needs_pre : needs_post) = true;
  std::vector<Call> out;
  for (auto& [seq, call] : by_seq)
    if ((call.pre || !needs_pre) && (call.post || !needs_post)) out.push_back(call);
  return out;
}

const Frame& Recording::frame(uint64_t index) const {
  for (auto& f : frames)
    if (f.index == index) return f;
  die("no frame " + std::to_string(index) + " in " + path);
}

static std::span<const uint8_t> find_dump(const Call& c, const CallRecord* cr, int phase, const std::string& label) {
  if (!cr) die("call has no record for phase " + std::to_string(phase));
  for (auto& def : c.hook->dumps) {
    if (def.phase != phase || def.label != label) continue;
    for (auto& d : cr->dumps) {
      if (d.id != def.id) continue;
      if (!d.ok) die("dump " + label + " unreadable at frame " + std::to_string(c.frame));
      return d.data;
    }
  }
  die("hook " + c.hook->name + " has no " + (phase ? "post" : "pre") + " dump " + label);
}

std::span<const uint8_t> Call::pre_dump(const std::string& label) const { return find_dump(*this, pre, 0, label); }
std::span<const uint8_t> Call::post_dump(const std::string& label) const { return find_dump(*this, post, 1, label); }

static const Regs& find_regs(const Call& c, const CallRecord* cr, int phase) {
  if (!cr) die("call has no record for phase " + std::to_string(phase));
  for (auto& def : c.hook->dumps) {
    if (def.phase != phase || def.kind != 1) continue;
    for (auto& d : cr->dumps)
      if (d.id == def.id) return *reinterpret_cast<const Regs*>(d.data.data());
  }
  die("hook " + c.hook->name + " has no register dump for this phase");
}

const Regs& Call::pre_regs() const { return find_regs(*this, pre, 0); }
const Regs& Call::post_regs() const { return find_regs(*this, post, 1); }

std::vector<std::string> testset(const std::string& recordings_dir, const std::string& testset_file) {
  std::ifstream f(testset_file);
  if (!f) die("cannot open test set " + testset_file);
  std::vector<std::string> out;
  std::string line;
  while (std::getline(f, line)) {
    auto hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r')) line.pop_back();
    if (!line.empty()) out.push_back(recordings_dir + "/" + line);
  }
  if (out.empty()) die("test set " + testset_file + " is empty");
  return out;
}

std::string session_hero(const std::string& session_dir) {
  std::ifstream f(session_dir + "/session.json");
  const std::string json((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  std::smatch m;
  if (!std::regex_search(json, m, std::regex("\"hero\": \"(\\w+)\""))) die(session_dir + "/session.json has no hero");
  return m[1];
}

void set_game_mxcsr() { simd::setcsr(simd::getcsr() | 0x8040); }

bool Checker::eq_f32(float got, float want, const char* what, uint64_t frame) {
  uint32_t g, w;
  std::memcpy(&g, &got, 4);
  std::memcpy(&w, &want, 4);
  return eq_u32(g, w, what, frame);
}

bool Checker::eq_u32(uint32_t got, uint32_t want, const char* what, uint64_t frame) {
  checked++;
  if (got == want) return true;
  if (failed++ < 20) {
    float gf, wf;
    std::memcpy(&gf, &got, 4);
    std::memcpy(&wf, &want, 4);
    std::fprintf(stderr, "[%s] frame %llu %s: got %08x (%.9g) want %08x (%.9g)\n", name.c_str(),
                 (unsigned long long)frame, what, got, gf, want, wf);
  }
  return false;
}

bool Checker::eq_bytes(std::span<const uint8_t> got, std::span<const uint8_t> want, const char* what, uint64_t frame) {
  checked++;
  if (got.size() == want.size() && std::memcmp(got.data(), want.data(), got.size()) == 0) return true;
  if (failed++ < 20) {
    size_t i = 0;
    while (i < got.size() && i < want.size() && got[i] == want[i]) i++;
    std::fprintf(stderr, "[%s] frame %llu %s: first difference at byte 0x%zx (sizes %zu/%zu)\n", name.c_str(),
                 (unsigned long long)frame, what, i, got.size(), want.size());
  }
  return false;
}

int Checker::report() const {
  std::printf("%s: %llu checks, %llu mismatches -> %s\n", name.c_str(), (unsigned long long)checked,
              (unsigned long long)failed, failed == 0 && checked > 0 ? "PASS" : "FAIL");
  return failed == 0 && checked > 0 ? 0 : 1;
}

}  // namespace ts
