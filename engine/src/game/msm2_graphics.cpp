#include "msm2_graphics.h"
#include "msm2/graphics_settings.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace tse {
namespace graphics=msm2::platform::graphics;
namespace {
[[noreturn]] void Unported(const char* what) {
    throw std::logic_error(std::string("MSM2 graphics before PreInit 317c750 does not reach ")+what);
}
// The Nixxes singletons as 3175880 has created them so far. Outputs stay empty until PreInit enumerates them.
struct Host final : graphics::Services {
    bool steam=false,displayManager=false;
    std::vector<graphics::Monitor> outputs;
    void Log(uint32_t,uint32_t) override {Unported("the logger (vf9)");}
    bool PlatformReady() override {return true;}  //3176100: c1c4938 is 3175880's first singleton
    std::vector<graphics::Monitor>& Monitors() override {
        if(!displayManager)throw std::logic_error("MSM2 graphics asks the display manager before 3175880 created it");
        return outputs;
    }
    bool DisplayManagerPresent() override {return displayManager;}
    bool CurrentFrequency(void*,uint32_t&) override {Unported("an output's EnumDisplaySettingsW");}
    // GetSystemMetrics in MSM2's per-monitor DPI-aware process (manifest dpiAware True/PM): the primary display in
    // physical pixels.
    int32_t SystemMetric(int32_t index) override {
        if(index!=0&&index!=1)Unported("GetSystemMetrics other than SM_CXSCREEN/SM_CYSCREEN");
        const SDL_DisplayID primary=SDL_GetPrimaryDisplay();
        if(!primary)throw std::runtime_error(std::string("SDL primary display: ")+SDL_GetError());
        const SDL_DisplayMode* mode=SDL_GetDesktopDisplayMode(primary);
        if(!mode)throw std::runtime_error(std::string("SDL desktop display mode: ")+SDL_GetError());
        return int32_t(std::lround(float(index==0?mode->w:mode->h)*mode->pixel_density));
    }
    bool IntersectRect(std::array<int32_t,4>&,const std::array<int32_t,4>&,const std::array<int32_t,4>&) override {
        Unported("IntersectRect");
    }
    bool SteamPresent() override {return steam;}
    bool BigPicture() override {Unported("NxSteamImpl vf24");}
    bool SteamDeck() override {Unported("NxSteamImpl vf25");}
    bool ProviderPresent() override {return false;}  //c1c4910 is null until 3178cd0 returns; PreInit sets +798 later
    void ProviderPreset(int32_t&,int32_t&,uint8_t&,uint8_t&,int32_t&,int32_t&) override {Unported("provider vf9 2af5440");}
    bool ProviderFeature(uint32_t) override {Unported("provider vf2");}
    bool GraphicsQuery(uint32_t) override {Unported("the graphics object's own queries");}
    int32_t RayTracingTier() override {Unported("vf52 (device +10)");}
    bool UpscalerSupports(int32_t) override {Unported("the upscaler");}
    bool UpscalerQuery() override {Unported("the upscaler");}
    bool LatencyQuery(uint32_t) override {Unported("the latency object");}
    bool FrameGenerationQuery() override {Unported("frame generation");}
    uint8_t ObjectByte(uint32_t) override {Unported("graphics object bytes");}
    void SetMatchedMode(const std::array<uint8_t,0x24>&) override {Unported("the matched fullscreen mode");}
};
}  // namespace

struct Msm2Graphics::Impl {
    Host host;
    graphics::Displays displays;
};

Msm2Graphics::Msm2Graphics():impl_(std::make_unique<Impl>()) {
    if(!SDL_InitSubSystem(SDL_INIT_VIDEO))throw std::runtime_error(std::string("SDL video: ")+SDL_GetError());
    graphics::ConstructDisplays(impl_->displays,impl_->host);  //3175927: 3178cd0
    impl_->host.displayManager=true;  //31759a2: 31e7150
    impl_->host.steam=true;           //31759ae: 31ff5e0
}
Msm2Graphics::~Msm2Graphics() {SDL_QuitSubSystem(SDL_INIT_VIDEO);}
const uint8_t* Msm2Graphics::liveDisplay() const {return impl_->displays.live.b;}
uint32_t Msm2Graphics::refreshRate(const uint8_t* display) {
    graphics::Display copy;
    std::copy(display,display+graphics::kDisplayBytes,copy.b);
    return graphics::RefreshRate(copy,impl_->host);
}
}  // namespace tse
