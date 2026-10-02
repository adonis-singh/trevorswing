// msm2::wwise::EventVoices against wwiser's TXTPs of the hero banks (wwiser_refs.py, data/audio/wwiser): for each TXTP
// (an event under one set of switches and states), the same sounds with the same volume, delay and loop. A TXTP leaf's
// volume and delay are its own plus those of every group line that encloses it; wwiser clamps volumes to +-200 dB and
// moves a container's endless loop onto its leaves.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "msm2/wwise_player.h"

namespace fs = std::filesystem;
using namespace msm2::wwise;

namespace {

std::vector<uint8_t> ReadFile(const fs::path& p) {
  std::ifstream f(p, std::ios::binary | std::ios::ate);
  std::vector<uint8_t> b(size_t(f.tellg()));
  f.seekg(0);
  f.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()));
  return b;
}

// Media id for codec sources, "plugin-<id>" for source plugins; volume in 0.01 dB, delay in ms, loop count (0 forever).
using Leaf = std::tuple<std::string, long, long, uint32_t>;

std::string Option(const std::string& line, const char* opt) {
  const size_t at = line.find(opt);
  if (at == std::string::npos) return "";
  std::istringstream s(line.substr(at + std::strlen(opt)));
  std::string v;
  s >> v;
  return v;
}

struct Txtp {
  uint32_t event = 0;
  Gamesyncs gs;
  std::vector<Leaf> leaves;
};

Txtp ReadTxtp(const fs::path& p) {
  Txtp t;
  struct Item {
    int indent;
    bool group;
    std::string key;
    double volume, delay;
    uint32_t loop;
  };
  std::vector<Item> items;
  std::ifstream f(p);
  for (std::string line; std::getline(f, line);) {
    if (line.rfind("# * gamesyncs:", 0) == 0 || line.rfind("# * statechunks:", 0) == 0) {
      for (size_t at = 0; (at = line.find_first_of("[(", at)) != std::string::npos; at++) {
        uint32_t g, v;
        std::sscanf(line.c_str() + at + 1, "%u=%u", &g, &v);
        (line[at] == '[' ? t.gs.switches : t.gs.states)[g] = v;
      }
      continue;
    }
    if (!t.event && line.find("CAkEvent[") != std::string::npos) {
      t.event = uint32_t(std::stoul(line.substr(line.find(']') + 2)));
      continue;
    }
    if (line.empty() || line[0] == '#') continue;
    // "##" comments out the rest of a line; wwiser leaves the media id and a muting volume (##v) there.
    const int indent = int(line.find_first_not_of(' '));
    const std::string v = Option(line, "#v "), d = Option(line, "#p "), l = Option(line, "#l ");
    Item it{indent, line.find("group = ") != std::string::npos, "", v.empty() ? 0 : std::stod(v),
            d.empty() ? 0 : std::stod(d), line.find(" #e") == std::string::npos ? 1u : l.empty() ? 0u : uint32_t(std::stod(l))};
    if (it.group) {
      const bool forever =
          (line.find(" #E") != std::string::npos && l.empty()) || line.find("#@loop") != std::string::npos;
      for (size_t k = items.size(); k-- > 0 && items[k].indent > indent;) {
        items[k].volume += it.volume;
        items[k].delay += it.delay;
        if (forever) items[k].loop = 0;
      }
    } else {
      const size_t wem = line.find(".wem");
      if (wem == std::string::npos) {
        std::istringstream s(line.substr(line.find("?.plugin-") + 9));
        s >> it.key;
        it.key = "plugin-" + (it.key == "sine" ? "00640002" : it.key);
      } else {
        const size_t from = line.find_last_not_of("0123456789", wem - 1) + 1;
        it.key = line.substr(from, wem - from);
      }
    }
    items.push_back(it);
  }
  for (const Item& it : items)
    if (!it.group)
      t.leaves.emplace_back(it.key, std::lround(it.volume * 100), std::lround(it.delay * 1000), it.loop);
  std::sort(t.leaves.begin(), t.leaves.end());
  return t;
}

std::string LeafText(const Leaf& l) {
  char b[96];
  std::snprintf(b, sizeof b, "%s %.2fdB %ldms loop %u", std::get<0>(l).c_str(), std::get<1>(l) / 100.0,
                std::get<2>(l), std::get<3>(l));
  return b;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::fprintf(stderr, "usage: wwise_player_test <data/audio/wwiser>\n");
    return 2;
  }
  const fs::path dir = argv[1];
  std::vector<std::vector<uint8_t>> raws;
  std::vector<fs::path> txtps;
  for (const auto& e : fs::directory_iterator(dir))
    if (e.path().extension() == ".bnk") raws.push_back(ReadFile(e.path()));
  for (const auto& e : fs::directory_iterator(dir / "txtp")) txtps.push_back(e.path());
  std::sort(txtps.begin(), txtps.end());
  std::vector<Bank> banks;
  banks.reserve(raws.size());
  Hierarchy h;
  for (const auto& r : raws) h.Add(banks.emplace_back(ReadBank(r)));
  if (banks.empty() || txtps.empty()) {
    std::fprintf(stderr, "no banks or txtps in %s (run tests/wwise/wwiser_refs.py)\n", argv[1]);
    return 1;
  }

  int bad = 0;
  size_t leaves = 0;
  for (const auto& p : txtps) {
    Txtp t = ReadTxtp(p);
    // A TXTP without a group stands for the group unset, where wwiser plays nothing (Wwise plays the default switch):
    // set to 0, which no package holds.
    for (const Bank& b : banks)
      for (const auto& [id, n] : b.nodes)
        if (n.type == Hirc::Switch) (n.sw.groupType ? t.gs.states : t.gs.switches).try_emplace(n.sw.group, 0);
    std::vector<Leaf> mine;
    for (const Voice& v : EventVoices(h, t.event, t.gs))
      mine.emplace_back((v.sound->source.plugin & 0xf) == 1 ? std::to_string(v.sound->source.media) : [&] {
        char b[24];
        std::snprintf(b, sizeof b, "plugin-%08x", v.sound->source.plugin);
        return std::string(b);
      }(), std::lround(std::clamp(v.volume, -200.f, 200.f) * 100), std::lround(v.delay * 1000),
                        v.containerLoop == 0 ? 0 : v.loop);
    std::sort(mine.begin(), mine.end());
    leaves += t.leaves.size();
    if (mine == t.leaves) continue;
    if (bad++ < 20) {
      std::printf("%s: event %u, wwiser %zu leaves, ours %zu\n", p.filename().c_str(), t.event, t.leaves.size(),
                  mine.size());
      std::vector<Leaf> onlyW, onlyO;
      std::set_difference(t.leaves.begin(), t.leaves.end(), mine.begin(), mine.end(), std::back_inserter(onlyW));
      std::set_difference(mine.begin(), mine.end(), t.leaves.begin(), t.leaves.end(), std::back_inserter(onlyO));
      for (size_t i = 0; i < std::max(onlyW.size(), onlyO.size()) && i < 4; i++)
        std::printf("  wwiser %-40s ours %s\n", i < onlyW.size() ? LeafText(onlyW[i]).c_str() : "-",
                    i < onlyO.size() ? LeafText(onlyO[i]).c_str() : "-");
    }
  }
  std::printf("wwise_player_test: %zu banks, %zu txtps, %zu leaves, %d differ\n", banks.size(), txtps.size(), leaves,
              bad);
  return bad ? 1 : 0;
}
