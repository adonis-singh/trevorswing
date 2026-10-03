// msm2::wwise::ReadBank on every soundbank of the MSM2 install (data/msm2/asset_list.txt): each HIRC object it reads
// ends at its size (ReadBank is fatal otherwise). On the hero banks of wwiser_refs.py (data/audio/wwiser), every
// object's fields equal wwiser's.
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/wwise_bank.h"

namespace fs = std::filesystem;
using namespace msm2::wwise;

namespace {

std::string Fmt(const char* f, auto... v) {
  char b[256];
  std::snprintf(b, sizeof b, f, v...);
  return b;
}

template <class T, class F>
std::string Join(const std::vector<T>& v, const char* sep, F f) {
  std::string s;
  for (size_t i = 0; i < v.size(); i++) s += (i ? sep : "") + f(v[i]);
  return s;
}

std::string PropsLine(const Props& p) {
  return "props=" + Join(p.values, ",", [](auto& v) { return Fmt("%u:%x", v.first, v.second); }) + " ranges=" +
         Join(p.ranges, ",", [](auto& r) { return Fmt("%u:%x:%x", r.id, r.min, r.max); });
}

std::string RtpcsLine(const std::vector<RtpcCurve>& v) {
  return "rtpcs=" + Join(v, ",", [](auto& c) { return Fmt("%x/%u/%zu", c.rtpc, c.param, c.curve.points.size()); });
}

// The line wwiser_refs.py writes for each object.
std::vector<std::string> Lines(const Bank& b) {
  std::vector<std::string> out;
  for (const auto& [id, n] : b.nodes) {
    const NodeBase& nb = n.base;
    std::string s = Fmt("%d %x parent=%x bus=%x ", int(n.type), id, nb.parent, nb.bus) + PropsLine(nb.props) + " " +
                    RtpcsLine(nb.rtpcs) + " states=" +
                    Join(nb.stateGroups, ",", [](auto& g) { return Fmt("%x:%zu", g.group, g.states.size()); }) +
                    " children=" + Join(n.children, ",", [](uint32_t c) { return Fmt("%x", c); });
    if (n.type == Hirc::Sound)
      s += Fmt(" source=%x/%u/%x/%u", n.source.plugin, n.source.stream, n.source.media, n.source.memSize);
    if (n.type == Hirc::RanSeq)
      s += Fmt(" ranseq=%u/%u/%u playlist=", n.ranSeq.mode, n.ranSeq.randomMode, n.ranSeq.loop) +
           Join(n.ranSeq.playlist, ",", [](auto& p) { return Fmt("%x:%d", p.first, p.second); });
    if (n.type == Hirc::Switch)
      s += Fmt(" switch=%u/%x/%x packages=", n.sw.groupType, n.sw.group, n.sw.defaultSwitch) +
           Join(n.sw.packages, ";", [](auto& p) {
             return Fmt("%x:", p.switchId) + Join(p.nodes, ",", [](uint32_t c) { return Fmt("%x", c); });
           });
    if (n.type == Hirc::Layer)
      s += " layers=" + Join(n.layers, ",", [](auto& l) { return Fmt("%x:%x:%zu", l.id, l.rtpc, l.assoc.size()); });
    out.push_back(s);
  }
  for (const auto& [id, a] : b.actions) {
    std::string s = Fmt("3 %x type=%x target=%x ", id, a.type, a.target) + PropsLine(a.props);
    if (a.type >> 8 == 0x12 || a.type >> 8 == 0x19) s += Fmt(" group=%x state=%x", a.group, a.state);
    out.push_back(s);
  }
  for (const auto& [id, e] : b.events)
    out.push_back(Fmt("4 %x actions=", id) + Join(e.actions, ",", [](uint32_t a) { return Fmt("%x", a); }));
  for (const auto& [id, st] : b.states)
    out.push_back(Fmt("1 %x props=", id) + Join(st.props, ",", [](auto& p) {
                    uint32_t raw;
                    std::memcpy(&raw, &p.second, 4);
                    return Fmt("%u:%x", p.first, raw);
                  }));
  for (const auto& [id, a] : b.attenuations)
    out.push_back(Fmt("14 %x curves=%zu ", id, a.curves.size()) + RtpcsLine(a.rtpcs));
  for (const auto& [id, m] : b.modulators)
    out.push_back(Fmt("%d %x ", int(m.type), id) + PropsLine(m.props) + " " + RtpcsLine(m.rtpcs));
  for (const auto& [id, u] : b.buses)
    out.push_back(Fmt("%d %x parent=%x ", int(u.type), id, u.parent) + PropsLine(u.props) + " " + RtpcsLine(u.rtpcs) +
                  " states=" + Join(u.stateGroups, ",", [](auto& g) { return Fmt("%x:%zu", g.group, g.states.size()); }) +
                  Fmt(" ducks=%zu fx=%zu mixer=%x", u.ducks.size(), u.fx.size(), u.mixer));
  for (const auto& [id, g] : b.gameParameters)
    out.push_back(Fmt("gp %x value=%x ramp=%u/%x/%x bind=%u", id, std::bit_cast<uint32_t>(g.value), g.rampType,
                      std::bit_cast<uint32_t>(g.rampUp), std::bit_cast<uint32_t>(g.rampDown), unsigned(g.builtIn)));
  std::sort(out.begin(), out.end());
  return out;
}

std::vector<uint8_t> ReadFile(const fs::path& p) {
  std::ifstream f(p, std::ios::binary | std::ios::ate);
  std::vector<uint8_t> b(size_t(f.tellg()));
  f.seekg(0);
  f.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()));
  return b;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: wwise_bank_test <data/msm2/asset_list.txt> <data/audio/wwiser>\n");
    return 2;
  }
  const msm2::assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  std::ifstream list(argv[1]);
  if (!list) {
    std::fprintf(stderr, "cannot open %s\n", argv[1]);
    return 1;
  }
  size_t banks = 0, media = 0, nodes = 0, actions = 0, events = 0, states = 0, atten = 0, mods = 0, buses = 0;
  std::map<int, size_t> types, skipped;
  for (std::string line; std::getline(list, line);) {
    std::istringstream f(line);
    std::string path, type;
    std::getline(f, path, '\t');
    std::getline(f, type, '\t');
    if (type != "soundbank") continue;
    const auto asset = archives.Extract(path);
    const uint8_t* at = static_cast<const uint8_t*>(memmem(asset.data(), asset.size(), "BKHD", 4));
    if (!at) {
      std::printf("%s: no BKHD\n", path.c_str());
      return 1;
    }
    const Bank b = ReadBank({at, asset.data() + asset.size()});
    banks++;
    media += b.media.size();
    nodes += b.nodes.size();
    actions += b.actions.size();
    events += b.events.size();
    states += b.states.size();
    atten += b.attenuations.size();
    mods += b.modulators.size();
    buses += b.buses.size();
    for (const auto& [id, n] : b.nodes) types[int(n.type)]++;
    for (const auto& [t, n] : b.skipped) skipped[t] += n;
  }
  std::printf("wwise_bank_test: %zu banks, %zu media, %zu nodes (", banks, media, nodes);
  for (const auto& [t, n] : types) std::printf(" type %d: %zu", t, n);
  std::printf(" ), %zu actions, %zu events, %zu states, %zu attenuations, %zu modulators, %zu buses; not read:",
              actions, events, states, atten, mods, buses);
  for (const auto& [t, n] : skipped) std::printf(" type %d: %zu", t, n);
  std::printf("\n");

  size_t refBanks = 0, refLines = 0, bad = 0;
  for (const auto& e : fs::directory_iterator(argv[2])) {
    if (e.path().extension() != ".txt") continue;
    std::vector<std::string> want;
    std::ifstream ref(e.path());
    for (std::string l; std::getline(ref, l);) want.push_back(l);
    const auto bnk = ReadFile(fs::path(e.path()).replace_extension(".bnk"));
    const auto got = Lines(ReadBank(bnk));
    std::vector<std::string> miss, extra;
    std::set_difference(want.begin(), want.end(), got.begin(), got.end(), std::back_inserter(miss));
    std::set_difference(got.begin(), got.end(), want.begin(), want.end(), std::back_inserter(extra));
    for (size_t i = 0; i < std::min<size_t>(miss.size(), 3); i++)
      std::printf("%s: wwiser %s\n", e.path().stem().c_str(), miss[i].c_str());
    for (size_t i = 0; i < std::min<size_t>(extra.size(), 3); i++)
      std::printf("%s: ours   %s\n", e.path().stem().c_str(), extra[i].c_str());
    refBanks++;
    refLines += want.size();
    bad += miss.size() + extra.size();
  }
  std::printf("wwise_bank_test: against wwiser %zu banks, %zu objects, %zu lines differ\n", refBanks, refLines, bad);
  return banks && refBanks && !bad ? 0 : 1;
}
