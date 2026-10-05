// MSM2's thread records in the Game: the c149e70 table, "Main" (2949d0) and threads made by 3083de0 running a
// ported procedure on a host thread that starts suspended, as CreateThread(CREATE_SUSPENDED) does.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>

namespace tse {
class Msm2SettingsHost;
class Msm2Threads {
public:
    explicit Msm2Threads(Msm2SettingsHost&);
    ~Msm2Threads();  // host threads still running are detached: their native shutdown is not ported
    Msm2Threads(const Msm2Threads&)=delete;
    Msm2Threads& operator=(const Msm2Threads&)=delete;
    void registerMain();  //2949d0 (static initializer), before any other thread record
    // 3083de0 for the native procedure `procedureRva`, whose ported body is `body`. Returns the thread id (0 on failure).
    uint64_t create(uint32_t procedureRva,void* argument,uint64_t stack,int32_t priority,const char* name,
                    int32_t affinity,std::function<void()> body);
    void exit();  //30835e0 on the calling thread
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}  // namespace tse
