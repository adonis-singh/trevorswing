#include "input_platform.h"
#include <bit>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace tse::boot {
InputSyncServices inputSyncPlatformServices(PlatformFile& file,
    std::function<int32_t(uint32_t,uint32_t)> allocateFsync,
    std::function<void(uint32_t)> freeFsync){
    return {
        [](std::string_view name){return std::getenv(name.data());},
        // Installed Linux strtol is signed64; use the same width on LLP64 too.
        [](const char* value,int32_t base){return int64_t(std::strtoll(value,nullptr,base));},
        [&](std::string_view path,uint32_t flags){return file.openDevice(path.data(),flags).fd;},
        [](std::string_view message){std::fwrite(message.data(),1,message.size(),stderr);},
        [&]{file.probeFutexWait();},[&]{return file.errorNumber();},
        [&](int32_t fd,uint32_t request,const std::array<uint32_t,2>& packet){return file.ioctlEvent(fd,request,packet).fd;},
        std::move(allocateFsync),std::move(freeFsync)
    };
}
InputFdEventServices inputFdPlatformServices(PlatformFile& file){
    return {
        [&](int32_t poll,uint32_t operation,int32_t fd,const std::array<uint32_t,3>& packet){
            return int32_t(file.controlPoll(poll,std::bit_cast<int32_t>(operation),fd,packet).value);
        },[&]{return file.errorNumber();},
        [](std::string_view name){std::perror(name.data());},
        [&](int32_t fd){file.closeDescriptor(fd);}
    };
}
InputFdLifetimeServices inputFdLifetimePlatformServices(PlatformFile& file,
    std::function<void(uint64_t)> releaseObject,std::function<void(uint64_t)> freeMemory){
    InputFdLifetimeServices result;
    // Native2a3a0 ignores the DEL result and its undefined event packet.
    result.removePoll=[&](int32_t poll,int32_t fd){file.controlPoll(poll,2,fd,{});};
    result.close=[&](int32_t fd){file.closeDescriptor(fd);};
    result.releaseObject=std::move(releaseObject);result.freeMemory=std::move(freeMemory);
    return result;
}
void bindInputKernelPlatform(InputKernelObjectServices& services,PlatformFile& file){
    services.createPoll=[&](int32_t size){return file.createPoll(size).fd;};
    services.close=[&](int32_t fd){file.closeDescriptor(fd);};
}
InputTokenServices inputTokenPlatformServices(InputObjectServices objects,
    std::function<uint32_t()> userId,
    std::function<int32_t(uint64_t,uint32_t)> validDescriptor,
    std::function<int32_t(uint64_t,uint64_t,uint32_t,uint64_t)> setDescriptor){
    return {std::move(objects),std::move(userId),std::move(validDescriptor),std::move(setDescriptor),
        [](const char* path,const char* mode){return reinterpret_cast<uint64_t>(std::fopen(path,mode));},
        [](void* buffer,uint64_t size,uint64_t count,uint64_t file){
            return uint64_t(std::fread(buffer,size,count,reinterpret_cast<FILE*>(file)));
        },[](uint64_t file){return int32_t(std::fclose(reinterpret_cast<FILE*>(file)));},
        [](const char* text,char** end,int32_t base){return uint64_t(std::strtoull(text,end,base));},
        []{return int32_t(errno);},[](int32_t error){return std::strerror(error);},
        [](const char* format,const char* error){std::fprintf(stderr,format,error);}
    };
}
}
