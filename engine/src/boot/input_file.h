// Installed wineserver open_fd2c670/get_unix_fd2cf00; real FD/inode providers required.
#pragma once
#include "input_intl.h"

namespace tse::boot {
struct InputFileState {
    uint64_t& currentThread;
    uint32_t& error;
    const int32_t& serverDirectoryFd;
};
// Only the three fields consumed from native struct stat. The physical provider
// supplies actual dev/ino/mode; neither the CPU parent nor storage invents them.
struct InputFileStat {uint64_t device,inode;uint32_t mode;};
struct InputFileServices {
    std::function<uint64_t()> allocateFd;
    std::function<uint64_t(uint64_t)> allocateMemory;
    std::function<uint64_t(uint64_t)> allocateName; // native malloc, no automatic status write
    std::function<uint64_t(const char*)> duplicateString; // native rootless strdup
    std::function<void(uint64_t)> releaseObject,freeMemory;
    std::function<int32_t(int32_t)> changeDirectory;
    std::function<int32_t(const char*,uint32_t,uint32_t)> open;
    std::function<int32_t(const char*,uint32_t)> makeDirectory;
    std::function<int32_t(const char*,InputFileStat&)> stat;
    std::function<int32_t(int32_t,InputFileStat&)> descriptorStat;
    std::function<int32_t()> errorNumber;
    std::function<void(const char*)> reportError; // native cold perror, before status write
    std::function<void()> fileError;
    std::function<uint64_t(uint64_t root,InputUnicodeString,uint32_t& outputBytes)> duplicateNtName;
    std::function<uint64_t(uint64_t root,const char* path)> duplicateFdName;
    std::function<uint64_t(const char* path)> realPath;
    std::function<uint64_t(uint64_t device,uint64_t inode,int32_t fd)> getInode;
    std::function<uint32_t(uint64_t fd,uint32_t access,uint32_t sharing,uint32_t flags,uint32_t options)> checkSharing;
    std::function<void(int32_t,uint64_t)> truncate;
    std::function<void(int32_t,uint64_t,uint64_t,int32_t)> advise;
};
uint64_t openInputFile(const InputIntlOpenRequest&,InputFileState&,InputFileServices&);
int32_t inputFileDescriptor(uint64_t object,InputFileState&);
void setInputFileError(InputFileState&,InputFileServices&);
uint64_t duplicateInputFileNtName(uint64_t root,InputUnicodeString,uint32_t& outputBytes,
                                   InputFileState&,InputFileServices&);
uint64_t duplicateInputFileName(uint64_t root,const char* path,InputFileServices&);
struct InputFileInodeServices {
    uint64_t inodeOps=0; // actual canonical inode_ops metadata, required on allocation
    std::function<uint64_t(uint64_t device,int32_t fd)> getDevice;
    std::function<uint64_t(uint64_t ops)> allocateObject;
    std::function<void(uint64_t)> releaseObject;
    std::function<uint64_t(uint64_t)> grabObject;
};
uint64_t inputFileInode(uint64_t device,uint64_t inode,int32_t fd,InputFileInodeServices&);
struct InputFileDeviceState {std::array<std::array<uint64_t,2>,7>& hashes;};
class InputFileDeviceStorage {
public:
    InputFileDeviceState state(){return {hashes_};}
private:
    alignas(16)std::array<std::array<uint64_t,2>,7> hashes_{}; // native device_hash b8280 BSS
};
struct InputFileDeviceServices {
    uint64_t deviceOps=0; // actual canonical file device metadata
    std::function<uint64_t(uint64_t)> allocateObject,grabObject;
    // Complete physical fstatfs contract: return-1 skips the unwritten type.
    std::function<int32_t(int32_t fd,int64_t& type)> fileSystemType;
};
uint64_t inputFileDevice(uint64_t device,int32_t fd,InputFileDeviceState&,InputFileDeviceServices&);
}
