// tse_msm2_ssao_oracle: the translated GFSDK_SSAO_D3D11.win64.dll against the DLL's own machine code, over the call
// render init makes (0x2a7ad10: GFSDK_SSAO_CreateContext_D3D11(device, &context, no custom heap, version
// {4, 0, 0x16b9370})). Each run is the program platform made as tse_msm2_program_oracle makes it (deterministic;
// the exe's image at 0x140000000, not run), every module's process attach, then that export. The device is the
// render device as the DLL sees it: render init passes its ID3D12Device, whose slot 37 (the DLL's
// ID3D11Device::GetFeatureLevel) is GetDeviceRemovedReason, S_OK for a live device; any other method stops. Writes
// the status, the context pointer, the platform call log and the platform memory handed out (the modules' images,
// heaps, the context). Two runs, native and translated (two processes), must write the same bytes.
//   tse_msm2_ssao_oracle native|translated <MSM2 dir> <out file>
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

namespace {
#define MSABI __attribute__((ms_abi))
MSABI uint64_t Unexpected(void*) {std::fprintf(stderr,"a device method other than slot 37 was called\n");std::_Exit(3);}
MSABI uint32_t DeviceRemovedReason(void*) {return 0;}  // S_OK
}  // namespace

int main(int argc,char** argv) {
    if(argc!=4) {std::fprintf(stderr,"usage: tse_msm2_ssao_oracle native|translated <MSM2 dir> <out>\n");return 2;}
    const std::string mode=argv[1],dir=argv[2],out=argv[3];
    try {
        tse::Msm2Process process(dir,{0x140000000ull,true});
        process.attach();
        tse::PlatformSync sync;
        const std::string path="C:\\Games\\MSM2\\Spider-Man2.exe";
        const std::u16string line=u"\""+std::u16string(path.begin(),path.end())+u"\"";
        tse::Msm2Win32::Options options;
        options.native=mode=="native";options.record=true;
        if(options.native) {  // the exe's rdtsc instructions, as tse_msm2_program_oracle passes them
            FILE* sites=std::fopen(TSE_MSM2_LIFT_DIR "/rdtsc_sites.txt","r");
            if(!sites)throw std::runtime_error("no " TSE_MSM2_LIFT_DIR "/rdtsc_sites.txt");
            unsigned rva;while(std::fscanf(sites,"%x",&rva)==1)options.rdtscSites.push_back(rva);
            std::fclose(sites);
        }
        tse::Msm2Win32 win(process,sync,path,line,options);
        const std::string root="/tmp/msm2-ssao-oracle-drive-"+mode;
        std::filesystem::create_directories(root+"/drive_c/users/steamuser");
        win.setDriveRoot(root,std::filesystem::canonical(dir).string());
        // the device and the call's arguments in platform memory (fixed addresses in deterministic runs)
        auto* vtable=reinterpret_cast<uint64_t*>(process.allocate(8*64,16));
        for(int k=0;k<64;++k)vtable[k]=uint64_t(uintptr_t(&Unexpected));
        vtable[37]=uint64_t(uintptr_t(&DeviceRemovedReason));
        auto* device=reinterpret_cast<uint64_t*>(process.allocate(16,16));
        device[0]=uint64_t(uintptr_t(vtable));
        auto* context=reinterpret_cast<uint64_t*>(process.allocate(8,16));
        auto* version=reinterpret_cast<uint32_t*>(process.allocate(16,16));
        version[0]=4;version[1]=0;version[2]=0;version[3]=0x16b9370;
        const uint64_t status=win.runExport("gfsdk_ssao_d3d11.win64.dll","GFSDK_SSAO_CreateContext_D3D11",
            {uint64_t(uintptr_t(device)),uint64_t(uintptr_t(context)),0,uint64_t(uintptr_t(version))});
        FILE* f=std::fopen(out.c_str(),"wb");
        const auto log=win.callLog();
        std::fprintf(f,"status %#x context %#llx\ncalls %zu\n",unsigned(status),(unsigned long long)*context,log.size());
        for(auto& l:log)std::fprintf(f,"%s\n",l.c_str());
        const auto [arena,bytes]=win.arenaUsed();
        std::vector<uint8_t> copy(arena,arena+bytes);
        const uint64_t teb=uint64_t(uintptr_t(win.Teb()))-uint64_t(uintptr_t(arena));
        std::memset(copy.data()+teb+0x1f00,0,16);  // the platform's own bookkeeping for natively run code
        std::fprintf(f,"arena %llu\n",(unsigned long long)bytes);
        std::fwrite(copy.data(),1,copy.size(),f);
        std::fclose(f);
        std::fprintf(stderr,"%s: status %#x, context %#llx, %zu platform calls\n",mode.c_str(),unsigned(status),
                     (unsigned long long)*context,log.size());
        return 0;
    } catch(const std::exception& e) {std::fprintf(stderr,"%s: %s\n",mode.c_str(),e.what());return 1;}
}
