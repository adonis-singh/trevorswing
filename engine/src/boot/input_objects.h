// Installed GE-Proton11-3 wineserver object3d500/3d670/3d690 and shared38520..388a0.
#pragma once
#include <array>
#include <cstdint>
#include <functional>

namespace tse::boot {
struct InputObjectState {
    std::array<uint64_t,2>& objects; // native object_list, cold head points to itself
    uint64_t& currentThread;
    uint32_t& error;
};
struct InputObjectServices {
    std::function<uint64_t(uint64_t bytes)> allocate;
    std::function<void(uint64_t)> free;
    std::function<void(uint64_t object)> freeKernelObjects,unlinkNamedObject;
    // Dispatch the actual native ops+a0 identity, not a substitute destructor.
    std::function<void(uint64_t destructor,uint64_t object)> destroy;
};
uint64_t allocateInputObject(uint64_t ops,InputObjectState&,InputObjectServices&);
uint64_t allocateInputMemory(uint64_t bytes,InputObjectState&,InputObjectServices&);
uint64_t grabInputObject(uint64_t object);
void releaseInputObject(uint64_t object,InputObjectServices&);

struct InputSharedState {
    std::array<uint64_t,2>& blocks;
    std::array<uint64_t,2>& freeBlocks;
    uint64_t& nextId;
    uint64_t& mapping; // actual session_mapping; size+48 and fd-object+58
    uint64_t pageMask; // actual host page size minus one
};
struct InputSharedServices {
    std::function<int32_t(uint64_t fdObject)> unixFd;
    std::function<int64_t(int32_t fd,uint64_t offset)> writeZero;
    std::function<int32_t(int32_t fd,uint64_t bytes)> truncate;
    std::function<uint64_t(uint64_t bytes)> allocateMemory; // native mem_alloc (55 fill)
    std::function<void(uint64_t)> freeMemory;
    // Native mmap(NULL,length,READ|WRITE,SHARED,fd,offset). Returns UINT64_MAX on failure.
    std::function<uint64_t(int32_t fd,uint64_t offset,uint64_t bytes)> map;
    std::function<void()> fileError;
};
uint64_t allocateInputShared(uint64_t bytes,InputSharedState&,InputSharedServices&);
void freeInputShared(uint64_t shared,InputSharedState&);
std::array<uint64_t,2> inputSharedLocator(uint64_t shared);

// Own only native cold list/counter globals. Actual ops/type metadata, process,
// thread, mapping object, backing file and destructor providers remain required.
class InputObjectStorage {
public:
    InputObjectStorage();
    InputObjectStorage(const InputObjectStorage&)=delete;
    InputObjectStorage& operator=(const InputObjectStorage&)=delete;
    InputObjectState objects(uint64_t& currentThread,uint32_t& error);
    InputSharedState shared(uint64_t& mapping,uint64_t pageMask);
private:
    std::array<uint64_t,2> objects_,blocks_,freeBlocks_;
    uint64_t nextId_=0;
};
}
