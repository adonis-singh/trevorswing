// GDeflate, after NVIDIA libdeflate gdeflate_decompress_template.h (Apache-2.0): a Deflate64 stream whose bits
// are dealt over 32 lanes. Each lane holds a bit buffer refilled 32 bits at a time from the shared input, in lane
// order, whenever it holds fewer than 32 bits on leaving its turn. A lane decodes one symbol per turn; a match
// reserves its output and decodes its offset and copies on the lane's next turn. A block's end flushes all lanes.
#include "gdeflate.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace msm2::assets {

namespace {

[[noreturn]] void Bad(const char* what) {
  std::fprintf(stderr, "msm2 gdeflate: %s\n", what);
  std::abort();
}

constexpr unsigned kLanes = 32, kTile = 65536, kMaxCodeBits = 15;

// Canonical Huffman code, looked up by the next 15 stream bits (first bit lowest): symbol << 4 | code length.
struct Code {
  uint16_t table[1 << kMaxCodeBits];

  void Build(const uint8_t* lens, unsigned n) {
    unsigned count[kMaxCodeBits + 1] = {}, next[kMaxCodeBits + 1];
    for (unsigned s = 0; s < n; ++s) ++count[lens[s]];
    count[0] = 0;
    for (unsigned len = 1, code = 0; len <= kMaxCodeBits; ++len) next[len] = code = (code + count[len - 1]) << 1;
    std::memset(table, 0, sizeof table);
    for (unsigned s = 0; s < n; ++s) {
      const unsigned len = lens[s];
      if (len == 0) continue;
      unsigned code = next[len]++, rev = 0;
      for (unsigned b = 0; b < len; ++b) rev |= (code >> b & 1) << (len - 1 - b);
      for (unsigned k = rev; k < 1u << kMaxCodeBits; k += 1u << len) table[k] = uint16_t(s << 4 | len);
    }
  }
};

constexpr uint16_t kLenBase[31] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27, 31,
                                   35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 3, 3, 3};
constexpr uint8_t kLenExtra[31] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
                                   3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 16, 16, 16};
constexpr uint32_t kOffBase[32] = {1,    2,    3,    4,    5,    7,     9,     13,    17,    25,   33,
                                   49,   65,   97,   129,  193,  257,   385,   513,   769,   1025, 1537,
                                   2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577, 32769, 49153};
constexpr uint8_t kOffExtra[32] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                                   7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14};
constexpr uint8_t kPrecodeOrder[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

struct Tile {
  const uint8_t* in;
  const uint8_t* end;
  uint8_t* out;
  size_t at, size;
  uint64_t buf[kLanes];
  unsigned left[kLanes], lane;
  struct {
    uint32_t len;
    size_t at;
  } copy[kLanes];
  Code lit, off, pre;

  void Start(const uint8_t* from, const uint8_t* to, uint8_t* dst, size_t n) {
    in = from;
    end = to;
    out = dst;
    at = 0;
    size = n;
    std::memset(buf, 0, sizeof buf);
    std::memset(left, 0, sizeof left);
    std::memset(copy, 0, sizeof copy);
    lane = 0;
  }

  uint32_t Pop(unsigned n) {
    if (left[lane] < n) Bad("lane bit underrun");
    const uint32_t v = uint32_t(buf[lane] & ((1ull << n) - 1));
    buf[lane] >>= n;
    left[lane] -= n;
    return v;
  }
  void Refill() {
    if (left[lane] >= 32) return;
    if (end - in < 4) Bad("input overrun");
    uint32_t w;
    std::memcpy(&w, in, 4);
    in += 4;
    buf[lane] |= uint64_t(w) << left[lane];
    left[lane] += 32;
  }
  void Advance() {
    Refill();
    lane = (lane + 1) % kLanes;
  }
  unsigned Symbol(const Code& c) {
    const uint16_t e = c.table[buf[lane] & ((1u << kMaxCodeBits) - 1)];
    if ((e & 15) == 0) Bad("invalid Huffman code");
    Pop(e & 15);
    return e >> 4;
  }
  void Copy() {
    const unsigned s = Symbol(off);
    if (s >= 32) Bad("invalid offset symbol");
    const size_t d = kOffBase[s] + Pop(kOffExtra[s]);
    size_t to = copy[lane].at;
    if (d > to) Bad("match before output start");
    for (uint32_t n = copy[lane].len; n--; ++to) out[to] = out[to - d];
    copy[lane].len = 0;
  }

  void Decode() {
    for (unsigned n = 0; n < kLanes; ++n) Advance();
    for (bool last = false; !last;) {
      lane = 0;
      last = Pop(1);
      const uint32_t type = Pop(2);
      Refill();
      uint8_t lens[320 + 138] = {};
      unsigned nlit = 288, noff = 32;
      if (type == 0) {
        for (uint32_t n = Pop(16); n--; Advance()) {
          if (at == size) Bad("output overrun");
          out[at++] = uint8_t(Pop(8));
        }
      } else {
        if (type == 2) {
          nlit = Pop(5) + 257;
          noff = Pop(5) + 1;
          const unsigned npre = Pop(4) + 4;
          Refill();
          uint8_t preLens[19] = {};
          for (unsigned i = 0; i < npre; ++i, Advance()) preLens[kPrecodeOrder[i]] = uint8_t(Pop(3));
          pre.Build(preLens, 19);
          lane = 0;
          for (unsigned i = 0; i < nlit + noff; Advance()) {
            const unsigned s = Symbol(pre);
            if (s < 16) {
              lens[i++] = uint8_t(s);
            } else if (s == 16) {
              if (i == 0) Bad("length repeat at start");
              const uint8_t v = lens[i - 1];
              for (unsigned r = 3 + Pop(2); r--;) lens[i++] = v;
            } else {
              i += s == 17 ? 3 + Pop(3) : 11 + Pop(7);
            }
          }
        } else if (type == 1) {
          std::memset(lens, 8, 144);
          std::memset(lens + 144, 9, 112);
          std::memset(lens + 256, 7, 24);
          std::memset(lens + 280, 8, 8);
          std::memset(lens + 288, 5, 32);
        } else {
          Bad("reserved block type");
        }
        lit.Build(lens, nlit);
        off.Build(lens + nlit, noff);
        lane = 0;
        for (;; Advance()) {
          if (copy[lane].len) {
            Copy();
            continue;
          }
          const unsigned s = Symbol(lit);
          if (s < 256) {
            if (at == size) Bad("output overrun");
            out[at++] = uint8_t(s);
          } else if (s == 256) {
            break;
          } else {
            if (s - 257 >= 31) Bad("invalid length symbol");
            const uint32_t len = kLenBase[s - 257] + Pop(kLenExtra[s - 257]);
            if (len > size - at) Bad("output overrun");
            copy[lane] = {len, at};
            at += len;
          }
        }
      }
      for (unsigned n = 0; n < kLanes; ++n, Advance())
        if (copy[lane].len) Copy();
    }
    if (at != size) Bad("tile size mismatch");
  }
};

}  // namespace

// Tile stream: {u8 id 4, u8 id ^ 0xff, u16 tile count, u32 tile size index (bits 0-1, 1 = 64 KiB) | last tile size
// << 2}, u32 tile offsets (entry 0 holds the last tile's size, tile 0 starts at 0), then the tiles.
void GDeflate(const uint8_t* in, size_t n, uint8_t* out, size_t outSize) {
  if (n < 8 || in[0] != 4 || in[1] != 0xfb) Bad("not a GDeflate tile stream");
  uint16_t tiles;
  uint32_t sizeIdx;
  std::memcpy(&tiles, in + 2, 2);
  std::memcpy(&sizeIdx, in + 4, 4);
  if ((sizeIdx & 3) != 1) Bad("tile size is not 64 KiB");
  if (tiles == 0 || size_t(tiles) * kTile < outSize || size_t(tiles - 1) * kTile >= outSize) Bad("tile count");
  const uint8_t* data = in + 8 + 4 * size_t(tiles);
  auto offset = [&](unsigned t) {
    uint32_t v;
    std::memcpy(&v, in + 8 + 4 * size_t(t), 4);
    return v;
  };
  const auto tile = std::make_unique<Tile>();
  for (unsigned t = 0; t < tiles; ++t) {
    const size_t from = t ? offset(t) : 0, to = t + 1 < tiles ? offset(t + 1) : from + offset(0);
    if (to > size_t(in + n - data) || from > to) Bad("tile offset");
    tile->Start(data + from, data + to, out + size_t(t) * kTile, std::min<size_t>(kTile, outSize - size_t(t) * kTile));
    tile->Decode();
  }
}

}  // namespace msm2::assets
