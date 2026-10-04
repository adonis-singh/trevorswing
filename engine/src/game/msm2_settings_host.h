// Actor settings startup services over installed data, real memory and OS synchronization.
#pragma once
#include <memory>
#include <cstdint>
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
    uint32_t registerMainThread(); //3083b80 over installed module counter and actual host-thread TLS.
    bool isMainThread(); //30838d0; never registers a thread as a query side effect.
    msm2::assets::InstalledImage& image();
    Msm2Memory& memory();
    Msm2Heap& heap();
    Msm2Settings& settings();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace tse
