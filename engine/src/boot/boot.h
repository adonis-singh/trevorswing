// GTA's own startup in tse_game (docs/re-gta/boot.md): the steps of GTA's boot the engine runs, in GTA's order, on
// the mapped GTA image (tse::mapGtaImage), translated whole by engine/tools/boot/lift_boot.sh into boot.inc:
//   1. The CRT's C and C++ initializer tables, then WinMain and GTA's main-thread startup;
//   2. GTA's init 0x509bf0 up to its game config load: allocators, the parser, the devices (0x4f8660 -> 0x4f72f0:
//      common:/ from common.rpf in the GTA directory), the config [0x2e96fb0] from common:/data/gameconfig.xml
//      (0x1554d0; the pool sizes CPhysics reads);
//   3. CPhysics init 0x10460e0: the level [0x44696b8], the simulator [0x44696c0], the material manager [0x4ef0ab8],
//      the instance pools, the fragment, rope, glass and shape test managers.
// GTA's threads (the streamers, the shape test worker, the watchdog, 30 dependency workers) run one at a time and
// switch where GTA waits (boot/host.h). GTA's heap runs on host VirtualAlloc reservations.
// Actual window/device/resource boundaries are hosted; posted-message/lifecycle services remain required.
// CPU startup has not returned and frameStack is unusable before it does.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <vector>
#include "messages.h"
#include "process_debug.h"
#include "tse/gpu_buffer.h"
#include "tse/gpu_queue.h"
#include <string>

#include "tse/gta_timer.h"

namespace tse { class PlatformVideo; class PlatformWindow; struct NativeXInputServices; }

namespace tse::boot {

// Bind the actual renderer allocator before resource creation. The captured device must outlive all resources.
// With no service bound, resource creation fails explicitly; no CPU-only substitute is created.
using BufferFactory = std::function<std::unique_ptr<GpuBuffer>(const GpuHeapProperties&, uint32_t,
                                                              const GpuBufferDescription&, uint32_t)>;
void setBufferFactory(BufferFactory factory);
// Queue/list/fence factories share the real renderer device with BufferFactory.
// Bind together before native graphics init; retain the device through all GPU work.
using QueueFactory = std::function<std::unique_ptr<GpuQueue>(const GpuQueueDescription&)>;
using CommandListFactory = std::function<std::unique_ptr<GpuCommandList>(uint32_t)>;
using FenceFactory = std::function<std::unique_ptr<GpuFence>(uint64_t,uint32_t)>;
void setCommandFactories(QueueFactory queue, CommandListFactory list, FenceFactory fence);

// Bind borrowed video + synchronous UI executor before native window-worker services.
// Both owners must outlive boot/frame calls; empty arguments remove the binding after workers stop.
using UiInvoke = std::function<void(std::function<void()>)>;
// WM_PAINT's native black class brush is COLORREF0. The backend paints the
// actual window on UI; a missing service stops rather than validating fake paint.
// The borrowed window is valid only during the call; painting work/resources
// must complete/release before return until a retained-painter release API exists.
using WindowPaint = std::function<void(PlatformWindow&,uint32_t colorRef)>;
void setWindowServices(PlatformVideo* video, UiInvoke invoke = {}, WindowPaint paint = {});

// Bind the actual device provider before guest workers start. Imports query its
// cached raw state without pumping input or advancing game history. The borrowed
// provider must outlive every callback; remove it after workers stop. Replacing
// it during an active import fails, and an unbound import stops explicitly.
void setXInputServices(NativeXInputServices* services);

// GetThreadContext's installed KernelBase wrapper delegates all CONTEXT writes
// to NtGetContextThread. Bind the actual guest thread/context and NT-status
// mapping services before workers start; neither zero debug registers nor a
// captured PEB constitute a provider. Addresses and NTSTATUS bits stay raw.
struct ThreadContextServices {
    std::function<uint32_t(uint64_t handle, uint64_t context)> getContext;
    std::function<uint32_t(uint32_t status)> statusToError;
};
// Borrowed services must outlive imports; replacement during a call fails.
// Passing nullptr unbinds. Missing either required leaf is rejected.
void setThreadContextServices(ThreadContextServices* services);
// Required class31 kernel debug-information/object services; the same borrowed
// lifetime and active-call replacement guards as thread-context services apply.
void setProcessDebugServices(ProcessDebugServices* services);

// Required posted-message source, called only on a serialized guest turn.
// Marshal actual UI/event collection to its owner; never dispatch a guest WndProc
// from UI. Supply the actual MSG time/point and guest owner (no frame-clock guess).
// timeoutMs is bounded (0 poll, at most50 wait). Empty means no new posted event.
// Bind before workers; retain the source through parked window workers and remove
// after they stop. Sent/lifecycle callbacks remain separate from posted messages.
struct PostedMessage {uint32_t thread;WindowMessage message;};
using MessageSource=std::function<std::vector<PostedMessage>(uint32_t timeoutMs)>;
void setMessageSource(MessageSource source);

// gtaDir: the player's GTA directory, GTA's working directory (its packfiles are read there). cacheDir: the engine
// cache; its files/ holds the user folders, and gta_code.bin (lift_boot.sh) GTA's decrypted code sections
// (tse::mapGtaCode). QueryPerformanceCounter is timer.counter() and QueryPerformanceFrequency `frequency`. gs is
// core/lifted/teb.h with its own TLS block. The timer must outlive all subsequent translated frame calls.
void boot(const std::string& cacheDir, const std::string& gtaDir, timer::TimerHost& timer, uint64_t frequency);

// Retained main-thread stack after successful startup. Fails until boot() has returned.
// Frame calls run serially on the same host thread/TLS; do not overwrite live startup frames above this slot.
uint64_t frameStack();
// Caller-owned Windows CPU register file for population/physics services that consume volatile outputs.
struct alignas(16) CallbackRegisters {
    std::array<std::array<uint32_t, 4>, 16> xmm{};
    std::array<uint64_t, 16> gpr{};
};
// Required external translated workers, selected only when the boot tree has no body.
// Bind process-wide before guest jobs start; remove after they join. Duplicate binding
// and removal during an active callback fail. The callback receives native entry RSP
// in GPR4 and retains all outputs; it must not execute the mapped executable's code.
using ExternalCallback = std::function<void(CallbackRegisters&)>;
void setExternalCallback(uint64_t routine, ExternalCallback callback);
// Explicit runCallback override for vehicle command roots162d430/162d380 only.
// Their canonical translations belong to vehicle-runtime. The same duplicate/active
// lifetime guards apply; ordinary fallback bindings keep boot-body priority. This
// does not replace direct internal calls within the generated boot tree.
void setCallbackOverride(uint64_t routine, ExternalCallback callback);
// Sets GPR4 to entry RSP, runs the existing translated body and retains every resulting register.
void runCallback(uint64_t rsp, uint64_t routine, CallbackRegisters& registers);
// Guard-selected1a6db12 resumes with d90a30's existing outer frame: GPR4 is
// rootRSP-0x48 (aligned16), and the continuation restores it to rootRSP.
// Only that native continuation is supported; creates no CALL or return slot.
void runContinuation(uint64_t routine, CallbackRegisters& registers);
// Existing boot import services selected by original IAT slot RVA, never by a host function pointer.
void runImportCallback(uint64_t rsp, uint64_t slotRva, CallbackRegisters& registers);
// Dispatch the actual resolved ntdll!NtQueryInformationProcess identity through
// its portable class31 CPU boundary. RSP is normal Windows CALL entry (mod16=8),
// returnLength is the fifth argument at+28. Unknown export identities reject.
void runExportCallback(uint64_t rsp,uint64_t target,CallbackRegisters& registers);

// Dispatch translated code at the image VA with the four Windows register arguments and return RAX.
// The supplied entry RSP and current host/TLS services also support simulator submission1053e30.
// xmm supplies raw scalar bits for XMM0..2 (physics frame dt); other vector lanes start at zero.
uint64_t runCallback(uint64_t rsp, uint64_t routine, uint64_t rcx, uint64_t rdx = 0,
                     uint64_t r8 = 0, uint64_t r9 = 0, std::array<uint32_t, 3> xmm = {});

// 0x107f1b0(simulator, inst): adds a fixed instance to the level (state 2); returns its level index.
uint32_t addFixedObject(uint64_t simulator, uint64_t inst);

}  // namespace tse::boot
