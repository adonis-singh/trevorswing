// BotStateWallStuck (msm2/wall_stuck.h), from the disassembly.
#include "msm2/wall_stuck.h"

#include <cstring>

namespace msm2::botstate {

namespace {
constexpr float kOne = FloatFromBits(0x3f800000);
constexpr uint32_t kDirectionNorth = 0x3444af63, kDirectionUp = 0xfc9d388b;
constexpr uint32_t kPartialEventHash = 0x33b7c4b7, kContactEventHash = 0x8197b7f2, kPushOffEventHash = 0x72636819;
constexpr char kPushOffSource[] = "void __cdecl BotStateWallStuck::UpdatePushOffTest(class Vec3,class Vec3)";  // the cast's source-location string at 0x5367920
constexpr char kArmSource[] = "void __cdecl BotStateWallStuck::IssueArmChecks(void)";  // the sweeps' source-location string at 0x53678e8
constexpr float kBlend = FloatFromBits(kBitsQuarter);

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
  return kind == 5 ? sf(kOne) : sf(FloatFromBits(kBitsPivotScale));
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
// The length of a vector as 0x898750 and 0x897740 compute it: m = max(max(|z|, |y|), |x|), sqrt((y/m)^2 + (x/m)^2 + (z/m)^2) * m, 0 when m is not above 0.
float GapLength(const Vec3& gap) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(sf(gap.z)), fabs_bits(sf(gap.y))), fabs_bits(sf(gap.x)));
  const sf inv = sf(kOne) / m;
  const sf y = inv * sf(gap.y), z = inv * sf(gap.z), x = inv * sf(gap.x);
  const sf length = SqrtSS((y * y + x * x) + z * z) * m;
  return float(sf(0.0f) < m ? length : sf(0.0f));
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
  WarpArgs args = {target, direction, pivot, {FloatFromBits(kBitsFarLimit), FloatFromBits(kBitsFarLimit), FloatFromBits(kBitsFarLimit)}, {s.at<float>(S::kWarpRate), s.at<float>(S::kWarpRate)},
                   {FloatFromBits(kBitsRateLimit), FloatFromBits(kBitsRateLimit)}, s.at<float>(S::kWarpTime), s.at<float>(S::kWarpHold), 0x01010000};
  Vec3 outPosition, outDirection;
  env.WarpQuery(graph, &outPosition, &outDirection, 0, args);
  const bool placed = sf(env.WarpTime(graph, 0)) >= sf(s.at<float>(S::kWarpHold));
  const bool done = env.WarpDone(graph, FloatFromBits(kBitsWarpDoneThreshold), 0);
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
  s.at<float>(S::kDistance) = GapLength(Delta(pivot, target));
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
  const float eps = FloatFromBits(kBitsEpsilon);
  alignas(8) uint8_t out[16];
  const bool far = sf(fabs_bits(sf(from.x) - sf(to.x))) > sf(eps) || sf(fabs_bits(sf(from.y) - sf(to.y))) > sf(eps) || sf(fabs_bits(sf(from.z) - sf(to.z))) > sf(eps);
  const float radius = FloatFromBits(kBitsCastRadius);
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


namespace {
// The handle an actor has in the event system: (u16 [a+8] & 0x7ff) << 20 | (u32 [a+0xc] & 0xfffff).
uint32_t HandleOf(const uint8_t* actor) { return ((uint32_t(Load<uint16_t>(actor, 8)) & 0x7ff) << 20) | (Load<uint32_t>(actor, 0xc) & 0xfffff); }
template <class T>
void Store(uint8_t* p, size_t off, T v) {
  std::memcpy(p + off, &v, sizeof v);
}
// 0x2ffddb0: a vec3 field of an event: the three floats at +0x20 and the dirty bits 1, 2, 4 in the two masks at +0 and +0x10.
void SetVec3Field(uint8_t* field, const uint8_t* source) {
  std::memcpy(field + 0x20, source, 12);
  for (size_t off : {size_t(0), size_t(0x10)}) {
    uint64_t f;
    std::memcpy(&f, field + off, 8), f |= 7, std::memcpy(field + off, &f, 8);
  }
}
void OrFlags(uint8_t* event, uint64_t mask) {  // `or [event+8], mask` and `or [event+0x18], mask`
  for (size_t off : {size_t(8), size_t(0x18)}) {
    uint64_t f;
    std::memcpy(&f, event + off, 8), f |= mask, std::memcpy(event + off, &f, 8);
  }
}
// The unit direction and the length of a vector by the 0x8971c0 scheme: m = max(max(|z|, |y|), |x|); 0 < m: v / sqrt(...) from the scaled copy; the length sqrt(...) * m, else 0.
struct Unit {
  sf x, y, z, length;
};
Unit UnitAndLength(sf x, sf y, sf z, sf scale1) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (!(m > sf(0.0f))) return {x, y, z, sf(0.0f)};
  const sf inv = scale1 / m;
  const sf sx = inv * x, sy = inv * y, sz = inv * z;
  const sf root = SqrtSS((sy * sy + sx * sx) + sz * sz);
  const sf unit = scale1 / root;
  return {unit * sx, unit * sy, unit * sz, root * m};
}
}  // namespace

void StartWarp(WallStuck& s, WallEnterEnv& env) {
  void* graph = env.AnimGraph();
  if (s.at<uint32_t>(S::kIntroClip) == 0) {
    uint32_t handle;
    env.HandleGet(static_cast<uint8_t*>(graph) + 0x70, &handle);
    s.at<uint32_t>(S::kHandle60) = handle;
    s.at<float>(S::kWarpTime) = env.WarpTime(graph, 0);
  } else if (!env.ReleaseClip(s.at<uint32_t>(S::kIntroClip), 0, -kOne)) {  // vtable slot 26, as 0x897670 calls it for the loop clip
    return;
  }
  s.at<uint8_t>(S::kFirstContact) = 0;
  const sf hold = fmax_sse(sf(env.ConfigFloat(s.at<const uint8_t*>(S::kActor), 0xfaac5e2, 0)), sf(FloatFromBits(kBitsHoldFloor)));
  s.at<float>(S::kWarpHold) = float(hold);
  const Vec3 pivot = Pivot(s), target = Target(s);
  // the unit direction from the pivot to the target
  const Vec3 d = Delta(target, pivot);
  const Unit dir = UnitAndLength(sf(d.x), sf(d.y), sf(d.z), sf(kOne));
  const float distance = GapLength(Delta(pivot, target));
  // the mover's position at OnEnter (+0x148): its unit vector and length; scaling is v * (1 / m) here, unlike the lines above
  const Vec3 v = s.at<Vec3>(S::kMoverPosition);
  const sf m = fmax_sse(fmax_sse(fabs_bits(sf(v.z)), fabs_bits(sf(v.y))), fabs_bits(sf(v.x)));
  sf ux = sf(v.x), uy = sf(v.y), uz = sf(v.z), length = sf(0.0f);
  if (m > sf(0.0f)) {
    const sf inv = sf(kOne) / m;
    const sf sy = sf(v.y) * inv, sx = sf(v.x) * inv, sz = sf(v.z) * inv;
    const sf root = SqrtSS((sy * sy + sx * sx) + sz * sz);
    const sf unit = sf(kOne) / root;
    ux = unit * sx, uy = unit * sy, uz = unit * sz;
    length = root * m;
  }
  const sf dot = (ux * dir.x + uy * dir.y) + uz * dir.z;
  if (!(dot > sf(FloatFromBits(kBitsDotGate)))) length = dot * length;
  const sf base = (s.at<uint8_t>(S::kFlags) & 0x10) == 0 ? sf(FloatFromBits(kBitsSpeedFar)) : sf(FloatFromBits(kBitsSpeedNear));
  const sf speed = fmax_sse(base, length);
  s.at<float>(S::kWarpRate) = float(speed);
  const sf q = sf(distance) / speed;
  const sf t = q > sf(0.0f) ? sf(hold) / q : sf(kOne);
  env.AnimGraphBlend(graph, float(fmin_sse(fmax_sse(t, sf(0.0f)), sf(kOne))), 0);
  env.SetTracked(&s.b[S::kPhase], 0);
}


void OnEnter(WallStuck& s, WallEnterEnv& env, const uint8_t* request) {
  env.BaseOnEnter(request);
  std::memcpy(s.b + 0x78, request, 0x7c);  // the request: +0x78 .. +0xf4 of the state
  s.at<uint8_t>(0x115) = 0;
  s.at<uint8_t>(S::kEnded) = 0;
  s.at<uint64_t>(S::kPartialClip) = 0;  // also +0x1cc
  s.at<uint8_t>(S::kPeelRequested) = 0;
  s.at<uint16_t>(S::kHitCount) = 0;
  s.at<uint32_t>(S::kWarpTime) = 0;
  s.at<uint32_t>(S::kWarpRate) = 0;
  s.at<float>(S::kOffset) = FloatFromBits(0x3e28f5c3);  // 0.165
  std::memcpy(s.b + S::kMatrix, kIdentity, 64);
  const uint8_t* self = s.at<const uint8_t*>(S::kActor);
  const uint32_t ownHandle = HandleOf(self);
  s.at<uint8_t>(S::kStateBits) = uint8_t((s.at<uint8_t>(S::kStateBits) & 0xf9) | 8);
  s.at<uint32_t>(S::kOwnHandle) = ownHandle;
  UpdateJointMatrix(s, env);
  TransformPlane(s);
  const uint8_t* target = TargetActor(s, env);
  const int32_t joint = s.at<int16_t>(S::kJoint);
  if (joint >= 0) {
    const uint8_t* object = Load<const uint8_t*>(target, 0);
    if (object && object[0x5f] == 0) {
      if (const uint8_t* skeleton = Load<const uint8_t*>(object, 0x80)) {
        if (const uint8_t* record = env.JointRecord(skeleton, joint)) s.at<uint32_t>(S::kJointRecord) = Load<uint32_t>(record, 8);
      }
    }
  }
  uint8_t* graph = static_cast<uint8_t*>(env.AnimGraph());
  // the bot's hit react component (class 0xadf08f0): told its stuck pose, with the wall normal
  const uint8_t* owner = s.at<const uint8_t*>(S::kOwner);
  const uint8_t* react = nullptr;
  if (const uint8_t* holder = Load<const uint8_t*>(owner, 0xe8)) {
    react = env.Component(reinterpret_cast<const uint32_t*>(holder + 0x1c));
    if (react && !env.IsA(env.ComponentVf48(react), 0xadf08f0)) react = nullptr;
  }
  env.HitReactSet(react, env.HitReactQuery(react), 1);
  const Vec3 normal = s.at<Vec3>(S::kWorldNormal);
  env.HitReactDirection(react, &normal, 0);
  const uint32_t kind = s.at<uint32_t>(S::kKind);
  constexpr uint32_t kTag = 0x4548da6, kDirectionDown = 0xc5de725a;
  if (kind == 7 || kind == 8) {
    uint32_t value = kDirectionUp;
    if (kind == 8) {
      if (env.GraphTag(graph + 0x158, kTag) == kDirectionNorth) env.GraphSetTag(graph, 0xd2af81f0, 0x85e3862c);
      value = kDirectionDown;
    }
    env.GraphSetTag(graph, kTag, value);
    s.at<float>(S::kOffset) = FloatFromBits(0x3dcccccd);  // 0.1
  }
  // the clips by kind: 5 low wall, 6 / 7 / others wall, 8 wall without intro, 9 wall without intro and end clip
  uint32_t loop;
  if (kind == 5) {
    s.at<uint32_t>(S::kIntroClip) = 0xfb278de1, loop = 0x84f6e164, s.at<uint32_t>(S::kPartialClip) = 0x5ebf400e;
  } else if (kind == 8) {
    s.at<uint32_t>(S::kIntroClip) = 0, loop = 0xa8b8dd7f, s.at<uint32_t>(S::kPartialClip) = 0x5ebf400e;
  } else if (kind == 9) {
    s.at<uint32_t>(S::kIntroClip) = 0, loop = 0xa8b8dd7f, s.at<uint32_t>(S::kPartialClip) = 0;
  } else {
    s.at<uint32_t>(S::kIntroClip) = 0xcbdf4a0c, loop = 0xa8b8dd7f, s.at<uint32_t>(S::kPartialClip) = 0x5ebf400e;
  }
  s.at<uint32_t>(S::kLoopClip) = loop;
  alignas(8) uint8_t scratch[16];
  // the offset the entity's config gives the body for this clip (AnimWallStuckOffsetEvent 0x5a0dcf25)
  if (const uint8_t* entry = env.RegistryLookup(0xba9da60, *env.GraphClipKey(graph, scratch, loop, 1))) {
    if (const uint8_t* config = env.ConfigFind(self, entry, 0x5a0dcf25)) {
      const uint64_t word = Load<uint64_t>(config, 0);
      s.at<float>(S::kOffset) = env.OffsetEvent((word & 1) ? reinterpret_cast<const uint8_t*>((word & ~1ull) + 8) : nullptr);
    }
  }
  s.at<uint32_t>(S::kDirectionTag) = env.GraphTag(graph + 0x158, kTag);
  uint8_t* mover = Load<uint8_t*>(Load<const uint8_t*>(s.b, S::kOwner), 0xf8);  // 0x32e90c0
  Store<uint32_t>(mover, 0x154, (Load<uint32_t>(mover, 0x154) & 0xffffc3ff) | 5);
  Store<uint32_t>(mover, 0x77c, Load<uint32_t>(mover, 0x77c) | 0x222f0);
  Vec3 positionBuffer;
  s.at<Vec3>(S::kMoverPosition) = *env.MoverPosition(mover, &positionBuffer, 1);

  // the kill: a Type 22 event (flags 0x160) from the damager to the bot itself, marked a web blanket
  uint32_t damager = s.at<uint32_t>(S::kDamager);
  if (damager == 0) damager = HandleOf(self);
  const uint32_t queueHandle = HandleOf(self);
  uint8_t* kill = env.AllocEvent(0xa053210, &queueHandle);
  Store<uint32_t>(kill, 0x13c, 0x16);
  Store<uint32_t>(kill, 0x138, damager);
  Store<uint32_t>(kill, 0x160, 0x160);
  OrFlags(kill, 0x80600);
  const uint8_t one = 1;
  env.EventSetField(kill, 0x6dfb1922, &one, 1);
  if (s.at<uint8_t>(S::kFlags) & 8) env.EventSetField(kill, 0x6ed5551d, &one, 1);
  if (s.at<uint8_t>(S::kFlags) & 4) env.EventCustomCause(kill);
  if (s.at<uint32_t>(S::kDamageHash) != 0) env.EventAddOriginalCause(kill, s.at<uint32_t>(S::kDamageHash));
  if (s.at<uint8_t>(S::kFlags) & 1) StartWarp(s, env);
  else PeelOff(s, env);
  if (const uint8_t* slot = Load<const uint8_t*>(Load<const uint8_t*>(s.b, S::kOwner), 0x1e0)) {
    if (const uint8_t* q = env.OwnerSlotQuery(slot, 0)) {
      const uint8_t* inner = Load<const uint8_t*>(q, 0);
      s.at<uint32_t>(S::kHitActors + 4u * s.at<uint8_t>(S::kHitCount)) = inner ? Load<uint32_t>(inner, 0x64) : 0;
      s.at<uint8_t>(S::kHitCount) = uint8_t(s.at<uint8_t>(S::kHitCount) + 1);
    }
  }
  // the bus event BotWallStuckEvent 0x5534a09 with the hit data
  uint8_t* post = nullptr;
  if (void* m = env.Mover()) {
    alignas(8) uint8_t buffer[16];
    BusPost p{0x5534a09, *env.HandleOf(m, buffer), 0};
    p.hasPayload = false, p.one = 0, p.b40 = 1;
    post = env.PostBus(p);
  }
  Store<uint32_t>(post, 0x138, damager);
  OrFlags(post, 1u << 9);
  Store<uint32_t>(post, 0x13c, target ? HandleOf(target) : 0);
  OrFlags(post, 1u << 10);
  Store<uint8_t>(post, 0x1d8, kind == 7);
  OrFlags(post, 1u << 16);
  SetVec3Field(post + 0x140, &s.b[S::kWorldPoint]);
  SetVec3Field(post + 0x170, &s.b[S::kWorldNormal]);
  SetVec3Field(post + 0x1a0, &s.b[S::kWorldUp]);
  Store<uint32_t>(post, 0x1d0, uint32_t(int32_t(s.at<int16_t>(S::kJoint))));
  OrFlags(post, 0x4000);
  Store<uint32_t>(post, 0x1e0, s.at<uint32_t>(0xe8));
  OrFlags(post, 1u << 19);
  Store<uint32_t>(post, 0x1d4, s.at<uint32_t>(S::kJointRecord));
  OrFlags(post, 1u << 15);
  Store<uint8_t>(post, 0x1d9, s.at<uint32_t>(S::kSecondJoint) <= 2);
  OrFlags(post, 1u << 17);
  const Vec3* anchor = env.BodyAnchor();
  Store<float>(post, 0x1dc, float((sf(s.at<float>(0x198)) - sf(anchor->y)) + sf(Load<float>(mover, 0x6e0))));
  OrFlags(post, 0x40000);
  if (const uint8_t* slot = Load<const uint8_t*>(Load<const uint8_t*>(s.b, S::kOwner), 0x180)) env.NotifyOwnerSlot(slot, 0);
  // the mover is told (four notifications: two with the OnEnter callback 0x896260, two with 0x896250 / 0x896260 and the target's handle)
  const NotifyBlock cbA{0x896260}, cbB{0x896250};
  const uint32_t ownerId = s.at<uint32_t>(S::kOwnerId);
  if (void* m = env.Mover()) {
    if (const uint64_t g = env.ReadGlobal(0xba4d840)) env.NotifyMoverA(m, g, cbA, ownerId);
  }
  if (void* m = env.Mover()) {
    if (const uint64_t g = env.ReadGlobal(0xba4d850)) env.NotifyMoverB(m, g, cbA, ownerId);
  }
  if (target) {
    s.at<uint32_t>(S::kComponent100) = [&] {
      const uint8_t* c = ComponentOf(env, target, 0xbe27550);
      return c ? Load<uint32_t>(c, 0x1c) : 0;
    }();
    s.at<uint32_t>(S::kComponent104) = [&] {
      const uint8_t* c = ComponentOf(env, target, 0xbae9a10);
      return c ? Load<uint32_t>(c, 0x1c) : 0;
    }();
    s.at<uint32_t>(S::kComponent108) = [&] {
      const uint8_t* c = ComponentOf(env, target, 0xad98650);
      return c ? Load<uint32_t>(c, 0x1c) : 0;
    }();
    const uint32_t targetHandle = HandleOf(target);
    if (void* m = env.Mover()) {
      if (const uint64_t g = env.ReadGlobal(0xc1405e0)) env.NotifyMoverC(m, g, cbB, &targetHandle, ownerId);
    }
    if (void* m = env.Mover()) {
      if (const uint64_t g = env.ReadGlobal(0xba4d840)) env.NotifyMoverC(m, g, cbA, &targetHandle, ownerId);
    }
  }
  if (const uint8_t* c = ComponentOf(env, self, 0xae83230)) env.Vf3387bd0(env.ReadGlobal(0xc206ff0) + 0x60, Load<uint32_t>(c, 0x1c));
}


void IssueArmChecks(WallStuck& s, WallEnv& env) {
  if (s.at<uint8_t>(S::kPeelRequested) != 0) return;
  alignas(8) uint8_t filter[0x20];
  env.FilterInit(filter, 1);
  const uint8_t* actor = s.at<const uint8_t*>(S::kActor);
  env.FilterAddGroup(filter, env.FilterGroupOf(actor));
  env.FilterIgnoreActor(filter, actor);
  filter[0x14] &= 0xfe;
  const uint8_t* object = Load<const uint8_t*>(actor, 0);
  const Mat4 objectMatrix = object ? Load<Mat4>(object, 0) : Load<Mat4>(reinterpret_cast<const uint8_t*>(kIdentity), 0);
  if (!object || object[0x5f] != 0) object = nullptr;
  alignas(16) uint8_t jointBuffer[0x40];
  const Mat4 world = Mul(*env.AnimJointMatrix(object, jointBuffer, 0x33e832a0), Load<Mat4>(object, 0));
  const sf scale = sf(FloatFromBits(kBitsArmScale));
  const sf ax = sf(objectMatrix.r[0].x) * scale, ay = sf(objectMatrix.r[0].y) * scale, az = sf(objectMatrix.r[0].z) * scale;  // 0.3 along the object's first axis
  const sf reach = sf(FloatFromBits(kBitsArmReach)), half = sf(FloatFromBits(kBitsArmUp));
  const Vec3 n = s.at<Vec3>(S::kWorldNormal), u = s.at<Vec3>(S::kWorldUp);
  const sf wz = reach * sf(n.z), wy = reach * sf(n.y), wx = reach * sf(n.x);  // 5 m into the wall
  const sf uz = half * sf(u.z), uy = half * sf(u.y), ux = half * sf(u.x);      // 0.5 m along the wall's up axis
  const sf tx = world.r[3].x, ty = world.r[3].y, tz = world.r[3].z;
  const float radius = FloatFromBits(kBitsArmRadius);
  alignas(8) uint8_t out[16];
  {  // the joint's position plus the offset
    const sf px = ax + tx, py = ay + ty, pz = az + tz;
    const Vec3 from = {float(px + ux), float(uy + py), float(uz + pz)};
    const Vec3 to = {float((px + wx) + ux), float(uy + (wy + py)), float(uz + (wz + pz))};
    s.at<uint32_t>(S::kProbeA) = Load<uint32_t>(env.CastSweep(out, filter, &from, &to, radius, 2, kArmSource), 0);
  }
  {  // the joint's position minus the offset
    const sf qx = tx - ax, qy = ty - ay, qz = tz - az;
    const Vec3 from = {float(qx + ux), float(uy + qy), float(uz + qz)};
    const Vec3 to = {float((qx + wx) + ux), float(uy + (wy + qy)), float(uz + (qz + wz))};
    s.at<uint32_t>(S::kProbeB) = Load<uint32_t>(env.CastSweep(out, filter, &from, &to, radius, 2, kArmSource), 0);
  }
  env.FilterRelease(filter);
}

void LateUpdate(WallStuck& s, WallPatchEnv& env) {
  UpdateJointMatrix(s, env);
  TransformPlane(s);
  IssueArmChecks(s, env);
  const int phase = int8_t(s.at<uint8_t>(S::kPhase));
  if (s.at<int32_t>(S::kSecondJoint) != -1 && s.at<uint8_t>(S::kPatched) == 0 && (phase == 1 || sf(s.at<float>(S::kProbe)) >= sf(s.at<float>(S::kDistance)))) {
    const uint8_t* target = TargetActor(s, env);
    const uint32_t targetHandle = target ? HandleOf(target) : 0;
    const uint8_t* self = s.at<const uint8_t*>(S::kActor);
    const uint8_t* object = Load<const uint8_t*>(self, 0);
    float sphere[4];
    if (object) {  // the object's local point (+0x40) in world space and the extent (+0x70 .. +0x78) times its scale (+0x4c)
      const sf x = Load<float>(object, 0x40), y = Load<float>(object, 0x44), z = Load<float>(object, 0x48);
      const auto m = [&](size_t off) { return sf(Load<float>(object, off)); };
      sphere[0] = float(((y * m(0x10) + x * m(0x00)) + z * m(0x20)) + m(0x30));
      sphere[1] = float(((x * m(0x04) + y * m(0x14)) + z * m(0x24)) + m(0x34));
      sphere[2] = float(((y * m(0x18) + x * m(0x08)) + z * m(0x28)) + m(0x38));
      const sf extent = fmax_sse(fmax_sse(fabs_bits(m(0x78)), fabs_bits(m(0x74))), fabs_bits(m(0x70)));
      sphere[3] = float(extent * m(0x4c));
    } else {
      sphere[0] = 0.0f, sphere[1] = FloatFromBits(0xc9800000), sphere[2] = 0.0f, sphere[3] = 0.0f;
    }
    uint8_t* patch = env.CreateWebPatch(HandleOf(self), s.at<uint32_t>(S::kDamager), sphere, &s.at<Vec3>(S::kWorldNormal), targetHandle, s.at<uint32_t>(S::kJointRecord), s.at<uint32_t>(S::kSecondJoint), 0);
    if (patch && s.at<uint32_t>(0xec) != 0) {
      const uint8_t* patchActor = Load<const uint8_t*>(patch, 0x10);
      const uint8_t* patchObject = Load<const uint8_t*>(patchActor, 0);
      if (patchObject && patchObject[0x5f] != 0) patchObject = nullptr;
      env.AttachObject(patchObject, s.at<uint32_t>(0xec) == 2, 0);
      const uint8_t* component = ComponentOf(env, Load<const uint8_t*>(patch, 0x10), 0xae89340);
      uint32_t value = component ? Load<uint32_t>(component, 0x1c) : 0;
      env.Vf29bd730(&value);
    }
    s.at<uint8_t>(S::kPatched) = 1;
  }
  if (s.at<uint8_t>(S::kPatched) != 0 && (s.at<uint8_t>(S::kPeelRequested) != 0 || phase == 1)) env.LeaveState(&s);
}


void OnLeave(WallStuck& s, WallEnterEnv& env, uint64_t a, uint64_t b) {
  env.BaseOnLeave(a, b);
  if (const uint8_t* slot = Load<const uint8_t*>(Load<const uint8_t*>(s.b, S::kOwner), 0x180)) env.NotifyOwnerSlot(slot, 1);
}

void RefreshPosition(WallStuck& s, WallEnterEnv& env) {
  const uint8_t* body = Load<const uint8_t*>(Load<const uint8_t*>(s.b, S::kOwner), 0xf8);
  if (const void* source = env.PositionSource(body)) {
    Vec3 buffer;
    const Vec3* anchor = env.BodyAnchor();
    s.at<Vec3>(S::kMoverPosition) = *env.PositionOf(source, &buffer, anchor, &s.at<Vec3>(S::kMoverPosition));
  }
}

}  // namespace msm2::botstate
