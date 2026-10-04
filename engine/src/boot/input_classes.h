// Installed GE-Proton11-3 wineserver class registry1e1b0..1e8bd.
#pragma once
#include "input_objects.h"

namespace tse::boot {
struct InputUnicodeString {uint64_t data;uint32_t bytes;};
struct InputClassServices {
    std::function<uint64_t()> atomTable;
    std::function<uint32_t(uint64_t table,const InputUnicodeString&)> addAtom,findAtom;
    std::function<uint32_t(uint64_t table,uint32_t atom)> grabAtom;
    std::function<void(uint64_t table,uint32_t atom)> releaseAtom;
    std::function<uint64_t(uint64_t bytes)> allocateMemory,allocateShared;
    std::function<void(uint64_t)> freeMemory,freeShared;
    std::function<uint64_t(uint64_t)> grabObject;
    std::function<void(uint64_t)> releaseObject;
    std::function<std::array<uint64_t,2>(uint64_t)> sharedLocator;
};
uint64_t findInputClass(uint64_t process,uint32_t atom,uint64_t instance);
uint64_t grabInputClass(uint64_t process,uint32_t atom,uint64_t instance,int32_t& extraBytes,
                        std::array<uint8_t,16>& descriptor,InputObjectState&,InputClassServices&);
void releaseInputClass(uint64_t type);
uint32_t inputDesktopClass(uint64_t type);
uint32_t inputMessageClass(uint64_t type,InputClassServices&);
void destroyInputClass(uint64_t type,InputClassServices&);
// Native request/reply layout retained. Actual current thread supplies the
// request UTF16 bytes at+17c/+1b8 and its process owns the live class list+138.
void createInputClass(uint64_t request,uint64_t reply,InputObjectState&,InputClassServices&);
void removeInputClass(uint64_t request,uint64_t reply,InputObjectState&,InputClassServices&);
}
