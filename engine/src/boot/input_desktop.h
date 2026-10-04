// Installed GE-Proton11-3 wineserver kernel handles31630..32068/Desktop87a30..88c60.
#pragma once
#include "input_classes.h"

namespace tse::boot {
struct InputDesktopState {
    InputObjectState objects;
    uint64_t& globalHandleTable;
    const int64_t& currentTime;
};
struct InputDesktopOps {uint64_t desktop,winstation;};
struct InputDesktopServices {
    std::function<uint64_t(uint64_t thread)> impersonationToken;
    // Dispatch the actual object ops+50 identity with native object/access args.
    std::function<uint32_t(uint64_t callback,uint64_t object,uint32_t access)> mapAccess;
    std::function<int32_t(uint64_t token,uint64_t object,uint32_t& access)> checkAccess;
    std::function<uint64_t(uint64_t old,uint64_t bytes)> reallocate;
    std::function<uint64_t(uint64_t root,uint64_t ops,const InputUnicodeString& name,
                           uint32_t attributes,uint64_t descriptor)> namedObject;
    std::function<uint64_t(uint64_t bytes)> allocateShared;
    std::function<void(uint64_t)> releaseObject,removeTimeout;
    std::function<void(uint64_t desktop,uint64_t thread,int32_t delta)> hookCount;
    std::function<void(uint64_t process,int32_t enabled)> rawInputProcess;
    std::function<void(uint32_t nativeLine)> assertion; // must not return
};
uint64_t inputKernelHandle(uint64_t table,uint32_t handle,const InputDesktopState&);
uint64_t inputKernelObject(uint64_t process,uint32_t handle,uint32_t access,uint64_t ops,
                            InputDesktopState&,InputDesktopServices&);
uint32_t allocateInputHandleEntry(uint64_t process,uint64_t object,uint32_t access,uint32_t attributes,
                                  InputDesktopState&,InputDesktopServices&);
uint32_t allocateInputHandle(uint64_t process,uint64_t object,uint32_t access,uint32_t attributes,
                             InputDesktopState&,InputDesktopServices&);
uint64_t inputDesktopObject(uint64_t process,uint32_t handle,uint32_t access,const InputDesktopOps&,
                             InputDesktopState&,InputDesktopServices&);
uint64_t inputThreadDesktop(uint64_t thread,uint32_t access,const InputDesktopOps&,
                             InputDesktopState&,InputDesktopServices&);
void addInputDesktopThread(uint64_t desktop,uint64_t thread,InputDesktopServices&);
void setInputThreadDefaultDesktop(uint64_t thread,uint64_t desktop,uint32_t handle,InputDesktopServices&);
void setInputProcessDefaultDesktop(uint64_t process,uint64_t desktop,uint32_t handle,InputDesktopServices&);
int32_t setInputDesktop(uint64_t station,uint64_t desktop,InputDesktopState&,InputDesktopServices&);
// Native request/reply bytes and current thread+17c/+1b8 are actual input.
// Kernel handles, WinStation/names/security/shared storage/clock are required
// producers; the user-window handle bank and captured headers are not inputs.
void createInputDesktop(uint64_t request,uint64_t reply,const InputDesktopOps&,
                        InputDesktopState&,InputDesktopServices&);
}
