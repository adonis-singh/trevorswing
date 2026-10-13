// HeroTimeScaleManager, the melee system's air assist and ActorTimeScaleMatchRealTime (msm2/hero_timescale.h), from the disassembly.
#include "msm2/hero_timescale.h"

#include <cmath>

namespace msm2::timescale {
namespace {

constexpr float kMinusOne = FloatFromBits(0xbf800000);  // .rdata 0x52f5cbc
constexpr float kEps = FloatFromBits(0x38d1b717);       // 0.0001, .rdata 0x52f7dd4

uint8_t* Rec(HeroManager& m, uint32_t i) { return m.b + HeroManager::kRecords + HeroManager::kRecordSize * i; }
float& F(uint8_t* rec, size_t off) { return *reinterpret_cast<float*>(rec + off); }

// vmaxss x, 0 as the code writes it (x first): 0 for a NaN
float Max0(float x) { return x > 0.0f ? x : 0.0f; }

// The update's inline LinearStep(left, total, 0): how far a blend of `total` seconds with `left` to go has come.
float BlendDone(float left, float total) {
  const float d = -total;  // vxorps with -0.0
  if (std::fabs(d) > kEps) {
    const float t = Max0((left - total) / d);
    return t < 1.0f ? t : 1.0f;
  }
  if (!(left >= total)) return 0.0f;
  return total < left ? 1.0f : 0.5f;
}

// vcomiss v, dt ; ja sub ; vcomiss dt, 0 ; jb sub: the countdown ends when v is not above a dt that is 0 or more.
bool Ends(float v, float dt) { return !(v > dt) && dt >= 0.0f; }

}  // namespace

void HeroStart(HeroManager& m, const HeroRequest& r, const System& s, HeroManagerEnv& e) {
  if (uint32_t(r.record) > 5) return;
  uint8_t* rec = Rec(m, uint32_t(r.record));
  const float global = s.at<float>(System::kGlobal);
  const float hero = global * e.ActorScale();
  rec[HeroManager::kFlags] |= 8;
  F(rec, HeroManager::kDuration) = r.duration;
  F(rec, HeroManager::kHero) = r.hero;
  F(rec, HeroManager::kStartHero) = hero;
  F(rec, HeroManager::kWorld) = r.world;
  F(rec, HeroManager::kStartWorld) = global;
  F(rec, HeroManager::kBlendIn) = Max0(r.blendIn);
  F(rec, HeroManager::kBlendOut) = Max0(r.blendOut);
  F(rec, HeroManager::kLeft) = r.blendIn;
  rec[HeroManager::kFlags] &= 0xfe;
  *reinterpret_cast<int32_t*>(rec + HeroManager::kRecChannel) = r.channel;
  rec[HeroManager::kFlags] = uint8_t((rec[HeroManager::kFlags] & ~2) | ((r.flag2 << 1) & 2));
  rec[HeroManager::kFlags] = uint8_t((rec[HeroManager::kFlags] & ~4) | ((r.allowExternal << 2) & 4));
}

void HeroStop(HeroManager& m, uint32_t record, float blendOut) {
  if (record > 5) return;
  uint8_t* rec = Rec(m, record);
  const uint8_t flags = rec[HeroManager::kFlags];
  if (!(flags & 8)) return;
  float t = blendOut;
  if (!(t >= 0.0f)) t = Max0(F(rec, HeroManager::kBlendOut));  // vcomiss ; jae: a NaN takes the record's own
  if (!(t > 0.0f)) {
    rec[HeroManager::kFlags] = flags & 0xf7;
    return;
  }
  const float part = (flags & 1) ? Ramp(F(rec, HeroManager::kLeft), 0.0f, F(rec, HeroManager::kBlendOut)) : 1.0f;  // 0x424bc0
  F(rec, HeroManager::kBlendOut) = part * t;
  F(rec, HeroManager::kDuration) = FloatFromBits(0x3a83126f);  // 0.001: the next update starts the blend out
}

bool HeroRunning(const HeroManager& m, uint32_t record) {
  return record <= 5 && (m.b[HeroManager::kRecords + HeroManager::kRecordSize * record + HeroManager::kFlags] & 8) != 0;
}

void HeroUpdate(HeroManager& m, const System& s, float dt, HeroManagerEnv& e) {
  float heroOut = kMinusOne, worldOut = kMinusOne;
  int32_t channel = 0x14;
  const float global = s.at<float>(System::kGlobal);
  const float heroNow = global * e.ActorScale();
  bool found = false;
  const float realDt = global > 0.0f ? float(e.SimDt()) / global : 0.0f;
  {
    const uint8_t f3 = Rec(m, 3)[HeroManager::kFlags];
    if ((f3 & 8) && !(f3 & 1) && e.Target3Gone(m.at<uint32_t>(HeroManager::kTarget3))) HeroStop(m, 3, 0.0f);
  }
  // The least scale of the channels no running record uses (and not channel 20): what else slows the world.
  bool any = false;
  uint64_t mask = 0x100000;
  for (uint32_t i = 0; i < uint32_t(kHeroRecords); i++) {
    const uint8_t* rec = Rec(m, i);
    if (!(rec[HeroManager::kFlags] & 8)) continue;
    any = true;
    const int32_t c = *reinterpret_cast<const int32_t*>(rec + HeroManager::kRecChannel);
    if (c >= 0 && c < 64) mask |= 1ull << c;
  }
  float external = 1.0f;
  if (any)
    for (int c = 0; c < kChannels; c++)
      if (!(mask >> c & 1)) {
        const float v = s.at<float>(System::kScale + 4 * size_t(c));  // 0x2daf300
        external = v < external ? v : external;                       // vminss v, external
      }
  const uint8_t user = e.UserFlags();
  bool any2 = false, notLast = false;
  float lastWorld = kMinusOne, lastHero = kMinusOne;
  for (uint32_t i = 0; i < uint32_t(kHeroRecords); i++) {
    uint8_t* rec = Rec(m, i);
    const uint8_t atStart = rec[HeroManager::kFlags];
    lastWorld = lastHero = kMinusOne;
    if (!(atStart & 8)) continue;
    float left = F(rec, HeroManager::kLeft);
    left = Ends(left, realDt) ? 0.0f : left - realDt;
    F(rec, HeroManager::kLeft) = left;
    const float duration = F(rec, HeroManager::kDuration);
    if (duration > 0.0f) {
      if (Ends(duration, dt)) {
        *reinterpret_cast<uint32_t*>(rec + HeroManager::kDuration) = 0;
        rec[HeroManager::kFlags] = atStart | 1;
        float out = F(rec, HeroManager::kBlendOut);
        if (out > 0.0f) {
          out = out * (left > 0.0f ? BlendDone(left, F(rec, HeroManager::kBlendIn)) : 1.0f);  // a blend in cut short blends out as far as it came
          F(rec, HeroManager::kBlendOut) = out;
        }
        F(rec, HeroManager::kLeft) = out;
        if (!(0.0f >= F(rec, HeroManager::kHero))) F(rec, HeroManager::kStartHero) = heroNow;
        if (!(0.0f >= F(rec, HeroManager::kWorld))) {
          F(rec, HeroManager::kStartWorld) = global;
          F(rec, HeroManager::kWorld) = 1.0f;
        }
      } else {
        F(rec, HeroManager::kDuration) = duration - dt;
      }
    }
    uint8_t flags = rec[HeroManager::kFlags];
    float heroVal, total;
    left = F(rec, HeroManager::kLeft);
    if (flags & 1) {
      F(rec, HeroManager::kHero) = global;
      total = F(rec, HeroManager::kBlendOut);
      const float start = F(rec, HeroManager::kStartHero);
      const float t = left > 0.0f && total > 0.0f ? BlendDone(left, total) : 1.0f;
      heroVal = global > 0.0f ? (global - start) * t + start : kMinusOne;
    } else {
      float target = F(rec, HeroManager::kHero);
      if ((flags & 4) && external < 1.0f) target = external;
      total = F(rec, HeroManager::kBlendIn);
      const float start = F(rec, HeroManager::kStartHero);
      const float t = left > 0.0f && total > 0.0f ? BlendDone(left, total) : 1.0f;
      heroVal = target > 0.0f ? (target - start) * t + start : kMinusOne;
    }
    float worldVal = F(rec, HeroManager::kWorld);
    {
      const float start = F(rec, HeroManager::kStartWorld);
      const float t = left > 0.0f && total > 0.0f ? BlendDone(left, total) : 1.0f;
      worldVal = worldVal > 0.0f ? (worldVal - start) * t + start : kMinusOne;
    }
    {
      const float d = F(rec, HeroManager::kDuration);
      if (!(d < 0.0f || d > 0.0f) && 0.0f >= F(rec, HeroManager::kLeft)) {  // vucomiss ; jne: a NaN duration passes
        flags &= 0xf7;
        rec[HeroManager::kFlags] = flags;
      }
    }
    if (!found && (rec[HeroManager::kFlags] & 8)) {
      if ((user & 4) && i == 5) continue;
      found = true;
      worldOut = worldVal;
      heroOut = heroVal;
      channel = *reinterpret_cast<const int32_t*>(rec + HeroManager::kRecChannel);
      if (rec[HeroManager::kFlags] & 2) any2 = true;
      if (i != 5) notLast = true;
    }
    if (!(user & 4) && i == 5) {
      lastWorld = worldVal;
      lastHero = heroVal;
    }
  }
  // Record 5 joins whatever the first running record gave: the smaller of each.
  const uint8_t f5 = Rec(m, 5)[HeroManager::kFlags];
  float world = worldOut, hero = heroOut;
  if (f5 & 8) {
    if (lastWorld > 0.0f) world = worldOut > 0.0f ? (lastWorld < worldOut ? lastWorld : worldOut) : lastWorld;
    if (lastHero > 0.0f) hero = heroOut > 0.0f ? (lastHero < heroOut ? lastHero : heroOut) : lastHero;
    any2 = any2 || (f5 & 2);
  }
  if (hero > 0.0f) {
    if (!e.MatchSet(hero, !any2)) m.at<uint32_t>(HeroManager::kMatch) = e.MatchCreate(hero, !any2);
  } else if (m.at<uint32_t>(HeroManager::kMatch) != 0) {
    e.MatchRemove();
  }
  const int32_t last = m.at<int32_t>(HeroManager::kChannel);
  if (world > 0.0f) {
    if (channel != last && last != -1) e.ChannelClear(uint32_t(last));
    m.at<int32_t>(HeroManager::kChannel) = channel;
    e.ChannelSet(uint32_t(channel), world, notLast ? 0 : 2);
  } else if (last != -1) {
    e.ChannelClear(uint32_t(last));
    m.at<int32_t>(HeroManager::kChannel) = -1;
  }
}

size_t AirAssistOffset(int32_t kind, int32_t* channel) {
  *channel = 0x13;
  if (kind == 1) return 0x7e8;
  if (kind == 3) return 0x7b8;
  if (kind == 4) return *channel = 0x14, 0x818;
  return 0x790;
}

void AirAssistStart(AirAssist& a, int32_t kind, float delay, const uint8_t* config, HeroManager& m, const System& s, HeroManagerEnv& e) {
  a.delay = delay;
  a.kind = kind;
  if (!(delay < 0.0f) && delay == delay) return;  // vcomiss delay, 0 ; jb: a NaN starts too
  a.flags140 |= 0x20;
  a.delay = kMinusOne;
  int32_t channel;
  const size_t off = AirAssistOffset(a.kind, &channel);
  if (!config) return;  // the exe adds the offset to a null config (address 0x790 ..): no hero has none
  const uint8_t* d = config + off;
  if (d[8] == 0) return;
  HeroRequest r;
  r.record = 4;
  r.hero = *reinterpret_cast<const float*>(d + 0xc);
  r.world = *reinterpret_cast<const float*>(d + 0x10);
  r.duration = *reinterpret_cast<const float*>(d + 0x14);
  r.blendIn = *reinterpret_cast<const float*>(d + 0x18);
  r.blendOut = *reinterpret_cast<const float*>(d + 0x1c);
  r.channel = channel;
  r.flag2 = 0;
  r.allowExternal = d[0x20];
  HeroStart(m, r, s, e);
}

void AirAssistEnd(AirAssist& a, HeroManager& m) {
  HeroStop(m, 4, kMinusOne);
  a.flags140 &= 0xdf;
}

float MatchScale(const Match& c, double global) {
  const float g = float(global);
  float v = g > 0.0f ? c.at<float>(Match::kScale) / g : 0.0f;
  if (c.b[Match::kAtLeastOne] != 0 && g > 0.0f) v = v > 1.0f ? v : 1.0f;  // vmaxss v, 1
  return v;
}

float MatchUpdate(Match& c, double global, float dt, bool* disable) {
  *disable = false;
  float v = MatchScale(c, global);
  const float max = c.at<float>(Match::kMaxTime);
  if (max > 0.0f) {
    if (Ends(max, dt)) {
      c.at<uint32_t>(Match::kMaxTime) = 0;
      c.at<uint32_t>(Match::kBlendLeft) = c.at<uint32_t>(Match::kBlendOut);
      c.b[Match::kBlendingOut] = 1;
    } else {
      c.at<float>(Match::kMaxTime) = max - dt;
    }
  }
  if (c.b[Match::kBlendingOut] != 0) {
    const float left = c.at<float>(Match::kBlendLeft);
    if (Ends(left, dt)) {
      v = 1.0f;
      c.at<uint32_t>(Match::kBlendLeft) = 0;
    } else {
      const float l = left - dt;
      c.at<float>(Match::kBlendLeft) = l;
      const float done = 1.0f - l / c.at<float>(Match::kBlendOut);
      v = v + (done < 1.0f ? done : 1.0f) * (1.0f - v);
    }
    if (!(std::fabs(v - 1.0f) >= kEps)) *disable = true;  // vcomiss ; jae skips: a NaN disables
  }
  return v;
}

bool SetActorTimeScale(float* requested, float scale) {
  if (!(std::fabs(*requested - scale) > kEps)) return false;
  *requested = scale;
  return true;
}

void HeroChannelEvents(HeroManager& m, const System& s, ChannelEnv& e) {
  for (uint32_t c = 0; c < uint32_t(kChannels); c++) {
    uint8_t* w = m.b + kWatchBase + 8 * c;
    const float v = s.at<float>(System::kScale + 4 * size_t(c));  // 0x2daf300
    float& prev = *reinterpret_cast<float*>(w);
    uint8_t& rose = w[4];
    uint8_t& fell = w[5];
    if (v >= prev) {  // vcomiss ; jae: not for a NaN
      if (v > prev && !rose) {
        e.Post(kEventScaleRises, c);
        rose = 1, fell = 0;
      }
    } else if (!fell) {
      e.Post(kEventScaleFalls, c);
      rose = 0, fell = 1;
    }
    if (v == 1.0f || v != v) rose = fell = 0;  // vucomiss ; jne: a NaN does not branch away
    prev = v;
  }
}

}  // namespace msm2::timescale
