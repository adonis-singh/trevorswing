// Installed ELF code is a native oracle only; map its segments and bind audited imports.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#include <elf.h>
#include <sys/mman.h>

struct NativeElf {
    std::vector<uint8_t> bytes;
    uint8_t* memory=nullptr;size_t extent=0;
    std::map<std::string,uint64_t> symbols,jumps;
    template<class T>T read(size_t offset)const {
        if(offset>bytes.size()||sizeof(T)>bytes.size()-offset)throw std::runtime_error("clock ELF range");
        T value;std::memcpy(&value,bytes.data()+offset,sizeof value);return value;
    }
    std::string name(const Elf64_Shdr& strings,uint32_t offset)const {
        if(strings.sh_offset>bytes.size()||strings.sh_size>bytes.size()-strings.sh_offset||offset>=strings.sh_size)
            throw std::runtime_error("clock ELF string range");
        const auto* value=reinterpret_cast<const char*>(bytes.data()+strings.sh_offset+offset);
        const auto* end=static_cast<const char*>(std::memchr(value,0,strings.sh_size-offset));
        if(!end)throw std::runtime_error("clock ELF unterminated string");return {value,size_t(end-value)};
    }
    explicit NativeElf(const char* file){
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
            auto section=[&](unsigned k){if(k>=header.e_shnum)throw std::runtime_error("clock ELF section index");return read<Elf64_Shdr>(header.e_shoff+k*sizeof(Elf64_Shdr));};
            for(unsigned k=0;k<header.e_shnum;++k){const auto table=section(k);
                if(table.sh_type==SHT_SYMTAB){
                    if(table.sh_entsize!=sizeof(Elf64_Sym))throw std::runtime_error("clock ELF symbol schema");
                    const auto strings=section(table.sh_link);
                    for(size_t at=0;at<table.sh_size;at+=sizeof(Elf64_Sym)){
                        const auto symbol=read<Elf64_Sym>(table.sh_offset+at);
                        if(symbol.st_shndx!=SHN_UNDEF)symbols.emplace(name(strings,symbol.st_name),symbol.st_value);
                    }
                }else if(table.sh_type==SHT_RELA){
                    if(table.sh_entsize!=sizeof(Elf64_Rela))throw std::runtime_error("clock ELF relocation schema");
                    const auto tableSymbols=section(table.sh_link),strings=section(tableSymbols.sh_link);
                    for(size_t at=0;at<table.sh_size;at+=sizeof(Elf64_Rela)){
                        const auto relocation=read<Elf64_Rela>(table.sh_offset+at);
                        if(ELF64_R_TYPE(relocation.r_info)!=R_X86_64_JUMP_SLOT)continue;
                        const auto symbol=read<Elf64_Sym>(tableSymbols.sh_offset+ELF64_R_SYM(relocation.r_info)*sizeof(Elf64_Sym));
                        jumps.emplace(name(strings,symbol.st_name),relocation.r_offset);
                    }
                }
            }
        }catch(...){munmap(memory,extent);memory=nullptr;throw;}
    }
    NativeElf(const NativeElf&)=delete;
    NativeElf& operator=(const NativeElf&)=delete;
    ~NativeElf(){if(memory)munmap(memory,extent);}
    uint64_t symbol(const std::string& name)const {
        const auto address=symbols.at(name);if(address>=extent)throw std::runtime_error("clock ELF symbol extent");return address;
    }
    template<class T>void bind(const std::string& name,T function){
        const auto slot=jumps.at(name);if(slot>extent||8>extent-slot)throw std::runtime_error("clock ELF import range");
        const auto address=reinterpret_cast<uint64_t>(function);std::memcpy(memory+slot,&address,8);
    }
};
