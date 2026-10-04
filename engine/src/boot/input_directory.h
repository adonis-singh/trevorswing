// Installed GE-Proton11-3 wineserver req28500/open32560/name3d770/root27f60.
#pragma once
#include "input_desktop.h"

namespace tse::boot {
struct InputDirectoryState {
    InputDesktopState& handles;
    uint64_t& rootDirectory; // actual init_directories27f80 result, never a seeded tree
    int32_t& recursion;
    uint64_t directoryOps;
};
struct InputDirectoryServices {
    InputDesktopServices& handles;
    InputObjectServices& objects;
    // Actual ops+70, including live name advancement, refs/error and symlinks.
    std::function<uint64_t(uint64_t lookup,uint64_t object,InputUnicodeString* name,
                           uint32_t attributes,uint64_t root)> lookupName;
};
uint64_t inputRootDirectory(InputDirectoryState&);
uint64_t lookupInputNamedObject(uint64_t root,const InputUnicodeString&,uint32_t attributes,
                                InputUnicodeString* remaining,InputDirectoryState&,InputDirectoryServices&);
uint64_t openInputNamedObject(uint64_t root,uint64_t ops,const InputUnicodeString&,uint32_t attributes,
                              InputDirectoryState&,InputDirectoryServices&);
uint32_t openInputObject(uint64_t process,uint32_t rootHandle,uint32_t access,uint64_t ops,
                         const InputUnicodeString&,uint32_t attributes,InputDirectoryState&,InputDirectoryServices&);
void openInputDirectory(uint64_t request,uint64_t reply,InputDirectoryState&,InputDirectoryServices&);
class InputDirectoryStorage {
public:
    InputDirectoryState state(InputDesktopState& handles,uint64_t directoryOps){return {handles,root_,recursion_,directoryOps};}
    uint64_t& typesDirectory(){return typesDirectory_;} // native cold b8208, written by27f80
private:
    uint64_t root_=0;
    uint64_t typesDirectory_=0;
    int32_t recursion_=0;
};
}
