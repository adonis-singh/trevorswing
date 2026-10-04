// Full intact server key-state leaf over retained byte tables; no external answers.
#include "hardware_message.h"
#include "native_elf.h"
#include <array>
#include <cstdio>
#include <random>
namespace {
struct Storage{
    std::array<uint8_t,32> before;
    std::array<uint8_t,256> state;
    std::array<uint8_t,32> after;
    bool operator==(const Storage&)const=default;
};
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);
    if(image.symbol("update_key_state")!=0x451c0)throw std::runtime_error("native hardware key source changed");
    using Native=void(*)(uint8_t*,uint32_t,uint64_t,uint32_t);
    const auto native=reinterpret_cast<Native>(image.memory+image.symbol("update_key_state"));
    const std::vector<uint8_t> savedImage(image.memory,image.memory+image.extent);
    std::mt19937_64 rng(0x451c0);Storage storage{};uint64_t checks=0,bad=0,writes=0,retained=0;
    const uint32_t messages[]={0x100,0x101,0x102,0x103,0x104,0x105,0x106,0x200,0x201,0x202,0x203,0x204,0x205,0x206,0x207,0x208,0x209,0x20a,0x20b,0x20c,0x20d,0,UINT32_MAX};
    const uint64_t parameters[]={0,0x41,0xff,0xa0,0xa1,0xa2,0xa3,0xa4,0xa5,0x10000,0x1003f,0x20000,0x2000a,0x30000,0x100010003f,UINT64_MAX};
    constexpr unsigned cases=100000;
    for(unsigned trial=0;trial<cases;++trial){
        if(trial%5==0){for(auto& b:storage.before)b=rng();for(auto& b:storage.state)b=rng();for(auto& b:storage.after)b=rng();}
        for(unsigned step=0;step<8;++step){
            const auto message=step%3?messages[(trial+step)%std::size(messages)]:uint32_t(rng());
            const auto wparam=step%3?parameters[(trial*7+step)%std::size(parameters)]:rng();
            const uint32_t asynchronous=step%3?step%2:uint32_t(rng());
            const auto before=storage;
            native(storage.state.data(),message,wparam,asynchronous);
            const auto expected=storage;storage=before;
            tse::boot::updateHardwareKeyState(storage.state,message,wparam,asynchronous);
            ++checks;retained+=trial%5!=0;writes+=expected.state!=before.state;
            if(storage!=expected){++bad;std::fprintf(stderr,"hardware_keys first difference trial%u step%u message%x wparam%llx async%x\n",
                trial,step,message,(unsigned long long)wparam,asynchronous);return 1;}
        }
    }
    ++checks;if(std::memcmp(savedImage.data(),image.memory,image.extent))++bad;
    std::printf("hardware_keys: %u retained tables/%llu original calls/%llu writes/%llu warm calls/%llu whole320B state+guard checks/%llu differences; no state provider defaults\n",
        cases,(unsigned long long)(cases*8),(unsigned long long)writes,(unsigned long long)retained,
        (unsigned long long)checks,(unsigned long long)bad);
    return bad?1:0;
}catch(const std::exception& error){std::fprintf(stderr,"hardware_keys: %s\n",error.what());return 2;}
