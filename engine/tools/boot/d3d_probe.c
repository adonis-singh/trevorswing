// Prints what DXVK's dxgi and vkd3d-proton's d3d12 answer to GTA's adapter query 0x1ecd390, in its order and with
// its inputs: the DLL and function addresses, each adapter's DXGI_ADAPTER_DESC3, D3D12CreateDevice at feature level
// 12_0, the node count and every CheckFeatureSupport (feature, size, input, HRESULT, output).
// Build: x86_64-w64-mingw32-gcc -O1 -o d3d_probe.exe d3d_probe.c -ldxguid
// Run as gta/harness/run-gta5.sh runs GTA (umu-run with GE-Proton 11-3, GAMEID umu-3240220, the RTX 5090 filters),
// in a prefix of its own (Proton's launcher drops stdout, so the answers go to the file named by the argument):
//   WINEPREFIX=<prefix> GAMEID=umu-3240220 PROTONPATH=<GE-Proton11-3> DXVK_FILTER_DEVICE_NAME="RTX 5090"
//   VKD3D_FILTER_DEVICE_NAME="RTX 5090" gamescope --backend headless --prefer-vk-device 10de:2b85 --
//   umu-run d3d_probe.exe Z:\\<directory>\\d3d_probe.out
#define COBJMACROS
#include <d3d12.h>
#include <dxgi1_6.h>
#include <stdio.h>

static const GUID kFactory7 = {0xa4966eed, 0x76db, 0x44da, {0x84, 0xc1, 0xee, 0x9a, 0x7a, 0xfb, 0x20, 0xa8}};

static void bytes(const void* p, size_t n) {
    for (size_t k = 0; k < n; k++) printf(" %02x", ((const BYTE*)p)[k]);
}

static void feature(ID3D12Device* device, D3D12_FEATURE f, void* data, UINT size) {
    printf("feature %u size %u in", f, size);
    bytes(data, size);
    HRESULT hr = ID3D12Device_CheckFeatureSupport(device, f, data, size);
    printf(" hr %08lx out", (unsigned long)hr);
    bytes(data, size);
    printf("\n");
}

int main(int argc, char** argv) {
    if (argc != 2 || !freopen(argv[1], "w", stdout)) return 1;
    HMODULE d3d12 = LoadLibraryA("D3D12.DLL"), dxgi = LoadLibraryA("DXGI.DLL");
    PFN_D3D12_CREATE_DEVICE createDevice = (PFN_D3D12_CREATE_DEVICE)GetProcAddress(d3d12, "D3D12CreateDevice");
    HRESULT(WINAPI * createFactory)(UINT, REFIID, void**) =
        (HRESULT(WINAPI*)(UINT, REFIID, void**))GetProcAddress(dxgi, "CreateDXGIFactory2");
    printf("d3d12.dll %p D3D12CreateDevice %p\n", d3d12, createDevice);
    printf("dxgi.dll %p CreateDXGIFactory2 %p\n", dxgi, createFactory);

    IDXGIFactory6* factory = 0;
    printf("CreateDXGIFactory2 hr %08lx\n", (unsigned long)createFactory(0, &kFactory7, (void**)&factory));
    // Display singleton 148464/148526: registration failure leaves the cookie untouched.
    HANDLE changed = CreateEventW(0, FALSE, FALSE, 0);
    DWORD cookie = 0xdeadbeef, tearing = 0xdecafbad;
    HRESULT displayHr = IDXGIFactory7_RegisterAdaptersChangedEvent((IDXGIFactory7*)factory, changed, &cookie);
    printf("RegisterAdaptersChangedEvent hr %08lx cookie %08lx event wait %lu\n",
           (unsigned long)displayHr, (unsigned long)cookie, WaitForSingleObject(changed, 0));
    displayHr = IDXGIFactory7_CheckFeatureSupport((IDXGIFactory7*)factory, DXGI_FEATURE_PRESENT_ALLOW_TEARING,
                                                &tearing, sizeof tearing);
    printf("Factory CheckFeatureSupport tearing hr %08lx out %08lx\n",
           (unsigned long)displayHr, (unsigned long)tearing);
    CloseHandle(changed);
    for (UINT i = 0;; i++) {
        IDXGIAdapter4* adapter = 0;
        HRESULT hr = IDXGIFactory6_EnumAdapterByGpuPreference(factory, i, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                              &IID_IDXGIAdapter4, (void**)&adapter);
        printf("EnumAdapterByGpuPreference %u hr %08lx\n", i, (unsigned long)hr);
        if (hr < 0) break;
        DXGI_ADAPTER_DESC3 desc;
        memset(&desc, 0, sizeof desc);
        hr = IDXGIAdapter4_GetDesc3(adapter, &desc);
        printf("GetDesc3 hr %08lx size %u:", (unsigned long)hr, (unsigned)sizeof desc);
        bytes(&desc, sizeof desc);
        printf("\n");

        // 147bca reads Desc1; measure writes into zero and poisoned descriptor storage with guards.
        for(unsigned fill=0;fill<2;++fill){
            struct {DXGI_ADAPTER_DESC1 desc;BYTE tail[16];} data;
            memset(&data,fill?0xcd:0,sizeof data);
            hr=IDXGIAdapter4_GetDesc1(adapter,&data.desc);
            printf("GetDesc1 fill %u hr %lx size %u bytes",fill,hr,(unsigned)sizeof data);
            bytes(&data,sizeof data);puts("");
        }
        const UINT outputIndices[]={0,0,1,2};
        for(UINT oi=0;oi<4;++oi){
            UINT outputIndex=outputIndices[oi];
            IDXGIOutput* output=(IDXGIOutput*)(UINT_PTR)0xcdcdcdcdcdcdcdcdull;
            SetLastError(0xdeadbeef);
            hr=IDXGIAdapter4_EnumOutputs(adapter,outputIndex,&output);
            printf("EnumOutputs %u hr %lx output %p error %lu\n",outputIndex,hr,output,GetLastError());
            if(SUCCEEDED(hr)){
                printf("Output GetDesc target %p\n",output->lpVtbl->GetDesc);
                for(unsigned fill=0;fill<2;++fill){
                    struct {DXGI_OUTPUT_DESC desc;BYTE tail[16];} data;
                    memset(&data,fill?0xcd:0,sizeof data);
                    SetLastError(0xdeadbeef);
                    hr=IDXGIOutput_GetDesc(output,&data.desc);
                    printf("OutputDesc error %lu\n",GetLastError());
                    printf("OutputDesc %u fill %u hr %lx size %u bytes",outputIndex,fill,hr,(unsigned)sizeof data);
                    bytes(&data,sizeof data);puts("");
                }
                IDXGIOutput_Release(output);
            }
        }

        ID3D12Device* device = 0;
        hr = createDevice((IUnknown*)adapter, D3D_FEATURE_LEVEL_12_0, &IID_ID3D12Device, (void**)&device);
        printf("D3D12CreateDevice hr %08lx\n", (unsigned long)hr);
        if (hr >= 0) {
            SetLastError(0xdeadbeef);
            HMODULE core=GetModuleHandleA("D3D12Core.dll");
            printf("D3D12Core module %p error %lu\n",core,GetLastError());
            SetLastError(0xdeadbeef);
            const UINT* sdk=(const UINT*)GetProcAddress(core,"D3D12SDKVersion");
            printf("D3D12SDKVersion export %p rva %llx value %u error %lu\n",sdk,
                   (unsigned long long)((UINT_PTR)sdk-(UINT_PTR)core),sdk?*sdk:0,GetLastError());
            SetLastError(0xdeadbeef);
            const UINT* sdkAgain=(const UINT*)GetProcAddress(core,"D3D12SDKVersion");
            printf("D3D12SDKVersion repeat same %u value %u error %lu\n",sdkAgain==sdk,sdkAgain?*sdkAgain:0,GetLastError());
            static const D3D_FEATURE_LEVEL levels[12] = {0xc000, 0xc100, 0xc200, 0xd000, 0xd100, 0xd200,
                                                         0xe000, 0xe100, 0xe200, 0xf000, 0xf100, 0xf200};
            D3D12_FEATURE_DATA_FEATURE_LEVELS fl = {12, levels, 0};
            printf("levels at %p\n", levels);
            feature(device, D3D12_FEATURE_FEATURE_LEVELS, &fl, sizeof fl);
            D3D12_FEATURE_DATA_D3D12_OPTIONS options = {0};
            feature(device, D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof options);
            D3D12_FEATURE_DATA_GPU_VIRTUAL_ADDRESS_SUPPORT va = {0};
            feature(device, D3D12_FEATURE_GPU_VIRTUAL_ADDRESS_SUPPORT, &va, sizeof va);
            UINT nodes = ID3D12Device_GetNodeCount(device);
            printf("GetNodeCount %u\n", nodes);
            for (UINT n = 0; n < nodes && n < 10; n++) {
                D3D12_FEATURE_DATA_ARCHITECTURE a = {n};
                feature(device, D3D12_FEATURE_ARCHITECTURE, &a, sizeof a);
                D3D12_FEATURE_DATA_ARCHITECTURE1 a1 = {0};
                feature(device, D3D12_FEATURE_ARCHITECTURE1, &a1, sizeof a1);
            }
            D3D12_FEATURE_DATA_SHADER_MODEL sm = {D3D_SHADER_MODEL_6_0};
            feature(device, D3D12_FEATURE_SHADER_MODEL, &sm, sizeof sm);
            D3D12_FEATURE_DATA_D3D12_OPTIONS1 options1 = {0};
            feature(device, D3D12_FEATURE_D3D12_OPTIONS1, &options1, sizeof options1);
            D3D12_FEATURE_DATA_ROOT_SIGNATURE rs = {D3D_ROOT_SIGNATURE_VERSION_1_1};
            feature(device, D3D12_FEATURE_ROOT_SIGNATURE, &rs, sizeof rs);
            D3D12_FEATURE_DATA_D3D12_OPTIONS2 options2 = {0};
            feature(device, D3D12_FEATURE_D3D12_OPTIONS2, &options2, sizeof options2);
            D3D12_FEATURE_DATA_D3D12_OPTIONS5 options5 = {0};
            feature(device, D3D12_FEATURE_D3D12_OPTIONS5, &options5, sizeof options5);
            memset(&options5, 0xcd, sizeof options5);
            feature(device, D3D12_FEATURE_D3D12_OPTIONS5, &options5, sizeof options5);
            D3D12_FEATURE_DATA_SHADER_CACHE cache = {0};
            feature(device, D3D12_FEATURE_SHADER_CACHE, &cache, sizeof cache);
            for (UINT f = 0; f < 119; f++) {
                D3D12_FEATURE_DATA_FORMAT_SUPPORT s = {f < 116 ? f : f + 14};
                feature(device, D3D12_FEATURE_FORMAT_SUPPORT, &s, sizeof s);
            }
            // 146e9d/146ed7/146f11/146f4b, input vectors at248f070..a0: RGBA8 MSAA.
            for (UINT count = 1; count <= 8; count *= 2) {
                D3D12_FEATURE_DATA_MULTISAMPLE_QUALITY_LEVELS msaa = {DXGI_FORMAT_R8G8B8A8_UNORM, count, 0, 0};
                feature(device, D3D12_FEATURE_MULTISAMPLE_QUALITY_LEVELS, &msaa, sizeof msaa);
            }
            ID3D12Device_Release(device);
        }
        IDXGIAdapter4_Release(adapter);
    }
    IDXGIFactory6_Release(factory);
    FreeLibrary(dxgi);
    FreeLibrary(d3d12);
    return 0;
}
