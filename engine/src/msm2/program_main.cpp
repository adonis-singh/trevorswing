// tse_msm2_program: runs Spider-Man2.exe's translated code (msm2/lifted.h) from its entry point on this host's
// platform (win32.h) up to the engine-init phase, runs the Game's engine-init subsystems (Msm2EngineInit), then ends.   tse_msm2_program <MSM2 dir> [arguments...]
#include "win32.h"
#include "../game/msm2_platform.h"
#include "../game/msm2_process.h"
#include "../game/msm2_program.h"
#include "../game/msm2_engine_init.h"
#include "../game/msm2_hero_load.h"
#include "tse/native_xinput.h"
#include "tse/platform_sync.h"
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <stdexcept>
#include <string>
#include <unistd.h>

namespace {
// No gamepad on this runner (it has no input loop): every XInput user is disconnected.
struct NoGamepads final : tse::NativeXInputServices {
    tse::NativeXInputSnapshot snapshot(uint32_t) override {return {};}
    void rumble(uint32_t,const tse::NativeXInputVibration&) override {throw std::runtime_error("rumble without a gamepad");}
    void suspend(uint32_t) override {}
    bool resume(uint32_t) override {return false;}
    void disconnect(uint32_t) override {}
};
}  // namespace

int main(int argc,char** argv) {
    if(argc<2) {std::fprintf(stderr,"usage: tse_msm2_program <MSM2 dir> [arguments...]\n");return 2;}
    try {
        const std::string dir=argv[1];
        tse::Msm2Process process(dir,{});
        process.attach();
        tse::PlatformSync sync;
        std::u16string arguments;
        for(int i=2;i<argc;++i) {if(i>2)arguments+=u" ";for(const char* p=argv[i];*p;++p)arguments+=char16_t(*p);}
        tse::Msm2Platform settings(tse::Msm2Platform::defaultPath());
        // C: is this program's own drive (the user's Proton prefix stays untouched); the module's directory is the
        // install. TSE_MSM2_DRIVE overrides the default ~/Games/prefixes/msm2-program.
        const char* drive=std::getenv("TSE_MSM2_DRIVE");
        const std::string root=drive?drive:std::string(std::getenv("HOME"))+"/Games/prefixes/msm2-program";
        NoGamepads gamepads;
        tse::Msm2Program program(process,sync,settings,gamepads,dir,root,arguments);
        // the program's other threads still use the platform: the process ends here, the program parked
        try {
            program.start();
            std::fprintf(stderr,"MSM2 program: parked at the engine-init phase\n");
            if(!tse::Msm2EngineInit(program))throw std::runtime_error("MSM2 engine init: a subsystem initialiser failed");
            std::fprintf(stderr,"MSM2 program: engine-init subsystems initialised\n");
            const uint64_t body=tse::Msm2LoadHeroBody(program,tse::Msm2Hero::Peter);
            if(!tse::Msm2GameInit(program))throw std::runtime_error("MSM2 game init: a subsystem initialiser failed");
            tse::Msm2CreateHeroActor(program,body);
        } catch(const std::exception& e) {
            std::fprintf(stderr,"%s\n",e.what());std::fflush(stderr);_exit(1);
        }
        std::fflush(stderr);_exit(0);
    } catch(const std::exception& e) {std::fprintf(stderr,"%s\n",e.what());return 1;}
}
