// The bot hit react component's pose and direction tags 0x69cb80 / 0x69cfd0 (msm2/hit_react_tags.h), from the disassembly.
#include <cmath>
#include <cstring>

#include "msm2/hit_react_tags.h"

namespace msm2::botstate {
namespace {

template <class T> T At(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
float F(const uint8_t* p, size_t off) { return At<float>(p, off); }
float Abs(float v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, v) & 0x7fffffffu); }
float MaxSS(float a, float b) { return a > b ? a : b; }  // vmaxss dst, a, b: b on an unordered pair
float MinSS(float a, float b) { return a < b ? a : b; }
constexpr float kQuarterTurn = 0.7853981852531433f;                           // 0x532c79c, 0x533d0c4 its negative
const float kToDegreesDown = __builtin_bit_cast(float, 0xc2652ee0u);          // 0x531efd8: -57.29578

const uint8_t* Object(const uint8_t* component) { return At<const uint8_t*>(At<const uint8_t*>(component, 0x10), 0); }
const uint8_t* Mover(const uint8_t* component) { return At<const uint8_t*>(At<const uint8_t*>(component, 0x48), 0x98); }

// The object's forward row over its scale (0 when the scale is not above 0); (0, 0, 1) without an object.
Vec3 Forward(const uint8_t* object) {
  if (!object) return {0.0f, 0.0f, 1.0f};
  const float scale = F(object, 0x78), s = scale > 0.0f ? 1.0f / scale : 0.0f;
  return {s * F(object, 0x20), s * F(object, 0x24), s * F(object, 0x28)};
}

// 0x3129480(v, angle): v turned about the x axis.
Vec3 TurnAboutX(const Vec3& v, float angle) {
  float s, c;
  SinCos(&s, &c, angle);
  return {v.x, v.y * c - v.z * s, v.z * c + v.y * s};
}

}  // namespace

uint32_t HitReactOrientationJoint(const uint8_t* component) {
  const uint8_t* config = At<const uint8_t*>(component, 0x310);
  return config ? At<uint32_t>(config, 0x84) : kJointSpine;
}

const uint8_t* LatestEvent(const uint8_t* query, uint32_t type, float from, float to) {
  const uint8_t* records = At<const uint8_t*>(query, 0);
  for (int32_t i = At<int32_t>(query, 8) - 1; i >= 0; --i) {
    const uint8_t* e = records + size_t(i) * 0x20;
    const float time = F(e, 8);
    if (time > to) continue;
    if (!(time >= from)) return nullptr;
    const uint8_t* payload = reinterpret_cast<const uint8_t*>(At<uint64_t>(e, 0) & ~uint64_t(1));
    if (At<uint32_t>(payload, 4) == type) return e;
  }
  return nullptr;
}

void HitReactPoseTags(const uint8_t* c, uint32_t joint, bool withMotion, HitReactTagsEnv& env) {
  const uint8_t* object = Object(c);
  if (object && object[0x5f] != 0) object = nullptr;
  if (!env.HasJoint(object, joint)) return;
  const Mat4 m = env.JointMatrix(object, joint);
  Vec3 chest{m.r[2].x, m.r[2].y, m.r[2].z};
  if (withMotion) {
    if (const uint8_t* mover = Mover(c)) {
      Vec3 dir;
      const float speed = env.MoverSpeed(mover, &dir, 0.1f, true);
      const Vec3 f = Forward(Object(c));
      const float along = ((f.x * dir.x + f.y * dir.y) + f.z * dir.z) * speed;
      const float share = MinSS(MaxSS((Abs(along) - 3.0f) * 0.1111111119389534f, 0.0f), 1.0f);
      chest = TurnAboutX(chest, (0.0f <= along ? kQuarterTurn : -kQuarterTurn) * share);
    }
  }
  uint32_t facing = chest.y > 0.0f ? kChestFacingUp : kChestFacingDown;
  uint8_t* graph = env.Graph(c + 0x354);
  const uint8_t* instance = env.PlayingInstance(graph);
  float time = instance ? F(instance, 0x400) * F(instance, 0x3f4) : 0.0f;
  alignas(8) uint8_t query[0x10];
  env.EventQuery(query, At<const uint8_t*>(c, 0x10), instance, &time);
  if (const uint8_t* set = LatestEvent(query, kChestFacingOverrideEvent, 0.0f, time)) {
    const uint8_t* cleared = LatestEvent(query, kChestFacingClearOverrideEvent, 0.0f, time);
    if (!cleared || F(set, 8) > F(cleared, 8)) {
      const uint64_t tagged = At<uint64_t>(set, 0);
      facing = env.ChestFacingOverride((tagged & 1) ? reinterpret_cast<const uint8_t*>(tagged & ~uint64_t(1)) + 8 : nullptr);
    }
  }
  const uint32_t axis = m.r[1].z > 0.0f ? kZAxisTowardsHead : kZAxisTowardsFeet;
  env.GraphSetTag(graph, kTagChestFacing, facing);
  env.GraphSetTag(graph, kTagZAxisFacing, axis);
  if (!env.HasJoint(object, kJointHead)) return;
  const Mat4 head = env.JointMatrix(object, kJointHead);
  const float dx = head.r[3].x - m.r[3].x, dy = head.r[3].y - m.r[3].y, dz = head.r[3].z - m.r[3].z;
  const float top = MaxSS(Abs(dz), Abs(dx)), inv = 1.0f / top;
  const float a = inv * dx, b = inv * dz;
  const float flat = std::sqrt(b * b + a * a) * top;
  const float pitch = Atan2(dy, 0.0f < top ? flat : 0.0f) * kToDegreesDown;
  env.GraphSetTag(graph, kTagUprightStyle, pitch > 25.0f ? kUpsideDown : kUpright);
}

void HitReactDirectionTags(const uint8_t* c, const Vec3& normal, const uint8_t* instance, HitReactTagsEnv& env) {
  uint8_t* graph = env.Graph(c + 0x354);
  const uint8_t* mover = Mover(c);
  uint32_t direction;
  if (normal.y > 0.9f) {
    direction = kDirectionDown;
  } else if (!(normal.y >= -0.9f)) {
    direction = kDirectionUp;
  } else {
    const Vec3 f = Forward(Object(c));
    direction = (f.x * normal.x + normal.y * f.y) + f.z * normal.z > 0.0f ? kDirectionSouth : kDirectionNorth;
  }
  uint32_t impact = kImpactSpeedSlow;
  float speedShare = 0.0f;
  if (mover) {
    Vec3 dir;
    const float speed = env.MoverSpeed(mover, &dir, 0.066f, false);
    impact = !(speed >= 10.0f) ? kImpactSpeedSlow : kImpactSpeedFast;
    speedShare = MinSS(MaxSS((speed - 2.0f) * 0.0555555559694767f, 0.0f), 1.0f);
  }
  if (instance) {
    const uint8_t* tags = (At<uint32_t>(instance, 4) & 0x2000000u) || instance[0x36c] != 0 ? instance + 0x58 : At<const uint8_t*>(instance, 0x50);
    env.TagSetPut(tags, kTagDirection, direction);
    env.TagSetPut(tags, kTagImpactSpeed, impact);
    return;
  }
  env.GraphSetTag(graph, kTagDirection, direction);
  env.GraphSetTag(graph, kTagImpactSpeed, impact);
  env.GraphSetFloat(graph, kVarSpeed, speedShare);
}

}  // namespace msm2::botstate
