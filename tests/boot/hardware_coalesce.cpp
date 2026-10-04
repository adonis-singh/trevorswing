// Intact server lookup/coalesce leaves; actual source list writes and all record bytes.
#include "hardware_message.h"
#include "native_elf.h"
#include <array>
#include <cstdio>
#include <random>
namespace {
std::array<uint8_t,4096> arena{};
template<class T>T read(uint64_t a,unsigned off){T v;std::memcpy(&v,(void*)(a+off),sizeof v);return v;}
template<class T>void write(uint64_t a,unsigned off,T v){std::memcpy((void*)(a+off),&v,sizeof v);}
}
int main(int argc,char** argv)try{
    if(argc!=2)return 2;NativeElf image(argv[1]);
    if(image.symbol("find_mouse_message")!=0x44240||image.symbol("merge_unique_message")!=0x442c0)
        throw std::runtime_error("native coalescing source changed");
    using Find=uint64_t(*)(uint64_t,uint64_t);using Merge=uint32_t(*)(uint64_t,uint32_t,uint64_t);
    const auto nativeFind=reinterpret_cast<Find>(image.memory+image.symbol("find_mouse_message"));
    const auto nativeMerge=reinterpret_cast<Merge>(image.memory+image.symbol("merge_unique_message"));
    const std::vector<uint8_t> savedImage(image.memory,image.memory+image.extent);
    std::mt19937_64 rng(0x44240442c0);uint64_t checks=0,bad=0,finds=0,merges=0,aliases=0;
    auto check=[&](bool ok){++checks;if(!ok)++bad;};
    constexpr unsigned cases=100000;const uint32_t ids[]={0x200,0x20a,0xff,0x80001ff0,0x80001ff1,0x201};
    const uint64_t input=(uint64_t)arena.data()+32,sentinel=input+0x58;
    for(unsigned trial=0;trial<cases;++trial){
        if(trial%5==0)for(auto& b:arena)b=rng();
        const unsigned count=trial%9;
        std::array<uint64_t,8> nodes;for(unsigned i=0;i<8;++i)nodes[i]=(uint64_t)arena.data()+512+i*96;
        write(input,0x58,count?nodes[0]:sentinel);write(input,0x60,count?nodes[count-1]:sentinel);
        for(unsigned i=0;i<count;++i){
            write(nodes[i],0,i+1<count?nodes[i+1]:sentinel);write(nodes[i],8,i?nodes[i-1]:sentinel);
            write(nodes[i],0x10,uint32_t(trial%3));write(nodes[i],0x14,uint32_t((trial+i)%4));
            write(nodes[i],0x18,ids[(trial+i)%std::size(ids)]);write(nodes[i],0x50,uint64_t((trial+i)%7==0));
        }
        uint64_t incoming=(uint64_t)arena.data()+1536+(trial%16);
        if(count&&trial%7==0){incoming=nodes[trial%count];++aliases;}
        uint32_t message=ids[trial%std::size(ids)];
        if(count&&trial%4==0){
            message=read<uint32_t>(nodes[count-1],0x18);
            write(incoming,0x10,read<uint32_t>(nodes[count-1],0x10));
            write(incoming,0x14,read<uint32_t>(nodes[count-1],0x14));write(incoming,0x18,message);
        }else if(incoming>nodes.back()){
            write(incoming,0x10,uint32_t(trial%3));write(incoming,0x14,uint32_t(trial%4));write(incoming,0x18,message);
        }
        const auto before=arena;
        const auto expectedFind=nativeFind(input,incoming);const auto afterFind=arena;
        const auto expectedMerge=nativeMerge(input,message,incoming);const auto expectedArena=arena;
        arena=before;
        const auto actualFind=tse::boot::findHardwareMouseMessage(input,incoming);
        check(expectedFind==actualFind);check(arena==afterFind);
        const auto actualMerge=tse::boot::mergeHardwareMessage(input,message,incoming);
        check(expectedMerge==actualMerge);check(arena==expectedArena);
        finds+=expectedFind!=0;merges+=expectedMerge!=0;
        if(bad){std::fprintf(stderr,"hardware_coalesce first difference trial%u find%d merge%d arena%d\n",
            trial,expectedFind==actualFind,expectedMerge==actualMerge,arena==expectedArena);return 1;}
        // The find leaf has a measured null-tail edge; merge requires a valid
        // sentinel list. Test it without fabricating a merge policy for NULL.
        if(trial%11==0){write(input,0x60,uint64_t(0));const auto guard=arena;
            check(nativeFind(input,incoming)==tse::boot::findHardwareMouseMessage(input,incoming));check(arena==guard);}
    }
    check(std::memcmp(savedImage.data(),image.memory,image.extent)==0);
    std::printf("hardware_coalesce: %u retained native lookup+merge pairs/%llu finds/%llu merges/%llu incoming aliases/%llu whole-arena+list+guard checks/%llu differences; actual list lifetime required\n",
        cases,(unsigned long long)finds,(unsigned long long)merges,(unsigned long long)aliases,
        (unsigned long long)checks,(unsigned long long)bad);
    return bad?1:0;
}catch(const std::exception& error){std::fprintf(stderr,"hardware_coalesce: %s\n",error.what());return 2;}
