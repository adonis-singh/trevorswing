// Live Wine WinMM queries independently bracketed by raw POSIX time before any window.
#include "boot.h"
#include "host.h"
#include "tse/platform_window.h"
#include <chrono>
#include <array>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <thread>
#include <random>
#include <string_view>
#include <elf.h>
#include <sys/mman.h>
#include <time.h>

namespace {
uint32_t nativeTicks;
uint64_t nativeTickCalls;
extern "C" uint32_t controlledTicks(){++nativeTickCalls;return nativeTicks;}
// Original installed ELF is an oracle only. Map its segments and bind only this
// function's NtGetTickCount import; no loader/driver code or game startup runs.
struct NativeClock {
    std::vector<uint8_t> bytes;
    uint8_t* memory=nullptr;size_t extent=0;
    uint64_t entry=0,adjust=0;
    template<class T>T read(size_t offset)const {
        if(offset>bytes.size()||sizeof(T)>bytes.size()-offset)throw std::runtime_error("clock ELF range");
        T value;std::memcpy(&value,bytes.data()+offset,sizeof value);return value;
    }
    std::string_view name(const Elf64_Shdr& strings,uint32_t offset)const {
        if(strings.sh_offset>bytes.size()||strings.sh_size>bytes.size()-strings.sh_offset||offset>=strings.sh_size)
            throw std::runtime_error("clock ELF string range");
        const auto* value=reinterpret_cast<const char*>(bytes.data()+strings.sh_offset+offset);
        const auto* end=static_cast<const char*>(std::memchr(value,0,strings.sh_size-offset));
        if(!end)throw std::runtime_error("clock ELF unterminated string");return {value,size_t(end-value)};
    }
    explicit NativeClock(const char* file){
        std::ifstream input(file,std::ios::binary);if(!input)throw std::runtime_error("clock ELF missing");
        bytes={std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
        const auto header=read<Elf64_Ehdr>(0);
        if(std::memcmp(header.e_ident,ELFMAG,SELFMAG)||header.e_ident[EI_CLASS]!=ELFCLASS64||
           header.e_ident[EI_DATA]!=ELFDATA2LSB||header.e_machine!=EM_X86_64||
           header.e_phentsize!=sizeof(Elf64_Phdr)||header.e_shentsize!=sizeof(Elf64_Shdr))throw std::runtime_error("clock ELF schema");
        for(unsigned k=0;k<header.e_phnum;++k){const auto segment=read<Elf64_Phdr>(header.e_phoff+k*sizeof(Elf64_Phdr));
            if(segment.p_type==PT_LOAD)extent=std::max(extent,size_t(segment.p_vaddr+segment.p_memsz));}
        if(!extent||extent>16*1024*1024)throw std::runtime_error("clock ELF extent");
        memory=static_cast<uint8_t*>(mmap(nullptr,extent,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_ANONYMOUS,-1,0));
        if(memory==MAP_FAILED){memory=nullptr;throw std::runtime_error("clock ELF mmap");}
        try {
            for(unsigned k=0;k<header.e_phnum;++k){const auto segment=read<Elf64_Phdr>(header.e_phoff+k*sizeof(Elf64_Phdr));
                if(segment.p_type!=PT_LOAD)continue;
                if(segment.p_filesz>segment.p_memsz||segment.p_offset>bytes.size()||segment.p_filesz>bytes.size()-segment.p_offset||
                   segment.p_vaddr>extent||segment.p_memsz>extent-segment.p_vaddr)throw std::runtime_error("clock ELF segment range");
                std::memcpy(memory+segment.p_vaddr,bytes.data()+segment.p_offset,segment.p_filesz);
            }
            uint64_t tickSlot=0;
            auto section=[&](unsigned k){if(k>=header.e_shnum)throw std::runtime_error("clock ELF section index");return read<Elf64_Shdr>(header.e_shoff+k*sizeof(Elf64_Shdr));};
            for(unsigned k=0;k<header.e_shnum;++k){const auto table=section(k);
                if(table.sh_type==SHT_SYMTAB){
                    if(table.sh_entsize!=sizeof(Elf64_Sym))throw std::runtime_error("clock ELF symbol schema");
                    const auto strings=section(table.sh_link);
                    for(size_t at=0;at<table.sh_size;at+=sizeof(Elf64_Sym)){
                        const auto symbol=read<Elf64_Sym>(table.sh_offset+at);const auto label=name(strings,symbol.st_name);
                        if(label=="EVENT_x11_time_to_win32_time")entry=symbol.st_value;
                        if(label=="adjust.1")adjust=symbol.st_value;
                    }
                }else if(table.sh_type==SHT_RELA){
                    if(table.sh_entsize!=sizeof(Elf64_Rela))throw std::runtime_error("clock ELF relocation schema");
                    const auto symbols=section(table.sh_link),strings=section(symbols.sh_link);
                    for(size_t at=0;at<table.sh_size;at+=sizeof(Elf64_Rela)){
                        const auto relocation=read<Elf64_Rela>(table.sh_offset+at);
                        if(ELF64_R_TYPE(relocation.r_info)!=R_X86_64_JUMP_SLOT)continue;
                        const auto symbol=read<Elf64_Sym>(symbols.sh_offset+ELF64_R_SYM(relocation.r_info)*sizeof(Elf64_Sym));
                        if(name(strings,symbol.st_name)=="NtGetTickCount")tickSlot=relocation.r_offset;
                    }
                }
            }
            if(!entry||!adjust||!tickSlot||entry>=extent||adjust<4||adjust+12>extent||tickSlot+8>extent)
                throw std::runtime_error("clock ELF native boundaries missing");
            const uint64_t ticks=reinterpret_cast<uint64_t>(&controlledTicks);std::memcpy(memory+tickSlot,&ticks,8);
        }catch(...){munmap(memory,extent);memory=nullptr;throw;}
    }
    ~NativeClock(){if(memory)munmap(memory,extent);}
};
int checkConversion(const char* file){
    NativeClock native(file);
    const auto convert=reinterpret_cast<uint32_t(*)(uint64_t)>(native.memory+native.entry);
    std::mt19937_64 random(0x1d380);uint64_t checks=0;
    unsigned zero=0,future=0,adjusted=0,cold=0;
    for(unsigned trial=0;trial<100000;++trial){
        std::array<uint8_t,16> state;for(auto& byte:state)byte=uint8_t(random());
        tse::boot::WindowMessageClock port;port.adjustment=trial%3?uint32_t(random()):0;
        std::memcpy(state.data()+4,&port.adjustment,4);std::memcpy(native.memory+native.adjust-4,state.data(),state.size());
        for(unsigned retained=0;retained<5;++retained){
            nativeTicks=trial%7==0?0:trial%7==1?UINT32_MAX:uint32_t(random());
            const auto ahead=std::array<uint32_t,5>{0,1,9999,10000,UINT32_MAX}[retained];
            uint64_t stamp=uint32_t(nativeTicks+port.adjustment+ahead);
            if(trial%11==0)stamp=0;
            if(trial%11==1)stamp|=0x100000000ull;
            if(trial%11==2)stamp=random();
            const auto before=port.adjustment;zero+=!stamp;cold+=!before;
            future+=uint32_t(stamp)-before>nativeTicks;
            const auto expected=convert(stamp),actual=port.convert(stamp,nativeTicks);
            std::array<uint8_t,16> wanted;std::memcpy(wanted.data(),native.memory+native.adjust-4,wanted.size());
            std::memcpy(state.data()+4,&port.adjustment,4);checks+=2;adjusted+=port.adjustment!=before;
            if(actual!=expected||state!=wanted){
                std::fprintf(stderr,"clock conversion trial%u retained%u stamp%llx tick%u adjustment%u/%u result%u/%u\n",trial,retained,
                    (unsigned long long)stamp,nativeTicks,before,port.adjustment,expected,actual);return 1;
            }
        }
    }
    if(nativeTickCalls!=500000)throw std::runtime_error("clock original tick call count");
    std::printf("boot clock conversion:500000 retained original ELF calls/%llu result-state-guard checks/0; %u zero/%u cold/%u future/%u adjustments; actual clock producer remains required\n",
        (unsigned long long)checks,zero,cold,future,adjusted);return 0;
}
}
int main(int argc,char** argv) try {
    if(argc==3&&std::string_view(argv[1])=="--conversion")return checkConversion(argv[2]);
    if(argc!=2)return 2;
    std::setvbuf(stdout,nullptr,_IOLBF,0);
    const std::string prefix=argv[1];
    tse::PlatformVideo video;
    tse::boot::setWindowServices(&video,[](auto operation){operation();});
    unsigned checks=0,failures=0;
    auto clock=[&]{
        timespec sample{};
        if(clock_gettime(CLOCK_MONOTONIC_RAW,&sample))throw std::runtime_error("actual raw monotonic clock unavailable");
        return uint32_t(uint64_t(sample.tv_sec)*1000+sample.tv_nsec/1000000);
    };
    auto within=[](uint32_t value,uint32_t before,uint32_t after){return uint32_t(value-before)<=uint32_t(after-before);};
    for(unsigned sequence=1;sequence<=32;++sequence){
        const auto before=clock();
        std::printf("clock request%u before%u\n",sequence,before);
        const auto temporary=prefix+".request.tmp";
        {std::ofstream output(temporary);output<<sequence<<'\n';if(!output)throw std::runtime_error("clock request write");}
        std::filesystem::rename(temporary,prefix+".request");
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        unsigned observed=0;uint32_t nativeClock=0,error=0;uint64_t tick=0;
        do {
            std::ifstream input(prefix+".answer");
            if(!(input>>observed>>nativeClock>>tick>>error))observed=0;
            if(observed==sequence)break;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }while(std::chrono::steady_clock::now()<deadline);
        if(observed!=sequence)throw std::runtime_error("native WinMM clock handshake timeout");
        const auto after=clock();
        const bool nativeMatch=within(nativeClock,before,after),tickMatch=within(uint32_t(tick),before,after);
        tse::boot::host::hostSetLastError(0xdeadbeef);
        const auto hosted=tse::boot::host::hostTimeGetTime(),hostAfter=clock();
        const bool hostedMatch=within(hosted,after,hostAfter);
        checks+=5;
        failures+=!nativeMatch+!tickMatch+!hostedMatch+(error!=0xdeadbeef)+(tse::boot::host::hostGetLastError()!=0xdeadbeef);
        std::printf("clock sequence%u before%u native%u tick%llu after%u hosted%u hostAfter%u error%u match%d/%d/%d\n",
                    sequence,before,nativeClock,(unsigned long long)tick,after,hosted,hostAfter,error,nativeMatch,tickMatch,hostedMatch);
    }
    tse::boot::setWindowServices(nullptr);
    std::printf("boot_clock_test:32 original WinMM/prewindow platform brackets %u checks/%u differences\n",checks,failures);
    return failures?1:0;
}catch(const std::exception& error){std::fprintf(stderr,"boot_clock_test:%s\n",error.what());return 1;}
