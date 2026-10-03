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

// Runtime boundary1e9f5e7 and resource vf40/48/58. Pointer identities are reported relationally.
static void queues(ID3D12Device* device) {
    for(unsigned type=0;type<=2;type+=2) {
        D3D12_COMMAND_QUEUE_DESC description={(D3D12_COMMAND_LIST_TYPE)type,0,0,1};
        ID3D12CommandQueue* queue=0;ID3D12Fence* fence=0;
        ID3D12CommandAllocator* allocator=0;ID3D12GraphicsCommandList* list=0;
        SetLastError(0xdeadbeef);
        HRESULT hr=ID3D12Device_CreateCommandQueue(device,&description,&IID_ID3D12CommandQueue,(void**)&queue);
        printf("QueueCreate type%u hr%lx valid%u error%lu\n",type,hr,queue!=0,GetLastError());if(FAILED(hr))continue;
        SetLastError(0xdeadbeef);hr=ID3D12Device_CreateFence(device,0,0,&IID_ID3D12Fence,(void**)&fence);
        printf("FenceCreate type%u hr%lx valid%u error%lu\n",type,hr,fence!=0,GetLastError());if(FAILED(hr))return;
        SetLastError(0xdeadbeef);hr=ID3D12Device_CreateCommandAllocator(device,(D3D12_COMMAND_LIST_TYPE)type,&IID_ID3D12CommandAllocator,(void**)&allocator);
        printf("AllocatorCreate type%u hr%lx valid%u error%lu\n",type,hr,allocator!=0,GetLastError());if(FAILED(hr))return;
        SetLastError(0xdeadbeef);hr=ID3D12Device_CreateCommandList(device,1,(D3D12_COMMAND_LIST_TYPE)type,allocator,0,&IID_ID3D12GraphicsCommandList,(void**)&list);
        printf("ListCreate type%u hr%lx valid%u error%lu\n",type,hr,list!=0,GetLastError());if(FAILED(hr))return;
        ID3D12Device* parent=0;
        SetLastError(0xdeadbeef);hr=ID3D12CommandQueue_GetDevice(queue,&IID_ID3D12Device,(void**)&parent);
        printf("QueueDevice type%u hr%lx same%u error%lu release%lu\n",type,hr,parent==device,GetLastError(),parent?ID3D12Device_Release(parent):0);
        parent=0;SetLastError(0xdeadbeef);hr=ID3D12Fence_GetDevice(fence,&IID_ID3D12Device,(void**)&parent);
        printf("FenceDevice type%u hr%lx same%u error%lu release%lu\n",type,hr,parent==device,GetLastError(),parent?ID3D12Device_Release(parent):0);
        ULONG ar=ID3D12CommandAllocator_AddRef(allocator);ID3D12CommandAllocator_Release(allocator);
        ULONG lr=ID3D12GraphicsCommandList_AddRef(list);ID3D12GraphicsCommandList_Release(list);
        printf("ListAllocatorRefs type%u allocator%lu list%lu\n",type,ar,lr);
        SetLastError(0xdeadbeef);hr=ID3D12CommandAllocator_Reset(allocator);
        printf("AllocatorResetOpen type%u hr%lx error%lu\n",type,hr,GetLastError());
        SetLastError(0xdeadbeef);hr=ID3D12GraphicsCommandList_Reset(list,allocator,0);
        printf("ListResetOpen type%u hr%lx error%lu\n",type,hr,GetLastError());
        SetLastError(0xdeadbeef);hr=ID3D12GraphicsCommandList_Close(list);
        printf("ListClose type%u hr%lx error%lu\n",type,hr,GetLastError());
        SetLastError(0xdeadbeef);hr=ID3D12GraphicsCommandList_Close(list);
        printf("ListCloseRepeat type%u hr%lx error%lu\n",type,hr,GetLastError());
        SetLastError(0xdeadbeef);hr=ID3D12CommandAllocator_Reset(allocator);
        printf("AllocatorReset type%u hr%lx error%lu\n",type,hr,GetLastError());
        SetLastError(0xdeadbeef);hr=ID3D12GraphicsCommandList_Reset(list,allocator,0);
        printf("ListReset type%u hr%lx error%lu\n",type,hr,GetLastError());
        ID3D12GraphicsCommandList_Close(list);
        HANDLE event=CreateEventA(0,FALSE,FALSE,0);
        SetLastError(0xdeadbeef);hr=ID3D12Fence_SetEventOnCompletion(fence,0,event);
        DWORD error=GetLastError(),wait=WaitForSingleObject(event,0);UINT64 completed=ID3D12Fence_GetCompletedValue(fence);
        printf("FenceImmediate type%u hr%lx error%lu wait%lu value%llu\n",type,hr,error,wait,(unsigned long long)completed);
        SetLastError(0xdeadbeef);hr=ID3D12Fence_SetEventOnCompletion(fence,1,event);
        error=GetLastError();wait=WaitForSingleObject(event,0);
        printf("FencePending type%u hr%lx error%lu wait%lu\n",type,hr,error,wait);
        ID3D12CommandList* submitted=(ID3D12CommandList*)list;
        SetLastError(0xdeadbeef);ID3D12CommandQueue_ExecuteCommandLists(queue,1,&submitted);
        printf("QueueExecute type%u error%lu\n",type,GetLastError());
        SetLastError(0xdeadbeef);hr=ID3D12CommandQueue_Signal(queue,fence,1);
        error=GetLastError();wait=WaitForSingleObject(event,5000);completed=ID3D12Fence_GetCompletedValue(fence);
        printf("QueueSignal type%u hr%lx error%lu wait%lu value%llu\n",type,hr,error,wait,(unsigned long long)completed);
        CloseHandle(event);
        ULONG listRefs=ID3D12GraphicsCommandList_Release(list),allocatorRefs=ID3D12CommandAllocator_Release(allocator);
        ULONG fenceRefs=ID3D12Fence_Release(fence),queueRefs=ID3D12CommandQueue_Release(queue);
        printf("QueueRelease type%u list%lu allocator%lu fence%lu queue%lu\n",type,listRefs,allocatorRefs,fenceRefs,queueRefs);
    }
}
static void resources(ID3D12Device* device) {
    const D3D12_HEAP_PROPERTIES heaps[]={
        {D3D12_HEAP_TYPE_DEFAULT,0,0,1,1},{D3D12_HEAP_TYPE_UPLOAD,0,0,1,1},
        {D3D12_HEAP_TYPE_READBACK,0,0,1,1},{D3D12_HEAP_TYPE_CUSTOM,1,2,1,1},
        {D3D12_HEAP_TYPE_CUSTOM,2,1,1,1},{D3D12_HEAP_TYPE_CUSTOM,3,1,1,1}};
    D3D12_RESOURCE_DESC desc={0};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width=4096;desc.Height=1;desc.DepthOrArraySize=1;desc.MipLevels=1;
    desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    for(unsigned h=0;h<6;++h){
        ID3D12Resource* resource=(void*)0x12345678;
        D3D12_RESOURCE_STATES state=h==1?D3D12_RESOURCE_STATE_GENERIC_READ:h==2?D3D12_RESOURCE_STATE_COPY_DEST:0;
        SetLastError(0xdeadbeef);
        HRESULT hr=ID3D12Device_CreateCommittedResource(device,&heaps[h],0,&desc,state,0,&IID_ID3D12Resource,(void**)&resource);
        DWORD error=GetLastError();printf("ResourceCreate heap%u hr%lx valid%u error%lu",h,hr,SUCCEEDED(hr)&&resource!=0,error);
        if(FAILED(hr)){printf(" out%p\n",resource);continue;}
        ULONG refs=ID3D12Device_AddRef(device);ID3D12Device_Release(device);printf(" deviceRefs%lu",refs);
        UINT64 va=ID3D12Resource_GetGPUVirtualAddress(resource);printf(" addressValid%u aligned256%u\n",va!=0,(va&255)==0);
        ID3D12Device* parent=0;SetLastError(0xdeadbeef);
        HRESULT dh=ID3D12Resource_GetDevice(resource,&IID_ID3D12Device,(void**)&parent);error=GetLastError();
        printf("ResourceDevice heap%u hr%lx same%u error%lu release%lu\n",h,dh,parent==device,error,parent?ID3D12Device_Release(parent):0);
        D3D12_HEAP_PROPERTIES got;D3D12_HEAP_FLAGS flags=0xcccc;memset(&got,0xcd,sizeof got);SetLastError(0xdeadbeef);
        HRESULT gh=ID3D12Resource_GetHeapProperties(resource,&got,&flags);error=GetLastError();
        printf("ResourceHeap heap%u hr%lx flags%x error%lu bytes",h,gh,flags,error);bytes(&got,sizeof got);puts("");
        for(unsigned m=0;m<4;++m){
            void* a=(void*)0x12345678;D3D12_RANGE range={m==3?4097:0,m==3?5000:0};
            SetLastError(0xdeadbeef);HRESULT mh=ID3D12Resource_Map(resource,m==2?1:0,m?&range:0,&a);error=GetLastError();
            printf("ResourceMap heap%u mode%u hr%lx valid%u unchanged%u error%lu",h,m,mh,SUCCEEDED(mh)&&a!=0,a==(void*)0x12345678,error);
            if(SUCCEEDED(mh)){
                void* b=0;HRESULT second=ID3D12Resource_Map(resource,0,0,&b);
                printf(" nested%lx same%u",second,a==b);
                if(SUCCEEDED(second))ID3D12Resource_Unmap(resource,0,0);
                ID3D12Resource_Unmap(resource,m==2?1:0,0);
            }
            puts("");
        }
        IUnknown* q=0;SetLastError(0xdeadbeef);HRESULT qh=ID3D12Resource_QueryInterface(resource,&IID_ID3D12Resource,(void**)&q);error=GetLastError();
        printf("ResourceQI heap%u hr%lx same%u error%lu release%lu\n",h,qh,(void*)q==(void*)resource,error,q?IUnknown_Release(q):0);
        printf("ResourceRelease heap%u count%lu\n",h,ID3D12Resource_Release(resource));
    }
}

int main(int argc, char** argv) {
    if ((argc != 2 && argc != 3) || !freopen(argv[1], "w", stdout)) return 1;
    const int onlyQueues=argc==3 && !strcmp(argv[2],"--queues");
    HMODULE d3d12 = LoadLibraryA("D3D12.DLL"), dxgi = LoadLibraryA("DXGI.DLL");
    PFN_D3D12_CREATE_DEVICE createDevice = (PFN_D3D12_CREATE_DEVICE)GetProcAddress(d3d12, "D3D12CreateDevice");
    HRESULT(WINAPI * createFactory)(UINT, REFIID, void**) =
        (HRESULT(WINAPI*)(UINT, REFIID, void**))GetProcAddress(dxgi, "CreateDXGIFactory2");
    printf("d3d12.dll %p D3D12CreateDevice %p\n", d3d12, createDevice);
    const char* initExports[]={"D3D12SerializeVersionedRootSignature","D3D12CreateVersionedRootSignatureDeserializer",
        "D3D12GetDebugInterface","D3D12GetInterface","D3D12SerializeRootSignature","D3D12CreateRootSignatureDeserializer"};
    for(unsigned ex=0;ex<sizeof initExports/sizeof initExports[0];++ex){
        SetLastError(0xdeadbeef);FARPROC proc=GetProcAddress(d3d12,initExports[ex]);
        printf("DeviceInitExport %s ptr%p rva%llx error%lu\n",initExports[ex],proc,
            (unsigned long long)((UINT_PTR)proc-(UINT_PTR)d3d12),GetLastError());
    }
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

        ID3D12Device* device = 0;
        SetLastError(0xdeadbeef);
        hr = createDevice((IUnknown*)adapter, D3D_FEATURE_LEVEL_12_0, &IID_ID3D12Device, (void**)&device);
        printf("D3D12CreateDevice hr %08lx error%lu\n", (unsigned long)hr,GetLastError());
        if (hr >= 0) {
            if(onlyQueues){queues(device);ID3D12Device_Release(device);IDXGIAdapter4_Release(adapter);break;}
            if(i==0)resources(device);
            // Native initializer1e7fc20 tries Device6 down to base; its SDK route queries the same interfaces.
            const GUID* initIids[]={&IID_ID3D12Device6,&IID_ID3D12Device5,&IID_ID3D12Device4,
                &IID_ID3D12Device3,&IID_ID3D12Device2,&IID_ID3D12Device1,&IID_ID3D12Device};
            for(unsigned ii=0;ii<7;++ii){
                IUnknown* queried=0;SetLastError(0xdeadbeef);
                HRESULT q=ID3D12Device_QueryInterface(device,initIids[ii],(void**)&queried);
                DWORD qe=GetLastError();
                printf("DeviceInitQI iid%u hr%lx valid%u same%u error%lu",6-ii,q,queried!=0,(void*)queried==(void*)device,qe);
                if(SUCCEEDED(q))printf(" release%lu",IUnknown_Release(queried));puts("");
                IUnknown* created=0;SetLastError(0xdeadbeef);
                HRESULT cr=createDevice((IUnknown*)adapter,D3D_FEATURE_LEVEL_12_0,initIids[ii],(void**)&created);
                DWORD ce=GetLastError();
                printf("DeviceInitCreate iid%u hr%lx valid%u same%u error%lu",6-ii,cr,created!=0,(void*)created==(void*)device,ce);
                if(SUCCEEDED(cr))printf(" release%lu",IUnknown_Release(created));puts("");
            }
            // 781f05 asks the base304B adapter descriptor; unlike Desc1 it has no Flags word.
            for(unsigned fill=0;fill<2;++fill){
                struct{DXGI_ADAPTER_DESC desc;BYTE tail[16];} data;memset(&data,fill?0xcd:0,sizeof data);
                SetLastError(0xdeadbeef);HRESULT result=IDXGIAdapter4_GetDesc(adapter,&data.desc);
                printf("AdapterDesc fill%u status%lx error%lu size%u bytes",fill,result,GetLastError(),(unsigned)sizeof data);
                bytes(&data,sizeof data);puts("");
            }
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
            // GTA's147ab6 sets process DPI after device creation and before enumerating its outputs.
            SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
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
                    struct{MONITORINFO info;BYTE tail[16];} monitor;
                    memset(&monitor,fill?0xcd:0,sizeof monitor);monitor.info.cbSize=sizeof monitor.info;
                    SetLastError(0xdeadbeef);BOOL ok=GetMonitorInfoA(data.desc.Monitor,&monitor.info);
                    printf("WarmMonitor fill %u result %d error %lu size %u bytes",fill,ok,GetLastError(),(unsigned)sizeof monitor);
                    bytes(&monitor,sizeof monitor);puts("");
                    struct{DEVMODEW mode;BYTE tail[16];} settings;
                    memset(&settings,fill?0xcd:0,sizeof settings);
                    settings.mode.dmSize=0;SetLastError(0xdeadbeef);
                    ok=EnumDisplaySettingsW(data.desc.DeviceName,ENUM_CURRENT_SETTINGS,&settings.mode);
                    printf("DisplaySettings fill %u result %d error %lu size %u bytes",fill,ok,GetLastError(),(unsigned)sizeof settings);
                    bytes(&settings,sizeof settings);puts("");
                }
                const GUID output6Iid={0x068346e8,0xaaec,0x4b84,{0xad,0xd7,0x13,0x7f,0x51,0x3f,0x77,0xa1}};
                IDXGIOutput6* output6=0;SetLastError(0xdeadbeef);
                hr=IDXGIOutput_QueryInterface(output,&output6Iid,(void**)&output6);
                printf("Output6 query hr %lx same %u error %lu\n",hr,(void*)output6==(void*)output,GetLastError());
                if(SUCCEEDED(hr)){
                    for(unsigned fill=0;fill<2;++fill){
                        struct{DXGI_OUTPUT_DESC1 desc;BYTE tail[16];} data;
                        memset(&data,fill?0xcd:0,sizeof data);SetLastError(0xdeadbeef);
                        hr=IDXGIOutput6_GetDesc1(output6,&data.desc);
                        printf("Output6Desc fill %u hr %lx error %lu size %u bytes",fill,hr,GetLastError(),(unsigned)sizeof data);
                        bytes(&data,sizeof data);puts("");
                    }
                    if(oi==0){
                        const UINT formats[]={28,29,24,10,87,27,0};
                        for(unsigned fi=0;fi<sizeof formats/sizeof formats[0];++fi){
                            UINT count=0;SetLastError(0xdeadbeef);
                            hr=IDXGIOutput6_GetDisplayModeList1(output6,(DXGI_FORMAT)formats[fi],0,&count,0);
                            printf("Modes count format %u hr %lx count %u error %lu\n",formats[fi],hr,count,GetLastError());
                            if(FAILED(hr)||count>512)continue;
                            const UINT capacities[]={0,1,count?count-1:0,count,count+1,768};
                            for(unsigned ci=0;ci<6;++ci){
                                struct{DXGI_MODE_DESC1 modes[768];BYTE tail[16];} data;
                                memset(&data,0xcd,sizeof data);UINT written=capacities[ci];SetLastError(0xdeadbeef);
                                hr=IDXGIOutput6_GetDisplayModeList1(output6,(DXGI_FORMAT)formats[fi],0,&written,data.modes);
                                unsigned changed=0;const BYTE* raw=(const BYTE*)&data;
                                for(unsigned k=0;k<sizeof data;++k)if(raw[k]!=0xcd)changed=k+1;
                                printf("Modes data format %u cap %u hr %lx count %u error %lu changed %u bytes",formats[fi],capacities[ci],hr,written,GetLastError(),changed);
                                bytes(&data,changed+16<sizeof data?changed+16:sizeof data);puts("");
                            }
                        }
                    }
                    printf("Output6 release %lu\n",IDXGIOutput6_Release(output6));
                }
                printf("Output release %lu\n",IDXGIOutput_Release(output));
            }
        }

            ID3D12Device_Release(device);
        }
        IDXGIAdapter4_Release(adapter);
    }
    IDXGIFactory6_Release(factory);
    FreeLibrary(dxgi);
    FreeLibrary(d3d12);
    puts("COMPLETE");
    return 0;
}
