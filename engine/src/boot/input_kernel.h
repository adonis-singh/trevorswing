// Installed GE-Proton11-3 wineserver alloc_ptid3f450/create_thread63ad0.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string_view>

namespace tse::boot {
struct InputProcessIds {
    uint32_t &freeCount,&lastFree,&nextFree,&capacity,&used;
    uint64_t& entries; // actual16-byte table, realloc-owned; cold linker state is zero
};
struct InputKernelState {
    uint64_t& currentThread;
    uint32_t& error;
    std::array<uint64_t,2>& threadList; // actual intrusive head, initialized to self
    int64_t& currentTime; // actual server clock provider, not a frame/time default
    InputProcessIds ids;
};
// Installed process_list b7a80/running_processes b8434/user_processes b8430/
// shutdown_timeout b8420. The first associated thread activates its process.
struct InputProcessThreadState {
    std::array<uint64_t,2>& processes;
    uint32_t &runningProcesses,&userProcesses;
    uint64_t& shutdownTimeout;
};
// Native b83f8..b8410 BSS and relocated thread_list b7b80. Table allocation
// and object shutdown remain with the required allocator/lifetime providers.
class InputKernelStorage {
public:
    InputKernelStorage();
    InputKernelStorage(const InputKernelStorage&)=delete;
    InputKernelStorage& operator=(const InputKernelStorage&)=delete;
    InputKernelState state(uint64_t& currentThread,uint32_t& error,int64_t& currentTime);
    InputProcessThreadState processThreads(){return {processes_,running_,users_,shutdown_};}
private:
    std::array<uint64_t,2> threads_,processes_;
    uint32_t freeCount_=0,lastFree_=0,nextFree_=0,capacity_=0,used_=0;
    uint64_t entries_=0;
    uint32_t running_=0,users_=0;
    uint64_t shutdown_=0;
};
// Installed immutable process_fd_ops af460/thread_fd_ops af700. Callback slots
// hold source identities for typed dispatch, never callable host pointers.
struct InputClientFdOps {
    const std::array<uint64_t,12> process{0,0x402a0},thread{0,0x64b40};
    uint64_t processOps()const{return reinterpret_cast<uint64_t>(process.data());}
    uint64_t threadOps()const{return reinterpret_cast<uint64_t>(thread.data());}
};
struct InputThreadServices {
    std::function<uint64_t(uint64_t old,uint64_t bytes)> reallocateIds;
    std::function<int32_t(std::array<int32_t,2>&)> pipe;
    std::function<int32_t(uint64_t process,int32_t fd,uint32_t tag)> sendClientFd;
    std::function<void(int32_t fd)> close;
    std::function<void()> fileError;
    // Actual alloc_object(thread_ops), including type/header/list accounting.
    std::function<uint64_t()> allocateThread;
    std::function<uint64_t(uint64_t)> grabObject;
    std::function<void(uint64_t)> releaseObject;
    std::function<uint32_t(uint64_t object,uint64_t descriptor,uint32_t access,uint64_t token)> setSecurity;
    std::function<uint64_t(int32_t fd,uint64_t thread,uint32_t flags)> createThreadFd;
    std::function<uint64_t(uint32_t type,uint32_t signaled)> createSync,createInProcessSync;
    std::function<int32_t()> inProcessDeviceFd;
    std::function<void(uint64_t fd,uint32_t events)> setFdEvents;
    std::function<void(uint64_t process,uint64_t thread)> addProcessThread;
    std::function<uint64_t(uint64_t process,uint32_t handle,uint32_t access)> desktopObject;
    std::function<void(uint64_t thread,uint64_t desktop,uint32_t handle)> defaultDesktop;
};
uint32_t allocateInputProcessId(uint64_t object,InputKernelState&,InputThreadServices&);
// Returns the actual server thread object; its+88 process,+90 ID,+240 Desktop
// are consumed by input_server/driver. fd=-1 calls a real pipe/provider; no stub
// FD, OS-ID substitution, prefilled header or captured process state is accepted.
uint64_t createInputThread(int32_t fd,uint64_t process,uint64_t securityDescriptor,
                           InputKernelState&,InputThreadServices&);
struct InputProcessThreadServices {
    std::function<uint64_t(uint64_t)> grabObject;
    std::function<void(uint64_t timeout)> removeTimeout;
};
// Complete add_process_thread3fe50. Actual timer cancellation stays required;
// this does not replace init_process/native-machine/client-request production.
uint64_t addInputProcessThread(uint64_t process,uint64_t thread,
                               InputProcessThreadState&,InputProcessThreadServices&);
struct InputProcessState {
    const uint16_t& nativeMachine;
    const uint32_t& runningProcesses;
    const int64_t& masterSocketTimeout;
};
struct InputProcessServices {
    // alloc_object(process_ops), including the canonical header/type/list.
    std::function<uint64_t()> allocateProcess;
    std::function<uint32_t(uint64_t process,uint64_t descriptor,uint32_t access)> setSecurity;
    std::function<uint64_t(int32_t fd,uint64_t process,uint32_t flags)> createProcessFd;
    std::function<uint64_t(uint64_t process,int32_t initialSize)> allocateHandleTable;
    std::function<uint64_t(uint64_t process,uint64_t parent,uint64_t handles,uint32_t count,
                           const std::array<uint8_t,12>& standardHandles)> copyHandleTable;
    // Native argument slots retained exactly; token/security internals remain
    // separate required producers, not guessed structures or host identities.
    std::function<uint64_t(uint64_t token,uint32_t a2,uint32_t a3,uint64_t a4,
                           uint64_t a5,uint64_t a6,uint64_t a7,uint64_t a8)> duplicateToken;
    std::function<uint64_t(uint32_t a1,uint32_t a2,uint32_t a3,uint32_t a4)> createAdminToken;
    std::function<uint32_t(uint64_t token)> tokenSession;
    std::function<void(uint64_t job,uint64_t process)> addJobProcess;
    std::function<void(uint32_t)> closeMasterSocket;
};
// Complete create_process3f850 caller inputs. startupInfo's+0xc..17 supplies
// the12B standard-handle tuple only on the native inheritance path. Parent,
// token/security/handle table and machine/profile state are actual providers.
uint64_t createInputProcess(int32_t fd,uint64_t parent,uint32_t flags,uint64_t startupInfo,
                            uint64_t securityDescriptor,uint64_t handles,uint32_t handleCount,uint64_t token,
                            InputKernelState&,const InputProcessState&,InputThreadServices&,InputProcessServices&);

// Installed server28d40/31aa0/2a4b0/2ce50. Actual ops identities come from
// InputObjectTypes; allocator/release use the canonical object provider.
struct InputKernelObjectOps {uint64_t eventSync,handleTable,fd,inProcessSync;};
struct InputFdState {
    uint64_t& freeList;
    uint32_t &capacity,&active,&used;
    uint64_t &pollDescriptors,&pollUsers;
    int32_t& pollFd;
};
struct InputKernelObjectServices {
    std::function<uint64_t(uint64_t ops)> allocateObject;
    std::function<uint64_t(uint64_t bytes)> allocateMemory;
    std::function<void(uint64_t)> releaseObject;
    // Real device/support query. A negative result is never a default provider.
    std::function<int32_t()> inProcessDeviceFd;
    std::function<uint64_t(uint32_t type,uint32_t signaled)> inProcessSync;
    std::function<uint64_t(uint64_t old,uint64_t bytes)> reallocate;
    std::function<void(uint64_t)> freeMemory;
    std::function<int32_t(int32_t size)> createPoll;
    std::function<void(int32_t fd)> close;
};
uint64_t createInputSync(uint32_t type,uint32_t signaled,const InputKernelObjectOps&,InputKernelObjectServices&);
uint64_t allocateInputHandleTable(uint64_t process,int32_t initialSize,const InputKernelObjectOps&,InputKernelObjectServices&);
uint64_t allocateInputFd(const InputKernelObjectOps&,InputFdState&,InputKernelObjectServices&);
uint64_t createInputAnonymousFd(uint64_t fdOps,int32_t fd,uint64_t user,uint32_t options,
                               const InputKernelObjectOps&,InputFdState&,InputKernelObjectServices&);
struct InputFdEventServices {
    // Native packed epoll_event12B: {events, signed poll-index bits, 0}.
    std::function<int32_t(int32_t pollFd,uint32_t operation,int32_t fd,const std::array<uint32_t,3>&)> control;
    std::function<int32_t()> errorNumber;
    std::function<void(std::string_view name)> reportError;
    std::function<void(int32_t)> close;
};
void setInputFdEvents(uint64_t fd,uint32_t events,InputFdState&,InputFdEventServices&);
struct InputFdLifetimeServices {
    std::function<uint64_t(uint64_t fd,uint64_t keyOutput)> completion;
    std::function<void(uint64_t async,uint32_t status)> terminateAsync;
    std::function<void(uint64_t mapping,uint64_t address)> freeMapAddress;
    std::function<void(uint64_t lock,int32_t removeUnix)> removeLock;
    std::function<void(uint64_t fd,uint64_t start,uint64_t end)> removeUnixLocks;
    // Native epoll_ctl DEL ignores its uninitialized event packet.
    std::function<void(int32_t poll,int32_t fd)> removePoll;
    std::function<void(uint64_t inode,uint64_t closedFd)> unlinkClosedFd;
    std::function<void(uint64_t)> releaseObject,freeMemory;
    std::function<void(int32_t fd)> close;
};
// Complete native19f20/2a160; all reached lower ownership services are required.
void freeInputAsyncQueue(uint64_t queue,InputFdLifetimeServices&);
void destroyInputFd(uint64_t fd,InputFdState&,InputFdLifetimeServices&);
// Only the native cold poll-registry globals are owned here. Object/type/FD and
// synchronization providers remain required and preserve their native lifetime.
class InputFdStorage {
public:
    InputFdStorage()=default;
    InputFdStorage(const InputFdStorage&)=delete;
    InputFdStorage& operator=(const InputFdStorage&)=delete;
    InputFdState state(){return {freeList_,capacity_,active_,used_,descriptors_,users_,pollFd_};}
private:
    uint64_t freeList_=0,descriptors_=0,users_=0;
    uint32_t capacity_=0,active_=0,used_=0;
    int32_t pollFd_=-1;
};
struct InputSyncState {
    int32_t &deviceFd,&fsync;
    uint64_t& currentThread;
    uint32_t& error;
};
struct InputSyncServices {
    std::function<const char*(std::string_view name)> environment;
    std::function<int64_t(const char* value,int32_t base)> parseSigned;
    std::function<int32_t(std::string_view path,uint32_t flags)> openDevice;
    std::function<void(std::string_view)> diagnostic;
    // Native syscall449, all five arguments zero. Its errno is read after the
    // real environment/strtol calls; no selected support result is supplied.
    std::function<void()> probeFutexWait;
    std::function<int32_t()> errorNumber;
    std::function<int32_t(int32_t fd,uint32_t request,const std::array<uint32_t,2>&)> ioctlEvent;
    std::function<int32_t(uint32_t signaled,uint32_t value)> allocateFsync;
    std::function<void(uint32_t index)> freeFsync;
};
int32_t inputFsyncSupported(InputSyncServices&);
int32_t inputSyncDevice(InputSyncState&,InputSyncServices&);
uint64_t createInputInProcessSync(uint32_t type,uint32_t signaled,const InputKernelObjectOps&,
                                InputSyncState&,InputKernelObjectServices&,InputSyncServices&);
void destroyInputInProcessSync(uint64_t object,const InputKernelObjectOps&,InputSyncState&,
                               InputKernelObjectServices&,InputSyncServices&);
class InputSyncStorage {
public:
    InputSyncState state(uint64_t& currentThread,uint32_t& error){return {fd_,fsync_,currentThread,error};}
private:
    // Installed linker b777c/b7778: native unopened/unchecked sentinels.
    int32_t fd_=-2,fsync_=-1;
};
}
