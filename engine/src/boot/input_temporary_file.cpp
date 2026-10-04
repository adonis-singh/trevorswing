#include "input_temporary_file.h"
#include <array>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class F,class... A>decltype(auto) call(F& function,A&&... args){
    if(!function)throw std::logic_error("input temporary file provider required");
    return function(std::forward<A>(args)...);
}
}
int32_t createInputTemporaryFile(uint64_t bytes,InputTemporaryFileState& state,InputTemporaryFileServices& services){
    auto fd=call(services.createAnonymous,"wine-mapping",uint32_t(0x10));
    if(fd!=-1){
        if(call(services.writeZero,fd,bytes)!=-1){
            call(services.truncate,fd,bytes); // Native ignores this return.
            return fd;
        }
        call(services.fileError);
        call(services.close,fd);
    }
    if(state.temporaryDirectory==-1){
        state.temporaryDirectory=state.serverDirectory;
        if(!call(services.currentDirectoryExecutable)){
            call(services.changeDirectory,state.configurationDirectory);
            if(call(services.currentDirectoryExecutable))state.temporaryDirectory=state.configurationDirectory;
            else call(services.changeDirectory,state.serverDirectory);
        }
    }else if(state.temporaryDirectory!=state.serverDirectory){
        call(services.changeDirectory,state.temporaryDirectory);
    }
    std::array<char,16> name;
    fd=call(services.makeTemporaryFile,name.data());
    if(fd==-1){
        call(services.fileError);
    }else{
        if(call(services.writeZero,fd,bytes)==-1){
            call(services.fileError);
            call(services.close,fd);
            fd=-1;
        }else{
            call(services.truncate,fd,bytes);
        }
        call(services.unlink,name.data());
    }
    if(state.temporaryDirectory!=state.serverDirectory)call(services.changeDirectory,state.serverDirectory);
    return fd;
}
}
