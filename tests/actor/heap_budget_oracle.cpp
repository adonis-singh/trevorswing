// Complete30f7cc0 with original CRC3098730/316cb90; no service replacements.
#include "msm2/settings.h"
#include "msm2/strings.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
uint64_t rng=0x4865617042756467;
uint64_t Random() {rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Dirty(void* p,size_t n) {auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
}
int main() {
#define MSABI __attribute__((ms_abi))
    const std::string home=std::getenv("HOME");auto exe=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");
    const auto lookup=reinterpret_cast<uint64_t(MSABI*)(const char*)>(exe.at(0x30f7cc0));
    const auto hash=reinterpret_cast<uint32_t(MSABI*)(const char*,uint32_t)>(exe.at(0x307b620));
    const auto data=reinterpret_cast<const void*(MSABI*)(const void*)>(exe.at(0x3098730));
    auto* header=exe.at(0xc1c4858);auto* rows=exe.at(0xc1c4858+32);
    constexpr const char* names[]{"DynamicHeap","ComponentHeap","TempHeap","DebugHeap","GraphicsHeap","","unknown heap"};
    uint64_t checks=0,found=0,missing=0,relative=0,duplicates=0;
    for(unsigned trial=0;trial<100000;++trial) {
        Dirty(header,32+64*32);const int32_t count=trial%9==0?-1:trial%13==0?0:int32_t(trial%65);
        const uint64_t reference=trial%2?uintptr_t(rows):0x8000000000000020;
        Write(header,reference);Write(header+8,count);
        for(int32_t i=0;i<count;++i) {
            const unsigned selected=(trial+unsigned(i))%std::size(names);
            Write(rows+i*32+0xc,hash(names[selected],0xedb88320));
            Write(rows+i*32+0x10,Random());
            if(trial%7==0)Write(rows+i*32+0xc,hash(names[trial%std::size(names)],0xedb88320));
        }
        std::array<uint8_t,32+64*32> saved;std::memcpy(saved.data(),header,saved.size());
        const char* name=names[trial%std::size(names)];const uint64_t expected=lookup(name);
        const uint64_t result=msm2::settings::MemoryBudget(header,name);checks+=3;
        if(expected!=result||std::memcmp(saved.data(),header,saved.size())||data(header)!=msm2::RelativeData(header)) {
            std::printf("FAIL memory budget trial%u count%d relative%d native%llx/port%llx\n",trial,count,!(trial%2),(unsigned long long)expected,(unsigned long long)result);return 1;
        }
        found+=result!=0;missing+=result==0;relative+=!(trial%2);duplicates+=trial%7==0&&count>1;
    }
    // Raw reference return includes CDQE low32 sign, not full64 signed offset;
    // returned values are compared without dereferencing deliberately arbitrary pointers.
    constexpr uint64_t special[]{0,1,UINT64_MAX,0x800000007fffffff,0x8000000080000000,0xffffffff00000020};
    uint64_t referenceChecks=0;
    for(unsigned trial=0;trial<100000;++trial) {
        const uint64_t value=trial<std::size(special)?special[trial]:Random();Write(header,value);
        const auto expected=data(header);const auto actual=msm2::RelativeData(header);
        if(expected!=actual)return 1;++referenceChecks;
    }
    if(!found||!missing||!relative||!duplicates)return 1;
    std::printf("MemoryConfig original:100000 roots/%llu whole-table/result/reference checks0;found%llu missing%llu relative%llu duplicate%llu;100000 full-width reference returns0, all parents/helpers intact\n",
        (unsigned long long)checks,(unsigned long long)found,(unsigned long long)missing,(unsigned long long)relative,(unsigned long long)duplicates);
}
