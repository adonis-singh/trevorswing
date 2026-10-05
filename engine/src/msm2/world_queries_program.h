// The collision query service (world_queries.h) in the program: each cut function is a platform hook
// (Msm2Win32::setHook, translated and native runs alike) dispatched to Msm2WorldQueries; the service's calls of module
// functions are Msm2Win32::callback below the hooked function's frame, and its SRW lock the platform's
// AcquireSRWLockExclusive / ReleaseSRWLockExclusive (as 0x2bf38b0 and 0x2bf4820 call them).
#pragma once
#include "../game/msm2_program.h"
#include "attach_volumes.h"
#include "win32.h"
#include "world_queries.h"

namespace tse {

class ProgramWorldQueries final : Msm2WorldQueries::Module {
public:
    // Hooks every function of Msm2WorldQueries::cut(); `world` answers the queries (the Game's EngineWorld).
    ProgramWorldQueries(Msm2Win32& win, msm2host::World& world);

private:
    uint8_t* at(uint64_t rva) override;
    uint64_t call(uint32_t rva, uint64_t rcx, uint64_t rdx) override;
    void lock(uint64_t srwLock) override;
    void unlock(uint64_t srwLock) override;

    Msm2Win32& win_;
    Msm2WorldQueries service_;
    Win32Call* call_ = nullptr;  // the hooked call being answered
};

// MSM2's attach volumes in the program (attach_volumes.h): the .tsvol records inserted into the program's
// SwingHintVolume database by calls of its insert on the calling (attached) thread, once the program has run its
// application init (Msm2Program::start).
class ProgramAttachVolumes final : Msm2AttachVolumes::Module {
public:
    ProgramAttachVolumes(Msm2Program& program, const std::string& tsvolPath);

private:
    uint8_t* at(uint64_t rva) override;
    uint64_t call(uint32_t rva, std::initializer_list<uint64_t> args) override;

    Msm2Program& program_;
    Msm2AttachVolumes volumes_;
};

}  // namespace tse
