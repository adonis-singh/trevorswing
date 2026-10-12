#include "webblanket.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

#include "cineweb.h"
#include "msm2/animgraph.h"
#include "msm2/web_blanket.h"

namespace msm2host {

namespace as = msm2::assets;

namespace {

constexpr uint32_t kWebBlanketActivateEvent = 0xa1b36bc4;
// 0x16cd110's actor for Coverage 0.
constexpr const char* kBlanketActor = "visualeffect/characters/enemy/enm_webblanket_attachedtowall_rigged/enm_webblanket_attachedtowall_rigged.actor";
// The material's slot of the shape texture (webblanket_fullshape_02.texture: the net is its green channel), by the slot's name hash.
constexpr uint32_t kShapeSlot = 0xabdad780;
constexpr uint32_t kBc1 = 71;  // DXGI_FORMAT_BC1_UNORM
constexpr uint32_t kMaskSize = 512;
constexpr int kGrid = 6;  // the model's joints r1_c1 .. r6_c6
// OURS (header, the projection): the victim's body as spheres along his bones; how far before its ideal place a joint's ray starts; a lift off the surface
// against GTA's depth fighting; how many blankets lie at once and for how long at most.
constexpr float kTorso = 0.17f, kLimb = 0.09f, kRayLead = 1.0f, kLift = 0.02f, kFacingUp = 0.3f;
constexpr size_t kMostBlankets = 2;

// WebBlanketPrius, with the defaults of its init 0x1c6ba80 (the pairing of the values with the fields is Hex-Rays' order of the stores).
struct Prius {
    float idealLength = 1.5f, jointSkew = 1.2f, outerJointNudge = 0.02f, centerJointNudge = 0.15f, dissolveTime = 0.5f, collisionRadius = 0.2f, maxLineCheckLength = 5.0f,
          maxDistFromIdealInitial = 2.0f;
    std::string centerJoint = "chest";
    std::vector<uint32_t> hints;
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
        if (const as::ConfigNode* c = p.find("CenterJointName"); c && c->kind == as::ConfigNode::Kind::String && !c->text.empty()) prius.centerJoint = c->text;
        if (const as::ConfigNode* list = p.find("JointHints"); list && list->kind == as::ConfigNode::Kind::Array)
            for (const as::ConfigNode& h : list->items)
                if (const as::ConfigNode* n = h.find("JointOrLocatorName"); n && n->kind == as::ConfigNode::Kind::String) prius.hints.push_back(as::NameHash(n->text));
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
    struct Live {
        int ped;
        Vec3 normal;     // the blanket's direction (component +0x164): towards the eye
        bool wall;       // a web-to-wall blanket (BotStateWallStuck's)
        float age = 0.0f, fade = -1.0f;  // fade: seconds of the dissolve left, negative while whole
        std::vector<Mat4> joints;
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
            const float length = std::sqrt((c.x - a.x) * (c.x - a.x) + (c.y - a.y) * (c.y - a.y) + (c.z - a.z) * (c.z - a.z));
            const int n = std::max(1, int(length / b.radius));
            for (int i = 0; i <= n; ++i) balls.push_back({Add(a, {c.x - a.x, c.y - a.y, c.z - a.z}, float(i) / float(n)), b.radius});
        }
        return balls;
    }

    // The blanket over the victim. The layout is MSM2's setup (msm2::blanket::Setup, the port of 0x16cdc90: the sheet's frame, each joint's ideal place,
    // ray, nudge and limit). OURS: what the rays hit (the world's ray and the body's spheres in place of the component's collision queries and joint
    // states, 0x16cbd70 / 0x16cb860 / 0x16ce770 / 0x16ced50), that a joint which hits nothing keeps its ideal place, and which of the model's joints
    // takes which place of the grid (by its bind position on the sheet). False when the victim is gone.
    bool place(Live& l, const Vec3& attacker, WebBlanketWorld& world) {
        const Blanket& b = *blanket;
        const Prius& p = b.prius;
        Mat4 actor;
        if (!world.actor(l.ped, &actor)) return false;
        Vec3 centre{actor.r[3].x, actor.r[3].y + 1.0f, actor.r[3].z};
        if (!world.bone(l.ped, as::NameHash(p.centerJoint), &centre)) world.bone(l.ped, as::NameHash("igLoc_" + p.centerJoint), &centre);
        static msm2::blanket::Blanket setup;
        setup = {};
        // 0x3ee560: the spawn point is one metre from the victim towards the attacker (the victim's own point when they coincide).
        Vec3 to{attacker.x - centre.x, attacker.y - centre.y, attacker.z - centre.z};
        const float away = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);
        setup.spawn = away * away < 1e-15f ? Add(centre, {1.0f, 0.0f, 0.0f}, 1.0f) : Add(centre, to, 1.0f / away);
        setup.direction = l.wall ? l.normal : facing(l.ped, world);
        setup.idealLength = p.idealLength, setup.jointSkew = p.jointSkew;
        setup.centerNudge = p.centerJointNudge, setup.outerNudge = p.outerJointNudge;
        setup.maxLineCheck = p.maxLineCheckLength, setup.maxInitial = p.maxDistFromIdealInitial;
        msm2::blanket::SetupIn in;
        in.point = centre;  // the victim's centre joint, found on GTA's bones (the setup's own lookup is of MSM2's model)
        msm2::blanket::Setup(setup, in);
        const Mat4& frame = setup.frame;
        const Vec3 side{frame.r[0].x, frame.r[0].y, frame.r[0].z}, n{frame.r[1].x, frame.r[1].y, frame.r[1].z}, across{frame.r[2].x, frame.r[2].y, frame.r[2].z};
        const std::vector<Ball> balls = body(l.ped, world);
        const float scale = p.idealLength;
        // A joint's model matrix that takes the sheet's point `at` to `to`: the joint's bind matrix times the sheet's placement (its x along the frame's
        // row 0, its y along row 2, its z up the direction, at the blanket's length), so that the skin, inverse bind times it, is the placement itself.
        const auto placed = [&](size_t joint, const Vec3& at, const Vec3& where) {
            const Vec3 moved = Add(Add(Add(where, side, -at.x * scale), across, -at.y * scale), n, -at.z * scale);
            return msm2::Mul(b.bindModel[joint], Mat4{{{side.x * scale, side.y * scale, side.z * scale, 0},
                                                      {across.x * scale, across.y * scale, across.z * scale, 0},
                                                      {n.x * scale, n.y * scale, n.z * scale, 0},
                                                      {moved.x, moved.y, moved.z, 1}}});
        };
        l.joints.resize(b.model.joints.size());
        for (size_t i = 0; i < l.joints.size(); ++i) l.joints[i] = placed(i, {0.0f, 0.0f, 0.0f}, centre);
        for (int r = 0; r < kGrid; ++r) {
            for (int c = 0; c < kGrid; ++c) {
                // The setup's joint for this model joint: its column runs along row 0 (the bind x), its row against row 2 (the bind y), 0.2 apart on the 1 m sheet.
                const int column = std::clamp(int(std::lround(2.5f + 5.0f * b.bind[r][c].x)), 0, kGrid - 1), row = std::clamp(int(std::lround(2.5f - 5.0f * b.bind[r][c].y)), 0, kGrid - 1);
                const msm2::blanket::Joint& j = setup.joints[row * kGrid + column];
                const Vec3 ideal = j.ideal, ray = j.ray;
                // The first thing the ray meets from kRayLead before the ideal place to MaxLineCheckLength past it.
                const Vec3 start = Add(ideal, ray, -kRayLead);
                float best = kRayLead + p.maxLineCheckLength;
                Vec3 hit = ideal, normal = n;
                bool any = false;
                if (Vec3 at, wn; world.ray(start, Add(start, ray, best), &at, &wn)) {
                    best = (at.x - start.x) * ray.x + (at.y - start.y) * ray.y + (at.z - start.z) * ray.z;
                    hit = at, normal = wn, any = true;
                }
                // The body: a sphere of CollisionRadius swept down the ray against each ball; the joint goes to the ball's surface where they touch.
                for (const Ball& ball : balls) {
                    const Vec3 d{ball.at.x - start.x, ball.at.y - start.y, ball.at.z - start.z};
                    const float mid = d.x * ray.x + d.y * ray.y + d.z * ray.z, reach = ball.radius + p.collisionRadius;
                    const float off2 = d.x * d.x + d.y * d.y + d.z * d.z - mid * mid;
                    if (off2 >= reach * reach) continue;
                    const Vec3 swept = Add(start, ray, mid - std::sqrt(reach * reach - off2));
                    const Vec3 out{(swept.x - ball.at.x) / reach, (swept.y - ball.at.y) / reach, (swept.z - ball.at.z) / reach};
                    const Vec3 touch = Add(ball.at, out, ball.radius);
                    const float t = (touch.x - start.x) * ray.x + (touch.y - start.y) * ray.y + (touch.z - start.z) * ray.z;
                    if (t < 0.0f || t >= best) continue;
                    best = t, hit = touch, normal = out, any = true;
                }
                // MaxDistFromIdealInitial: a hit farther from the ideal place is not taken.
                if (any && std::fabs(best - kRayLead) > j.maxInitial) hit = ideal, normal = n;
                l.joints[b.grid[r][c]] = placed(b.grid[r][c], b.bind[r][c], Add(hit, normal, j.nudge + kLift));
            }
        }
        return true;
    }

    // The direction of a downed victim's blanket. MSM2 (0x3ee560, SpawnOrientationType 0): the bot's forward, which for the ragdolled bot is his body's
    // facing. OURS: the body's facing from GTA's bones (the shoulders' line crossed with the spine's), and up when that does not point up at all (a ped on
    // his face: the eye would be under the ground) or a bone is missing.
    static Vec3 facing(int ped, WebBlanketWorld& world) {
        Vec3 left, right, neck, hips;
        if (!world.bone(ped, as::NameHash("igLoc_LF_uparm"), &left) || !world.bone(ped, as::NameHash("igLoc_RT_uparm"), &right) || !world.bone(ped, as::NameHash("igLoc_neck"), &neck) ||
            !world.bone(ped, as::NameHash("igLoc_spine_B"), &hips))
            return {0.0f, 1.0f, 0.0f};
        const Vec3 x{right.x - left.x, right.y - left.y, right.z - left.z}, y{neck.x - hips.x, neck.y - hips.y, neck.z - hips.z};
        const Vec3 f{x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x};
        const float length = std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z);
        if (length < 1e-4f || f.y / length < kFacingUp) return {0.0f, 1.0f, 0.0f};
        return {f.x / length, f.y / length, f.z / length};
    }

    void add(int victim, const Vec3& normal, bool wall, const Vec3& from, WebBlanketWorld& world) {
        if (!model()) return void(++skipped);
        std::erase_if(lives, [&](const Live& l) { return l.ped == victim; });  // 0x3ee560: a victim has one blanket
        Live l{victim, normal, wall, 0.0f, -1.0f, {}};
        if (!place(l, from, world)) return;
        lives.push_back(std::move(l));
        // OURS: the oldest blanket goes when more than kMostBlankets lie (GTA's triangle budget).
        for (size_t i = 0; i + kMostBlankets < lives.size(); ++i)
            if (lives[i].fade < 0.0f) lives[i].fade = blanket->prius.dissolveTime;
    }
};

HostWebBlankets::HostWebBlankets(const as::Archives& archives) : m_(std::make_unique<Impl>()) { m_->archives = &archives; }
HostWebBlankets::~HostWebBlankets() = default;

void HostWebBlankets::reset() {
    m_->lives.clear();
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
            m.add(m.ped, {0.0f, 1.0f, 0.0f}, false, hero, world);  // the direction: Impl::facing
        }
    }
    m.sheets.clear();
    std::erase_if(m.lives, [&](Impl::Live& l) {
        l.age += dt;
        const float whole = m.blanket->prius.dissolveTime;
        // 0x16ca970: the dissolve counts down to the actor's end; a blanket whose victim is gone ends at once. OURS: it starts at kBlanketSeconds.
        if (l.fade < 0.0f && l.age >= kBlanketSeconds) l.fade = whole;
        if (l.fade >= 0.0f && (l.fade -= dt) <= 0.0f) return true;
        if (l.age < kSettleSeconds ? !m.place(l, hero, world) : !world.actor(l.ped, nullptr)) return true;
        m.sheets.push_back({&m.blanket->model, &m.blanket->mask, l.joints, l.fade >= 0.0f && whole > 0.0f ? 1.0f - l.fade / whole : 0.0f, l.ped});
        return false;
    });
}

const std::vector<WebBlanketSheet>& HostWebBlankets::sheets() const { return m_->sheets; }
uint32_t HostWebBlankets::skipped() const { return m_->skipped; }

}  // namespace msm2host
