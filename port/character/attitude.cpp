#include "msm2/hero_attitude.h"
#include <bit>
#include "msm2/math.h"

namespace msm2::hero {
namespace {
constexpr float kLongTime = std::bit_cast<float>(0x7149f2cau);
float countdown(float value, float dt) { return value > dt || !(dt >= 0.f) ? float(sf(value) - dt) : 0.f; }
void bit(uint8_t& value, uint8_t mask, bool on) { value = uint8_t((value & ~mask) | (on ? mask : 0)); }
}
void AttitudeInit(Attitude& s) {
  s.mode = s.baseMode = s.count5c = s.count60 = s.count64 = 0;
  s.modeTime = s.time70 = s.time78 = s.time7c = s.time80 = 0.f;
  s.time68 = s.time6c = s.time74 = kLongTime;
  s.time84 = 100.f; s.flags88 = 0x18; s.flags89 &= 0xf0;
}
void AttitudePrepare(Attitude& s, float dt, const AttitudeInputs& i) {
  if (((s.flags88 & 0x20) || i.controlActive) && !(s.flags89 & 2) && !(1.f >= s.time6c)) {
    s.time68 = kLongTime; s.time70 = 0.f; return;
  }
  if (s.flags88 & 0x40) return;
  if (i.tmStateResets68 || (i.tmPresent && (i.tmFlags7d0 & 0x400))) s.time68 = 0.f;
  if (!(0.f >= s.time68) && i.component220Bit0) s.time68 = 0.f;
  if (i.component120Active) {
    if (i.combatTimerPresent) s.time78 = i.combatTimer > s.time78 ? i.combatTimer : s.time78;
    else if (s.time78 > dt || !(dt >= 0.f)) s.time78 = float(sf(s.time78) - dt);
    else s.time74 = s.time78 = 0.f;
  } else s.time78 = 0.f;
  s.time70 = s.flags88 & 0x10 ? countdown(s.time70, float(i.frameTime)) : 5.f;
  if (i.tmPresent && (i.tmFlags7d0 & 0x100)) {
    s.flags89 |= 8; s.time68 = kLongTime; s.time70 = s.time84 = 0.f;
  } else if (!(s.flags89 & 8)) s.time84 = float(sf(dt) + s.time84);
  if (i.profileMode) s.baseMode = *i.profileMode;
}
int32_t AttitudeSelect(Attitude& s, const AttitudeInputs& i) {
  if (.1f > s.time84) return 0;
  if (s.flags88 & 0x80) return 1;
  if ((s.flags88 & 2) || !(.0001f >= s.time80)) { s.time70 = 0.f; return 0; }
  if (s.flags88 & 1) return 1;
  if (s.count60 > 0) return 2;
  if (s.count5c > 0) return 1;
  if (s.count64 > 0) { s.time70 = 0.f; return 0; }
  float limit = 5.f;
  if (s.flags88 & 0x20) s.time68 = s.flags89 & 2 ? 0.f : 5.f;
  else s.flags89 &= uint8_t(~2);
  if (s.flags89 & 5) return 1;
  if (i.controlActive && !(s.flags89 & 2) && !(1.f >= s.time6c)) return 0;
  if (i.component2c8Count > 0 && i.mode148 && *i.mode148 == 1) limit = 1.5f;
  if (limit > s.time68 || ((s.flags88 & 8) && limit > s.time74) ||
      !(0.f >= s.time70) || !(0.f >= s.time7c)) return 1;
  return s.baseMode;
}
void AttitudePhaseA(Attitude& s, float dt, const AttitudeInputs& i) {
  AttitudePrepare(s, dt, i);
  const int32_t next = AttitudeSelect(s, i);
  if (next == s.mode) s.modeTime = float(sf(dt) + s.modeTime);
  else { s.mode = next; s.modeTime = 0.f; }
}
std::optional<uint32_t> AttitudeGraphTag(const Attitude& s, std::optional<uint32_t> current) {
  const uint32_t tag = s.mode ? 0xb5f3b93bu : 0xf467ab84u;
  return current && *current != tag ? std::optional<uint32_t>(tag) : std::nullopt;
}
void AttitudePhaseB(Attitude& s, float dt, const AttitudeInputs& i) {
  bit(s.flags88, 0x40, i.combat770); bit(s.flags88, 0x80, i.combat720);
  if (s.flags88 & 0x40) return;
  const float frame = float(i.frameTime);
  if (!(s.flags89 & 2)) s.time6c = float(sf(frame) + s.time6c);
  s.time68 = float(sf(frame) + s.time68); s.time74 = float(sf(frame) + s.time74);
  if (!(s.flags88 & 4)) { s.time7c = countdown(s.time7c, dt); s.time80 = countdown(s.time80, dt); }
  if ((uint32_t(s.mode) - 1 <= 1 && i.tmPresent && i.tmVf258) || (s.flags88 & 0x80)) s.time68 = 0.f;
  bit(s.flags88, 0x20, i.tmMode801); bit(s.flags89, 4, i.tmMode802);
  bit(s.flags89, 1, i.moverActorComponent);
  bit(s.flags88, 0x10, !i.mode148 || uint8_t(*i.mode148) <= 1);
}
}  // namespace msm2::hero
