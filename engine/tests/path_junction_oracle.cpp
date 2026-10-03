// f4ff60 runs unchanged on whole CPathFind objects; phase, wrap and strict deadline edges use native image state.
#include <array>
#include <cstdio>
#include <cstring>
#include <random>
#include "../../tests/math/pe.h"
#include "tse/world_frame.h"
#include "../src/core/lifted/runtime.h"
#ifdef TSE_BOOT_WORLD_FRAME
#include "tse/world_boot.h"
#include "../src/boot/boot.h"
#include "../src/core/lifted/teb.h"
#endif

namespace {
uint64_t imageBase;
struct Remaining final : tse::traffic::ControlServices {
    uint64_t call(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint32_t) final {
        std::fprintf(stderr,"junction oracle: unexpected service\n");std::abort();
    }
};
#ifdef TSE_BOOT_WORLD_FRAME
struct Clock final : tse::timer::TimerHost {
    uint64_t counter() final {std::abort();}
};
#endif
}

uint64_t G(uint64_t rva) {return imageBase+rva;}
uint64_t liftCode(uint64_t address) {return address-imageBase;}
[[noreturn]] void liftBadTarget(uint64_t site,uint64_t target) {
    std::fprintf(stderr,"junction oracle: unexpected%llx at%llx\n",(unsigned long long)target,(unsigned long long)site);std::abort();
}
[[noreturn]] void liftUnreached(uint64_t rva) {liftBadTarget(rva,0);}

int main(int argc,char** argv) {
    if(argc!=2)return 2;
    const auto image=pe::map(argv[1]);imageBase=image.base;
    using Native=void(__attribute__((ms_abi)) *)(void*);
    const auto native=reinterpret_cast<Native>(image.va(0xf4ff60));
    Remaining remaining;tse::traffic::NativeWorldServices router(remaining);
#ifdef TSE_BOOT_WORLD_FRAME
    Clock clock;tse::traffic::BootWorldFrame frame(clock,reinterpret_cast<uint64_t>(gTeb));
#endif
    alignas(16) std::array<uint64_t,0x4e00/8> path{};
    alignas(16) std::array<uint8_t,0x10000> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x108);
    std::array<uint8_t,0x7b> originalCode{};
    std::memcpy(originalCode.data(),reinterpret_cast<const void*>(image.va(0xf4ff60)),originalCode.size());
    std::mt19937_64 random(0xf4ff600014ull);
    uint64_t mismatches=0,expired=0,active=0;
    for(unsigned trial=0;trial<100000;++trial) {
        for(auto& word:path)word=random();
        const auto object=reinterpret_cast<uint64_t>(path.data());
        const uint32_t clocks[]={0,59999,60000,60001,0x7fffffffu,0x80000000u,0xffff159fu,0xffffffffu,uint32_t(random())};
        const auto now=clocks[trial%std::size(clocks)];
        const uint32_t phase=(uint32_t(random())&~15u)|(trial&1?trial%16:8);
        wr<uint32_t>(image.va(0x2e9722c),phase);wr<uint32_t>(image.va(0x2e97268),now);
        for(unsigned i=0;i<32;++i) {
            const uint32_t stamps[]={now-60001,now-60000,now-59999,0,0xffffffffu,uint32_t(random())};
            wr<uint32_t>(object+0x4c68+4*i,stamps[(trial+i)%std::size(stamps)]);
        }
        const auto before=path;
        native(path.data());
        const auto expected=path;
        for(unsigned i=0;i<32;++i)
            expired+=std::memcmp(reinterpret_cast<const uint8_t*>(before.data())+0x4be8+4*i,
                                 reinterpret_cast<const uint8_t*>(expected.data())+0x4be8+4*i,4)!=0;
        active+=(phase&15)==8;
        path=before;
#ifdef TSE_BOOT_WORLD_FRAME
        tse::boot::runCallback(rsp,image.va(0xf4ff60),object);
#else
        router.call(rsp,image.va(0xf4ff60),object);
#endif
        const bool heap=path==expected;
        const bool globals=rd<uint32_t>(image.va(0x2e9722c))==phase && rd<uint32_t>(image.va(0x2e97268))==now;
        if((!heap||!globals)&&mismatches++<8)std::printf("trial%u phase%x now%x heap%d globals%d\n",trial,phase,now,heap,globals);
    }
    if(std::memcmp(originalCode.data(),reinterpret_cast<const void*>(image.va(0xf4ff60)),originalCode.size()))return 2;
    std::printf("%spath-junction100000 cases/%llu active/%llu expiries/200000 whole-object+global checks/%llu mismatches: %s\n",
#ifdef TSE_BOOT_WORLD_FRAME
        "actual boot: ",
#else
        "direct router: ",
#endif
        (unsigned long long)active,(unsigned long long)expired,(unsigned long long)mismatches,mismatches?"FAIL":"PASS");
    return mismatches?1:0;
}
