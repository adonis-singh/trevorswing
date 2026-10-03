// msm2::wwise::DecodeWem on the reference set of vgmstream_refs.py: same channels, rate and length as vgmstream-cli,
// and every 16-bit sample within the codec's maxDiff of the reference: vgmstream's libvorbis for Vorbis (stb_vorbis
// rounds floats differently), MSM2's own libopus run from Spider-Man2.exe for Opus (its SSE comb filter and inner
// products sum in another order; FFmpeg's Opus decoder, which vgmstream uses, differs by up to 0.8 of full scale).
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <vector>

#include "msm2/wwise.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))

namespace fs = std::filesystem;

namespace {

struct Codec {
  const char* name;
  uint16_t format;
  int maxDiff;
  int wems = 0, bad = 0, worst = 0;
  size_t samples = 0;
};

std::vector<uint8_t> ReadFile(const fs::path& p) {
  std::ifstream f(p, std::ios::binary | std::ios::ate);
  if (!f) {
    std::fprintf(stderr, "cannot open %s\n", p.c_str());
    std::exit(1);
  }
  std::vector<uint8_t> b(size_t(f.tellg()));
  f.seekg(0);
  f.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()));
  return b;
}

struct Wav {
  uint32_t rate = 0, channels = 0;
  std::vector<int16_t> samples;
};

// vgmstream-cli's output: RIFF WAVE, PCM 16-bit.
Wav ReadWav(const fs::path& p) {
  const auto b = ReadFile(p);
  Wav w;
  for (size_t at = 12; at + 8 <= b.size();) {
    uint32_t size;
    std::memcpy(&size, &b[at + 4], 4);
    if (!std::memcmp(&b[at], "fmt ", 4)) {
      w.channels = b[at + 10] | b[at + 11] << 8;
      std::memcpy(&w.rate, &b[at + 12], 4);
    }
    if (!std::memcmp(&b[at], "data", 4)) {
      w.samples.resize(std::min<size_t>(size, b.size() - at - 8) / 2);
      std::memcpy(w.samples.data(), &b[at + 8], w.samples.size() * 2);
    }
    at += 8 + size + (size & 1);
  }
  return w;
}

std::span<const uint8_t> Chunk(const std::vector<uint8_t>& wem, const char* id) {
  for (size_t at = 12; at + 8 <= wem.size();) {
    uint32_t size;
    std::memcpy(&size, &wem[at + 4], 4);
    if (!std::memcmp(&wem[at], id, 4)) return {&wem[at + 8], size};
    at += 8 + size + (size & 1);
  }
  std::fprintf(stderr, "no %s chunk\n", id);
  std::exit(1);
}

MSABI void* Memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* Memcpy(void* d, const void* s, size_t n) { return std::memcpy(d, s, n); }
MSABI void* Memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }

// MSM2's libopus 1.2.1 ("libopus 1.2.1" at file offset 0x8c0b870): the multistream decoder that Wwise's Opus source
// creates at 0x4d1db3f, here set up by get_size 0x4d20b10 and init 0x4d20b80 instead of create (which mallocs), and
// decode_float 0x4d20240. Channel mapping 0 is one stream, coupled when stereo. Pre-skip and length as in DecodeWem.
std::vector<float> ExeOpus(const std::vector<uint8_t>& wem) {
  static const ts::Oracle& o = []() -> const ts::Oracle& {
    const ts::Oracle& o = ts::Oracle::get();
    // A TEB for the alloca probe __chkstk, which reads the stack limit at gs:0x10; 0 means nothing to probe.
    alignas(16) static uint8_t teb[0x100];
    if (syscall(SYS_arch_prctl, ARCH_SET_GS, uint64_t(teb))) {
      std::perror("arch_prctl");
      std::exit(1);
    }
    o.exe.set_import("vcruntime140.dll!memset", (const void*)&Memset);
    o.exe.set_import("vcruntime140.dll!memcpy", (const void*)&Memcpy);
    o.exe.set_import("vcruntime140.dll!memmove", (const void*)&Memmove);
    return o;
  }();
  const auto getSize = o.fn<MSABI int32_t (*)(int32_t, int32_t)>(0x4d20b10);
  const auto init = o.fn<MSABI int32_t (*)(void*, int32_t, int32_t, int32_t, int32_t, const uint8_t*)>(0x4d20b80);
  const auto decode = o.fn<MSABI int32_t (*)(void*, const uint8_t*, int32_t, float*, int32_t, int32_t)>(0x4d20240);
  const auto fmt = Chunk(wem, "fmt "), seek = Chunk(wem, "seek"), data = Chunk(wem, "data");
  uint16_t channels, skip;
  uint32_t samples;
  std::memcpy(&channels, &fmt[2], 2);
  std::memcpy(&samples, &fmt[0x18], 4);
  std::memcpy(&skip, &fmt[0x20], 2);
  const int coupled = channels == 2;
  const uint8_t mapping[2] = {0, 1};
  std::vector<uint64_t> st(size_t(getSize(1, coupled) + 7) / 8);
  if (init(st.data(), 48000, channels, 1, coupled, mapping)) {
    std::fprintf(stderr, "exe opus_multistream_decoder_init failed\n");
    std::exit(1);
  }
  std::vector<float> pcm, frame(5760 * channels);
  size_t at = 0;
  for (size_t i = 0; i < seek.size(); i += 2) {
    uint16_t size;
    std::memcpy(&size, &seek[i], 2);
    const int n = decode(st.data(), &data[at], size, frame.data(), 5760, 0);
    if (n < 0) {
      std::fprintf(stderr, "exe opus_multistream_decode_float failed: %d\n", n);
      std::exit(1);
    }
    pcm.insert(pcm.end(), frame.begin(), frame.begin() + size_t(n) * channels);
    at += size;
  }
  return {pcm.begin() + size_t(skip) * channels, pcm.begin() + size_t(skip + samples) * channels};
}

int16_t ToS16(float v) { return int16_t(std::clamp(std::lround(v * 32767.0f), -32768l, 32767l)); }

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: wwise_wem_test <data/audio/vgmstream>\n");
    return 2;
  }
  const auto packed = ReadFile(fs::path(argv[1]).parent_path() / "packed_codebooks_aoTuV_603.bin");
  const msm2::wwise::Codebooks books(packed);
  const auto& native = ts::Oracle::get().exe;
  size_t codebookBytes = 0;
  for (uint32_t id = 0; id < 598; ++id) {
    const auto got = books.Get(id);
    const auto* first = reinterpret_cast<const uint8_t*>(native.ref<uint64_t>(0xaab5960 + id * 8));
    const auto* end = reinterpret_cast<const uint8_t*>(native.ref<uint64_t>(0xaab5960 + (id + 1) * 8));
    if (got.size() != size_t(end - first) || std::memcmp(got.data(), first, got.size())) {
      std::fprintf(stderr, "packed codebook %u differs from native library\n", id);
      return 1;
    }
    codebookBytes += got.size();
  }
  std::printf("codebooks: 598 entries/%zu native bytes match\n", codebookBytes);
  std::vector<fs::path> wems;
  for (const auto& e : fs::directory_iterator(argv[1]))
    if (e.path().extension() == ".wem") wems.push_back(e.path());
  std::sort(wems.begin(), wems.end());
  if (wems.empty()) {
    std::fprintf(stderr, "no wems in %s (run tests/wwise/vgmstream_refs.py)\n", argv[1]);
    return 1;
  }
  Codec codecs[] = {{"vorbis", 0xFFFF, 1}, {"opus", 0x3041, 4}};
  for (const auto& p : wems) {
    const auto wem = ReadFile(p);
    uint16_t format;
    std::memcpy(&format, &wem[0x14], 2);
    Codec& c = *std::find_if(std::begin(codecs), std::end(codecs), [&](const Codec& c) { return c.format == format; });
    const auto pcm = msm2::wwise::DecodeWem(wem, books);
    Wav ref = ReadWav(fs::path(p).replace_extension(".wav"));
    if (format == 0x3041) {
      const auto exe = ExeOpus(wem);      if (exe.size() != ref.samples.size()) {
        std::printf("%s: exe libopus %zu samples, vgmstream %zu\n", p.filename().c_str(), exe.size(), ref.samples.size());
        c.bad++;
      }
      ref.samples.resize(exe.size());
      std::transform(exe.begin(), exe.end(), ref.samples.begin(), ToS16);
    }
    int maxDiff = 0;
    const size_t n = std::min(pcm.samples.size(), ref.samples.size());
    for (size_t i = 0; i < n; i++) maxDiff = std::max(maxDiff, std::abs(ToS16(pcm.samples[i]) - ref.samples[i]));
    c.wems++;
    c.worst = std::max(c.worst, maxDiff);
    c.samples += n;
    if (pcm.channels != ref.channels || pcm.rate != ref.rate || pcm.samples.size() != ref.samples.size() ||
        maxDiff > c.maxDiff) {
      c.bad++;
      std::printf("%s: %u ch %u Hz %zu samples, vgmstream %u ch %u Hz %zu; max diff %d\n", p.filename().c_str(),
                  pcm.channels, pcm.rate, pcm.samples.size(), ref.channels, ref.rate, ref.samples.size(), maxDiff);
    }
  }
  int bad = 0;
  for (const Codec& c : codecs) {
    std::printf("wwise_wem_test %s: %d wems, %zu samples, %d mismatched, worst diff %d (allowed %d)\n", c.name, c.wems,
                c.samples, c.bad, c.worst, c.maxDiff);
    bad += c.bad;
  }
  return bad ? 1 : 0;
}
