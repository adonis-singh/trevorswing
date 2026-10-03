// Native COM lifecycle: d3d_probe --queues, GE-Proton11-3/vkd3d, 2026-10-03.
// Upload bytes come from the CPU fixture; completion and readback use the real device.
#include "boot.h"
#include "host.h"
#include "tse/render_device.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
using namespace tse;
using namespace tse::boot::host;
namespace {
unsigned checks=0,byteChecks=0;
void check(bool ok){++checks;if(!ok)throw std::runtime_error("command contract "+std::to_string(checks));}
template<class T>void put(uint64_t p,T value){std::memcpy(reinterpret_cast<void*>(p),&value,sizeof value);}
uint64_t read64(uint64_t p){uint64_t value;std::memcpy(&value,reinterpret_cast<void*>(p),8);return value;}
constexpr uint8_t factoryIid[]={0xed,0x6e,0x96,0xa4,0xdb,0x76,0xda,0x44,0x84,0xc1,0xee,0x9a,0x7a,0xfb,0x20,0xa8};
constexpr uint8_t adapterIid[]={0xd1,0x99,0x8d,0x3c,0xbf,0x4f,0x81,0x41,0xa8,0x2c,0xaf,0x66,0xbf,0x7b,0xd2,0x4e};
constexpr uint8_t deviceIid[]={0xf1,0x19,0x98,0x18,0xb6,0x1d,0x57,0x4b,0xbe,0x54,0x18,0x21,0x33,0x9b,0x85,0xf7};
constexpr uint8_t queueIid[]={0xa6,0x70,0xc8,0x0e,0x7e,0x5d,0x22,0x4c,0x8c,0xfc,0x5b,0xaa,0xe0,0x76,0x16,0xed};
constexpr uint8_t fenceIid[]={0xcf,0x3d,0x75,0x0a,0xd8,0xc4,0x91,0x4b,0xad,0xf6,0xbe,0x5a,0x60,0xd9,0x5a,0x76};
constexpr uint8_t allocatorIid[]={0x0f,0x5b,0x02,0x61,0x54,0xaf,0x23,0x48,0xb4,0xd1,0x66,0x74,0x89,0x65,0x57,0xfb};
constexpr uint8_t listIid[]={0xd9,0x69,0xe8,0x5b,0x28,0x37,0x5a,0x4e,0xb0,0x5d,0x60,0x64,0x65,0x14,0x51,0x70};
constexpr uint8_t resourceIid[]={0xbe,0x42,0x64,0x69,0x2e,0xa7,0x59,0x40,0xbc,0x79,0x5b,0x5c,0x98,0x04,0x0f,0xad};
struct Counter:timer::TimerHost {uint64_t counter()override{return 0;}};
struct Output {uint64_t before=0x12345678,value=0x12345678,after=0x87654321;};
void guards(const Output& out){check(out.before==0x12345678&&out.after==0x87654321);}
}
int main(int argc,char** argv)try {
    if(argc!=2)return 2;
    Counter counter;init(argv[1],"",counter,10000000);
    GraphicsDevice owner;const auto renderDevice=owner.handle();
    boot::setBufferFactory([&](const auto& heap,uint32_t flags,const auto& desc,uint32_t state){
        return createGpuBuffer(renderDevice,heap,flags,desc,state);
    });
    boot::setCommandFactories([&](const auto& desc){return createGpuQueue(renderDevice,desc);},
        [&](uint32_t type){return createGpuCommandList(renderDevice,type);},
        [&](uint64_t initial,uint32_t flags){return createGpuFence(renderDevice,initial,flags);});
    alignas(16)std::array<uint8_t,4096> stack{};
    const uint64_t rsp=reinterpret_cast<uint64_t>(stack.data())+stack.size()-256+8;
    auto invoke=[&](uint64_t object,unsigned slot,uint64_t a=0,uint64_t b=0,uint64_t c=0){
        const auto before=stack;
        auto result=boot::runCallback(rsp,read64(read64(object)+slot),object,a,b,c);
        check(stack==before);check(hostGetLastError()==0xdeadbeef);return result;
    };
    auto dxgi=hostLoadLibraryA(reinterpret_cast<uint64_t>("dxgi.dll"));
    auto d3d=hostLoadLibraryA(reinterpret_cast<uint64_t>("d3d12.dll"));
    uint64_t factory=0,adapter=0,device=0;
    check(!hostCreateDxgiFactory2(hostGetProcAddress(dxgi,reinterpret_cast<uint64_t>("CreateDXGIFactory2")),
        0,reinterpret_cast<uint64_t>(factoryIid),reinterpret_cast<uint64_t>(&factory)));
    put(rsp+0x20,reinterpret_cast<uint64_t>(&adapter));
    check(!hostEnumAdapterByGpuPreference(factory,0,2,reinterpret_cast<uint64_t>(adapterIid),rsp));
    check(!hostD3d12CreateDevice(hostGetProcAddress(d3d,reinterpret_cast<uint64_t>("D3D12CreateDevice")),
        adapter,0xc000,reinterpret_cast<uint64_t>(deviceIid),reinterpret_cast<uint64_t>(&device)));
    for(const uint32_t type:{0u,2u}) {
        hostSetLastError(0xdeadbeef);
        GpuQueueDescription description{type,0,0,1};Output out;
        check(!invoke(device,0x40,reinterpret_cast<uint64_t>(&description),reinterpret_cast<uint64_t>(queueIid),reinterpret_cast<uint64_t>(&out.value)));
        guards(out);const uint64_t queue=out.value;
        put(rsp+0x28,reinterpret_cast<uint64_t>(&out.value));
        check(!invoke(device,0x120,0,0,reinterpret_cast<uint64_t>(fenceIid)));
        guards(out);const uint64_t fence=out.value;
        check(!invoke(device,0x48,type,reinterpret_cast<uint64_t>(allocatorIid),reinterpret_cast<uint64_t>(&out.value)));
        guards(out);const uint64_t allocator=out.value;
        put(rsp+0x28,uint64_t(0));put(rsp+0x30,reinterpret_cast<uint64_t>(listIid));
        put(rsp+0x38,reinterpret_cast<uint64_t>(&out.value));
        check(!invoke(device,0x60,1,type,allocator));guards(out);const uint64_t list=out.value;
        for(const auto object:{queue,fence,allocator,list}) {
            check(!invoke(object,0x38,reinterpret_cast<uint64_t>(deviceIid),reinterpret_cast<uint64_t>(&out.value)));
            guards(out);check(out.value==device);check(invoke(device,16)==5);
            check(invoke(object,8)==2);check(invoke(object,16)==1);
        }
        check(invoke(allocator,0x40)==0x80004005);check(invoke(list,0x50,allocator)==0x80004005);
        check(!invoke(list,0x48));check(invoke(list,0x48)==0x80004005);
        check(!invoke(allocator,0x40));check(!invoke(list,0x50,allocator));check(!invoke(list,0x48));
        const auto event=hostCreateEvent(0,0,0);
        check(!invoke(fence,0x48,0,event));check(!hostWaitForSingleObject(event,0));
        check(hostWaitForSingleObject(event,0)==258);check(invoke(fence,0x40)==0);
        check(!invoke(fence,0x48,1,event));check(hostWaitForSingleObject(event,0)==258);
        // A future GPU value must remain unsignalled; timed guest waits still expire.
        check(hostWaitForSingleObject(event,1)==258);
        invoke(queue,0x50,1,reinterpret_cast<uint64_t>(&list));check(!invoke(queue,0x70,fence,1));
        check(!hostWaitForSingleObject(event,0xffffffff));check(invoke(fence,0x40)==1);
        check(hostWaitForSingleObject(event,0)==258);
        std::array<uint64_t,3> resources{};
        std::array<uint8_t,56> descriptor{};
        const uint64_t desc=reinterpret_cast<uint64_t>(descriptor.data());
        put(desc,uint32_t(1));put(desc+16,uint64_t(4096));put(desc+24,uint32_t(1));
        put(desc+28,uint16_t(1));put(desc+30,uint16_t(1));put(desc+36,uint32_t(1));put(desc+44,uint32_t(1));
        for(unsigned h=0;h<3;++h) {
            const GpuHeapProperties heap{h+1,0,0,1,1};
            check(!hostCreateCommittedResource(device,reinterpret_cast<uint64_t>(&heap),0,desc,
                h==1?0xac3:h==2?0x400:0,0,reinterpret_cast<uint64_t>(resourceIid),reinterpret_cast<uint64_t>(&resources[h])));
        }
        for(unsigned frame=0;frame<32;++frame) {
            check(!invoke(allocator,0x40));check(!invoke(list,0x50,allocator));
            uint64_t mapped=0;check(!invoke(resources[1],0x40,0,0,reinterpret_cast<uint64_t>(&mapped)));
            std::array<uint8_t,4096> expected{};
            for(unsigned i=0;i<expected.size();++i)expected[i]=uint8_t(i*47+frame*31+type);
            std::memcpy(reinterpret_cast<void*>(mapped),expected.data(),expected.size());invoke(resources[1],0x48);
            std::array<uint8_t,32> barrier{};const uint64_t record=reinterpret_cast<uint64_t>(barrier.data());
            put(record+8,resources[0]);put(record+16,uint32_t(0xffffffff));
            put(record+20,uint32_t(frame?0x800:0));put(record+24,uint32_t(0x400));
            invoke(list,0xd0,1,record);
            auto copy=[&](uint64_t dst,uint64_t offset,uint64_t src,uint64_t srcOffset,uint64_t bytes){
                put(rsp+0x28,srcOffset);put(rsp+0x30,bytes);invoke(list,0x78,dst,offset,src);
            };
            copy(resources[0],0,resources[1],0,4096);
            const uint64_t offset=frame%7+1,length=31+frame*7;
            copy(resources[0],offset,resources[1],91+frame,length);
            std::memmove(expected.data()+offset,expected.data()+91+frame,length);
            put(record+20,uint32_t(0x400));put(record+24,uint32_t(0x800));invoke(list,0xd0,1,record);
            copy(resources[2],0,resources[0],0,4096);check(!invoke(list,0x48));
            const uint64_t value=frame+2;
            check(!invoke(fence,0x48,value,event));invoke(queue,0x50,1,reinterpret_cast<uint64_t>(&list));
            check(!invoke(queue,0x70,fence,value));check(!hostWaitForSingleObject(event,0xffffffff));
            check(invoke(fence,0x40)==value);
            check(!invoke(resources[2],0x40,0,0,reinterpret_cast<uint64_t>(&mapped)));
            const auto* actual=reinterpret_cast<const uint8_t*>(mapped);
            for(unsigned i=0;i<expected.size();++i){++byteChecks;check(actual[i]==expected[i]);}
            invoke(resources[2],0x48);
        }
        for(const auto resource:resources)check(!invoke(resource,16));
        check(!invoke(list,16));check(!invoke(allocator,16));check(!invoke(fence,16));check(!invoke(queue,16));
        check(hostComAddRef(device)==2);check(hostComRelease(device)==1);
        check(hostCloseHandle(event)==1);
    }
    check(!hostComRelease(device));check(!hostComRelease(adapter));check(!hostComRelease(factory));
    boot::setCommandFactories({},{},{});boot::setBufferFactory({});
    std::printf("boot_commands_test:2 native COM lifecycles/64 actual GPU uploads/%u byte comparisons/%u total checks/0; events, errors, stack and lifetimes PASS\n",byteChecks,checks);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"boot_commands_test:%s\n",e.what());return 1;}
