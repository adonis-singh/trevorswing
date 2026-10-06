// Shared math for the MSM2 traversal port. Every function reproduces the original bit for bit:
// same float/double precision, same operation order, same select/blend semantics, true divisions,
// no FMA. RVAs refer to Spider-Man2.exe v1.131.0.0 (image base 0x140000000). Notes: docs/re/math.md.
//
// The game runs these with MXCSR FTZ|DAZ (ts::set_game_mxcsr()); results depend on it.
//
// Pointer arguments of the original (out pointer first, then inputs) become return values and const
// references here; argument order is otherwise the original's. Vec3 is 12 bytes (x, y, z), Y up.
#pragma once
#include <cstdint>

#include "tse/simd.h"

namespace msm2 {

struct Vec3 {
  float x, y, z;
};
struct Vec4 {
  float x, y, z, w;
};
struct Quat {
  float x, y, z, w;
};
// 3x3 rotation, three rows of 3 floats (36 bytes, 12-byte row stride). Row vectors: v' = v*M.
struct Mat3 {
  Vec3 r[3];
};
// World transform: row-major 4x4 floats, rows X/Y/Z basis then translation at +0x30.
struct Mat4 {
  Vec4 r[4];
};
static_assert(sizeof(Vec3) == 12 && sizeof(Quat) == 16 && sizeof(Mat3) == 36 && sizeof(Mat4) == 64);

// ---- strict arithmetic ----------------------------------------------------------------------------
// sf / sd: float / double whose + - * / each compile to one AVX instruction with the operands in source
// order (the strict scalars of tse/simd.h). With two NaN operands x86 returns the first source operand's NaN (quieted), and a
// NaN sign survives only if negations are not folded into adds/subtracts. Plain float arithmetic gives
// the compiler both freedoms, so NaN-exact code does all arithmetic through sf/sd. `a op b` below is
// `vopss dst, a, b` in Intel operand order.
struct sf {
  float v;
  sf() = default;
  constexpr sf(float x) : v(x) {}
  explicit operator float() const { return v; }
};
struct sd {
  double v;
  sd() = default;
  constexpr sd(double x) : v(x) {}
  explicit operator double() const { return v; }
};
#define MSM2_STRICT_OP(T, op, fn)                                     \
  inline T operator op(T a, T b) { return simd::fn(a.v, b.v); }       \
  inline T& operator op##=(T& a, T b) { return a = a op b; }
MSM2_STRICT_OP(sf, +, add_ss)
MSM2_STRICT_OP(sf, -, sub_ss)
MSM2_STRICT_OP(sf, *, mul_ss)
MSM2_STRICT_OP(sf, /, div_ss)
MSM2_STRICT_OP(sd, +, add_sd)
MSM2_STRICT_OP(sd, -, sub_sd)
MSM2_STRICT_OP(sd, *, mul_sd)
MSM2_STRICT_OP(sd, /, div_sd)
#undef MSM2_STRICT_OP
// Unary minus is the vxorps sign flip.
inline sf operator-(sf a) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, a.v) ^ 0x80000000u); }
inline sd operator-(sd a) {
  return __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, a.v) ^ 0x8000000000000000ull);
}
inline bool operator<(sf a, sf b) { return a.v < b.v; }
inline bool operator>(sf a, sf b) { return a.v > b.v; }
inline bool operator<=(sf a, sf b) { return a.v <= b.v; }
inline bool operator>=(sf a, sf b) { return a.v >= b.v; }
inline bool operator==(sf a, sf b) { return a.v == b.v; }
inline bool operator!=(sf a, sf b) { return a.v != b.v; }
inline bool operator<(sd a, sd b) { return a.v < b.v; }
inline bool operator>(sd a, sd b) { return a.v > b.v; }
inline bool operator<=(sd a, sd b) { return a.v <= b.v; }
inline bool operator>=(sd a, sd b) { return a.v >= b.v; }
inline bool operator==(sd a, sd b) { return a.v == b.v; }
inline bool operator!=(sd a, sd b) { return a.v != b.v; }
// vcvtss2sd / vcvtsd2ss.
inline sd widen(sf a) { return simd::cvtss_sd(a.v); }
inline sf narrow(sd a) { return simd::cvtsd_ss(a.v); }
// vsqrtss / vsqrtsd.
inline sf sqrt_ss(sf a) { return simd::sqrt_ss(a.v); }
inline sd sqrt_sd(sd a) { return simd::sqrt_sd(a.v); }

// Float with the given bit pattern (constants are written as the bits the binary loads; signalling NaNs
// are kept).
constexpr float FloatFromBits(uint32_t b) { return __builtin_bit_cast(float, b); }
// One vsqrtss (0x13a65ca).
inline sf SqrtSS(sf a) { return sqrt_ss(a); }
// vxorps with the sign mask 0x80000000 (0x3113c5d); never folded into a neighbouring add/sub.
inline sf FlipSign(sf a) { return -a; }

// Component-wise ops, strict.
inline Vec3 operator+(Vec3 a, Vec3 b) {
  return {float(sf(a.x) + b.x), float(sf(a.y) + b.y), float(sf(a.z) + b.z)};
}
inline Vec3 operator-(Vec3 a, Vec3 b) {
  return {float(sf(a.x) - b.x), float(sf(a.y) - b.y), float(sf(a.z) - b.z)};
}
inline Vec3 operator-(Vec3 a) { return {float(-sf(a.x)), float(-sf(a.y)), float(-sf(a.z))}; }
inline Vec3 operator*(Vec3 a, float s) { return {float(sf(a.x) * s), float(sf(a.y) * s), float(sf(a.z) * s)}; }
inline Vec3 operator*(float s, Vec3 a) { return {float(sf(s) * a.x), float(sf(s) * a.y), float(sf(s) * a.z)}; }

// ---- SSE primitive semantics ----------------------------------------------------------------------
// vmaxss a,b / vminss a,b: returns b when either is NaN or both are zero.
inline float fmax_sse(float a, float b) { return simd::max_ss(a, b); }
inline float fmin_sse(float a, float b) { return simd::min_ss(a, b); }
inline double dmax_sse(double a, double b) { return simd::max_sd(a, b); }
inline double dmin_sse(double a, double b) { return simd::min_sd(a, b); }
// vandps with 0x7fffffff.
inline float fabs_bits(float x) {
  uint32_t u = __builtin_bit_cast(uint32_t, x) & 0x7fffffffu;
  return __builtin_bit_cast(float, u);
}

inline sf fmax_sse(sf a, sf b) { return simd::max_ss(a.v, b.v); }
inline sf fmin_sse(sf a, sf b) { return simd::min_ss(a.v, b.v); }
inline sd dmax_sse(sd a, sd b) { return simd::max_sd(a.v, b.v); }
inline sd dmin_sse(sd a, sd b) { return simd::min_sd(a.v, b.v); }
inline sf fabs_bits(sf x) { return fabs_bits(x.v); }

// Sat(x) = vminss(vmaxss(x, 0), 1). Inline idiom (no function in the binary).
inline float Sat(float x) { return fmin_sse(fmax_sse(x, 0.0f), 1.0f); }
inline sf Sat(sf x) { return fmin_sse(fmax_sse(x, sf(0.0f)), sf(1.0f)); }

// WrapPi(a) = a - floor(a*0.15915494 + 0.5)*6.2831855 (vroundss mode 1). Inline idiom (0x1331ccc, ...).
float WrapPi(float a);

// ---- lengths and normalisation --------------------------------------------------------------------
// 0x4c1700 RobustLength: m = max(max(|z|,|y|),|x|); s = 1/m; r = sqrt(((s*y)^2 + (s*x)^2) + (s*z)^2)*m;
// returns 0 < m ? r : 0.
float Len(const Vec3& v);
// Inline (x,z) robust length as in 0x4c15d0: m = max(|x|,|z|); sqrt((s*z)^2 + (s*x)^2)*m; 0 < m ? r : 0.
float Len2(const Vec3& v);
// 0x42a120 Distance: Len(a - b), same order as Len.
float Dist(const Vec3& a, const Vec3& b);
// 0x38a3d0 Normalize: if max abs component > 0: v *= 1/m; v *= 1/sqrt((y^2 + x^2) + z^2); else v unchanged.
Vec3 Norm(const Vec3& v);
// 0x4c1790: Norm(v), or the fallback when max abs component is not > 0.
Vec3 NormOr(const Vec3& v, const Vec3& fallback);
// Inline SetLen idiom: q = (x*x + y*y) + z*z; q < 1e-15 ? (L,0,0) : v*(L/sqrt(q)). Inline sites may use a
// different sum order; check per site.
Vec3 SetLen(const Vec3& v, float L);
// Inline Proj idiom: q = (d.x*d.x + d.y*d.y) + d.z*d.z; s = |q| > 1e-15 ? ((v.x*d.x + v.y*d.y) + v.z*d.z)/q : 0;
// returns d*s. Inline sites may use a different sum order or multiply by 1/q; check per site.
Vec3 Proj(const Vec3& v, const Vec3& d);
// 0x3128bc0: index of the smallest |component| (0 x, 1 y, 2 z) with the original's tie/NaN behaviour.
int SmallestAxis(const Vec3& v);

// ---- inline length / normalize idioms -------------------------------------------------------------
// Robust forms inlined by MSVC: scale by 1/m, m the largest |component|, then sqrt. Named after the
// vmaxss chain that computes m: _MaxYZX is m = vmaxss(vmaxss(|y|,|z|),|x|), _MaxZ0X is
// vmaxss(vmaxss(|z|,0),|x|) (the inlined Vec3 form with y = 0). The existing functions are the other
// orders: Len = Len_MaxZYX, Len2 = LenXZ_MaxXZ, Norm = Norm_MaxZYX.
// A different max order changes results when a component is NaN. The sum order also does when two
// products are NaN (an input NaN in one, 0*inf in the other), and for the 3D forms the k*v operand order
// too; the ones given are the site's. Each helper is checked against the instructions of the site listed
// (tests/math/oracle.cpp, idiom_*). Lengths return 0 < m ? r : 0; normalizes return the input
// unchanged when !(m > 0).
struct XZ {
  sf x, z;
};
// 0x13332f9 (Swing_SteerToTangent): sqrt(((s*y)^2 + (x*s)^2) + (z*s)^2)*m, s = 1/m.
sf Len_MaxYZX(const Vec3& v);
// 0x133142e (Swing_LookAhead): divides instead of scaling: sqrt(((y/m)^2 + (x/m)^2) + (z/m)^2)*m.
sf LenDiv_MaxYZX(const Vec3& v);
// 0x1334edb (Swing physics): k = 1/sqrt(((s*y)^2 + (s*x)^2) + (s*z)^2); (k*(s*x), k*(s*y), k*(s*z)).
Vec3 Norm_MaxYZX(const Vec3& v);
// 0x13637cf (HeroStateIdleLocal vf19): Norm with the v*k operand order: ((x*s)*k, (y*s)*k, (z*s)*k).
Vec3 NormVK_MaxZYX(const Vec3& v);
// 0x13a6adb (point launch): sqrt((s*z)^2 + (s*x)^2)*m.
sf LenXZ_MaxZX(sf x, sf z);
// 0x13a6591 (point launch): sqrt((s*z)^2 + (s*x)^2)*m with m = vmaxss(vmaxss(|z|,0),|x|).
sf LenXZ_MaxZ0X(sf x, sf z);
// 0x13a920c (point launch), same as Len2: sqrt((s*z)^2 + (s*x)^2)*m with m = vmaxss(|x|,|z|).
sf LenXZ_MaxXZ(sf x, sf z);
// 0x1114892 (TransitionJumpDownFromLedge): sqrt((s*x)^2 + (s*z)^2)*m with m = vmaxss(|x|,|z|).
sf LenXZ_MaxXZ_SumXZ(sf x, sf z);
// 0x311d552 (BasisFromDirection): k = 1/sqrt((s*z)^2 + (s*x)^2); (k*(s*x), k*(s*z)).
XZ NormXZ_MaxZX(sf x, sf z);
// 0x1331681 (Swing_LookAhead): the (x,0,z) normalize, same formula with m = vmaxss(vmaxss(|z|,0),|x|).
XZ NormXZ_MaxZ0X(sf x, sf z);

// ---- scalar helpers -------------------------------------------------------------------------------
// 0x424bc0 LinearStep(x, a, b): |b-a| > 1e-4 ? Sat((x-a)/(b-a)) : (x < a ? 0 : (a < x ? 1 : 0.5)).
float Ramp(float x, float a, float b);
// 0x3113c10: d = b-a; a + sign(d)*min(|d|, rate*dt), sign/abs by blend on 0 <= d.
float MoveTowards(float a, float b, float rate, float dt);
// 0x3112660: d = b-a; a + sign(d)*min(|d|, maxDelta), sign/abs by blend on 0 <= d.
float StepToward(float a, float b, float maxDelta);
// 0x3113e30: moves cur toward tgt at acc (away from 0) or dec (toward 0) per second.
float Approach(float cur, float tgt, float acc, float dec, float dt);
// 0x3112d20: moves *v toward tgt at up (rising) or down (falling) per second, stopping at tgt; *v is kept when
// |*v - tgt| < 1e-4. Returns the distance covered over dt (tgt*dt when kept).
float ApproachLinear(float* v, float up, float down, float tgt, float dt);
// 0x3113f10: d = b-a; l = Len(d); k = (l != 0) ? min(rate*dt, l)/l : 0; returns d*k + a.
Vec3 MoveTowardsV(const Vec3& a, const Vec3& b, float rate, float dt);
// 0x3114020: d = b-a; l = Len(d); k = (l != 0) ? min(l, maxDelta)/l : 0; returns d*k + a.
Vec3 StepTowardV(const Vec3& a, const Vec3& b, float maxDelta);
// 0x3113120: f = crt_expf(c*dt); returns (1-f)*tgt + f*cur.
float ExpDecay(float cur, float tgt, float c, float dt);
// 0x3113170: angle form, WrapPi(WrapPi(tgt - cur) * (1 - crt_expf(c*dt)) + cur).
float AngleExpDecay(float cur, float tgt, float c, float dt);
// 0x3113210 critically-damped style spring (see docs/re/math.md). Updates *vel.
float SpringStep(float cur, float tgt, float* vel, float c1, float c2, float maxRate, float dt);
// 0x31137f0: d = tgt-cur; l = Len(d); s = SpringStep(0, l, vel, ...); k = (l != 0) ? s/l : 0; returns k*d + cur.
Vec3 SpringStepV(const Vec3& cur, const Vec3& tgt, float* vel, float c1, float c2, float maxRate, float dt);

// 0x3504580 (x, y, cap, n, start): least-squares slope of y over x through a ring buffer; 0 when degenerate.
sf FitSlope(const sf* x, const sf* y, uint32_t cap, uint32_t n, uint32_t start);

// Easing, t in [0,1]; shape s selects sine (s<1), quadratic (1..2), cubic (2..3), quartic (3..4), quintic (4..5)
// with linear blends between neighbours (port/math/ease.cpp).
float EaseOut(float t, float s);           // 0x3114cf0
float EaseInOut(float t, float s);         // 0x3114710
// 0x3114970: ease-in with shape a and ease-out with shape b, mixed by EaseInOut(t, (a+b)/2) and the a/b ratio.
float Ease(float t, float a, float b);
// 0x31126d0: moves x0 toward x1 over dt with a trapezoidal speed profile (accelerate at acc up to vmax,
// decelerate at dec to reach x1 with speed vEnd). Updates *vel; *outT (may be null) gets the profile duration.
float ProfileStep(float x0, float x1, float* vel, float acc, float dec, float vmax, float dt, float vEnd,
                  float* outT);
// 0x3112b60: angle form, WrapPi(ProfileStep(0, WrapPi(x1 - x0), ...) + x0).
float AngleProfileStep(float x0, float x1, float* vel, float acc, float dec, float vmax, float dt, float vEnd,
                       float* outT);
// 0x3113380: angle form, WrapPi(SpringStep(0, WrapPi(x1 - x0), ...) + x0).
float AngleSpringStep(float x0, float x1, float* vel, float c1, float c2, float maxRate, float dt);

// ---- rotations ------------------------------------------------------------------------------------
// 0x311e450 QuatToMatrix.
Mat3 QuatToMat(const Quat& q);
// 0x31235c0: (s,c) = SinCos(ang*0.5); l = Len(axis); k = 0 < l ? s/l : 0; quat (axis*k, c).
Quat AxisAngle(const Vec3& axis, float ang);
// 0x31297d0: v*QuatToMat(q) as row vector: out.x = (v.x*R0 + v.y*R3) + v.z*R6, ...
Vec3 Rotate(const Vec3& v, const Quat& q);
// 0x3129720: inverse rotation, R = QuatToMat(q): out.x = (v.x*R0 + v.y*R1) + v.z*R2, row i for out[i].
Vec3 RotateInverse(const Vec3& v, const Quat& q);
// 0x3113520 RotateToward: rotates unit `from` toward unit `to` with SpringStep on the angle. Updates *angVel.
Vec3 RotToward(const Vec3& from, const Vec3& to, float* angVel, float c1, float c2, float maxRate, float dt);
// 0x3129a20: slerp with length interpolation.
Vec3 Slerp(const Vec3& a, const Vec3& b, float t);
// 0x3129880: slerp of directions.
Vec3 SlerpDir(const Vec3& a, const Vec3& b, float t);
// 0x3128980: L*(sin(yaw)cos(pitch), sin(pitch), cos(yaw)cos(pitch)) via SinCos.
Vec3 FromYawPitch(float yaw, float pitch, float L);
// 0x3128d00: same as FromYawPitch with the length first.
Vec3 FromLenYawPitch(float L, float yaw, float pitch);
// 0x311d2f0 BasisFromDirection(dir, up): rows r0 side, r1 up, r2 = Norm(dir).
Mat3 BasisFromDir(const Vec3& dir, const Vec3& up);
// 0x311dad0 (out, pos, dir, up): BasisFromDir(dir, up) as Mat4 rows (w = 0), translation row (pos, 1).
Mat4 BasisFromDirPos(const Vec3& pos, const Vec3& dir, const Vec3& up);
// 0x311e700 (dir, up): same construction with side from dir x up; rows side, Norm(dir), side x Norm(dir).
Mat3 BasisFromDirY(const Vec3& dir, const Vec3& up);
// 0x3128ae0 (yaw, pitch, L): FromYawPitch with SinCos(-pitch).
Vec3 FromYawNegPitch(float yaw, float pitch, float L);
// 0x3129160 (v, axis, ang): Rodrigues rotation of v about Norm(axis).
Vec3 RotateAxisAngle(const Vec3& v, const Vec3& axis, float ang);
// 0x311c020 (axis, ang): rotation matrix about Norm(axis).
Mat3 AxisAngleToMat(const Vec3& axis, float ang);
// 0x3127740 (from, to): identity unless the angle Acos(clamp((f.x*t.x + f.y*t.y) + f.z*t.z)) is at least 1e-4,
// else AxisAngleToMat(from x to, angle).
Mat3 RotationFromTo(const Vec3& from, const Vec3& to);
// 0x3113b60 (a, b, c, dt): f = 1 - crt_expf(c*dt); (b - a)*f + a per component.
Vec3 ExpLerpV(const Vec3& a, const Vec3& b, float c, float dt);

// ---- quaternions and matrices ---------------------------------------------------------------------
// 0x311e5a0: QuatToMat rows as Mat4 (w = 0), translation (0,0,0,1). 0x3114f10 is identical to 0x311e450.
Mat4 QuatToMat4(const Quat& q);
// 0x3123850 (r0, r1, r2): rotation rows to quaternion (branch on r2.z, then diagonal), k = 0.5/sqrt(max(t,0)).
Quat MatToQuat(const Vec3& r0, const Vec3& r1, const Vec3& r2);
// 0x31233f0 (a, b, t): shortest-arc slerp; lerp without renormalising when the cosine exceeds 0.9999.
Quat QuatSlerp(const Quat& a, const Quat& b, float t);
// 0x311b490 (A, B, t): QuatToMat(QuatSlerp(MatToQuat(A), MatToQuat(B), Sat(t))).
Mat3 MatSlerp(const Mat3& a, const Mat3& b, float t);
// 0x28c35d0: scale by 1/max|c| (true divisions), divide by sqrt(max((w²+z²)+(y²+x²), 0)); (0,0,0,1) if max|c| <= 0.
Quat QuatNormalize(const Quat& q);
// 0x4dfa40: scale by 1/max|c| (one division, then products), times 1/sqrt((w²+z²)+(y²+x²)); v unchanged if max|c| <= 0.
Vec4 Normalize4(const Vec4& v);
// 0x3124020 (a, b): shortest-arc quaternion from a to b (unit inputs), QuatNormalize'd.
Quat QuatFromTo(const Vec3& a, const Vec3& b);
// 0x3122820 (q, &axis, &angle): axis = q.xyz/(±|q.xyz|) (or (0,1,0)), angle = 2*Asin(|q.xyz|).
void QuatToAxisAngle(const Quat& q, Vec3* axis, float* angle);
// 0x31151c0 Mat4::operator*(b) (member, this = a): row i = (a.w*b3 + a.y*b1) + (a.z*b2 + a.x*b0), packed.
Mat4 Mul(const Mat4& a, const Mat4& b);
// 0x3118560: general 4x4 inverse (cofactors, Mesa order); all zeros if det == 0 or NaN. Reads the input
// while writing the output: callers passing out == in get different results (not modelled here).
Mat4 Inverse(const Mat4& m);
// 0x3b4cd0: 3x3 inverse by cofactors; all zeros if det == 0 or NaN.
Mat3 Inverse(const Mat3& m);
// 0x3117860: Inverse(3x3 part) and translation -t*inv.
Mat4 InverseAffine(const Mat4& m);
// 0x3118e10: transpose of the 3x3 part and translation -t*R^T.
Mat4 InverseRigid(const Mat4& m);

// ---- angles ---------------------------------------------------------------------------------------
// 0x4c15d0: -Atan2(v.y, Len2(v)) (radians, positive when v points down).
float NegElev(const Vec3& v);
// 0x31272c0: Acos(vminss(vmaxss((a.y*b.y + a.x*b.x) + a.z*b.z, -1), 1)).
float AngleBetween(const Vec3& a, const Vec3& b);
// 0x3127300: p = Len(a)*Len(b); p > 1e-15 ? Acos(clamp(((a.y*b.y + b.x*a.x) + a.z*b.z)/p)) : 0.
float AngleBetweenUnnorm(const Vec3& a, const Vec3& b);
// 0x3127540: angle between the (x,z) projections: p = LenXZ_MaxXZ(a)*LenXZ_MaxXZ(b);
// p > 1e-15 ? Acos(clamp((b.x*a.x + b.z*a.z)/p)) : 0.
float AngleBetweenXZ(const Vec3& a, const Vec3& b);
// 0x3127b50: Acos(clamp((a.y*b.y + b.x*a.x) + b.z*a.z)) signed about +Y (b.x*a.z - a.x*b.z >= 0: positive).
float SignedAngle(const Vec3& a, const Vec3& b);

// ---- engine trig (double-precision polynomials, results rounded to float) -------------------------
float Atan2(float y, float x);             // 0x3126910
// 0x3505fa0: the transition data's packed yaw (base +0x22) of dir, truncate((Atan2(x, z) + pi) * 40.584507 + 0.5).
uint8_t YawToByte(const Vec3& dir);
// 0x35064d0: its direction, (0, 0, 1) turned about +Y by b * 2pi/255 - pi (0x3129560), normalized after scaling by
// 1 / max(|z|, |y|, |x|) when that is above 0.
Vec3 ByteToYawDir(uint8_t b);
// The UnitVector type serializer (UnitVectorSerializer, vtable 0x83803f8, looked up by 0x36fd9f0 into .data
// 0xc258ae0): a unit vector in 16 bits, the word as stored (byte-swapped by 0x3079930). Pack vf3 0x314e8c0 (0 when
// |x| + |y| + |z| is under 1e-4 or NaN), unpack vf4 0x314e6f0 over the constructor 0x314e5f0's 0x2000 scales. The
// transition data's packed direction (+0x43 of HeroStateRun's, written by 0x13020c0, read by 0x1301e00) is this word.
uint16_t UnitVectorPack(const Vec3& v);
Vec3 UnitVectorUnpack(uint16_t stored);
float Acos(float x);                       // 0x3126590
float Asin(float x);                       // 0x3126740
void SinCos(float* s, float* c, float x);  // 0x3126ed0 (sine to the first pointer)
float Sin(float x);                        // 0x3127090
float Cos(float x);                        // 0x3126af0
// 0x5067a80 MSVC static-CRT sincosf (returns sin, cos in xmm0 lanes 0, 1). |x| < 2^-13 or NaN: sin = x,
// cos = 1 - (|x|*|x|)*0.5. Otherwise the vector sinf 0x5069580 (taken when __isa_available >= 2, true on
// any SSE4.2 CPU) on lanes (x, |x| + pi/2). Aborts when |x| + pi/2 > 10000 (large-argument path, not
// ported). The original also feeds the caller's xmm0 lane 1 into lane 2; a value there above 10000
// switches the call to the large-argument path, which gives the same sin/cos (oracle SinCosF_lane1_1e6).
void SinCosF(float* s, float* c, float x);
// 0x5069580 vector-sine lane; unlike SinCosF, no tiny-input shortcut or absolute-value cosine shift.
float Vsinf(float x);

// ---- CRT math: Wine builtin ucrtbase.dll (GE-Proton 11-3), src-wine/dlls/msvcrt/math.c ------------
float crt_expf(float x);
double crt_exp(double x);
double crt_pow(double x, double y);
float crt_powf(float x, float y);
float crt_cosf(float x);
float crt_sinf(float x);
float crt_tanf(float x);
float crt_tanhf(float x);
float crt_sinhf(float x);
float crt_coshf(float x);
float crt_logf(float x);
float crt_atanf(float x);
float crt_atan2f(float y, float x);
float crt_acosf(float x);
float crt_asinf(float x);
float crt_sqrtf(float x);

}  // namespace msm2
