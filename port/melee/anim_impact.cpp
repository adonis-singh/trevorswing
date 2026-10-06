// The hero's AnimImpactEventManager words (msm2/anim_impact.h): Init 0xaf44e0, kind 0xaf7d50, fire 0xaf8cb0.
#include "msm2/anim_impact.h"

#include <algorithm>

namespace msm2::animimpact {

Init AnimDamageInit(uint32_t clip, uint32_t move, const MoveFacts& m) {
  Init in;  // 0xaf4fc0
  in.clip = clip;
  in.targetCount = std::min(m.targetCount, 2);
  for (int32_t i = 0; i < in.targetCount; i++) in.targets[i] = m.targets[i];
  in.move = move;
  if (!m.present) {
    in.hitPause = 0;
    in.b18 = 0;
    in.b1a = 0;
  } else {
    in.hitPause = m.hitPause;
    in.b18 = m.defF3c4;
    in.b1a = m.applicationType != 0x3b3c06d8u;
  }
  in.b1b = m.synced && m.present && m.syncedOff == 0;
  return in;
}

void Component::Init(const animimpact::Init& in, Env& e) {
  uint8_t f = b_[0x1188];
  put<uint32_t>(0x1150, 0);
  b_[0x1189] &= 0xf7;
  b_[0x1188] = f | 0xc1;
  put<uint32_t>(0x1170, in.clip);
  put<uint32_t>(0x118c, 0);
  put<uint64_t>(0x1164, 0);
  put<float>(0x1178, -1.0f);
  put<uint64_t>(0x117c, 0);
  put<int32_t>(0x1184, -1);
  const int32_t n = std::min(in.targetCount, 2);
  put<int32_t>(0x115c, n);
  for (int32_t i = 0; i < n; i++) put<uint32_t>(0x1154 + 4 * size_t(i), in.targets[i]);
  put<uint32_t>(0x1160, in.move);
  put<float>(0x1174, in.hitPause);
  f = b_[0x1188];
  f = uint8_t(((in.b18 << 4) ^ f) & 0x10 ^ f);
  f = uint8_t(((in.b19 << 5) ^ f) & 0x20 ^ f);
  f = uint8_t(((in.b1a << 3) ^ f) & 0x08 ^ f);
  f = uint8_t(((in.b1b << 1) ^ f) & 0x02 ^ f);
  b_[0x1188] = f | 4;
  b_[0x1189] &= 0xfb;  // | 4 with the actor's 0xb1eff90 component: not read here
  put<uint32_t>(0x11d0, 0);
  std::memset(b_.data() + 0x10a8, 0, 0x90);  // the targets' impact positions (+0x10a8, 12 x 0xc)
  if (get<int32_t>(0x115c) == 0) {
    put<uint32_t>(0x1154, 0);
    put<int32_t>(0x115c, 1);
  }
  const std::vector<float> times = e.ImpactTimes(in.clip);
  uint32_t count = 0;
  for (float t : times) {
    put<float>(0x1078 + 4 * size_t(count), t);
    if (++count > 0xb) break;
  }
  put<uint32_t>(0x1150, count);
  float nt = e.ConfigFloat(in.clip, kNoTargetTime);
  if (count != 0 && get<float>(0x1078) < nt) nt = -1.0f;
  put<float>(0x1178, nt);
  const float trail = e.ConfigFloat(in.clip, kTrailEvent);
  b_[0x1189] = uint8_t((b_[0x1189] & 0xfd) | (0.0f <= trail ? 2 : 0));
  std::memset(b_.data() + 0x1454, 0, 0x2d0);
  std::memset(b_.data() + 0x1138, 0, 0x18);  // fired[12] and +0x1144 .. +0x114f
  Kind(false, e);
}

void Component::Kind(bool skipSynced, Env& e) {
  if (!(b_[0x1188] & 8)) {
    put<int32_t>(0x1168, 0);
    return;
  }
  const uint32_t mv = get<uint32_t>(0x1160);
  if (!e.HasMove(mv)) e.Unhosted("0xaf7d50 without the move (MSM2 reads its state type through null)");
  put<uint32_t>(0x1180, e.MoveF2a4(mv));
  b_[0x1188] |= 1;
  const bool special = e.MoveStateIsA(mv, 0xb6f463c9u) || e.MoveStateIsA(mv, 0x2a103e96u);
  const bool synced = !skipSynced && e.MoveStateIsA(mv, 0x65f62a4bu);
  const bool c38 = e.MoveStateIsA(mv, 0xc3823366u);
  const uint32_t t = get<uint32_t>(0x1154);
  const uint8_t c2 = e.MoveF2c2(mv);
  b_[0x1188] = uint8_t((b_[0x1188] & 0xfb) | (synced ? 4 : 0));
  int32_t k;
  if (special) k = 6;
  else if (c2 != 0) k = synced ? 5 : 7;
  else if (synced) k = t ? 2 : 4;
  else if (c38) k = t ? 2 : 1;
  else k = t ? 3 : 4;
  put<int32_t>(0x1168, k);
  // Then the AnimImpactTarget component (0xae90820) on the hero with the targets (+0x116c its handle): not hosted,
  // nothing here reads it.
}

void Component::Update(float dt, Env& e) {
  if (!e.ClipPlaying(get<uint32_t>(0x1170))) return;
  // 0xaf8f30 (the impacts' joint tracking, +0x1454 ..) writes none of the words: not run.
  Fire(dt, e);
  // The trail messages 0xaf8430 and the pending hit messages 0xaf8640 (none without hits): presentation, not run.
}

void Component::Fire(float dt, Env& e) {
  if (!(b_[0x1188] & 0x40)) return;
  const uint32_t clip = get<uint32_t>(0x1170);
  const float t = e.ClipTime(clip, dt);
  const int32_t kind = get<int32_t>(0x1168);
  const float nt = get<float>(0x1178);
  if ((kind == 2 || kind == 5) && 0.0f <= nt && nt <= t) {
    if (get<uint32_t>(0x1160) != 0) e.Unhosted("AnimImpactEventManager no-target hit 0xaf9be0 / 0xaf55e0");
    put<float>(0x1178, -1.0f);
  }
  for (uint32_t i = 0; i < get<uint32_t>(0x1150); i++) {
    if (b_[0x1138 + i] != 0 || !(get<float>(0x1078 + 4 * size_t(i)) <= t)) continue;
    // 0xaf61f0: kinds 2, 5, 6 with a move and the impact's data (its record +0x138, nonzero in every recorded hero
    // impact) hit their targets: unsynced 0xaf55e0 on the first target, synced through the SyncedAnimManagerGame; then
    // the hit result +0x1164 = 2.
    if ((kind == 2 || kind - 5u <= 1) && get<uint32_t>(0x1160) != 0) {
      if (!(b_[0x1188] & 4)) e.Unhosted("AnimImpactEventManager unsynced target hit 0xaf55e0");
      e.SyncedImpact(i);
      put<int32_t>(0x1164, 2);
    }
    put<int32_t>(0x1184, int32_t(i));
    // The impact data's record +0x138 is nonzero in every recorded hero impact (dev/animimpact-1..3): the effects of
    // an impact without it (hit pause 0x342a450, 0xaf6870 / 0xaf6f70 / 0xaf5510) do not run.
    b_[0x1138 + i] = 1;
  }
}

}  // namespace msm2::animimpact
