// Execute native c4fde0 unchanged, observing its mandatory callee boundary. Callees mutate gates so the
// oracle also checks read timing; their implementation is outside this outer-world-process test.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "../../tests/math/pe.h"
#include "tse/world_process.h"

extern "C" {
uint64_t worldNativeTarget = 0, worldNativeRootRsp = 0;
void __attribute__((ms_abi)) worldNativeRoot();
void __attribute__((ms_abi)) worldNativeCall();
void __attribute__((ms_abi)) worldNativeBody(uint64_t, uint64_t, uint64_t, uint64_t);
}
asm(".text\n"
    "worldNativeRoot:\n mov %rsp,worldNativeRootRsp(%rip)\n jmp *worldNativeTarget(%rip)\n"
    "worldNativeCall:\n mov %rsp,%r9\n jmp worldNativeBody\n");

namespace {
uint64_t imageBase;
template<class T> T read(uint64_t address) { T v; std::memcpy(&v,(void*)address,sizeof v); return v; }
template<class T> void write(uint64_t address,T v) { std::memcpy((void*)address,&v,sizeof v); }
struct Site { uint32_t after, target, mask; };
constexpr Site sites[] = {
    {0xc4fdf6,0xc4ff50,0},{0xc4fdfb,0xc50940,0},{0xc4fe1f,0xc3f010,1},{0xc4fe3f,0xc3f950,1},
    {0xc4fe44,0xd8cc60,0},{0xc4fe49,0xc50bf0,0},{0xc4fe4e,0x1409300,0},{0xc4fe53,0x135da20,0},
    {0xc4fe58,0x136a580,0},{0xc4fea6,0x15a420,7},{0xc4feb2,0xf4ff60,1},
    {0xc4fecc,0,1},{0xc4fee6,0,1}, // virtual calls; controlled vtables use worldNativeCall
    {0xc4feeb,0x112cef0,0},{0xc4fef0,0x1a72ef0,0},{0xc4fef5,0x12c5d30,0},{0xc4fefa,0x1027a40,0},
    {0xc4feff,0x1f90,0},{0xc4ff04,0x1f90,0},{0xc4ff09,0x3d6200,0},
    {0xc4ff17,0x941fb0,0},{0xc4ff23,0x3101e0,1},{0xc4ff28,0x2aade0,0},
    {0xc4ff3d,0x1f90,1},{0xc4ff42,0x11192d0,0},{0,0x135ec40,0}
};
struct Event {
    uint64_t target, a, b, c, depth, after;
    bool operator==(const Event&) const = default;
};
struct Services : tse::traffic::WorldServices {
    std::vector<Event> events;
    uint64_t root = 0;
    unsigned scenario = 0;
    void call(uint64_t rsp,uint64_t target,uint64_t a=0,uint64_t b=0,uint64_t c=0) override {
        const uint64_t after = rsp == root ? 0 : read<uint64_t>(rsp)-imageBase;
        const Site* found = nullptr;
        for (const auto& site : sites) if (site.after == after) found = &site;
        if (!found) { std::fprintf(stderr,"unknown world call return %#llx\n",(unsigned long long)after); std::exit(2); }
        events.push_back({target,found->mask&1?a:0,found->mask&2?b:0,found->mask&4?c:0,root-rsp,after});
        const auto count=events.size();
        // Mutation after different callbacks, including before later gates and the tail's re-read.
        if (scenario & 1) {
            write<uint8_t>(imageBase+0x3d7a591,read<uint8_t>(imageBase+0x3d7a591)^uint8_t(count&1));
            write<uint8_t>(imageBase+0x2e9e7d1,read<uint8_t>(imageBase+0x2e9e7d1)^uint8_t(count%3==0));
        }
        if ((scenario & 2) && count==2) {
            write<uint8_t>(imageBase+0x42e6b5d,1);
            write<uint32_t>(imageBase+0x42e6b60,(scenario>>2)%4);
        }
        if ((scenario & 4) && count==5) {
            write<uint64_t>(imageBase+0x42e4230,read<uint64_t>(imageBase+0x42e4230)^0xfeed0123456789abull);
            write<uint8_t>(imageBase+0x42e4220,read<uint8_t>(imageBase+0x42e4220)^1);
        }
        if (scenario & 8) write<uint8_t>(imageBase+0x42e2d90,read<uint8_t>(imageBase+0x42e2d90)^1);
    }
};
Services* active;
struct Span { uint32_t rva; std::vector<uint8_t> before, native; };
}

extern "C" void __attribute__((ms_abi)) worldNativeBody(uint64_t a,uint64_t b,uint64_t c,uint64_t rsp) {
    active->root=worldNativeRootRsp;
    const uint64_t after=rsp==worldNativeRootRsp?0:read<uint64_t>(rsp)-imageBase;
    for (const auto& site:sites) if (site.after==after) {
        active->call(rsp,site.target?imageBase+site.target:reinterpret_cast<uint64_t>(&worldNativeCall),a,b,c);
        return;
    }
    std::fprintf(stderr,"unrecognized native world call\n"); std::exit(2);
}
uint64_t G(uint64_t rva) { return imageBase+rva; }
uint64_t liftCode(uint64_t address) { return address-imageBase; }

int main(int argc,char** argv) {
    if(argc!=2)return 2;
    const auto image=pe::map(argv[1]); imageBase=image.base; worldNativeTarget=image.va(0xc4fde0);
    for(const auto& site:sites) if(site.target) {
        auto* code=reinterpret_cast<uint8_t*>(image.va(site.target));
        code[0]=0x48; code[1]=0xb8;
        write<uint64_t>(reinterpret_cast<uint64_t>(code+2),reinterpret_cast<uint64_t>(&worldNativeCall));
        code[10]=0xff;code[11]=0xe0; // movabs rax,observer; jmp rax (only the controlled callee boundary)
    }
    std::array<Span,5> spans{{{0x3d7a580,std::vector<uint8_t>(0x30),{}},
        {0x42e6b40,std::vector<uint8_t>(0x70),{}},{0x42e4200,std::vector<uint8_t>(0x50),{}},
        {0x42e2bf0,std::vector<uint8_t>(0x1b0),{}},{0x2e9e7c0,std::vector<uint8_t>(0x30),{}}}};
    const uint64_t vtable[]={0,0,0,reinterpret_cast<uint64_t>(&worldNativeCall)};
    std::array<uint8_t,0x40> object{};
    alignas(16) std::array<uint8_t,0x1000> stack{};
    const uint64_t rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    std::mt19937_64 rng(0xc4fde0156fe0ull);
    uint64_t checks=0,bad=0,callbacks=0,kind0=0,kind1=0,virtuals=0;
    for(unsigned trial=0;trial<100000;++trial) {
        for(auto& span:spans) {
            for(auto& b:span.before)b=uint8_t(rng());
            std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        }
        write<uint8_t>(G(0x3d7a591),uint8_t(trial%3?1:0));
        write<uint8_t>(G(0x2e9e7d1),uint8_t(trial%5?1:0));
        write<uint32_t>(G(0x42e6b60),trial%5);
        write<uint8_t>(G(0x42e6b5d),uint8_t(trial%7!=0));
        write<uint64_t>(G(0x42e6b90),trial%11?reinterpret_cast<uint64_t>(object.data()):0);
        object[0x28]=uint8_t(trial%4);
        write<uint64_t>(G(0x42e2c00),reinterpret_cast<uint64_t>(vtable));
        write<uint64_t>(G(0x42e2d80),reinterpret_cast<uint64_t>(vtable));
        write<uint8_t>(G(0x42e2c10),uint8_t(trial%2));
        write<uint8_t>(G(0x42e2d90),uint8_t(trial%3));
        for(auto& span:spans)std::memcpy(span.before.data(),(void*)G(span.rva),span.before.size());
        Services native; native.scenario=trial; active=&native;
        worldNativeRoot();
        for(auto& span:spans) {
            span.native.resize(span.before.size());std::memcpy(span.native.data(),(void*)G(span.rva),span.native.size());
            std::memcpy((void*)G(span.rva),span.before.data(),span.before.size());
        }
        Services port;port.root=rsp;port.scenario=trial;
        tse::traffic::WorldProcess(rsp,port);
        callbacks+=native.events.size();
        for(const auto& e:native.events) {kind0+=e.after==0xc4fe1f;kind1+=e.after==0xc4fe3f;virtuals+=e.after==0xc4fecc||e.after==0xc4fee6;}
        bool equal=native.events==port.events;
        ++checks;
        for(auto& span:spans) {equal&=std::memcmp(span.native.data(),(void*)G(span.rva),span.native.size())==0;++checks;}
        if(!equal && bad++<10) std::printf("trial%u native%zu port%zu differ\n",trial,native.events.size(),port.events.size());
    }
    std::printf("world-process oracle100000 cases/%llu callbacks/%llu checks/%llu mismatches;kind0=%llu kind1=%llu virtual=%llu: %s\n",
        (unsigned long long)callbacks,(unsigned long long)checks,(unsigned long long)bad,
        (unsigned long long)kind0,(unsigned long long)kind1,(unsigned long long)virtuals,bad?"FAIL":"PASS");
    return bad?1:0;
}
