// Original buffer conversion helpers intact, including alias and retained padding.
#include "msm2/gpu_resources.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
uint64_t randomState=0x4750554465736372;
uint64_t Random(){randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* pointer,size_t bytes){auto* p=static_cast<uint8_t*>(pointer);while(bytes>=8){const auto value=Random();std::memcpy(p,&value,8);p+=8;bytes-=8;}while(bytes--)*p++=uint8_t(Random());}
void Require(bool condition,const char* why){if(!condition)throw std::runtime_error(why);}
}
int main()try{
    auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    struct Guard{uint32_t begin,end;std::vector<uint8_t> body;};
    std::array<Guard,5> guards{{{0x2c52950,0x2c529b4,{}},{0x2c52af0,0x2c52c5b,{}},{0x2cb0410,0x2cb04a1,{}},
                               {0x2cb01c0,0x2cb01dc,{}},{0x2cb09c0,0x2cb09d0,{}}}};
    for(auto& guard:guards)guard.body.assign(exe.at(guard.begin),exe.at(guard.end));
    const auto bind=reinterpret_cast<uint32_t(MSABI*)(const void*)>(exe.at(0x2c52950));
    const auto buffer=reinterpret_cast<void*(MSABI*)(void*,const void*)>(exe.at(0x2c52af0));
    const auto resource=reinterpret_cast<void*(MSABI*)(void*,const void*)>(exe.at(0x2cb0410));
    const auto heap=reinterpret_cast<void*(MSABI*)(void*,const uint32_t*)>(exe.at(0x2cb01c0));
    const auto kind=reinterpret_cast<uint32_t(MSABI*)(uint32_t)>(exe.at(0x2cb09c0));
    constexpr std::array<int,15> offsets{-63,-40,-24,-16,-8,-4,-1,0,1,4,8,16,24,40,63};
    std::array<uint8_t,256> bytes,saved,expected;
    uint64_t checks=0,aliased=0,positiveStride=0,constantRounded=0;
    for(uint32_t trial=0;trial<200000;++trial){
        Dirty(bytes.data(),bytes.size());
        auto* in=bytes.data()+96;auto* out=bytes.data()+96+offsets[trial%offsets.size()];
        if(trial<65536){std::memcpy(in+0x34,&trial,4);}
        else if(trial%11==0){const uint32_t flags=0x10004,width=uint32_t(Random()),count=uint32_t(Random())%262144;std::memcpy(in+0x34,&flags,4);std::memcpy(in+0x10,&width,4);std::memcpy(in+0x1c,&count,4);}
        if(trial%7==0)std::memset(in+0x1c,0,4);
        if(trial%9==0){const uint32_t one=1;std::memcpy(in+0x30,&one,4);}
        saved=bytes;
        Require(bind(in)==msm2::gpu::BufferBindFlags(in),"native bind flags differ");++checks;
        Require(buffer(out,in)==out,"native buffer conversion result");expected=bytes;bytes=saved;
        Require(msm2::gpu::BufferDescription(out,in)==out,"ported buffer conversion result");
        if(bytes!=expected){std::fprintf(stderr,"buffer trial%u alias%d\n",trial,offsets[trial%offsets.size()]);for(size_t j=0;j<bytes.size();++j)if(bytes[j]!=expected[j])std::fprintf(stderr," +%zu %02x/%02x\n",j,bytes[j],expected[j]);return 1;}
        checks+=2;aliased+=offsets[trial%offsets.size()]>-24&&offsets[trial%offsets.size()]<56;
        uint32_t stride;std::memcpy(&stride,out+0x14,4);positiveStride+=stride!=0;
        //Resource conversion reads the original dirty/aliased input, rather than a
        //normalized buffer record. All bytes outside its native writes participate.
        bytes=saved;Require(resource(out,in)==out,"native resource conversion result");expected=bytes;bytes=saved;
        Require(msm2::gpu::BufferResourceDescription(out,in)==out,"ported resource conversion result");
        Require(bytes==expected,"native resource descriptor/alias differs");checks+=2;
        uint64_t width;std::memcpy(&width,out+0x10,8);constantRounded+=width!=0&&!(width&255);
        bytes=saved;Require(heap(out,reinterpret_cast<const uint32_t*>(in))==out,"native heap conversion result");expected=bytes;bytes=saved;
        Require(msm2::gpu::HeapProperties(out,reinterpret_cast<const uint32_t*>(in))==out,"ported heap conversion result");
        Require(bytes==expected,"native heap descriptor/alias differs");checks+=2;
        const uint32_t usage=uint32_t(Random());Require(kind(usage)==msm2::gpu::BufferHeapType(usage),"native heap type differs");++checks;
    }
    for(const auto& guard:guards)Require(std::memcmp(exe.at(guard.begin),guard.body.data(),guard.body.size())==0,"original conversion body changed");
    Require(aliased&&positiveStride&&constantRounded,"required conversion edges absent");
    std::printf("GPU buffer descriptors:200000 original chains/%llu whole-arena/result checks0;alias%llu,stride%llu,round%llu;5 original bodies intact; no physical GPU/Game claim\n",
        (unsigned long long)checks,(unsigned long long)aliased,(unsigned long long)positiveStride,(unsigned long long)constantRounded);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"gpu_description_oracle: %s\n",error.what());return 1;}
