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

std::vector<PadRow> loadPadFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open pad script " + path);
    std::vector<PadRow> rows;
    std::string line;
    int withDt = -1;
    for (int lineno = 1; std::getline(f, line); ++lineno) {
        if (auto k = line.find('#'); k != std::string::npos) line.resize(k);
        std::istringstream ls(line);
        long n, lt, rt, lx, ly, rx, ry;
        std::string b, dtText, inputDtText;
        if (!(ls >> n)) continue;
        const std::string where = path + ":" + std::to_string(lineno);
        if (!(ls >> b >> lt >> rt >> lx >> ly >> rx >> ry)) throw std::runtime_error(where + ": bad pad line");
        const bool hasDt = static_cast<bool>(ls >> dtText);
        if (hasDt && !(ls >> inputDtText)) throw std::runtime_error(where + ": dt without input dt");
        if (withDt >= 0 && hasDt != (withDt == 1)) throw std::runtime_error(where + ": dt columns on some lines only");
        withDt = hasDt;
        const float dt = hasDt ? std::stof(dtText) : 0.0f;
        const double inputDt = hasDt ? std::stod(inputDtText) : 0.0;
        if (hasDt && !(dt > 0.0f && inputDt > 0.0)) throw std::runtime_error(where + ": dt not positive");
        const auto in = [&](long v, long lo, long hi) {
            if (v < lo || v > hi) throw std::runtime_error(where + ": value outside XInput's range");
            return v;
        };
        Pad p;
        p.buttons = parseButtons(b);
        if (p.buttons > 0xffff) throw std::runtime_error(where + ": buttons outside XInput's 16 bits");
        const RawPad raw{static_cast<uint16_t>(p.buttons), static_cast<uint8_t>(in(lt, 0, 255)),
                         static_cast<uint8_t>(in(rt, 0, 255)), static_cast<int16_t>(in(lx, -32768, 32767)),
                         static_cast<int16_t>(in(ly, -32768, 32767)), static_cast<int16_t>(in(rx, -32768, 32767)),
                         static_cast<int16_t>(in(ry, -32768, 32767))};
        p.lt = static_cast<float>(lt) / 255.0f;
        p.rt = static_cast<float>(rt) / 255.0f;
        p.lx = stick(lx);
        p.ly = stick(ly);
        p.rx = stick(rx);
        p.ry = stick(ry);
        rows.insert(rows.end(), static_cast<size_t>(n), PadRow{p, raw, dt, inputDt});
    }
    return rows;
}

}  // namespace msm2host
