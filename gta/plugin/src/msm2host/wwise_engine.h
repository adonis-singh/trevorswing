// MSM2's own Wwise sound engine (Wwise 2022.1, statically linked into Spider-Man2.exe and exported by it), run inside
// GTA's process from the player's install (exe_image.h). It is set up the way MSM2's Sound::Initialize (0x2d2c090)
// sets it up, with MSM2's settings, plays MSM2's soundbanks from the install and renders on its own audio thread to a
// WASAPI stream of GTA's process (Wine's), next to GTA's own audio. Streamed media are read from the install's
// archives by a low-level IO hook of the host's (the role of MSM2's 0x9f73e08). docs/re/hero-audio.md.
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
#include "msm2/event_lookup.h"

namespace msm2host {

struct AkVec3 {
    float x, y, z;
};

// Wwise's id of a name: FNV-1 of the lower-case name (AK::SoundEngine::GetIDFromString; MSM2's 0x307b760).
inline uint32_t WwiseId(const char* name) {
    uint32_t h = 2166136261u;
    for (const char* c = name; *c; ++c) {
        h *= 16777619u;
        h ^= static_cast<uint8_t>(*c >= 'A' && *c <= 'Z' ? *c - 'A' + 'a' : *c);
    }
    return h;
}

class WwiseEngine {
public:
    // logPath: Wwise's own monitor messages (AK::Monitor::SetLocalOutput), bank loads and the IO hook's opens.
    WwiseEngine(const std::string& msm2Dir, const std::string& tlsDllPath, const std::string& logPath);
    ~WwiseEngine();

    // sound\banks\<name>.soundbank (its Wwise bank from BKHD on), loaded and kept until the engine ends.
    void loadBank(const std::string& name);
    // The bank MSM2's event lookup (sound/banks/Events.wwiselookup) names for the event, unless loaded already. False
    // for an event the lookup lacks (MSM2's SourcePost does not post one: its bank metadata is missing).
    bool loadBankOf(uint32_t event);
    void registerObject(uint64_t obj, const char* name);
    void defaultListeners(const std::vector<uint64_t>& listeners);
    void addListener(uint64_t emitter, uint64_t listener);
    // MSM2's Wwise Motion output (0x2d2baf0: AddOutput(AkOutputSettings("Wwise_Motion"), listeners {listener})):
    // its device is MSM2's own NixxesAkMotionSink plugin, which publishes the pad's motor levels (rumble()).
    void addMotionOutput(uint64_t listener);
    void setPosition(uint64_t obj, const AkVec3& pos, const AkVec3& front, const AkVec3& up);
    // The object's aux sends (bus, level), each instantiated on the game object `on` (AkAuxSendValue::listenerID).
    void auxSends(uint64_t obj, const std::vector<std::pair<uint32_t, float>>& sends, uint64_t on);
    // The playing id; 0 when Wwise refused it or the lookup lacks the event. A Wwise event whose bank is not loaded
    // loads it first (loadBankOf).
    uint32_t post(uint32_t event, uint64_t obj);
    void trigger(uint32_t trigger, uint64_t obj);
    void rtpc(uint32_t param, float value, uint64_t obj);  // obj ~0: the global value
    void setSwitch(uint32_t group, uint32_t value, uint64_t obj);
    void setState(uint32_t group, uint32_t value);
    void resetRtpc(uint32_t param, uint64_t obj);
    void stopAll(uint64_t obj);
    void outputVolume(float volume);  // the main output's volume, 0..1
    void render();                    // once per game frame: AK::SoundEngine::RenderAudio
    // The pad's motor levels MSM2's sound update would hand the pad this frame (0x2d50e74: the motion sink's peaks
    // when it published since the last call, NxInputImpl vf72 0x31c12f0 clamping them to [0, 1]); false: no publish.
    bool rumble(float& left, float& right);

    struct LowLevelIO;  // the IO hook, defined in the .cpp
    struct Api;         // the exported functions used

private:
    FILE* log_;
    std::unique_ptr<ExeImage> exe_;
    msm2::assets::Archives archives_;
    std::unique_ptr<LowLevelIO> io_;
    std::unique_ptr<Api> ak_;
    std::unique_ptr<msm2::audio::EventLookup> lookup_;
    std::unordered_map<uint64_t, bool> loadedBanks_;  // bank asset ids
    std::vector<std::unique_ptr<uint8_t, void (*)(uint8_t*)>> banks_;
    void loadBankBytes(const std::vector<uint8_t>& asset, const std::string& name);
};

}  // namespace msm2host
