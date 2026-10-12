// WebBlanket's setup (msm2/web_blanket.h). Float operations are the disassembly's, in its operand order.
#include "msm2/web_blanket.h"

#include "msm2/launch_wall.h"

namespace msm2::blanket {
namespace {

constexpr float kEye = 10.0f;                         // .rdata 0x52f9bec
const float kParallel = FloatFromBits(0x2edbe6ff);    // .rdata 0x533901c, 1e-10
const float kSteep = FloatFromBits(0x3f666666);       // .rdata 0x53059a8, 0.9

// vucomiss + jne against 0: equal, or unordered.
bool Zero(float a) { return !(a < 0.0f || a > 0.0f); }

}  // namespace

// 0x16cda80
Mat4 SurfaceFrame(const Mat4& frame, const Mat4* surface) {
  if (!surface) return Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  return Mul(frame, Inverse(*surface));
}

// 0x16cdc90
void Setup(Blanket& b, const SetupIn& in) {
  // cdd3e..cdd88: no direction is up.
  if (Zero(b.direction.x) && Zero(b.direction.y) && Zero(b.direction.z)) b.direction = {0.0f, 1.0f, 0.0f};
  Vec3 centre = in.point;
  if (in.object) {
    if (in.centre) {
      const Mat4 m = Mul(*in.centre, in.objectMatrix);
      centre = {m.r[3].x, m.r[3].y, m.r[3].z};
    }
    // cdeb1..cdfab: the Prius' hints the victim's model has, sixteen at most.
    for (const PriusHint& h : in.hints) {
      if (b.hintCount >= kMaxHints) break;
      if (!h.joint && !h.locator) continue;
      Hint& e = b.hints[b.hintCount++];
      (h.joint ? e.joint : e.locator) = 1;
      e.name = h.name;
      e.nudge = h.nudge;
    }
  }
  const sf nx = b.direction.x, ny = b.direction.y, nz = b.direction.z;
  // cdfc3..ce079: the shot, the direction's negative when the spawn point is the centre.
  sf y = sf(centre.y) - b.spawn.y, z = sf(centre.z) - b.spawn.z, x = sf(centre.x) - b.spawn.x;
  sf sx = -nx, sy = -ny, sz = -nz;
  sf big = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (big > sf(0.0f)) {
    const sf inv = sf(1.0f) / big;
    y = inv * y, z = inv * z, x = inv * x;
    const sf k = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
    sx = k * x, sy = k * y, sz = k * z;
  }
  b.shot = {float(sx), float(sy), float(sz)};
  Vec3 reference = b.shot;
  // ce08c..ce0ec: normalised once more for the test against the direction.
  big = fmax_sse(fmax_sse(fabs_bits(sz), fabs_bits(sy)), fabs_bits(sx));
  if (big > sf(0.0f)) {
    const sf inv = sf(1.0f) / big;
    const sf yy = sy * inv, zz = sz * inv, xx = sx * inv;
    const sf k = sf(1.0f) / sqrt_ss((yy * yy + xx * xx) + zz * zz);
    sx = k * xx, sy = k * yy, sz = k * zz;
  }
  const Vec3 n = Norm(b.direction);
  const sf c0 = sy * n.z - sz * n.y, c1 = sz * n.x - sx * n.z, c2 = sx * n.y - sy * n.x;
  if (!((c1 * c1 + c0 * c0) + c2 * c2 > sf(kParallel))) reference = fabs_bits(float(ny)) >= kSteep ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{0.0f, 1.0f, 0.0f};
  const Vec3 eye{float(sf(kEye) * nx + centre.x), float(sf(kEye) * ny + centre.y), float(sf(kEye) * nz + centre.z)};
  const Mat4 frame = launch::BasisFromUpRef(centre, b.direction, reference);
  const Mat4 from = launch::BasisFromUpRef(b.spawn, b.direction, reference);
  b.frame = frame;
  b.centre = centre;
  b.surfaceFrame = SurfaceFrame(frame, in.surface);
  // ce2a0..ce327: the direction in the frame's space.
  const Mat4 inv = Inverse(frame);
  b.localDirection = {float((ny * inv.r[1].x + nx * inv.r[0].x) + nz * inv.r[2].x), float((nx * inv.r[0].y + ny * inv.r[1].y) + nz * inv.r[2].y),
                      float((nx * inv.r[0].z + ny * inv.r[1].z) + nz * inv.r[2].z)};
  for (int i = 0; i < kGrid; ++i) {
    const sf a = (sf(2.5f) - float(i)) * FloatFromBits(0x3ecccccd);
    for (int j = 0; j < kGrid; ++j) {
      Joint& t = b.joints[i * kGrid + j];
      Query& q = b.queries[i * kGrid + j];
      const sf c = (sf(float(j)) - 2.5f) * FloatFromBits(0x3ecccccd);
      const float pa = crt_powf(fabs_bits(float(a)), b.jointSkew), pc = crt_powf(fabs_bits(float(c)), b.jointSkew);
      const sf ua = fmin_sse(fmax_sse(sf(0.0f) <= a ? sf(pa) : -sf(pa), sf(-1.0f)), sf(1.0f));
      const sf uc = fmin_sse(fmax_sse(sf(0.0f) <= c ? sf(pc) : -sf(pc), sf(-1.0f)), sf(1.0f));
      const sf rim = fmax_sse(fabs_bits(uc), fabs_bits(ua));
      const sf along0 = (uc * b.idealLength) * 0.5f, along2 = (ua * b.idealLength) * 0.5f;
      const sf ix = (along2 * frame.r[2].x + along0 * frame.r[0].x) + frame.r[3].x;
      const sf iy = (along2 * frame.r[2].y + along0 * frame.r[0].y) + frame.r[3].y;
      const sf iz = (along2 * frame.r[2].z + along0 * frame.r[0].z) + frame.r[3].z;
      t.localIdeal = t.local = {float(along0), 0.0f, float(along2)};
      t.ideal = {float(ix), float(iy), float(iz)};
      sf ry = iy - eye.y, rz = iz - eye.z, rx = ix - eye.x;
      const sf far = fmax_sse(fmax_sse(fabs_bits(rz), fabs_bits(ry)), fabs_bits(rx));
      if (far > sf(0.0f)) {
        const sf s = sf(1.0f) / far;
        rx = s * rx, ry = s * ry, rz = s * rz;
        const sf k = sf(1.0f) / sqrt_ss((ry * ry + rx * rx) + rz * rz);
        rx = k * rx, ry = k * ry, rz = k * rz;
      }
      t.ray = {float(rx), float(ry), float(rz)};
      t.from = from;
      t.state = 0;
      t.fd0 = t.fd1 = 0;
      t.nudge = float((sf(b.outerNudge) - b.centerNudge) * rim + b.centerNudge);
      t.maxInitial = b.maxInitial;
      t.maxStretch = b.maxStretch;
      t.f38 = 0;
      t.rim = float(fmax_sse(fabs_bits(c), fabs_bits(a)));
      q.flags = uint8_t((q.flags & 0xfe) | 2);
      q.f4c = 0;
      q.length = b.maxLineCheck;
      q.f50 = 0;
    }
  }
  b.flags |= kSetUp;
}

}  // namespace msm2::blanket
