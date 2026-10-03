// Installed GTA WNDCLASS icon; platform APIs consume the decoded asset without replacement.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace tse::boot {
struct WindowIcon {uint32_t width,height;std::vector<uint8_t> rgba;};
// GTA LoadIconA uses32px. Other measured exact DIB sizes16/24/48/64 are retained for DPI requests.
WindowIcon loadWindowIcon(const std::string& gtaDir,uint32_t size=32);
}
