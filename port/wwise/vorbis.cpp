// Wwise Vorbis (v62+) to PCM: the packed setup and the modified audio packets are rebuilt into standard Vorbis
// packets (vgmstream's vorbis_custom_utils_wwise.c, from ww2ogg), wrapped in an in-memory Ogg stream with exact
// granule positions, and decoded by stb_vorbis.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

#define STB_VORBIS_HEADER_ONLY
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#include "../third_party/stb_vorbis.c"
#include "wem.h"

namespace msm2::wwise {

namespace {

[[noreturn]] void Fail(const char* what) {
  std::fprintf(stderr, "msm2 wwise: %s\n", what);
  std::abort();
}

template <class T>
T Get(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}

// Vorbis packs fields least significant bit first.
struct BitReader {
  std::span<const uint8_t> d;
  size_t pos = 0;
  uint32_t Get(int n) {
    if (pos + n > d.size() * 8) Fail("read past the end of a packet");
    uint32_t v = 0;
    for (int i = 0; i < n; i++, pos++) v |= uint32_t(d[pos >> 3] >> (pos & 7) & 1) << i;
    return v;
  }
};

struct BitWriter {
  std::vector<uint8_t> out;
  size_t pos = 0;
  void Put(int n, uint32_t v) {
    for (int i = 0; i < n; i++, pos++) {
      if (pos >> 3 == out.size()) out.push_back(0);
      out[pos >> 3] |= uint8_t((v >> i & 1) << (pos & 7));
    }
  }
};

struct Copier {
  BitReader& r;
  BitWriter& w;
  uint32_t operator()(int n) {
    const uint32_t v = r.Get(n);
    w.Put(n, v);
    return v;
  }
};

int ILog(uint32_t v) {
  int n = 0;
  for (; v; v >>= 1) n++;
  return n;
}

// The number of values per dimension of a lookup type 1 codebook (Tremor's _book_maptype1_quantvals).
uint32_t QuantVals(uint32_t entries, uint32_t dims) {
  uint32_t vals = entries >> ((ILog(entries) - 1) * (dims - 1) / dims);
  for (;;) {
    uint64_t acc = 1, acc1 = 1;
    for (uint32_t i = 0; i < dims; i++) {
      acc *= vals;
      acc1 *= vals + 1;
    }
    if (acc <= entries && acc1 > entries) return vals;
    if (acc > entries)
      vals--;
    else
      vals++;
  }
}

// A packed codebook: 4-bit dimensions, 14-bit entries, codeword lengths in 3-bit-sized fields, a 1-bit lookup type.
void Codebook(std::span<const uint8_t> packed, BitWriter& w) {
  BitReader r{packed};
  Copier c{r, w};
  w.Put(24, 0x564342);
  const uint32_t dims = r.Get(4);
  w.Put(16, dims);
  const uint32_t entries = r.Get(14);
  w.Put(24, entries);
  if (c(1)) {
    c(5);
    for (uint32_t cur = 0; cur < entries;) cur += c(ILog(entries - cur));
  } else {
    const int lengthBits = int(r.Get(3));
    const bool sparse = c(1);
    for (uint32_t i = 0; i < entries; i++)
      if (!sparse || c(1)) w.Put(5, r.Get(lengthBits));
  }
  const uint32_t lookup = r.Get(1);
  w.Put(4, lookup);
  if (lookup) {
    c(32);
    c(32);
    const int valueBits = int(c(4)) + 1;
    c(1);
    for (uint32_t i = 0, n = QuantVals(entries, dims); i < n; i++) c(valueBits);
  }
}

struct Setup {
  std::vector<uint8_t> packet;
  std::vector<bool> longBlock;  // per mode
  int modeBits;
};

// The setup without its header, the time-domain list, the floor, residue and mapping types (all floor 1, mapping 0)
// and the mode window and transform types; codebooks by id.
Setup RebuildSetup(std::span<const uint8_t> in, uint32_t channels, const Codebooks& books) {
  BitReader r{in};
  BitWriter w;
  Copier c{r, w};
  w.Put(8, 5);
  for (char ch : std::string_view("vorbis")) w.Put(8, uint8_t(ch));
  const uint32_t nbooks = c(8) + 1;
  for (uint32_t i = 0; i < nbooks; i++) Codebook(books.Get(r.Get(10)), w);
  w.Put(6, 0);
  w.Put(16, 0);

  const uint32_t nfloors = c(6) + 1;
  for (uint32_t i = 0; i < nfloors; i++) {
    w.Put(16, 1);
    const uint32_t parts = c(5);
    uint32_t cls[32], dims[16], maxClass = 0;
    for (uint32_t j = 0; j < parts; j++) maxClass = std::max(maxClass, cls[j] = c(4));
    for (uint32_t j = 0; j <= maxClass; j++) {
      dims[j] = c(3) + 1;
      const uint32_t sub = c(2);
      if (sub) c(8);
      for (uint32_t k = 0; k < 1u << sub; k++) c(8);
    }
    c(2);
    const int rangeBits = int(c(4));
    for (uint32_t j = 0; j < parts; j++)
      for (uint32_t k = 0; k < dims[cls[j]]; k++) c(rangeBits);
  }

  const uint32_t nresidues = c(6) + 1;
  for (uint32_t i = 0; i < nresidues; i++) {
    w.Put(16, r.Get(2));
    c(24);
    c(24);
    c(24);
    const uint32_t ncls = c(6) + 1;
    c(8);
    uint32_t cascade[64];
    for (uint32_t j = 0; j < ncls; j++) {
      const uint32_t lo = c(3);
      cascade[j] = (c(1) ? c(5) : 0) * 8 + lo;
    }
    for (uint32_t j = 0; j < ncls; j++)
      for (int k = 0; k < 8; k++)
        if (cascade[j] >> k & 1) c(8);
  }

  const uint32_t nmappings = c(6) + 1;
  for (uint32_t i = 0; i < nmappings; i++) {
    w.Put(16, 0);
    const uint32_t submaps = c(1) ? c(4) + 1 : 1;
    if (c(1)) {
      const uint32_t steps = c(8) + 1;
      const int bits = ILog(channels - 1);
      for (uint32_t j = 0; j < steps; j++) {
        c(bits);
        c(bits);
      }
    }
    c(2);
    if (submaps > 1)
      for (uint32_t j = 0; j < channels; j++) c(4);
    for (uint32_t j = 0; j < submaps; j++) {
      c(8);
      c(8);
      c(8);
    }
  }

  Setup s;
  const uint32_t nmodes = c(6) + 1;
  s.modeBits = ILog(nmodes - 1);
  for (uint32_t i = 0; i < nmodes; i++) {
    s.longBlock.push_back(c(1));
    w.Put(16, 0);
    w.Put(16, 0);
    c(8);
  }
  w.Put(1, 1);
  s.packet = std::move(w.out);
  return s;
}

// An audio packet without its type bit and long-window neighbour flags; the next packet's mode (-1 at the end) gives
// the next-window flag. Wwise codes the mode in at least one bit; Vorbis I in ilog(modes - 1), none for one mode.
std::vector<uint8_t> RebuildAudio(std::span<const uint8_t> in, int nextFirstByte, const Setup& s, bool& prevLong) {
  const int wwiseBits = std::max(1, s.modeBits);
  BitReader r{in};
  BitWriter w;
  w.Put(1, 0);
  const uint32_t mode = r.Get(wwiseBits);
  w.Put(s.modeBits, mode);
  const uint32_t rest = r.Get(8 - wwiseBits);
  if (s.longBlock.at(mode)) {
    w.Put(1, prevLong);
    w.Put(1, nextFirstByte >= 0 && s.longBlock.at(uint32_t(nextFirstByte) & ((1u << wwiseBits) - 1)));
  }
  prevLong = s.longBlock[mode];
  w.Put(8 - wwiseBits, rest);
  for (size_t i = 1; i < in.size(); i++) w.Put(8, in[i]);
  return std::move(w.out);
}

// One packet per page, one logical stream.
class OggWriter {
 public:
  void Page(std::span<const uint8_t> packet, uint8_t flags, int64_t granule) {
    const size_t nseg = packet.size() / 255 + 1;
    if (nseg > 255) Fail("packet too large for one Ogg page");
    const size_t at = out.size();
    const char magic[4] = {'O', 'g', 'g', 'S'};
    Append(magic, 4);
    out.push_back(0);
    out.push_back(flags);
    Append(&granule, 8);
    const uint32_t serial = 1, crc = 0;
    Append(&serial, 4);
    Append(&seq_, 4);
    Append(&crc, 4);
    seq_++;
    out.push_back(uint8_t(nseg));
    out.insert(out.end(), nseg - 1, 255);
    out.push_back(uint8_t(packet.size() % 255));
    out.insert(out.end(), packet.begin(), packet.end());
    uint32_t sum = 0;
    for (size_t i = at; i < out.size(); i++) sum = (sum << 8) ^ Crc()[(sum >> 24) ^ out[i]];
    std::memcpy(&out[at + 22], &sum, 4);
  }
  std::vector<uint8_t> out;

 private:
  void Append(const void* p, size_t n) {
    const uint8_t* b = static_cast<const uint8_t*>(p);
    out.insert(out.end(), b, b + n);
  }
  // CRC-32, polynomial 0x04c11db7, not reflected, initial 0
  static const uint32_t* Crc() {
    static uint32_t t[256];
    if (!t[1])
      for (uint32_t i = 0; i < 256; i++) {
        uint32_t r = i << 24;
        for (int k = 0; k < 8; k++) r = r & 0x80000000u ? r << 1 ^ 0x04c11db7u : r << 1;
        t[i] = r;
      }
    return t;
  }
  uint32_t seq_ = 0;
};

}  // namespace

// ww2ogg/src/codebook.cpp: the final LE u32 points at the offset table; its final entry is data size.
static uint32_t CodebookOffset(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

Codebooks::Codebooks(std::span<const uint8_t> packed) {
  if (packed.size() < 4) Fail("packed codebooks missing index");
  const uint32_t table = CodebookOffset(packed.data() + packed.size() - 4);
  if (table > packed.size() - 4 || packed.size() - table != 599 * 4)
    Fail("packed codebooks are not the 598-entry aoTuV6.03 library");
  offsets_.reserve(599);
  for (size_t i = 0; i < 599; ++i) {
    const uint32_t offset = CodebookOffset(packed.data() + table + i * 4);
    if (offset > table || (i == 0 ? offset != 0 : offset <= offsets_.back()))
      Fail("packed codebook offset out of range or out of order");
    offsets_.push_back(offset);
  }
  data_.assign(packed.begin(), packed.begin() + table);
}

std::span<const uint8_t> Codebooks::Get(uint32_t id) const {
  if (id >= offsets_.size() - 1) Fail("codebook id out of range");
  return {data_.data() + offsets_[id], offsets_[id + 1] - offsets_[id]};
}

// fmt {u16 0xFFFF, u16 channels, u32 rate, ..., u16 0x30 at 0x10; at 0x18 u32 samples, at 0x28 u32 setup offset in
// data, u32 first audio packet offset in data, at 0x40 u8 short and long blocksize exponents}; data: the setup and the
// audio packets, each after a u16 size.
Pcm DecodeVorbis(const WemChunks& c, const Codebooks& books) {
  const auto fmt = c.fmt, data = c.data;
  if (fmt.size() != 0x42 || Get<uint16_t>(&fmt[0x10]) != 0x30) Fail("not Wwise Vorbis with fmt extradata");
  const uint32_t channels = Get<uint16_t>(&fmt[2]), rate = Get<uint32_t>(&fmt[4]);
  const uint32_t samples = Get<uint32_t>(&fmt[0x18]);
  const uint32_t setupAt = Get<uint32_t>(&fmt[0x28]), audioAt = Get<uint32_t>(&fmt[0x2c]);
  const uint32_t shortExp = fmt[0x40], longExp = fmt[0x41];

  OggWriter ogg;
  uint8_t id[30] = {1, 'v', 'o', 'r', 'b', 'i', 's'};
  id[11] = uint8_t(channels);
  std::memcpy(&id[12], &rate, 4);
  id[28] = uint8_t(longExp << 4 | shortExp);
  id[29] = 1;
  ogg.Page(id, 2, 0);
  const uint8_t comment[] = {3, 'v', 'o', 'r', 'b', 'i', 's', 4, 0, 0, 0, 'm', 's', 'm', '2', 0, 0, 0, 0, 1};
  ogg.Page(comment, 0, 0);
  const Setup setup = RebuildSetup(data.subspan(setupAt + 2, Get<uint16_t>(&data[setupAt])), channels, books);
  ogg.Page(setup.packet, 0, 0);

  bool prevLong = false;
  uint32_t prevSize = 0;
  int64_t granule = 0;
  for (size_t at = audioAt; at < data.size();) {
    const auto packet = data.subspan(at + 2, Get<uint16_t>(&data[at]));
    at += 2 + packet.size();
    const bool last = at >= data.size();
    const auto rebuilt = RebuildAudio(packet, last ? -1 : data[at + 2], setup, prevLong);
    const uint32_t size = 1u << (prevLong ? longExp : shortExp);
    if (prevSize) granule += (prevSize + size) / 4;
    prevSize = size;
    ogg.Page(rebuilt, last ? 4 : 0, last ? int64_t(samples) : granule);
  }

  int err = 0;
  stb_vorbis* v = stb_vorbis_open_memory(ogg.out.data(), int(ogg.out.size()), &err, nullptr);
  if (!v) Fail("stb_vorbis rejected the rebuilt stream");
  Pcm pcm{rate, channels, std::vector<float>(size_t(samples) * channels), {}};
  const int got = stb_vorbis_get_samples_float_interleaved(v, int(channels), pcm.samples.data(), int(pcm.samples.size()));
  stb_vorbis_close(v);
  pcm.samples.resize(size_t(got) * channels);
  return pcm;
}

}  // namespace msm2::wwise
