#include "game.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_set>

#include "actor_events.h"
#include "answers.h"
#include "boot.h"
#include "coords.h"
#include "engine_world.h"
#include "mxcsr.h"
#include "ported.h"
#include "wam.h"
#include "swing_anim_graph.h"
#include "webropes.h"
#include "msm2/suit_pose.h"
#include "msm2/web_look.h"
#include "tse/ambient.h"
#include "tse/gta_image.h"
#include "tse/gta_player.h"
#include "tse/gta_timer.h"
#include "tse/heightmap.h"
#include "tse/renderer.h"
#include "tse/wind.h"
#include "msm2_settings_host.h"
#include "msm2_settings.h"
#include "msm2_actor_heaps.h"
#include "msm2_actor_resources.h"
#include "msm2_actor_scratch.h"
#include "msm2_component_registry.h"
#include "msm2_program.h"
#include "msm2_engine_init.h"
#include "msm2_hero.h"
#include "../msm2/world_queries_program.h"
#include "msm2_platform.h"
#include "msm2/installed_image.h"
#include "msm2/archive_language.h"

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
    explicit Boot(const std::string& gtaDir, NativeXInputServices* input) : nativeInput(input) {
        mapGtaImage(gtaDir);
        timer::timerInit(kCounterHz);
        if (nativeInput) tse::boot::setXInputServices(nativeInput);
    }
    ~Boot() { if (nativeInput) tse::boot::setXInputServices(nullptr); }
    NativeXInputServices* nativeInput;
};

msm2::SuitLook defaultLook(const msm2::assets::Archives& archives, const std::string& hero) {
    if (hero != "peter" && hero != "miles") fatal("hero must be peter or miles");
    const auto suits = msm2::LoadSuitCatalogue(archives);
    const auto kind = hero == "peter" ? msm2::Hero::Peter : msm2::Hero::Miles;
    for (const auto& suit : suits)
        if (suit.hero == kind) return msm2::ResolveSuit(archives, suit, nullptr);
    fatal("installed suit catalogue has no " + hero + " suit");
}

}  // namespace

struct Game::Impl {
    explicit Impl(const GameSetup& s)
        : boot(s.gtaDir, s.nativeInput),
          nativeSettings(s.msm2Dir),
          archiveLanguages(nativeSettings.image()),
          cache(s.cache),
          ambient(cache.timecycle, ambient::kPeekedSettings, {}, s.cond),
          cond(s.cond),
          groups(readIplGroups(s.iplActive)),
          view(cache, groups),
          collision(cache, view, groups),
          world(collision, s.volumes),
          audioWorld(cache.heightmap),
          suitArchives(s.msm2Dir),
          look(s.suit ? *s.suit : defaultLook(suitArchives, s.hero)),
          webLook(msm2::LoadWebLook(suitArchives)),
          aim(s.aim),
          hero(s.hero), animGraph(s.animGraph), msm2Dir(s.msm2Dir), tuning(s.tuning), initAnimRng(s.initAnimRng),
          cameraIdle(s.cameraIdle) {
        if (hero != "peter" && hero != "miles") fatal("hero must be peter or miles");
        if(s.actorLoad) {
            // MSM2's own startup: the translated program from its entry point (CRT, static initializers, WinMain,
            // the runner's application phases pre-init and graphics PreInit), parked at the engine-init phase; then
            // the engine-init subsystems the Game needs (Msm2EngineInit).
            const char* drive=std::getenv("TSE_MSM2_DRIVE");
            platform=std::make_unique<Msm2Platform>(s.platformSettings.empty()?Msm2Platform::defaultPath():s.platformSettings);
            if(!s.nativeInput)fatal("actor load needs the gamepad (Settings::nativeInput)");
            program=std::make_unique<Msm2Program>(nativeSettings.process(),nativeSettings.sync(),*platform,*s.nativeInput,s.msm2Dir,
                drive?drive:std::string(std::getenv("HOME"))+"/Games/prefixes/msm2-program");
            // MSM2's collision query service answered from this Game's world (claude-worldq: its cut functions are
            // hooks, set before the program runs).
            worldQueries=std::make_unique<ProgramWorldQueries>(program->win32(),world);
            program->start();
            std::fprintf(stderr,"MSM2 program parked at the engine-init phase\n");
            if(!Msm2EngineInit(*program))fatal("MSM2 engine init: a subsystem initialiser failed");
            std::fprintf(stderr,"MSM2 engine-init subsystems initialised\n");
            // MSM2's attach volumes: the Game's .tsvol in the program's SwingHintVolume database (claude-worldq).
            attachVolumes=std::make_unique<ProgramAttachVolumes>(*program,s.volumes);
            if(!Msm2GameInit(*program))fatal("MSM2 game init: a subsystem initialiser failed");
            Msm2RunnerPostInit(*program);
            long frame=0;
            heroActor=Msm2FramesToHero(*program,[](long){},frame);
        } else {
            if (!nativeSettings.initializeSettings())
                fatal("native Actor settings: " + nativeSettings.settings().parseFailure());
            actorHeaps=std::make_unique<Msm2ActorHeaps>(nativeSettings);
            if(!actorHeaps->initialize())fatal("native Actor heap startup failed");
            nativeSettings.registerMainThread();
            actorScratch=std::make_unique<Msm2ActorScratch>(nativeSettings,*actorHeaps);
            if(!actorScratch->initialize())fatal("native Actor Scratch startup failed");
            if(!actorHeaps->initializeAssets())fatal("native Small/Large AssetHeap startup failed");
            actorRegistry=std::make_unique<Msm2ComponentRegistry>(nativeSettings,*actorHeaps,*actorScratch);
            if(!actorRegistry->initialize())fatal("native Actor component registry startup failed");
            actorResources=std::make_unique<Msm2ActorResources>(nativeSettings,*actorHeaps);
            archiveLanguages.initialize(nativeSettings.settings().assetManager()); //295dae0 prefix, before selected entries.
            if(!actorResources->initialize())fatal("native Actor resource manager startup failed");
        }
        //Model resource startup precedes scene/window drawing and uses the same
        //physical device even during headless simulation. All borrowers die first.
        graphicsDevice=std::make_unique<GraphicsDevice>(s.instanceExtensions);
        wind::gWindHost = &windHost;
        wind::windInit(ambient.weather);
        if (s.render) {
            const auto device=graphicsDevice->handle();
            renderer = std::make_unique<Renderer>(cache, groups, s.instanceExtensions, s.msm2Dir,&device);
        }
        ped.pos = s.pos;
        ped.heading = s.heading;
        cam = followCamera(ped, aim);
        player.set(&ped.pos.x, &ped.vel.x);
        if (!s.audioDir.empty()) ambientAudio = std::make_unique<audio::AmbientAudio>(s.audioDir, audioWorld);
        swingAnim = std::make_unique<mh::GraphSwingAnim>(s.animGraph, s.msm2Dir, hero);
        swingAnim->initAnimRng(s.initAnimRng);
        trav = mh::makePorted(s.tuning.c_str(), *swingAnim);
        trav->webs().assets(webLook, world);  // as Host::init: the ropes' cones and kind-7 tracking query the World
        msm2::cloth::HeroGravityInit(clothGravity);
    }

    ~Impl() {
        // The program's threads (job workers, IO threads) run until the process ends, on its platform and module
        // image: the parked program, its platform and the process outlive the Game.
        program.release();
        platform.release();
        worldQueries.release();  // hooked into the program, which outlives the Game
        attachVolumes.release();  // the program's volume database points at its records
    }

    Boot boot;
    // Actual authored capacities and heap budgets for native Actor creation.
    Msm2SettingsHost nativeSettings;
    msm2::assets::ArchiveLanguages archiveLanguages;
    std::unique_ptr<GraphicsDevice> graphicsDevice;
    std::unique_ptr<Msm2ActorHeaps> actorHeaps;
    std::unique_ptr<Msm2Program> program;  // Spider-Man2.exe's translated code on the Win32 platform (actor load)
    uint64_t heroActor=0;                    // the hero's native Actor (module memory; actor load)
    std::unique_ptr<Msm2Platform> platform;
    std::unique_ptr<ProgramWorldQueries> worldQueries;  // the program's collision queries, answered by `world`
    std::unique_ptr<ProgramAttachVolumes> attachVolumes;  // the program's attach volumes, from the Game's .tsvol
    std::unique_ptr<Msm2ActorScratch> actorScratch;
    std::unique_ptr<Msm2ComponentRegistry> actorRegistry;
    std::unique_ptr<Msm2ActorResources> actorResources;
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
    msm2::assets::Archives suitArchives;
    msm2::SuitLook look;
    msm2::WebLook webLook;  // the rope manager's knot list and end cone, as the plugin's WebDrawer loads them
    std::unique_ptr<Renderer> renderer;
    uint32_t nativeDraws = 0;
    uint32_t nativeWebDraws = 0;
    std::vector<NativeWeb> webs;
    float deltaTime = 1.0f / 60.0f;
    StandInPed ped;
    CameraAim aim;
    std::string hero, animGraph, msm2Dir, tuning, initAnimRng;
    std::unique_ptr<mh::GraphSwingAnim> swingAnim;
    std::unique_ptr<mh::Traversal> trav;
    std::unique_ptr<msm2::pose::SuitPose> suitPose;
    uint32_t clothTasks = 0;
    msm2::cloth::HeroGravity clothGravity;
    std::optional<msm2::cloth::Gravity> gravityCommand;
    bool active = false, stepped = false;
    float airTime = 0, cameraIdle;
    mh::Output o{};
    mh::Observed state{};
    mh::Mat4 cam{};
    float fov = 50.0f;
};

Game::Game(const GameSetup& s) : impl_(std::make_unique<Impl>(s)) {}
Game::~Game() = default;

namespace {

// TransitionSwim's request (mh::WaterEntry): the standalone has no water states and no swimming ped.
[[noreturn]] void waterStop(const mh::WaterEntry& w) {
    throw std::runtime_error(std::string("the hero entered water (") + w.state + "): the standalone has no water states");
}

// A hosted fall with nothing under it (mh::BelowAll): the plugin hands the ped to GTA; the standalone has no GTA ped.
[[noreturn]] void belowAllStop(const mh::BelowAll& b) {
    const mh::GVec g = mh::toGta(b.pos);
    char what[200];
    std::snprintf(what, sizeof what, "hosted %s below all geometry at %.1f %.1f %.1f (GTA): the plugin hands the ped to "
                  "GTA, the standalone has no GTA ped", b.state, g.x, g.y, g.z);
    throw std::runtime_error(what);
}

}  // namespace

bool Game::step(uint32_t frame, const mh::Pad& pad, float dt, double inputDt, const Enter* enter, bool armed) {
    Impl& i = *impl_;
    i.nativeDraws = 0;
    i.nativeWebDraws = 0;
    i.webs.clear();
    i.clothTasks = 0;
    i.gravityCommand.reset();
    i.deltaTime = dt;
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
        mh::Seed s{m(i.ped.pos), m(i.ped.vel), mh::toMsm2(mh::forwardOfHeading(i.ped.heading)), i.cam, i.airTime,
                   i.cameraIdle};
        s.externalFov = i.fov;  // as Host::seed: the natural hand-over activates from the shown camera
        s.graph = enter ? enter->graph : nullptr;
        s.swingTracker = enter ? enter->swingTracker : nullptr;
        s.swingCamera = enter ? enter->swingCamera : nullptr;
        mh::GameMxcsr game;
        if (enter && enter->jump) s.jump = enter->jump, s.forward = enter->forward, start = true;
        else if (enter && enter->perch) s.perch = true, s.perchCameraIdle = enter->perchCameraIdle, start = true;
        else if (enter && (enter->swing || enter->wallRun)) {
            s.swing = enter->swing;
            s.wallRun = enter->wallRun;
            s.pos = {enter->pos.x, enter->pos.y + mh::kPedOrigin, enter->pos.z};
            s.vel = enter->vel;
            s.forward = enter->forward;
            s.camera = enter->camera;
            s.externalFov = 0;
            start = true;
        }
        // MSM2 mode whenever no scripted entry waits (as the plugin's own entries): Idle on the ground, else Fall.
        else if (!armed) s.ground = i.ped.grounded, start = true;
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
            // TSE_HITS_EVERY=N: a GTA hit every N frames through Traversal::hit (the hit-reaction sweep of
            // freeplay_fuzz --hits): in turn a sniper bullet (Knockdown), a punch (Knockback), an explosion (Knockdown
            // with a HitDirection) and a pistol bullet (Twitch), the attacker 10 m from the hero.
            static const int hitsEvery = std::getenv("TSE_HITS_EVERY") ? std::atoi(std::getenv("TSE_HITS_EVERY")) : 0;
            if (hitsEvery > 0 && frame % uint32_t(hitsEvery) == 0) {
                const int k = int(frame / uint32_t(hitsEvery)) % 4;
                mh::HeroHit h;
                h.amount = 20.0f;
                h.attacker = k != 2;
                h.attackerPos = {i.state.pos.x + 10.0f * std::cos(0.7f * float(frame)), i.state.pos.y,
                                 i.state.pos.z + 10.0f * std::sin(0.7f * float(frame))};
                if (k == 0) h.type = h.category = 2, h.knockback = 5, h.knockbackAmount = 15.0f;
                if (k == 1) h.type = h.category = 1, h.knockback = 3, h.knockbackAmount = -1.0f;
                if (k == 2) h.type = h.category = 4, h.knockback = 5, h.knockbackAmount = 35.0f, h.hitDirection = {0.6f, 0.0f, 0.8f};
                if (k == 3) h.type = h.category = 2, h.knockback = 1, h.knockbackAmount = 15.0f;
                i.trav->hit(h);
            }
            const char* hitBefore = i.o.state;
            try {
                i.o = i.trav->step(dt, inputDt, pad, i.state, i.world);
                msm2host::takeActorEvents(), msm2host::takeSoundParameters(), msm2host::takeTraversalAudio(),
                    msm2host::takeImpactSounds(), msm2host::takeWamStarts();  // no MSM2 audio or log offline
                // TSE_HITS_LOG=FILE: one line per injected hit, the state it found and the state after the step.
                if (hitsEvery > 0 && frame % uint32_t(hitsEvery) == 0 && std::getenv("TSE_HITS_LOG")) {
                    if (FILE* lf = std::fopen(std::getenv("TSE_HITS_LOG"), "a")) {
                        std::fprintf(lf, "%u %s %s %s\n", frame, hitBefore ? hitBefore : "-", i.o.state ? i.o.state : "-",
                                     i.trav->hitNote().c_str());
                        std::fclose(lf);
                    }
                }
            } catch (const mh::WaterEntry& w) {
                waterStop(w);
            } catch (const mh::BelowAll& b) {
                belowAllStop(b);
            }
            // Idle's animation request is made by its first frame, not by OnEnter.
            // Evaluate only a missing entity pose at the class's existing native clock.
            if (!i.swingAnim->initializePose()) fatal("native traversal frame has no layer-0 pose source");
        }
        i.state = {i.o.pos, i.o.vel};
        i.ped.pos = g(i.o.pos), i.ped.vel = g(i.o.vel);
        i.ped.grounded = i.o.moverContactTime > 0.0f;
        i.ped.heading = mh::headingOf(mh::toGta(i.o.forward));
        i.cam = i.o.camera, i.fov = i.o.cameraFov;
    }
    if (i.stepped && i.o.webs) {
        if (const auto* pose = i.swingAnim->nativePose()) {
            mh::GameMxcsr game;
            // Rope slot refresh0xaab480 uses each igLoc matrix times the actual model actor matrix.
            const auto point = [&](const char* name) {
                const mh::Mat4 local = pose->Locator(i.swingAnim->nativeRig(), msm2::assets::NameHash(name));
                return mh::row(msm2::Mul(local, i.o.actor), 3);
            };
            const mh::WebRopes::Hand hands[2] = {
                {point("igLoc_LF_webStart"), point("igLoc_LF_gunAttach"), point("igLoc_LF_webAttach"),
                 point("igLoc_LF_webEnd")},
                {point("igLoc_RT_webStart"), point("igLoc_RT_gunAttach"), point("igLoc_RT_webAttach"),
                 point("igLoc_RT_webEnd")}};
            i.o.webs->update(hands, dt);
            i.o.webs->forEachLive([&](const msm2::webline::Rope& rope) {
                if (rope.count < 2) return;
                if (uint32_t(rope.count) > std::size(rope.pts)) fatal("native web point count exceeds rope storage");
                NativeWebKnots knots{uint32_t(rope.f878), {}, rope.f8a0};
                std::copy(std::begin(rope.copied), std::end(rope.copied), knots.values.begin());
                i.webs.push_back({uint32_t(rope.index) | (uint32_t(rope.gen) << 16),
                                  {rope.pts, size_t(rope.count)}, rope.width, rope.f870, rope.fixed_count != 0, knots});
            });
        }
    }
    if (i.stepped) {
        if (const auto* pose = i.swingAnim->nativePose()) {
            mh::GameMxcsr game;
            msm2::pose::Matrix actor;
            std::memcpy(&actor, &i.o.actor, sizeof actor);
            if (!i.suitPose) {
                const auto physics = msm2::cloth::LoadPhysicsConfig(i.suitArchives, msm2::animgraph::HeroActor(i.hero));
                i.suitPose = std::make_unique<msm2::pose::SuitPose>(
                    i.suitArchives, i.swingAnim->nativeRig(), i.look, pose->model, actor,
                    physics, msm2::cloth::HeroGravityModelsPlaced());
            }
            msm2::cloth::HeroGravityInput gravityInput;
            gravityInput.tmPresent = true;
            gravityInput.tmFlags801 = i.o.transitionFlags801;
            // Native106c260 root/default branch reads neither actor/controller nor scaled axes.
            // Axis/wind actor messages remain unhosted; never infer them from traversal state names.
            gravityInput.actorPresent = false;
            i.gravityCommand = msm2::cloth::HeroGravityUpdate(i.clothGravity, gravityInput);
            i.clothTasks = uint32_t(i.suitPose->Advance(pose->model, actor, dt, i.gravityCommand, {}));
        }
    }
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

void Game::render(const std::string& png) {
    if (!impl_->renderer) fatal("Game::render without setup.render");
    const NativeCharacter character = nativeCharacter();
    const auto stats = impl_->renderer->render(view(), impl_->cond, png, {},
                                               character.pose && character.previous ? &character : nullptr);
    impl_->nativeDraws = stats.nativeCharacterDraws;
    impl_->nativeWebDraws = stats.nativeWebDraws;
}

uint64_t Game::present() {
    if (!impl_->renderer) fatal("Game::present without setup.render");
    const NativeCharacter character = nativeCharacter();
    const uint64_t image = impl_->renderer->present(view(), impl_->cond, {},
                                                    character.pose && character.previous ? &character : nullptr);
    impl_->nativeDraws = impl_->renderer->lastStats().nativeCharacterDraws;
    impl_->nativeWebDraws = impl_->renderer->lastStats().nativeWebDraws;
    return image;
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
    traversal->webs().assets(i.webLook, i.world);
    mh::Seed seed{m(i.ped.pos), m(i.ped.vel), mh::toMsm2(mh::forwardOfHeading(i.ped.heading)),
                  i.cam, i.airTime, i.cameraIdle};
    seed.ground = i.ped.grounded;
    traversal->enter(seed, i.world);
    // Destroy the former traversal before its graph; construct/evaluate the replacement before changing Game.
    i.webs.clear();
    i.suitPose.reset();
    i.trav = std::move(traversal);
    i.swingAnim = std::move(graph);
    i.hero = hero;
    i.look = defaultLook(i.suitArchives, hero);
    i.nativeDraws = 0;
    i.nativeWebDraws = 0;
    i.o = {};
    i.clothTasks = 0;
    msm2::cloth::HeroGravityInit(i.clothGravity);
    i.gravityCommand.reset();
    i.state = {seed.pos, seed.vel};
    i.active = true;
    i.stepped = false;
}
void Game::wear(const msm2::SuitLook& look) {
    impl_->look = look;
    impl_->suitPose.reset();
    impl_->clothTasks = 0;
    impl_->gravityCommand.reset();
    impl_->nativeDraws = 0;
    impl_->nativeWebDraws = 0;
}

Camera Game::view() const {
    const Vec3 ce = cameraEye(), cf = cameraForward();
    return {ce, {ce.x + cf.x, ce.y + cf.y, ce.z + cf.z}, impl_->fov, 1280, 720, cameraUp()};
}

NativeCharacter Game::nativeCharacter() const {
    const Impl& i = *impl_;
    NativeCharacter c{&i.swingAnim->nativeRig(), nullptr, nullptr, {}, {}, &i.look, i.deltaTime};
    if (i.stepped) {
        c.pose = i.swingAnim->nativePose();
        c.previous = i.swingAnim->previousNativePose();
        std::memcpy(c.actor.data(), &i.o.actor, sizeof i.o.actor);
        std::memcpy(c.previousActor.data(), &i.o.previousActor, sizeof i.o.previousActor);
        c.webs = i.webs;
        c.suit = i.suitPose.get();
    }
    return c;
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
Vec3 Game::cameraUp() const { return g(mh::row(impl_->cam, 1)); }
float Game::fov() const { return impl_->fov; }
std::string Game::stairsRow() const { return impl_->trav ? impl_->trav->stairsRow() : std::string("-"); }
uint32_t Game::graphClass() const {
    const msm2::animgraph::Instance* layer0 = impl_->swingAnim->heroGraph().Current(0);
    return layer0 ? layer0->cls->hash() : 0u;
}
const msm2::animgraph::Graph& Game::graph() const { return impl_->swingAnim->hero(); }
Game::Playback Game::playback() const {
    const Impl& i = *impl_;
    const msm2::animgraph::Instance* shown = nullptr;
    // A request after Advance is the graph's Current at weight0; its predecessor still supplies the pose.
    const auto& layer = i.swingAnim->hero().Layer(0);
    for (auto in = layer.rbegin(); in != layer.rend(); ++in)
        if ((*in)->weight > 0) { shown = *in; break; }
    const bool playing = i.stepped && shown && i.swingAnim->nativePose();
    uint32_t webPoints = 0;
    for (const NativeWeb& web : i.webs) webPoints += uint32_t(web.points.size());
    uint32_t clothParts = 0;
    if (i.suitPose)
        for (size_t p = 0; p < i.suitPose->Parts(); ++p) clothParts += i.suitPose->Part(p).HasCloth();
    return {shown ? "msm2_graph" : nullptr, nullptr, playing, i.stepped && i.o.freeFall,
            i.stepped ? std::optional<float>(i.o.moverContactTime) : std::nullopt, i.stepped && i.o.wings,
            i.nativeDraws ? "msm2_native_pose" : "unrendered", i.nativeDraws,
            playing ? shown->cls->hash() : 0, playing ? shown->handle : 0, playing ? shown->weight : 0,
            i.nativeWebDraws, uint32_t(i.webs.size()), webPoints,
            i.suitPose ? uint32_t(i.suitPose->Parts()) : 0, clothParts, i.clothTasks, i.gravityCommand};
}
Game::CharacterFrame Game::characterFrame() const {
    const Impl& i = *impl_;
    return {i.swingAnim->nativePose(), i.swingAnim->previousNativePose(), i.o.actor, i.o.previousActor, i.stepped,
            i.suitPose.get()};
}
std::span<const audio::EngineAudio::Event> Game::audioEvents() const {
    if (!impl_->ambientAudio) return {};
    return std::span(impl_->ambientAudio->host.events).subspan(impl_->audioBefore);
}

}  // namespace tse
