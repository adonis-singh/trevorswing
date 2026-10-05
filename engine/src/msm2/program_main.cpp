// tse_msm2_program: runs Spider-Man2.exe's translated code (msm2/lifted.h) from its entry point on this host's
// platform (win32.h).   tse_msm2_program <MSM2 dir> [arguments...]
#include "win32.h"
#include "../game/msm2_process.h"
#include "tse/platform_sync.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <exception>
#include <string>

int main(int argc,char** argv) {
    if(argc<2) {std::fprintf(stderr,"usage: tse_msm2_program <MSM2 dir> [arguments...]\n");return 2;}
    try {
        const std::string dir=argv[1];
        tse::Msm2Process process(dir,{});
        process.attach();
        tse::PlatformSync sync;
        // The command line as Windows builds it for the module: the quoted module path, then the arguments.
        const std::string path="C:\\Games\\MSM2\\Spider-Man2.exe";
        std::u16string line=u"\""+std::u16string(path.begin(),path.end())+u"\"";
        for(int i=2;i<argc;++i) {line+=u" ";for(const char* p=argv[i];*p;++p)line+=char16_t(*p);}
        tse::Msm2Win32 win(process,sync,path,line,{});
        // C: is this program's own drive (the user's Proton prefix stays untouched); the module's directory is the
        // install. TSE_MSM2_DRIVE overrides the default ~/Games/prefixes/msm2-program.
        const char* drive=std::getenv("TSE_MSM2_DRIVE");
        const std::string root=drive?drive:std::string(std::getenv("HOME"))+"/Games/prefixes/msm2-program";
        std::filesystem::create_directories(root+"/drive_c/users/steamuser");
        win.setDriveRoot(root,std::filesystem::canonical(dir).string());
        const uint32_t code=win.run();
        std::fprintf(stderr,"MSM2 program exited with %u\n",code);
        return int(code);
    } catch(const std::exception& e) {std::fprintf(stderr,"%s\n",e.what());return 1;}
}
