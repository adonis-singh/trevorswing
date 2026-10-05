// msm2::lifted::Library over a translated module's shared library (port/lifted).
#include "msm2/lifted.h"
#include <cstdlib>
#include <dlfcn.h>
#include <stdexcept>
#include <string>

namespace msm2::lifted {
Library::Library(const std::string& path) {
    void* lib = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!lib) throw std::runtime_error("translated module " + path + ": " + dlerror());
    bind_ = reinterpret_cast<void (*)(Platform*, uint64_t)>(dlsym(lib, "tse_msm2_lifted_bind"));
    call_ = reinterpret_cast<void (*)(Cpu*, uint32_t)>(dlsym(lib, "tse_msm2_lifted_call"));
    hook_ = reinterpret_cast<void (*)(uint32_t)>(dlsym(lib, "tse_msm2_lifted_hook"));
    if (!bind_ || !call_ || !hook_) throw std::runtime_error("translated module " + path + " without its entry points");
}
void Library::Bind(Platform& p, uint64_t imageBase) { bind_(&p, imageBase); }
void Library::Call(Cpu& c, uint32_t rva) { call_(&c, rva); }
void Library::SetHook(uint32_t rva) { hook_(rva); }
Library& Program() {
    static Library program([] {
        const char* path = std::getenv("TSE_MSM2_LIFTED");
        return std::string(path ? path : TSE_MSM2_LIFTED_LIB);
    }());
    return program;
}
}  // namespace msm2::lifted
