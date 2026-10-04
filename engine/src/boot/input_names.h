// Installed GE-Proton11-3 wineserver create_named_object3e210/cold1745e.
#pragma once
#include "input_directory.h"

namespace tse::boot {
struct InputNamedObjectServices {
    // Native3dbe0; previous descriptor and the current process token are live.
    std::function<uint64_t(uint64_t descriptor,uint64_t previous,uint32_t mask,uint64_t token)> setSecurity;
    // Dispatch the actual new object's ops+78 identity; preserve its raw int result.
    std::function<int32_t(uint64_t callback,uint64_t object,uint64_t name,uint64_t directory)> linkName;
};
uint64_t createInputNamedObject(uint64_t root,uint64_t ops,const InputUnicodeString* name,
                               uint32_t attributes,uint64_t descriptor,InputDirectoryState&,
                               InputDirectoryServices&,InputNamedObjectServices&);
}
