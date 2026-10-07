// Spider-Man2.exe from the player's install, mapped into GTA's process so that code of MSM2's own runs here (its
// Wwise sound engine, wwise_engine.h). Only what the caller runs executes: the exe's entry point, TLS callbacks and
// its other static initializers never run (and so neither does its licence or anti-tamper code).
// Mapping (as the Windows loader would do it): sections at a fresh base, base relocations, the import table resolved
// with GTA's own Wine DLLs (DLLs the exe ships with are not loaded: their imports and imports Wine lacks go to a trap
// that names the import and stops the game when called), the exception directory registered (SEH and C++ exceptions
// unwind through the exe's code), and its implicit TLS slot through TrevorSwingExeTls.dll (src/exetls/exetls.c).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace msm2host {

class ExeImage {
public:
    ExeImage(const std::string& exePath, const std::string& tlsDllPath);
    ~ExeImage();
    ExeImage(const ExeImage&) = delete;
    ExeImage& operator=(const ExeImage&) = delete;

    template <class T> T* at(uint32_t rva) const { return reinterpret_cast<T*>(base_ + rva); }
    // An exported function or variable by its (decorated) name; throws when the exe does not export it.
    void* exported(const char* name) const;
    // Runs the exe's C++ dynamic initializers at the given indices of its initializer table, in table order. Their
    // destructor registrations go to the exe's own onexit table, run by the destructor.
    void runInitializers(const std::vector<uint32_t>& indices);

private:
    uint8_t* base_ = nullptr;
    void* traps_ = nullptr;
    void* pdata_ = nullptr;
    bool onexitReady_ = false;
};

}  // namespace msm2host
