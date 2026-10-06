// Nixxes' DirectStorage layer under the program: its API stubs 3226570..3226720 (the only entries into
// 32264a0..322a260; each stub is a jmp to its body) are hooks answered by the platform's IO system (Msm2IoSystem),
// the boundary decided on 2026-10-05 (docs/log/claude-standalone.md 18:20: DSAR archives read through their block
// table, the DSAR sweep's 0 differences). Handles: the system is the IO system, a queue its queue, a file its id;
// events are the program's Win32 events.
#include "win32.h"
#include "../game/msm2_io_system.h"
#include "tse/d3d12_msabi.h"
#include <cstring>
#include <sys/stat.h>
#include <stdexcept>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
std::u16string Utf16(const char* s) {
    std::u16string out;
    for(;*s;++s) {
        if(uint8_t(*s)>=0x80)Stop("a non-ASCII DirectStorage path");
        out+=char16_t(*s);
    }
    return out;
}
}  // namespace

void RegisterNxStorage(Msm2Win32& w,Msm2IoSystem& io) {
    io.useWin32Events([&w](uint64_t handle,bool set) {if(set)w.objects().set(handle);else w.objects().reset(handle);});
    const uint64_t base=w.moduleBase();
    w.setHook(0x3226570,[&io](Win32Call& c){c.ret(uint64_t(uintptr_t(&io)));});  // 32278e0: the system
    // 32266e0(system, callback, enable, context) -> 32264a0: the failure callback c1dd698, its context c1dd6a0 and
    // enable byte c1dd6a8, read by the layer's own failure reports (this IO system stops on a failure instead).
    w.setHook(0x32266e0,[base](Win32Call& c){
        Wr<uint64_t>(base+0xc1dd698,c.arg(1));Wr<uint64_t>(base+0xc1dd6a0,c.arg(3));Wr<uint8_t>(base+0xc1dd6a8,uint8_t(c.arg(2)));});
    // 3226580(system, {u32 capacity, u32 staging bytes, char* name}) -> 3227a00: a queue
    w.setHook(0x3226580,[&io](Win32Call& c){
        if(c.arg(0)!=uint64_t(uintptr_t(&io)))Stop("a DirectStorage queue of another system");
        const uint64_t d=c.arg(1);
        c.ret(uint64_t(uintptr_t(io.createQueue(Rd<uint32_t>(d),Rd<uint32_t>(d+4),reinterpret_cast<const char*>(Rd<uint64_t>(d+8))))));});
    // 3226630(system, UTF-8 Windows path) -> 32298c0: a file id, 0 on failure
    w.setHook(0x3226630,[&io,&w](Win32Call& c){
        c.ret(io.openFile(w.hostPath(Utf16(reinterpret_cast<const char*>(c.arg(1)))).c_str()));});
    w.setHook(0x32265e0,[&io](Win32Call& c){c.ret(io.fileBytes(uint32_t(c.arg(1))));});  // 3228460(system, file)
    // 32265a0(queue, destination, file, offset, bytes, status*, kind) -> 3228070
    w.setHook(0x32265a0,[&io](Win32Call& c){
        c.ret(io.readMemory(reinterpret_cast<void*>(c.arg(0)),reinterpret_cast<void*>(c.arg(1)),uint32_t(c.arg(2)),
                            uint32_t(c.arg(3)),uint32_t(c.arg(4)),reinterpret_cast<uint32_t*>(c.arg(5)),uint8_t(c.arg(6))));});
    // 32265b0(queue, resource, subresource, box, file, offset, bytes, status) -> 3228310 = 32281a0 (kind 2) and
    // 32265c0(queue, resource, first subresource, file, offset, bytes, status) -> 3228320 (kind 3, no box): the
    // program's texture (a D3D12 passthrough object) is the implementation's resource underneath.
    w.setHook(0x32265b0,[&io](Win32Call& c){
        const auto* box=reinterpret_cast<const Msm2IoSystem::Box*>(c.arg(3));
        if(!box)Stop("a kind 2 object read without a box");
        c.ret(io.readObject(reinterpret_cast<void*>(c.arg(0)),d3d12::MsAbiUnwrap(reinterpret_cast<void*>(c.arg(1))),
                            uint32_t(c.arg(2)),box,uint32_t(c.arg(4)),c.arg(5),uint32_t(c.arg(6)),
                            reinterpret_cast<uint32_t*>(c.arg(7))));});
    w.setHook(0x32265c0,[&io](Win32Call& c){
        c.ret(io.readObject(reinterpret_cast<void*>(c.arg(0)),d3d12::MsAbiUnwrap(reinterpret_cast<void*>(c.arg(1))),
                            uint32_t(c.arg(2)),nullptr,uint32_t(c.arg(3)),c.arg(4),uint32_t(c.arg(5)),
                            reinterpret_cast<uint32_t*>(c.arg(6))));});
    // 32265d0(queue, event, destination, value) -> 3228360
    w.setHook(0x32265d0,[&io](Win32Call& c){
        c.ret(io.signal(reinterpret_cast<void*>(c.arg(0)),reinterpret_cast<void*>(c.arg(1)),reinterpret_cast<void*>(c.arg(2)),c.arg(3)));});
    w.setHook(0x3226710,[&io](Win32Call& c){io.submit(reinterpret_cast<void*>(c.arg(0)));});  // 322a1a0(queue)
    // 3226590(path, bool* ssd, bool* nvme, char* name, name size) -> 3227c40: the install's storage device through
    // its volume (GetVolumePathNameW, GetVolumeNameForVolumeMountPointW, CreateFileW) and three
    // IOCTL_STORAGE_QUERY_PROPERTY queries. Under Wine the volume is mountmgr's, whose query_property answers with
    // constants: seek penalty FALSE ("Faking StorageDeviceSeekPenaltyProperty data" -> SSD), the trim property
    // unsupported, StorageDeviceProperty with BusType SCSI (not NVMe) and no product id (the name stays empty). The
    // shipped log: "Detected device at 'X:\Games\MSM2', name '', SSD: Yes, NVMe: No".
    w.setHook(0x3226590,[&w](Win32Call& c){
        const uint64_t path=c.arg(0),ssd=c.arg(1),nvme=c.arg(2),name=c.arg(3);
        std::u16string p;for(uint64_t q=path;Rd<char16_t>(q);q+=2)p+=Rd<char16_t>(q);
        struct stat st;
        if(stat(w.hostPath(p).c_str(),&st))Stop("the storage device of a missing path");
        if(name)Wr<char>(name,0);
        Wr<uint8_t>(ssd,1);
        if(nvme)Wr<uint8_t>(nvme,0);  // SSD and bus type SCSI: not NVMe
        c.ret(1);});
    // 3226610(D3D12 device) -> 32288b0: the DirectStorage runtime's start (dstorage.dll's factory, its queues and
    // completion waits). The runtime is this boundary's IO system, already running; its state is read only through
    // the hooked entries. "DirectStorage initialization succeeded", as the shipped log.
    w.setHook(0x3226610,[](Win32Call& c){c.ret(1);});
    // 3226720(device) -> 322a260 runs as is: GPU decompression support from the program's D3D12 device
    // (CheckFeatureSupport SHADER_MODEL >= 6.0 and OPTIONS1.Int64ShaderOps), answered by the D3D12 provider.
    // Not reached yet: each stops with its name.
    struct Open {uint32_t rva;const char* what;};
    static constexpr Open kOpen[]={
        {0x3226650,"3226650 -> 3229ed0 (loose read)"},{0x3226660,"3226660 -> 322a0a0"},{0x3226670,"3226670 (release)"}};
    for(const Open& o:kOpen)w.setHook(o.rva,[what=std::string(o.what)](Win32Call&){Stop("the DirectStorage layer's "+what);});
}
}  // namespace tse
