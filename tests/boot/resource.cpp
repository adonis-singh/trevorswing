// Native contracts: engine/tools/boot/d3d_probe.c resources(), Proton11-3/vkd3d, 2026-10-03.
// Real Vulkan storage through the public backend; this is not a successful boot test.
#include "boot.h"
#include "host.h"
#include "vk.h"
#include "tse/renderer.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>
using namespace tse;
using namespace tse::boot::host;
namespace {
unsigned checks=0;
void check(bool ok){++checks;if(!ok)throw std::runtime_error("resource contract "+std::to_string(checks));}
template<class T> void put(void* p,T value){std::memcpy(p,&value,sizeof value);}
uint64_t get64(uint64_t p){uint64_t value;std::memcpy(&value,(void*)p,8);return value;}
struct Output{uint64_t before=0x12345678,ptr=0x12345678,after=0x87654321;};
void guards(const Output& o){check(o.before==0x12345678&&o.after==0x87654321&&hostGetLastError()==0xdeadbeef);}
}
int main() try {
    vk::Context context({},true);
    RenderDevice renderDevice{context.instance,context.phys,context.dev,context.queueFamily};
    boot::setBufferFactory([&](const GpuHeapProperties& h,uint32_t flags,const GpuBufferDescription& d,uint32_t state){
        return createGpuBuffer(renderDevice,h,flags,d,state);
    });
    const uint8_t fi[]={0xed,0x6e,0x96,0xa4,0xdb,0x76,0xda,0x44,0x84,0xc1,0xee,0x9a,0x7a,0xfb,0x20,0xa8};
    const uint8_t ai[]={0xd1,0x99,0x8d,0x3c,0xbf,0x4f,0x81,0x41,0xa8,0x2c,0xaf,0x66,0xbf,0x7b,0xd2,0x4e};
    const uint8_t di[]={0xf1,0x19,0x98,0x18,0xb6,0x1d,0x57,0x4b,0xbe,0x54,0x18,0x21,0x33,0x9b,0x85,0xf7};
    const uint8_t ri[]={0xbe,0x42,0x64,0x69,0x2e,0xa7,0x59,0x40,0xbc,0x79,0x5b,0x5c,0x98,0x04,0x0f,0xad};
    auto dxgi=hostLoadLibraryA((uint64_t)"dxgi.dll"),d3d=hostLoadLibraryA((uint64_t)"d3d12.dll");
    auto createFactory=hostGetProcAddress(dxgi,(uint64_t)"CreateDXGIFactory2");
    auto createDevice=hostGetProcAddress(d3d,(uint64_t)"D3D12CreateDevice");
    uint64_t factory=0,adapter=0,device=0;std::array<uint64_t,8> args{};args[4]=(uint64_t)&adapter;
    check(!hostCreateDxgiFactory2(createFactory,0,(uint64_t)fi,(uint64_t)&factory));
    check(!hostEnumAdapterByGpuPreference(factory,0,2,(uint64_t)ai,(uint64_t)args.data()));
    check(!hostD3d12CreateDevice(createDevice,adapter,0xc000,(uint64_t)di,(uint64_t)&device));
    const std::array<GpuHeapProperties,6> heaps{{{1,0,0,1,1},{2,0,0,1,1},{3,0,0,1,1},
                                               {4,1,2,1,1},{4,2,1,1,1},{4,3,1,1,1}}};
    alignas(16)std::array<uint8_t,4096> stack{};
    const uint64_t rsp=(uint64_t)stack.data()+stack.size()-256+8;
    for(unsigned h=0;h<heaps.size();++h){
        std::array<uint8_t,56> desc{};desc.fill(0xcd); // Undefined padding must not become descriptor input.
        put<uint32_t>(desc.data(),1);put<uint64_t>(desc.data()+8,0);put<uint64_t>(desc.data()+16,4096);
        put<uint32_t>(desc.data()+24,1);put<uint16_t>(desc.data()+28,1);put<uint16_t>(desc.data()+30,1);
        put<uint32_t>(desc.data()+32,0);put<uint32_t>(desc.data()+36,1);put<uint32_t>(desc.data()+40,0);
        put<uint32_t>(desc.data()+44,1);put<uint32_t>(desc.data()+48,0);
        Output out;hostSetLastError(0xdeadbeef);
        check(!hostCreateCommittedResource(device,(uint64_t)&heaps[h],0,(uint64_t)desc.data(),h==1?0xac3:h==2?0x400:0,0,(uint64_t)ri,(uint64_t)&out.ptr));
        guards(out);const uint64_t resource=out.ptr;
        check(resource&&hostResourceGpuAddress(resource)&&!(hostResourceGpuAddress(resource)&65535));
        check(hostComAddRef(device)==3);check(hostComRelease(device)==2);
        out.ptr=0;check(!hostResourceGetDevice(resource,(uint64_t)di,(uint64_t)&out.ptr));
        guards(out);check(out.ptr==device);check(hostComRelease(out.ptr)==2);
        GpuHeapProperties actual{};uint32_t flags=0xcccc;
        check(!hostResourceHeapProperties(resource,(uint64_t)&actual,(uint64_t)&flags));
        check(!std::memcmp(&actual,&heaps[h],sizeof actual)&&flags==0&&hostGetLastError()==0xdeadbeef);
        for(unsigned mode=0;mode<4;++mode){
            out.ptr=0x12345678;GpuRange range{mode==3?4097u:0u,mode==3?5000u:0u};
            const bool allowed=h!=0&&h!=3&&mode!=2;
            auto result=boot::runCallback(rsp,get64(get64(resource)+0x40),resource,
                (uint64_t(0x12345678)<<32)|(mode==2?1:0),mode?(uint64_t)&range:0,(uint64_t)&out.ptr);
            guards(out);check(result==(allowed?0:0x80070057));
            if(allowed){
                check(out.ptr&&out.ptr!=0x12345678);uint64_t second=0;
                check(!hostResourceMap(resource,0,0,(uint64_t)&second)&&second==out.ptr);
                put<uint64_t>((void*)out.ptr,0x1122334455667788ull+h);
                hostResourceUnmap(resource,0,0);hostResourceUnmap(resource,0,0);
                check(!hostResourceMap(resource,0,0,(uint64_t)&second));
                check(get64(second)==0x1122334455667788ull+h);hostResourceUnmap(resource,0,0);
            }else check(out.ptr==0x12345678);
        }
        out.ptr=0;check(!hostResourceQueryInterface(resource,(uint64_t)ri,(uint64_t)&out.ptr));
        guards(out);check(out.ptr==resource);check(hostComRelease(out.ptr)==1);
        // Public translated dispatch exercises all four Map arguments above and the COM RAX results.
        const auto vtable=get64(resource);
        check(boot::runCallback(rsp,get64(vtable+8),resource)==2);check(hostComRelease(resource)==1);
        check(boot::runCallback(rsp,get64(vtable+16),resource)==0);check(hostComAddRef(device)==2);check(hostComRelease(device)==1);
    }
    check(!hostComRelease(device));check(!hostComRelease(adapter));check(!hostComRelease(factory));
    boot::setBufferFactory({});
    std::printf("boot_resource_test:6 real GPU heaps/%u contract checks/0; native errors, LastError, guarded outputs, lifetime, nested map and contents PASS\n",checks);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"boot_resource_test: %s\n",e.what());return 1;}
