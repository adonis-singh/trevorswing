// tse_msm2_engine_init_oracle: the Game's engine-init phase (Msm2EngineInit) against the shipped game's. Runs the
// program as tse_msm2_program does up to the engine-init phase, then Msm2EngineInit, and writes after each of its calls
// of a module function (rva, first argument) the 0x400 bytes at the first argument when readable, then runs Msm2GameInit
// up to game init 374b30 and there writes the users system 9f97f00 (0x1490 bytes) and every one of its qwords' pointees
// (0x400 bytes), and ends. The native side is a hook recording of the shipped game with the same dumps (its users
// system at 374b30's entry: the hook DLL attaches during engine init, too late for 2af6060);
// tools/msm2/engine_init_oracle.py writes its spec and compares.
//   tse_msm2_engine_init_oracle <MSM2 dir> <out>
// out: u64 module base, then records {u32 label length, label, u64 address, u32 bytes, bytes}; labels "step <rva>",
// "users", "users <offset>"; no bytes where the address is not mapped.
#include "win32.h"
#include "../game/msm2_platform.h"
#include "../game/msm2_process.h"
#include "../game/msm2_program.h"
#include "../game/msm2_engine_init.h"
#include "tse/native_xinput.h"
#include "tse/platform_sync.h"
#include <sys/uio.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
struct NoGamepads final : tse::NativeXInputServices {
    tse::NativeXInputSnapshot snapshot(uint32_t) override {return {};}
    void rumble(uint32_t,const tse::NativeXInputVibration&) override {throw std::runtime_error("rumble without a gamepad");}
    void suspend(uint32_t) override {}
    bool resume(uint32_t) override {return false;}
    void disconnect(uint32_t) override {}
};
constexpr uint32_t kUsers=0x9f97f00,kUsersBytes=0x1490,kObjectBytes=0x400;
struct Out {
    FILE* f;
    // the bytes, none when the range is not mapped (process_vm_readv on this process fails on unmapped pages)
    void record(const std::string& label,uint64_t address,uint32_t bytes) {
        std::vector<uint8_t> b(bytes);
        iovec local{b.data(),bytes},remote{reinterpret_cast<void*>(address),bytes};
        if(process_vm_readv(getpid(),&local,1,&remote,1,0)!=ssize_t(bytes))bytes=0;
        const uint32_t n=uint32_t(label.size());
        std::fwrite(&n,4,1,f);std::fwrite(label.data(),1,n,f);std::fwrite(&address,8,1,f);std::fwrite(&bytes,4,1,f);
        std::fwrite(b.data(),1,bytes,f);
    }
};
}  // namespace

int main(int argc,char** argv) {
    if(argc!=3) {std::fprintf(stderr,"usage: tse_msm2_engine_init_oracle <MSM2 dir> <out>\n");return 2;}
    try {
        const std::string dir=argv[1];
        tse::Msm2Process process(dir,{});
        process.attach();
        tse::PlatformSync sync;
        tse::Msm2Platform settings(tse::Msm2Platform::defaultPath());
        const char* drive=std::getenv("TSE_MSM2_DRIVE");
        const std::string root=drive?drive:std::string(std::getenv("HOME"))+"/Games/prefixes/msm2-program";
        NoGamepads gamepads;
        tse::Msm2Program program(process,sync,settings,gamepads,dir,root);
        try {
            program.start();
            Out out{std::fopen(argv[2],"wb")};
            if(!out.f)throw std::runtime_error(std::string("cannot write ")+argv[2]);
            const uint64_t base=program.moduleBase();
            std::fwrite(&base,8,1,out.f);
            char label[32];
            const bool ok=tse::Msm2EngineInit(program,[&](uint32_t rva,uint64_t rcx) {
                std::snprintf(label,sizeof label,"step %x",rva);
                out.record(label,rcx,kObjectBytes);
            });
            if(!ok)throw std::runtime_error("MSM2 engine init: a subsystem initialiser failed");
            program.win32().setHook(0x374b30,[&](tse::Win32Call&) {
                out.record("users",base+kUsers,kUsersBytes);
                for(uint32_t at=0;at<kUsersBytes;at+=8) {
                    uint64_t p;std::memcpy(&p,reinterpret_cast<const void*>(base+kUsers+at),8);
                    std::snprintf(label,sizeof label,"users %x",at);
                    out.record(label,p,kObjectBytes);
                }
                std::fclose(out.f);
                std::fflush(stderr);_exit(0);
            });
            tse::Msm2GameInit(program);
            throw std::logic_error("game init 374b30 not reached");
        } catch(const std::exception& e) {
            std::fprintf(stderr,"%s\n",e.what());std::fflush(stderr);_exit(1);
        }
        std::fflush(stderr);_exit(0);  // the program stays parked (msm2_program.h)
    } catch(const std::exception& e) {std::fprintf(stderr,"%s\n",e.what());return 1;}
}
