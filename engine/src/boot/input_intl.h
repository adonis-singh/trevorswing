// Installed wineserver load_intl_file7e700: actual startup path/FD/case-map ownership.
#pragma once
#include "input_atoms.h"

namespace tse::boot {
struct InputIntlState {
    std::array<uint64_t,4>& directories; // slot0 is derived; three live fallback paths
    uint64_t& caseMap; // native b8b78, written immediately after allocation
};
struct InputIntlDefinitions {
    const char* dataDirectory;
    const char* binaryDirectory;
    InputUnicodeString ntName;
};
struct InputIntlOpenRequest {
    uint64_t root;
    const char* path;
    InputUnicodeString ntName;
    uint32_t flags;
    uint32_t& mode;
    uint32_t access,sharing,options;
};
struct InputIntlServices {
    // Native realpath("/proc/self/exe",NULL); successful storage is owned.
    // Physical executable identity/path implementation belongs to the platform.
    std::function<uint64_t(const char* source)> realPath;
    std::function<uint64_t(uint64_t bytes)> allocate;
    std::function<void(uint64_t)> free;
    // Exact asprintf("%s/l_intl.nls",directory), including failure/output policy.
    std::function<int32_t(uint64_t& output,const char* directory)> formatPath;
    std::function<uint64_t(const InputIntlOpenRequest&)> openFd;
    std::function<int32_t(uint64_t fdObject)> unixFd;
    std::function<void()> missing;
    InputCaseMapReadServices caseMap;
};
// Returns the actual native FD object consumed next by init_directories27f80.
// Configured install paths, native FD identity and physical reads are required.
uint64_t loadInputIntlFile(const InputIntlDefinitions&,InputIntlState&,InputIntlServices&);
}
