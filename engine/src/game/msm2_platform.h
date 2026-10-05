// MSM2's PC platform answers in the standalone engine: the Steam and Nixxes-settings queries the shipped game
// makes through steam_api64 and the Windows registry, answered from the engine's own settings file
// (msm2-platform.ini, seeded from engine/config/msm2-platform.ini). Every key the game reads must be present;
// the game's own writes go back to the same file.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "msm2/platform.h"
#include "../msm2/win32.h"

namespace tse {
class Msm2SettingsHost;
class Msm2FileSystem;
// Registry keys: the game's key HKCU\Software\Insomniac Games\Marvel's Spider-Man 2 is [Settings] and its subkey X
// [Settings\X]; any other key is the section named by its full path (e.g. [HKLM\SOFTWARE\Microsoft\Cryptography]).
// A value is a REG_DWORD integer, or a REG_SZ string written `sz:text`.
class Msm2Platform final : public msm2::platform::SettingsStore,public Win32Registry {
public:
    explicit Msm2Platform(std::string path);  // throws when the file is missing or malformed
    ~Msm2Platform() override;
    static std::string defaultPath();  // $XDG_CONFIG_HOME (or ~/.config)/trevorswing/msm2-platform.ini
    const std::string& path() const;
    bool steamInitialized() const;           // [Steam] Initialized: SteamAPI_Init succeeded (ISteamApps exists)
    const std::string& steamLanguage() const;  // [Steam] GameLanguage: ISteamApps::GetCurrentGameLanguage
    // Any [Steam] key (AppId, AccountId, UserName, Dlc); fails when it is missing.
    const std::string& steamValue(const std::string& key);
    bool TryGetInt(const char* key,int32_t section,int32_t& value) override;
    bool SetInt(const char* key,int32_t section,int32_t value) override;
    void Load(const std::function<void(const std::string& path)>& key,
              const std::function<void(const std::string& path,const std::string& name,uint32_t type,
                                       const std::vector<uint8_t>& data)>& value) override;
    void CreateKey(const std::string& path) override;
    void SetValue(const std::string& path,const std::string& name,uint32_t type,const std::vector<uint8_t>& data) override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
int64_t PerformanceCounter();  // Wine's QueryPerformanceCounter: CLOCK_MONOTONIC_RAW in 100 ns (10 MHz)
double PerformanceFrequency();  // 315b160: QueryPerformanceFrequency as a double, Wine's 10 MHz
// GameModeControl::vf32 3507b20 (application vf2 3507670 in pre-init): runtime AssetManager Audio/Text.
void SelectLanguages(Msm2SettingsHost&,Msm2FileSystem&,Msm2Platform&);
// The two Cryptography::BCryptor objects (.data bae9030) over the platform's BCrypt: AES-GCM and RNG providers.
class Msm2Cryptors final {
public:
    explicit Msm2Cryptors(uint64_t imageBase);  // static initializer 25e230
    ~Msm2Cryptors();
    bool initialize();  //29e6c40
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}  // namespace tse
