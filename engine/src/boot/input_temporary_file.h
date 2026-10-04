// Installed GE-Proton11-3 wineserver create_temp_file36650, temp/server/config FD globals.
#pragma once
#include <cstdint>
#include <functional>

namespace tse::boot {
struct InputTemporaryFileState {
    int32_t& temporaryDirectory; // native temp_dir_fd.5; actual cold value is -1
    int32_t& serverDirectory;
    int32_t& configurationDirectory;
};
struct InputTemporaryFileServices {
    std::function<int32_t(const char* name,uint32_t flags)> createAnonymous;
    std::function<int64_t(int32_t fd,uint64_t offset)> writeZero;
    std::function<int32_t(int32_t fd,uint64_t bytes)> truncate;
    std::function<int32_t(int32_t fd)> close,changeDirectory;
    // Native36140 fills a 16-byte name buffer using its actual clock/name state.
    std::function<int32_t(char* name)> makeTemporaryFile;
    std::function<int32_t()> currentDirectoryExecutable; // native36590, not a permission guess
    std::function<int32_t(const char* name)> unlink;
    std::function<void()> fileError;
};
// Returns an owned OS descriptor. The actual directory/name/error providers are
// required on their native paths; anonymous-file failure never invents a path.
int32_t createInputTemporaryFile(uint64_t bytes,InputTemporaryFileState&,InputTemporaryFileServices&);
}
