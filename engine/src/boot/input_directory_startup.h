// Installed wineserver main194b0 → init_directories27f80, create_directory27b10/namespace3db40.
#pragma once
#include "input_directory.h"
#include <span>
#include <string_view>

namespace tse::boot {
struct InputDirectoryCreationServices {
    InputObjectServices& objects;
    std::function<uint64_t(uint64_t root,uint64_t ops,const InputUnicodeString* name,
                           uint32_t attributes,uint64_t descriptor)> namedObject;
};
uint64_t createInputNamespace(uint32_t buckets,InputObjectState&,InputObjectServices&);
uint64_t createInputDirectory(uint64_t root,const InputUnicodeString* name,uint32_t attributes,
                              uint32_t buckets,uint64_t descriptor,InputDirectoryState&,InputDirectoryCreationServices&);
struct InputDirectoryStartupDefinitions {
    // Native b3720 ordered live descriptors, including aliases to existing types.
    std::array<uint64_t,22> types;
    uint64_t objectTypeOps;
    explicit InputDirectoryStartupDefinitions(InputObjectTypes&);
    InputDirectoryStartupDefinitions(std::array<uint64_t,22> actualTypes,uint64_t actualOps):types(actualTypes),objectTypeOps(actualOps){}
    const InputUnicodeString& name(uint32_t source)const;
};
struct InputDirectoryStartupState {InputDirectoryState& directory;uint64_t& typesDirectory;};
struct InputDirectoryStartupServices {
    InputDirectoryCreationServices& creation;
    // Required original device identities3c650/35a80/269b0/228d0/61640.
    std::function<uint64_t(uint64_t source,uint64_t root,const InputUnicodeString& name,
                           uint32_t attributes,uint64_t descriptor,std::string_view unixPath)> device;
    std::function<void(uint32_t)> session; // complete27b90, including zero-session policy
    std::function<uint64_t(uint64_t root,const InputUnicodeString&,uint32_t attributes,uint64_t target,uint64_t descriptor)> objectLink;
    std::function<uint64_t(uint64_t root,const InputUnicodeString&,uint32_t attributes,uint64_t descriptor)> rootLink;
    std::function<uint64_t(uint64_t root,const InputUnicodeString&,uint32_t attributes,const InputUnicodeString& target,uint64_t descriptor)> pathLink;
    std::function<uint64_t(uint64_t root,const InputUnicodeString&,uint32_t attributes,uint32_t manual,uint32_t signaled,uint64_t descriptor)> event;
    std::function<uint64_t(uint64_t root,const InputUnicodeString&,uint32_t attributes,uint64_t descriptor)> keyedEvent,userMapping,sessionMapping;
    std::function<uint64_t(uint64_t root,const InputUnicodeString&,uint64_t intlFd,uint32_t attributes,uint64_t descriptor)> fdMapping;
    std::function<void(uint64_t)> setSessionMapping,setGlobalAtoms,setUserAtoms;
    std::function<uint64_t()> createAtoms;
};
void initializeInputDirectories(uint64_t actualIntlFd,const InputDirectoryStartupDefinitions&,
                                InputDirectoryStartupState&,InputDirectoryStartupServices&);
}
