// Real SDL/Vulkan window, foreign-image presentation and event-boundary regression.
#include "tse/platform_window.h"
#include "tse/renderer.h"
#include "vk.h"
#include <SDL3/SDL.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>
#include <bit>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <future>
#include <chrono>
using namespace tse;
namespace {
void demand(bool condition,const char* message) {if(!condition)throw std::runtime_error(std::string(message)+": "+SDL_GetError());}
}
int main(int argc,char** argv) try {
    if(!std::getenv("DISPLAY")) {
        std::puts("platform_window_test requires an actual X11 display (e.g. xvfb-run)");return 77;
    }
    const std::filesystem::path output=argc>1?argv[1]:"data/scratch/engine-render/window";
    std::filesystem::create_directories(output);
    PlatformVideo video;
    PlatformExecutor executor;
    // Independent requests bracket the backend's query in the actual server
    // clock domain, including before the application has any SDL window.
    auto* clockObserver=XOpenDisplay(nullptr);demand(clockObserver,"server clock observer");
    const auto clockWindow=XCreateWindow(clockObserver,DefaultRootWindow(clockObserver),0,0,1,1,0,0,InputOnly,nullptr,0,nullptr);
    const auto clockProperty=XInternAtom(clockObserver,"_TSE_CLOCK_OBSERVER",False);
    XSelectInput(clockObserver,clockWindow,PropertyChangeMask);
    const auto observedClock=[&] {
        const unsigned char value=0;
        XChangeProperty(clockObserver,clockWindow,clockProperty,XA_INTEGER,8,PropModeReplace,&value,1);
        XSync(clockObserver,False);XEvent event;
        demand(XCheckTypedWindowEvent(clockObserver,clockWindow,PropertyNotify,&event),"observer clock response");
        demand(event.xproperty.atom==clockProperty&&event.xproperty.state==PropertyNewValue,"observer clock provenance");
        return uint32_t(event.xproperty.time);
    };
    const auto bracketClock=[&] {
        const auto before=observedClock();const auto actual=video.nativeClock();const auto after=observedClock();
        demand(actual&&actual->clock==WindowEventClock::X11ServerMilliseconds,"server clock unavailable");
        demand(uint32_t(actual->timestampMs-before)<=uint32_t(after-before),"native clock outside independent server bracket");
        return actual->timestampMs;
    };
    const auto firstClock=bracketClock();
    for(int i=0;i<24;++i){SDL_Delay(1);bracketClock();}
    const auto lastClock=bracketClock();
    demand(uint32_t(lastClock-firstClock)>0&&uint32_t(lastClock-firstClock)<10000,"server clock did not advance");
    {
        PlatformVideo second;const auto a=second.nativeClock();const auto b=video.nativeClock();
        demand(a&&b&&uint32_t(b->timestampMs-a->timestampMs)<10000,"shared server clock owner");
    }
    bracketClock(); // destroying one video owner must preserve the other's clock connection
    auto clockWorker=std::async(std::launch::async,[&] {
        bool rejected=false;try{video.nativeClock();}catch(const std::runtime_error&){rejected=true;}
        demand(rejected,"direct worker clock query accepted");
        std::optional<WindowClockSample> result;executor.invoke([&]{result=video.nativeClock();});
        demand(result&&result->clock==WindowEventClock::X11ServerMilliseconds,"marshalled server clock missing");
    });
    while(clockWorker.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)executor.pump(10);
    clockWorker.get();
    XDestroyWindow(clockObserver,clockWindow);XCloseDisplay(clockObserver);
    std::printf("native server clock: 27 independent brackets, pre-window/shared-owner/worker contracts, elapsed%u ms PASS\n",uint32_t(lastClock-firstClock));
    demand(!video.displays().empty(),"display enumeration before native window creation");
    GraphicsDevice owner(video.instanceExtensions());
    const auto device=owner.handle();
    PlatformWindow window({"trevorswing platform service",192,108,32,48,false,false,true,false});
    demand(window.handle()!=nullptr,"actual window missing");
    const auto windowProperties=SDL_GetWindowProperties(static_cast<SDL_Window*>(window.handle()));
    auto* xDisplay=static_cast<Display*>(SDL_GetPointerProperty(windowProperties,SDL_PROP_WINDOW_X11_DISPLAY_POINTER,nullptr));
    const auto xWindow=static_cast<::Window>(SDL_GetNumberProperty(windowProperties,SDL_PROP_WINDOW_X11_WINDOW_NUMBER,0));
    demand(xDisplay&&xWindow,"X11 observation requires SDL x11 driver");
    const auto display=window.display();
    demand(display.bounds.width>0&&display.bounds.height>0&&display.usable.width>0&&display.contentScale>0,"actual display geometry");
    {
        // The translated graphics worker retains its guest turn while waiting;
        // real SDL creation, queries and destruction execute on the UI owner.
        auto worker=std::async(std::launch::async,[&] {
            std::unique_ptr<PlatformWindow> second;
            executor.invoke([&]{second=std::make_unique<PlatformWindow>(WindowSpec{
                "second owned window",64,64,{}, {},true,false,false,false});});
            WindowRect rectangle{};void* handle=nullptr;
            executor.invoke([&]{rectangle=second->rectangle();handle=second->handle();});
            const bool correct=handle!=window.handle()&&rectangle.width==64&&rectangle.height==64;
            executor.invoke([&]{second.reset();});
            demand(correct,"marshalled actual window identity/size");
        });
        while(worker.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready)executor.pump(10);
        worker.get();
    }
    demand(SDL_GetWindowFromID(SDL_GetWindowID(static_cast<SDL_Window*>(window.handle())))==window.handle(),"secondary destruction invalidated window");
    vk::Context context({},true,&device);
    auto small=context.image(VK_FORMAT_R8G8B8A8_UNORM,64,36,1,
        VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
    auto large=context.image(VK_FORMAT_R8G8B8A8_UNORM,128,72,1,
        VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
    const std::array<std::array<uint8_t,3>,6> colours{{{255,0,0},{0,255,0},{0,0,255},{0,0,255},{255,0,255},{0,255,255}}};
    VkImageLayout smallLayout=VK_IMAGE_LAYOUT_UNDEFINED,largeLayout=VK_IMAGE_LAYOUT_UNDEFINED;
    uint64_t checked=0;
    {
        WindowPresenter presenter(window,device,false);
        auto* screen=static_cast<SDL_Renderer*>(presenter.uiRenderer());
        for(unsigned n=0;n<6;++n) {
            if(n==2){window.size(256,144);demand(SDL_SyncWindow(static_cast<SDL_Window*>(window.handle())),"window resize synchronization");}
            while(PlatformWindow::pollEvent()){}
            const auto size=window.rectangle();
            demand(size.width==(n<2?192:256)&&size.height==(n<2?108:144),"actual resized client size");
            auto& target=n<2?small:large;auto& layout=n<2?smallLayout:largeLayout;
            if(n!=3) {
                const auto cb=context.begin();
                vk::transition(cb,target.img,VK_IMAGE_ASPECT_COLOR_BIT,layout,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_READ_BIT|VK_ACCESS_2_MEMORY_WRITE_BIT,
                    VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT);
                VkClearColorValue colour{};for(unsigned c=0;c<3;++c)colour.float32[c]=colours[n][c]/255.f;colour.float32[3]=1;
                const VkImageSubresourceRange sub{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
                vkCmdClearColorImage(cb,target.img,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&colour,1,&sub);
                vk::transition(cb,target.img,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                    VK_PIPELINE_STAGE_2_TRANSFER_BIT,VK_ACCESS_2_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,VK_ACCESS_2_SHADER_READ_BIT);
                context.submitWait(cb);layout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                presenter.draw(reinterpret_cast<uint64_t>(target.img),target.width,target.height);
            }else presenter.draw(); // retained frame while simulation is paused
            demand(SDL_SetRenderDrawColor(screen,255,255,255,255),"UI colour");
            const SDL_FRect box{float(size.width/4),float(size.height/4),float(size.width/2),float(size.height/2)};
            demand(SDL_RenderFillRect(screen,&box),"UI overlay");
            presenter.present();
            VK(vkQueueWaitIdle(context.queue));
            // Observe the actual window after presentation. SDL_RenderReadPixels is invalid
            // on its current Vulkan swapchain (no TRANSFER_SRC usage), so it is not used.
            std::vector<uint8_t> rgba(size_t(size.width)*size.height*4);
            bool matched=false;
            const auto deadline=SDL_GetTicks()+1000;
            do {
                XSync(xDisplay,False);
                XImage* pixels=XGetImage(xDisplay,xWindow,0,0,size.width,size.height,AllPlanes,ZPixmap);
                demand(pixels,"X11 presented pixels");matched=true;
                const std::array<unsigned long,3> masks{pixels->red_mask,pixels->green_mask,pixels->blue_mask};
                for(int y=0;y<size.height;++y)for(int x=0;x<size.width;++x) {
                    const auto value=XGetPixel(pixels,x,y);
                    const bool white=x>=size.width/4&&x<3*size.width/4&&y>=size.height/4&&y<3*size.height/4;
                    auto* p=rgba.data()+(size_t(y)*size.width+x)*4;
                    for(unsigned c=0;c<3;++c) {
                        demand(masks[c]!=0,"X11 missing RGB mask");
                        const auto shift=std::countr_zero(masks[c]);
                        p[c]=uint8_t(((value&masks[c])>>shift)*255/(masks[c]>>shift));
                        matched &= p[c]==(white?255:colours[n][c]);
                    }
                    p[3]=255;
                }
                XDestroyImage(pixels);
                if(!matched)SDL_Delay(1); // presentation completion is asynchronous to queue completion
            }while(!matched&&SDL_GetTicks()<deadline);
            demand(matched,"actual presented foreign image/UI pixel mismatch");
            checked+=uint64_t(size.width)*size.height*3;
            const auto file=output/("frame"+std::to_string(n)+".png");
            demand(stbi_write_png(file.c_str(),size.width,size.height,4,rgba.data(),size.width*4),"PNG save");
        }
    }
    context.destroy(small);context.destroy(large);
    // Real queue conversion; synthetic key is isolated from OS and does not request guest execution.
    while(PlatformWindow::pollEvent()){}
    SDL_Event key{};key.type=SDL_EVENT_KEY_DOWN;key.key.windowID=SDL_GetWindowID(static_cast<SDL_Window*>(window.handle()));
    key.key.key=SDLK_A;key.key.scancode=SDL_SCANCODE_A;key.key.mod=SDL_KMOD_LSHIFT;key.key.repeat=true;
    demand(SDL_PushEvent(&key),"key queue");
    video.pumpEvents();
    SDL_Event retained{};
    demand(SDL_PeepEvents(&retained,1,SDL_PEEKEVENT,SDL_EVENT_KEY_DOWN,SDL_EVENT_KEY_DOWN)==1&&
           retained.key.windowID==key.key.windowID&&retained.key.scancode==key.key.scancode,
           "nonconsuming UI pump lost queued input");
    auto rejectedPump=std::async(std::launch::async,[&] {
        try {video.pumpEvents();return false;}catch(const std::exception&) {return true;}
    });
    demand(rejectedPump.get(),"worker pumped UI events directly");
    bool got=false;
    for(int i=0;i<50&&!got;++i)if(auto event=PlatformWindow::waitEvent(10)) {
        if(event->kind==WindowEventKind::KeyDown) {
            demand(event->window==window.handle()&&event->a==SDLK_A&&event->b==SDL_SCANCODE_A&&event->c==SDL_KMOD_LSHIFT&&event->d==1,"key event fields");
            demand(event->timestampNs!=0&&!event->native,"synthetic key acquired native provenance");got=true;
        }
    }
    demand(got,"event wait lost queued key");
    // X11 is an independent observer of requested SDL pointer/focus operations.
    XSetInputFocus(xDisplay,xWindow,RevertToParent,CurrentTime);XSync(xDisplay,False);
    window.warpPointer(19,23);
    bool positioned=false;
    for(int i=0;i<100&&!positioned;++i) {
        while(PlatformWindow::pollEvent()){}
        ::Window root,child;int rx,ry,wx,wy;unsigned mask;
        demand(XQueryPointer(xDisplay,xWindow,&root,&child,&rx,&ry,&wx,&wy,&mask),"X11 pointer query");
        const auto local=video.pointer(false),global=video.pointer(true);
        positioned=wx==19&&wy==23&&local.x==19&&local.y==23&&global.x==rx&&global.y==ry;
        if(!positioned)SDL_Delay(1);
    }
    demand(positioned,"SDL local/global pointer disagrees with actual X11 position");
    for(const auto point:std::array<std::array<int,2>,3>{{{0,0},{19,23},{-40,500}}}) {
        int sx,sy;::Window child;
        demand(XTranslateCoordinates(xDisplay,xWindow,DefaultRootWindow(xDisplay),point[0],point[1],&sx,&sy,&child),"X11 coordinate conversion");
        demand(window.clientToScreen(point[0],point[1])==std::array<int,2>{sx,sy},"client to screen mismatch");
        demand(window.screenToClient(sx,sy)==point,"screen to client mismatch");
    }
    // Real X11 server key state; SDL_PushEvent does not update the keyboard state array.
    const auto keycode=XKeysymToKeycode(xDisplay,XK_a);
    demand(XTestFakeKeyEvent(xDisplay,keycode,True,CurrentTime),"X11 key down");XSync(xDisplay,False);
    bool down=false;for(int i=0;i<100&&!down;++i){video.pumpEvents();down=SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_A];if(!down)SDL_Delay(1);}
    demand(down,"actual keyboard press missing");
    demand(XTestFakeKeyEvent(xDisplay,keycode,False,CurrentTime),"X11 key up");XSync(xDisplay,False);
    for(int i=0;i<100&&down;++i){down=video.keyDown(SDL_SCANCODE_A);if(down)SDL_Delay(1);}
    demand(!down,"actual keyboard release missing");
    // Observe the very same server key event on an independent connection.
    // Move the pointer before SDL pumps, then again before the queued key is
    // consumed: neither later location may replace XKeyEvent's root position.
    {
        auto* observer=XOpenDisplay(DisplayString(xDisplay));demand(observer,"native event observer");
        XSelectInput(observer,xWindow,KeyPressMask|KeyReleaseMask);XSync(observer,False);
        while(PlatformWindow::pollEvent()){}
        window.warpPointer(19,23);XSync(xDisplay,False);
        demand(XTestFakeKeyEvent(xDisplay,keycode,True,CurrentTime),"delayed native key press");XSync(xDisplay,False);
        XKeyEvent original{};bool observed=false;
        const auto deadline=SDL_GetTicks()+1000;
        while(!observed&&SDL_GetTicks()<deadline) {
            while(XPending(observer)) {
                XEvent event;XNextEvent(observer,&event);
                if(event.type==KeyPress&&event.xkey.keycode==keycode){original=event.xkey;observed=true;}
            }
            if(!observed)SDL_Delay(1);
        }
        demand(observed&&original.time!=0,"independent native key event missing");
        const auto currentClock=video.nativeClock();
        demand(currentClock&&uint32_t(currentClock->timestampMs-uint32_t(original.time))<10000,
               "current clock and original key use different domains");
        window.warpPointer(45,41);XSync(xDisplay,False);
        video.pumpEvents(); // captures the native event while leaving its SDL queue entry
        window.warpPointer(65,61);XSync(xDisplay,False);
        bool matched=false;
        for(int i=0;i<100&&!matched;++i) {
            while(auto event=PlatformWindow::pollEvent()) {
                if(event->kind!=WindowEventKind::KeyDown||event->b!=SDL_SCANCODE_A)continue;
                demand(event->native&&event->native->clock==WindowEventClock::X11ServerMilliseconds,
                       "actual queued key lacks native provenance");
                demand(event->native->timestampMs==uint32_t(original.time)&&
                       event->native->globalPointer==std::array<int32_t,2>{original.x_root,original.y_root},
                       "queued native time/pointer changed after later warps");
                demand(event->timestampNs!=0,"SDL processing timestamp missing");matched=true;
                std::printf("native queued key: X11 time=%u point=%d,%d SDL processing=%llu ns\n",
                    event->native->timestampMs,original.x_root,original.y_root,
                    static_cast<unsigned long long>(event->timestampNs));
            }
            if(!matched)SDL_Delay(1);
        }
        demand(XTestFakeKeyEvent(xDisplay,keycode,False,CurrentTime),"delayed key release");XSync(xDisplay,False);
        bool held=true;for(int i=0;i<100&&held;++i){held=video.keyDown(SDL_SCANCODE_A);if(held)SDL_Delay(1);}
        XCloseDisplay(observer);
        demand(!held,"delayed native key release missing");
        demand(matched,"delayed native key was not consumed");
        // A worker-posted key has no native OS event, even with a real window.
        SDL_Event synthetic=key;synthetic.key.timestamp=0;
        auto post=std::async(std::launch::async,[&]{return SDL_PushEvent(&synthetic);});
        demand(post.get(),"worker synthetic key queue");
        matched=false;
        while(const auto event=PlatformWindow::pollEvent())if(event->kind==WindowEventKind::KeyDown) {
            demand(!event->native,"worker synthetic key inherited native pointer/time");matched=true;
        }
        demand(matched,"worker synthetic key missing");
        SDL_Event focus{};focus.type=SDL_EVENT_WINDOW_FOCUS_GAINED;
        focus.window.windowID=key.key.windowID;demand(SDL_PushEvent(&focus),"focus metadata queue");
        matched=false;
        while(const auto event=PlatformWindow::pollEvent())if(event->kind==WindowEventKind::FocusGained) {
            demand(!event->native,"focus event acquired an invented native point");matched=true;
        }
        demand(matched,"focus metadata event missing");
        std::puts("native key ingress time/pointer, delayed queue, worker/focus unavailability PASS");
    }
    XKeyEvent lookup{};lookup.display=xDisplay;lookup.keycode=keycode;
    demand(video.keycode(SDL_SCANCODE_A)==uint32_t(XLookupKeysym(&lookup,0)),"server keycode mapping");
    demand(video.keycode(SDL_SCANCODE_A,SDL_KMOD_SHIFT)==uint32_t(XLookupKeysym(&lookup,1)),"server shifted mapping");
    int symbolsPerKey;KeySym* originalSymbols=XGetKeyboardMapping(xDisplay,keycode,1,&symbolsPerKey);
    demand(originalSymbols&&symbolsPerKey>=2,"server keymap read");
    std::vector<KeySym> changedSymbols(originalSymbols,originalSymbols+symbolsPerKey);
    changedSymbols[0]=XK_q;changedSymbols[1]=XK_Q;
    while(PlatformWindow::pollEvent()){}
    XChangeKeyboardMapping(xDisplay,keycode,symbolsPerKey,changedSymbols.data(),1);XSync(xDisplay,False);
    bool mapChanged=false;
    for(int i=0;i<100&&!mapChanged;++i) {
        while(const auto event=PlatformWindow::pollEvent())mapChanged|=event->kind==WindowEventKind::KeymapChanged;
        if(!mapChanged)SDL_Delay(1);
    }
    demand(mapChanged&&video.keycode(SDL_SCANCODE_A)==XK_q&&
           video.keycode(SDL_SCANCODE_A,SDL_KMOD_SHIFT)==XK_Q,"actual keymap change missing");
    XChangeKeyboardMapping(xDisplay,keycode,symbolsPerKey,originalSymbols,1);XFree(originalSymbols);XSync(xDisplay,False);
    for(int i=0;i<100&&video.keycode(SDL_SCANCODE_A)!=XK_a;++i)SDL_Delay(1);
    demand(video.keycode(SDL_SCANCODE_A)==XK_a,"server keymap restoration");
    bool invalid=false;try{video.keyDown(UINT32_MAX);}catch(const std::invalid_argument&){invalid=true;}
    demand(invalid,"out-of-range scancode accepted");
    invalid=false;try{video.keycode(UINT32_MAX);}catch(const std::invalid_argument&){invalid=true;}
    demand(invalid,"out-of-range mapping scancode accepted");
    std::array<uint8_t,16> icon{255,0,0,255,0,255,0,255,0,0,255,255,255,255,255,255};window.icon(icon,2,2,8);
    // Independent X11 icon property: width,height followed by ARGB words, copied from caller data.
    icon.fill(0);XSync(xDisplay,False);
    Atom type;int format;unsigned long count,remaining;unsigned char* property=nullptr;
    demand(XGetWindowProperty(xDisplay,xWindow,XInternAtom(xDisplay,"_NET_WM_ICON",False),0,32,False,AnyPropertyType,
                               &type,&format,&count,&remaining,&property)==Success,"actual icon property");
    demand(format==32&&count==6&&property,"actual icon shape");
    const auto* words=reinterpret_cast<unsigned long*>(property);
    demand(words[0]==2&&words[1]==2&&uint32_t(words[2])==0xffff0000&&uint32_t(words[3])==0xff00ff00&&uint32_t(words[4])==0xff0000ff&&uint32_t(words[5])==0xffffffff,"icon asset copy/colour");
    XFree(property);

    demand(video.keyboardFocus()==window.handle()&&video.mouseFocus()==window.handle(),"SDL actual focus identity");
    const auto state=window.state();demand(state.keyboardFocus&&state.mouseFocus&&!state.hidden,"focused window state");
    video.captureMouse(true);demand(window.state().mouseCaptured,"mouse capture state");
    video.captureMouse(false);demand(!window.state().mouseCaptured,"mouse capture release");
    // Server-generated relative motion must hit the real platform barrier.
    // Absolute warps deliberately bypass X11 barriers and cannot prove confinement.
    const WindowRect confinement{10,12,70,50};window.mouseRectangle(confinement);
    const auto requested=window.mouseRectangle();
    demand(requested&&requested->x==10&&requested->y==12&&requested->width==70&&requested->height==50,"mouse confinement request");
    window.warpPointer(30,30);XSync(xDisplay,False);
    while(PlatformWindow::pollEvent()){}
    demand(XTestFakeRelativeMotionEvent(xDisplay,300,300,CurrentTime),"X11 confined relative motion");XSync(xDisplay,False);
    ::Window pointerRoot,pointerChild;int pointerRootX,pointerRootY,pointerX,pointerY;unsigned pointerMask;
    demand(XQueryPointer(xDisplay,xWindow,&pointerRoot,&pointerChild,&pointerRootX,&pointerRootY,&pointerX,&pointerY,&pointerMask),"X11 confined pointer");
    demand(pointerX>=10&&pointerX<80&&pointerY>=12&&pointerY<62,"server pointer escaped confinement");
    window.mouseRectangle(std::nullopt);demand(!window.mouseRectangle(),"mouse confinement release");
    demand(XTestFakeRelativeMotionEvent(xDisplay,10,10,CurrentTime),"X11 released relative motion");XSync(xDisplay,False);
    int releasedX,releasedY;
    demand(XQueryPointer(xDisplay,xWindow,&pointerRoot,&pointerChild,&pointerRootX,&pointerRootY,&releasedX,&releasedY,&pointerMask),"X11 released pointer");
    demand(releasedX==pointerX+10&&releasedY==pointerY+10,"server pointer stayed confined after release");
    invalid=false;try{window.mouseRectangle(WindowRect{0,0,0,20});}catch(const std::invalid_argument&){invalid=true;}
    demand(invalid,"empty confinement rectangle accepted");
    video.setCursor(video.defaultCursor());video.cursorVisible(false);demand(!video.cursorVisible(),"cursor hide");
    video.cursorVisible(true);demand(video.cursorVisible(),"cursor show");
    const auto before=video.pointer(true);video.warpGlobal(before.x+7,before.y+11);XSync(xDisplay,False);
    const auto after=video.pointer(true);demand(after.x==before.x+7&&after.y==before.y+11,"global pointer warp");
    window.hide();demand(SDL_GetWindowFlags(static_cast<SDL_Window*>(window.handle()))&SDL_WINDOW_HIDDEN,"window hide");
    window.show();demand(!(SDL_GetWindowFlags(static_cast<SDL_Window*>(window.handle()))&SDL_WINDOW_HIDDEN),"window show");
    uint64_t painted=0;
    const std::array<std::array<uint8_t,3>,6> brushes{{{0,0,0},{37,73,119},{255,255,255},{119,37,73},{0,0,0},{73,119,37}}};
    for(size_t frame=0;frame<brushes.size();++frame) {
        if(frame==3) {window.size(224,128);demand(SDL_SyncWindow(static_cast<SDL_Window*>(window.handle())),"paint resize");}
        paintWindow(window,device,brushes[frame]);
        demand(SDL_GetRenderer(static_cast<SDL_Window*>(window.handle()))==nullptr,"one-shot paint retained renderer");
        const auto size=window.rectangle();std::vector<uint8_t> rgb(size_t(size.width)*size.height*3);
        bool matched=false;const auto deadline=SDL_GetTicks()+1000;
        do {
            XSync(xDisplay,False);
            XImage* image=XGetImage(xDisplay,xWindow,0,0,size.width,size.height,AllPlanes,ZPixmap);
            demand(image,"actual painted window pixels");matched=true;
            const std::array<unsigned long,3> masks{image->red_mask,image->green_mask,image->blue_mask};
            for(int y=0;y<size.height;++y)for(int x=0;x<size.width;++x) {
                const auto pixel=XGetPixel(image,x,y);
                for(size_t c=0;c<3;++c) {
                    demand(masks[c]!=0,"paint observer RGB mask");
                    const auto actual=uint8_t(((pixel&masks[c])>>std::countr_zero(masks[c]))*255/(masks[c]>>std::countr_zero(masks[c])));
                    rgb[(size_t(y)*size.width+x)*3+c]=actual;matched&=actual==brushes[frame][c];
                }
            }
            XDestroyImage(image);if(!matched)SDL_Delay(1);
        }while(!matched&&SDL_GetTicks()<deadline);
        demand(matched,"actual brush paint colour mismatch");painted+=rgb.size();
        demand(stbi_write_png((output/("paint"+std::to_string(frame)+".png")).c_str(),size.width,size.height,3,rgb.data(),size.width*3),"paint PNG");
    }
    std::printf("platform_window_test: 6 real presented frames, %llu RGB bytes/0; resize/image replacement/retained frame/UI, owned windows,event wait,cursor/focus/capture/confinement,coordinates/keyboard/icon PASS\n",static_cast<unsigned long long>(checked));
    std::printf("platform_window_test: 6 one-shot shared-device paint frames, %llu RGB bytes/0; brush colour/resize/renderer release PASS\n",static_cast<unsigned long long>(painted));
    return 0;
} catch(const std::exception& e){std::fprintf(stderr,"platform_window_test: %s\n",e.what());return 1;}
