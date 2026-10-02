#include "camera_shake.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

#include "msm2/state.h"

namespace cs = msm2::camerashake;

namespace msm2host {

HostShakes::HostShakes(const std::string& path, uint32_t (&rng)[4]) : rng_(rng) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("HostShakes: cannot open " + path);
    const std::vector<char> b{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    uint32_t count;
    if (b.size() < 12 || std::memcmp(b.data(), "TSCS0001", 8) != 0) throw std::runtime_error("HostShakes: not TSCS0001: " + path);
    std::memcpy(&count, b.data() + 8, 4);
    constexpr size_t kEntry = 8 + sizeof(cs::Data);
    if (b.size() != 12 + count * kEntry) throw std::runtime_error("HostShakes: bad size: " + path);
    for (uint32_t i = 0; i < count; i++) {
        uint64_t id;
        cs::Data d;
        std::memcpy(&id, b.data() + 12 + i * kEntry, 8);
        std::memcpy(&d, b.data() + 12 + i * kEntry + 8, sizeof d);
        configs_[id] = d;
    }
}

void HostShakes::reset() {
    handles_.fill(0);
    frame_ = 0;
    replaceable_ = 0;
}

uint32_t HostShakes::spawn(uint64_t asset, bool stopPrev, bool flag) {
    const auto it = configs_.find(asset);
    if (it == configs_.end()) throw std::logic_error("HostShakes: no CameraShakingConfig asset " + std::to_string(asset));
    if (stopPrev)
        if (cs::Instance* s = resolve(replaceable_)) cs::Stop(*s, s->Config.FadeoutDuration);
    for (uint32_t slot = 0; slot < handles_.size(); slot++) {
        if (handles_[slot] & 1) continue;
        handles_[slot] = ((((handles_[slot] >> 17) + 1) * 0x10000u) | slot) * 2u | 1u;
        cs::Instance& s = pool_[slot];
        cs::Reset(s, msm2::state::Xorshift128(rng_));
        const cs::Params p{1.0f, -1.0f, -1.0f, {0.0f, 0.0f, 0.0f}, 0, flag};
        cs::Init(s, 0xffffffffu, it->second, &p, false);
        if (stopPrev && s.Config.Duration < 0.0f) replaceable_ = handles_[slot];
        return handles_[slot];
    }
    return 0;
}

cs::Instance* HostShakes::resolve(uint32_t h) {
    if (!(h & 1) || (h >> 17) == 0 || (h & 0x1fffe) >= 0x20) return nullptr;
    const uint32_t slot = h >> 1 & 0xffff;
    return handles_[slot] == h ? &pool_[slot] : nullptr;
}

void HostShakes::stop(uint32_t h, float fadeout) {
    if (cs::Instance* s = resolve(h)) cs::Stop(*s, fadeout);
}

void HostShakes::release(uint32_t h) {
    cs::Instance* s = resolve(h);
    if (!s) return;
    cs::Stop(*s, s->Config.FadeoutDuration);
    handles_[h >> 1 & 0xffff] &= ~1u;
}

void HostShakes::update(float dt, uint32_t frame, msm2::Mat4& camera, float fov) {
    const uint32_t last = frame_;
    frame_ = frame;
    if (dt > 0.0001f || last != frame)
        for (const uint32_t h : handles_)
            if (cs::Instance* s = resolve(h); s && cs::Tick(*s, 0, dt, int32_t(frame))) release(h);
    const msm2::Vec3 at{camera.r[3].x, camera.r[3].y, camera.r[3].z};
    for (const uint32_t h : handles_)
        if (cs::Instance* s = resolve(h); s && (s->ViewportMask & 1)) cs::Envelope(*s, 0, camera, fov, s->Source, at);
}

}  // namespace msm2host
