// tse_msm2_program_oracle: the translation of Spider-Man2.exe against the exe's own machine code. Each run maps the
// module at its preferred base 0x140000000 on a deterministic platform (fixed clocks, ids and memory addresses) and
// stops at the first call of one import; it writes the module's .data/.bss, the platform memory the module received
// and the platform call log. Two runs, native and translated (two processes), must write the same bytes.
//   tse_msm2_program_oracle native|translated <MSM2 dir> <stop import "dll!name"> <out file>
#include "win32.h"
#include "../game/msm2_process.h"
#include "tse/platform_sync.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>
#include <unistd.h>

int main(int argc,char** argv) {
    if(argc!=5) {std::fprintf(stderr,"usage: tse_msm2_program_oracle native|translated <MSM2 dir> <stop import> <out>\n");return 2;}
    const std::string mode=argv[1],dir=argv[2],stop=argv[3],out=argv[4];
    try {
        tse::Msm2Process process(dir,{0x140000000ull,true});
        process.attach();
        tse::PlatformSync sync;
        auto& image=process.image();
        const std::string path="C:\\Games\\MSM2\\Spider-Man2.exe";
        const std::u16string line=u"\""+std::u16string(path.begin(),path.end())+u"\"";
        tse::Msm2Win32::Options options;
        options.native=mode=="native";options.record=true;options.recordD3D12=true;
        if(options.native) {
            FILE* sites=std::fopen(TSE_MSM2_LIFT_DIR "/rdtsc_sites.txt","r");
            if(!sites)throw std::runtime_error("no " TSE_MSM2_LIFT_DIR "/rdtsc_sites.txt");
            unsigned rva;while(std::fscanf(sites,"%x",&rva)==1)options.rdtscSites.push_back(rva);
            std::fclose(sites);
        }
        tse::Msm2Win32 win(process,sync,path,line,options);
        const std::string root="/tmp/msm2-oracle-drive-"+mode;
        std::filesystem::create_directories(root+"/drive_c/users/steamuser");
        win.setDriveRoot(root,std::filesystem::canonical(dir).string());
        win.stopAt(stop,[&] {
            FILE* f=std::fopen(out.c_str(),"wb");
            const auto log=win.callLog();
            std::fprintf(f,"calls %zu\n",log.size());
            for(auto& l:log)std::fprintf(f,"%s\n",l.c_str());
            // .data + .bss (rva 991c000, 0x2a349a8 bytes)
            std::fwrite(image.base()+0x991c000,1,0x2a349a8,f);
            // the platform memory the module received (heaps, CRT objects), except the module stack region of the
            // running thread, which holds the platform's own frames in native runs
            const auto [arena,bytes]=win.arenaUsed();
            std::fprintf(f,"\narena %llu\n",(unsigned long long)bytes);
            // TEB+0x1f00..0x1f10: the platform's own bookkeeping for natively run code (not a Windows field)
            std::vector<uint8_t> copy(arena,arena+bytes);
            const uint64_t teb=uint64_t(uintptr_t(win.Teb()))-uint64_t(uintptr_t(arena));
            (void)image;
            std::memset(copy.data()+teb+0x1f00,0,16);
            std::fwrite(copy.data(),1,copy.size(),f);
            std::fclose(f);
            std::fprintf(stderr,"%s: stopped at %s after %zu platform calls\n",mode.c_str(),stop.c_str(),log.size());
            _exit(0);
        });
        win.run();
        std::fprintf(stderr,"%s: the program ended before %s\n",mode.c_str(),stop.c_str());
        return 1;
    } catch(const std::exception& e) {std::fprintf(stderr,"%s: %s\n",mode.c_str(),e.what());return 1;}
}
