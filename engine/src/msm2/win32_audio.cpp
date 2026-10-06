// Windows audio output on the MSM2 program platform: WASAPI as Wine's mmdevapi (dlls/mmdevapi devenum.c, client.c)
// with its winepulse driver (dlls/winepulse.drv pulse.c) gives it on this host, over SDL audio. Reached by Wwise
// (Sound::Initialize 2d2c090's audio thread: CoCreateInstance(CLSID_MMDeviceEnumerator) at 4dd1b4d).
// Objects are laid out as Wine's (interface method tables first), with platform thunks
// ("mmdevapi.dll!<object>.<method>") as their methods; a method without a handler stops the program by name.
#include "win32.h"
#include <SDL3/SDL_audio.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <pulse/pulseaudio.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>
#include <cstdio>
#include <cstring>
#include <list>
#include <map>
#include <memory>
#include <condition_variable>
#include <mutex>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
constexpr uint32_t S_OK_=0,E_NOINTERFACE_=0x80004002,E_POINTER_=0x80004003,CLASS_E_NOAGGREGATION_=0x80040110;

struct Guid {uint32_t a;uint16_t b,c;uint8_t d[8];};
bool Is(uint64_t iid,const Guid& g) {return !std::memcmp(reinterpret_cast<const void*>(iid),&g,16);}
std::string Text(uint64_t g) {
    char s[40];const Guid x=Rd<Guid>(g);
    std::snprintf(s,sizeof s,"{%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x}",x.a,x.b,x.c,x.d[0],x.d[1],x.d[2],x.d[3],x.d[4],
                  x.d[5],x.d[6],x.d[7]);
    return s;
}
const Guid kIUnknown{0x00000000,0x0000,0x0000,{0xc0,0,0,0,0,0,0,0x46}};
const Guid kCLSID_MMDeviceEnumerator{0xbcde0395,0xe52f,0x467c,{0x8e,0x3d,0xc4,0x57,0x92,0x91,0x69,0x2e}};
const Guid kIMMDeviceEnumerator{0xa95664d2,0x9614,0x4f35,{0xa7,0x46,0xde,0x8d,0xb6,0x36,0x17,0xe6}};

const Guid kIMMDeviceCollection{0x0bd7a1be,0x7a1a,0x44db,{0x83,0x97,0xcc,0x53,0x92,0x38,0x7b,0x5e}};
const Guid kIMMDevice{0xd666063f,0x1587,0x4e43,{0x81,0xf1,0xb9,0x48,0xe8,0x07,0x36,0x3f}};
const Guid kIMMEndpoint{0x1be09788,0x6894,0x4089,{0x85,0x86,0x9a,0x2a,0x6c,0x26,0x5a,0xc5}};
const Guid kIPropertyStore{0x886d8eeb,0x8cf2,0x4446,{0x8d,0x02,0xcd,0xba,0x1d,0xbd,0xcf,0x99}};
const Guid kIAudioClient{0x1cb9ad4c,0xdbfa,0x4c32,{0xb1,0x78,0xc2,0xf5,0x68,0xa7,0x03,0xb2}};
const Guid kIAudioClient2{0x726778cd,0xf60a,0x4eda,{0x82,0xde,0xe4,0x76,0x10,0xcd,0x78,0xaa}};
const Guid kIAudioClient3{0x7ed4ee07,0x8e67,0x4cd4,{0x8c,0x1a,0x2b,0x7a,0x59,0x87,0xad,0x42}};
const Guid kIAudioRenderClient{0xf294acfc,0x3146,0x4483,{0xa7,0xbf,0xad,0xdc,0xa7,0xc2,0x60,0xe2}};
const Guid kIAudioSessionManager{0xbfa971f1,0x4d5e,0x40bb,{0x93,0x5e,0x96,0x70,0x39,0xbf,0xbe,0xe4}};
const Guid kIAudioSessionManager2{0x77aa99a0,0x1bd6,0x484f,{0x8b,0xc7,0x2c,0x65,0x4c,0x9a,0x9b,0x6f}};
const Guid kIAudioSessionControl{0xf4b1a599,0x7266,0x4319,{0xa8,0xca,0xe7,0x0a,0xcb,0x11,0xe8,0xcd}};
const Guid kIAudioSessionControl2{0xbfb7ff88,0x7239,0x4fc9,{0x8f,0xa2,0x07,0xc9,0x50,0xbe,0x9c,0x6d}};
const Guid kISpatialAudioClient{0xbbf8e066,0xaaaa,0x49be,{0x9a,0x4d,0xfd,0x2a,0x85,0x8e,0xa2,0x7f}};
constexpr uint32_t AUDCLNT_E_NOT_INITIALIZED=0x88890001,AUDCLNT_E_ALREADY_INITIALIZED=0x88890002,
    AUDCLNT_E_WRONG_ENDPOINT_TYPE=0x88890003,AUDCLNT_E_BUFFER_TOO_LARGE=0x88890006,AUDCLNT_E_OUT_OF_ORDER=0x88890007,
    AUDCLNT_E_UNSUPPORTED_FORMAT=0x88890008,AUDCLNT_E_INVALID_SIZE=0x88890009,AUDCLNT_E_NOT_STOPPED=0x88890005,AUDCLNT_E_EXCLUSIVE_MODE_NOT_ALLOWED=0x8889000e,
    AUDCLNT_E_EVENTHANDLE_NOT_EXPECTED=0x88890011,AUDCLNT_E_EVENTHANDLE_NOT_SET=0x88890014,
    AUDCLNT_E_BUFFER_OPERATION_PENDING=0x8889000b,AUDCLNT_E_INVALID_DEVICE_PERIOD=0x88890020,
    AUDCLNT_E_ENDPOINT_OFFLOAD_NOT_CAPABLE=0x88890022,ERROR_INVALID_NAME_HR=0x8007007b,S_FALSE_=1,E_NOTIMPL_=0x80004001;
constexpr uint32_t AUDCLNT_STREAMFLAGS_EVENTCALLBACK=0x40000,AUDCLNT_BUFFERFLAGS_SILENT=2;
constexpr uint32_t kKnownStreamFlags=0x10000|0x20000|0x40000|0x80000|0x100000|0x10000000|0x20000000|0x40000000|0x08000000|0x80000000u;
constexpr uint32_t E_INVALIDARG_=0x80070057,E_NOTFOUND_=0x80070490,STG_E_ACCESSDENIED_=0x80030005;
constexpr uint32_t eRender=0,eCapture=1,eAll=2,DEVICE_STATE_ACTIVE=1,DEVICE_STATEMASK_ALL=0xf;
constexpr uint32_t STGM_READ=0,STGM_WRITE=1,STGM_READWRITE=2;
constexpr uint16_t VT_EMPTY=0,VT_UI4=19,VT_LPWSTR=31,VT_BLOB=65,VT_CLSID=72;
// EndpointFormFactor
constexpr uint32_t kSpeakers=1,kLineLevel=2,kMicrophone=4;
// KSAUDIO_SPEAKER_* channel masks (convert_channel_map's configurations)
constexpr uint32_t kStereo=0x3,kQuad=0x33,kSurround=0x107,k51=0x3f,k51Surround=0x60f,k71=0xff,k71Surround=0x63f;

// A property key {fmtid},pid
struct PropKey {Guid fmtid;uint32_t pid;};
bool Same(const PropKey& a,const PropKey& b) {return !std::memcmp(&a,&b,sizeof a);}
const PropKey kDeviceInterfaceFriendlyName{{0x026e516e,0xb814,0x414b,{0x83,0xcd,0x85,0x6d,0x6f,0xef,0x48,0x22}},2};
const PropKey kDeviceDesc{{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},2};
const PropKey kDeviceDriver{{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},11};
const PropKey kDeviceFriendlyName{{0xa45c254e,0xdf1c,0x4efd,{0x80,0x20,0x67,0xd1,0x46,0xa8,0x50,0xe0}},14};
const PropKey kDeviceInterface{{0x233164c8,0x1b2c,0x4c7d,{0xbc,0x68,0xb6,0x71,0x68,0x7a,0x25,0x67}},1};
const PropKey kDevicePath{{0xb3f8fa53,0x0004,0x438e,{0x90,0x03,0x51,0xa4,0x6e,0x13,0x9b,0xfc}},2};
const PropKey kContainerId{{0x8c7ed206,0x3f8a,0x4827,{0xb3,0xab,0xae,0x9e,0x1f,0xae,0xfc,0x6c}},2};
const PropKey kFormFactor{{0x1da5d803,0xd492,0x4edd,{0x8c,0x23,0xe0,0xc0,0xff,0xee,0x7f,0x0e}},0};
const PropKey kPhysicalSpeakers{{0x1da5d803,0xd492,0x4edd,{0x8c,0x23,0xe0,0xc0,0xff,0xee,0x7f,0x0e}},3};
const PropKey kEndpointGuid{{0x1da5d803,0xd492,0x4edd,{0x8c,0x23,0xe0,0xc0,0xff,0xee,0x7f,0x0e}},4};
const PropKey kDeviceFormat{{0xf19f064d,0x082c,0x4e27,{0xbc,0x73,0x68,0x82,0xa1,0xbb,0x8e,0x4c}},0};
const PropKey kOEMFormat{{0xe4870e26,0x3cc5,0x4cd2,{0xba,0x46,0xca,0x0a,0x9a,0x70,0xed,0x04}},3};

// WAVEFORMATEXTENSIBLE (40 bytes)
#pragma pack(push,1)
struct WaveFormat {
    uint16_t tag,channels;uint32_t rate,bytesPerSecond;uint16_t blockAlign,bits,extra;
    uint16_t validBits;uint32_t channelMask;Guid subFormat;
};
#pragma pack(pop)
static_assert(sizeof(WaveFormat)==40);
const Guid kSubtypePcm{0x00000001,0x0000,0x0010,{0x80,0x00,0x00,0xaa,0x00,0x38,0x9b,0x71}};
const Guid kSubtypeFloat{0x00000003,0x0000,0x0010,{0x80,0x00,0x00,0xaa,0x00,0x38,0x9b,0x71}};

// A property value as the registry holds it (MMDevice_SetPropValue): a string, a DWORD or a blob; a CLSID value is
// stored as its 16-byte blob and read back as VT_BLOB (MMDevice_GetPropValue has no CLSID case).
struct PropValue {uint16_t vt=VT_EMPTY;std::u16string text;uint32_t number=0;std::vector<uint8_t> blob;};

constexpr uint64_t kHKCU=0x80000001;
constexpr int kDeviceFrames=256;
// winepulse's PhysDevice: the boundary's host device (SDL's playback / recording devices; pulse_test_connect lists
// the server default first, as "PulseAudio Output" / "PulseAudio Input", index 0, no proplist).
struct HostDevice {
    std::u16string name;      // get_device_name(description)
    std::string hostName;     // pulse_name: "" for the default, else the sink's / source's name
    SDL_AudioDeviceID sdl=0;
    uint32_t index=0,form=0,channelMask=0;
    WaveFormat format{};      // pulse_probe_settings' mix format
    int64_t period=0;         // def_period = min_period (100 ns)
};
// convert_channel_map over the ALSA channel map of `channels` (pa_channel_map_init_auto(PA_CHANNEL_MAP_ALSA)):
// SDL reports a device's channel count; PipeWire's devices use the ALSA order for 1..8 channels.
uint32_t AlsaMask(int channels) {
    // 1 mono, 2 FL FR, 3 FL FR LFE, 4 FL FR RL RR, 5 + FC, 6 + LFE, 7 + RC, 8 FL FR RL RR FC LFE SL SR
    static const uint32_t masks[9]={0,0x4,0xb,0x33,0x37,0x3f,0x13f,0x63f};
    if(channels<1||channels>8)Stop("an audio device with "+std::to_string(channels)+" channels");
    return channels==2?0x3:masks[channels==1?1:channels-1];
}
void ConvertChannelMap(int channels,WaveFormat& f) {
    const uint32_t mask=AlsaMask(channels);
    if(channels==1) {f.channels=1;f.channelMask=mask;return;}
    struct Config {int channels;uint32_t mask;};
    for(const Config cfg:{Config{2,kStereo},{4,kQuad},{4,kSurround},{6,k51},{6,k51Surround},{8,k71},{8,k71Surround}})
        if(channels<=cfg.channels&&!(mask&~cfg.mask)) {f.channels=uint16_t(cfg.channels);f.channelMask=cfg.mask;return;}
    f.channels=uint16_t(channels);f.channelMask=mask;
}
std::u16string Utf16(const std::string& s) {
    std::u16string r;
    for(size_t i=0;i<s.size();) {
        uint32_t c=uint8_t(s[i]);int n=c<0x80?1:c<0xe0?2:c<0xf0?3:4;
        c=n==1?c:n==2?c&0x1f:n==3?c&0xf:c&7;
        for(int k=1;k<n&&i+k<s.size();++k)c=c<<6|(uint8_t(s[i+k])&0x3f);
        i+=n;
        if(c>=0x10000) {c-=0x10000;r+=char16_t(0xd800+(c>>10));r+=char16_t(0xdc00+(c&0x3ff));}
        else r+=char16_t(c);
    }
    return r;
}
// The server's sinks or sources, description -> name (pulse_test_connect's pa_context_get_sink_info_list /
// get_source_info_list): SDL names a device by its description; Wine keys its device GUIDs by the name.
std::map<std::string,std::string> PulseNames(bool sinks) {
    pa_mainloop* loop=pa_mainloop_new();
    pa_context* context=pa_context_new(pa_mainloop_get_api(loop),"trevorswing");
    if(pa_context_connect(context,nullptr,PA_CONTEXT_NOFLAGS,nullptr)<0)Stop("the PulseAudio server's connection");
    for(;;) {
        const pa_context_state_t st=pa_context_get_state(context);
        if(st==PA_CONTEXT_READY)break;
        if(!PA_CONTEXT_IS_GOOD(st))Stop("the PulseAudio server's connection");
        pa_mainloop_iterate(loop,1,nullptr);
    }
    struct Out {
        std::map<std::string,std::string> names;bool done=false;
        static void add(Out& o,const char* name,const char* description) {
            if(!o.names.emplace(description,name).second)Stop(std::string("two audio devices described as ")+description);
        }
    } out;
    pa_operation* op=sinks
        ?pa_context_get_sink_info_list(context,[](pa_context*,const pa_sink_info* i,int eol,void* u){
            auto& o=*static_cast<Out*>(u);if(eol)o.done=true;else if(i)Out::add(o,i->name,i->description);},&out)
        :pa_context_get_source_info_list(context,[](pa_context*,const pa_source_info* i,int eol,void* u){
            auto& o=*static_cast<Out*>(u);if(eol)o.done=true;else if(i)Out::add(o,i->name,i->description);},&out);
    while(!out.done)pa_mainloop_iterate(loop,1,nullptr);
    pa_operation_unref(op);
    pa_context_disconnect(context);pa_context_unref(context);pa_mainloop_free(loop);
    return out.names;
}
// pulse_probe_settings for one host device: a float32 stream at the device's rate and channels (FIX_RATE,
// FIX_CHANNELS); def_period = min_period = the device's buffer in 100 ns (10 * minreq bytes as microseconds).
void Probe(HostDevice& d) {
    SDL_AudioSpec spec{};int frames=0;
    if(!SDL_GetAudioDeviceFormat(d.sdl,&spec,&frames))Stop(std::string("SDL_GetAudioDeviceFormat: ")+SDL_GetError());
    if(frames!=kDeviceFrames)Stop("SDL gives the audio device "+std::to_string(frames)+" sample frames, not "+std::to_string(kDeviceFrames));
    WaveFormat& f=d.format;
    f.tag=0xfffe;f.extra=22;
    ConvertChannelMap(spec.channels,f);
    f.bits=32;f.rate=uint32_t(spec.freq);
    f.blockAlign=uint16_t(f.channels*f.bits/8);f.bytesPerSecond=f.rate*f.blockAlign;
    f.validBits=f.bits;f.subFormat=kSubtypeFloat;
    d.period=int64_t(frames)*10000000/spec.freq;
}

struct Device;
struct Collection {uint64_t vtable;int32_t ref;std::vector<Device*> devices;};
struct PropertyStore {uint64_t vtable;int32_t ref;Device* parent;uint32_t access;};
// devenum.c's MMDevice: IMMDevice, IMMEndpoint, ref, flow, state, guid, drv_id; its registry properties here.
struct Device {
    uint64_t deviceTable,endpointTable;
    int32_t ref=0;
    uint32_t flow=0,state=0;
    Guid guid{};
    std::u16string driverId;
    const HostDevice* host=nullptr;
    std::map<std::pair<std::string,uint32_t>,PropValue> props;  // by fmtid bytes, pid
    uint64_t at() {return uint64_t(uintptr_t(this));}
    PropValue* prop(const PropKey& k) {
        auto it=props.find({std::string(reinterpret_cast<const char*>(&k.fmtid),16),k.pid});
        return it==props.end()?nullptr:&it->second;
    }
    void set(const PropKey& k,PropValue v) {props[{std::string(reinterpret_cast<const char*>(&k.fmtid),16),k.pid}]=std::move(v);}
};
static_assert(offsetof(Device,deviceTable)==0&&offsetof(Device,endpointTable)==8);
Device* FromDevice(uint64_t p) {return reinterpret_cast<Device*>(p);}
Device* FromEndpoint(uint64_t p) {return reinterpret_cast<Device*>(p-8);}

std::u16string GuidText(const Guid& g) {
    char s[40];
    std::snprintf(s,sizeof s,"{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",g.a,g.b,g.c,g.d[0],g.d[1],g.d[2],g.d[3],
                  g.d[4],g.d[5],g.d[6],g.d[7]);
    return Utf16(s);
}
PropValue Text16(const std::u16string& t) {PropValue v;v.vt=VT_LPWSTR;v.text=t;return v;}
PropValue Number(uint32_t n) {PropValue v;v.vt=VT_UI4;v.number=n;return v;}
PropValue Blob(const void* p,size_t n) {PropValue v;v.vt=VT_BLOB;v.blob.assign(static_cast<const uint8_t*>(p),static_cast<const uint8_t*>(p)+n);return v;}

const std::string kDll="mmdevapi.dll!";
const char* kUnknown[]={"QueryInterface","AddRef","Release"};
std::vector<uint64_t> Table(Msm2Win32& w,const std::string& object,std::initializer_list<const char*> methods) {
    std::vector<uint64_t> t;
    for(const char* m:kUnknown)t.push_back(w.thunk(kDll+object+"."+m));
    for(const char* m:methods)t.push_back(w.thunk(kDll+object+"."+m));
    return t;
}
// devenum.c's enumerator: a static object {IMMDeviceEnumerator vtable, ref 1}.
struct Enumerator {uint64_t vtable;int32_t ref;};
struct Mmdevapi {
    std::once_flag once;
    std::vector<uint64_t> enumeratorTable,collectionTable,deviceTable,endpointTable,storeTable,clientTable,renderTable,
        sessionManagerTable,sessionControlTable,spatialTable;
    alignas(16) Enumerator enumerator{};
    std::list<HostDevice> hosts[2];
    std::list<Device> devices;           // device_list, in creation order
    Device* defaults[2]={nullptr,nullptr};  // MMDevice_def_play, MMDevice_def_rec
    std::vector<uint64_t> clients;          // registered IMMNotificationClient
    std::mutex mutex;
    uint64_t enumeratorAt() {return uint64_t(uintptr_t(&enumerator));}
    void init(Win32Call& c) {std::call_once(once,[&]{build(c);});}
    void build(Win32Call& c);
    Device& create(Win32Call& c,const HostDevice& host,uint32_t flow,bool isDefault);
};
Mmdevapi& The() {static Mmdevapi m;return m;}

// init_driver: winepulse's devices (pulse_test_connect), then load_driver_devices(eRender), (eCapture): each device
// created (MMDevice_Create) with a new GUID (get_device_guid on an empty registry: CoCreateGuid), the first one the
// default, and its formats set (set_format). The platform's registry holds no earlier devices
// (load_devices_from_reg finds none).
void Mmdevapi::build(Win32Call& c) {
    Msm2Win32& w=c.win;
    enumeratorTable=Table(w,"enumerator",{"EnumAudioEndpoints","GetDefaultAudioEndpoint","GetDevice",
        "RegisterEndpointNotificationCallback","UnregisterEndpointNotificationCallback"});
    collectionTable=Table(w,"collection",{"GetCount","Item"});
    deviceTable=Table(w,"device",{"Activate","OpenPropertyStore","GetId","GetState"});
    endpointTable=Table(w,"endpoint",{"GetDataFlow"});
    storeTable=Table(w,"property_store",{"GetCount","GetAt","GetValue","SetValue","Commit"});
    clientTable=Table(w,"client",{"Initialize","GetBufferSize","GetStreamLatency","GetCurrentPadding","IsFormatSupported",
        "GetMixFormat","GetDevicePeriod","Start","Stop","Reset","SetEventHandle","GetService","IsOffloadCapable",
        "SetClientProperties","GetBufferSizeLimits","GetSharedModeEnginePeriod","GetCurrentSharedModeEnginePeriod",
        "InitializeSharedAudioStream"});
    renderTable=Table(w,"render",{"GetBuffer","ReleaseBuffer"});
    sessionManagerTable=Table(w,"session_manager",{"GetAudioSessionControl","GetSimpleAudioVolume","GetSessionEnumerator",
        "RegisterSessionNotification","UnregisterSessionNotification","RegisterDuckNotification","UnregisterDuckNotification"});
    sessionControlTable=Table(w,"session_control",{"GetState","GetDisplayName","SetDisplayName","GetIconPath","SetIconPath",
        "GetGroupingParam","SetGroupingParam","RegisterAudioSessionNotification","UnregisterAudioSessionNotification",
        "GetSessionIdentifier","GetSessionInstanceIdentifier","GetProcessId","IsSystemSoundsSession","SetDuckingPreference"});
    spatialTable=Table(w,"spatial",{"GetStaticObjectPosition","GetNativeStaticObjectTypeMask","GetMaxDynamicObjectCount",
        "GetSupportedAudioObjectFormatEnumerator","GetMaxFrameCount","IsAudioObjectFormatSupported",
        "IsSpatialAudioStreamAvailable","ActivateSpatialAudioStream"});
    enumerator.vtable=uint64_t(uintptr_t(enumeratorTable.data()));enumerator.ref=1;
    // the device buffer of pulse_probe_settings' minreq under this host's server (256 frames: Wine's minimum period
    // 53333 at 48 kHz, GE-Proton11-3 probe, docs/log/claude-standalone.md)
    if(!SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES,std::to_string(kDeviceFrames).c_str()))Stop("the SDL audio sample frames hint");
    if(!SDL_InitSubSystem(SDL_INIT_AUDIO))Stop(std::string("SDL audio: ")+SDL_GetError());
    for(uint32_t flow:{eRender,eCapture}) {
        auto& list=hosts[flow];
        HostDevice def;
        def.name=flow==eRender?u"PulseAudio Output":u"PulseAudio Input";
        def.sdl=flow==eRender?SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK:SDL_AUDIO_DEVICE_DEFAULT_RECORDING;
        def.form=flow==eRender?kSpeakers:kMicrophone;
        list.push_back(def);
        int count=0;
        SDL_AudioDeviceID* ids=flow==eRender?SDL_GetAudioPlaybackDevices(&count):SDL_GetAudioRecordingDevices(&count);
        if(!ids)Stop(std::string("SDL audio devices: ")+SDL_GetError());
        const std::map<std::string,std::string> pulse=PulseNames(flow==eRender);
        for(int i=0;i<count;++i) {
            HostDevice d;
            const char* n=SDL_GetAudioDeviceName(ids[i]);
            if(!n)Stop(std::string("SDL_GetAudioDeviceName: ")+SDL_GetError());
            const auto named=pulse.find(n);
            if(named==pulse.end())Stop(std::string("no PulseAudio device described as ")+n);
            d.hostName=named->second;d.name=Utf16(n);d.sdl=ids[i];d.index=uint32_t(i+1);
            d.form=flow==eRender?kSpeakers:kMicrophone;
            list.push_back(d);
        }
        SDL_free(ids);
        for(HostDevice& d:list)Probe(d);
        // pulse_phys_speakers_cb: the default render device's speakers are the OR of every sink's
        if(flow==eRender)for(HostDevice& d:list) {d.channelMask=AlsaMask(d.format.channels);if(&d!=&list.front())list.front().channelMask|=d.channelMask;}
        bool first=true;
        for(const HostDevice& d:list) {create(c,d,flow,first);first=false;}
    }
    // device_list in load_devices_from_reg's order: the Capture, then the Render keys of
    // HKLM\...\MMDevices\Audio, each in the registry's order of their names (the GUIDs, upper-cased); every device is
    // in the registry from its first run (MMDevice_Create), its GUID kept by get_device_guid
    devices.sort([](const Device& a,const Device& b){
        if(a.flow!=b.flow)return a.flow==eCapture;
        return GuidText(a.guid)<GuidText(b.guid);});
}

Device& Mmdevapi::create(Win32Call& c,const HostDevice& host,uint32_t flow,bool isDefault) {
    Device& d=devices.emplace_back();
    d.deviceTable=uint64_t(uintptr_t(deviceTable.data()));d.endpointTable=uint64_t(uintptr_t(endpointTable.data()));
    d.flow=flow;d.state=DEVICE_STATE_ACTIVE;d.driverId=host.name;d.host=&host;
    // get_device_guid: the REG_BINARY GUID under HKCU\Software\Wine\Drivers\winepulse.drv\devices\<flow>,<pulse name>,
    // made by CoCreateGuid (a version 4 UUID) and kept there the first time (the platform settings hold the user's
    // Proton prefix's)
    std::u16string key=u"Software\\Wine\\Drivers\\winepulse.drv\\devices\\";
    key+=flow==eCapture?u"1,":u"0,";
    key+=Utf16(host.hostName);
    uint32_t type=0;std::vector<uint8_t> data;
    if(Win32RegQuery(c,kHKCU,key,u"guid",type,data)) {
        if(type!=3||data.size()!=16)Stop("a device GUID that is not 16 REG_BINARY bytes");
        std::memcpy(&d.guid,data.data(),16);
    } else {
        uint64_t g[2];
        std::random_device random;
        for(uint64_t& x:g)x=uint64_t(random())<<32|random();
        std::memcpy(&d.guid,g,16);
        d.guid.c=uint16_t((d.guid.c&0x0fff)|0x4000);d.guid.d[0]=uint8_t((d.guid.d[0]&0x3f)|0x80);
        std::vector<uint8_t> bytes(16);std::memcpy(bytes.data(),&d.guid,16);
        Win32RegSet(c,kHKCU,key,u"guid",3,bytes);
        std::string path="HKCU\\";for(char16_t ch:key) {if(ch>=0x80)Stop("a non-ASCII audio device name");path+=char(ch);}
        c.win.registry().SetValue(path,"guid",3,bytes);
    }
    // MMDevice_Create's properties, in its order
    PropValue path;  // set_driver_prop_value(devicepath_key): pulse's get_device_path (no bus: ROOT\MEDIA\index)
    {
        char p[128];std::snprintf(p,sizeof p,"{1}.ROOT\\MEDIA\\%04u",host.index);
        path=Text16(Utf16(p));d.set(kDevicePath,path);
    }
    d.set(kDeviceInterfaceFriendlyName,Text16(d.driverId));
    d.set(kDeviceDesc,Text16(flow==eCapture?u"Microphone":u"Speakers"));
    d.set(kDeviceFriendlyName,Text16((flow==eCapture?u"Microphone (":u"Speakers (")+d.driverId+u")"));
    d.set(kDeviceInterface,Text16(GuidText(d.guid)));
    {const Guid zero{};d.set(kContainerId,Blob(&zero,16));}  // pulse: container_id (no sysfs path: zero), VT_CLSID
    d.set(kFormFactor,Number(host.form));
    if(flow!=eCapture&&host.channelMask)d.set(kPhysicalSpeakers,Number(host.channelMask));
    d.set(kDeviceDriver,Text16(u"winepulse.drv"));
    // set_format: the mix format as 16-bit PCM
    WaveFormat f=host.format;
    if(f.subFormat.a==kSubtypeFloat.a&&!std::memcmp(&f.subFormat,&kSubtypeFloat,16)) {
        f.bits=16;f.blockAlign=uint16_t(f.bits*f.channels/8);f.bytesPerSecond=f.rate*f.blockAlign;f.subFormat=kSubtypePcm;f.validBits=f.bits;
    }
    d.set(kDeviceFormat,Blob(&f,sizeof f));d.set(kOEMFormat,Blob(&f,sizeof f));
    if(isDefault)defaults[flow]=&d;
    return d;
}

uint64_t Alloc16(const std::u16string& s) {
    const uint64_t p=Win32HeapAlloc(2*(s.size()+1));
    for(size_t i=0;i<s.size();++i)Wr<char16_t>(p+2*i,s[i]);
    Wr<char16_t>(p+2*s.size(),0);
    return p;
}
std::u16string DeviceId(const Device& d) {
    char s[64];const Guid& g=d.guid;
    std::snprintf(s,sizeof s,"{0.0.%u.00000000}.{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",d.flow,g.a,g.b,g.c,g.d[0],
                  g.d[1],g.d[2],g.d[3],g.d[4],g.d[5],g.d[6],g.d[7]);
    return Utf16(s);
}
uint32_t AddRefDevice(Device* d) {return uint32_t(__atomic_add_fetch(&d->ref,1,__ATOMIC_SEQ_CST));}
// PROPVARIANT (24 bytes): vt at +0, the value at +8 (ulVal, pwszVal, blob {cbSize +8, pBlobData +16})
void WriteProp(uint64_t pv,const PropValue& v) {
    std::memset(reinterpret_cast<void*>(pv),0,24);
    Wr<uint16_t>(pv,v.vt);
    if(v.vt==VT_LPWSTR)Wr<uint64_t>(pv+8,Alloc16(v.text));
    else if(v.vt==VT_UI4)Wr<uint32_t>(pv+8,v.number);
    else if(v.vt==VT_BLOB) {
        const uint64_t data=Win32HeapAlloc(v.blob.size());
        std::memcpy(reinterpret_cast<void*>(data),v.blob.data(),v.blob.size());
        Wr<uint32_t>(pv+8,uint32_t(v.blob.size()));Wr<uint64_t>(pv+16,data);
    }
}
// ---- audio client: client.c over winepulse's stream (pulse.c pulse_stream, its period timer) ----
// The boundary's "server" is an SDL audio stream on the device: what winepulse writes to PulseAudio
// (pulse_write) is put into it, its queued bytes are PulseAudio's not-yet-played data (writable size = tlength - queued;
// the stream time = bytes played).
std::mutex pulse;  // pulse_lock
uint64_t RtNow() {  // pa_rtclock_now (microseconds, monotonic)
    return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}
struct Period;
struct Stream {
    uint32_t rate=0,channels=0,frameBytes=0;SDL_AudioFormat format{};uint8_t silence=0;
    uint32_t flags=0;uint64_t event=0;
    int64_t defPeriod=0,duration=0;
    uint64_t periodBytes=0,bufsizeFrames=0,realBufsizeBytes=0,periodUsec=0,tlength=0,minreq=0;
    uint64_t lclOffs=0,paOffs=0,held=0,paHeld=0,maxPaHeld=0;
    int64_t locked=0;
    uint64_t local=0,tmp=0,tmpBytes=0;  // guest memory: the local buffer and the wrap-around buffer
    int64_t clockLastpos=0,clockWritten=0;
    bool started=false,paStarted=false,justUnderran=false;
    uint64_t timelineStartStream=0,timelineStartPeriod=0;
    float vol[8]={1,1,1,1,1,1,1,1};
    SDL_AudioStream* sdl=nullptr;
    uint64_t sent=0;  // bytes put into the SDL stream (PulseAudio's write index)
    std::string device;
    Period* period=nullptr;
    Msm2Win32* win=nullptr;
};
// pulse_period: the streams of one device and period share a timer (pa_streams_timer_cb)
struct Period {
    std::string device;uint64_t period=0,streamTime=0,lastTime=0;int64_t adjust=0;
    std::vector<Stream*> streams;Stream* timerStream=nullptr;
    std::condition_variable wake;bool alive=true;
};
std::list<Period> periods;  // active_periods
constexpr uint64_t kTimerAdjustDelay=5000000;  // TIMER_ADJUST_DELAY
uint64_t Queued(const Stream& s) {const int q=SDL_GetAudioStreamQueued(s.sdl);if(q<0)Stop(std::string("SDL_GetAudioStreamQueued: ")+SDL_GetError());return uint64_t(q);}
uint64_t StreamTime(const Stream& s) {return (s.sent-Queued(s))*1000000/(uint64_t(s.frameBytes)*s.rate);}  // pa_stream_get_time
void Silence(const Stream& s,uint64_t p,uint64_t bytes) {std::memset(reinterpret_cast<void*>(p),s.silence,bytes);}
// write_buffer: the per-channel volumes (all 1: as is; all 0: silence), then pa_stream_write
void WriteBuffer(Stream& s,uint64_t buffer,uint64_t bytes) {
    if(!bytes)return;
    uint32_t mute=0;bool adjust=false;
    for(uint32_t i=0;i<s.channels;++i) {adjust|=s.vol[i]!=1.0f;mute+=s.vol[i]==0.0f;}
    if(mute==s.channels)Silence(s,buffer,bytes);
    else if(adjust)Stop("audio stream volumes other than 1 and 0");
    if(!SDL_PutAudioStreamData(s.sdl,reinterpret_cast<const void*>(buffer),int(bytes)))Stop(std::string("SDL_PutAudioStreamData: ")+SDL_GetError());
    s.sent+=bytes;
}
// pulse_write: as much held data as the server takes
void PulseWrite(Stream& s) {
    const uint64_t queued=Queued(s);
    uint64_t bytes=s.tlength>queued?s.tlength-queued:0;  // pa_stream_writable_size
    if(s.justUnderran) {
        if(s.paHeld<bytes) {
            std::vector<uint8_t> silence(bytes-s.paHeld,s.silence);
            if(!SDL_PutAudioStreamData(s.sdl,silence.data(),int(silence.size())))Stop(std::string("SDL_PutAudioStreamData: ")+SDL_GetError());
            s.sent+=silence.size();
        }
        s.justUnderran=false;
    }
    uint64_t buf=s.local+s.paOffs,toWrite;
    bytes=std::min(s.paHeld,bytes);
    if(s.paOffs+bytes>s.realBufsizeBytes) {
        toWrite=s.realBufsizeBytes-s.paOffs;
        WriteBuffer(s,buf,toWrite);
        s.paHeld-=toWrite;
        toWrite=bytes-toWrite;
        s.paOffs=0;buf=s.local;
    } else toWrite=bytes;
    WriteBuffer(s,buf,toWrite);
    s.paOffs=(s.paOffs+toWrite)%s.realBufsizeBytes;
    s.paHeld-=toWrite;
}
// pulse_update_timing_cb, synchronously: the stream started playing once the server consumed data (the started
// callback); an empty server queue while playing is an underflow (just_underran)
void UpdateTiming(Stream& s,Period& p) {
    const uint64_t streamTime=StreamTime(s);
    if(!s.paStarted) {if(s.sent>Queued(s))s.paStarted=true;else return;}
    else if(!Queued(s))s.justUnderran=true;
    const uint64_t periodStreamTime=p.streamTime;
    if(p.timerStream&&(!p.timerStream->paStarted||!p.timerStream->timelineStartPeriod||
                       periodStreamTime-p.timerStream->timelineStartPeriod<kTimerAdjustDelay)) {
        p.timerStream->timelineStartPeriod=0;p.timerStream=nullptr;
    }
    if(!s.timelineStartPeriod) {s.timelineStartPeriod=periodStreamTime;s.timelineStartStream=streamTime;}
    else if(!p.timerStream&&periodStreamTime-s.timelineStartPeriod>kTimerAdjustDelay)p.timerStream=&s;
    if(p.timerStream==&s)
        p.adjust=(int64_t(periodStreamTime-s.timelineStartPeriod)-int64_t(streamTime-s.timelineStartStream))/10;
}
// pa_streams_timer_cb
void PeriodTick(Period& p) {
    p.streamTime+=p.period;
    const uint64_t now=RtNow();
    bool resetTimeline=false;
    if(p.lastTime+p.period<now) {p.lastTime=now;p.adjust=0;resetTimeline=true;}
    for(Stream* s:p.streams) {
        if(s->started) {
            if(resetTimeline) {s->timelineStartPeriod=0;s->timelineStartStream=0;}
            UpdateTiming(*s,p);
            if(s->held) {
                PulseWrite(*s);
                // regardless of what PA does, advance one period
                const uint64_t adv=std::min(s->periodBytes,s->held);
                s->lclOffs=(s->lclOffs+adv)%s->realBufsizeBytes;
                s->held-=adv;
            }
        }
        if(s->event)s->win->objects().set(s->event);
    }
    int64_t adjust=p.adjust;
    const int64_t third=int64_t(p.period/3);
    adjust=std::clamp(adjust,-third,third);
    p.lastTime=p.lastTime+p.period+adjust;
    p.adjust=0;
}
void PeriodThread(Period* p) {
    std::unique_lock<std::mutex> lock(pulse);
    while(p->alive) {
        const auto due=std::chrono::steady_clock::time_point(std::chrono::microseconds(p->lastTime));
        if(p->wake.wait_until(lock,due)==std::cv_status::timeout||std::chrono::steady_clock::now()>=due) {
            if(!p->alive)break;
            if(RtNow()>=p->lastTime)PeriodTick(*p);
        }
    }
    for(auto it=periods.begin();it!=periods.end();++it)if(&*it==p) {periods.erase(it);break;}
}
// pulse_add_stream_to_period
void AddToPeriod(Stream& s) {
    if(s.period) {
        auto& v=s.period->streams;v.erase(std::find(v.begin(),v.end(),&s));v.push_back(&s);return;
    }
    for(Period& p:periods)if(p.alive&&p.period==s.periodUsec&&p.device==s.device) {s.period=&p;p.streams.push_back(&s);return;}
    Period& p=periods.emplace_back();
    p.period=s.periodUsec;p.device=s.device;p.streams.push_back(&s);s.period=&p;
    p.lastTime=RtNow()+p.period;
    std::thread(PeriodThread,&p).detach();
}
void RemoveFromPeriod(Stream& s) {
    if(!s.period)return;
    Period& p=*s.period;
    if(p.timerStream==&s)p.timerStream=nullptr;
    p.streams.erase(std::find(p.streams.begin(),p.streams.end(),&s));
    if(p.streams.empty()) {p.alive=false;p.wake.notify_all();}
    s.period=nullptr;
}

// client.c's audio_client: IAudioClient3 at +0, IAudioRenderClient at +8
struct SessionWrapper;
struct Client {
    uint64_t clientTable,renderTable;
    int32_t ref=0;
    Device* parent=nullptr;
    uint32_t flow=0;
    Stream* stream=nullptr;
    std::string deviceName;
};
static_assert(offsetof(Client,clientTable)==0&&offsetof(Client,renderTable)==8);
Client* FromClient(uint64_t p) {return reinterpret_cast<Client*>(p);}
Client* FromRender(uint64_t p) {return reinterpret_cast<Client*>(p-8);}
// session.c's wrapper of a session without a client (IAudioSessionManager2::GetAudioSessionControl):
// IAudioSessionControl2 at +0; the session's volumes are 1 and it is not muted.
struct SessionControl {uint64_t table;int32_t ref;};
struct SessionManager {uint64_t table;int32_t ref;Device* device;};
// spatialaudio.c's SpatialAudioImpl: ISpatialAudioClient at +0
struct Spatial {uint64_t table;int32_t ref;};

// pulse_stop
uint32_t StopStream(Stream& s) {
    if(!s.started)return S_FALSE_;
    if(!SDL_PauseAudioStreamDevice(s.sdl))Stop(std::string("SDL_PauseAudioStreamDevice: ")+SDL_GetError());
    s.started=false;s.paStarted=false;s.timelineStartPeriod=0;s.timelineStartStream=0;
    return S_OK_;
}
// client_Release: at 0 the client stops, releases its device and its stream (pulse_release_stream)
uint32_t ReleaseClient(Client* cl) {
    const int32_t r=__atomic_sub_fetch(&cl->ref,1,__ATOMIC_SEQ_CST);
    if(r)return uint32_t(r);
    __atomic_sub_fetch(&cl->parent->ref,1,__ATOMIC_SEQ_CST);
    if(Stream* s=cl->stream) {
        std::lock_guard<std::mutex> lock(pulse);
        StopStream(*s);
        RemoveFromPeriod(*s);
        SDL_DestroyAudioStream(s->sdl);
        if(s->tmp)s->win->hostFree(s->tmp);
        s->win->hostFree(s->local);
        delete s;
    }
    delete cl;
    return 0;
}
// validate_wfx
uint32_t ValidateFormat(const WaveFormat& f,uint32_t mode) {
    const bool exclusive=mode==1;
    if(mode>1)return E_INVALIDARG_;
    uint32_t ret=S_OK_;
    if(f.tag==0xfffe) {
        if(f.extra<22)ret=E_INVALIDARG_;
        else if(!f.bytesPerSecond||!f.blockAlign||f.validBits>f.bits)ret=E_INVALIDARG_;
        else if(!f.channels)ret=AUDCLNT_E_UNSUPPORTED_FORMAT;
    }
    if(ret!=S_OK_)return ret;
    switch(f.tag) {
    case 0xfffe:
        if((f.extra!=22&&f.extra!=40)||f.blockAlign!=f.bits/8*f.channels||f.validBits>f.bits||
           f.bytesPerSecond!=uint32_t(f.blockAlign)*f.rate)ret=E_INVALIDARG_;
        if(exclusive)Stop("an exclusive-mode format check");
        if(!std::memcmp(&f.subFormat,&kSubtypeFloat,16)) {
            if(f.bits!=32) {ret=E_INVALIDARG_;break;}
            if(f.validBits!=f.bits)ret=S_FALSE_;
        } else if(!std::memcmp(&f.subFormat,&kSubtypePcm,16)) {
            if(!f.bits||f.bits>32||f.bits%8) {ret=E_INVALIDARG_;break;}
            if(f.validBits!=f.bits&&!(f.bits==32&&f.validBits==24)) {ret=S_FALSE_;break;}
        } else ret=AUDCLNT_E_UNSUPPORTED_FORMAT;
        break;
    case 6: case 7:
        if(f.bits!=8) {ret=E_INVALIDARG_;break;}
        [[fallthrough]];
    case 3:
        if(f.tag==3&&f.bits!=32) {ret=E_INVALIDARG_;break;}
        [[fallthrough]];
    case 1:
        if(f.tag==1&&(!f.bits||f.bits>32||f.bits%8)) {ret=E_INVALIDARG_;break;}
        if(f.channels>2)ret=AUDCLNT_E_UNSUPPORTED_FORMAT;
        break;
    default: ret=AUDCLNT_E_UNSUPPORTED_FORMAT;
    }
    return ret;
}
WaveFormat ReadFormat(uint64_t p) {
    WaveFormat f{};std::memcpy(&f,reinterpret_cast<const void*>(p),18);
    if(f.tag==0xfffe&&f.extra>=22)std::memcpy(&f,reinterpret_cast<const void*>(p),40);
    return f;
}
// pulse_spec_from_waveformat (the formats SDL plays: u8, s16, s32, float32; channels by count in the ALSA order)
uint32_t StreamFormat(Stream& s,const WaveFormat& f) {
    s.rate=f.rate;s.channels=0;s.format=SDL_AUDIO_UNKNOWN;
    switch(f.tag) {
    case 3: if(f.channels&&f.channels<=2&&f.bits==32) {s.format=SDL_AUDIO_F32;s.channels=f.channels;} break;
    case 1:
        if(!f.channels||f.channels>2)break;
        if(f.bits==8)s.format=SDL_AUDIO_U8;else if(f.bits==16)s.format=SDL_AUDIO_S16;else if(f.bits==32)s.format=SDL_AUDIO_S32;
        else return AUDCLNT_E_UNSUPPORTED_FORMAT;
        s.channels=f.channels;break;
    case 0xfffe: {
        if(f.extra!=22&&f.extra!=40)break;
        if(!std::memcmp(&f.subFormat,&kSubtypeFloat,16)&&(!f.validBits||f.validBits==32)&&f.bits==32)s.format=SDL_AUDIO_F32;
        else if(!std::memcmp(&f.subFormat,&kSubtypePcm,16)) {
            const uint32_t valid=f.validBits?f.validBits:f.bits;
            if(!valid||valid>f.bits)break;
            if(f.bits==8&&valid==8)s.format=SDL_AUDIO_U8;else if(f.bits==16&&valid==16)s.format=SDL_AUDIO_S16;
            else if(f.bits==32&&valid==32)s.format=SDL_AUDIO_S32;
            else if(f.bits==24||(f.bits==32&&valid==24))Stop("a 24-bit audio stream");
            else if(f.bits!=8&&f.bits!=16&&f.bits!=32)return AUDCLNT_E_UNSUPPORTED_FORMAT;
        }
        // the channel map from the mask (get_channel_mask(channels) when it is empty or has reserved bits); SDL plays
        // the channels of a count in its standard order
        static const uint32_t defaults[9]={0,0x4,0x3,0xb,0x33,0x3b,0x3f,0x13f,0x63f};
        uint32_t mask=f.channelMask;
        if(!mask||(mask&0xfffc0000u))mask=f.channels<=8?defaults[f.channels]:0;
        if(uint32_t(__builtin_popcount(mask&0x3ffff))<f.channels)break;
        s.channels=f.channels;
        break;
    }
    default: return AUDCLNT_E_UNSUPPORTED_FORMAT;
    }
    if(!s.channels||s.format==SDL_AUDIO_UNKNOWN)return AUDCLNT_E_UNSUPPORTED_FORMAT;
    s.frameBytes=uint32_t(SDL_AUDIO_BYTESIZE(s.format))*s.channels;
    s.silence=s.format==SDL_AUDIO_U8?0x80:0;
    return S_OK_;
}
// get_periods: the device's default and minimum periods, the default at least 10 ms
void Periods(const Client& c,int64_t* def,int64_t* min) {
    if(def)*def=std::max<int64_t>(c.parent->host->period,100000);
    if(min)*min=std::max<int64_t>(c.parent->host->period,30000);  // MinimumPeriod
}
}  // namespace

void RegisterWin32Audio(std::map<std::string,Win32Handler>& h) {
    // CoCreateInstance(clsid, outer, clsctx, iid, out): the class's in-process server is mmdevapi.dll (Wine's
    // registry), its class factory's CreateInstance: no aggregation, then MMDevEnum_Create (QueryInterface on the
    // enumerator). Only the MMDeviceEnumerator class is answered.
    h["ole32.dll!CoCreateInstance"]=[](Win32Call& c){
        const uint64_t clsid=c.arg(0),outer=c.arg(1),iid=c.arg(3),out=c.arg(4);
        if(!Is(clsid,kCLSID_MMDeviceEnumerator))Stop("CoCreateInstance of class "+Text(clsid));
        if(!out) {c.ret(E_POINTER_);return;}
        Wr<uint64_t>(out,0);
        if(outer) {c.ret(CLASS_E_NOAGGREGATION_);return;}
        The().init(c);
        if(!Is(iid,kIUnknown)&&!Is(iid,kIMMDeviceEnumerator)) {c.ret(E_NOINTERFACE_);return;}
        __atomic_add_fetch(&The().enumerator.ref,1,__ATOMIC_SEQ_CST);
        Wr<uint64_t>(out,The().enumeratorAt());
        c.ret(S_OK_);};
    // PropVariantClear (combase): frees what the value owns (CoTaskMemFree), then zeroes it (VT_EMPTY). Only the
    // types the property store hands out are answered.
    h["ole32.dll!PropVariantClear"]=[](Win32Call& c){
        const uint64_t pv=c.arg(0);
        if(!pv) {c.ret(S_OK_);return;}
        switch(Rd<uint16_t>(pv)) {
        case VT_EMPTY: case VT_UI4: break;
        case VT_LPWSTR: if(Rd<uint64_t>(pv+8))Win32HeapFree(Rd<uint64_t>(pv+8));break;
        case VT_BLOB: if(Rd<uint64_t>(pv+16))Win32HeapFree(Rd<uint64_t>(pv+16));break;
        default: Stop("PropVariantClear of type "+std::to_string(Rd<uint16_t>(pv)));
        }
        std::memset(reinterpret_cast<void*>(pv),0,24);c.ret(S_OK_);};
    auto M=[&](const std::string& object,const char* method,Win32Handler f) {h[kDll+object+"."+method]=std::move(f);};
    M("enumerator","QueryInterface",[](Win32Call& c){
        const uint64_t iid=c.arg(1),out=c.arg(2);
        if(!out) {c.ret(E_POINTER_);return;}
        if(!Is(iid,kIUnknown)&&!Is(iid,kIMMDeviceEnumerator)) {Wr<uint64_t>(out,0);c.ret(E_NOINTERFACE_);return;}
        __atomic_add_fetch(&The().enumerator.ref,1,__ATOMIC_SEQ_CST);
        Wr<uint64_t>(out,The().enumeratorAt());c.ret(S_OK_);});
    M("enumerator","AddRef",[](Win32Call& c){c.ret(uint32_t(__atomic_add_fetch(&The().enumerator.ref,1,__ATOMIC_SEQ_CST)));});
    M("enumerator","Release",[](Win32Call& c){c.ret(uint32_t(__atomic_sub_fetch(&The().enumerator.ref,1,__ATOMIC_SEQ_CST)));});
    // EnumAudioEndpoints(flow, mask, out): MMDevCol_Create over device_list
    M("enumerator","EnumAudioEndpoints",[](Win32Call& c){
        const uint32_t flow=uint32_t(c.arg(1)),mask=uint32_t(c.arg(2));const uint64_t out=c.arg(3);
        if(!out) {c.ret(E_POINTER_);return;}
        Wr<uint64_t>(out,0);
        if(flow>eAll||(mask&~DEVICE_STATEMASK_ALL)) {c.ret(E_INVALIDARG_);return;}
        Mmdevapi& m=The();
        auto* col=new Collection{uint64_t(uintptr_t(m.collectionTable.data())),1,{}};
        for(Device& d:m.devices)if((d.flow==flow||flow==eAll)&&(d.state&mask)) {col->devices.push_back(&d);AddRefDevice(&d);}
        Wr<uint64_t>(out,uint64_t(uintptr_t(col)));c.ret(S_OK_);});
    // GetDefaultAudioEndpoint(flow, role, out): no DefaultOutput/DefaultInput under HKCU\Software\Wine\Drivers\
    // winepulse.drv in the platform's registry, so the driver's default (the first device)
    M("enumerator","GetDefaultAudioEndpoint",[](Win32Call& c){
        const uint32_t flow=uint32_t(c.arg(1)),role=uint32_t(c.arg(2));const uint64_t out=c.arg(3);
        if(!out) {c.ret(E_POINTER_);return;}
        if((flow!=eRender&&flow!=eCapture)||role>2) {c.ret(E_INVALIDARG_);return;}
        Wr<uint64_t>(out,0);
        Device* d=The().defaults[flow];
        if(!d) {c.ret(E_NOTFOUND_);return;}
        AddRefDevice(d);Wr<uint64_t>(out,d->at());c.ret(S_OK_);});
    M("enumerator","GetDevice",[](Win32Call& c){
        const uint64_t name=c.arg(1),out=c.arg(2);
        if(!name||!out) {c.ret(E_POINTER_);return;}
        std::u16string id;for(uint64_t p=name;Rd<char16_t>(p);p+=2)id+=Rd<char16_t>(p);
        for(Device& d:The().devices)if(DeviceId(d)==id) {AddRefDevice(&d);Wr<uint64_t>(out,d.at());c.ret(S_OK_);return;}
        c.ret(E_INVALIDARG_);});
    // RegisterEndpointNotificationCallback: Wine keeps the client and starts its notification thread, which reports
    // default-device changes it sees in the registry; the platform's defaults never change, so no thread is made.
    M("enumerator","RegisterEndpointNotificationCallback",[](Win32Call& c){
        if(!c.arg(1)) {c.ret(E_POINTER_);return;}
        std::lock_guard<std::mutex> l(The().mutex);The().clients.push_back(c.arg(1));c.ret(S_OK_);});
    M("enumerator","UnregisterEndpointNotificationCallback",[](Win32Call& c){
        if(!c.arg(1)) {c.ret(E_POINTER_);return;}
        std::lock_guard<std::mutex> l(The().mutex);
        auto& v=The().clients;
        for(auto it=v.begin();it!=v.end();++it)if(*it==c.arg(1)) {v.erase(it);c.ret(S_OK_);return;}
        c.ret(E_NOTFOUND_);});
    // collection
    auto col=[](uint64_t p){return reinterpret_cast<Collection*>(p);};
    M("collection","QueryInterface",[col](Win32Call& c){
        const uint64_t iid=c.arg(1),out=c.arg(2);
        if(!out) {c.ret(E_POINTER_);return;}
        if(!Is(iid,kIUnknown)&&!Is(iid,kIMMDeviceCollection)) {Wr<uint64_t>(out,0);c.ret(E_NOINTERFACE_);return;}
        __atomic_add_fetch(&col(c.arg(0))->ref,1,__ATOMIC_SEQ_CST);Wr<uint64_t>(out,c.arg(0));c.ret(S_OK_);});
    M("collection","AddRef",[col](Win32Call& c){c.ret(uint32_t(__atomic_add_fetch(&col(c.arg(0))->ref,1,__ATOMIC_SEQ_CST)));});
    M("collection","Release",[col](Win32Call& c){
        Collection* x=col(c.arg(0));
        const int32_t r=__atomic_sub_fetch(&x->ref,1,__ATOMIC_SEQ_CST);
        if(!r) {for(Device* d:x->devices)__atomic_sub_fetch(&d->ref,1,__ATOMIC_SEQ_CST);delete x;}
        c.ret(uint32_t(r));});
    M("collection","GetCount",[col](Win32Call& c){
        if(!c.arg(1)) {c.ret(E_POINTER_);return;}
        Wr<uint32_t>(c.arg(1),uint32_t(col(c.arg(0))->devices.size()));c.ret(S_OK_);});
    M("collection","Item",[col](Win32Call& c){
        Collection* x=col(c.arg(0));const uint32_t n=uint32_t(c.arg(1));const uint64_t out=c.arg(2);
        if(!out) {c.ret(E_POINTER_);return;}
        if(n>=x->devices.size()) {Wr<uint64_t>(out,0);c.ret(E_INVALIDARG_);return;}
        AddRefDevice(x->devices[n]);Wr<uint64_t>(out,x->devices[n]->at());c.ret(S_OK_);});
    // device (MMDevice): its Release never frees (Wine)
    auto deviceQI=[](Win32Call& c,Device* d){
        const uint64_t iid=c.arg(1),out=c.arg(2);
        if(!out) {c.ret(E_POINTER_);return;}
        Wr<uint64_t>(out,0);
        uint64_t r=0;
        if(Is(iid,kIUnknown)||Is(iid,kIMMDevice))r=d->at();else if(Is(iid,kIMMEndpoint))r=d->at()+8;
        if(!r) {c.ret(E_NOINTERFACE_);return;}
        AddRefDevice(d);Wr<uint64_t>(out,r);c.ret(S_OK_);};
    M("device","QueryInterface",[deviceQI](Win32Call& c){deviceQI(c,FromDevice(c.arg(0)));});
    M("device","AddRef",[](Win32Call& c){c.ret(AddRefDevice(FromDevice(c.arg(0))));});
    M("device","Release",[](Win32Call& c){c.ret(uint32_t(__atomic_sub_fetch(&FromDevice(c.arg(0))->ref,1,__ATOMIC_SEQ_CST)));});
    M("endpoint","QueryInterface",[deviceQI](Win32Call& c){deviceQI(c,FromEndpoint(c.arg(0)));});
    M("endpoint","AddRef",[](Win32Call& c){c.ret(AddRefDevice(FromEndpoint(c.arg(0))));});
    M("endpoint","Release",[](Win32Call& c){c.ret(uint32_t(__atomic_sub_fetch(&FromEndpoint(c.arg(0))->ref,1,__ATOMIC_SEQ_CST)));});
    M("endpoint","GetDataFlow",[](Win32Call& c){
        if(!c.arg(1)) {c.ret(E_POINTER_);return;}
        Wr<uint32_t>(c.arg(1),FromEndpoint(c.arg(0))->flow);c.ret(S_OK_);});
    M("device","GetId",[](Win32Call& c){
        if(!c.arg(1)) {c.ret(E_POINTER_);return;}
        Wr<uint64_t>(c.arg(1),Alloc16(DeviceId(*FromDevice(c.arg(0)))));c.ret(S_OK_);});
    M("device","GetState",[](Win32Call& c){
        if(!c.arg(1)) {c.ret(E_POINTER_);return;}
        Wr<uint32_t>(c.arg(1),FromDevice(c.arg(0))->state);c.ret(S_OK_);});
    M("device","OpenPropertyStore",[](Win32Call& c){
        const uint32_t access=uint32_t(c.arg(1));const uint64_t out=c.arg(2);
        if(!out) {c.ret(E_POINTER_);return;}
        if(access!=STGM_READ&&access!=STGM_WRITE&&access!=STGM_READWRITE) {c.ret(E_INVALIDARG_);return;}
        auto* store=new PropertyStore{uint64_t(uintptr_t(The().storeTable.data())),1,FromDevice(c.arg(0)),access};
        Wr<uint64_t>(out,uint64_t(uintptr_t(store)));c.ret(S_OK_);});
    // property store
    auto store=[](uint64_t p){return reinterpret_cast<PropertyStore*>(p);};
    M("property_store","QueryInterface",[store](Win32Call& c){
        const uint64_t iid=c.arg(1),out=c.arg(2);
        if(!out) {c.ret(E_POINTER_);return;}
        if(!Is(iid,kIUnknown)&&!Is(iid,kIPropertyStore)) {Wr<uint64_t>(out,0);c.ret(E_NOINTERFACE_);return;}
        __atomic_add_fetch(&store(c.arg(0))->ref,1,__ATOMIC_SEQ_CST);Wr<uint64_t>(out,c.arg(0));c.ret(S_OK_);});
    M("property_store","AddRef",[store](Win32Call& c){c.ret(uint32_t(__atomic_add_fetch(&store(c.arg(0))->ref,1,__ATOMIC_SEQ_CST)));});
    M("property_store","Release",[store](Win32Call& c){
        PropertyStore* x=store(c.arg(0));
        const int32_t r=__atomic_sub_fetch(&x->ref,1,__ATOMIC_SEQ_CST);
        if(!r)delete x;
        c.ret(uint32_t(r));});
    // GetValue: PKEY_AudioEndpoint_GUID from the device's GUID; else the stored property, VT_EMPTY when unset
    M("property_store","GetValue",[store](Win32Call& c){
        PropertyStore* x=store(c.arg(0));const uint64_t key=c.arg(1),pv=c.arg(2);
        if(!key||!pv) {c.ret(E_POINTER_);return;}
        if(x->access!=STGM_READ&&x->access!=STGM_READWRITE) {c.ret(STG_E_ACCESSDENIED_);return;}
        const PropKey k=Rd<PropKey>(key);
        if(Same(k,kEndpointGuid)) {WriteProp(pv,Text16(GuidText(x->parent->guid)));c.ret(S_OK_);return;}
        const PropValue* v=x->parent->prop(k);
        WriteProp(pv,v?*v:PropValue{});c.ret(S_OK_);});
    // ---- MMDevice::Activate ----
    M("device","Activate",[](Win32Call& c){
        Device* d=FromDevice(c.arg(0));const uint64_t iid=c.arg(1),out=c.arg(4);
        if(!out) {c.ret(E_POINTER_);return;}
        Mmdevapi& m=The();
        if(Is(iid,kIAudioClient)||Is(iid,kIAudioClient2)||Is(iid,kIAudioClient3)) {
            // AudioClient_Create: the client holds its device; ref 1
            auto* cl=new Client{uint64_t(uintptr_t(m.clientTable.data())),uint64_t(uintptr_t(m.renderTable.data()))};
            cl->parent=d;cl->flow=d->flow;cl->deviceName=d->host->hostName;cl->ref=1;
            AddRefDevice(d);
            Wr<uint64_t>(out,uint64_t(uintptr_t(cl)));c.ret(S_OK_);return;
        }
        if(Is(iid,kIAudioSessionManager)||Is(iid,kIAudioSessionManager2)) {
            auto* sm=new SessionManager{uint64_t(uintptr_t(m.sessionManagerTable.data())),1,d};
            Wr<uint64_t>(out,uint64_t(uintptr_t(sm)));c.ret(S_OK_);return;
        }
        if(Is(iid,kISpatialAudioClient)) {
            // SpatialAudioClient_Create: an IAudioClient of the device answers its object format (48 kHz float mono)
            // as supported in shared mode (validate_wfx, pulse_is_format_supported), then is released
            auto* sp=new Spatial{uint64_t(uintptr_t(m.spatialTable.data())),1};
            Wr<uint64_t>(out,uint64_t(uintptr_t(sp)));c.ret(S_OK_);return;
        }
        Stop("IMMDevice::Activate of "+Text(iid));});
    // ---- ISpatialAudioClient ----
    auto spatial=[](uint64_t p){return reinterpret_cast<Spatial*>(p);};
    M("spatial","QueryInterface",[spatial](Win32Call& c){
        const uint64_t iid=c.arg(1),out=c.arg(2);
        if(!out) {c.ret(E_POINTER_);return;}
        if(!Is(iid,kIUnknown)&&!Is(iid,kISpatialAudioClient)) {Wr<uint64_t>(out,0);c.ret(E_NOINTERFACE_);return;}
        __atomic_add_fetch(&spatial(c.arg(0))->ref,1,__ATOMIC_SEQ_CST);Wr<uint64_t>(out,c.arg(0));c.ret(S_OK_);});
    M("spatial","AddRef",[spatial](Win32Call& c){c.ret(uint32_t(__atomic_add_fetch(&spatial(c.arg(0))->ref,1,__ATOMIC_SEQ_CST)));});
    M("spatial","Release",[spatial](Win32Call& c){
        Spatial* x=spatial(c.arg(0));const int32_t r=__atomic_sub_fetch(&x->ref,1,__ATOMIC_SEQ_CST);
        if(!r)delete x;
        c.ret(uint32_t(r));});
    // SAC_GetMaxDynamicObjectCount: 0
    M("spatial","GetMaxDynamicObjectCount",[](Win32Call& c){Wr<uint32_t>(c.arg(1),0);c.ret(S_OK_);});
    // ---- IAudioSessionManager2 ----
    auto manager=[](uint64_t p){return reinterpret_cast<SessionManager*>(p);};
    M("session_manager","QueryInterface",[manager](Win32Call& c){
        const uint64_t iid=c.arg(1),out=c.arg(2);
        if(!out) {c.ret(E_POINTER_);return;}
        if(!Is(iid,kIUnknown)&&!Is(iid,kIAudioSessionManager)&&!Is(iid,kIAudioSessionManager2)) {Wr<uint64_t>(out,0);c.ret(E_NOINTERFACE_);return;}
        __atomic_add_fetch(&manager(c.arg(0))->ref,1,__ATOMIC_SEQ_CST);Wr<uint64_t>(out,c.arg(0));c.ret(S_OK_);});
    M("session_manager","AddRef",[manager](Win32Call& c){c.ret(uint32_t(__atomic_add_fetch(&manager(c.arg(0))->ref,1,__ATOMIC_SEQ_CST)));});
    M("session_manager","Release",[manager](Win32Call& c){
        SessionManager* x=manager(c.arg(0));const int32_t r=__atomic_sub_fetch(&x->ref,1,__ATOMIC_SEQ_CST);
        if(!r)delete x;
        c.ret(uint32_t(r));});
    // GetAudioSessionControl(guid, flags, out): the session's wrapper without a client (get_audio_session_wrapper)
    M("session_manager","GetAudioSessionControl",[](Win32Call& c){
        const uint64_t out=c.arg(3);
        auto* w=new SessionControl{uint64_t(uintptr_t(The().sessionControlTable.data())),1};
        Wr<uint64_t>(out,uint64_t(uintptr_t(w)));c.ret(S_OK_);});
    auto control=[](uint64_t p){return reinterpret_cast<SessionControl*>(p);};
    M("session_control","QueryInterface",[control](Win32Call& c){
        const uint64_t iid=c.arg(1),out=c.arg(2);
        if(!out) {c.ret(E_POINTER_);return;}
        if(!Is(iid,kIUnknown)&&!Is(iid,kIAudioSessionControl)&&!Is(iid,kIAudioSessionControl2)) {Wr<uint64_t>(out,0);c.ret(E_NOINTERFACE_);return;}
        __atomic_add_fetch(&control(c.arg(0))->ref,1,__ATOMIC_SEQ_CST);Wr<uint64_t>(out,c.arg(0));c.ret(S_OK_);});
    M("session_control","AddRef",[control](Win32Call& c){c.ret(uint32_t(__atomic_add_fetch(&control(c.arg(0))->ref,1,__ATOMIC_SEQ_CST)));});
    M("session_control","Release",[control](Win32Call& c){
        SessionControl* x=control(c.arg(0));const int32_t r=__atomic_sub_fetch(&x->ref,1,__ATOMIC_SEQ_CST);
        if(!r)delete x;
        c.ret(uint32_t(r));});
    M("session_control","SetDuckingPreference",[](Win32Call& c){c.ret(S_OK_);});
    // ---- IAudioClient3 ----
    M("client","QueryInterface",[](Win32Call& c){
        const uint64_t iid=c.arg(1),out=c.arg(2);
        if(!out) {c.ret(E_POINTER_);return;}
        if(!Is(iid,kIUnknown)&&!Is(iid,kIAudioClient)&&!Is(iid,kIAudioClient2)&&!Is(iid,kIAudioClient3)) {
            Wr<uint64_t>(out,0);c.ret(E_NOINTERFACE_);return;}
        __atomic_add_fetch(&FromClient(c.arg(0))->ref,1,__ATOMIC_SEQ_CST);Wr<uint64_t>(out,c.arg(0));c.ret(S_OK_);});
    M("client","AddRef",[](Win32Call& c){c.ret(uint32_t(__atomic_add_fetch(&FromClient(c.arg(0))->ref,1,__ATOMIC_SEQ_CST)));});
    M("client","Release",[](Win32Call& c){c.ret(ReleaseClient(FromClient(c.arg(0))));});
    M("client","GetMixFormat",[](Win32Call& c){
        const uint64_t out=c.arg(1);
        if(!out) {c.ret(E_POINTER_);return;}
        const uint64_t f=Win32HeapAlloc(sizeof(WaveFormat));
        std::memcpy(reinterpret_cast<void*>(f),&FromClient(c.arg(0))->parent->host->format,sizeof(WaveFormat));
        Wr<uint64_t>(out,f);c.ret(S_OK_);});
    M("client","GetDevicePeriod",[](Win32Call& c){
        const uint64_t def=c.arg(1),min=c.arg(2);
        if(!def&&!min) {c.ret(E_POINTER_);return;}
        int64_t d,m;Periods(*FromClient(c.arg(0)),&d,&m);
        if(def)Wr<int64_t>(def,d);
        if(min)Wr<int64_t>(min,m);
        c.ret(S_OK_);});
    // IsFormatSupported(mode, fmt, closest)
    M("client","IsFormatSupported",[](Win32Call& c){
        Client* cl=FromClient(c.arg(0));const uint32_t mode=uint32_t(c.arg(1));const uint64_t fmt=c.arg(2),out=c.arg(3);
        if(out)Wr<uint64_t>(out,0);
        if(!fmt||(mode==0&&!out)) {c.ret(E_POINTER_);return;}
        uint32_t hr=ValidateFormat(ReadFormat(fmt),mode);
        if(hr&0x80000000u) {c.ret(hr);return;}
        if(hr==S_OK_)hr=mode==1?AUDCLNT_E_EXCLUSIVE_MODE_NOT_ALLOWED:S_OK_;  // pulse_is_format_supported
        if(hr==S_FALSE_) {
            if(mode==1) {c.ret(AUDCLNT_E_UNSUPPORTED_FORMAT);return;}
            const uint64_t f=Win32HeapAlloc(sizeof(WaveFormat));
            std::memcpy(reinterpret_cast<void*>(f),&cl->parent->host->format,sizeof(WaveFormat));
            Wr<uint64_t>(out,f);c.ret(S_FALSE_);return;
        }
        if(hr==AUDCLNT_E_EXCLUSIVE_MODE_NOT_ALLOWED&&cl->flow==eCapture)hr=AUDCLNT_E_UNSUPPORTED_FORMAT;
        c.ret(hr);});
    // Initialize(mode, flags, duration, period, fmt, session) -> stream_init(force_def_period)
    M("client","Initialize",[](Win32Call& c){
        Client* cl=FromClient(c.arg(0));
        const uint32_t mode=uint32_t(c.arg(1)),flags=uint32_t(c.arg(2));
        int64_t duration=int64_t(c.arg(3)),period=int64_t(c.arg(4));
        const uint64_t fmt=c.arg(5),session=c.arg(6);
        if(!fmt) {c.ret(E_POINTER_);return;}
        if(mode>1||(flags&~kKnownStreamFlags)) {c.ret(E_INVALIDARG_);return;}
        if(flags&0x30000)Stop("a cross-process or loopback audio stream");
        static const uint8_t null[16]={};
        if(session&&std::memcmp(reinterpret_cast<const void*>(session),null,16))Stop("an audio stream in a named session");
        const WaveFormat f=ReadFormat(fmt);
        uint32_t hr=ValidateFormat(f,mode);
        if(hr==S_FALSE_)hr=AUDCLNT_E_UNSUPPORTED_FORMAT;
        if(hr!=S_OK_) {c.ret(hr);return;}
        std::lock_guard<std::mutex> lock(pulse);
        if(cl->stream) {c.ret(AUDCLNT_E_ALREADY_INITIALIZED);return;}
        // adjust_timing (force_def_period)
        int64_t def,min;Periods(*cl,&def,&min);
        if(mode==1)Stop("an exclusive-mode audio stream");
        period=def;
        if(duration<3*period)duration=3*period;
        // pulse_create_stream
        auto* s=new Stream;
        s->win=&c.win;
        if((hr=StreamFormat(*s,f))!=S_OK_) {delete s;c.ret(hr);return;}
        s->defPeriod=period;s->duration=duration;
        s->periodBytes=uint64_t(s->frameBytes)*uint64_t((int64_t(period)*s->rate+5000000)/10000000);  // muldiv
        s->bufsizeFrames=uint64_t(std::ceil(double(duration)/10000000.*f.rate));
        s->periodUsec=uint64_t(period/10);
        s->flags=flags;
        // pulse_stream_connect: corked, minreq = the period, tlength = 3 periods
        s->minreq=s->periodBytes;s->tlength=3*s->periodBytes;
        s->device=cl->deviceName;
        const SDL_AudioSpec spec{s->format,int(s->channels),int(s->rate)};
        s->sdl=SDL_OpenAudioDeviceStream(cl->parent->host->sdl,&spec,nullptr,nullptr);
        if(!s->sdl)Stop(std::string("SDL_OpenAudioDeviceStream: ")+SDL_GetError());
        {SDL_AudioSpec opened{};int frames=0;
         if(!SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(s->sdl),&opened,&frames)||frames!=kDeviceFrames)
             Stop("the opened SDL audio device runs "+std::to_string(frames)+" sample frames, not "+std::to_string(kDeviceFrames));}
        s->realBufsizeBytes=s->bufsizeFrames*2*s->frameBytes;
        s->local=c.win.hostAlloc(s->realBufsizeBytes);
        cl->stream=s;
        c.ret(S_OK_);});
    M("client","GetBufferSize",[](Win32Call& c){
        Client* cl=FromClient(c.arg(0));
        if(!c.arg(1)) {c.ret(E_POINTER_);return;}
        if(!cl->stream) {c.ret(AUDCLNT_E_NOT_INITIALIZED);return;}
        std::lock_guard<std::mutex> lock(pulse);
        Wr<uint32_t>(c.arg(1),uint32_t(cl->stream->bufsizeFrames));c.ret(S_OK_);});
    // GetStreamLatency: minreq frames + the period
    M("client","GetStreamLatency",[](Win32Call& c){
        Client* cl=FromClient(c.arg(0));
        if(!c.arg(1)) {c.ret(E_POINTER_);return;}
        if(!cl->stream) {c.ret(AUDCLNT_E_NOT_INITIALIZED);return;}
        std::lock_guard<std::mutex> lock(pulse);
        const Stream& s=*cl->stream;
        Wr<int64_t>(c.arg(1),int64_t(s.minreq/s.frameBytes)*10000000/int64_t(s.rate)+s.defPeriod);c.ret(S_OK_);});
    M("client","GetCurrentPadding",[](Win32Call& c){
        Client* cl=FromClient(c.arg(0));
        if(!c.arg(1)) {c.ret(E_POINTER_);return;}
        if(!cl->stream) {c.ret(AUDCLNT_E_NOT_INITIALIZED);return;}
        std::lock_guard<std::mutex> lock(pulse);
        if(cl->flow!=eRender)Stop("capture padding");
        Wr<uint32_t>(c.arg(1),uint32_t(cl->stream->held/cl->stream->frameBytes));c.ret(S_OK_);});
    M("client","SetEventHandle",[](Win32Call& c){
        Client* cl=FromClient(c.arg(0));const uint64_t event=c.arg(1);
        if(!event) {c.ret(E_INVALIDARG_);return;}
        if(!cl->stream) {c.ret(AUDCLNT_E_NOT_INITIALIZED);return;}
        std::lock_guard<std::mutex> lock(pulse);
        Stream& s=*cl->stream;
        if(!(s.flags&AUDCLNT_STREAMFLAGS_EVENTCALLBACK)) {c.ret(AUDCLNT_E_EVENTHANDLE_NOT_EXPECTED);return;}
        if(s.event) {c.ret(ERROR_INVALID_NAME_HR);return;}
        s.event=event;c.ret(S_OK_);});
    M("client","GetService",[](Win32Call& c){
        Client* cl=FromClient(c.arg(0));const uint64_t iid=c.arg(1),out=c.arg(2);
        if(!out) {c.ret(E_POINTER_);return;}
        Wr<uint64_t>(out,0);
        if(!cl->stream) {c.ret(AUDCLNT_E_NOT_INITIALIZED);return;}
        if(!Is(iid,kIAudioRenderClient))Stop("IAudioClient::GetService of "+Text(iid));
        if(cl->flow!=eRender) {c.ret(AUDCLNT_E_WRONG_ENDPOINT_TYPE);return;}
        __atomic_add_fetch(&cl->ref,1,__ATOMIC_SEQ_CST);
        Wr<uint64_t>(out,uint64_t(uintptr_t(cl))+8);c.ret(S_OK_);});
    M("client","IsOffloadCapable",[](Win32Call& c){
        if(!c.arg(2)) {c.ret(E_INVALIDARG_);return;}
        Wr<uint32_t>(c.arg(2),0);c.ret(S_OK_);});
    // SetClientProperties: AudioClientProperties (16 bytes) or the Windows 8 one (12 bytes); no offload
    M("client","SetClientProperties",[](Win32Call& c){
        const uint64_t p=c.arg(1);
        if(!p) {c.ret(E_POINTER_);return;}
        const uint32_t size=Rd<uint32_t>(p);
        if(size!=16&&size!=12) {c.ret(E_INVALIDARG_);return;}
        c.ret(Rd<uint32_t>(p+4)?AUDCLNT_E_ENDPOINT_OFFLOAD_NOT_CAPABLE:S_OK_);});
    M("client","Start",[](Win32Call& c){
        Client* cl=FromClient(c.arg(0));
        std::lock_guard<std::mutex> lock(pulse);
        if(!cl->stream) {c.ret(AUDCLNT_E_NOT_INITIALIZED);return;}
        Stream& s=*cl->stream;
        if((s.flags&AUDCLNT_STREAMFLAGS_EVENTCALLBACK)&&!s.event) {c.ret(AUDCLNT_E_EVENTHANDLE_NOT_SET);return;}
        if(s.started) {c.ret(AUDCLNT_E_NOT_STOPPED);return;}
        PulseWrite(s);
        if(!SDL_ResumeAudioStreamDevice(s.sdl))Stop(std::string("SDL_ResumeAudioStreamDevice: ")+SDL_GetError());
        s.started=true;
        AddToPeriod(s);
        c.ret(S_OK_);});
    M("client","Stop",[](Win32Call& c){
        Client* cl=FromClient(c.arg(0));
        if(!cl->stream) {c.ret(AUDCLNT_E_NOT_INITIALIZED);return;}
        std::lock_guard<std::mutex> lock(pulse);
        c.ret(StopStream(*cl->stream));});
    M("client","Reset",[](Win32Call& c){
        Client* cl=FromClient(c.arg(0));
        if(!cl->stream) {c.ret(AUDCLNT_E_NOT_INITIALIZED);return;}
        std::lock_guard<std::mutex> lock(pulse);
        Stream& s=*cl->stream;
        if(s.started) {c.ret(AUDCLNT_E_NOT_STOPPED);return;}
        if(s.locked) {c.ret(AUDCLNT_E_BUFFER_OPERATION_PENDING);return;}
        // the render buffer's data are flushed from the server
        if(s.held&&!SDL_ClearAudioStream(s.sdl))Stop(std::string("SDL_ClearAudioStream: ")+SDL_GetError());
        s.sent=0;
        s.clockLastpos=s.clockWritten=0;s.paOffs=s.lclOffs=0;s.held=s.paHeld=0;
        c.ret(S_OK_);});
    // ---- IAudioRenderClient ----
    M("render","QueryInterface",[](Win32Call& c){
        const uint64_t iid=c.arg(1),out=c.arg(2);
        if(!out) {c.ret(E_POINTER_);return;}
        if(!Is(iid,kIUnknown)&&!Is(iid,kIAudioRenderClient)) {Wr<uint64_t>(out,0);c.ret(E_NOINTERFACE_);return;}
        __atomic_add_fetch(&FromRender(c.arg(0))->ref,1,__ATOMIC_SEQ_CST);Wr<uint64_t>(out,c.arg(0));c.ret(S_OK_);});
    M("render","AddRef",[](Win32Call& c){c.ret(uint32_t(__atomic_add_fetch(&FromRender(c.arg(0))->ref,1,__ATOMIC_SEQ_CST)));});
    M("render","Release",[](Win32Call& c){c.ret(ReleaseClient(FromRender(c.arg(0))));});
    // GetBuffer(frames, data*): pulse_get_render_buffer
    M("render","GetBuffer",[](Win32Call& c){
        Client* cl=FromRender(c.arg(0));const uint32_t frames=uint32_t(c.arg(1));const uint64_t data=c.arg(2);
        if(!data) {c.ret(E_POINTER_);return;}
        Wr<uint64_t>(data,0);
        if(!cl->stream) {c.ret(AUDCLNT_E_NOT_INITIALIZED);return;}
        std::lock_guard<std::mutex> lock(pulse);
        Stream& s=*cl->stream;
        if(s.locked) {c.ret(AUDCLNT_E_OUT_OF_ORDER);return;}
        if(!frames) {c.ret(S_OK_);return;}
        if(s.held/s.frameBytes+frames>s.bufsizeFrames) {c.ret(AUDCLNT_E_BUFFER_TOO_LARGE);return;}
        const uint64_t bytes=uint64_t(frames)*s.frameBytes,wri=(s.lclOffs+s.held)%s.realBufsizeBytes;
        uint64_t p;
        if(wri+bytes>s.realBufsizeBytes) {
            if(s.tmpBytes<bytes) {if(s.tmp)c.win.hostFree(s.tmp);s.tmp=c.win.hostAlloc(bytes);s.tmpBytes=bytes;}
            p=s.tmp;s.locked=-int64_t(bytes);
        } else {p=s.local+wri;s.locked=int64_t(bytes);}
        Silence(s,p,bytes);
        Wr<uint64_t>(data,p);c.ret(S_OK_);});
    // ReleaseBuffer(frames, flags): pulse_release_render_buffer
    M("render","ReleaseBuffer",[](Win32Call& c){
        Client* cl=FromRender(c.arg(0));const uint32_t written=uint32_t(c.arg(1)),flags=uint32_t(c.arg(2));
        if(!cl->stream) {c.ret(AUDCLNT_E_NOT_INITIALIZED);return;}
        std::lock_guard<std::mutex> lock(pulse);
        Stream& s=*cl->stream;
        if(!s.locked||!written) {s.locked=0;c.ret(written?AUDCLNT_E_OUT_OF_ORDER:S_OK_);return;}
        const uint64_t bytes=uint64_t(written)*s.frameBytes;
        if(bytes>uint64_t(s.locked>=0?s.locked:-s.locked)) {c.ret(AUDCLNT_E_INVALID_SIZE);return;}
        const uint64_t buffer=s.locked>=0?s.local+(s.lclOffs+s.held)%s.realBufsizeBytes:s.tmp;
        if(flags&AUDCLNT_BUFFERFLAGS_SILENT)Silence(s,buffer,bytes);
        if(s.locked<0) {  // pulse_wrap_buffer
            const uint64_t wri=(s.lclOffs+s.held)%s.realBufsizeBytes,chunk=s.realBufsizeBytes-wri;
            if(bytes<=chunk)std::memcpy(reinterpret_cast<void*>(s.local+wri),reinterpret_cast<const void*>(buffer),bytes);
            else {
                std::memcpy(reinterpret_cast<void*>(s.local+wri),reinterpret_cast<const void*>(buffer),chunk);
                std::memcpy(reinterpret_cast<void*>(s.local),reinterpret_cast<const void*>(buffer+chunk),bytes-chunk);
            }
        }
        s.held+=bytes;s.paHeld+=bytes;
        if(s.paHeld>s.maxPaHeld)s.maxPaHeld=s.paHeld;
        if(s.paHeld>s.realBufsizeBytes) {s.maxPaHeld=0;s.paOffs=s.lclOffs;s.paHeld=s.held;}
        s.clockWritten+=int64_t(bytes);
        s.locked=0;
        PulseWrite(s);
        c.ret(S_OK_);});
}
}  // namespace tse
