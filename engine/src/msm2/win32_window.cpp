// Windows of the MSM2 program platform (user32/win32u/gdi32 objects), following Wine (ValveSoftware/wine
// proton_10.0: dlls/user32, dlls/win32u) under gamescope as the shipped game ran (Proton's winex11 sees the
// "steamcompmgr" window manager): window classes, cursors and icons from resources, stock GDI objects, window rects.
// Handles of user objects (cursors, icons, menus) and GDI stock objects are this platform's own numbers: Wine's come
// from the session's shared handle tables, so their values there depend on the session.
#include "win32.h"
#include "win32_resources.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <cstdlib>
#include <cstring>
#include <functional>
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
std::u16string WideAt(uint64_t p) {std::u16string s;for(char16_t ch;(ch=Rd<char16_t>(p))!=0;p+=2)s+=ch;return s;}
std::string Hex(uint64_t v) {char b[32];std::snprintf(b,sizeof b,"%#llx",(unsigned long long)v);return b;}

std::once_flag videoOnce;
void Video() {std::call_once(videoOnce,[]{if(!SDL_InitSubSystem(SDL_INIT_VIDEO))Stop(std::string("SDL video: ")+SDL_GetError());});}
std::mutex mutex;
uint64_t nextUser=0x10020;  // user object handles (cursors/icons/menus)
uint64_t NewUserHandle() {return nextUser+=2;}

// ---- cursors and icons (user32 cursoricon.c CURSORICON_Load over resources) ----
struct Icon {bool cursor;std::string module;uint16_t resId;int width,height;};
std::map<uint64_t,Icon> icons;
std::map<std::pair<std::string,uint16_t>,uint64_t> sharedIcons;  // NtUserFindExistingCursorIcon: module, resource
struct Module {std::string name;ResourceImage resources;};
Module ModuleOf(Win32Call& c,uint64_t instance) {
    if(!instance)return {"user32.dll",WineDllResources("user32.dll")};  // OEM cursors/icons: user32's own
    if(instance==c.win.moduleBase())return {"spider-man2.exe",ProgramResources(c)};
    Stop("resources of module "+Hex(instance));
}
int SystemMetric(int index) {
    switch(index) {
    case 11: case 12: return 32;  // SM_CXICON/SM_CYICON: map_to_dpi(32, system dpi 96)
    case 13: case 14: return 32;  // SM_CXCURSOR/SM_CYCURSOR
    }
    Stop("system metric "+std::to_string(index));
}
// CURSORICON_FindBestIcon/FindBestCursor over a group directory (CURSORICONDIR: 6 bytes, 14-byte entries).
int BestEntry(const ResourceImage& r,uint32_t dir,uint32_t size,bool cursor,int width,int height,int depth,uint32_t flags) {
    const uint16_t count=ResourceAt<uint16_t>(r,dir+4);
    auto entry=[&](int n,int& cx,int& cy,int& bits) {
        if(count<=n||6+14*(n+1)>int(size))return false;
        const uint32_t e=dir+6+14*uint32_t(n);
        if(cursor) {cx=ResourceAt<uint16_t>(r,e);cy=ResourceAt<uint16_t>(r,e+2);if(cy==cx*2)cy/=2;}
        else {cx=ResourceAt<uint8_t>(r,e);cy=ResourceAt<uint8_t>(r,e+1);if(!cx&&!cy)cx=cy=256;}
        bits=ResourceAt<uint16_t>(r,e+6);
        return true;
    };
    int cx,cy,bits,best=-1;
    if(flags&0x40) {  // LR_DEFAULTSIZE
        if(!width)width=SystemMetric(cursor?13:11);
        if(!height)height=SystemMetric(cursor?14:12);
    } else if(!width&&!height) {
        if(cursor) {if(!entry(0,width,height,bits))return -1;return 0;}
        Stop("an icon at its first entry's size");
    }
    if(!cursor) {
        uint32_t total=0xffffffffu,colors=0xffffffffu,dx=0,dy=0;
        for(int i=0;total&&entry(i,cx,cy,bits);++i) {
            const uint32_t tx=uint32_t(std::abs(width-cx)),ty=uint32_t(std::abs(height-cy));
            if(total>tx+ty) {dx=tx;dy=ty;total=dx+dy;}
        }
        for(int i=0;entry(i,cx,cy,bits);++i)
            if(uint32_t(std::abs(width-cx))==dx&&uint32_t(std::abs(height-cy))==dy) {
                const uint32_t d=uint32_t(std::abs(depth-bits));
                if(colors>d) {best=i;colors=d;}
            }
        return best;
    }
    if(flags&0x1)Stop("a monochrome cursor");  // LR_MONOCHROME
    int mw=0,mh=0,mb=0;
    for(int i=0;entry(i,cx,cy,bits);++i) {
        if(cx>width||cy>height)continue;
        if(cx<mw||cy<mh)continue;
        if(cx==mw&&cy==mh&&bits<=mb)continue;
        best=i;mw=cx;mh=cy;mb=bits;
    }
    if(best!=-1)return best;
    mw=mh=255;
    for(int i=0;entry(i,cx,cy,bits);++i) {
        if(cx>mw||cy>mh)continue;
        if(cx==mw&&cy==mh&&bits<=mb)continue;
        best=i;mw=cx;mh=cy;mb=bits;
    }
    return best==-1?0:best;
}
uint64_t LoadCursorIcon(Win32Call& c,uint64_t instance,uint64_t name,bool cursor,int width,int height,uint32_t flags) {
    if(name>>16)Stop("a cursor/icon by name");
    if(flags&0x10)Stop("LoadImage from a file");  // LR_LOADFROMFILE
    Module m=ModuleOf(c,instance);
    if(!instance)instance=1;  // user32_module: not a 16-bit instance, so LR_SHARED stays
    if(instance>>16==0)flags&=~0x8000u;  // LR_SHARED
    uint32_t dirEntry;
    if(FindResourceEntry(m.resources,cursor?12:14,uint16_t(name),0,dirEntry))Stop("an animated or missing cursor/icon "+std::to_string(name));
    const uint32_t dir=ResourceAt<uint32_t>(m.resources,dirEntry),size=ResourceAt<uint32_t>(m.resources,dirEntry+4);
    const int n=BestEntry(m.resources,dir,size,cursor,width,height,32,flags);  // depth: the display's 32 bpp
    if(n<0)return 0;
    const uint16_t resId=ResourceAt<uint16_t>(m.resources,dir+6+14*uint32_t(n)+12);
    uint32_t imageEntry;
    if(FindResourceEntry(m.resources,cursor?1:3,resId,0,imageEntry))return 0;
    std::lock_guard<std::mutex> lock(mutex);
    if(flags&0x8000) {
        auto it=sharedIcons.find({m.name,resId});
        if(it!=sharedIcons.end())return it->second;
    }
    const uint64_t h=NewUserHandle();
    icons[h]=Icon{cursor,m.name,resId,width,height};
    if(flags&0x8000)sharedIcons[{m.name,resId}]=h;
    return h;
}

// ---- window classes (user32 class.c RegisterClassExW -> NtUserRegisterClassExWOW) ----
struct WndClass {
    std::u16string name;uint16_t atom;uint32_t style;uint64_t proc,instance,icon,cursor,brush,menu,iconSmall;
    int32_t clsExtra,wndExtra;
};
std::map<std::u16string,WndClass> classes;  // by upper-cased name
std::u16string Upper(std::u16string s) {for(char16_t& ch:s)if(ch>=u'a'&&ch<=u'z')ch=char16_t(ch-32);return s;}

// ---- menus (win32u menu.c): menu objects with their items. The system menu (get_sys_menu) is a menu with one
// popup item, the popup being user32's SYSMENU template (copy_sys_popup: LoadMenuW(user32, "SYSMENU") in the
// user's language, with the close/restore/maximize/minimize bitmaps and SC_CLOSE the default item). ----
struct MenuItem {uint32_t type=0,state=0,id=0;uint64_t subMenu=0,bitmap=0;std::u16string text;bool hasText=false;};
struct Menu {uint32_t flags=0,style=0;std::vector<MenuItem> items;};
std::map<uint64_t,Menu> menus;
// user32 MENU_ParseResource over a MENU template (no popups in SYSMENU): AppendMenuW(flags, id, text or NULL),
// an item with no flags, id or text being a separator.
std::vector<MenuItem> SysMenuTemplate() {
    const ResourceImage& r=WineDllResources("user32.dll");
    uint32_t entry;
    if(FindResourceEntry(r,4,u"SYSMENU",0,entry))Stop("user32's SYSMENU resource");
    uint32_t p=ResourceAt<uint32_t>(r,entry)+4;  // past the MENUITEMTEMPLATEHEADER (version 0, offset 0)
    std::vector<MenuItem> items;
    for(;;) {
        const uint16_t flags=ResourceAt<uint16_t>(r,p);p+=2;
        if(flags&0x10)Stop("a popup in user32's SYSMENU");
        MenuItem item;item.id=ResourceAt<uint16_t>(r,p);p+=2;
        for(char16_t ch;(ch=ResourceAt<char16_t>(r,p))!=0;p+=2)item.text+=ch;
        p+=2;
        uint32_t f=flags&~0x80u;  // MF_END
        if(!item.id&&!f&&item.text.empty())f=0x800;  // MF_SEPARATOR
        item.hasText=!item.text.empty();
        // AppendMenuW -> insert_menu_item + set_menu_item_info from the MF_* flags (MF_STRING/MF_SEPARATOR)
        item.type=f&0x800;item.state=f&(0x3|0x8|0x80|0x1000);
        if(!item.hasText&&!(item.type&0x100))item.type|=0x800;
        items.push_back(item);
        if(flags&0x80)break;
    }
    return items;
}
uint64_t SystemMenu() {  // get_sys_menu(hwnd, 0): under mutex
    const uint64_t popup=NewUserHandle();
    Menu p;p.flags=0x2000|0x10;p.style=0x04000000;  // MF_SYSMENU | MF_POPUP; MNS_CHECKORBMP
    p.items=SysMenuTemplate();
    for(MenuItem& i:p.items) {  // HBMMENU_POPUP_CLOSE 8, _RESTORE 9, _MAXIMIZE 10, _MINIMIZE 11; SC_CLOSE default
        if(i.id==0xF060) {i.bitmap=8;i.state|=0x1000;}
        if(i.id==0xF120)i.bitmap=9;
        if(i.id==0xF030)i.bitmap=10;
        if(i.id==0xF020)i.bitmap=11;
    }
    menus[popup]=p;
    const uint64_t handle=NewUserHandle();
    Menu m;m.flags=0x2000;
    MenuItem item;item.type=0x2000|0x10;item.id=uint32_t(popup);item.subMenu=popup;
    m.items.push_back(item);
    menus[handle]=m;
    return handle;
}

// ---- windows (win32u window.c NtUserCreateWindowEx, defwnd.c default_window_proc) ----
// A top-level window's HWND is its SDL_Window* (the D3D12/DXGI provider's convention: DXVK native's SDL WSI); the
// SDL window is made hidden when the HWND is (Wine's X11 driver makes its X window later; that is not visible to
// the program). Windows without an SDL window (the default IME window) get user handles.
constexpr uint32_t WS_POPUP=0x80000000u,WS_CHILD=0x40000000u,WS_VISIBLE=0x10000000u,WS_CLIPSIBLINGS=0x04000000u,
    WS_CAPTION=0x00C00000u,WS_DLGFRAME=0x00400000u,WS_THICKFRAME=0x00040000u,WS_SYSMENU=0x00080000u,
    WS_HSCROLL=0x00100000u,WS_VSCROLL=0x00200000u,WS_MINIMIZE=0x20000000u,WS_MAXIMIZE=0x01000000u,WS_DISABLED=0x08000000u;
constexpr uint32_t WS_EX_DLGMODALFRAME=0x1,WS_EX_TOOLWINDOW=0x80,WS_EX_WINDOWEDGE=0x100,WS_EX_STATICEDGE=0x20000,
    WS_EX_MDICHILD=0x40;
struct Rect {int32_t left=0,top=0,right=0,bottom=0;};
struct Window {
    uint64_t hwnd=0;SDL_Window* sdl=nullptr;
    std::u16string cls;uint64_t proc=0,instance=0,userdata=0,id=0,sysMenu=0;
    uint32_t style=0,exStyle=0,tid=0;
    Rect window,client,normal;
    std::u16string text;bool textSet=false;
    bool needSize=false,hasIme=false,ncActivated=false,activating=false,linked=false;
    uint32_t update=0;  // server update flags: kNeedsErase, kNeedsNcPaint, kNeedsPaint
    uint64_t owner=0;
    std::vector<uint8_t> extra;
};
constexpr uint32_t kNeedsErase=1,kNeedsNcPaint=2,kNeedsPaint=4;
constexpr uint32_t WS_EX_TOPMOST=0x8;
// The desktop's top-level windows in z-order (topmost first): the program's (Wine's list also holds the session's
// other processes' windows; under the Proton session the game runs in, none that the program enumerates).
std::vector<uint64_t> zorder;
uint64_t foreground=0;
struct ThreadInput {uint64_t active=0,focus=0,cursor=0;int32_t cursorCount=0;};
std::map<uint32_t,ThreadInput> inputs;  // per thread (no AttachThreadInput)
std::map<uint64_t,Window> windows;
struct ThreadIme {uint32_t windows=0;uint64_t defaultHwnd=0;};
std::map<uint32_t,ThreadIme> threadIme;
Window& WindowOf(uint64_t hwnd) {  // under mutex
    auto it=windows.find(hwnd);
    if(it==windows.end())Stop("window "+Hex(hwnd)+" is not a window of the program");
    return it->second;
}
// send_message to a window of the calling thread: its procedure, called with the lock released. The IME windows'
// procedures are imm32's (__wine_ime_wnd_proc) and the builtin IME's: the messages the platform sends them are
// emulated in SendIme.
uint64_t SendIme(Win32Call& c,uint64_t hwnd,uint32_t msg,uint64_t wp,uint64_t lp);
uint64_t SendOther(Win32Call& c,uint32_t tid,uint64_t hwnd,uint32_t msg,uint64_t wp,uint64_t lp);
uint64_t Send(Win32Call& c,uint64_t hwnd,uint32_t msg,uint64_t wp,uint64_t lp) {
    uint64_t proc;uint32_t tid;
    {std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);proc=w.proc;tid=w.tid;}
    if(tid!=c.win.threadId())return SendOther(c,tid,hwnd,msg,wp,lp);
    if(!proc)return SendIme(c,hwnd,msg,wp,lp);
    return c.win.callback(c.entryRsp,proc,{hwnd,msg,wp,lp});
}
// Proton's gamescope hack in adjust_window_rect / handle_nc_calc_size: undecorated unless a popup tool window.
bool Undecorated(uint32_t style,uint32_t ex) {return !((style&WS_POPUP)&&(ex&WS_EX_TOOLWINDOW));}
// The server's link_window for top-level windows: after = 0 HWND_TOP (below the topmost ones unless topmost),
// 1 HWND_BOTTOM, ~0 HWND_TOPMOST (sets WS_EX_TOPMOST), ~1 HWND_NOTOPMOST (clears it), or a window. Under mutex.
void Link(uint64_t hwnd,uint64_t after) {
    Window& w=WindowOf(hwnd);
    for(size_t i=0;i<zorder.size();++i)if(zorder[i]==hwnd) {zorder.erase(zorder.begin()+long(i));break;}
    auto topmost=[](uint64_t h){return (WindowOf(h).exStyle&WS_EX_TOPMOST)!=0;};
    if(after==~0ull) {w.exStyle|=WS_EX_TOPMOST;zorder.insert(zorder.begin(),hwnd);return;}
    if(after==~1ull) {w.exStyle&=~WS_EX_TOPMOST;after=0;}
    if(after==0) {
        size_t i=0;
        if(!(w.exStyle&WS_EX_TOPMOST))while(i<zorder.size()&&topmost(zorder[i]))++i;
        zorder.insert(zorder.begin()+long(i),hwnd);return;
    }
    if(after==1) {
        if(w.exStyle&WS_EX_TOPMOST)Stop("a topmost window to the bottom");
        zorder.push_back(hwnd);return;
    }
    Stop("a window placed after another window");
}
// make_rect_onscreen against the work area of the monitor nearest the rect (SDL's usable bounds).
void MakeRectOnscreen(Rect& r) {
    SDL_Rect sr{r.left,r.top,std::max(1,r.right-r.left),std::max(1,r.bottom-r.top)};
    SDL_DisplayID id=SDL_GetDisplayForRect(&sr);
    SDL_Rect b;if(!id||!SDL_GetDisplayUsableBounds(id,&b))Stop(std::string("SDL work area: ")+SDL_GetError());
    const Rect work{b.x,b.y,b.x+b.w,b.y+b.h};
    if(r.right<=work.left) {r.right+=work.left-r.left;r.left=work.left;}
    else if(r.left>=work.right) {r.left+=work.right-r.right;r.right=work.right;}
    if(r.bottom<=work.top) {r.bottom+=work.top-r.top;r.top=work.top;}
    else if(r.top>=work.bottom) {r.top+=work.bottom-r.bottom;r.bottom=work.bottom;}
}
uint64_t FirstInZorder() {return zorder.empty()?0:zorder.front();}
Rect ClientRect(uint64_t hwnd) {std::lock_guard<std::mutex> lock(mutex);return WindowOf(hwnd).client;}
uint64_t MakeLong(int32_t lo,int32_t hi) {return uint64_t(uint32_t(uint16_t(lo))|uint32_t(uint16_t(hi))<<16);}

constexpr uint32_t SWP_NOSIZE=1,SWP_NOMOVE=2,SWP_NOZORDER=4,SWP_NOREDRAW=8,SWP_NOACTIVATE=0x10,SWP_FRAMECHANGED=0x20,
    SWP_SHOWWINDOW=0x40,SWP_HIDEWINDOW=0x80,SWP_NOSENDCHANGING=0x400,SWP_NOCLIENTSIZE=0x800,
    SWP_NOCLIENTMOVE=0x1000,SWP_DEFERERASE=0x2000,SWP_ASYNCWINDOWPOS=0x4000,SWP_STATECHANGED=0x8000;
constexpr uint32_t SWP_AGG_NOGEOMETRYCHANGE=SWP_NOSIZE|SWP_NOMOVE|SWP_NOCLIENTSIZE|SWP_NOCLIENTMOVE,
    SWP_AGG_NOPOSCHANGE=SWP_AGG_NOGEOMETRYCHANGE|SWP_NOZORDER,
    SWP_AGG_STATUSFLAGS=SWP_AGG_NOPOSCHANGE|SWP_FRAMECHANGED|SWP_HIDEWINDOW|SWP_SHOWWINDOW,
    SWP_AGG_NOCLIENTCHANGE=SWP_NOCLIENTSIZE|SWP_NOCLIENTMOVE;
struct WindowPos {uint64_t hwnd,after;int32_t x,y,cx,cy;uint32_t flags,pad;};
static_assert(sizeof(WindowPos)==40);

bool SetActive(Win32Call& c,uint64_t hwnd,bool mouse,bool focus);
bool SetForeground(Win32Call& c,uint64_t hwnd,bool mouse);
uint64_t SetFocusImpl(Win32Call& c,uint64_t hwnd);
void EraseNow(Win32Call& c,uint64_t hwnd);
// ---- message queues (win32u message.c / the server's queue.c) ----
// Each thread's queue: messages sent from other threads (handled inside GetMessage/PeekMessage and while sending),
// posted messages in order, the quit flag. WM_PAINT is generated for a window of the thread with an update region
// when nothing else is pending. Hardware input and driver events (X11 focus/configure) are not delivered yet.
struct Msg {uint64_t hwnd;uint32_t message;uint64_t wp,lp;uint32_t time;int32_t x,y;};
struct Sent {uint64_t hwnd;uint32_t message;uint64_t wp,lp;uint64_t result=0;bool done=false;};
struct Queue {std::deque<Msg> posted;std::deque<Sent*> sent;bool quit=false;uint64_t quitCode=0;};
std::map<uint32_t,Queue> queues;
std::condition_variable queueChanged;
Queue& QueueOf(uint32_t tid) {return queues[tid];}  // under mutex
void CursorPos(int32_t& x,int32_t& y) {float fx,fy;SDL_GetGlobalMouseState(&fx,&fy);x=int32_t(fx);y=int32_t(fy);}
uint64_t Send(Win32Call& c,uint64_t hwnd,uint32_t msg,uint64_t wp,uint64_t lp);
// The sent messages waiting for this thread, each answered by the window's procedure (Wine's
// process_sent_messages).
void ProcessSent(Win32Call& c) {
    for(;;) {
        Sent* s;
        {std::lock_guard<std::mutex> lock(mutex);Queue& q=QueueOf(c.win.threadId());if(q.sent.empty())return;s=q.sent.front();q.sent.pop_front();}
        const uint64_t r=Send(c,s->hwnd,s->message,s->wp,s->lp);
        {std::lock_guard<std::mutex> lock(mutex);s->result=r;s->done=true;}
        queueChanged.notify_all();
    }
}
// send_message to another thread's window: queued to its thread, which answers it in its message loop; this thread
// keeps answering messages sent to it meanwhile.
uint64_t SendOther(Win32Call& c,uint32_t tid,uint64_t hwnd,uint32_t msg,uint64_t wp,uint64_t lp) {
    Sent s{hwnd,msg,wp,lp};
    {std::lock_guard<std::mutex> lock(mutex);QueueOf(tid).sent.push_back(&s);}
    queueChanged.notify_all();
    for(;;) {
        ProcessSent(c);
        std::unique_lock<std::mutex> lock(mutex);
        if(s.done)return s.result;
        queueChanged.wait(lock,[&]{return s.done||!QueueOf(c.win.threadId()).sent.empty();});
        if(s.done)return s.result;
    }
}
bool InFilter(uint32_t m,uint32_t first,uint32_t last) {return (!first&&!last)||(m>=first&&m<=last);}
// The server's get_message order for this thread: sent (processed), posted (filtered), quit, WM_PAINT. Fills msg;
// removes it when asked. False when nothing is pending.
bool PeekOne(Win32Call& c,uint64_t hwnd,uint32_t first,uint32_t last,bool remove,Msg& out) {
    ProcessSent(c);
    std::lock_guard<std::mutex> lock(mutex);
    Queue& q=QueueOf(c.win.threadId());
    for(auto it=q.posted.begin();it!=q.posted.end();++it) {
        if(hwnd&&it->hwnd!=hwnd)continue;
        if(!InFilter(it->message,first,last))continue;
        out=*it;
        if(remove)q.posted.erase(it);
        return true;
    }
    if(q.quit&&InFilter(0x12,first,last)) {
        out=Msg{0,0x12,q.quitCode,0,0,0,0};
        if(remove)q.quit=false;
        return true;
    }
    if(InFilter(0x0F,first,last))
        for(uint64_t h:zorder) {
            Window& w=WindowOf(h);
            if(w.tid!=c.win.threadId()||!(w.update&kNeedsPaint)||!(w.style&WS_VISIBLE))continue;
            if(hwnd&&h!=hwnd)continue;
            out=Msg{h,0x0F,0,0,0,0,0};
            return true;
        }
    return false;
}
void WriteMsg(Win32Call& c,uint64_t p,const Msg& m) {
    Wr<uint64_t>(p,m.hwnd);Wr<uint32_t>(p+8,m.message);Wr<uint32_t>(p+12,0);Wr<uint64_t>(p+16,m.wp);Wr<uint64_t>(p+24,m.lp);
    uint32_t time=m.time;int32_t x=m.x,y=m.y;
    if(m.message==0x0F||m.message==0x12) {time=uint32_t(c.win.performanceCounter()/10000);CursorPos(x,y);}
    Wr<uint32_t>(p+32,time);Wr<int32_t>(p+36,x);Wr<int32_t>(p+40,y);Wr<uint32_t>(p+44,0);
}
bool Post(Win32Call& c,uint32_t tid,uint64_t hwnd,uint32_t message,uint64_t wp,uint64_t lp) {
    int32_t x,y;CursorPos(x,y);
    {std::lock_guard<std::mutex> lock(mutex);QueueOf(tid).posted.push_back(Msg{hwnd,message,wp,lp,uint32_t(c.win.performanceCounter()/10000),x,y});}
    queueChanged.notify_all();
    return true;
}

// win32u set_window_pos for a top-level window of the calling thread.
bool SetWindowPosImpl(Win32Call& c,WindowPos& wp) {
    const uint32_t orig=wp.flags;
    const uint64_t hwnd=wp.hwnd;
    if(!(wp.flags&SWP_NOZORDER)) {
        if(wp.after==0xffff)wp.after=~0ull;else if(wp.after==0xfffe)wp.after=~1ull;
        if(wp.after!=~0ull&&wp.after!=~1ull&&wp.after!=0&&wp.after!=1)Stop("SetWindowPos after a window");
    }
    if(!(wp.flags&SWP_NOMOVE)) {wp.x=std::clamp(wp.x,-32768,32767);wp.y=std::clamp(wp.y,-32768,32767);}
    if(!(wp.flags&SWP_NOSIZE)) {wp.cx=std::clamp(wp.cx,0,32767);wp.cy=std::clamp(wp.cy,0,32767);}
    // calc_winpos
    if(!(wp.flags&SWP_NOSENDCHANGING)&&!((wp.flags&SWP_AGG_NOCLIENTCHANGE)&&(wp.flags&SWP_SHOWWINDOW)))
        Send(c,hwnd,0x46,0,uint64_t(uintptr_t(&wp)));  // WM_WINDOWPOSCHANGING
    Rect oldWindow,oldClient,newWindow,newClient;uint32_t style;
    {
        std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);
        oldWindow=newWindow=w.window;oldClient=newClient=w.client;style=w.style;
    }
    if(!(wp.flags&SWP_NOSIZE)) {
        if(style&WS_MINIMIZE)Stop("SetWindowPos sizing a minimized window");
        newWindow.right=newWindow.left+wp.cx;newWindow.bottom=newWindow.top+wp.cy;
    }
    if(!(wp.flags&SWP_NOMOVE)) {
        if(style&WS_MINIMIZE)Stop("SetWindowPos moving a minimized window");
        newWindow.left=wp.x;newWindow.top=wp.y;
        newWindow.right+=wp.x-oldWindow.left;newWindow.bottom+=wp.y-oldWindow.top;
        const int32_t dx=wp.x-oldWindow.left,dy=wp.y-oldWindow.top;
        newClient.left+=dx;newClient.right+=dx;newClient.top+=dy;newClient.bottom+=dy;
    }
    wp.flags|=SWP_NOCLIENTMOVE|SWP_NOCLIENTSIZE;
    // fixup_swp_flags (the parent is the desktop, visible)
    wp.x=std::clamp(wp.x,-32768,32767);wp.y=std::clamp(wp.y,-32768,32767);
    wp.cx=std::clamp(wp.cx,0,32767);wp.cy=std::clamp(wp.cy,0,32767);
    {
        std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);
        if(w.style&WS_VISIBLE)wp.flags&=~SWP_SHOWWINDOW;
        else {wp.flags&=~SWP_HIDEWINDOW;if(!(wp.flags&SWP_SHOWWINDOW))wp.flags|=SWP_NOREDRAW;}
        if(oldWindow.right-oldWindow.left==wp.cx&&oldWindow.bottom-oldWindow.top==wp.cy)wp.flags|=SWP_NOSIZE;
        if(oldWindow.left==wp.x&&oldWindow.top==wp.y)wp.flags|=SWP_NOMOVE;
        if((w.style&(WS_POPUP|WS_CHILD))!=WS_CHILD) {
            if(!(wp.flags&(SWP_NOACTIVATE|SWP_HIDEWINDOW))&&((wp.flags&SWP_NOZORDER)||(wp.after!=~0ull&&wp.after!=~1ull))) {
                wp.flags&=~SWP_NOZORDER;wp.after=0;
            }
        }
        if(!(wp.flags&SWP_NOZORDER)) {
            if(wp.after==0) {if(FirstInZorder()==hwnd)wp.flags|=SWP_NOZORDER;}
            else if(wp.after==1) {if(!(w.exStyle&WS_EX_TOPMOST)&&!zorder.empty()&&zorder.back()==hwnd)wp.flags|=SWP_NOZORDER;}
            else if(wp.after==~0ull) {if((w.exStyle&WS_EX_TOPMOST)&&FirstInZorder()==hwnd)wp.flags|=SWP_NOZORDER;}
            else if(wp.after==~1ull) {if(!(w.exStyle&WS_EX_TOPMOST))wp.flags|=SWP_NOZORDER;}
        }
        // swp_owner_popups: no window of the program has an owner but the IME UI window (owned by the IME window)
        if(w.owner)Stop("SetWindowPos of an owned window");
    }
    // calc_ncsize
    if((wp.flags&(SWP_FRAMECHANGED|SWP_NOSIZE))!=SWP_NOSIZE) {
        struct NcCalcSize {Rect r[3];uint64_t pos;} params{{newWindow,oldWindow,oldClient},0};
        WindowPos copy=wp;
        if(wp.flags&SWP_NOMOVE) {copy.x=oldWindow.left;copy.y=oldWindow.top;}
        if(wp.flags&SWP_NOSIZE) {copy.cx=oldWindow.right-oldWindow.left;copy.cy=oldWindow.bottom-oldWindow.top;}
        params.pos=uint64_t(uintptr_t(&copy));
        Send(c,hwnd,0x83,1,uint64_t(uintptr_t(&params)));  // WM_NCCALCSIZE(TRUE)
        newClient=params.r[0];
        if(newClient.left!=oldClient.left||newClient.top!=oldClient.top)wp.flags&=~SWP_NOCLIENTMOVE;
        if(newClient.right-newClient.left!=oldClient.right-oldClient.left)wp.flags&=~SWP_NOCLIENTSIZE;
        if(newClient.bottom-newClient.top!=oldClient.bottom-oldClient.top)wp.flags&=~SWP_NOCLIENTSIZE;
    } else if(!(wp.flags&SWP_NOMOVE)&&(newClient.left!=oldClient.left||newClient.top!=oldClient.top))wp.flags&=~SWP_NOCLIENTMOVE;
    // apply_window_pos (server set_window_pos: rects, z-order, WS_VISIBLE, the invalidation of a shown window;
    // the driver maps or moves the window)
    SDL_Window* sdl;bool shown=false,hidden=false;
    {
        std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);
        w.window=newWindow;w.client=newClient;
        if(!(wp.flags&SWP_NOZORDER)) {Link(hwnd,wp.after);w.linked=true;}
        if(wp.flags&SWP_SHOWWINDOW) {w.style|=WS_VISIBLE;w.update|=kNeedsErase|kNeedsNcPaint|kNeedsPaint;shown=true;}
        else if(wp.flags&SWP_HIDEWINDOW) {w.style&=~WS_VISIBLE;hidden=true;}
        sdl=w.sdl;
    }
    if(sdl) {
        if(!(wp.flags&SWP_NOMOVE))SDL_SetWindowPosition(sdl,newWindow.left,newWindow.top);
        if(!(wp.flags&SWP_NOSIZE))SDL_SetWindowSize(sdl,std::max(1,newWindow.right-newWindow.left),std::max(1,newWindow.bottom-newWindow.top));
        if(shown)SDL_ShowWindow(sdl);
        if(hidden)SDL_HideWindow(sdl);
    }
    // activation
    if(!(wp.flags&(SWP_NOACTIVATE|SWP_HIDEWINDOW))) {
        uint32_t st;{std::lock_guard<std::mutex> lock(mutex);st=WindowOf(hwnd).style;}
        if((st&(WS_CHILD|WS_POPUP))==WS_CHILD)Stop("WM_CHILDACTIVATE");
        else if(!(st&WS_MINIMIZE))SetForeground(c,hwnd,false);
    }
    if(!(orig&SWP_DEFERERASE)) {
        if((orig&SWP_HIDEWINDOW)||(!(orig&SWP_SHOWWINDOW)&&(wp.flags&SWP_AGG_STATUSFLAGS)!=SWP_AGG_NOGEOMETRYCHANGE))
            EraseNow(c,hwnd);  // the parent is the desktop: the window itself
        if((wp.flags&SWP_AGG_STATUSFLAGS)!=SWP_AGG_NOPOSCHANGE&&!(orig&SWP_AGG_NOCLIENTCHANGE)&&(orig&SWP_SHOWWINDOW))
            EraseNow(c,hwnd);
    }
    if((wp.flags&SWP_AGG_STATUSFLAGS)!=SWP_AGG_NOPOSCHANGE&&!((orig&SWP_AGG_NOCLIENTCHANGE)&&(orig&SWP_SHOWWINDOW))) {
        wp.x=newWindow.left;wp.y=newWindow.top;wp.cx=newWindow.right-newWindow.left;wp.cy=newWindow.bottom-newWindow.top;
        Send(c,hwnd,0x47,0,uint64_t(uintptr_t(&wp)));  // WM_WINDOWPOSCHANGED
    }
    return true;
}
// win32u dce.c erase_now(hwnd, 0) for a window without children: WM_NCPAINT (update region 1 when it is the whole
// window) and WM_ERASEBKGND with the window's DC, from the server's update flags.
void EraseNow(Win32Call& c,uint64_t hwnd) {
    bool needErase=false;
    for(;;) {
        uint32_t update;Rect window,client;
        {std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);update=w.update;window=w.window;client=w.client;}
        if(!(update&(kNeedsErase|kNeedsNcPaint|kNeedsPaint)))break;  // no update region
        if(update&kNeedsNcPaint) {
            {std::lock_guard<std::mutex> lock(mutex);WindowOf(hwnd).update&=~kNeedsNcPaint;}
            if(!(window.left==client.left&&window.top==client.top&&window.right==client.right&&window.bottom==client.bottom))
                Stop("WM_NCPAINT of a window with a frame");
            Send(c,hwnd,0x85,1,0);  // WM_NCPAINT(1): the update region covers the whole window
        }
        if(update&kNeedsErase) {
            {std::lock_guard<std::mutex> lock(mutex);WindowOf(hwnd).update&=~kNeedsErase;}
            const uint64_t dc=NewUserHandle();
            needErase=!Send(c,hwnd,0x14,dc,0);  // WM_ERASEBKGND
            if(needErase)Stop("a window that left its background unerased");
        }
        break;
    }
}
// win32u set_focus_window for a window of the calling thread.
uint64_t SetFocusWindow(Win32Call& c,uint64_t hwnd,bool fromActive) {
    (void)fromActive;
    uint64_t previous,ime=0;
    const uint32_t tid=c.win.threadId();
    {std::lock_guard<std::mutex> lock(mutex);previous=inputs[tid].focus;inputs[tid].focus=hwnd;}
    if(previous==hwnd)return previous;
    if(previous)Stop("focus moving from another window");
    {std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);if(w.hasIme)ime=threadIme[w.tid].defaultHwnd;}
    if(ime)Send(c,ime,0x287,0x17,hwnd);  // WM_IME_INTERNAL(IME_INTERNAL_ACTIVATE, hwnd)
    Send(c,hwnd,0x07,previous,0);  // WM_SETFOCUS
    return previous;
}
// win32u NtUserSetFocus for a top-level window (no hooks).
uint64_t SetFocusImpl(Win32Call& c,uint64_t hwnd) {
    const uint32_t tid=c.win.threadId();
    uint64_t previous,active;uint32_t style;
    {std::lock_guard<std::mutex> lock(mutex);previous=inputs[tid].focus;active=inputs[tid].active;style=WindowOf(hwnd).style;}
    if(hwnd==previous)return previous;
    if(style&(WS_MINIMIZE|WS_DISABLED))return 0;
    if(style&WS_CHILD)Stop("SetFocus of a child window");
    if(!active&&!SetForeground(c,hwnd,false))return 0;
    {std::lock_guard<std::mutex> lock(mutex);active=inputs[tid].active;}
    if(hwnd!=active) {
        if(!SetActive(c,hwnd,false,false))return 0;
        std::lock_guard<std::mutex> lock(mutex);if(hwnd!=inputs[tid].active)return 0;
    }
    return SetFocusWindow(c,hwnd,false);
}
// win32u set_active_window (no hooks).
bool SetActive(Win32Call& c,uint64_t hwnd,bool mouse,bool focus) {
    const uint32_t tid=c.win.threadId();
    uint64_t previous;
    {std::lock_guard<std::mutex> lock(mutex);previous=inputs[tid].active;}
    if(previous==hwnd) {if(hwnd){std::lock_guard<std::mutex> lock(mutex);WindowOf(hwnd).activating=false;}return true;}
    {std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);if(w.activating)return true;w.activating=true;}
    if(previous)Stop("activation moving from another window");
    {std::lock_guard<std::mutex> lock(mutex);inputs[tid].active=hwnd;}
    if(Send(c,hwnd,0x30F,0,0))Stop("WM_PALETTEISCHANGING broadcast");  // WM_QUERYNEWPALETTE
    // WM_ACTIVATEAPP(TRUE, old thread 0) to every top-level window of the new thread, in z-order
    std::vector<uint64_t> list;
    {std::lock_guard<std::mutex> lock(mutex);for(uint64_t h:zorder)if(WindowOf(h).tid==tid)list.push_back(h);}
    for(uint64_t h:list)Send(c,h,0x1C,1,0);
    uint64_t fg;{std::lock_guard<std::mutex> lock(mutex);fg=foreground;}
    Send(c,hwnd,0x86,hwnd==fg?1:0,previous);  // WM_NCACTIVATE (the previous window: none)
    Send(c,hwnd,0x06,MakeLong(mouse?2:1,0),previous);  // WM_ACTIVATE(WA_ACTIVE / WA_CLICKACTIVE, not iconic)
    // PostMessage(desktop, WM_PARENTNOTIFY): explorer.exe's window
    if(focus) {
        uint64_t f;{std::lock_guard<std::mutex> lock(mutex);f=inputs[tid].focus;}
        uint64_t active;{std::lock_guard<std::mutex> lock(mutex);active=inputs[tid].active;}
        if(hwnd==active&&(!f||!hwnd||f!=hwnd))SetFocusWindow(c,hwnd,true);
    }
    {std::lock_guard<std::mutex> lock(mutex);WindowOf(hwnd).activating=false;}
    // the driver's ActivateWindow and clip_fullscreen_window: cursor clipping only
    return true;
}
// win32u set_foreground_window. The session's previous foreground window: none.
bool SetForeground(Win32Call& c,uint64_t hwnd,bool mouse) {
    uint64_t previous;
    {std::lock_guard<std::mutex> lock(mutex);previous=foreground;foreground=hwnd;}
    if(previous==hwnd)return true;
    if(previous)Stop("the foreground moving from another window");
    uint64_t active;{std::lock_guard<std::mutex> lock(mutex);active=inputs[c.win.threadId()].active;}
    if(hwnd==active)Send(c,hwnd,0x86,1,hwnd);
    return SetActive(c,hwnd,mouse,true);
}
// imm32's default IME window procedure and the builtin IME's UI window (created at the first UI message, a
// WS_EX_TOOLWINDOW popup owned by the default IME window, moved to the bottom) for the messages the platform sends.
uint64_t SendIme(Win32Call& c,uint64_t,uint32_t msg,uint64_t wp,uint64_t lp) {
    switch(msg) {
    case 0x1C: return 0;   // WM_ACTIVATEAPP -> DefWindowProcW: 0
    case 0x287:  // WM_IME_INTERNAL
        if(wp!=0x17)Stop("WM_IME_INTERNAL "+std::to_string(wp));
        // IME_INTERNAL_ACTIVATE: ImmSetActiveContext(hwnd, its context, TRUE) sends WM_IME_SETCONTEXT(TRUE,
        // ISC_SHOWUIALL); then the UI window gets the context (set_ime_ui_window_himc)
        Send(c,lp,0x281,1,0xC000000Full);
        return 0;
    case 0x281:  // WM_IME_SETCONTEXT forwarded by DefWindowProcW: an IME UI message, to the UI window, whose
                 // procedure leaves it to DefWindowProcW (its parent is the default IME window: no forward): 0
        return 0;
    }
    Stop("message "+Hex(msg)+" to an IME window");
}
// win32u show_window for SW_HIDE/SW_SHOW/SW_SHOWNORMAL on a window of this thread: was it visible.
uint64_t ShowWindowImpl(Win32Call& c,uint64_t hwnd,int32_t cmd) {
    uint32_t style;
    {std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);style=w.style;
     if(w.tid!=c.win.threadId())Stop("ShowWindow of another thread's window");}
    const bool wasVisible=(style&WS_VISIBLE)!=0;
    if(!(style&(WS_POPUP|WS_CHILD))||(style&(WS_POPUP|WS_CHILD|WS_CAPTION))==(WS_POPUP|WS_CAPTION))
        Stop("ShowWindow of the process's first overlapped window (STARTUPINFO's show command)");
    uint32_t swp=0;bool show=true;
    switch(cmd) {
    case 0:  // SW_HIDE
        if(!wasVisible) {return 0;}
        show=false;swp|=SWP_HIDEWINDOW|SWP_NOSIZE|SWP_NOMOVE;
        break;
    case 5:  // SW_SHOW
        if(wasVisible) {return 1;}
        swp|=SWP_SHOWWINDOW|SWP_NOSIZE|SWP_NOMOVE;
        break;
    case 1: case 9: case 10:  // SW_SHOWNORMAL, SW_RESTORE, SW_SHOWDEFAULT
        if(!wasVisible)swp|=SWP_SHOWWINDOW;
        if(style&(WS_MINIMIZE|WS_MAXIMIZE))Stop("ShowWindow restoring a minimized or maximized window");
        if(wasVisible) {return 1;}
        swp|=SWP_NOSIZE|SWP_NOMOVE;
        break;
    default: Stop("ShowWindow command "+std::to_string(cmd));
    }
    if(show!=wasVisible)Send(c,hwnd,0x18,show?1:0,0);  // WM_SHOWWINDOW
    WindowPos wp{hwnd,0,0,0,0,0,swp,0};
    SetWindowPosImpl(c,wp);
    if(cmd==0)Stop("ShowWindow hiding (activation and focus moving away)");
    bool needSize;Rect client;uint32_t now;
    {std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);needSize=w.needSize;client=w.client;now=w.style;w.needSize=false;}
    if(needSize) {
        if(now&(WS_MAXIMIZE|WS_MINIMIZE))Stop("WM_SIZE of a minimized or maximized window");
        Send(c,hwnd,0x05,0,MakeLong(client.right-client.left,client.bottom-client.top));
        Send(c,hwnd,0x03,0,MakeLong(client.left,client.top));
    }
    return wasVisible;
}

uint64_t CreateWindowW(Win32Call& c) {
    uint32_t ex=uint32_t(c.arg(0));
    const uint64_t className=c.arg(1),windowName=c.arg(2);
    uint32_t style=uint32_t(c.arg(3));
    int32_t x=int32_t(c.arg(4)),y=int32_t(c.arg(5)),cx=int32_t(c.arg(6)),cy=int32_t(c.arg(7));
    const uint64_t parent=c.arg(8),menu=c.arg(9),instance=c.arg(10),params=c.arg(11);
    if(className>>16==0)Stop("CreateWindowExW with a class atom");
    WndClass k;
    {std::lock_guard<std::mutex> lock(mutex);
     auto it=classes.find(Upper(WideAt(className)));
     if(it==classes.end()) {c.win.setLastError(1407);return 0;}  // ERROR_CANNOT_FIND_WND_CLASS
     k=it->second;}
    if(k.instance!=instance)Stop("a window of a class registered by another module");
    if(ex&WS_EX_MDICHILD)Stop("an MDI child window");
    if(parent)Stop("a window with a parent or owner");
    if((style&(WS_CHILD|WS_POPUP))==WS_CHILD) {c.win.setLastError(1406);return 0;}  // ERROR_TLW_WITH_WSCHILD
    if(menu)Stop("a window with a menu");
    // fix_cs_coordinates (CW_USEDEFAULT) and fix_exstyle
    auto isDefault=[](int32_t v){return v==int32_t(0x80000000u);};
    if(style&(WS_CHILD|WS_POPUP)) {if(isDefault(x))x=y=0;if(isDefault(cx))cx=cy=0;}
    else if(isDefault(x)||isDefault(cx)||isDefault(cy))Stop("an overlapped window at CW_USEDEFAULT");
    if((ex&WS_EX_DLGMODALFRAME)||(!(ex&WS_EX_STATICEDGE)&&(style&(WS_DLGFRAME|WS_THICKFRAME))))ex|=WS_EX_WINDOWEDGE;
    else ex&=~WS_EX_WINDOWEDGE;
    if(style&(WS_HSCROLL|WS_VSCROLL))Stop("a window with scroll bars");
    // create_window_handle; the window structure
    Video();
    SDL_WindowFlags flags=SDL_WINDOW_HIDDEN|SDL_WINDOW_VULKAN;
    if(Undecorated(style,ex))flags|=SDL_WINDOW_BORDERLESS;
    SDL_Window* sdl=SDL_CreateWindow("",cx>0?cx:1,cy>0?cy:1,flags);
    if(!sdl)Stop(std::string("SDL window: ")+SDL_GetError());
    const uint64_t hwnd=uint64_t(uintptr_t(sdl));
    {
        std::lock_guard<std::mutex> lock(mutex);
        Window w;w.hwnd=hwnd;w.sdl=sdl;w.cls=k.name;w.proc=k.proc;w.instance=instance;w.tid=c.win.threadId();
        w.style=style&~WS_VISIBLE;w.exStyle=ex;
        w.normal={x,y,x+cx,y+cy};
        w.extra.assign(size_t(k.wndExtra),0);
        if(w.style&WS_SYSMENU)w.sysMenu=SystemMenu();  // NtUserSetSystemMenu(hwnd, 0)
        if((w.style&(WS_CHILD|WS_POPUP))!=WS_CHILD) {w.style|=WS_CLIPSIBLINGS;if(!(w.style&WS_POPUP))w.style|=WS_CAPTION;}
        if((w.style&(WS_DLGFRAME|WS_THICKFRAME))&&!(w.style&(WS_CHILD|WS_POPUP)))w.exStyle|=WS_EX_WINDOWEDGE;
        if(!(w.style&(WS_CHILD|WS_POPUP)))w.needSize=true;
        windows[hwnd]=w;
    }
    if((style&WS_THICKFRAME)||!(style&(WS_POPUP|WS_CHILD)))Stop("WM_GETMINMAXINFO at window creation");
    if(cx<0)cx=0;
    if(cy<0)cy=0;
    Rect r{x,y,x+cx,y+cy};
    if(x>0x7fffffff-cx)r.right=0x7fffffff;
    if(y>0x7fffffff-cy)r.bottom=0x7fffffff;
    {std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);w.window=r;w.client=r;}  // apply_window_pos
    SDL_SetWindowPosition(sdl,x,y);
    // WM_NCCREATE with the CREATESTRUCTW
    struct alignas(8) CreateStruct {
        uint64_t params,instance,menu,parent;int32_t cy,cx,y,x;uint32_t style;uint32_t pad;uint64_t name,cls;uint32_t ex,pad2;
    } cs{params,instance,menu,0,cy,cx,y,x,style,0,windowName,className,ex,0};
    static_assert(sizeof(CreateStruct)==80);
    if(!Send(c,hwnd,0x81,0,uint64_t(uintptr_t(&cs))))Stop("a window creation aborted by WM_NCCREATE");
    // register_imm_window: the thread's default IME window ("IME", "Default IME", WS_POPUP|WS_DISABLED|
    // WS_CLIPSIBLINGS, 0,0,1x1) with its first window. Its procedure is imm32's; none of its messages reach the
    // program, so it is kept as a window record only.
    {
        std::lock_guard<std::mutex> lock(mutex);
        Window& w=WindowOf(hwnd);
        if(Upper(w.cls)!=u"IME") {
            ThreadIme& t=threadIme[w.tid];
            w.hasIme=true;
            if(!t.windows++) {
                Window ime;ime.hwnd=NewUserHandle();ime.cls=u"IME";ime.tid=w.tid;
                ime.style=WS_POPUP|WS_DISABLED|WS_CLIPSIBLINGS;ime.window=ime.client={0,0,1,1};
                ime.text=u"Default IME";ime.textSet=true;
                ime.linked=true;
                t.defaultHwnd=ime.hwnd;windows[ime.hwnd]=ime;
                Link(ime.hwnd,1);  // its own creation links it at HWND_TOP
            }
        }
    }
    // WM_NCCALCSIZE(FALSE, the window rect in screen coordinates: the parent is the desktop) -> the client rect
    Rect client;
    {std::lock_guard<std::mutex> lock(mutex);client=WindowOf(hwnd).window;}
    Send(c,hwnd,0x83,0,uint64_t(uintptr_t(&client)));
    {std::lock_guard<std::mutex> lock(mutex);WindowOf(hwnd).client=client;WindowOf(hwnd).linked=true;Link(hwnd,1);}  // apply_window_pos(HWND_TOP)
    // WM_CREATE
    if(int64_t(Send(c,hwnd,0x01,0,uint64_t(uintptr_t(&cs))))==-1)Stop("a window creation aborted by WM_CREATE");
    bool needSize;uint32_t created;
    {std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);needSize=w.needSize;client=w.client;created=w.style;}
    if(!needSize) {
        Send(c,hwnd,0x05,0,uint64_t(uint32_t(uint16_t(client.right-client.left))|uint32_t(uint16_t(client.bottom-client.top))<<16));
        Send(c,hwnd,0x03,0,uint64_t(uint32_t(uint16_t(client.left))|uint32_t(uint16_t(client.top))<<16));
    }
    if(created&(WS_MINIMIZE|WS_MAXIMIZE))Stop("a window created minimized or maximized");
    // PostMessage(desktop, WM_PARENTNOTIFY): the desktop window is explorer.exe's, outside the program
    if(style&WS_VISIBLE)Stop("a window created visible");
    return hwnd;
}

// GDI stock objects (gdi32 GetStockObject): 0..19 (STOCK_LAST); 9 is unused in Windows.
uint64_t StockObject(uint32_t i) {return i<=19&&i!=9?0x00100010u+4*i:0;}
}  // namespace

uint16_t GlobalAtom(const std::u16string&);

void RegisterWin32Window(std::map<std::string,Win32Handler>& h) {
    auto U=[&](const char* name,Win32Handler f) {h[std::string("user32.dll!")+name]=std::move(f);};
    // LoadCursorW/LoadIconW = LoadImageW(instance, name, IMAGE_CURSOR/ICON, 0, 0, LR_SHARED|LR_DEFAULTSIZE).
    U("LoadCursorW",[](Win32Call& c){c.ret(LoadCursorIcon(c,c.arg(0),c.arg(1),true,0,0,0x8040));});
    U("LoadIconW",[](Win32Call& c){c.ret(LoadCursorIcon(c,c.arg(0),c.arg(1),false,0,0,0x8040));});
    U("LoadImageW",[](Win32Call& c){  // (instance, name, type, cx, cy, flags)
        const uint32_t type=uint32_t(c.arg(2));
        if(type!=1&&type!=2)Stop("LoadImageW of type "+std::to_string(type));  // IMAGE_ICON 1, IMAGE_CURSOR 2
        c.ret(LoadCursorIcon(c,c.arg(0),c.arg(1),type==2,int32_t(c.arg(3)),int32_t(c.arg(4)),uint32_t(c.arg(5))));});
    h["gdi32.dll!GetStockObject"]=[](Win32Call& c){c.ret(StockObject(uint32_t(c.arg(0))));};
    // RegisterClassExW(WNDCLASSEXW*): cbSize 80; the class name's global atom; a name already registered by the
    // module fails with ERROR_CLASS_ALREADY_EXISTS.
    U("RegisterClassExW",[](Win32Call& c){
        const uint64_t w=c.arg(0);
        if(Rd<uint32_t>(w)!=80) {c.win.setLastError(87);c.ret(0);return;}
        const uint64_t name=Rd<uint64_t>(w+64);
        if(name>>16==0)Stop("RegisterClassExW with an atom name");
        WndClass k{WideAt(name),0,Rd<uint32_t>(w+4),Rd<uint64_t>(w+8),Rd<uint64_t>(w+24),Rd<uint64_t>(w+32),Rd<uint64_t>(w+40),
                   Rd<uint64_t>(w+48),Rd<uint64_t>(w+56),Rd<uint64_t>(w+72),Rd<int32_t>(w+16),Rd<int32_t>(w+20)};
        if(k.clsExtra<0||k.wndExtra<0) {c.win.setLastError(87);c.ret(0);return;}
        if(k.menu)Stop("a window class with a menu");
        std::lock_guard<std::mutex> lock(mutex);
        if(classes.count(Upper(k.name))) {c.win.setLastError(1410);c.ret(0);return;}
        k.atom=GlobalAtom(k.name);
        classes[Upper(k.name)]=k;
        c.ret(k.atom);});
    U("CreateWindowExW",[](Win32Call& c){c.ret(CreateWindowW(c));});
    // DefWindowProcW (user32 defwnd.c, then win32u default_window_proc): the messages ported; a message Wine
    // handles that is not ported here stops; any other returns 0, as Wine's default.
    U("DefWindowProcW",[](Win32Call& c){
        const uint64_t hwnd=c.arg(0),lp=c.arg(3);const uint32_t msg=uint32_t(c.arg(1));
        switch(msg) {
        case 0x81: {  // WM_NCCREATE: the window text from the CREATESTRUCTW
            if(!lp) {c.ret(0);return;}
            const uint64_t name=Rd<uint64_t>(lp+56);const uint32_t style=Rd<uint32_t>(lp+48);
            if(name>>16==0&&name)Stop("a window name that is a resource id");
            {std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);w.text=name?WideAt(name):u"";w.textSet=name!=0;}
            if(style&(WS_HSCROLL|WS_VSCROLL))Stop("WM_NCCREATE with scroll bars");
            c.ret(1);return;}
        case 0x46: {  // WM_WINDOWPOSCHANGING: min/max tracking for resizable or overlapped windows
            uint32_t style;{std::lock_guard<std::mutex> lock(mutex);style=WindowOf(hwnd).style;}
            if(!(Rd<uint32_t>(lp+32)&SWP_NOSIZE)&&((style&WS_THICKFRAME)||!(style&(WS_POPUP|WS_CHILD))))Stop("WM_GETMINMAXINFO in WM_WINDOWPOSCHANGING");
            c.ret(0);return;}
        case 0x47: {  // WM_WINDOWPOSCHANGED: WM_MOVE / WM_SIZE for a moved / resized client area
            const uint32_t flags=Rd<uint32_t>(lp+32);
            Rect r=ClientRect(hwnd);uint32_t style;{std::lock_guard<std::mutex> lock(mutex);style=WindowOf(hwnd).style;}
            if(!(flags&SWP_NOCLIENTMOVE))Send(c,hwnd,0x03,0,MakeLong(r.left,r.top));
            if(!(flags&SWP_NOCLIENTSIZE)||(flags&SWP_STATECHANGED)) {
                if(style&(WS_MINIMIZE|WS_MAXIMIZE))Stop("WM_SIZE of a minimized or maximized window");
                Send(c,hwnd,0x05,0,MakeLong(r.right-r.left,r.bottom-r.top));
            }
            c.ret(0);return;}
        case 0x0F: {  // WM_PAINT: BeginPaint / EndPaint (validates)
            EraseNow(c,hwnd);
            {std::lock_guard<std::mutex> lock(mutex);WindowOf(hwnd).update=0;}
            c.ret(0);return;}
        case 0x7D: {  // WM_STYLECHANGED: a layered window's frame change only
            uint32_t ex;{std::lock_guard<std::mutex> lock(mutex);ex=WindowOf(hwnd).exStyle;}
            if(int32_t(c.arg(2))==-16&&(ex&0x80000))Stop("WM_STYLECHANGED of a layered window");
            c.ret(0);return;}
        case 0x18:  // WM_SHOWWINDOW: from ShowWindow (lparam 0) nothing
            if(lp)Stop("WM_SHOWWINDOW for an owned popup");
            c.ret(0);return;
        case 0x86: {  // WM_NCACTIVATE: the caption state; a frameless window paints nothing
            std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);w.ncActivated=c.arg(2)!=0;
            if(lp!=~0ull&&!(w.window.left==w.client.left&&w.window.top==w.client.top&&w.window.right==w.client.right&&w.window.bottom==w.client.bottom))
                Stop("WM_NCACTIVATE painting a frame");
            c.ret(1);return;}
        case 0x85: {  // WM_NCPAINT: a frameless window paints nothing
            std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);
            if((w.style&WS_VISIBLE)&&!(w.window.left==w.client.left&&w.window.top==w.client.top&&w.window.right==w.client.right&&w.window.bottom==w.client.bottom))
                Stop("WM_NCPAINT painting a frame");
            c.ret(0);return;}
        case 0x14: {  // WM_ERASEBKGND: filled with the class brush (1), or 0 without one
            std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);
            c.ret(classes.at(Upper(w.cls)).brush?1:0);return;}
        case 0x06:  // WM_ACTIVATE: focus to the window when activated and not minimized
            if(uint16_t(c.arg(2))!=0) {
                uint32_t style;{std::lock_guard<std::mutex> lock(mutex);style=WindowOf(hwnd).style;}
                if(!(style&WS_MINIMIZE))SetFocusImpl(c,hwnd);
            }
            c.ret(0);return;
        case 0x281: {  // WM_IME_SETCONTEXT: to the default IME window (its parent is not it)
            uint64_t ime=0;{std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);if(w.hasIme)ime=threadIme[w.tid].defaultHwnd;}
            c.ret(ime?Send(c,ime,0x281,c.arg(2),lp):0);return;}
        case 0x83: {  // WM_NCCALCSIZE: under gamescope the client is the window rect (Proton's hack)
            uint32_t style,ex;{std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);style=w.style;ex=w.exStyle;}
            if(lp&&!Undecorated(style,ex))Stop("WM_NCCALCSIZE of a popup tool window");
            c.ret(0);return;}
        }
        static const uint32_t wine[]={0x82,0x84,0xA1,0xA4,0x203,0xA3,0xA0,0x2A2,0x205,0xA5,0x20C,0xAC,0x7B,0x313,
            0x26,0x88,0x0B,0x10,0x21,0x20A,0x20E,0x27,0x87,0x1F,0x0C,0x0E,0x0D,0x80,0x7F,0x20,
            0x132,0x133,0x134,0x135,0x136,0x137,0x138,0x19,0x112,0x201,0x204,0x207,0x100,0x104,0x101,0x105,0x106,0x4D,0x317,
            0x319,0x2E,0x2F,0x22A,0x22B,0x37,0x35,0x55,0x13,0x11,0x53,0x50,0x51,0x10F,0x10D,0x10E,0x282,0x246,
            0x247,0x245,0x240,0x286,0x290,0x291};
        for(uint32_t m:wine)if(m==msg)Stop("DefWindowProcW of message "+Hex(msg));
        c.ret(0);});
    // GetSystemMenu(hwnd, revert): the system menu's popup (made now for a WS_SYSMENU window without one).
    U("GetSystemMenu",[](Win32Call& c){
        std::lock_guard<std::mutex> lock(mutex);
        Window& w=WindowOf(c.arg(0));
        if(c.arg(1))Stop("GetSystemMenu reverting");
        if(!w.sysMenu&&(w.style&WS_SYSMENU))w.sysMenu=SystemMenu();
        c.ret(w.sysMenu?menus.at(w.sysMenu).items[0].subMenu:0);});
    // InsertMenuItemW(menu, item, by position, MENUITEMINFOW): appending (by position, at or past the end) with
    // set_menu_item_info's fields; an item with no text, owner draw or bitmap is a separator.
    U("InsertMenuItemW",[](Win32Call& c){
        const uint64_t info=c.arg(3);
        if(!info||Rd<uint32_t>(info)!=80) {c.win.setLastError(87);c.ret(0);return;}
        const uint32_t mask=Rd<uint32_t>(info+4);
        if(mask&~(0x100u|0x40u|0x2u))Stop("InsertMenuItemW mask "+Hex(mask));  // MIIM_FTYPE, MIIM_STRING, MIIM_ID
        std::lock_guard<std::mutex> lock(mutex);
        auto it=menus.find(c.arg(0));
        if(it==menus.end())Stop("InsertMenuItemW on menu "+Hex(c.arg(0)));
        if(!c.arg(2)||uint32_t(c.arg(1))<it->second.items.size())Stop("InsertMenuItemW inserting before an item");
        MenuItem item;
        if(mask&0x100)item.type=Rd<uint32_t>(info+8)&0x00036B64u;  // MENUITEMINFO_TYPE_MASK
        if(mask&0x40) {const uint64_t t=Rd<uint64_t>(info+56);item.hasText=t!=0;if(t)item.text=WideAt(t);}
        if(mask&0x2)item.id=Rd<uint32_t>(info+16);
        if(!item.hasText&&!(item.type&0x100)&&!item.bitmap)item.type|=0x800;  // MFT_SEPARATOR
        it->second.items.push_back(item);
        c.ret(1);});
    // CheckMenuItem(menu, item, flags): find_menu_item (by command: depth first into popups, a popup's own id as
    // the fallback; or by position) and the item's MF_CHECKED; -1 for no item.
    U("CheckMenuItem",[](Win32Call& c){
        std::lock_guard<std::mutex> lock(mutex);
        const uint32_t id=uint32_t(c.arg(1)),flags=uint32_t(c.arg(2));
        std::function<MenuItem*(uint64_t)> find=[&](uint64_t handle)->MenuItem* {
            auto it=menus.find(handle);
            if(it==menus.end())return nullptr;
            std::vector<MenuItem>& items=it->second.items;
            if(flags&0x400)return id<items.size()?&items[id]:nullptr;  // MF_BYPOSITION
            MenuItem* fallback=nullptr;
            for(MenuItem& i:items) {
                if(i.type&0x10) {
                    if(MenuItem* sub=find(i.subMenu))return sub;
                    if(i.id==id)fallback=&i;
                } else if(i.id==id)return &i;
            }
            return fallback;
        };
        MenuItem* item=find(c.arg(0));
        if(!item) {c.ret(0xffffffffu);return;}
        const uint32_t was=item->state&0x8;
        if(flags&0x8)item->state|=0x8;else item->state&=~0x8u;
        c.ret(was);});
    // DrawMenuBar(hwnd): a top-level window's frame recalculated (SetWindowPos with SWP_FRAMECHANGED).
    U("DrawMenuBar",[](Win32Call& c){
        const uint64_t hwnd=c.arg(0);
        {std::lock_guard<std::mutex> lock(mutex);if(!windows.count(hwnd)) {c.ret(0);return;}
         if(WindowOf(hwnd).tid!=c.win.threadId())Stop("DrawMenuBar of another thread's window");}
        WindowPos wp{hwnd,0,0,0,0,0,SWP_NOSIZE|SWP_NOMOVE|SWP_NOACTIVATE|SWP_NOZORDER|SWP_FRAMECHANGED,0};
        c.ret(SetWindowPosImpl(c,wp));});
    // ShowWindow(hwnd, cmd) on a window of this thread.
    U("ShowWindow",[](Win32Call& c){c.ret(ShowWindowImpl(c,c.arg(0),int32_t(c.arg(1))));});
    // SetWindowPlacement(hwnd, WINDOWPLACEMENT): win32u set_window_placement (PLACE_MAX|PLACE_RECT, PLACE_MIN with
    // WPF_SETMINPOSITION): positions made on screen (the monitor's work area), the normal rect applied with
    // SetWindowPos(SWP_NOZORDER|SWP_NOACTIVATE) for a restored window, then ShowWindow(showCmd).
    U("SetWindowPlacement",[](Win32Call& c){
        const uint64_t hwnd=c.arg(0),p=c.arg(1);
        if(!p) {c.ret(0);return;}
        if(Rd<uint32_t>(p)!=44) {c.win.setLastError(87);c.ret(0);return;}
        const uint32_t wflags=Rd<uint32_t>(p+4);const int32_t show=Rd<int32_t>(p+8);
        Rect normal{Rd<int32_t>(p+28),Rd<int32_t>(p+32),Rd<int32_t>(p+36),Rd<int32_t>(p+40)};
        if(wflags&1)Stop("SetWindowPlacement with WPF_SETMINPOSITION");
        int32_t mx=Rd<int32_t>(p+20),my=Rd<int32_t>(p+24);
        Rect onePoint{mx,my,mx+1,my+1};
        MakeRectOnscreen(onePoint);MakeRectOnscreen(normal);
        uint32_t style;
        {std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);
         if(w.tid!=c.win.threadId())Stop("SetWindowPlacement of another thread's window");
         (void)onePoint;  // max_pos: reset to -1,-1 by update_maximized_pos for a window that is not maximized
         if(w.style&WS_MAXIMIZE)Stop("SetWindowPlacement of a maximized window");
         w.normal=normal;style=w.style;}
        if(style&WS_MINIMIZE)Stop("SetWindowPlacement of a minimized window");
        WindowPos wp{hwnd,0,normal.left,normal.top,normal.right-normal.left,normal.bottom-normal.top,SWP_NOZORDER|SWP_NOACTIVATE,0};
        SetWindowPosImpl(c,wp);
        ShowWindowImpl(c,hwnd,show);
        c.ret(1);});
    // SetWindowPos(hwnd, after, x, y, cx, cy, flags) on a window of this thread.
    U("SetWindowPos",[](Win32Call& c){
        const uint64_t hwnd=c.arg(0);
        {std::lock_guard<std::mutex> lock(mutex);if(WindowOf(hwnd).tid!=c.win.threadId())Stop("SetWindowPos of another thread's window");}
        const uint32_t flags=uint32_t(c.arg(6));
        if(flags&SWP_ASYNCWINDOWPOS)Stop("SWP_ASYNCWINDOWPOS");
        WindowPos wp{hwnd,c.arg(1),int32_t(c.arg(2)),int32_t(c.arg(3)),int32_t(c.arg(4)),int32_t(c.arg(5)),flags,0};
        c.ret(SetWindowPosImpl(c,wp));});
    // SetWindowLongPtrW / SetWindowLongW (win32u set_window_long) and GetWindowLongPtrW / GetWindowLongW
    // (get_window_long_size) for windows of this thread: GWL_STYLE (WM_STYLECHANGING, the top-level's
    // WS_CLIPSIBLINGS, the server's fix_exstyle, WM_STYLECHANGED), GWL_EXSTYLE (WS_EX_TOPMOST kept), GWLP_USERDATA,
    // GWLP_ID, GWLP_HINSTANCE and the extra bytes. GWLP_WNDPROC and GWLP_HWNDPARENT stop.
    auto setLong=[](Win32Call& c,int32_t offset,uint64_t value,uint32_t size)->uint64_t {
        const uint64_t hwnd=c.arg(0);
        {std::lock_guard<std::mutex> lock(mutex);
         if(!windows.count(hwnd)) {c.win.setLastError(1400);return 0;}  // ERROR_INVALID_WINDOW_HANDLE
         if(WindowOf(hwnd).tid!=c.win.threadId())Stop("SetWindowLong of another thread's window");}
        struct {uint32_t oldStyle,newStyle;} style{};
        switch(offset) {
        case -16: {  // GWL_STYLE
            {std::lock_guard<std::mutex> lock(mutex);style={WindowOf(hwnd).style,uint32_t(value)};}
            Send(c,hwnd,0x7C,uint64_t(-16),uint64_t(uintptr_t(&style)));  // WM_STYLECHANGING
            std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);
            uint32_t v=style.newStyle|WS_CLIPSIBLINGS;  // a top-level window keeps WS_CLIPSIBLINGS
            if(w.style&WS_MINIMIZE)v|=WS_MINIMIZE;
            value=v;break;}
        case -20: {  // GWL_EXSTYLE
            {std::lock_guard<std::mutex> lock(mutex);style={WindowOf(hwnd).exStyle,uint32_t(value)};}
            Send(c,hwnd,0x7C,uint64_t(-20),uint64_t(uintptr_t(&style)));
            std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);
            uint32_t v=(style.newStyle&~WS_EX_TOPMOST)|(w.exStyle&WS_EX_TOPMOST);
            if((v&WS_EX_DLGMODALFRAME)||(!(v&WS_EX_STATICEDGE)&&(w.style&(WS_DLGFRAME|WS_THICKFRAME))))v|=WS_EX_WINDOWEDGE;else v&=~WS_EX_WINDOWEDGE;
            value=v;break;}
        case -4: case -8: Stop("SetWindowLong of the window procedure or owner");
        case -12: case -6: case -21: break;  // GWLP_ID, GWLP_HINSTANCE, GWLP_USERDATA
        default: {
            std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);
            if(offset<0||offset>int32_t(w.extra.size())-int32_t(size)) {c.win.setLastError(1413);return 0;}  // ERROR_INVALID_INDEX
            uint64_t old=0;std::memcpy(&old,w.extra.data()+offset,size);
            if(old==(size==8?value:uint64_t(uint32_t(value))))return old;
            std::memcpy(w.extra.data()+offset,&value,size);
            return old;}
        }
        uint64_t old=0;bool visibility=false,madeVisible=false;
        {
            std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);
            switch(offset) {
            case -16: {
                old=w.style;const uint32_t ns=uint32_t(value);
                visibility=((old^ns)&WS_VISIBLE)!=0;
                w.style=ns;
                uint32_t ex=w.exStyle;
                if((ex&WS_EX_DLGMODALFRAME)||(!(ex&WS_EX_STATICEDGE)&&(ns&(WS_DLGFRAME|WS_THICKFRAME))))ex|=WS_EX_WINDOWEDGE;else ex&=~WS_EX_WINDOWEDGE;
                w.exStyle=ex;madeVisible=visibility&&(ns&WS_VISIBLE);
                break;}
            case -20: old=w.exStyle;w.exStyle=uint32_t(value);break;
            case -12: old=w.id;w.id=value;break;
            case -6: old=w.instance;w.instance=value;break;
            case -21: old=w.userdata;w.userdata=value;break;
            }
            if(offset==-16&&w.sdl)SDL_SetWindowBordered(w.sdl,!Undecorated(w.style,w.exStyle));  // the driver's SetWindowStyle
        }
        if(offset==-20&&((style.oldStyle^style.newStyle)&0x80000))Stop("a layered window");
        if(visibility)Stop("SetWindowLong changing WS_VISIBLE");
        (void)madeVisible;
        if(offset==-16||offset==-20) {
            style.oldStyle=uint32_t(old);style.newStyle=uint32_t(value);
            Send(c,hwnd,0x7D,uint64_t(int64_t(offset)),uint64_t(uintptr_t(&style)));  // WM_STYLECHANGED
        }
        return old;
    };
    U("SetWindowLongPtrW",[setLong](Win32Call& c){c.ret(setLong(c,int32_t(c.arg(1)),c.arg(2),8));});
    U("SetWindowLongW",[setLong](Win32Call& c){
        const int32_t offset=int32_t(c.arg(1));
        if(offset==-4||offset==-6||offset==-8) {c.win.setLastError(1413);c.ret(0);return;}
        c.ret(uint64_t(int64_t(int32_t(setLong(c,offset,uint64_t(int64_t(int32_t(c.arg(2)))),4)))));});
    auto getLong=[](Win32Call& c,int32_t offset,uint32_t size)->uint64_t {
        std::lock_guard<std::mutex> lock(mutex);
        auto it=windows.find(c.arg(0));
        if(it==windows.end()) {c.win.setLastError(1400);return 0;}
        Window& w=it->second;
        if(offset>=0) {
            if(offset>int32_t(w.extra.size())-int32_t(size)) {c.win.setLastError(1413);return 0;}
            uint64_t v=0;std::memcpy(&v,w.extra.data()+offset,size);return v;
        }
        switch(offset) {
        case -21: return w.userdata;
        case -16: return w.style;
        case -20: return w.exStyle;
        case -12: return w.id;
        case -6: return w.instance;
        }
        Stop("GetWindowLong offset "+std::to_string(offset));
    };
    U("GetWindowLongPtrW",[getLong](Win32Call& c){c.ret(getLong(c,int32_t(c.arg(1)),8));});
    U("GetWindowLongW",[getLong](Win32Call& c){c.ret(uint64_t(int64_t(int32_t(getLong(c,int32_t(c.arg(1)),4)))));});
    // GetMessageW(msg, hwnd, first, last): waits for the next message (PeekOne's order); 0 for WM_QUIT.
    U("GetMessageW",[](Win32Call& c){
        const uint64_t hwnd=c.arg(1);const uint32_t first=uint32_t(c.arg(2)),last=uint32_t(c.arg(3));
        if(hwnd&&hwnd!=~0ull) {std::lock_guard<std::mutex> lock(mutex);if(!windows.count(hwnd)) {c.win.setLastError(1400);c.ret(0xffffffffu);return;}}
        if(hwnd==~0ull)Stop("GetMessageW of thread messages only");
        Msg m;
        for(;;) {
            if(PeekOne(c,hwnd,first,last,true,m))break;
            std::unique_lock<std::mutex> lock(mutex);
            Queue& q=QueueOf(c.win.threadId());
            queueChanged.wait(lock,[&]{return !q.sent.empty()||!q.posted.empty()||q.quit;});
        }
        WriteMsg(c,c.arg(0),m);
        c.ret(m.message!=0x12);});
    // PeekMessageW(msg, hwnd, first, last, flags): PM_REMOVE 1; PM_NOYIELD 2 ignored; other flags stop.
    U("PeekMessageW",[](Win32Call& c){
        const uint32_t flags=uint32_t(c.arg(4));
        if(flags&~3u)Stop("PeekMessageW flags "+std::to_string(flags));
        if(c.arg(1)==~0ull)Stop("PeekMessageW of thread messages only");
        Msg m;
        if(!PeekOne(c,c.arg(1),uint32_t(c.arg(2)),uint32_t(c.arg(3)),flags&1,m)) {c.ret(0);return;}
        WriteMsg(c,c.arg(0),m);c.ret(1);});
    // PostMessageW(hwnd, msg, wp, lp): to the window's thread (0: this thread). Messages carrying pointers stop.
    U("PostMessageW",[](Win32Call& c){
        const uint64_t hwnd=c.arg(0);const uint32_t msg=uint32_t(c.arg(1));
        if(msg<0x400&&msg!=0x10&&msg!=0x12)Stop("PostMessageW of system message "+Hex(msg));
        uint32_t tid=c.win.threadId();
        if(hwnd) {
            if(hwnd==0xffff)Stop("PostMessageW broadcast");
            std::lock_guard<std::mutex> lock(mutex);
            auto it=windows.find(hwnd);if(it==windows.end()) {c.win.setLastError(1400);c.ret(0);return;}
            tid=it->second.tid;
        }
        c.ret(Post(c,tid,hwnd,msg,c.arg(2),c.arg(3)));});
    // PostThreadMessageW(thread, msg, wp, lp)
    U("PostThreadMessageW",[](Win32Call& c){
        const uint32_t msg=uint32_t(c.arg(1));
        if(msg<0x400&&msg!=0x12)Stop("PostThreadMessageW of system message "+Hex(msg));
        c.ret(Post(c,uint32_t(c.arg(0)),0,msg,c.arg(2),c.arg(3)));});
    // PostQuitMessage(code): the queue's quit flag.
    U("PostQuitMessage",[](Win32Call& c){
        {std::lock_guard<std::mutex> lock(mutex);Queue& q=QueueOf(c.win.threadId());q.quit=true;q.quitCode=c.arg(0);}
        queueChanged.notify_all();});
    // SendMessageW(hwnd, msg, wp, lp): the window's procedure, on its thread.
    U("SendMessageW",[](Win32Call& c){
        const uint64_t hwnd=c.arg(0);
        if(hwnd==0xffff)Stop("SendMessageW broadcast");
        {std::lock_guard<std::mutex> lock(mutex);if(!windows.count(hwnd)) {c.win.setLastError(1400);c.ret(0);return;}}
        c.ret(Send(c,hwnd,uint32_t(c.arg(1)),c.arg(2),c.arg(3)));});
    // TranslateMessage(msg): key messages make character messages (stops until input is delivered); others FALSE.
    U("TranslateMessage",[](Win32Call& c){
        const uint32_t m=Rd<uint32_t>(c.arg(0)+8);
        if(m==0x100||m==0x101||m==0x104||m==0x105)Stop("TranslateMessage of a key message");
        c.ret(0);});
    // DispatchMessageW(msg): the window's procedure; after WM_PAINT the window's remaining non-client/erase
    // update is processed (RDW_ERASENOW).
    U("DispatchMessageW",[](Win32Call& c){
        const uint64_t p=c.arg(0);
        const uint64_t hwnd=Rd<uint64_t>(p);const uint32_t m=Rd<uint32_t>(p+8);
        if(m==0x113||m==0x118)Stop("DispatchMessageW of a timer message");
        if(!hwnd) {c.ret(0);return;}
        {std::lock_guard<std::mutex> lock(mutex);if(!windows.count(hwnd)) {c.win.setLastError(1400);c.ret(0);return;}}
        const uint64_t r=Send(c,hwnd,m,Rd<uint64_t>(p+16),Rd<uint64_t>(p+24));
        if(m==0x0F)EraseNow(c,hwnd);
        c.ret(r);});
    // BeginPaint(hwnd, PAINTSTRUCT): the update region taken (WM_NCPAINT / WM_ERASEBKGND sent when still needed),
    // the window validated; EndPaint releases the DC.
    U("BeginPaint",[](Win32Call& c){
        const uint64_t hwnd=c.arg(0),ps=c.arg(1);
        EraseNow(c,hwnd);
        Rect r;
        {std::lock_guard<std::mutex> lock(mutex);Window& w=WindowOf(hwnd);w.update=0;r=w.client;}
        const uint64_t dc=NewUserHandle();
        Wr<uint64_t>(ps,dc);Wr<uint32_t>(ps+8,0);  // fErase: erased already
        Wr<int32_t>(ps+12,0);Wr<int32_t>(ps+16,0);Wr<int32_t>(ps+20,r.right-r.left);Wr<int32_t>(ps+24,r.bottom-r.top);
        std::memset(reinterpret_cast<void*>(ps+28),0,72-28);
        c.ret(dc);});
    U("EndPaint",[](Win32Call& c){c.ret(1);});
    // GetForegroundWindow: win32u NtUserGetForegroundWindow, the server's foreground window (set_foreground_window)
    U("GetForegroundWindow",[](Win32Call& c){std::lock_guard<std::mutex> lock(mutex);c.ret(foreground);});
    // GetCursorInfo(info): the foreground thread input's cursor and show count (CURSOR_SHOWING when >= 0; no
    // foreground thread: no cursor, showing), the cursor position from the display (SDL's global mouse state).
    U("GetCursorInfo",[](Win32Call& c){
        const uint64_t info=c.arg(0);
        if(!info) {c.ret(0);return;}
        uint64_t cursor=0;uint32_t flags=1;
        {std::lock_guard<std::mutex> lock(mutex);
         if(foreground) {ThreadInput& t=inputs[WindowOf(foreground).tid];cursor=t.cursor;flags=t.cursorCount>=0?1:0;}}
        int32_t x,y;CursorPos(x,y);
        Wr<uint32_t>(info+4,flags);Wr<uint64_t>(info+8,cursor);Wr<int32_t>(info+16,x);Wr<int32_t>(info+20,y);
        c.ret(1);});
    // ClipCursor(rect): the server's clip rectangle (an inverted rect fails); the X11 driver confines the pointer,
    // which this platform does not (no visible effect on the program but GetClipCursor, not imported).
    // GetPhysicalCursorPos = GetCursorPos (user32's sysparams.c) = NtUserGetCursorPos: the driver's pointer position
    // (as GetCursorInfo above), FALSE for a null point.
    U("GetPhysicalCursorPos",[](Win32Call& c){
        if(!c.arg(0)) {c.ret(0);return;}
        int32_t x,y;CursorPos(x,y);Wr<int32_t>(c.arg(0),x);Wr<int32_t>(c.arg(0)+4,y);c.ret(1);});
    // ScreenToClient as win32u's screen_to_client: the offset from the desktop to the window's client origin (the
    // program's windows are top-level, unmirrored, at the system DPI); no window: ERROR_INVALID_WINDOW_HANDLE.
    U("ScreenToClient",[](Win32Call& c){
        if(!c.arg(0)) {c.win.setLastError(1400);c.ret(0);return;}
        const Rect r=ClientRect(c.arg(0));
        const uint64_t p=c.arg(1);
        Wr<int32_t>(p,Rd<int32_t>(p)-r.left);Wr<int32_t>(p+4,Rd<int32_t>(p+4)-r.top);c.ret(1);});
    // ClientToScreen as win32u's client_to_screen: the inverse offset.
    U("ClientToScreen",[](Win32Call& c){
        if(!c.arg(0)) {c.win.setLastError(1400);c.ret(0);return;}
        const Rect r=ClientRect(c.arg(0));
        const uint64_t p=c.arg(1);
        Wr<int32_t>(p,Rd<int32_t>(p)+r.left);Wr<int32_t>(p+4,Rd<int32_t>(p+4)+r.top);c.ret(1);});
    U("PhysicalToLogicalPoint",[](Win32Call& c){c.ret(1);});  // user32's sysparams.c: TRUE, the point unchanged
    U("ClipCursor",[](Win32Call& c){
        const uint64_t r=c.arg(0);
        if(r&&(Rd<int32_t>(r)>Rd<int32_t>(r+8)||Rd<int32_t>(r+4)>Rd<int32_t>(r+12))) {c.ret(0);return;}
        c.ret(1);});
    // SetCursor(cursor) / ShowCursor(show): this thread input's cursor and display count.
    U("SetCursor",[](Win32Call& c){
        std::lock_guard<std::mutex> lock(mutex);ThreadInput& t=inputs[c.win.threadId()];
        const uint64_t old=t.cursor;t.cursor=c.arg(0);c.ret(old);});
    U("ShowCursor",[](Win32Call& c){
        std::lock_guard<std::mutex> lock(mutex);ThreadInput& t=inputs[c.win.threadId()];
        t.cursorCount+=c.arg(0)?1:-1;c.ret(uint32_t(t.cursorCount));});
    // SetFocus(hwnd): win32u NtUserSetFocus for a top-level window of this thread.
    U("SetFocus",[](Win32Call& c){
        const uint64_t hwnd=c.arg(0);
        if(!hwnd)Stop("SetFocus(0)");
        c.ret(SetFocusImpl(c,hwnd));});
    // AdjustWindowRect(rect, style, menu) = AdjustWindowRectEx(..., ex style 0) at the system DPI. Proton's
    // win32u under gamescope ("steamcompmgr") leaves the rect as is (undecorated windows) unless the window is a
    // popup tool window (or one of the listed SteamGameIds, not MSM2's); that other path stops.
    auto adjust=[](Win32Call& c,uint32_t ex) {
        const uint32_t style=uint32_t(c.arg(1));
        if((style&0x80000000u)&&(ex&0x80))Stop("AdjustWindowRect of a popup tool window (Wine's frame metrics)");
        c.ret(1);};
    // GetClientRect as win32u's get_client_rect (COORDS_CLIENT) for a window of the program (not mirrored, system DPI):
    // the client rect offset to its own origin.
    U("GetClientRect",[](Win32Call& c){
        const Rect r=ClientRect(c.arg(0));
        const uint64_t p=c.arg(1);
        Wr<int32_t>(p,0);Wr<int32_t>(p+4,0);Wr<int32_t>(p+8,r.right-r.left);Wr<int32_t>(p+12,r.bottom-r.top);
        c.ret(1);});
    U("AdjustWindowRect",[adjust](Win32Call& c){adjust(c,0);});
    U("AdjustWindowRectEx",[adjust](Win32Call& c){adjust(c,uint32_t(c.arg(3)));});
}
}  // namespace tse
