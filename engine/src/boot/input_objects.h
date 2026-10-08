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

struct InputObjectCleanupServices {
    // Actual native ops+90/+80 identities and their live providers.
    std::function<uint64_t(uint64_t getter,uint64_t object)> kernelList;
    std::function<void(uint64_t unlink,uint64_t object,uint64_t name)> unlinkName;
    uint64_t irpOps=0; // actual irp_call_ops; required only for a nonempty kernel list
    std::function<uint64_t(uint64_t ops)> allocateObject;
    std::function<void(uint64_t manager,uint64_t irp,uint64_t completion)> queueIrp;
    std::function<void(uint64_t)> releaseObject,freeMemory;
    std::function<void(uint64_t tree,uint64_t node)> removeTree;
};
// Native26a10/3d9e0, reusing25370 no_kernel_obj_list and3d060 default unlink.
void freeInputKernelObjects(uint64_t object,InputObjectCleanupServices&);
void unlinkInputNamedObject(uint64_t object,InputObjectCleanupServices&);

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

struct InputSessionMappingServices {
    std::function<uint64_t(uint64_t root,uint64_t ops,uint64_t name,uint32_t attributes,
                           uint64_t descriptor)> namedObject;
    std::function<int32_t(uint64_t bytes)> temporaryFile;
    std::function<uint64_t(uint64_t fdOps,int32_t fd,uint64_t user,uint32_t options)> anonymousFd;
    std::function<void(uint64_t fd)> allowFdCaching;
    std::function<void(uint64_t)> releaseObject;
};
// Native38430 fixes SEC_COMMIT/filehandle0/access3, then37920's exact temporary
// mapping path. Root/name/security and the FD ops are real required identities.
uint64_t createInputSessionMapping(uint64_t root,uint64_t name,uint32_t attributes,uint64_t descriptor,
                                    uint64_t pageMask,uint64_t mappingOps,uint64_t mappingFdOps,
                                    InputObjectState&,InputSessionMappingServices&);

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
enum class InputObjectKind {Process,Thread,Window,Desktop,Mapping,EventSync,Fd,HandleTable,InProcessSync,AtomTable,WinStation,Token,Directory,ObjectType,FileInode,FileDevice};
// Native linker definitions. Code fields hold source identities for the required
// typed dispatcher; they are never callable host pointers. Type counters are live.
class InputObjectTypes {
public:
    InputObjectTypes();
    InputObjectTypes(const InputObjectTypes&)=delete;
    InputObjectTypes& operator=(const InputObjectTypes&)=delete;
    uint64_t ops(InputObjectKind);
    std::array<uint64_t,22> namedTypes(); // native b3720, borrowing canonical live type counters
private:
    std::array<std::array<uint64_t,21>,16> ops_;
    alignas(8) std::array<std::array<uint32_t,14>,23> types_;
};
}
