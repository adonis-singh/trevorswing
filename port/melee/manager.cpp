// HeroMeleeManager: the WAM move start 0x10b87a0, the hit 0x10b7ff0 and the start's HeroCombatActionEvent 0x145a420 /
// 0x1459880 (docs/re/melee-start.md).
#include <algorithm>

#include "msm2/melee_manager.h"

namespace msm2::melee {

namespace {

// 0xb221b28: the target list 0x10b87a0 / 0x10b7ff0 read when the move does not resolve (count 0).
alignas(8) const uint8_t kNoTargets[0x10] = {};

const uint8_t* TargetList(MeleeEnv& e, uint32_t move) {
  const uint8_t* mp = e.MoveOf(move);
  return mp ? mp + 0x60 : kNoTargets;
}

// 0x10b7f50(mgr, actor): the actor is a free combat target (also 0x10b87a0's camera test).
bool TargetFree(uint64_t actor, MeleeEnv& e) {
  if (!actor) return false;
  if (!e.HasCombatTargets() || e.CombatTargets105dcd0(actor)) return false;
  return !e.SkirmishCrowded(actor);
}

}  // namespace

int32_t CombatActionOf(uint32_t move, MeleeEnv& e) {
  const uint8_t* mp = e.MoveOf(move);
  if (!mp) return 0;
  const Move m{mp};
  if ((mp[0xd0] & 1) && !((Rd<uint32_t>(mp, 0xd0) >> 23) & 1)) return 4;  // kActiveFinisher
  const uint64_t s = m.selector();
  if ((s >> 12) & 1) return 1;     // kTraversalStrike
  if ((s >> 10) & 1) return 0x12;  // kStealthAttack
  if ((s >> 13) & 1) return 2;     // kWebStrike
  if ((s >> 26) & 1) return 0x2f;  // kMegaVenomBlast
  switch (m.actionName()) {
    case 0x61293e48: return 0x3e;
    case 0x122e3af3: return 0x40;
    case 0x376efb81: return 0x34;
    case 0x48596fdd: return 0x3c;
    case 0xd4d13d15: return 0x45;
    case 0x7590052f: return 0x44;
    case 0x8b526cc9: return 0x39;
    case 0xc0919817: return 0x41;
    case 0xd1bac5cf: return 0x3a;
    case 0xe8e07774: return 5;
    case 0xfa43fc11: return 5;
    case 0xf2ba6e84: return 0x3b;
    case 0xf7119425: return 0x37;
    default: return 0;
  }
}

CombatActionEvent CombatAction(uint32_t move, uint64_t target, MeleeEnv& e) {
  CombatActionEvent ev;
  ev.move = move;
  ev.target = target ? e.ActorHandle(target) : 0;
  ev.set |= 1ull << 10 | 1ull << 11;
  ev.combatAction = CombatActionOf(move, e);
  ev.set |= 1ull << 9;
  if (ev.combatAction == 0x12) {
    ev.stealthType = 1;
    ev.set |= 1ull << 13;
  }
  if (const uint8_t* mp = e.MoveOf(move)) {
    const Move m{mp};
    ev.actionName = m.actionName();
    ev.set |= 1ull << 12;
    if ((Rd<uint32_t>(mp, 0xd0) >> 15) & 1) {
      ev.isSlottedAbility = 1;
      ev.set |= 1ull << 15;
    }
    if (m.kind() == 5) {
      ev.isDodge = 1;
      ev.set |= 1ull << 17;
    }
  }
  return ev;
}

bool StartMove(MeleeManager& g, uint32_t mh, uint32_t flags, MeleeEnv& e) {
  const uint8_t* mp = e.MoveOf(mh);
  if (!mp) return false;
  const Move m{mp};
  g.f6c = -1;
  g.startTime = e.GameTime();
  g.move = mh;
  g.flags &= 0xf9;
  g.ffc = 0;
  const uint8_t* list = TargetList(e, g.move);
  if (Rd<int32_t>(list, 8) > 0) {
    g.targetCount = std::min(Rd<int32_t>(list, 8), 2);
    for (int32_t i = 0; i < g.targetCount; i++) g.targets[i] = Rd<uint32_t>(list, 4 * size_t(i));
    g.targetTime = g.startTime;
  }
  const bool sense = e.HasTrackingSense();
  const uint32_t first = Rd<int32_t>(list, 8) > 0 ? Rd<uint32_t>(list, 0) : 0;
  const uint64_t firstActor = e.Actor(first);
  // 0xfbacb0(user, move)
  wamuser::HeroWAMUser& u = e.User();
  u.moveHandle = mh;
  u.moveTime = e.Now();
  u.f16c = uint8_t((u.f16c & 0xfe) | (e.MoverContactTime() < 0.0f ? 1 : 0));
  e.PickerStart(mh);
  if ((Rd<uint32_t>(mp, 0xd0) >> 15) & 1) {
    uint32_t h;
    if (e.SlottedAbility(mh, &h)) {
      g.ability = h;
      e.SlottedAbilityStart(mh);
    }
  }
  if (((m.selector() >> 19) & 1) && !((m.selector() >> 15) & 1) && e.HasIronArms()) e.IronArmsStart();
  if (((Rd<uint32_t>(mp, 0xd0) >> 26) & 1) && e.HasMegaVenomBlast()) e.MegaVenomBlastStart(mh);
  if (((m.selector() >> 32) & 1) && e.HasRage()) e.RageKillingBlowStart();
  e.Comp54Start(mh);
  e.CacheA8Vf50(0x200);
  if (sense) e.TrackingSenseAttack();
  const bool finisher = mp[0xd0] & 1;
  const bool stealth = (m.selector() >> 10) & 1;
  const bool strike = (m.selector() >> 12) & 1;
  if (Rd<int32_t>(list, 8) == 0) e.PostCombatAction(CombatAction(mh, 0, e));
  for (int32_t i = 0; i < Rd<int32_t>(list, 8); i++) {
    const uint32_t th = Rd<uint32_t>(list, 4 * size_t(i));
    const uint64_t a = e.Actor(th);
    CombatActionEvent ev = CombatAction(mh, a, e);
    ev.isDuplicate = i > 0;
    ev.set |= 1ull << 14;
    e.PostCombatAction(ev);
    if (strike) {
      e.PostStealthTakedown(th);
      if (a) {
        const uint8_t* t = e.Transform(a);
        const Vec3 pos = t ? Vec3{Rd<float>(t, 0x30), Rd<float>(t, 0x34), Rd<float>(t, 0x38)}
                           : Vec3{kNoPosition, kNoPosition, kNoPosition};
        e.PostTraversalStrikeTakedown(th, pos);
      }
    }
  }
  if (finisher) e.UserMoveStarted(g.move);
  if (stealth) e.StealthTakedownStart(list, Rd<uint32_t>(m.variety(), 0x14), !strike);
  const uint8_t* def = m.def();
  if (def[0x1f2] && !(g.flags & 1)) {
    const uint8_t f = g.flags;
    const uint8_t c = uint8_t((((uint8_t(Rd<uint32_t>(mp, 0xd0) >> 15) << 6) ^ f) & 0x40) ^ f);
    g.flags = c;
    const uint8_t kills = (mp[0x1b8] & 4) ? mp[0x194] : def[0x2c4];
    g.flags = uint8_t(uint8_t(kills << 7) | (c & 0x7f));
    if (!m.def()[0x312]) e.InvolvedAttackStart();
  }
  const bool free = TargetFree(firstActor, e);
  const uint64_t s = m.selector();
  const bool perchStrike = ((s >> 12) & 1) && !((s >> 20) & 1) && e.Hero8b5090();
  e.CombatCameraStart(mh, (free && !perchStrike) || m.def()[0x381]);
  if (e.ManagerVf30()) e.HudAttack(m.actionName(), first);
  if (!(flags & 4)) {
    const uint32_t h = g.move;
    if (e.MoveOf(h)) {
      const uint8_t* l2 = TargetList(e, g.move);
      if (Rd<int32_t>(l2, 8) > 0) {
        DamagePacket p;
        BuildDamagePacket(e.User(), h, 2, p, false, e);
        for (int32_t i = 0; i < Rd<int32_t>(l2, 8); i++) {
          const uint32_t th = Rd<uint32_t>(l2, 4 * size_t(i));
          const uint64_t a = e.Actor(th);
          if (a && e.HasHitReact(a)) {
            p.target = th;
            p.set |= kPkTarget;
            e.SendHit(a, e.HeroHandle(), p);
          }
        }
      }
    }
  }
  if (!(flags & 2)) {
    const void* app = Rd<const void*>(m.damage(), kDpApplication);
    if (!(e.IsA(app, 0x7ea60717) && Rd<const void*>(m.damage(), kDpApplication))) {
      uint32_t id;
      if (e.AnimAsset(e.CurrentAnim(), &id)) g.animDamage = e.AnimDamageStart(id);
    }
  }
  const uint8_t* l3 = TargetList(e, g.move);
  uint32_t targets[2] = {0, 0};
  const int32_t n = std::min(Rd<int32_t>(l3, 8), 2);
  for (int32_t i = 0; i < n; i++) targets[i] = Rd<uint32_t>(l3, 4 * size_t(i));
  g.webEvents = e.WebLineEvents(targets, n);
  e.TimeScaleClear(0);
  e.TimeScaleClear(0x15);
  if (Rd<int32_t>(list, 8) == 0 && !m.def()[0x451]) e.TimeScaleReset(0);
  if (firstActor && strike && !TargetFree(firstActor, e) && !m.def()[0x381] && e.HasTimedStrikeTarget(firstActor)) {
    e.TimeScaleReset(0);
    e.TimeScaleReset(0x15);
  }
  if (finisher) e.FinisherStat();
  if (((mp[0xd0] >> 2) & 1) && ((mp[0xd0] >> 3) & 1)) {
    g.comboTarget = first;
    g.comboTime = -1.0f;
  }
  if (!(g.flags & 8)) {
    if (const uint8_t* m2 = e.MoveOf(g.move)) {
      g.flags |= 8;
      for (uint32_t i = 0; i < Rd<uint32_t>(Rd<const uint8_t*>(m2, 0x90), 0x320); i++)
        e.ReactTank(Rd<uint32_t>(SelfRel(Rd<const uint8_t*>(m2, 0x90) + 0x318), 4 * size_t(i)));
      const uint8_t* d2 = Rd<const uint8_t*>(m2, 0x90);
      if (const uint32_t twitch = Rd<uint32_t>(d2, 0x33c)) e.ReactTwitch(twitch);
      if (Rd<const uint8_t*>(m2, 0x90)[0x310]) e.DisableReacts();
      if (Rd<const uint8_t*>(m2, 0x90)[0x311]) e.ReactInvulnerable();
      if ((Rd<uint32_t>(m2, 0xd0) >> 15) & 1) e.ReactAbility(Rd<uint32_t>(Rd<const uint8_t*>(m2, 0x90), 0x34));
    }
  }
  return true;
}

void DeliverDamage(MeleeManager& g, MeleeEnv& e) {
  const uint32_t h = g.move;
  if (!e.MoveOf(h)) return;
  const uint8_t* list = TargetList(e, g.move);
  if (Rd<int32_t>(list, 8) <= 0) return;
  DamagePacket p;
  BuildDamagePacket(e.User(), h, 2, p, false, e);
  for (int32_t i = 0; i < Rd<int32_t>(list, 8); i++) {
    const uint32_t th = Rd<uint32_t>(list, 4 * size_t(i));
    const uint64_t a = e.Actor(th);
    if (a && e.HasHitReact(a)) {
      p.target = th;
      p.set |= kPkTarget;
      e.SendHit(a, e.HeroHandle(), p);
    }
  }
}

void ReactEnd(MeleeManager& g, MeleeEnv& e) {
  if (!(g.flags & 8)) return;
  g.flags &= 0xf7;
  const uint8_t* m = e.MoveOf(g.move);
  if (!m) return;
  // 0x195c4c0(def +0x2e8, i): the element i of the def's level list (its self-relative elements at +0x318).
  for (uint32_t i = 0; i < Rd<uint32_t>(Rd<const uint8_t*>(m, 0x90), 0x320); i++)
    e.ReactTankEnd(Rd<uint32_t>(SelfRel(Rd<const uint8_t*>(m, 0x90) + 0x318), 4 * size_t(i)));
  const uint8_t* d = Rd<const uint8_t*>(m, 0x90);
  if (d[0x310]) e.EnableReacts();
  if (Rd<const uint8_t*>(m, 0x90)[0x311]) e.ReactVulnerable();
  if ((Rd<uint32_t>(m, 0xd0) >> 15) & 1) e.ReactAbilityEnd();
}

void HitWindowStart(MeleeManager& g, MeleeEnv& e) {
  if (g.flags & 2) return;
  g.flags |= 2;
  const uint8_t* m = e.MoveOf(g.move);
  if (g.flags & 1) e.InvolvedAttackEnd();
  bool stealth = false, finisher = false;
  if (m) {
    stealth = (Rd<uint32_t>(m, 0xd0) >> 10) & 1;
    finisher = m[0xd0] & 1;
  }
  if (stealth) {
    const uint64_t f = Rd<uint64_t>(m, 0xd0);
    const bool kept = (m[0xd0] & 0x80) || ((f >> 20) & 1);
    e.StealthTakedownEnd(TargetList(e, g.move), kept);
  }
  if (e.HasUser()) e.PickerHitStamp();
  e.Comp54End();
  if (finisher) e.UserFinisherHit();
  if (m && Rd<const uint8_t*>(m, 0x90)[0x328]) ReactEnd(g, e);
  if (e.RageHit()) {}
  if (e.ManagerVf30()) e.HudHitWindow();
}

void HitWindowEnd(MeleeManager& g, MeleeEnv& e) {
  if (g.flags & 4) return;
  g.flags |= 4;
  const uint8_t* m = e.MoveOf(g.move);
  if (m && Rd<const uint8_t*>(m, 0x90)[0x328] == 0) ReactEnd(g, e);
  e.SlottedAbilityHitEnd();
}

// ---- 0x10b81f0 ------------------------------------------------------------------------------------------------------

void EndMove(MeleeManager& g, MeleeEnv& e) {
  if (g.move == 0) return;
  const uint8_t* mp = e.MoveOf(g.move);
  if (mp) {
    const uint8_t* def = Move{mp}.def();
    if (((!(g.flags & 2) && def[0x3e8]) || def[0x3e9]) && e.ManagerVf30()) e.CombatCameraHoldEnd();
  }
  if (!(g.flags & 2)) HitWindowStart(g, e);
  HitWindowEnd(g, e);
  if (e.HasUser()) e.UserMoveEnd();
  e.Comp54MoveEnd();
  e.CacheA8Vf58(0x200);
  const uint8_t* list = TargetList(e, g.move);
  const uint32_t sel = mp ? Rd<uint32_t>(mp, 0xd0) : 0;
  const bool finisher = mp && (sel & 1);
  const bool strike = mp && ((sel >> 12) & 1);
  for (int32_t i = 0; i < Rd<int32_t>(list, 8); i++) {
    const uint64_t a = e.Actor(Rd<uint32_t>(list, 4 * size_t(i)));
    if (a && e.HasHitReact(a)) e.TargetAttackEnd(a, g.move);
  }
  if (strike) e.TraversalStrikeEnd();
  if (finisher && e.HasUser()) e.UserFinisherEnd();
  if (mp) {
    if (((sel >> 19) & 1) && !((sel >> 15) & 1) && e.HasIronArms()) e.IronArmsEnd();
    if (((sel >> 26) & 1) && e.HasMegaVenomBlast()) e.MegaVenomBlastEnd();
  }
  if (!e.TimeScaleActive(0)) e.TimeScaleSet(0);
  if (!e.TimeScaleActive(0x15)) e.TimeScaleSet(0x15);
  e.TimeScaleClear(0);
  e.TimeScaleClear(0x15);
  e.CombatCameraMoveEnd();
  if (g.comboTarget != 0) g.comboTime = 0.5f;
  const double now = e.GameTime();
  g.endTime = now;
  if (Rd<int32_t>(list, 8) > 0) g.targetTime = now;
  e.Comp68End();
  e.RemoveComponent(g.animDamage);
  g.animDamage = 0;
  e.RemoveComponent(g.webEvents);
  g.flags &= 0xfd;
  g.webEvents = 0;
  g.move = 0;
  g.ability = 0;
  g.ffc = 0;
}

}  // namespace msm2::melee
