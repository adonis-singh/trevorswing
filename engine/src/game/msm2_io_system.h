// The platform IO layer under MSM2's StreamingFileSystem: the DirectStorage system/queues/files the shipped game
// drives through 3226xxx, and the Win32 events its FileSystem threads wait on. Requests run in submission order on
// one host thread per queue; a signal publishes its value (and sets its event) after every earlier request on
// that queue completed, as a DirectStorage fence does.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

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
