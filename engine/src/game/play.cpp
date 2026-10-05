// tse_play: the standalone engine played live, the player's gamepad (tse::LivePad) driving tse::Game in an SDL window.
//   tse_play <cache> <ipl_active.txt> <volumes.tsvol> x y z heading --gta <GTA dir> --msm2 <MSM2 dir> --tuning <.tst>
//            --anim-graph <data/anim/graph> [--cond 1300_EXTRASUNNY] [--audio <export dir>] [--frames N] [--trace <csv>]
// --msm2 is the player's Marvel's Spider-Man 2 install: the suit menu (tse::SuitMenu, Start) reads its catalogue and
// keeps the choice in SDL's per-user folder (SDL_GetPrefPath), suit.txt; the game pauses while the menu is open.
// The renderer draws into its own output image, which SDL's Vulkan renderer (on the renderer's device and queue)
// draws into the window with the menu over it: no readback. One game step of 1/60 s per shown frame: while a frame takes longer than that, game time runs slower than real
// time. --frames quits after N frames (an actual Vulkan presentation display is required). Prints the mean
// frame time on exit. The window closes on its close button or the gamepad's Back.
#include <SDL3/SDL.h>

#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "game.h"
#include "live_pad.h"
#include "suit_menu.h"
#include "msm2/pose.h"
#include "tse/gta_image.h"
#include "tse/simd.h"
#include "tse/platform_window.h"

using namespace tse;
namespace mh = msm2host;

int main(int argc, char** argv) {
    simd::setcsr(kGtaMxcsr);
    if (argc < 14)
        fatal("usage: tse_play <cache> <ipl_active.txt> <volumes.tsvol> x y z heading --gta <dir> --tuning <.tst> "
              "--anim-graph <dir> [--cond HHMM_WEATHER] [--audio <export dir>] [--frames N] [--trace <csv>]");
    GameSetup setup;
    setup.cache = argv[1], setup.iplActive = argv[2], setup.volumes = argv[3];
    setup.pos = {std::stof(argv[4]), std::stof(argv[5]), std::stof(argv[6])};
    setup.heading = std::stof(argv[7]);
    setup.cond.hour = 13, setup.cond.minute = 0, setup.cond.weather = "EXTRASUNNY";
    setup.render = true;
    setup.nativeGround = true;
    long frames = -1;
    std::string tracePath;
    for (int i = 8; i + 1 < argc; i += 2) {
        const std::string k = argv[i], v = argv[i + 1];
        if (k == "--gta") setup.gtaDir = v;
        else if (k == "--msm2") setup.msm2Dir = v;
        else if (k == "--tuning") setup.tuning = v;
        else if (k == "--anim-graph") setup.animGraph = v;
        else if (k == "--audio") setup.audioDir = v;
        else if (k == "--frames") frames = std::stol(v);
        else if (k == "--trace") tracePath = v;
        else if (k == "--cond") setup.cond.hour = std::stoi(v.substr(0, 2)), setup.cond.minute = std::stoi(v.substr(2, 2)), setup.cond.weather = v.substr(5);
        else fatal("unknown option " + k);
    }
    if (setup.gtaDir.empty()) fatal("--gta is required");
    if (setup.msm2Dir.empty()) fatal("--msm2 is required");
    if (setup.tuning.empty()) fatal("--tuning is required");
    if (setup.animGraph.empty()) fatal("--anim-graph is required");
    std::unique_ptr<FILE, decltype(&std::fclose)> trace(nullptr, &std::fclose);
    if (!tracePath.empty()) {
        trace.reset(std::fopen(tracePath.c_str(), "w"));
        if (!trace) fatal("live trace: " + std::string(std::strerror(errno)));
        std::fputs("display_frame,simulation_frame,simulation_steps,stepped,menu_open,focus,native_connected,native_packet,buttons,lt,rt,lx,ly,rx,ry,hero,host,state,grounded,x,y,z,vx,vy,vz,cam_x,cam_y,cam_z,cam_fx,cam_fy,cam_fz,cam_ux,cam_uy,cam_uz,fov,anim_playing,graph_class,native_playback_class,native_playback_handle,native_playback_weight,native_character_draws,pose_source,pose_joints,prior_pose_joints,frame_ms,gameplay_buttons,input_ms,step_ms,scene_ms,presenter_draw_ms,menu_draw_ms,present_ms\n", trace.get());
    }

    PlatformWindow window({"trevorswing",1280,720,{}, {}});
    setup.instanceExtensions = window.instanceExtensions();
    LivePad live;
    live.inputAllowed(window.state().keyboardFocus);
    setup.nativeInput = &live;
    char* prefs = SDL_GetPrefPath("trevorswing", "tse_play");
    if (!prefs) fatal(std::string("SDL pref path: ") + SDL_GetError());
    const msm2::assets::Archives msm2(setup.msm2Dir);
    // Destruction order: menu textures, presenter, Game's device, archives/window.
    std::unique_ptr<Game> gameOwner;
    std::unique_ptr<WindowPresenter> presenterOwner;
    SuitMenu menu(msm2, std::string(prefs) + "suit.txt");
    SDL_free(prefs);
    setup.hero = menu.choice().hero == msm2::Hero::Peter ? "peter" : "miles";
    const auto heroIndex = int(menu.choice().hero);
    const msm2::Suit* worn = menu.choice().suit[heroIndex];
    const msm2::SuitVariant* colour = menu.choice().variant[heroIndex];
    setup.suit = msm2::ResolveSuit(msm2, *worn, colour);
    gameOwner = std::make_unique<Game>(setup);
    Game& game = *gameOwner;
    presenterOwner = std::make_unique<WindowPresenter>(window,game.renderDevice());
    WindowPresenter& presenter = *presenterOwner;
    uint64_t image = 0;

    // the first frame streams in the world around the player, so it is timed apart from the rest
    const auto t0 = std::chrono::steady_clock::now();
    auto t1 = t0;
    long n = 0;
    uint32_t simulationFrame = 0;
    uint32_t menuHeld = 0;
    constexpr uint32_t menuButtons = mh::Pad::Start | mh::Pad::LB | mh::Pad::RB | mh::Pad::Up | mh::Pad::Down |
                                    mh::Pad::Left | mh::Pad::Right | mh::Pad::A | mh::Pad::B;
    for (bool quit = false; !quit && n != frames; n++) {
        const auto frameStart = std::chrono::steady_clock::now();
        while (const auto event = PlatformWindow::pollEvent())
            if (event->kind == WindowEventKind::Quit ||
                (event->kind == WindowEventKind::Close && event->window == window.handle())) quit = true;
        live.inputAllowed(window.state().keyboardFocus);
        mh::Pad pad = live.read();
        const mh::Pad observedPad = pad;
        if (pad.buttons & mh::Pad::Back) quit = true;
        const bool menuWasOpen = menu.open();
        menu.input(pad);
        // A held menu confirmation must be released before it can become a gameplay press.
        menuHeld &= pad.buttons;
        if (menuWasOpen || menu.open()) menuHeld |= pad.buttons & menuButtons;
        pad.buttons &= ~menuHeld;
        game.selectHero(menu.choice().hero == msm2::Hero::Peter ? "peter" : "miles");
        const auto choiceIndex = int(menu.choice().hero);
        if (worn != menu.choice().suit[choiceIndex] || colour != menu.choice().variant[choiceIndex]) {
            worn = menu.choice().suit[choiceIndex];
            colour = menu.choice().variant[choiceIndex];
            game.wear(msm2::ResolveSuit(msm2, *worn, colour));
        }
        const uint32_t observedFrame = simulationFrame;
        const bool stepped = !menuWasOpen && !menu.open();
        const auto stepStart = trace ? std::chrono::steady_clock::now() : frameStart;
        auto stepEnd = stepStart;
        auto sceneEnd = stepStart;
        if (stepped) {
            pad.buttons &= ~mh::Pad::Start;
            // Game's translated timer uses this frame as QPC; menu presentation must not advance it.
            game.step(simulationFrame++, pad, 1.0f / 60.0f, 1.0 / 60.0, nullptr, false);
            if (trace) stepEnd = std::chrono::steady_clock::now();
            image = game.present();
            if (trace) sceneEnd = std::chrono::steady_clock::now();
        }
        presenter.draw(image,1280,720);
        const auto drawEnd = trace ? std::chrono::steady_clock::now() : frameStart;
        menu.draw(static_cast<SDL_Renderer*>(presenter.uiRenderer()));
        const auto menuEnd = trace ? std::chrono::steady_clock::now() : frameStart;
        presenter.present();
        const auto presentEnd = trace ? std::chrono::steady_clock::now() : frameStart;
        if (trace) {
            const auto input = live.snapshot(0);
            const auto playback = game.playback();
            const auto character = game.characterFrame();
            const auto& ped = game.ped();
            const char* host = game.host();
            const char* state = game.state();
            const Vec3 eye = game.cameraEye(), forward = game.cameraForward(), up = game.cameraUp();
            const double elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - frameStart).count();
            // Menu frames present the retained image; they have no new simulation or character draw.
            std::fprintf(trace.get(), "%ld,%lld,%u,%d,%d,%d,%d,%u,%u,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%s,%s,%s,%d,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g",
                         n, stepped ? static_cast<long long>(observedFrame) : -1ll, simulationFrame, stepped, menu.open(), window.state().keyboardFocus,
                         input.connected, input.state.packet, observedPad.buttons, observedPad.lt, observedPad.rt, observedPad.lx, observedPad.ly, observedPad.rx, observedPad.ry,
                         game.hero().c_str(), host ? host : "", state ? state : "", ped.grounded, ped.pos.x, ped.pos.y, ped.pos.z, ped.vel.x, ped.vel.y, ped.vel.z);
            std::fprintf(trace.get(), ",%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g",
                         eye.x, eye.y, eye.z, forward.x, forward.y, forward.z, up.x, up.y, up.z, game.fov());
            std::fprintf(trace.get(), ",%d,0x%08x,0x%08x,%u,%.9g,%u,%s,%zu,%zu,%.9g,%u",
                         stepped && playback.playing, game.graphClass(), stepped ? playback.nativePlaybackClass : 0u,
                         stepped ? playback.nativePlaybackHandle : 0u, stepped ? playback.nativePlaybackWeight : 0.0f,
                         stepped ? playback.nativeCharacterDraws : 0u, stepped ? playback.poseSource : "retained_image",
                         character.current ? character.current->model.size() : 0, character.previous ? character.previous->model.size() : 0, elapsed, stepped ? pad.buttons : 0u);
            const auto milliseconds = [](auto end, auto begin) {
                return std::chrono::duration<double, std::milli>(end - begin).count();
            };
            // Scene covers preparation/submission and prior-slot waits; SDL present also waits on queued GPU work.
            std::fprintf(trace.get(), ",%.9g,%.9g,%.9g,%.9g,%.9g,%.9g\n",
                         milliseconds(stepStart, frameStart), milliseconds(stepEnd, stepStart), milliseconds(sceneEnd, stepEnd),
                         milliseconds(drawEnd, sceneEnd), milliseconds(menuEnd, drawEnd), milliseconds(presentEnd, menuEnd));
            if (std::fflush(trace.get()) != 0) fatal("live trace: " + std::string(std::strerror(errno)));
        }
        if (n == 0) t1 = std::chrono::steady_clock::now();
    }
    const auto t2 = std::chrono::steady_clock::now();
    const double first = std::chrono::duration<double, std::milli>(t1 - t0).count(), rest = std::chrono::duration<double, std::milli>(t2 - t1).count();
    std::printf("%ld frames in %.1f s: first %.0f ms, then %.1f ms per frame\n", n, (first + rest) / 1000.0, first, n > 1 ? rest / (n - 1) : 0.0);
    return 0;
}
