// Actual platform window and same-device image presentation. GTA class/WndProc/Win32
// message adaptation remains in boot; these methods do not execute guest callbacks.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <array>
#include <string>
#include <vector>
#include <functional>

namespace tse {
struct RenderDevice;
struct WindowRect {int x,y,width,height;};
struct WindowBorders {int top,left,bottom,right;};
struct WindowDisplay {uint32_t id;WindowRect bounds,usable;float contentScale;};
struct WindowPointer {float x,y;uint32_t buttons;};
struct WindowState {bool hidden,minimized,maximized,keyboardFocus,mouseFocus,mouseCaptured;};
struct WindowSpec {
    std::string title;
    int width,height;
    std::optional<int> x,y;
    bool hidden=false,bordered=true,resizable=false,topmost=false;
};
enum class WindowEventKind {
    Other,Quit,Close,Moved,Resized,PixelSize,Shown,Hidden,Exposed,Minimized,Maximized,Restored,
    FocusGained,FocusLost,MouseEnter,MouseLeave,KeyDown,KeyUp,MouseMove,MouseDown,MouseUp,MouseWheel,Text,KeymapChanged
};
enum class WindowEventClock { X11ServerMilliseconds };
struct WindowClockSample {
    WindowEventClock clock;
    uint32_t timestampMs; // same wrapping domain as native event timestamps
};
struct WindowTimeSample {int64_t seconds,subseconds;};
// X11 packet state, before interpreting button edges as Win32 input. Button N
// occupies bit N-1; core packets know only1..5, XI2 may report more. Consumers
// must check knownButtons rather than treating an absent higher bit as released.
struct WindowPointerPacket {uint32_t modifiers,buttons,knownButtons;};
struct WindowX11Packet {
    uint64_t serial,window,root; // original Xlib serial and packet XIDs
    std::array<double,2> localPointer; // original client coordinates, before SDL float conversion
    uint32_t kind; // original XEvent type; GenericEvent retains its XI2 subtype separately
    std::optional<uint32_t> xInputType={};
    std::optional<uint32_t> detail={}; // native button detail; core motion/crossing have none
};
// Original platform packets are independent of SDL's reduced/synthetic window
// notifications. Only fields selected by payload are valid; no timestamp is
// assigned to X11 lifecycle events, which do not carry one.
enum class WindowX11Payload { Unsupported,Key,Button,Motion,Crossing,Focus,Exposure,Map,Configure,Property };
struct WindowX11Event {
    WindowX11Payload payload=WindowX11Payload::Unsupported;
    uint32_t type=0;
    uint64_t serial=0,window=0,event=0,root=0,child=0;
    bool sent=false;
    std::optional<uint64_t> time;
    std::array<int32_t,4> geometry{}; // local x,y,width,height
    std::array<int32_t,2> rootPointer{};
    uint32_t state=0,detail=0,mode=0;
    int32_t count=0,border=0;
    bool sameScreen=false,focus=false,overrideRedirect=false;
    uint32_t extension=0,subtype=0; // GenericEvent header; payload remains unsupported
    uint64_t atom=0; // Property: actual native atom; state/time are from the same packet
};
struct WindowX11Identity {uint64_t window,root;};
// Named XVisualInfo fields from the owner's actual X11 connection. The visual
// pointer is borrowed until that connection closes; it is not a guest handle.
struct WindowX11Visual {
    void* visual;
    uint64_t id;
    int32_t screen,depth,visualClass;
    uint64_t redMask,greenMask,blueMask;
    int32_t colormapSize,bitsPerRgb;
};
struct WindowX11ContextInfo {
    void* display; // owned physical connection, borrowed by driver services
    uint32_t context; // actual XrmUniqueQuark, not a generated guest identifier
    uint64_t root;
    WindowX11Visual visual;
};
struct WindowNativeEvent {
    WindowEventClock clock;
    uint32_t timestampMs; // original native clock, wraps; not SDL ticks or a frame clock
    std::array<int32_t,2> globalPointer; // position carried by this native event
    std::optional<WindowPointerPacket> pointer={}; // same packet; never a later SDL state query
    std::optional<WindowX11Packet> x11={}; // correlated original pointer packet, not a current window query
};
struct WindowEvent {
    WindowEventKind kind=WindowEventKind::Other;
    uint32_t platformType=0;
    uint64_t timestampNs=0; // SDL event clock; some backends stamp during OS queue processing
    void* window=nullptr; // actual SDL window, not a guest HWND or fabricated handle
    int32_t a=0,b=0,c=0,d=0;
    float x=0,y=0;
    std::string text;
    // Present only when the backend captured and correlated the original event.
    // X11 keys, mouse enters and correlated absolute pointer events carry time/root coordinates;
    // focus, raw relative motion and synthetic SDL events do not. An absent value
    // must not become a later cursor query. Fractional root pixels remain unavailable.
    std::optional<WindowNativeEvent> native;
};
// Construct on the application's UI thread. Native boot workers invoke synchronous
// requests while retaining their guest turn; the UI pumps without taking guest locks
// or executing guest callbacks. Caller stops/joins workers before destroying this.
class PlatformExecutor {
public:
    PlatformExecutor();
    ~PlatformExecutor();
    PlatformExecutor(const PlatformExecutor&)=delete;
    PlatformExecutor& operator=(const PlatformExecutor&)=delete;
    // Captured result storage is safe to read when this returns; operation exceptions
    // propagate to the requesting worker. Owner-thread calls execute immediately.
    void invoke(std::function<void()> operation);
    // Execute one queued request on the owner thread; false on timeout or closure.
    // Does not consume SDL events or dispatch a guest WndProc.
    bool pump(int timeoutMs=0);
    // Reject new requests and wake pending callers with an exception. An operation
    // already executing completes normally. May be called from any thread.
    void close();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
// Video/display service can precede native window creation: obtain Vulkan instance
// extensions and display geometry before GTA's device/window workers run.
class PlatformVideo {
public:
    PlatformVideo();
    ~PlatformVideo();
    PlatformVideo(const PlatformVideo&)=delete;
    PlatformVideo& operator=(const PlatformVideo&)=delete;
    std::vector<const char*> instanceExtensions() const;
    std::vector<WindowDisplay> displays() const;
    // UI-thread device/window state refresh; retains all SDL events for the caller's queue bridge.
    void pumpEvents();
    // Actual server timestamp, available before a window exists. UI-thread only;
    // unsupported backends return no value, never an SDL/frame-clock substitute.
    std::optional<WindowClockSample> nativeClock() const;
    // WinMM/GetTickCount domain of this Wine reference: Linux monotonic RAW,
    // wrapping milliseconds. Distinct from X11 event time; unavailable elsewhere.
    std::optional<uint32_t> nativeUptime() const;
    // Installed OS clock leaves used by boot's retained shared-time writer.
    // wallTime subseconds are microseconds; monotonicTime uses nanoseconds.
    // These query actual clocks and do not pump input or refresh the guest cache.
    // Unsupported hosts return unavailable; raw failure permits the native fallback.
    std::optional<WindowTimeSample> wallTime() const;
    std::optional<WindowTimeSample> monotonicTime(bool raw) const;
    void* defaultCursor() const; // borrowed actual SDL cursor, valid while video remains initialized
    void setCursor(void* cursor);
    bool cursorVisible() const;
    void cursorVisible(bool visible);
    void captureMouse(bool captured);
    void* keyboardFocus() const;
    void* mouseFocus() const;
    bool keyDown(uint32_t scancode) const; // SDL/USB scancode; native virtual-key conversion stays boot-owned
    uint32_t keycode(uint32_t scancode,uint16_t modifiers=0,bool keyEvent=false) const;
    WindowPointer pointer(bool global) const; // window-relative to mouse-focus window when global=false
    void warpGlobal(float x,float y);
};
// Opt-in UI owner, created before the native boot window. Captures original
// Xlib packets even when SDL emits no corresponding event, retaining SDL's
// queue and its existing input provenance. Unsupported backends report absence.
// One owner at a time; video outlives it. Overflow fails rather than losing input.
class WindowNativeEvents {
public:
    explicit WindowNativeEvents(PlatformVideo&);
    ~WindowNativeEvents();
    WindowNativeEvents(const WindowNativeEvents&)=delete;
    WindowNativeEvents& operator=(const WindowNativeEvents&)=delete;
    bool available() const;
    std::optional<WindowX11Event> poll();
    std::optional<WindowX11Event> wait(uint32_t timeoutMs); // bounded0..50, never consumes SDL events
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
// UI-only Xlib context owner, available before window creation. The caller uses
// PlatformExecutor to marshal guest-worker requests and retains this owner for
// the whole driver-record lifetime. Closing the display releases its context
// associations; saved values are borrowed and are never freed by this owner.
// Unsupported backends report absence; context operations then fail explicitly.
class WindowX11Context {
public:
    explicit WindowX11Context(PlatformVideo&);
    ~WindowX11Context();
    WindowX11Context(const WindowX11Context&)=delete;
    WindowX11Context& operator=(const WindowX11Context&)=delete;
    std::optional<WindowX11ContextInfo> info() const;
    // Preserve the native XSave/Find/DeleteContext status and find output,
    // including replacement, absent keys, and zero-valued stored pointers.
    int32_t save(uint64_t key,uint64_t value);
    int32_t find(uint64_t key,uint64_t& value) const;
    int32_t erase(uint64_t key);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
class PlatformWindow {
public:
    explicit PlatformWindow(const WindowSpec&);
    ~PlatformWindow();
    PlatformWindow(const PlatformWindow&)=delete;
    PlatformWindow& operator=(const PlatformWindow&)=delete;
    void* handle() const;
    std::optional<WindowX11Identity> nativeX11Identity() const;
    std::vector<const char*> instanceExtensions() const;
    WindowRect rectangle() const;
    WindowBorders borders() const; // requires an existing window; unavailable border metrics fail
    WindowDisplay display() const;
    WindowState state() const;
    void warpPointer(float x,float y);
    // Confines motion while this window has mouse focus; nullopt releases it.
    // Client-coordinate conversion and native ClipCursor state remain boot-owned.
    void mouseRectangle(std::optional<WindowRect>);
    std::optional<WindowRect> mouseRectangle() const;
    // SDL window-coordinate units, relative to its top-level client origin.
    std::array<int,2> clientToScreen(int x,int y) const;
    std::array<int,2> screenToClient(int x,int y) const;
    // Decoded installed asset supplied by caller; SDL retains its own copy.
    void icon(std::span<const uint8_t> rgba,int width,int height,int pitch);
    void show();void hide();void minimize();void maximize();void restore();void focus();
    void topmost(bool);
    void position(int x,int y);
    void size(int width,int height);
    // SDL's event stream, without interpreting it as Win32 messages. Key fields are
    // a=SDL keycode,b=USB scancode,c=modifiers,d=repeat; mouse fields retain SDL values.
    static std::optional<WindowEvent> pollEvent();
    static std::optional<WindowEvent> waitEvent(int timeoutMs);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
class WindowPresenter {
public:
    // Window and renderer device must outlive this presenter. Uses the renderer's
    // queue0; callers must serialize submissions. No image readback/upload occurs.
    WindowPresenter(PlatformWindow&,const RenderDevice&,bool vsync=true);
    ~WindowPresenter();
    WindowPresenter(const WindowPresenter&)=delete;
    WindowPresenter& operator=(const WindowPresenter&)=delete;
    // Rewraps on image/size changes after completing prior presentation. Null image
    // draws the retained frame (e.g. while the suit menu pauses simulation).
    void draw(uint64_t image=0,int width=0,int height=0);
    void clear(std::array<uint8_t,3> rgb); // actual colour fill before present; leaves the retained frame intact
    void* uiRenderer() const; // SDL_Renderer for existing suit-menu drawing only
    void present();
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
// UI-only one-shot brush paint on an actual Vulkan window/device. Completes GPU
// work and releases its presenter before returning; caller retains both owners.
// A window with an existing presenter uses that owner's clear/present instead.
void paintWindow(PlatformWindow&,const RenderDevice&,std::array<uint8_t,3> rgb);
}
