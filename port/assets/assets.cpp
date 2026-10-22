#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <list>
#include <map>
#include <mutex>
#include <type_traits>

#include "gdeflate.h"
#include "msm2/assets.h"

namespace msm2::assets {

namespace {

[[noreturn]] void Fail(const char* what, std::string_view detail) {
  std::fprintf(stderr, "msm2 assets: %s %.*s\n", what, int(detail.size()), detail.data());
  std::abort();
}

template <class T>
T Get(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}

std::string Normalize(std::string_view path) {
  std::string s;
  for (char c : path) {
    c = c == '\\' ? '/' : char(c >= 'A' && c <= 'Z' ? c + 32 : c);
    if (c == '/' && !s.empty() && s.back() == '/') continue;
    s += c;
  }
  return s;
}

std::vector<uint8_t> ReadFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) Fail("cannot open", path);
  std::vector<uint8_t> b(size_t(f.tellg()));
  f.seekg(0);
  if (!f.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()))) Fail("short read", path);
  return b;
}

// LZ4 block format (no frame): token, literals, 16-bit match offset, match length + 4.
void Lz4Block(const uint8_t* s, size_t n, uint8_t* dst, size_t out) {
  const uint8_t* se = s + n;
  uint8_t* d = dst;
  uint8_t* de = dst + out;
  auto length = [&](size_t v) {
    if (v == 15)
      for (uint8_t b = 255; b == 255;) v += b = *s++;
    return v;
  };
  for (;;) {
    uint8_t tok = *s++;
    size_t lit = length(tok >> 4);
    if (size_t(de - d) < lit || size_t(se - s) < lit) Fail("lz4 literal overrun", "");
    std::memcpy(d, s, lit);
    d += lit;
    s += lit;
    if (s == se) break;
    size_t off = size_t(s[0]) | size_t(s[1]) << 8;
    s += 2;
    size_t len = length(tok & 15) + 4;
    if (off == 0 || off > size_t(d - dst) || size_t(de - d) < len) Fail("lz4 bad match", "");
    for (const uint8_t* m = d - off; len--;) *d++ = *m++;
  }
  if (d != de) Fail("lz4 size mismatch", "");
}

}  // namespace

void DecodeDsarBlock(uint8_t type,const uint8_t* stored,size_t storedBytes,uint8_t* out,size_t outBytes) {
  if (type == 3) Lz4Block(stored, storedBytes, out, outBytes);
  else if (type == 2) GDeflate(stored, storedBytes, out, outBytes);
  else Fail("DSAR block type is neither LZ4 nor GDeflate", "");
}

uint64_t AssetId(std::string_view path) {
  static const auto table = [] {
    std::array<uint64_t, 256> t{};
    for (uint32_t i = 0; i < 256; ++i) {
      uint64_t c = i;
      for (int k = 0; k < 8; ++k) c = c & 1 ? c >> 1 ^ 0xC96C5795D7870F42ull : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  uint64_t v = 0xC96C5795D7870F42ull;
  for (unsigned char b : Normalize(path)) v = v >> 8 ^ table[(v ^ b) & 0xff];
  return v >> 2 | 1ull << 63;
}

struct Archives::BlockCache {
  using Key=std::pair<uint32_t,size_t>;
  struct Retained {Key key;std::shared_ptr<const std::vector<uint8_t>> data;};
  std::mutex mutex;
  Stats state{};
  std::list<Retained> recent;
  std::map<Key,std::list<Retained>::iterator> entries;
  explicit BlockCache(uint64_t bytes) {state.budgetBytes=bytes;}
  std::shared_ptr<const std::vector<uint8_t>> find(Key key) {
    const auto found=entries.find(key);
    if(found==entries.end())return {};
    recent.splice(recent.begin(),recent,found->second);++state.cacheHits;
    return found->second->data;
  }
  void retain(Key key,const std::shared_ptr<const std::vector<uint8_t>>& data) {
    const uint64_t bytes=data->capacity();
    ++state.blocksDecoded;state.decodedBytes+=data->size();
    state.largestBlockBytes=std::max(state.largestBlockBytes,bytes);
    if(bytes>state.budgetBytes||!state.budgetBytes)return;
    while(bytes>state.budgetBytes-state.retainedBytes) {
      const auto& oldest=recent.back();state.retainedBytes-=oldest.data->capacity();
      entries.erase(oldest.key);recent.pop_back();++state.evictedBlocks;
    }
    recent.push_front({key,data});
    try {entries.emplace(key,recent.begin());}catch(...) {recent.pop_front();throw;}
    state.retainedBytes+=bytes;state.peakRetainedBytes=std::max(state.peakRetainedBytes,state.retainedBytes);
  }
};

// A DSAR archive: 32-byte header (block count +8, header end +12), then 32-byte blocks {u64 real offset, u64 file
// offset, u32 real size, u32 stored size, u8 type (3 = LZ4, 2 = GDeflate)}. Archives without the DSAR magic are stored raw.
struct Archives::Archive {
  struct Block {
    uint64_t realOff, compOff;
    uint32_t realSize, compSize;
    uint8_t type, pad[7];
  };
  std::ifstream f;
  std::string path;
  std::vector<Block> blocks;
  uint32_t index;
  BlockCache& cache;

  Archive(std::string p,uint32_t archiveIndex,BlockCache& owner)
      : f(p, std::ios::binary), path(std::move(p)),index(archiveIndex),cache(owner) {
    if (!f) Fail("cannot open", path);
    uint8_t head[32];
    ReadRaw(0, head, 32);
    if (Get<uint32_t>(head) != 0x52415344) return;
    blocks.resize((Get<uint32_t>(head + 12) - 32) / sizeof(Block));
    ReadRaw(32, reinterpret_cast<uint8_t*>(blocks.data()), blocks.size() * sizeof(Block));
  }

  void ReadRaw(uint64_t off, uint8_t* out, size_t n) {
    f.seekg(std::streamoff(off));
    if (!f.read(reinterpret_cast<char*>(out), std::streamsize(n))) Fail("short read", path);
  }

  std::shared_ptr<const std::vector<uint8_t>> BlockData(size_t i) {
    if(auto retained=cache.find({index,i}))return retained;
    const Block& b = blocks[i];
    std::vector<uint8_t> comp(b.compSize);
    ReadRaw(b.compOff, comp.data(), comp.size());
    auto data=std::make_shared<std::vector<uint8_t>>(b.realSize);
    if (b.type == 3)
      Lz4Block(comp.data(), comp.size(), data->data(), data->size());
    else if (b.type == 2)
      GDeflate(comp.data(), comp.size(), data->data(), data->size());
    else
      Fail("DSAR block type is neither LZ4 nor GDeflate in", path);
    cache.retain({index,i},data);
    return data;
  }

  void Read(uint64_t off, uint8_t* out, size_t n) {
    if (blocks.empty()) return ReadRaw(off, out, n);
    auto it = std::upper_bound(blocks.begin(), blocks.end(), off, [](uint64_t o, const Block& b) { return o < b.realOff; });
    for (size_t i = size_t(it - blocks.begin()) - 1; n; ++i) {
      const auto data = BlockData(i);const auto& d=*data;
      size_t at = size_t(off - blocks[i].realOff);
      size_t take = std::min(n, d.size() - at);
      std::memcpy(out, d.data() + at, take);
      out += take;
      off += take;
      n -= take;
    }
  }
};

// toc: u32 magic 0x34E89035, u32 size, then a DAT1 with the sorted asset ids per span (0x506D7B8A), the entries
// (0x65BCF461: size, archive, offset, header), the spans (0xEDE8ADA9: start, count), the asset headers (0x654BDED9)
// and the archive names (0x398ABFF0, 66 bytes each, name in the first 40).
Archives::Archives(const std::string& gameDir) : Archives(gameDir,64ull*1024*1024) {}
Archives::Archives(const std::string& gameDir,uint64_t retainedBlockBytes)
    : dir_(gameDir),blockCache_(std::make_unique<BlockCache>(retainedBlockBytes)) {
  toc_ = ReadFile(dir_ + "/toc");
  if (Get<uint32_t>(toc_.data()) != 0x34E89035) Fail("bad toc magic in", dir_);
  toc_.erase(toc_.begin(), toc_.begin() + 8);
  Dat1 d(toc_);
  auto ids = d.Section(0x506D7B8A);
  ids_ = {reinterpret_cast<const uint64_t*>(ids.data()), ids.size() / 8};
  auto ent = d.Section(0x65BCF461);
  entries_ = {reinterpret_cast<const Entry*>(ent.data()), ent.size() / sizeof(Entry)};
  auto sp = d.Section(0xEDE8ADA9);
  spans_ = {reinterpret_cast<const std::array<uint32_t, 2>*>(sp.data()), sp.size() / 8};
  headers_ = d.Section(0x654BDED9).data();
  auto names = d.Section(0x398ABFF0);
  for (size_t o = 0; o + 66 <= names.size(); o += 66) {
    const char* n = reinterpret_cast<const char*>(names.data() + o);
    archiveNames_.push_back(Normalize(std::string_view(n, strnlen(n, 40))));
  }
  archives_.resize(archiveNames_.size());
}

Archives::~Archives() = default;
Archives::Stats Archives::stats() const {
  std::lock_guard lock(blockCache_->mutex);return blockCache_->state;
}

const Archives::Entry* Archives::Locate(uint64_t id, uint32_t nth) const {
  for (const auto& [start, count] : spans_) {
    auto seg = ids_.subspan(start, count);
    auto it = std::lower_bound(seg.begin(), seg.end(), id);
    if (it == seg.end() || *it != id) continue;
    if (nth-- == 0) return &entries_[start + size_t(it - seg.begin())];
  }
  return nullptr;
}

bool Archives::CanLoad(uint64_t id,int32_t flags,const ArchiveLanguageState& language,
                       ArchiveLookupServices& services) const {
  const ArchiveLookupTable table{spans_.data(),ids_.data(),entries_.data()};
  return CanLoadArchiveAsset(table,id,flags,language,services);
}

std::vector<uint8_t> Archives::Read(const Entry& e) const {
  // The archive streams and owning cache share one lock; an active decoded block
  // stays owned until its bytes have been copied into the extraction result.
  std::lock_guard lock(blockCache_->mutex);
  std::vector<uint8_t> out;
  if (e.header != -1) {
    const uint8_t* h = headers_ + e.header;
    out.assign(h, h + 8 + h[5] * 8 + Get<uint16_t>(h + 6));
  }
  size_t at = out.size();
  out.resize(at + e.size);
  auto& ar = archives_[e.archive];
  if (!ar) ar = std::make_unique<Archive>(dir_ + "/" + archiveNames_[e.archive],e.archive,*blockCache_);
  ar->Read(e.offset, out.data() + at, e.size);
  return out;
}

std::vector<uint8_t> Archives::Extract(std::string_view path, uint32_t nth) const {
  const Entry* e = Locate(AssetId(path), nth);
  if (!e) Fail("not in toc:", path);
  return Read(*e);
}

std::vector<uint8_t> Archives::Extract(uint64_t id, uint32_t nth) const {
  const Entry* e = Locate(id, nth);
  if (!e) {
    char hex[24];
    std::snprintf(hex, sizeof hex, "%016llx", static_cast<unsigned long long>(id));
    Fail("asset id not in toc:", hex);
  }
  return Read(*e);
}

Dag::Dag(const std::string& gameDir) : dag_(ReadFile(gameDir + "/dag")), str_(ReadFile(gameDir + "/dagstr")) {
  const Dat1 d(std::span<const uint8_t>(dag_).subspan(12)), s(std::span<const uint8_t>(str_).subspan(12));
  auto ints = [](std::span<const uint8_t> b) {
    return std::span<const int32_t>(reinterpret_cast<const int32_t*>(b.data()), b.size() / 4);
  };
  depIndex_ = ints(d.Section(0xF958372E));
  deps_ = ints(d.Section(0xBC91D1CC));
  auto offs = s.Section(0xD101A6CC);
  for (size_t o = 0; o + 4 <= offs.size(); o += 4) names_.emplace_back(s.String(Get<uint32_t>(offs.data() + o)));
  if (names_.size() != depIndex_.size()) Fail("dag names and dependency index differ in", gameDir);
  for (uint32_t i = 0; i < names_.size(); ++i) byName_.emplace_back(Normalize(names_[i]), i);
  std::sort(byName_.begin(), byName_.end());
}

std::vector<std::string> Dag::Dependencies(std::string_view path) const {
  const std::string key = Normalize(path);
  auto it = std::lower_bound(byName_.begin(), byName_.end(), key,
                             [](const std::pair<std::string, uint32_t>& e, const std::string& k) { return e.first < k; });
  if (it == byName_.end() || it->first != key) Fail("not in dag:", path);
  std::vector<std::string> out;
  for (int32_t j = depIndex_[it->second]; j >= 0 && deps_[size_t(j)] != -1; ++j) out.push_back(names_[size_t(deps_[size_t(j)])]);
  return out;
}

std::vector<std::string> Dag::WithPrefix(std::string_view prefix) const {
  const std::string key = Normalize(prefix);
  std::vector<std::string> out;
  auto it = std::lower_bound(byName_.begin(), byName_.end(), key,
                             [](const std::pair<std::string, uint32_t>& e, const std::string& k) { return e.first < k; });
  for (; it != byName_.end() && it->first.compare(0, key.size(), key) == 0; ++it) out.push_back(names_[it->second]);
  return out;
}

std::string Dag::PathOfId(uint64_t id, std::string_view prefix) const {
  for (const std::string& p : WithPrefix(prefix))
    if (AssetId(p) == id) return p;
  return {};
}

// DAT1: u32 magic, u32 type, u32 size, u16 section count, u16 n; then {u32 tag, u32 offset, u32 size} per section,
// n 8-byte entries, and the strings.
Dat1::Dat1(std::span<const uint8_t> a) : asset(a) {
  size_t at = 0;
  if (Get<uint32_t>(a.data()) != 0x44415431) at = 8 + a[5] * 8 + Get<uint16_t>(a.data() + 6);
  if (Get<uint32_t>(a.data() + at) != 0x44415431) Fail("no DAT1", "");
  base = a.data() + at;
  size = Get<uint32_t>(base + 8);
}

const uint8_t* FindSectionHeader(const void* dat1,uint32_t tag) {
  const auto* base=static_cast<const uint8_t*>(dat1);
  uint32_t count=Get<uint16_t>(base+12);
  if(!count)return nullptr;
  const uint8_t* middle=base+16+(count>>1)*12;
  for(;;) {
    const uint32_t found=Get<uint32_t>(middle);
    if(found>tag) {count>>=1;middle-=(count-(count>>1))*12;}
    else if(found<tag) {count=(count-1)>>1;middle+=((count>>1)+1)*12;}
    else return middle;
    if(!count)return nullptr;
  }
}
bool Dat1::Has(uint32_t tag) const {return FindSectionHeader(base,tag)!=nullptr;}

std::span<const uint8_t> Dat1::Find(uint32_t tag) const {
  if(const uint8_t* s=FindSectionHeader(base,tag))
    return {base+Get<uint32_t>(s+4),Get<uint32_t>(s+8)};
  return {};
}

std::span<const uint8_t> Dat1::Section(uint32_t tag) const {
  if (const auto s = Find(tag); s.data()) return s;
  char t[16];
  std::snprintf(t, sizeof t, "%08X", tag);
  Fail("no DAT1 section", t);
}

// Bytes of one mip of one layer, for the DXGI formats MSM2's textures use.
size_t MipBytes(uint32_t dxgi, uint32_t w, uint32_t h, std::string_view path) {
  const size_t blocks = size_t((w + 3) / 4) * ((h + 3) / 4);
  switch (dxgi) {
    case 71: case 72: case 80: return blocks * 8;              // BC1, BC1 sRGB, BC4
    case 83: case 98: case 99: return blocks * 16;             // BC5, BC7, BC7 sRGB
    case 61: return size_t(w) * h;                             // R8 UNORM (native scalar blue noise)
    case 16: return size_t(w) * h * 8;                         // RG32 float
    case 28: case 29: return size_t(w) * h * 4;                // RGBA8, RGBA8 sRGB
  }
  Fail("texture format not handled:", path);
}

// Texture layout: assets.h. The HD entry holds the larger mips and the SD part after the DAT1 the rest, each part
// layer after layer; they are interleaved here into one full chain per layer.
Texture LoadTexture(const Archives& a, std::string_view path) {
  std::vector<uint8_t> b = a.Extract(path);
  Dat1 d(b);
  const auto section=d.Section(0x4EDE3593);
  if(section.size()<32)Fail("texture header too short:",path);
  const uint8_t* h = section.data();
  const uint32_t sdLen = Get<uint32_t>(h), hdLen = Get<uint32_t>(h + 4), hdMips = h[27];
  Texture t{Get<uint16_t>(h + 8), Get<uint16_t>(h + 10), Get<uint16_t>(h + 16), uint32_t(h[26]) + hdMips, h[24], {}};
  t.header.emplace();std::memcpy(t.header->data(),h,t.header->size());
  const uint8_t* sd = d.base + d.size;
  if (sd + sdLen != b.data() + b.size()) Fail("texture size mismatch:", path);
  size_t hdLayer = 0, sdLayer = 0;
  for (uint32_t m = 0; m < t.mips; ++m)
    (m < hdMips ? hdLayer : sdLayer) += MipBytes(t.dxgiFormat, std::max(1u, t.width >> m), std::max(1u, t.height >> m), path);
  if (hdLayer * t.layers != hdLen || sdLayer * t.layers != sdLen) Fail("texture mip sizes do not add up:", path);
  const std::vector<uint8_t> hd = hdLen ? a.Extract(path, 1) : std::vector<uint8_t>{};
  if (hd.size() != hdLen) Fail("texture HD size mismatch:", path);
  t.data.reserve(hdLen + sdLen);
  for (uint32_t l = 0; l < t.layers; ++l) {
    t.data.insert(t.data.end(), hd.begin() + long(l * hdLayer), hd.begin() + long((l + 1) * hdLayer));
    t.data.insert(t.data.end(), sd + l * sdLayer, sd + (l + 1) * sdLayer);
  }
  return t;
}

// Graph: 0x45C4F4C0 {u16 offset, u16 size, u32 name hash} into the defaults 0xA59F667B; 0x1CAFE804 {u32 path string,
// u16, u16 texture unit, u32 slot name hash, u32} per texture slot. Material 0xF5260180: u32 size, u32 count, u32 values offset,
// u32, u32, u32 texture count, u32 textures offset, u32 strings offset, then {u16 offset, u16 size, u32 hash} at +0x28;
// textures {u32 string offset, u32 slot name hash}. The graph path is the string after "Material Built File".
// Values merge as 0x2ae6a50: min(graph, material) size, word by word, NaN words keep the graph default.
Material LoadMaterial(const Archives& a, std::string_view path) {
  std::vector<uint8_t> mb = a.Extract(path);
  Dat1 md(mb);
  const char* built = md.String(16 + 12 * Get<uint16_t>(md.base + 12) + 8 * Get<uint16_t>(md.base + 14));
  if (std::strcmp(built, "Material Built File") != 0) Fail("unexpected material strings in", path);
  Material m;
  const auto header = md.Section(0xE1275683);
  if (header.size() != m.sceneHeader.size()) Fail("material scene header size:", path);
  std::memcpy(m.sceneHeader.data(), header.data(), header.size());
  const auto brdf = md.Find(0x77D77983);
  if (!brdf.empty()) {
    if (brdf.size() != 128) Fail("material BRDF override size:", path);
    m.brdfOverride.resize(32);
    std::memcpy(m.brdfOverride.data(), brdf.data(), 128);
  }
  // Fur materials have no graph path: the string after Built File is their first texture, not a graph.
  if (Get<uint64_t>(header.data() + 8) & (uint64_t(1) << 28)) {
    const auto section = md.Find(0xD9B12454);
    if (section.empty()) return m;  // 2ae638d: absent section leaves the native fur allocation unset.
    if (section.size() != 0x34) Fail("material fur section size:", path);
    Material::Fur fur;
    std::memcpy(fur.words.data(), section.data(), 0x24);
    for (size_t i = 0; i < fur.textures.size(); ++i) {
      const uint32_t offset = Get<uint32_t>(section.data() + 0x24 + 4 * i);
      if (offset == 0xffffffffu) continue;
      if (offset >= md.size) Fail("material fur texture offset:", path);
      const char* text = md.String(offset);
      const auto* end = static_cast<const char*>(std::memchr(text, 0, md.size - offset));
      if (!end) Fail("material fur texture string:", path);
      fur.textures[i] = Normalize(std::string_view(text, size_t(end - text)));
    }
    m.fur = std::move(fur);
    return m;
  }
  // A variation material carries its own baked graph (programs 0xBBFC8900, defaults, keys and slots; 0x3E45AA13 names
  // it "<material>_Variation_<graph>"), so it is its own graph.
  const bool baked = md.Has(0xBBFC8900);
  m.graph = baked ? Normalize(path) : Normalize(built + std::strlen(built) + 1);
  const std::vector<uint8_t> gb = baked ? std::vector<uint8_t>{} : a.Extract(m.graph);
  const Dat1 gd = baked ? md : Dat1(gb);
  const auto passes = gd.Find(0xBC93FB5E);
  if (passes.size() % 0x120) Fail("material graph pass size:", path);
  for (size_t i = 0; i < passes.size(); i += 0x120) {
    const uint8_t* p = passes.data() + i;
    m.graphPasses.push_back({Get<uint64_t>(p + 0x108), Get<float>(p + 0x110), Get<float>(p + 0x114), Get<float>(p + 0x118), p[0x104]});
    m.graphFlags |= m.graphPasses.back().flags;
  }
  const auto graphScene = gd.Find(0x1A915D8D);
  if (!graphScene.empty()) {
    if (graphScene.size() != 8) Fail("material graph scene header size:", path);
    m.graphValueF4 = Get<int16_t>(graphScene.data() + 4);
  }
  const auto graphBrdf = gd.Find(0xBB85A495);
  if (!graphBrdf.empty()) {
    if (graphBrdf.size() != 128) Fail("material graph BRDF default size:", path);
    std::memcpy(m.graphBrdfDefaults.data(), graphBrdf.data(), 64);
  }
  // A graph without material constants has no defaults and keys, one without textures no slots.
  auto section = [&](uint32_t tag) { return gd.Has(tag) ? gd.Section(tag) : std::span<const uint8_t>{}; };
  auto defaults = section(0xA59F667B);
  m.constants.resize(defaults.size() / 4);
  std::memcpy(m.constants.data(), defaults.data(), defaults.size());
  auto keys = section(0x45C4F4C0);
  auto mp = md.Section(0xF5260180);
  const uint8_t* p = mp.data();
  for (uint32_t i = 0, n = Get<uint32_t>(p + 4); i < n; ++i) {
    const uint8_t* e = p + 0x28 + 8 * i;
    for (size_t k = 0; k < keys.size(); k += 8) {
      if (Get<uint32_t>(keys.data() + k + 4) != Get<uint32_t>(e + 4)) continue;
      const uint32_t words = std::min(Get<uint16_t>(keys.data() + k + 2), Get<uint16_t>(e + 2)) / 4;
      uint32_t* dst = reinterpret_cast<uint32_t*>(m.constants.data()) + Get<uint16_t>(keys.data() + k) / 4;
      const uint8_t* src = p + Get<uint32_t>(p + 8) + Get<uint16_t>(e);
      for (uint32_t w = 0; w < words; ++w) {
        const uint32_t v = Get<uint32_t>(src + 4 * w);
        if ((v & 0x7f800000) != 0x7f800000 || (v & 0x7fffff) == 0) dst[w] = v;
      }
    }
  }
  auto tex = section(0x1CAFE804);
  for (size_t k = 0; k < tex.size(); k += 16)
    m.slots.push_back({Get<uint32_t>(tex.data() + k + 8), Get<uint16_t>(tex.data() + k + 6), Normalize(gd.String(Get<uint32_t>(tex.data() + k)))});
  const char* strings = reinterpret_cast<const char*>(p + Get<uint32_t>(p + 28));
  for (uint32_t i = 0, n = Get<uint32_t>(p + 20); i < n; ++i) {
    const uint8_t* e = p + Get<uint32_t>(p + 24) + 8 * i;
    auto s = std::find_if(m.slots.begin(), m.slots.end(), [&](const Material::Slot& x) { return x.nameHash == Get<uint32_t>(e + 4); });
    if (s == m.slots.end()) continue;  // a texture the graph's programs have no slot for
    s->texture = Normalize(strings + Get<uint32_t>(e));
  }
  return m;
}

// Model: Look 0x06EB7EFC, u16 {first mesh, count} per LOD of look 0; meshes 0x78D9CBDE, 128 bytes each: +0 index
// count, +4 vertex count, +0xc offset of the indices, +0x18 f32 position scale, +0x1c u16 material, +0x58 u32 offset
// into the geometry blob 0xF4EA9E18, which holds the vertices (16 B), the extra per-vertex streams of skinned
// meshes (4 B each at +0x44 and, with flags +0x14 bit 4, +0x48), the u16 indices, then the skin's per-vertex
// joint/weight bytes (+0x4c) and its cluster words (+0x50), which end the blob (size +0x5c);
// materials 0x3250BB80 {u64 path string, u64 name string} each.
Model LoadModel(const Archives& a, std::string_view path) {
  std::vector<uint8_t> b = a.Extract(path);
  Dat1 d(b);
  Model m;
  const auto header=d.Section(0x283D0383);
  if(header.size()<0x3c) Fail("short model header in",path);
  m.sceneFields={Get<int16_t>(header.data()+0x14),Get<int16_t>(header.data()+0x12)};
  std::memcpy(m.boundsSphere.data(),header.data()+0x20,16);
  std::memcpy(m.boundsHalf.data(),header.data()+0x30,12);
  m.headerFlags=Get<uint64_t>(header.data());
  m.sceneKind=header[0x1c];
  auto mats = d.Section(0x3250BB80);
  const size_t nmat = mats.size() / 32;
  for (size_t i = 0; i < nmat; ++i) {
    m.materials.push_back(Normalize(d.String(Get<uint32_t>(mats.data() + 16 * i))));
    m.materialNames.emplace_back(d.String(Get<uint32_t>(mats.data() + 16 * i + 8)));
  }
  if (d.Has(0xDCC88A19)) {
    const auto local = d.Section(0xDCC88A19), joints = d.Section(0x15DF9D3B), inverse = d.Section(0x2C2CA205);
    const size_t count = local.size() / 48;
    if (local.size() % 48 || joints.size() < 16 * count || inverse.size() != 64 * count) Fail("skeleton section sizes in", path);
    for (size_t i = 0; i < count; ++i) {
      const uint8_t* j = joints.data() + 16 * i;
      if (Get<uint16_t>(j + 2) != i) Fail("skeleton joint index in", path);
      ModelJoint joint{};
      joint.parent = Get<int16_t>(j);
      joint.descendants = Get<uint16_t>(j + 4);
      joint.flags = Get<uint16_t>(j + 6);
      joint.hash = Get<uint32_t>(j + 8);
      joint.name = reinterpret_cast<const char*>(j + Get<uint32_t>(j + 12));
      std::memcpy(joint.local.data(), local.data() + 48 * i, 48);
      std::memcpy(joint.inverseBind.data(), inverse.data() + 64 * i, 64);
      m.joints.push_back(std::move(joint));
    }
  }
  const uint8_t* look = d.Section(0x06EB7EFC).data();
  auto meshes = d.Section(0x78D9CBDE);
  const uint8_t* geo = d.Section(0xF4EA9E18).data();
  for (uint16_t i = Get<uint16_t>(look), e = uint16_t(i + Get<uint16_t>(look + 2)); i < e; ++i) {
    const uint8_t* me = meshes.data() + 128 * i;
    const uint32_t ni = Get<uint32_t>(me), nv = Get<uint32_t>(me + 4);
    const uint8_t* v = geo + Get<uint32_t>(me + 0x58);
    ModelMesh mesh{Get<float>(me + 0x18), Get<uint16_t>(me + 0x1c), Get<uint32_t>(me + 0x14), {v, v + 16 * size_t(nv)},
                   std::vector<uint16_t>(ni), {}, 0, {}, {}};
    std::memcpy(mesh.record.data(), me, 128);
    std::memcpy(mesh.idx.data(), v + Get<uint32_t>(me + 0xc), 2 * size_t(ni));
    if (mesh.flags & 1) {
      for (uint32_t stream = 0; stream < 2; ++stream) {
        const uint32_t offset = Get<uint32_t>(me + 0x44 + 4 * stream);
        if (offset == 0) continue;  // 0x2b22030 uses an invalid SRV offset for an absent stream.
        mesh.uv[stream].resize(size_t(nv) * (stream == 0 && (mesh.flags & 8) ? 2 : 1));
        std::memcpy(mesh.uv[stream].data(), v + offset, 4 * mesh.uv[stream].size());
      }
      const uint32_t weights = Get<uint32_t>(me + 0x4c), clusters = Get<uint32_t>(me + 0x50);
      mesh.skinClusters = (nv + 31) / 32;
      if (clusters + 4 * mesh.skinClusters != Get<uint32_t>(me + 0x5c)) Fail("skin clusters do not end the mesh in", path);
      mesh.skin.resize(mesh.skinClusters + (clusters - weights) / 4);
      std::memcpy(mesh.skin.data(), v + clusters, 4 * size_t(mesh.skinClusters));
      std::memcpy(mesh.skin.data() + mesh.skinClusters, v + weights, clusters - weights);
    }
    if (mesh.material >= nmat) Fail("mesh material out of range in", path);
    m.meshes.push_back(std::move(mesh));
  }
  return m;
}

std::string ActorModel(const Archives& a, std::string_view actor) {
  const auto b = a.Extract(actor);
  const Dat1 d(b);
  return Normalize(d.String(Get<uint32_t>(d.Section(0x32FAC8E0).data())));
}

const ConfigNode* ConfigNode::find(std::string_view name) const {
  for (size_t i = 0; i < names.size(); ++i)
    if (names[i] == name) return &items[i];
  return nullptr;
}

const ConfigNode& ConfigNode::at(std::string_view name) const {
  const ConfigNode* v = find(name);
  if (!v) Fail("config field missing:", name);
  return *v;
}

namespace {

// Serialized object (Overstrike SerializedSection_I30, as assets/msm2lib/config.py): u32 0, u32 0x03150044,
// u32 child count, u32 data length; {u32 name crc32, u16 flags (bit 0 array, count = flags >> 4), u8, u8 type} per
// child; u32 name string offset per child; align 4 from the section start; the values in order.
struct ConfigReader {
  const Dat1& d;
  const uint8_t* section;

  const uint8_t* Object(const uint8_t* p, ConfigNode& out) const {
    if (Get<uint32_t>(p) != 0 || Get<uint32_t>(p + 4) != 0x03150044) Fail("bad config object", "");
    const uint32_t n = Get<uint32_t>(p + 8);
    const uint8_t* start = p + 16;
    const uint8_t* heads = start;
    const uint8_t* names = heads + 8 * n;
    p = names + 4 * n;
    if (n) p += (4 - (p - section) % 4) % 4;
    out.kind = ConfigNode::Kind::Object;
    out.type = 0x0d;
    for (uint32_t i = 0; i < n; ++i) {
      const uint16_t flags = Get<uint16_t>(heads + 8 * i + 4);
      const uint8_t type = heads[8 * i + 7];
      ConfigNode v;
      v.nameHash = Get<uint32_t>(heads + 8 * i);
      v.type = type;
      if (flags & 1) {
        v.kind = ConfigNode::Kind::Array;
        const uint32_t count = flags >> 4;
        if (count == 0) ++p;
        for (uint32_t k = 0; k < count; ++k) p = Value(p, type, v.items.emplace_back());
      } else {
        p = Value(p, type, v);
      }
      out.names.emplace_back(d.String(Get<uint32_t>(names + 4 * i)));
      out.items.push_back(std::move(v));
    }
    return start + Get<uint32_t>(start - 4);
  }

  const uint8_t* Value(const uint8_t* p, uint8_t type, ConfigNode& v) const {
    v.type = type;
    auto number = [&](double x, size_t size) {
      v.kind = ConfigNode::Kind::Number;
      v.number = x;
      std::memcpy(&v.bits, p, size);
      return p + size;
    };
    switch (type) {
      case 0x00: return number(*p, 1);
      case 0x01: return number(Get<uint16_t>(p), 2);
      case 0x02: return number(Get<uint32_t>(p), 4);
      case 0x03: case 0x11: return number(double(Get<uint64_t>(p)), 8);
      case 0x04: return number(int8_t(*p), 1);
      case 0x05: return number(Get<int16_t>(p), 2);
      case 0x06: return number(Get<int32_t>(p), 4);
      case 0x07: return number(double(Get<int64_t>(p)), 8);
      case 0x08: return number(Get<float>(p), 4);
      case 0x09: return number(Get<double>(p), 8);
      case 0x0f: return number(*p != 0, 1);
      case 0x0a: {
        const uint32_t len = Get<uint32_t>(p);
        v.kind = ConfigNode::Kind::String;
        v.stringHash = Get<uint32_t>(p + 4);
        v.text.assign(reinterpret_cast<const char*>(p + 16), len);
        return p + 16 + len + 1 + (4 - (len + 1) % 4) % 4;
      }
      case 0x0d: return Object(p, v);
      case 0x13: return p + 1;
    }
    char t[8];
    std::snprintf(t, sizeof t, "%02X", type);
    Fail("unknown config node type", t);
  }
};

}  // namespace

// Config: type name in section 0x4A128222 (field "Type"), content in 0xE501186F.
Config LoadConfig(const Archives& a, std::string_view path) {
  std::vector<uint8_t> b = a.Extract(path);
  Dat1 d(b);
  Config c;
  ConfigNode type;
  auto ts = d.Section(0x4A128222);
  ConfigReader{d, ts.data()}.Object(ts.data(), type);
  c.type = type.at("Type").text;
  auto cs = d.Section(0xE501186F);
  ConfigReader{d, cs.data()}.Object(cs.data(), c.content);
  return c;
}

ConfigNode LoadConduit(const Archives& a, std::string_view path) {
  const auto b = a.Extract(path);
  const Dat1 d(b);
  const auto s = d.Section(0xCEB30E68);
  if (s.size() < 16 || Get<uint32_t>(s.data() + 12) != s.size() - 16)
    Fail("bad conduit root extent:", path);
  ConfigNode root;
  if (ConfigReader{d, s.data()}.Object(s.data(), root) != s.data() + s.size())
    Fail("bad conduit root end:", path);
  return root;
}

namespace {

template<class T> std::optional<T> EventNumber(const ConfigNode& object, const char* name) {
  const auto* field = object.find(name);
  if (!field) return {};
  if (field->kind != ConfigNode::Kind::Number) Fail("event field is not numeric:", name);
  if constexpr (std::is_same_v<T, uint64_t>) {
    if (field->type == 3 || field->type == 0x11) return field->bits;
  }
  return T(field->number);
}
std::optional<std::string> EventString(const ConfigNode& object, const char* name) {
  const auto* field = object.find(name);
  if (!field) return {};
  if (field->kind != ConfigNode::Kind::String) Fail("event field is not a string:", name);
  return field->text;
}
std::optional<EventEnum> EventEnumeration(const ConfigNode& object, const char* name) {
  const auto* field = object.find(name);
  if (!field) return {};
  if (field->kind == ConfigNode::Kind::String) return field->text;
  if (field->kind == ConfigNode::Kind::Number) return uint32_t(field->number);
  Fail("event field is not an enum:", name);
}
SoundEventFields SoundFields(const ConfigNode& p) {
  return {EventEnumeration(p,"Action"), EventString(p,"SoundEventName"), EventString(p,"EventInitiator"),
          EventString(p,"TriggerLocator"), EventNumber<uint32_t>(p,"SoundEventId"), EventNumber<bool>(p,"UseNpcVersion")};
}

}  // namespace

std::optional<SoundEventFields> AnimEvent::Sound() const {
  if (type != 0x3609711f && type != 0xb3badb74) return {};
  return SoundFields(payload);
}
std::optional<FootstepEventFields> AnimEvent::Footstep() const {
  if (type != 0xf786c9b6) return {};
  FootstepEventFields f;
  f.locator=EventString(payload,"LocatorName");f.label=EventString(payload,"Label");
  f.checkDistance=EventNumber<float>(payload,"CheckDistance");
  if (const auto* dir=payload.find("CollisionTestDirection"))
    f.collisionDirection=std::array<float,3>{dir->at("X").f32(),dir->at("Y").f32(),dir->at("Z").f32()};
  f.material=EventEnumeration(payload,"Material");f.foot=EventEnumeration(payload,"Foot");
  f.strength=EventEnumeration(payload,"Strength");f.speed=EventEnumeration(payload,"Speed");
  f.materialAsset=EventNumber<uint64_t>(payload,"MaterialAsset");f.queryHandle=EventNumber<uint64_t>(payload,"QueryHandle");
  f.footIndex=EventNumber<uint32_t>(payload,"FootIndex");f.autoGenFrame=EventNumber<uint32_t>(payload,"AutoGenFrame");
  f.doCollision=EventNumber<bool>(payload,"DoCollision");f.inWater=EventNumber<bool>(payload,"InWater");
  f.foundCollision=EventNumber<bool>(payload,"FoundCollision");
  return f;
}
std::optional<DialogEventFields> AnimEvent::Dialog() const {
  if (type != 0xb3badb74) return {};
  DialogEventFields f;f.sound=SoundFields(payload);
  f.uniqueId=EventNumber<uint32_t>(payload,"UniqueId");f.lineIndex=EventNumber<uint32_t>(payload,"LineIndex");
  f.localizationTag=EventNumber<uint32_t>(payload,"LocalizationTag");f.localHeroNameHash=EventNumber<uint32_t>(payload,"LocalHeroNameHash");
  f.queuedFrameNum=EventNumber<uint32_t>(payload,"QueuedFrameNum");f.seekOffset=EventNumber<float>(payload,"SeekOffset");
  f.startTime=EventNumber<float>(payload,"StartTime");f.displaySubtitle=EventNumber<bool>(payload,"DisplaySubtitle");
  f.tickSubtitlesOnPause=EventNumber<bool>(payload,"TickSubtitlesOnPause");f.ignoreAnimPerformance=EventNumber<bool>(payload,"IgnoreAnimPerformance");
  f.playOnlyOnAuthority=EventNumber<bool>(payload,"PlayOnlyOnAuthority");f.provenance=EventEnumeration(payload,"Provenance");
  return f;
}

std::optional<TimeScaleEventFields> AnimEvent::TimeScale() const {
  if (type!=kTimeScaleStartEvent&&type!=kAnimCameraTimeScaleStartEvent&&type!=kTimeScaleCancelEvent) return {};
  if (payload.kind!=ConfigNode::Kind::Object) return {};
  TimeScaleEventFields f;
  f.isEnabled=EventNumber<bool>(payload,"IsEnabled");
  if (type==kTimeScaleCancelEvent) {
    f.cancel=true;
    f.channel=EventEnumeration(payload,"Channel");
    return f;
  }
  const auto* data=payload.find("Data");
  if (!data||data->kind!=ConfigNode::Kind::Object) return f;
  f.priusType=EventString(*data,"Type");
  if (const auto* obj=data->find("Obj"); obj&&obj->kind==ConfigNode::Kind::Object) {
    f.timeScale=EventNumber<float>(*obj,"TimeScale");f.duration=EventNumber<float>(*obj,"Duration");
    f.blendInDuration=EventNumber<float>(*obj,"BlendInDuration");f.blendInExponent=EventNumber<float>(*obj,"BlendInExponent");
    f.blendOutDuration=EventNumber<float>(*obj,"BlendOutDuration");f.blendOutExponent=EventNumber<float>(*obj,"BlendOutExponent");
    f.channel=EventEnumeration(*obj,"Channel");f.durationUnits=EventEnumeration(*obj,"DurationUnits");
  }
  return f;
}

float ClipDuration(const Dat1& clip) { return Get<float>(clip.Section(0x9DF23F77).data()+16); }

std::vector<AnimEvent> ClipEvents(const Dat1& clip) {
  const auto head=clip.Find(0xdbf17de9), data=clip.Find(0x6962f7de);
  if (head.empty()) return {};
  if (head.size()<8) Fail("truncated clip event header", "");
  const auto groups=Get<uint16_t>(head.data()), count=Get<uint16_t>(head.data()+2);
  const size_t table=(groups?4*size_t(groups)+4:0)+Get<uint32_t>(head.data()+4);
  if (table>data.size()||16*size_t(count)>data.size()-table) Fail("truncated clip event table", "");
  std::vector<AnimEvent> out;
  for (uint32_t i=0;i<count;++i) {
    const auto* entry=data.data()+table+16*i;
    // The record is {u32 hash, u32 group, u16 kind, u16 time, u16 payload offset / 4, u16 x} (0x2938e10 reads the offset as a u16: `section + 4 * *(u16*)(entry + 12)`;
    // x is 0x50 on the TimeScale events and 0 on nearly everything else). Reading +12 as a u32 dropped every record with x != 0.
    const size_t offset=4*size_t(Get<uint16_t>(entry+12));
    if (offset>data.size()||data.size()-offset<8) continue;  // native entries without a payload object
    const auto* object=data.data()+offset;
    if (Get<uint32_t>(object)!=0) Fail("bad clip event payload", "");
    const auto type=Get<uint32_t>(object+4);
    AnimEvent e{Get<uint32_t>(entry),type,Get<uint32_t>(entry+4),i,Get<uint16_t>(entry+8),Get<uint16_t>(entry+10),{}};
    if ((type==0x3609711f||type==0xf786c9b6||type==0xb3badb74||type==kTimeScaleStartEvent||type==kAnimCameraTimeScaleStartEvent||type==kTimeScaleCancelEvent||
         type==0xc2b52c3b||type==0x430d2232||type==0xe2ee0df5||type==0x99442740)&&  // StartWebLineEvent, StopWebLineEvent, AnimSpawnActorEvent, AnimPropActionEvent (docs/re/melee-weblines.md)

        data.size()-offset>=24&&Get<uint32_t>(object+12)==0x03150044) {
      const size_t bytes=16+size_t(Get<uint32_t>(object+20));
      const size_t fields=Get<uint32_t>(object+16);
      if (bytes>data.size()-offset-8||fields>(bytes-16)/12) Fail("truncated clip event object", "");
      ConfigReader{clip,data.data()}.Object(object+8,e.payload);
    }
    out.push_back(std::move(e));
  }
  return out;
}

ConfigNode ActorComponent(const Archives& a, std::string_view actor, std::string_view component) {
  const auto b = a.Extract(actor);
  const Dat1 d(b);
  // Actor section135832c8:32-byte component records, name+8, property DAT1 offset+14, size+18.
  const auto components = d.Section(0x135832C8), properties = d.Section(0x6D4301EF);
  if (components.size() % 32) Fail("bad actor component records in", actor);
  for (size_t i = 0; i < components.size(); i += 32) {
    const uint8_t* entry = components.data() + i;
    if (std::string_view(d.String(Get<uint32_t>(entry + 8))) != component) continue;
    const uint32_t offset = Get<uint32_t>(entry + 0x14), size = Get<uint32_t>(entry + 0x18);
    const size_t start = size_t(properties.data() - d.base);
    if (offset < start || offset - start > properties.size() || size > properties.size() - (offset - start))
      Fail("actor component properties out of range in", actor);
    ConfigNode node;
    const uint8_t* end = ConfigReader{d, properties.data()}.Object(d.base + offset, node);
    if (end != d.base + offset + size) Fail("actor component property size differs in", actor);
    return node;
  }
  Fail("actor component missing:", component);
}

std::vector<std::string> ActorAnimsets(const Archives& a, std::string_view actor) {
  const auto node = ActorComponent(a, actor, "AnimControllerComponent");
  const auto& sets = node.at("AnimSets");
  if (sets.kind != ConfigNode::Kind::Array) Fail("actor AnimSets is not an array in", actor);
  std::vector<std::string> out;
  for (const auto& set : sets.items) {
    if (set.kind != ConfigNode::Kind::String) Fail("actor AnimSets item is not an asset path in", actor);
    out.push_back(Normalize(set.text));
  }
  return out;
}

uint32_t NameHash(std::string_view name) {
  if (name.empty()) return 0;
  uint32_t hash = 0xedb88320;
  for (unsigned char c : name) {
    hash ^= c;
    for (unsigned bit = 0; bit != 8; ++bit) hash = (hash >> 1) ^ ((hash & 1) ? 0xedb88320 : 0);
  }
  return hash;
}

}  // namespace msm2::assets
