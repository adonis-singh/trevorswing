// TM_TransitionPointLaunch 0x111cb10 and the PointLaunch transition data builders.
#include <bit>
#include <cmath>
#include <cstring>

#include "msm2/launch_tm.h"

namespace msm2::launch {

namespace {

constexpr float kC0001 = 1e-4f, kDeg = 57.2957763671875f;

// Robust length with the operand order of 0x111cefe / 0x13a07e3: m = max(max(|z|, |y|), |x|),
// sqrt((y*y + x*x) + z*z) * m after scaling by 1/m, 0 when !(0 < m).
float RobustLen3(float x, float y, float z) {
  float m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  float s = 1.0f / m;
  float xs = s * x, ys = s * y, zs = s * z;
  float r = std::sqrt((ys * ys + xs * xs) + zs * zs) * m;
  return 0.0f < m ? r : 0.0f;
}

float RobustLenXZ(float x, float z) {
  float m = fmax_sse(fabs_bits(z), fabs_bits(x));
  float s = 1.0f / m;
  float zs = s * z, xs = s * x;
  float r = std::sqrt(zs * zs + xs * xs) * m;
  return 0.0f < m ? r : 0.0f;
}

bool SlotFlag(const uint8_t* in, int k) { return (in[0xbab8 - 0xba80 + k * 0x34] >> 1) & 1; }
uint32_t SlotU32(const uint8_t* in, int off, int k) {
  uint32_t v;
  std::memcpy(&v, in + off - 0xba80 + k * 0x34, 4);
  return v;
}
// 0x1048510(input, out, k, 0)
uint32_t SlotId(const uint8_t* in, int k) { return SlotFlag(in, k) ? SlotU32(in, 0xba88, k) : 0; }
// 0x1048c50(input, k, 0x1e, 0x25)
bool SlotButton(const uint8_t* in, int k) {
  uint32_t c = SlotU32(in, 0xbaa4, k);
  return SlotFlag(in, k) && (c == 0x1e || c == 0x25);
}

uint8_t Bit(uint32_t v, int b) { return (v >> b) & 1; }

}  // namespace

PointLaunchTD TdInit() {
  PointLaunchTD td{};
  td.Size = 0x88;
  td.F44 = -1;
  td.F58 = std::bit_cast<float>(0x7149f2cau);
  td.Anim68 = 0x85d56a60;
  td.Anim70 = 0x9c31e260;
  td.Anim74 = 0x7b02a7a4;
  td.Anim78 = 0xa3d840c8;
  td.Anim7c = 0xd1f08899;
  td.F84 = 0x80;
  return td;
}

void TdAnims(PointLaunchTD& td, const float (&m)[4][4], bool r8, bool r9, TmQueries& q) {
  uint8_t a = td.F82, c = td.F83;
  if (a & 0x40) {
    td.Anim68 = 0x12912906, td.Anim6c = 0xa9da6f87;
    return;
  }
  if (c & 1) {
    td.Anim68 = 0xe99e106e, td.Anim6c = 0x22948eee;
    return;
  }
  if (a & 0x20) {
    float uy = m[1][1];
    if (!(uy >= -0.45f)) {
      td.Anim60 = 0, td.Anim68 = 0xe07f6bab, td.Anim6c = 0xa164811e;
      return;
    }
    if (uy > 0.7f) {
      td.Anim60 = 0, td.Anim68 = 0xe07f6bab, td.Anim6c = 0x7288f63b;
      return;
    }
    Vec3 n1 = Norm({m[1][0], 0.0f, m[1][2]});
    Vec3 n2 = Norm({n1.z, 0.0f, -n1.x});
    Vec3 w = q.ToWorld(td.Entity, td.Local);
    float dx = w.x - m[3][0], dy = w.y - m[3][1], dz = w.z - m[3][2];
    float p = (dy * n1.y + dx * n1.x) + dz * n1.z;
    Vec3 n3 = Norm({dx - n1.x * p, dy - p * n1.y, dz - n1.z * p});
    float s = (dy * n2.y + dx * n2.x) + dz * n2.z;
    Vec3 n4 = Norm({dx - s * n2.x, dy - s * n2.y, dz - s * n2.z});
    Vec3 down{0.0f, -1.0f, 0.0f};
    float a1 = AngleBetween(down, n3);
    float a2 = AngleBetween(down, n4);
    if (-0.1f > m[2][1] && !(a2 * kDeg >= 45.0f) && !(a1 * kDeg >= 25.0f)) {
      td.Anim60 = 0xf2deb767, td.Anim68 = 0x087fa957, td.Anim6c = 0x74740bb3;
      return;
    }
    td.Anim60 = 0xe94e5e66, td.Anim68 = 0x12912906, td.Anim6c = 0xa9da6f87;
    return;
  }
  if (a & 0x80) {
    td.Anim68 = 0xdeec09f4, td.Anim6c = 0xbb2a5c80;
    return;
  }
  if (a & 4) {
    if (!r9) {
      td.F83 = c | 0x60, td.Anim68 = 0x58509ac2, td.Anim6c = 0x85d56a60;
    } else {
      td.Anim68 = 0xdeec09f4, td.Anim6c = 0xbb2a5c80;
    }
    return;
  }
  if (a & 2) {
    if (!r9) {
      td.F83 = c | 0x60, td.Anim68 = 0x58509ac2, td.Anim6c = 0x85d56a60;
    } else {
      td.Anim68 = 0x3cdbe66b, td.Anim6c = 0x32fec5df;
    }
    return;
  }
  if (a & 8) {
    td.Anim68 = 0xdde130f2, td.Anim6c = 0;
    return;
  }
  if (!(a & 0x10)) {
    td.Anim68 = 0x85d56a60, td.Anim6c = 0;
    return;
  }
  td.Anim68 = 0x6132c1f5, td.Anim6c = 0x93325419;
  if (!r9) {
    td.Anim68 = 0x58509ac2, td.F83 = c | 0x60, td.Anim6c = 0x85d56a60;
    return;
  }
  if (!r8) return;
  Vec3 w = q.ToWorld(td.Entity, td.Local);
  float v = (w.z - m[3][2]) * m[2][2] + (w.x - m[3][0]) * m[2][0];
  if (v >= -0.7f) return;
  td.F83 |= 0x20;
  td.Anim68 = 0x35aad78d;
}

void TdAnim70(PointLaunchTD& td, const float (&m)[4][4], bool r8, const LedgePathComponent* ledge, TmQueries& q) {
  Vec3 w = q.ToWorld(td.Entity, td.Local);
  float len = RobustLen3(m[3][0] - w.x, m[3][1] - w.y, m[3][2] - w.z);
  if (len > 26.0f && len < 44.0f) td.Anim70 = 0x7efc1e57;
  if (ledge && Bit(ledge->Flags, 18) && r8) td.Anim74 = 0x25539773, td.Anim7c = 0x120418f4, td.Anim78 = 0xfbb8c77e;
  if (((td.F82 & 0x20) && -0.7f > m[1][1]) || (td.F83 & 1)) td.Anim70 = 0xb12571e8;
}

TmOut TransitionPointLaunch(TmFields& tm, uint32_t flags, uint32_t arg3, const TmInputs& in, TmQueries& q) {
  TmOut out{};
  const bool b20 = Bit(flags, 20);
  const bool moving = Bit(tm.F7c0, 28) || !(kC0001 >= in.TrackerSpeed);
  if (moving && !Bit(flags, 4)) return out;
  const bool has = in.HasTarget;
  if (!has && moving) return out;
  if (!(has && moving) && in.TargetLocked) flags |= 1;
  if (tm.LastFrame == in.Frame) return out;
  tm.LastFrame = in.Frame;
  const uint8_t b1 = Bit(flags, 1);

  const PerchRecord* rec = q.Target();
  if (!rec || rec->Type == 0x10) return out;
  if (rec->Type == 0x14) {
    out.Path = TmPath::Perch;
    out.Ret = q.TransitionPerch(flags & 1);
    return out;
  }
  if (Bit(flags, 10)) rec = q.TargetAlt();

  const uint8_t* inp = in.Input;
  const uint32_t id14 = SlotId(inp, 0xe), id4 = SlotId(inp, 4);
  if (!((SlotFlag(inp, 0xe) && id14 == rec->Id) || (SlotFlag(inp, 4) && id4 == rec->Id) || Bit(flags, 10) ||
        inp[0xba86 - 0xba80] != 0))
    return out;

  uint32_t entId;
  const LedgePathComponent* ledge;
  bool custom;
  EntHandle entity;
  if (!q.Entity(rec->Handle, &entId, &ledge, &custom, &entity)) return out;
  if (entId == in.CurTargetId) flags |= 1;
  const bool same = flags & 1;

  const int k = id14 == rec->Id ? 0xe : id4 == rec->Id ? 4 : -1;
  const bool pressed = k >= 0 && SlotButton(inp, k);
  const bool gate = pressed ? q.Trigger(0x775e96e1) : q.Gate();
  if (!same && !gate) return out;

  const bool notF7c4 = !(tm.F7c4 & 1);
  if (!((!Bit(tm.F7c4, 1) && ledge->Kind == 2) || notF7c4 || in.Has1c0)) return out;

  const float(&m)[4][4] = tm.Hero;
  const Vec3 t = rec->Target;
  const float dist3 = RobustLen3(t.x - m[3][0], t.y - m[3][1], t.z - m[3][2]);
  const float distXZ = RobustLenXZ(t.x - m[3][0], t.z - m[3][2]);
  const float dy = t.y - m[3][1];
  const uint8_t b9 = Bit(flags, 9);
  const uint32_t d0 = tm.F7d0;
  const bool sameTarget = entId == in.CurTargetId;
  const auto sound = [&](uint32_t hash) {
    q.Sound(hash);
    out.Ret = true;
    return out;
  };
  const auto base = [&] {
    PointLaunchTD td = TdInit();
    td.Entity = entity;
    td.Local = q.ToLocal(td.Entity, t);
    return td;
  };
  const auto request = [&](PointLaunchTD& td, uint32_t cls) {
    out.Td = td;
    return q.Request(cls, td);
  };

  if (((tm.F7ff & 0x14) == 4 && !custom) || Bit(ledge->Flags, 15)) {
    if (b9 || moving || b20) return out;
    if (d0 & 0x180000) {
      out.Path = TmPath::Hang;
      PointLaunchTD td = base();
      const bool near = !(dist3 >= 10.0f);
      td.Anim68 = 0, td.Anim74 = 0, td.Anim7c = 0x40a66ef2;
      td.Anim70 = near ? 0xd5184012 : 0x96f1cbfd;
      td.F80 = 2, td.F81 = 1;
      td.F83 |= 2;
      td.Anim78 = near ? 0xd1910ae5 : 0xb52c2508;
      td.F82 = (td.F82 & 0xf9) | Bit(d0, 19) << 2 | Bit(d0, 20) << 1;
      td.F58 = rec->Dist94;
      if (sameTarget) td.F85 |= 3;
      if (!request(td, kClassPointLaunch)) return out;
      if (sameTarget) q.SetTarget(0);
      return sound(pressed ? 0x775e96e1 : 0xcd07a28);
    }
    const uint8_t f8 = Bit(flags, 8), f11 = Bit(flags, 11);
    const float ady = fabs_bits(dy);
    if (!b1 && !f11 && !(distXZ >= 8.2f) && !(ady >= 5.0f)) {
      out.Path = TmPath::ScaledLedge;
      uint32_t anim = !(distXZ >= 2.0f) ? 0x532b6ea9 : 0x70fc5ada;
      if (dy > 0.0f) anim = (!(distXZ >= 1.5f) && !(dy >= 2.0f)) ? 0xd4dbb88f : 0xf70c8cfc;
      if (!q.RequestLedge(anim, *rec)) return out;
      if (sameTarget) q.SetTargetOwner();
      return sound(pressed ? 0x775e96e1 : 0xcd07a28);
    }
    if (b1 || f11 || distXZ >= 8.2f) {
      if (distXZ > 20.0f || f11) {
        out.Path = TmPath::LedgeFar;
        PointLaunchTD td = base();
        td.F82 = (td.F82 & 0xcf) | ((f11 << 1 | b1) << 4);
        td.F58 = rec->Dist94;
        TdAnims(td, m, f8, rec->NoAnim == 0, q);
        TdAnim70(td, m, true, ledge, q);
        if (f11) td.F80 = 1;
        if (sameTarget) td.F85 |= 3;
        if (!request(td, kClassPointLaunch)) return out;
        if (sameTarget) q.SetTarget(0);
        return sound(pressed ? 0x775e96e1 : 0xcd07a28);
      }
    }
    out.Path = TmPath::LedgeNear;
    PointLaunchTD td = base();
    td.F82 = Bit(d0, 16) << 6 | f11 << 5 | b1 << 4 | Bit(d0, 19) << 2 | Bit(d0, 20) << 1 | (td.F82 & 0x89);
    td.F83 = (td.F83 & 0xfe) | Bit(d0, 18);
    td.F58 = rec->Dist94;
    TdAnims(td, m, f8, rec->NoAnim == 0, q);
    td.F83 |= 2;
    td.F80 = 0, td.F81 = 2;
    const float fwd = ((t.y - m[3][1]) * m[1][1] + (t.x - m[3][0]) * m[1][0]) + (t.z - m[3][2]) * m[1][2];
    td.Anim78 = 0xfbb8c77e;
    td.Anim70 = fwd >= -0.15f ? 0xf7569cde : 0x5e8082ad;
    td.Anim74 = 0;
    if (sameTarget) td.F85 |= 3;
    if (!request(td, kClassPointLaunch)) return out;
    if (sameTarget) q.SetTarget(0);
    return sound(pressed ? 0x775e96e1 : 0xcd07a28);
  }

  if (moving || b20) {
    if (has) q.ClearTarget();
    return out;
  }

  out.Path = TmPath::Normal;
  const uint8_t f10 = Bit(flags, 10);
  PointLaunchTD td = base();
  td.F58 = rec->Dist94;
  uint8_t dl = Bit(flags, 11) << 5 | b1 << 4 | Bit(d0, 11) << 3 | Bit(d0, 19) << 2 | Bit(d0, 20) << 1;
  uint8_t cl = (uint8_t)((uint8_t)(((flags >> 16) & 0xff) << 1 | Bit(flags, 12)) << 6);
  cl = (cl | (td.F82 & 1)) & 0xcf;
  td.F82 = dl | cl;
  td.F83 = (uint8_t)((Bit(flags, 13) | (td.F83 & 0x7e)) ^ (uint8_t)((flags >> 9) << 7));
  td.F84 = (uint8_t)(Bit(d0, 8) << 5 | Bit(flags, 14) << 2 | f10 << 1 | (td.F84 & 0xd8) | f10);
  td.Handle48 = q.Handle48((td.F82 & 4) || (td.F82 & 2));
  if (flags & 0x40) td.F82 = (td.F82 & 0xed) | 4;
  if (flags & 0x80) td.F83 |= 0x10;
  if (sameTarget) td.F85 |= 3;
  TdAnims(td, m, Bit(flags, 8), rec->NoAnim == 0, q);
  TdAnim70(td, m, !Bit(d0, 8), ledge, q);
  td.F64 = arg3 ? arg3 : td.Anim60;

  if (in.Has1c0) {
    td.F84 = (td.F84 & 0x3f) | 0x40;
    td.F5c = q.PerchDist();
    if (td.F82 & 0x10) {
      td.F83 &= 0x9f;
      td.Anim68 = 0x6132c1f5, td.Anim6c = 0x93325419;
    }
  } else {
    const uint8_t a = td.F82;
    if (((a & 2) || ((a & 4) && !(a & 0x80))) && !(dist3 >= 20.0f) && !custom && rec->NoAnim == 0) {
      const bool near = !(dist3 >= 10.0f);
      td.Anim68 = 0, td.Anim6c = 0, td.Anim74 = 0;
      td.Anim70 = near ? 0xd5184012 : 0x96f1cbfd;
      td.Anim7c = 0x40a66ef2;
      td.F80 = 2, td.F81 = 1;
      td.Anim78 = near ? 0xd1910ae5 : 0xb52c2508;
      td.F83 |= 6;
    }
    if ((a & 0x10) && rec->NoAnim == 0 && !(distXZ >= 5.0f) && !(fabs_bits(dy) >= 2.0f) && !custom) {
      td.Anim68 = 0, td.Anim6c = 0, td.Anim74 = 0;
      td.Anim70 = !(distXZ >= 3.0f) ? 0x921c68f4 : 0xc446cf72;
      td.Anim78 = 0x00e2926c;
      td.F83 |= 6;
      td.Anim7c = 0x40a66ef2;
      td.F80 = 2, td.F81 = 1;
    }
  }
  if (td.F82 & 0x80) {
    td.F83 |= 2;
    td.F80 = 2;
  }
  if (custom) {
    if (uint32_t a = q.CustomAnim()) td.Anim7c = a;
    if (q.CustomModeA()) {
      if (!q.CustomPickA(&td.Handle50, {m[3][0], m[3][1], m[3][2]}, t)) td.Anim74 = 0x88c61116;
    } else if (q.CustomModeB(&td.Handle50, {m[3][0], m[3][1], m[3][2]}) && !q.CustomModeB2()) {
      float d;
      if (q.CustomEntityDist(td.Handle50, t, &d) && !(d < 4.05f)) {
        td.Anim74 = 0x7b02a7a4;
        td.Anim7c = d < 10.0f ? 0xcab44b41 : 0x6e124ab2;
      } else {
        td.Anim74 = 0x5c48554e, td.Anim7c = 0xe0a22a78;
      }
    }
  }
  if (ledge->Kind == 9) {
    td.F58 = 1.0f;
    td.F80 = 1;
    if (!request(td, kClassPointLaunchKind9)) return out;
  } else {
    if (!request(td, kClassPointLaunch)) return out;
    if (sameTarget) q.SetTarget(0);
  }
  return sound(pressed ? 0x775e96e1 : 0xcd07a28);
}

}  // namespace msm2::launch
