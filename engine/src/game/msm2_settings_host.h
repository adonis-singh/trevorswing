// Actor settings startup services over installed data, real memory and OS synchronization.
#pragma once
#include <memory>
#include <string>

namespace msm2::assets {class InstalledImage;}
namespace tse {
class Msm2Memory;
class Msm2Heap;
class Msm2Settings;
class Msm2SettingsHost {
public:
    explicit Msm2SettingsHost(const std::string& gameDir);
    ~Msm2SettingsHost();
    Msm2SettingsHost(const Msm2SettingsHost&)=delete;
    Msm2SettingsHost& operator=(const Msm2SettingsHost&)=delete;
    bool initializeSettings();
    msm2::assets::InstalledImage& image();
    Msm2Memory& memory();
    Msm2Heap& heap();
    Msm2Settings& settings();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace tse
