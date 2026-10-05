// Steam (steam_api64.dll) as the MSM2 program platform answers it: from the platform settings ([Steam] Initialized,
// GameLanguage), as the user's launch does (RUNE's emulator in place of a running Steam client; coordinator
// 2026-10-06, decision 3: platform service, the emulator is not translated). Interfaces are objects whose vtable
// slots are platform functions "steam_api64.dll!<interface version>#<slot>"; a slot without a handler stops the
// program naming it when called.
#include "win32.h"
#include "../game/msm2_platform.h"
#include <cstring>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
std::string NarrowAt(uint64_t p) {std::string s;if(!p)return s;for(char ch;(ch=Rd<char>(p))!=0;++p)s+=ch;return s;}
constexpr uint32_t kSlots=96;
struct Steam {
    std::mutex mutex;
    std::map<std::string,uint64_t> interfaces;  // version -> object
    uint64_t counter=0;                          // SteamInternal_ContextInit's generation (1 after SteamAPI_Init)
    std::map<uint64_t,int32_t> callbacks;        // CCallbackBase* -> callback id
};
Steam& TheSteam() {static Steam s;return s;}
uint64_t Interface(Win32Call& c,const std::string& version) {
    Steam& s=TheSteam();
    std::lock_guard<std::mutex> l(s.mutex);
    auto it=s.interfaces.find(version);
    if(it!=s.interfaces.end())return it->second;
    const uint64_t vtable=c.win.hostAlloc(8*kSlots),object=c.win.hostAlloc(16);
    for(uint32_t k=0;k<kSlots;++k)Wr<uint64_t>(vtable+8*k,c.win.thunk("steam_api64.dll!"+version+"#"+std::to_string(k)));
    Wr<uint64_t>(object,vtable);
    s.interfaces.emplace(version,object);
    return object;
}
Msm2Platform& Settings(Win32Call& c) {return dynamic_cast<Msm2Platform&>(c.win.registry());}
struct Dlc {uint32_t id;std::string name;};
std::vector<Dlc> DlcList(Win32Call& c) {
    std::vector<Dlc> out;
    const std::string& text=Settings(c).steamValue("Dlc");
    size_t at=0;
    while(at<text.size()) {
        size_t end=text.find(',',at);if(end==std::string::npos)end=text.size();
        const std::string item=text.substr(at,end-at);const size_t eq=item.find('=');
        out.push_back({uint32_t(std::stoul(item.substr(0,eq))),item.substr(eq+1)});
        at=end+1;
    }
    return out;
}
uint64_t StaticString(Win32Call& c,const std::string& s) {
    static std::mutex m;static std::map<std::string,uint64_t> strings;
    std::lock_guard<std::mutex> l(m);
    auto it=strings.find(s);if(it!=strings.end())return it->second;
    const uint64_t p=c.win.hostAlloc(s.size()+1);std::memcpy(reinterpret_cast<void*>(p),s.c_str(),s.size()+1);
    strings.emplace(s,p);return p;
}
}  // namespace

void RegisterWin32Steam(std::map<std::string,Win32Handler>& h) {
    auto S=[&](const char* name,Win32Handler f) {h[std::string("steam_api64.dll!")+name]=std::move(f);};
    S("SteamAPI_RestartAppIfNecessary",[](Win32Call& c){c.ret(0);});  // launched by the user's launcher: no restart
    // ESteamAPIInitResult: 0 OK; the user's launch initializes (RUNE)
    S("SteamInternal_SteamAPI_Init",[](Win32Call& c){
        if(!Settings(c).steamInitialized())Stop("SteamAPI_Init with [Steam] Initialized=0 (not the user's launch)");
        TheSteam().counter=1;
        if(c.arg(1))Wr<char>(c.arg(1),0);
        c.ret(0);});
    S("SteamAPI_IsSteamRunning",[](Win32Call& c){c.ret(1);});
    S("SteamAPI_GetHSteamUser",[](Win32Call& c){c.ret(1);});
    S("SteamAPI_GetHSteamPipe",[](Win32Call& c){c.ret(1);});
    S("SteamAPI_Shutdown",[](Win32Call&){});
    S("SteamAPI_RunCallbacks",[](Win32Call&){});  // no Steam events on this host: nothing is dispatched
    S("SteamAPI_RegisterCallback",[](Win32Call& c){std::lock_guard<std::mutex> l(TheSteam().mutex);TheSteam().callbacks[c.arg(0)]=int32_t(c.arg(1));});
    S("SteamAPI_UnregisterCallback",[](Win32Call& c){std::lock_guard<std::mutex> l(TheSteam().mutex);TheSteam().callbacks.erase(c.arg(0));});
    // SteamInternal_ContextInit(data): data = {void (*init)(void* context); uintptr counter; context...}: the
    // context is (re)filled by init whenever the generation changed; returns the context
    S("SteamInternal_ContextInit",[](Win32Call& c){
        const uint64_t data=c.arg(0);const uint64_t generation=TheSteam().counter;
        if(Rd<uint64_t>(data+8)!=generation) {
            c.win.callback(c.entryRsp,Rd<uint64_t>(data),{data+16});
            Wr<uint64_t>(data+8,generation);
        }
        c.ret(data+16);});
    // ISteamApps (STEAMAPPS_INTERFACE_VERSION008, isteamapps.h order; this = rcx)
    const std::string apps="STEAMAPPS_INTERFACE_VERSION008#";
    S((apps+"0").c_str(),[](Win32Call& c){c.ret(1);});   // BIsSubscribed
    S((apps+"1").c_str(),[](Win32Call& c){c.ret(0);});   // BIsLowViolence
    S((apps+"2").c_str(),[](Win32Call& c){c.ret(0);});   // BIsCybercafe
    S((apps+"3").c_str(),[](Win32Call& c){c.ret(0);});   // BIsVACBanned
    S((apps+"4").c_str(),[](Win32Call& c){c.ret(StaticString(c,Settings(c).steamLanguage()));});  // GetCurrentGameLanguage
    S((apps+"5").c_str(),[](Win32Call& c){c.ret(StaticString(c,Settings(c).steamLanguage()));});  // GetAvailableGameLanguages
    S((apps+"6").c_str(),[](Win32Call& c){  // BIsSubscribedApp(appId)
        const uint32_t id=uint32_t(c.arg(1));bool yes=id==uint32_t(std::stoul(Settings(c).steamValue("AppId")));
        for(auto& d:DlcList(c))yes=yes||d.id==id;c.ret(yes);});
    S((apps+"7").c_str(),[](Win32Call& c){  // BIsDlcInstalled(appId)
        const uint32_t id=uint32_t(c.arg(1));bool yes=false;for(auto& d:DlcList(c))yes=yes||d.id==id;c.ret(yes);});
    S((apps+"9").c_str(),[](Win32Call& c){c.ret(0);});   // BIsSubscribedFromFreeWeekend
    S((apps+"10").c_str(),[](Win32Call& c){c.ret(uint32_t(DlcList(c).size()));});  // GetDLCCount
    S((apps+"11").c_str(),[](Win32Call& c){  // BGetDLCDataByIndex(index, AppId_t*, bool* available, char* name, int size)
        const auto list=DlcList(c);const uint32_t i=uint32_t(c.arg(1));
        if(i>=list.size()) {c.ret(0);return;}
        Wr<uint32_t>(c.arg(2),list[i].id);Wr<uint8_t>(c.arg(3),1);
        const int32_t size=int32_t(c.arg(5));const uint64_t out=c.arg(4);
        if(out&&size>0) {const size_t n=std::min<size_t>(list[i].name.size(),size_t(size-1));
            std::memcpy(reinterpret_cast<void*>(out),list[i].name.data(),n);Wr<char>(out+n,0);}
        c.ret(1);});
    S((apps+"15").c_str(),[](Win32Call& c){c.ret(0);});  // GetCurrentBetaName: not on a beta branch
    S((apps+"27").c_str(),[](Win32Call& c){c.ret(0);});  // BIsSubscribedFromFamilySharing
    // ISteamUtils (SteamUtils010): isteamutils.h order with its two private slots (GetCSERIPPort after
    // GetImageRGBA, RunFrame after GetAPICallResult), as the SDK's vtable has them (gbe_fork's isteamutils010.h; the
    // game reads IsSteamRunningOnSteamDeck at +0x110 = slot 34).
    const std::string utils="SteamUtils010#";
    S((utils+"2").c_str(),[](Win32Call& c){c.ret(1);});   // GetConnectedUniverse: k_EUniversePublic
    S((utils+"9").c_str(),[](Win32Call& c){c.ret(uint32_t(std::stoul(Settings(c).steamValue("AppId"))));});  // GetAppID
    S((utils+"10").c_str(),[](Win32Call&){});              // SetOverlayNotificationPosition
    S((utils+"16").c_str(),[](Win32Call&){});              // SetWarningMessageHook
    S((utils+"17").c_str(),[](Win32Call& c){c.ret(0);});  // IsOverlayEnabled: no Steam overlay on this host
    S((utils+"18").c_str(),[](Win32Call& c){c.ret(0);});  // BOverlayNeedsPresent
    S((utils+"23").c_str(),[](Win32Call& c){c.ret(StaticString(c,Settings(c).steamLanguage()));});  // GetSteamUILanguage
    S((utils+"24").c_str(),[](Win32Call& c){c.ret(0);});  // IsSteamRunningInVR
    S((utils+"26").c_str(),[](Win32Call& c){c.ret(0);});  // IsSteamInBigPictureMode
    S((utils+"30").c_str(),[](Win32Call& c){c.ret(0);});  // IsSteamChinaLauncher
    S((utils+"34").c_str(),[](Win32Call& c){c.ret(0);});  // IsSteamRunningOnSteamDeck
    S((utils+"36").c_str(),[](Win32Call&){});              // SetGameLauncherMode
    // ISteamUser (SteamUser023, isteamuser.h order). MSVC returns a class (CSteamID) from a member function through
    // the hidden pointer in rdx.
    const std::string user="SteamUser023#";
    S((user+"0").c_str(),[](Win32Call& c){c.ret(1);});   // GetHSteamUser
    S((user+"1").c_str(),[](Win32Call& c){c.ret(1);});   // BLoggedOn (the emulator's Offline=0)
    S((user+"2").c_str(),[](Win32Call& c){                // GetSteamID
        Wr<uint64_t>(c.arg(1),std::stoull(Settings(c).steamValue("AccountId")));c.ret(c.arg(1));});
    // ISteamFriends (SteamFriends017, isteamfriends.h order)
    const std::string friends="SteamFriends017#";
    S((friends+"0").c_str(),[](Win32Call& c){c.ret(StaticString(c,Settings(c).steamValue("UserName")));});  // GetPersonaName
    S((friends+"2").c_str(),[](Win32Call& c){c.ret(1);});  // GetPersonaState: k_EPersonaStateOnline
    S((friends+"3").c_str(),[](Win32Call& c){c.ret(0);});  // GetFriendCount: none
    // ISteamInput (SteamInput006, isteaminput.h order). Gamepads are a platform boundary (coordinator 2026-10-06,
    // decision 1): the program's pad is the XInput one answered from the engine's SDL gamepad, so Steam Input
    // initializes and has no controllers.
    const std::string input="SteamInput006#";
    S((input+"0").c_str(),[](Win32Call& c){c.ret(1);});   // Init(bExplicitlyCallRunFrame)
    S((input+"3").c_str(),[](Win32Call&){});               // RunFrame(bReservedValue)
    S((input+"6").c_str(),[](Win32Call& c){c.ret(0);});   // GetConnectedControllers(handles): none
    // ISteamUserStats (STEAMUSERSTATS_INTERFACE_VERSION012): stats and achievements are out of scope; the request is
    // accepted and its UserStatsReceived_t never arrives (SteamAPI_RunCallbacks dispatches nothing)
    S("STEAMUSERSTATS_INTERFACE_VERSION012#0",[](Win32Call& c){c.ret(1);});  // RequestCurrentStats
    S("STEAMREMOTEPLAY_INTERFACE_VERSION002#0",[](Win32Call& c){c.ret(0);});  // GetSessionCount: no Remote Play
    S("SteamInternal_FindOrCreateUserInterface",[](Win32Call& c){c.ret(Interface(c,NarrowAt(c.arg(1))));});
    S("SteamInternal_CreateInterface",[](Win32Call& c){c.ret(Interface(c,NarrowAt(c.arg(0))));});
}
}  // namespace tse
