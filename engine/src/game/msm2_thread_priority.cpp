#include "msm2_thread_priority.h"
#include <cerrno>
#include <linux/capability.h>
#include <stdexcept>
#include <string>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <system_error>
#include <unistd.h>

namespace tse {
namespace {
// wineserver init_threading: -19 when it may set -20 (CAP_SYS_NICE, or a soft RLIMIT_NICE of 40), else it raises
// RLIMIT_NICE to its hard limit and uses 20 - limit (-20 when unlimited); 0 or more disables niceness changes.
int NiceLimit() {
    static const int limit=[] {
        __user_cap_header_struct header{_LINUX_CAPABILITY_VERSION_3,0};
        __user_cap_data_struct data[2]{};
        if(syscall(SYS_capget,&header,data))throw std::system_error(errno,std::generic_category(),"capget");
        rlimit nice;
        if(getrlimit(RLIMIT_NICE,&nice))throw std::system_error(errno,std::generic_category(),"getrlimit RLIMIT_NICE");
        if((data[0].effective>>CAP_SYS_NICE)&1||nice.rlim_cur==RLIM_INFINITY||nice.rlim_cur>=40)return -19;
        nice.rlim_cur=nice.rlim_max;
        if(setrlimit(RLIMIT_NICE,&nice))throw std::system_error(errno,std::generic_category(),"setrlimit RLIMIT_NICE");
        if(nice.rlim_max==RLIM_INFINITY)return -20;
        if(nice.rlim_max<=40)return 20-int(nice.rlim_max);
        return 0;
    }();
    return limit;
}
}  // namespace

void ApplyNativeThreadPriority(int32_t priority) {
    // set_thread_base_priority for NORMAL_PRIORITY_CLASS (process base priority 8).
    int base;
    if(priority==-15)base=1;            // THREAD_PRIORITY_IDLE: LOW_PRIORITY + 1
    else if(priority==15)base=15;       // THREAD_PRIORITY_TIME_CRITICAL: LOW_REALTIME_PRIORITY - 1
    else if(priority<-2||priority>2)
        throw std::logic_error("SetThreadPriority "+std::to_string(priority)+" is STATUS_INVALID_PARAMETER");
    else base=8+priority;
    // get_effective_thread_priority: the process's first thread is boosted by one, below the realtime band.
    int effective=base;
    if(syscall(SYS_gettid)==getpid())effective=base+1<15?base+1:15;
    const int limit=NiceLimit();
    if(limit>=0)return;
    const int lowest=-limit,highest=limit,range=highest-lowest;
    const int niceness=lowest+(effective-1)*range/14;
    if(setpriority(PRIO_PROCESS,id_t(syscall(SYS_gettid)),niceness))
        throw std::system_error(errno,std::generic_category(),"setpriority "+std::to_string(niceness));
}
}  // namespace tse
