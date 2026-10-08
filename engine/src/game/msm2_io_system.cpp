#include "msm2_io_system.h"
#include "msm2/assets.h"
#include "tse/d3d12.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <list>
#include <map>
#include <mutex>
#include <stdexcept>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>
#include <cstdio>

namespace tse {
namespace {
[[noreturn]] void Required(const std::string& what) {throw std::logic_error("MSM2 IO system requires "+what);}
struct Event {
    bool manual,signaled;
};
struct Request {
    enum Kind {Read,Object,Signal} kind;
    void* destination;  // memory; an object read's ID3D12Resource (one reference held until it completes)
    uint32_t file;
    uint64_t offset;
    uint32_t bytes;
    uint32_t* status;
    void* event;
    uint64_t value;
    uint32_t subresource;
    bool hasBox;
    Msm2IoSystem::Box box;
};
void Check(HRESULT r,const char* what) {
    if(FAILED(r)) {char hr[16];std::snprintf(hr,sizeof hr,"%08x",unsigned(r));Required(std::string(what)+" (hr "+hr+")");}
}
// Nixxes' upload state for texture destinations (322d440's context +0x28..+0x50): the device's copy queue, one command
// list and a fence, the copy waited for on the CPU. One upload buffer, grown as needed, holds the source footprints.
struct Uploader {
    std::mutex mutex;
    ID3D12Device* device=nullptr;
    ID3D12CommandQueue* queue=nullptr;
    ID3D12CommandAllocator* allocator=nullptr;
    ID3D12GraphicsCommandList* list=nullptr;
    ID3D12Fence* fence=nullptr;
    uint64_t fenceValue=0;
    ID3D12Resource* upload=nullptr;
    uint64_t uploadBytes=0;
    uint8_t* mapped=nullptr;
    ~Uploader() {
        for(IUnknown* o:{static_cast<IUnknown*>(upload),static_cast<IUnknown*>(fence),static_cast<IUnknown*>(list),
                         static_cast<IUnknown*>(allocator),static_cast<IUnknown*>(queue),static_cast<IUnknown*>(device)})
            if(o)o->Release();
    }
    void attach(ID3D12Resource* resource) {
        ID3D12Device* d=nullptr;
        Check(resource->GetDevice(IID_ID3D12Device,reinterpret_cast<void**>(&d)),"a texture destination's device");
        if(device) {
            d->Release();
            if(d!=device)Required("texture destinations of one device");
            return;
        }
        device=d;
        D3D12_COMMAND_QUEUE_DESC qd{};qd.Type=D3D12_COMMAND_LIST_TYPE_COPY;
        Check(device->CreateCommandQueue(&qd,IID_ID3D12CommandQueue,reinterpret_cast<void**>(&queue)),"a copy queue");
        Check(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_COPY,IID_ID3D12CommandAllocator,
                                             reinterpret_cast<void**>(&allocator)),"a copy command allocator");
        Check(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_COPY,allocator,nullptr,IID_ID3D12GraphicsCommandList,
                                        reinterpret_cast<void**>(&list)),"a copy command list");
        Check(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_ID3D12Fence,reinterpret_cast<void**>(&fence)),"a copy fence");
    }
    uint8_t* staging(uint64_t bytes) {
        if(bytes<=uploadBytes)return mapped;
        if(upload)upload->Release();
        D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_UPLOAD;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;desc.Width=bytes;desc.Height=1;desc.DepthOrArraySize=1;
        desc.MipLevels=1;desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        Check(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,
                                              IID_ID3D12Resource,reinterpret_cast<void**>(&upload)),"an upload buffer");
        void* p=nullptr;
        Check(upload->Map(0,nullptr,&p),"the upload buffer's mapping");
        mapped=static_cast<uint8_t*>(p);uploadBytes=bytes;
        return mapped;
    }
    void copy(ID3D12Resource* resource,uint32_t subresource,const D3D12_PLACED_SUBRESOURCE_FOOTPRINT& layout,
              uint32_t x,uint32_t y,uint32_t z) {
        D3D12_TEXTURE_COPY_LOCATION dst{},src{};
        dst.pResource=resource;dst.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;dst.SubresourceIndex=subresource;
        src.pResource=upload;src.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;src.PlacedFootprint=layout;
        list->CopyTextureRegion(&dst,x,y,z,&src,nullptr);
    }
    void execute() {
        Check(list->Close(),"the copy list's close");
        ID3D12CommandList* lists[]={list};
        queue->ExecuteCommandLists(1,lists);
        Check(queue->Signal(fence,++fenceValue),"the copy fence's signal");
        Check(fence->SetEventOnCompletion(fenceValue,nullptr),"the copy fence's wait");
        Check(allocator->Reset(),"the copy allocator's reset");
        Check(list->Reset(allocator,nullptr),"the copy list's reset");
    }
};
// Bytes per element (BC: per 4x4 block) as 322d440's table at 322d9c8/322d9ac by DXGI format; 0 outside it.
uint32_t PackedElementBytes(DXGI_FORMAT f) {
    const uint32_t n=uint32_t(f);
    if((n>=1&&n<=4)||(n>=73&&n<=78)||(n>=82&&n<=84)||(n>=94&&n<=99))return 16;
    if(n>=5&&n<=8)return 12;
    if((n>=9&&n<=19)||n==68||n==69||(n>=70&&n<=72)||(n>=79&&n<=81)||n==102||n==103||n==108||n==109)return 8;
    if((n>=20&&n<=47)||n==67||(n>=87&&n<=93)||n==100||n==101||n==104||n==105||n==107)return 4;
    if((n>=48&&n<=59)||n==85||n==86||n==114||n==115)return 2;
    if((n>=60&&n<=66)||(n>=111&&n<=113))return 1;
    if(n==106||n==110)return 0xffffffff;
    return 0;
}
bool BlockCompressed(DXGI_FORMAT f) {const uint32_t n=uint32_t(f);return (n>=70&&n<=84)||(n>=94&&n<=99);}
}  // namespace

struct Msm2IoSystem::Impl {
    // A DSAR archive (header magic 'DSAR', block table end +c) is read in its uncompressed address space through its
    // 32-byte blocks {real offset, stored offset, real size, stored size, type}, as Nixxes' IO layer does (3229150).
    struct Block {uint64_t realOffset,storedOffset;uint32_t realBytes,storedBytes;uint8_t type,pad[7];};
    struct File {std::string path;int fd;uint64_t bytes;std::vector<Block> blocks;uint32_t references;};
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
    std::map<std::string,uint32_t> opened;  // upper-cased path -> file id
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
                if(r.status)std::atomic_ref<uint32_t>(*r.status).store(r.bytes);
                lock.lock();
            } else if(r.kind==Request::Object) {
                if(!r.file||r.file>files.size())Required("a valid file id in a read");
                const File& file=files[r.file-1];
                lock.unlock();
                object(file,r);
                static_cast<ID3D12Resource*>(r.destination)->Release();
                if(r.status)std::atomic_ref<uint32_t>(*r.status).store(r.bytes);
                lock.lock();
            } else {
                std::atomic_ref<uint64_t>(*static_cast<uint64_t*>(r.destination)).store(r.value);
                if(r.event&&win32Events)win32Events(uint64_t(uintptr_t(r.event)),true);
                else if(r.event)set(*static_cast<Event*>(r.event));
            }
        }
    }
    Queue& queue(void* handle) {return *static_cast<Queue*>(handle);}

    Uploader uploader;
    // 32284d0's texture branch: the plan (planObject) uploaded and copied on the program's device.
    void object(const File& f,const Request& r) {
        auto* resource=static_cast<ID3D12Resource*>(r.destination);
        D3D12_RESOURCE_DESC desc;
        resource->GetDesc(&desc);
        if(desc.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE1D&&desc.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D&&
           desc.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE3D)
            Required("a texture destination (dimension "+std::to_string(int(desc.Dimension))+")");
        const uint32_t subresources=desc.MipLevels*(desc.Dimension==D3D12_RESOURCE_DIMENSION_TEXTURE3D?1u:desc.DepthOrArraySize);
        if(r.subresource>=subresources)Required("a texture read's subresource inside its texture");
        std::lock_guard lock(uploader.mutex);
        uploader.attach(resource);
        auto footprints=[&](uint32_t first,uint32_t count) {
            std::vector<D3D12_PLACED_SUBRESOURCE_FOOTPRINT> l(count);std::vector<UINT> rows(count);std::vector<UINT64> rowBytes(count);
            UINT64 total;
            uploader.device->GetCopyableFootprints(&desc,first,count,0,l.data(),rows.data(),rowBytes.data(),&total);
            Msm2IoSystem::Footprints out{total,{}};
            for(uint32_t i=0;i<count;++i) {
                const D3D12_SUBRESOURCE_FOOTPRINT& fp=l[i].Footprint;
                out.subresources.push_back({l[i].Offset,uint32_t(fp.Format),fp.Width,fp.Height,fp.Depth,fp.RowPitch,rows[i],rowBytes[i]});
            }
            return out;
        };
        if(r.hasBox) {
            const Msm2IoSystem::Footprint fp=footprints(r.subresource,1).subresources[0];
            const Msm2IoSystem::Box& b=r.box;
            const uint32_t mip=r.subresource%desc.MipLevels;
            const uint32_t w=std::max<uint32_t>(1,uint32_t(desc.Width>>mip)),h=std::max<uint32_t>(1,desc.Height>>mip),
                           d=desc.Dimension==D3D12_RESOURCE_DIMENSION_TEXTURE3D?std::max<uint32_t>(1,desc.DepthOrArraySize>>mip):1;
            if(b.left||b.top||b.front||(b.right!=w&&b.right!=fp.width)||(b.bottom!=h&&b.bottom!=fp.height)||b.back!=d)
                Required("a texture region read of a whole subresource (box "+std::to_string(b.left)+","+std::to_string(b.top)+
                         ","+std::to_string(b.front)+" - "+std::to_string(b.right)+","+std::to_string(b.bottom)+","+
                         std::to_string(b.back)+", subresource "+std::to_string(w)+"x"+std::to_string(h)+"x"+std::to_string(d)+")");
        }
        const Msm2IoSystem::ObjectUpload plan=Plan(f,r.offset,r.bytes,r.subresource,r.hasBox,subresources,footprints);
        std::memcpy(uploader.staging(plan.buffer.size()),plan.buffer.data(),plan.buffer.size());
        for(size_t i=0;i<plan.copies.size();++i) {
            const Msm2IoSystem::Footprint& c=plan.copies[i];
            D3D12_PLACED_SUBRESOURCE_FOOTPRINT l{};
            l.Offset=c.offset;l.Footprint={DXGI_FORMAT(c.format),c.width,c.height,c.depth,c.rowPitch};
            uploader.copy(resource,r.subresource+uint32_t(i),l,0,0,0);
        }
        uploader.execute();
    }
    // The bytes Nixxes' worker 32284d0 leaves in the texture. A DSAR read takes the direct request (322cb40's first branch
    // -> one DirectStorage request) only when it is exactly one whole block and the subresource's footprint total
    // (GetCopyableFootprints of that one subresource) is at most the bytes; otherwise its blocks are staged and 322d440
    // uploads them. A raw file's read is always direct (322d040).
    // Direct: DSTORAGE_REQUEST_DESTINATION_TEXTURE_REGION (kind 2) / MULTIPLE_SUBRESOURCES (kind 3): the data is the
    // GetCopyableFootprints layout of the region's subresource, or of the first subresource and every later one;
    // DirectStorage copies it with CopyTextureRegion per subresource.
    // Staged: 322d440(resource, subresource, box, data, bytes): the subresource's footprint filled from tightly packed
    // rows (row pitch: width in elements or 4x4 blocks times the element bytes, slice pitch: rows times that), copied
    // whole.
    static Msm2IoSystem::ObjectUpload Plan(const File& f,uint64_t offset,uint32_t bytes,uint32_t subresource,bool region,
                                           uint32_t subresources,const Msm2IoSystem::FootprintQuery& footprints) {
        std::vector<uint8_t> data(bytes);
        Read(f,data.data(),offset,bytes);
        bool direct=true;
        if(!f.blocks.empty()) {
            auto it=std::upper_bound(f.blocks.begin(),f.blocks.end(),offset,[](uint64_t o,const Block& b) {return o<b.realOffset;});
            const Block& b=*(it-1);
            direct=footprints(subresource,1).total<=bytes&&offset==b.realOffset&&bytes==b.realBytes;
        }
        Msm2IoSystem::ObjectUpload plan;
        if(direct) {
            const Msm2IoSystem::Footprints all=footprints(subresource,region?1:subresources-subresource);
            if(all.total>bytes)Required("a direct texture read holding its subresources' footprints ("+std::to_string(all.total)+
                                        " bytes, the read "+std::to_string(bytes)+")");
            plan.buffer.assign(data.begin(),data.begin()+long(all.total));
            plan.copies=all.subresources;
            return plan;
        }
        const Msm2IoSystem::Footprints one=footprints(subresource,1);
        const Msm2IoSystem::Footprint& fp=one.subresources[0];
        const bool bc=BlockCompressed(DXGI_FORMAT(fp.format));
        const uint64_t pitch=uint64_t(bc?(fp.width+3)/4:fp.width)*PackedElementBytes(DXGI_FORMAT(fp.format));
        const uint64_t slice=uint64_t(bc?(fp.height+3)/4:fp.height)*pitch;
        if(fp.rows&&fp.depth&&(fp.depth-1)*slice+(fp.rows-1)*pitch+fp.rowBytes>data.size())
            Required("a staged texture read holding its packed rows");
        plan.buffer.assign(one.total,0);
        for(uint32_t z=0;z<fp.depth;++z)
            for(uint32_t y=0;y<fp.rows;++y)
                std::memcpy(plan.buffer.data()+fp.offset+uint64_t(z)*fp.rowPitch*fp.rows+uint64_t(y)*fp.rowPitch,
                            data.data()+z*slice+y*pitch,fp.rowBytes);
        plan.copies={fp};
        return plan;
    }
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
    // 3229910: the open files by upper-cased path with a reference count; a path already open gets its id again
    std::string key(host);
    for(char& c:key)c=char(std::toupper(uint8_t(c)));
    {
        std::lock_guard lock(impl_->mutex);
        if(const auto it=impl_->opened.find(key);it!=impl_->opened.end()) {++impl_->files[it->second-1].references;return it->second;}
    }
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
    impl_->files.push_back({host,fd,uint64_t(status.st_size),std::move(blocks),1});
    impl_->opened[key]=uint32_t(impl_->files.size());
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
Msm2IoSystem::ObjectUpload Msm2IoSystem::planObject(uint32_t file,uint64_t offset,uint32_t bytes,uint32_t subresource,
                                                    bool region,uint32_t subresources,const FootprintQuery& footprints) {
    const Impl::File* f;
    {std::lock_guard lock(impl_->mutex);if(!file||file>impl_->files.size())Required("a valid file id");f=&impl_->files[file-1];}
    return Impl::Plan(*f,offset,bytes,subresource,region,subresources,footprints);
}
uint64_t Msm2IoSystem::readObject(void* handle,void* resource,uint32_t subresource,const Box* box,uint32_t file,
                                  uint64_t offset,uint32_t bytes,uint32_t* status) {
    if(!file)Required("a nonzero file id (32281a0 reports 0x80000004)");
    static_cast<ID3D12Resource*>(resource)->AddRef();
    std::lock_guard lock(impl_->mutex);
    if(status)*status=0;
    Request r{Request::Object,resource,file,offset,bytes,status,nullptr,0,subresource,box!=nullptr,{}};
    if(box)r.box=*box;
    impl_->queue(handle).enqueued.push_back(r);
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
