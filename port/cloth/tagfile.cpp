#include "msm2/havok_tagfile.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

namespace msm2::havok {

namespace {

[[noreturn]] void Fail(const char* what, uint64_t detail) {
  std::fprintf(stderr, "havok tagfile: %s %#llx\n", what, (unsigned long long)detail);
  std::abort();
}

uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

template <class T>
T Le(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}

// Packed integer: 0xxxxxxx; 10xxxxxx +1 byte (14 bits); 110xxxxx +2 (21 bits); 11100xxx +3 (27 bits);
// 11101xxx +4 (35 bits); 11110xxx +7 (59 bits). Big-endian.
struct Reader {
  const uint8_t* p;
  const uint8_t* end;
  uint64_t next() {
    if (p >= end) Fail("packed int past the chunk end", 0);
    const uint8_t f = *p;
    int n;
    uint64_t mask;
    if (!(f & 0x80)) n = 1, mask = 0x7f;
    else if ((f >> 3) <= 0x17) n = 2, mask = 0x3fff;
    else if ((f >> 3) <= 0x1b) n = 3, mask = 0x1fffff;
    else if ((f >> 3) == 0x1c) n = 4, mask = 0x7ffffff;
    else if ((f >> 3) == 0x1d) n = 5, mask = 0x7ffffffffull;
    else if ((f >> 3) == 0x1e) n = 8, mask = 0x7ffffffffffffffull;
    else Fail("packed int prefix", f);
    uint64_t v = 0;
    for (int i = 0; i < n; i++) v = v << 8 | p[i];
    p += n;
    return v & mask;
  }
  uint32_t u32() { return uint32_t(next()); }
};

struct Chunk {
  const uint8_t* body;
  uint32_t size;
};

void Walk(const uint8_t* p, const uint8_t* end, std::map<std::string, Chunk>& out) {
  while (p < end) {
    const uint32_t size = Be32(p) & 0x3fffffff;
    if (size < 8 || p + size > end) Fail("chunk size", size);
    std::string tag(reinterpret_cast<const char*>(p + 4), 4);
    out[tag] = {p + 8, size - 8};
    if (tag == "TAG0" || tag == "TYPE" || tag == "INDX") Walk(p + 8, p + size, out);
    p += size;
  }
}

std::vector<std::string> Strings(const Chunk& c) {
  std::vector<std::string> s;
  const char* p = reinterpret_cast<const char*>(c.body);
  const char* e = p + c.size;
  while (p < e) {
    const size_t n = strnlen(p, size_t(e - p));
    s.emplace_back(p, n);
    p += n + 1;
  }
  return s;
}

// Address space for the DATA chunk on a 4 GB boundary: POSIX, or Win32 for the GTA plugin DLL.
#ifdef _WIN32
uint8_t* Reserve(size_t bytes) {
  void* p = VirtualAlloc(nullptr, bytes, MEM_RESERVE, PAGE_NOACCESS);
  if (!p) Fail("reserve", bytes);
  return static_cast<uint8_t*>(p);
}
void Commit(uint8_t* p, size_t bytes) {
  if (!VirtualAlloc(p, bytes, MEM_COMMIT, PAGE_READWRITE)) Fail("commit", bytes);
}
void Release(uint8_t* p, size_t) { VirtualFree(p, 0, MEM_RELEASE); }
#else
uint8_t* Reserve(size_t bytes) {
  void* p = mmap(nullptr, bytes, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
  if (p == MAP_FAILED) Fail("reserve", bytes);
  return static_cast<uint8_t*>(p);
}
void Commit(uint8_t* p, size_t bytes) {
  if (mprotect(p, bytes, PROT_READ | PROT_WRITE)) Fail("commit", bytes);
}
void Release(uint8_t* p, size_t bytes) { munmap(p, bytes); }
#endif

}  // namespace

Tagfile::~Tagfile() { Release(reservation_, reserved_); }

Tagfile::Tagfile(std::span<const uint8_t> file) {
  std::map<std::string, Chunk> c;
  Walk(file.data(), file.data() + file.size(), c);
  for (const char* t : {"TAG0", "SDKV", "DATA", "TST1", "TNA1", "FST1", "TBDY", "ITEM", "PTCH"})
    if (!c.count(t)) Fail("missing chunk", Be32(reinterpret_cast<const uint8_t*>(t)));
  if (std::memcmp(c["SDKV"].body, "20200200", 8) != 0) Fail("SDK version", Be32(c["SDKV"].body));

  reserved_ = c["DATA"].size + kDataAlign;
  reservation_ = Reserve(reserved_);
  data_ = reservation_ + (kDataAlign - reinterpret_cast<uintptr_t>(reservation_) % kDataAlign) % kDataAlign;
  Commit(data_, c["DATA"].size);
  std::memcpy(data_, c["DATA"].body, c["DATA"].size);

  const auto names = Strings(c["TST1"]), fieldNames = Strings(c["FST1"]);
  auto name = [](const std::vector<std::string>& s, uint64_t i) -> const std::string& {
    if (i >= s.size()) Fail("string index", i);
    return s[i];
  };
  Reader r{c["TNA1"].body, c["TNA1"].body + c["TNA1"].size};
  types_.resize(r.u32());
  for (size_t i = 1; i < types_.size(); i++) {
    types_[i].name = name(names, r.next());
    for (uint32_t n = r.u32(); n; n--) {
      const std::string& tn = name(names, r.next());
      types_[i].templ.emplace_back(tn, r.u32());
    }
  }
  r = {c["TBDY"].body, c["TBDY"].body + c["TBDY"].size};
  while (r.p < r.end) {
    const uint32_t ti = r.u32();
    if (!ti) continue;
    if (ti >= types_.size()) Fail("body type index", ti);
    Type& t = types_[ti];
    t.parent = r.u32();
    const uint32_t opt = r.u32();
    if (opt & ~0xffu) Fail("body optionals", opt);
    if (opt & 0x01) t.format = r.u32();
    if (opt & 0x02) t.subtype = r.u32();
    if (opt & 0x04) t.version = r.u32();
    if (opt & 0x08) t.size = r.u32(), t.align = r.u32();
    if (opt & 0x10) t.flags = r.u32();
    if (opt & 0x20)
      for (uint32_t n = r.u32() & 0xffff; n; n--) {
        Field f;
        f.name = name(fieldNames, r.next());
        f.flags = r.u32();
        if (f.flags & 0x80) r.next();
        f.offset = r.u32();
        f.type = r.u32();
        t.fields.push_back(std::move(f));
      }
    if (opt & 0x40)
      for (uint32_t n = r.u32(); n; n--) r.next(), r.next();
    if (opt & 0x80) r.next();
  }

  const Chunk& ic = c["ITEM"];
  for (uint32_t o = 0; o + 12 <= ic.size; o += 12) {
    const uint32_t ft = Le<uint32_t>(ic.body + o);
    items_.push_back({ft & 0xffffff, ft >> 24, Le<uint32_t>(ic.body + o + 4), Le<uint32_t>(ic.body + o + 8)});
  }
  // A patched hkArray {data, i32 size, i32 capacityAndFlags} gets the item's count as size and capacity, with
  // DONT_DEALLOCATE (0x80000000): the storage is the file's.
  const Chunk& pc = c["PTCH"];
  for (uint32_t o = 0; o + 8 <= pc.size;) {
    const uint32_t pt = Le<uint32_t>(pc.body + o), n = Le<uint32_t>(pc.body + o + 4);
    if (pt >= types_.size()) Fail("patch type index", pt);
    const bool array = types_[pt].name == "hkArray";
    for (uint32_t k = 0; k < n; k++) {
      const uint32_t at = Le<uint32_t>(pc.body + o + 8 + 4 * k);
      if (at + (array ? 16 : 8) > c["DATA"].size) Fail("patch offset", at);
      const uint64_t index = Le<uint64_t>(data_ + at);
      if (index >= items_.size()) Fail("patched item index", index);
      const uint64_t addr = index ? reinterpret_cast<uint64_t>(data_ + items_[index].offset) : 0;
      std::memcpy(data_ + at, &addr, 8);
      if (array) {
        const uint32_t count = index ? items_[index].count : 0, cap = count | 0x80000000u;
        std::memcpy(data_ + at + 8, &count, 4);
        std::memcpy(data_ + at + 12, &cap, 4);
      }
    }
    o += 8 + 4 * n;
  }
}

std::string Tagfile::typeName(uint32_t type) const {
  if (!type) return "-";
  const Type& t = types_[type];
  if (t.templ.empty()) return t.name;
  std::string s = t.name + "<";
  for (size_t i = 0; i < t.templ.size(); i++) {
    if (i) s += ",";
    s += t.templ[i].first[0] == 't' ? typeName(t.templ[i].second) : std::to_string(t.templ[i].second);
  }
  return s + ">";
}

bool Tagfile::derives(uint32_t type, std::string_view base) const {
  for (; type; type = types_[type].parent)
    if (types_[type].name == base) return true;
  return false;
}

uint8_t* Tagfile::object(std::string_view type) {
  for (const Item& it : items_)
    if (it.flags == 0x10 && types_[it.type].name == type) return data_ + it.offset;
  Fail("no object of the type", type.size());
}

}  // namespace msm2::havok
