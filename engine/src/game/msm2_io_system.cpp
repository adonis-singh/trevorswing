#include "msm2_io_system.h"
#include "msm2/assets.h"
#include <algorithm>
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
    // A DSAR archive (header magic 'DSAR', block table end +c) is read in its uncompressed address space through its
    // 32-byte blocks {real offset, stored offset, real size, stored size, type}, as Nixxes' IO layer does (3229150).
    struct Block {uint64_t realOffset,storedOffset;uint32_t realBytes,storedBytes;uint8_t type,pad[7];};
    struct File {std::string path;int fd;uint64_t bytes;std::vector<Block> blocks;};
    static void ReadAt(const File& f,uint8_t* out,uint64_t offset,uint64_t bytes) {
        uint64_t done=0;
        while(done<bytes) {
            const ssize_t got=::pread(f.fd,out+done,bytes-done,off_t(offset+done));
            if(got<=0)Required("a complete archive read ("+f.path+", "+std::to_string(bytes)+" bytes at "+
                               std::to_string(offset)+" of "+std::to_string(f.bytes)+")");
            done+=uint64_t(got);
        }
    }
    static void Read(const File& f,uint8_t* out,uint64_t offset,uint64_t bytes) {
        if(f.blocks.empty()) {ReadAt(f,out,offset,bytes);return;}
        auto it=std::upper_bound(f.blocks.begin(),f.blocks.end(),offset,[](uint64_t o,const Block& b) {return o<b.realOffset;});
        if(it==f.blocks.begin())Required("a DSAR read inside "+f.path+"'s blocks");
        std::vector<uint8_t> stored,real;
        for(size_t i=size_t(it-f.blocks.begin())-1;bytes;++i) {
            if(i>=f.blocks.size())Required("a DSAR read inside "+f.path+"'s blocks");
            const Block& b=f.blocks[i];
            stored.resize(b.storedBytes);real.resize(b.realBytes);
            ReadAt(f,stored.data(),b.storedOffset,b.storedBytes);
            msm2::assets::DecodeDsarBlock(b.type,stored.data(),stored.size(),real.data(),real.size());
            const uint64_t at=offset-b.realOffset,take=std::min<uint64_t>(bytes,b.realBytes-at);
            std::memcpy(out,real.data()+at,take);
            out+=take;offset+=take;bytes-=take;
        }
    }
    struct Queue {
        std::string name;
        uint32_t capacity;
        std::vector<Request> enqueued;  // until submit
        std::deque<Request> submitted;
        std::thread worker;
    };
    std::mutex mutex;  // files, queues, events
    std::condition_variable work,events;
    std::deque<File> files;  // references stay valid while readers hold them
    std::list<Queue> queues;
    std::list<Event> eventStorage;
    std::function<void(uint64_t,bool)> win32Events;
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
                const File& file=files[r.file-1];
                lock.unlock();
                Read(file,static_cast<uint8_t*>(r.destination),r.offset,r.bytes);
                if(r.status)std::atomic_ref<uint32_t>(*r.status).store(0);
                lock.lock();
            } else {
                std::atomic_ref<uint64_t>(*static_cast<uint64_t*>(r.destination)).store(r.value);
                if(r.event&&win32Events)win32Events(uint64_t(uintptr_t(r.event)),true);
                else if(r.event)set(*static_cast<Event*>(r.event));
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
    std::vector<Impl::Block> blocks;
    uint8_t head[32];
    if(status.st_size>=32&&::pread(fd,head,32,0)==32) {
        uint32_t magic,end;std::memcpy(&magic,head,4);std::memcpy(&end,head+12,4);
        if(magic==0x52415344) {
            if(end<32||(end-32)%sizeof(Impl::Block))Required("a DSAR block table in "+host);
            blocks.resize((end-32)/sizeof(Impl::Block));
            if(::pread(fd,blocks.data(),end-32,32)!=ssize_t(end-32))Required("the DSAR block table of "+host);
        }
    }
    impl_->files.push_back({host,fd,uint64_t(status.st_size),std::move(blocks)});
    return uint32_t(impl_->files.size());
}
uint64_t Msm2IoSystem::fileBytes(uint32_t file) {
    std::lock_guard lock(impl_->mutex);
    if(!file||file>impl_->files.size())return ~0ull;  // 3228460's unknown-kind answer
    return impl_->files[file-1].bytes;
}
uint64_t Msm2IoSystem::readMemory(void* handle,void* destination,uint32_t file,uint32_t offset,uint32_t bytes,
                                  uint32_t* status,uint8_t kind) {
    if(kind>1)Required("an object read (3228070 kind "+std::to_string(kind)+")");
    if(!file)Required("a nonzero file id (3228070 reports 0x80000004)");
    std::lock_guard lock(impl_->mutex);
    if(status)*status=0;
    impl_->queue(handle).enqueued.push_back({Request::Read,destination,file,offset,bytes,status,nullptr,0});
    return 0;
}
uint64_t Msm2IoSystem::signal(void* handle,void* event,void* destination,uint64_t value) {
    std::lock_guard lock(impl_->mutex);
    if(event&&impl_->win32Events)impl_->win32Events(uint64_t(uintptr_t(event)),false);
    else if(event)static_cast<Event*>(event)->signaled=false;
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
void Msm2IoSystem::useWin32Events(std::function<void(uint64_t,bool)> events) {
    std::lock_guard lock(impl_->mutex);
    impl_->win32Events=std::move(events);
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
