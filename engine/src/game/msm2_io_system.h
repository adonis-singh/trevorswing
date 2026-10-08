// The platform IO layer under MSM2's StreamingFileSystem: the DirectStorage system/queues/files the shipped game
// drives through 3226xxx, and the Win32 events its FileSystem threads wait on. Requests run in submission order on
// one host thread per queue; a signal publishes its value (and sets its event) after every earlier request on
// that queue completed, as a DirectStorage fence does.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace tse {
class Msm2IoSystem {
public:
    Msm2IoSystem();
    ~Msm2IoSystem();
    Msm2IoSystem(const Msm2IoSystem&)=delete;
    Msm2IoSystem& operator=(const Msm2IoSystem&)=delete;
    void* createQueue(uint32_t capacity,uint32_t stagingBytes,const char* name);
    // Native Windows paths of the user's install ('\\' separators) name host files. Returns 0 on failure.
    uint32_t openFile(const char* path);
    uint64_t fileBytes(uint32_t file);
    // kind: 3228070's request kind byte (+0x48), 0 or 1 for a memory destination. Kind 1 only makes Nixxes' worker
    // (32284d0) stage every DSAR block (322c890's r8b skips the whole-block direct decode 322af20); a raw file reads
    // the same way for both (322c6f0). The destination receives the same bytes either way.
    uint64_t readMemory(void* queue,void* destination,uint32_t file,uint32_t offset,uint32_t bytes,uint32_t* status,
                        uint8_t kind);
    // A texture destination: 32265b0 -> 3228310 (kind 2, a region of one subresource) or 32265c0 -> 3228320 (kind 3, a
    // first subresource; box null). `resource` is the implementation's ID3D12Resource (vkd3d-proton's), held until
    // the read completes. The bytes reach the texture as through Nixxes' worker (32284d0 -> 322cb40 / 322d040): one
    // whole DSAR block (or a raw file's bytes) whose subresource footprint fits as one DirectStorage request (data in
    // GetCopyableFootprints layout: kind 2 that subresource, kind 3 it and every later one), anything else staged and
    // uploaded by Nixxes' upload callback 322d440 (one subresource from tightly packed rows, the box unused).
    struct Box {uint32_t left,top,front,right,bottom,back;};
    uint64_t readObject(void* queue,void* resource,uint32_t subresource,const Box* box,uint32_t file,uint64_t offset,
                        uint32_t bytes,uint32_t* status);
    // One subresource's footprint in an upload (D3D12_PLACED_SUBRESOURCE_FOOTPRINT, its row count and row size) and
    // GetCopyableFootprints(desc, first, count, 0) of a texture; the upload an object read makes (its buffer and the
    // footprint of each subresource it copies, from the read's subresource on).
    struct Footprint {uint64_t offset;uint32_t format,width,height,depth,rowPitch,rows;uint64_t rowBytes;};
    struct Footprints {uint64_t total;std::vector<Footprint> subresources;};
    using FootprintQuery=std::function<Footprints(uint32_t first,uint32_t count)>;
    struct ObjectUpload {std::vector<uint8_t> buffer;std::vector<Footprint> copies;};
    // readObject's upload for an open file without a device (msm2_readback_check: against the shipped game's textures).
    ObjectUpload planObject(uint32_t file,uint64_t offset,uint32_t bytes,uint32_t subresource,bool region,
                            uint32_t subresources,const FootprintQuery& footprints);
    uint64_t signal(void* queue,void* event,void* destination,uint64_t value);  // resets `event` now (3228360)
    // The program's Win32 events (Msm2Win32 objects) instead of this layer's own: signal's `event` is a Win32
    // handle, reset (false) when enqueued and set (true) when the signal completes. Msm2FileSystem uses this
    // layer's events until it is retired for the translated FileSystem.
    void useWin32Events(std::function<void(uint64_t handle,bool set)>);
    void submit(void* queue);
    // Win32 auto/manual-reset events (CreateEventW/SetEvent/ResetEvent/WaitForMultipleObjects(any)).
    void* createEvent(bool manualReset,bool initialState);
    void setEvent(void* event);
    void resetEvent(void* event);
    uint32_t waitAny(void* const* events,uint32_t count,uint32_t milliseconds);  // index, or 0x102 on timeout
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}  // namespace tse
