#include "tminput.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

#include "msm2/tm_input.h"

namespace msm2host {

using namespace msm2;
namespace in = msm2::input;
namespace st = msm2::state;

namespace {

constexpr uint32_t kCamX = 0x5404c1eb, kCamY = 0x2303f17d;  // the actions 0x1059910 reads
constexpr uint32_t kMoveSlow = 0xcf8dea56;
constexpr uint32_t kJump = 0xd69724b0, kWallRunTag = 0x74465ea1;
constexpr float kLockLimit = 0.8f;                          // .data 0x99e83a0
constexpr bool kRollHoldAlways = true;                      // .data 0x99e7a04 (1 in every recording)

bool idDown(const RawPad& p, int id) {
    switch (id) {
        case 1: return p.buttons & 0x0001;   // Up
        case 2: return p.buttons & 0x0002;   // Down
        case 3: return p.buttons & 0x0004;   // Left
        case 4: return p.buttons & 0x0008;   // Right
        case 5: return p.buttons & 0x1000;   // A
        case 6: return p.buttons & 0x2000;   // B
        case 7: return p.buttons & 0x4000;   // X
        case 8: return p.buttons & 0x8000;   // Y
        case 9: return p.buttons & 0x0100;   // LB
        case 10: return p.buttons & 0x0200;  // RB
        case 11: return p.lt > 30;           // LT
        case 12: return p.rt > 30;           // RT
        case 13: return p.buttons & 0x0040;  // LS
        case 14: return p.buttons & 0x0080;  // RS
    }
    throw std::runtime_error("button id " + std::to_string(id) + " has no pad input");
}

// A binding is held while every one of its button ids is.
bool held(const in::ButtonCache& c, uint32_t slot, const RawPad& p) {
    const uint32_t s = 0x9d8 + slot * 0x78;
    bool any = false;
    for (int w = 0; w < 3; w++) {
        const uint64_t m = c.get<uint64_t>(s + 8 + w * 8);
        for (int b = 0; b < 64; b++) {
            if (!(m >> (63 - b) & 1)) continue;
            if (!idDown(p, w * 64 + b)) return false;
            any = true;
        }
    }
    return any;
}

// fn_348a6b0's magnitude of two axes.
float magnitude(float x, float y) {
    const float sq = y * y + x * x;
    const float r = std::sqrt(sq > 0.0f ? sq : 0.0f);
    return r < 1.0f ? r : 1.0f;
}

}  // namespace

struct CacheEnv final : in::ButtonCacheEnv {
    const HostTmInput& h;
    explicit CacheEnv(const HostTmInput& h) : h(h) {}
    std::optional<uint16_t> State(uint32_t slot) override {
        if (!h.cache_.get<uint64_t>(0x9d8 + slot * 0x78 + 0x30)) return std::nullopt;
        const bool now = held(h.cache_, slot, h.pad_), before = held(h.cache_, slot, h.prevPad_);
        return static_cast<uint16_t>((now ? 0x100 : 0) | (now && !before ? 1 : 0));
    }
    bool ShareInput(uint32_t, uint32_t) override {
        throw std::runtime_error("Consume with the shared-input rule (0x14777b0) is not ported");
    }
};

struct StickSource final : stick::Source {
    const HostTmInput& h;
    TmInputHost& host;
    StickSource(const HostTmInput& h, TmInputHost& host) : h(h), host(host) {}
    bool override_stick(Vec3*, float*, float*) override { return false; }
    bool transform(Vec3*, float*) override { return false; }
    bool has_input() override { return true; }
    bool has_device() override { return true; }
    float lock_time() override { return 0.0f; }
    float lock_limit() override { return kLockLimit; }
    float axis(uint32_t hash, float window) override { return h.axis(hash, window); }
    // kMoveSlow has no known pad binding: 0x29de910 read it not held on all 982 recorded calls (dev buttons3,
    // harness-stick2; A or B down on 22 of them).
    bool action_held(uint32_t hash) override {
        if (hash == kMoveSlow) return false;
        throw std::runtime_error("stick halve action " + std::to_string(hash) + " is not ported");
    }
    bool radial_deadzone() override { return h.radial_; }
    Vec3 up() override { return host.up(); }
    Mat3 camera() override { return host.camera(); }
};

struct TmEnv final : st::TmInputEnv {
    HostTmInput& h;
    TmInputHost& host;
    TmEnv(HostTmInput& h, TmInputHost& host) : h(h), host(host) {}
    float StickMagnitude() override { return magnitude(h.axis(stick::kMoveX, 0.0f), h.axis(stick::kMoveY, 0.0f)); }
    Vec3 Up() override { return host.up(); }
    Vec3 StickWorldDir(const Vec3& up, float* mag, float* ang) override {
        const stick::Args a{true, 0.02f, 0.12f, &up, stick::kMoveX, stick::kMoveY, false, true, 0};
        return h.stickWorld(a, mag, ang, host);
    }
    bool InputEnabled() override { return true; }
    void Track(const Vec3&, Vec3*, float*, const Vec3&, float*) override {}
    uint32_t MacroFlags() override { return host.macroFlags(); }
    bool MacroF82() override { return host.macroF82(); }
    void LockMask(uint32_t out[4]) override { host.lockMask(out); }
    float CameraStick() override { return h.cameraStick(); }
    bool Down(uint32_t hash, bool b) override { return h.down(hash, b); }
    uint8_t GameSetting(uint32_t id) override { return h.setting(id); }
    bool Pressed(uint32_t hash, float window, bool a4) override { return h.pressed(hash, window, a4, false); }
    void Consume(uint32_t hash) override { h.consume(hash, 0.0f, 0, false); }
    bool LocalF134Clear() override { return host.localF134Clear(); }
    bool Gate() override { return host.gate(); }
    bool WingsuitInputTest() override { return host.wingsuitInputTest(); }
    bool AbilityBusy(uint32_t k) override { return host.abilityBusy(k); }
    void AddLock(uint32_t index, uint32_t set, float time) override { host.addLock(index, set, time); }
    int32_t MoverMode() override { return host.moverMode(); }
    void F27cc0() override {}
    bool CacheF1c0() override { return host.cacheF1c0(); }
    void Block(uint32_t hash, bool on) override { h.block(hash, on); }
    bool InAirTrick() override { return host.inAirTrick(); }
    bool RollHoldAlways() override { return kRollHoldAlways; }
};

HostTmInput::HostTmInput(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open input snapshot " + path);
    const std::vector<uint8_t> b{std::istreambuf_iterator<char>(f), {}};
    size_t o = 0;
    auto take = [&](void* dst, size_t n) {
        if (o + n > b.size()) throw std::runtime_error("input snapshot truncated: " + path);
        std::memcpy(dst, b.data() + o, n);
        o += n;
    };
    char magic[8];
    take(magic, 8);
    if (std::memcmp(magic, "TSBTN002", 8) != 0) throw std::runtime_error("bad input snapshot magic: " + path);
    take(&startTime_, 8);
    take(cache_.b, sizeof cache_.b);
    uint8_t flags[4];
    take(flags, 4);
    g50cf8_ = flags[0] != 0;
    radial_ = flags[1] != 0;
    uint32_t n;
    take(&n, 4);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t id;
        uint8_t v[4];
        take(&id, 4);
        take(v, 4);
        settings_[id] = v[0];
    }
}

void HostTmInput::frame(const RawPad& pad, double now, double inputDt) {
    prevPad_ = started_ ? pad_ : RawPad{};
    pad_ = pad;
    started_ = true;
    now_ = now;
    float x, y;
    in::MoveStick(pad.lx, pad.ly, &x, &y);
    moveX_.frame(x, inputDt);
    moveY_.frame(y, inputDt);
    in::CameraStick(pad.rx, pad.ry, radial_, &x, &y);
    camX_.frame(x, inputDt);
    camY_.frame(y, inputDt);
    jump_.frame(analogAbove(kJump, 0.0f) ? 1.0f : 0.0f, inputDt);
    wallRun_.frame(value(kWallRunTag), inputDt);
    CacheEnv env(*this);
    in::ButtonCacheUpdate(cache_, now, inputDt, env);
}

void HostTmInput::update(st::TransitionManager& tm, const st::FrameClock& clk, TmInputHost& host) {
    TmEnv env(*this, host);
    st::TmUpdateInput(tm, clk, now_, env);
}

uint8_t HostTmInput::setting(uint32_t id) const {
    auto it = settings_.find(id);
    if (it == settings_.end()) throw std::runtime_error("game setting " + std::to_string(id) + " not in snapshot");
    return it->second;
}

float HostTmInput::axis(uint32_t action, float window) const {
    switch (action) {
        case stick::kMoveX: return moveX_.read(window);
        case stick::kMoveY: return moveY_.read(window);
        case kCamX: return camX_.read(window);
        case kCamY: return camY_.read(window);
    }
    throw std::runtime_error("Input_Axis for action " + std::to_string(action));
}

float HostTmInput::value(uint32_t action) const {
    if (action == stick::kMoveX || action == stick::kMoveY || action == kCamX || action == kCamY) return axis(action, 0.0f);
    const uint32_t n = cache_.get<uint32_t>(0x27e8);
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t s = 0x9d8 + i * 0x78;
        if (cache_.get<uint32_t>(s + 0x20) != action || !cache_.get<uint64_t>(s + 0x30)) continue;
        float sum = 0.0f;
        for (int w = 0; w < 3; w++) {
            const uint64_t m = cache_.get<uint64_t>(s + 8 + w * 8);
            for (int b = 0; b < 64; b++) {
                if (!(m >> (63 - b) & 1)) continue;
                const int id = w * 64 + b;
                if (id != 11 && id != 12)
                    throw std::runtime_error("analog value of button id " + std::to_string(id) + " is not ported");
                float v;
                in::Trigger(id == 11 ? pad_.lt : pad_.rt, &v);
                sum += v;
            }
        }
        return sum;
    }
    throw std::runtime_error("no bound slot for action " + std::to_string(action));
}

bool HostTmInput::analogAbove(uint32_t action, float threshold) const {
    const float t = std::fabs(threshold);
    if (action == stick::kMoveX || action == stick::kMoveY || action == kCamX || action == kCamY)
        return std::fabs(axis(action, 0.0f)) > t;
    const uint32_t n = cache_.get<uint32_t>(0x27e8);
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t s = 0x9d8 + i * 0x78;
        if (cache_.get<uint32_t>(s + 0x20) != action || !cache_.get<uint64_t>(s + 0x30)) continue;
        float sum = 0.0f;
        bool button = false;
        for (int w = 0; w < 3; w++) {
            const uint64_t m = cache_.get<uint64_t>(s + 8 + w * 8);
            for (int b = 0; b < 64; b++) {
                if (!(m >> (63 - b) & 1)) continue;
                const int id = w * 64 + b;
                if (id == 11 || id == 12) {
                    float v;
                    in::Trigger(id == 11 ? pad_.lt : pad_.rt, &v);
                    sum += v;
                    continue;
                }
                if (t != 0.0f) throw std::runtime_error("Input_AnalogAbove of a button source above a nonzero threshold");
                button = button || idDown(pad_, id);
            }
        }
        return button || std::fabs(sum) > t;
    }
    throw std::runtime_error("no bound slot for action " + std::to_string(action));
}

float HostTmInput::stickPolar(float* angle) const {
    const float x = value(stick::kMoveX), y = value(stick::kMoveY);
    *angle = Atan2(x, y);
    return magnitude(x, y);
}

float HostTmInput::cameraStick() const { return magnitude(axis(kCamX, 0.0f), axis(kCamY, 0.0f)); }

bool HostTmInput::pressed(uint32_t action, float window, bool evenConsumed, bool sinceDown) const {
    return in::ButtonPressed(cache_, action, window, evenConsumed, sinceDown, now_);
}

bool HostTmInput::down(uint32_t action, bool downOnly) const { return in::ButtonDown(cache_, action, downOnly); }

bool HostTmInput::tapped(uint32_t action, float window, float maxHold) const {
    return in::ButtonTapped(cache_, action, window, maxHold, false, false, now_);
}

void HostTmInput::consume(uint32_t action, float window, uint32_t skipAction, bool shared) {
    CacheEnv env(*this);
    in::ButtonConsume(cache_, action, window, skipAction, shared, g50cf8_, now_, env);
}

void HostTmInput::block(uint32_t action, bool on) { in::ButtonBlock(cache_, action, on); }

Vec3 HostTmInput::stickWorld(const stick::Args& a, float* mag, float* ang, TmInputHost& host) {
    StickSource src(*this, host);
    return stick::StickWorldDirection(src, a, mag, ang);
}

}  // namespace msm2host
