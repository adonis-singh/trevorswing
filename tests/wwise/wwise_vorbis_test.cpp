// msm2::wwise::DecodeWem against vgmstream-cli (libvorbis) on the reference set of vgmstream_refs.py: same channels,
// rate and length, and every 16-bit sample within kMaxDiff of vgmstream's (stb_vorbis and libvorbis round floats
// differently).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "msm2/image.h"
#include "msm2/wwise.h"

namespace fs = std::filesystem;

namespace {

constexpr int kMaxDiff = 1;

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

int16_t ToS16(float v) { return int16_t(std::clamp(std::lround(v * 32767.0f), -32768l, 32767l)); }

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: wwise_vorbis_test <data/audio/vgmstream>\n");
    return 2;
  }
  const msm2::wwise::Codebooks books(msm2::loadImage(std::string(std::getenv("HOME")) + "/Games/MSM2"));
  std::vector<fs::path> wems;
  for (const auto& e : fs::directory_iterator(argv[1]))
    if (e.path().extension() == ".wem") wems.push_back(e.path());
  std::sort(wems.begin(), wems.end());
  if (wems.empty()) {
    std::fprintf(stderr, "no wems in %s (run tests/wwise/vgmstream_refs.py)\n", argv[1]);
    return 1;
  }
  int bad = 0, worst = 0;
  size_t total = 0;
  for (const auto& p : wems) {
    const auto pcm = msm2::wwise::DecodeWem(ReadFile(p), books);
    const Wav ref = ReadWav(fs::path(p).replace_extension(".wav"));
    int maxDiff = 0;
    const size_t n = std::min(pcm.samples.size(), ref.samples.size());
    for (size_t i = 0; i < n; i++) maxDiff = std::max(maxDiff, std::abs(ToS16(pcm.samples[i]) - ref.samples[i]));
    worst = std::max(worst, maxDiff);
    total += n;
    if (pcm.channels != ref.channels || pcm.rate != ref.rate || pcm.samples.size() != ref.samples.size() ||
        maxDiff > kMaxDiff) {
      bad++;
      std::printf("%s: %u ch %u Hz %zu samples, vgmstream %u ch %u Hz %zu; max diff %d\n", p.filename().c_str(),
                  pcm.channels, pcm.rate, pcm.samples.size(), ref.channels, ref.rate, ref.samples.size(), maxDiff);
    }
  }
  std::printf("wwise_vorbis_test: %zu wems, %zu samples, %d mismatched, worst diff %d\n", wems.size(), total, bad,
              worst);
  return bad ? 1 : 0;
}
