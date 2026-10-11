// BotStateWallStuck (msm2/wall_stuck.h), from the disassembly.
#include "msm2/wall_stuck.h"

#include <cstring>

namespace msm2::botstate {

namespace {
constexpr float kOne = FloatFromBits(0x3f800000);
constexpr uint32_t kDirectionNorth = 0x3444af63, kDirectionUp = 0xfc9d388b;
constexpr uint32_t kPartialEventHash = 0x33b7c4b7, kContactEventHash = 0x8197b7f2, kPushOffEventHash = 0x72636819;
constexpr char kPushOffSource[] = "void __cdecl BotStateWallStuck::UpdatePushOffTest(class Vec3,class Vec3)";  // the cast's source-location string at 0x5367920
constexpr float kBlend = FloatFromBits(0x3e800000);  // 0.25

template <class T>
T Load(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

// The robust normalisation of 0x8971c0: m = max(max(|z|, |y|), |x|); 0 < m: s = 1/m, v = s * c, then v / sqrt((y^2 + x^2) + z^2); else unchanged. Operand orders as the code: first y then x.
Vec3 Normalise(sf x, sf y, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (m > sf(0.0f)) {
    const sf s = sf(kOne) / m;
    const sf ny = s * y, nz = s * z, nx = s * x;
    const sf inv = sf(kOne) / SqrtSS((ny * ny + nx * nx) + nz * nz);
    return {float(inv * nx), float(inv * ny), float(inv * nz)};
  }
  return {float(x), float(y), float(z)};
}
}  // namespace

void UpdateJointMatrix(WallStuck& s, WallTargetEnv& env) {
  static const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  const uint64_t handle = s.at<uint64_t>(WallStuck::kTarget);
  const uint8_t* actor = handle != 0 ? env.ResolveEntity(&s.at<uint64_t>(WallStuck::kTarget)) : env.ResolveActor32(&s.at<uint32_t>(WallStuck::kTarget32));
  if (!actor) return;
  const uint8_t* object = Load<const uint8_t*>(actor, 0);
  const uint8_t* rigid = object && object[0x5f] == 0 ? object : nullptr;
  const int32_t joint = s.at<int16_t>(WallStuck::kJoint);
  if (joint >= 0 && rigid) {
    const uint8_t* skeleton = Load<const uint8_t*>(rigid, 0x80);
    const uint8_t* table = Load<const uint8_t*>(skeleton, 0x138);
    const int32_t count = table ? Load<uint16_t>(table, 2) : 0;
    if (joint < count) {
      const Mat4 jointMatrix = Load<Mat4>(Load<const uint8_t*>(rigid, 0xd8), size_t(joint) << 6);
      s.at<Mat4>(WallStuck::kMatrix) = Mul(jointMatrix, Load<Mat4>(rigid, 0));
      return;
    }
  }
  std::memcpy(s.b + WallStuck::kMatrix, object ? object : reinterpret_cast<const uint8_t*>(kIdentity), 64);
}

void TransformPlane(WallStuck& s) {
  const Mat4 m = s.at<Mat4>(WallStuck::kMatrix);
  const sf m00 = m.r[0].x, m01 = m.r[0].y, m02 = m.r[0].z, m10 = m.r[1].x, m11 = m.r[1].y, m12 = m.r[1].z, m20 = m.r[2].x, m21 = m.r[2].y, m22 = m.r[2].z;
  const sf t0 = m.r[3].x, t1 = m.r[3].y, t2 = m.r[3].z;
  const Vec3 p = s.at<Vec3>(WallStuck::kWallPoint), n = s.at<Vec3>(WallStuck::kNormal), u = s.at<Vec3>(WallStuck::kUp);
  // the point: x = (b4 m10 + b0 m00) + (b8 m20 + t0), and alike
  const sf px = (sf(p.y) * m10 + sf(p.x) * m00) + (sf(p.z) * m20 + t0);
  const sf py = (sf(p.y) * m11 + sf(p.x) * m01) + (sf(p.z) * m21 + t1);
  const sf pz = (sf(p.x) * m02 + sf(p.y) * m12) + (sf(p.z) * m22 + t2);
  s.at<Vec3>(WallStuck::kWorldPoint) = {float(px), float(py), float(pz)};
  const sf nx = (sf(n.y) * m10 + sf(n.x) * m00) + sf(n.z) * m20;
  const sf ny = (sf(n.y) * m11 + sf(n.x) * m01) + sf(n.z) * m21;
  const sf nz = (sf(n.x) * m02 + sf(n.y) * m12) + sf(n.z) * m22;
  s.at<Vec3>(WallStuck::kWorldNormal) = Normalise(nx, ny, nz);
  const sf ux = (sf(u.y) * m10 + sf(u.x) * m00) + sf(u.z) * m20;
  const sf uy = (sf(u.x) * m01 + sf(u.y) * m11) + sf(u.z) * m21;
  const sf uz = (sf(u.x) * m02 + sf(u.y) * m12) + sf(u.z) * m22;
  s.at<Vec3>(WallStuck::kWorldUp) = Normalise(ux, uy, uz);
}

void Directions(const WallStuck& s, Vec3& out1, Vec3& out2) {
  const Vec3 n = s.at<Vec3>(WallStuck::kWorldNormal), u = s.at<Vec3>(WallStuck::kWorldUp);
  out1 = n;
  out2 = u;
  const uint32_t tag = s.at<uint32_t>(WallStuck::kDirectionTag);
  if (tag == kDirectionNorth) {
    out1 = {float(-sf(n.x)), float(-sf(n.y)), float(-sf(n.z))};
  } else if (s.at<uint32_t>(WallStuck::kKind) == 8) {
    out1 = u;
    out2 = n;
  } else if (tag == kDirectionUp) {
    out1 = u;
    out2 = {float(-sf(n.x)), float(-sf(n.y)), float(-sf(n.z))};
  }
}


namespace {
using S = WallStuck;
const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

// The body's object matrix (the actor's first pointer; the static identity 0xa019980 without one).
const uint8_t* ObjectMatrix(const WallStuck& s) {
  const uint8_t* object = Load<const uint8_t*>(s.at<const uint8_t*>(S::kActor), 0);
  return object ? object : reinterpret_cast<const uint8_t*>(kIdentity);
}
// 0x898750 / 0x898430 head: the pivot scale: 0 for the up direction and kind 8, 1.0 for kind 5, else 1.25 (the constant 0x5326b10).
sf PivotScale(const WallStuck& s) {
  const uint32_t kind = s.at<uint32_t>(S::kKind);
  if (s.at<uint32_t>(S::kDirectionTag) == kDirectionUp || kind == 8) return sf(0.0f);
  return kind == 5 ? sf(kOne) : sf(FloatFromBits(0x3fa00000));
}
Vec3 Pivot(const WallStuck& s) {
  const uint8_t* m = ObjectMatrix(s);
  const sf scale = PivotScale(s);
  return {float(scale * sf(Load<float>(m, 0x10)) + sf(Load<float>(m, 0x30))), float(scale * sf(Load<float>(m, 0x14)) + sf(Load<float>(m, 0x34))),
          float(scale * sf(Load<float>(m, 0x18)) + sf(Load<float>(m, 0x38)))};
}
// The wall point plus offset * normal, in world space.
Vec3 Target(const WallStuck& s) {
  const sf offset = s.at<float>(S::kOffset);
  const Vec3 n = s.at<Vec3>(S::kWorldNormal), p = s.at<Vec3>(S::kWorldPoint);
  return {float(offset * sf(n.x) + sf(p.x)), float(offset * sf(n.y) + sf(p.y)), float(offset * sf(n.z) + sf(p.z))};
}
Vec3 Delta(const Vec3& to, const Vec3& from) { return {float(sf(to.x) - sf(from.x)), float(sf(to.y) - sf(from.y)), float(sf(to.z) - sf(from.z))}; }

// The wall plane test of the update: |(hit - point) . axis| < 0.25 (vcomiss + cmovb: also true for NaN).
bool OnPlane(const Vec3& hit, const WallStuck& s, size_t axisOffset) {
  const Vec3 point = s.at<Vec3>(S::kWorldPoint), axis = s.at<Vec3>(axisOffset);
  const sf d = ((sf(hit.x) - sf(point.x)) * sf(axis.x) + (sf(hit.y) - sf(point.y)) * sf(axis.y)) + (sf(hit.z) - sf(point.z)) * sf(axis.z);
  return !(fabs_bits(d) >= sf(kBlend));
}
const uint8_t* ComponentOf(WallEnv& env, const uint8_t* actor, uint64_t classRva) {
  return Load<uint16_t>(actor, 0x88) > 0 ? env.ComponentByTable(actor + 0x80, classRva) : env.ComponentByList(actor + 0x58, classRva);
}
// The actor the state's target handles name: the u64 handle when set, else the 32-bit one (as 0x8970c0 and the others begin).
const uint8_t* TargetActor(const WallStuck& s, WallEnv& env) {
  return s.at<uint64_t>(S::kTarget) != 0 ? env.ResolveEntity(&s.at<uint64_t>(S::kTarget)) : env.ResolveActor32(&s.at<uint32_t>(S::kTarget32));
}
}  // namespace

bool Inactive(const WallStuck& s, WallEnv& env) {
  if (s.at<uint8_t>(S::kEnded) != 0) return true;
  const uint8_t* actor;
  if (s.at<uint64_t>(S::kTarget) != 0) actor = env.ResolveEntity(&s.at<uint64_t>(S::kTarget));
  else if (s.at<uint32_t>(S::kTarget32) == 0) return false;
  else actor = env.ResolveActor32(&s.at<uint32_t>(S::kTarget32));
  return !actor || !(actor[0x10] & 1);
}

void PeelOff(WallStuck& s, WallEnv& env) {
  if (const uint32_t clip = s.at<uint32_t>(S::kLoopClip)) env.ReleaseClip(clip, 0, -kOne);
  env.AnimGraphBlend(env.AnimGraph(), kOne, 0);
  if (void* mover = env.Mover()) {
    alignas(8) uint8_t buffer[16];
    const uint32_t handle = *env.HandleOf(mover, buffer);
    env.PostBus(BusPost{kPartialEventHash, handle, handle});
  }
  env.SetTracked(&s.b[S::kPhase], 1);
}

void Placement(WallStuck& s, WallEnv& env, float dt) {
  void* graph = env.AnimGraph();
  Vec3 direction, up;
  Directions(s, direction, up);
  const Vec3 pivot = Pivot(s), target = Target(s);
  WarpArgs args = {target, direction, pivot, {FloatFromBits(0x7149f2ca), FloatFromBits(0x7149f2ca), FloatFromBits(0x7149f2ca)}, {s.at<float>(S::kWarpRate), s.at<float>(S::kWarpRate)},
                   {FloatFromBits(0x47c35000), FloatFromBits(0x47c35000)}, s.at<float>(S::kWarpTime), s.at<float>(S::kWarpHold), 0x01010000};
  Vec3 outPosition, outDirection;
  env.WarpQuery(graph, &outPosition, &outDirection, 0, args);
  const bool placed = sf(env.WarpTime(graph, 0)) >= sf(s.at<float>(S::kWarpHold));
  const bool done = env.WarpDone(graph, FloatFromBits(0x3d4ccccd), 0);
  if (placed) {
    outPosition = Delta(target, pivot);
    outDirection = direction;
  }
  env.MoveBody(&outPosition, &outDirection, &up, dt);
  if (s.at<int32_t>(S::kSecondJoint) == -1 && s.at<uint8_t>(S::kFirstContact) == 0 && placed) {
    uint8_t* event = nullptr;
    if (void* mover = env.Mover()) {
      alignas(8) uint8_t buffer[16];
      const uint32_t handle = *env.HandleOf(mover, buffer);
      event = env.PostBus(BusPost{kContactEventHash, handle, handle});
    }
    env.FillContactEvent(env.EventBuilder(), event, &s.at<Vec3>(S::kWorldNormal), &s.at<Vec3>(S::kWorldPoint), &s.at<Vec3>(S::kWorldUp), s.at<uint32_t>(0xe0));
    const uint32_t marker = 0x3ad007ed;
    std::memcpy(event + 0x13c, &marker, 4);
    event[0x144] = 1;
    uint64_t f;
    std::memcpy(&f, event + 8, 8), f |= 0x1400, std::memcpy(event + 8, &f, 8);
    std::memcpy(&f, event + 0x18, 8), f |= 0x1400, std::memcpy(event + 0x18, &f, 8);
    s.at<uint8_t>(S::kFirstContact) = 1;
  }
  const Vec3 gap = Delta(pivot, target);
  const sf m = fmax_sse(fmax_sse(fabs_bits(sf(gap.z)), fabs_bits(sf(gap.y))), fabs_bits(sf(gap.x)));
  const sf inv = sf(kOne) / m;
  const sf y = inv * sf(gap.y), z = inv * sf(gap.z), x = inv * sf(gap.x);
  const sf length = SqrtSS((y * y + x * x) + z * z) * m;
  s.at<float>(S::kDistance) = float(sf(0.0f) < m ? length : sf(0.0f));
  if (done || (placed && (s.at<uint8_t>(S::kFlags) & 2))) PeelOff(s, env);
}


void UpdatePushOffTest(WallStuck& s, WallEnv& env, const Vec3& from, const Vec3& to) {
  const uint8_t* result = env.CollResult(&s.b[S::kPushHandle]);
  if (result) {
    const uint16_t count = Load<uint16_t>(result, 0xa);
    if (s.at<uint8_t>(S::kHitCollected) == 0) {
      // the first result: remember up to 8 of the actors it reported
      if (0 < count) {
        uint32_t i = 0;
        do {
          if (i >= 8) break;
          const uint32_t id = *env.CollHitId(result, i);
          s.at<uint32_t>(S::kHitActors + 4u * s.at<uint8_t>(S::kHitCount)) = id;
          s.at<uint8_t>(S::kHitCount) = uint8_t(s.at<uint8_t>(S::kHitCount) + 1);
          ++i;
        } while (int32_t(i) < int32_t(count));
      }
      s.at<uint8_t>(S::kHitCollected) = 1;
    } else {
      // later results: an actor that was not in the first one and has none of the three components ends the state
      uint32_t i = 0;
      if (env.CollHitCount(result) > 0) {
        for (;;) {
          bool known = false;
          for (uint32_t j = 0; j < s.at<uint8_t>(S::kHitCount); ++j) {
            if (*env.CollHitId(result, i) == s.at<uint32_t>(S::kHitActors + 4u * j)) {
              known = true;
              break;
            }
          }
          if (!known) {
            const uint8_t* actor = env.CollHitActor(result, i);
            if (!actor) {
              s.at<uint8_t>(S::kEnded) = 1;
              break;
            }
            if (!ComponentOf(env, actor, 0xae90a30) && !ComponentOf(env, actor, 0xba17420) && !ComponentOf(env, actor, 0xae07bf0)) {
              s.at<uint8_t>(S::kEnded) = 1;
              break;
            }
          }
          ++i;
          if (int32_t(i) >= env.CollHitCount(result)) break;
        }
      }
    }
  }
  alignas(8) uint8_t filter[0x20];
  env.FilterInit(filter, 1);
  const uint8_t* actor = s.at<const uint8_t*>(S::kActor);
  env.FilterAddGroup(filter, env.FilterGroupOf(actor));
  env.FilterIgnoreActor(filter, actor);
  filter[0x14] &= 0xfe;
  env.FilterSetMode(filter, 9);
  if (const uint8_t* target = TargetActor(s, env)) {
    env.FilterIgnoreHandle(filter, ((uint32_t(Load<uint16_t>(target, 8)) & 0x7ff) << 20) | (Load<uint32_t>(target, 0xc) & 0xfffff));
  }
  const float eps = FloatFromBits(0x38d1b717);  // 0.0001
  alignas(8) uint8_t out[16];
  const bool far = sf(fabs_bits(sf(from.x) - sf(to.x))) > sf(eps) || sf(fabs_bits(sf(from.y) - sf(to.y))) > sf(eps) || sf(fabs_bits(sf(from.z) - sf(to.z))) > sf(eps);
  const float radius = FloatFromBits(0x3eb33333);  // 0.35
  const uint8_t* handle = far ? env.CastSweep(out, filter, &from, &to, radius, 2, kPushOffSource) : env.CastRay(out, filter, &from, radius, 2, kPushOffSource);
  s.at<uint32_t>(S::kPushHandle) = Load<uint32_t>(handle, 0);
  env.FilterRelease(filter);
}


void Peeled(WallStuck& s, WallEnv& env, float dt) {
  Vec3 direction, up;
  Directions(s, direction, up);
  const Vec3 pivot = Pivot(s), target = Target(s);
  UpdatePushOffTest(s, env, pivot, target);
  if (TargetActor(s, env)) {
    if (const uint8_t* c = env.Component(&s.at<uint32_t>(S::kComponent100))) {
      const uint16_t v = Load<uint16_t>(c, 0x3d6);
      if (v <= 1 || v == 7) s.at<uint8_t>(S::kEnded) = 1;
    }
    const uint8_t* c = env.Component(&s.at<uint32_t>(S::kComponent104));
    if (c && Load<uint32_t>(c, 0x290) != 0) {
      if (void* mover = env.Mover()) {
        alignas(8) uint8_t buffer[16];
        const uint32_t handle = *env.HandleOf(mover, buffer);
        if (uint8_t* event = env.PostBus(BusPost{kPushOffEventHash, handle, handle})) {
          const uint16_t marker = 0x101;
          std::memcpy(event + 0x138, &marker, 2);
          uint64_t f;
          std::memcpy(&f, event + 8, 8), f |= 0x600, std::memcpy(event + 8, &f, 8);
          std::memcpy(&f, event + 0x18, 8), f |= 0x600, std::memcpy(event + 0x18, &f, 8);
        }
      }
      s.at<uint8_t>(S::kEnded) = 1;
    }
    const uint8_t* d = env.Component(&s.at<uint32_t>(S::kComponent108));
    if (d && Load<uint8_t>(d, 0x4c) != 0) s.at<uint8_t>(S::kEnded) = 1;
  }
  const Vec3 delta = Delta(target, pivot);
  env.MoveBody(&delta, &direction, &up, dt);
}

void Update(WallStuck& s, WallEnv& env, float dt) {
  if (Inactive(s, env)) return;
  UpdateJointMatrix(s, env);
  TransformPlane(s);
  const int phase = int8_t(s.at<uint8_t>(S::kPhase));
  if (phase == 0) Placement(s, env, dt);
  else if (phase == 1) Peeled(s, env, dt);
  if (s.at<uint32_t>(S::kPartialClip) == 0) return;
  if (!env.CollValid(&s.b[S::kProbeA])) return;
  bool nearA = false, nearB = false;
  if (const uint8_t* result = env.CollResult(&s.b[S::kProbeA])) nearA = OnPlane(*env.CollHitPosition(result, 0), s, S::kWorldNormal);
  if (const uint8_t* result = env.CollResult(&s.b[S::kProbeB])) nearB = OnPlane(*env.CollHitPosition(result, 0), s, S::kWorldUp);
  if (!nearA || !nearB) {
    env.AnimGraphRequest(env.AnimGraph(), s.at<uint32_t>(S::kPartialClip), 0, kBlend, 0);
    s.at<uint8_t>(S::kPeelRequested) = 1;
  }
}

}  // namespace msm2::botstate
