// Prints what Wine answers to the Win32 calls of GTA's startup that boot.cpp hosts with fixed values: the registry
// keys, the game directory's final path, volume and storage query, the processor topology and affinity, the DLL
// and function addresses GetProcAddress returns, the administrator check and the local AppData folder.
// GUI subsystem avoids a conhost window taking focus from the native window/key fixture (GTA is GUI too).
// Build: x86_64-w64-mingw32-gcc -O1 -mwindows -o wine_probe.exe wine_probe.c -lshell32 -lole32 -luuid -ladvapi32 -lcfgmgr32 -ldxguid
// Run in a prefix with the reference's drive letters (dosdevices x: -> the home directory, as in the GTA prefix):
//   WINEPREFIX=<prefix> <GE-Proton11-3>/files/bin/wine wine_probe.exe
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <cfgmgr32.h>
#include <dxgi1_6.h>
#include <shlobj.h>
#include <stdio.h>
#include <wchar.h>

// Installed UCRT, not the probe compiler's msvcrt import library.
typedef int (__cdecl *RandFunction)(void);
typedef void (__cdecl *SeedFunction)(unsigned);
static RandFunction nativeRand;
static SeedFunction nativeSeed;
struct RandThread {unsigned seed;int fresh[8],seeded[8];DWORD freshError,seedError;};
static DWORD WINAPI randomThread(void* argument) {
    struct RandThread* state=argument;
    SetLastError(0xdeadbeef);
    for(unsigned i=0;i<8;++i){state->fresh[i]=nativeRand();Sleep(1);}
    state->freshError=GetLastError();SetLastError(0xdeadbeef);nativeSeed(state->seed);
    state->seedError=GetLastError();
    for(unsigned i=0;i<8;++i){state->seeded[i]=nativeRand();Sleep(1);}
    return 0;
}
static int randomStreams(void) {
    HMODULE library=LoadLibraryW(L"ucrtbase.dll");
    nativeRand=(RandFunction)GetProcAddress(library,"rand");nativeSeed=(SeedFunction)GetProcAddress(library,"srand");
    if(!nativeRand||!nativeSeed)return 2;
    struct RandThread states[2]={{.seed=0x12345678},{.seed=0xfedcba98}};
    HANDLE threads[2];nativeSeed(0x76543210);
    for(unsigned k=0;k<2;++k)threads[k]=CreateThread(0,0,randomThread,&states[k],0,0);
    int mainValues[8];for(unsigned i=0;i<8;++i){mainValues[i]=nativeRand();Sleep(1);}
    for(unsigned k=0;k<2;++k){
        if(!threads[k]||WaitForSingleObject(threads[k],5000)!=0)return 3;
        printf("RandThread%u seed%08x errors%lu/%lu fresh",k,states[k].seed,states[k].freshError,states[k].seedError);
        for(unsigned i=0;i<8;++i)printf(" %d",states[k].fresh[i]);printf(" seeded");
        for(unsigned i=0;i<8;++i)printf(" %d",states[k].seeded[i]);puts("");CloseHandle(threads[k]);
    }
    printf("RandMain seed76543210 values");for(unsigned i=0;i<8;++i)printf(" %d",mainValues[i]);
    puts("\nCOMPLETE");return 0;
}
static void bytes(const void* p, size_t n) {
    for (size_t k = 0; k < n; k++) printf(" %02x", ((const BYTE*)p)[k]);
}

// Protection533d316 dereferences7ffe0014. Read the installed OS page itself;
// neither GetTickCount nor X11 event time identifies this clock.
static int sharedSystemTime(void) {
    MEMORY_BASIC_INFORMATION memory={0};
    const void* page=(const void*)(UINT_PTR)0x7ffe0000;
    SIZE_T queried=VirtualQuery(page,&memory,sizeof memory);
    printf("SharedTimePage size%llu base%llx region%llu state%lx protect%lx\n",
        (unsigned long long)queried,(unsigned long long)(UINT_PTR)memory.BaseAddress,
        (unsigned long long)memory.RegionSize,memory.State,memory.Protect);
    if(!queried||memory.State!=MEM_COMMIT||(memory.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return 2;
    volatile const DWORD* words=(volatile const DWORD*)page;
    unsigned changed=0,stable=0;ULONGLONG last=0;
    for(unsigned k=0;k<512;++k) {
        FILETIME before,after,precise;
        SetLastError(0xdeadbeef);GetSystemTimeAsFileTime(&before);
        DWORD high1,low,high2;unsigned spins=0;
        do {high1=words[0x18/4];low=words[0x14/4];high2=words[0x1c/4];++spins;}while(high1!=high2&&spins<1024);
        GetSystemTimeAsFileTime(&after);GetSystemTimePreciseAsFileTime(&precise);
        ULARGE_INTEGER b={.LowPart=before.dwLowDateTime,.HighPart=before.dwHighDateTime};
        ULARGE_INTEGER a={.LowPart=after.dwLowDateTime,.HighPart=after.dwHighDateTime};
        ULARGE_INTEGER q={.LowPart=precise.dwLowDateTime,.HighPart=precise.dwHighDateTime};
        ULONGLONG shared=((ULONGLONG)high1<<32)|low;
        printf("SharedTime index%u before%llu low%lu high1%lu high2%lu after%llu precise%llu tick%llu error%lu spins%u\n",
            k,b.QuadPart,low,high1,high2,a.QuadPart,q.QuadPart,(unsigned long long)GetTickCount64(),GetLastError(),spins);
        if(k&&shared!=last)++changed;
        if(b.QuadPart==a.QuadPart&&shared==b.QuadPart)++stable;
        last=shared;Sleep(1);
    }
    printf("SharedTimeEnd changed%u exactStable%u\nCOMPLETE\n",changed,stable);
    return 0;
}

// Compare the actual WinMM clock with an independently bracketed platform clock.
// File handshakes bound the query without assuming either clock's origin.
static int timeClock(const char* prefix) {
    typedef DWORD (WINAPI *ClockFunction)(void);
    HMODULE library=LoadLibraryW(L"winmm.dll");
    ClockFunction query=(ClockFunction)GetProcAddress(library,"timeGetTime");
    if(!query)return 2;
    char request[1024],answer[1024],temporary[1024];
    if(snprintf(request,sizeof request,"%s.request",prefix)>=sizeof request ||
       snprintf(answer,sizeof answer,"%s.answer",prefix)>=sizeof answer ||
       snprintf(temporary,sizeof temporary,"%s.answer.tmp",prefix)>=sizeof temporary)return 2;
    printf("TimeClockPaths request%s answer%s tick%llu\n",request,answer,(unsigned long long)GetTickCount64());
    puts("TimeClockReady");fflush(stdout);
    for(unsigned sequence=1;sequence<=32;++sequence){
        ULONGLONG deadline=GetTickCount64()+(sequence==1?10000:3000);
        unsigned observed=0;
        do {
            FILE* input=fopen(request,"rb");
            if(input){if(fscanf(input,"%u",&observed)!=1)observed=0;fclose(input);}
            if(observed==sequence)break;
            Sleep(1);
        } while(GetTickCount64()<deadline);
        if(observed!=sequence){printf("TimeClockTimeout sequence%u observed%u tick%llu error%lu\n",sequence,observed,(unsigned long long)GetTickCount64(),GetLastError());return 3;}
        SetLastError(0xdeadbeef);
        DWORD clock=query(),error=GetLastError();
        ULONGLONG tick=GetTickCount64();
        FILE* output=fopen(temporary,"wb");
        if(!output)return 4;
        fprintf(output,"%u %lu %llu %lu\n",sequence,clock,(unsigned long long)tick,error);
        if(fclose(output)||!MoveFileExA(temporary,answer,MOVEFILE_REPLACE_EXISTING))return 4;
        printf("TimeClock sequence%u clock%lu tick%llu error%lu\n",sequence,clock,(unsigned long long)tick,error);
        fflush(stdout);
    }
    puts("COMPLETE");return 0;
}

static void wide(const char* tag, const wchar_t* s) {
    printf("%s '", tag);
    for (; *s; s++) printf(*s < 128 ? "%c" : "\\u%04x", *s);
    printf("'\n");
}

static void key(const char* name) {
    HKEY k;
    LONG r = RegOpenKeyExA(HKEY_LOCAL_MACHINE, name, 0, 0x20019, &k);
    printf("key %s -> %ld\n", name, r);
    if (r) return;
    for (DWORD i = 0;; i++) {
        char n[256];
        BYTE d[1024];
        DWORD nl = sizeof n, dl = sizeof d, t;
        if (RegEnumValueA(k, i, n, &nl, 0, &t, d, &dl)) break;
        printf("  '%s' type %lu size %lu:", n, t, dl);
        bytes(d, dl);
        if (t == REG_SZ) printf("  \"%s\"", (char*)d);
        printf("\n");
    }
    RegCloseKey(k);
}

// --versions must be built with the GTA executable's RT_MANIFEST to query its Windows10 view.
static int versions(void) {
    OSVERSIONINFOEXW version = {0};
    version.dwOSVersionInfoSize = sizeof version;
    GetVersionExW((OSVERSIONINFOW*)&version);
    printf("OS version %lu.%lu build %lu size %u\n", version.dwMajorVersion, version.dwMinorVersion,
           version.dwBuildNumber, (unsigned)sizeof version);
    const DWORD builds[] = {0, 7600, 9200, 14394, 18362, 19041, 19045, 19046, 22000, 26000, 0xffffffff};
    const DWORD sizes[] = {0, sizeof version};  // 23ebb00 leaves size0; system adapter query uses sizeof.
    for (unsigned j = 0; j < sizeof sizes / sizeof sizes[0]; ++j)
    for (unsigned k = 0; k < sizeof builds / sizeof builds[0]; ++k) {
        memset(&version, 0, sizeof version);
        version.dwOSVersionInfoSize = sizes[j];
        version.dwBuildNumber = builds[k];
        ULONGLONG mask = VerSetConditionMask(0, VER_BUILDNUMBER, VER_GREATER_EQUAL);
        SetLastError(0xdeadbeef);
        BOOL ok = VerifyVersionInfoW(&version, VER_BUILDNUMBER, mask);
        printf("Verify size %lu build %lu mask %llx -> %d error %lu\n", sizes[j], builds[k],
               (unsigned long long)mask, ok, GetLastError());
    }
    puts("COMPLETE");
    return 0;
}

// 23eae40 driver-library initialization: search-system32 and plain-name loads.
static int driverLibraries(void) {
    const wchar_t* names[] = {L"msasn1.dll", L"cryptnet.dll", L"drvstore.dll", L"devobj.dll", L"wldp.dll", L"cryptbase.dll", L"nvapi64.dll"};
    const DWORD flags[] = {0x800, 0};
    for (unsigned j = 0; j < sizeof flags / sizeof flags[0]; ++j) {
        HMODULE modules[7] = {0};
        for (unsigned k = 0; k < sizeof names / sizeof names[0]; ++k) {
            SetLastError(0xdeadbeef);
            HMODULE module = LoadLibraryExW(names[k], 0, flags[j]);
            printf("LoadLibraryExW %ls flags %lx -> %p error %lu\n", names[k], flags[j], module, GetLastError());
            modules[k] = module;
        }
        for (unsigned k = 7; k-- > 0;) if (modules[k]) {
            SetLastError(0xdeadbeef);
            printf("  FreeLibrary %ls -> %d", names[k], FreeLibrary(modules[k]));
            printf(" error %lu\n", GetLastError());
        }
    }
    puts("COMPLETE");
    return 0;
}

// LocalFree(NULL) after23eb290 and LocalAlloc fixed/zeroed buffers in23ea500.
static int localBlocks(void) {
    SetLastError(0xdeadbeef);
    HLOCAL result = LocalFree(0);
    printf("LocalFree null -> %p error %lu\n", result, GetLastError());
    const UINT flags[] = {0, 0x40};
    const SIZE_T sizes[] = {0, 1, 260};
    for (unsigned j = 0; j < 2; ++j) for (unsigned k = 0; k < 3; ++k) {
        SetLastError(0xdeadbeef);
        HLOCAL block = LocalAlloc(flags[j], sizes[k]);
        printf("LocalAlloc flags %x size %llu -> %s error %lu", flags[j],
               (unsigned long long)sizes[k], block ? "block" : "null", GetLastError());
        if (block && flags[j] == 0x40) {
            unsigned nonzero = 0;
            for (SIZE_T i = 0; i < sizes[k]; ++i) nonzero += ((const BYTE*)block)[i] != 0;
            printf(" nonzero %u", nonzero);
        }
        puts("");
        SetLastError(0xdeadbeef);
        result = LocalFree(block);
        printf("  LocalFree -> %p error %lu\n", result, GetLastError());
    }
    puts("COMPLETE");
    return 0;
}

// 23a6630 asks DXVK-NVAPI's private query IDs before initialization; use the GTA display setup.
static int nvapi(void) {
    HMODULE module = LoadLibraryExW(L"nvapi64.dll", 0, 0x800);
    if (!module) return 1;
    typedef void* (__cdecl *Query)(unsigned);
    typedef int (__cdecl *Initialize)(void);
    Query query = (Query)GetProcAddress(module, "nvapi_QueryInterface");
    if (!query) return 2;
    printf("module %p query %p\n", module, query);
    const unsigned ids[] = {0xad298d3f, 0x0150e828, 0x33c7358c, 0x593e8644};
    for (unsigned k = 0; k < 4; ++k) {
        void* result = query(ids[k]);
        printf("Query %08x -> %p", ids[k], result);
        if (result) printf(" RVA %llx", (unsigned long long)((ULONG_PTR)result - (ULONG_PTR)module));
        puts("");
    }
    Initialize initialize = (Initialize)query(0x0150e828);
    if (!initialize) return 3;
    for (unsigned k = 0; k < 3; ++k) {
        SetLastError(0xdeadbeef);
        int status = initialize();
        printf("Initialize %u status %d lastError %lu\n", k, status, GetLastError());
    }
    typedef int (__cdecl *DriverVersion)(DWORD*, char*);
    DriverVersion driver = (DriverVersion)query(0x2926aaad);
    if (!driver) return 5;
    printf("Driver query RVA %llx\n", (unsigned long long)((ULONG_PTR)driver - (ULONG_PTR)module));
    DWORD version = 0xdecafbad;
    char branch[64];
    memset(branch, 0xcd, sizeof branch);
    SetLastError(0xdeadbeef);
    int status = driver(&version, branch);
    printf("Driver status %d version %lu error %lu bytes", status, version, GetLastError());
    bytes(branch, sizeof branch);
    puts("");
    const unsigned gpuIds[] = {0xe5ac921f, 0x34ef9506, 0xc7026a87, 0xceee8e9f,
                               0x46fbeb03, 0x5a04b644, 0xdcb616c3, 0x9abdd40d};
    for (unsigned k = 0; k < sizeof gpuIds / sizeof gpuIds[0]; ++k) {
        void* result = query(gpuIds[k]);
        printf("GPU query %08x -> %p", gpuIds[k], result);
        if (result) printf(" RVA %llx", (unsigned long long)((ULONG_PTR)result - (ULONG_PTR)module));
        puts("");
    }
    typedef int (__cdecl *EnumPhysical)(void**, DWORD*);
    EnumPhysical enumerate = (EnumPhysical)query(0xe5ac921f);
    if (!enumerate) return 6;
    void* handles[64];
    memset(handles, 0xcd, sizeof handles);
    DWORD count = 0xdecafbad;
    SetLastError(0xdeadbeef);
    status = enumerate(handles, &count);
    printf("EnumPhysical status %d count %lu error %lu\n", status, count, GetLastError());
    for (unsigned k = 0; k < 64; ++k) printf(" handle%u %p\n", k, handles[k]);
    typedef int (__cdecl *EnumDisplay)(DWORD, void**);
    EnumDisplay enumDisplay = (EnumDisplay)query(0x9abdd40d);
    if (!enumDisplay) return 7;
    const DWORD indices[] = {0, 1, 2, 63, 64, 0xffffffff};
    void* firstDisplay = 0;
    for (unsigned k = 0; k < sizeof indices / sizeof indices[0]; ++k) {
        void* display = (void*)(ULONG_PTR)0xcdcdcdcdcdcdcdcdULL;
        SetLastError(0xdeadbeef);
        status = enumDisplay(indices[k], &display);
        printf("EnumDisplay index %lu status %d handle %p error %lu\n", indices[k], status, display, GetLastError());
        if (indices[k] == 0 && status == 0) firstDisplay = display;
    }
    typedef int (__cdecl *PhysicalFromDisplay)(void*, void**, DWORD*);
    PhysicalFromDisplay fromDisplay = (PhysicalFromDisplay)query(0x34ef9506);
    if (!fromDisplay || !firstDisplay) return 8;
    memset(handles, 0xcd, sizeof handles);
    count = 0xdecafbad;
    SetLastError(0xdeadbeef);
    status = fromDisplay(firstDisplay, handles, &count);
    printf("PhysicalFromDisplay status %d count %lu error %lu\n", status, count, GetLastError());
    for (unsigned k = 0; k < 64; ++k) printf(" from%u %p\n", k, handles[k]);
    typedef int (__cdecl *GpuName)(void*, char*);
    GpuName fullName = (GpuName)query(0xceee8e9f);
    if (!fullName) return 9;
    char name[64];
    memset(name, 0xcd, sizeof name);
    SetLastError(0xdeadbeef);
    status = fullName(handles[0], name);
    printf("FullName status %d error %lu bytes", status, GetLastError());
    bytes(name, sizeof name); puts("");
    typedef int (__cdecl *GpuScalar)(void*, DWORD*);
    const unsigned scalars[] = {0xc7026a87, 0x46fbeb03, 0x5a04b644};
    for (unsigned k = 0; k < 3; ++k) {
        GpuScalar scalar = (GpuScalar)query(scalars[k]);
        if (!scalar) return 10;
        DWORD value = 0xdecafbad;
        SetLastError(0xdeadbeef);
        status = scalar(handles[0], &value);
        printf("Scalar %08x status %d value %lu error %lu\n", scalars[k], status, value, GetLastError());
    }
    typedef int (__cdecl *GpuClocks)(void*, void*);
    GpuClocks clocks = (GpuClocks)query(0xdcb616c3);
    if (!clocks) return 11;
    BYTE clockData[264];
    memset(clockData, 0, sizeof clockData);
    ((DWORD*)clockData)[0] = 0x20108;  // 1ecbe05: V2 (264 bytes), boost clocks type2.
    ((DWORD*)clockData)[1] = 2;
    SetLastError(0xdeadbeef);
    status = clocks(handles[0], clockData);
    printf("Clocks status %d error %lu bytes", status, GetLastError());
    bytes(clockData, sizeof clockData); puts("");



    puts("COMPLETE");
    return 0;
}

// 22f0030 resolves these public GDI kernel-thunk exports before querying display memory.
static int gdi(void) {
    SetLastError(0xdeadbeef);
    HMODULE module=LoadLibraryA("gdi32.dll");
    printf("GDI module %p error %lu\n",module,GetLastError());
    if(!module)return 2;
    const char* names[]={
        "D3DKMTCloseAdapter",
        "D3DKMTCreateAllocation",
        "D3DKMTCreateAllocation2",
        "D3DKMTCreateContext",
        "D3DKMTCreateContextVirtual",
        "D3DKMTCreateDevice",
        "D3DKMTCreatePagingQueue",
        "D3DKMTCreateSynchronizationObject",
        "D3DKMTCreateSynchronizationObject2",
        "D3DKMTDestroyAllocation",
        "D3DKMTDestroyAllocation2",
        "D3DKMTDestroyContext",
        "D3DKMTDestroyDevice",
        "D3DKMTDestroyPagingQueue",
        "D3DKMTDestroySynchronizationObject",
        "D3DKMTEscape",
        "D3DKMTEvict",
        "D3DKMTFreeGpuVirtualAddress",
        "D3DKMTGetDeviceState",
        "D3DKMTLock",
        "D3DKMTLock2",
        "D3DKMTMakeResident",
        "D3DKMTMapGpuVirtualAddress",
        "D3DKMTOpenAdapterFromDeviceName",
        "D3DKMTOpenAdapterFromGdiDisplayName",
        "D3DKMTOpenAdapterFromHdc",
        "D3DKMTOpenAdapterFromLuid",
        "D3DKMTOpenResourceFromNtHandle",
        "D3DKMTPresent",
        "D3DKMTQueryAdapterInfo",
        "D3DKMTQueryAllocationResidency",
        "D3DKMTQueryStatistics",
        "D3DKMTRender",
        "D3DKMTReserveGpuVirtualAddress",
        "D3DKMTSignalSynchronizationObject",
        "D3DKMTSignalSynchronizationObject2",
        "D3DKMTSignalSynchronizationObjectFromCpu",
        "D3DKMTSignalSynchronizationObjectFromGpu",
        "D3DKMTSignalSynchronizationObjectFromGpu2",
        "D3DKMTSubmitCommand",
        "D3DKMTSubmitSignalSyncObjectsToHwQueue",
        "D3DKMTSubmitWaitForSyncObjectsToHwQueue",
        "D3DKMTUnlock",
        "D3DKMTUnlock2",
        "D3DKMTUpdateGpuVirtualAddress",
        "D3DKMTWaitForSynchronizationObject",
        "D3DKMTWaitForSynchronizationObject2",
        "D3DKMTWaitForSynchronizationObjectFromCpu",
        "D3DKMTWaitForSynchronizationObjectFromGpu",
};
    for(unsigned k=0;k<sizeof names/sizeof names[0];++k) {
        SetLastError(0xdeadbeef);
        FARPROC proc=GetProcAddress(module,names[k]);
        printf("Export %s -> %p RVA %llx error %lu\n",names[k],proc,
            proc?(unsigned long long)((uintptr_t)proc-(uintptr_t)module):0,GetLastError());
    }
    puts("COMPLETE");
    return 0;
}

// 1ecc14d/1ecc1a5: adapter interface GUID at image271a718, null DeviceID, flags0.
static int deviceInterfaces(void) {
    GUID guid={0x1ca05180,0xa699,0x450a,{0x9a,0x0c,0xde,0x4f,0xbe,0x3d,0xdd,0x89}};
    ULONG n=0xdecafbad;
    SetLastError(0xdeadbeef);
    CONFIGRET status=CM_Get_Device_Interface_List_SizeW(&n,&guid,0,0);
    printf("Interface size status %lu count %lu error %lu\n",status,n,GetLastError());
    if(status||n>32768)return 2;
    ULONG sizes[]={0,1,2,96,97,193,194,n,n+1,32768};
    WCHAR output[32768];
    for(unsigned k=0;k<sizeof sizes/sizeof sizes[0];++k) {
        memset(output,0xcd,sizeof output);
        SetLastError(0xdeadbeef);
        status=CM_Get_Device_Interface_ListW(&guid,0,output,sizes[k],0);
        printf("Interface list capacity %lu status %lu error %lu bytes",sizes[k],status,GetLastError());
        bytes(output,(n+2)*2); puts("");
    }
    puts("COMPLETE");
    return 0;
}

// Layouts/prototypes: Wine windows/ddk/d3dkmthk.h; native adapter-memory helper1ecbb80.
static int openAdapters(void) {
    // GTA's adapter helper1ecd390 has created/queried DXGI before the GDI list in1ecbb80.
    HMODULE dxgi=LoadLibraryA("dxgi.dll");
    typedef HRESULT (WINAPI *CreateFactory)(UINT,const GUID*,void**);
    CreateFactory create=(CreateFactory)GetProcAddress(dxgi,"CreateDXGIFactory2");
    IDXGIFactory7* factory=0; IDXGIAdapter4* adapter=0; DXGI_ADAPTER_DESC3 info;
    HRESULT hr=create(0,&IID_IDXGIFactory7,(void**)&factory);
    if(FAILED(hr))return 4;
    hr=IDXGIFactory7_EnumAdapterByGpuPreference(factory,0,DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,&IID_IDXGIAdapter4,(void**)&adapter);
    if(FAILED(hr))return 4;
    hr=IDXGIAdapter4_GetDesc3(adapter,&info);
    printf("DXGI warmup status %lx luid %lx:%lx vendor %x device %x\n",hr,info.AdapterLuid.HighPart,info.AdapterLuid.LowPart,info.VendorId,info.DeviceId);
    if(FAILED(hr))return 4;

    GUID guid={0x1ca05180,0xa699,0x450a,{0x9a,0x0c,0xde,0x4f,0xbe,0x3d,0xdd,0x89}};
    WCHAR names[32768];
    CONFIGRET cm=CM_Get_Device_Interface_ListW(&guid,0,names,32768,0);
    if(cm)return 2;
    HMODULE module=LoadLibraryA("gdi32.dll");
    typedef LONG (WINAPI *Thunk)(void*);
    Thunk open=(Thunk)GetProcAddress(module,"D3DKMTOpenAdapterFromDeviceName"),
          query=(Thunk)GetProcAddress(module,"D3DKMTQueryAdapterInfo"),
          close=(Thunk)GetProcAddress(module,"D3DKMTCloseAdapter"),
          statistics=(Thunk)GetProcAddress(module,"D3DKMTQueryStatistics");
    if(!open||!query||!close||!statistics)return 3;
    struct Open { const WCHAR* name; UINT handle; LUID luid; } desc;
    struct Query { UINT handle,type; void* data; UINT size; } request;
    UINT types[]={15,70,63,62}; UINT sizes[]={4,4,40,64};
    unsigned index=0;
    for(WCHAR* name=names;*name;name+=wcslen(name)+1,++index) {
        memset(&desc,0xcd,sizeof desc);desc.name=name;
        SetLastError(0xdeadbeef);
        LONG result=open(&desc);
        printf("Open index %u status %lx error %lu handle %x luid %lx:%lx bytes",index,result,GetLastError(),desc.handle,desc.luid.HighPart,desc.luid.LowPart);
        bytes((BYTE*)&desc+8,sizeof desc-8);puts("");
        if(result)continue;
        for(unsigned j=0;j<4;++j)for(unsigned fill=0;fill<2;++fill) {
            BYTE data[80];memset(data,fill?0xcd:0,sizeof data);
            memset(&request,0xcd,sizeof request);
            request.handle=desc.handle;request.type=types[j];request.data=data;request.size=sizes[j];
            SetLastError(0xdeadbeef);
            result=query(&request);
            printf("Query index %u type %u size %u fill %u status %lx error %lu bytes",index,types[j],sizes[j],fill,result,GetLastError());
            bytes(data,sizeof data);puts("");
        }
        for(unsigned fill=0;fill<2;++fill) {
            BYTE data[0x328],before[0x328];memset(data,fill?0xcd:0,sizeof data);
            UINT type=0;memcpy(data,&type,4);memcpy(data+4,&desc.luid,8);memcpy(before,data,sizeof data);
            SetLastError(0xdeadbeef);result=statistics(data);
            printf("Statistics index %u fill %u status %lx error %lu changed %d bytes",index,fill,result,GetLastError(),memcmp(data,before,sizeof data)!=0);
            bytes(data,sizeof data);puts("");
        }
        UINT handle=desc.handle;SetLastError(0xdeadbeef);
        result=close(&handle);printf("Close index %u status %lx handle %x error %lu\n",index,result,handle,GetLastError());
    }
    // 146d8d checks the IID at GTA rdata248f158, after the GDI memory queries.
    const GUID supportedInterface={0x54ec77fa,0x1377,0x44e6,{0x8c,0x32,0x88,0xfd,0x5f,0x44,0xc8,0x4c}};
    for(unsigned fill=0;fill<2;++fill) {
        LARGE_INTEGER version;memset(&version,fill?0xcd:0,sizeof version);
        SetLastError(0xdeadbeef);
        hr=IDXGIAdapter4_CheckInterfaceSupport(adapter,&supportedInterface,&version);
        printf("CheckInterfaceSupport fill %u status %lx error %lu bytes",fill,hr,GetLastError());
        bytes(&version,sizeof version);puts("");
    }
    IDXGIAdapter4_Release(adapter);IDXGIFactory7_Release(factory);
    puts("COMPLETE");
    return 0;
}

struct MonitorProbe {unsigned count;BOOL keep;};
static BOOL CALLBACK monitorCallback(HMONITOR monitor,HDC dc,LPRECT rect,LPARAM context) {
    struct MonitorProbe* state=(struct MonitorProbe*)context;
    ++state->count;
    printf("Monitor callback id %p dc %p rect %ld,%ld,%ld,%ld keep %d\n",monitor,dc,
           rect->left,rect->top,rect->right,rect->bottom,state->keep);
    return state->keep;
}
// 1477a9 enumerates without dc/clip and then1477c2 selects the primary monitor at0,0.
static int monitors(void) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    MONITORINFO warm={sizeof warm};GetMonitorInfoA((HMONITOR)(UINT_PTR)1,&warm);
    for(unsigned stop=0;stop<2;++stop){
        struct MonitorProbe state={0,!stop};SetLastError(0xdeadbeef);
        BOOL result=EnumDisplayMonitors(0,0,monitorCallback,(LPARAM)&state);
        printf("Monitor enumeration keep %d result %d count %u error %lu\n",state.keep,result,state.count,GetLastError());
    }
    POINT point={0,0};SetLastError(0xdeadbeef);
    HMONITOR primary=MonitorFromPoint(point,MONITOR_DEFAULTTOPRIMARY);
    printf("Monitor primary id %p error %lu\n",primary,GetLastError());
    point.x=1;point.y=1;SetLastError(0xdeadbeef);
    primary=MonitorFromPoint(point,MONITOR_DEFAULTTONEAREST);
    printf("Monitor nearest point1,1 id %p error %lu\n",primary,GetLastError());
    HMODULE shcore=LoadLibraryA("shcore.dll");
    HRESULT(WINAPI* dpi)(HMONITOR,int,UINT*,UINT*)=(void*)GetProcAddress(shcore,"GetDpiForMonitor");
    if(!dpi)return 2;
    for(unsigned fill=0;fill<2;++fill){
        struct{UINT value;BYTE guard[16];} x,y;memset(&x,fill?0xcd:0,sizeof x);y=x;
        SetLastError(0xdeadbeef);HRESULT result=dpi(primary,0,&x.value,&y.value);
        printf("Monitor dpi fill%u status%lx error%lu x",fill,result,GetLastError());bytes(&x,sizeof x);
        printf(" y");bytes(&y,sizeof y);puts("");
    }
    puts("COMPLETE");return 0;
}

// 1ecb85b asks QDC_ONLY_ACTIVE_PATHS with256 path/mode capacity and no topology output.
static int displayConfig(void) {
    MONITORINFO warm={sizeof warm};GetMonitorInfoA((HMONITOR)(UINT_PTR)1,&warm);
    const UINT32 capacities[]={0,1,256};
    for(unsigned fill=0;fill<2;++fill)for(unsigned c=0;c<3;++c){
        struct{DISPLAYCONFIG_PATH_INFO data[256];BYTE guard[16];} paths;
        struct{DISPLAYCONFIG_MODE_INFO data[256];BYTE guard[16];} modes;
        memset(&paths,fill?0xcd:0,sizeof paths);memset(&modes,fill?0xcd:0,sizeof modes);
        UINT32 pathCount=capacities[c],modeCount=capacities[c];SetLastError(0xdeadbeef);
        LONG status=QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&pathCount,paths.data,&modeCount,modes.data,0);
        unsigned pathChanges=0,modeChanges=0;
        for(size_t n=0;n<sizeof paths;++n)pathChanges+=((BYTE*)&paths)[n]!=(fill?0xcd:0);
        for(size_t n=0;n<sizeof modes;++n)modeChanges+=((BYTE*)&modes)[n]!=(fill?0xcd:0);
        printf("DisplayConfig fill%u cap%u status%ld paths%u modes%u error%lu changed%u/%u sizes%u/%u\n",
               fill,capacities[c],status,pathCount,modeCount,GetLastError(),pathChanges,modeChanges,
               (unsigned)sizeof paths.data[0],(unsigned)sizeof modes.data[0]);
        if(status==ERROR_INSUFFICIENT_BUFFER){printf("Short path bytes");bytes(paths.data,sizeof paths.data[0]);puts("");
                                              printf("Short mode bytes");bytes(modes.data,sizeof modes.data[0]);puts("");}
        if(!status){printf("Paths bytes");bytes(paths.data,pathCount*sizeof paths.data[0]);puts("");
                    printf("Modes bytes");bytes(modes.data,modeCount*sizeof modes.data[0]);puts("");}
    }
    puts("COMPLETE");return 0;
}

// 781f68..782055 calls slIsFeatureSupported with AdapterInfo UUID/version1 and the GPU's8B LUID.
static int streamline(void) {
    HMODULE module=LoadLibraryA("Z:\\home\\adityas\\Games\\GTAV\\sl.interposer.dll");
    if(!module){printf("Streamline load failed%lu\n",GetLastError());return 2;}
    int(WINAPI* supported)(unsigned,const void*)=(void*)GetProcAddress(module,"slIsFeatureSupported");
    if(!supported)return 3;
    const unsigned features[]={4,0,1,2,3,5,1000,1001,1002,9999};
    UINT64 luid=0x3f3;
    for(unsigned fill=0;fill<2;++fill)for(unsigned i=0;i<sizeof features/sizeof features[0];++i){
        struct{UINT64 next;GUID type;UINT version,pad;const void* luid;UINT size,pad2;void* vk;BYTE guard[16];} info;
        memset(&info,fill?0xcd:0,sizeof info);
        info.next=0;info.type=(GUID){0x0677315f,0xa746,0x4492,{0x9f,0x42,0xcb,0x61,0x42,0xc9,0xc3,0xd4}};
        info.version=1;info.pad=0;info.luid=&luid;info.size=8;info.vk=0; // GTA leaves pad2 unspecified.
        BYTE before[sizeof info];memcpy(before,&info,sizeof info);SetLastError(0xdeadbeef);
        int result=supported(features[i],&info);
        printf("Streamline feature%u fill%u result%d error%lu unchanged%u\n",
               features[i],fill,result,GetLastError(),!memcmp(before,&info,sizeof info));
    }
    puts("COMPLETE");return 0;
}

// 15b94e8 checks SM_REMOTESESSION before testing remote-session registry keys.
static int metrics(void) {
    for(unsigned call=0;call<3;++call){
        SetLastError(0xdeadbeef);
        int result=GetSystemMetrics(SM_REMOTESESSION);
        printf("Metric remote call %u result %d error %lu\n",call,result,GetLastError());
    }
    puts("COMPLETE");return 0;
}

// 1472a1 requests MONITORINFO size40 for output monitor identity1.
static int monitor(void) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    for(unsigned fill=0;fill<2;++fill){
        struct{MONITORINFO info;BYTE tail[16];} data;
        memset(&data,fill?0xcd:0,sizeof data);data.info.cbSize=sizeof data.info;
        SetLastError(0xdeadbeef);
        BOOL result=GetMonitorInfoA((HMONITOR)(UINT_PTR)1,&data.info);
        printf("Monitor fill %u result %d error %lu size %u bytes",fill,result,GetLastError(),(unsigned)sizeof data);
        bytes(&data,sizeof data);puts("");
    }
    puts("COMPLETE");return 0;
}

// 147ab6 asks PER_MONITOR_AWARE_V2; GTA manifest and actual first/repeated process requests.
static int dpi(void) {
    DPI_AWARENESS_CONTEXT context=GetThreadDpiAwarenessContext();
    printf("DPI before %p\n",context);
    for(unsigned call=0;call<3;++call){
        SetLastError(0xdeadbeef);
        BOOL result=SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        DWORD error=GetLastError();
        printf("DPI call %u result %d error %lu context %p\n",call,result,error,GetThreadDpiAwarenessContext());
    }
    puts("COMPLETE");return 0;
}

static int graphicsEvent(void) {
    for(unsigned call=0;call<3;++call){
        SetLastError(0xdeadbeef);
        HANDLE event=CreateEventExA(0,0,0,0x1f0003);DWORD error=GetLastError();
        printf("GraphicsEvent call%u valid%u error%lu",call,event!=0,error);
        if(!event)return 1;
        printf(" initial%lu",WaitForSingleObject(event,0));
        printf(" set%d",SetEvent(event));
        DWORD first=WaitForSingleObject(event,0),second=WaitForSingleObject(event,0);
        printf(" waits%lu,%lu close%d\n",first,second,CloseHandle(event));
    }
    POINT primary={0,0};MonitorFromPoint(primary,MONITOR_DEFAULTTOPRIMARY);
    for(unsigned flags=0;flags<3;++flags){
        SetLastError(0xdeadbeef);HMONITOR monitor=MonitorFromWindow(0,flags);
        printf("GraphicsMonitor flags%u monitor%p error%lu\n",flags,monitor,GetLastError());
    }
    puts("COMPLETE");return 0;
}

// Read the installed group icon through user32 and dump the actual native bitmap (no drawing).
static int windowIcon(void) {
    HMODULE game=GetModuleHandleW(0); // Probe links the installed group32512; same module semantics as GTA.
    if(!game||!FindResourceW(game,MAKEINTRESOURCEW(32512),MAKEINTRESOURCEW(14)))return 2;
    HRSRC resource=FindResourceW(game,MAKEINTRESOURCEW(32512),MAKEINTRESOURCEW(14));
    BYTE* group=LockResource(LoadResource(game,resource));
    const int sizes[]={16,24,32,48,64};
    for(unsigned i=0;i<5;++i)printf("WindowIconSelect size%d id%d\n",sizes[i],LookupIconIdFromDirectoryEx(group,TRUE,sizes[i],sizes[i],LR_DEFAULTCOLOR));
    HICON icon=LoadIconA(game,MAKEINTRESOURCEA(32512));ICONINFO info={0};
    if(!icon||!GetIconInfo(icon,&info))return 3;
    BITMAP bitmap={0};if(!GetObjectA(info.hbmColor,sizeof bitmap,&bitmap))return 4;
    BITMAPINFO header={0};header.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    header.bmiHeader.biWidth=bitmap.bmWidth;header.bmiHeader.biHeight=-bitmap.bmHeight;
    header.bmiHeader.biPlanes=1;header.bmiHeader.biBitCount=32;header.bmiHeader.biCompression=BI_RGB;
    unsigned n=bitmap.bmWidth*bitmap.bmHeight*4;BYTE* pixels=malloc(n);
    HDC dc=GetDC(0);int rows=GetDIBits(dc,info.hbmColor,0,bitmap.bmHeight,pixels,&header,DIB_RGB_COLORS);ReleaseDC(0,dc);
    printf("WindowIconPixels width%ld height%ld rows%d bytes%u\n",bitmap.bmWidth,bitmap.bmHeight,rows,n);
    if(rows!=bitmap.bmHeight)return 5;
    for(unsigned j=0;j<n;j+=4){BYTE b=pixels[j];pixels[j]=pixels[j+2];pixels[j+2]=b;}
    FILE* output=fopen("Z:/home/adityas/Projects/trevorswing/data/scratch/engine-ambient/probe/window-icon.rgba","wb");
    if(!output)return 6;fwrite(pixels,1,n,output);fclose(output);
    free(pixels);DeleteObject(info.hbmColor);DeleteObject(info.hbmMask);
    puts("COMPLETE");return 0;
}

// Actual native create/focus/position/destroy protocol, not a gameplay window.
static const char* windowPhase="class";
static unsigned windowSequence=0;
static unsigned windowReject=0;
static LRESULT CALLBACK measuredWindow(HWND window,UINT message,WPARAM wparam,LPARAM lparam) {
    unsigned sequence=++windowSequence;
    printf("WindowMessage seq%u phase%s begin%04x w%llu",sequence,windowPhase,message,(unsigned long long)wparam);
    if(message==WM_GETMINMAXINFO||message==WM_NCCALCSIZE||message==WM_WINDOWPOSCHANGING||message==WM_WINDOWPOSCHANGED) {
        printf(" data");bytes((const void*)lparam,message==WM_GETMINMAXINFO?40:message==WM_NCCALCSIZE?(wparam?56:16):40);
    }
    if(message==WM_NCCREATE||message==WM_CREATE){
        const CREATESTRUCTW* create=(const CREATESTRUCTW*)lparam;
        printf(" createStyle%lx createEx%lx xy%d,%d wh%d,%d moduleSame%u parentNull%u menuNull%u paramNull%u",
            create->style,create->dwExStyle,create->x,create->y,create->cx,create->cy,
            create->hInstance==GetModuleHandleW(0),!create->hwndParent,!create->hMenu,!create->lpCreateParams);
    }
    // Pointer-bearing structures above are captured by value; retain scalar
    // lifecycle parameters separately so window adapters never guess them.
    if(message!=WM_GETMINMAXINFO&&message!=WM_NCCALCSIZE&&message!=WM_WINDOWPOSCHANGING&&
       message!=WM_WINDOWPOSCHANGED&&message!=WM_NCCREATE&&message!=WM_CREATE)
        printf(" l%llu",(unsigned long long)lparam);
    if(message==WM_ERASEBKGND)
        printf(" dcType%lu dcWindowSame%u",GetObjectType((HGDIOBJ)wparam),WindowFromDC((HDC)wparam)==window);
    puts("");LRESULT result=(windowReject==1&&message==WM_NCCREATE)?0:
        (windowReject==2&&message==WM_CREATE)?-1:DefWindowProcW(window,message,wparam,lparam);
    printf("WindowMessage seq%u phase%s end%04x result%lld\n",sequence,windowPhase,message,(long long)result);
    return result;
}
static int windowCreate(void) {
    SetProcessDpiAwarenessContext((HANDLE)-4);
    WNDCLASSW wc={0};wc.style=8;wc.lpfnWndProc=measuredWindow;wc.hInstance=GetModuleHandleW(0);
    wc.hIcon=LoadIconA(wc.hInstance,MAKEINTRESOURCEA(32512));wc.hCursor=LoadCursorA(0,MAKEINTRESOURCEA(32512));
    wc.hbrBackground=GetStockObject(4);wc.lpszClassName=L"TrevorSwingNativeCreateProbe";
    if(!RegisterClassW(&wc))return 2;
    const DWORD styles[]={0x10cf0000,0x90000000};
    for(unsigned i=0;i<2;++i) {
        windowPhase="create";SetLastError(0xdeadbeef);
        HWND window=CreateWindowExW(0,wc.lpszClassName,L"Native Window CPU Probe",styles[i],40,50,640,360,0,0,wc.hInstance,0);
        printf("WindowCreate style%lx valid%u error%lu\n",styles[i],window!=0,GetLastError());if(!window)return 3;
        RECT rect={0},client={0};SetLastError(0xdeadbeef);BOOL ok=GetWindowRect(window,&rect);DWORD error=GetLastError();
        printf("WindowGetRect result%d error%lu data",ok,error);bytes(&rect,sizeof rect);puts("");
        SetLastError(0xdeadbeef);ok=GetClientRect(window,&client);error=GetLastError();
        printf("WindowClientRect result%d error%lu data",ok,error);bytes(&client,sizeof client);puts("");
        SetLastError(0xdeadbeef);HANDLE context=GetWindowDpiAwarenessContext(window);error=GetLastError();
        printf("WindowContext context%lld error%lu\n",(long long)context,error);
        SetLastError(0xdeadbeef);DPI_HOSTING_BEHAVIOR hosting=GetWindowDpiHostingBehavior(window);error=GetLastError();
        printf("WindowHosting result%ld error%lu\n",(long)hosting,error);
        SetLastError(0xdeadbeef);ok=EnableNonClientDpiScaling(window);error=GetLastError();
        printf("WindowNonClientDpi result%d error%lu\n",ok,error);
        for(int field=-20;field<=-16;field+=4){
            SetLastError(0xdeadbeef);LONG_PTR value=GetWindowLongPtrA(window,field);error=GetLastError();
            printf("WindowLong field%d value%llx error%lu\n",field,(unsigned long long)value,error);
        }
        // Pure default handlers needed while showing the native window. Explicit
        // calls separate their error/state preservation from creation side effects.
        const UINT defaultMessages[]={WM_SHOWWINDOW,WM_GETICON,WM_GETICON,WM_QUERYUISTATE,WM_QUERYNEWPALETTE};
        const WPARAM defaultWparams[]={1,1,0,0,0};
        for(unsigned test=0;test<5;++test){
            RECT beforeRect,afterRect;GetWindowRect(window,&beforeRect);
            LONG_PTR beforeStyle=GetWindowLongPtrW(window,GWL_STYLE);HWND beforeFocus=GetFocus();
            SetLastError(0xdeadbeef);LRESULT value=DefWindowProcW(window,defaultMessages[test],defaultWparams[test],0);error=GetLastError();
            GetWindowRect(window,&afterRect);
            printf("WindowDefault style%lx message%x w%llu l0 result%lld error%lu stateSame%u\n",styles[i],defaultMessages[test],
                (unsigned long long)defaultWparams[test],(long long)value,error,
                !memcmp(&beforeRect,&afterRect,sizeof beforeRect)&&beforeStyle==GetWindowLongPtrW(window,GWL_STYLE)&&beforeFocus==GetFocus());
        }
        windowPhase="position";SetLastError(0xdeadbeef);ok=SetWindowPos(window,0,70,80,800,450,3);error=GetLastError();
        printf("WindowPos result%d error%lu\n",ok,error);
        windowPhase="update";SetLastError(0xdeadbeef);ok=UpdateWindow(window);error=GetLastError();
        printf("WindowUpdate result%d error%lu\n",ok,error);
        windowPhase="focus";SetLastError(0xdeadbeef);HWND prior=SetFocus(window);error=GetLastError();
        printf("WindowFocus priorNull%u priorSame%u error%lu\n",prior==0,prior==window,error);
        windowPhase="destroy";SetLastError(0xdeadbeef);ok=DestroyWindow(window);error=GetLastError();
        printf("WindowDestroy result%d error%lu\n",ok,error);
    }
    for(windowReject=1;windowReject<=2;++windowReject){
        windowPhase="reject";SetLastError(0xdeadbeef);
        HWND window=CreateWindowExW(0,wc.lpszClassName,L"Native Window Reject Probe",0x90000000,40,50,640,360,0,0,wc.hInstance,0);
        printf("WindowReject stage%u valid%u error%lu\n",windowReject,window!=0,GetLastError());
        if(window){DestroyWindow(window);return 4;}
    }
    UnregisterClassW(wc.lpszClassName,wc.hInstance);puts("COMPLETE");return 0;
}

// DefWindowProc's geometry notification protocol uses the live client rectangle,
// not WINDOWPOS's proposed dimensions or a replay of a creation trace.
static const char* geometryPhase="create";
static LRESULT CALLBACK geometryWindow(HWND window,UINT message,WPARAM wparam,LPARAM lparam) {
    if(message==WM_SIZE||message==WM_MOVE){
        LRESULT result=DefWindowProcW(window,message,wparam,lparam);
        printf("GeometryMessage %s message%u w%llu l%llu result%lld\n",geometryPhase,message,
            (unsigned long long)wparam,(unsigned long long)lparam,(long long)result);
        return result;
    }
    return DefWindowProcW(window,message,wparam,lparam);
}
static int windowGeometry(void) {
    SetProcessDpiAwarenessContext((HANDLE)-4);
    WNDCLASSW wc={0};wc.lpfnWndProc=geometryWindow;wc.hInstance=GetModuleHandleW(0);
    wc.lpszClassName=L"TrevorSwingNativeGeometryProbe";
    if(!RegisterClassW(&wc))return 2;
    const DWORD styles[]={0x00cf0000,0x80000000,0x10cf0000,0x90000000};
    const UINT flags[]={0,1,2,3,0x800,0x1000,0x1800};
    for(unsigned i=0;i<16;++i){
        int x=(i&4)?-120:40,y=(i&4)?-90:50,width=(i&8)?641:640,height=(i&8)?359:360;
        DWORD style=styles[i&3];geometryPhase="create";
        printf("GeometryBegin index%u style%lx x%d y%d width%d height%d\n",i,style,x,y,width,height);
        HWND window=CreateWindowExW(0,wc.lpszClassName,L"Native Geometry CPU Probe",style,x,y,width,height,0,0,wc.hInstance,0);
        if(!window)return 3;
        RECT client={0};POINT origin={0};GetClientRect(window,&client);ClientToScreen(window,&origin);
        printf("GeometryBounds width%ld height%ld x%ld y%ld\n",client.right,client.bottom,origin.x,origin.y);
        HMONITOR primary=MonitorFromPoint((POINT){0,0},MONITOR_DEFAULTTOPRIMARY);
        for(DWORD flag=0;flag<=2;++flag){
            SetLastError(0xdeadbeef);HMONITOR monitor=MonitorFromWindow(window,flag);DWORD error=GetLastError();
            printf("GeometryMonitor flags%lu valid%u primary%u error%lu\n",flag,monitor!=0,monitor==primary,error);
        }
        RECT outer={0};GetWindowRect(window,&outer);
        const POINT points[]={{0,40},{1,-120},{-1,0x7fffffff},{40,(LONG)0x80000000},{-120,640},
            {0x7fffffff,360},{(LONG)0x80000000,0},{640,1},{360,-1},{outer.left,outer.top},
            {(outer.left+outer.right)/2,(outer.top+outer.bottom)/2},{outer.right,outer.bottom},
            {outer.right-1,outer.bottom-1},{outer.left-1,outer.top},{outer.left,outer.top-1},
            {outer.right,outer.top},{outer.left,outer.bottom}};
        for(unsigned p=0;p<sizeof(points)/sizeof(points[0]);++p){
            struct{DWORD pre;POINT point;DWORD post;} data={0x11223344,points[p],0xaabbccdd};
            SetLastError(0xdeadbeef);BOOL ok=LogicalToPhysicalPointForPerMonitorDPI(window,&data.point);DWORD error=GetLastError();
            printf("GeometryPoint x%ld y%ld result%d error%lu bytes",points[p].x,points[p].y,ok,error);
            bytes(&data,sizeof data);puts("");
        }
        for(unsigned j=0;j<sizeof(flags)/sizeof(flags[0]);++j){
            WINDOWPOS position={window,0,123,456,789,1011,flags[j]};geometryPhase="position";
            printf("GeometryPosition flags%x\n",flags[j]);SetLastError(0xdeadbeef);
            LRESULT result=SendMessageW(window,WM_WINDOWPOSCHANGED,0,(LPARAM)&position);DWORD error=GetLastError();
            printf("GeometryResult result%lld error%lu\n",(long long)result,error);
        }
        geometryPhase="destroy";DestroyWindow(window);puts("GeometryEnd");
    }
    struct{DWORD pre;POINT point;DWORD post;} invalid={0x11223344,{-120,50},0xaabbccdd};
    SetLastError(0xdeadbeef);BOOL ok=LogicalToPhysicalPointForPerMonitorDPI(0,&invalid.point);DWORD error=GetLastError();
    printf("GeometryInvalidPoint result%d error%lu bytes",ok,error);bytes(&invalid,sizeof invalid);puts("");
    UnregisterClassW(wc.lpszClassName,wc.hInstance);puts("COMPLETE");return 0;
}

// The device-window virtual1c39a90 issues MAXIMIZE3 or RESTORE9 before the
// startup's final NORMAL1/MINIMIZED2/MAXIMIZED3 request. Measure real user32.
static int windowShow(void) {
    SetProcessDpiAwarenessContext((HANDLE)-4);
    WNDCLASSW wc={0};wc.style=8;wc.lpfnWndProc=measuredWindow;wc.hInstance=GetModuleHandleW(0);
    wc.hIcon=LoadIconA(wc.hInstance,MAKEINTRESOURCEA(32512));wc.hCursor=LoadCursorA(0,MAKEINTRESOURCEA(32512));
    wc.hbrBackground=GetStockObject(4);wc.lpszClassName=L"TrevorSwingNativeShowProbe";
    if(!RegisterClassW(&wc))return 2;
    const DWORD styles[]={0x00cf0000,0x80000000,0x10cf0000,0x90000000};
    const int commands[]={9,9,1,1,3,3,9,9,2,1,0,0,9};
    for(unsigned i=0;i<4;++i){
        windowPhase="create";
        HWND window=CreateWindowExW(0,wc.lpszClassName,L"Native Show CPU Probe",styles[i],40,50,640,360,0,0,wc.hInstance,0);
        if(!window)return 3;
        for(unsigned j=0;j<sizeof(commands)/sizeof(commands[0]);++j){
            windowPhase="show";SetLastError(0xdeadbeef);
            BOOL prior=ShowWindow(window,commands[j]);DWORD error=GetLastError();RECT rect={0},client={0};
            GetWindowRect(window,&rect);GetClientRect(window,&client);
            printf("WindowShow style%lx command%d prior%d error%lu visible%d iconic%d zoomed%d current%llx rect",
                styles[i],commands[j],prior,error,IsWindowVisible(window),IsIconic(window),IsZoomed(window),
                (unsigned long long)GetWindowLongPtrA(window,GWL_STYLE));
            bytes(&rect,sizeof rect);printf(" client");bytes(&client,sizeof client);puts("");
        }
        windowPhase="destroy";DestroyWindow(window);
    }
    for(unsigned j=0;j<sizeof(commands)/sizeof(commands[0]);++j){
        SetLastError(0xdeadbeef);BOOL prior=ShowWindow(0,commands[j]);DWORD error=GetLastError();
        printf("WindowShowInvalid command%d prior%d error%lu\n",commands[j],prior,error);
    }
    UnregisterClassW(wc.lpszClassName,wc.hInstance);puts("COMPLETE");return 0;
}

// Exact startup SetWindowPos call at1f43235 (TOPMOST,zero coordinates,flags3),
// followed by the native optional NOTOPMOST call at1f4327b.
static int windowPosition(void) {
    SetProcessDpiAwarenessContext((HANDLE)-4);
    WNDCLASSW wc={0};wc.style=8;wc.lpfnWndProc=measuredWindow;wc.hInstance=GetModuleHandleW(0);
    wc.hIcon=LoadIconA(wc.hInstance,MAKEINTRESOURCEA(32512));wc.hCursor=LoadCursorA(0,MAKEINTRESOURCEA(32512));
    wc.hbrBackground=GetStockObject(4);wc.lpszClassName=L"TrevorSwingNativePositionProbe";
    if(!RegisterClassW(&wc))return 2;
    const DWORD styles[]={0x10cf0000,0x90000000};
    const intptr_t after[]={-1,-1,-2,-2,0};
    for(unsigned i=0;i<2;++i){
        windowPhase="create";
        HWND window=CreateWindowExW(0,wc.lpszClassName,L"Native Position CPU Probe",styles[i],40,50,640,360,0,0,wc.hInstance,0);
        if(!window)return 3;
        for(unsigned j=0;j<sizeof(after)/sizeof(after[0]);++j){
            windowPhase="position";SetLastError(0xdeadbeef);
            BOOL ok=SetWindowPos(window,(HWND)after[j],0,0,0,0,3);DWORD error=GetLastError();RECT rect={0};
            GetWindowRect(window,&rect);
            printf("WindowPosition style%lx after%lld result%d error%lu extended%llx rect",styles[i],(long long)after[j],ok,error,
                (unsigned long long)GetWindowLongPtrA(window,GWL_EXSTYLE));bytes(&rect,sizeof rect);puts("");
        }
        for(unsigned j=0;j<2;++j){
            windowPhase="update";SetLastError(0xdeadbeef);BOOL ok=UpdateWindow(window);DWORD error=GetLastError();
            printf("WindowPositionUpdate index%u result%d error%lu\n",j,ok,error);
            windowPhase="focus";SetLastError(0xdeadbeef);HWND prior=SetFocus(window);error=GetLastError();
            printf("WindowPositionFocus index%u priorSame%u priorNull%u error%lu\n",j,prior==window,prior==0,error);
        }
        windowPhase="destroy";DestroyWindow(window);
    }
    UnregisterClassW(wc.lpszClassName,wc.hInstance);puts("COMPLETE");return 0;
}

// CPU DPI identity/hosting state consumed around native window1f42dd0.
static DWORD WINAPI dpiThread(LPVOID parameter) {
    (void)parameter;SetLastError(0xdeadbeef);
    DPI_HOSTING_BEHAVIOR old=SetThreadDpiHostingBehavior(DPI_HOSTING_BEHAVIOR_MIXED);
    printf("DpiWorker hostingPrevious%ld context%lld error%lu\n",(long)old,(long long)GetThreadDpiAwarenessContext(),GetLastError());
    return 0;
}
static int windowDpi(void) {
    SetLastError(0xdeadbeef);BOOL set=SetProcessDpiAwarenessContext((HANDLE)-4);
    printf("DpiProcessSet result%d error%lu\n",set,GetLastError());
    SetLastError(0xdeadbeef);HANDLE current=GetDpiAwarenessContextForProcess(0);
    printf("DpiProcess context%lld error%lu\n",(long long)current,GetLastError());
    const long long contexts[]={0,-1,-2,-3,-4,-5,34};
    for(unsigned i=0;i<7;++i){
        SetLastError(0xdeadbeef);BOOL equal=AreDpiAwarenessContextsEqual(current,(HANDLE)contexts[i]);
        printf("DpiEqual context%lld result%d error%lu\n",contexts[i],equal,GetLastError());
    }
    const int behavior[]={0,1,1,0,-1};
    for(unsigned i=0;i<5;++i){
        SetLastError(0xdeadbeef);DPI_HOSTING_BEHAVIOR old=SetThreadDpiHostingBehavior((DPI_HOSTING_BEHAVIOR)behavior[i]);
        printf("DpiHosting request%d previous%ld error%lu\n",behavior[i],(long)old,GetLastError());
    }
    SetThreadDpiHostingBehavior(DPI_HOSTING_BEHAVIOR_MIXED);
    HANDLE worker=CreateThread(0,0,dpiThread,0,0,0);if(!worker)return 2;
    WaitForSingleObject(worker,INFINITE);CloseHandle(worker);
    SetLastError(0xdeadbeef);DPI_HOSTING_BEHAVIOR old=SetThreadDpiHostingBehavior(DPI_HOSTING_BEHAVIOR_DEFAULT);
    printf("DpiParent hostingPrevious%ld error%lu\n",(long)old,GetLastError());
    puts("COMPLETE");return 0;
}

// Window1f42dd0 class/DPI/rectangle metadata without creating a gameplay window.
static int windowMetadata(void) {
    SetLastError(0xdeadbeef);BOOL set=SetProcessDpiAwarenessContext((HANDLE)-4);
    printf("WindowDpiSet result%d error%lu\n",set,GetLastError());
    HMODULE game=GetModuleHandleW(0); // Probe links the installed group32512; same module semantics as GTA.
    printf("WindowGameResources valid%u\n",game!=0);
    if(!game||!FindResourceW(game,MAKEINTRESOURCEW(32512),MAKEINTRESOURCEW(14)))return 2;
    SetLastError(0xdeadbeef);HICON icon=LoadIconA(game,MAKEINTRESOURCEA(32512));
    printf("WindowIcon valid%u error%lu\n",icon!=0,GetLastError());
    SetLastError(0xdeadbeef);HCURSOR cursor=LoadCursorA(0,MAKEINTRESOURCEA(32512));
    printf("WindowCursor valid%u error%lu\n",cursor!=0,GetLastError());
    SetLastError(0xdeadbeef);HBRUSH brush=GetStockObject(4);LOGBRUSH brushInfo={0};
    int got=GetObjectA(brush,sizeof brushInfo,&brushInfo);
    printf("WindowBrush valid%u bytes%d style%u color%lx hatch%llu error%lu\n",brush!=0,got,brushInfo.lbStyle,brushInfo.lbColor,(unsigned long long)brushInfo.lbHatch,GetLastError());
    SetLastError(0xdeadbeef);HANDLE dc=GetDpiAwarenessContextForProcess(0);
    printf("WindowProcessDpi context%lld error%lu\n",(long long)dc,GetLastError());
    SetLastError(0xdeadbeef);BOOL equal=AreDpiAwarenessContextsEqual(dc,(HANDLE)-4);
    printf("WindowDpiEqual result%d error%lu\n",equal,GetLastError());
    const DWORD styles[]={0,0xcf0000,0x80000000,0x40000000,0x10000000,0x20000000,0x01000000,0xffffffff,0x10cf0000,0x90000000,0x96000000,0x4ca0000,0x4cb0000,0x4ce0000,0x4cf0000,0x5ca0000,0x5cb0000,0x5ce0000,0x5cf0000,0x14ca0000,0x14cb0000,0x14ce0000,0x14cf0000,0x15ca0000,0x15cb0000,0x15ce0000,0x15cf0000};
    for(unsigned d=0;d<3;++d)for(unsigned i=0;i<sizeof styles/sizeof styles[0];++i)for(unsigned ex=0;ex<3;++ex){
        DWORD ext=ex==0?0:ex==1?0x40000:0xffffffff;UINT dpi=96+48*d;
        struct{DWORD pre;RECT rect;DWORD post;} data={0x11223344,{-100,40,1180,760},0xaabbccdd};
        SetLastError(0xdeadbeef);BOOL result=AdjustWindowRectExForDpi(&data.rect,styles[i],0,ext,dpi);
        printf("WindowRect dpi%u style%lx ex%lx result%d error%lu bytes",dpi,styles[i],ext,result,GetLastError());bytes(&data,sizeof data);puts("");
    }
    for(unsigned d=0;d<3;++d)for(unsigned metric=59;metric<=60;++metric){
        SetLastError(0xdeadbeef);int result=GetSystemMetricsForDpi(metric,96+48*d);
        printf("WindowMetric dpi%u index%u value%d error%lu\n",96+48*d,metric,result,GetLastError());
    }
    WNDCLASSW wc={0};wc.style=8;wc.lpfnWndProc=DefWindowProcW;wc.hInstance=GetModuleHandleW(0);
    wc.hIcon=icon;wc.hCursor=cursor;wc.hbrBackground=brush;wc.lpszClassName=L"TrevorSwingNativeWindowMetadata";
    SetLastError(0xdeadbeef);ATOM atom=RegisterClassW(&wc);
    printf("WindowClass result%u error%lu\n",atom!=0,GetLastError());
    SetLastError(0xdeadbeef);ATOM again=RegisterClassW(&wc);
    printf("WindowClassRepeat result%u error%lu\n",again!=0,GetLastError());
    SetLastError(0xdeadbeef);HICON againIcon=LoadIconA(game,MAKEINTRESOURCEA(32512));
    printf("WindowIconRepeat alias%u error%lu\n",againIcon==icon,GetLastError());
    if(atom)UnregisterClassW(wc.lpszClassName,wc.hInstance);
    puts("COMPLETE");return 0;
}

// WaitMessage observes new queue bits, not merely a message left after PeekMessage.
struct MessagePost {DWORD thread;HANDLE go;UINT message;};
static unsigned messageDispatches;
static LRESULT CALLBACK postedWindow(HWND window,UINT message,WPARAM wparam,LPARAM lparam) {
    if(message==WM_APP+23||message==WM_CHAR){++messageDispatches;return (LRESULT)(wparam^(UINT_PTR)lparam);}
    return DefWindowProcW(window,message,wparam,lparam);
}
static DWORD WINAPI delayedMessage(void* argument) {
    struct MessagePost* post=argument;
    if(WaitForSingleObject(post->go,5000)!=WAIT_OBJECT_0)return 1;
    Sleep(60);
    return !PostThreadMessageW(post->thread,post->message,0x12345678,0x87654321);
}
static int windowMessages(void) {
    MSG msg;while(PeekMessageW(&msg,0,0,0,PM_REMOVE)){}
    const DWORD owner=GetCurrentThreadId();
    // Both untouched output and native padding are logged; no cross-driver geometry answers.
    const UINT message=WM_APP+17;
    if(!PostThreadMessageW(owner,message,0x12345678,0x87654321))return 2;
    SetLastError(0xdeadbeef);BOOL wake=WaitMessage();DWORD error=GetLastError();
    printf("MessageWait posted result%d error%lu\n",wake,error);
    memset(&msg,0xcd,sizeof msg);SetLastError(0xdeadbeef);
    BOOL found=PeekMessageW(&msg,0,0,0,PM_NOREMOVE);error=GetLastError();
    printf("MessagePeek noremove found%d error%lu sizeof%u bytes",found,error,(unsigned)sizeof msg);bytes(&msg,sizeof msg);puts("");
    if(!found||msg.message!=message||msg.hwnd)return 3;
    // Looking at the existing message clears its newness. A real later post wakes the next wait.
    struct MessagePost post={owner,CreateEventW(0,FALSE,FALSE,0),message+1};
    HANDLE worker=CreateThread(0,0,delayedMessage,&post,0,0);if(!worker||!post.go)return 4;
    SetEvent(post.go);SetLastError(0xdeadbeef);
    const ULONGLONG begin=GetTickCount64();wake=WaitMessage();error=GetLastError();
    const ULONGLONG elapsed=GetTickCount64()-begin;
    printf("MessageWait afterpeek result%d error%lu elapsed%llu\n",wake,error,(unsigned long long)elapsed);
    for(unsigned i=0;i<3;++i){
        memset(&msg,0xcd,sizeof msg);SetLastError(0xdeadbeef);
        found=PeekMessageW(&msg,0,0,0,PM_REMOVE);error=GetLastError();
        printf("MessagePeek remove%u found%d error%lu bytes",i,found,error);bytes(&msg,sizeof msg);puts("");
    }
    if(WaitForSingleObject(worker,5000)!=0)return 5;
    DWORD workerResult=1;if(!GetExitCodeThread(worker,&workerResult)||workerResult)return 6;
    CloseHandle(worker);CloseHandle(post.go);
    WNDCLASSW wc={0};wc.lpfnWndProc=postedWindow;wc.hInstance=GetModuleHandleW(0);
    wc.lpszClassName=L"TrevorSwingPostedMessageProbe";
    if(!RegisterClassW(&wc))return 7;
    HWND window=CreateWindowExW(0,wc.lpszClassName,L"Posted message API probe",0x80000000,40,50,640,360,0,0,wc.hInstance,0);
    if(!window)return 8;
    while(PeekMessageW(&msg,0,0,0,PM_REMOVE)){}
    if(!PostMessageW(window,WM_APP+23,(WPARAM)0x1122334455667788ull,(LPARAM)0x8899aabbccddeeffull))return 9;
    memset(&msg,0xcd,sizeof msg);SetLastError(0xdeadbeef);
    found=PeekMessageW(&msg,0,0,0,PM_REMOVE);error=GetLastError();
    printf("WindowPostedPeek found%d error%lu sameWindow%u bytes",found,error,msg.hwnd==window);bytes(&msg,sizeof msg);puts("");
    if(!found||msg.hwnd!=window||msg.message!=WM_APP+23)return 10;
    SetLastError(0xdeadbeef);BOOL translated=TranslateMessage(&msg);error=GetLastError();
    printf("WindowPostedTranslate result%d error%lu\n",translated,error);
    SetLastError(0xdeadbeef);LRESULT result=DispatchMessageW(&msg);error=GetLastError();
    printf("WindowPostedDispatch result%llu error%lu calls%u\n",(unsigned long long)result,error,messageDispatches);
    MSG threadMsg=msg;threadMsg.hwnd=0;SetLastError(0xdeadbeef);
    result=DispatchMessageW(&threadMsg);error=GetLastError();
    printf("ThreadPostedDispatch result%llu error%lu calls%u\n",(unsigned long long)result,error,messageDispatches);
    if(!DestroyWindow(window))return 11;
    SetLastError(0xdeadbeef);result=DispatchMessageW(&msg);error=GetLastError();
    printf("DeadWindowDispatch result%llu error%lu calls%u\n",(unsigned long long)result,error,messageDispatches);
    UnregisterClassW(wc.lpszClassName,wc.hInstance);
    puts("COMPLETE");return 0;
}

// Real user32 translation/dispatch with explicit queue and keyboard-state inputs.
// Posted keys are controlled API fixtures, not evidence of physical key delivery.
static int windowKeyMessages(void) {
    WNDCLASSW wc={0};wc.lpfnWndProc=postedWindow;wc.hInstance=GetModuleHandleW(0);
    wc.lpszClassName=L"TrevorSwingKeyMessageProbe";
    if(!RegisterClassW(&wc))return 2;
    HWND window=CreateWindowExW(0,wc.lpszClassName,L"Key message API probe",0x90000000,40,50,640,360,0,0,wc.hInstance,0);
    if(!window)return 3;
    MSG message;while(PeekMessageW(&message,0,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
    BYTE before[256],state[256];if(!GetKeyboardState(before))return 4;
    for(unsigned test=0;test<4;++test){
        memset(state,0,sizeof state);state[VK_SHIFT]=(test&1)?0x80:0;state[VK_CAPITAL]=(test&2)?1:0;
        if(!SetKeyboardState(state)||!PostMessageW(window,WM_KEYDOWN,'A',0x001e0001))return 5;
        Sleep(20);memset(&message,0xcd,sizeof message);SetLastError(0xdeadbeef);
        BOOL found=PeekMessageW(&message,window,WM_KEYDOWN,WM_KEYDOWN,PM_REMOVE);DWORD error=GetLastError();
        printf("KeyMessage index%u found%d error%lu sameWindow%u bytes",test,found,error,message.hwnd==window);
        bytes(&message,sizeof message);puts("");if(!found)return 6;
        Sleep(20);SetLastError(0xdeadbeef);BOOL translated=TranslateMessage(&message);error=GetLastError();
        printf("KeyTranslate index%u result%d error%lu\n",test,translated,error);
        SetLastError(0xdeadbeef);LRESULT result=DispatchMessageW(&message);error=GetLastError();
        printf("KeyDispatch index%u result%lld error%lu\n",test,(long long)result,error);
        memset(&message,0xcd,sizeof message);SetLastError(0xdeadbeef);
        found=PeekMessageW(&message,window,WM_CHAR,WM_CHAR,PM_REMOVE);error=GetLastError();
        printf("CharMessage index%u found%d error%lu sameWindow%u bytes",test,found,error,message.hwnd==window);
        bytes(&message,sizeof message);puts("");if(!found)return 7;
        SetLastError(0xdeadbeef);translated=TranslateMessage(&message);error=GetLastError();
        printf("CharTranslate index%u result%d error%lu\n",test,translated,error);
        SetLastError(0xdeadbeef);result=DispatchMessageW(&message);error=GetLastError();
        printf("CharDispatch index%u result%llu error%lu calls%u\n",test,(unsigned long long)result,error,messageDispatches);
    }
    SetKeyboardState(before);DestroyWindow(window);
    SetLastError(0xdeadbeef);LRESULT dead=DispatchMessageW(&message);DWORD deadError=GetLastError();
    printf("DeadCharDispatch result%llu error%lu calls%u\n",(unsigned long long)dead,deadError,messageDispatches);
    UnregisterClassW(wc.lpszClassName,wc.hInstance);
    puts("COMPLETE");return 0;
}

// Actual user32 non-key mouse translation/dispatch. Controlled posts test API
// semantics only; physical event time/root ingress has its independent fixture.
static LRESULT CALLBACK mouseMessageWindow(HWND window,UINT message,WPARAM wparam,LPARAM lparam) {
    if(message>=0x200&&message<=0x20e){++messageDispatches;return (LRESULT)(wparam^(UINT_PTR)lparam);}
    return DefWindowProcW(window,message,wparam,lparam);
}
static int windowMouseMessages(void) {
    WNDCLASSW wc={0};wc.lpfnWndProc=mouseMessageWindow;wc.hInstance=GetModuleHandleW(0);
    wc.lpszClassName=L"TrevorSwingMouseMessageProbe";
    if(!RegisterClassW(&wc))return 2;
    HWND window=CreateWindowExW(0,wc.lpszClassName,L"Mouse message API probe",0x90000000,40,50,640,360,0,0,wc.hInstance,0);
    if(!window)return 3;
    MSG message;while(PeekMessageW(&message,0,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
    messageDispatches=0;
    const UINT_PTR values[]={0,1,0xffffffffu,0x8000000000000000ull,0x1122334455667788ull,0xffffffffffffffffull};
    unsigned index=0;
    for(unsigned value=0;value<6;++value)for(UINT kind=0x200;kind<=0x20e;++kind){
        const UINT_PTR wparam=values[value],lparam=values[5-value];
        if(!PostMessageW(window,kind,wparam,(LPARAM)lparam))return 4;
        memset(&message,0xcd,sizeof message);SetLastError(0xdeadbeef);
        BOOL found=PeekMessageW(&message,window,kind,kind,PM_REMOVE);DWORD error=GetLastError();
        printf("MouseMessage index%u found%d error%lu sameWindow%u bytes",index,found,error,message.hwnd==window);
        bytes(&message,sizeof message);puts("");if(!found)return 5;
        MSG before=message;
        SetLastError(0xdeadbeef);BOOL translated=TranslateMessage(&message);error=GetLastError();
        printf("MouseTranslate index%u result%d error%lu inputSame%u\n",index,translated,error,!memcmp(&before,&message,sizeof message));
        SetLastError(0xdeadbeef);LRESULT result=DispatchMessageW(&message);error=GetLastError();
        printf("MouseDispatch index%u result%llu error%lu calls%u inputSame%u\n",index,(unsigned long long)result,error,
            messageDispatches,!memcmp(&before,&message,sizeof message));
        MSG thread=message;thread.hwnd=0;MSG threadBefore=thread;
        SetLastError(0xdeadbeef);result=DispatchMessageW(&thread);error=GetLastError();
        printf("MouseThreadDispatch index%u result%llu error%lu calls%u inputSame%u\n",index,(unsigned long long)result,error,
            messageDispatches,!memcmp(&threadBefore,&thread,sizeof thread));
        ++index;
    }
    if(!DestroyWindow(window))return 6;
    SetLastError(0xdeadbeef);LRESULT result=DispatchMessageW(&message);DWORD error=GetLastError();
    printf("DeadMouseDispatch result%llu error%lu calls%u\n",(unsigned long long)result,error,messageDispatches);
    UnregisterClassW(wc.lpszClassName,wc.hInstance);
    puts("COMPLETE");return 0;
}

// Physical X11/XTest key fixture: an independent native X11 observer records
// original event clock/root coordinates, then this delayed queue is compared.
static LRESULT CALLBACK keyClockWindow(HWND window,UINT message,WPARAM wparam,LPARAM lparam){
    printf("KeyClockCallback message%x w%llu l%llu\n",message,(unsigned long long)wparam,(unsigned long long)lparam);
    fflush(stdout);return DefWindowProcW(window,message,wparam,lparam);
}
static int windowKeyClock(void) {
    WNDCLASSW wc={0};wc.lpfnWndProc=keyClockWindow;wc.hInstance=GetModuleHandleW(0);
    wc.lpszClassName=L"TrevorSwingKeyClockProbe";
    if(!RegisterClassW(&wc))return 2;
    HWND window=CreateWindowExW(0,wc.lpszClassName,L"TrevorSwing physical key clock",0x90000000,40,50,640,360,0,0,wc.hInstance,0);
    if(!window)return 3;
    SetForegroundWindow(window);SetFocus(window);
    MSG message;while(PeekMessageW(&message,0,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
    printf("KeyClockNativeFocus same%u activeSame%u\n",GetFocus()==window,GetActiveWindow()==window);
    char display[128]={0},auth[256]={0};GetEnvironmentVariableA("DISPLAY",display,sizeof display);
    GetEnvironmentVariableA("XAUTHORITY",auth,sizeof auth);
    printf("KeyClockReady display%s auth%s tick%llu\n",display,auth,(unsigned long long)GetTickCount64());fflush(stdout);
    Sleep(500);unsigned count=0;ULONGLONG start=GetTickCount64();
    while(count<6&&GetTickCount64()-start<12000){
        ULONGLONG before=GetTickCount64();memset(&message,0xcd,sizeof message);SetLastError(0xdeadbeef);
        if(!PeekMessageW(&message,0,0,0,PM_REMOVE)){Sleep(1);continue;}
        DWORD error=GetLastError();ULONGLONG after=GetTickCount64();
        if(message.message<WM_KEYFIRST||message.message>WM_KEYLAST){
            printf("KeyClockOther message%x error%lu bytes",message.message,error);bytes(&message,sizeof message);puts("");
            DispatchMessageW(&message);continue;
        }
        printf("KeyClockMessage index%u sameWindow%u tickBefore%llu tickAfter%llu getMessageTime%lu error%lu bytes",count++,
            message.hwnd==window,(unsigned long long)before,(unsigned long long)after,(DWORD)GetMessageTime(),error);
        bytes(&message,sizeof message);puts("");fflush(stdout);
        DispatchMessageW(&message);
    }
    DestroyWindow(window);UnregisterClassW(wc.lpszClassName,wc.hInstance);
    printf("KeyClockEnd count%u tick%llu\n",count,(unsigned long long)GetTickCount64());
    if(count!=6)return 4;
    puts("COMPLETE");return 0;
}

// Physical mouse packets use a separate native popup. Independent RECORD/XTest
// supplies real server actions; no PostMessage/SetKeyboardState injection here.
// Optional read-only installed winex11.so adjust.1 observation; this never writes the converter state.
static UINT_PTR clockAdjustmentAddress;
static void clockSnapshot(const char* stage,UINT message) {
    if(!clockAdjustmentAddress)return;
    DWORD prior=GetLastError(),adjustment=0;SIZE_T count=0;
    ULONGLONG before=GetTickCount64();DWORD cachedBefore=*(volatile DWORD*)(UINT_PTR)0x7ffe0320;
    BOOL read=ReadProcessMemory(GetCurrentProcess(),(const void*)clockAdjustmentAddress,&adjustment,4,&count);
    DWORD error=GetLastError(),cachedAfter=*(volatile DWORD*)(UINT_PTR)0x7ffe0320;ULONGLONG after=GetTickCount64();
    printf("ClockAnchor stage%s message%x read%d count%llu value%lu before%llu after%llu cachedBefore%lu cachedAfter%lu error%lu\n",
        stage,message,read,(unsigned long long)count,adjustment,(unsigned long long)before,(unsigned long long)after,cachedBefore,cachedAfter,error);
    SetLastError(prior);
    if(!read||count!=4)ExitProcess(6);
}
static LRESULT CALLBACK mouseClockWindow(HWND window,UINT message,WPARAM wparam,LPARAM lparam) {
    clockSnapshot("callback",message);
    if(message==WM_ACTIVATE||message==WM_SETFOCUS||message==WM_KILLFOCUS||message==WM_MOUSEACTIVATE)
        printf("MouseClockLifecycle message%x w%llu l%llu\n",message,(unsigned long long)wparam,(unsigned long long)lparam);
    return DefWindowProcW(window,message,wparam,lparam);
}
static int windowMouseClock(BOOL keyboard) {
    WNDCLASSW wc={0};wc.lpfnWndProc=mouseClockWindow;wc.hInstance=GetModuleHandleW(0);
    wc.lpszClassName=L"TrevorSwingMouseClockProbe";
    if(!RegisterClassW(&wc))return 2;
    clockSnapshot("register",0);
    HWND window=CreateWindowExW(0,wc.lpszClassName,L"TrevorSwing physical mouse clock",WS_VISIBLE|WS_POPUP,40,50,640,360,0,0,wc.hInstance,0);
    if(!window)return 3;
    clockSnapshot("create",0);
    SetForegroundWindow(window);SetFocus(window);
    clockSnapshot("activate",0);
    MSG message;
    if(!clockAdjustmentAddress)while(PeekMessageW(&message,0,0,0,PM_REMOVE)){TranslateMessage(&message);DispatchMessageW(&message);}
    else for(;;){
        clockSnapshot("initial_peek_before",0);
        BOOL found=PeekMessageW(&message,0,0,0,PM_REMOVE);
        clockSnapshot("initial_peek_after",found?message.message:0);
        if(!found)break;
        printf("AnchorInitialMessage getMessageTime%lu bytes",(DWORD)GetMessageTime());bytes(&message,sizeof message);puts("");
        TranslateMessage(&message);DispatchMessageW(&message);
    }
    char display[128]={0},auth[256]={0};GetEnvironmentVariableA("DISPLAY",display,sizeof display);
    GetEnvironmentVariableA("XAUTHORITY",auth,sizeof auth);
    RECT client,outer;POINT origin={0,0};GetClientRect(window,&client);GetWindowRect(window,&outer);ClientToScreen(window,&origin);
    printf("MouseClockReady display%s auth%s tick%llu focus%u active%u client%d,%d origin%d,%d outer%d,%d,%d,%d\n",
        display,auth,(unsigned long long)GetTickCount64(),GetFocus()==window,GetActiveWindow()==window,
        client.right,client.bottom,origin.x,origin.y,outer.left,outer.top,outer.right,outer.bottom);
    unsigned count=0,keyCount=0;ULONGLONG start=GetTickCount64();
    while(GetTickCount64()-start<8000){
        clockSnapshot("peek_before",0);
        ULONGLONG before=GetTickCount64();memset(&message,0xcd,sizeof message);SetLastError(0xdeadbeef);
        BOOL found=PeekMessageW(&message,0,0,0,PM_REMOVE);
        clockSnapshot("peek_after",found?message.message:0);
        if(!found){Sleep(10);continue;}
        DWORD error=GetLastError();ULONGLONG after=GetTickCount64();
        if(message.message>=WM_MOUSEFIRST&&message.message<=WM_MOUSELAST){
            printf("MouseClockMessage index%u sameWindow%u tickBefore%llu tickAfter%llu getMessageTime%lu error%lu bytes",count++,
                message.hwnd==window,(unsigned long long)before,(unsigned long long)after,(DWORD)GetMessageTime(),error);
            bytes(&message,sizeof message);puts("");
        }
        BOOL key=keyboard&&message.message>=WM_KEYFIRST&&message.message<=WM_KEYLAST;
        if(key){
            printf("InputClockKey index%u sameWindow%u tickBefore%llu tickAfter%llu getMessageTime%lu error%lu bytes",keyCount++,
                message.hwnd==window,(unsigned long long)before,(unsigned long long)after,(DWORD)GetMessageTime(),error);
            bytes(&message,sizeof message);puts("");
        }
        BOOL translated=TranslateMessage(&message);
        if(key){printf("InputClockTranslate message%x result%d error%lu bytes",message.message,translated,GetLastError());bytes(&message,sizeof message);puts("");}
        DispatchMessageW(&message);
    }
    DestroyWindow(window);UnregisterClassW(wc.lpszClassName,wc.hInstance);
    printf("MouseClockEnd count%u tick%llu\n",count,(unsigned long long)GetTickCount64());
    if(keyboard)printf("InputClockEnd keys%u\n",keyCount);
    if(!count||(keyboard&&!keyCount))return 4;
    puts("COMPLETE");return 0;
}

static const unsigned char anchorIdentity[]="TrevorSwingClockAnchorIdentity";
static int windowClockAnchor(const char* gate) {
    // Force the real X11 backend to load before reporting its map to the observer.
    POINT point;if(!GetCursorPos(&point))return 2;
    printf("ClockAnchorReady pid%lu tick%llu marker%llx\n",GetCurrentProcessId(),(unsigned long long)GetTickCount64(),(unsigned long long)(UINT_PTR)anchorIdentity);fflush(stdout);
    const ULONGLONG start=GetTickCount64();unsigned long long address=0;
    while(GetTickCount64()-start<10000){
        FILE* file=fopen(gate,"rb");if(file){int found=fscanf(file,"%llx",&address);fclose(file);if(found==1&&address)break;}
        Sleep(10);
    }
    if(!address)return 3;
    clockAdjustmentAddress=(UINT_PTR)address;clockSnapshot("before_window",0);
    return windowMouseClock(TRUE);
}

static int threadContext(void) {
    SetLastError(0xdeadbeef);HANDLE current=GetCurrentThread();DWORD identityError=GetLastError();
    const unsigned char* peb;
    __asm__ volatile("movq %%gs:0x60,%0":"=r"(peb)); // Native Win64 PEB, isolated oracle only.
    printf("ThreadIdentity handle%llx id%lu error%lu contextSize%llu alignment%llu flagsOffset%llu\n",
        (unsigned long long)(UINT_PTR)current,GetCurrentThreadId(),identityError,
        (unsigned long long)sizeof(CONTEXT),(unsigned long long)_Alignof(CONTEXT),
        (unsigned long long)offsetof(CONTEXT,ContextFlags));
    printf("ProcessEnvironment bytes");bytes(peb,4);printf(" debugger%d\n",IsDebuggerPresent());
    HANDLE duplicate;
    if(!DuplicateHandle(GetCurrentProcess(),current,GetCurrentProcess(),&duplicate,0,FALSE,DUPLICATE_SAME_ACCESS))return 2;
    const HANDLE handles[]={current,duplicate,0,GetCurrentProcess(),duplicate};
    for(unsigned kind=0;kind<5;++kind) {
        if(kind==4&&!CloseHandle(duplicate))return 3;
        for(unsigned fill=0;fill<3;++fill) {
            CONTEXT context;memset(&context,fill==0?0:fill==1?0xcd:0xa5,sizeof context);
            context.ContextFlags=CONTEXT_DEBUG_REGISTERS;
            for(unsigned retained=0;retained<4;++retained) {
                printf("ThreadContext kind%u fill%u retained%u before",kind,fill,retained);bytes(&context,sizeof context);puts("");
                SetLastError(0xdeadbeef);BOOL result=GetThreadContext(handles[kind],&context);DWORD error=GetLastError();
                printf("ThreadContext kind%u fill%u retained%u result%d error%lu after",kind,fill,retained,result,error);
                bytes(&context,sizeof context);puts("");
            }
        }
    }
    puts("COMPLETE");return 0;
}

static int processDebugQuery(void) {
    typedef LONG (WINAPI *Query)(HANDLE,ULONG,void*,ULONG,ULONG*);
    SetLastError(0xdeadbeef);HMODULE module=LoadLibraryA("ntdll.dll");
    FARPROC address=module?GetProcAddress(module,"NtQueryInformationProcess"):0;
    printf("ProcessQuery module%p procedure%p error%lu\n",module,address,GetLastError());
    if(!address)return 2;
    Query query=(Query)address;HANDLE duplicate;
    if(!DuplicateHandle(GetCurrentProcess(),GetCurrentProcess(),GetCurrentProcess(),&duplicate,0,FALSE,DUPLICATE_SAME_ACCESS))return 3;
    const HANDLE handles[]={GetCurrentProcess(),duplicate,GetCurrentThread(),0,duplicate};
    const ULONG lengths[]={0,3,4,8};
    for(unsigned kind=0;kind<5;++kind) {
        if(kind==4&&!CloseHandle(duplicate))return 4;
        for(unsigned size=0;size<4;++size)for(unsigned pointers=0;pointers<3;++pointers) {
            unsigned char output[16];memset(output,0xcd,sizeof output);ULONG returned=0xa5a5a5a5;
            for(unsigned retained=0;retained<2;++retained) {
                printf("ProcessQuery kind%u len%lu pointers%u retained%u before",kind,lengths[size],pointers,retained);
                bytes(output,sizeof output);printf(" returnLen%lu\n",returned);
                SetLastError(0xdeadbeef);
                LONG status=query(handles[kind],31,pointers==2?0:output,lengths[size],pointers==1?0:&returned);
                printf("ProcessQuery kind%u len%lu pointers%u retained%u status%08lx error%lu after",
                    kind,lengths[size],pointers,retained,(unsigned long)status,GetLastError());
                bytes(output,sizeof output);printf(" returnLen%lu\n",returned);
            }
        }
    }
    FreeLibrary(module);puts("COMPLETE");return 0;
}

static int keyboardLayout(void) {
    const DWORD threads[]={0,GetCurrentThreadId()};
    for(unsigned i=0;i<2;++i){SetLastError(0xdeadbeef);HKL layout=GetKeyboardLayout(threads[i]);
        printf("KeyboardLayout current%u value%llx error%lu\n",i,(unsigned long long)layout,GetLastError());}
    for(unsigned capacity=0;capacity<=8;++capacity){
        HKL layouts[10];memset(layouts,0xcd,sizeof layouts);SetLastError(0xdeadbeef);
        int n=GetKeyboardLayoutList(capacity,capacity?layouts+1:0);
        printf("KeyboardLayouts cap%u count%d error%lu bytes",capacity,n,GetLastError());bytes(layouts,sizeof layouts);puts("");
    }
    puts("COMPLETE");return 0;
}

int main(int argc, char** argv) {
    if(argc==3&&!strcmp(argv[1],"--process-debug-query")){
        if(!freopen(argv[2],"wb",stdout))return 4;
        setvbuf(stdout,0,_IOLBF,0);return processDebugQuery();
    }
    if(argc==3&&!strcmp(argv[1],"--thread-context")){
        if(!freopen(argv[2],"wb",stdout))return 4;
        setvbuf(stdout,0,_IOLBF,0);return threadContext();
    }
    if(argc==4&&!strcmp(argv[1],"--window-clock-anchor")){
        if(!freopen(argv[2],"wb",stdout))return 4;
        setvbuf(stdout,0,_IOLBF,0);return windowClockAnchor(argv[3]);
    }
    if(argc==4&&!strcmp(argv[1],"--time-clock")){
        if(!freopen(argv[2],"wb",stdout))return 4;
        setvbuf(stdout,0,_IOLBF,0);return timeClock(argv[3]);
    }
    if (argc == 3 && !freopen(argv[2], "wb", stdout)) return 4;
    setvbuf(stdout, 0, _IONBF, 0);
    if (argc >= 2 && !strcmp(argv[1], "--shared-system-time")) return sharedSystemTime();
    if (argc >= 2 && !strcmp(argv[1], "--window-icon")) return windowIcon();
    if (argc >= 2 && !strcmp(argv[1], "--rand-threads")) return randomStreams();
    if (argc >= 2 && !strcmp(argv[1], "--window-metadata")) return windowMetadata();
    if (argc >= 2 && !strcmp(argv[1], "--window-dpi")) return windowDpi();
    if (argc >= 2 && !strcmp(argv[1], "--window-create")) return windowCreate();
    if (argc >= 2 && !strcmp(argv[1], "--window-geometry")) return windowGeometry();
    if (argc >= 2 && !strcmp(argv[1], "--window-show")) return windowShow();
    if (argc >= 2 && !strcmp(argv[1], "--window-position")) return windowPosition();
    if (argc >= 2 && !strcmp(argv[1], "--keyboard-layout")) return keyboardLayout();
    if (argc >= 2 && !strcmp(argv[1], "--window-messages")) return windowMessages();
    if (argc >= 2 && !strcmp(argv[1], "--window-key-messages")) return windowKeyMessages();
    if (argc >= 2 && !strcmp(argv[1], "--window-mouse-messages")) return windowMouseMessages();
    if (argc >= 2 && !strcmp(argv[1], "--window-key-clock")) return windowKeyClock();
    if (argc >= 2 && !strcmp(argv[1], "--window-mouse-clock")) return windowMouseClock(FALSE);
    if (argc >= 2 && !strcmp(argv[1], "--window-input-clock")) return windowMouseClock(TRUE);
    if (argc >= 2 && !strcmp(argv[1], "--monitors")) return monitors();
    if (argc >= 2 && !strcmp(argv[1], "--display-config")) return displayConfig();
    if (argc >= 2 && !strcmp(argv[1], "--streamline")) return streamline();
    if (argc >= 2 && !strcmp(argv[1], "--graphics-event")) return graphicsEvent();
    if (argc >= 2 && !strcmp(argv[1], "--metrics")) return metrics();
    if (argc >= 2 && !strcmp(argv[1], "--monitor")) return monitor();
    if (argc >= 2 && !strcmp(argv[1], "--dpi")) return dpi();
    if (argc >= 2 && !strcmp(argv[1], "--nvapi")) return nvapi();
    if (argc >= 2 && !strcmp(argv[1], "--gdi")) return gdi();
    if (argc >= 2 && !strcmp(argv[1], "--interfaces")) return deviceInterfaces();
    if (argc >= 2 && !strcmp(argv[1], "--adapters")) return openAdapters();
    if (argc >= 2 && !strcmp(argv[1], "--versions")) return versions();
    if (argc >= 2 && !strcmp(argv[1], "--driver-libs")) return driverLibraries();
    if (argc >= 2 && !strcmp(argv[1], "--local-blocks")) return localBlocks();
    // 15b8f70's adapter singleton uses the synchronous InitOnce path.
    INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    BOOL pending = 0;
    void* context = (void*)0xdeadbeef;
    BOOL begin = InitOnceBeginInitialize(&once, 0, &pending, &context);
    printf("InitOnce first -> %d pending %d state %llx context %p\n", begin, pending,
           (unsigned long long)(uintptr_t)once.Ptr, context);
    BOOL done = InitOnceComplete(&once, INIT_ONCE_INIT_FAILED, 0);
    printf("InitOnce failed complete -> %d state %llx\n", done, (unsigned long long)(uintptr_t)once.Ptr);
    begin = InitOnceBeginInitialize(&once, 0, &pending, &context);
    printf("InitOnce retry -> %d pending %d state %llx context %p\n", begin, pending,
           (unsigned long long)(uintptr_t)once.Ptr, context);
    done = InitOnceComplete(&once, 0, (void*)0x1000);
    printf("InitOnce complete -> %d state %llx\n", done, (unsigned long long)(uintptr_t)once.Ptr);
    pending = 1;
    begin = InitOnceBeginInitialize(&once, 0, &pending, &context);
    printf("InitOnce reused -> %d pending %d state %llx context %p\n", begin, pending,
           (unsigned long long)(uintptr_t)once.Ptr, context);
    key("HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0\\");
    key("HARDWARE\\DESCRIPTION\\System\\BIOS\\");
    key("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\");
    key("SOFTWARE\\Classes\\CLSID\\{A6519E67-7632-4375-AFDF-CAA889744403}\\ServerBinary");

    // the game directory as 0x1ecad10 / 0x1ecb040 query it
    const wchar_t* dir = L"X:\\Games\\GTAV\\";
    printf("GetFileAttributesW -> %lx\n", GetFileAttributesW(dir));
    wchar_t full[MAX_PATH], final[MAX_PATH];
    printf("GetFullPathNameW -> %lu\n", GetFullPathNameW(dir, MAX_PATH, full, 0));
    wide("  full", full);
    HANDLE h = CreateFileW(full, 0, 2, 0, 3, FILE_FLAG_BACKUP_SEMANTICS, 0);
    printf("CreateFileW(directory) -> %s\n", h == INVALID_HANDLE_VALUE ? "fails" : "opens");
    DWORD n = GetFinalPathNameByHandleW(h, final, MAX_PATH, 0);
    printf("GetFinalPathNameByHandleW -> %lu\n", n);
    wide("  final", final);
    CloseHandle(h);
    wchar_t volume[MAX_PATH];
    wcscpy_s(volume, MAX_PATH, final + 4);
    SetLastError(0);
    BOOL v = GetVolumeNameForVolumeMountPointW(volume, volume, MAX_PATH);
    printf("GetVolumeNameForVolumeMountPointW(%ls) -> %d err %lu\n", final + 4, v, GetLastError());
    h = CreateFileW(L"\\\\.\\X:", 0, 3, 0, 3, 0, 0);
    printf("CreateFileW(\\\\.\\X:) -> %s\n", h == INVALID_HANDLE_VALUE ? "fails" : "opens");
    static BYTE query[0x1030];
    static const unsigned head[8] = {0x31, 0, 3, 1, 1, 0, 0x28, 0x1000};  // GTA's 0x271a5a0
    memcpy(query, head, sizeof head);
    DWORD got = 0;
    SetLastError(0);
    BOOL q = DeviceIoControl(h, 0x2d1400, query, sizeof query, query, sizeof query, &got, 0);
    printf("DeviceIoControl(IOCTL_STORAGE_QUERY_PROPERTY) -> %d err %lu\n", q, GetLastError());
    CloseHandle(h);

    USHORT count = 0;
    SetLastError(0);
    BOOL g = GetProcessGroupAffinity(GetCurrentProcess(), &count, 0);
    printf("GetProcessGroupAffinity -> %d err %lu\n", g, GetLastError());
    DWORD_PTR process = 0, system = 0;
    GetProcessAffinityMask(GetCurrentProcess(), &process, &system);
    printf("GetProcessAffinityMask -> process %llx system %llx (the process mask is this process's)\n",
           (unsigned long long)process, (unsigned long long)system);
    static BYTE info[0x10000];
    DWORD length = 0;
    SetLastError(0);
    BOOL l = GetLogicalProcessorInformation(0, &length);
    printf("GetLogicalProcessorInformation(null) -> %d err %lu length %lu\n", l, GetLastError(), length);
    GetLogicalProcessorInformation((PSYSTEM_LOGICAL_PROCESSOR_INFORMATION)info, &length);
    for (DWORD o = 0; o < length; o += 32) {
        printf("  entry");
        bytes(info + o, 32);
        printf("\n");
    }

    HMODULE kernel32 = GetModuleHandleA("kernel32"), dbghelp = LoadLibraryW(L"dbghelp.dll"),
            rpcrt4 = LoadLibraryW(L"rpcrt4.dll");
    printf("kernel32 %p GetLogicalProcessorInformation %p GetThreadGroupAffinity %p SetThreadGroupAffinity %p\n",
           kernel32, GetProcAddress(kernel32, "GetLogicalProcessorInformation"),
           GetProcAddress(kernel32, "GetThreadGroupAffinity"), GetProcAddress(kernel32, "SetThreadGroupAffinity"));
    printf("dbghelp %p MiniDumpWriteDump %p rpcrt4 %p UuidCreate %p\n", dbghelp,
           GetProcAddress(dbghelp, "MiniDumpWriteDump"), rpcrt4, GetProcAddress(rpcrt4, "UuidCreate"));
    HMODULE synch = GetModuleHandleW(L"api-ms-win-core-synch-l1-2-0.dll");
    printf("api-ms-win-core-synch-l1-2-0 %p SleepConditionVariableCS %p WakeAllConditionVariable %p\n", synch,
           GetProcAddress(synch, "SleepConditionVariableCS"), GetProcAddress(synch, "WakeAllConditionVariable"));
    CRITICAL_SECTION cs;
    InitializeCriticalSectionAndSpinCount(&cs, 4000);
    printf("InitializeCriticalSectionAndSpinCount(4000):");
    bytes(&cs, sizeof cs);
    EnterCriticalSection(&cs);
    EnterCriticalSection(&cs);
    printf("\n  entered twice:");
    bytes(&cs, sizeof cs);
    LeaveCriticalSection(&cs);
    LeaveCriticalSection(&cs);
    DeleteCriticalSection(&cs);
    printf("\n  deleted:");
    bytes(&cs, sizeof cs);
    printf("\n");

    HANDLE token = 0;
    printf("OpenProcessToken -> %d\n", OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token));
    BYTE sid[SECURITY_MAX_SID_SIZE];
    DWORD sidSize = sizeof sid;
    CreateWellKnownSid(WinBuiltinAdministratorsSid, 0, sid, &sidSize);
    printf("CreateWellKnownSid(BUILTIN\\Administrators):");
    bytes(sid, sidSize);
    BOOL member = 0;
    BOOL checked = CheckTokenMembership(0, sid, &member);
    printf("\nCheckTokenMembership -> %d member %d\n", checked, member);

    PWSTR path = 0;
    printf("SHGetKnownFolderPath(LocalAppData) -> %lx\n", SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, 0, &path));
    wide("  path", path);
    return 0;
}
