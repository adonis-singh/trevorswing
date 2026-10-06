// MSM2's controller rumble on the host (docs/re/rumble.md). MSM2 rumbles by playing haptic Wwise events on its
// Wwise Motion device; the host plays MSM2's own device output for each haptic event (the bake, harness/rumble_bake.py:
// the rumble sink's input frames recorded from MSM2 with each event played alone), sums the events playing, and runs
// MSM2's rumble sink and pad stage (msm2/rumble_sink.h) on the 48 kHz / 512-sample audio clock. The motors are the
// peaks of the last audio frame finished before the game frame, as MSM2's sound update hands them to the pad.
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "msm2/rumble_sink.h"

namespace msm2host {

class Rumble {
public:
    void load(const std::string& path);  // TSRM0001
    // A haptic Wwise event (its id): plays from the next audio frame. An event without baked output (no motion
    // output in MSM2) plays nothing. A _STOP event ends its loop: the loop's voice continues with the _STOP's frames.
    void post(uint32_t event);
    // An MSM2 actor event (actor_events.h, its payload) or a hero graph clip event type (payload null): the haptic
    // events Peter's Conduits post for it (conduit\\characters\\hero\\hero_aud_shared_spiderhero and the suit's;
    // docs/re/rumble.md), if any.
    void actorEvent(uint32_t hash, const uint8_t* payload);
    // A hero graph SoundEvent (clip event 0x3609711f): its event name's crc32_name (field 0x9c64655a); posts the event
    // when it is a baked haptic event (MSM2 plays clip sound events through SoundSource 0x2d37b10).
    void clipSound(uint32_t nameCrc);
    // Advances the audio clock by dt seconds; the left / right motor values the pad holds after this game frame
    // (msm2::rumble::PadMotor), and whether MSM2's pad would have sent them this frame (a publish since the last).
    struct Motors {
        float left = 0, right = 0;
        bool sent = false;
    };
    Motors frame(float dt);
    void clear();  // stops every voice, resets the sink and the clock
    const std::vector<uint32_t>& posted() const { return posted_; }  // the events posted since the last frame()
    bool active() const { return !voices_.empty(); }

private:
    struct Bake {
        uint32_t frames;
        uint32_t loop;  // loop start frame, or kNoLoop
        std::vector<float> data;  // per frame: volPrev, volNext, left[512], right[512]
    };
    struct Voice {
        uint32_t event;
        const Bake* bake;
        uint32_t frame;
    };
    static constexpr uint32_t kNoLoop = 0xffffffffu;
    static constexpr uint32_t kSamples = 512;
    static constexpr uint32_t kFrameFloats = 2 + 2 * kSamples;
    std::unordered_map<uint32_t, Bake> bakes_;
    std::unordered_map<uint32_t, uint32_t> stops_;  // _STOP event -> its loop event
    std::unordered_map<uint32_t, uint32_t> byName_;  // crc32_name -> Wwise id
    std::vector<Voice> voices_;
    std::vector<uint32_t> pending_;  // posted since the last audio frame
    std::vector<uint32_t> posted_, postedNext_;
    msm2::rumble::Sink sink_;
    float clock_ = 0;
    float published_[4] = {};
    Motors motors_;
};

}  // namespace msm2host
