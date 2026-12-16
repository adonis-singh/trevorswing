// The player's settings (the in-game menu, main.cpp; TrevorSwing.ini next to the plugin in GTA's folder, play builds
// only: harness sessions run on the defaults).
#pragma once
#include <string>

namespace msm2host {

enum class ControlMode {
    Fists,      // MSM2 whenever Trevor is on foot with fists; GTA with a weapon, in vehicles, the phone (default)
    Traversal,  // MSM2 only for traversal: GTA on the ground, MSM2 from a jump or an RT press until it lands
    Off,        // GTA only
};

struct Settings {
    ControlMode control = ControlMode::Fists;
    bool allPerks = false;     // every skill-tree traversal perk (else the recorded save's, with WingsuitDrag)
    bool wingsMesh = true;     // MSM2's web wings mesh drawn on Trevor while gliding
    bool rumble = true;        // MSM2's controller rumble while MSM2 has Trevor (else the pad stays still)
    int audioVolume = 100;     // MSM2's sounds' volume, percent (0 .. 100 in steps of 10)
    bool notices = true;       // the on-screen message of a fatal hand-back or of leaving the streamed map
    std::string msm2Dir;       // path to the player's Marvel's Spider-Man 2 installation (Unix /... or Windows Z:\...)
    std::string dataDir;       // path to TrevorSwing data folder (default: <game_dir>\TrevorSwing)
    // Reads key=value lines; a missing file leaves the defaults, an unknown key or value throws.
    void load(const std::string& path);
    void set(const std::string& key, const std::string& value);  // one key=value of the file
    void save(const std::string& path) const;
};

const char* name(ControlMode m);

}  // namespace msm2host
