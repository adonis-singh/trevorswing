// MSM2's own Wwise sound engine (Wwise 2022.1, statically linked into Spider-Man2.exe and exported by it), run inside
// GTA's process from the player's install (exe_image.h). It is set up the way MSM2's Sound::Initialize (0x2d2c090)
// sets it up, with MSM2's settings, plays MSM2's soundbanks from the install and renders on its own audio thread to a
// WASAPI stream of GTA's process (Wine's), next to GTA's own audio. Streamed media are read from the install's
// archives by a low-level IO hook of the host's (the role of MSM2's 0x9f73e08). docs/re/wwise-host.md.
#pragma once
#include <condition_variable>
#include <cstdio>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include "exe_image.h"
#include "msm2/assets.h"

namespace msm2host {

struct AkVec3 {
    float x, y, z;
};

class WwiseEngine {
public:
    // logPath: Wwise's own monitor messages (AK::Monitor::SetLocalOutput) and the IO hook's opens.
    WwiseEngine(const std::string& msm2Dir, const std::string& tlsDllPath, const std::string& logPath);
    ~WwiseEngine();

    // sound\banks\<name>.soundbank (its Wwise bank from BKHD on), loaded and kept until the engine ends.
    void loadBank(const std::string& name);
    void registerObject(uint64_t obj, const char* name);
    void setListener(uint64_t obj);  // the default listener
    void setPosition(uint64_t obj, const AkVec3& pos, const AkVec3& front, const AkVec3& up);
    uint32_t post(uint32_t event, uint64_t obj);  // the playing id; 0 when Wwise refused the event
    void rtpc(uint32_t param, float value, uint64_t obj);
    void setSwitch(uint32_t group, uint32_t value, uint64_t obj);
    void setState(uint32_t group, uint32_t value);
    void outputVolume(float volume);  // the main output's volume, 0..1
    void render();                    // once per game frame: AK::SoundEngine::RenderAudio

    struct LowLevelIO;  // the IO hook, defined in the .cpp

private:
    template <class F> F api(const char* name) const { return reinterpret_cast<F>(exe_->exported(name)); }
    FILE* log_;
    std::unique_ptr<ExeImage> exe_;
    msm2::assets::Archives archives_;
    std::unique_ptr<LowLevelIO> io_;
    std::vector<std::unique_ptr<uint8_t, void (*)(uint8_t*)>> banks_;
};

}  // namespace msm2host
