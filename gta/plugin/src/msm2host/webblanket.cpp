#include "webblanket.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

#include "actor_events.h"
#include "cineweb.h"
#include "msm2/animgraph.h"
#include "msm2/status_config.h"
#include "msm2/web_blanket.h"

namespace msm2host {

namespace as = msm2::assets;

namespace {

constexpr uint32_t kWebBlanketActivateEvent = 0xa1b36bc4, kWebBlanketSpawnedEvent = 0x6b24f1f6;
// 0x16cd110's actor for Coverage 0.
constexpr const char* kBlanketActor = "visualeffect/characters/enemy/enm_webblanket_attachedtowall_rigged/enm_webblanket_attachedtowall_rigged.actor";
// The material's slot of the shape texture (webblanket_fullshape_02.texture: the net is its green channel), by the slot's name hash.
constexpr uint32_t kShapeSlot = 0xabdad780;
constexpr uint32_t kBc1 = 71;  // DXGI_FORMAT_BC1_UNORM
constexpr uint32_t kMaskSize = 512;
constexpr int kGrid = 6;  // the model's joints r1_c1 .. r6_c6
// OURS (header): the victim's body as spheres along his bones; a lift of each joint along its own up against GTA's depth fighting (a joint that a
// near-level ray laid on the ground is the nudge along that ray, a millimetre, over it).
constexpr float kTorso = 0.17f, kLimb = 0.09f, kLift = 0.02f;
constexpr Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
// The GTA peds as MSM2's enemy (hero_audio.h): the unarmed Kraven hunter, whose status effects config names the web shell.
constexpr const char* kEnemyActor = "characters/enemy/enm_kraven_unarmed/actors/enm_kraven_melee.actor";
// OURS (shell()): the shell a little wider than the body, how many peds wear one, its pieces per triangle side (8,934 triangles of 1 to 2 cm, drawn whole).
constexpr float kShellLoose = 1.08f;
// OURS (wear()): the torso's front-to-back axis scaled further, so that its front pieces lie outside a GTA ped's chest (GTA's chest bone is behind the surface by more than
// the model's does: w12a's frames had the arms webbed and the torso's pieces inside the shirt).
constexpr float kShellDepth = 1.45f;
constexpr size_t kMostShells = 3;
constexpr int kShellCut = 1;
// OURS (floor()): a ped webbed in the open lies when his chest is this near the ground under it; the blanket comes then, or after the wait.
constexpr float kProneHeight = 0.5f, kProneWait = 2.0f;
// OURS (frame(), shell()): the shell's build-up, read off dev/webwall-1's footage (webblanket.h): the share of its pieces drawn at the first hit, the ceiling it
// grows towards after the first, second and later hits, its time constant in seconds, and the least a later hit lifts it to (a share of the ceiling before).
constexpr float kPatchStart = 0.05f, kPatchGrow = 1.3f, kPatchPower = 1.3f;  // the patch's radius in metres: kPatchStart + kPatchGrow * grow ^ kPatchPower
constexpr float kGrowFirst = 0.2f, kGrowTau = 0.15f, kGrowBump = 0.8f;
constexpr float kGrowCeiling[3] = {0.6f, 0.92f, 1.0f};
// OURS (frame()): how long a shell waits for the web status to take its hit.
constexpr float kShellTake = 0.1f;
// OURS (start()): how far from the victim's centre his surface entity is looked for.
constexpr float kSurfaceReach = 1.5f;

// WebBlanketPrius, with the defaults of its init 0x1c6ba80 (the pairing of the values with the fields is Hex-Rays' order of the stores).
struct Prius {
    float idealLength = 1.5f, jointSkew = 1.2f, outerJointNudge = 0.02f, centerJointNudge = 0.15f, dissolveTime = 0.5f, collisionRadius = 0.2f, maxLineCheckLength = 5.0f,
          maxDistFromIdealInitial = 2.0f, maxDistFromIdealStretch = 3.0f;
    std::string centerJoint = "chest";
    struct Hint {
        uint32_t name;
        float nudge;
    };
    std::vector<Hint> hints;
};

// The green channel of a BC1 texture's mip of `size` texels a side.
WebBlanketMask ShapeMask(const as::Texture& t, uint32_t size) {
    if (t.dxgiFormat != kBc1 || t.width != t.height) throw std::runtime_error("web blanket: the shape texture is not a square BC1 texture");
    size_t at = 0;
    uint32_t w = t.width;
    for (uint32_t mip = 0; w > size && mip + 1 < t.mips; ++mip, w /= 2) at += size_t(w / 4) * (w / 4) * 8;
    const uint32_t blocks = w / 4;
    if (at + size_t(blocks) * blocks * 8 > t.data.size()) throw std::runtime_error("web blanket: the shape texture's mip is cut short");
    WebBlanketMask m;
    m.size = w;
    m.cover.resize(size_t(w) * w);
    for (uint32_t by = 0; by < blocks; ++by) {
        for (uint32_t bx = 0; bx < blocks; ++bx) {
            const uint8_t* b = t.data.data() + at + (size_t(by) * blocks + bx) * 8;
            const uint16_t c0 = uint16_t(b[0] | b[1] << 8), c1 = uint16_t(b[2] | b[3] << 8);
            const int g0 = ((c0 >> 5) & 63) * 255 / 63, g1 = ((c1 >> 5) & 63) * 255 / 63;
            const int g[4] = {g0, g1, c0 > c1 ? (2 * g0 + g1) / 3 : (g0 + g1) / 2, c0 > c1 ? (g0 + 2 * g1) / 3 : 0};
            uint32_t bits;
            std::memcpy(&bits, b + 4, 4);
            for (uint32_t i = 0; i < 16; ++i) m.cover[size_t(by * 4 + i / 4) * w + bx * 4 + i % 4] = uint8_t(g[(bits >> (2 * i)) & 3]);
        }
    }
    return m;
}

// The blanket actor of the install: its model, Prius and shape mask, and the grid's joints.
struct Blanket {
    as::Model model;
    Prius prius;
    WebBlanketMask mask;
    size_t grid[kGrid][kGrid];  // [row][column] -> joint
    Vec3 bind[kGrid][kGrid];    // the joints' bind positions on the 1 m sheet
    std::vector<Mat4> bindModel;  // every joint's bind model matrix (the inverse of the model's inverse bind)

    explicit Blanket(const as::Archives& archives) : model(as::LoadModel(archives, as::ActorModel(archives, kBlanketActor))) {
        const as::ConfigNode p = as::ActorComponent(archives, kBlanketActor, "WebBlanket");
        const auto number = [&](const char* name, float* out) {
            if (const as::ConfigNode* f = p.find(name); f && f->kind == as::ConfigNode::Kind::Number) *out = f->f32();
        };
        number("IdealLength", &prius.idealLength);
        number("JointSkew", &prius.jointSkew);
        number("OuterJointNudge", &prius.outerJointNudge);
        number("CenterJointNudge", &prius.centerJointNudge);
        number("DissolveTime", &prius.dissolveTime);
        number("CollisionRadius", &prius.collisionRadius);
        number("MaxLineCheckLength", &prius.maxLineCheckLength);
        number("MaxDistFromIdealInitial", &prius.maxDistFromIdealInitial);
        number("MaxDistFromIdealStretch", &prius.maxDistFromIdealStretch);
        if (const as::ConfigNode* c = p.find("CenterJointName"); c && c->kind == as::ConfigNode::Kind::String && !c->text.empty()) prius.centerJoint = c->text;
        if (const as::ConfigNode* list = p.find("JointHints"); list && list->kind == as::ConfigNode::Kind::Array)
            for (const as::ConfigNode& h : list->items)
                if (const as::ConfigNode* n = h.find("JointOrLocatorName"); n && n->kind == as::ConfigNode::Kind::String) {
                    // CollisionNudge: -1 (the joint's own nudge, 0x16ced50 cfc40) when the hint has none.
                    const as::ConfigNode* nudge = h.find("CollisionNudge");
                    prius.hints.push_back({as::NameHash(n->text), nudge && nudge->kind == as::ConfigNode::Kind::Number ? nudge->f32() : -1.0f});
                }
        bool found[kGrid][kGrid] = {};
        bindModel.resize(model.joints.size());
        for (size_t i = 0; i < model.joints.size(); ++i) {
            Mat4 inverse;
            std::memcpy(&inverse, model.joints[i].inverseBind.data(), sizeof inverse);
            bindModel[i] = msm2::InverseAffine(inverse);
            int r = 0, c = 0;
            if (std::sscanf(model.joints[i].name.c_str(), "r%d_c%d", &r, &c) != 2 || r < 1 || r > kGrid || c < 1 || c > kGrid) continue;
            grid[r - 1][c - 1] = i;
            bind[r - 1][c - 1] = {bindModel[i].r[3].x, bindModel[i].r[3].y, bindModel[i].r[3].z};
            found[r - 1][c - 1] = true;
        }
        for (const auto& row : found)
            for (const bool f : row)
                if (!f) throw std::runtime_error("web blanket: the model lacks a joint of its 6 x 6 grid");
        const as::Material material = as::LoadMaterial(archives, model.materials.at(model.meshes.at(0).material));
        const auto slot = std::find_if(material.slots.begin(), material.slots.end(), [](const as::Material::Slot& s) { return s.nameHash == kShapeSlot; });
        if (slot == material.slots.end()) throw std::runtime_error("web blanket: the material has no shape texture slot");
        mask = ShapeMask(as::LoadTexture(archives, slot->texture), kMaskSize);
    }
};

Vec3 Add(const Vec3& a, const Vec3& b, float k) { return {a.x + b.x * k, a.y + b.y * k, a.z + b.z * k}; }

// A torso's frame from four places: rows across the shoulders, up the spine, the third; at the chest. False when they do not span one.
bool TorsoFrame(const Vec3& chest, const Vec3& spineB, const Vec3& left, const Vec3& right, Mat4* frame, float* width) {
    Vec3 up{chest.x - spineB.x, chest.y - spineB.y, chest.z - spineB.z}, side{right.x - left.x, right.y - left.y, right.z - left.z};
    const float ul = std::sqrt(up.x * up.x + up.y * up.y + up.z * up.z);
    *width = std::sqrt(side.x * side.x + side.y * side.y + side.z * side.z);
    if (ul < 1e-4f || *width < 1e-4f) return false;
    up = {up.x / ul, up.y / ul, up.z / ul};
    const float along = side.x * up.x + side.y * up.y + side.z * up.z;
    side = Add(side, up, -along);
    const float sl = std::sqrt(side.x * side.x + side.y * side.y + side.z * side.z);
    if (sl < 1e-4f) return false;
    side = {side.x / sl, side.y / sl, side.z / sl};
    const Vec3 third{side.y * up.z - side.z * up.y, side.z * up.x - side.x * up.z, side.x * up.y - side.y * up.x};
    *frame = Mat4{{{side.x, side.y, side.z, 0}, {up.x, up.y, up.z, 0}, {third.x, third.y, third.z, 0}, {chest.x, chest.y, chest.z, 1}}};
    return true;
}

// The web shell of the install (shell()): the model the enemy's status effects config names (InitialShell when it has one, else FullShell: the tracker's
// choice at the first add, 0x16e5d60), its shape mask, its torso's frame in the bind pose and its joints by the limb they go with.
struct Shell {
    as::Model model;
    WebBlanketMask mask;
    std::vector<Mat4> bindModel;
    Mat4 fromBind;       // the inverse of the bind pose's torso frame
    float width = 0.0f;  // the bind pose's shoulder width
    // The limbs: upper arm, forearm, thigh, shin on each side. A limb's joints turn about its first joint so that it points to its end joint.
    struct Limb {
        const char* from;     // the joint the limb turns about, and GTA's bone of it ("igLoc_" + from)
        const char* to;       // the joint it points to
        const char* toBone;   // GTA's bone of that
        Vec3 a{}, b{};        // their bind places
        bool there = false;
    };
    Limb limbs[8] = {{"LF_uparm", "LF_loarm", "igLoc_LF_loarm"}, {"LF_loarm", "LF_wrist", "igLoc_LF_Hand_Center"}, {"RT_uparm", "RT_loarm", "igLoc_RT_loarm"},
                     {"RT_loarm", "RT_wrist", "igLoc_RT_Hand_Center"}, {"LF_upleg", "LF_loleg", "igLoc_LF_loleg"}, {"LF_loleg", "LF_foot", "igLoc_LF_foot"},
                     {"RT_upleg", "RT_loleg", "igLoc_RT_loleg"}, {"RT_loleg", "RT_foot", "igLoc_RT_foot"}};
    std::vector<int8_t> limbOf;  // per joint: its limb, -1 for the torso's

    static std::string modelOf(const as::Archives& archives) {
        const as::Config config = as::LoadConfig(archives, msm2::status::StatusEffectsConfigOf(archives, kEnemyActor));
        const as::ConfigNode* n = config.content.find("InitialShell");
        if (!n || n->text.empty()) n = config.content.find("FullShell");
        if (!n || n->text.empty()) throw std::runtime_error("web shell: the enemy's status effects config names no shell");
        return n->text.ends_with(".actor") ? as::ActorModel(archives, n->text) : n->text;
    }
    // The limb a joint goes with, by its name: the limb's own joint and its twist joints; a forearm takes the hand, a shin the foot.
    static int limbOfName(const std::string& name) {
        const int side = name.starts_with("LF_") ? 0 : name.starts_with("RT_") ? 1 : -1;
        if (side < 0) return -1;
        const std::string rest = name.substr(3);
        if (rest.starts_with("uparm")) return side * 2;
        if (rest.starts_with("loarm") || rest.starts_with("wrist") || rest.starts_with("finger") || rest.starts_with("thumb") || rest.starts_with("gunAttach")) return side * 2 + 1;
        if (rest.starts_with("upleg")) return 4 + side * 2;
        if (rest.starts_with("loleg") || rest.starts_with("foot") || rest.starts_with("ball")) return 5 + side * 2;
        return -1;
    }
    explicit Shell(const as::Archives& archives) : model(as::LoadModel(archives, modelOf(archives))) {
        bindModel.resize(model.joints.size());
        limbOf.resize(model.joints.size());
        Vec3 at[4];
        bool found[4] = {};
        const char* names[4] = {"chest", "spine_B", "LF_uparm", "RT_uparm"};
        std::vector<bool> ends(std::size(limbs), false), starts(std::size(limbs), false);
        for (size_t i = 0; i < model.joints.size(); ++i) {
            Mat4 inverse;
            std::memcpy(&inverse, model.joints[i].inverseBind.data(), sizeof inverse);
            bindModel[i] = msm2::InverseAffine(inverse);
            const Vec3 place{bindModel[i].r[3].x, bindModel[i].r[3].y, bindModel[i].r[3].z};
            const std::string& name = model.joints[i].name;
            limbOf[i] = int8_t(limbOfName(name));
            for (int k = 0; k < 4; ++k)
                if (name == names[k]) at[k] = place, found[k] = true;
            for (size_t l = 0; l < std::size(limbs); ++l) {
                if (name == limbs[l].from) limbs[l].a = place, starts[l] = true;
                if (name == limbs[l].to) limbs[l].b = place, ends[l] = true;
            }
        }
        for (size_t l = 0; l < std::size(limbs); ++l) limbs[l].there = starts[l] && ends[l];
        Mat4 frame;
        if (!found[0] || !found[1] || !found[2] || !found[3] || !TorsoFrame(at[0], at[1], at[2], at[3], &frame, &width)) throw std::runtime_error("web shell: the model has no torso");
        fromBind = msm2::InverseAffine(frame);
        const as::Material material = as::LoadMaterial(archives, model.materials.at(model.meshes.at(0).material));
        const auto slot = std::find_if(material.slots.begin(), material.slots.end(), [](const as::Material::Slot& s) { return s.nameHash == kShapeSlot; });
        if (slot == material.slots.end()) throw std::runtime_error("web shell: the material has no shape texture slot");
        mask = ShapeMask(as::LoadTexture(archives, slot->texture), kMaskSize);
    }
};

}  // namespace

float WebBlanketMask::at(float u, float v, float reach) const {
    if (size == 0) return 0.0f;
    const auto texel = [&](float x) { return std::min(int(size) - 1, std::max(0, int(x * float(size)))); };
    const int x0 = texel(u - reach), x1 = texel(u + reach), y0 = texel(v - reach), y1 = texel(v + reach);
    uint32_t sum = 0;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) sum += cover[size_t(y) * size + size_t(x)];
    return float(sum) / (255.0f * float((x1 - x0 + 1) * (y1 - y0 + 1)));
}

std::vector<WebBlanketEvent> WebBlanketEventsOf(std::span<const uint8_t> clipAsset) {
    const as::Dat1 dat(clipAsset);
    const float duration = as::ClipDuration(dat);
    std::vector<WebBlanketEvent> out;
    for (const as::AnimEvent& a : as::ClipEvents(dat)) {
        if (a.type != kWebBlanketActivateEvent) continue;
        WebBlanketEvent e;
        e.time = float(a.time) / 65535.0f * duration;
        // The four stealth kills' events have no payload: Coverage 0, no SpawnJoint or CenteredJoint, SpawnOrientationType 0.
        if (a.payload.kind == as::ConfigNode::Kind::Object)
            for (const char* field : {"Coverage", "SpawnJoint", "CenteredJoint"})
                if (const as::ConfigNode* f = a.payload.find(field); f && (f->kind == as::ConfigNode::Kind::Number ? f->number != 0.0 : !f->text.empty())) e.hosted = false;
        out.push_back(e);
    }
    return out;
}

struct HostWebBlankets::Impl {
    // OURS (header): the victim's body for the joints' rays, spheres along his bones (GTA's bones by MSM2's locator names, World::pedBone).
    struct Ball {
        Vec3 at;
        float radius;
    };
    static std::vector<Ball> body(int ped, WebBlanketWorld& world) {
        static const struct {
            const char* from;
            const char* to;
            float radius;
        } bones[] = {{"igLoc_head", "igLoc_neck", 0.12f},          {"igLoc_neck", "igLoc_chest", kTorso},          {"igLoc_chest", "igLoc_spine", kTorso},
                     {"igLoc_spine", "igLoc_spine_B", kTorso},     {"igLoc_LF_uparm", "igLoc_LF_Hand_Center", kLimb}, {"igLoc_RT_uparm", "igLoc_RT_Hand_Center", kLimb},
                     {"igLoc_spine_B", "igLoc_LF_foot", kLimb},    {"igLoc_spine_B", "igLoc_RT_loleg", kLimb},     {"igLoc_RT_loleg", "igLoc_RT_foot", kLimb}};
        std::vector<Ball> balls;
        for (const auto& b : bones) {
            Vec3 a, c;
            if (!world.bone(ped, as::NameHash(b.from), &a) || !world.bone(ped, as::NameHash(b.to), &c)) continue;
            // A fixed count per bone, so that a sphere keeps its index (the blanket's joints lie on spheres by index) while the body moves.
            const int n = b.radius == kLimb ? 6 : b.radius == kTorso ? 2 : 1;
            for (int i = 0; i <= n; ++i) balls.push_back({Add(a, {c.x - a.x, c.y - a.y, c.z - a.z}, float(i) / float(n)), b.radius});
        }
        return balls;
    }

    // The victim's handle for the component (any hit of his body is on entity kVictim, joint = the body's sphere); any other entity is the scene's
    // own handle of a moving thing (WebBlanketWorld::ray, entity).
    static constexpr uint32_t kVictim = 0xffffffffu;
    struct Live {
        int ped;
        Vec3 normal;     // a wall blanket's direction (component +0x164): towards the eye
        bool wall;       // a web-to-wall blanket (BotStateWallStuck's)
        float fade = -1.0f;  // seconds of the dissolve left, negative while whole
        std::vector<Mat4> joints;
        Vec3 bound{};        // the pose's bounds' centre in the frame's space (crowd())
        std::unique_ptr<msm2::blanket::Blanket> state;       // the component
        std::vector<msm2::blanket::Hit> hits[msm2::blanket::kJoints + 1];  // the sweeps' answers (the last: the centre's), collected at the next update as the original's asynchronous queries are
    };
    // The world as the component asks it. OURS: the victim's body is spheres along GTA's bones (body()), each a "joint" of his with only a place, and the
    // world answers a ray (World::ray) where the original sweeps a sphere of CollisionRadius; peds other than the victim and the attacker are not hit. A
    // hit on a moving thing (a vehicle) is on that entity, without a joint: the joint lies in its space and goes with it (0x16ced50).
    struct Env final : msm2::blanket::Env {
        WebBlanketWorld& world;
        Live& l;
        const std::vector<Ball>& balls;
        Env(WebBlanketWorld& w, Live& live, const std::vector<Ball>& b) : world(w), l(live), balls(b) {}
        bool entity(uint32_t id, Mat4* object) override {
            if (id != kVictim) return world.entity(int(id), object);
            *object = kIdentity;  // the victim is there: step() has his centre
            return true;
        }
        bool joint(uint32_t id, int32_t joint, Mat4* model) override {
            if (id != kVictim || joint < 0 || size_t(joint) >= balls.size()) return false;
            *model = kIdentity;
            model->r[3] = {balls[size_t(joint)].at.x, balls[size_t(joint)].at.y, balls[size_t(joint)].at.z, 1.0f};
            return true;
        }
        uint32_t sweep(int index, const Vec3& from, const Vec3& to, float radius) override {
            std::vector<msm2::blanket::Hit>& out = l.hits[index];
            out.clear();
            Vec3 ray{to.x - from.x, to.y - from.y, to.z - from.z};
            const float length = std::sqrt(ray.x * ray.x + ray.y * ray.y + ray.z * ray.z);
            if (length < 1e-6f) return 0;
            ray = {ray.x / length, ray.y / length, ray.z / length};
            float best = length;
            msm2::blanket::Hit hit;
            bool any = false;
            int thing = 0;
            if (Vec3 at, n; world.ray(from, to, &at, &n, &thing)) {
                best = (at.x - from.x) * ray.x + (at.y - from.y) * ray.y + (at.z - from.z) * ray.z;
                hit.point = at, hit.normal = n, hit.entity = uint32_t(thing), any = true;
            }
            // The body: the sphere swept along the ray against each of the body's; the point is where they touch.
            for (size_t i = 0; i < balls.size(); ++i) {
                const Ball& ball = balls[i];
                const Vec3 d{ball.at.x - from.x, ball.at.y - from.y, ball.at.z - from.z};
                const float mid = d.x * ray.x + d.y * ray.y + d.z * ray.z, reach = ball.radius + radius;
                const float off2 = d.x * d.x + d.y * d.y + d.z * d.z - mid * mid;
                if (off2 >= reach * reach) continue;
                const float t = mid - std::sqrt(reach * reach - off2);
                if (t < 0.0f || t >= best) continue;
                const Vec3 swept = Add(from, ray, t);
                const Vec3 out3{(swept.x - ball.at.x) / reach, (swept.y - ball.at.y) / reach, (swept.z - ball.at.z) / reach};
                best = t, any = true;
                hit.normal = out3, hit.point = Add(ball.at, out3, ball.radius), hit.entity = kVictim, hit.character = true, hit.joint = int32_t(i);
                hit.local = {out3.x * ball.radius, out3.y * ball.radius, out3.z * ball.radius};
            }
            if (any) out.push_back(hit);
            return 0;
        }
        std::span<const msm2::blanket::Hit> hits(int index) override { return l.hits[index]; }
        bool centre(msm2::blanket::Hit* first) override {
            if (l.hits[msm2::blanket::kJoints].empty()) return false;
            *first = l.hits[msm2::blanket::kJoints].front();
            return true;
        }
    };
    const as::Archives* archives;
    std::vector<std::vector<uint8_t>> animsets;  // the enemy's, read on first use
    std::unique_ptr<Blanket> blanket;
    bool failed = false;
    uint32_t guestClass = 0;
    int ped = 0;
    std::vector<WebBlanketEvent> events;
    std::vector<bool> fired;
    float last = 0.0f;
    std::vector<Live> lives;
    struct Waiting {
        int ped;
        float waited;
    };
    std::vector<Waiting> waiting;  // floor(): peds webbed in the open, not yet down
    std::unique_ptr<Shell> shell;
    bool shellFailed = false;
    struct Worn {
        int ped;
        float fade = -1.0f;  // as Live's
        std::vector<Mat4> joints;
        Vec3 centre{};        // the first hit's point now
        float waited = 0.0f;  // seconds since the hit while the web status has not yet taken it
        bool taken = false;   // the status has had the hit's build-up
        Vec3 hit{};           // the first hit's point (MSM2 world) until it is placed in the torso's frame, then that place (hitLocal)
        bool placed = false;
        int hits = 1;         // the web shots that hit him since the shell began
        float grow = kGrowFirst;  // the share of the shell's pieces drawn
    };
    std::vector<Worn> worn;  // shell(): the peds with an impact web

    // The shell's joints on the ped: the torso's go rigidly from the bind's torso frame to the ped's; a limb's joints (where GTA has both its bones)
    // are turned on from there about the limb's first joint, so that the limb points from the one bone to the other. False when the ped or a torso
    // bone is gone.
    bool wear(Worn& w, WebBlanketWorld& world) {
        Vec3 chest, spineB, left, right;
        Mat4 frame;
        float width;
        if (!world.actor(w.ped, nullptr) || !world.bone(w.ped, as::NameHash("igLoc_chest"), &chest) || !world.bone(w.ped, as::NameHash("igLoc_spine_B"), &spineB) ||
            !world.bone(w.ped, as::NameHash("igLoc_LF_uparm"), &left) || !world.bone(w.ped, as::NameHash("igLoc_RT_uparm"), &right) ||
            !TorsoFrame(chest, spineB, left, right, &frame, &width))
            return false;
        const float scale = std::clamp(width / shell->width, 0.8f, 1.3f) * kShellLoose;
        for (int r = 0; r < 3; ++r) {
            const float k = scale * (r == 2 ? kShellDepth : 1.0f);
            frame.r[r] = {frame.r[r].x * k, frame.r[r].y * k, frame.r[r].z * k, 0.0f};
        }
        const Mat4 torso = msm2::Mul(shell->fromBind, frame);
        Mat4 limb[8];
        bool turned[8] = {};
        for (size_t l = 0; l < std::size(shell->limbs); ++l) {
            const Shell::Limb& b = shell->limbs[l];
            Vec3 from, to;
            if (!b.there || !world.bone(w.ped, as::NameHash(std::string("igLoc_") + b.from), &from) || !world.bone(w.ped, as::NameHash(b.toBone), &to)) continue;
            // The bind's direction through the torso's placement, and the ped's.
            const auto through = [&](const Vec3& p) {
                return Vec3{p.x * torso.r[0].x + p.y * torso.r[1].x + p.z * torso.r[2].x, p.x * torso.r[0].y + p.y * torso.r[1].y + p.z * torso.r[2].y,
                            p.x * torso.r[0].z + p.y * torso.r[1].z + p.z * torso.r[2].z};
            };
            Vec3 d0 = through({b.b.x - b.a.x, b.b.y - b.a.y, b.b.z - b.a.z}), d1{to.x - from.x, to.y - from.y, to.z - from.z};
            const float l0 = std::sqrt(d0.x * d0.x + d0.y * d0.y + d0.z * d0.z), l1 = std::sqrt(d1.x * d1.x + d1.y * d1.y + d1.z * d1.z);
            if (l0 < 1e-4f || l1 < 1e-4f) continue;
            d0 = {d0.x / l0, d0.y / l0, d0.z / l0}, d1 = {d1.x / l1, d1.y / l1, d1.z / l1};
            // The turn from d0 to d1 about their cross (Rodrigues), as rows.
            const Vec3 axis{d0.y * d1.z - d0.z * d1.y, d0.z * d1.x - d0.x * d1.z, d0.x * d1.y - d0.y * d1.x};
            const float c = d0.x * d1.x + d0.y * d1.y + d0.z * d1.z, k = c > -0.9999f ? 1.0f / (1.0f + c) : 0.0f;
            const Mat4 turn{{{c + k * axis.x * axis.x, k * axis.x * axis.y + axis.z, k * axis.x * axis.z - axis.y, 0},
                             {k * axis.x * axis.y - axis.z, c + k * axis.y * axis.y, k * axis.y * axis.z + axis.x, 0},
                             {k * axis.x * axis.z + axis.y, k * axis.y * axis.z - axis.x, c + k * axis.z * axis.z, 0},
                             {0, 0, 0, 1}}};
            Mat4 m = msm2::Mul(torso, turn);
            // About the limb's first joint: its bind place goes to the ped's bone.
            const Vec3 a = through(b.a);
            const Vec3 at{a.x * turn.r[0].x + a.y * turn.r[1].x + a.z * turn.r[2].x, a.x * turn.r[0].y + a.y * turn.r[1].y + a.z * turn.r[2].y,
                          a.x * turn.r[0].z + a.y * turn.r[1].z + a.z * turn.r[2].z};
            m.r[3] = {from.x - at.x, from.y - at.y, from.z - at.z, 1.0f};
            limb[l] = m, turned[l] = true;
        }
        // The first hit's point goes into the torso's frame at the first frame and with it afterwards.
        const auto through = [](const Vec3& p, const Mat4& m) {
            return Vec3{p.x * m.r[0].x + p.y * m.r[1].x + p.z * m.r[2].x + m.r[3].x, p.x * m.r[0].y + p.y * m.r[1].y + p.z * m.r[2].y + m.r[3].y,
                        p.x * m.r[0].z + p.y * m.r[1].z + p.z * m.r[2].z + m.r[3].z};
        };
        if (!w.placed) w.hit = through(w.hit, msm2::InverseAffine(frame)), w.placed = true;
        w.centre = through(w.hit, frame);
        w.joints.resize(shell->bindModel.size());
        for (size_t i = 0; i < w.joints.size(); ++i) {
            const int l = shell->limbOf[i];
            w.joints[i] = msm2::Mul(shell->bindModel[i], l >= 0 && turned[l] ? limb[l] : torso);
        }
        return true;
    }
    std::vector<WebBlanketSheet> sheets;
    uint32_t skipped = 0;

    // The events of the guest class's clip in the enemy's animsets (the GTA peds' MSM2 enemy, the hunter).
    std::vector<WebBlanketEvent> eventsOf(uint32_t cls) {
        if (animsets.empty())
            for (const std::string& path : msm2::animgraph::Animsets(*archives, "hunter")) animsets.push_back(archives->Extract(path));
        for (const std::vector<uint8_t>& set : animsets) {
            const uint32_t key = AnimsetClassClip(set, cls);
            if (key == 0) continue;
            for (const std::vector<uint8_t>& holder : animsets)
                if (const uint64_t asset = AnimsetClipAsset(holder, key)) return WebBlanketEventsOf(archives->Extract(asset));
        }
        return {};
    }

    Blanket* model() {
        if (!blanket && !failed) {
            try {
                blanket = std::make_unique<Blanket>(*archives);
            } catch (const std::exception& e) {
                std::fprintf(stderr, "web blanket: %s\n", e.what());
                failed = true;
            }
        }
        return blanket.get();
    }

    // The victim's centre: the Prius' centre joint on GTA's bones (the component's own lookup is of MSM2's model), else a metre over his origin.
    bool centreOf(const Live& l, WebBlanketWorld& world, Vec3* centre, Mat4* actor) {
        const Prius& p = blanket->prius;
        if (!world.actor(l.ped, actor)) return false;
        *centre = {actor->r[3].x, actor->r[3].y + 1.0f, actor->r[3].z};
        if (!world.bone(l.ped, as::NameHash(p.centerJoint), centre)) world.bone(l.ped, as::NameHash("igLoc_" + p.centerJoint), centre);
        return true;
    }

    // The blanket's component set up over the victim (0x16ca2e0's values, 0x3ee560's spawn point and direction, msm2::blanket::Setup). False when the
    // victim is gone.
    bool start(Live& l, const Vec3& attacker, WebBlanketWorld& world) {
        const Prius& p = blanket->prius;
        Mat4 actor;
        Vec3 centre;
        if (!centreOf(l, world, &centre, &actor)) return false;
        l.state = std::make_unique<msm2::blanket::Blanket>();
        msm2::blanket::Blanket& s = *l.state;
        s.victim = kVictim;
        // The surface entity. MSM2: the victim's moving surface (0x16cd010 / 0x16cd0a0 -> 0x35357e0), or the wall BotStateWallStuck names. OURS: the
        // moving thing a ray from his centre meets within kSurfaceReach, against the wall's normal for a wall's blanket, else down.
        const Vec3 towards = l.wall ? Vec3{-l.normal.x, -l.normal.y, -l.normal.z} : Vec3{0.0f, -1.0f, 0.0f};
        int thing = 0;
        if (Vec3 at, n; world.ray(centre, Add(centre, towards, kSurfaceReach), &at, &n, &thing) && thing != 0) s.surface = uint32_t(thing);
        s.scale = {1.0f, 1.0f, 1.0f};
        // 0x3ee560: the spawn point is one metre from the victim towards the attacker (along x when they coincide).
        Vec3 to{attacker.x - centre.x, attacker.y - centre.y, attacker.z - centre.z};
        const float away = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
        s.spawn = away * away < 1e-15f ? Add(centre, {1.0f, 0.0f, 0.0f}, 1.0f) : Add(centre, to, 1.0f / away);
        // 0x3ee560, SpawnOrientationType 0: the direction is the bot's forward, his object's third row over its scale. A wall's blanket has the wall's
        // normal (BotStateWallStuck's +0x1a0).
        const Vec3 forward{actor.r[2].x, actor.r[2].y, actor.r[2].z};
        const float scale = std::sqrt(forward.x * forward.x + forward.y * forward.y + forward.z * forward.z);
        s.direction = l.wall ? l.normal : scale > 0.0f ? Vec3{forward.x / scale, forward.y / scale, forward.z / scale} : Vec3{};
        // 0x16ca2e0: the Prius' values and the timers; the first ray's lead for Coverage 0.
        s.idealLength = p.idealLength, s.jointSkew = p.jointSkew, s.centerNudge = p.centerJointNudge, s.outerNudge = p.outerJointNudge;
        s.maxLineCheck = p.maxLineCheckLength, s.maxInitial = p.maxDistFromIdealInitial, s.maxStretch = p.maxDistFromIdealStretch;
        s.radius = std::max(p.collisionRadius, 0.0f), s.lead = 1.0f, s.dissolve = -1.0f, s.dissolveTime = p.dissolveTime;
        s.reissue = 0.25f, s.follow = 0.25f, s.retry = 0.175f;
        s.time = clock;
        msm2::blanket::SetupIn in;
        in.point = centre;
        // The Prius' hints the victim has (0x16cdc90 asks his model; here GTA's bones by MSM2's names).
        std::vector<msm2::blanket::PriusHint> hints;
        for (const Prius::Hint& h : p.hints)
            if (Vec3 at; world.bone(l.ped, h.name, &at)) hints.push_back({h.name, h.nudge, true, false});
        in.object = true, in.hints = hints;
        Mat4 surface;
        if (s.surface && world.entity(int(s.surface), &surface)) in.surface = &surface;
        msm2::blanket::Setup(s, in);
        s.actor = s.frame;
        // The victim's Conduits answer the blanket's start (actor_events.h): WebBlanketActivateEvent (the clip event this blanket was started by or its wall's) with
        // Play_WPN_Web_FullWrap and WPN_gdgt_webShooter_bullet_impact, WebBlanketSpawnedEvent (the component's creation, 0x16cdc20) with Play_WPN_Web_FullWrap.
        sendEnemyActorEvent(l.ped, centre.x, centre.y, centre.z, kWebBlanketActivateEvent);
        sendEnemyActorEvent(l.ped, centre.x, centre.y, centre.z, kWebBlanketSpawnedEvent);
        return true;
    }

    // One update of the component: last update's sweeps collected (0x16ce770), the frame with the victim (0x16cbd70), the sweeps issued (0x16cb860), the
    // joints (0x16ced50); then the model's joints from the component's (r<j>_c<i> is its joint (i, j): the model's bind has a joint's z towards the next
    // r and its y against the sheet's normal, as the component's matrices have them towards the next j and the normal). False when the victim is gone.
    bool step(Live& l, float dt, WebBlanketWorld& world) {
        const Blanket& b = *blanket;
        msm2::blanket::Blanket& s = *l.state;
        Mat4 actor;
        Vec3 centre;
        if (!centreOf(l, world, &centre, &actor)) return false;
        const std::vector<Ball> balls = body(l.ped, world);
        Env env(world, l, balls);
        msm2::blanket::CollectResults(s, env);
        msm2::blanket::FollowIn in;
        in.actor = s.frame;  // 0x16d1380 sets the actor's transform to the frame after each update
        in.victim = &centre;
        Mat4 surface;
        if (s.surface && world.entity(int(s.surface), &surface)) in.surface = &surface;
        Vec3 hints[msm2::blanket::kMaxHints];
        for (int h = 0; h < s.hintCount; ++h)
            if (!world.bone(l.ped, s.hints[h].name, &hints[h])) hints[h] = centre;
        in.hints = hints;
        msm2::blanket::Follow(s, dt, in);
        msm2::blanket::IssueCollision(s, dt, env);
        if (msm2::blanket::Update(s, dt, env) && l.fade < 0.0f) l.fade = s.dissolveTime;
        l.joints.resize(b.model.joints.size());
        for (size_t i = 0; i < l.joints.size(); ++i) l.joints[i] = msm2::Mul(b.bindModel[i], s.frame);
        // The pose 0x16ced50 writes (the joints in the frame's space), under the actor's transform, which 0x16d1380 sets to the frame.
        Mat4 pose[msm2::blanket::kJoints];
        msm2::blanket::Pose(s, pose);
        // OURS: the bounds' centre is the middle of the pose joints' box (MSM2: the model's bounds under the pose, 0x292c210, not read).
        Vec3 low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
        for (const Mat4& m : pose) {
            low = {std::min(low.x, m.r[3].x), std::min(low.y, m.r[3].y), std::min(low.z, m.r[3].z)};
            high = {std::max(high.x, m.r[3].x), std::max(high.y, m.r[3].y), std::max(high.z, m.r[3].z)};
        }
        l.bound = {0.5f * (low.x + high.x), 0.5f * (low.y + high.y), 0.5f * (low.z + high.z)};
        for (int i = 0; i < kGrid; ++i)
            for (int j = 0; j < kGrid; ++j) {
                Mat4 m = msm2::Mul(pose[i * kGrid + j], s.frame);
                m.r[3].x += kLift * m.r[1].x, m.r[3].y += kLift * m.r[1].y, m.r[3].z += kLift * m.r[1].z;
                l.joints[b.grid[j][i]] = m;
            }
        return true;
    }

    void add(int victim, const Vec3& normal, bool wall, const Vec3& from, WebBlanketWorld& world) {
        if (!model()) return void(++skipped);
        std::erase_if(lives, [&](const Live& l) { return l.ped == victim; });  // 0x3ee560: a victim has one blanket
        Live l;
        l.ped = victim, l.normal = normal, l.wall = wall;
        if (!start(l, from, world)) return;
        lives.push_back(std::move(l));
    }

    // The blankets' own limit (0x16cc990, msm2::blanket::Crowd) over the blankets in the order they came, and what it asks applied as the late
    // update does (0x16d1380 -> 0x16cd5d0: the dissolve starts). The bots a blanket is asked to unstick are not freed (the host keeps no stuck bots).
    void crowd() {
        std::vector<msm2::blanket::Lying> list;
        for (Live& l : lives) list.push_back({l.state.get(), &l.state->frame, l.bound});
        msm2::blanket::Crowd(list);
        for (Live& l : lives) {
            if (l.state->request == 0 || l.fade >= 0.0f) continue;
            l.fade = l.state->dissolve = blanket->prius.dissolveTime;
        }
    }
    double clock = 0.0;  // seconds of frames, a blanket's time (component +0x1e0)
};

HostWebBlankets::HostWebBlankets(const as::Archives& archives) : m_(std::make_unique<Impl>()) { m_->archives = &archives; }
HostWebBlankets::~HostWebBlankets() = default;

void HostWebBlankets::reset() {
    m_->lives.clear();
    m_->waiting.clear();
    m_->worn.clear();
    m_->sheets.clear();
    m_->guestClass = 0;
    m_->ped = 0;
    m_->events.clear();
    m_->fired.clear();
    m_->last = 0.0f;
}

void HostWebBlankets::setGuest(uint32_t guestClass, int ped) {
    Impl& m = *m_;
    if (guestClass == m.guestClass && ped == m.ped) return;
    m.guestClass = guestClass;
    m.ped = ped;
    m.events.clear();
    if (guestClass != 0 && ped != 0) {
        try {
            m.events = m.eventsOf(guestClass);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "web blanket: guest class %08x: %s\n", guestClass, e.what());
        }
    }
    m.fired.assign(m.events.size(), false);
    m.last = 0.0f;
}

void HostWebBlankets::wall(int ped, const Vec3& normal, const Vec3& hero, WebBlanketWorld& world) { m_->add(ped, normal, true, hero, world); }
void HostWebBlankets::shell(int ped, const Vec3& at) {
    Impl& m = *m_;
    if (!m.shell && !m.shellFailed) {
        try {
            m.shell = std::make_unique<Shell>(*m.archives);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "%s\n", e.what());
            m.shellFailed = true;
        }
    }
    if (!m.shell) return void(++m.skipped);
    for (Impl::Worn& w : m.worn)
        if (w.ped == ped && w.fade < 0.0f) {
            // His next hit: the shell thickens at once to the least of its new stage.
            w.grow = std::max(w.grow, kGrowCeiling[std::min(w.hits, 3) - 1] * kGrowBump);
            ++w.hits;
            return;
        }
    m.worn.push_back({ped, -1.0f, {}, {}, 0.0f, false});
    m.worn.back().hit = at;
    for (size_t i = 0; i + kMostShells < m.worn.size(); ++i)
        if (m.worn[i].fade < 0.0f) m.worn[i].fade = 0.5f;
}

void HostWebBlankets::floor(int ped) {
    std::erase_if(m_->waiting, [&](const Impl::Waiting& w) { return w.ped == ped; });
    m_->waiting.push_back({ped, 0.0f});
}

void HostWebBlankets::frame(bool playing, float clipTime, float dt, const Vec3& hero, WebBlanketWorld& world) {
    Impl& m = *m_;
    if (playing) {
        if (clipTime < m.last) m.fired.assign(m.events.size(), false);  // the clip restarted
        m.last = clipTime;
        for (size_t i = 0; i < m.events.size(); ++i) {
            if (m.fired[i] || clipTime < m.events[i].time) continue;
            m.fired[i] = true;
            if (!m.events[i].hosted) {
                ++m.skipped;
                continue;
            }
            m.add(m.ped, {}, false, hero, world);  // the direction: the victim's forward (Impl::start)
        }
    }
    std::erase_if(m.waiting, [&](Impl::Waiting& w) {
        w.waited += dt;
        Impl::Live probe;
        probe.ped = w.ped;
        Mat4 actor;
        Vec3 chest, ground, normal;
        if (!m.model() || !m.centreOf(probe, world, &chest, &actor)) return true;
        int thing = 0;
        const bool down = world.ray(chest, {chest.x, chest.y - 2.0f, chest.z}, &ground, &normal, &thing) && chest.y - ground.y < kProneHeight;
        if (!down && w.waited < kProneWait) return false;
        m.add(w.ped, {0.0f, 1.0f, 0.0f}, true, hero, world);
        return true;
    });
    m.sheets.clear();
    m.clock += double(dt);
    m.crowd();
    std::erase_if(m.lives, [&](Impl::Live& l) {
        const float whole = m.blanket->prius.dissolveTime;
        // 0x16ca970: the dissolve counts down to the actor's end; a blanket whose victim is gone ends at once.
        if (l.fade >= 0.0f && (l.fade -= dt) <= 0.0f) return true;
        if (!m.step(l, dt, world)) return true;
        m.sheets.push_back({&m.blanket->model, &m.blanket->mask, l.joints, l.fade >= 0.0f && whole > 0.0f ? 1.0f - l.fade / whole : 0.0f, l.ped, 0});
        return false;
    });
    std::erase_if(m.worn, [&](Impl::Worn& w) {
        // 0x16e7c60: the shell is removed when the web status has no build-up left and its effect has ended. OURS: over half a second; and, since the
        // host puts the shell on at the shot's hit while its tracker has the hit's amount an update later (MSM2 puts it on in the tracker's add), the
        // test counts only once the status has taken the hit; a hit the status has not taken within kShellTake (a blockout) leaves no shell.
        if (w.fade < 0.0f) {
            const bool held = world.webbed(w.ped);
            if (held) w.taken = true;
            else if (w.taken || (w.waited += dt) > kShellTake) w.fade = 0.5f;
        }
        if (w.fade >= 0.0f && (w.fade -= dt) <= 0.0f) return true;
        if (!m.wear(w, world)) return true;
        w.grow += (kGrowCeiling[std::min(w.hits, 3) - 1] - w.grow) * (1.0f - std::exp(-dt / kGrowTau));
        m.sheets.push_back({&m.shell->model, &m.shell->mask, w.joints, w.fade >= 0.0f ? 1.0f - w.fade / 0.5f : 0.0f, w.ped, kShellCut, w.grow, w.centre,
                            kPatchStart + kPatchGrow * std::pow(w.grow, kPatchPower)});
        return false;
    });
}

const std::vector<WebBlanketSheet>& HostWebBlankets::sheets() const { return m_->sheets; }
uint32_t HostWebBlankets::skipped() const { return m_->skipped; }
size_t HostWebBlankets::hinted() const {
    size_t n = 0;
    for (const Impl::Live& l : m_->lives)
        for (const msm2::blanket::Joint& j : l.state->joints) n += j.hint != nullptr;
    return n;
}

}  // namespace msm2host
