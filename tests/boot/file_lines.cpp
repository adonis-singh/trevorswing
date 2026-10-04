// Original4f92a0 with canonical103bd0/1037e0: file-device callbacks are controlled required services.
#include "boot.h"
#include "../../engine/tests/gta_dump.h"
#include "../math/site.h"
#include <array>
#include <random>
#include <stdexcept>

namespace {
template<class T> uint64_t address(T& object) { return reinterpret_cast<uint64_t>(&object); }
template<class T> T read(uint64_t pointer) { T value; std::memcpy(&value,reinterpret_cast<void*>(pointer),sizeof value);return value; }
template<class T> void write(uint64_t pointer,T value) { std::memcpy(reinterpret_cast<void*>(pointer),&value,sizeof value); }
struct Event { uint64_t kind,a,b,c;bool operator==(const Event&)const=default; };
struct Fixture {
    alignas(16) std::array<uint8_t,64> file,device;
    alignas(16) std::array<uint8_t,512> buffer,data,output;
    uint32_t position=0,size=0,reads=0,errorAt=0,shortLimit=0;
    int32_t flushResult=0;
};
Fixture fixture;
std::vector<Event> events;
uint64_t readCalls=0,sizeCalls=0,writeCalls=0,flushCalls=0,traceCalls=0,failures=0,eofCalls=0;
void deviceArguments(uint64_t device,uint64_t handle) {
    if(device!=address(fixture.device)||handle!=0x18273645)std::abort();
}
__attribute__((ms_abi)) uint64_t deviceRead(uint64_t device,uint64_t handle,uint64_t destination,uint64_t length) {
    deviceArguments(device,handle);++readCalls;++fixture.reads;
    if(length>fixture.data.size()||fixture.position>fixture.data.size())std::abort();
    events.push_back({0,handle,length,fixture.position});
    if(fixture.errorAt&&fixture.reads==fixture.errorAt){++failures;return 0xffffffff;}
    auto count=std::min<uint64_t>(length,fixture.size-fixture.position);
    if(fixture.shortLimit)count=std::min<uint64_t>(count,fixture.shortLimit);
    if(!count)++eofCalls;
    std::memcpy(reinterpret_cast<void*>(destination),fixture.data.data()+fixture.position,count);
    fixture.position+=count;return count;
}
__attribute__((ms_abi)) uint64_t deviceSize(uint64_t device,uint64_t handle) {
    deviceArguments(device,handle);events.push_back({1,handle,fixture.size,0});++sizeCalls;return fixture.size;
}
__attribute__((ms_abi)) uint64_t deviceWrite(uint64_t device,uint64_t handle,uint64_t source,uint64_t length) {
    deviceArguments(device,handle);events.push_back({2,handle,length,fixture.position});++writeCalls;
    if(length>fixture.data.size()-fixture.position)std::abort();
    std::memcpy(fixture.data.data()+fixture.position,reinterpret_cast<void*>(source),length);
    fixture.position+=length;fixture.size=std::max(fixture.size,fixture.position);return length;
}
__attribute__((ms_abi)) uint64_t deviceFlush(uint64_t device,uint64_t handle) {
    deviceArguments(device,handle);events.push_back({3,handle,uint32_t(fixture.flushResult),0});++flushCalls;
    return uint32_t(fixture.flushResult);
}
__attribute__((ms_abi)) uint64_t traceRead(uint64_t handle,uint64_t length) {
    if(handle!=0x18273645)std::abort();events.push_back({4,handle,length,0});++traceCalls;return 0x71928;
}
struct LeafPatch {
    uint64_t pointer;std::array<uint8_t,14> bytes;
    LeafPatch(uint64_t target,uint64_t leaf):pointer(target) {
        std::memcpy(bytes.data(),reinterpret_cast<void*>(target),bytes.size());
        std::array<uint8_t,14> jump{0xff,0x25,0,0,0,0};std::memcpy(jump.data()+6,&leaf,8);
        std::memcpy(reinterpret_cast<void*>(target),jump.data(),jump.size());
    }
    ~LeafPatch(){std::memcpy(reinterpret_cast<void*>(pointer),bytes.data(),bytes.size());}
};
}

int main(int argc,char** argv)try {
    if(argc!=2)return 2;
    gd::load_images(argv[1]);const auto& image=gd::g_exe;
    // Refill uses the real imported UCRT memcpy and the existing translated native CRT thunk.
    const std::array<uint32_t,5> tokens{0x570f700,0x570f720,0x570f740,0x570f760,0x570f780};
    const std::array<uint64_t,5> leaves{address(deviceRead),address(deviceSize),address(deviceWrite),address(deviceFlush),address(traceRead)};
    std::vector<LeafPatch> patches;patches.reserve(tokens.size());uint64_t serviceCalls=0;
    for(unsigned k=0;k<tokens.size();++k) {
        patches.emplace_back(image.va(tokens[k]),leaves[k]);
        tse::boot::setExternalCallback(image.va(tokens[k]),[&,k](auto& registers) {
            site::Ctx input{},output{};
            std::memcpy(input.xmm,registers.xmm.data(),sizeof input.xmm);
            std::memcpy(input.gpr,registers.gpr.data(),sizeof input.gpr);
            const auto entry=input.gpr[site::RSP],continuation=read<uint64_t>(entry);
            if((entry&15)!=8)std::abort();
            site::Patch returned(continuation);
            // Execute only the controlled device leaf, retaining its actual ABI spills/volatile outputs.
            site::run(image.va(tokens[k]),input,output);
            if(output.gpr[site::RSP]!=entry+8)std::abort();output.gpr[site::RSP]-=8;
            std::memcpy(registers.xmm.data(),output.xmm,sizeof output.xmm);
            std::memcpy(registers.gpr.data(),output.gpr,sizeof output.gpr);++serviceCalls;
        });
    }
    std::array<uint64_t,0x130/8> table{};
    table[0x30/8]=image.va(tokens[0]);table[0x70/8]=image.va(tokens[1]);
    table[0x128/8]=image.va(tokens[2]);table[0x80/8]=image.va(tokens[3]);
    alignas(16)std::array<uint8_t,16384> stack;
    const auto rsp=address(stack)+stack.size()-512+8,returned=image.va(0x570f6e0);
    site::Patch finish(returned);events.reserve(2048);
    std::mt19937_64 random(0x4f92a0);uint64_t roots=0,checks=0,aliases=0,empty=0,negative=0;
    for(uint32_t root:{0x4f92a0u,0x103bd0u,0x1037e0u})for(unsigned trial=0;trial<3000;++trial) {
        for(auto& b:fixture.file)b=uint8_t(random());for(auto& b:fixture.device)b=uint8_t(random());
        for(auto& b:fixture.buffer)b=uint8_t(random());for(auto& b:fixture.output)b=uint8_t(random());
        for(unsigned k=0;k<fixture.data.size();++k) {
            // Repeated empty lines, CRLF, CR without LF, NUL, high bytes, and unterminated last records.
            const auto choice=random()%24;
            fixture.data[k]=choice==0?0:choice==1?13:choice==2?10:uint8_t(32+random()%224);
        }
        fixture.size=trial%257;fixture.reads=0;fixture.errorAt=trial%9?0:1+trial%4;
        fixture.shortLimit=trial%5?0:1+trial%8;fixture.flushResult=trial%13?0:-1;
        const unsigned capacity=std::array<unsigned,6>{1,2,4,16,64,128}[trial%6];
        const unsigned base=fixture.size?trial%(fixture.size+1):0;
        unsigned buffered=std::min<unsigned>(capacity,fixture.size-base),position=buffered?trial%(buffered+1):0;
        std::memcpy(fixture.buffer.data(),fixture.data.data()+base,buffered);
        fixture.position=base+buffered;
        // Exercise pending buffered writes before the first read, including a negative flush return.
        if(trial%17==0){buffered=0;position=1+trial%8;fixture.position=base;}
        write(address(fixture.file),address(fixture.device));write(address(fixture.device),address(table));
        write(address(fixture.file)+8,uint64_t(0x18273645));write(address(fixture.file)+0x10,address(fixture.buffer));
        write(address(fixture.file)+0x18,uint64_t(base));write(address(fixture.file)+0x20,uint32_t(position));
        write(address(fixture.file)+0x24,uint32_t(buffered));write(address(fixture.file)+0x28,uint32_t(capacity));
        write(image.va(0x2bc4d48),trial&1?image.va(tokens[4]):uint64_t(0));
        for(unsigned retained=0;retained<6;++retained) {
            for(auto& b:stack)b=uint8_t(random());write(rsp,returned);
            site::Ctx input{},expected{};
            for(auto& reg:input.gpr)reg=random();for(auto& x:input.xmm)for(auto& lane:x)write(address(lane),uint32_t(random()));
            input.gpr[site::RSP]=rsp;
            uint64_t output=address(fixture.output);
            const uint32_t length=1+(trial+retained)%96;
            if(root!=0x1037e0&&trial%23==1&&read<uint32_t>(address(fixture.file)+0x24)>=length+2) {
                output=address(fixture.buffer)+read<uint32_t>(address(fixture.file)+0x20);++aliases;
            }
            if(root==0x4f92a0) {
                input.gpr[site::RCX]=address(fixture.file);input.gpr[site::RDX]=output;
                input.gpr[site::R8]=trial%19==0?uint32_t(0xffffffff):length;
            }else if(root==0x103bd0) {
                input.gpr[site::RCX]=output;input.gpr[site::RDX]=length;input.gpr[site::R8]=address(fixture.file);
            }else {
                input.gpr[site::RCX]=address(fixture.file);input.gpr[site::RDX]=output;input.gpr[site::R8]=length;
            }
            const auto before=fixture;const auto beforeStack=stack;events.clear();
            site::run(image.va(root),input,expected);expected.gpr[site::RSP]-=8;
            const auto wanted=fixture;const auto wantedStack=stack;const auto wantedEvents=events;
            fixture=before;stack=beforeStack;events.clear();
            tse::boot::CallbackRegisters actual;
            std::memcpy(actual.xmm.data(),input.xmm,sizeof input.xmm);std::memcpy(actual.gpr.data(),input.gpr,sizeof input.gpr);
            tse::boot::runCallback(rsp,image.va(root),actual);++roots;checks+=9;
            const bool sameCpu=!std::memcmp(actual.xmm.data(),expected.xmm,sizeof expected.xmm)&&!std::memcmp(actual.gpr.data(),expected.gpr,sizeof expected.gpr);
            const bool sameState=fixture.file==wanted.file&&fixture.device==wanted.device&&fixture.buffer==wanted.buffer&&fixture.data==wanted.data&&fixture.output==wanted.output&&
                fixture.position==wanted.position&&fixture.size==wanted.size&&fixture.reads==wanted.reads;
            if(!sameCpu||!sameState||stack!=wantedStack||events!=wantedEvents) {
                std::fprintf(stderr,"file%x trial%u retained%u CPU%d state%d stack%d order%d\n",root,trial,retained,sameCpu,sameState,stack==wantedStack,events==wantedEvents);
                for(unsigned reg=0;reg<16;++reg)if(actual.gpr[reg]!=expected.gpr[reg])std::fprintf(stderr,"g%u actual%llx native%llx\n",reg,(unsigned long long)actual.gpr[reg],(unsigned long long)expected.gpr[reg]);
                for(unsigned b=0;b<stack.size();++b)if(stack[b]!=wantedStack[b]){std::fprintf(stderr,"stack%u actual%x native%x\n",b,stack[b],wantedStack[b]);break;}
                return 1;
            }
            empty+=uint32_t(actual.gpr[site::RAX])==0;negative+=uint32_t(actual.gpr[site::RAX])==0xffffffff;
        }
    }
    for(auto token:tokens)tse::boot::setExternalCallback(image.va(token),{});
    std::printf("file lines:%llu retained original roots/%llu wholeCPU-stack-file-buffer-data-output-device-order checks/0; %llu aliases/%llu zero/%llu negative; required device services %llu read/%llu size/%llu write/%llu flush/%llu trace (both sides), %llu EOF/%llu failures; %llu runtime leaf calls\n",
        (unsigned long long)roots,(unsigned long long)checks,(unsigned long long)aliases,(unsigned long long)empty,(unsigned long long)negative,
        (unsigned long long)readCalls,(unsigned long long)sizeCalls,(unsigned long long)writeCalls,(unsigned long long)flushCalls,(unsigned long long)traceCalls,
        (unsigned long long)eofCalls,(unsigned long long)failures,(unsigned long long)serviceCalls);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"file lines:%s\n",error.what());return 1;}
