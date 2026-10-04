// Independent XI2 observer of the real server events retained by the SDL queue bridge.
#include "tse/platform_window.h"
#include <SDL3/SDL.h>
#include <X11/Xlib.h>
#include <X11/Xproto.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/XI2proto.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/record.h>
#include <array>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <stdexcept>
#include <vector>
using namespace tse;
namespace {
void demand(bool condition,const char* message) {
    if(!condition)throw std::runtime_error(std::string(message)+": "+SDL_GetError());
}
struct Source {
    int type;unsigned button;uint32_t time;
    double x,y,rootX,rootY;
    bool recorded=false;
};
struct Observer {
    Display* display=XOpenDisplay(nullptr);
    Display* recording=nullptr;XRecordContext context=0;bool recordFailed=false;
    ::Window window;int opcode=0;
    std::vector<Source> sources;
    explicit Observer(::Window target):window(target) {
        demand(display,"independent X11 connection");int eventBase,errorBase;
        demand(XQueryExtension(display,"XInputExtension",&opcode,&eventBase,&errorBase),"XI2 extension");
        int major=2,minor=2;demand(XIQueryVersion(display,&major,&minor)==Success,"XI2 version");
        std::array<unsigned char,XIMaskLen(XI_LASTEVENT)> bits{};
        XISetMask(bits.data(),XI_Motion);XISetMask(bits.data(),XI_ButtonPress);XISetMask(bits.data(),XI_ButtonRelease);
        // SDL receives source-device button events while the master pointer is
        // grabbed. Observe both device classes; master-only selection loses up.
        XIEventMask mask{XIAllDevices,int(bits.size()),bits.data()};
        demand(XISelectEvents(display,window,&mask,1)==Success,"independent XI2 selection");
        XSetInputFocus(display,window,RevertToParent,CurrentTime);XSync(display,False);
        // Pointer grabs hide releases from a second event-selection client.
        // RECORD observes the actual core/XGE packet delivered to SDL, including its
        // original time/point, without competing for the grab or querying later.
        int recordMajor,recordMinor;demand(XRecordQueryVersion(display,&recordMajor,&recordMinor),"RECORD extension");
        auto* range=XRecordAllocRange();demand(range,"RECORD range");
        range->delivered_events.first=ButtonPress;range->delivered_events.last=GenericEvent;
        XRecordClientSpec clients=XRecordAllClients;
        context=XRecordCreateContext(display,0,&clients,1,&range,1);XFree(range);demand(context,"RECORD context");
        XSync(display,False);recording=XOpenDisplay(nullptr);demand(recording,"independent RECORD connection");
        demand(XRecordEnableContextAsync(recording,context,record,reinterpret_cast<XPointer>(this)),"asynchronous RECORD observer");
    }
    ~Observer(){
        if(context){XRecordDisableContext(display,context);XSync(display,False);if(recording)XRecordProcessReplies(recording);
            XRecordFreeContext(display,context);}
        if(recording)XCloseDisplay(recording);if(display)XCloseDisplay(display);
    }
    static void record(XPointer opaque,XRecordInterceptData* data) {
        auto& self=*reinterpret_cast<Observer*>(opaque);
        try {
            if(data->category==XRecordFromServer&&!data->client_swapped)for(size_t offset=0;offset+sizeof(xEvent)<=data->data_len*4;) {
                xEvent event;std::memcpy(&event,data->data+offset,sizeof event);const auto type=event.u.u.type&0x7f;
                size_t size=sizeof(xEvent);
                if(type==GenericEvent) {
                    uint32_t length;std::memcpy(&length,data->data+offset+4,sizeof length);
                    size+=uint64_t(length)*4;
                    if(size>data->data_len*4-offset){self.recordFailed=true;break;}
                    if(size>=sizeof(xXIDeviceEvent)&&event.u.u.detail==self.opcode) {
                        xXIDeviceEvent p;std::memcpy(&p,data->data+offset,sizeof p);
                        if(p.event==self.window&&(p.evtype==XI_Motion||p.evtype==XI_ButtonPress||p.evtype==XI_ButtonRelease))
                            self.sources.push_back({p.evtype,p.evtype==XI_Motion?0u:p.detail,p.time,
                                double(p.event_x)/65536.,double(p.event_y)/65536.,double(p.root_x)/65536.,double(p.root_y)/65536.,true});
                    }
                }
                const auto& p=event.u.keyButtonPointer;
                if((type==ButtonPress||type==ButtonRelease||type==MotionNotify)&&p.event==self.window&&p.sameScreen)
                    self.sources.push_back({type==MotionNotify?XI_Motion:type==ButtonPress?XI_ButtonPress:XI_ButtonRelease,
                        type==MotionNotify?0u:unsigned(event.u.u.detail),p.time,double(p.eventX),double(p.eventY),double(p.rootX),double(p.rootY),true});
                offset+=size;
            }
        }catch(...){self.recordFailed=true;}
        XRecordFreeData(data);
    }
    void drain() {
        XRecordProcessReplies(recording);demand(!recordFailed,"RECORD packet collection failed");
        while(XPending(display)) {
            XEvent event;XNextEvent(display,&event);
            if(event.type!=GenericEvent||event.xcookie.extension!=opcode||!XGetEventData(display,&event.xcookie))continue;
            if(event.xcookie.evtype==XI_Motion||event.xcookie.evtype==XI_ButtonPress||event.xcookie.evtype==XI_ButtonRelease) {
                const auto& source=*static_cast<const XIDeviceEvent*>(event.xcookie.data);
                if(source.event==window)sources.push_back({source.evtype,unsigned(source.detail),uint32_t(source.time),
                    source.event_x,source.event_y,source.root_x,source.root_y});
            }
            XFreeEventData(display,&event.xcookie);
        }
    }
    std::array<int,2> root(int x,int y) {
        int rx,ry;::Window child;
        demand(XTranslateCoordinates(display,window,DefaultRootWindow(display),x,y,&rx,&ry,&child),"independent root coordinate");
        return {rx,ry};
    }
    void motion(int x,int y) {
        const auto point=root(x,y);
        demand(XTestFakeMotionEvent(display,DefaultScreen(display),point[0],point[1],CurrentTime),"actual server motion");
        XSync(display,False);
    }
    void button(unsigned button,bool down) {
        demand(XTestFakeButtonEvent(display,button,down,CurrentTime),"actual server button");XSync(display,False);
    }
    Source observe(int type,unsigned button,int x,int y) {
        const auto deadline=SDL_GetTicks()+1000;
        do {
            drain();
            for(const auto& source:sources)
                if(source.type==type&&source.button==button&&source.x==x&&source.y==y)return source;
            SDL_Delay(1);
        }while(SDL_GetTicks()<deadline);
        std::fprintf(stderr,"observer missing type%d button%u local%d,%d after %zu actual events\n",type,button,x,y,sources.size());
        for(const auto& source:sources)std::fprintf(stderr," observed type%d button%u time%u local%g,%g root%g,%g\n",
            source.type,source.button,source.time,source.x,source.y,source.rootX,source.rootY);
        throw std::runtime_error("independent target pointer event missing");
    }
};
}
int main() try {
    if(!std::getenv("DISPLAY")){std::puts("boot_window_events_test requires actual X11 (e.g. xvfb-run)");return 77;}
    PlatformVideo video;
    PlatformWindow window({"native mouse provenance",320,240,64,64,false,false,false,false});
    auto* sdl=static_cast<SDL_Window*>(window.handle());
    demand(SDL_SyncWindow(sdl),"actual window synchronization");
    const auto properties=SDL_GetWindowProperties(sdl);
    const auto nativeWindow=::Window(SDL_GetNumberProperty(properties,SDL_PROP_WINDOW_X11_WINDOW_NUMBER,0));
    demand(nativeWindow,"actual X11 window");Observer observer(nativeWindow);
    const auto drain=[&]{while(PlatformWindow::pollEvent()){};observer.drain();observer.sources.clear();};
    observer.motion(3,5);drain();
    uint64_t retained=0,sourceChecks=0,recorded=0;uint32_t oldest=0;
    // The action is observed before SDL receives it. A later server move occurs
    // before the UI pump, and a second move occurs before the retained queue is read.
    for(unsigned trial=0;trial<8;++trial)for(unsigned action=0;action<11;++action) {
        const int x=19+int(trial)*3,y=23+int(action)*4;
        observer.motion(x-1,y-1);drain();
        const bool isMotion=action==0;
        const unsigned button=action<=2?1:action<=4?3:action<=8?action-1:8;
        const bool down=action==1||action==3||(action>=5&&action<=8)||action==9;
        observer.motion(x,y);
        if(!isMotion){drain();observer.button(button,down);}
        const auto original=observer.observe(isMotion?XI_Motion:down?XI_ButtonPress:XI_ButtonRelease,isMotion?0:button,x,y);
        recorded+=original.recorded;
        demand(original.time!=0,"original timestamp unavailable");
        SDL_Delay(25);
        observer.motion(170+int(trial),130+int(action));
        video.pumpEvents(); // nonconsuming capture, on UI owner
        observer.motion(210+int(trial),180+int(action));observer.drain();
        const auto live=video.pointer(true);
        demand(live.x!=original.rootX||live.y!=original.rootY,"late pointer did not change");
        const auto clock=video.nativeClock();demand(clock.has_value(),"native clock unavailable");
        const auto age=uint32_t(clock->timestampMs-original.time);
        demand(age>=20&&age<10000,"original server time not retained across queue delay");oldest=std::max(oldest,age);
        bool matched=false;unsigned wheelCount=0;
        const auto deadline=SDL_GetTicks()+1000;
        do {
            while(auto event=PlatformWindow::pollEvent()) {
                const bool wheel=action>=5&&action<=8;
                const auto kind=isMotion?WindowEventKind::MouseMove:wheel?WindowEventKind::MouseWheel:
                    down?WindowEventKind::MouseDown:WindowEventKind::MouseUp;
                if(event->kind==WindowEventKind::MouseWheel)++wheelCount;
                if(event->kind!=kind)continue;
                if(wheel) {
                    const float dx=button==6?-1.f:button==7?1.f:0.f,dy=button==4?1.f:button==5?-1.f:0.f;
                    if(event->x!=dx||event->y!=dy)continue;
                }else if(event->x!=x||event->y!=y||(!isMotion&&event->a!=int(button>7?button-4:button)))continue;
                demand(event->native.has_value(),"actual queued mouse event lacks native metadata");
                demand(event->native->clock==WindowEventClock::X11ServerMilliseconds&&
                    event->native->timestampMs==original.time&&
                    event->native->globalPointer==std::array<int32_t,2>{int32_t(original.rootX),int32_t(original.rootY)},
                    "queued mouse provenance changed after later pointer moves");
                demand(event->timestampNs!=0,"SDL queue timestamp missing");++retained;sourceChecks+=3;matched=true;
            }
            if(!matched)SDL_Delay(1);
        }while(!matched&&SDL_GetTicks()<deadline);
        demand(matched,"actual mouse event missing from retained SDL queue");
        if(action>=5&&action<=8) {
            demand(wheelCount==1,"wheel press emitted duplicate action");
            observer.button(button,false);const auto deadline=SDL_GetTicks()+20;
            do {while(auto event=PlatformWindow::pollEvent())demand(event->kind!=WindowEventKind::MouseWheel,"wheel release emitted action");}
            while(SDL_GetTicks()<deadline);
        }
        drain();
    }
    // UI and worker SDL producers have no native OS event, even when field values
    // coincide with real button/motion fields. Queue conversion must retain absence.
    unsigned synthetic=0;
    for(bool worker:{false,true})for(unsigned action=0;action<4;++action) {
        SDL_Event event{};const auto id=SDL_GetWindowID(sdl);const float marker=5000+float(action);
        if(action==0){event.type=SDL_EVENT_MOUSE_MOTION;event.motion.windowID=id;event.motion.x=marker;event.motion.y=marker;}
        if(action==1||action==2){event.type=action==1?SDL_EVENT_MOUSE_BUTTON_DOWN:SDL_EVENT_MOUSE_BUTTON_UP;
            event.button.windowID=id;event.button.button=SDL_BUTTON_LEFT;event.button.down=action==1;event.button.x=marker;event.button.y=marker;}
        if(action==3){event.type=SDL_EVENT_MOUSE_WHEEL;event.wheel.windowID=id;event.wheel.x=marker;event.wheel.y=marker;}
        if(worker)demand(std::async(std::launch::async,[&]{return SDL_PushEvent(&event);}).get(),"worker synthetic event");
        else demand(SDL_PushEvent(&event),"UI synthetic event");
        bool got=false;
        while(auto converted=PlatformWindow::pollEvent())if(converted->platformType==event.type&&converted->x==marker) {
            demand(!converted->native,"synthetic SDL pointer event acquired native provenance");got=true;++synthetic;
        }
        demand(got,"synthetic event lost");
    }
    demand(SDL_SetWindowRelativeMouseMode(sdl,true),"actual relative mouse mode");drain();
    demand(XTestFakeRelativeMotionEvent(observer.display,7,-9,CurrentTime),"actual server relative movement");
    XSync(observer.display,False);unsigned relative=0;const auto deadline=SDL_GetTicks()+1000;
    do {
        while(auto event=PlatformWindow::pollEvent())if(event->kind==WindowEventKind::MouseMove) {
            demand(!event->native,"relative mouse event invented a global point");++relative;
        }
        if(!relative)SDL_Delay(1);
    }while(!relative&&SDL_GetTicks()<deadline);
    demand(relative!=0,"actual relative mouse movement missing");
    demand(SDL_SetWindowRelativeMouseMode(sdl,false),"release relative mode");
    std::printf("boot_window_events_test: %llu actual motion/button/wheel events/%llu independent timestamp-root-clock checks/0; %llu RECORD packets through pointer grabs; %u UI-worker synthetic +%u relative events unavailable; queue age up to%u ms; original source survives two later pointer moves\n",
        (unsigned long long)retained,(unsigned long long)sourceChecks,(unsigned long long)recorded,synthetic,relative,oldest);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"boot_window_events_test: %s\n",e.what());return 1;}
