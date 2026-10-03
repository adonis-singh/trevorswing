// tse_play: the standalone engine played live, the player's gamepad (tse::LivePad) driving tse::Game in an SDL window.
//   tse_play <cache> <ipl_active.txt> <volumes.tsvol> x y z heading --gta <GTA dir> --msm2 <MSM2 dir> --tuning <.tst>
//            --anim-graph <data/anim/graph> [--cond 1300_EXTRASUNNY] [--audio <export dir>] [--frames N]
// --msm2 is the player's Marvel's Spider-Man 2 install: the suit menu (tse::SuitMenu, Start) reads its catalogue and
// keeps the choice in SDL's per-user folder (SDL_GetPrefPath), suit.txt; the game pauses while the menu is open.
// The renderer draws into its own output image, which SDL's Vulkan renderer (on the renderer's device and queue)
// draws into the window with the menu over it: no readback. One game step of 1/60 s per shown frame: while a frame takes longer than that, game time runs slower than real
// time. --frames quits after N frames (with SDL_VIDEO_DRIVER=offscreen, a run without a display). Prints the mean
// frame time on exit. The window closes on its close button or the gamepad's Back.
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "game.h"
#include "live_pad.h"
#include "suit_menu.h"
#include "tse/gta_image.h"
#include "tse/simd.h"

using namespace tse;
namespace mh = msm2host;

int main(int argc, char** argv) {
    simd::setcsr(kGtaMxcsr);
    if (argc < 14)
        fatal("usage: tse_play <cache> <ipl_active.txt> <volumes.tsvol> x y z heading --gta <dir> --tuning <.tst> "
              "--anim-graph <dir> [--cond HHMM_WEATHER] [--audio <export dir>] [--frames N]");
    GameSetup setup;
    setup.cache = argv[1], setup.iplActive = argv[2], setup.volumes = argv[3];
    setup.pos = {std::stof(argv[4]), std::stof(argv[5]), std::stof(argv[6])};
    setup.heading = std::stof(argv[7]);
    setup.cond.hour = 13, setup.cond.minute = 0, setup.cond.weather = "EXTRASUNNY";
    setup.render = true;
    setup.nativeGround = true;
    long frames = -1;
    for (int i = 8; i + 1 < argc; i += 2) {
        const std::string k = argv[i], v = argv[i + 1];
        if (k == "--gta") setup.gtaDir = v;
        else if (k == "--msm2") setup.msm2Dir = v;
        else if (k == "--tuning") setup.tuning = v;
        else if (k == "--anim-graph") setup.animGraph = v;
        else if (k == "--audio") setup.audioDir = v;
        else if (k == "--frames") frames = std::stol(v);
        else if (k == "--cond") setup.cond.hour = std::stoi(v.substr(0, 2)), setup.cond.minute = std::stoi(v.substr(2, 2)), setup.cond.weather = v.substr(5);
        else fatal("unknown option " + k);
    }
    if (setup.gtaDir.empty()) fatal("--gta is required");
    if (setup.msm2Dir.empty()) fatal("--msm2 is required");
    if (setup.tuning.empty()) fatal("--tuning is required");
    if (setup.animGraph.empty()) fatal("--anim-graph is required");

    if (!SDL_Init(SDL_INIT_VIDEO)) fatal(std::string("SDL video: ") + SDL_GetError());
    SDL_Window* window = SDL_CreateWindow("trevorswing", 1280, 720, SDL_WINDOW_VULKAN);
    if (!window) fatal(std::string("SDL window: ") + SDL_GetError());
    Uint32 extensionCount = 0;
    const char* const* extensions = SDL_Vulkan_GetInstanceExtensions(&extensionCount);
    if (!extensions) fatal(std::string("SDL Vulkan extensions: ") + SDL_GetError());
    setup.instanceExtensions.assign(extensions, extensions + extensionCount);
    LivePad live;
    char* prefs = SDL_GetPrefPath("trevorswing", "tse_play");
    if (!prefs) fatal(std::string("SDL pref path: ") + SDL_GetError());
    const msm2::assets::Archives msm2(setup.msm2Dir);
    SuitMenu menu(msm2, std::string(prefs) + "suit.txt");
    SDL_free(prefs);
    setup.hero = menu.choice().hero == msm2::Hero::Peter ? "peter" : "miles";
    const auto heroIndex = int(menu.choice().hero);
    const msm2::Suit* worn = menu.choice().suit[heroIndex];
    const msm2::SuitVariant* colour = menu.choice().variant[heroIndex];
    setup.suit = msm2::ResolveSuit(msm2, *worn, colour);
    Game game(setup);

    const RenderDevice dev = game.renderDevice();
    VkSurfaceKHR surface;
    if (!SDL_Vulkan_CreateSurface(window, static_cast<VkInstance>(dev.instance), nullptr, &surface))
        fatal(std::string("SDL Vulkan surface: ") + SDL_GetError());
    const SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_RENDERER_CREATE_NAME_STRING, "vulkan");
    SDL_SetPointerProperty(props, SDL_PROP_RENDERER_CREATE_WINDOW_POINTER, window);
    SDL_SetPointerProperty(props, SDL_PROP_RENDERER_CREATE_VULKAN_INSTANCE_POINTER, dev.instance);
    SDL_SetNumberProperty(props, SDL_PROP_RENDERER_CREATE_VULKAN_SURFACE_NUMBER, static_cast<Sint64>(reinterpret_cast<uintptr_t>(surface)));
    SDL_SetPointerProperty(props, SDL_PROP_RENDERER_CREATE_VULKAN_PHYSICAL_DEVICE_POINTER, dev.physicalDevice);
    SDL_SetPointerProperty(props, SDL_PROP_RENDERER_CREATE_VULKAN_DEVICE_POINTER, dev.device);
    SDL_SetNumberProperty(props, SDL_PROP_RENDERER_CREATE_VULKAN_GRAPHICS_QUEUE_FAMILY_INDEX_NUMBER, dev.queueFamily);
    SDL_SetNumberProperty(props, SDL_PROP_RENDERER_CREATE_VULKAN_PRESENT_QUEUE_FAMILY_INDEX_NUMBER, dev.queueFamily);
    SDL_SetNumberProperty(props, SDL_PROP_RENDERER_CREATE_PRESENT_VSYNC_NUMBER, 1);
    SDL_Renderer* screen = SDL_CreateRendererWithProperties(props);
    SDL_DestroyProperties(props);
    if (!screen) fatal(std::string("SDL Vulkan renderer: ") + SDL_GetError());
    SDL_Texture* frame = nullptr;  // the renderer's output image, wrapped after the first frame

    // the first frame streams in the world around the player, so it is timed apart from the rest
    const auto t0 = std::chrono::steady_clock::now();
    auto t1 = t0;
    long n = 0;
    for (bool quit = false; !quit && n != frames; n++) {
        for (SDL_Event e; SDL_PollEvent(&e);)
            if (e.type == SDL_EVENT_QUIT) quit = true;
        mh::Pad pad = live.read();
        if (pad.buttons & mh::Pad::Back) quit = true;
        const bool menuWasOpen = menu.open();
        menu.input(pad);
        game.selectHero(menu.choice().hero == msm2::Hero::Peter ? "peter" : "miles");
        const auto choiceIndex = int(menu.choice().hero);
        if (worn != menu.choice().suit[choiceIndex] || colour != menu.choice().variant[choiceIndex]) {
            worn = menu.choice().suit[choiceIndex];
            colour = menu.choice().variant[choiceIndex];
            game.wear(msm2::ResolveSuit(msm2, *worn, colour));
        }
        if (!menuWasOpen && !menu.open()) {
            pad.buttons &= ~mh::Pad::Start;
            game.step(static_cast<uint32_t>(n), pad, 1.0f / 60.0f, nullptr, false);
            const uint64_t image = game.present();
            if (!frame) {
                const SDL_PropertiesID tp = SDL_CreateProperties();
                SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_VULKAN_TEXTURE_NUMBER, static_cast<Sint64>(image));
                SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_RGBA32);
                SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, 1280);
                SDL_SetNumberProperty(tp, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, 720);
                frame = SDL_CreateTextureWithProperties(screen, tp);
                SDL_DestroyProperties(tp);
                if (!frame || !SDL_SetTextureBlendMode(frame, SDL_BLENDMODE_NONE)) fatal(std::string("SDL frame texture: ") + SDL_GetError());
            }
        }
        if (frame) SDL_RenderTexture(screen, frame, nullptr, nullptr);
        menu.draw(screen);
        SDL_RenderPresent(screen);
        if (n == 0) t1 = std::chrono::steady_clock::now();
    }
    const auto t2 = std::chrono::steady_clock::now();
    const double first = std::chrono::duration<double, std::milli>(t1 - t0).count(), rest = std::chrono::duration<double, std::milli>(t2 - t1).count();
    std::printf("%ld frames in %.1f s: first %.0f ms, then %.1f ms per frame\n", n, (first + rest) / 1000.0, first, n > 1 ? rest / (n - 1) : 0.0);
    SDL_DestroyTexture(frame);
    SDL_DestroyRenderer(screen);
    SDL_Vulkan_DestroySurface(static_cast<VkInstance>(dev.instance), surface, nullptr);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
