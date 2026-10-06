// HeroStateWebLineFireLocal (msm2/state_web_line_fire_local.h), from the disassembly.
#include <cmath>
#include <cstring>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_web_line_fire_local.h"

namespace msm2::state {

namespace {

using F = sf;
float f(F x) { return x.v; }
F Abs(F x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu); }
F MaxSS(F a, F b) { return a > b ? a : b; }
F Sqrt(F x) { return __builtin_sqrtf(x.v); }

constexpr uint32_t kWebStrike = 0x775e96e1, kWebYankBot = 0xb513d2d6, kRoll = 0x5f911068;

template <class T> T At(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

uint32_t StanceKind(uint32_t s) {  // 0x12886f0
  switch (s) {
    case 0x2500434: return 3;
    case 0x28320e0e: return 1;
    case 0xa037459e:
    case 0xcebd9429: return 2;
    default: return 0;
  }
}

// 0x1288770: the line attached (with the processor's flags1 bit 2 the manager's spawns, else its flags0 bit 1).
bool LineAttached(const WebLineFireProc& p, WebLineFireLocalEngine& e) {
  if (p.flags1 & 4) {
    if (const uint8_t* m = e.Manager(p.manager)) return At<uint32_t>(m, 0xc0) != 0;
  }
  return (p.flags0 >> 1) & 1;
}
// 0x12887c0: two lines out (one without the processor's flags1 bit 2).
bool TwoLines(const WebLineFireProc& p, WebLineFireLocalEngine& e) {
  if (const uint8_t* m = e.Manager(p.manager)) return uint32_t(((p.flags1 & 4) != 0) + 1) <= At<uint32_t>(m, 0xc0);
  return (p.flags0 >> 2) & 1;
}

void SendMode(WebLineFireLocal& l, WebLineFireLocalEngine& e) {  // TargetAction {0x35ab6d5e: +0x140}
  WlfTargetMsg m{};
  m.hasMode = true;
  m.mode = l.mode;
  e.SendTargetAction(m);
}

void ToPull(WebLineFireLocal& l, WebLineFireLocalEngine& e) {  // 0x128b310
  if (l.mode != 2) {
    l.mode = 2;
    SendMode(l, e);
  }
}

// 0x128c250: the web yank button.
void YankButton(WebLineFireLocal& l, const WebLineFireLocalGlobals& g, WebLineFireLocalEngine& e) {
  uint8_t b5 = l.flags1;
  if (!(b5 & 0x20)) {
    const bool down = e.ButtonDownOnly(kWebYankBot);
    b5 = uint8_t((l.flags1 & 0xdf) | ((down ? 0 : 1) << 5));
    l.flags1 = b5;
  }
  uint8_t b4 = l.flags0;
  if (!(b4 & 10) && l.mode == 0) {
    bool go = e.ButtonHeld(kWebYankBot, g.yankHold, -1.0f, true, true);
    if (!go) {
      b4 = l.flags0;
      go = b4 & 4;
    }
    if (go) {
      l.mode = 1;
      e.HeroMessage(0x209f24e2, 0);
      SendMode(l, e);
      b4 = l.flags0;
    }
  } else if (((b4 & 2) || (b4 & 8)) && l.mode == 0 && !(b5 & 0x20)) {
    l.mode = 3;
    l.flags1 = uint8_t(b5 | 0x20);
  }
  if (!(b4 & 4) && l.mode == 0 && (l.flags1 & 0x20)) {
    l.mode = 3;
    SendMode(l, e);
  }
}

// 0x128cde0: the target's web yank type, the strike mode and the processor's yank reaction.
void YankKind(WebLineFireLocal& l, const WebLineFireLocalGlobals& g, WebLineFireLocalEngine& e) {
  const uint64_t t = e.Resolve(l.target);
  if (!t) return;
  const uint8_t* cfg = e.MeleeConfig();
  uint8_t fl = e.HasThrowComponent() ? 2 : 0;
  if (l.yankType == 9) fl |= 4;
  l.yankType = e.YankType(t, fl);
  const Vec3 tp = e.ActorPosition(t);
  const Vec3 hp = e.HeroPosition();
  const F r = At<float>(cfg, 0x6d0);
  const F dz = F(hp.z) - F(tp.z), dx = F(hp.x) - F(tp.x);
  const bool inXZ = !(r >= F(0.0f)) || !(dz * dz + dx * dx > r * r);  // vcomiss; jb / jbe (unordered: in)
  const F up = At<float>(cfg, 0x6d8);
  const bool inUp = !(up >= F(0.0f)) || !(F(hp.y) - F(tp.y) > up);
  const F ab = At<float>(cfg, 0x6d4);
  const bool inAbs = !(ab >= F(0.0f)) || !(Abs(F(hp.y) - F(tp.y)) > ab);
  const bool near = inXZ && inUp && inAbs;
  l.reach = near ? (l.reach & 0xfffffffb) : (l.reach | 4);
  int32_t dir[4] = {0, 0, 0, 0};  // 0x145fcc0
  if (g.dirYank) e.YankDirection(t, e.TimeInState(), dir);
  const uint32_t type = l.yankType;
  l.yankDir = 0;
  if (type == 9 && dir[0] == 0) {
    l.strikeMode = 3;
    l.yankKind = 9;
  } else if (type == 0x5b) {
    l.yankKind = 0x5b;
    l.strikeMode = 0;
  } else if (type == 0x11) {
    l.yankKind = 0x11;
    l.strikeMode = 0;
  } else {
    uint32_t kind = uint32_t(dir[1]);
    bool set = true;
    if (type == 0xd) {
      l.strikeMode = 5, kind = type;
    } else if (type == 0x12) {
      l.strikeMode = 4, kind = type;
    } else if (type == 0x87) {
      l.strikeMode = 2, kind = type;
    } else if (dir[0] >= 1 && dir[0] <= 4) {
      l.yankDir = uint32_t(dir[0]);
      l.strikeMode = 5;
    } else {
      l.strikeMode = 2;
      if (type == 0x26) {
        l.yankKind = 0x26;
        set = false;
      } else {
        kind = near ? 0x5c : 8;
      }
    }
    if (set) l.yankKind = kind;
  }
  e.SendYankReaction(l.yankKind, l.yankType);
}

// 0x128b430: the strike's hit pause / framing (the camera part through the engine), once.
void StrikePause(WebLineFireLocal& l, WebLineFireLocalEngine& e) {
  if (l.flags0 & 0x80) return;
  if (l.flags1 & 0x10) return;
  if (l.target == 0) return;
  l.flags1 |= 0x10;
  e.StrikePause(l.target);
}

// 0x128bb20: the strike camera: a camera request with a WebStrikeTarget's 0x62e1d0, else the hit pause.
void StrikeCamera(WebLineFireLocal& l, WebLineFireLocalEngine& e) {
  const uint64_t t = e.Resolve(l.target);
  l.camHandle = 0;
  l.flags0 = uint8_t((uint8_t(~(l.flags0 >> 4)) << 7) | (l.flags0 & 0x7f));
  bool v;
  if (e.StrikeTargetFlag(t, &v)) l.flags0 = uint8_t(l.flags0 | (v ? 0x80 : 0));
  if (l.flags0 & 0x80) {
    l.camHandle = e.StrikeCameraRequest(l.target);
  } else {
    StrikePause(l, e);
    if ((l.flags0 & 0x10) && l.mode == 3) e.Rumble3553(l.target);
  }
}

// 0x128b720: the line reached the target.
void TargetReached(WebLineFireLocal& l, WebLineFireLocalEngine& e) {
  if (l.flags1 & 1) return;
  l.flags1 |= 1;
  if (const uint64_t t = e.Resolve(l.target)) {
    e.HeroLock(t);
    StrikeCamera(l, e);
    e.FaceLock();
  }
  e.TrackerAttach(e.Resolve(l.target));
  WlfTargetMsg m{};
  m.hasTarget = true;
  m.target = e.HandleOfId(l.target);
  m.hasF134 = true;
  m.f134 = 0;
  m.hasAttach = true;
  e.SendTargetAction(m);
}

// 0x128c580: retarget to the collider's type-1 target while the line flies, else the target reached.
void Retarget(WebLineFireLocal& l, const WebLineFireLocalGlobals& g, WebLineFireLocalEngine& e) {
  const uint8_t f5 = l.flags1;
  l.retarget = 0;
  if (((f5 >> 1) & 1) && !(f5 & 1)) {
    if (const WebLineFireProc* p = e.ProcessorComponent()) {
      if (p->lineTime <= e.TimeInPhase()) {
        TargetReached(l, e);
        return;
      }
      const uint64_t cur = e.Resolve(l.target);
      uint32_t why = 1;
      const uint64_t t = e.CollTarget(1);
      if (!t || t == cur) return;
      float rec[6];
      e.Record1(rec);
      const F mag = rec[3];
      bool take;
      if (F(0.8f) < mag || F(l.aimMag) < mag) {
        if (!cur) return;
        // stick: unless the new target is behind the current one on the hero's line
        take = true;
        goto line;
      } else {
        if (!cur) {
          why = 3;
          take = true;
          goto strike;
        }
        why = 2;
        take = false;
      }
    line : {
      const Vec3 h = e.HeroPosition();
      const Vec3 ct = e.ActorPosition(cur);
      const Vec3 nt = e.ActorPosition(t);
      F dx = F(ct.x) - F(h.x), dy = F(ct.y) - F(h.y), dz = F(ct.z) - F(h.z);
      const F m = MaxSS(MaxSS(Abs(dz), Abs(dy)), Abs(dx));
      F len;
      if (!(m > F(0.0f))) {
        len = 0.0f;
      } else {
        const F inv = F(1.0f) / m;
        const F y = inv * dy, z = inv * dz, x = inv * dx;
        const F s = Sqrt(y * y + x * x + z * z);
        const F r = F(1.0f) / s;
        dx = r * x, dy = r * y, dz = r * z;
        len = s * m;
      }
      const F proj = (F(nt.x) - F(h.x)) * dx + (F(nt.y) - F(h.y)) * dy + (F(nt.z) - F(h.z)) * dz;
      F ox = (dx * proj + F(h.x)) - F(nt.x), oy = (dy * proj + F(h.y)) - F(nt.y), oz = (dz * proj + F(h.z)) - F(nt.z);
      const F mm = MaxSS(MaxSS(Abs(oz), Abs(oy)), Abs(ox));
      const F inv = F(1.0f) / mm;
      ox = inv * ox, oy = inv * oy, oz = inv * oz;
      const F s = Sqrt(oy * oy + ox * ox + oz * oz);
      const F off = F(0.0f) < mm ? s * mm : F(0.0f);
      bool between = false, any;
      if (F(1.4f) < off || len <= proj || !(proj > F(0.0f))) {
        any = F(1.4f) < off || !(proj > len);
      } else {
        between = true;
        any = true;
      }
      take = take ? any : between;
      if (!take) return;
    }
    strike : {
      bool ok = true, yank = false;
      bool hasComp = e.StrikeTargetReady(t, rec[3], rec, &ok, &yank);
      if (hasComp && !ok) return;
      l.yankKind = 0;
      l.target = e.IdOf(t);
      l.flags0 = uint8_t((l.flags0 & 0xfd) | ((hasComp && yank) ? 2 : 0));
      l.reach = 0;
      l.aimDeg = f(F(rec[5]) * F(57.295776f));
      l.aimMag = rec[3];
      l.strikeMode = 2;
      l.retarget = why;
      YankKind(l, g, e);
      WlfTargetMsg msg{};
      msg.hasTarget = true;
      msg.target = e.HandleOfId(l.target);
      msg.hasF134 = true;
      msg.f134 = 0;
      e.SendTargetAction(msg);
      return;
    }
    }
  }
  if (!((f5 >> 1) & 1)) TargetReached(l, e);
}

}  // namespace

void WlflInitDriver(WebLineFireLocal& l, WebLineFireLocalEngine& e) {
  e.InitDriver();
  l.flags0 &= 0x5a;
  l.flags1 &= 0x46;
  l.flags2 &= 0xfc;
  l.yankType = 0;
  l.yankKind = 0;
  l.mode = 0;
  l.f1b4[0] = l.f1b4[1] = 0.0f;
  l.reach = 0;
  l.retarget = 0;
  l.yankDir = 0;
  l.f178[0] = l.f178[1] = l.f178[2] = 0;
  l.f1bc = -1.0f;
  l.strikeMode = 2;
  l.rate = -1.0f;
  std::memset(&l.window, 0, 0x20);
  l.window.combo = 0.0f;
  l.window.mask = 0;
}

void WlflOnEnter(WebLineFireLocal& l, const WebLineFireData& d, WebLineFireLocalEngine& e) {
  e.LocalOnEnter();
  const uint8_t* cfg = e.MeleeConfig();
  l.target = e.IdOfHandle(d.target);
  l.f160 = d.f2b;
  uint8_t b4 = uint8_t((((d.flags67 << 1) ^ l.flags0) & 2) ^ l.flags0);
  b4 = uint8_t((((d.flags67 << 1) ^ b4) & 4) ^ b4);
  l.flags0 = uint8_t((((d.flags67 << 2) ^ b4) & 0x10) ^ b4);
  uint8_t b5 = uint8_t((l.flags1 & 0xfd) | (((d.flags67 & 8) && d.f2f == 0) ? 2 : 0));
  l.flags1 = b5;
  l.aimMag = d.aim[0];
  l.aimDeg = f(F(d.aim[1]) * F(57.295776f));
  b5 = uint8_t((((d.flags67 >> 2) ^ b5) & 4) ^ b5);
  b5 = uint8_t((((d.flags67 >> 2) ^ b5) & 8) ^ b5);
  l.flags1 = b5;
  l.move = d.f2f;
  l.flags1 = uint8_t((((d.flags67 >> 1) ^ b5) & 0x40) ^ b5);
  l.flags2 = uint8_t((((d.flags68 >> 4) ^ l.flags2) & 4) ^ l.flags2);
  l.stanceKind = StanceKind(d.stance);
  l.flags0 &= 0xf7;
  l.minTime = At<float>(cfg, 0xa80);
  l.yankDown = e.ButtonDownTime(kWebYankBot);
  e.AddEventHandlers();
  e.HeroMessage(0x7994fb1f, uint8_t((l.flags0 >> 4) & 1));
  if (!(l.flags0 & 0x10)) {
    e.DilationStart(cfg);
    l.flags0 |= 0x20;
    e.Cache1a0(e.Resolve(l.target), true);
    l.flags1 &= 0xfd;
  }
  e.Cache260Lock();
  e.HeroFlag(1.0f);
  if (e.InputContextGlobal()) {
    e.InputContext(true);
    l.flags2 |= 2;
  }
  e.CollBusy(true);
  e.CameraEnter(!(l.flags0 & 0x10), l.target);
}

void WlflOnExit(WebLineFireLocal& l, uint32_t next, WebLineFireLocalEngine& e) {
  e.LocalOnExit();
  e.CameraExit(next == 0xb258680, !(l.flags0 & 0x10));
  if (l.flags2 & 1) e.CombatEnd();
  e.ReleaseHandle(&l.camHandle);
  e.HeroUnlock();
  e.JustFrame();
  if (l.flags0 & 0x20) e.DilationEnd();
  e.Rumble58();
  if (e.Cache110Present() && e.Cache110Find() && int8_t(l.flags1) < 0) e.Cache110Off();
  if (l.flags2 & 2) {
    l.flags2 &= 0xfd;
    e.InputContext(false);
  }
  e.CollBusy(false);
}

bool WlflCheckTransitions(WebLineFireLocal& l, const WebLineFireLocalGlobals& g, WebLineFireLocalEngine& e) {
  uint8_t q[0x90];
  e.QueryInit(q);
  WebLineFireProc* p = e.Processor();
  const uint8_t* mgr = e.Manager(p ? p->manager : 0);
  const uint8_t* cfg = e.MeleeConfig();
  uint64_t t = 0;
  bool alive = false;
  if (l.flags1 & 1) {
    t = e.Resolve(l.target);
    alive = t != 0;
    if (t && !e.ActorAlive(t)) {
      alive = false;
      bool busy;
      if (e.WamTargetBusy(t, &busy)) alive = busy;
    }
  }
  const uint64_t lineT = e.Resolve(l.lineTarget);
  const F tis = e.TimeInState();
  const F gt = e.GraphTime();
  const uint32_t kind = l.yankKind;
  const bool clipDone = e.GraphClipDone(e.StateDt());
  const bool fireDone = p->phase.value == 0 && clipDone;
  uint8_t found = 0;
  if (!(l.flags0 & 0x14) && e.WamQuery(t, q)) found = 8;
  l.flags0 = uint8_t((l.flags0 & 0xf7) | found);
  bool strikeOk = fireDone && l.mode == 3;
  const bool gone = (l.flags1 & 1) && tis >= F(l.minTime) && !alive;  // vcomiss; jb: unordered is not gone
  const uint32_t modeAtEntry = l.mode;
  const F a90 = At<float>(cfg, 0xa90);
  const bool attachedLate = LineAttached(*p, e) && (!(a90 >= F(0.0f)) || tis >= a90);  // vcomiss; jb
  const uint32_t pullTag = p->pullTag;
  bool strike = false;
  if (!(l.flags0 & 10) && kind != 0 && (l.flags1 & 1) && l.mode == 1 && mgr) {
    const uint32_t spawns = At<uint32_t>(mgr, 0xc0);
    bool go = false;
    switch (l.strikeMode) {
      case 0: go = true; break;
      case 1: go = fireDone || p->phase.value == 1; break;
      case 2: go = fireDone || (p->phase.value == 1 && clipDone); break;
      case 3:
        go = (p->phase.value == 0 && spawns != 0 && gt >= F(At<float>(cfg, 0xa78))) || p->phase.value == 1;  // vcomiss; jb
        break;
      case 4: go = p->phase.value == 1 && spawns > 1 && F(At<float>(cfg, 0xa7c)) <= gt; break;
      case 5: {
        F a = p->attachTime;
        if (!(a >= F(0.0f))) a = p->lineTime;  // vcomiss; jae
        go = p->phase.value == 1 && spawns > 1 && a + F(0.0334f) <= gt;
        break;
      }
      case 6:
        go = (p->phase.value == 1 && clipDone) ||
             ((l.flags1 & 0x20) && p->phase.value == 1 && spawns > 1 && F(At<float>(cfg, 0xa7c)) <= gt);
        break;
      default: break;
    }
    if (go) {
      strike = true;
      if (l.yankKind - 0x5cu < 2) {
        e.ActorClock();
        YankButton(l, g, e);
        YankKind(l, g, e);
      }
    }
  }
  const F late = gt + F(0.15f);
  const F dur = e.GraphDuration();
  const bool longer = dur > late;
  if (l.mode == 3 && (l.flags1 & 1) && !longer) {
    if (e.ButtonPressed(kRoll, 0.2f) && !e.InputContextAllows(10)) strikeOk = true;
  }
  if (!(l.flags0 & 1)) {
    if (lineT) goto lineTarget;
    {
      const bool force = t && e.ForceZip(t);
      const bool chase = e.ChaseZipComp();
      const bool forceZip = force && !(chase && e.ChaseZip9());
      if (l.flags1 & 4) {
        if (!(gt > F(At<float>(cfg, 0xa84)))) {
          e.ButtonConsume(kWebStrike);
          e.ButtonConsume(e.InputAction8());
        }
        if ((l.flags1 & 1) &&
            (((!(l.flags0 & 0xc) && !forceZip && l.mode != 1) || !t) && !(F(0.0f) >= F(At<float>(cfg, 0xa8c))) &&
             !(gt > F(At<float>(cfg, 0xa88))))) {
          float rec[6];
          e.Record1(rec);
          const F deg = F(rec[5]) * F(57.295776f) - F(l.aimDeg);
          const F fl = std::floor(f(deg * F(0.0027777778f) + F(0.5f)));  // vroundss mode 1
          const F wrapped = Abs(deg - fl * F(360.0f));
          if (F(At<float>(cfg, 0xa8c)) < wrapped && e.TmVf260(t)) return true;
        }
      }
      if (forceZip && e.TmVf4e0(t)) return true;
      if (t) {
        if ((l.flags0 & 8) && fireDone && e.TmVf4f0(t)) return true;
        if (strike && !forceZip) {
          if ((l.flags2 & 4) && l.yankType == 10) {
            ToPull(l, e);
            return false;
          }
          uint8_t b = LineAttached(*p, e) ? 1 : 0;
          if (l.flags1 & 8) b |= 0x80;
          bool loc = false;
          if (pullTag == 0x1d2e1462) {
            b |= 0x20;
          } else {
            if (TwoLines(*p, e)) b |= 2;
            if ((b & 3) && mgr) loc = true;
          }
          if (l.yankKind == 0x13) b |= 0x40;
          if (e.TmVf268(t, l.yankKind, b, loc, l.yankDir)) {
            e.YankConsume(l.yankDir);
            return true;
          }
        }
        if (strikeOk) {
          if (l.move) {
            const uint32_t m = e.FollowMove(l.move);
            if (const uint8_t* mv = e.Move(m)) {
              uint8_t q2[0x90];
              e.QueryInit(q2);
              uint32_t w;
              std::memcpy(q2, &m, 4);
              const int32_t cnt = At<int32_t>(mv, 0x68) < 2 ? At<int32_t>(mv, 0x68) : 2;
              std::memcpy(q2 + 0x14, &cnt, 4);
              for (int32_t i = 0; i < cnt; ++i) {
                w = At<uint32_t>(mv, 0x60 + 4 * i);
                std::memcpy(q2 + 0x0c + 4 * i, &w, 4);
              }
              if (e.TmVf168(q2)) return true;
            }
          }
          if (e.TmVf1a0()) return true;
          if (e.TmVf4e8(t)) return true;
        }
      }
    }
    goto tail;
  }
  if (!lineT) goto tail;
lineTarget:
  if (attachedLate && e.TmVf2f8(l.lineTarget, l.linePoint)) return true;
tail:
  if ((late < dur && 2 < g.frame - p->lineFrame && e.TmVfC8()) || (!e.ModeB() && e.TmVfF8())) return true;
  {
    const bool ended = p->phase.value == 1 && e.GraphLayerEnded();
    if (!gone) {
      if (modeAtEntry != 2) {
        if (!ended) return false;
        goto window;
      }
    } else if (modeAtEntry != 2) {
      goto window;
    }
    if (!(F(0.0f) < F(l.window.end) || F(0.0f) > F(l.window.end))) {  // vucomiss; jne: equal or unordered
      TransitionWindowInit(l.window, p->pullEnd);
      TransitionWindowDefensive(l.window, 0.0f, -1.0f, e.ModeB());
      TransitionWindowOffensive(l.window, 0.0f, -1.0f, e.ModeB());
    }
  }
window:
  return e.AnimTransition(l.window);
}

void WlflBatchA(WebLineFireLocal& l, float dt, const WebLineFireLocalGlobals& g, WebLineFireLocalEngine& e) {
  e.DriverUpdate(0, dt);
  YankButton(l, g, e);
  if ((l.flags1 & 1) && l.mode == 1 && (l.flags1 & 0x40)) {
    if (e.Resolve(l.target) && e.TargetValid(l.target) && !(e.TargetFlags(l.target) & 2)) {
      if (const uint8_t* c = e.CollEntry(l.target); c && !c[0x95] && !c[0xb5] && !c[0xd5]) {
        ToPull(l, e);
        l.flags1 &= 0xbf;
      }
    }
  }
  if ((l.flags1 & 1) && !(l.flags0 & 1)) {
    if (const uint64_t t = e.Resolve(l.target)) {
      bool v;
      if (e.AttackResponse(t, &v) && v) l.flags0 |= 1;
    }
  }
  YankKind(l, g, e);
  if (l.mode == 1) {
    float rate = 1.0f;
    if (!(l.flags1 & 0x20) && l.yankDir == 0) {
      if (F(0.0f) <= F(l.rate)) {
        rate = l.rate;
      } else {
        // 0x128b220 is dereferenced without a test (the processor is always this Local's)
        const WebLineFireProc* p = e.Processor();
        const F at = p->attachTime;
        const F tip = e.TimeInPhase();
        if (p->phase.value == 1 && at < tip) {
          if (e.YankAllowed(e.Resolve(l.target))) {
            const F rem = F(p->duration) - F(e.TimeInState());
            const F pull = g.pullTime > 0.0f ? F(g.pullTime) : F(At<float>(e.MeleeConfig(), 0xa94));
            const F tot = pull + rem;
            F r = 1.0f;
            if (F(0.0f) < tot) r = rem / tot;
            r = MaxSS(r, F(0.1f));
            rate = f(r);
            l.flags0 |= 0x20;
            l.rate = rate;
          }
        }
      }
    }
    e.DilationRate(rate);
  }
  if (g.camera && (l.flags1 & 0x10) && (l.flags0 & 0x10) && l.mode == 3 && int8_t(l.flags1) >= 0) {
    e.Cache110Mark(l.target);
    l.flags1 |= 0x80;
  }
  if (!(l.flags2 & 1) && l.mode == 1) {
    e.CombatStart();
    l.flags2 |= 1;
  }
}

void WlflBatchB(WebLineFireLocal& l, float dt, const WebLineFireLocalGlobals& g, WebLineFireLocalEngine& e) {
  e.DriverUpdate(3, dt);
  Retarget(l, g, e);
  e.ResendMessages();
}

void WlflLineReached(WebLineFireLocal& l, uint32_t id, const uint32_t point[3]) {
  if (id != l.target) return;
  l.flags1 &= 0xfd;
  l.flags0 |= 2;
  l.lineTarget = id;
  std::memcpy(l.linePoint, point, sizeof l.linePoint);
}

void WlflLineLeft(WebLineFireLocal& l, uint32_t id) {
  if (id == l.lineTarget) l.lineTarget = 0;
}

void WlflPulled(WebLineFireLocal& l, uint32_t id, WebLineFireLocalEngine& e) {
  if (id != l.target) return;
  ToPull(l, e);
}

}  // namespace msm2::state
