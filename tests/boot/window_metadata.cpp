// Current-module Wine probe contracts plus actual SDL cursor on the UI executor.
#include "boot.h"
#include "host.h"
#include "tse/platform_window.h"
#include "tse/gta_image.h"
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <thread>
struct Counter : tse::timer::TimerHost {uint64_t counter()override{return 0;}};
int main(int argc,char** argv) try {
    if(argc!=3)return 2;
    tse::PlatformVideo video;tse::PlatformExecutor executor;
    tse::boot::setWindowServices(&video,[&](auto operation){executor.invoke(std::move(operation));});
    std::atomic<bool> done=false;std::exception_ptr failure;unsigned checks=0;
    std::thread worker([&]{try {
        auto check=[&](bool ok){++checks;if(!ok)throw std::runtime_error("window metadata contract "+std::to_string(checks));};
        Counter counter;tse::mapGtaImage(argv[2]);tse::boot::host::init(argv[1],argv[2],counter,10000000);
        alignas(16)std::array<uint8_t,4096> stack{};const uint64_t rsp=(uint64_t)stack.data()+stack.size()-256+8;
        auto invoke=[&](uint64_t slot,uint64_t a,uint64_t b=0){
            tse::boot::CallbackRegisters registers{};registers.gpr[1]=a;registers.gpr[2]=b;
            tse::boot::runImportCallback(rsp,slot,registers);check(registers.gpr[4]==rsp);return registers.gpr[0];
        };
        using namespace tse::boot::host;
        hostSetLastError(0xdeadbeef);const auto icon=invoke(0x51218e4,tse::kGtaImageBase,32512);
        check(icon&&hostGetLastError()==0);
        hostSetLastError(0xdeadbeef);check(invoke(0x51218e4,tse::kGtaImageBase,32512)==icon&&hostGetLastError()==0xdeadbeef);
        const auto cursor=invoke(0x51218dc,0,32512);check(cursor&&hostGetLastError()==0xdeadbeef);
        uint64_t realCursor=0;executor.invoke([&]{realCursor=(uint64_t)video.defaultCursor();});check(cursor==realCursor);
        const auto brush=invoke(0x5121f44,4);check(brush&&hostGetLastError()==0xdeadbeef);
        std::array<uint8_t,88> guarded{};guarded.fill(0xcd);auto* definition=guarded.data()+8;
        auto put=[&]<class T>(unsigned offset,T value){std::memcpy(definition+offset,&value,sizeof value);};
        const char16_t name[]=u"TrevorSwingNativeWindowMetadata";
        put(0,uint32_t(8));put(8,tse::gtaAddr(0x1f435f0));put(16,uint32_t(0));put(20,uint32_t(0));
        put(24,tse::kGtaImageBase);put(32,icon);put(40,cursor);put(48,brush);put(56,uint64_t(0));put(64,(uint64_t)name);
        const auto before=guarded;check(invoke(0x512192c,(uint64_t)definition)!=0&&hostGetLastError()==0xdeadbeef);
        check(guarded==before);check(invoke(0x512192c,(uint64_t)definition)==0&&hostGetLastError()==1410);
        check(guarded==before);
    }catch(...){failure=std::current_exception();}done=true;});
    while(!done)executor.pump(10);
    worker.join();tse::boot::setWindowServices(nullptr);executor.close();if(failure)std::rethrow_exception(failure);
    std::printf("boot_window_metadata_test:%u contracts/0; actual UI cursor +native module/class/LastError/guards\n",checks);
}catch(const std::exception& e){std::fprintf(stderr,"boot_window_metadata_test:%s\n",e.what());return 1;}
