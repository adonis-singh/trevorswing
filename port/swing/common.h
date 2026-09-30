// Swing helpers shared by Physics and its subfunctions.
#pragma once
#include "msm2/swing.h"

namespace msm2 {

// 0x1339490 / 0x1339540: local attach point A (+0x4f8) / B (+0x504) to world through the attach transform:
// out.x = (z*R2.x + x*R0.x) + (y*R1.x + T.x), rows R = +0x490/+0x4a0/+0x4b0, T = +0x4c0.
Vec3 Swing_WorldAttach(const SwingDriver& d, const Vec3& local);
inline Vec3 Swing_WorldAttachA(const SwingDriver& d) { return Swing_WorldAttach(d, d.attach_a); }
inline Vec3 Swing_WorldAttachB(const SwingDriver& d) { return Swing_WorldAttach(d, d.attach_b); }
// Inline in UpdateMotion (0x133b3c8) and 0x133a500: same transform with x = (x*R0.x + y*R1.x) + (z*R2.x + T.x).
Vec3 Swing_WorldAttachAlt(const SwingDriver& d, const Vec3& local);
// Inline in Physics (0x1334793): world to local, (w - T) * inverse rows +0x4d0:
// out.x = (q.y*I1.x + q.x*I0.x) + q.z*I2.x.
Vec3 Swing_LocalAttach(const SwingDriver& d, const Vec3& w);

// Inline horizontal normalisation: m = max(max(|z|, 0), |x|); if 0 < m: (x, z) *= 1/m, then *= 1/sqrt(z² + x²).
Vec3 Swing_NormXZ(float x, float z);

// 0x1332a60 Drag(this, out, &V, h): speed loss from the active SwingDragItem.
Vec3 Swing_Drag(const SwingDriver& d, const Vec3& V, float h);

}  // namespace msm2
