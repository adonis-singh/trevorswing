// Native f03510 unchanged; controlled wait/result/enqueue services mutate the state at those boundaries.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "../../tests/math/pe.h"
#include "tse/world_frame.h"

extern "C" {
uint64_t populationTarget=0,populationRsp=0,populationHostRsp=0;
void __attribute__((ms_abi)) populationRoot();
void __attribute__((ms_abi)) populationCall();
void __attribute__((ms_abi)) populationBody(uint64_t,uint64_t);
}
asm(".text\n"
    "populationRoot:\n mov %rsp,populationHostRsp(%rip)\n mov populationRsp(%rip),%rsp\n"
    " lea populationDone(%rip),%rax\n mov %rax,(%rsp)\n jmp *populationTarget(%rip)\n"
    "populationDone:\n mov populationHostRsp(%rip),%rsp\n ret\n"
    "populationCall:\n mov %rsp,%rdx\n jmp populationBody\n");
namespace {
uint64_t base;
template<class T> T rd(uint64_t p) {T v;std::memcpy(&v,(void*)p,sizeof v);return v;}
template<class T> void wr(uint64_t p,T v) {std::memcpy((void*)p,&v,sizeof v);}
struct Event {uint64_t target,a,depth,after;bool operator==(const Event&) const=default;};
struct Services:tse::traffic::ControlServices {
    std::vector<Event> events;unsigned scenario=0,waits=0,launches=0;
    uint64_t call(uint64_t rsp,uint64_t target,uint64_t a=0,uint64_t=0,uint64_t=0,uint64_t=0,uint32_t=0) override {
        events.push_back({target,target==base+0xf03640?0:a,populationRsp-rsp,
                          rsp==populationRsp?0:rd<uint64_t>(rsp)-base});
        if(target==base+0x1387e0) {
            ++waits;
            wr<uint32_t>(base+0x43df970,waits==1 && (scenario&1)?3:rd<uint32_t>(base+0x43df970)-1);
        } else if(target==base+0xf03640) {
            // Finished results may replace these values before the post pass consumes them.
            if(scenario&2)wr<uint32_t>(base+0x439d940,scenario%65);
            if(scenario&4)wr<uint8_t>(base+0x439d8c0,rd<uint8_t>(base+0x439d8c0)^1);
            if(scenario&8)wr<uint32_t>(base+0x2e97268,rd<uint32_t>(base+0x2e97268)+1234);
        } else if(target==base+0x141f70) {
            ++launches;
            // Observe the descriptor contents at enqueue, then emulate an immediate completion write.
            if(rd<uint64_t>(a)!=base+0x43df978 || rd<uint32_t>(base+0x43df978)!=1 || rd<uint8_t>(base+0x43df974)!=1)
                std::exit(3);
            wr<uint32_t>(base+0x43df978,0x12340000+scenario);
        } else std::exit(4);
        return 0;
    }
};
Services* active;
struct Span {uint32_t rva;std::vector<uint8_t> before,after;};
void patch(uint64_t at) {
    auto* p=(uint8_t*)at;p[0]=0x48;p[1]=0xb8;wr<uint64_t>(at+2,(uint64_t)&populationCall);p[10]=0xff;p[11]=0xe0;
}
}
extern "C" void __attribute__((ms_abi)) populationBody(uint64_t a,uint64_t rsp) {
    const auto after=rsp==populationRsp?0:rd<uint64_t>(rsp)-base;
    const uint32_t target=after==0xf03531?0x1387e0:after==0xf03538?0xf03640:after==0?0x141f70:0;
    if(!target)std::exit(2);
    active->call(rsp,base+target,a);
}
uint64_t G(uint64_t rva) {return base+rva;}
uint64_t liftCode(uint64_t p) {return p-base;}
[[noreturn]] void liftBadTarget(uint64_t site,uint64_t target) {
    std::fprintf(stderr,"unexpected lifted call %llx -> %llx\n",(unsigned long long)site,(unsigned long long)target);std::exit(2);
}
[[noreturn]] void liftUnreached(uint64_t rva) {liftBadTarget(rva,0);}
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    const auto image=pe::map(argv[1]);base=image.base;populationTarget=G(0xf03510);
    patch(G(0x1387e0));patch(G(0xf03640));patch(G(0x141f70));
    alignas(16) static std::array<uint8_t,1<<16> stack{};
    populationRsp=(uint64_t)stack.data()+stack.size()-0x108;
    std::vector<Span> spans;
    for(auto [r,n]:std::array<std::pair<uint32_t,unsigned>,3>{{{0x439d800,0x1080},{0x43df8c0,0xc0},{0x2e97268,4}}})
        spans.push_back({r,std::vector<uint8_t>(n),std::vector<uint8_t>(n)});
    std::mt19937_64 rng(0xf03510f03640ull);uint64_t checks=0,bad=0,waits=0,launches=0;
    for(unsigned trial=0;trial<50000;++trial) {
        for(auto& s:spans) {for(auto& b:s.before)b=uint8_t(rng());std::memcpy((void*)G(s.rva),s.before.data(),s.before.size());}
        constexpr uint32_t last[]={0,1,0xffffffff,0xfffffc18,0x80000000,10000};
        constexpr uint32_t delta[]={0,1,999,1000,1001,0xffffffff,0x80000000};
        const uint32_t t=last[trial%6];
        wr<uint32_t>(G(0x439d808),t);wr<uint32_t>(G(0x2e97268),t+delta[(trial/6)%7]);
        wr<uint8_t>(G(0x439d8c0),trial%3?0:uint8_t(rng()));
        wr<uint32_t>(G(0x439d940),trial%65);wr<uint32_t>(G(0x43df970),trial%5);
        for(auto& s:spans)std::memcpy(s.before.data(),(void*)G(s.rva),s.before.size());
        Services native;native.scenario=trial;active=&native;populationRoot();
        for(auto& s:spans) {
            std::memcpy(s.after.data(),(void*)G(s.rva),s.after.size());std::memcpy((void*)G(s.rva),s.before.data(),s.before.size());
        }
        Services port;port.scenario=trial;tse::traffic::NativeWorldServices world(port);world.call(populationRsp,G(0xf03510));
        bool equal=native.events==port.events;++checks;
        for(const auto& s:spans) {equal&=!std::memcmp(s.after.data(),(void*)G(s.rva),s.after.size());++checks;}
        waits+=native.waits;launches+=native.launches;
        if(!equal && bad++<5)std::printf("case%u native%zu port%zu differ\n",trial,native.events.size(),port.events.size());
    }
    std::printf("population-post50000 cases/%llu waits/%llu launches/%llu checks/%llu mismatches: %s\n",
        (unsigned long long)waits,(unsigned long long)launches,(unsigned long long)checks,(unsigned long long)bad,bad?"FAIL":"PASS");
    return bad?1:0;
}
