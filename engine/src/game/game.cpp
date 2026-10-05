#include "game.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <unordered_set>

#include "answers.h"
#include "boot.h"
#include "coords.h"
#include "engine_world.h"
#include "mxcsr.h"
#include "ported.h"
#include "swing_anim_graph.h"
#include "webropes.h"
#include "msm2/suit_pose.h"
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
#include "msm2_file_system.h"
#include "msm2_threads.h"
#include "msm2_graphics.h"
#include "msm2_jobs.h"
#include "msm2_platform.h"
#include "msm2/asset_frame.h"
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
          aim(s.aim),
          zipHands(s.zipHands),
          nativeGround(s.nativeGround),
          hero(s.hero), animGraph(s.animGraph), msm2Dir(s.msm2Dir), tuning(s.tuning), initAnimRng(s.initAnimRng),
          cameraIdle(s.cameraIdle) {
        if (hero != "peter" && hero != "miles") fatal("hero must be peter or miles");
        if (!nativeSettings.initializeSettings())
            fatal("native Actor settings: " + nativeSettings.settings().parseFailure());
        actorHeaps=std::make_unique<Msm2ActorHeaps>(nativeSettings);
        if(!actorHeaps->initialize())fatal("native Actor heap startup failed");
        nativeSettings.registerMainThread();
        actorScratch=std::make_unique<Msm2ActorScratch>(nativeSettings,*actorHeaps);
        if(!actorScratch->initialize())fatal("native Actor Scratch startup failed");
        if(!actorHeaps->initializeAssets())fatal("native Small/Large AssetHeap startup failed");
        if(s.actorLoad) {
            //2a6bcd0 pre-init: FileSystem 2a418d0 follows InitAllocator, then Localization's blocking first load.
            threads=std::make_unique<Msm2Threads>(nativeSettings);
            threads->registerMain();  //2949d0, a static initializer in the shipped game
            const auto& physics=nativeSettings.settings().physics().b;
            jobs=std::make_unique<Msm2Jobs>(nativeSettings,*actorHeaps,*actorScratch,*threads,
                                            Msm2Jobs::Physics{physics[4],physics[5],physics[0xb8]});
            jobs->detectCpu();  //3175880 (WinMain) runs 31f35e0 before it creates the logger and graphics
            graphics=std::make_unique<Msm2Graphics>();  //3175880's graphics object (3178cd0), before pre-init
            //2a6bcd0 after InitAllocator 2af3fa0: thread topology 2a6ded0, JobScheduler 2a6cef0, then FileSystem.
            if(!jobs->initializeTopology())fatal("MSM2 thread topology 2a6ded0 returned 0");
            if(!jobs->initializeScheduler())fatal("MSM2 JobScheduler startup 2a6cef0 returned 0");
            actorScratch->setWorkerScratch([this]{return jobs->workerScratch();});
            fileSystem=std::make_unique<Msm2FileSystem>(nativeSettings,*actorHeaps,*threads,
                *reinterpret_cast<const int32_t*>(jobs->affinity().b+0x10),s.msm2Dir);
            if(!fileSystem->initialize())fatal("MSM2 FileSystem startup 2a418d0 returned 0");
            platform=std::make_unique<Msm2Platform>(s.platformSettings.empty()?Msm2Platform::defaultPath():s.platformSettings);
            SelectLanguages(nativeSettings,*fileSystem,*platform);  //application vf2 3507670 -> 3507b20
            cryptors=std::make_unique<Msm2Cryptors>(nativeSettings.image().imageBase());  //static initializer 25e230
            if(!cryptors->initialize())fatal("MSM2 BCryptor startup 29e6c40 returned 0");
        }
        actorRegistry=std::make_unique<Msm2ComponentRegistry>(nativeSettings,*actorHeaps,*actorScratch);
        if(!actorRegistry->initialize())fatal("native Actor component registry startup failed");
        //Model resource startup precedes scene/window drawing and uses the same
        //physical device even during headless simulation. All borrowers die first.
        graphicsDevice=std::make_unique<GraphicsDevice>(s.instanceExtensions);
        actorResources=std::make_unique<Msm2ActorResources>(nativeSettings,*actorHeaps);
        if(s.actorLoad) {
            startupHost=std::make_unique<StartupHost>(*this);
            fileSystem->setAssetLoader(*startupHost);
            //2a6bcd0: 295dae0(0x8000) registers the LocalizationAssetManager, whose vf0 acquires the localization asset.
            if(!actorResources->start(0x8000,*startupHost))fatal("MSM2 asset manager startup 295dae0(0x8000) returned 0");
            //2a6bfa2: 2adce20 acquires the localization asset, then blocking asset frames until it is no longer pending.
            actorResources->acquireLocalization(*startupHost);
            uint32_t frames=0;
            while(actorResources->localizationPending()) {actorResources->frame(1,*startupHost);++frames;}
            // 2960330 marks a placed record 4; anything else here means the load failed.
            const uint8_t* record=actorResources->localizationRecord();
            if(record[0]!=4)fatal("MSM2 localization asset did not load (record state "+std::to_string(record[0])+")");
            uint32_t leading;std::memcpy(&leading,record+0x30,4);
            std::fprintf(stderr,"MSM2 localization asset loaded after %u blocking asset frames (section d540a903 word %u)\n",
                         frames,leading);
        } else {
            archiveLanguages.initialize(nativeSettings.settings().assetManager()); //295dae0 prefix, before selected entries.
            if(!actorResources->initialize())fatal("native Actor resource manager startup failed");
        }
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
        msm2::cloth::HeroGravityInit(clothGravity);
    }

    ~Impl() {
        jobs.reset();  // 2a6e690: workers stop before the heaps, Scratch and threads they use
        // MSM2's FileSystem shutdown (2a421d0/ArchiveFileSystem vf2) never stops its IO threads; they stay parked
        // until the process ends. Their state and thread records therefore live for the process too.
        fileSystem.release();
        threads.release();
    }

    Boot boot;
    // Actual authored capacities and heap budgets for native Actor creation.
    Msm2SettingsHost nativeSettings;
    msm2::assets::ArchiveLanguages archiveLanguages;
    std::unique_ptr<GraphicsDevice> graphicsDevice;
    std::unique_ptr<Msm2ActorHeaps> actorHeaps;
    std::unique_ptr<Msm2Threads> threads;
    std::unique_ptr<Msm2Jobs> jobs;
    std::unique_ptr<Msm2FileSystem> fileSystem;
    std::unique_ptr<Msm2Platform> platform;
    std::unique_ptr<Msm2Cryptors> cryptors;
    std::unique_ptr<Msm2Graphics> graphics;
    int32_t applicationPhase=0;  //application ac3b7c0 +8b8: its constructor 2af5e30 writes 0
    // 295dae0's and 295e980's view of the rest of the Game.
    struct StartupHost final : Msm2AssetFrameHost,Msm2AssetLoaderHost,Msm2MainHeap {
        Impl& game;
        uint8_t render;
        explicit StartupHost(Impl& owner):game(owner),render(owner.nativeSettings.settings().renderEnable()) {}
        std::optional<msm2::assets::ArchiveLanguageState> locale;
        void applyLanguages(const uint8_t*) override {
            game.archiveLanguages.initialize(game.nativeSettings.settings().assetManager());
            // bd0ef80 is the FileSystem's live dx_scrnrdr identity (its vf0 wrote it), not the installed copy.
            const auto selected=game.archiveLanguages.state();
            locale.emplace(msm2::assets::ArchiveLanguageState{selected.primary,selected.secondary,game.fileSystem->streamingIdentity()});
        }
        void setLoadCallback(uint64_t callback,void* context) override {game.fileSystem->setLoadCallback(callback,context);}
        void* workerScratchProbe(msm2::scratch::Header&) override {return game.fileSystem->scratchProbe();}
        msm2::scratch::Header& scratch() override {return game.actorScratch->header();}
        int64_t counter() override {return PerformanceCounter();}
        const uint8_t& renderEnable() override {return render;}
        const msm2::assets::Archives& archives() override {return game.suitArchives;}
        const msm2::assets::ArchiveLanguageState& languages() override {
            if(!locale)throw std::logic_error("MSM2 asset startup reads languages before 295dae0 applied them");
            return *locale;
        }
        Msm2ActorScratch& actorScratch() override {return *game.actorScratch;}
        double frequency() override {return PerformanceFrequency();}
        const uint8_t* displaySettings() override {return game.graphics->liveDisplay();}
        uint32_t refreshRate(const uint8_t* settings) override {return game.graphics->refreshRate(settings);}
        void requestLoads(const void* request) override {game.fileSystem->requestLoads(request,*game.actorScratch,languages());}
        void submitReads() override {game.fileSystem->submitReads();}
        msm2::actor::AssetPostState postState() override {return game.fileSystem->postState();}
        const int32_t& readsPending() override {return game.fileSystem->readsPending();}
        const void* const* versionLabels() override {return game.fileSystem->versionLabels();}
        const int32_t& applicationPhase() override {return game.applicationPhase;}
        const uint64_t& mainHeap() override {return game.fileSystem->mainHeap();}
        msm2::actor::AssetLoaderData& loader() override {return game.actorResources->loaderData();}
        uint8_t loadCallback(uint64_t callback,void* job,const void* header,void* context) override {
            return game.actorResources->loadCallback(callback,job,header,context,*this);
        }
        void* allocateMain(uint64_t bytes,const char* purpose) override {return game.fileSystem->allocateMain(bytes,purpose);}
        void flushJobQueue() override {game.jobs->flushJobQueue();}
        void waitForRender() override {game.jobs->waitForRender(false);}
        void waitIdle() override {game.jobs->waitIdle();}
    };
    std::unique_ptr<StartupHost> startupHost;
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
    std::unique_ptr<Renderer> renderer;
    uint32_t nativeDraws = 0;
    uint32_t nativeWebDraws = 0;
    std::vector<NativeWeb> webs;
    float deltaTime = 1.0f / 60.0f;
    StandInPed ped;
    CameraAim aim;
    std::string zipHands;
    bool nativeGround;
    std::string hero, animGraph, msm2Dir, tuning, initAnimRng;
    std::unique_ptr<mh::GraphSwingAnim> swingAnim;
    std::unique_ptr<mh::Traversal> trav;
    std::unique_ptr<msm2::pose::SuitPose> suitPose;
    uint32_t clothTasks = 0;
    msm2::cloth::HeroGravity clothGravity;
    std::optional<msm2::cloth::Gravity> gravityCommand;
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
        bool press = pad.rt > 0.12f && i.rtPrev <= 0.12f;
        i.rtPrev = pad.rt;
        mh::Seed s{m(i.ped.pos), m(i.ped.vel), mh::toMsm2(mh::forwardOfHeading(i.ped.heading)), i.cam, i.airTime,
                   i.cameraIdle};
        s.externalFov = i.fov;  // as Host::seed: the natural hand-over activates from the shown camera
        s.zipHands = i.zipHands;
        s.graph = enter ? enter->graph : nullptr;
        s.swingTracker = enter ? enter->swingTracker : nullptr;
        s.swingCamera = enter ? enter->swingCamera : nullptr;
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
            s.externalFov = 0;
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
            // Idle's animation request is made by its first frame, not by OnEnter.
            // Evaluate only a missing entity pose at the class's existing native clock.
            if (!i.swingAnim->initializePose()) fatal("native traversal frame has no layer-0 pose source");
        }
        i.state = {i.o.pos, i.o.vel};
        i.ped.pos = g(i.o.pos), i.ped.vel = g(i.o.vel);
        i.ped.grounded = i.o.moverContactTime > 0.0f;
        i.ped.heading = mh::headingOf(mh::toGta(i.o.forward));
        i.cam = i.o.camera, i.fov = i.o.cameraFov;
        if (i.o.grounded || i.o.cancelled) {
            i.active = false;
            i.rtPrev = 1;
        }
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
                {point("igLoc_LF_webStart"), point("igLoc_LF_gunAttach"), point("igLoc_LF_webAttach")},
                {point("igLoc_RT_webStart"), point("igLoc_RT_gunAttach"), point("igLoc_RT_webAttach")}};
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
    mh::Seed seed{m(i.ped.pos), m(i.ped.vel), mh::toMsm2(mh::forwardOfHeading(i.ped.heading)),
                  i.cam, i.airTime, i.cameraIdle};
    seed.ground = i.nativeGround && i.ped.grounded;
    seed.zipHands = i.zipHands;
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
    i.stepped = i.groundPrev = false;
    i.rtPrev = 1;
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
            i.stepped ? std::optional<float>(i.o.moverContactTime) : std::nullopt,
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
