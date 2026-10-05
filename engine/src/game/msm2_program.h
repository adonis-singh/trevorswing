// The MSM2 program: Spider-Man2.exe's translated code (msm2/lifted.h) on the Win32 platform (engine/src/msm2) in an
// MSM2 process. start() runs the module from its entry point on the calling thread (the process's first thread):
// the CRT startup and static initializers, WinMain 372ef0 and its NxApp runner 322dfa0 through the application's
// startup phases, until the runner enters the application's run loop (vf17 373cf0). There the program parks on its
// own host stack and start() returns: the Game owns the frame loop and calls module functions (call()) on the module
// stack below the parked frames. finish() returns from the run loop and lets the program end.
#pragma once
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>

namespace tse {
class Msm2Process;
class Msm2Win32;
class PlatformSync;
struct Win32Registry;
struct NativeXInputServices;
class Msm2Program {
public:
    // gameDir: the install (the module's directory); the program's own C: drive is driveRoot/drive_c.
    // gamepads: the platform's gamepad boundary (xinput1_4.dll), borrowed for the program's lifetime.
    Msm2Program(Msm2Process&,PlatformSync&,Win32Registry&,NativeXInputServices& gamepads,const std::string& gameDir,
                const std::string& driveRoot,const std::u16string& arguments=u"");
    ~Msm2Program();
    Msm2Program(const Msm2Program&)=delete;
    Msm2Program& operator=(const Msm2Program&)=delete;
    void start();
    // The run loop's return value, then the rest of the runner, WinMain and the CRT's exit; the program's exit code.
    uint32_t finish();
    // Calls the module function at rva on the calling (attached) thread: rcx, rdx, r8, r9 then stack arguments;
    // returns rax.
    uint64_t call(uint32_t rva,std::initializer_list<uint64_t> args={});
    Msm2Win32& win32();
    uint64_t moduleBase() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}  // namespace tse
