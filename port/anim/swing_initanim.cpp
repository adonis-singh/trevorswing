// SwingProc_InitAnim 0x132b040 and its release clip part 0x1329a90.
#include <cstdio>
#include <cstdlib>

#include "../math/sse.h"
#include "../swing/arc.h"
#include "msm2/anim_initanim.h"

namespace msm2::anim {
namespace {

using namespace detail;

constexpr uint32_t kCondFallMode = 0x191d5e08;
constexpr uint32_t kCondTroughTime = 0x8e7865c1;
constexpr uint32_t kCondFallSpeed = 0x92753430;
constexpr uint32_t kCondCharacter = 0xefdb07fe;
constexpr uint32_t kModFallType = 0x427d450a;
constexpr uint32_t kModFallSpeed = 0x7f8dc31b;
constexpr uint32_t kModDrought = 0xa5c31b27;
constexpr uint32_t kPeter = 0x42e14ae8;

// Attach-space point to world, x = (x*r0 + y*r1) + (z*r2 + t), y and z = (x*r0 + z*r2) + (y*r1 + t).
Vec3 XfA(const Mat4& m, const Vec3& v) {
  sf x = v.x, y = v.y, z = v.z;
  sf ox = (x * m.r[0].x + y * m.r[1].x) + (z * m.r[2].x + m.r[3].x);
  sf oy = (x * m.r[0].y + z * m.r[2].y) + (y * m.r[1].y + m.r[3].y);
  sf oz = (x * m.r[0].z + z * m.r[2].z) + (y * m.r[1].z + m.r[3].z);
  return V3(ox, oy, oz);
}

const SwingAnimHand& Side(const SwingAnimItem& it, bool left) { return left ? it.left : it.right; }

}  // namespace

std::vector<SwingAnimEntry> LoadSwingAnimList(const char* path) {
  std::FILE* f = std::fopen(path, "rb");
  if (!f) {
    std::fprintf(stderr, "LoadSwingAnimList: cannot open %s\n", path);
    std::abort();
  }
  auto read = [&](void* p, size_t n) {
    if (std::fread(p, 1, n, f) != n) {
      std::fprintf(stderr, "LoadSwingAnimList: %s truncated\n", path);
      std::abort();
    }
  };
  char magic[4];
  uint32_t count;
  read(magic, 4);
  if (std::memcmp(magic, "TSAL", 4) != 0) {
    std::fprintf(stderr, "LoadSwingAnimList: %s is not a TSAL file\n", path);
    std::abort();
  }
  read(&count, 4);
  std::vector<SwingAnimEntry> list(count);
  for (SwingAnimEntry& e : list) {
    uint32_t nc, nm;
    read(&e.item, sizeof e.item);
    read(&nc, 4);
    read(&nm, 4);
    e.conditions.resize(nc);
    e.modifiers.resize(nm);
    for (SwingAnimRule& r : e.conditions) read(&r, sizeof r);
    for (SwingAnimRule& r : e.modifiers) read(&r, sizeof r);
  }
  std::fclose(f);
  return list;
}

void ResetXorshift128(void* state) {
  constexpr uint32_t initial[]{0x75bcd15,0x159a55e5,0x1f123bb5,0x5491333};
  std::memcpy(state,initial,sizeof initial);
}

uint32_t Xorshift128(uint32_t s[4]) {
  uint32_t t = s[0] << 11 ^ s[0];
  uint32_t w = s[3];
  uint32_t r = ((w >> 11 ^ t) >> 8) ^ w ^ t;
  s[0] = s[1];
  s[1] = s[2];
  s[2] = w;
  s[3] = r;
  return r;
}

bool SwingKickInfo(SwingAnimProc& p, uint32_t cls, SwingInitAnimEnv& env) {
  p.kickDur = 0.0f;
  p.releaseDist = 0.0f;
  p.rateArc = -1.0f;
  p.rateTime = -1.0f;
  p.loopTime = F(0x7149f2ca);  // 1e30
  if (cls == 0) return false;
  float dur;
  if (!env.Instance(cls, &dur)) return false;
  p.kickDur = dur;
  p.releaseDist = (sf(dur) * 0.5f).v;
  float t, a, b;
  if (env.KickEvent(cls, &t, &a, &b)) {
    p.rateArc = a;
    p.rateTime = b;
    p.releaseDist = t;
  }
  uint32_t loop;
  if (env.LoopEvent(cls, &t, &loop)) {
    p.loopTime = t;
    if (loop != 0 && env.HasClass(loop)) p.animLoop = loop;
  }
  p.handSwap = env.EventTime(cls, 0xbec67a6f) < 0.0f;
  return true;
}

void SwingInitAnim(SwingAnimProc& p, const SwingInitAnimIn& in, SwingAnimSelectState& g, SwingInitAnimEnv& env) {
  g.frame++;
  const Vec3 pivot = XfA(p.attachXf, p.pointB);
  const bool lowTilt = Swing_ArcAngles(pivot, {p.xf.r[3].x, p.xf.r[3].y, p.xf.r[3].z}, p.arcVel, false).tilt < 30.0f;
  const uint32_t state = in.trackerState;
  const uint8_t side700 = in.tracker700;
  const bool fall24 = ((state - 2u) & ~2u) == 0;  // state 2 or 4
  const bool reverse = state - 4u < 2u;           // state 4 or 5
  bool chase = false, indoors = false;
  if (in.component) {
    chase = env.Chase();
    indoors = env.Indoors();
  }

  // Entry start overrides: [0] 1H and [1] 2H for handReset set, [2] 1H and [3] 2H for it clear.
  const uint32_t* e = p.entryStart;
  const bool onlySet = (e[0] || e[1]) && !e[2] && !e[3];
  const bool onlyClear = (e[2] || e[3]) && !e[0] && !e[1];
  const bool only1H = (e[0] || e[2]) && !e[1] && !e[3];
  const bool only2H = (e[1] || e[3]) && !e[0] && !e[2];
  const bool no2H = only1H || side700;
  const bool oneHand = no2H || (lowTilt && !only2H);
  const bool left = (p.handReset || onlySet) && !onlyClear;
  p.handReset = left;
  p.hand = left ^ 1;
  bool grip = oneHand;
  if (in.input && oneHand && !no2H) grip = sf(F(0x3ea8f5c3)) < fabs_bits(env.InputAxis());

  const uint32_t r = Xorshift128(g.rng) >> 8;
  const sf rnd = sf(float(int32_t(r)));
  const sf trough = SwingSpeedRatio(p, *in.anim);
  const std::vector<SwingAnimEntry>& list = *in.list;
  const uint32_t count = list.size() < 32 ? uint32_t(list.size()) : 32;
  const bool peter = in.character ? env.Character() == kPeter : true;
  const sf fallSpeed = p.attachVelY;

  uint32_t picks[32];
  sf cum[32];
  uint32_t n = 0;
  for (uint32_t i = 0; i < count; i++) {
    const SwingAnimItem& it = list[i].item;
    if (it.twoHanded ? no2H : !oneHand) continue;
    if (reverse && !it.allowReverseFall) continue;
    if (!(it.lockCount < g.frame - g.lastPick[i])) continue;
    if (it.left.kick.hash == 0 && p.handReset) continue;
    if (it.right.kick.hash == 0 && !p.handReset) continue;
    if (chase && !it.allowInChase) continue;
    if (indoors && !it.allowIndoors) continue;
    if (p.needFlop && (it.left.kick.hash == 0 ? it.right.flop.hash : it.left.flop.hash) == 0) continue;
    bool ok = true;
    for (uint32_t j = 0; j < it.conditionCount && ok; j++) {
      const SwingAnimRule& c = list[i].conditions[j];
      switch (c.type) {
        case kCondFallMode:
          ok = !((c.obj[8] && fall24) || (c.obj[9] && !fall24) || (c.obj[0xa] && state == 1) ||
                 (c.obj[0xb] && state != 1) || (c.obj[0xc] && reverse) || (c.obj[0xd] && !reverse));
          break;
        case kCondTroughTime:
          ok = !(trough < sf(c.f(8))) && trough <= sf(c.f(0xc));
          break;
        case kCondFallSpeed:
          ok = fallSpeed < sf(c.f(8));
          break;
        case kCondCharacter:
          ok = (c.obj[8] && peter) || (c.obj[9] && !peter);
          break;
      }
    }
    if (!ok) continue;
    sf w = it.weightBase;
    for (uint32_t j = 0; j < it.modifierCount; j++) {
      const SwingAnimRule& m = list[i].modifiers[j];
      sf v;
      switch (m.type) {
        case kModFallType:
          if (!((m.obj[0x10] && state == 1) || (m.obj[0x11] && fall24))) continue;
          v = m.f(0x14);
          break;
        case kModFallSpeed:
          v = sf(Ramp(fallSpeed.v, m.f(0x10), m.f(0x14))) * (sf(m.f(0x1c)) - m.f(0x18)) + m.f(0x18);
          break;
        case kModDrought: {
          sf t = Ramp(float(g.frame - g.lastPick[i]), m.f(0x10), m.f(0x14));
          v = sf(crt_powf(t.v, m.f(0x18))) * (sf(m.f(0x20)) - m.f(0x1c)) + m.f(0x1c);
          break;
        }
        default:
          continue;
      }
      switch (m.u(8)) {
        case 0: w = v; break;
        case 1: w = v + w; break;
        case 2: w = v * w; break;
      }
    }
    picks[n] = i;
    cum[n] = n ? w + cum[n - 1] : w;
    n++;
  }

  if (p.handReset && p.entrySwingSide) p.entrySwing = p.entrySwingSide;
  if (p.handReset && p.entryReleaseSide) p.entryRelease = p.entryReleaseSide;
  const SwingAnimItem* pick = nullptr;
  uint32_t pickIndex = 0;
  if (n) {
    const sf x = (rnd * cum[n - 1]) * F(0x33800001);
    for (uint32_t k = 0; k < n; k++)
      if (x < cum[k]) {
        pickIndex = picks[k];
        pick = &list[pickIndex].item;
        break;
      }
  }

  const bool lft = p.handReset;
  uint32_t otherStart = lft ? 0xb31b4ebc : 0x675a7163;
  const uint32_t defStart = lft ? 0x675a7163 : 0xb31b4ebc;
  p.animStart = defStart;
  uint32_t swing = lft ? 0xde7f5039 : 0x6eb97095;
  uint32_t otherSwing = lft ? 0x6eb97095 : 0xde7f5039;
  p.animSwing = swing;
  const bool twoHand = pick ? pick->twoHanded : !grip;
  p.gripSwap = twoHand;
  p.noHandSwap = (grip && oneHand) || p.entryLockHand;
  bool override;
  if (!twoHand) {
    const uint32_t mine = lft ? e[0] : e[2];
    override = mine != 0;
    if (override) {
      p.animStart = mine;
      otherStart = lft ? e[2] : e[0];
    } else {
      p.animStart = defStart;
    }
  } else {
    const uint32_t mine = lft ? e[1] : e[3];
    override = mine != 0;
    if (override) {
      p.animStart = mine;
      otherStart = lft ? e[3] : e[1];
    } else {
      p.animStart = lft ? 0x96d8236f : 0x42991cb0;
      otherStart = lft ? 0x42991cb0 : 0x96d8236f;
    }
    otherSwing = 0xea6ee521;
    p.animSwing = 0xea6ee521;
  }
  const bool bypass = pick && pick->bypassJerkFall;
  const bool jerk = fall24 && (p.jerkFall || !(bypass || sf(1.0f) <= trough));

  if (p.special) {
    p.animStart = 0x90335b1f;
    p.animSwing = 0xed96f926;
    p.animRelease = 0x82413d57;
    p.hand = 1;
    p.handReset = 0;
    p.gripSwap = 0;
    p.noHandSwap = 1;
  } else if (p.entrySwing == 0 && p.entryRelease == 0) {
    if (side700) {
      if (!override) p.animStart = lft ? 0x5b2a54e0 : 0x15cbfe8a;
      p.animSwing = swing;
      p.animRelease = lft ? 0xd76e4935 : 0xe08faea6;
    } else if (!jerk || override) {
      if (pick) {
        if (pick->reverseHandedness) {
          p.animStart = otherStart;
          p.animSwing = otherSwing;
          p.handReset = !lft;
          p.hand = lft;
        }
        const SwingAnimHand& h = Side(*pick, p.handReset);
        if (h.intro.hash) p.animStart = h.intro.hash;
        if (h.main.hash) p.animSwing = h.main.hash;
        if (h.kick.hash) p.animRelease = h.kick.hash;
        if (h.flop.hash) p.animRise = h.flop.hash;
        p.gripSwap = pick->twoHanded;
        p.noHandSwap = !pick->twoHanded || pick->lockRopeHand || p.entryLockHand;
        p.noRise = pick->forceKickFromIntro;
        p.earlyRelease = pick->forceKickAtFlopTime;
        g.lastPick[pickIndex] = g.frame;
      }
    } else {
      const bool jerk2H = !grip && oneHand ? !((Xorshift128(g.rng) >> 15) & 1) : !grip;
      p.gripSwap = jerk2H;
      uint32_t start;
      if (!jerk2H) {
        p.noHandSwap = 1;
        p.animRelease = lft ? 0x769d3f7f : 0xa2dc00a0;
        p.animSwing = lft ? 0xfe19e39f : 0x2a58dc40;
        start = lft ? 0xd529f93a : 0x65efd996;
      } else {
        p.animRelease = 0x568987b1;
        p.animSwing = 0xf60be115;
        start = lft ? 0xc3aac29e : 0x736ce232;
      }
      p.animStart = start;
      p.noRise = 1;
      p.earlyRelease = grip;
    }
  } else {
    if (p.entrySwing) p.animSwing = p.entrySwing;
    if (p.entryRelease) p.animRelease = p.entryRelease;
    p.noRise = p.entryNoRise;
  }

  if (p.loop && !p.special) {
    p.loopHand = p.handReset && !p.gripSwap;
    p.animLoop = p.loopHand ? 0x89695cfc : 0x5d286323;
  }
  SetPhase(p.phase, (in.g631 || p.phaseMode3) ? 3 : 1, *in.anim);
  if (!SwingKickInfo(p, p.animRelease, env)) p.animRelease = 0;

  p.riseTime = F(0x3f19999a);
  p.riseEnd = F(0x3e99999a);
  float dur;
  if (env.Instance(p.animStart, &dur)) {
    sf t = env.EventTime(p.animStart, 0x3bff28c9);
    if (sf(0.0f) <= t) {
      p.riseTime = t.v;
      p.riseEnd = t.v;
    }
    t = env.EventTime(p.animStart, 0xa959982c);
    if (t < sf(0.0f)) t = p.riseTime;
    p.riseTime = t.v;
    t = env.EventTime(p.animStart, 0xbe47e933);
    if (t < sf(0.0f)) t = fmin_sse(sf(p.riseTime), sf(p.riseEnd));
    p.riseEnd = t.v;
  }
  p.riseBlend = 0.0f;
  p.swingStart = 0.0f;
  if (p.animRise != 0 && env.Instance(p.animRise, &dur)) {
    sf t = env.EventTime(p.animRise, 0x54638a5f);
    if (t < sf(0.0f)) t = sf(F(0x3ea8f5c3)) * dur;
    p.riseBlend = t.v;
    t = env.EventTime(p.animRise, 0x3bff28c9);
    if (t < sf(0.0f)) t = fmax_sse(sf(dur) - F(0x3dcccccd), sf(0.0f));
    p.swingStart = t.v;
    sf r2 = env.EventTime(p.animRise, 0xa959982c);
    sf v = p.swingStart;
    if (sf(0.0f) <= r2) v = fmin_sse(v, r2);
    p.releaseStart = v.v;
  }
}

}  // namespace msm2::anim
