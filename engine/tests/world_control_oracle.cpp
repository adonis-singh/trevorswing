// Native c50bf0 on the same guest stack as the port. Services are controlled at their explicit boundary;
// compare callback inputs/order, mutable global/heap state and all initialized local reference buffers.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <span>
#include <vector>
#include "../../tests/math/pe.h"
#include "tse/simd.h"
#include "tse/world_process.h"

extern "C" {
uint64_t controlNativeTarget=0, controlStackRsp=0, controlHostRsp=0;
void __attribute__((ms_abi)) controlNativeRoot();
void __attribute__((ms_abi)) controlNativeCall();
uint64_t __attribute__((ms_abi)) controlNativeBody(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint32_t);
}
asm(".text\n"
    "controlNativeRoot:\n mov %rsp,controlHostRsp(%rip)\n mov controlStackRsp(%rip),%rsp\n"
    " lea controlNativeDone(%rip),%rax\n mov %rax,(%rsp)\n jmp *controlNativeTarget(%rip)\n"
    "controlNativeDone:\n mov controlHostRsp(%rip),%rsp\n ret\n"
    "controlNativeCall:\n mov %rsp,%r10\n sub $0x38,%rsp\n mov %r10,0x20(%rsp)\n"
    " movd %xmm0,%eax\n mov %eax,0x28(%rsp)\n call controlNativeBody\n add $0x38,%rsp\n ret\n");

namespace {
uint64_t base;
template<class T> T rd(uint64_t p) {T v;std::memcpy(&v,(void*)p,sizeof v);return v;}
template<class T> void wr(uint64_t p,T v) {std::memcpy((void*)p,&v,sizeof v);}
struct Site {uint32_t after,target;};
constexpr Site sites[]={
    {0xc50c37,0xc7fa50},{0xc50c4b,0x15ccbe0},{0xc50c69,0x15de6b0},{0xc50c75,0xfed690},
    {0xc50c81,0xfed690},{0xc50c86,0x15cb280},{0xc50c92,0xfed690},{0xc50cbc,0xc7fd50},
    {0xc50cc1,0x1167f50},{0xc50cc6,0xd4a3e0},{0xc50ccb,0xc7fad0},{0xc50cdc,0x18d0},
    {0xc50d02,0x18d0},{0xc50d23,0x15ccbe0},{0xc50d41,0x15de6b0},{0xc50d4d,0xfed690},
    {0xc50d59,0xfed690},{0xc50d5e,0xc801c0},{0xc50d63,0xd5f640},{0xc50d73,0xd7bb70},
    {0xc50e0d,0x117f8f0},{0xc50e12,0x1b485a0},{0xc50e17,0xeb9130},{0xc50e2c,0xfed690},
    {0xc50e38,0x17c6950},{0xc50e45,0xfed690},{0xc50e4d,0xc7fbf0},{0xc50e52,0xf7a350},
    {0xc50e57,0xeb91e0},{0xc50e71,0x1a0f2a0},{0xc50e76,0x1a5bb20},{0xc50e7b,0x18c9940},
    {0xc50e80,0x1761f40},{0xc50e85,0x10aef90},{0xc50e8a,0x15cb280},{0xc50e96,0xfed690},
    {0xc50eac,0x1178bc0},{0xc50eb6,0x117f8f0},{0xc50efa,0xc4b5a0},{0xc50f2f,0xfed410},
    {0xc50f3d,0x1eb1e80},{0xc50f66,0x1f90},{0xc50f6b,0x1049720},{0xc50f80,0x275c00},
    {0xc50f9e,0x1003730},{0xc50fa6,0x1ef6480},{0xc50fc6,0xf03510},{0xc50fcb,0x1d93a50},
    {0xc50fd9,0x13bf4f0},{0xc50fde,0xd64e40},{0xc50ffa,0xc807f0},{0xc51030,0x1168aa0},
    {0xc5104b,0xc81690},{0xc510b9,0xc808d0},{0xc510be,0xc80a30},{0xc51198,0x33580},
    {0xc511be,0x33580},{0xc511e4,0x33580},{0xc5120a,0x33580},{0xc5122a,0x33580},
    {0xc51247,0x33580},{0xc51264,0x33580},{0xc51281,0x33580},{0xc5129e,0x33580},
    {0xc512bb,0x33580},{0xc512d8,0x33580},{0xc512f5,0x33580},{0xc51312,0x33580},
    {0xc5132f,0x33580},{0xc5134c,0x33580},{0xc51369,0x33580},{0xc513a3,0x33580},{0,0x1178bc0}
};
constexpr Site pausedSites[]={{0xc7fa61,0xfed690},{0xc7fa76,0x275c00},{0xc7fa94,0x1003730},
    {0xc7fa9c,0x1ef6480},{0xc7faa4,0x104abc0},{0xc7fab4,0x787720},{0,0x104ac00}};
bool paused=false;
std::span<const Site> callSites() {return paused?std::span<const Site>(pausedSites):std::span<const Site>(sites);}
struct Event {
    uint64_t target,a,b,c,d,depth,after;uint32_t x;
    bool operator==(const Event&) const=default;
};
struct Heap {
    std::array<uint8_t,16> factory{};
    std::array<uint8_t,0x1200> ped{};
    std::array<uint8_t,0x1000> info{};
    std::array<uint8_t,0x100> physics{},manager{};
    std::array<uint8_t,0x40> selected{};
    std::array<std::array<uint8_t,0x1400>,3> vehicles{};
    std::array<std::array<uint64_t,4>,3> entries{};
    std::array<uint64_t,4> buckets{};
    uint64_t wrapper{};
};
struct Services:tse::traffic::ControlServices {
    std::vector<Event> events;unsigned scenario=0;Heap* heap=nullptr;
    uint64_t call(uint64_t rsp,uint64_t target,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint64_t d=0,uint32_t x=0) override {
        const auto r=uint32_t(target-base);
        unsigned mask=0;
        switch(r) {
        case 0x15ccbe0:case 0x18d0:case 0xd7bb70:case 0x117f8f0:case 0x17c6950:case 0xc7fbf0:
        case 0x787720:case 0x104ac00:case 0x1a0f2a0:case 0xc4b5a0:case 0x275c00:case 0x1ef6480:case 0xc81690: mask=1;break;
        case 0xfed690:case 0x33580:mask=3;break;
        case 0xfed410:case 0x1003730:mask=7;break;
        case 0x1168aa0:mask=15;break;
        }
        events.push_back({target,mask&1?a:0,mask&2?b:0,mask&4?c:0,mask&8?d:0,controlStackRsp-rsp,
            rsp==controlStackRsp?0:rd<uint64_t>(rsp)-base,r==0x15de6b0||r==0x104abc0?x:0});
        const auto local=controlStackRsp-0x1708;
        if(r==0xfed690 && a==0x40) {
            const int32_t counts[]={-1,0,1,3};const int32_t refs[]={-1,0,2,16};
            wr<int32_t>(b+8,counts[scenario%4]);wr<int32_t>(b+0x18,refs[(scenario/4)%4]);
            const auto list=rd<uint64_t>(b),list2=rd<uint64_t>(b+0x10);
            for(unsigned i=0;i<4;++i)wr<uint64_t>(list+8*i,i==1?0:0xabc000+i*16);
            wr<uint64_t>(list+511*8,0xabcdef);
            for(unsigned i=0;i<16;++i)wr<uint64_t>(list2+8*i,i%3?0xdef000+i*16:0);
        }
        if(r==0xc4b5a0 && (scenario&16))wr<uint64_t>(local+0x6d0+16,0);
        if(r==0x33580 && (scenario&32))wr<uint64_t>(b,0);
        if(r==0x1049720 && (scenario&64))wr<uint32_t>(base+0x3e31acc,2);
        if(r==0x275c00)return scenario&128?0xabc800:0;
        if(r==0x1ef6480 && (scenario&256))wr<uint32_t>(base+0x3e31acc,1);
        if(r==0x1168aa0) {
            for(unsigned i=0;i<3;++i)wr<uint64_t>(c+8*i,(uint64_t)heap->vehicles[i].data()+0x1310);
            return scenario&512?uint64_t(-1):3;
        }
        if(r==0xc80a30) {
            if(scenario%7==0)wr<uint64_t>(base+0x434a958,0);
            return scenario%3?(uint64_t)heap->selected.data():0;
        }
        return 0;
    }
};
Services* active;
struct Span {uint32_t rva;std::vector<uint8_t> initial,after;};
void patch(uint64_t at,uint64_t target) {
    auto* p=(uint8_t*)at;p[0]=0x48;p[1]=0xb8;wr<uint64_t>(at+2,target);p[10]=0xff;p[11]=0xe0;
}
extern "C" uint64_t __attribute__((ms_abi)) nativeMemset(uint64_t p,uint32_t byte,uint64_t count) {
    std::memset((void*)p,byte,count);return p;
}
}
extern "C" uint64_t __attribute__((ms_abi)) controlNativeBody(uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t rsp,uint32_t x) {
    const auto after=rsp==controlStackRsp?0:rd<uint64_t>(rsp)-base;
    for(const auto& site:callSites())if(site.after==after)return active->call(rsp,base+site.target,a,b,c,d,x);
    std::fprintf(stderr,"unrecognized control call return %#llx\n",(unsigned long long)after);std::exit(2);
}
uint64_t G(uint64_t rva) {return base+rva;}
uint64_t liftCode(uint64_t p) {return p-base;}

int main(int argc,char** argv) {
    if(argc!=2&&argc!=3)return 2;
    paused=argc==3&&std::strcmp(argv[2],"paused")==0;
    if(argc==3&&!paused)return 2;
    const auto image=pe::map(argv[1]);base=image.base;controlNativeTarget=G(paused?0xc7fa50:0xc50bf0);
    for(const auto& site:callSites())patch(G(site.target),(uint64_t)&controlNativeCall);
    patch(G(0x2479f30),(uint64_t)&nativeMemset);
    wr<uint8_t>(G(0x241aa30),0xc3); // stack probe only; RAX remains native16d8, actual reserved stack supplied below
    alignas(16) static std::array<uint8_t,1<<20> stack{};
    controlStackRsp=(uint64_t)stack.data()+stack.size()-0x108;
    const auto local=controlStackRsp-0x1708;
    std::vector<Span> spans;
    const std::pair<uint32_t,unsigned> ranges[]={{0x42e8e00,1},{0x2e97414,4},{0x47a2a10,1},{0x28fb300,4},
        {0x2e97274,4},{0x42eb650,32},{0x28bab54,1},{0x4ef0468,8},{0x3d38914,8},{0x4efab80,1},
        {0x3e31acc,4},{0x4361571,1},{0x28efec8,1},{0x2e9722c,4},{0x435f760,8},{0x435f240,8},
        {0x434a958,8},{0x42ebd10,0x20},{0x47bf9c8,8},{0x47d95e0,8},{0x4454660,8}};
    for(auto [r,n]:ranges)spans.push_back({r,std::vector<uint8_t>(n),std::vector<uint8_t>(n)});
    std::mt19937_64 rng(0xc50bf0c4fde0ull);
    uint64_t checks=0,bad=0,calls=0,queries=0,vehicleCalls=0,tailCalls=0;
    std::array<uint8_t,0x16b0> nativeLocal{};
    for(unsigned trial=0;trial<20000;++trial) {
        simd::setcsr(trial&1?0x9fc0:0x1f80);
        Heap heap;
        for(auto& span:spans) {for(auto& b:span.initial)b=uint8_t(rng());std::memcpy((void*)G(span.rva),span.initial.data(),span.initial.size());}
        for(auto& b:heap.ped)b=uint8_t(rng());for(auto& b:heap.info)b=uint8_t(rng());
        wr<uint32_t>(G(0x2e97414),trial%5==0?1u<<((trial/5)%4)*8:0);
        wr<uint8_t>(G(0x42e8e00),uint8_t(trial&1));
        wr<uint32_t>(G(0x3e31acc),trial%4);wr<uint32_t>(G(0x2e9722c),trial%8);
        constexpr uint32_t values[]={0,0x80000000,1,0x80000001,0x3f800000,0x7fc12345,0x7f800000,0xff812345};
        wr<uint32_t>(G(0x3d38918),values[trial%8]);wr<uint8_t>(G(0x3d38914),trial&8?0x40:0);
        wr<uint64_t>((uint64_t)heap.factory.data()+8,trial%9?(uint64_t)heap.ped.data():0);
        wr<uint64_t>((uint64_t)heap.ped.data()+0x10a8,trial%3?(uint64_t)heap.info.data():0);
        wr<uint64_t>(G(0x434a958),(uint64_t)heap.factory.data());
        wr<uint64_t>(G(0x4ef0468),(uint64_t)heap.physics.data());
        wr<uint64_t>((uint64_t)heap.selected.data()+0x20,trial%2?(uint64_t)heap.ped.data():0);
        heap.wrapper=(uint64_t)heap.manager.data();wr<uint64_t>(G(0x435f240),(uint64_t)&heap.wrapper);
        wr<uint64_t>((uint64_t)heap.manager.data()+0x80,(uint64_t)heap.buckets.data());
        wr<uint16_t>((uint64_t)heap.manager.data()+0x88,trial%7?4:0);
        for(unsigned i=0;i<3;++i) {
            auto v=(uint64_t)heap.vehicles[i].data();auto bucket=uint32_t(v)%4;
            heap.entries[i][0]=v+(i==2?1:0);heap.entries[i][3]=heap.buckets[bucket];heap.buckets[bucket]=(uint64_t)heap.entries[i].data();
            heap.vehicles[i][0x188]=uint8_t((trial+i)&1);heap.vehicles[i][0xca2]=uint8_t((trial+i)%3);
        }
        for(auto& span:spans)std::memcpy(span.initial.data(),(void*)G(span.rva),span.initial.size());
        const bool initializedLocals=!paused&&rd<uint32_t>(G(0x2e97414))==0;
        auto beforeHeap=heap;
        std::memset((void*)(controlStackRsp-0x1710),0xa5,0x1710);
        Services native;native.scenario=trial;native.heap=&heap;active=&native;controlNativeRoot();
        const auto nativeHeap=heap;std::memcpy(nativeLocal.data(),(void*)(local+0x20),nativeLocal.size());
        for(auto& span:spans) {std::memcpy(span.after.data(),(void*)G(span.rva),span.after.size());std::memcpy((void*)G(span.rva),span.initial.data(),span.initial.size());}
        heap=beforeHeap;std::memset((void*)(controlStackRsp-0x1710),0xa5,0x1710);
        Services port;port.scenario=trial;port.heap=&heap;
        if(paused)tse::traffic::PausedWorldControl(controlStackRsp,port);
        else tse::traffic::WorldControl(controlStackRsp,port);
        bool order=native.events==port.events, state=std::memcmp(&heap,&nativeHeap,sizeof heap)==0;
        // The special path never initializes these arrays and releases the entire frame before tail-calling
        // 1178bc0. The native observer then legally reuses that dead stack; none of it is live output.
        bool locals=!initializedLocals || std::memcmp(nativeLocal.data(),(void*)(local+0x20),nativeLocal.size())==0;
        checks+=2+initializedLocals;
        for(const auto& span:spans) {state&=std::memcmp(span.after.data(),(void*)G(span.rva),span.after.size())==0;++checks;}
        calls+=native.events.size();
        for(const auto& e:native.events) {queries+=e.target==G(0x1168aa0);vehicleCalls+=e.target==G(0xc81690);tailCalls+=e.after==0;}
        if((!order||!state||!locals) && bad++<5) {
            std::printf("trial%u order%d state%d locals%d native%zu port%zu\n",trial,order,state,locals,native.events.size(),port.events.size());
            for(size_t i=0;i<native.events.size()&&i<port.events.size();++i)if(!(native.events[i]==port.events[i])) {
                const auto& n=native.events[i];const auto& p=port.events[i];
                std::printf("event%zu target%llx/%llx args%llx/%llx %llx/%llx after%llx/%llx depth%llx/%llx\n",i,
                    (unsigned long long)n.target,(unsigned long long)p.target,(unsigned long long)n.a,(unsigned long long)p.a,
                    (unsigned long long)n.b,(unsigned long long)p.b,(unsigned long long)n.after,(unsigned long long)p.after,
                    (unsigned long long)n.depth,(unsigned long long)p.depth);break;
            }
        }
    }
    simd::setcsr(0x1f80);
    std::printf("%sworld-control20000 cases/%llu callbacks/%llu checks/%llu mismatches;queries%llu vehicle%llu tail%llu: %s\n",
        paused?"paused: ":"",(unsigned long long)calls,(unsigned long long)checks,(unsigned long long)bad,(unsigned long long)queries,
        (unsigned long long)vehicleCalls,(unsigned long long)tailCalls,bad?"FAIL":"PASS");return bad?1:0;
}
