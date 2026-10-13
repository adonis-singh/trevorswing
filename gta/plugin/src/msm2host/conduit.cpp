#include "conduit.h"

#include <random>

#include <cmath>
#include <cstring>
#include <stdexcept>

#include "msm2/web_shooter_config.h"
#include "wwise_engine.h"

namespace msm2host {

namespace {

enum class FieldKind : uint8_t { Bool, Enum, U32, F32, String };
struct ReflectField {
    uint32_t cls;
    const char* name;
    uint32_t offset;
    FieldKind kind;
    uint32_t enumType;
};
struct ReflectEnum {
    uint32_t type;
    const char* name;
    int32_t value;
};
#include "conduit_reflect.inc"

[[noreturn]] void fail(const std::string& what) { throw std::runtime_error("Conduit: " + what); }

std::string enumName(uint32_t type, int32_t value) {
    for (const ReflectEnum& e : kReflectEnums)
        if (e.type == type && e.value == value) return e.name;
    fail("enum 0x" + std::to_string(type) + " has no value " + std::to_string(value));
}

ConduitValue decode(const ReflectField& f, uint32_t bits) {
    switch (f.kind) {
        case FieldKind::Bool: return ConduitValue::Num((bits & 0xff) != 0);
        case FieldKind::Enum: return ConduitValue::Str(enumName(f.enumType, int32_t(bits)));
        case FieldKind::U32: return ConduitValue::Num(bits);
        case FieldKind::F32: {
            float v;
            std::memcpy(&v, &bits, 4);
            return ConduitValue::Num(v);
        }
        case FieldKind::String: return {ConduitValue::Kind::Crc, 0, {}, bits};
    }
    fail("field kind");
}

// The constant as a number (selector constants are authored text: "1", "0.5", "true", "false").
bool number(const std::string& s, double& out) {
    if (s == "true") return out = 1, true;
    if (s == "false") return out = 0, true;
    char* end = nullptr;
    out = std::strtod(s.c_str(), &end);
    return end && *end == 0 && !s.empty();
}

uint32_t textCrc(const ConduitValue& v) { return v.kind == ConduitValue::Kind::Crc ? v.crc : msm2::assets::NameHash(v.text); }

const msm2::assets::ConfigNode& field(const msm2::assets::ConfigNode& n, const char* name) { return n.at(name); }

}  // namespace

namespace {
// SyncedAnimImpactDataHero's enums (data/re/enums.tsv 3c019e99, ae8ae56, 80ca62e9, 3b1e2e8d), by value; a field the
// payload leaves out has value 0.
const char* const kImpactJoints[] = {"kNone", "igLoc_handCenter_R", "igLoc_handCenter_L", "igLoc_toe_r", "igLoc_toe_l",
                                     "igLoc_RT_upknee", "igLoc_LF_upknee", "igLoc_RT_loarm", "igLoc_LF_loarm",
                                     "igLoc_LF_foot_rear_helper", "igLoc_RT_foot_rear_helper"};
const char* const kImpactTools[] = {"kPunch", "kKick", "kMeleeEquipable"};
const char* const kImpactLocations[] = {"kImpact_Head", "kImpact_Torso", "kImpact_Leg"};
const char* const kImpactLevels[] = {"kImpact_None", "kImpact_Light", "kImpact_Medium", "kImpact_Heavy", "kImpact_Extreme"};
constexpr uint32_t kImpactJoint = 0xb5c2190b, kImpactTool = 0x1a44dccf, kImpactLocation = 0x08f29378, kImpactLevel = 0xb2dda91f;
constexpr uint32_t kEnumValue = 0xa7cf9ee5;  // AudioAttackType's Dynamic_Enum_Value_Type.EnumValue (the payload's only dynamic enum)
constexpr uint32_t kImpactPunchEvent = 0x7b71909e, kImpactKickEvent = 0x9387aab9, kImpactEquipableEvent = 0xe21849db;
constexpr uint32_t kAttackerHero = 3;  // ActorFilterTypes (3b1d202a) kHero | kLocalHero: the local hero's

// The enum value of a payload field: the index of the name whose CRC it holds; -1 for a name outside the enum.
template <size_t N>
int impactEnum(std::span<const std::pair<uint32_t, uint32_t>> data, uint32_t field, const char* const (&names)[N]) {
    for (const auto& [h, v] : data) {
        if (h != field) continue;
        for (size_t i = 0; i < N; ++i)
            if (msm2::assets::NameHash(names[i]) == v) return int(i);
        return -1;
    }
    return 0;
}
}  // namespace

bool ImpactConduitEvent(std::span<const std::pair<uint32_t, uint32_t>> payload, bool dead, ConduitEvent* out, const char** level) {
    const int lv = impactEnum(payload, kImpactLevel, kImpactLevels);
    const int tool = impactEnum(payload, kImpactTool, kImpactTools);
    const int joint = impactEnum(payload, kImpactJoint, kImpactJoints);
    const int location = impactEnum(payload, kImpactLocation, kImpactLocations);
    if (lv < 0 || joint < 0 || location < 0) throw std::runtime_error("impact sound: an enum name outside SyncedAnimImpactDataHero's");
    *level = kImpactLevels[lv];
    ConduitEvent e;
    if (tool == 0) {
        e.cls = kImpactPunchEvent;
        e.fields["UsesLeftHand"] = ConduitValue::Num(joint == 2);
        e.fields["UsesRightHand"] = ConduitValue::Num(joint == 1);
    } else if (tool == 1) {
        e.cls = kImpactKickEvent;
        e.fields["UsesLeftFoot"] = ConduitValue::Num(joint == 4 || joint == 9);
        e.fields["UsesRightFoot"] = ConduitValue::Num(joint == 3 || joint == 10);
    } else if (tool == 2) {
        e.cls = kImpactEquipableEvent;
        e.fields["ItemName"] = ConduitValue::Str("");
    } else {
        return false;
    }
    e.fields["AttackerActorFilterTypes"] = ConduitValue::Num(kAttackerHero);
    e.fields["IsDead"] = ConduitValue::Num(dead);
    e.fields["EnemyImpactLocation"] = ConduitValue::Str(kImpactLocations[location]);
    uint32_t attack = 0;
    for (const auto& [h, v] : payload)
        if (h == kEnumValue) attack = v;
    e.fields["HeroAttackTypeName"] = attack ? ConduitValue{ConduitValue::Kind::Crc, 0, {}, attack} : ConduitValue::Num(0);
    *out = std::move(e);
    return true;
}

ConduitEvent DeathConduitEvent() {
    ConduitEvent e{0x2ac85d3a, {}};  // DeathEvent
    e.fields["DeathType"] = ConduitValue::Str("kStandard");
    e.fields["DamagerActorFilterTypes"] = ConduitValue::Num(kAttackerHero);
    return e;
}

ConduitEvent DecodeActorEvent(uint32_t cls, const uint8_t* payload) {
    ConduitEvent e{cls, {}};
    for (const ReflectField& f : kReflectFields) {
        if (f.cls != cls) continue;
        uint32_t bits = 0;
        std::memcpy(&bits, payload + f.offset, f.kind == FieldKind::Bool ? 1 : 4);
        if (f.kind == FieldKind::String) continue;  // a ported state's event object has no strings filled
        e.fields[f.name] = decode(f, bits);
    }
    return e;
}

ConduitEvent DecodeClipEvent(uint32_t cls, std::span<const std::pair<uint32_t, uint32_t>> fields) {
    ConduitEvent e{cls, {}};
    for (const ReflectField& f : kReflectFields) {
        if (f.cls != cls) continue;
        const uint32_t name = msm2::assets::NameHash(f.name);
        for (const auto& [h, v] : fields) {
            if (h != name) continue;
            if (f.kind != FieldKind::Enum) {
                e.fields[f.name] = decode(f, v);
                continue;
            }
            // A clip payload serializes an enum value as its name: the field holds the name's CRC.
            const ReflectEnum* hit = nullptr;
            for (const ReflectEnum& en : kReflectEnums)
                if (en.type == f.enumType && msm2::assets::NameHash(en.name) == v) hit = &en;
            if (!hit) fail(std::string("clip event field ") + f.name + ": no enum value with CRC " + std::to_string(v));
            e.fields[f.name] = ConduitValue::Str(hit->name);
        }
    }
    return e;
}

std::string ConduitEnumName(uint32_t cls, const char* field, int32_t value) {
    for (const ReflectField& f : kReflectFields)
        if (f.cls == cls && !std::strcmp(f.name, field) && f.kind == FieldKind::Enum) return enumName(f.enumType, value);
    fail(std::string("no enum field ") + field);
}

Conduits::Conduits(const msm2::assets::Archives& archives, const std::vector<std::string>& paths, ConduitGlobals globals)
    : globals_(std::move(globals)) {
    using Node = msm2::assets::ConfigNode;
    auto operand = [](const Node& v) {
        const std::string type = field(v, "Type").text, value = field(v, "Value").text;
        if (type == "kFieldEvent") return Operand{Operand::Source::Event, value, type};
        if (type == "kFieldConst") return Operand{Operand::Source::Const, value, type};
        if (type == "kFieldSender" || type == "kFieldGlobal" || type == "kFieldActor")
            return Operand{Operand::Source::Other, value, type};
        fail("operand type " + type);
    };
    for (const std::string& path : paths) {
        const Node root = msm2::assets::LoadConduit(archives, path);
        Conduit c;
        const Node& events = field(root, "Events");
        for (size_t i = 0; i < events.items.size(); ++i) {
            std::vector<Filter>& filters = c.events[uint32_t(std::stoul(events.names[i]))];
            for (const Node& fn : field(events.items[i], "Filters").items) {
                Filter f;
                const std::string cont = field(fn, "ContinueType").text;
                if (cont != "Continue" && cont != "Unresponded") fail("ContinueType " + cont + " in " + path);
                f.stopWhenResponded = cont == "Unresponded";
                f.cooldown = field(fn, "CooldownTime").f32();
                for (const Node& sn : field(fn, "Selector").items) {
                    const auto& vals = field(sn, "Value").items;
                    if (vals.size() != 2) fail("selector arity in " + path);
                    const std::string op = field(sn, "Op").text;
                    Selector s{operand(vals[0]), operand(vals[1]), Selector::Op::Eq};
                    if (op == "kSelOpEQ") s.op = Selector::Op::Eq;
                    else if (op == "kSelOpNEQ") s.op = Selector::Op::Neq;
                    else if (op == "kSelOpGT") s.op = Selector::Op::Gt;
                    else if (op == "kSelOpGTE") s.op = Selector::Op::Gte;
                    else if (op == "kSelOpLT") s.op = Selector::Op::Lt;
                    else if (op == "kSelOpLTE") s.op = Selector::Op::Lte;
                    else if (op == "kSelOpMABF") s.op = Selector::Op::Mabf;
                    else fail("selector op " + op);
                    f.selectors.push_back(std::move(s));
                }
                for (const Node& rn : field(fn, "Response").items) {
                    const std::string type = field(rn, "Type").text;
                    Response r{type == "kSound" || type == "kWWise", ConduitResponse::Type::Sound, {}};
                    for (const Node& m : field(rn, "FieldMap").items) {
                        const std::string op = field(m, "Op").text;
                        const std::string dest = field(field(m, "Dest"), "Value").text;
                        // kMapOpRandRange into Value: a uniform value between the Value so far and the source
                        // (enm_aud_shared's ActivatedEvent CHR_STATICRANDVALUE: the stack's 0 to 1).
                        if (op == "kMapOpRandRange" && dest == "Value") {
                            r.fields.emplace_back("Value:RandRange", operand(field(m, "Source")));
                            continue;
                        }
                        if (op != "kMapOpAssign") {
                            if (r.audible) fail("field op " + op + " in a sound response, " + path);
                            continue;
                        }
                        r.fields.emplace_back(field(field(m, "Dest"), "Value").text, operand(field(m, "Source")));
                    }
                    if (type == "kWWise") {
                        std::string wt;
                        for (const auto& [dest, src] : r.fields)
                            if (dest == "WwiseType") wt = src.name;
                        if (wt.empty()) r.audible = false;  // kind 0: the WWise response's no-op 0x2d53110
                        else if (wt == "kSwitch") r.type = ConduitResponse::Type::Switch;
                        else if (wt == "kParameter") r.type = ConduitResponse::Type::Parameter;
                        else if (wt == "kState") r.type = ConduitResponse::Type::State;
                        else if (wt == "kTrigger") r.type = ConduitResponse::Type::Trigger;
                        else fail("WwiseType " + wt + " in " + path);
                    }
                    f.responses.push_back(std::move(r));
                }
                filters.push_back(std::move(f));
            }
        }
        conduits_.push_back(std::move(c));
    }
}

ConduitValue Conduits::resolve(const Operand& o, const ConduitEvent& e) const {
    switch (o.source) {
        case Operand::Source::Const: return ConduitValue::Str(o.name);
        case Operand::Source::Event: {
            const auto it = e.fields.find(o.name);
            return it == e.fields.end() ? ConduitValue::Num(0) : it->second;  // an unset field: its zero value
        }
        case Operand::Source::Other: return globals_(o.sourceType, o.name);
    }
    fail("operand");
}

bool Conduits::holds(const Selector& s, const ConduitEvent& e) const {
    const ConduitValue a = resolve(s.a, e), b = resolve(s.b, e);
    double x = 0, y = 0;
    const bool numbers = (a.kind == ConduitValue::Kind::Number || (a.kind == ConduitValue::Kind::Text && number(a.text, x))) &&
                         (b.kind == ConduitValue::Kind::Number || (b.kind == ConduitValue::Kind::Text && number(b.text, y)));
    if (numbers) {
        if (a.kind == ConduitValue::Kind::Number) x = a.number;
        if (b.kind == ConduitValue::Kind::Number) y = b.number;
        switch (s.op) {
            case Selector::Op::Eq: return x == y;
            case Selector::Op::Neq: return x != y;
            case Selector::Op::Gt: return x > y;
            case Selector::Op::Gte: return x >= y;
            case Selector::Op::Lt: return x < y;
            case Selector::Op::Lte: return x <= y;
            case Selector::Op::Mabf: return (uint64_t(x) & uint64_t(y)) != 0;
        }
    }
    // Text: an empty authored constant matches an unset field (number 0).
    const auto text = [](const ConduitValue& v) {
        return v.kind == ConduitValue::Kind::Number ? (v.number == 0 ? 0u : msm2::assets::NameHash(std::to_string(v.number)))
                                                    : textCrc(v);
    };
    const bool eq = text(a) == text(b);
    if (s.op == Selector::Op::Eq) return eq;
    if (s.op == Selector::Op::Neq) return !eq;
    fail("ordered comparison of text");
}

ConduitResponse Conduits::build(const Response& r, const ConduitEvent& e) const {
    ConduitResponse out{r.type};
    auto text = [&](const Operand& o) {
        const ConduitValue v = resolve(o, e);
        if (v.kind == ConduitValue::Kind::Crc) fail("response field from a string known only by its CRC: " + o.name);
        return v.kind == ConduitValue::Kind::Number ? std::to_string(v.number) : v.text;
    };
    auto id = [&](const Operand& o) { return uint32_t(std::stoul(text(o))); };
    for (const auto& [dest, src] : r.fields) {
        if (dest == "SoundEventId") out.id = id(src);
        else if (dest == "Material") out.material = text(src);
        else if (dest == "AttachLocator") out.locator = msm2::assets::NameHash(text(src));
        else if (dest == "WwiseActionId") out.id = id(src);
        else if (dest == "GroupId") out.group = id(src);
        else if (dest == "SwitchValue") out.id = WwiseId(text(src).c_str());  // the event's enum value name
        else if (dest == "Value" || dest == "Value:RandRange") {
            const ConduitValue v = resolve(src, e);
            double x = 0;
            if (v.kind == ConduitValue::Kind::Number) x = v.number;
            else if (!number(v.text, x)) fail("parameter value " + v.text);
            if (dest == "Value") out.value = float(x);
            else out.value = float(out.value + std::uniform_real_distribution<double>(0.0, 1.0)(rng_) * (x - out.value));
        }
    }
    if (r.type == ConduitResponse::Type::Sound && !out.locator) {
        const auto it = e.fields.find("EventLocatorHash");
        if (it != e.fields.end()) out.locator = uint32_t(it->second.number);
    }
    return out;
}

// MSM2's filter walk (0x29cd590, its bytecode interpreter): "Unresponded" is by kind of response. Each response kind (kSound, kWWise) that a filter answered with is
// taken off the kinds the later filters may use (v519 &= ~v517 when an Unresponded filter ends, v517 = the kinds responded: case 41 kWWise and 42 kSound), and a
// filter runs while one of its kinds is still allowed. So hero_aud_shared_spiderhero's HeroActiveFinisherCompleteEvent (a state only) does not hide the sound
// of hero_aud_shared's filter (Finisher_Stop, seen in the takes), and a visual-only filter does not end the walk (dev/rbaudio-1). Which responses of a later filter
// run when only some of its kinds are allowed is not read: the host runs those of the allowed kinds.
void Conduits::respond(const ConduitEvent& e, double now, std::vector<ConduitResponse>& out) {
    constexpr uint32_t kSound = 1, kWWise = 2;
    const auto kindOf = [](const Response& r) { return r.type == ConduitResponse::Type::Sound ? kSound : kWWise; };
    uint32_t allowed = kSound | kWWise;
    for (Conduit& c : conduits_) {
        const auto it = c.events.find(e.cls);
        if (it == c.events.end()) continue;
        for (Filter& f : it->second) {
            if (now - f.lastFired < f.cooldown) continue;
            uint32_t kinds = 0;
            for (const Response& r : f.responses)
                if (r.audible) kinds |= kindOf(r);
            if (!(kinds & allowed)) continue;
            bool pass = true;
            for (Selector& s : f.selectors) pass = pass && holds(s, e);
            if (!pass) continue;
            uint32_t used = 0;
            for (const Response& r : f.responses)
                if (r.audible && (kindOf(r) & allowed)) out.push_back(build(r, e)), used |= kindOf(r);
            // A filter with only visual responses (VFX, decals) answers nothing: it does not end the walk.
            if (used) f.lastFired = now;
            if (f.stopWhenResponded) allowed &= ~used;
            if (!allowed) return;
        }
    }
}

bool Conduits::handles(uint32_t cls) const {
    for (const Conduit& c : conduits_)
        if (c.events.count(cls)) return true;
    return false;
}

std::vector<uint32_t> Conduits::soundEvents() const {
    std::vector<uint32_t> v;
    for (const Conduit& c : conduits_)
        for (const auto& [cls, filters] : c.events)
            for (const Filter& f : filters)
                for (const Response& r : f.responses)
                    if (r.audible && r.type == ConduitResponse::Type::Sound)
                        for (const auto& [dest, src] : r.fields)
                            if (dest == "SoundEventId" && src.source == Operand::Source::Const) v.push_back(uint32_t(std::stoul(src.name)));
    return v;
}

std::unique_ptr<Conduits> HeroConduits(const msm2::assets::Archives& archives, std::function<std::string()> groundMaterial) {
    static const std::vector<std::string> kConduits = {
        "conduit/characters/hero/hero_aud_spider_pete/hero_aud_spiderPete.conduit",
        "conduit/characters/hero/hero_aud_shared_spiderhero/hero_aud_shared_spiderhero.conduit",
        "conduit/characters/hero/hero_aud_shared_generic/hero_aud_shared.conduit",
        "conduit/characters/hero/hero_spider_shared_i30/hero_i30_shared_traversal.conduit",
        "conduit/characters/hero/hero_Spider_Shared_i30/hero_i30_shared_combat.conduit",
        "conduit/characters/hero/hero_spider_shared_i30/hero_i30_shared_generic.conduit",
        "conduit/characters/hero/hero_negative_spider_man/hero_negative_spider_man.conduit",
        "conduit/characters/hero/hero_spider_miles_i30/hero_i30_spider_peter.conduit",
        "conduit/characters/hero/hero_aud_vanity_spim_default/hero_aud_vanity_spip_default.conduit",
    };
    return std::make_unique<Conduits>(archives, kConduits, [groundMaterial](const std::string& source, const std::string& name) {
        if (name == "kIsLocalHero" || name == "kIsHeroPeter") return ConduitValue::Num(1);
        if (name == "kWetHeight") return ConduitValue::Num(0);
        if (name.rfind("kIs", 0) == 0 || name.rfind("kDoes", 0) == 0) return ConduitValue::Num(0);  // Miles, MJ, black webs, ...
        if (name == "kMissionName" || name == "kObjectiveName" || name == "kAppearanceName") return ConduitValue::Str("");
        if (name == "kName" || name == "kHeroCharacterName") return ConduitValue::Str("Spider-Man");
        if (name == "kAssetName") return ConduitValue::Str("actors/hrm_bdy_firsthero/hero_spiderman.actor");
        if (name == "MoversGroundMaterial") return ConduitValue::Str(groundMaterial());
        throw std::runtime_error("Conduit: " + source + " " + name + " is not hosted");
    });
}

std::unique_ptr<Conduits> EnemyConduits(const msm2::assets::Archives& archives) {
    static const std::vector<std::string> kEnemyConduits = {
        "conduit/characters/enemy/enm_aud_vanity_hunter_default/enm_aud_vanity_hunter_default.conduit",
        "conduit/characters/enemy/enm_aud_thug_melee/enm_aud_shared.conduit",
        "conduit/characters/enemy/enm_I20_Thug_Combat/enm_I20_Thug_Combat.conduit",
    };
    return std::make_unique<Conduits>(archives, kEnemyConduits, [](const std::string& source, const std::string& name) {
        if (name == "kAssetName") return ConduitValue::Str(kEnemyConduitsActor);
        if (name == "kHeroCharacterName") return ConduitValue::Str("Spider-Man");
        if (name.rfind("kIs", 0) == 0 || name.rfind("kDoes", 0) == 0 || name.rfind("kHas", 0) == 0) return ConduitValue::Num(0);
        throw std::runtime_error("enemy Conduit: " + source + " " + name + " is not hosted");
    });
}

std::unique_ptr<Conduits> ShotConduits(const msm2::assets::Archives& archives) {
    const msm2::weapon::WebShooterConfig cfg = msm2::weapon::LoadWebShooterConfig(archives);
    if (cfg.shots.empty() || cfg.shots[0].shotAsset.empty()) throw std::runtime_error("the web shooter's config names no shot actor");
    std::vector<std::string> paths;
    const msm2::assets::ConfigNode component = msm2::assets::ActorComponent(archives, cfg.shots[0].shotAsset, "ConduitComponent");
    for (const msm2::assets::ConfigNode& m : component.at("Mappings").items) paths.push_back(m.text);
    return std::make_unique<Conduits>(archives, paths, [](const std::string& source, const std::string& name) {
        if (name.rfind("kIs", 0) == 0 || name.rfind("kDoes", 0) == 0) return ConduitValue::Num(0);  // not Mary Jane, not the black webs
        throw std::runtime_error("shot Conduit: " + source + " " + name + " is not hosted");
    });
}

}  // namespace msm2host
