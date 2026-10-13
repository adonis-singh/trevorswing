// The hero's AnimImpactEventManager words (msm2/anim_impact.h): Init 0xaf44e0, kind 0xaf7d50, fire 0xaf8cb0.
#include "msm2/anim_impact.h"

#include <algorithm>
#include <cmath>

namespace msm2::animimpact {

namespace {
template <class T> T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
}  // namespace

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
  float t;
  if (!e.ClipTime(clip, dt, &t)) return;
  const int32_t kind = get<int32_t>(0x1168);
  const float nt = get<float>(0x1178);
  if ((kind == 2 || kind == 5) && 0.0f <= nt && nt <= t) {
    if (get<uint32_t>(0x1160) != 0) {
      // The no-target hit: the gate for the participant 1 with the flag, then the damage request to each of the move's
      // targets (code 2 without impact times, else 1).
      const int32_t code = get<uint32_t>(0x1150) == 0 ? 2 : 1;
      if (Gate(1, true, nullptr, e)) {
        for (int32_t k = 0; k < get<int32_t>(0x115c); k++)
          Hit(code, 0xffffffffu, e.Resolve(get<uint32_t>(0x1154 + 4 * size_t(k))), e);
      }
      put<int32_t>(0x1164, code);
    }
    put<float>(0x1178, -1.0f);
  }
  for (uint32_t i = 0; i < get<uint32_t>(0x1150); i++) {
    if (b_[0x1138 + i] != 0 || !(get<float>(0x1078 + 4 * size_t(i)) <= t)) continue;
    bool pending = false;
    HitImpact(i, &pending, e);
    if (pending) continue;
    put<int32_t>(0x1184, int32_t(i));
    // A record without a sync index (+0x138) takes the effects (hit pause 0x342a450, 0xaf6870 / 0xaf6f70 / 0xaf5510):
    // not ported; every recorded hero impact has one.
    if (e.SyncIndex(i) == 0) e.Unhosted("AnimImpactEventManager effects of an impact without a sync index");
    b_[0x1138 + i] = 1;
  }
}

// 0xaf61f0.
void Component::HitImpact(uint32_t i, bool* pending, Env& e) {
  *pending = false;
  const int32_t kind = get<int32_t>(0x1168);
  if (!(kind == 2 || kind - 5u <= 1)) return;
  const uint32_t move = get<uint32_t>(0x1160);
  if (move == 0) return;
  const uint32_t syncIndex = e.SyncIndex(i);
  if (syncIndex == 0) return;
  uint32_t handle;  // [rbp+0x120]: the target's handle
  if (!(b_[0x1188] & 4)) {
    handle = get<uint32_t>(0x1154);  // unsynced: the move's first target
  } else {
    handle = 0;
    const Env::Obj sm = e.HeroComponent(0xc24eb60);
    bool gate = false;
    if (sm) {
      handle = e.SyncedParticipant(sm, syncIndex);  // 0x36a0940
      uint8_t* slot = b_.data() + 0x10a8 + 12 * size_t(i);
      // vucomiss against 0 with jne: a NaN counts as zero.
      auto zero = [](float v) { return !(v == v && v != 0.0f); };
      if (zero(rd<float>(slot, 0)) && zero(rd<float>(slot, 4)) && zero(rd<float>(slot, 8))) {
        float p[3];
        e.SyncedPoint(sm, handle, p);  // 0x36a0c00 (+0x30)
        std::memcpy(slot, p, sizeof p);
      }
      gate = Gate(int32_t(syncIndex), false, reinterpret_cast<const float*>(slot), e);
      if (!gate) {
        float rate, time;
        if (e.ClipFields(get<uint32_t>(0x1170), &rate, &time)) {
          const Env::Obj d = e.ImpactData(i);  // 0x16eded0: r14
          float wait = 0.0f;                   // xmm7
          if (d) wait = rd<float>(d, 0x28);
          float x1 = e.StateDt() * rate;
          x1 = wait > x1 ? wait : x1;  // vmaxss xmm1, xmm7, xmm1
          x1 = x1 + get<float>(0x1078 + 4 * size_t(i));
          const float limit = x1 + __builtin_bit_cast(float, 0x38d1b717u);  // .rdata 0x52f7dd4: 0.0001
          if (!(time > limit)) {
            *pending = true;
            return;
          }
        }
      }
    }
    if (!gate) {
      // The failure: an AttackFailedEvent (kind 4, the move, the target) to the hero and the target.
      uint8_t ev[kEventSize] = {};
      auto put32 = [&](size_t o, uint32_t v) { std::memcpy(ev + o, &v, 4); };
      put32(0x138, 4);
      put32(0x13c, move);
      put32(0x140, handle);
      ev[0x158] = 1;
      for (size_t o : {size_t(8), size_t(0x18)}) {
        uint64_t q;
        std::memcpy(&q, ev + o, 8);
        q |= 0xe00;
        std::memcpy(ev + o, &q, 8);
      }
      e.SendAttackFailed(ev, e.HeroHandle(), handle);
      put<int32_t>(0x1164, 2);
      return;
    }
  }
  Hit(2, i, e.Resolve(handle), e);  // 0x28a8970 of the handle
  put<int32_t>(0x1164, 2);
}

namespace {
// vmaxss / vminss: the second operand wins on NaN and equal operands.
float vmax(float a, float b) { return a > b ? a : b; }
float vmin(float a, float b) { return a < b ? a : b; }
}  // namespace

// 0xaf9be0.
bool Component::Gate(int32_t syncIndex, bool flag, const float* posArg, Env& e) {
  if (!(b_[0x1188] & 2)) return true;
  if (!e.HasMove(get<uint32_t>(0x1160))) return true;
  const Env::Obj st = e.MoveState(get<uint32_t>(0x1160), 0x65f62a4bu);  // 0x699ec0
  if (!st) return true;
  if (st[0x29] != 0) return true;
  if (flag && st[0x2a] != 0) return true;
  const Env::Obj sm = e.HeroComponent(0xc24eb60);
  if (!sm) return false;
  const size_t slot = size_t(int64_t(syncIndex)) * 0x344;
  const uint32_t handle = rd<uint32_t>(sm, slot + 0x4c);
  bool r14 = false;
  if (rd<int32_t>(sm, 0xba4) == 0 && !e.SyncedA(sm) && e.SyncedB(sm, handle, 4) && !(sm[slot + 0x38c] & 0x20)) r14 = true;
  const Env::Obj actor = e.Resolve(handle);
  float vec[3] = {0, 0, 0};
  if (actor) {
    const float* p = e.ActorPosition(actor);
    vec[0] = p[0];
    vec[1] = p[1];
    vec[2] = p[2];
  }
  float out[3];
  e.SyncedOffset(sm, handle, posArg, vec, out);
  float nx = out[0], ny = out[1], nz = out[2];
  if (actor) {
    float dx = vec[0] + out[0];
    float dz = vec[2] + out[2];
    float dy = vec[1] + out[1];
    const float* hp = e.HeroPosition();
    dy = dy - hp[1];
    dz = dz - hp[2];
    dx = dx - hp[0];
    float len = 0.0f;
    const float m = vmax(vmax(std::fabs(dz), std::fabs(dy)), std::fabs(dx));
    if (m > 0.0f) {
      const float inv = 1.0f / m;
      const float ty = inv * dy, tz = inv * dz, tx = inv * dx;
      const float sq = std::sqrt((ty * ty + tx * tx) + tz * tz);
      const float inv2 = 1.0f / sq;
      dx = tx * inv2;
      dy = ty * inv2;
      dz = tz * inv2;
      len = sq * m;
    }
    const float dot = (dx * out[0] + dy * out[1]) + dz * out[2];
    const float proj = vmin(vmax(dot, 0.0f), len);
    nx = out[0] - dx * proj;
    nz = out[2] - dz * proj;
    ny = out[1] - dy * proj;
  }
  const float m4 = vmax(std::fabs(nx), std::fabs(nz));
  const float rz = nz * (1.0f / m4), rx = nx * (1.0f / m4);
  const float horiz = (0.0f < m4) ? std::sqrt(rz * rz + rx * rx) * m4 : 0.0f;
  const float ay = std::fabs(ny);
  // The capsule sizes: [[actor]+0x70] of the hero actor ([mgr +0x10]) and of the participant, else .rdata 0x837c650
  // (1, 1, 1); only the third float of each is read.
  auto capsuleZ = [&](Env::Obj a) {
    const Env::Obj tf = a ? rd<Env::Obj>(a, 0) : nullptr;
    return tf ? rd<float>(tf, 0x70 + 8) : 1.0f;
  };
  const float bz = capsuleZ(e.HeroActor());
  const Env::Obj a2 = e.Resolve(handle);
  const float cz = a2 ? capsuleZ(a2) : 1.0f;
  const float sum = bz + cz;
  const float base = vmax(sum * 0.5f, 1.0f);  // .rdata 0x52f7df0: 0.5
  const float x7 = (base - 1.0f) * 0.75f;      // .rdata 0x52f91cc: 0.75
  const float w = e.SyncedWeight(sm, e.HeroHandle());
  const float lo = x7 + 0.75f;
  const float factor = r14 ? 1.0f : 1.0f - w;
  const float limit1 = factor * ((x7 + 1.5f) - lo) + lo;  // .rdata 0x53059b0: 1.5
  bool far = horiz > limit1;
  if (!far) {
    const float limit2 = rd<uint32_t>(sm, 0xbbc) == 0 ? __builtin_bit_cast(float, 0x7149f2cau) : 1.5f;  // 1e30
    far = ay > limit2;
  }
  if (far) return e.GraphHandle(handle);
  return true;
}

// 0xaf7280.
int32_t Component::Nearest(Env& e) {
  float t;
  if (!e.GraphTime(&t)) return -1;
  int32_t best = -1;
  float least = __builtin_bit_cast(float, 0x7149f2cau);  // 1e30
  for (uint32_t i = 0; i < get<uint32_t>(0x1150); i++) {
    const float d = std::fabs(get<float>(0x1078 + 4 * size_t(i)) - t);
    if (d < least) {
      best = int32_t(i);
      least = d;
    }
  }
  return best;
}

// 0xaf55e0.
void Component::Hit(int32_t code, uint32_t impact, Env::Obj target, Env& e) {
  const uint32_t count = get<uint32_t>(0x1150);
  const uint32_t move = get<uint32_t>(0x1160);
  const bool haveRecord = impact < count;  // rbx
  const Env::Obj data = haveRecord ? e.ImpactData(impact) : nullptr;  // r15
  const bool hasMove = e.HasMove(move);                              // r14 (0xfbe2c0)
  float scale = 1.0f;                                                // xmm7
  const uint32_t targetHandle = target ? (((rd<uint16_t>(target, 8) & 0x7ffu) << 20) | (rd<uint32_t>(target, 0xc) & 0xfffffu)) : 0;
  bool built = false;  // [rbp+0x2b8]
  alignas(8) uint8_t req[kRequestSize] = {};
  e.NewRequest(req);
  req[0x1e0] = 1;  // [rbp+0x220] = 1 between the constructor and vf10
  auto q = [&](size_t o) { uint64_t v; std::memcpy(&v, req + o, 8); return v; };
  auto setq = [&](size_t o, uint64_t v) { std::memcpy(req + o, &v, 8); };
  const float nt2 = get<float>(0x117c);
  if (haveRecord && code >= 2 && count > 1 && nt2 > 0.0f) {
    if (data) scale = rd<float>(data, 0xe8) / nt2;
    else scale = (__builtin_bit_cast(float, 0x2edbe6ffu) < std::fabs(nt2)) ? 1.0f / nt2 : 0.0f;  // .rdata 0x5305700: 1e-10
  }
  if (hasMove) {
    if (const Env::Obj special = e.MoveState(move, 0xb6f463c9u)) {  // 0xaf4e20
      if (code == 2 && !(0.0f >= rd<float>(special, 0x28)))  // vcomiss 0, [+0x28]; jae: a NaN goes on
        e.Unhosted("AnimImpactEventManager damage request of a special state type (0xaf55e0 0xaea57d0 branch)");
    } else if (e.MoveState(move, 0x2a103e96u)) {  // 0xaf4f20
      if (code == 2) {
        const Env::Obj c = e.HeroComponent(0xb223f20);
        if (c) e.Special1157e70(c, move);
      }
    } else if (target && (e.MoveState(move, 0x65f62a4bu) || e.MoveState(move, 0xc3823366u))) {  // 0x699ec0, 0xaf4ea0
      built = true;
    }
  }
  if (built) {
    auto put32 = [&](size_t o, uint32_t v) { std::memcpy(req + o, &v, 4); };
    put32(0x138, e.HeroHandle());
    put32(0x150, 3);
    put32(0x13c, 1);
    setq(8, q(8) | 0x8600);
    setq(0x18, q(0x18) | 0x8600);
    const Env::Obj dc = e.HeroComponent(0xb216130);
    if (dc) e.MoveDamage(dc, req, move, code);
    float pause;
    {
      const Env::Obj d2 = haveRecord ? e.ImpactData(impact) : nullptr;
      pause = (d2 && rd<float>(d2, 0x38) >= 0.0f) ? rd<float>(d2, 0x38) : get<float>(0x1174);
    }
    if (pause > 0.0f) e.SetProperty(req, 0xa0fb18acu, &pause, 4);
    const uint8_t one = 1;
    e.SetProperty(req, 0x12865ca2u, &one, 1);
    {
      float f;
      std::memcpy(&f, req + 0x144, 4);
      f = scale * f;
      std::memcpy(req + 0x144, &f, 4);
    }
    setq(8, q(8) | 0x1000);
    setq(0x18, q(0x18) | 0x1000);
    if (haveRecord) {
      const Env::Obj sm = e.HeroComponent(0xc24eb60);
      if (sm) {
        for (uint32_t k = impact + 1; k < count; k++) {
          if (e.SyncedParticipant(sm, e.SyncIndex(k)) == targetHandle) {
            uint32_t fl;
            std::memcpy(&fl, req + 0x160, 4);
            fl = (fl & ~0x100u) | 0x40000000u;
            std::memcpy(req + 0x160, &fl, 4);
            setq(8, q(8) | 0x80000);
            setq(0x18, q(0x18) | 0x80000);
            break;
          }
        }
      }
    }
    // The joint of the impact nearest the clip's time.
    int32_t joint = 0;
    {
      const int32_t k = Nearest(e);
      if (k >= 0) {
        const Env::Obj d3 = e.ImpactData(uint32_t(k));
        if (d3) joint = rd<int32_t>(d3, 0x40);
      }
    }
    e.SetProperty(req, 0x3c019e99u, &joint, 4);
    const float* hp = e.HeroPosition();
    const float* tp = e.ActorPosition(target);
    float dx = tp[0] - hp[0], dz = tp[2] - hp[2];
    const float m = vmax(std::fabs(dx), vmax(std::fabs(dz), 0.0f));
    if (m > 0.0f) {
      const float inv = 1.0f / m;
      const float tz = inv * dz, tx = inv * dx;
      const float inv2 = 1.0f / std::sqrt(tx * tx + tz * tz);
      dz = inv2 * tz;
      dx = inv2 * tx;
    }
    const float dir[3] = {dx, 0.0f, dz};
    float pos[3];
    if (joint == 0) {
      const Env::Obj tf = rd<Env::Obj>(target, 0);
      if (!tf) {
        pos[0] = 0.0f;
        pos[1] = __builtin_bit_cast(float, 0xc9800000u);  // .rdata 0x52f5aac: -1048576
        pos[2] = 0.0f;
      } else {
        // The bounds centre (+0x40) through the transform's rows.
        const float c0 = rd<float>(tf, 0x40), c1 = rd<float>(tf, 0x44), c2 = rd<float>(tf, 0x48);
        pos[0] = (c1 * rd<float>(tf, 0x10) + c2 * rd<float>(tf, 0x20)) + (c0 * rd<float>(tf, 0) + rd<float>(tf, 0x30));
        pos[1] = (c1 * rd<float>(tf, 0x14) + c0 * rd<float>(tf, 4)) + (c2 * rd<float>(tf, 0x24) + rd<float>(tf, 0x34));
        pos[2] = (c1 * rd<float>(tf, 0x18) + c0 * rd<float>(tf, 8)) + (c2 * rd<float>(tf, 0x28) + rd<float>(tf, 0x38));
      }
    } else {
      bool ok = false;
      const int32_t k = Nearest(e);
      if (k >= 0) {
        const Env::Obj d4 = e.ImpactData(uint32_t(k));
        if (d4) {
          const int32_t j = rd<int32_t>(d4, 0x40);
          if (j != 0) ok = e.JointPosition(e.JointHash(j), pos);
        }
      }
      if (!ok) std::memcpy(pos, e.HeroPosition(), 12);
    }
    float neg[3];
    for (int a = 0; a < 3; a++) neg[a] = __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, dir[a]) ^ 0x80000000u);
    e.HitEffect(targetHandle, dir, pos, neg, req);
    if (impact == 0) {  // r12d: the impact index
      if (e.TargetVf20A(target)) {
      } else if (e.TargetVf20B(target)) {
      } else if (!e.TargetBehavior(target)) {
        goto done;
      }
      e.TargetImpact(target);
    }
  }
done:
  put<int32_t>(0x1164, code);
  e.SendRequest(req, code, int32_t(impact), target);
}

}  // namespace msm2::animimpact
