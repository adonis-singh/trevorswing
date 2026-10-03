// Renders a take's hero Wwise calls (take_calls.py) with msm2::wwise::Player from the install's soundbanks, each call
// applied at the audio frame its audio.wav time falls in: a 48 kHz stereo wav to set beside the take's audio.wav.
//   wwise_take_render <calls.tsv> <out.wav> <bank name>...
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/wwise.h"
#include "msm2/wwise_player.h"

using namespace msm2::wwise;

namespace {

struct Call {
  double t;
  std::string kind;
  uint64_t obj;
  uint32_t a, b;
  float value;
};

void WriteWav(const char* path, const std::vector<float>& stereo) {
  std::vector<int16_t> pcm(stereo.size());
  for (size_t i = 0; i < stereo.size(); ++i) pcm[i] = int16_t(std::lround(std::clamp(stereo[i], -1.f, 1.f) * 32767));
  const uint32_t rate = Player::kRate, data = uint32_t(pcm.size() * 2), riff = 36 + data, fmtSize = 16, byteRate = rate * 4;
  const uint16_t format = 1, channels = 2, align = 4, bits = 16;
  std::ofstream f(path, std::ios::binary);
  const auto put = [&](const void* p, size_t n) { f.write(static_cast<const char*>(p), std::streamsize(n)); };
  put("RIFF", 4), put(&riff, 4), put("WAVEfmt ", 8), put(&fmtSize, 4), put(&format, 2), put(&channels, 2);
  put(&rate, 4), put(&byteRate, 4), put(&align, 2), put(&bits, 2), put("data", 4), put(&data, 4);
  put(pcm.data(), data);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 4) {
    std::fprintf(stderr, "usage: wwise_take_render <calls.tsv> <out.wav> <bank name>...\n");
    return 2;
  }
  const std::string install = std::string(std::getenv("HOME")) + "/Games/MSM2";
  const msm2::assets::Archives archives(install);
  std::ifstream bookFile("data/audio/packed_codebooks_aoTuV_603.bin", std::ios::binary | std::ios::ate);
  if (!bookFile) {
    std::fprintf(stderr, "cannot open packed codebooks (run tools/wwise_codebooks.py)\n");
    return 1;
  }
  std::vector<uint8_t> packed(size_t(bookFile.tellg()));
  bookFile.seekg(0);
  bookFile.read(reinterpret_cast<char*>(packed.data()), std::streamsize(packed.size()));
  if (!bookFile) return 1;
  const Codebooks books(packed);
  std::vector<std::vector<uint8_t>> assets;
  std::vector<std::unique_ptr<Bank>> banks;
  Hierarchy h;
  Media media(archives, books);
  for (int i = 3; i < argc; ++i) {
    assets.push_back(archives.Extract("sound\\banks\\" + std::string(argv[i]) + ".soundbank"));
    const auto& a = assets.back();
    const uint8_t* at = static_cast<const uint8_t*>(memmem(a.data(), a.size(), "BKHD", 4));
    banks.push_back(std::make_unique<Bank>(ReadBank({at, a.data() + a.size()})));
    h.Add(*banks.back());
    media.Add(*banks.back());
  }

  std::ifstream in(argv[1]);
  std::vector<Call> calls;
  std::string line;
  std::getline(in, line);
  while (std::getline(in, line)) {
    std::istringstream f(line);
    Call c;
    f >> c.t >> c.kind >> c.obj >> c.a >> c.b >> c.value;
    calls.push_back(c);
  }

  Player player(h, media, 0);
  std::vector<float> out;
  std::array<float, 2 * Player::kFrame> frame;
  const auto render = [&](double until) {
    while (double(player.frames()) < until * Player::kRate) {
      frame.fill(0);
      player.RenderFrame(frame);
      out.insert(out.end(), frame.begin(), frame.end());
    }
  };
  size_t posts = 0;
  for (const Call& c : calls) {
    render(c.t);
    if (c.kind == "post") player.PostEvent(c.obj, c.a), ++posts;
    if (c.kind == "switch") player.SetSwitch(c.obj, c.a, c.b);
    if (c.kind == "state") player.SetState(c.a, c.b);
    if (c.kind == "rtpc") player.SetRtpc(c.obj, c.a, c.value);
  }
  render(calls.back().t + 5);
  WriteWav(argv[2], out);
  std::printf("wwise_take_render: %zu posts, %.1f s -> %s\n", posts, double(out.size() / 2) / Player::kRate, argv[2]);
  for (const auto& [what, count] : player.skipped()) std::printf("  not ported, skipped: %s x%u\n", what.c_str(), count);
}
