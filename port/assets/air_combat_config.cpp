// HeroAirCombatConfig (configs/hero/hero_air_combat.config) for the air combat helper (msm2/air_combat_config.h). The members and their offsets are the
// reflection of re/reflect.py; the defaults are the classes' vf10 (slot 10) read in the disassembly:
//   AirCombatMoveMotionEntry 0x1ee38f0, AirCombatStandardFallStateOverride 0x1ee3a20, AirCombatMotionHeightEaseIn / Out 0x1ee3810 / 0x1ee3840,
//   AirCombatMotionGravity 0x1ee37b0, AirCombatMotionBase 0x1ee37a0, AirCombatGroundCushionSimple 0x1ee3770, AirCombatMoveCountEntry 0x1ee3880,
//   HeroAirCombatConfig 0x1ee3a50.
// A polymorphic member is {"Type": the class, "Obj": its members}; an absent one is the member's default type (the entry's cushion: the base's).
#include "msm2/air_combat_config.h"

#include <cstring>
#include <set>
#include <stdexcept>
#include <string>

namespace msm2 {
namespace {
using Node = assets::ConfigNode;
// The fields the reader looked at, while AirCombatConfigUnread runs it.
std::set<const Node*>* g_read = nullptr;
const Node* Find(const Node& node, const char* name) {
  const Node* v = node.find(name);
  if (v && g_read) g_read->insert(v);
  return v;
}

void Object(const Node& node, const char* what) {
  if (node.kind != Node::Kind::Object) throw std::runtime_error(std::string("HeroAirCombatConfig: ") + what + " is not an object");
}
template <class T> void Number(T& field, const Node& node, const char* name) {
  if (const Node* v = Find(node, name)) {
    if (v->kind != Node::Kind::Number) throw std::runtime_error(std::string("HeroAirCombatConfig: ") + name + " is not a number");
    field = T(v->number);
  }
}
void Flag(bool& field, const Node& node, const char* name) {
  if (const Node* v = Find(node, name)) {
    if (v->kind != Node::Kind::Number) throw std::runtime_error(std::string("HeroAirCombatConfig: ") + name + " is not a number");
    field = v->number != 0;
  }
}
uint32_t Bits(float v) {
  uint32_t b;
  std::memcpy(&b, &v, 4);
  return b;
}
// The members of a polymorphic slot: its class hash and the object (null: the slot has none).
struct Slot {
  uint32_t type = 0;
  const Node* obj = nullptr;
  std::string name;
};
bool ReadSlot(Slot& out, const Node& parent, const char* member) {
  const Node* slot = Find(parent, member);
  if (!slot) return false;
  Object(*slot, member);
  const Node* type = Find(*slot, "Type");
  if (!type || type->kind != Node::Kind::String) throw std::runtime_error(std::string("HeroAirCombatConfig: ") + member + " has no Type");
  out.name = type->text;
  out.type = assets::NameHash(type->text);
  out.obj = Find(*slot, "Obj");
  if (out.obj) Object(*out.obj, member);
  return true;
}
float Member(const Slot& s, const char* name, float def) {
  float v = def;
  if (s.obj) Number(v, *s.obj, name);
  return v;
}
// A curve node (AirCombatMotionBase and its three kinds).
std::optional<AirCombatCurveNode> CurveSlot(const Node& parent, const char* member) {
  Slot s;
  if (!ReadSlot(s, parent, member)) return std::nullopt;  // the default type is the base: no curve
  AirCombatCurveNode n{};
  n.type = s.type;
  n.enabled = 1;  // every kind's Enabled defaults to true
  if (s.obj) {
    bool enabled = true;
    Flag(enabled, *s.obj, "Enabled");
    n.enabled = enabled;
  }
  if (s.name == "AirCombatMotionHeightEaseIn" || s.name == "AirCombatMotionHeightEaseOut") {
    n.f10 = Member(s, "Height", 0.0f);
    n.f14 = Member(s, "TimeToHeight", 0.5f);
  } else if (s.name == "AirCombatMotionGravity") {
    n.f10 = Member(s, "InitialSpeed", 0.0f);
    n.f14 = Member(s, "InitialGravity", 0.0f);
    n.f18 = Member(s, "TargetGravity", 0.0f);
    n.f1c = Bits(Member(s, "TargetGravityDelay", 0.0f));
    n.f20 = Member(s, "TimeToTarget", 0.0f);
  }
  return n;
}
AirCombatRampNode RampOf(const Slot& s) {
  AirCombatRampNode n{};
  n.type = s.type;
  if (s.name == "AirCombatGroundCushionSimple") {
    n.f8 = Bits(Member(s, "CushionDistanceFromGround", 1.5f));
    n.fc = Bits(Member(s, "MinDistanceToGround", 1.0f));
  }
  return n;
}

AirCombatMoveEntry Entry(const Node& node) {
  Object(node, "MoveMotionData entry");
  AirCombatMoveEntry e;
  Flag(e.enabled, node, "Enabled");
  Flag(e.applyMoveCount, node, "ApplyMoveCountMotion");
  Number(e.count1c, node, "MinMoveCount");  // +0x1c and +0x20 as the reflection names them
  Number(e.count20, node, "MaxMoveCount");
  Flag(e.ignoreVsFlyers, node, "IgnoreVsFlyers");
  Number(e.moveCount, node, "MoveCount");
  Number(e.maxFallSpeed, node, "MaxFallSpeed");
  if (const Node* fso = Find(node, "FallStateOverride")) {
    Object(*fso, "FallStateOverride");
    Flag(e.fallOverride, *fso, "ApplyDuringStandardFallState");
    Number(e.fallHold, *fso, "MaxDuration");
    Number(e.fallBlend, *fso, "BlendOutDuration");
  }
  Slot move;
  if (ReadSlot(move, node, "Move")) {
    AirCombatMoveNode m{move.type};
    if (move.obj) {
      if (const Node* name = Find(*move.obj, "MoveName"))
        m.key = name->kind == Node::Kind::String ? assets::NameHash(name->text) : uint32_t(name->number);
    }
    e.move = m;
  }
  e.moveMotion = CurveSlot(node, "MoveMotion");
  e.impactMotion = CurveSlot(node, "ImpactMotion");
  Slot cushion;
  if (ReadSlot(cushion, node, "GroundCushionData")) {
    e.cushionType = cushion.type;
    e.cushion = RampOf(cushion);
  }
  return e;
}
}  // namespace

AirCombatConfig AirCombatConfigFromNode(const Node& content) {
  Object(content, "the content");
  AirCombatConfig out;
  Flag(out.resetMoveCountForFlyers, content, "ResetMoveCountForFlyers");
  Number(out.noMeleeResetTime, content, "NoMeleeTargetMoveCountResetTime");
  if (const Node* rows = Find(content, "MoveMotionData")) {
    if (rows->kind != Node::Kind::Array) throw std::runtime_error("HeroAirCombatConfig: MoveMotionData is not an array");
    for (const Node& row : rows->items) out.moves.push_back(Entry(row));
  }
  if (const Node* rows = Find(content, "MoveCountData")) {
    if (rows->kind != Node::Kind::Array) throw std::runtime_error("HeroAirCombatConfig: MoveCountData is not an array");
    for (const Node& row : rows->items) {
      Object(row, "MoveCountData entry");
      AirCombatCountEntry e;
      Number(e.maxHitCount, row, "MaxHitCount");
      e.moveMotion = CurveSlot(row, "MoveMotion");
      out.counts.push_back(e);
    }
  }
  Slot cushion;
  if (ReadSlot(cushion, content, "DefaultGroundCuhsionData")) out.defaultCushion = RampOf(cushion);
  else out.defaultCushion = AirCombatRampNode{kAirCombatCushionBase, 0, 0};  // the member's default type: the base's
  return out;
}

AirCombatConfig LoadAirCombatConfig(const assets::Archives& archives) {
  const auto config = assets::LoadConfig(archives, "configs/hero/hero_air_combat.config");
  if (config.type != "HeroAirCombatConfig") throw std::runtime_error("HeroAirCombatConfig: unexpected asset type");
  return AirCombatConfigFromNode(config.content);
}

namespace {
void Unread(const Node& node, const std::set<const Node*>& read, const std::string& path, std::vector<std::string>& out) {
  // (the strings the engine keeps for editing; the WAM selector is the host's: 0xfbd800 reads it)
  static const std::set<std::string> kNotNeeded = {"Description", "Comment", "ID", "ResetMoveCountForAccurateDodge", "WAM"};
  if (node.kind == Node::Kind::Object) {
    for (size_t i = 0; i < node.items.size(); ++i) {
      const std::string& name = node.names[i];
      if (kNotNeeded.count(name)) continue;
      if (!read.count(&node.items[i])) out.push_back(path + "/" + name);
      else Unread(node.items[i], read, path + "/" + name, out);
    }
  } else if (node.kind == Node::Kind::Array) {
    for (size_t i = 0; i < node.items.size(); ++i) Unread(node.items[i], read, path + "/" + std::to_string(i), out);
  }
}
}  // namespace

std::vector<std::string> AirCombatConfigUnread(const Node& content) {
  std::set<const Node*> read;
  g_read = &read;
  try {
    AirCombatConfigFromNode(content);
  } catch (...) {
    g_read = nullptr;
    throw;
  }
  g_read = nullptr;
  std::vector<std::string> out;
  Unread(content, read, "", out);
  return out;
}
}  // namespace msm2
