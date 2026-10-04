#include "tse/platform_window.h"
#if defined(__linux__)
#include <time.h>
#include <sys/time.h>
#endif
#include "tse/render_device.h"
#include <vulkan/vulkan.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <stdexcept>
#include <limits>
#include <condition_variable>
#include <deque>
#include <future>
#include <mutex>
#include <thread>
#include <algorithm>
#include <string_view>
#include <bit>
#include <cmath>
#if defined(SDL_PLATFORM_LINUX) && __has_include(<X11/Xlib.h>)
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/Xresource.h>
#define TSE_X11_EVENT_METADATA 1
#if __has_include(<X11/extensions/XInput2.h>)
#include <X11/extensions/XInput2.h>
#define TSE_XI2_EVENT_METADATA 1
#endif
#endif

namespace tse {
namespace {
void checked(bool value,const char* operation) {
    if(!value)throw std::runtime_error(std::string(operation)+": "+SDL_GetError());
}
void mainThread() {if(!SDL_IsMainThread())throw std::runtime_error("platform window requires SDL main thread");}
int coordinate(int64_t value) {
    if(value<std::numeric_limits<int>::min()||value>std::numeric_limits<int>::max())
        throw std::invalid_argument("window coordinate overflow");
    return int(value);
}
// SDL 3.4.16 X11_HandleKeyEvent keeps the raw keycode, but
// X11_GetEventTimestamp stamps processing time. Retain the original XKeyEvent
// while its corresponding SDL event passes through the enqueue watcher.
struct KeyMetadata {
    SDL_KeyboardEvent key;
    std::optional<WindowNativeEvent> native;
};
std::deque<KeyMetadata> queuedKeys;
struct MouseMetadata {
    SDL_Event event;
    std::optional<WindowNativeEvent> native;
};
std::deque<MouseMetadata> queuedMouse;
unsigned metadataOwners=0;
thread_local bool pumpingNativeEvents=false;
struct NativeEventFeed {
    std::deque<WindowX11Event> events;
    std::exception_ptr failure;
};
NativeEventFeed* nativeEventFeed=nullptr; // borrowed opt-in UI owner
#ifdef TSE_X11_EVENT_METADATA
// PropertyNotify carries the server's current time. A separate owned connection
// and unmapped InputOnly window keep the query out of SDL's event stream.
struct ServerClock {
    SDL_SharedObject* library=nullptr;
    Display* display=nullptr;
    ::Window window=0;
    Atom property=0;
    decltype(&XOpenDisplay) open=nullptr;
    decltype(&XCloseDisplay) close=nullptr;
    decltype(&XCreateWindow) create=nullptr;
    decltype(&XDestroyWindow) destroy=nullptr;
    decltype(&XInternAtom) atom=nullptr;
    decltype(&XSelectInput) select=nullptr;
    decltype(&XChangeProperty) change=nullptr;
    decltype(&XSync) sync=nullptr;
    decltype(&XCheckTypedWindowEvent) event=nullptr;
    int xInputOpcode=0;
    template<class T> T function(const char* name) {
        const auto value=SDL_LoadFunction(library,name);checked(value,"X11 clock function");
        return reinterpret_cast<T>(value);
    }
    void release() {
        if(display){if(window)destroy(display,window);close(display);}
        if(library)SDL_UnloadObject(library);
    }
    ServerClock() {
        try {
            library=SDL_LoadObject("libX11.so.6");checked(library,"X11 clock library");
            open=function<decltype(open)>("XOpenDisplay");close=function<decltype(close)>("XCloseDisplay");
            create=function<decltype(create)>("XCreateWindow");destroy=function<decltype(destroy)>("XDestroyWindow");
            atom=function<decltype(atom)>("XInternAtom");select=function<decltype(select)>("XSelectInput");
            change=function<decltype(change)>("XChangeProperty");sync=function<decltype(sync)>("XSync");
            event=function<decltype(event)>("XCheckTypedWindowEvent");
            display=open(nullptr);if(!display)throw std::runtime_error("X11 clock display unavailable");
            int eventBase=0,errorBase=0;
            const auto query=function<decltype(&XQueryExtension)>("XQueryExtension");
            if(!query(display,"XInputExtension",&xInputOpcode,&eventBase,&errorBase))xInputOpcode=0;
            window=create(display,DefaultRootWindow(display),0,0,1,1,0,0,InputOnly,nullptr,0,nullptr);
            if(!window)throw std::runtime_error("X11 clock window unavailable");
            property=atom(display,"_TSE_SERVER_CLOCK",False);select(display,window,PropertyChangeMask);
        }catch(...) {release();throw;}
    }
    ~ServerClock(){release();}
    WindowClockSample sample() {
        const unsigned char value=0;
        change(display,window,property,XA_INTEGER,8,PropModeReplace,&value,1);sync(display,False);
        XEvent message;
        while(event(display,window,PropertyNotify,&message))
            if(message.xproperty.atom==property && message.xproperty.state==PropertyNewValue)
                return {WindowEventClock::X11ServerMilliseconds,uint32_t(message.xproperty.time)};
        throw std::runtime_error("X11 server clock response unavailable");
    }
};
std::unique_ptr<ServerClock> serverClock;
thread_local std::optional<XKeyEvent> nativeKey;
struct NativeMouse {
    int type;uint64_t window;uint32_t time;unsigned button;
    float x,y;std::array<int32_t,2> point;
    std::optional<WindowPointerPacket> pointer;
    WindowX11Packet packet;
    bool motionUsed=false,actionUsed=false;
};
thread_local std::optional<NativeMouse> nativeMouse;
void mouseSource(int type,uint64_t window,uint64_t time,unsigned button,double x,double y,double rootX,double rootY,
                 std::optional<WindowPointerPacket> pointer,WindowX11Packet packet) {
    // Fractional/out-of-range roots cannot satisfy the current integer pixel contract.
    // Retain unavailability instead of inventing a rounded point or querying later.
    if(!(rootX>=INT32_MIN&&rootX<=INT32_MAX&&rootY>=INT32_MIN&&rootY<=INT32_MAX)||
       std::floor(rootX)!=rootX||std::floor(rootY)!=rootY)return;
    nativeMouse=NativeMouse{type,window,uint32_t(time),button,float(x),float(y),{int32_t(rootX),int32_t(rootY)},pointer,packet};
}
WindowPointerPacket corePointer(unsigned state) {return {state&0xffu,(state>>8)&0x1fu,0x1fu};}
#ifdef TSE_XI2_EVENT_METADATA
std::optional<WindowPointerPacket> xiPointer(const XIDeviceEvent& event) {
    if(event.buttons.mask_len<0||(event.buttons.mask_len&&!event.buttons.mask))return {};
    WindowPointerPacket result{uint32_t(event.mods.effective),0,0};
    const uint64_t bits=uint64_t(event.buttons.mask_len)*8;
    for(unsigned button=1;button<=32&&button<bits;++button) {
        const auto bit=uint32_t(1)<<(button-1);result.knownButtons|=bit;
        if(event.buttons.mask[button/8]&(1u<<(button%8)))result.buttons|=bit;
    }
    return result;
}
#endif
void retainNativeEvent(const XEvent& source) {
    if(!nativeEventFeed||nativeEventFeed->failure)return;
    // Never unwind through SDL's C callback. The UI consumer reports failure.
    try {
        if(nativeEventFeed->events.size()==4096)throw std::runtime_error("native window event queue overflow");
        WindowX11Event out;out.type=uint32_t(source.type);out.serial=source.xany.serial;
        out.sent=source.xany.send_event!=0;out.window=source.xany.window;
        using P=WindowX11Payload;
        switch(source.type) {
        case KeyPress:case KeyRelease: {
            const auto& e=source.xkey;out.payload=P::Key;out.root=e.root;out.child=e.subwindow;out.time=e.time;
            out.geometry={e.x,e.y,0,0};out.rootPointer={e.x_root,e.y_root};out.state=e.state;
            out.detail=e.keycode;out.sameScreen=e.same_screen!=0;break;
        }
        case ButtonPress:case ButtonRelease: {
            const auto& e=source.xbutton;out.payload=P::Button;out.root=e.root;out.child=e.subwindow;out.time=e.time;
            out.geometry={e.x,e.y,0,0};out.rootPointer={e.x_root,e.y_root};out.state=e.state;
            out.detail=e.button;out.sameScreen=e.same_screen!=0;break;
        }
        case MotionNotify: {
            const auto& e=source.xmotion;out.payload=P::Motion;out.root=e.root;out.child=e.subwindow;out.time=e.time;
            out.geometry={e.x,e.y,0,0};out.rootPointer={e.x_root,e.y_root};out.state=e.state;
            out.detail=uint8_t(e.is_hint);out.sameScreen=e.same_screen!=0;break;
        }
        case EnterNotify:case LeaveNotify: {
            const auto& e=source.xcrossing;out.payload=P::Crossing;out.root=e.root;out.child=e.subwindow;out.time=e.time;
            out.geometry={e.x,e.y,0,0};out.rootPointer={e.x_root,e.y_root};out.state=e.state;
            out.mode=e.mode;out.detail=e.detail;out.sameScreen=e.same_screen!=0;out.focus=e.focus!=0;break;
        }
        case FocusIn:case FocusOut: {
            const auto& e=source.xfocus;out.payload=P::Focus;out.mode=e.mode;out.detail=e.detail;break;
        }
        case Expose: {
            const auto& e=source.xexpose;out.payload=P::Exposure;out.geometry={e.x,e.y,e.width,e.height};out.count=e.count;break;
        }
        case MapNotify: {
            const auto& e=source.xmap;out.payload=P::Map;out.event=e.event;out.window=e.window;
            out.overrideRedirect=e.override_redirect!=0;break;
        }
        case ConfigureNotify: {
            const auto& e=source.xconfigure;out.payload=P::Configure;out.event=e.event;out.window=e.window;
            out.geometry={e.x,e.y,e.width,e.height};out.border=e.border_width;out.child=e.above;
            out.overrideRedirect=e.override_redirect!=0;break;
        }
        case PropertyNotify: {
            const auto& e=source.xproperty;out.payload=P::Property;out.atom=e.atom;
            out.state=e.state;out.time=e.time;break;
        }
        case GenericEvent:
            // The cookie may contain pointer-owned variable data. Retain only
            // its actual header and force the client to require its decoder.
            out.window=0;out.extension=source.xcookie.extension;out.subtype=source.xcookie.evtype;break;
        default:break;
        }
        nativeEventFeed->events.push_back(std::move(out));
    }catch(...){nativeEventFeed->failure=std::current_exception();}
}
bool SDLCALL nativeEvent(void*,XEvent* event) {
    retainNativeEvent(*event);
    nativeKey.reset();nativeMouse.reset();
    if(pumpingNativeEvents&&(event->type==KeyPress||event->type==KeyRelease)&&event->xkey.same_screen)
        nativeKey=event->xkey;
    if(!pumpingNativeEvents)return true;
    if(event->type==MotionNotify&&event->xmotion.same_screen) {
        const auto& m=event->xmotion;mouseSource(MotionNotify,m.window,m.time,0,m.x,m.y,m.x_root,m.y_root,corePointer(m.state),
            {m.serial,m.window,m.root,{double(m.x),double(m.y)},uint32_t(event->type)});
    }else if((event->type==ButtonPress||event->type==ButtonRelease)&&event->xbutton.same_screen) {
        const auto& m=event->xbutton;mouseSource(event->type,m.window,m.time,m.button,m.x,m.y,m.x_root,m.y_root,corePointer(m.state),
            {m.serial,m.window,m.root,{double(m.x),double(m.y)},uint32_t(event->type),{},m.button});
    }else if((event->type==EnterNotify||event->type==LeaveNotify)&&event->xcrossing.same_screen) {
        const auto& m=event->xcrossing;mouseSource(event->type==EnterNotify?EnterNotify:MotionNotify,
            m.window,m.time,0,m.x,m.y,m.x_root,m.y_root,corePointer(m.state),
            {m.serial,m.window,m.root,{double(m.x),double(m.y)},uint32_t(event->type)});
    }
#ifdef TSE_XI2_EVENT_METADATA
    else if(event->type==GenericEvent&&serverClock&&serverClock->xInputOpcode&&
            event->xcookie.extension==serverClock->xInputOpcode&&event->xcookie.data&&
            (event->xcookie.evtype==XI_Motion||event->xcookie.evtype==XI_ButtonPress||event->xcookie.evtype==XI_ButtonRelease)) {
        // SDL3.4.16 X11_HandleGenericEvent invokes the hook while the XI2 cookie is live.
        const auto& m=*static_cast<const XIDeviceEvent*>(event->xcookie.data);
        const int type=m.evtype==XI_Motion?MotionNotify:m.evtype==XI_ButtonPress?ButtonPress:ButtonRelease;
        mouseSource(type,m.event,m.time,unsigned(m.detail),m.event_x,m.event_y,m.root_x,m.root_y,xiPointer(m),
            {m.serial,m.event,m.root,{m.event_x,m.event_y},uint32_t(event->type),uint32_t(m.evtype),uint32_t(m.detail)});
    }
#endif
    return true;
}
#endif
struct NativePump {
    const bool prior=pumpingNativeEvents;
    NativePump(){pumpingNativeEvents=true;}
    ~NativePump(){pumpingNativeEvents=prior;
#ifdef TSE_X11_EVENT_METADATA
        nativeKey.reset();nativeMouse.reset();
#endif
    }
};
bool SDLCALL enqueuedEvent(void*,SDL_Event* event) {
    // Watchers may run on posting workers; they have no native OS provenance.
    // Their events remain unavailable and never touch this UI-owned side queue.
    if(!SDL_IsMainThread())return true;
    if(event->type==SDL_EVENT_MOUSE_MOTION||event->type==SDL_EVENT_MOUSE_BUTTON_DOWN||
       event->type==SDL_EVENT_MOUSE_BUTTON_UP||event->type==SDL_EVENT_MOUSE_WHEEL||event->type==SDL_EVENT_WINDOW_MOUSE_ENTER) {
        MouseMetadata record{*event,{}};
#ifdef TSE_X11_EVENT_METADATA
        if(nativeMouse&&pumpingNativeEvents) {
            auto& m=*nativeMouse;auto* window=SDL_GetWindowFromEvent(event);
            const bool sameWindow=window&&!SDL_GetWindowRelativeMouseMode(window)&&uint64_t(SDL_GetNumberProperty(SDL_GetWindowProperties(window),
                SDL_PROP_WINDOW_X11_WINDOW_NUMBER,0))==m.window;
            bool same=false;
            if(sameWindow&&event->type==SDL_EVENT_MOUSE_MOTION&&!m.motionUsed&&
               (m.type==MotionNotify||m.type==EnterNotify||m.type==ButtonPress)&&event->motion.x==m.x&&event->motion.y==m.y) {
                same=true;m.motionUsed=true;
            }else if(sameWindow&&event->type==SDL_EVENT_WINDOW_MOUSE_ENTER&&m.type==EnterNotify&&!m.actionUsed) {
                // SDL's enter and motion outputs can share the same original crossing packet.
                same=true;m.actionUsed=true;
            }else if(sameWindow&&!m.actionUsed&&event->type==SDL_EVENT_MOUSE_WHEEL&&m.type==ButtonPress) {
                // X11_HandleButtonPress: 4/5 vertical,6/7 horizontal; releases emit no wheel.
                const float x=m.button==6?-1.f:m.button==7?1.f:0.f;
                const float y=m.button==4?1.f:m.button==5?-1.f:0.f;
                same=m.button>=4&&m.button<=7&&event->wheel.direction==SDL_MOUSEWHEEL_NORMAL&&
                     event->wheel.x==x&&event->wheel.y==y&&event->wheel.mouse_x==m.x&&event->wheel.mouse_y==m.y;
                m.actionUsed=same;
            }else if(sameWindow&&!m.actionUsed&&
                     (event->type==SDL_EVENT_MOUSE_BUTTON_DOWN||event->type==SDL_EVENT_MOUSE_BUTTON_UP)) {
                const unsigned button=m.button>7?m.button-4:m.button;
                same=(m.button<4||m.button>7)&&event->button.button==button&&event->button.x==m.x&&event->button.y==m.y&&
                     ((m.type==ButtonPress&&event->type==SDL_EVENT_MOUSE_BUTTON_DOWN)||
                      (m.type==ButtonRelease&&event->type==SDL_EVENT_MOUSE_BUTTON_UP));
                m.actionUsed=same;
            }
            if(same)record.native=WindowNativeEvent{WindowEventClock::X11ServerMilliseconds,m.time,m.point,m.pointer,m.packet};
        }
#endif
        try {if(queuedMouse.size()==65535)queuedMouse.pop_front();queuedMouse.push_back(record);}
        catch(...) {queuedMouse.clear();}
        return true;
    }
    if(event->type!=SDL_EVENT_KEY_DOWN&&event->type!=SDL_EVENT_KEY_UP)return true;
    KeyMetadata record{event->key,{}};
#ifdef TSE_X11_EVENT_METADATA
    if(nativeKey&&pumpingNativeEvents&&event->key.raw==nativeKey->keycode&&
       event->key.down==(nativeKey->type==KeyPress)) {
        auto* window=SDL_GetWindowFromID(event->key.windowID);
        if(window&&uint64_t(SDL_GetNumberProperty(SDL_GetWindowProperties(window),
                SDL_PROP_WINDOW_X11_WINDOW_NUMBER,0))==nativeKey->window)
            record.native=WindowNativeEvent{WindowEventClock::X11ServerMilliseconds,
                uint32_t(nativeKey->time),{nativeKey->x_root,nativeKey->y_root}};
        nativeKey.reset(); // a native key can identify only one queued key
    }
#endif
    // SDL itself caps its event queue at 65535. External SDL consumers/flushes
    // can leave side records; dropping oldest metadata means unavailable, never
    // a guessed cursor position. No exception escapes the SDL callback.
    try {if(queuedKeys.size()==65535)queuedKeys.pop_front();queuedKeys.push_back(record);}
    catch(...) {queuedKeys.clear();}
    return true;
}
std::optional<WindowNativeEvent> takeKeyMetadata(const SDL_KeyboardEvent& key) {
    const auto same=[&](const KeyMetadata& r) {
        const auto& k=r.key;
        return k.type==key.type&&k.timestamp==key.timestamp&&k.windowID==key.windowID&&
            k.which==key.which&&k.raw==key.raw&&k.scancode==key.scancode&&k.key==key.key&&
            k.mod==key.mod&&k.down==key.down&&k.repeat==key.repeat;
    };
    const auto found=std::find_if(queuedKeys.begin(),queuedKeys.end(),same);
    if(found==queuedKeys.end())return {};
    const auto result=found->native;queuedKeys.erase(found);return result;
}
std::optional<WindowNativeEvent> takeMouseMetadata(const SDL_Event& event) {
    const auto bits=[](float a,float b){return std::bit_cast<uint32_t>(a)==std::bit_cast<uint32_t>(b);};
    const auto same=[&](const MouseMetadata& r){
        const auto& e=r.event;if(e.type!=event.type||e.common.timestamp!=event.common.timestamp)return false;
        if(e.type==SDL_EVENT_WINDOW_MOUSE_ENTER){const auto& a=e.window;const auto& b=event.window;
            return a.windowID==b.windowID&&a.data1==b.data1&&a.data2==b.data2;}
        if(e.type==SDL_EVENT_MOUSE_MOTION){const auto& a=e.motion;const auto& b=event.motion;
            return a.windowID==b.windowID&&a.which==b.which&&a.state==b.state&&bits(a.x,b.x)&&bits(a.y,b.y)&&bits(a.xrel,b.xrel)&&bits(a.yrel,b.yrel);}
        if(e.type==SDL_EVENT_MOUSE_WHEEL){const auto& a=e.wheel;const auto& b=event.wheel;
            return a.windowID==b.windowID&&a.which==b.which&&a.direction==b.direction&&a.integer_x==b.integer_x&&a.integer_y==b.integer_y&&
                bits(a.x,b.x)&&bits(a.y,b.y)&&bits(a.mouse_x,b.mouse_x)&&bits(a.mouse_y,b.mouse_y);}
        const auto& a=e.button;const auto& b=event.button;
        return a.windowID==b.windowID&&a.which==b.which&&a.button==b.button&&a.down==b.down&&a.clicks==b.clicks&&bits(a.x,b.x)&&bits(a.y,b.y);
    };
    const auto found=std::find_if(queuedMouse.begin(),queuedMouse.end(),same);
    if(found==queuedMouse.end())return {};
    const auto result=found->native;queuedMouse.erase(found);return result;
}
void installEventMetadata() {
    if(metadataOwners++!=0)return;
    if(!SDL_AddEventWatch(enqueuedEvent,nullptr)){--metadataOwners;checked(false,"SDL event metadata watch");}
#ifdef TSE_X11_EVENT_METADATA
    if(std::string_view(SDL_GetCurrentVideoDriver())=="x11"){
        try {if(!serverClock)serverClock=std::make_unique<ServerClock>();}
        catch(...){SDL_RemoveEventWatch(enqueuedEvent,nullptr);--metadataOwners;throw;}
        SDL_SetX11EventHook(nativeEvent,nullptr);
    }
#endif
}
void releaseEventMetadata() {
    if(--metadataOwners!=0)return;
#ifdef TSE_X11_EVENT_METADATA
    serverClock.reset();
    if(std::string_view(SDL_GetCurrentVideoDriver())=="x11")SDL_SetX11EventHook(nullptr,nullptr);
    nativeKey.reset();nativeMouse.reset();
#endif
    SDL_RemoveEventWatch(enqueuedEvent,nullptr);queuedKeys.clear();queuedMouse.clear();
}
WindowEvent convert(const SDL_Event& event) {
    WindowEvent out;out.platformType=event.type;out.timestampNs=event.common.timestamp;
    const auto id=SDL_GetWindowFromEvent(&event);out.window=id;
    using K=WindowEventKind;
    switch(event.type) {
    case SDL_EVENT_QUIT:out.kind=K::Quit;break;
    case SDL_EVENT_KEYMAP_CHANGED:out.kind=K::KeymapChanged;break;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:out.kind=K::Close;break;
    case SDL_EVENT_WINDOW_MOVED:out.kind=K::Moved;break;
    case SDL_EVENT_WINDOW_RESIZED:out.kind=K::Resized;break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:out.kind=K::PixelSize;break;
    case SDL_EVENT_WINDOW_SHOWN:out.kind=K::Shown;break;
    case SDL_EVENT_WINDOW_HIDDEN:out.kind=K::Hidden;break;
    case SDL_EVENT_WINDOW_EXPOSED:out.kind=K::Exposed;break;
    case SDL_EVENT_WINDOW_MINIMIZED:out.kind=K::Minimized;break;
    case SDL_EVENT_WINDOW_MAXIMIZED:out.kind=K::Maximized;break;
    case SDL_EVENT_WINDOW_RESTORED:out.kind=K::Restored;break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:out.kind=K::FocusGained;break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:out.kind=K::FocusLost;break;
    case SDL_EVENT_WINDOW_MOUSE_ENTER:out.kind=K::MouseEnter;out.native=takeMouseMetadata(event);break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:out.kind=K::MouseLeave;break;
    case SDL_EVENT_KEY_DOWN:case SDL_EVENT_KEY_UP:
        out.kind=event.type==SDL_EVENT_KEY_DOWN?K::KeyDown:K::KeyUp;
        out.a=event.key.key;out.b=event.key.scancode;out.c=event.key.mod;out.d=event.key.repeat;
        out.native=takeKeyMetadata(event.key);break;
    case SDL_EVENT_MOUSE_MOTION:
        out.kind=K::MouseMove;out.a=event.motion.state;out.x=event.motion.x;out.y=event.motion.y;
        out.native=takeMouseMetadata(event);break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:case SDL_EVENT_MOUSE_BUTTON_UP:
        out.kind=event.type==SDL_EVENT_MOUSE_BUTTON_DOWN?K::MouseDown:K::MouseUp;
        out.a=event.button.button;out.b=event.button.clicks;out.x=event.button.x;out.y=event.button.y;
        out.native=takeMouseMetadata(event);break;
    case SDL_EVENT_MOUSE_WHEEL:
        out.kind=K::MouseWheel;out.x=event.wheel.x;out.y=event.wheel.y;out.a=event.wheel.direction;
        out.native=takeMouseMetadata(event);break;
    case SDL_EVENT_TEXT_INPUT:out.kind=K::Text;out.text=event.text.text?event.text.text:"";break;
    default:break;
    }
    if(event.type>=SDL_EVENT_WINDOW_FIRST && event.type<=SDL_EVENT_WINDOW_LAST) {
        out.a=event.window.data1;out.b=event.window.data2;
    }
    return out;
}
}
struct PlatformExecutor::Impl {
    struct Request {std::function<void()> operation;std::promise<void> result;};
    const std::thread::id owner=std::this_thread::get_id();
    std::mutex mutex;
    std::condition_variable ready;
    std::deque<std::shared_ptr<Request>> pending;
    bool closed=false;
};
PlatformExecutor::PlatformExecutor():impl_(std::make_unique<Impl>()){}
PlatformExecutor::~PlatformExecutor(){close();}
void PlatformExecutor::invoke(std::function<void()> operation) {
    if(!operation)throw std::invalid_argument("empty platform request");
    auto request=std::make_shared<Impl::Request>();request->operation=std::move(operation);
    auto result=request->result.get_future();
    const bool direct=std::this_thread::get_id()==impl_->owner;
    {
        std::lock_guard lock(impl_->mutex);
        if(impl_->closed)throw std::runtime_error("platform executor closed");
        if(!direct)impl_->pending.push_back(request);
    }
    if(direct)request->operation();
    else {impl_->ready.notify_one();result.get();}
}
bool PlatformExecutor::pump(int timeoutMs) {
    if(std::this_thread::get_id()!=impl_->owner)throw std::logic_error("platform pump requires owner thread");
    if(timeoutMs<0)throw std::invalid_argument("negative platform pump timeout");
    std::shared_ptr<Impl::Request> request;
    {
        std::unique_lock lock(impl_->mutex);
        impl_->ready.wait_for(lock,std::chrono::milliseconds(timeoutMs),[&]{return impl_->closed||!impl_->pending.empty();});
        if(impl_->closed||impl_->pending.empty())return false;
        request=impl_->pending.front();impl_->pending.pop_front();
    }
    try {request->operation();request->result.set_value();}
    catch(...) {request->result.set_exception(std::current_exception());}
    return true;
}
void PlatformExecutor::close() {
    std::deque<std::shared_ptr<Impl::Request>> pending;
    {
        std::lock_guard lock(impl_->mutex);
        impl_->closed=true;pending.swap(impl_->pending);
    }
    const auto error=std::make_exception_ptr(std::runtime_error("platform executor closed"));
    for(const auto& request:pending)request->result.set_exception(error);
    impl_->ready.notify_all();
}
PlatformVideo::PlatformVideo() {
    checked(SDL_InitSubSystem(SDL_INIT_VIDEO),"SDL video");
    try {mainThread();checked(SDL_Vulkan_LoadLibrary(nullptr),"SDL Vulkan loader");
        try {installEventMetadata();}catch(...) {SDL_Vulkan_UnloadLibrary();throw;}}
    catch(...) {SDL_QuitSubSystem(SDL_INIT_VIDEO);throw;}
}
PlatformVideo::~PlatformVideo(){releaseEventMetadata();SDL_Vulkan_UnloadLibrary();SDL_QuitSubSystem(SDL_INIT_VIDEO);}
std::vector<const char*> PlatformVideo::instanceExtensions() const {
    mainThread();Uint32 count=0;const auto* values=SDL_Vulkan_GetInstanceExtensions(&count);
    checked(values,"SDL Vulkan extensions");return {values,values+count};
}
namespace {
WindowDisplay describeDisplay(uint32_t id) {
    WindowDisplay result{};result.id=id;checked(result.id,"SDL display");
    SDL_Rect r;checked(SDL_GetDisplayBounds(result.id,&r),"SDL display bounds");result.bounds={r.x,r.y,r.w,r.h};
    checked(SDL_GetDisplayUsableBounds(result.id,&r),"SDL display usable bounds");result.usable={r.x,r.y,r.w,r.h};
    result.contentScale=SDL_GetDisplayContentScale(result.id);checked(result.contentScale>0,"SDL display scale");return result;
}
}
std::vector<WindowDisplay> PlatformVideo::displays() const {
    mainThread();int count=0;auto* ids=SDL_GetDisplays(&count);checked(ids,"SDL displays");
    std::vector<WindowDisplay> result;
    try {for(int i=0;i<count;++i)result.push_back(describeDisplay(ids[i]));}
    catch(...) {SDL_free(ids);throw;}
    SDL_free(ids);return result;
}
void PlatformVideo::pumpEvents() {mainThread();NativePump scope;SDL_PumpEvents();}
std::optional<WindowClockSample> PlatformVideo::nativeClock() const {
    mainThread();
#ifdef TSE_X11_EVENT_METADATA
    if(std::string_view(SDL_GetCurrentVideoDriver())=="x11") {
        if(!serverClock)serverClock=std::make_unique<ServerClock>();
        return serverClock->sample();
    }
#endif
    return {};
}
std::optional<uint32_t> PlatformVideo::nativeUptime() const {
    mainThread();
#if defined(__linux__)
    timespec sample{};
    if(clock_gettime(CLOCK_MONOTONIC_RAW,&sample))throw std::runtime_error("platform raw uptime unavailable");
    return uint32_t(uint64_t(sample.tv_sec)*1000+uint64_t(sample.tv_nsec)/1000000);
#else
    return {};
#endif
}
std::optional<WindowTimeSample> PlatformVideo::wallTime() const {
    mainThread();
#if defined(__linux__)
    timeval sample{};
    if(gettimeofday(&sample,nullptr))throw std::runtime_error("platform wall clock unavailable");
    return WindowTimeSample{sample.tv_sec,sample.tv_usec};
#else
    return {};
#endif
}
std::optional<WindowTimeSample> PlatformVideo::monotonicTime(bool raw) const {
    mainThread();
#if defined(__linux__)
    timespec sample{};
    if(clock_gettime(raw?CLOCK_MONOTONIC_RAW:CLOCK_MONOTONIC,&sample))return {};
    return WindowTimeSample{sample.tv_sec,sample.tv_nsec};
#else
    (void)raw;return {};
#endif
}
void* PlatformVideo::defaultCursor() const {mainThread();auto* cursor=SDL_GetDefaultCursor();checked(cursor,"SDL default cursor");return cursor;}
void PlatformVideo::setCursor(void* cursor) {mainThread();checked(SDL_SetCursor(static_cast<SDL_Cursor*>(cursor)),"SDL cursor");}
bool PlatformVideo::cursorVisible() const {mainThread();return SDL_CursorVisible();}
void PlatformVideo::cursorVisible(bool visible) {mainThread();checked(visible?SDL_ShowCursor():SDL_HideCursor(),"SDL cursor visibility");}
void PlatformVideo::captureMouse(bool captured) {mainThread();checked(SDL_CaptureMouse(captured),"SDL mouse capture");}
void* PlatformVideo::keyboardFocus() const {mainThread();return SDL_GetKeyboardFocus();}
void* PlatformVideo::mouseFocus() const {mainThread();return SDL_GetMouseFocus();}
bool PlatformVideo::keyDown(uint32_t scancode) const {
    mainThread();NativePump scope;SDL_PumpEvents();int count=0;const bool* keys=SDL_GetKeyboardState(&count);
    if(scancode>=uint32_t(count))throw std::invalid_argument("invalid SDL scancode");
    return keys[scancode];
}
uint32_t PlatformVideo::keycode(uint32_t scancode,uint16_t modifiers,bool keyEvent) const {
    mainThread();NativePump scope;SDL_PumpEvents();
    if(scancode>=SDL_SCANCODE_COUNT)throw std::invalid_argument("invalid SDL scancode");
    return SDL_GetKeyFromScancode(static_cast<SDL_Scancode>(scancode),static_cast<SDL_Keymod>(modifiers),keyEvent);
}
WindowPointer PlatformVideo::pointer(bool global) const {
    mainThread();WindowPointer result{};
    result.buttons=global?SDL_GetGlobalMouseState(&result.x,&result.y):SDL_GetMouseState(&result.x,&result.y);
    return result;
}
void PlatformVideo::warpGlobal(float x,float y) {mainThread();checked(SDL_WarpMouseGlobal(x,y),"SDL global pointer warp");}
struct WindowNativeEvents::Impl {
    PlatformVideo& video;
    NativeEventFeed feed;
    bool enabled=false;
    explicit Impl(PlatformVideo& owner):video(owner) {
        mainThread();
#ifdef TSE_X11_EVENT_METADATA
        if(std::string_view(SDL_GetCurrentVideoDriver())=="x11") {
            if(nativeEventFeed)throw std::logic_error("native window event owner already bound");
            nativeEventFeed=&feed;enabled=true;
        }
#endif
    }
    ~Impl(){if(enabled)nativeEventFeed=nullptr;}
};
WindowNativeEvents::WindowNativeEvents(PlatformVideo& video):impl_(std::make_unique<Impl>(video)){}
WindowNativeEvents::~WindowNativeEvents()=default;
bool WindowNativeEvents::available()const {mainThread();return impl_->enabled;}
std::optional<WindowX11Event> WindowNativeEvents::poll() {
    mainThread();auto& i=*impl_;if(!i.enabled)return {};
    i.video.pumpEvents();if(i.feed.failure)std::rethrow_exception(i.feed.failure);
    if(i.feed.events.empty())return {};
    auto out=std::move(i.feed.events.front());i.feed.events.pop_front();return out;
}
std::optional<WindowX11Event> WindowNativeEvents::wait(uint32_t timeoutMs) {
    mainThread();if(timeoutMs>50)throw std::invalid_argument("native window event wait exceeds50ms");
    if(auto out=poll())return out;
    if(!impl_->enabled)return {};
    const auto until=SDL_GetTicksNS()+uint64_t(timeoutMs)*1000000;
    // SDL_WaitEvent would consume its queue; a retained old SDL event makes a
    // null-event wait return immediately. Pump actual OS input between bounded
    // UI sleeps instead, without generating a guest message/timer wake.
    while(SDL_GetTicksNS()<until) {
        SDL_Delay(1);if(auto out=poll())return out;
    }
    return {};
}
struct WindowX11Context::Impl {
#ifdef TSE_X11_EVENT_METADATA
    SDL_SharedObject* library=nullptr;
    Display* display=nullptr;
    decltype(&XCloseDisplay) close=nullptr;
    decltype(&XSaveContext) save=nullptr;
    decltype(&XFindContext) find=nullptr;
    decltype(&XDeleteContext) erase=nullptr;
    template<class T> T function(const char* name) {
        const auto value=SDL_LoadFunction(library,name);checked(value,"X11 context function");
        return reinterpret_cast<T>(value);
    }
    void release() {
        if(display)close(display);
        if(library)SDL_UnloadObject(library);
    }
#endif
    std::optional<WindowX11ContextInfo> info;
    explicit Impl(PlatformVideo&) {
        mainThread();
#ifdef TSE_X11_EVENT_METADATA
        if(std::string_view(SDL_GetCurrentVideoDriver())!="x11")return;
        try {
            library=SDL_LoadObject("libX11.so.6");checked(library,"X11 context library");
            const auto open=function<decltype(&XOpenDisplay)>("XOpenDisplay");
            close=function<decltype(close)>("XCloseDisplay");
            save=function<decltype(save)>("XSaveContext");find=function<decltype(find)>("XFindContext");
            erase=function<decltype(erase)>("XDeleteContext");
            const auto unique=function<decltype(&XrmUniqueQuark)>("XrmUniqueQuark");
            const auto getVisual=function<decltype(&XGetVisualInfo)>("XGetVisualInfo");
            const auto visualId=function<decltype(&XVisualIDFromVisual)>("XVisualIDFromVisual");
            const auto free=function<decltype(&XFree)>("XFree");
            display=open(nullptr);if(!display)throw std::runtime_error("X11 context display unavailable");
            XVisualInfo selector{};selector.screen=DefaultScreen(display);
            selector.visualid=visualId(DefaultVisual(display,selector.screen));
            int count=0;auto* visuals=getVisual(display,VisualScreenMask|VisualIDMask,&selector,&count);
            if(!visuals||count!=1){if(visuals)free(visuals);throw std::runtime_error("X11 default visual unavailable");}
            const auto& v=*visuals;
            const WindowX11Visual visual{v.visual,uint64_t(v.visualid),v.screen,v.depth,v.c_class,
                uint64_t(v.red_mask),uint64_t(v.green_mask),uint64_t(v.blue_mask),v.colormap_size,v.bits_per_rgb};
            free(visuals);
            const auto context=unique();
            if(!context)throw std::runtime_error("X11 unique context unavailable");
            info=WindowX11ContextInfo{display,uint32_t(context),uint64_t(RootWindow(display,visual.screen)),visual};
        }catch(...){release();throw;}
#endif
    }
    ~Impl(){
#ifdef TSE_X11_EVENT_METADATA
        release();
#endif
    }
};
WindowX11Context::WindowX11Context(PlatformVideo& video):impl_(std::make_unique<Impl>(video)){}
WindowX11Context::~WindowX11Context()=default;
std::optional<WindowX11ContextInfo> WindowX11Context::info() const {mainThread();return impl_->info;}
int32_t WindowX11Context::save(uint64_t key,uint64_t value) {
    mainThread();if(!impl_->info)throw std::runtime_error("X11 context unavailable");
#ifdef TSE_X11_EVENT_METADATA
    return impl_->save(impl_->display,XID(key),XContext(impl_->info->context),reinterpret_cast<const char*>(value));
#else
    throw std::runtime_error("X11 context unavailable");
#endif
}
int32_t WindowX11Context::find(uint64_t key,uint64_t& value) const {
    mainThread();if(!impl_->info)throw std::runtime_error("X11 context unavailable");
#ifdef TSE_X11_EVENT_METADATA
    XPointer data=reinterpret_cast<char*>(value);
    const auto result=impl_->find(impl_->display,XID(key),XContext(impl_->info->context),&data);
    value=reinterpret_cast<uint64_t>(data);return result;
#else
    throw std::runtime_error("X11 context unavailable");
#endif
}
int32_t WindowX11Context::erase(uint64_t key) {
    mainThread();if(!impl_->info)throw std::runtime_error("X11 context unavailable");
#ifdef TSE_X11_EVENT_METADATA
    return impl_->erase(impl_->display,XID(key),XContext(impl_->info->context));
#else
    throw std::runtime_error("X11 context unavailable");
#endif
}
struct PlatformWindow::Impl {
    PlatformVideo video;
    SDL_Window* window=nullptr;
    Impl(const WindowSpec& spec) {
        if(spec.width<=0||spec.height<=0)throw std::invalid_argument("window dimensions must be positive");
        try {
            mainThread();
            SDL_WindowFlags flags=SDL_WINDOW_VULKAN;
            if(spec.hidden)flags|=SDL_WINDOW_HIDDEN;
            if(!spec.bordered)flags|=SDL_WINDOW_BORDERLESS;
            if(spec.resizable)flags|=SDL_WINDOW_RESIZABLE;
            if(spec.topmost)flags|=SDL_WINDOW_ALWAYS_ON_TOP;
            window=SDL_CreateWindow(spec.title.c_str(),spec.width,spec.height,flags);checked(window,"SDL window");
            if(spec.x||spec.y)checked(SDL_SetWindowPosition(window,spec.x.value_or(SDL_WINDOWPOS_UNDEFINED),
                                                           spec.y.value_or(SDL_WINDOWPOS_UNDEFINED)),"SDL window position");
        }catch(...) {if(window)SDL_DestroyWindow(window);throw;}
    }
    ~Impl(){SDL_DestroyWindow(window);}
};
PlatformWindow::PlatformWindow(const WindowSpec& spec):impl_(std::make_unique<Impl>(spec)){}
PlatformWindow::~PlatformWindow()=default;
void* PlatformWindow::handle() const{return impl_->window;}
std::optional<WindowX11Identity> PlatformWindow::nativeX11Identity()const {
    mainThread();
#ifdef TSE_X11_EVENT_METADATA
    if(std::string_view(SDL_GetCurrentVideoDriver())=="x11") {
        const auto properties=SDL_GetWindowProperties(impl_->window);
        const auto window=SDL_GetNumberProperty(properties,SDL_PROP_WINDOW_X11_WINDOW_NUMBER,0);
        const auto screen=SDL_GetNumberProperty(properties,SDL_PROP_WINDOW_X11_SCREEN_NUMBER,-1);
        auto* display=static_cast<Display*>(SDL_GetPointerProperty(properties,SDL_PROP_WINDOW_X11_DISPLAY_POINTER,nullptr));
        if(!window||!display||screen<0||screen>=ScreenCount(display))throw std::runtime_error("native X11 window identity unavailable");
        return WindowX11Identity{uint64_t(window),uint64_t(RootWindow(display,int(screen)))};
    }
#endif
    return {};
}
std::vector<const char*> PlatformWindow::instanceExtensions() const {return impl_->video.instanceExtensions();}

WindowRect PlatformWindow::rectangle() const {
    mainThread();WindowRect result{};
    checked(SDL_GetWindowPosition(impl_->window,&result.x,&result.y),"SDL window position");
    checked(SDL_GetWindowSize(impl_->window,&result.width,&result.height),"SDL window size");return result;
}
WindowBorders PlatformWindow::borders() const {
    mainThread();WindowBorders result{};
    checked(SDL_GetWindowBordersSize(impl_->window,&result.top,&result.left,&result.bottom,&result.right),"SDL window borders");return result;
}
WindowDisplay PlatformWindow::display() const {mainThread();return describeDisplay(SDL_GetDisplayForWindow(impl_->window));}

WindowState PlatformWindow::state() const {
    mainThread();const auto flags=SDL_GetWindowFlags(impl_->window);
    return {bool(flags&SDL_WINDOW_HIDDEN),bool(flags&SDL_WINDOW_MINIMIZED),bool(flags&SDL_WINDOW_MAXIMIZED),
            SDL_GetKeyboardFocus()==impl_->window,SDL_GetMouseFocus()==impl_->window,bool(flags&SDL_WINDOW_MOUSE_CAPTURE)};
}
void PlatformWindow::warpPointer(float x,float y) {mainThread();SDL_WarpMouseInWindow(impl_->window,x,y);}
void PlatformWindow::mouseRectangle(std::optional<WindowRect> rectangle) {
    mainThread();SDL_Rect r{};
    if(rectangle) {
        if(rectangle->width<=0||rectangle->height<=0)throw std::invalid_argument("empty mouse confinement rectangle");
        r={rectangle->x,rectangle->y,rectangle->width,rectangle->height};
    }
    checked(SDL_SetWindowMouseRect(impl_->window,rectangle?&r:nullptr),"SDL mouse confinement");
}
std::optional<WindowRect> PlatformWindow::mouseRectangle() const {
    mainThread();const auto* r=SDL_GetWindowMouseRect(impl_->window);
    if(!r)return std::nullopt;
    return WindowRect{r->x,r->y,r->w,r->h};
}
std::array<int,2> PlatformWindow::clientToScreen(int x,int y) const {
    const auto r=rectangle();return {coordinate(int64_t(r.x)+x),coordinate(int64_t(r.y)+y)};
}
std::array<int,2> PlatformWindow::screenToClient(int x,int y) const {
    const auto r=rectangle();return {coordinate(int64_t(x)-r.x),coordinate(int64_t(y)-r.y)};
}
void PlatformWindow::icon(std::span<const uint8_t> rgba,int width,int height,int pitch) {
    mainThread();
    if(width<=0||height<=0||pitch<=0||uint64_t(width)*4>uint64_t(pitch)||uint64_t(pitch)*height>rgba.size())
        throw std::invalid_argument("invalid RGBA window icon");
    // SDL_SetWindowIcon copies the surface; neither the asset bytes nor this view escape.
    auto* surface=SDL_CreateSurfaceFrom(width,height,SDL_PIXELFORMAT_RGBA32,const_cast<uint8_t*>(rgba.data()),pitch);
    checked(surface,"SDL icon surface");const bool ok=SDL_SetWindowIcon(impl_->window,surface);SDL_DestroySurface(surface);checked(ok,"SDL window icon");
}
void PlatformWindow::show(){mainThread();checked(SDL_ShowWindow(impl_->window),"SDL show");}
void PlatformWindow::hide(){mainThread();checked(SDL_HideWindow(impl_->window),"SDL hide");}
void PlatformWindow::minimize(){mainThread();checked(SDL_MinimizeWindow(impl_->window),"SDL minimize");}
void PlatformWindow::maximize(){mainThread();checked(SDL_MaximizeWindow(impl_->window),"SDL maximize");}
void PlatformWindow::restore(){mainThread();checked(SDL_RestoreWindow(impl_->window),"SDL restore");}
void PlatformWindow::focus(){mainThread();checked(SDL_RaiseWindow(impl_->window),"SDL focus");}
void PlatformWindow::topmost(bool on){mainThread();checked(SDL_SetWindowAlwaysOnTop(impl_->window,on),"SDL topmost");}
void PlatformWindow::position(int x,int y){mainThread();checked(SDL_SetWindowPosition(impl_->window,x,y),"SDL position");}
void PlatformWindow::size(int w,int h){mainThread();checked(SDL_SetWindowSize(impl_->window,w,h),"SDL size");}
std::optional<WindowEvent> PlatformWindow::pollEvent() {
    mainThread();NativePump scope;SDL_Event e;if(SDL_PollEvent(&e))return convert(e);return std::nullopt;
}
std::optional<WindowEvent> PlatformWindow::waitEvent(int timeoutMs) {
    mainThread();if(timeoutMs<0)throw std::invalid_argument("window wait requires bounded timeout");
    NativePump scope;SDL_Event e;if(SDL_WaitEventTimeout(&e,timeoutMs))return convert(e);return std::nullopt;
}
struct WindowPresenter::Impl {
    RenderDevice device;
    VkSurfaceKHR surface=VK_NULL_HANDLE;
    SDL_Renderer* screen=nullptr;
    SDL_Texture* frame=nullptr;
    uint64_t image=0;int width=0,height=0;
    Impl(PlatformWindow& window,const RenderDevice& dev,bool vsync):device(dev) {
        mainThread();
        try {
            checked(SDL_Vulkan_CreateSurface(static_cast<SDL_Window*>(window.handle()),static_cast<VkInstance>(dev.instance),nullptr,&surface),"SDL surface");
            const auto p=SDL_CreateProperties();checked(p,"SDL renderer properties");
            SDL_SetStringProperty(p,SDL_PROP_RENDERER_CREATE_NAME_STRING,"vulkan");
            SDL_SetPointerProperty(p,SDL_PROP_RENDERER_CREATE_WINDOW_POINTER,window.handle());
            SDL_SetPointerProperty(p,SDL_PROP_RENDERER_CREATE_VULKAN_INSTANCE_POINTER,dev.instance);
            SDL_SetNumberProperty(p,SDL_PROP_RENDERER_CREATE_VULKAN_SURFACE_NUMBER,static_cast<Sint64>(reinterpret_cast<uintptr_t>(surface)));
            SDL_SetPointerProperty(p,SDL_PROP_RENDERER_CREATE_VULKAN_PHYSICAL_DEVICE_POINTER,dev.physicalDevice);
            SDL_SetPointerProperty(p,SDL_PROP_RENDERER_CREATE_VULKAN_DEVICE_POINTER,dev.device);
            SDL_SetNumberProperty(p,SDL_PROP_RENDERER_CREATE_VULKAN_GRAPHICS_QUEUE_FAMILY_INDEX_NUMBER,dev.queueFamily);
            SDL_SetNumberProperty(p,SDL_PROP_RENDERER_CREATE_VULKAN_PRESENT_QUEUE_FAMILY_INDEX_NUMBER,dev.queueFamily);
            SDL_SetNumberProperty(p,SDL_PROP_RENDERER_CREATE_PRESENT_VSYNC_NUMBER,vsync?1:0);
            screen=SDL_CreateRendererWithProperties(p);SDL_DestroyProperties(p);checked(screen,"SDL Vulkan renderer");
        }catch(...) {release();throw;}
    }
    ~Impl(){release();}
    void release(){
        if(device.device)vkDeviceWaitIdle(static_cast<VkDevice>(device.device));
        if(frame)SDL_DestroyTexture(frame);
        if(screen)SDL_DestroyRenderer(screen);
        if(surface)SDL_Vulkan_DestroySurface(static_cast<VkInstance>(device.instance),surface,nullptr);
    }
};
WindowPresenter::WindowPresenter(PlatformWindow& window,const RenderDevice& device,bool vsync):impl_(std::make_unique<Impl>(window,device,vsync)){}
WindowPresenter::~WindowPresenter()=default;
void WindowPresenter::draw(uint64_t image,int width,int height) {
    mainThread();auto& p=*impl_;
    if(image && (image!=p.image || width!=p.width || height!=p.height)) {
        if(width<=0||height<=0)throw std::invalid_argument("presented image dimensions must be positive");
        // Resize/image replacement must not delete the wrapper while SDL commands still reference it.
        checked(SDL_FlushRenderer(p.screen),"SDL flush");
        if(vkDeviceWaitIdle(static_cast<VkDevice>(p.device.device))!=VK_SUCCESS)throw std::runtime_error("presenter device wait failed");
        if(p.frame)SDL_DestroyTexture(p.frame);p.frame=nullptr;p.image=0;
        const auto tp=SDL_CreateProperties();checked(tp,"SDL texture properties");
        SDL_SetNumberProperty(tp,SDL_PROP_TEXTURE_CREATE_VULKAN_TEXTURE_NUMBER,static_cast<Sint64>(image));
        SDL_SetNumberProperty(tp,SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER,SDL_PIXELFORMAT_RGBA32);
        SDL_SetNumberProperty(tp,SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER,width);
        SDL_SetNumberProperty(tp,SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER,height);
        p.frame=SDL_CreateTextureWithProperties(p.screen,tp);SDL_DestroyProperties(tp);checked(p.frame,"SDL frame texture");
        checked(SDL_SetTextureBlendMode(p.frame,SDL_BLENDMODE_NONE),"SDL frame blend");
        p.image=image;p.width=width;p.height=height;
    }
    if(p.frame)checked(SDL_RenderTexture(p.screen,p.frame,nullptr,nullptr),"SDL frame draw");
}
void* WindowPresenter::uiRenderer() const{return impl_->screen;}
void WindowPresenter::clear(std::array<uint8_t,3> rgb) {
    mainThread();checked(SDL_SetRenderDrawColor(impl_->screen,rgb[0],rgb[1],rgb[2],255),"SDL paint colour");
    checked(SDL_RenderClear(impl_->screen),"SDL window paint");
}
void WindowPresenter::present(){mainThread();checked(SDL_RenderPresent(impl_->screen),"SDL present");}
void paintWindow(PlatformWindow& window,const RenderDevice& device,std::array<uint8_t,3> rgb) {
    WindowPresenter painter(window,device,false);painter.clear(rgb);painter.present();
}
}
