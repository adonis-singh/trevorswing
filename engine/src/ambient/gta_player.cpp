#include "tse/gta_player.h"

#include <cstdlib>
#include <cstring>

#include "tse/gta_image.h"

namespace tse {

namespace {
constexpr uint64_t kPed = 0, kModelInfo = 0x2000, kPlayerInfo = 0x2100, kInfo = 0x2400, kSize = 0x2500;
constexpr float kBoxMin[3] = {-0.609518f, -0.25f, -1.3f}, kBoxMax[3] = {0.609981f, 0.25f, 0.945f};

template <class T>
void put(uint8_t* p, T v) {
    std::memcpy(p, &v, sizeof v);
}
}  // namespace

GtaPlayer::GtaPlayer() : mem_(static_cast<uint8_t*>(std::aligned_alloc(16, kSize))) {
    std::memset(mem_, 0, kSize);
    const uint64_t base = reinterpret_cast<uint64_t>(mem_);
    put(mem_ + kPed, gtaAddr(0x2703400));
    put(mem_ + kPed + 0x20, base + kModelInfo);
    put(mem_ + kPed + 0x10a8, base + kPlayerInfo);
    put<uint8_t>(mem_ + kPed + 0x278, 1);
    std::memcpy(mem_ + kModelInfo + 0x30, kBoxMin, 12);
    std::memcpy(mem_ + kModelInfo + 0x40, kBoxMax, 12);
    put(mem_ + kInfo + 8, base + kPed);
    put(reinterpret_cast<uint8_t*>(gtaAddr(0x434a958)), base + kInfo);
}

GtaPlayer::~GtaPlayer() {
    put<uint64_t>(reinterpret_cast<uint8_t*>(gtaAddr(0x434a958)), 0);
    std::free(mem_);
}

void GtaPlayer::set(const float position[3], const float velocity[3]) {
    std::memcpy(mem_ + kPed + 0x90, position, 12);
    std::memcpy(mem_ + kPed + 0x210, velocity, 12);
}
}  // namespace tse
