// tse_msm2_program: runs Spider-Man2.exe's translated code (msm2/lifted.h) from its entry point on this host's
// platform (win32.h) up to the engine-init phase, then the runner's steps in the shipped order: the Game's engine-init
// subsystems (Msm2EngineInit), game init (Msm2GameInit), the runner's post-init (Msm2RunnerPostInit) and its engine
// frames (Msm2EngineFrame) with the gamepad playing a pad script: the boot (its movie skipped) to the lobby world,
// the title screen's Continue on the save in the program's save folder, gameplay with the hero the game spawns; then
// the pad script's frames with one line per frame on the hero Actor.
//   tse_msm2_program <MSM2 dir> <pad script> <frames of gameplay> [arguments...]
#include "win32.h"
#include "../game/msm2_platform.h"
#include "../game/msm2_process.h"
#include "../game/msm2_program.h"
#include "../game/msm2_engine_init.h"
#include "../game/msm2_hero.h"
#include "padfile.h"
#include "tse/native_xinput.h"
#include "tse/platform_sync.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <vector>

namespace {
// The pad script on XInput user 0 (harness/pads/*.pad: one row per engine frame of gameplay, the row's XINPUT_GAMEPAD);
// a neutral pad before gameplay and after its last row. Users 1-3 are disconnected; the scripted pad has no motors.
struct PadScript final : tse::NativeXInputServices {
    explicit PadScript(const std::string& path):rows(msm2host::loadPadFile(path)) {}
    void frame(size_t f) {set(f<rows.size()?rows[f].raw:msm2host::RawPad{});}
    void neutral() {set({});}
    void set(const msm2host::RawPad& r) {
        const tse::NativeXInputGamepad g{r.buttons,r.lt,r.rt,r.lx,r.ly,r.rx,r.ry};
        if(std::memcmp(&g,&state.gamepad,sizeof g)) {state.gamepad=g;++state.packet;}
    }
    tse::NativeXInputSnapshot snapshot(uint32_t user) override {
        if(user)return {};
        return {true,true,state,false};
    }
    void rumble(uint32_t,const tse::NativeXInputVibration&) override {throw std::runtime_error("rumble on the scripted pad");}
    void suspend(uint32_t) override {}
    bool resume(uint32_t user) override {return user==0;}
    void disconnect(uint32_t) override {}
    std::vector<msm2host::PadRow> rows;
    tse::NativeXInputState state{1,{}};
};
}  // namespace

int main(int argc,char** argv) {
    if(argc<4) {std::fprintf(stderr,"usage: tse_msm2_program <MSM2 dir> <pad script> <frames> [arguments...]\n");return 2;}
    try {
        const std::string dir=argv[1];
        const long frames=std::strtol(argv[3],nullptr,10);
        if(frames<=0)throw std::runtime_error("frames must be positive");
        tse::Msm2Process process(dir,{});
        process.attach();
        tse::PlatformSync sync;
        std::u16string arguments;
        for(int i=4;i<argc;++i) {if(i>4)arguments+=u" ";for(const char* p=argv[i];*p;++p)arguments+=char16_t(*p);}
        tse::Msm2Platform settings(tse::Msm2Platform::defaultPath());
        // C: is this program's own drive (the user's Proton prefix stays untouched); the module's directory is the
        // install. TSE_MSM2_DRIVE overrides the default ~/Games/prefixes/msm2-program.
        const char* drive=std::getenv("TSE_MSM2_DRIVE");
        const std::string root=drive?drive:std::string(std::getenv("HOME"))+"/Games/prefixes/msm2-program";
        PadScript pad(argv[2]);
        tse::Msm2Program program(process,sync,settings,pad,dir,root,arguments);
        // the program's other threads still use the platform: the process ends here, the program parked
        try {
            program.start();
            std::fprintf(stderr,"MSM2 program: parked at the engine-init phase (Spider-Man2.exe image at 0x%llx)\n",
                         static_cast<unsigned long long>(program.win32().moduleBase()));
            if(!tse::Msm2EngineInit(program))throw std::runtime_error("MSM2 engine init: a subsystem initialiser failed");
            std::fprintf(stderr,"MSM2 program: engine-init subsystems initialised\n");
            if(!tse::Msm2GameInit(program))throw std::runtime_error("MSM2 game init: a subsystem initialiser failed");
            tse::Msm2RunnerPostInit(program);
            std::fprintf(stderr,"MSM2 program: game init and the runner's post-init done\n");
            long frame=0;
            const uint64_t hero=tse::Msm2FramesToHero(program,[&](long){pad.neutral();},frame);
            std::fprintf(stderr,"MSM2 program: hero Actor %#llx in gameplay after frame %ld\n",(unsigned long long)hero,frame-1);
            for(long row=0;row<frames;++row,++frame) {
                pad.frame(size_t(row));
                if(!tse::Msm2EngineFrame(program)) {std::fprintf(stderr,"MSM2 program: the application quit at frame %ld\n",frame);break;}
                tse::Msm2ReportHero(program,hero,frame);
            }
        } catch(const std::exception& e) {
            std::fprintf(stderr,"%s\n",e.what());std::fflush(stderr);_exit(1);
        }
        std::fflush(stderr);_exit(0);
    } catch(const std::exception& e) {std::fprintf(stderr,"%s\n",e.what());return 1;}
}
