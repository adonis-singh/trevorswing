// GTA5_Enhanced.exe keeps .text encrypted on disk. This ASI writes the in-memory image of the main module
// (unreadable pages as zeros) to DUMP_DIR/image_<ms>.bin at a few times after load, for pattern checks.
#include <windows.h>
#include <cstdio>

static void dump(unsigned ms)
{
    auto base = reinterpret_cast<unsigned char*>(GetModuleHandleA(nullptr));
    auto nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    size_t size = nt->OptionalHeader.SizeOfImage;
    char path[MAX_PATH];
    snprintf(path, sizeof path, "%s\\image_%u.bin", DUMP_DIR, ms);
    FILE* f = fopen(path, "wb");
    static unsigned char page[4096];
    for (size_t off = 0; off < size; off += sizeof page) {
        SIZE_T got = 0;
        if (!ReadProcessMemory(GetCurrentProcess(), base + off, page, sizeof page, &got) || got != sizeof page)
            memset(page, 0, sizeof page);
        fwrite(page, 1, sizeof page, f);
    }
    fclose(f);
}

static DWORD WINAPI worker(void*)
{
    const unsigned at[] = {0, 2000, 20000, 60000};
    unsigned now = 0;
    for (unsigned t : at) {
        Sleep(t - now);
        now = t;
        dump(t);
    }
    return 0;
}

BOOL APIENTRY DllMain(HMODULE mod, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(mod);
        CreateThread(nullptr, 0, worker, nullptr, 0, nullptr);
    }
    return TRUE;
}
