// TrevorSwingExeTls.dll: one implicit-TLS slot for the Spider-Man2.exe image the core maps (msm2host/exe_image.cpp).
// The exe's code reaches its thread_local data through gs:[0x58][_tls_index]; a manually mapped image gets no slot
// from the loader, so this DLL owns one: the loader allocates a block of kTemplateBytes in every thread for it
// (also in threads that exist when the DLL loads) and copies the template into each new thread's block. The core
// writes the exe's TLS template into ExeTlsTemplate before the exe's code starts threads, copies it into the blocks of
// the threads that already run, and stores ExeTlsIndex in the exe's _tls_index. Built without a CRT so that nothing
// else uses the slot: the exe's offsets start at the block's first byte.
#include <windows.h>

#define kTemplateBytes 0x400

__declspec(dllexport) __attribute__((aligned(16))) unsigned char ExeTlsTemplate[kTemplateBytes];
__declspec(dllexport) ULONG ExeTlsIndex;

// The loader reads the TLS directory from the symbol _tls_used (GNU ld sets the TLS data directory from it).
const IMAGE_TLS_DIRECTORY64 _tls_used = {
    (ULONGLONG)ExeTlsTemplate, (ULONGLONG)(ExeTlsTemplate + kTemplateBytes), (ULONGLONG)&ExeTlsIndex, 0, 0,
    IMAGE_SCN_ALIGN_16BYTES};

BOOL WINAPI DllEntry(HINSTANCE, DWORD, LPVOID) { return TRUE; }
