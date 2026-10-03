#include "game.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_set>

#include "anim.h"
#include "answers.h"
#include "clip_sink.h"
#include "coords.h"
#include "engine_world.h"
#include "mxcsr.h"
#include "ported.h"
#include "swing_anim_graph.h"
#include "tse/ambient.h"
#include "tse/gta_image.h"
#include "tse/gta_player.h"
#include "tse/gta_timer.h"
#include "tse/heightmap.h"
#include "tse/renderer.h"
#include "tse/wind.h"

namespace tse {

namespace mh = msm2host;

namespace {

mh::Vec3 m(Vec3 g) { return mh::toMsm2({g.x, g.y, g.z}); }
Vec3 g(mh::Vec3 v) {
    mh::GVec r = mh::toGta(v);
    return {r.x, r.y, r.z};
}

mh::Mat4 followCamera(const StandInPed& p, const CameraAim& aim) {
    const float yaw = aim.fixed ? aim.yaw : p.heading, pitch = aim.fixed ? aim.pitch * mh::kDeg : 0.0f;
    mh::GVec h = mh::forwardOfHeading(yaw);
    mh::GVec f{h.x * std::cos(pitch), h.y * std::cos(pitch), std::sin(pitch)};
    mh::Vec3 fz = mh::toMsm2(f), eye = mh::toMsm2({p.pos.x - h.x * 4, p.pos.y - h.y * 4, p.pos.z + 1});
    mh::Vec3 x = mh::normalized(mh::cross({0, 1, 0}, fz)), u = mh::cross(fz, x);
    mh::Mat4 c{};
    c.r[0] = {x.x, x.y, x.z, 0}, c.r[1] = {u.x, u.y, u.z, 0}, c.r[2] = {fz.x, fz.y, fz.z, 0}, c.r[3] = {eye.x, eye.y, eye.z, 1};
    return c;
}

// GTA's performance counter at 10 MHz, on the loop's 60 Hz frames
constexpr uint64_t kCounterHz = 10000000;
struct FrameCounter final : timer::TimerHost {
    uint64_t frame = 0;
    uint64_t counter() override { return frame * kCounterHz / 60; }
};

// The wind's world: the engine has no water yet.
struct GameWind final : wind::WindHost {
    uint64_t alloc(uint64_t size, uint64_t align) override {
        align = std::max<uint64_t>(align, 16);
        void* p = std::aligned_alloc(align, (size + align - 1) / align * align);
        std::memset(p, 0, size);
        return reinterpret_cast<uint64_t>(p);
    }
    uint32_t waterDepth(uint64_t, uint64_t) override { return 0; }
    void riverFlow(uint64_t, uint64_t) override { fatal("wind: river flow with no water"); }
};

// The ambient audio's world: GTA's height map (0xc86240), no water.
struct GameAudioWorld final : audio::EngineAudio::World {
    explicit GameAudioWorld(const CacheFile& heightmapFile) : heightmap(heightmapFile) {}
    float groundHeight(float x, float y) override { return heightmap.height(x, y); }
    uint32_t water(float, float, float, float&) override { return 0; }
    const Heightmap heightmap;
};

// What GTA's systems need before anything else: the exe's data sections and the timers on the frame counter.
struct Boot {
    explicit Boot(const std::string& gtaDir) {
        mapGtaImage(gtaDir);
        timer::timerInit(kCounterHz);
    }
};

}  // namespace

struct Game::Impl {
    explicit Impl(const GameSetup& s)
        : boot(s.gtaDir),
          cache(s.cache),
          ambient(cache.timecycle, ambient::kPeekedSettings, {}, s.cond),
          cond(s.cond),
          groups(readIplGroups(s.iplActive)),
          view(cache, groups),
          collision(cache, view, groups),
          world(collision, s.volumes),
          audioWorld(cache.heightmap),
          clips(s.cache + "/clips.tsc"),
          clipSink(clips),
          anim(clipSink),
          aim(s.aim),
          zipHands(s.zipHands),
          nativeGround(s.nativeGround),
          hero(s.hero), animGraph(s.animGraph), msm2Dir(s.msm2Dir), tuning(s.tuning), initAnimRng(s.initAnimRng),
          cameraIdle(s.cameraIdle) {
        if (hero != "peter" && hero != "miles") fatal("hero must be peter or miles");
        wind::gWindHost = &windHost;
        wind::windInit(ambient.weather);
        anim.load();
        if (s.render) {
            renderer = std::make_unique<Renderer>(cache, groups, s.instanceExtensions);
            pedModel = std::make_unique<PedModel>(cache, s.cache + "/peds.tsc");
            pedComposer = std::make_unique<PedComposer>(*pedModel, clips);
        }
        ped.pos = s.pos;
        ped.heading = s.heading;
        cam = followCamera(ped, aim);
        player.set(&ped.pos.x, &ped.vel.x);
        if (!s.audioDir.empty()) ambientAudio = std::make_unique<audio::AmbientAudio>(s.audioDir, audioWorld);
        swingAnim = std::make_unique<mh::GraphSwingAnim>(s.animGraph, s.msm2Dir, hero);
        swingAnim->initAnimRng(s.initAnimRng);
        trav = mh::makePorted(s.tuning.c_str(), *swingAnim);
    }

    Boot boot;
    FrameCounter frameCounter;
    Cache cache;
    ambient::Ambient ambient;
    Conditions cond;
    GtaPlayer player;
    GameWind windHost;
    std::unordered_set<std::string> groups;
    WorldView view;
    CollisionWorld collision;
    EngineWorld world;
    GameAudioWorld audioWorld;
    std::unique_ptr<audio::AmbientAudio> ambientAudio;
    size_t audioBefore = 0;
    ClipSet clips;
    EngineClipSink clipSink;
    mh::AnimDriver anim;
    std::unique_ptr<Renderer> renderer;
    std::unique_ptr<PedModel> pedModel;
    std::unique_ptr<PedComposer> pedComposer;
    std::vector<BoneLocal> pose;
    std::vector<SkinnedMesh> meshes;
    StandInPed ped;
    CameraAim aim;
    std::string zipHands;
    bool nativeGround;
    std::string hero, animGraph, msm2Dir, tuning, initAnimRng;
    std::unique_ptr<mh::GraphSwingAnim> swingAnim;
    std::unique_ptr<mh::Traversal> trav;
    bool active = false, groundPrev = false, stepped = false;
    float rtPrev = 1, airTime = 0, cameraIdle;
    mh::Output o{};
    mh::Observed state{};
    mh::Mat4 cam{};
    float fov = 50.0f;
};

Game::Game(const GameSetup& s) : impl_(std::make_unique<Impl>(s)) {}
Game::~Game() = default;

bool Game::step(uint32_t frame, const mh::Pad& pad, float dt, const Enter* enter, bool armed) {
    Impl& i = *impl_;
    bool start = false;
    const float frameTime = 1.0f / 60.0f;
    i.frameCounter.frame = frame + 1;
    mh::answers::frame(frame);
    timer::timerUpdate(i.frameCounter);
    i.cam = followCamera(i.ped, i.aim);
    i.fov = 50.0f;
    i.cameraIdle = mh::cameraIdleAfter(i.cameraIdle, pad, frameTime);
    if (!i.active) {
        i.ped.step(i.world, frameTime, true);
        i.airTime = i.ped.grounded ? 0 : i.airTime + frameTime;
        bool press = pad.rt > 0.12f && i.rtPrev <= 0.12f;
        i.rtPrev = pad.rt;
        mh::Seed s{m(i.ped.pos), m(i.ped.vel), mh::toMsm2(mh::forwardOfHeading(i.ped.heading)), i.cam, i.fov, i.airTime,
                   i.cameraIdle};
        s.zipHands = i.zipHands;
        s.graph = enter ? enter->graph : nullptr;
        s.swingTracker = enter ? enter->swingTracker : nullptr;
        mh::GameMxcsr game;
        if (enter && enter->jump) s.jump = enter->jump, s.forward = enter->forward, start = true;
        else if (enter && enter->perch) s.perch = true, start = true;
        else if (enter && (enter->swing || enter->wallRun)) {
            s.swing = enter->swing;
            s.wallRun = enter->wallRun;
            s.pos = {enter->pos.x, enter->pos.y + mh::kPedOrigin, enter->pos.z};
            s.vel = enter->vel;
            s.forward = enter->forward;
            s.camera = enter->camera;
            start = true;
        }
        else if (!armed && i.nativeGround && i.ped.grounded) s.ground = true, start = true;
        else start = i.ped.grounded ? !armed && i.trav->ground(!i.groundPrev, dt, pad, s, i.world) : press;
        i.groundPrev = i.ped.grounded && !start;
        if (start) {
            i.trav->enter(s, i.world);
            i.state = {s.pos, s.vel};
            i.active = true;
        }
    }
    i.stepped = i.active;
    if (i.active) {
        {
            mh::GameMxcsr game;
            i.o = i.trav->step(dt, pad, i.state, i.world);
        }
        i.anim.update(i.o.anim, *i.swingAnim);
        i.state = {i.o.pos, i.o.vel};
        i.ped.pos = g(i.o.pos), i.ped.vel = g(i.o.vel);
        i.ped.grounded = i.o.moverContactTime > 0.0f;
        i.ped.heading = mh::headingOf(mh::toGta(i.o.forward));
        i.cam = i.o.camera, i.fov = i.o.cameraFov;
        if (i.o.grounded || i.o.cancelled) {
            if (i.o.grounded) i.anim.land();
            else i.anim.stop();
            i.active = false;
            i.rtPrev = 1;
        }
    }
    i.clipSink.player.update(frameTime);
    const Vec3 ce = cameraEye(), cf = cameraForward();
    i.player.set(&i.ped.pos.x, &i.ped.vel.x);
    i.ambient.step(ce.z, i.ped.pos.z);
    wind::windUpdate(i.ambient.weather);
    i.ambient.fill(i.cond);
    if (i.ambientAudio) {
        Vec3 cu = g(mh::row(i.cam, 1));
        Vec3 cr{cf.y * cu.z - cf.z * cu.y, cf.z * cu.x - cf.x * cu.z, cf.x * cu.y - cf.y * cu.x};
        audio::AudioFrame af{{cr.x, cr.y, cr.z}, {cf.x, cf.y, cf.z}, {cu.x, cu.y, cu.z}, {ce.x, ce.y, ce.z}};
        i.audioBefore = i.ambientAudio->host.events.size();
        i.ambientAudio->update(af);
    }
    return start;
}

std::vector<Mat34> Game::render(const std::string& png) {
    std::vector<Mat34> bones = pose();
    impl_->renderer->render(view(), impl_->cond, png, impl_->meshes);
    return bones;
}

uint64_t Game::present() {
    pose();
    return impl_->renderer->present(view(), impl_->cond, impl_->meshes);
}

RenderDevice Game::renderDevice() const { return impl_->renderer->device(); }

const std::string& Game::hero() const { return impl_->hero; }
void Game::selectHero(const std::string& hero) {
    Impl& i = *impl_;
    if (hero != "peter" && hero != "miles") fatal("hero must be peter or miles");
    if (hero == i.hero) return;
    mh::GameMxcsr game;
    auto graph = std::make_unique<mh::GraphSwingAnim>(i.animGraph, i.msm2Dir, hero);
    graph->initAnimRng(i.initAnimRng);
    auto traversal = mh::makePorted(i.tuning.c_str(), *graph);
    mh::Seed seed{m(i.ped.pos), m(i.ped.vel), mh::toMsm2(mh::forwardOfHeading(i.ped.heading)),
                  i.cam, i.fov, i.airTime, i.cameraIdle};
    seed.ground = i.nativeGround && i.ped.grounded;
    seed.zipHands = i.zipHands;
    traversal->enter(seed, i.world);
    // Destroy the former traversal before its graph; construct/evaluate the replacement before changing Game.
    i.trav = std::move(traversal);
    i.swingAnim = std::move(graph);
    i.hero = hero;
    i.anim.stop();
    i.o = {};
    i.state = {seed.pos, seed.vel};
    i.active = true;
    i.stepped = i.groundPrev = false;
    i.rtPrev = 1;
}

Camera Game::view() const {
    const Vec3 ce = cameraEye(), cf = cameraForward();
    return {ce, {ce.x + cf.x, ce.y + cf.y, ce.z + cf.z}, impl_->fov, 1280, 720};
}

std::vector<Mat34> Game::pose() {
    Impl& i = *impl_;
    if (!i.renderer) fatal("Game::render without setup.render");
    const float h = i.ped.heading * 3.14159265f / 180.0f;
    const Vec3 up = i.stepped ? g(i.o.up) : Vec3{0, 0, 1};
    const Vec3 fw = i.stepped ? g(i.o.front) : Vec3{-std::sin(h), std::cos(h), 0};
    const Vec3 rt{fw.y * up.z - fw.z * up.y, fw.z * up.x - fw.x * up.z, fw.x * up.y - fw.y * up.x};
    Mat34 toWorld{{rt.x, fw.x, up.x, i.ped.pos.x, rt.y, fw.y, up.y, i.ped.pos.y, rt.z, fw.z, up.z, i.ped.pos.z}};
    i.pose = i.pedModel->restPose();
    i.clipSink.player.pose(*i.pedComposer, i.pose);
    std::vector<Mat34> bones = i.pedModel->boneWorld(i.pose, toWorld);
    i.pedModel->skin(bones, i.meshes);
    return bones;
}

const StandInPed& Game::ped() const { return impl_->ped; }
bool Game::active() const { return impl_->active; }
bool Game::line() const { return impl_->active && impl_->o.line; }
Vec3 Game::lineAnchor() const { return g(impl_->o.lineAnchor); }
const Conditions& Game::conditions() const { return impl_->cond; }
const char* Game::host() const { return impl_->active ? impl_->trav->name() : "gta"; }
const char* Game::state() const { return impl_->active ? impl_->o.state : "gta"; }
Vec3 Game::cameraEye() const { return g(mh::row(impl_->cam, 3)); }
Vec3 Game::cameraForward() const { return g(mh::row(impl_->cam, 2)); }
float Game::fov() const { return impl_->fov; }
uint32_t Game::graphClass() const {
    const msm2::animgraph::Instance* layer0 = impl_->swingAnim->heroGraph().Current(0);
    return layer0 ? layer0->cls->hash() : 0u;
}
const msm2::animgraph::Graph& Game::graph() const { return impl_->swingAnim->hero(); }
Game::Playback Game::playback() const {
    const Impl& i = *impl_;
    return {i.anim.dict(), i.anim.clip(), i.clipSink.playing(), i.stepped && i.o.freeFall,
            i.stepped ? std::optional<float>(i.o.moverContactTime) : std::nullopt, "gta_clip_adapter"};
}
Game::CharacterFrame Game::characterFrame() const {
    const Impl& i = *impl_;
    return {i.swingAnim->nativePose(), i.swingAnim->previousNativePose(), i.o.actor, i.o.previousActor, i.stepped};
}
std::span<const audio::EngineAudio::Event> Game::audioEvents() const {
    if (!impl_->ambientAudio) return {};
    return std::span(impl_->ambientAudio->host.events).subspan(impl_->audioBefore);
}

}  // namespace tse
