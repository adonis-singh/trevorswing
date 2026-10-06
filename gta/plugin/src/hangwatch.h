// Hang dump of the whole process when the script fiber stops ticking (hangwatch.cpp).
#pragma once
#include <windows.h>

#include <stdexcept>
#include <string>

namespace hangwatch {
// Creates `path` (emptied) and starts the watchdog; called on the script thread.
void start(const std::string& path);
// The script fiber ticked.
void beat();
// Stops and joins the watchdog (core_shutdown).
void stop();
// "module+0xrva export+0x.." (the nearest export at or below `a`), "module+0xrva" without one, else the address; reads
// the loader's module list without the loader lock.
void name(DWORD64 a, char* out, size_t n);
}  // namespace hangwatch
