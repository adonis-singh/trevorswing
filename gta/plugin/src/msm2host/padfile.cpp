#include "padfile.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace msm2host {

namespace {

uint32_t parseButtons(const std::string& s) {
    if (s == "-") return 0;
    if (s.rfind("0x", 0) == 0) return static_cast<uint32_t>(std::stoul(s, nullptr, 16));
    static const std::pair<const char*, uint32_t> names[] = {
        {"UP", Pad::Up}, {"DOWN", Pad::Down}, {"LEFT", Pad::Left}, {"RIGHT", Pad::Right}, {"START", Pad::Start},
        {"BACK", Pad::Back}, {"LS", Pad::LS}, {"RS", Pad::RS}, {"LB", Pad::LB}, {"RB", Pad::RB},
        {"A", Pad::A}, {"B", Pad::B}, {"X", Pad::X}, {"Y", Pad::Y}};
    uint32_t v = 0;
    std::istringstream ss(s);
    for (std::string part; std::getline(ss, part, '+');) {
        auto it = std::find_if(std::begin(names), std::end(names), [&](auto& e) { return part == e.first; });
        if (it == std::end(names)) throw std::runtime_error("unknown button " + part);
        v |= it->second;
    }
    return v;
}

float stick(long v) { return std::max(-1.0f, static_cast<float>(v) / 32767.0f); }

}  // namespace

std::vector<Pad> loadPadFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open pad script " + path);
    std::vector<Pad> rows;
    std::string line;
    for (int lineno = 1; std::getline(f, line); ++lineno) {
        if (auto k = line.find('#'); k != std::string::npos) line.resize(k);
        std::istringstream ls(line);
        long n, lt, rt, lx, ly, rx, ry;
        std::string b;
        if (!(ls >> n)) continue;
        if (!(ls >> b >> lt >> rt >> lx >> ly >> rx >> ry))
            throw std::runtime_error(path + ":" + std::to_string(lineno) + ": bad pad line");
        Pad p;
        p.buttons = parseButtons(b);
        p.lt = static_cast<float>(lt) / 255.0f;
        p.rt = static_cast<float>(rt) / 255.0f;
        p.lx = stick(lx);
        p.ly = stick(ly);
        p.rx = stick(rx);
        p.ry = stick(ry);
        rows.insert(rows.end(), static_cast<size_t>(n), p);
    }
    return rows;
}

}  // namespace msm2host
