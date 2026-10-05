// The Windows process Spider-Man2.exe runs in, on this host: the module image, the PEB, and per thread the TEB, the
// module's TLS block (copied from its TLS template) and the stack module code runs on. Hand ports and translated code
// (msm2/lifted.h) see the same TEB/TLS: a host thread that runs module code attaches first.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include "msm2_module_image.h"

namespace tse {
class Msm2Process {
public:
    struct Options {
        uint64_t imageBase=0;        // 0: a base the kernel picks; else that base (oracles: the preferred 0x140000000)
        bool deterministic=false;    // memory the module receives from fixed address ranges, fixed thread ids
    };
    struct Thread {
        uint8_t* teb;
        uint8_t* stack;              // StackLimit .. StackLimit + stackBytes (TEB +10 / +8)
        uint64_t stackBytes;
        uint8_t* tls;                // the module's TLS block (TEB +58 -> [_tls_index])
        uint32_t id;                 // ClientId.UniqueThread (TEB +48)
    };
    Msm2Process(const std::string& gameDir,Options);
    ~Msm2Process();
    Msm2Process(const Msm2Process&)=delete;
    Msm2Process& operator=(const Msm2Process&)=delete;
    Msm2ModuleImage& image() {return image_;}
    // The calling host thread becomes one of the process's threads: a TEB, a TLS block from the module's template and
    // a stack of `stackBytes` (0: the image's SizeOfStackReserve). The loader's DLL_THREAD_ATTACH for the module's TLS
    // callback 5067b14 runs for every thread but the first (which the CRT startup initializes itself): its dynamic TLS
    // initializer table 52f3270..52f3270 is empty, so its whole effect is TLS +164 = 1 (ported: ThreadAttachTls).
    Thread& attach(uint64_t stackBytes=0);
    void detach();                   // the calling thread leaves (its records stay: handles may name it)
    Thread& current();               // fails on a thread that did not attach
    Thread* currentOrNull();
    uint8_t* tls() {return current().tls;}
    uint8_t* peb() const {return peb_;}
    static constexpr uint64_t kProcessHeap=0x50000;  // the process heap's handle (PEB+0x30, GetProcessHeap)
    uint32_t processId() const;
    bool deterministic() const {return options_.deterministic;}
    // Memory the platform hands the module (heaps it asks for, TEBs, stacks, CRT objects): zeroed.
    uint8_t* allocate(uint64_t bytes,uint64_t alignment);
    void release(uint8_t*);
    // Deterministic runs: the arena handed out so far (start, bytes).
    std::pair<const uint8_t*,uint64_t> arenaUsed();
    uint64_t stackReserve() const {return stackReserve_;}
    uint32_t tlsIndexRva() const {return tlsIndex_;}
private:
    struct Impl;
    Options options_;
    Msm2ModuleImage image_;
    uint8_t* peb_=nullptr;
    uint64_t stackReserve_=0;
    uint32_t tlsStart_=0,tlsEnd_=0,tlsIndex_=0,tlsZeroFill_=0;
    std::unique_ptr<Impl> impl_;
};
// 5067b14 with reason DLL_THREAD_ATTACH on a thread's TLS block (see attach).
void ThreadAttachTls(uint8_t* tls,const uint8_t* image);
}  // namespace tse
