// Prints what Wine answers to the Win32 calls of GTA's startup that boot.cpp hosts with fixed values: the registry
// keys, the game directory's final path, volume and storage query, the processor topology and affinity, the DLL
// and function addresses GetProcAddress returns, the administrator check and the local AppData folder.
// Build: x86_64-w64-mingw32-gcc -O1 -o wine_probe.exe wine_probe.c -lshell32 -lole32 -luuid -ladvapi32
// Run in a prefix with the reference's drive letters (dosdevices x: -> the home directory, as in the GTA prefix):
//   WINEPREFIX=<prefix> <GE-Proton11-3>/files/bin/wine wine_probe.exe
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <wchar.h>

static void bytes(const void* p, size_t n) {
    for (size_t k = 0; k < n; k++) printf(" %02x", ((const BYTE*)p)[k]);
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

int main(int argc, char** argv) {
    if (argc == 2 && !strcmp(argv[1], "--versions")) return versions();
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
