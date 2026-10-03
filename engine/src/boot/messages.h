// Win64 MSG48/new queue bits, measured by installed user32 --window-messages.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <stdexcept>

namespace tse::boot {
struct WindowMessage {
    uint64_t window;
    uint32_t message,pad;
    uint64_t wparam,lparam;
    uint32_t time;
    int32_t x,y;
    uint32_t tail;
};
static_assert(sizeof(WindowMessage)==48);
static_assert(offsetof(WindowMessage,wparam)==0x10&&offsetof(WindowMessage,time)==0x20);

// Message existence and WaitMessage readiness are distinct: Peek marks the
// existing queue old even with PM_NOREMOVE. Time/point come from the real source.
class MessageQueue {
public:
    void post(const WindowMessage& message) {messages_.push_back(message);new_=true;}
    bool hasNew() const {return new_;}
    bool empty() const {return messages_.empty();}
    const WindowMessage* front() const {return empty()?nullptr:&messages_.front();}
    bool peek(void* output,uint32_t remove) {
        if(remove>1)throw std::invalid_argument("boot: unsupported PeekMessage removal flags");
        new_=false;
        if(messages_.empty())return false;
        std::memcpy(output,&messages_.front(),sizeof(WindowMessage));
        if(remove)messages_.pop_front();
        return true;
    }
private:
    std::deque<WindowMessage> messages_;
    bool new_=false;
};
} // namespace tse::boot
