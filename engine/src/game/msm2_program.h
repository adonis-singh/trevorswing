// The MSM2 program: Spider-Man2.exe's translated code (msm2/lifted.h) on the Win32 platform (engine/src/msm2) in an
// MSM2 process. start() runs the module from its entry point on the calling thread (the process's first thread):
// the CRT startup and static initializers, WinMain 372ef0 and its NxApp runner 322dfa0 through the application's
// pre-init (vf0 373c80) and graphics PreInit (vf24 3743e0) phases, until the runner calls the engine-init phase (vf1
// 373cb0). There the program parks on its own host stack and start() returns: the Game runs the engine-init
// subsystems it needs itself (Msm2EngineInit), owns the frame loop and calls module functions (call()) on the module
// stack below the parked frames. The program never resumes: its teardown (the runner's, WinMain's, the CRT's atexit
// destructors) includes the online services' shutdown, out of scope with them; the process ends with it parked.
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
    // Calls the module function at rva on the calling (attached) thread: rcx, rdx, r8, r9 then stack arguments;
    // returns rax.
    uint64_t call(uint32_t rva,std::initializer_list<uint64_t> args={});
    // The same with floating-point arguments (xmm[i]: argument i's low 64 bits in xmm i); *xmm0: the callee's xmm0.
    uint64_t call(uint32_t rva,std::initializer_list<uint64_t> args,const uint64_t (&xmm)[4],uint64_t* xmm0);
    // Caller-frame memory for a call's arguments that live on the caller's stack (0xc0 bytes, 16-aligned): above the
    // call's argument area, below the parked frames; valid while the program is parked.
    uint64_t callerFrame() const;
    // The application object the engine-init phase was called on (vf1's rcx).
    uint64_t application() const;
    Msm2Win32& win32();
    uint64_t moduleBase() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}  // namespace tse
