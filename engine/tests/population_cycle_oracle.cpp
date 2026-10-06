// Original d8cc60+d8d160 unchanged; five query/notification callees are controlled, live CPed count is actual.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "../../tests/math/pe.h"
#include "../src/core/lifted/runtime.h"
#include "tse/world_frame.h"
#ifdef TSE_BOOT_WORLD_FRAME
#include "tse/world_boot.h"
#include "../src/core/lifted/teb.h"
#include "../src/boot/boot.h"
#endif

extern "C" {
uint64_t cycleTarget=0,cycleRsp=0,cycleHostRsp=0;
void __attribute__((ms_abi)) cycleRoot();
void __attribute__((ms_abi)) cycleCall();
uint64_t __attribute__((ms_abi)) cycleBody(uint64_t,uint64_t,uint64_t,uint64_t);
}
asm(".text\n"
    "cycleRoot:\n mov %rsp,cycleHostRsp(%rip)\n mov cycleRsp(%rip),%rsp\n"
    " lea cycleDone(%rip),%rax\n mov %rax,(%rsp)\n jmp *cycleTarget(%rip)\n"
    "cycleDone:\n mov cycleHostRsp(%rip),%rsp\n ret\n"
    "cycleCall:\n mov %rsp,%r9\n jmp cycleBody\n");
namespace {
uint64_t imageBase;
struct Site {uint32_t target,after,mask;};
constexpr Site sites[]={{0xc3ea80,0xd8ccc0,3},{0xd8d250,0xd8ccca,1},{0x4c3b70,0xd8ccfe,3},
    {0xf14730,0xd8cd03,0},{0xd8cd20,0xd8cd0f,0}};
struct Event {
    uint64_t target,a,b,depth,after;
    std::array<uint32_t,4> position;
    uint32_t first,second,type;uint8_t force;
    bool operator==(const Event&)const=default;
};
struct Services final:tse::traffic::ControlServices {
    std::vector<Event> events;unsigned scenario=0;
    uint64_t call(uint64_t rsp,uint64_t target,uint64_t a=0,uint64_t b=0,uint64_t=0,uint64_t=0,uint32_t=0) final {
        const auto after=rd<uint64_t>(rsp)-imageBase;
        const Site* found=nullptr;
        for(const auto& site:sites)if(site.after==after&&G(site.target)==target)found=&site;
        if(!found) {std::fprintf(stderr,"cycle unexpected call%llx after%llx\n",(unsigned long long)target,(unsigned long long)after);std::abort();}
        a=found->mask&1?a:0;b=found->mask&2?b:0;
        if(found->target==0x4c3b70)b=uint8_t(b); // onlyDL is a defined input
        std::array<uint32_t,4> position{};
        if(found->target==0xd8d250)std::memcpy(position.data(),reinterpret_cast<void*>(a),sizeof position);
        events.push_back({target,a,b,cycleRsp-rsp,after,position,rd<uint32_t>(G(0x43528c0)),
            rd<uint32_t>(G(0x43528c4)),rd<uint32_t>(G(0x28c44cc)),rd<uint8_t>(G(0x28c44c8))});
        switch(found->target) {
        case 0xc3ea80:
            std::memcpy(reinterpret_cast<void*>(b),reinterpret_cast<void*>(a),16);
            if(scenario&32)wr<uint32_t>(G(0x4712880),scenario^0xdeadbeef); // initial budget mustnot be reread
            break;
        case 0xd8d250:
            if(scenario&1)wr<uint32_t>(G(0x43528c0),rd<uint32_t>(G(0x43528c0))^0x80000001);
            if(scenario&2)wr<uint32_t>(G(0x43528c4),scenario^0x12345678);
            if(scenario&4)wr<uint32_t>(G(0x28c44cc),rd<uint32_t>(G(0x28c44cc))^0xffff0101);
            if(scenario&8)wr<uint8_t>(G(0x28c44c8),1);
            break;
        case 0x4c3b70:wr<uint32_t>(G(0x3d73f80),uint32_t(b));break;
        case 0xf14730:if(scenario&16)wr<uint8_t>(G(0x28c44c8),0xff);break;
        case 0xd8cd20:if(scenario&64)wr<uint8_t>(G(0x28c44c8),2);break;
        }
        return 0;
    }
};
Services* active;
struct Span {uint32_t rva;std::vector<uint8_t> before,expected;};
#ifdef TSE_BOOT_WORLD_FRAME
struct Clock final:tse::timer::TimerHost {uint64_t counter() final {std::abort();}};
#endif
}
uint64_t G(uint64_t rva) {return imageBase+rva;}
uint64_t liftCode(uint64_t address) {return address-imageBase;}
[[noreturn]] void liftBadTarget(uint64_t site,uint64_t target) {
    std::fprintf(stderr,"cycle unknown%llx at%llx\n",(unsigned long long)target,(unsigned long long)site);std::abort();
}
[[noreturn]] void liftUnreached(uint64_t rva){liftBadTarget(rva,0);}
extern "C" uint64_t __attribute__((ms_abi)) cycleBody(uint64_t a,uint64_t b,uint64_t,uint64_t rsp) {
    const auto after=rd<uint64_t>(rsp)-imageBase;
    for(const auto& site:sites)if(site.after==after)return active->call(rsp,G(site.target),a,b);
    std::abort();
}
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    const auto image=pe::map(argv[1]);imageBase=image.base;cycleTarget=G(0xd8cc60);
    std::array<uint8_t,0xbd> rootCode{};std::memcpy(rootCode.data(),reinterpret_cast<void*>(cycleTarget),rootCode.size());
    for(const auto& site:sites) {
        auto* code=reinterpret_cast<uint8_t*>(G(site.target));code[0]=0x48;code[1]=0xb8;
        wr<uint64_t>(G(site.target)+2,reinterpret_cast<uint64_t>(&cycleCall));code[10]=0xff;code[11]=0xe0;
    }
#ifdef TSE_BOOT_WORLD_FRAME
    Clock clock;tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
    // The five calls are this oracle's controlled boundary on both sides: the frame's own body for one of them
    // (0xd8cd20 PopulationTuning, entity_update_oracle's) is released first.
    for(const auto& site:sites)tse::boot::setExternalCallback(G(site.target),{});
    for(const auto& site:sites)tse::boot::setExternalCallback(G(site.target),[target=G(site.target)](tse::boot::CallbackRegisters& r) {
        r.gpr[0]=active->call(r.gpr[4],target,r.gpr[1],r.gpr[2]);
    });
#endif
    alignas(16) std::array<uint8_t,0x20000> stack{};
    cycleRsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    std::array<Span,7> spans{{{0x43528b0,std::vector<uint8_t>(0xf0),{}},{0x28c44b0,std::vector<uint8_t>(0x30),{}},
        {0x4712870,std::vector<uint8_t>(0x30),{}},{0x42e6ac0,std::vector<uint8_t>(0x90),{}},
        {0x3d73f70,std::vector<uint8_t>(0x30),{}},{0x2e97260,std::vector<uint8_t>(16),{}},
        {0x434a918,std::vector<uint8_t>(32),{}}}};
    struct alignas(16) Pool {
        std::array<uint8_t,0x30> header{};std::array<uint8_t,8> bitmap{};
        std::array<std::array<uint8_t,0x1500>,8> peds{};
    } pool;
    std::memset(&pool,0xa5,sizeof pool);
    const auto poolAddress=reinterpret_cast<uint64_t>(pool.header.data());
    wr<uint64_t>(poolAddress+8,reinterpret_cast<uint64_t>(pool.peds.data()));
    wr<uint64_t>(poolAddress+0x10,reinterpret_cast<uint64_t>(pool.bitmap.data()));
    wr<uint32_t>(poolAddress+0x1c,0x1500);
    std::mt19937_64 random(0xd8cc6043528c0ull);
    uint64_t checks=0,mismatches=0,calls=0,notifications=0,cached=0,scans=0,counted=0;
    for(unsigned trial=0;trial<100000;++trial) {
        for(auto& span:spans) {
            for(auto& byte:span.before)byte=uint8_t(random());
            std::memcpy(reinterpret_cast<void*>(G(span.rva)),span.before.data(),span.before.size());
        }
        const auto now=uint32_t(random()),elapsed=trial&1?2000u:1999u;
        scans+=elapsed>=2000;
        wr<uint32_t>(G(0x2e97268),now);wr<uint32_t>(G(0x4352990),now-elapsed);
        wr<uint32_t>(poolAddress+0x18,trial%9);
        for(unsigned i=0;i<8;++i) {
            pool.bitmap[i]=uint8_t(random());pool.peds[i][0x1091]=uint8_t(random());pool.peds[i][0x14b9]=uint8_t(random());
        }
        const auto key=std::rotl(random(),30);
        wr<uint64_t>(G(0x434a930),std::rotr(key,30));
        wr<uint64_t>(G(0x434a928),std::rotr(std::rotr(~poolAddress,int((key&31)+2)),32)^key);
        wr<uint8_t>(G(0x434a920),uint8_t(random())|1);
        const int32_t budgets[]={0,1,-1,2,-2,INT32_MAX,INT32_MIN,int32_t(random())};
        const auto budget=budgets[trial%std::size(budgets)];wr<int32_t>(G(0x4712880),budget);
        wr<uint32_t>(G(0x43528c0),trial%3?uint32_t(budget/2):uint32_t(random()));
        wr<uint32_t>(G(0x43528c4),trial%5?0:uint32_t(random()));
        wr<uint8_t>(G(0x28c44c8),uint8_t(trial%7==0));wr<uint8_t>(G(0x42e6b30),uint8_t(trial%2));
        cached+=trial%2;
        for(auto& span:spans)std::memcpy(span.before.data(),reinterpret_cast<void*>(G(span.rva)),span.before.size());
        Services native;native.scenario=trial;active=&native;cycleRoot();
        const auto expectedPosition=rd<std::array<uint8_t,16>>(cycleRsp-0x28);
        counted+=elapsed>=2000?rd<uint32_t>(G(0x435290c)):0;
        const auto expectedPool=pool;
        for(auto& span:spans) {
            span.expected.resize(span.before.size());std::memcpy(span.expected.data(),reinterpret_cast<void*>(G(span.rva)),span.expected.size());
            std::memcpy(reinterpret_cast<void*>(G(span.rva)),span.before.data(),span.before.size());
        }
        std::memset(reinterpret_cast<void*>(cycleRsp-0x28),0xa5,16);
        Services port;port.scenario=trial;active=&port;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::runCallback(cycleRsp,cycleTarget,0);
#else
        tse::traffic::NativeWorldServices router(port);router.call(cycleRsp,cycleTarget);
#endif
        bool same=native.events==port.events;++checks;
        same&=rd<std::array<uint8_t,16>>(cycleRsp-0x28)==expectedPosition;++checks;
        same&=std::memcmp(&pool,&expectedPool,sizeof pool)==0;++checks;
        for(auto& span:spans){same&=std::memcmp(span.expected.data(),reinterpret_cast<void*>(G(span.rva)),span.expected.size())==0;++checks;}
        calls+=native.events.size();for(const auto& e:native.events)notifications+=e.target==G(0x4c3b70);
        if(!same&&mismatches++<8)std::printf("trial%u native%zu port%zu differ\n",trial,native.events.size(),port.events.size());
    }
#ifdef TSE_BOOT_WORLD_FRAME
    for(const auto& site:sites)tse::boot::setExternalCallback(G(site.target),{});
#endif
    if(!counted||std::memcmp(rootCode.data(),reinterpret_cast<void*>(cycleTarget),rootCode.size()))return 2;
    std::printf("%spopulation-cycle100000 cases/%llu callbacks/%llu notifications/%llu cached positions/%llu actual scans/%llu counted/%llu whole-global+pool+position+order checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct router: ",
#endif
        (unsigned long long)calls,(unsigned long long)notifications,(unsigned long long)cached,
        (unsigned long long)scans,(unsigned long long)counted,(unsigned long long)checks,(unsigned long long)mismatches,mismatches?"FAIL":"PASS");
    return mismatches?1:0;
}
