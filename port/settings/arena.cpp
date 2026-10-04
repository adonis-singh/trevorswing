#include "msm2/settings.h"
#include <bit>
#include <cstring>

namespace msm2::settings {
namespace {
template<class T> T Read(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Write(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
void Or64(uint64_t p,uint64_t v) {Write(p,Read<uint64_t>(p)|v);}
void And64(uint64_t p,uint64_t v) {Write(p,Read<uint64_t>(p)&v);}
struct Bin {int32_t group,index;};
Bin Classify(uint64_t bytes) {  //3135790/3135ac0;25 first-level,32 second-level bins
    if(bytes<0x100)return {0,int32_t(bytes)/8};
    const int32_t high=int32_t(std::bit_width(bytes))-1;
    return {high-7,int32_t(uint32_t(bytes>>((high-5)&63))^0x20u)};
}
uint64_t BinHead(uint64_t arena,Bin bin) {return arena+uint64_t(int64_t(bin.group)*32+bin.index)*8+0x88;}
void Insert(uint64_t arena,uint64_t block) {  //3135790
    const Bin bin=Classify(Read<uint64_t>(block+8)&~uint64_t(3));
    const uint64_t head=BinHead(arena,bin),prior=Read<uint64_t>(head);
    Write(block+0x10,prior);Write(block+0x18,arena);Write(prior+0x18,block);Write(head,block);
    Write(arena+0x20,Read<uint32_t>(arena+0x20)|(1u<<(uint32_t(bin.group)&31)));
    const uint64_t mask=arena+uint64_t(int64_t(bin.group))*4+0x24;
    Write(mask,Read<uint32_t>(mask)|(1u<<(uint32_t(bin.index)&31)));
}
void Remove(uint64_t arena,uint64_t block) {  //3135ac0
    const Bin bin=Classify(Read<uint64_t>(block+8)&~uint64_t(3));
    const uint64_t prior=Read<uint64_t>(block+0x18),next=Read<uint64_t>(block+0x10);
    Write(next+0x18,prior);Write(prior+0x10,next);
    const uint64_t head=BinHead(arena,bin);
    if(Read<uint64_t>(head)==block) {
        Write(head,next);
        if(next==arena) {
            const uint64_t mask=arena+uint64_t(int64_t(bin.group))*4+0x24;
            const uint32_t bits=Read<uint32_t>(mask)&~(1u<<(uint32_t(bin.index)&31));
            Write(mask,bits);
            if(!bits)Write(arena+0x20,Read<uint32_t>(arena+0x20)&~(1u<<(uint32_t(bin.group)&31)));
        }
    }
}
uint64_t Take(uint64_t arena,uint64_t bytes) {  //3135830;search rounds the signed32 step up
    if(!bytes)return 0;
    if(bytes>=0x20) {
        const int32_t high=int32_t(std::bit_width(bytes))-1;
        const uint32_t rounding=(1u<<(uint32_t(high-5)&31))-1u;
        bytes+=uint64_t(int64_t(std::bit_cast<int32_t>(rounding)));
    }
    Bin bin=Classify(bytes);
    if(bin.group>=25)return 0;
    uint32_t bits=Read<uint32_t>(arena+uint64_t(int64_t(bin.group))*4+0x24)&(UINT32_MAX<<(uint32_t(bin.index)&31));
    if(!bits) {
        bits=Read<uint32_t>(arena+0x20)&(UINT32_MAX<<(uint32_t(bin.group+1)&31));
        if(!bits)return 0;
        bin.group=int32_t(std::countr_zero(bits));
        bits=Read<uint32_t>(arena+uint64_t(int64_t(bin.group))*4+0x24);
    }
    bin.index=bits?int32_t(std::countr_zero(bits)):-1;
    const uint64_t head=BinHead(arena,bin),block=Read<uint64_t>(head);
    if(block) {
        const uint64_t next=Read<uint64_t>(block+0x10),prior=Read<uint64_t>(block+0x18);
        Write(next+0x18,prior);Write(prior+0x10,next);
        if(Read<uint64_t>(head)==block) {
            Write(head,next);
            if(next==arena) {
                const uint64_t mask=arena+uint64_t(int64_t(bin.group))*4+0x24;
                const uint32_t rest=Read<uint32_t>(mask)&~(1u<<(uint32_t(bin.index)&31));
                Write(mask,rest);
                if(!rest)Write(arena+0x20,Read<uint32_t>(arena+0x20)&~(1u<<(uint32_t(bin.group)&31)));
            }
        }
    }
    return block;
}
uint64_t Use(uint64_t arena,uint64_t block,uint64_t bytes) {  //3135a20;split,then mark used
    if(!block)return 0;
    const uint64_t old=Read<uint64_t>(block+8)&~uint64_t(3);
    if(old>=bytes+0x20) {
        const uint64_t next=block+bytes+8;
        Write(next+8,(old-bytes-8)|(Read<uint32_t>(next+8)&3u));
        And64(block+8,3);Or64(block+8,bytes);
        uint64_t end=next+(Read<uint64_t>(next+8)&~uint64_t(3));
        Or64(end+0x10,2);Write(end+8,next);Or64(next+8,1);
        end=block+(Read<uint64_t>(block+8)&~uint64_t(3));
        Write(end+8,block);Or64(next+8,2);Insert(arena,next);
    }
    And64(block+(Read<uint64_t>(block+8)&~uint64_t(3))+0x10,~uint64_t(2));
    And64(block+8,~uint64_t(1));return block+0x10;
}
}

void* InitializeArena(void* memory,uint64_t bytes,ArenaEnv& env) {
    const uint64_t base=reinterpret_cast<uintptr_t>(memory);
    uint64_t arena=0;
    //313611d signed address modulo8 has the same zero test as the low three bits.
    if(base&7)env.Diagnostic("tlsf_create: Memory must be aligned to %u bytes.\n",8,0);
    else {
        Write(base+0x10,base);Write(base+0x18,base);Write<uint32_t>(base+0x20,0);
        for(unsigned group=0;group<25;++group) {
            Write<uint32_t>(base+0x24+group*4,0);
            for(unsigned index=0;index<32;++index)Write(base+0x88+group*0x100+index*8,base);
        }
        arena=base;
    }
    const uint64_t pool=base+0x1988,size=(bytes-0x1998)&~uint64_t(7);
    if(pool&7)env.Diagnostic("tlsf_add_pool: Memory must be aligned by %u bytes.\n",8,0);
    else if(size-0x18>0xffffffe8u)  //3136278 MOV EDX zero-extends the32-bit bound
        env.Diagnostic("tlsf_add_pool: Memory size must be between 0x%x and 0x%x00 bytes.\n",0x28,0x1000000);
    else {
        const uint64_t block=pool-8;
        Write(pool,(size&~uint64_t(2))|1);Insert(arena,block);
        const uint64_t end=pool+(Read<uint64_t>(pool)&~uint64_t(3));
        Write(end,block);Write<uint64_t>(end+8,2);
    }
    return reinterpret_cast<void*>(arena);
}
void* AllocateArena(void* storage,uint64_t alignment,uint64_t bytes) {
    const uint64_t arena=reinterpret_cast<uintptr_t>(storage);
    uint64_t adjusted=0;
    if(bytes-1<=0xfffffffeu) {
        const uint64_t rounded=(bytes+7)&~uint64_t(7);
        adjusted=rounded>0x18?rounded:0x18;
    }
    uint64_t request=0,wide=adjusted+alignment;
    if(wide+0x1f<=0xfffffffeu) {
        wide+=0x1f;
        const uint64_t aligned=(wide+alignment)&~(alignment-1);
        request=aligned>0x18?aligned:0x18;
    }
    if(alignment<=8)request=adjusted;
    uint64_t block=Take(arena,request);
    if(block) {
        const uint64_t payload=block+0x10;
        const uint64_t aligned=(alignment-1+payload)&(uint64_t(0)-alignment);
        uint64_t gap=aligned-payload;
        if(gap) {
            if(gap<0x20) {
                const uint64_t need=0x20-gap;
                gap=(aligned+(need>alignment?need:alignment)-1+alignment)&~(alignment-1);
                gap-=payload;
            }
            if(gap) {
                const uint64_t old=Read<uint64_t>(block+8)&~uint64_t(3);
                if(old>=gap+0x20) {
                    gap-=8;
                    const uint64_t next=block+gap+8;
                    Write(next+8,(old-gap-8)|(Read<uint32_t>(next+8)&3u));
                    And64(block+8,3);Or64(block+8,gap);
                    uint64_t end=next+(Read<uint64_t>(next+8)&~uint64_t(3));
                    Or64(end+0x10,2);Write(end+8,next);Or64(next+8,3);
                    end=block+(Read<uint64_t>(block+8)&~uint64_t(3));
                    Write(end+8,block);Insert(arena,block);block=next;
                }
            }
        }
    }
    return reinterpret_cast<void*>(Use(arena,block,adjusted));
}
void FreeArena(void* storage,void* allocation) {
    if(!allocation)return;
    const uint64_t arena=reinterpret_cast<uintptr_t>(storage);
    uint64_t block=reinterpret_cast<uintptr_t>(allocation)-0x10;
    const uint64_t originalSize=block+8;
    uint64_t end=block+(Read<uint64_t>(block+8)&~uint64_t(3));
    Or64(end+0x10,2);Write(end+8,block);Or64(originalSize,1);
    if(Read<uint8_t>(originalSize)&2) {
        block=Read<uint64_t>(block);Remove(arena,block);
        Write(block+8,Read<uint64_t>(block+8)+(Read<uint64_t>(originalSize)&~uint64_t(3))+8);
        Write(block+(Read<uint64_t>(block+8)&~uint64_t(3))+8,block);
    }
    const uint64_t size=Read<uint64_t>(block+8)&~uint64_t(3);
    if(Read<uint8_t>(block+size+0x10)&1) {
        Remove(arena,block+size+8);
        Write(block+8,Read<uint64_t>(block+8)+(Read<uint64_t>(block+size+0x10)&~uint64_t(3))+8);
        Write(block+(Read<uint64_t>(block+8)&~uint64_t(3))+8,block);
    }
    Insert(arena,block);
}
uint64_t ArenaSize(const void* allocation) {
    return allocation?Read<uint64_t>(reinterpret_cast<uintptr_t>(allocation)-8)&~uint64_t(3):0;
}
}  //namespace msm2::settings
