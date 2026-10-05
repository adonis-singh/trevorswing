#include "msm2_io_system.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <list>
#include <mutex>
#include <stdexcept>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace tse {
namespace {
[[noreturn]] void Required(const std::string& what) {throw std::logic_error("MSM2 IO system requires "+what);}
struct Event {
    bool manual,signaled;
};
struct Request {
    enum Kind {Read,Signal} kind;
    void* destination;
    uint32_t file,offset,bytes;
    uint32_t* status;
    void* event;
    uint64_t value;
};
}  // namespace

struct Msm2IoSystem::Impl {
    struct File {std::string path;int fd;uint64_t bytes;};
    struct Queue {
        std::string name;
        uint32_t capacity;
        std::vector<Request> enqueued;  // until submit
        std::deque<Request> submitted;
        std::thread worker;
    };
    std::mutex mutex;  // files, queues, events
    std::condition_variable work,events;
    std::vector<File> files;
    std::list<Queue> queues;
    std::list<Event> eventStorage;
    bool stopping=false;

    ~Impl() {
        {std::lock_guard lock(mutex);stopping=true;}
        work.notify_all();
        for(Queue& q:queues)if(q.worker.joinable())q.worker.join();
        for(File& f:files)::close(f.fd);
    }
    void set(Event& e) {e.signaled=true;events.notify_all();}
    void run(Queue& q) {
        std::unique_lock lock(mutex);
        for(;;) {
            work.wait(lock,[&]{return stopping||!q.submitted.empty();});
            if(q.submitted.empty())return;
            Request r=q.submitted.front();q.submitted.pop_front();
            if(r.kind==Request::Read) {
                if(!r.file||r.file>files.size())Required("a valid file id in a read");
                const int fd=files[r.file-1].fd;
                lock.unlock();
                auto* out=static_cast<uint8_t*>(r.destination);
                uint64_t done=0;
                while(done<r.bytes) {
                    const ssize_t got=::pread(fd,out+done,r.bytes-done,off_t(r.offset+done));
                    if(got<=0)Required("a complete archive read");
                    done+=uint64_t(got);
                }
                if(r.status)std::atomic_ref<uint32_t>(*r.status).store(0);
                lock.lock();
            } else {
                std::atomic_ref<uint64_t>(*static_cast<uint64_t*>(r.destination)).store(r.value);
                if(r.event)set(*static_cast<Event*>(r.event));
            }
        }
    }
    Queue& queue(void* handle) {return *static_cast<Queue*>(handle);}
};

Msm2IoSystem::Msm2IoSystem():impl_(std::make_unique<Impl>()) {}
Msm2IoSystem::~Msm2IoSystem()=default;
void* Msm2IoSystem::createQueue(uint32_t capacity,uint32_t,const char* name) {
    std::lock_guard lock(impl_->mutex);
    Impl::Queue& q=impl_->queues.emplace_back();
    q.name=name?name:"";q.capacity=capacity;
    q.worker=std::thread([this,&q]{impl_->run(q);});
    return &q;
}
uint32_t Msm2IoSystem::openFile(const char* path) {
    std::string host(path);
    for(char& c:host)if(c=='\\')c='/';
    const int fd=::open(host.c_str(),O_RDONLY|O_CLOEXEC);
    if(fd<0)return 0;
    struct stat status;
    if(::fstat(fd,&status)) {::close(fd);return 0;}
    std::lock_guard lock(impl_->mutex);
    impl_->files.push_back({host,fd,uint64_t(status.st_size)});
    return uint32_t(impl_->files.size());
}
uint64_t Msm2IoSystem::fileBytes(uint32_t file) {
    std::lock_guard lock(impl_->mutex);
    if(!file||file>impl_->files.size())return ~0ull;  // 3228460's unknown-kind answer
    return impl_->files[file-1].bytes;
}
uint64_t Msm2IoSystem::readMemory(void* handle,void* destination,uint32_t file,uint32_t offset,uint32_t bytes,
                                  uint32_t* status,uint8_t compressed) {
    if(compressed)Required("the GDeflate read path of 3228070 (flag 1)");
    if(!file)Required("a nonzero file id (3228070 reports 0x80000004)");
    std::lock_guard lock(impl_->mutex);
    if(status)*status=0;
    impl_->queue(handle).enqueued.push_back({Request::Read,destination,file,offset,bytes,status,nullptr,0});
    return 0;
}
uint64_t Msm2IoSystem::signal(void* handle,void* event,void* destination,uint64_t value) {
    std::lock_guard lock(impl_->mutex);
    if(event)static_cast<Event*>(event)->signaled=false;
    impl_->queue(handle).enqueued.push_back({Request::Signal,destination,0,0,0,nullptr,event,value});
    return 0;
}
void Msm2IoSystem::submit(void* handle) {
    {
        std::lock_guard lock(impl_->mutex);
        Impl::Queue& q=impl_->queue(handle);
        for(Request& r:q.enqueued)q.submitted.push_back(r);
        q.enqueued.clear();
    }
    impl_->work.notify_all();
}
void* Msm2IoSystem::createEvent(bool manualReset,bool initialState) {
    std::lock_guard lock(impl_->mutex);
    return &impl_->eventStorage.emplace_back(Event{manualReset,initialState});
}
void Msm2IoSystem::setEvent(void* event) {
    std::lock_guard lock(impl_->mutex);
    impl_->set(*static_cast<Event*>(event));
}
void Msm2IoSystem::resetEvent(void* event) {
    std::lock_guard lock(impl_->mutex);
    static_cast<Event*>(event)->signaled=false;
}
uint32_t Msm2IoSystem::waitAny(void* const* handles,uint32_t count,uint32_t milliseconds) {
    std::unique_lock lock(impl_->mutex);
    uint32_t index=count;
    auto ready=[&] {
        for(uint32_t i=0;i<count;++i)if(static_cast<Event*>(handles[i])->signaled) {index=i;return true;}
        return false;
    };
    if(milliseconds==0xffffffff)impl_->events.wait(lock,ready);
    else if(!impl_->events.wait_for(lock,std::chrono::milliseconds(milliseconds),ready))return 0x102;
    auto& e=*static_cast<Event*>(handles[index]);
    if(!e.manual)e.signaled=false;
    return index;
}
}  // namespace tse
