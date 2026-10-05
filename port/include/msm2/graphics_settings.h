// Nixxes graphics settings (object c1c4910 = 3178cd0 -> 3176ac0) as far as its display block +7a8 (vf32 31792c0):
// defaults 31fba30 (31fb780 presets, 31fbc20 monitor mode/window), the registry schema 31f8fd0 loaded by NxSettings
// vf12 31fabb0, sanitize vf37 317f9b0, the init dataflow of vf4 3179b50 into +7a8, and 31faa30 (refresh rate). The
// monitor record functions it reaches (31e7ce0, 31e8760, 31e8600, 31e83b0, 31e7ae0, 31e7db0/31e7990) are ported
// over the display manager's records. user32/DXGI answers and the other Nixxes singletons (NxSteamImpl, the game's
// provider, upscaler, latency, frame generation, NxSettings) are services.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

namespace msm2::platform::graphics {
constexpr uint32_t kDisplayBytes=0x10c;
// +0 Fullscreen, +1 ExclusiveFullscreen, +4 Monitor, +8/+c window pos, +10/+14 window size, +18/+1c user window size,
// +20 maximized, +21 multi-monitor, +24 aspect, +28 forced aspect, +2c/+30 fullscreen size, +34 RefreshRate, +38 VSync,
// ... (schema below; +d8 frame-pacing mode, +a64 is the object's matched fullscreen mode, not this block).
struct alignas(4) Display {uint8_t b[kDisplayBytes]{};};
// Display manager (c1c4950 = 31e7150) output record, the fields these functions read: DXGI output +0, modes +70
// (0x3c-byte entries: width+0, height+4, refresh+8, virtual+c, ..., kind+30, orientation+34, flag+38), desktop rect
// +88, monitor rect +98 (31e96e0), VRR +bc (31e96d0), HDR +bd (31e96c0), luminance block +c0 (31e7c10), cached
// refresh +f0 (31e7ce0).
struct Mode {uint8_t b[0x3c]{};};
struct Monitor {
    void* output=nullptr;
    std::vector<Mode> modes;
    std::array<int32_t,4> desktop{},rect{};
    uint8_t variableRefresh=0,hdr=0;
    std::array<float,12> luminance{};
    uint32_t refresh=0;
};
struct Services {
    virtual ~Services()=default;
    virtual void Log(uint32_t categoryRva,uint32_t formatRva)=0;  //3175fd0 logger vf9 (+48), arguments not modelled
    virtual bool PlatformReady()=0;                    //3176100 (logger c1c4938 exists)
    virtual std::vector<Monitor>& Monitors()=0;        //3176010 display manager c1c4950, vf5 count / vf6 slot
    virtual bool DisplayManagerPresent()=0;            //3176010 != 0
    // 31e7ce0's host query: IDXGIOutput vf7 GetDesc then EnumDisplaySettingsW(ENUM_CURRENT).dmDisplayFrequency.
    virtual bool CurrentFrequency(void* output,uint32_t& frequency)=0;
    virtual int32_t SystemMetric(int32_t index)=0;     //GetSystemMetrics
    virtual bool IntersectRect(std::array<int32_t,4>& out,const std::array<int32_t,4>& a,const std::array<int32_t,4>& b)=0;
    virtual bool SteamPresent()=0;                     //3176070: NxSteamImpl c1c4998 != 0
    virtual bool BigPicture()=0;                       //NxSteamImpl vf24 (+c0): byte +118, getenv("SteamTenfoot") is "1"
    virtual bool SteamDeck()=0;                        //NxSteamImpl vf25 (+c8): byte +119, ISteamUtils::IsSteamRunningOnSteamDeck
    // The game's platform provider (this+798, 9f163e0, vtable 5d44cc8) behind the graphics object's vf20 (+a0).
    virtual bool ProviderPresent()=0;                  //3175ee0 != 0 and its vf20 != 0
    // Provider vf9 2af5440 (+48): tier mode, preset, prefer-native byte, reflex byte, DRS fps, frame pacing.
    virtual void ProviderPreset(int32_t& tier,int32_t& preset,uint8_t& native,uint8_t& reflex,int32_t& fps,int32_t& pacing)=0;
    virtual bool ProviderFeature(uint32_t index)=0;    //provider vf2 2af51e0 (+10)(index): index == 1
    virtual bool GraphicsQuery(uint32_t slot)=0;       //the graphics object's own vf at +slot (+198, +2f0, +310)
    virtual int32_t RayTracingTier()=0;                //own vf52 (+1a0)
    virtual bool UpscalerSupports(int32_t type)=0;     //31760a0 (c1c49f0) vf2 (+10)(type)
    virtual bool UpscalerQuery()=0;                    //c1c49f0 vf3 (+18)
    virtual bool LatencyQuery(uint32_t slot)=0;        //3176040 (c1c49f8) vf at +slot (+58, +78)
    virtual bool FrameGenerationQuery()=0;             //3175f70 (c1c4a10) vf16 (+80)
    virtual uint8_t ObjectByte(uint32_t offset)=0;     //the graphics object's +17 / +6c0 bytes
    virtual void SetMatchedMode(const std::array<uint8_t,0x24>& mode)=0;  //graphics object +a64..+a87
};
uint32_t MonitorRefresh(Monitor&,Services&);  //31e7ce0
// 31e8760(monitor, out, onlyKind0, kindMatch, allowVirtual, orientation): unique (w,h), sorted by 31e9d90.
std::vector<Mode> ListModes(const Monitor&,uint8_t filterKind,uint8_t kindValue,uint8_t allowVirtual,int32_t orientation);
// 31e8600(monitor, out, width, height, filterKind, kindValue, orientation, flag): exact size, sorted by 31e9d90.
std::vector<Mode> MatchingModes(const Monitor&,int32_t width,int32_t height,uint8_t filterKind,uint8_t kindValue,
                                int32_t orientation,uint8_t flag);
// 31e83b0(monitor, out, found, width, height, refresh, kindMatch, orientationTwo, flag).
Mode FindMode(const Monitor&,bool& found,int32_t width,int32_t height,int32_t refresh,uint8_t kindMatch,
              uint8_t orientationTwo,uint8_t flag);
int32_t BestModeIndex(const std::vector<Mode>&,int32_t width,int32_t height);  //31e7ae0
std::vector<uint32_t> RefreshTargets(Monitor&,uint32_t refresh,uint8_t halves,Services&);  //31e7db0 (ascending set)
uint32_t ClosestRefresh(Monitor&,uint32_t value,uint32_t refresh,uint8_t halves,Services&);  //31e7990
// Defaults.
void DefaultWindow(Display&,uint8_t preferNative,int32_t fps,int32_t pacing,uint8_t reflex,Services&);  //31fbc20
void DefaultPresets(Display&,int32_t tier,uint8_t preferNative,int32_t fps,int32_t pacing,uint8_t reflex,Services&);  //31fb780
void DefaultDisplay(Display&,Services&);  //31fba30
// The graphics object's constructor 3176ac0 (3178cd0): the live block +7a8 (what vf32 31792c0 returns) and the
// saved block +8b4 each take 31fba30. 3175880 runs it after the logger c1c4938 exists and before NxSteamImpl c1c4998
// and the display manager c1c4950 do; c1c4910 itself is assigned only when it returns.
struct Displays {Display live,saved;};
void ConstructDisplays(Displays&,Services&);
// Registry schema 31f8fd0: kind 0 bool (vf5 31fb560), 1 int (vf11), 2 dword (vf9 -> vf11), 3 float (vf7 31fb070 x
// 52fcc00), all in section 1 "Graphics" for flag 0.
struct SchemaEntry {int32_t kind;const char* name;uint32_t offset;uint8_t flag;};
extern const std::array<SchemaEntry,62> kSchema;
struct SettingsReader {
    virtual ~SettingsReader()=default;
    virtual bool TryGetDword(const char* name,int32_t section,int32_t& value)=0;  //NxSettings vf11 31fad20
};
bool LoadSchema(Display&,uint8_t includeFlagged,float floatScale,SettingsReader&);  //31fabb0 (floatScale = 52fcc00)
// Sanitize 317f9b0(this, out, in). Constants are the installed floats it clamps with.
struct SanitizeConstants {float hdrMax,hdrFloor,paperWhiteMax,paperWhiteMin,rtRangeMin,one,fovMax,fovMin,sharpMax,grainMax;};
Display& Sanitize(Display& out,const Display& in,const SanitizeConstants&,Services&);
// The display block of the graphics object's init vf4 3179b50 (+7a8 and its copy +8b4): FirstRun/override select
// the registry load, monitor HDR, GPU fullscreen override, the launcher mode switch, two sanitize passes. Window
// class, accessibility (SystemParametersInfo) and renderer hand-off parts of 3179b50 do not touch the block.
struct InitServices : Services {
    virtual uint8_t SettingsBool(uint32_t nameRva,int32_t section,uint8_t fallback)=0;  //NxSettings vf4 31fb5a0
    virtual bool ProviderOverride()=0;                   //this+798 provider vf1
    virtual void ProviderFill(Display&)=0;               //this+798 provider vf14 (+70)
    virtual void SaveSchema(const Display&)=0;           //NxSettings vf18 (+90)(display, 0)
    virtual void FrameGenerationInit(uint8_t)=0;         //3175f70 vf1 (+8)(this+18)
    virtual void UpscalerInit()=0;                       //31760a0 vf1 (+8)
    virtual int32_t ObjectInt(uint32_t offset)=0;        //this+c window mode
    virtual int32_t LauncherSwitch(Display&,uint8_t& launcher)=0;  //3175fb0 (c1c49a8) vf3 (+18)
    virtual void SetLauncher(uint8_t)=0;                 //own vf99 (+318) -> NxSettings vf14 ShowLauncher
    virtual SettingsReader& Registry()=0;                //NxSettings vf11
};
// Returns 3179b50's continuation: false where it logs the launcher failure (8388048) and returns 0.
bool InitializeDisplay(Display& block,float floatScale,const SanitizeConstants&,InitServices&);
// 31faa30: the refresh the frame timing divides by.
uint32_t RefreshRate(const Display&,Services&);
}  // namespace msm2::platform::graphics
