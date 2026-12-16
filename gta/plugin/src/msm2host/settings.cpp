#include "settings.h"

#include <fstream>
#include <stdexcept>

namespace msm2host {

namespace {
bool flag(const std::string& key, const std::string& v) {
    if (v == "1") return true;
    if (v == "0") return false;
    throw std::runtime_error("TrevorSwing.ini: " + key + " must be 0 or 1, not " + v);
}
}  // namespace

const char* name(ControlMode m) {
    switch (m) {
        case ControlMode::Fists: return "fists";
        case ControlMode::Traversal: return "traversal";
        case ControlMode::Off: return "off";
    }
    throw std::logic_error("control mode");
}

void Settings::set(const std::string& k, const std::string& v) {
    if (k == "control") {
        if (v == "fists") control = ControlMode::Fists;
        else if (v == "traversal") control = ControlMode::Traversal;
        else if (v == "off") control = ControlMode::Off;
        else throw std::runtime_error("TrevorSwing.ini: control must be fists, traversal or off, not " + v);
    } else if (k == "all_perks") allPerks = flag(k, v);
    else if (k == "wings_mesh") wingsMesh = flag(k, v);
    else if (k == "rumble") {
        if (v == "msm2") rumble = true;
        else if (v == "off") rumble = false;
        else throw std::runtime_error("TrevorSwing.ini: rumble must be msm2 or off, not " + v);
    }
    else if (k == "audio_volume") {
        const int n = std::stoi(v);
        if (n < 0 || n > 100 || n % 10) throw std::runtime_error("TrevorSwing.ini: audio_volume must be 0, 10, .. 100, not " + v);
        audioVolume = n;
    }
    else if (k == "notices") notices = flag(k, v);
    else if (k == "msm2_dir") msm2Dir = v;
    else if (k == "data_dir") dataDir = v;
    else throw std::runtime_error("TrevorSwing.ini: unknown key " + k);
}

void Settings::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return;
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) throw std::runtime_error("TrevorSwing.ini: not key=value: " + line);
        set(line.substr(0, eq), line.substr(eq + 1));
    }
}

void Settings::save(const std::string& path) const {
    std::ofstream out(path, std::ios::trunc);
    if (!out) throw std::runtime_error("cannot write " + path);
    out << "# TrevorSwing settings (the in-game menu: L3 + R3 or F8)\n"
        << "control=" << name(control) << "\n"
        << "all_perks=" << allPerks << "\n"
        << "wings_mesh=" << wingsMesh << "\n"
        << "rumble=" << (rumble ? "msm2" : "off") << "\n"
        << "audio_volume=" << audioVolume << "\n"
        << "notices=" << notices << "\n";
    if (!msm2Dir.empty()) out << "msm2_dir=" << msm2Dir << "\n";
    if (!dataDir.empty()) out << "data_dir=" << dataDir << "\n";
}

}  // namespace msm2host
