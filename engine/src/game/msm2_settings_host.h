// Actor settings startup services over installed data, real memory and OS synchronization.
#pragma once
#include <memory>
#include <cstdint>
#include <string>
#include "msm2_process.h"

namespace msm2::assets {class InstalledImage;}
namespace msm2::settings {struct ObjectStatistics;}
namespace tse {
class PlatformSync;
class Msm2Memory;
class Msm2Heap;
class Msm2Settings;
class Msm2SettingsHost {
public:
    // Creates the module's process (image, PEB) and attaches the calling thread as its first thread.
    explicit Msm2SettingsHost(const std::string& gameDir,const Msm2Process::Options& process={});
    Msm2Process& process();
    ~Msm2SettingsHost();
    Msm2SettingsHost(const Msm2SettingsHost&)=delete;
    Msm2SettingsHost& operator=(const Msm2SettingsHost&)=delete;
    bool initializeSettings();
    uint32_t registerMainThread(); //3083b80 over installed module counter and actual host-thread TLS.
    bool isMainThread(); //30838d0; never registers a thread as a query side effect.
    void* allocateObject(uint64_t bytes); //30f7460 over actual CRT, authored MemoryConfig and module TLS+b8.
    void releaseObject(void* allocation); //30f74e0, including native non-prefix/null handling.
    uint8_t trackingSuppressed(); //Reads this real host thread's installed module TLS template/slot.
    void setThreadRecord(uint32_t slot); //3083860: this host thread's module TLS+0xb4.
    uint32_t threadRecord();
    void recordThreadStack(uint64_t bytes); //30f75f0 over the live object statistics.
    void recordObjectAllocation(const char* name,uint64_t bytes); //30f7a90 over the live object statistics.
    const msm2::settings::ObjectStatistics& objectStatistics() const;
    msm2::assets::InstalledImage& image();
    Msm2Memory& memory();
    Msm2Heap& heap();
    Msm2Settings& settings();
    // The process's critical sections and condition variables (3083310/3150/3340/3360/30e0/3390): one owner, as
    // Windows has, so every MSM2 subsystem locks the same section by its native address.
    PlatformSync& sync();
    // The module's address range: the whole image as the Windows loader lays it out at image().imageBase() (headers,
    // sections, base relocations applied), one per process. Its .data/.bss are the module's static storage at their
    // installed initial values; a subsystem's statics live here at their rvas, and code/constant addresses
    // (imageBase+rva) are the identities the image's own pointers carry. Nothing in it is executed.
    uint8_t* moduleData(uint32_t rva,uint32_t bytes);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace tse
