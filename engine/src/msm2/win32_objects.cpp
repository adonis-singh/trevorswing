// Kernel objects of the MSM2 program platform: one lock and one condition for every wait, as simple and exact as
// Windows' semantics need (auto-reset events and semaphores are consumed by the wait that sees them signaled).
#include "win32.h"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stdexcept>
#include <unistd.h>
#include <unordered_map>

namespace tse {
struct Win32Objects::Impl {
    std::mutex mutex;
    std::condition_variable changed;
    std::unordered_map<uint64_t,std::shared_ptr<Object>> objects;
    std::unordered_map<std::u16string,std::weak_ptr<Object>> named;
    uint64_t next=0x100;
    bool ready(Object& o,uint32_t thread) {
        switch(o.kind) {
        case Object::Kind::Event: case Object::Kind::Thread: return o.signaled;
        case Object::Kind::Semaphore: return o.count>0;
        case Object::Kind::Mutex: return o.recursion==0||o.owner==thread;
        default: return true;
        }
    }
    void consume(Object& o,uint32_t thread) {
        if(o.kind==Object::Kind::Event&&!o.manual)o.signaled=false;
        else if(o.kind==Object::Kind::Semaphore)--o.count;
        else if(o.kind==Object::Kind::Mutex) {o.owner=thread;++o.recursion;}
    }
};
Win32Objects::Win32Objects():impl_(std::make_unique<Impl>()) {}
Win32Objects::~Win32Objects()=default;
uint64_t Win32Objects::add(Object o) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    const uint64_t h=impl_->next;impl_->next+=4;
    impl_->objects.emplace(h,std::make_shared<Object>(std::move(o)));
    return h;
}
uint64_t Win32Objects::addNamed(const std::u16string& name,Object o,bool& existed) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    std::shared_ptr<Object> object=impl_->named[name].lock();
    existed=object!=nullptr;
    if(existed&&object->kind!=o.kind)throw std::runtime_error("MSM2 program: a named object of another kind");
    if(!existed) {object=std::make_shared<Object>(std::move(o));impl_->named[name]=object;}
    const uint64_t h=impl_->next;impl_->next+=4;
    impl_->objects.emplace(h,std::move(object));
    return h;
}
std::shared_ptr<Win32Objects::Object> Win32Objects::get(uint64_t h) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto it=impl_->objects.find(h);
    return it==impl_->objects.end()?nullptr:it->second;
}
uint64_t Win32Objects::duplicate(uint64_t h) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto it=impl_->objects.find(h);
    if(it==impl_->objects.end())return 0;
    const uint64_t d=impl_->next;impl_->next+=4;
    impl_->objects.emplace(d,it->second);
    return d;
}
bool Win32Objects::close(uint64_t h) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto it=impl_->objects.find(h);
    if(it==impl_->objects.end())return false;
    if(it->second->kind==Object::Kind::File&&it->second->fd>=0&&it->second.use_count()==1)::close(it->second->fd);
    impl_->objects.erase(it);
    return true;
}
void Win32Objects::set(uint64_t h) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto it=impl_->objects.find(h);
    if(it!=impl_->objects.end())it->second->signaled=true;
    impl_->changed.notify_all();
}
void Win32Objects::reset(uint64_t h) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto it=impl_->objects.find(h);
    if(it!=impl_->objects.end())it->second->signaled=false;
}
bool Win32Objects::release(uint64_t h,int64_t count,int64_t* previous) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto it=impl_->objects.find(h);
    if(it==impl_->objects.end()||it->second->kind!=Object::Kind::Semaphore)return false;
    Object& o=*it->second;
    if(count<=0||o.count+count>o.maximum)return false;
    if(previous)*previous=o.count;
    o.count+=count;
    impl_->changed.notify_all();
    return true;
}
bool Win32Objects::releaseMutex(uint64_t h,uint32_t thread) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto it=impl_->objects.find(h);
    if(it==impl_->objects.end()||it->second->kind!=Object::Kind::Mutex)return false;
    Object& o=*it->second;
    if(o.recursion==0||o.owner!=thread)return false;
    if(--o.recursion==0)o.owner=0;
    impl_->changed.notify_all();
    return true;
}
uint32_t Win32Objects::wait(const uint64_t* handles,uint32_t count,bool all,uint32_t ms,uint32_t thread) {
    std::unique_lock<std::mutex> lock(impl_->mutex);
    std::vector<std::shared_ptr<Object>> objects;
    for(uint32_t i=0;i<count;++i) {
        auto it=impl_->objects.find(handles[i]);
        if(it==impl_->objects.end())return 0xffffffff;
        objects.push_back(it->second);
    }
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);
    for(;;) {
        if(all) {
            bool every=true;
            for(auto& o:objects)every=every&&impl_->ready(*o,thread);
            if(every) {for(auto& o:objects)impl_->consume(*o,thread);return 0;}
        } else {
            for(uint32_t i=0;i<count;++i)if(impl_->ready(*objects[i],thread)) {impl_->consume(*objects[i],thread);return i;}
        }
        if(ms==0)return 0x102;
        if(ms==0xffffffff)impl_->changed.wait(lock);
        else if(impl_->changed.wait_until(lock,deadline)==std::cv_status::timeout) {
            // one last look, as the timeout and a signal may race
            if(all) {
                bool every=true;for(auto& o:objects)every=every&&impl_->ready(*o,thread);
                if(every) {for(auto& o:objects)impl_->consume(*o,thread);return 0;}
            } else for(uint32_t i=0;i<count;++i)if(impl_->ready(*objects[i],thread)) {impl_->consume(*objects[i],thread);return i;}
            return 0x102;
        }
    }
}
void Win32Objects::threadExited(uint64_t h,uint32_t code) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto it=impl_->objects.find(h);
    if(it!=impl_->objects.end()) {it->second->signaled=true;it->second->exitCode=code;}
    impl_->changed.notify_all();
}
void Win32Objects::resume(uint64_t h) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    auto it=impl_->objects.find(h);
    if(it!=impl_->objects.end())it->second->suspended=false;
    impl_->changed.notify_all();
}
void Win32Objects::waitResumed(uint64_t h) {
    std::unique_lock<std::mutex> lock(impl_->mutex);
    auto it=impl_->objects.find(h);
    if(it==impl_->objects.end())return;
    auto o=it->second;
    impl_->changed.wait(lock,[&]{return !o->suspended;});
}
}  // namespace tse
