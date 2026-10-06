// HTM +0x260 0x110c8a0 TransitionWebLineFire (msm2/web_line_fire.h), from the disassembly.
#include <cstring>
#include <stdexcept>
#include <string>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/web_line_fire.h"

namespace msm2::state {

namespace {

constexpr uint32_t kWebStrike = 0x775e96e1, kWebYankBot = 0xb513d2d6, kYankBot = 0x9207eef4;
constexpr uint32_t kLineFireClass = 0xb23f190, kWallCrawlPerchClass = 0xb25b030;
constexpr uint32_t kStanceWallCrawl = 0x2500434, kStanceA = 0xa037459e, kStanceB = 0xcebd9429;

float MaxSS(float a, float b) { return a > b ? a : b; }  // vmaxss a, b (NaN -> b)

}  // namespace

bool TransitionWebLineFire(WebLineFireTm& tm, uint64_t prev, uint32_t flags, const WebLineFireGlobals& g,
                           WebLineFireTmEnv& env) {
  if (tm.f7d3 & 1) return false;
  const bool b15 = (tm.f7c4 >> 15) & 1;
  bool yankMode = (tm.f7c4 >> 17) & 1;  // r14
  if (b15 && yankMode) return false;
  const uint32_t last = tm.fb6c ? tm.fb6c : tm.fb60;
  const float window = last < g.frame - 1u ? MaxSS(tm.f9c, g.windowMin)
                                            : (0.0f <= g.windowRecent ? g.windowRecent : g.windowMin);
  tm.fb6c = g.frame;
  uint32_t consumeHash = kWebStrike;  // [rsp+0x44]
  const bool pressed = env.Pressed(kWebStrike, window);
  const bool yankPress = g.altYank ? env.Pressed(kYankBot, window) : pressed;  // [rsp+0x31]
  bool alt = false;                                                           // [rsp+0x30]
  const uint32_t action8 = env.InputAction8();
  if (action8 && env.Held(action8, 0.0f, tm.f9c, false, false)) {
    alt = true;
    consumeHash = action8;
  }
  if (alt || !pressed) {
    if (!env.Held(kWebStrike, 0.0f, -1.0f, false, false) && !env.PickerBuffered4() && !yankPress && !alt)
      return false;
  }

  uint32_t anim[3] = {0, 0, 0};  // [rsp+0x3c], [rsp+0x40], [rsp+0x38]
  bool lockTarget = false;       // r13: the type-2 collider target
  bool usedType1 = false;        // [rsp+0x32]
  bool noThrow = true;           // [rsp+0x33]
  bool throwComp = false;        // [rbp+0x388]
  bool strike = b15 || alt;      // [rbp+0x370]
  bool hitPassed = false;        // [rsp+0x34]
  bool hitDefault = true;        // [rsp+0x35]

  const bool chase = env.ChaseZip();
  if (env.CollSlotFlag(7)) return false;
  uint64_t target = 0;  // rsi
  if (chase) {
    const uint32_t slot2 = env.CollSlotHandle(2);
    if (env.ChaseZipTarget() == slot2) target = env.Resolve(env.ChaseZipTarget());
  }
  if (const uint64_t a = env.Resolve(env.CollSlotHandle(0x16)); a && env.TmVf120(a)) return true;
  if (!target) {
    target = env.CollTarget(2);
    lockTarget = target != 0;
  }
  bool hasTarget = lockTarget;  // r15
  bool noTarget = false;
  if (!target) {
    target = env.CollTarget(1);
    usedType1 = true;
    hasTarget = target != 0;
    noTarget = !target;
  }
  if (!noTarget) {
    bool valid, yank, strk;
    if (env.WebStrikeTarget(target, tm.stickAmount, tm.stick, &valid, &yank, &strk)) {
      yankMode = yankMode || yank;
      strike = strike || strk;
      if (!valid) target = 0;
    }
    // cmp word [rsi+0x88] with rsi 0: MSM2 faults here when the WebStrikeTarget refused the target.
    if (!target) throw std::logic_error("TransitionWebLineFire: PropCarryableBody lookup on a null target");
    bool f182;
    if (env.PropCarryable(target, &f182)) {
      if (!f182) return false;
      strike = true;
      hasTarget = false;
    }
  }
  // 0x1288270: vcomiss 0, +0x50; jae (an unordered +0x50 refuses).
  if (float f50; env.LineFireTracker(&f50) && !target && !(0.0f >= f50)) return false;

  bool goChoose = false;
  if (env.HasThrowComponent()) {
    noThrow = false;
    throwComp = true;
    if (!yankPress) {
      if (!target) return false;
      if (!env.WamTargetPicker()) return false;
      if (!env.TargetOnGround(target) && !env.TargetNearGround(target)) return false;
      yankMode = g.altYank != 0;
      anim[2] = 0xdf7b21;
      if (target == prev) return false;
      goChoose = true;
    } else {
      strike = g.altYank != 0;
      // 0x110cdd1 (alternate control) / 0x110cde3: the throw and enviro yank exits.
      auto exitTail = [&](bool altControl) {
        const bool requested = env.StateRequested();
        if (altControl) {
          if (!requested) env.Consume(kYankBot);
          return true;
        }
        if (!requested) env.Consume(kWebYankBot);
        if (!env.StateRequested()) env.Consume(kWebStrike);
        return true;
      };
      if (const uint64_t bot = env.HeldBot()) {
        const float f6dc = env.MoverF6dc();
        const bool below = !(f6dc >= 0.0f);  // vcomiss; cmovb: below or unordered
        WebThrowHeldBotData d{};
        TransitionDataInitBase(d.base);
        std::memcpy(d.base, &g.throwId, 4);
        d.base[4] = 0x44;
        d.bot = env.BotHandle(bot);
        std::memcpy(d.tm784, tm.f784, sizeof d.tm784);
        d.f3c = below ? 0x44152663 : 0xed30b40a;
        d.flags = uint8_t((below ? 2 : 0) | (d.flags & 0xfd));
        if (env.RequestThrowHeldBot(d)) return exitTail(g.altYank != 0);
      }
      if (target && (g.altYank || g.altYank2) && env.ThrowCanYank(target) && !yankMode && env.TmVf788(target))
        return exitTail(g.altYank != 0);
      anim[0] = 0x80043313;
      anim[1] = 0x56f1c641;
      anim[2] = 0xf3c32c1a;
      bool accepts;
      if (env.HitReactAccepts(target, &accepts) && !accepts) {
        if (!env.ThrowF80e0()) return false;
        hitPassed = true;
        hitDefault = false;
      }
    }
  }
  if (!goChoose) {
    if (!target) {
      if (flags & 1) return false;
      if (env.CollF68() != 0) return false;
      if (tm.f7d0 & 0x1c000) return false;
    } else if (target == prev) {
      return false;
    }
  }

  bool r12;          // strike up to here; the throw component flag from here on
  bool type9;        // bl
  if (yankMode) {
    if (strike) return false;
    r12 = type9 = throwComp;
  } else {
    const uint32_t type = env.YankType(target);
    r12 = throwComp;
    type9 = type == 9 || throwComp;
    if (type != 9 && type == 0x5b && env.Held(kWebYankBot, g.yankHold, -1.0f, true, false) &&
        env.TmVf268(target, 0x5b))
      return true;
  }

  float rec[6];
  env.ProcessorRecord1(rec);
  WebLineFireData d{};
  TransitionDataInitBase(d.base);
  std::memcpy(d.base, &g.lineFireId, 4);
  d.base[4] = 0x69;
  d.f63 = -1.0f;
  d.flags67 = 0x98;
  d.flags68 = 0x22;  // (stack & 0xa2) | 0x22: the port starts from a zeroed buffer
  d.target = target ? env.TargetHandle(target) : 0;
  const uint8_t two = (usedType1 && !lockTarget && !type9) ? 2 : 0;
  uint8_t v = uint8_t((lockTarget ? 0 : 1) | two);
  v = uint8_t(v << 1 | (strike ? 1 : 0));
  d.flags67 = uint8_t(v << 1 | (d.flags67 & 0xf0) | (yankMode ? 1 : 0));
  d.flags68 = uint8_t(((r12 ? 1 : 0) << 1 | (noThrow ? 1 : 0)) << 1 | (d.flags68 & 0xf9));
  d.stance = env.Stance();
  std::memcpy(d.anim, anim, sizeof anim);
  std::memcpy(d.aim, &rec[4], 8);
  const uint8_t cl = env.StateIs(kLineFireClass) ? 0x40 : 0x50;
  d.flags67 = uint8_t(((hasTarget ? 1 : 0) << 2 | (alt ? 1 : 0)) << 5 | (d.flags67 & 0xf) | cl);
  uint8_t h = uint8_t(((hitPassed ? 1 : 0) << 1 | (hitDefault ? 1 : 0)) << 1 | (hitPassed ? 1 : 0));
  h = uint8_t(h << 1 | ((flags >> 1) & 1));
  d.flags68 = uint8_t(h << 3 | (d.flags68 & 0x87));
  uint8_t bit;
  if (env.LineFireComponent(&bit)) {
    d.flags68 = uint8_t((d.flags68 & 0xfe) | ((bit >> 5) & 1));
  } else if (env.GlideComponent(&bit)) {
    d.flags68 = uint8_t((d.flags68 & 0xfe) | ((bit >> 1) & 1));
  }
  float x = rec[0], z = rec[2];
  if (!target) {
    if (d.aim[0] == 0.0f || d.aim[0] != d.aim[0]) {  // vucomiss aim, 0; jne: equal or unordered take the facing
      x = tm.facing.x;
      z = tm.facing.z;
    }
  } else {
    const Vec3 p = env.TargetPosition(target);
    x = p.x - tm.pos.x;
    z = p.z - tm.pos.z;
  }
  const Vec3 n = Norm({x, 0.0f, z});
  Vec3 dir = n;
  switch (d.stance) {
    case kStanceWallCrawl:
      if (env.StateIs(kWallCrawlPerchClass)) {
        d.vel = {5.0f * tm.facing.x, 5.0f * tm.facing.y, 5.0f * tm.facing.z};
        if (!target) dir = tm.facing;
      } else {
        const Vec3 m = env.MoverF60c();
        d.vel = {5.0f * m.x, 5.0f * m.y, 5.0f * m.z};
        if (!target) dir = m;
      }
      break;
    case kStanceA:
    case kStanceB:
      d.vel = {7.0f * n.x, 7.0f, n.z * 7.0f};
      break;
    default:
      break;
  }
  d.dir = dir;
  if (!env.RequestWebLineFire(d)) return false;
  if (env.StateRequested()) return true;
  env.Consume(consumeHash);
  return true;
}

}  // namespace msm2::state
