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
}  // namespace hangwatch
