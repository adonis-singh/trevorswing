// The bot hit react component's pose and direction tags (class 0xadf08f0): what BotStateWallStuck::OnEnter (0x896610) asks of it before it picks the wall classes'
// clips, 0x69cb80(component, 0x69acb0(component), 1) and 0x69cfd0(component, wall normal, 0). From the disassembly (docs/re/web-shooter.md "Round fifteen"); the
// component's and the object's bytes are read in place, every callee outside the two functions is a HitReactTagsEnv virtual.
// The component: +0x10 a pointer to the bot's object slot (the object: +0x20 its forward row, +0x5f u8 not posed, +0x78 the forward's scale), +0x48 the owner
// (+0x98 its mover), +0x310 the BotConfigHitReactGame (+0x84 the name hash of ActorOrientationJoint), +0x354 the anim graph's handle.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::botstate {

constexpr uint32_t kTagDirection = 0x04548da6, kDirectionSouth = 0xa97bead5, kDirectionNorth = 0x3444af63, kDirectionDown = 0xc5de725a, kDirectionUp = 0xfc9d388b;
constexpr uint32_t kTagImpactSpeed = 0xbe7c190b, kImpactSpeedSlow = 0xdfd4b670, kImpactSpeedFast = 0xcfb58e69;
constexpr uint32_t kTagChestFacing = 0x6352ddc7, kChestFacingUp = 0xeb10549f, kChestFacingDown = 0xaf749ff1;
constexpr uint32_t kTagZAxisFacing = 0x70f2b9d8, kZAxisTowardsHead = 0x34073604, kZAxisTowardsFeet = 0xad039457;
constexpr uint32_t kTagUprightStyle = 0xf455132e, kUpsideDown = 0xdf633a68, kUpright = 0xe3f3f57a;
constexpr uint32_t kVarSpeed = 0x16753237;                // the graph's float "Speed"
constexpr uint32_t kJointSpine = 0x4a5d0d0a, kJointHead = 0x37519912;
constexpr uint32_t kChestFacingOverrideEvent = 0x11506f5e, kChestFacingClearOverrideEvent = 0x94fb37c0;

struct HitReactTagsEnv {
  virtual ~HitReactTagsEnv() = default;
  virtual bool HasJoint(const uint8_t* object, uint32_t joint) = 0;      // 0x2b16f20: the object's skeleton has the joint
  virtual Mat4 JointMatrix(const uint8_t* object, uint32_t joint) = 0;   // 0x2b15dc0: the joint's matrix of the object's +0xd8 array (model space), identity without
  // The mover's vf27 (MoverManager 0x350b910)(direction, window, flag, 0): the length of its velocity over the window; direction: that velocity's unit vector, the
  // object's forward when it is zero (vf23 0x350b700).
  virtual float MoverSpeed(const uint8_t* mover, Vec3* direction, float window, bool flag) = 0;
  virtual uint8_t* Graph(const uint8_t* handle) = 0;                     // 0x29bd7b0(component + 0x354)
  // Handle_Get 0x28d2480(graph + 0x70) and the registry 0xba9da60: the graph's playing instance (+0x3f4 its phase, +0x400 its duration), null without one.
  virtual const uint8_t* PlayingInstance(const uint8_t* graph) = 0;
  // 0x32566c0(query, object slot, instance, &time): the instance's events into query {+0 records of 0x20 bytes (+0 the payload's tagged pointer, +8 f32 time),
  // +8 i32 their count}; the time is moved by the instance's start offset (+0x3d0).
  virtual void EventQuery(uint8_t* query, const uint8_t* objectSlot, const uint8_t* instance, float* time) = 0;
  // The value an AnimChestFacingOverrideEvent names: its payload (null without a body) read into the event object (0x30a38f0, the field ChestFacing at +0x138, 0
  // by its SetDefaults 0x20f4080) and looked up in the tag value table [[0x9e9ba70] + 0x20].
  virtual uint32_t ChestFacingOverride(const uint8_t* payload) = 0;
  virtual void GraphSetTag(uint8_t* graph, uint32_t tag, uint32_t value) = 0;    // 0x28ce990
  virtual void GraphSetFloat(uint8_t* graph, uint32_t var, float value) = 0;     // 0x28cebc0
  virtual void TagSetPut(const uint8_t* tags, uint32_t tag, uint32_t value) = 0; // 0x28f3b50: an instance's own tag set
};

// 0x69acb0: the joint the pose tags are read from, the config's ActorOrientationJoint (spine without a config).
uint32_t HitReactOrientationJoint(const uint8_t* component);
// 0x32577b0(query, type, from, to): the latest event of a payload type at a time within [from, to], null without one.
const uint8_t* LatestEvent(const uint8_t* query, uint32_t type, float from, float to);
// 0x69cb80(component, joint, withMotion): kChestFacing (the joint's third row up or down, turned by up to 45 degrees with the bot's speed along its forward when
// withMotion; an AnimChestFacingOverrideEvent of the playing instance not cleared since overrides it), kZAxisFacing (the joint's second row along +z or not) and
// kUprightStyle (the head more than 25 degrees under the joint: upside down) on the graph.
void HitReactPoseTags(const uint8_t* component, uint32_t joint, bool withMotion, HitReactTagsEnv& env);
// 0x69cfd0(component, normal, instance): kDirection (Down / Up for a normal within 0.9 of the vertical, else South when the bot's forward is along the normal: its
// back to the wall, else North) and kImpactSpeed (Fast from 10 m/s over the last 0.066 s) on the instance's tags, or without an instance on the graph, with the
// graph's Speed (0 at 2 m/s, 1 at 20).
void HitReactDirectionTags(const uint8_t* component, const Vec3& normal, const uint8_t* instance, HitReactTagsEnv& env);

}  // namespace msm2::botstate
