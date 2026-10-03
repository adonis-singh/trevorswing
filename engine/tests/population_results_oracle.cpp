// Native f03640 unchanged on live pool/bitmap fixtures. Intelligence/velocity services and CRT atan2 are explicit.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "../../tests/math/pe.h"
#include "../src/core/lifted/runtime.h"
#include "tse/world_process.h"

extern "C" {
uint64_t resultsTarget=0,resultsRsp=0,resultsHostRsp=0;
void __attribute__((ms_abi)) resultsRoot();
void __attribute__((ms_abi)) resultsCall();
uint64_t __attribute__((ms_abi)) resultsBody(uint64_t,uint64_t);
}
asm(".text\n"
    "resultsRoot:\n mov %rsp,resultsHostRsp(%rip)\n mov resultsRsp(%rip),%rsp\n"
    " lea resultsDone(%rip),%rax\n mov %rax,(%rsp)\n jmp *resultsTarget(%rip)\n"
    "resultsDone:\n mov resultsHostRsp(%rip),%rsp\n ret\n"
    "resultsCall:\n mov %rsp,%rdx\n jmp resultsBody\n");
namespace {
uint64_t base;
struct Event {uint64_t target,a,depth,after;bool operator==(const Event&) const=default;};
struct alignas(16) Heap {
    std::array<uint64_t,0x390/8> vtable{};
    std::array<std::array<uint8_t,0x40>,2> managers{};
    std::array<uint64_t,64> slots{};
    std::array<uint32_t,1> bitmap{};
    uint64_t wrapper{};
    alignas(16) std::array<std::array<uint8_t,0xc30>,32> vehicles{};
    alignas(16) std::array<uint8_t,48*32> results{};
};
struct Services:tse::traffic::ControlServices {
    std::vector<Event> events;Heap* heap=nullptr;unsigned scenario=0,velocityCalls=0,intelligenceCalls=0;
    uint64_t call(uint64_t rsp,uint64_t target,uint64_t a=0,uint64_t=0,uint64_t=0,uint64_t=0,uint32_t=0) override {
        const auto after=rd<uint64_t>(rsp)-base;
        events.push_back({target,a,resultsRsp-rsp,after});
        if(events.size()==1) {
            if(scenario&1)heap->wrapper=(uint64_t)heap->managers[1].data();
            if(scenario&2)heap->bitmap[0]^=0x5a5a5a5a;
            if(scenario&4)heap->vehicles[0][0x98b]^=0x20;
        }
        if(after==0xf037f1) {++velocityCalls;return a+0xba0;}
        if(after==0xf03745) {++intelligenceCalls;return uint64_t(0x123456789abc0000)+(a+scenario)%3;}
        std::exit(3);
    }
};
Services* active;
struct Span {uint32_t rva;std::vector<uint8_t> before,after;};
float __attribute__((ms_abi)) nativeAtan2(float y,float x) {return crtAtan2f(y,x);}
}
extern "C" uint64_t __attribute__((ms_abi)) resultsBody(uint64_t a,uint64_t rsp) {
    const auto after=rd<uint64_t>(rsp)-base;
    return active->call(rsp,after==0xf03745?base+0xf69bd0:(uint64_t)&resultsCall,a);
}
uint64_t G(uint64_t rva) {return base+rva;}
uint64_t liftCode(uint64_t p) {return p-base;}
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    const auto image=pe::map(argv[1]);base=image.base;resultsTarget=G(0xf03640);
    auto* code=(uint8_t*)G(0xf69bd0);code[0]=0x48;code[1]=0xb8;
    wr<uint64_t>((uint64_t)code+2,(uint64_t)&resultsCall);code[10]=0xff;code[11]=0xe0;
    wr<uint64_t>(G(0x5122644),(uint64_t)&nativeAtan2);
    alignas(16) static std::array<uint8_t,1<<16> stack{};resultsRsp=(uint64_t)stack.data()+stack.size()-0x108;
    std::vector<Span> spans;
    for(auto [r,n]:std::array<std::pair<uint32_t,unsigned>,2>{{{0x439d750,0x230},{0x435f240,8}}})
        spans.push_back({r,std::vector<uint8_t>(n),std::vector<uint8_t>(n)});
    std::mt19937_64 rng(0xf03640f69bd0ull);uint64_t checks=0,bad=0,velocity=0,intelligence=0,empty=0;
    static Heap heap;static std::array<uint8_t,sizeof(Heap)> before{},nativeHeap{};
    for(unsigned trial=0;trial<10000;++trial) {
        simd::setcsr(trial&1?0x9fc0:0x1f80);
        heap={};std::memset(heap.results.data(),0xa5,heap.results.size());
        for(auto& s:spans) {for(auto& b:s.before)b=uint8_t(rng());std::memcpy((void*)G(s.rva),s.before.data(),s.before.size());}
        heap.vtable[0x388/8]=(uint64_t)&resultsCall;heap.wrapper=(uint64_t)heap.managers[0].data();
        const auto count=trial%33;empty+=count==0;
        heap.bitmap[0]=trial%5?uint32_t(rng()):0xffffffff;
        for(unsigned i=0;i<2;++i) {
            const auto manager=(uint64_t)heap.managers[i].data();
            wr<uint64_t>(manager+8,(uint64_t)heap.slots.data());wr<uint32_t>(manager+0x10,i?count/2:count);
            wr<uint64_t>(manager+0x20,16);wr<uint64_t>(manager+0x38,(uint64_t)heap.bitmap.data());
        }
        wr<uint64_t>(G(0x435f240),(uint64_t)&heap.wrapper);wr<uint64_t>(G(0x439d960),(uint64_t)heap.results.data());
        for(unsigned i=0;i<32;++i) {
            const auto v=(uint64_t)heap.vehicles[i].data();heap.slots[2*i]=(trial+i)%13?v:0;
            wr<uint64_t>(v,(uint64_t)heap.vtable.data());wr<uint64_t>(v+0x20,v);
            wr<uint16_t>(v+0x6c,uint16_t(rng()));wr<uint64_t>(v+0xc10,0x10000+i*16);
            wr<uint8_t>(v+0x98b,(trial+i)%11?0:0x20);wr<uint32_t>(v+0xc28,(trial+i)%16);
            wr<uint8_t>(v+0x969,(trial+i)%7?0:0x80);wr<uint16_t>(v+0xda,uint16_t((trial+i)%16));
            wr<uint16_t>(v+0xd8,uint16_t((trial+i)%8));wr<uint8_t>(v+0x984,uint8_t(rng()));
            for(unsigned off:{0x64,0x74,0x90,0x94,0x98,0x9c,0xb40,0xb44,0xb48,0xb4c})
                wr<float>(v+off,float(int32_t(rng()%2000)-1000)*0.125f);
            constexpr uint32_t values[]={0,0x80000000,1,0x3f000000,0x3f800000,0x40000000,0x7f800000,0x7fc12345};
            wr<uint32_t>(v+0xba0,values[(trial+i)%8]);wr<uint32_t>(v+0xba4,values[(trial/8+i)%8]);
        }
        for(auto& s:spans)std::memcpy(s.before.data(),(void*)G(s.rva),s.before.size());
        std::memcpy(before.data(),&heap,sizeof heap);
        Services native;native.heap=&heap;native.scenario=trial;active=&native;resultsRoot();
        std::memcpy(nativeHeap.data(),&heap,sizeof heap);
        for(auto& s:spans) {std::memcpy(s.after.data(),(void*)G(s.rva),s.after.size());std::memcpy((void*)G(s.rva),s.before.data(),s.before.size());}
        std::memcpy(&heap,before.data(),sizeof heap);
        Services port;port.heap=&heap;port.scenario=trial;tse::traffic::PopulationResults(resultsRsp,port);
        bool equal=native.events==port.events && !std::memcmp(nativeHeap.data(),&heap,sizeof heap);checks+=2;
        for(const auto& s:spans) {equal&=!std::memcmp(s.after.data(),(void*)G(s.rva),s.after.size());++checks;}
        velocity+=native.velocityCalls;intelligence+=native.intelligenceCalls;
        if(!equal && bad++<5)std::printf("case%u native%zu port%zu differ\n",trial,native.events.size(),port.events.size());
    }
    simd::setcsr(0x1f80);
    std::printf("population-results10000 cases/%llu velocity/%llu intelligence/%llu checks/%llu mismatches;empty%llu: %s\n",
        (unsigned long long)velocity,(unsigned long long)intelligence,(unsigned long long)checks,(unsigned long long)bad,
        (unsigned long long)empty,bad?"FAIL":"PASS");return bad?1:0;
}
