#include "rumble.h"

#include <cstring>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace msm2host {

namespace {
// Wwise ids are FNV-1 hashes of the lower-case name (data/msm2/wwise_names.tsv).
uint32_t WwiseId(const char* name) {
    uint32_t h = 2166136261u;
    for (const char* c = name; *c; ++c) {
        h *= 16777619u;
        h ^= static_cast<uint8_t>(*c >= 'A' && *c <= 'Z' ? *c - 'A' + 'a' : *c);
    }
    return h;
}
constexpr float kAudioFrame = 512.0f / 48000.0f;  // MSM2's Wwise frame (docs/re/wwise.md: 512 samples at 48 kHz)
}  // namespace

void Rumble::load(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open the haptic bake " + path);
    char magic[8];
    uint32_t count;
    in.read(magic, 8).read(reinterpret_cast<char*>(&count), 4);
    if (!in || std::memcmp(magic, "TSRM0001", 8) != 0) throw std::runtime_error(path + ": not TSRM0001");
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t head[4];
        in.read(reinterpret_cast<char*>(head), sizeof head);
        Bake& b = bakes_[head[0]];
        byName_[head[1]] = head[0];
        b.frames = head[2], b.loop = head[3];
        b.data.resize(size_t(b.frames) * kFrameFloats);
        in.read(reinterpret_cast<char*>(b.data.data()), std::streamsize(b.data.size() * sizeof(float)));
        if (!in) throw std::runtime_error(path + ": truncated");
    }
    // The loops' _STOP events, by name (the bake keeps ids only).
    for (const char* loop : {"HAP_Hero_Swing_LP", "HAP_Hero_Dive_LP", "HAP_Wing_Suit_LP", "HAP_Wing_Suit_Slipstream_LP",
                             "HAP_Hero_Slingshot_Tension_LP", "HAP_Hero_Traversal_Tricks_Slide"})
        stops_[WwiseId((std::string(loop) + "_STOP").c_str())] = WwiseId(loop);
}

void Rumble::post(uint32_t event) {
    pending_.push_back(event);
    postedNext_.push_back(event);
}

void Rumble::actorEvent(uint32_t hash, const uint8_t* payload) {
    // Peter's Conduit responses with haptic events (hero_aud_shared_spiderhero.conduit, Peter's suit conduit; the
    // take's cond_sound hook for HandplantEvent and the charge jump). Every filter also requires the local hero.
    struct Response {
        uint32_t hash;
        const char* event;
    };
    static const Response kResponses[] = {
        {0x4bda4014, "HAP_Hero_Swing_LP"},                   // PlayerSwingStartEvent
        {0xcdd16db5, "HAP_Hero_Swing_LP_STOP"},              // PlayerSwingCompleteEvent
        {0xef6e3c2a, "HAP_Hero_Web_Swing_Traversal_Shoot"},  // HeroRopeFiredEvent
        {0x0b47a06a, "HAP_Hero_Land_gen"},                   // HeroOnLandEvent
        {0x2d62526c, "HAP_Hero_Land_Roll"},                  // HandspringExitOnEvent (the host passes the roll's only)
        {0xe944bdd7, "HAP_HERO_hand_default_plant"},         // HandplantEvent (clip)
        {0xf1554854, "HAP_Hero_Dive_LP"},                    // HeroDiveStartEvent
        {0x54595073, "HAP_Hero_Dive_LP_STOP"},               // HeroDiveEndEvent
        {0x90f87a42, "HAP_Hero_Dive_Impact"},                // HeroDiveImpactEvent
        {0xe2d240ca, "HAP_Wing_Suit_LP"},                    // HeroWingsuitStartEvent
        {0x09e4ff0a, "HAP_Wing_Suit_LP_STOP"},               // HeroWingsuitStopEvent
        {0xda6c3af3, "HAP_Wing_Suit_Slipstream_LP"},         // WingsuitSlipstreamEnterEvent
        {0xda6c3af3, "HAP_Wing_Suit_Slipstream_Enter"},
        {0x89bc39c2, "HAP_Wing_Suit_Slipstream_LP_STOP"},    // WingsuitSlipstreamExitEvent
        {0x89bc39c2, "HAP_Wing_Suit_Slipstream_Exit"},
        {0x23a215dc, "HAP_Hero_Jump_Charge_Charging"},       // HeroJumpChargeStart
        {0x1ba4fc2e, "HAP_Hero_Jump_Charge_Abort"},          // HeroJumpChargeEnd
        {0xbfd0639a, "HAP_Hero_Swing_Release_Jump_High"},    // HeroWebSwingJumpHighEvent
        {0xe5b5a000, "HAP_Hero_Swing_Release_Jump_Medium"},  // HeroWebSwingJumpMediumEvent
        {0x3f77347e, "HAP_Hero_Swing_Release_Jump_Medium"},  // HeroWebSwingJumpLowEvent
        {0x28a12f2b, "HAP_Hero_Swing_Release_Jump_Let_Go"},  // HeroWebSwingLetGoEvent
        {0xdad04fc5, "HAP_Hero_Swing_Release_Jump_Let_Go"},  // HeroWebSwingLetGoLowEvent
        {0xa8c72762, "HAP_Hero_Swing_Release_Jump_Let_Go"},  // HeroWebSwingLetGoMediumEvent
        {0xe386aee5, "HAP_Hero_Swing_Release_Jump_Let_Go"},  // HeroWebSwingLetGoHighEvent
        {0x70e48e0e, "HAP_Hero_Swing_Hit_Building"},         // HeroWallRunImpactEvent
        {0xb2d0c359, "HAP_Hero_Slingshot_Launch"},           // HeroSlingshotPlantLaunchEvent
        {0x6cf989ce, "HAP_Hero_Slingshot_Tension_LP_STOP"},  // HeroSlingshotPlantCancelEvent
        {0x46e8149e, "HAP_Hero_Parry"},                      // HeroParriedAttackerEvent
        {0x0fb573a8, "HAP_Hero_Traversal_Tricks_Whooshes"},  // StartAirTrickEvent
        {0x8d92bc1b, "HAP_Hero_Traversal_Tricks_Whooshes"},  // AirTrickSpinStartEvent
        {0x0d89b467, "HAP_Hero_Traversal_Tricks_Whooshes"},  // AirTrickRevolutionEvent (clip)
        {0x2c38e1a9, "HAP_Hero_Traversal_Tricks_Whooshes"},  // AirTrickTransitionOnEvent (clip)
    };
    auto field = [&](uint32_t offset) {
        uint32_t v;
        std::memcpy(&v, payload + offset, 4);
        return v;
    };
    if (hash == 0x2903bc21) {  // HeroOnJumpEvent: LaunchState (+0x138, enum 0x95fb0cbb) kStationary 3 or kRun 0
        const uint32_t launch = field(0x138);
        if (launch == 3 || launch == 0) post(WwiseId("HAP_Hero_Jump_gen"));
        return;
    }
    if (hash == 0x66e6ec03) {  // HeroPointLaunchEvent: LaunchPower (+0x138, enum 0xfa034b7d) kMax 2 also posts Perfect
        if (field(0x138) == 2) post(WwiseId("HAP_Hero_Jump_Point_Launch_Perfect"));
        post(WwiseId("HAP_Hero_Jump_Point_Launch_Standard"));
        return;
    }
    for (const Response& r : kResponses)
        if (r.hash == hash) post(WwiseId(r.event));
}

void Rumble::clipSound(uint32_t nameCrc) {
    if (const auto it = byName_.find(nameCrc); it != byName_.end()) post(it->second);
}

void Rumble::clear() {
    voices_.clear();
    pending_.clear();
    posted_.clear();
    postedNext_.clear();
    sink_ = {};
    clock_ = 0;
    std::memset(published_, 0, sizeof published_);
    motors_ = {};
}

Rumble::Motors Rumble::frame(float dt) {
    posted_ = std::exchange(postedNext_, {});
    motors_.sent = false;
    for (clock_ += dt; clock_ >= kAudioFrame; clock_ -= kAudioFrame) {
        for (uint32_t e : pending_) {
            if (const auto s = stops_.find(e); s != stops_.end())
                std::erase_if(voices_, [&](const Voice& v) { return v.event == s->second; });
            if (const auto b = bakes_.find(e); b != bakes_.end()) voices_.push_back({e, &b->second, 0});
        }
        pending_.clear();
        if (!voices_.empty()) {
            // The Motion bus's output is the sum of the events' device outputs (each baked alone; the bus's limiter
            // and ducking act on the sum in MSM2, so overlapping events are the approximation here).
            float mix[2 * kSamples] = {};
            float volPrev = 0, volNext = 0;
            for (const Voice& v : voices_) {
                const float* f = v.bake->data.data() + size_t(v.frame) * kFrameFloats;
                volPrev = f[0], volNext = f[1];
                for (uint32_t i = 0; i < 2 * kSamples; ++i) mix[i] += f[2 + i];
            }
            msm2::rumble::Consume(sink_, {mix, 2, kSamples}, volPrev, volNext);
            for (Voice& v : voices_) ++v.frame;
            std::erase_if(voices_, [](Voice& v) {
                if (v.frame < v.bake->frames) return false;
                if (v.bake->loop == kNoLoop) return true;
                v.frame = v.bake->loop;
                return false;
            });
        }
        if (msm2::rumble::FrameEnd(sink_, published_)) {
            motors_.left = msm2::rumble::PadMotor(published_[0]);
            motors_.right = msm2::rumble::PadMotor(published_[1]);
            motors_.sent = true;
        }
    }
    return motors_;
}

}  // namespace msm2host
