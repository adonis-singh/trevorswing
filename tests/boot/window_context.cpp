// Independent actual Xlib connection/context/visual checks for the boot driver.
#include "tse/platform_window.h"
#include <SDL3/SDL.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xresource.h>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <stdexcept>
#include <chrono>
#include <fcntl.h>
#include <cerrno>

namespace {
void demand(bool value,const char* message){if(!value)throw std::runtime_error(message);}
bool same(const tse::WindowX11Visual& a,const XVisualInfo& b) {
    return a.visual==b.visual&&a.id==b.visualid&&a.screen==b.screen&&a.depth==b.depth&&a.visualClass==b.c_class&&
        a.redMask==b.red_mask&&a.greenMask==b.green_mask&&a.blueMask==b.blue_mask&&
        a.colormapSize==b.colormap_size&&a.bitsPerRgb==b.bits_per_rgb;
}
}
int main() try {
    if(!std::getenv("DISPLAY")){std::puts("boot_window_context_test requires actual X11 (e.g. xvfb-run)");return 77;}
    tse::PlatformVideo video;
    tse::PlatformExecutor ui;
    std::array<uint8_t,64> value{},replacement{},sentinel{};
    const auto pointer=[](auto& object){return reinterpret_cast<uint64_t>(object.data());};
    uint64_t checks=0;
    uint32_t retiredContext=0;
    int retiredFd=-1;
    {
        tse::WindowX11Context contexts(video),other(video);
        const auto info=contexts.info(),otherInfo=other.info();
        demand(info&&otherInfo,"physical X11 context unavailable");
        auto* display=static_cast<Display*>(info->display);
        demand(display&&otherInfo->display!=display,"context owners share a borrowed connection");
        const auto context=XContext(info->context);
        demand(info->context&&otherInfo->context&&info->context!=otherInfo->context,"unique native quark not retained");
        const auto independentQuark=XrmUniqueQuark();
        demand(independentQuark&&uint32_t(independentQuark)!=info->context&&uint32_t(independentQuark)!=otherInfo->context,
            "context was a generated counter rather than a native unique quark");
        XVisualInfo selected{};selected.screen=DefaultScreen(display);
        selected.visualid=XVisualIDFromVisual(DefaultVisual(display,selected.screen));
        int count=0;auto* visual=XGetVisualInfo(display,VisualScreenMask|VisualIDMask,&selected,&count);
        demand(visual&&count==1,"independent visual query failed");
        demand(same(info->visual,*visual)&&info->root==RootWindow(display,selected.screen),"named default visual/root fields differ");
        XFree(visual);checks+=12;
        const auto window=XCreateSimpleWindow(display,info->root,0,0,8,8,0,0,0);
        demand(window!=0,"independent real window unavailable");
        // The same key is read in both directions through the actual native DB.
        // Replacement, zero data and absent-output preservation are not stubbed.
        for(unsigned trial=0;trial<128;++trial) {
            const auto actual=trial%3?pointer(value):uint64_t(0);
            demand(contexts.save(window,actual)==XCSUCCESS,"wrapper save failed");
            XPointer nativeOut=reinterpret_cast<char*>(pointer(sentinel));
            demand(XFindContext(display,window,context,&nativeOut)==XCSUCCESS&&reinterpret_cast<uint64_t>(nativeOut)==actual,
                "wrapper save did not populate actual native context");
            demand(XSaveContext(display,window,context,reinterpret_cast<char*>(pointer(replacement)))==XCSUCCESS,"native replacement failed");
            uint64_t out=pointer(sentinel);
            demand(contexts.find(window,out)==XCSUCCESS&&out==pointer(replacement),"wrapper find did not read actual replacement");
            uint64_t otherOut=pointer(sentinel);
            demand(other.find(window,otherOut)==XCNOENT&&otherOut==pointer(sentinel),"context/display isolation failed");
            demand(contexts.erase(window)==XCSUCCESS,"wrapper delete failed");
            nativeOut=reinterpret_cast<char*>(pointer(sentinel));
            const auto nativeMissing=XFindContext(display,window,context,&nativeOut);
            out=pointer(sentinel);const auto missing=contexts.find(window,out);
            demand(missing==nativeMissing&&out==reinterpret_cast<uint64_t>(nativeOut),"absent find output/status differ");
            demand(contexts.erase(window)==XDeleteContext(display,window,context),"absent delete status differs");
            checks+=8;
        }
        const auto rejected=std::async(std::launch::async,[&] {
            unsigned rejected=0;
            try{contexts.info();}catch(const std::runtime_error&){++rejected;}
            try{contexts.save(window,pointer(value));}catch(const std::runtime_error&){++rejected;}
            uint64_t out=pointer(sentinel);
            try{contexts.find(window,out);}catch(const std::runtime_error&){++rejected;}
            try{contexts.erase(window);}catch(const std::runtime_error&){++rejected;}
            return rejected==4&&out==pointer(sentinel);
        }).get();
        demand(rejected,"worker accessed UI-only connection");checks+=5;
        auto worker=std::async(std::launch::async,[&] {
            uint64_t out=pointer(sentinel);
            ui.invoke([&] {
                demand(contexts.save(window,pointer(value))==XCSUCCESS,"marshaled save failed");
                demand(contexts.find(window,out)==XCSUCCESS,"marshaled find failed");
                demand(contexts.erase(window)==XCSUCCESS,"marshaled delete failed");
            });
            return out;
        });
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        while(worker.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready) {
            if(std::chrono::steady_clock::now()>=deadline){ui.close();throw std::runtime_error("marshaled context request timed out");}
            ui.pump(5);
        }
        demand(worker.get()==pointer(value),"marshaled data did not return to guest worker");checks+=4;
        demand(contexts.save(window,pointer(value))==XCSUCCESS,"retained lifecycle association failed");
        XDestroyWindow(display,window);XSync(display,False);
        retiredFd=ConnectionNumber(display);retiredContext=info->context;
    }
    errno=0;demand(fcntl(retiredFd,F_GETFD)==-1&&errno==EBADF,"owned physical connection remained open");++checks;
    {
        tse::WindowX11Context next(video);
        const auto info=next.info();demand(info&&info->context!=retiredContext,"retired context identity reused");++checks;
    }
    std::printf("boot_window_context_test: actual default visual/root,128 bidirectional native context cycles/%llu checks/0; zero/replacement/missing/isolation exact;4 worker guards,UI marshaling,owned connection teardown PASS; no rendered frame\n",
        static_cast<unsigned long long>(checks));
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"boot_window_context_test: %s\n",e.what());return 1;}
