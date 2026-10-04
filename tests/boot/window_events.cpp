// Independent RECORD observer of server inputs retained by the SDL queue bridge.
#include "tse/platform_window.h"
#include <SDL3/SDL.h>
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xproto.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/record.h>
#include <X11/extensions/XI2proto.h>
#include <X11/extensions/XI2.h>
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
    unsigned state;
};
struct Delivered {
    int type;uint32_t time;
    uint64_t serial,window,root;
    uint32_t kind;
    std::optional<uint32_t> xInputType,detail;
    std::optional<std::array<double,2>> local;
};
struct Observer {
    Display* display=XOpenDisplay(nullptr);
    Display* recording=nullptr;XRecordContext context=0;bool recordFailed=false;
    ::Window window;
    std::array<int,2> origin{};
    std::vector<Source> sources;
    std::vector<Delivered> delivered;
    std::vector<WindowX11Event> lifecycle;
    int xInputOpcode=0;
    uint64_t coreChecks=0,xiChecks=0;
    explicit Observer(::Window target):window(target) {
        demand(display,"independent X11 connection");
        XSetInputFocus(display,window,RevertToParent,CurrentTime);XSync(display,False);
        int eventBase,errorBase;
        XQueryExtension(display,"XInputExtension",&xInputOpcode,&eventBase,&errorBase);
        // Pointer grabs hide releases from a second event-selection client.
        // RECORD observes core device records before grab routing. Root point
        // and time are actual packet fields; local coordinates use the fixed
        // independently observed window origin, never a later cursor query.
        int recordMajor,recordMinor;demand(XRecordQueryVersion(display,&recordMajor,&recordMinor),"RECORD extension");
        auto* range=XRecordAllocRange();demand(range,"RECORD range");
        origin=root(0,0);
        range->device_events.first=ButtonPress;range->device_events.last=MotionNotify;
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
                    xGenericEvent generic;std::memcpy(&generic,data->data+offset,sizeof generic);
                    // This server's RECORD callback supplies only the 32-byte
                    // GenericEvent header, not its variable XI2 payload. Check
                    // header fields independently; localXY uses the recorded
                    // device root and independently observed fixed window origin.
                    demand(data->data_len*4-offset==sizeof(xEvent),"unexpected RECORD generic payload extent");
                    if(generic.extension==self.xInputOpcode) {
                        xXIDeviceEvent p;std::memcpy(&p,data->data+offset,sizeof(xEvent));
                        if(data->id_base&&p.event==self.window&&(p.evtype==XI_Motion||p.evtype==XI_ButtonPress||p.evtype==XI_ButtonRelease))
                            self.delivered.push_back({p.evtype==XI_Motion?MotionNotify:p.evtype==XI_ButtonPress?ButtonPress:ButtonRelease,
                                p.time,p.sequenceNumber,p.event,p.root,GenericEvent,uint32_t(p.evtype),p.detail,{}});
                    }
                    offset+=size;continue;
                }
                if(data->id_base&&(type==Expose||type==FocusIn||type==FocusOut||type==MapNotify||type==ConfigureNotify||type==PropertyNotify)) {
                    WindowX11Event p;p.type=type;p.serial=event.u.u.sequenceNumber;p.sent=bool(event.u.u.type&0x80);
                    using P=WindowX11Payload;
                    if(type==Expose){const auto& w=event.u.expose;p.payload=P::Exposure;p.window=w.window;
                        p.geometry={w.x,w.y,w.width,w.height};p.count=w.count;}
                    if(type==FocusIn||type==FocusOut){p.payload=P::Focus;p.window=event.u.focus.window;
                        p.mode=event.u.focus.mode;p.detail=event.u.u.detail;}
                    if(type==MapNotify){const auto& w=event.u.mapNotify;p.payload=P::Map;p.window=w.window;
                        p.event=w.event;p.overrideRedirect=w.override;}
                    if(type==ConfigureNotify){const auto& w=event.u.configureNotify;p.payload=P::Configure;p.window=w.window;
                        p.event=w.event;p.geometry={w.x,w.y,w.width,w.height};p.border=w.borderWidth;
                        p.child=w.aboveSibling;p.overrideRedirect=w.override;}
                    if(type==PropertyNotify){const auto& w=event.u.property;p.payload=P::Property;p.window=w.window;
                        p.atom=w.atom;p.time=w.time;p.state=w.state;}
                    if(p.window==self.window)self.lifecycle.push_back(p);
                }
                const auto& p=event.u.keyButtonPointer;
                if(type==ButtonPress||type==ButtonRelease||type==MotionNotify||(type==EnterNotify&&p.event==self.window)) {
                    self.sources.push_back({type,
                        type==MotionNotify||type==EnterNotify?0u:unsigned(event.u.u.detail),p.time,double(p.rootX-self.origin[0]),double(p.rootY-self.origin[1]),
                        double(p.rootX),double(p.rootY),p.state});
                    if(data->id_base&&p.event==self.window)self.delivered.push_back({type,p.time,
                        event.u.u.sequenceNumber,p.event,p.root,uint32_t(type),{},
                        type==ButtonPress||type==ButtonRelease?std::optional<uint32_t>(event.u.u.detail):std::nullopt,
                        std::array<double,2>{double(p.eventX),double(p.eventY)}});
                }
                offset+=size;
            }
        }catch(const std::exception& error){std::fprintf(stderr,"RECORD observer: %s\n",error.what());self.recordFailed=true;}
        catch(...){self.recordFailed=true;}
        XRecordFreeData(data);
    }
    void drain() {
        XRecordProcessReplies(recording);demand(!recordFailed,"RECORD packet collection failed");
    }
    void checkPacket(const WindowNativeEvent& event,const Source& original) {
        demand(event.x11.has_value(),"original X11 packet fields missing");drain();
        const auto& actual=*event.x11;
        // RECORD wire sequence is 16 bits. Xlib expands the retained serial;
        // check its low16 independently without guessing its upper bits.
        for(const auto& expected:delivered)if(expected.type==original.type&&expected.time==original.time) {
            const auto local=expected.local.value_or(std::array<double,2>{original.x,original.y});
            if((actual.serial&0xffff)==expected.serial&&actual.window==expected.window&&actual.root==expected.root&&
               actual.localPointer==local&&actual.kind==expected.kind&&
               actual.xInputType==expected.xInputType&&actual.detail==expected.detail) {
                if(actual.xInputType)++xiChecks;else ++coreChecks;return;
            }
        }
        std::fprintf(stderr,"packet missing from delivered RECORD: type%u xi%d detail%d serial%llu window%llu root%llu local%g,%g time%u; %zu recorded\n",
            actual.kind,actual.xInputType?int(*actual.xInputType):-1,actual.detail?int(*actual.detail):-1,
            (unsigned long long)actual.serial,(unsigned long long)actual.window,(unsigned long long)actual.root,
            actual.localPointer[0],actual.localPointer[1],original.time,delivered.size());
        throw std::runtime_error("retained X11 fields differ from delivered RECORD packet");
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
    void key(KeySym symbol,bool down) {
        const auto code=XKeysymToKeycode(display,symbol);demand(code,"actual modifier keycode");
        demand(XTestFakeKeyEvent(display,code,down,CurrentTime),"actual server modifier");XSync(display,False);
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
    WindowNativeEvents originalPackets(video);
    demand(originalPackets.available(),"original X11 event feed unavailable");
    bool duplicateRejected=false;try{WindowNativeEvents duplicate(video);}catch(const std::logic_error&){duplicateRejected=true;}
    demand(duplicateRejected,"duplicate original packet owner accepted");
    demand(std::async(std::launch::async,[&]{try{originalPackets.poll();return false;}catch(const std::runtime_error&){return true;}}).get(),
           "worker original packet query accepted");
    PlatformWindow window({"native mouse provenance",320,240,64,64,false,false,false,false});
    auto* sdl=static_cast<SDL_Window*>(window.handle());
    demand(SDL_SyncWindow(sdl),"actual window synchronization");
    const auto properties=SDL_GetWindowProperties(sdl);
    const auto nativeWindow=::Window(SDL_GetNumberProperty(properties,SDL_PROP_WINDOW_X11_WINDOW_NUMBER,0));
    demand(nativeWindow,"actual X11 window");Observer observer(nativeWindow);
    const auto identity=window.nativeX11Identity();::Window independentRoot,parent,*children=nullptr;unsigned childrenCount=0;
    demand(XQueryTree(observer.display,nativeWindow,&independentRoot,&parent,&children,&childrenCount),"independent native window identity");
    if(children)XFree(children);
    demand(identity&&identity->window==nativeWindow&&identity->root==independentRoot,"native window identity differs from X11 tree");
    const auto drain=[&]{while(PlatformWindow::pollEvent()){};observer.drain();observer.sources.clear();observer.delivered.clear();};
    observer.motion(3,5);drain();
    uint64_t retained=0,sourceChecks=0;uint32_t oldest=0;unsigned enters=0;
    for(unsigned trial=0;trial<8;++trial) {
        observer.motion(-12,20+int(trial));drain();
        if(trial&1)observer.key(XK_Shift_L,true);
        if(trial&2)observer.key(XK_Control_L,true);
        drain();
        const int x=23+int(trial),y=37+int(trial);
        observer.motion(x,y);const auto original=observer.observe(EnterNotify,0,x,y);
        SDL_Delay(25);observer.motion(170+int(trial),130+int(trial));video.pumpEvents();
        observer.motion(210+int(trial),180+int(trial));observer.drain();
        bool matched=false;
        while(auto event=PlatformWindow::pollEvent())if(event->kind==WindowEventKind::MouseEnter) {
            demand(event->native.has_value(),"actual queued enter lacks original crossing packet");
            const auto& native=*event->native;
            demand(native.clock==WindowEventClock::X11ServerMilliseconds&&native.timestampMs==original.time&&
                   native.globalPointer==std::array<int32_t,2>{int32_t(original.rootX),int32_t(original.rootY)},
                   "enter time/root came from a later pointer event");
            demand(native.pointer.has_value(),"enter packet state missing");
            const auto& packet=*native.pointer;
            demand((packet.knownButtons&0x1f)==0x1f&&packet.modifiers==(original.state&0xff)&&
                   (packet.buttons&0x1f)==((original.state>>8)&0x1f),"enter state differs from independent RECORD packet");
            demand(event->timestampNs!=0,"enter SDL timestamp missing");
            observer.checkPacket(*event->native,original);
            ++enters;sourceChecks+=6;matched=true;
        }
        demand(matched,"actual mouse enter missing from retained queue");
        if(trial&1)observer.key(XK_Shift_L,false);
        if(trial&2)observer.key(XK_Control_L,false);
        drain();
    }
    // Move the native window after the source packet but before SDL consumes it.
    // Reconstructing localXY from a later window query would now be incorrect.
    observer.motion(61,77);const auto beforeMove=observer.observe(MotionNotify,0,61,77);
    XMoveWindow(observer.display,observer.window,100,90);XSync(observer.display,False);
    observer.motion(170,130);video.pumpEvents();observer.drain();
    bool movedPacket=false;
    while(auto event=PlatformWindow::pollEvent())if(event->kind==WindowEventKind::MouseMove&&event->x==61&&event->y==77) {
        demand(event->native&&event->native->timestampMs==beforeMove.time&&
            event->native->globalPointer==std::array<int32_t,2>{int32_t(beforeMove.rootX),int32_t(beforeMove.rootY)},
            "window relocation changed original mouse provenance");
        observer.checkPacket(*event->native,beforeMove);movedPacket=true;
    }
    demand(movedPacket,"original mouse packet lost across native window relocation");
    XMoveWindow(observer.display,observer.window,observer.origin[0],observer.origin[1]);XSync(observer.display,False);drain();
    // The action is observed before SDL receives it. A later server move occurs
    // before the UI pump, and a second move occurs before the retained queue is read.
    for(unsigned trial=0;trial<8;++trial)for(unsigned action=0;action<11;++action) {
        const int x=19+int(trial)*3,y=23+int(action)*4;
        if(trial&1)observer.key(XK_Shift_L,true);
        if(trial&2)observer.key(XK_Control_L,true);
        if(trial&4)observer.button(2,true);
        observer.motion(x-1,y-1);drain();
        const bool isMotion=action==0;
        const unsigned button=action<=2?1:action<=4?3:action<=8?action-1:8;
        const bool down=action==1||action==3||(action>=5&&action<=8)||action==9;
        observer.motion(x,y);
        if(!isMotion){drain();observer.button(button,down);}
        const auto original=observer.observe(isMotion?MotionNotify:down?ButtonPress:ButtonRelease,isMotion?0:button,x,y);
        demand(original.time!=0,"original timestamp unavailable");
        SDL_Delay(25);
        // Actual modifiers/buttons change after the original packet and before
        // SDL pumps it. A late current-state query cannot recover this record.
        if(trial&1)observer.key(XK_Shift_L,false);
        if(trial&2)observer.key(XK_Control_L,false);
        if(trial&4)observer.button(2,false);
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
                demand(event->native->pointer.has_value(),"actual mouse packet state missing");
                const auto& packet=*event->native->pointer;
                demand((packet.knownButtons&0x1f)==0x1f&&packet.modifiers==(original.state&0xff)&&
                    (packet.buttons&0x1f)==((original.state>>8)&0x1f),"retained mouse state differs from independent RECORD packet");
                demand(event->timestampNs!=0,"SDL queue timestamp missing");observer.checkPacket(*event->native,original);
                ++retained;sourceChecks+=6;matched=true;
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
    for(bool worker:{false,true})for(unsigned action=0;action<5;++action) {
        SDL_Event event{};const auto id=SDL_GetWindowID(sdl);const float marker=5000+float(action);
        if(action==0){event.type=SDL_EVENT_MOUSE_MOTION;event.motion.windowID=id;event.motion.x=marker;event.motion.y=marker;}
        if(action==1||action==2){event.type=action==1?SDL_EVENT_MOUSE_BUTTON_DOWN:SDL_EVENT_MOUSE_BUTTON_UP;
            event.button.windowID=id;event.button.button=SDL_BUTTON_LEFT;event.button.down=action==1;event.button.x=marker;event.button.y=marker;}
        if(action==3){event.type=SDL_EVENT_MOUSE_WHEEL;event.wheel.windowID=id;event.wheel.x=marker;event.wheel.y=marker;}
        if(action==4){event.type=SDL_EVENT_WINDOW_MOUSE_ENTER;event.window.windowID=id;event.window.data1=int(marker);}
        if(worker)demand(std::async(std::launch::async,[&]{return SDL_PushEvent(&event);}).get(),"worker synthetic event");
        else demand(SDL_PushEvent(&event),"UI synthetic event");
        bool got=false;
        while(auto converted=PlatformWindow::pollEvent())if(converted->platformType==event.type&&
                (action==4?converted->a==int(marker):converted->x==marker)) {
            demand(!converted->native,"synthetic SDL pointer event acquired native provenance");got=true;++synthetic;
        }
        demand(got,"synthetic event lost");
    }
    unsigned relative=0;
    if(SDL_SetWindowRelativeMouseMode(sdl,true)) {
        drain();demand(XTestFakeRelativeMotionEvent(observer.display,7,-9,CurrentTime),"actual server relative movement");
        XSync(observer.display,False);const auto deadline=SDL_GetTicks()+1000;
        do {
            while(auto event=PlatformWindow::pollEvent())if(event->kind==WindowEventKind::MouseMove) {
                demand(!event->native,"relative mouse event invented a global point");++relative;
            }
            if(!relative)SDL_Delay(1);
        }while(!relative&&SDL_GetTicks()<deadline);
        demand(relative!=0,"actual relative mouse movement missing");
        demand(SDL_SetWindowRelativeMouseMode(sdl,false),"release relative mode");
    }else {
        demand(!SDL_GetHintBoolean("SDL_VIDEO_X11_XINPUT2",true)&&observer.xiChecks==0,
            "actual relative mouse mode unexpectedly unsupported");
        std::puts("core-only X11 backend reports relative mode unsupported; relative provenance check unavailable");
    }
    std::printf("boot_window_events_test: %llu actual RECORD motion/button/wheel events+%u enters/%llu independent timestamp-root-clock-modifier-button-coverage checks/0 through pointer grabs; %u UI-worker synthetic +%u relative events unavailable; queue age up to%u ms; original source survives later modifier/middle-button releases and two pointer moves; higher XI2 buttons not independently covered\n",
        (unsigned long long)retained,enters,(unsigned long long)sourceChecks,synthetic,relative,oldest);
    std::printf("delivered packet checks: %llu core/%llu XI2 records, serial low16/window/root/kind/subtype/detail exact; core localXY from wire, XI2 localXY from RECORD root minus independent fixed origin; upper serial bits retained, not independently checked\n",
        (unsigned long long)observer.coreChecks,(unsigned long long)observer.xiChecks);
    std::puts("original packet localXY survives native window relocation before SDL queue processing");
    // Send real server packets with an independent RECORD witness. SDL may
    // suppress/reduce the corresponding notification; the original feed must
    // retain its mode/rectangle/serial and absent lifecycle timestamp regardless.
    while(originalPackets.poll()){};
    XEvent expose{};expose.xexpose.type=Expose;expose.xexpose.window=nativeWindow;
    expose.xexpose.x=11;expose.xexpose.y=13;expose.xexpose.width=23;expose.xexpose.height=29;expose.xexpose.count=7;
    demand(XSendEvent(observer.display,nativeWindow,False,ExposureMask,&expose),"actual exposed-region packet");
    XEvent focus{};focus.xfocus.type=FocusIn;focus.xfocus.window=nativeWindow;
    focus.xfocus.mode=NotifyNormal;focus.xfocus.detail=NotifyNonlinear;
    demand(XSendEvent(observer.display,nativeWindow,False,FocusChangeMask,&focus),"actual focus-detail packet");
    XEvent configure{};configure.xconfigure.type=ConfigureNotify;configure.xconfigure.event=nativeWindow;
    configure.xconfigure.window=nativeWindow;configure.xconfigure.x=41;configure.xconfigure.y=43;
    configure.xconfigure.width=307;configure.xconfigure.height=211;configure.xconfigure.border_width=3;
    demand(XSendEvent(observer.display,nativeWindow,False,StructureNotifyMask,&configure),"actual configuration packet");
    XEvent map{};map.xmap.type=MapNotify;map.xmap.event=nativeWindow;map.xmap.window=nativeWindow;map.xmap.override_redirect=True;
    demand(XSendEvent(observer.display,nativeWindow,False,StructureNotifyMask,&map),"actual map packet");
    XSync(observer.display,False);
    std::vector<WindowX11Event> packets;const auto deadline=SDL_GetTicks()+1000;
    unsigned matched=0;
    do {
        while(auto packet=originalPackets.poll())if(packet->sent&&packet->window==nativeWindow&&
            (packet->type==Expose||packet->type==FocusIn||packet->type==ConfigureNotify||packet->type==MapNotify))packets.push_back(*packet);
        observer.drain();matched=0;
        for(const auto& p:packets)for(const auto& wire:observer.lifecycle) {
            if(p.type==wire.type&&p.sent==wire.sent&&(p.serial&0xffff)==wire.serial&&p.window==wire.window&&
               p.event==wire.event&&p.geometry==wire.geometry&&p.count==wire.count&&p.mode==wire.mode&&
               p.detail==wire.detail&&p.border==wire.border&&p.child==wire.child&&p.overrideRedirect==wire.overrideRedirect){
                demand(!p.time,"lifecycle original packet acquired invented time");++matched;break;
            }
        }
        if(matched<4)SDL_Delay(1);
    }while(matched<4&&SDL_GetTicks()<deadline);
    demand(matched==4,"original lifecycle packets differ from independent RECORD");
    // Property timestamps belong to the actual change/delete server packet,
    // unlike the lifecycle packets above. Observe them through RECORD rather
    // than assigning a later native-clock query or SDL notification time.
    const auto property=XInternAtom(observer.display,"TSE_BOOT_PROPERTY_PACKET",False);
    demand(property,"independent property atom");
    const unsigned char value=0x6d;
    demand(XChangeProperty(observer.display,nativeWindow,property,XA_STRING,8,PropModeReplace,&value,1),"actual property change");
    demand(XDeleteProperty(observer.display,nativeWindow,property),"actual property delete");
    XSync(observer.display,False);
    unsigned propertyMatched=0;const auto propertyDeadline=SDL_GetTicks()+1000;
    std::vector<WindowX11Event> propertyPackets;
    do {
        while(auto packet=originalPackets.poll())if(packet->type==PropertyNotify&&packet->window==nativeWindow&&packet->atom==property)
            propertyPackets.push_back(*packet);
        observer.drain();propertyMatched=0;
        for(const auto& p:propertyPackets)for(const auto& wire:observer.lifecycle) {
            if(wire.type==PropertyNotify&&p.payload==wire.payload&&p.sent==wire.sent&&(p.serial&0xffff)==wire.serial&&
               p.window==wire.window&&p.atom==wire.atom&&p.state==wire.state&&p.time==wire.time) {
                demand(p.time&&*p.time!=0,"property server timestamp absent");++propertyMatched;break;
            }
        }
        if(propertyMatched<2)SDL_Delay(1);
    }while(propertyMatched<2&&SDL_GetTicks()<propertyDeadline);
    demand(propertyMatched==2&&propertyPackets.size()==2,"original property packets differ from independent RECORD");
    demand(propertyPackets[0].state==PropertyNewValue&&propertyPackets[1].state==PropertyDelete,"property packet order/state changed");
    std::puts("original property: change/delete atom/state/time/serial exact against 2 independent RECORD packets");
    // A poll/wait leaves existing SDL notifications and synthetic application
    // events in their queue. Retained old SDL events must not cause a busy wait.
    while(originalPackets.poll()){};
    SDL_Event marker{};marker.type=SDL_EVENT_USER;marker.user.code=0x7abc;
    demand(SDL_PushEvent(&marker),"retained SDL application marker");
    const auto beforeWait=SDL_GetTicks();demand(!originalPackets.wait(20),"native event manufactured from SDL application marker");
    const auto elapsed=SDL_GetTicks()-beforeWait;demand(elapsed>=15&&elapsed<250,"native bounded wait did not wait with retained SDL queue");
    bool markerRetained=false;while(auto event=PlatformWindow::pollEvent())if(event->platformType==SDL_EVENT_USER)markerRetained=true;
    demand(markerRetained,"original event consumer lost SDL application marker");
    bool waitRejected=false;try{originalPackets.wait(51);}catch(const std::invalid_argument&){waitRejected=true;}
    demand(waitRejected,"unbounded native wait accepted");
    std::printf("original lifecycle: %u independent RECORD packets/0, no fabricated timestamps; native window/root identity, duplicate/worker guards and retained SDL marker PASS, bounded wait%llums\n",
        matched,(unsigned long long)elapsed);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"boot_window_events_test: %s\n",e.what());return 1;}
