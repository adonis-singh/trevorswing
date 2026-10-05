// See graphics_settings.h.
#include "msm2/graphics_settings.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <stdexcept>

namespace msm2::platform::graphics {
namespace {
template<class T> T Read(const void* p,size_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,size_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
float Max(float a,float b) {return a>b?a:b;}
float Min(float a,float b) {return a<b?a:b;}
int32_t W(const Mode& m) {return Read<int32_t>(m.b,0);}
int32_t H(const Mode& m) {return Read<int32_t>(m.b,4);}
// 31e9d90: real modes (+c == 0) first, then width, then height.
bool ModeBefore(const Mode& a,const Mode& b) {
    const bool va=Read<int32_t>(a.b,0xc)!=0,vb=Read<int32_t>(b.b,0xc)!=0;
    if(va!=vb)return !va&&vb;
    const uint32_t wa=Read<uint32_t>(a.b,0),wb=Read<uint32_t>(b.b,0);
    if(wa!=wb)return wa<wb;
    return Read<uint32_t>(a.b,4)<Read<uint32_t>(b.b,4);
}
// cdq/xor/sub on a wrapped 32-bit difference (INT_MIN stays INT_MIN).
int32_t Abs32(uint32_t x) {const uint32_t s=uint32_t(int32_t(x)>>31);return int32_t((x^s)-s);}
Monitor& Slot(std::vector<Monitor>& monitors,uint32_t index) {
    //31e8ba0 clamps to the last record.
    const uint32_t count=uint32_t(monitors.size());
    if(index>=count)index=count-1;
    return monitors[index];
}
}

uint32_t MonitorRefresh(Monitor& monitor,Services& services) {
    if(!monitor.refresh) {
        monitor.refresh=60;
        uint32_t frequency;
        if(monitor.output&&services.CurrentFrequency(monitor.output,frequency))monitor.refresh=frequency;
        if(monitor.refresh%10==9)monitor.refresh+=1;
    }
    return monitor.refresh<500?monitor.refresh:500;
}
std::vector<Mode> ListModes(const Monitor& monitor,uint8_t filterKind,uint8_t kindValue,uint8_t allowVirtual,int32_t orientation) {
    std::vector<Mode> out;
    std::set<uint64_t> seen;
    for(const Mode& m:monitor.modes) {
        if(filterKind&&uint8_t(Read<int32_t>(m.b,0x30)==0)==kindValue)continue;
        if(orientation==2&&Read<int32_t>(m.b,0x34)==1)continue;
        if(orientation==1&&Read<int32_t>(m.b,0x34)==2)continue;
        if(!allowVirtual&&Read<int32_t>(m.b,0xc))continue;
        const uint64_t key=uint64_t(Read<uint32_t>(m.b,0))<<32|Read<uint32_t>(m.b,4);
        if(seen.count(key))continue;
        out.push_back(m);seen.insert(key);
    }
    std::sort(out.begin(),out.end(),ModeBefore);
    return out;
}
std::vector<Mode> MatchingModes(const Monitor& monitor,int32_t width,int32_t height,uint8_t filterKind,uint8_t kindValue,
                                int32_t orientation,uint8_t flag) {
    std::vector<Mode> out;
    for(const Mode& m:monitor.modes) {
        if(filterKind&&kindValue!=uint8_t(Read<int32_t>(m.b,0x30)!=0))continue;
        if(orientation==2&&Read<int32_t>(m.b,0x34)==1)continue;
        if(orientation==1&&Read<int32_t>(m.b,0x34)==2)continue;
        if(flag!=m.b[0x38]||W(m)!=width||H(m)!=height)continue;
        out.push_back(m);
    }
    std::sort(out.begin(),out.end(),ModeBefore);
    return out;
}
Mode FindMode(const Monitor& monitor,bool& found,int32_t width,int32_t height,int32_t refresh,uint8_t kindMatch,
              uint8_t orientationTwo,uint8_t flag) {
    found=false;
    for(const Mode& m:monitor.modes) {
        if(W(m)!=width||H(m)!=height||Read<int32_t>(m.b,8)!=refresh||m.b[0x38]!=flag)continue;
        if(uint32_t(kindMatch)!=uint32_t(uint32_t(Read<int32_t>(m.b,0x30)-3)<=1))continue;
        if(Read<int32_t>(m.b,0x34)==(orientationTwo?2:1))continue;  //excluded orientation
        found=true;return m;
    }
    //Not found: zeros with the +2c float slot cleared (vinsertps of 0 into lane 3 of +20).
    return Mode{};
}
int32_t BestModeIndex(const std::vector<Mode>& modes,int32_t width,int32_t height) {
    int32_t best=-1,distance=0x7fffffff;
    const uint64_t n=modes.size();
    for(uint64_t i=0;i<n;++i) {
        if(W(modes[i])!=width)continue;
        const int32_t d=Abs32(uint32_t(H(modes[i]))-uint32_t(height));
        if(d<=distance) {best=int32_t(i);distance=d;}
    }
    if(best!=-1||!n)return best;
    for(uint64_t i=0;i<n;++i) {
        if(H(modes[i])!=height)continue;
        const int32_t d=Abs32(uint32_t(W(modes[i]))-uint32_t(width));
        if(d<=distance) {best=int32_t(i);distance=d;}
    }
    if(best!=-1)return best;
    const uint32_t area=uint32_t(width)*uint32_t(height);
    for(uint64_t i=0;i<n;++i) {
        const int32_t d=Abs32(uint32_t(H(modes[i]))*uint32_t(W(modes[i]))-area);
        const int32_t previous=distance;
        if(d<=distance)distance=d;
        best=d>previous?best:int32_t(i);
    }
    return best;
}
std::vector<uint32_t> RefreshTargets(Monitor& monitor,uint32_t refresh,uint8_t halves,Services& services) {
    std::set<uint32_t> set;
    if(!refresh)refresh=MonitorRefresh(monitor,services);
    set.insert(0);set.insert(refresh);
    int32_t step=int32_t(refresh>>1);
    while(step>25) {set.insert(uint32_t(step));step/=2;}
    for(int32_t value=int32_t(refresh)-step;value>25;value-=step)set.insert(uint32_t(value));
    if(halves)for(uint32_t value=60;value>=30;value-=30)if(value<refresh)set.insert(value);
    return {set.begin(),set.end()};
}
uint32_t ClosestRefresh(Monitor& monitor,uint32_t value,uint32_t refresh,uint8_t halves,Services& services) {
    const auto targets=RefreshTargets(monitor,refresh,halves,services);
    if(std::find(targets.begin(),targets.end(),value)!=targets.end())return value;
    uint32_t best=0,distance=0xffffffff;
    for(uint32_t t:targets) {
        const uint32_t d=uint32_t(Abs32(value-t));
        if(d<distance) {distance=d;best=t;}
    }
    return best;
}

void DefaultWindow(Display& display,uint8_t preferNative,int32_t fps,int32_t pacing,uint8_t reflex,Services& services) {
    uint8_t* b=display.b;
    b[0xf8]=0;b[0x109]=0;
    int32_t width,height;
    if(services.PlatformReady()&&services.DisplayManagerPresent()&&!services.Monitors().empty()) {
        Monitor& monitor=Slot(services.Monitors(),0);
        const std::vector<Mode> modes=ListModes(monitor,1,0,1,2);
        Write<uint32_t>(b,0x34,MonitorRefresh(monitor,services));
        if(modes.empty()) {width=services.SystemMetric(0);height=services.SystemMetric(1);}
        else {
            const int32_t last=int32_t(modes.size())-1;
            int32_t chosen=last;
            if(preferNative) {
                const Mode& top=modes[size_t(last)];
                if(uint32_t(H(top))>1200&&!Read<int32_t>(top.b,0xc)) {
                    const float aspect=float(uint32_t(W(top)))/float(uint32_t(H(top)));
                    float current=aspect;
                    int64_t at=last;int32_t index=last;
                    if(last>0) {
                        for(;;) {
                            if(!(uint32_t(H(modes[size_t(at)]))>1200)&&!(std::fabs(current-aspect)>0.05f))break;
                            --index;--at;
                            current=float(uint32_t(W(modes[size_t(at)])))/float(uint32_t(H(modes[size_t(at)])));
                            if(at<=0)break;
                        }
                    }
                    if(uint32_t(H(modes[size_t(index)]))>1200||std::fabs(current-aspect)>0.05f)index=last;
                    chosen=index;
                }
            }
            width=W(modes[size_t(chosen)]);height=H(modes[size_t(chosen)]);
        }
    } else {
        width=services.SystemMetric(0);height=services.SystemMetric(1);
        Write<uint32_t>(b,0x34,60);
    }
    int32_t w,h;
    if(float(width)/float(height)>=1.7777778f) {
        h=(height*3)/4;w=(h*16)/9;
    } else {
        w=(width*3)/4;h=(w*9)/16;
    }
    Write<uint16_t>(b,0,1);b[2]=0;Write<int32_t>(b,4,0);
    Write<int32_t>(b,8,(width-w)/2);Write<int32_t>(b,0xc,(height-h)/2);
    Write<int32_t>(b,0x10,w);Write<int32_t>(b,0x14,h);Write<int32_t>(b,0x18,w);Write<int32_t>(b,0x1c,h);
    Write<uint16_t>(b,0x20,0);Write<int32_t>(b,0x2c,width);Write<int32_t>(b,0x30,height);Write<uint64_t>(b,0x24,0);
    Write<uint32_t>(b,0x38,1);b[0x3c]=1;
    Write<float>(b,0x40,1.0f);Write<float>(b,0x68,1.0f);Write<float>(b,0x6c,1.0f);Write<float>(b,0x44,0.5f);Write<float>(b,0x48,0.5f);
    Write<int32_t>(b,0x4c,fps);Write<uint16_t>(b,0xed,0x100);Write<float>(b,0xf4,200.0f);Write<float>(b,0xf0,600.0f);b[0x108]=1;
    if(services.PlatformReady()&&services.DisplayManagerPresent()&&!services.Monitors().empty()) {
        Monitor& monitor=Slot(services.Monitors(),0);
        Write<uint32_t>(b,0x4c,ClosestRefresh(monitor,Read<uint32_t>(b,0x4c),0,1,services));
        const float peak=monitor.luminance[9];
        Write<float>(b,0xf0,Max(Min(peak,1500.0f),Max(peak,200.0f)));
        if(monitor.hdr&&b[0xee])b[0xed]=1;
    }
    Write<int32_t>(b,0x50,2);Write<int32_t>(b,0x54,2);Write<int32_t>(b,0x58,3);Write<int32_t>(b,0x5c,4);
    Write<float>(b,0x64,1.0f);Write<int32_t>(b,0x60,1);Write<uint16_t>(b,0x70,0x101);b[0x72]=1;
    Write<int32_t>(b,0x74,3);Write<int32_t>(b,0x78,2);Write<int32_t>(b,0x7c,2);Write<int32_t>(b,0x80,3);
    Write<uint16_t>(b,0x84,0x101);b[0x86]=1;Write<int32_t>(b,0x88,1);Write<uint64_t>(b,0x8c,2);Write<int32_t>(b,0x94,2);
    Write<uint64_t>(b,0xa8,0x1010000);b[0xec]=1;Write<float>(b,0xe8,1.0f);Write<int32_t>(b,0x98,1);Write<uint64_t>(b,0xa0,2);
    Write<uint64_t>(b,0xb4,0x3f19999a);Write<int32_t>(b,0xb0,1);Write<uint64_t>(b,0xbc,0);Write<int32_t>(b,0xc4,0);
    Write<int32_t>(b,0xc8,3);Write<int32_t>(b,0xd8,0);Write<uint32_t>(b,0xdc,0x3cb851ec);Write<float>(b,0xe0,5.0f);
    Write<uint32_t>(b,0xe4,0x3eb33333);b[0x9c]=0;Write<int32_t>(b,0xcc,pacing);Write<uint64_t>(b,0xd0,3);
    Write<int32_t>(b,0xfc,int32_t(reflex)*2);Write<uint64_t>(b,0x100,0);
    if(services.PlatformReady()&&services.SteamPresent()&&services.SteamDeck()) {
        Write<int32_t>(b,0xcc,3);Write<int32_t>(b,0x4c,30);
    }
}
void DefaultPresets(Display& display,int32_t tier,uint8_t preferNative,int32_t fps,int32_t pacing,uint8_t reflex,Services& services) {
    uint8_t* b=display.b;
    DefaultWindow(display,preferNative,fps,pacing,reflex,services);
    auto Low=[&] {
        Write<uint64_t>(b,0x58,0);Write<int32_t>(b,0x60,0);Write<int32_t>(b,0x74,0);Write<uint64_t>(b,0x7c,1);
        Write<int32_t>(b,0xa0,0);Write<int32_t>(b,0x88,0);Write<uint64_t>(b,0x50,0);Write<int32_t>(b,0x78,1);
    };
    switch(tier) {
    case 0:Low();break;
    case 1:
        Write<uint64_t>(b,0x58,1);Write<int32_t>(b,0x60,1);Write<int32_t>(b,0x74,1);Write<int32_t>(b,0x7c,1);Write<int32_t>(b,0x80,1);
        Write<int32_t>(b,0xa0,0);Write<int32_t>(b,0x88,0);Write<uint64_t>(b,0x50,0);Write<int32_t>(b,0x78,1);break;
    case 2:
        Write<int32_t>(b,0x50,1);Write<int32_t>(b,0x58,1);Write<int32_t>(b,0x5c,2);Write<int32_t>(b,0x54,1);Write<int32_t>(b,0x60,1);
        Write<int32_t>(b,0x74,2);Write<int32_t>(b,0x7c,1);Write<int32_t>(b,0x80,2);Write<int32_t>(b,0xa0,1);Write<int32_t>(b,0x78,1);break;
    case 4: {
        const bool high=services.GraphicsQuery(0x2f0);
        Write<int32_t>(b,0x54,3);Write<int32_t>(b,0x58,4);Write<int32_t>(b,0x60,3);Write<int32_t>(b,0x5c,4);Write<int32_t>(b,0x74,4);
        Write<int32_t>(b,0x50,high?3:2);Write<int32_t>(b,0x78,3);Write<int32_t>(b,0x7c,3);Write<int32_t>(b,0x80,4);
        Write<int32_t>(b,0x88,2);Write<int32_t>(b,0xa0,3);break;
    }
    case 7:Write<int32_t>(b,0x64,0);Write<uint16_t>(b,0x70,0);b[0x72]=0;Write<uint16_t>(b,0x85,0);Low();break;
    default:break;
    }
}
void DefaultDisplay(Display& display,Services& services) {
    uint8_t* b=display.b;
    int32_t tier=3,preset=0;
    if(services.PlatformReady()&&services.SteamPresent()&&services.SteamDeck())tier=1;
    uint8_t native=1,reflex=0;int32_t fps=30,pacing=0;
    if(services.PlatformReady()&&services.ProviderPresent())services.ProviderPreset(tier,preset,native,reflex,fps,pacing);
    DefaultPresets(display,tier,native,fps,pacing,reflex,services);
    switch(preset) {
    case 1:Write<uint64_t>(b,0xac,1);Write<uint64_t>(b,0xbc,1);Write<uint64_t>(b,0xb4,0x3f19999a);return;
    case 2:Write<int32_t>(b,0xac,2);Write<int32_t>(b,0xbc,2);Write<int32_t>(b,0xb8,1);Write<int32_t>(b,0xc0,1);Write<int32_t>(b,0xb0,1);
        Write<uint32_t>(b,0xb4,0x3f19999a);return;
    case 3:Write<int32_t>(b,0xac,2);Write<int32_t>(b,0xbc,2);Write<int32_t>(b,0xb8,3);Write<int32_t>(b,0xc0,2);Write<int32_t>(b,0xb0,1);
        Write<float>(b,0xb4,1.0f);return;
    default:Write<uint64_t>(b,0xac,0);Write<uint64_t>(b,0xb8,0);Write<int32_t>(b,0xc0,0);Write<uint32_t>(b,0xb4,0x3f19999a);return;
    }
}
void ConstructDisplays(Displays& displays,Services& services) {
    DefaultDisplay(displays.live,services);
    DefaultDisplay(displays.saved,services);
}

const std::array<SchemaEntry,62> kSchema{{
    {0,"Fullscreen",0x0,0},{0,"ExclusiveFullscreen",0x1,0},{2,"Monitor",0x4,0},{1,"WindowLeft",0x8,0},{1,"WindowTop",0xc,0},
    {2,"WindowWidth",0x10,0},{2,"WindowHeight",0x14,0},{2,"UserWindowWidth",0x18,0},{2,"UserWindowHeight",0x1c,0},
    {0,"WindowMaximized",0x20,0},{0,"MultiMonitorEnabled",0x21,0},{3,"AspectRatio",0x24,0},{2,"ForcedAspectRatio",0x28,0},
    {2,"FullscreenWidth",0x2c,0},{2,"FullscreenHeight",0x30,0},{2,"RefreshRate",0x34,0},{2,"VSync",0x38,0},
    {3,"FOVCorrection",0x40,0},{3,"FilmGrainStrength",0x68,0},{3,"Sharpness",0x6c,0},{3,"NormalizedGammaDecodingPower",0x44,0},
    {3,"Contrast",0x48,0},{2,"DynamicResolutionTargetFPS",0x4c,0},{2,"ReflexMode",0xfc,0},{2,"AntilagMode",0x100,0},
    {2,"FrameGen",0x104,0},{2,"TextureQuality",0x50,0},{2,"TextureFiltering",0x54,0},{2,"ShadowQuality",0x58,0},
    {2,"DOFQuality",0x5c,0},{3,"MotionBlurScale",0x64,0},{2,"AmbientOcclusionQuality",0x60,0},{0,"Bloom",0x70,0},
    {0,"Vignette",0x71,0},{0,"ChromaticAberration",0x72,0},{2,"LevelOfDetail",0x74,0},{2,"VehicleDetail",0x78,0},
    {2,"CrowdDetail",0x7c,0},{2,"HairQuality",0x80,0},{0,"LensFlares",0x85,0},{0,"ScreenEffects",0x86,0},
    {2,"ScreenSpaceReflections",0x88,0},{2,"AA",0x8c,0},{2,"ParticleLighting",0xa0,0},{0,"AsyncCompute",0xaa,0},
    {2,"RTReflections",0xac,0},{2,"RTGeometryDetail",0xb0,0},{3,"RTObjectRange",0xb4,0},{2,"RTShadows",0xb8,0},
    {2,"RTInteriors",0xbc,0},{2,"RTAmbientOcclusion",0xc0,0},{2,"RayReconstruction",0xc4,0},
    {2,"RayReconstructionQuality",0xc8,0},{2,"UpscaleMethod",0xcc,0},{2,"UpscaleQuality",0xd0,0},{3,"UpscaleSharpness",0xd4,0},
    {0,"HDR",0xed,0},{0,"HDRPreferred",0xee,0},{3,"HDRMaxNits",0xf0,0},{2,"HDRPaperWhite",0xf4,0},{2,"ProcessWorkingSetSize",0xa4,0},{0,"ScreenShake",0x108,0},
}};
bool LoadSchema(Display& display,uint8_t includeFlagged,float floatScale,SettingsReader& reader) {
    bool all=true;
    const int32_t section=int32_t(includeFlagged)+1;
    for(const SchemaEntry& e:kSchema) {
        if(e.flag&&!includeFlagged)continue;
        int32_t value=0;
        switch(e.kind) {
        case 0: {  //31fb560: dword != 0
            const bool ok=reader.TryGetDword(e.name,section,value);
            if(ok)display.b[e.offset]=value!=0;
            all&=ok;break;
        }
        case 1:case 2: {
            const bool ok=reader.TryGetDword(e.name,section,value);
            if(ok)Write<int32_t>(display.b,e.offset,value);
            all&=ok;break;
        }
        case 3: {  //31fb070: (float)dword * 52fcc00
            const bool ok=reader.TryGetDword(e.name,section,value);
            if(ok)Write<float>(display.b,e.offset,float(value)*floatScale);
            all&=ok;break;
        }
        default:break;
        }
    }
    return all;
}
namespace {
bool Exclusive(const Display& d) {return d.b[0]&&d.b[1];}  //31fab00
bool RayTracing(const Display& d) {  //31fab40
    return Read<int32_t>(d.b,0xac)||Read<int32_t>(d.b,0xbc)||Read<int32_t>(d.b,0xc0)||Read<int32_t>(d.b,0xb8);
}
constexpr uint32_t kValidate=0x83889e0;  //"Validate Settings"
}
Display& Sanitize(Display& out,const Display& in,const SanitizeConstants& k,Services& s) {
    std::memcpy(out.b,in.b,kDisplayBytes);
    uint8_t* o=out.b;const uint8_t* i=in.b;
    auto Log=[&](uint32_t format) {s.Log(kValidate,format);};
    auto U32=[&](size_t at) {return Read<uint32_t>(o,at);};
    auto I32=[&](size_t at) {return Read<int32_t>(o,at);};
    auto Set=[&](size_t at,uint32_t v) {Write<uint32_t>(o,at,v);};
    auto ClampU=[&](size_t at,uint32_t limit,uint32_t format) {
        Set(at,U32(at)<limit?U32(at):limit);
        if(U32(at)!=Read<uint32_t>(i,at))Log(format);
    };
    auto ClampF=[&](size_t at,float lo,float hi,uint32_t format) {  //Max(Min(x,hi),lo)
        const float v=Max(Min(Read<float>(o,at),hi),lo);
        Write<float>(o,at,v);
        if(!(v==Read<float>(i,at)||v!=v||Read<float>(i,at)!=Read<float>(i,at)))Log(format);
    };
    Display defaults;
    DefaultDisplay(defaults,s);
    const uint8_t* d=defaults.b;
    std::vector<Monitor>& monitors=s.Monitors();
    if(U32(4)>=uint32_t(monitors.size())) {Set(4,Read<uint32_t>(d,4));Log(0x83889a8);}
    const bool feature0=s.ProviderFeature(0),feature1=s.ProviderFeature(1);
    o[0xab]=(s.GraphicsQuery(0x198)&&feature1)||!feature0;
    if(i[0xab]) {
        if(!(s.GraphicsQuery(0x198)&&feature1))Log(0x83889f8);
    } else if(o[0xab]&&!feature0)Log(0x8388a30);
    if(!o[0])o[1]=0;
    if(U32(0x38)>=5) {Set(0x38,1);Log(0x8388a68);}
    const uint32_t pacing=U32(0xd8);
    if(pacing==3)Set(0xd8,0);
    else if(pacing) {
        if(U32(0x38)!=1) {Set(0x38,1);Log(0x8388a80);}
        if(U32(0x60)==2) {Set(0x60,1);Log(0x8388ab0);}
    }
    if(U32(0xd8)==2) {
        if(o[0xab]) {
            if(Exclusive(out)) {Set(0xd8,0);Log(0x8388b00);}
        } else if(!Exclusive(out)) {Set(0xd8,0);Log(0x8388b60);}
        else if(!Slot(monitors,U32(4)).variableRefresh) {Set(0xd8,0);Log(0x8388bb0);}
    }
    bool clampHdr=true;
    if(o[0xed]) {
        if(!Slot(monitors,U32(4)).hdr) {o[0xed]=0;Log(0x8388c20);clampHdr=false;}
        else if(!o[0xab]) {o[0xed]=0;Log(0x8388c70);clampHdr=false;}
    }
    if(clampHdr) {
        const float nits=Read<float>(o,0xf0),paper=Read<float>(o,0xf4);
        const float max=Max(Max(paper,k.hdrFloor),Min(nits,k.hdrMax));
        Write<float>(o,0xf0,max);
        Write<float>(o,0xf4,Max(Min(paper,Min(max,k.paperWhiteMax)),k.paperWhiteMin));
    }
    if(uint32_t(U32(0x10)-0x100)>0x3eff) {Set(0x10,Read<uint32_t>(d,0x10));Log(0x8388cc0);}
    if(uint32_t(U32(0x14)-0xc0)>0x3f3f) {Set(0x14,Read<uint32_t>(d,0x14));Log(0x8388d10);}
    if(uint32_t(U32(0x18)-0x100)>0x3eff) {Set(0x18,Read<uint32_t>(d,0x10));Log(0x8388d60);}
    if(uint32_t(U32(0x1c)-0xc0)>0x3f3f) {Set(0x1c,Read<uint32_t>(d,0x14));Log(0x8388dc0);}
    Monitor& monitor=Slot(monitors,U32(4));
    {
        const auto& r=monitor.rect;
        const std::array<int32_t,4> screen{0,0,r[2]-r[0],r[3]-r[1]};
        const std::array<int32_t,4> window{I32(8),I32(0xc),I32(8)+I32(0x10),I32(0xc)+I32(0x14)};
        std::array<int32_t,4> overlap;
        if(!s.IntersectRect(overlap,screen,window)) {
            Set(4,Read<uint32_t>(d,4));Set(8,Read<uint32_t>(d,8));Set(0x10,Read<uint32_t>(d,0x10));Set(0x18,Read<uint32_t>(d,0x18));
            Set(0xc,Read<uint32_t>(d,0xc));Set(0x14,Read<uint32_t>(d,0x14));Set(0x1c,Read<uint32_t>(d,0x1c));Log(0x8388e20);
        }
    }
    if(U32(0xcc)==2&&!s.UpscalerSupports(2)) {Set(0xcc,0);Log(0x8388e78);}
    if(U32(0xcc)==3&&!s.UpscalerSupports(3)) {Set(0xcc,0);Log(0x8388ea0);}
    if(U32(0xcc)==4&&!s.UpscalerSupports(4)) {Set(0xcc,0);Log(0x8388ec8);}
    const uint32_t pacingBefore=U32(0xd8);
    const uint8_t pacingTwo=pacingBefore==2;
    bool found=false;
    const uint32_t current=MonitorRefresh(monitor,s);
    const uint32_t refresh=(o[1]||!current)?U32(0x34):current;
    Mode mode=FindMode(monitor,found,I32(0x2c),I32(0x30),int32_t(refresh),pacingTwo,o[1],o[0xed]);
    if(!found) {
        Log(0x8388ef0);Log(0x8388f80);
        std::vector<Mode> list=MatchingModes(monitor,I32(0x2c),I32(0x30),1,pacingTwo,o[1]?0:2,o[0xed]);
        if(list.empty()) {
            Log(0x8388fe0);
            list=ListModes(monitor,1,pacingTwo,s.ObjectByte(0x6c0),o[1]?0:2);
            if(list.empty()&&pacingBefore==2) {
                Log(0x8389028);
                list=ListModes(monitor,1,0,s.ObjectByte(0x6c0),o[1]?0:int32_t(pacingBefore));
            }
        }
        if(list.empty())Log(0x8389068);
        else {
            mode=list[size_t(int64_t(BestModeIndex(list,I32(0x2c),I32(0x30))))];
            if(Read<int32_t>(mode.b,0x34)==2&&o[1]) {Log(0x8389090);o[1]=0;}
            Set(0x2c,Read<uint32_t>(mode.b,0));Set(0x30,Read<uint32_t>(mode.b,4));Set(0x34,Read<uint32_t>(mode.b,8));
            Set(0xd8,uint32_t(Read<int32_t>(mode.b,0x30)-3)>1?0:2);
            o[0xed]=mode.b[0x38];
            Log(0x83890d0);
        }
    }
    o[0x21]=Read<int32_t>(mode.b,0xc)!=0;
    if(Read<int32_t>(mode.b,0xc))Set(0x28,0);
    {
        const int32_t v=I32(0xfc)<4?I32(0xfc):4;
        Set(0xfc,uint32_t(v<0?0:v));
        if(U32(0xfc)!=Read<uint32_t>(i,0xfc))Log(0x8389110);
        if(I32(0xfc)>1&&!s.LatencyQuery(0x58)) {Set(0xfc,0);Log(0x8389130);}
    }
    ClampU(0xcc,4,0x8389170);
    ClampU(0x8c,5,0x8389188);
    if(U32(0x8c)==3&&!s.UpscalerSupports(2)) {Set(0x8c,2);Log(0x83891a0);}
    if(U32(0x8c)==5&&!s.UpscalerSupports(4)) {Set(0x8c,2);Log(0x83891c8);}
    ClampU(0x104,2,0x83891f0);
    if(U32(0x104)==1) {
        if(!s.FrameGenerationQuery()) {Set(0x104,0);Log(0x8389210);}
        else if(U32(0x38)>1) {Set(0x38,1);Log(0x8389228);}
    }
    if(U32(0x104)==2) {
        if(s.LatencyQuery(0x78)) {
            if(I32(0xfc)<2) {Set(0xfc,2);Log(0x8389258);}
            if(U32(0x38)&&!s.ObjectByte(0x17)) {Set(0x38,0);Log(0x8389280);}
            if(U32(0x4c)&&!s.ObjectByte(0x17)) {Set(0x4c,0);Log(0x83892a0);}
        } else {Set(0x104,0);Log(0x83892d0);}
    }
    {
        const uint32_t method=U32(0xcc);
        const uint32_t limit=method==1?4:(uint32_t(method-2)<=1?3:5);
        Set(0xd0,U32(0xd0)<limit?U32(0xd0):limit);
        if(U32(0xd0)!=Read<uint32_t>(i,0xd0))Log(0x83892f8);
    }
    Set(0x4c,ClosestRefresh(monitor,U32(0x4c),o[1]?U32(0x34):0,1,s));
    if(U32(0x4c)!=Read<uint32_t>(i,0x4c))s.Log(0x8389340,0x8389318);
    {
        bool matched=false;
        Monitor& first=Slot(monitors,0);
        const uint8_t exclusive=Exclusive(out);
        const int32_t height=s.SystemMetric(1),width=s.SystemMetric(0);
        const Mode current=FindMode(first,matched,width,height,I32(0x34),pacingTwo,exclusive,o[0xed]);
        std::array<uint8_t,0x24> slice;
        if(matched)std::memcpy(slice.data(),current.b+0xc,0x24);
        else {Log(0x8389358);std::memcpy(slice.data(),mode.b+0xc,0x24);}
        s.SetMatchedMode(slice);
    }
    auto ClampI=[&](size_t at,int32_t hi,uint32_t format) {
        const int32_t v=I32(at)<hi?I32(at):hi;
        Set(at,uint32_t(v<0?0:v));
        if(U32(at)!=Read<uint32_t>(i,at))Log(format);
    };
    ClampI(0x28,7,0x8389390);
    ClampI(0xb0,2,0x83893b0);
    auto Off=[&](size_t at,uint32_t format) {if(U32(at)) {Set(at,0);Log(format);}};
    if(!o[0xab]) {Off(0xac,0x83893d0);Off(0xbc,0x8389410);Off(0xb8,0x8389450);Off(0xc0,0x8389490);}
    else if(s.RayTracingTier()<0xb) {Off(0xac,0x83894e0);Off(0xbc,0x8389530);Off(0xb8,0x8389580);Off(0xc0,0x83895d0);}
    Set(0xac,U32(0xac)<2?U32(0xac):2);
    Set(0xbc,U32(0xbc)<2?U32(0xbc):2);
    Write<float>(o,0xb4,Min(Max(Read<float>(o,0xb4),k.rtRangeMin),k.one));
    Set(0xb8,U32(0xb8)<3?U32(0xb8):3);
    Set(0xc0,U32(0xc0)<2?U32(0xc0):2);
    if(U32(0xc4)) {
        if(s.UpscalerQuery()&&RayTracing(out)) {
            if(U32(0x4c)) {Set(0x4c,0);Log(0x8389620);}
            if(U32(0xac)==1) {Set(0xac,2);Log(0x8389650);}
            if(U32(0xc0)==1) {Set(0xc0,2);Log(0x83896a0);}
            const uint32_t quality=U32(0xd0);
            if(quality<1) {Set(0xc8,1);Log(0x8389700);}
            else {
                const uint32_t v=quality>3?3:quality;
                Set(0xc8,v);
                if(v!=quality)Log(0x8389700);
            }
        } else {Set(0xc4,0);Log(0x8389748);}
    }
    {
        const float a=std::fabs(Read<float>(o,0x24));
        Write<float>(o,0x24,a);
        const float before=Read<float>(i,0x24);
        if(!(a==before||a!=a||before!=before))Log(0x8389788);
    }
    ClampF(0x40,k.fovMin,k.fovMax,0x83897a0);
    ClampF(0x68,0.0f,k.one,0x83897b0);
    ClampF(0x6c,0.0f,k.one,0x83897d0);
    ClampF(0xd4,0.0f,k.one,0x83897e8);
    ClampF(0x44,0.0f,k.one,0x8389808);
    ClampF(0x48,0.0f,k.one,0x8389818);
    ClampU(0x58,5,0x8389830);
    ClampU(0x54,4,0x8389850);
    ClampF(0xdc,0.0f,k.sharpMax,0x8389870);
    ClampF(0xe0,0.0f,k.grainMax,0x8389890);
    ClampF(0xe4,0.0f,k.one,0x83898a8);
    ClampU(0x74,5,0x83898d8);
    ClampU(0x78,4,0x83898f8);
    ClampU(0x7c,4,0x8389910);
    ClampU(0x80,4,0x8389928);
    ClampU(0x88,2,0x8389940);
    ClampU(0xa0,3,0x8389970);
    if(!o[0]&&U32(0xd8)==1) {Set(0xd8,0);Log(0x8389990);}
    if(U32(0x50)==3&&!s.GraphicsQuery(0x2f0)) {Log(0x83899e0);Set(0x50,2);}
    Write<float>(o,0x64,Min(Max(Read<float>(o,0x64),0.0f),k.one));
    return out;
}
bool InitializeDisplay(Display& block,float floatScale,const SanitizeConstants& k,InitServices& s) {
    const uint8_t firstRun=s.SettingsBool(0x8387fe8,0,1);  //"FirstRun"
    const uint8_t override=uint8_t(s.ProviderOverride()|firstRun|s.ObjectByte(0x14));
    Display temp;  //stack bytes the original never writes stay indeterminate there; zero here
    DefaultDisplay(temp,s);
    if(!override)LoadSchema(temp,0,floatScale,s.Registry());
    if(Slot(s.Monitors(),Read<uint32_t>(temp.b,4)).hdr&&temp.b[0xee])temp.b[0xed]=1;
    s.FrameGenerationInit(s.ObjectByte(0x18));
    s.UpscalerInit();
    const uint8_t launcher=s.GraphicsQuery(0x310);  //"ShowLauncher"
    const int32_t mode=s.ObjectInt(0xc);
    const bool windowed=mode==1||(mode==0&&!launcher);
    const bool bigPicture=s.BigPicture();
    if(bigPicture)temp.b[0]=1;
    const bool switchMode=!bigPicture&&windowed;
    if(override) {s.ProviderFill(temp);s.SaveSchema(temp);}
    {Display out;Sanitize(out,temp,k,s);temp=out;}
    if(s.ObjectByte(0xd38))throw std::logic_error("MSM2 graphics init requires the error-dialog path 3179dca (this+d38)");
    if(switchMode) {
        uint8_t value=launcher;
        const int32_t result=s.LauncherSwitch(temp,value);
        if(value!=launcher)s.SetLauncher(value);
        if(result!=2) {s.Log(0x5d53fc0,0x8388048);return false;}
    }
    Display out;Sanitize(out,temp,k,s);
    block=out;
    return true;
}
uint32_t RefreshRate(const Display& display,Services& services) {
    if(!display.b[0]||!display.b[1]) {
        if(!services.Monitors().empty())
            return MonitorRefresh(Slot(services.Monitors(),Read<uint32_t>(display.b,4)),services);
    }
    return Read<uint32_t>(display.b,0x34);
}
}  // namespace msm2::platform::graphics
