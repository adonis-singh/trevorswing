#include "world_queries_program.h"

#include <stdexcept>

namespace tse {

ProgramWorldQueries::ProgramWorldQueries(Msm2Win32& win, msm2host::World& world) : win_(win), service_(world, *this) {
    for (uint32_t rva : Msm2WorldQueries::cut())
        win_.setHook(rva, [this, rva](Win32Call& c) {
            if (call_) throw std::logic_error("MSM2 world query re-entered");
            call_ = &c;
            try {
                service_.dispatch(c.c, rva, c.entryRsp);
            } catch (...) {
                call_ = nullptr;
                throw;
            }
            call_ = nullptr;
        });
}

uint8_t* ProgramWorldQueries::at(uint64_t rva) { return reinterpret_cast<uint8_t*>(win_.moduleBase() + rva); }

uint64_t ProgramWorldQueries::call(uint32_t rva, uint64_t rcx, uint64_t rdx) {
    return win_.callback(call_->entryRsp, win_.moduleBase() + rva, {rcx, rdx});
}

// The import's register file: the hooked call's, rcx the lock, its entry stack 0x200 below the hooked function's.
void ProgramWorldQueries::lock(uint64_t srwLock) {
    msm2::lifted::Cpu c = call_->c;
    c.g[1] = srwLock;
    c.g[4] = ((call_->entryRsp - 0x200) & ~0xfull) - 8;
    win_.callHandler("kernel32.dll!AcquireSRWLockExclusive", c, c.g[4]);
}

void ProgramWorldQueries::unlock(uint64_t srwLock) {
    msm2::lifted::Cpu c = call_->c;
    c.g[1] = srwLock;
    c.g[4] = ((call_->entryRsp - 0x200) & ~0xfull) - 8;
    win_.callHandler("kernel32.dll!ReleaseSRWLockExclusive", c, c.g[4]);
}

ProgramAttachVolumes::ProgramAttachVolumes(Msm2Program& program, const std::string& tsvolPath)
    : program_(program), volumes_(*this, tsvolPath) {}

uint8_t* ProgramAttachVolumes::at(uint64_t rva) { return reinterpret_cast<uint8_t*>(program_.moduleBase() + rva); }

uint64_t ProgramAttachVolumes::call(uint32_t rva, std::initializer_list<uint64_t> args) {
    return program_.call(rva, args);
}

}  // namespace tse
